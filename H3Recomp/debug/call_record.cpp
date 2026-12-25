// In short: Records what some of the game's functions were given and what they did, so that our own
// versions can be tested with that in seconds, without playing.
//
// Function-level call recording and replay (call_record.h).

#include "debug/call_record.h"
#include "debug/state_hash.h"
#include "objects/object_access.h"

#include "config/env.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// The recording prologue's switch and entry (H3RecompLib/debug/record_calls.h);
// defined in every build so the option only changes H3RecompLib.
// H3_LOG_SEED needs it open from the very start.
std::atomic<bool> g_h3RecordCallsOpen{ std::getenv("H3_LOG_SEED") != nullptr };

// Whether the game's functions report what they read (H3RecompLib/debug/log_loads.h). Only the build for
// --fuzz-calls asks.
bool g_h3LogLoads = false;

#if defined(__linux__)

#include "replace.h"
#include "tags/tag_cache.h"

#include <algorithm>
#include <chrono>
#include <fcntl.h>
#include <mutex>
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace h3::debug
{
    namespace
    {
        // One recorded call: the function and the registers a function can
        // take arguments in or read on entry (r1 stack, r13 thread block).
        // Vector registers aren't kept: replacements so far take none.
        struct CallRecord
        {
            uint32_t address;
            uint32_t tick;
            uint64_t r[14];  // r0-r13
            uint64_t f[14];  // f0-f13 (bit patterns)
        };
        static_assert(sizeof(CallRecord) == 232);

        constexpr uint32_t kMaxCallsPerFunction = 64;
        // H3_RECORD_MAX_CALLS=<n>: another limit, to be sure that one certain call is among them
        uint32_t MaxCallsPerFunction()
        {
            static const uint32_t most = [] {
                const char* text = EnvString("H3_RECORD_MAX_CALLS");
                return text && *text ? uint32_t(std::stoul(text)) : kMaxCallsPerFunction;
            }();
            return most;
        }
        constexpr char kMemoryMagic[] = "H3CALLS1";

        // The registers' order in CallRecord.
#define H3_RECORD_GPRS(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13)

        void Capture(const PPCContext& ctx, CallRecord& record)
        {
#define H3_CAPTURE(n) record.r[n] = ctx.r##n.u64; record.f[n] = ctx.f##n.u64;
            H3_RECORD_GPRS(H3_CAPTURE)
#undef H3_CAPTURE
        }

        void Restore(const CallRecord& record, PPCContext& ctx)
        {
#define H3_RESTORE(n) ctx.r##n.u64 = record.r[n]; ctx.f##n.u64 = record.f[n];
            H3_RECORD_GPRS(H3_RESTORE)
#undef H3_RESTORE
        }

        // What makes two calls the same for recording: the argument
        // registers and the thread block, not the stack pointer.
        uint64_t CallKey(const CallRecord& record)
        {
            uint64_t hash = 0xCBF29CE484222325ull ^ record.address;
            auto mix = [&](uint64_t value) { hash = (hash ^ value) * 0x100000001B3ull; };
            for (int i = 3; i <= 10; i++)
                mix(record.r[i]);
            mix(record.r[13]);
            for (int i = 1; i <= 13; i++)
                mix(record.f[i]);
            return hash;
        }

        // ---- Recording ---------------------------------------------------

        struct Recorder
        {
            std::string directory;
            std::vector<uint32_t> ticks;  // sorted
            std::mutex mutex;
            uint32_t windowTick = 0;
            uint32_t windowTicks = 1;  // H3_RECORD_WINDOW
            std::vector<CallRecord> calls;
            std::unordered_set<uint64_t> seen;
            std::unordered_map<uint32_t, uint32_t> perFunction;
        };

        Recorder* GetRecorder()
        {
            // The switches are read once, when somebody first asks
            static Recorder* recorder = [] () -> Recorder* {
                const char* directory = EnvString("H3_RECORD_CALLS");
                if (!directory || !*directory)
                    return nullptr;
                auto* r = new Recorder;
                r->directory = directory;
                std::string list = EnvString("H3_RECORD_TICKS") ? EnvString("H3_RECORD_TICKS") : "";
                // The ticks are a list with commas between them
                for (size_t start = 0; start < list.size();)
                {
                    size_t end = list.find(',', start);
                    if (end == std::string::npos)
                        end = list.size();
                    if (end > start)
                        r->ticks.push_back(uint32_t(std::stoul(list.substr(start, end - start))));
                    start = end + 1;
                }
                std::sort(r->ticks.begin(), r->ticks.end());
                // How many ticks in a row to record
                if (const char* window = EnvString("H3_RECORD_WINDOW"); window && *window)
                    r->windowTicks = std::max<uint32_t>(1, uint32_t(std::stoul(window)));
                std::filesystem::create_directories(r->directory);
                fprintf(stderr, "[calls] recording %zu ticks to %s\n", r->ticks.size(), directory);
                return r;
            }();
            return recorder;
        }

        // Whether there is nothing but zeros
        bool AllZero(const uint8_t* bytes, size_t size)
        {
            // Look at 8 bytes at a time
            const uint64_t* words = reinterpret_cast<const uint64_t*>(bytes);
            for (size_t i = 0; i < size / 8; i++)
                if (words[i])
                    return false;
            return true;
        }

        // The executable's function lookup table (host pointers of the build
        // that wrote the snapshot): not saved, rebuilt by the replay.
        constexpr uint64_t kTableStart = PPC_IMAGE_BASE + PPC_IMAGE_SIZE;
        constexpr uint64_t kTableEnd = kTableStart + PPC_CODE_SIZE * 2;

        // Writes every non-zero 4 KiB page of guest memory below the second
        // physical view (the private range, then physical memory once
        // through its 0xA0000000 view) at its guest address in a sparse file.
        bool WriteSnapshot(const std::string& path, uint64_t& written)
        {
            // The file is as large as the whole memory, but it only takes space where something is
            // written
            int out = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (out < 0)
                return false;
            constexpr uint64_t kEnd = 0xC0000000ull;
            ftruncate(out, kEnd);
            int pagemap = open("/proc/self/pagemap", O_RDONLY);
            std::vector<uint64_t> entries(4096);
            written = 0;
            // Ask Linux which pages (pieces of 4096 bytes) the game has used at all
            for (uint64_t address = 0x10000; address < kEnd; address += entries.size() * kPageSize4K)
            {
                size_t count = std::min<uint64_t>(entries.size(), (kEnd - address) / kPageSize4K);
                bool physical = address >= kPhysicalMemoryBase;
                if (!physical)
                {
                    uint64_t host = uint64_t(g_base + address) / kPageSize4K;
                    if (pread(pagemap, entries.data(), count * 8, off_t(host * 8)) != ssize_t(count * 8))
                        std::fill(entries.begin(), entries.end(), ~0ull);  // can't tell: check every page
                }
                for (size_t i = 0; i < count; i++)
                {
                    uint64_t page = address + i * kPageSize4K;
                    if (page >= kTableStart && page < kTableEnd)
                        continue;
                    // Present (bit 63) or swapped (bit 62); physical pages
                    // are shared memfd pages: just look at them.
                    if (!physical && !(entries[i] >> 62))
                        continue;
                    const uint8_t* bytes = g_base + page;
                    // Pages that are all zero needn't be stored
                    if (AllZero(bytes, kPageSize4K))
                        continue;
                    if (pwrite(out, bytes, kPageSize4K, off_t(page)) != ssize_t(kPageSize4K))
                    {
                        close(pagemap);
                        close(out);
                        return false;
                    }
                    written += kPageSize4K;
                }
            }
            close(pagemap);
            close(out);
            return true;
        }

        void FlushWindow(Recorder& r)
        {
            // All calls of this tick go into one file, next to the copy of the memory
            std::string path = r.directory + "/tick_" + std::to_string(r.windowTick) + ".calls";
            if (FILE* file = fopen(path.c_str(), "wb"))
            {
                fwrite(kMemoryMagic, 1, 8, file);
                fwrite(r.calls.data(), sizeof(CallRecord), r.calls.size(), file);
                fclose(file);
            }
            fprintf(stderr, "[calls] tick %u: %zu calls of %zu functions\n", r.windowTick, r.calls.size(),
                r.perFunction.size());
            // Ready for the next tick
            r.calls.clear();
            r.seen.clear();
            r.perFunction.clear();
        }
    }

    void OnRecordTick(uint32_t levelTime)
    {
        Recorder* r = GetRecorder();
        if (!r)
            return;
        std::lock_guard lock(r->mutex);
        // A window stays open for windowTicks ticks (or until the level
        // time goes back: a revert or a new level).
        // We are recording just now
        if (g_h3RecordCallsOpen.load())
        {
            if (levelTime >= r->windowTick && levelTime < r->windowTick + r->windowTicks)
                return;
            g_h3RecordCallsOpen.store(false);
            FlushWindow(*r);
        }
        // Is this one of the ticks that were asked for?
        if (!std::binary_search(r->ticks.begin(), r->ticks.end(), levelTime))
            return;
        // First copy the memory, then record all calls from now on
        auto start = std::chrono::steady_clock::now();
        uint64_t written = 0;
        std::string path = r->directory + "/tick_" + std::to_string(levelTime) + ".mem";
        if (!WriteSnapshot(path, written))
        {
            fprintf(stderr, "[calls] couldn't write %s\n", path.c_str());
            return;
        }
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        fprintf(stderr, "[calls] tick %u: snapshot %.0f MB in %.1f s\n", levelTime, double(written) / 1e6, seconds);
        r->windowTick = levelTime;
        g_h3RecordCallsOpen.store(true);
    }
}

namespace
{
    // H3_LOG_SEED=<function address> (debugging, recording build only): each time the game's main thread calls that
    // function, print how the shared random numbers' seed changed before it, and which function noticed. With this
    // one sees why two runs roll different numbers in places that no state hash covers (a level's start).
    void LogSeed(uint32_t function, const PPCContext& ctx)
    {
        static const uint32_t asked = uint32_t(std::strtoul(std::getenv("H3_LOG_SEED"), nullptr, 16));
        constexpr uint32_t kMainThreadBlock = 0x701B3000;  // r13 of the thread that runs the game's ticks
        constexpr uint32_t kSeedSlot = 700;                // thread-local slot: pointer to the seed
        if (ctx.r13.u32 != kMainThreadBlock)
            return;
        const uint32_t slots = h3::native::objects::Load32(ctx.r13.u32);
        const uint32_t seedAt = slots != 0 ? h3::native::objects::Load32(slots + kSeedSlot) : 0;
        if (seedAt == 0)
            return;
        // The newest changes only: the older ones are overwritten, round and round
        struct Change { uint32_t seed, function, lr; };
        static Change changes[600];
        static uint64_t count = 0;
        static uint32_t last = 0;
        const uint32_t seed = h3::native::objects::Load32(seedAt);
        if (seed != last)
            changes[count++ % std::size(changes)] = { seed, function, uint32_t(ctx.lr) };
        last = seed;
        if (function != asked)
            return;
        fprintf(stderr, "[seed] %08X called (lr %08X r3 %08X r5 %08X) level time %u, %llu changes so far, seed %08X\n",
                function, uint32_t(ctx.lr), ctx.r3.u32, ctx.r5.u32, h3::debug::CurrentLevelTime(),
                (unsigned long long)count, seed);
        const uint64_t kept = std::min<uint64_t>(count, std::size(changes));
        for (uint64_t i = count - kept; i < count; i++)
        {
            const Change& change = changes[i % std::size(changes)];
            fprintf(stderr, "[seed]   %08X seen by %08X lr %08X\n", change.seed, change.function, change.lr);
        }
    }
}

// The prologue's entry: the function's address (parsed from its name once),
// and its registers if this exact call isn't recorded yet.
extern "C" void h3RecordCall(uint32_t* address, const char* name, const void* context)
{
    using namespace h3::debug;
    if (*address == 0)
    {
        // __imp__sub_<address>; functions with other names (_xstart, the
        // register save helpers) get 1, which no replacement has.
        const char* sub = strstr(name, "sub_");
        uint32_t parsed = sub ? uint32_t(strtoul(sub + 4, nullptr, 16)) : 0;
        *address = parsed ? parsed : 1;
    }
    static const bool logSeed = std::getenv("H3_LOG_SEED") != nullptr;
    if (logSeed)
        LogSeed(*address, *static_cast<const PPCContext*>(context));
    Recorder* r = GetRecorder();
    if (!r)
        return;
    // What the function was given: its registers
    CallRecord record{};
    record.address = *address;
    Capture(*static_cast<const PPCContext*>(context), record);
    // The same function with the same values is only recorded once, and each function only so many
    // times
    uint64_t key = CallKey(record);
    // Several threads call functions at the same time: one after the other
    std::lock_guard lock(r->mutex);
    if (!g_h3RecordCallsOpen.load(std::memory_order_relaxed))
        return;
    uint32_t& count = r->perFunction[record.address];
    if (count >= MaxCallsPerFunction() || !r->seen.insert(key).second)
        return;
    count++;
    record.tick = r->windowTick;
    r->calls.push_back(record);
}

namespace h3::debug
{
    namespace
    {
        // ---- Replay ------------------------------------------------------

        // Loads a snapshot: the guest memory it holds, the rest zero.
        bool LoadSnapshot(const std::filesystem::path& path)
        {
            int in = open(path.c_str(), O_RDONLY);
            if (in < 0)
                return false;
            // Most of the file is empty: jump from one part with something in it to the next
            off_t end = lseek(in, 0, SEEK_END);
            for (off_t data = lseek(in, 0, SEEK_DATA); data >= 0 && data < end;)
            {
                off_t hole = lseek(in, data, SEEK_HOLE);
                if (hole < 0)
                    hole = end;
                if (pread(in, g_base + data, size_t(hole - data), data) != ssize_t(hole - data))
                {
                    close(in);
                    return false;
                }
                data = lseek(in, hole, SEEK_DATA);
            }
            close(in);
            // This build's functions in the lookup table (indirect calls).
            memset(g_base + kTableStart, 0, size_t(kTableEnd - kTableStart));
            for (PPCFuncMapping* mapping = PPCFuncMappings; mapping->host; mapping++)
                PPC_LOOKUP_FUNC(g_base, mapping->guest) = mapping->host;
            return true;
        }

        std::vector<CallRecord> LoadCalls(const std::filesystem::path& path)
        {
            std::vector<CallRecord> calls;
            FILE* file = fopen(path.c_str(), "rb");
            if (!file)
                return calls;
            char magic[8];
            // The first 8 bytes say that it is one of our files
            if (fread(magic, 1, 8, file) == 8 && memcmp(magic, kMemoryMagic, 8) == 0)
            {
                CallRecord record;
                while (fread(&record, sizeof(record), 1, file) == 1)
                    calls.push_back(record);
            }
            fclose(file);
            return calls;
        }

        PPCFunc* HostFunction(uint32_t address)
        {
            // Which function of our program belongs to this address?
            for (PPCFuncMapping* mapping = PPCFuncMappings; mapping->host; mapping++)
                if (mapping->guest == address)
                    return mapping->host;
            return nullptr;
        }

        // How much memory this process really uses now, in pages. 0 when Linux doesn't say. Only uses functions
        // that are allowed while a signal is handled
        uint64_t ResidentPages()
        {
            int file = open("/proc/self/statm", O_RDONLY);
            if (file < 0)
                return 0;
            char text[128];
            ssize_t length = read(file, text, sizeof(text));
            close(file);
            // The file has several numbers; the second one is it
            uint64_t pages = 0;
            int spaces = 0;
            for (ssize_t i = 0; i < length && spaces < 2; i++)
            {
                if (text[i] == ' ')
                    spaces++;
                else if (spaces == 1)
                    pages = pages * 10 + uint64_t(text[i] - '0');
            }
            return pages;
        }

        constexpr int kExitMemory = 4;  // a child's answer for "it used too much memory"
        uint64_t g_mostPages;  // a child that uses more than this is ended

        // Ends this process when it uses "bytes" more memory than it does now. A limit of Linux (setrlimit) doesn't
        // help: the game's 4 GB of addresses are already ours, and only take memory once something is written there
        void EndWhenMemoryGrows(uint64_t bytes)
        {
            g_mostPages = ResidentPages() + bytes / uint64_t(sysconf(_SC_PAGESIZE));
            // Look every 20 thousandths of a second that the process works
            signal(SIGPROF, [](int) {
                if (ResidentPages() > g_mostPages)
                    _exit(kExitMemory);
            });
            itimerval every{ { 0, 20000 }, { 0, 20000 } };
            setitimer(ITIMER_PROF, &every, nullptr);
        }

        // Totals per replacement over all snapshots.
        struct Totals
        {
            uint64_t recorded = 0;  // calls replayed
            uint64_t calls = 0, differed = 0;  // of them, answered natively (not nullopt) and compared
            bool hung = false, crashed = false;
            uint32_t originalCrashed = 0;  // and where it alone crashes too
            uint32_t full = 0;  // snapshots whose calls needed too much memory to be compared
            uint32_t originalHung = 0;  // snapshots where the original alone hangs too
        };

        // A pipe message from a child: calls checked and differences.
        struct ChildResult
        {
            uint32_t calls, differed;
        };
    }

    int ReplayCalls(const std::filesystem::path& directory, const std::string& only)
    {
        // From now on each of our versions is compared with its original
        setenv("H3_CHECK_NATIVE", "1", 1);
        const std::vector<native::Replacement>& replacements = native::Replacements();
        // Has somebody asked only for certain functions? By their names or addresses
        auto wanted = [&](const native::Replacement& r) {
            if (only.empty())
                return true;
            char hex[16];
            snprintf(hex, sizeof(hex), "%08X", r.address);
            std::string list = "," + only + ",";
            return list.find("," + std::string(r.name) + ",") != std::string::npos ||
                   list.find("," + std::string(hex) + ",") != std::string::npos;
        };

        // All copies of the memory in that folder
        std::vector<std::filesystem::path> snapshots;
        for (const auto& entry : std::filesystem::directory_iterator(directory))
            if (entry.path().extension() == ".mem")
                snapshots.push_back(entry.path());
        std::sort(snapshots.begin(), snapshots.end());
        if (snapshots.empty())
        {
            fprintf(stderr, "[replay] no snapshots (tick_*.mem) in %s\n", directory.string().c_str());
            return 1;
        }

        std::unordered_map<uint32_t, Totals> totals;
        auto start = std::chrono::steady_clock::now();
        // One after the other: which calls were recorded with it, sorted by function
        for (const auto& snapshot : snapshots)
        {
            std::vector<CallRecord> calls = LoadCalls(std::filesystem::path(snapshot).replace_extension(".calls"));
            std::unordered_map<uint32_t, std::vector<const CallRecord*>> byFunction;
            for (const CallRecord& call : calls)
                byFunction[call.address].push_back(&call);
            bool any = false;
            for (const native::Replacement& r : replacements)
                any |= wanted(r) && byFunction.count(r.address);
            if (!any)
                continue;
            // Put the memory back to how it was
            if (!LoadSnapshot(snapshot))
            {
                fprintf(stderr, "[replay] couldn't load %s\n", snapshot.string().c_str());
                return 1;
            }
            native::tags::OnTagsLoaded();
            // Then try each function that we have rewritten, and that was called here
            for (const native::Replacement& r : replacements)
            {
                auto found = byFunction.find(r.address);
                if (!wanted(r) || found == byFunction.end())
                    continue;
                PPCFunc* function = HostFunction(r.address);
                if (!function)
                    continue;
                // Runs every recorded call in a child (stores and hangs stay
                // contained); originalOnly runs the originals alone.
                struct Outcome { bool ok; ChildResult result; bool hung; bool full; };
                auto runChild = [&](bool originalOnly) -> Outcome {
                int fds[2];
                if (pipe(fds) != 0)
                    return { false, { 0, 0 }, false, false };
                fflush(stdout);
                fflush(stderr);
                pid_t child = fork();
                if (child == 0)
                {
                    close(fds[0]);
                    // Physical memory is mapped shared: without this the
                    // child's stores (the original deleting objects, say)
                    // reached the parent and the replacements replayed after
                    // it on this snapshot (Batch 40: 8236D598 declined on
                    // covenant once 8231CF08 had run).
                    if (!IsolatePhysicalMemory())
                        _exit(3);
                    native::ForceOriginal() = originalOnly;
                    if (!getenv("H3_NO_MISSED_STORES"))
                        native::EnableMissedStores();
                    // Calls take microseconds; a hang (often the original on
                    // stale wide-window state) costs this twice.
                    const char* limit = getenv("H3_REPLAY_SECONDS");
                    alarm(limit ? unsigned(atoi(limit)) : 10);
                    // A function that never ends can also fill the computer's memory before the alarm
                    // rings: with what it writes, and with the notes about that. Then Linux would end the
                    // whole replay, not only this child. So the child ends itself at 1 GB more than now
                    // (H3_REPLAY_MEMORY_MB: another number)
                    const char* most = getenv("H3_REPLAY_MEMORY_MB");
                    EndWhenMemoryGrows((most ? uint64_t(atoi(most)) : 1024) << 20);
                    // And no picture of its memory (a "core dump") when it crashes: some are expected to, and
                    // writing one takes seconds. To Linux the odd size 1 means "none"
                    rlimit noDump{ 1, 1 };
                    setrlimit(RLIMIT_CORE, &noDump);
                    for (const CallRecord* call : found->second)
                    {
                        alignas(0x40) PPCContext ctx{};
                        Restore(*call, ctx);
                        // A zeroed csr makes enableFlushMode() write MXCSR with every
                        // exception unmasked (SIGFPE on the next inexact op): seed it
                        // from the host, as a guest thread's context is.
                        // Call it. The check inside compares it with the original
                        ctx.fpscr.csr = ctx.fpscr.getcsr();
                        function(ctx, g_base);
                    }
                    // We are in a child process: tell the parent how it went, and end
                    ChildResult result{ 0, 0 };
                    std::lock_guard lock(native::NativeCheck::ListMutex());
                    for (const native::NativeCheck* check : native::NativeCheck::List())
                        if (strcmp(check->Name(), r.name) == 0)
                        {
                            result.calls += check->Calls();
                            result.differed += check->Differed();
                        }
                    write(fds[1], &result, sizeof(result));
                    fflush(stderr);
                    _exit(0);
                }
                // The parent: wait for the result. A child that hangs is ended by its alarm
                close(fds[1]);
                ChildResult result{ 0, 0 };
                ssize_t got = read(fds[0], &result, sizeof(result));
                close(fds[0]);
                int status = 0;
                waitpid(child, &status, 0);
                bool hung = WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM;
                bool full = WIFEXITED(status) && WEXITSTATUS(status) == kExitMemory;
                return { got == ssize_t(sizeof(result)), result, hung, full };
                };
                // The result of this child: add it to those of the function's other copies of the
                // memory
                Outcome outcome = runChild(false);
                Totals& t = totals[r.address];
                t.recorded += found->second.size();
                if (outcome.ok)
                {
                    t.calls += outcome.result.calls;
                    t.differed += outcome.result.differed;
                }
                else if (outcome.hung)
                {
                    // A hang the original has too comes from the snapshot,
                    // not the replacement: a wide window (H3_RECORD_WINDOW)
                    // replays later ticks' calls on its first tick's memory,
                    // which can be inconsistent for them (a stale actor's
                    // character loop never ending). Not a failure; this
                    // snapshot's calls just aren't compared.
                    Outcome original = runChild(true);
                    if (!original.ok && original.hung)
                        t.originalHung++;
                    else
                        t.hung = true;
                }
                else if (outcome.full)
                    // It needed too much memory. That says nothing about right or wrong
                    t.full++;
                else
                {
                    // Or the original crashes too: recordings don't hold
                    // arguments on the stack.
                    if (!runChild(true).ok)
                        t.originalCrashed++;
                    else
                        t.crashed = true;
                }
            }
        }

        // At the end: one line for each function
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        int failed = 0;
        for (const native::Replacement& r : replacements)
        {
            if (!wanted(r))
                continue;
            auto found = totals.find(r.address);
            if (found == totals.end())
            {
                printf("  %-48s no recorded calls\n", r.name);
                continue;
            }
            const Totals& t = found->second;
            // A call the native body declines (nullopt) runs the original
            // and isn't compared: "fell back". All of them falling back
            // means the replacement never answered, so it isn't verified.
            const char* verdict = t.hung      ? "HUNG"
                : t.crashed                   ? "CRASHED"
                : t.differed                  ? "DIFFERS"
                : t.calls == 0                ? "ALL FELL BACK (unverified)"
                                              : "ok";
            printf("  %-48s %6llu calls, %llu differed  %s", r.name, (unsigned long long)t.calls,
                (unsigned long long)t.differed, verdict);
            if (t.recorded > t.calls && !t.originalHung && !t.originalCrashed && !t.full)
                printf(" (%llu fell back)", (unsigned long long)(t.recorded - t.calls));
            if (t.originalHung)
                printf(" (original hangs on %u snapshot(s): stale state, not compared)", t.originalHung);
            if (t.originalCrashed)
                printf(" (original crashes on %u snapshot(s): not compared)", t.originalCrashed);
            if (t.full)
                printf(" (too much memory on %u snapshot(s): not compared)", t.full);
            printf("\n");
            failed += t.hung || t.crashed || t.differed;
        }
        printf("[replay] %zu snapshots, %.1f s; %d replacement(s) failed\n", snapshots.size(), seconds, failed);
        return failed ? 1 : 0;
    }

    namespace
    {
        // ---- Changed inputs ----------------------------------------------

        // One value that the original has read, and the line of generated code that did
        struct Load
        {
            uint32_t address, size, line;
        };

        // Shared between the test and its child processes: what the original has read, and how the check went
        struct FuzzShared
        {
            uint32_t count;
            uint32_t calls, differed;
            Load loads[4096];
        };
        FuzzShared* g_fuzz = nullptr;
        uint32_t g_fuzzAddress = 0;  // the function that is tested: only its own reads count

        // One change of the input: a value in memory (size 1, 2 or 4), or a register (size 0: whole number, address is its
        // number; size 100: real number)
        struct Change
        {
            uint32_t address, size;
            uint64_t before, after;
            uint32_t line;
        };

        // An input: a recorded call with changes, and what the original reads then
        struct FuzzCase
        {
            const CallRecord* call;
            std::vector<Change> changes;
            std::vector<Load> loads;
        };

        // Small random numbers, always the same ones for the same seed
        struct FuzzRandom
        {
            uint64_t state;
            uint32_t operator()(uint32_t below)
            {
                state ^= state << 13;
                state ^= state >> 7;
                state ^= state << 17;
                return below ? uint32_t((state >> 20) % below) : 0;
            }
        };

        uint32_t ReadGuest(uint32_t address, uint32_t size)
        {
            if (size == 1)
                return GuestRef<uint8_t>(address);
            if (size == 2)
                return GuestRef<uint16_t>(address);
            return GuestRef<uint32_t>(address);
        }

        // Another value, of the kind that makes a function go another way: none, one, all bits, one more or less, one bit
        // turned round. For what looks like a real number also other real numbers
        uint32_t OtherValue(uint32_t before, uint32_t size, FuzzRandom& random)
        {
            uint32_t exponent = (before >> 23) & 0xFF;
            // It looks like the address of something: another one would only point at nonsense. None at all is a
            // real case
            if (size == 4 && before % 4 == 0 && ((before >= 0x70000000 && before < 0x73000000) ||
                (before >= 0x82000000 && before < 0x84000000) || (before >= 0xA0000000 && before < 0xC0000000)))
                return random(3) ? before : 0;
            if (size == 4 && ((exponent > 100 && exponent < 150) || (before == 0 && random(4) == 0)))
            {
                float value;
                memcpy(&value, &before, 4);
                const float others[] = { 0.0f, 1.0f, -1.0f, -value, value * 2, value * 0.5f, value + 1, value - 1, 0.5f, 100.0f };
                float other = others[random(10)];
                memcpy(&before, &other, 4);
                return before;
            }
            switch (random(9))
            {
            case 0: return 0;
            case 1: return 1;
            case 2: return 0xFFFFFFFF;
            case 3: return before + 1;
            case 4: return before - 1;
            case 5: return 2 + random(7);
            default: return before ^ (1u << random(random(2) ? 4 : size * 8));
            }
        }

        // How one try went
        enum class Try { Same, Differs, FellBack, Crashed, Hung };

        // Runs a call with changed inputs in a child process. Its result and what the original has read are in
        // g_fuzz afterwards
        Try RunFuzzCase(PPCFunc* function, const char* name, const FuzzCase& test, bool originalOnly, bool quiet)
        {
            g_fuzz->count = g_fuzz->calls = g_fuzz->differed = 0;
            fflush(stdout);
            fflush(stderr);
            pid_t child = fork();
            if (child == 0)
            {
                if (!IsolatePhysicalMemory())
                    _exit(3);
                if (quiet)
                    dup2(open("/dev/null", O_WRONLY), 2);
                // It ends itself when it takes too long, or too much memory
                itimerval limit{ { 0, 0 }, { 1, 0 } };
                setitimer(ITIMER_REAL, &limit, nullptr);
                EndWhenMemoryGrows(512ull << 20);
                rlimit noDump{ 1, 1 };
                setrlimit(RLIMIT_CORE, &noDump);
                // Change the inputs
                CallRecord call = *test.call;
                for (const Change& c : test.changes)
                {
                    if (c.size == 0)
                        call.r[c.address] = c.after;
                    else if (c.size == 100)
                        call.f[c.address] = c.after;
                    else if (c.size == 1)
                        GuestRef<uint8_t>(c.address) = uint8_t(c.after);
                    else if (c.size == 2)
                        GuestRef<uint16_t>(c.address) = uint16_t(c.after);
                    else
                        GuestRef<uint32_t>(c.address) = uint32_t(c.after);
                }
                // Our copies of the level's definitions were made before these changes: make them again when they are used
                native::tags::OnTagsUnloaded();
                native::ForceOriginal() = originalOnly;
                native::EnableMissedStores();
                g_h3LogLoads = true;
                alignas(0x40) PPCContext ctx{};
                Restore(call, ctx);
                ctx.fpscr.csr = ctx.fpscr.getcsr();
                function(ctx, g_base);
                for (const native::NativeCheck* check : native::NativeCheck::List())
                    if (strcmp(check->Name(), name) == 0)
                    {
                        g_fuzz->calls += uint32_t(check->Calls());
                        g_fuzz->differed += uint32_t(check->Differed());
                    }
                fflush(stderr);
                _exit(0);
            }
            int status = 0;
            waitpid(child, &status, 0);
            if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM)
                return Try::Hung;
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
                return Try::Crashed;
            return g_fuzz->differed ? Try::Differs : g_fuzz->calls ? Try::Same : Try::FellBack;
        }
    }

    // Finds functions of the original game that use memory on the stack before anything is written there. What is there
    // is left over from other functions, so it is different with ours, and a film can go another way though both
    // versions are right. Each recorded call runs twice, both times the original, with other bytes below the stack
    // pointer. The results have to be the same
    int CheckStackReads(const std::filesystem::path& directory, const std::string& only)
    {
        native::ForceOriginal() = true;
        std::vector<std::filesystem::path> snapshots;
        for (const auto& entry : std::filesystem::directory_iterator(directory))
            if (entry.path().extension() == ".mem")
                snapshots.push_back(entry.path());
        std::sort(snapshots.begin(), snapshots.end());
        const char* text = getenv("H3_FUZZ_SNAPSHOTS");
        if (size_t most = text ? size_t(atoi(text)) : 1; most && most < snapshots.size())
            snapshots.erase(snapshots.begin(), snapshots.end() - ptrdiff_t(most));
        int found = 0;
        for (const auto& snapshot : snapshots)
        {
            std::vector<CallRecord> calls = LoadCalls(std::filesystem::path(snapshot).replace_extension(".calls"));
            std::unordered_map<uint32_t, std::vector<const CallRecord*>> byFunction;
            for (const CallRecord& call : calls)
                byFunction[call.address].push_back(&call);
            if (!LoadSnapshot(snapshot))
                return 1;
            for (const auto& [address, all] : byFunction)
            {
                char name[16];
                snprintf(name, sizeof(name), "%08X", address);
                if (!only.empty() && ("," + only + ",").find("," + std::string(name) + ",") == std::string::npos)
                    continue;
                PPCFunc* function = HostFunction(address);
                if (!function)
                    continue;
                const size_t count = std::min<size_t>(all.size(), 6);
                for (size_t i = 0; i < count; i++)
                {
                    const CallRecord* call = all[i * all.size() / count];
                    fflush(stdout);
                    fflush(stderr);
                    pid_t child = fork();
                    if (child == 0)
                    {
                        if (!IsolatePhysicalMemory())
                            _exit(3);
                        itimerval limit{ { 0, 0 }, { 1, 0 } };
                        setitimer(ITIMER_REAL, &limit, nullptr);
                        EndWhenMemoryGrows(512ull << 20);
                        rlimit noDump{ 1, 1 };
                        setrlimit(RLIMIT_CORE, &noDump);
                        native::EnableMissedStores();
                        const uint32_t stack = uint32_t(call->r[1]);
                        // 16 KB below the stack pointer, all with this byte
                        auto run = [&](uint8_t fill) {
                            memset(g_base + stack - 0x4000, fill, 0x4000);
                            alignas(0x40) PPCContext ctx{};
                            Restore(*call, ctx);
                            ctx.fpscr.csr = ctx.fpscr.getcsr();
                            function(ctx, g_base);
                        };
                        native::BeginBody();
                        run(0x00);
                        native::EndBody(stack);
                        native::BeginOriginal();
                        run(0x5B);
                        bool same = native::EndOriginal(name, stack, nullptr, nullptr);
                        fflush(stderr);
                        _exit(same ? 0 : 5);
                    }
                    int status = 0;
                    waitpid(child, &status, 0);
                    // 5: different. A crash or a hang says nothing here
                    if (!WIFEXITED(status) || WEXITSTATUS(status) != 5)
                        continue;
                    printf("%s %s\n", name, snapshot.stem().string().c_str());
                    fflush(stdout);
                    found++;
                    break;
                }
            }
        }
        return found ? 1 : 0;
    }

    int FuzzCalls(const std::filesystem::path& directory, const std::string& only)
    {
        setenv("H3_CHECK_NATIVE", "1", 1);
        if (EnvFlag("H3_FUZZ_STACK"))
            return CheckStackReads(directory, only);
        const char* text = getenv("H3_FUZZ_TRIES");
        const uint32_t tries = text ? uint32_t(atoi(text)) : 60;
        text = getenv("H3_FUZZ_SEED");
        const uint64_t seed = text ? strtoull(text, nullptr, 10) : 1;
        g_fuzz = static_cast<FuzzShared*>(mmap(nullptr, sizeof(FuzzShared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));

        std::vector<std::filesystem::path> snapshots;
        for (const auto& entry : std::filesystem::directory_iterator(directory))
            if (entry.path().extension() == ".mem")
                snapshots.push_back(entry.path());
        std::sort(snapshots.begin(), snapshots.end());
        // H3_FUZZ_SNAPSHOTS: only so many of them, spread over the film
        text = getenv("H3_FUZZ_SNAPSHOTS");
        if (size_t most = text ? size_t(atoi(text)) : 0; most && most < snapshots.size())
        {
            std::vector<std::filesystem::path> some;
            for (size_t i = 0; i < most; i++)
                some.push_back(snapshots[(i * 2 + 1) * snapshots.size() / (most * 2)]);
            snapshots = some;
        }
        int found = 0;
        for (const auto& snapshot : snapshots)
        {
            std::vector<CallRecord> calls = LoadCalls(std::filesystem::path(snapshot).replace_extension(".calls"));
            std::unordered_map<uint32_t, std::vector<const CallRecord*>> byFunction;
            for (const CallRecord& call : calls)
                byFunction[call.address].push_back(&call);
            if (!LoadSnapshot(snapshot))
                return 1;
            native::tags::OnTagsLoaded();
            for (const native::Replacement& r : native::Replacements())
            {
                char hex[16];
                snprintf(hex, sizeof(hex), "%08X", r.address);
                std::string list = "," + only + ",";
                if (!only.empty() && list.find("," + std::string(r.name) + ",") == std::string::npos &&
                    list.find("," + std::string(hex) + ",") == std::string::npos)
                    continue;
                auto recorded = byFunction.find(r.address);
                PPCFunc* function = HostFunction(r.address);
                if (!function)
                    continue;
                // H3_FUZZ_BORROW=1: a function that wasn't called in this tick gets the arguments of other functions'
                // calls. Most fit badly, but many functions take the same things, such as an actor and its state
                static const bool borrow = EnvFlag("H3_FUZZ_BORROW");
                if (borrow ? recorded != byFunction.end() || calls.empty() : recorded == byFunction.end())
                    continue;
                g_fuzzAddress = r.address;
                FuzzRandom random{ (seed * 0x9E3779B97F4A7C15ull) ^ r.address };
                std::vector<FuzzCase> cases;
                std::unordered_set<uint32_t> lines;  // the parts of the original that have run
                uint32_t same = 0, differs = 0, fellBack = 0, crashed = 0, bothFail = 0, first = 0;
                std::string firstChange;
                // An input that brings the original to a new place is kept, to be changed further
                auto keep = [&](FuzzCase& test) {
                    bool isNew = cases.empty();
                    test.loads.assign(g_fuzz->loads, g_fuzz->loads + std::min<uint32_t>(g_fuzz->count, 4096));
                    for (const Load& load : test.loads)
                        isNew |= lines.insert(load.line).second;
                    std::erase_if(test.loads, [](const Load& load) { return load.size == 0; });  // the stores
                    if (isNew)
                        cases.push_back(test);
                };
                // First some of the recorded calls as they are
                if (borrow)
                {
                    // Only calls that work and reach something new are of use; the others were given nonsense
                    for (uint32_t i = 0; i < 400 && cases.size() < 12; i++)
                    {
                        FuzzCase test{ &calls[random(uint32_t(calls.size()))], {}, {} };
                        if (RunFuzzCase(function, r.name, test, false, true) == Try::Same)
                            keep(test);
                    }
                }
                static const std::vector<const CallRecord*> none;
                const auto& all = borrow ? none : recorded->second;
                for (size_t i = 0; i < std::min<size_t>(all.size(), 6); i++)
                {
                    FuzzCase test{ all[i * all.size() / std::min<size_t>(all.size(), 6)], {}, {} };
                    Try result = RunFuzzCase(function, r.name, test, false, true);
                    if (result == Try::Same || result == Try::FellBack)
                        keep(test);
                }
                first = uint32_t(lines.size());
                for (uint32_t t = 0; t < tries && !cases.empty() && differs + crashed < 3; t++)
                {
                    // Take one that worked, and change one or two things more
                    FuzzCase test = cases[random(uint32_t(cases.size()))];
                    // What an argument on the stack points to isn't in the recordings: they hold the memory from the
                    // beginning of the tick, so leftovers are there. Put ordinary real numbers there (a vector, a matrix...)
                    for (uint32_t number = 3; number <= 10 && random(2); number++)
                    {
                        const uint32_t at = uint32_t(test.call->r[number]), stack = uint32_t(test.call->r[1]);
                        if (at % 4 != 0 || at < stack || at >= stack + 0x4000)
                            continue;
                        const uint32_t words = random(2) ? 4 : 16;
                        for (uint32_t i = 0; i < words; i++)
                        {
                            const float value = float(int32_t(random(2001)) - 1000) / (random(4) ? 1000.0f : 10.0f);
                            uint32_t bits;
                            memcpy(&bits, &value, 4);
                            test.changes.push_back({ at + i * 4, 4, ReadGuest(at + i * 4, 4), bits, 0 });
                        }
                    }
                    for (uint32_t more = 1 + (random(4) == 0); more; more--)
                    {
                        if (test.loads.empty() || random(6) == 0)
                        {
                            bool real = random(4) == 0;
                            uint32_t number = real ? 1 + random(4) : 3 + random(6);
                            uint64_t before = real ? test.call->f[number] : test.call->r[number];
                            uint64_t after;
                            if (real)
                            {
                                double value;
                                memcpy(&value, &before, 8);
                                float single = float(value);
                                uint32_t bits;
                                memcpy(&bits, &single, 4);
                                bits = OtherValue(bits, 4, random);
                                memcpy(&single, &bits, 4);
                                value = single;
                                memcpy(&after, &value, 8);
                            }
                            else
                                after = OtherValue(uint32_t(before), 4, random);
                            test.changes.push_back({ number, real ? 100u : 0u, before, after, 0 });
                            continue;
                        }
                        Load load = test.loads[random(uint32_t(test.loads.size()))];
                        uint32_t stack = uint32_t(test.call->r[1]);
                        // Not the function's own part of the stack: it writes that itself
                        // Nor the program's constants: ours may have them built in
                        bool constant = load.address >= 0x82000000 && load.address < 0x82080000;
                        if (constant || load.address < 0x10000 || load.address >= 0xC0000000 || (load.address < stack && load.address >= stack - 0x40000))
                            continue;
                        if (load.size == 8)
                        {
                            load.size = 4;
                            load.address += 4 * random(2);
                        }
                        uint32_t before = ReadGuest(load.address, load.size);
                        for (const Change& c : test.changes)
                            if (c.address == load.address && c.size == load.size)
                                before = uint32_t(c.after);
                        test.changes.push_back({ load.address, load.size, before, OtherValue(before, load.size, random), load.line });
                    }
                    // Nothing has really changed
                    std::erase_if(test.changes, [](const Change& c) { return c.before == c.after; });
                    if (test.changes.empty())
                        continue;
                    Try result = RunFuzzCase(function, r.name, test, false, true);
                    if (result == Try::Same || result == Try::FellBack)
                    {
                        (result == Try::Same ? same : fellBack)++;
                        keep(test);
                        continue;
                    }
                    if (result != Try::Differs)
                    {
                        // Does the original fail with that input, too? Then it says nothing
                        Try original = RunFuzzCase(function, r.name, test, true, true);
                        if (original == Try::Crashed || original == Try::Hung)
                        {
                            bothFail++;
                            continue;
                        }
                    }
                    // Leave out the changes that aren't needed for it
                    for (size_t i = test.changes.size(); i-- > 0;)
                    {
                        FuzzCase fewer = test;
                        fewer.changes.erase(fewer.changes.begin() + ptrdiff_t(i));
                        if (RunFuzzCase(function, r.name, fewer, false, true) == result)
                            test = fewer;
                    }
                    (result == Try::Differs ? differs : crashed)++;
                    fprintf(stderr, "[fuzz] %s %08X %s %s call %zu:", r.name, r.address, result == Try::Differs ? "DIFFERS" :
                        result == Try::Hung ? "HANGS" : "CRASHES", snapshot.stem().string().c_str(), size_t(test.call - calls.data()));
                    for (const Change& c : test.changes)
                    {
                        if (c.size == 0 || c.size == 100)
                            fprintf(stderr, " %c%u %llX->%llX", c.size ? 'f' : 'r', c.address, (unsigned long long)c.before, (unsigned long long)c.after);
                        else
                            fprintf(stderr, " [%08X]%u %X->%X (line %u)", c.address, c.size, uint32_t(c.before), uint32_t(c.after), c.line);
                    }
                    fprintf(stderr, "\n");
                    // Once more, now with the check's own message
                    if (result == Try::Differs)
                        RunFuzzCase(function, r.name, test, false, false);
                }
                printf("%-48s %08X %4u same %2u differ %2u crash %4u fell back %4u both fail, parts %u -> %zu\n", r.name, r.address,
                    same, differs, crashed, fellBack, bothFail, first, lines.size());
                fflush(stdout);
                found += differs + crashed;
            }
        }
        return found ? 1 : 0;
    }
}

// The game's code has read a value (H3RecompLib/debug/log_loads.h)
extern "C" void h3LogLoad(const char* function, uint32_t address, uint32_t size, uint32_t line)
{
    using namespace h3::debug;
    // Only what the tested function reads itself. Its name has the address in it
    static const char* lastName = nullptr;
    static bool lastWanted = false;
    if (function != lastName)
    {
        const char* sub = strstr(function, "sub_");
        lastName = function;
        lastWanted = sub && uint32_t(strtoul(sub + 4, nullptr, 16)) == g_fuzzAddress;
    }
    // Four reads of each line are enough: it may be a loop
    static uint8_t seen[65536];
    if (!lastWanted || !g_fuzz || g_fuzz->count >= 4096 || seen[line & 0xFFFF] >= 4)
        return;
    seen[line & 0xFFFF]++;
    g_fuzz->loads[g_fuzz->count++] = { address, size, line };
}

#else

namespace h3::debug
{
    void OnRecordTick(uint32_t) {}

    int ReplayCalls(const std::filesystem::path&, const std::string&)
    {
        fprintf(stderr, "[replay] call replay needs Linux\n");
        return 1;
    }

    int FuzzCalls(const std::filesystem::path&, const std::string&)
    {
        fprintf(stderr, "[fuzz] this test needs Linux\n");
        return 1;
    }
}

extern "C" void h3RecordCall(uint32_t*, const char*, const void*) {}
extern "C" void h3LogLoad(const char*, uint32_t, uint32_t, uint32_t) {}

#endif
