// H3_LIVE_CHECK=<file>, together with H3_CHECK_NATIVE=1: compares our versions of the game's functions with the originals
// while the game runs, and writes into the file which ones differ. So one start of a level finds all faulty functions
// that it uses. (Linux only.)
//
// For each call that is compared:
//
//   1. All other threads stop for a moment. Our version runs. Then everything that it changed in the game's memory is
//      noted, and put back as it was. The other threads go on. (Otherwise we would also put back what they have written)
//   2. The original runs, and the game goes on with what it did. While it runs, the functions that it calls are
//      compared in the same way.
//   3. Every byte that one of them has changed must have the same value for both.
//
// So the game always goes on as with the originals, and one faulty function can't spoil what the next one gets.
//
// How it finds what has changed: Linux keeps a mark for each page (4 KB of memory) that was written to, and gives the
// list of them in 0.4 ms (PAGEMAP_SCAN). A second copy of the game's memory, g_shadow, says what was in them before.
//
// What can't be compared: functions that ask the console for something (open a file, start a thread, draw): doing that
// twice isn't the same as doing it once. H3_LIVE_CHECK_CONSOLE=<file> names them, one per line:
//
//   =name   asks the console itself
//   ?name   could reach such a function. Its first call runs as the original only, to see whether it does
//   name    does reach one: never compared. (The functions that it calls are)
//   +name   didn't when it ran: is compared
//
// The last two are added to the file while the game runs, so that the next run knows more from the start.
//
//   H3_LIVE_CHECK_THREAD=<n>   which thread is compared: they are numbered in the order in which they first call a
//                              function of ours. 0 only starts the program, 1 is the game's main thread (the default).
//                              All others run the originals
//
//   H3_LIVE_CHECK_ONLY=<file>  compare only the functions that this file names, and keep the other threads standing while
//                              the original runs, too
//
//   H3_LIVE_CHECK_CALLS=<n>    compare more calls: the first n of each function, half of the next n, a third of the n after that, ..
//                              Without it: the first four and then the 8th, 16th, 32nd, ..  Some faults only show in one call of a thousand
//
// Not every line is a fault: without that last file other threads change memory while the original runs. So first let it
// compare everything, and then once more only those that were different. Some functions also leave a number in r3 that
// nobody uses.

#include "live_check.h"

#include "kernel/lock_count.h"
#include "kernel/thread.h"
#include "memory.h"

// native.h has a version of UseOriginal that every file of ours may contain. The one below is for all of them: the
// linker prefers it, because it isn't "inline"
#define UseOriginal UseOriginalInline
#include "../H3Native/native.h"
#undef UseOriginal

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <linux/fs.h>
#include <linux/userfaultfd.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

namespace h3::native
{
    namespace
    {
        // What H3_ORIGINAL says about this function (native.h explains it). The answer is remembered, because this is
        // asked at every call. 65,536 places, so that our 15,000 names rarely share one
        bool NamedAsOriginal(const char* name)
        {
            const std::string& list = g_originalNames;
            if (list.empty())
                return false;
            constexpr size_t kPlaces = 65536;
            constexpr uint64_t kIsOriginal = 1ull << 63;
            static std::atomic<uint64_t> decided[kPlaces];
            const uint64_t address = reinterpret_cast<uintptr_t>(name);
            std::atomic<uint64_t>& known = decided[(address * 0x9E3779B97F4A7C15ull >> 40) % kPlaces];
            if (const uint64_t answer = known.load(std::memory_order_relaxed); (answer & ~kIsOriginal) == address)
                return (answer & kIsOriginal) != 0;
            const bool original = list == ",*," ? !KeptNativeUnderAll(name) : list.find("," + std::string(name) + ",") != std::string::npos;
            known.store(address | (original ? kIsOriginal : 0), std::memory_order_relaxed);
            return original;
        }
    }
}

#if defined(__linux__)

namespace h3::native::live
{
    namespace
    {
        constexpr uint32_t kPage = 4096;
        // The console's physical memory can be seen in three places (memory.cpp). Here each page has one address, the one in
        // the first of them
        constexpr uint32_t kPhysical = 0xA0000000, kPhysicalSize = 0x20000000;
        // What a function leaves on its own part of the stack doesn't count: this far below the stack pointer, and in the
        // place above it that belongs to the called function (missed_stores.cpp has the same numbers)
        constexpr uint32_t kStackBelow = 0x60000, kHomeStart = 16, kHomeEnd = 80;
        // How many different places a line in the file names
        constexpr uint32_t kShown = 60;

        using Page = std::shared_ptr<uint8_t[]>;

        // What is known about one of our functions
        struct Function
        {
            const char* name;
            uint32_t calls = 0;
            bool asksConsole = false;  // it, or something that it calls
            bool isConsole = false;    // it does so itself, or in functions that aren't ours
            bool isUnsure = false;     // it could: not compared before it has run once without
            bool isWanted = true;      // H3_LIVE_CHECK_ONLY names it, or there is no such list
        };

        // A function that hasn't returned yet. "frame" is where it is on the PC's stack: a call that comes later and lies at the
        // same height or higher up means that this one is over
        struct Running
        {
            Function* function;
            uintptr_t frame;
            bool askedConsole = false;
        };

        // A comparison that is going on
        struct Comparison
        {
            Function* function;
            uintptr_t frame;
            std::unordered_map<uint32_t, Page> before;                // pages that have changed since it began: what was in them
            std::vector<std::pair<uint32_t, uint8_t>> ours;           // the bytes that our version has changed
            bool askedConsole = false;                                // then it doesn't say much
            bool bodyIsDone = false;                                  // our version has run
        };

        uint8_t* g_shadow = nullptr;  // the second copy of the game's memory
        int g_pagemap = -1;
        FILE* g_out = nullptr;
        FILE* g_consoleFile = nullptr;
        std::unordered_set<std::string> g_console, g_only;
        std::unordered_map<const char*, Function> g_functions;
        std::vector<Running> g_running;
        std::vector<Comparison> g_comparisons;
        bool g_inBody = false;        // our version runs: whatever it calls runs as the original
        Function* g_next = nullptr;   // the function that will be compared now
        uintptr_t g_nextFrame = 0;

        // The one address that we use for this page
        uint32_t OneAddress(uint64_t offset)
        {
            if (offset < kPhysical)
                return uint32_t(offset);
            if (offset >= 0xE0000000)
                return uint32_t(offset - 0xE0000000) + 0x1000 + kPhysical;
            return uint32_t(offset - kPhysical) % kPhysicalSize + kPhysical;
        }

        // Calls "each" with the address of every page that was written to since the last time
        template <typename Each>
        void ChangedPages(Each&& each)
        {
            struct Range
            {
                uint64_t start, end;
            };
            constexpr Range kRanges[] = { { 0, kPhysical }, { kPhysical, 0xC0000000 }, { 0xC0000000, 0xE0000000 }, { 0xE0000000, 0x100000000 - 0x1000 } };
            static page_region regions[4096];
            for (const Range& range : kRanges)
            {
                uint64_t at = reinterpret_cast<uint64_t>(g_base) + range.start;
                const uint64_t end = reinterpret_cast<uint64_t>(g_base) + range.end;
                while (at < end)
                {
                    pm_scan_arg scan{};
                    scan.size = sizeof(scan);
                    scan.flags = PM_SCAN_WP_MATCHING | PM_SCAN_CHECK_WPASYNC;  // and mark them as "not written" again
                    scan.start = at;
                    scan.end = end;
                    scan.vec = reinterpret_cast<uint64_t>(regions);
                    scan.vec_len = std::size(regions);
                    scan.category_mask = PAGE_IS_WRITTEN;
                    scan.category_anyof_mask = PAGE_IS_PRESENT | PAGE_IS_SWAPPED;
                    scan.return_mask = PAGE_IS_WRITTEN;
                    const long count = ioctl(g_pagemap, PAGEMAP_SCAN, &scan);
                    if (count < 0)
                    {
                        perror("[live check] PAGEMAP_SCAN");
                        _exit(1);
                    }
                    for (long i = 0; i < count; i++)
                        for (uint64_t page = regions[i].start; page < regions[i].end; page += kPage)
                            each(OneAddress(page - reinterpret_cast<uint64_t>(g_base)));
                    if (scan.walk_end <= at)
                        break;
                    at = scan.walk_end;
                }
            }
        }

        // Stopping the other threads: each gets a signal with the number of this stop, and what answers it (WaitInSignal)
        // only returns when g_stops has changed. A thread may stand still while it holds a lock of the PC that we need (the one
        // for asking the system for memory, for example), so it goes on by itself after a second
        constexpr time_t kLongestStop = 1;          // seconds
        constexpr long kLongestWait = 5'000'000;    // nanoseconds: how long we wait until they stand still
        constexpr uint32_t kThreads = 1 << 16;      // room for the numbers of threads, which may share a place
        std::atomic<uint32_t> g_stops{ 0 }, g_standing{ 0 };
        enum class Signals : uint8_t { Unknown, Taken, Blocked };
        Signals g_signals[kThreads];                // whether this thread takes our signal. Those of the graphics driver don't
        timespec g_stopBegan;

        void WaitInSignal(int, siginfo_t* info, void*)
        {
            const uint32_t stop = uint32_t(info->si_value.sival_int);
            if (g_stops.load() != stop)
                return;  // too late: that stop is over
            const int error = errno;
            ++g_standing;
            const timespec longest{ kLongestStop, 0 };
            syscall(SYS_futex, reinterpret_cast<uint32_t*>(&g_stops), FUTEX_WAIT_PRIVATE, stop, &longest, nullptr, 0);
            errno = error;
        }

        long NanosecondsSinceStop()
        {
            timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            return (now.tv_sec - g_stopBegan.tv_sec) * 1'000'000'000 + now.tv_nsec - g_stopBegan.tv_nsec;
        }

        // Does this thread block signals like ours? The system says so in a file: "SigBlk:" and 64 bits
        bool BlocksSignal(int thread, int number)
        {
            char path[64], line[256];
            snprintf(path, sizeof(path), "/proc/self/task/%d/status", thread);
            unsigned long long blocked = 0;
            if (FILE* file = fopen(path, "r"))
            {
                while (fgets(line, sizeof(line), file))
                    if (sscanf(line, "SigBlk: %llx", &blocked) == 1)
                        break;
                fclose(file);
            }
            return blocked >> (number - 1) & 1;
        }

        // True when all others stand still. One that is reading a file doesn't answer before it has finished: until then
        // the system goes on writing into the game's memory
        bool StopOthers()
        {
            static const int number = [] {
                struct sigaction action{};
                action.sa_sigaction = WaitInSignal;
                action.sa_flags = SA_RESTART | SA_SIGINFO;
                sigaction(SIGRTMIN + 5, &action, nullptr);
                return SIGRTMIN + 5;
            }();
            g_standing = 0;
            const uint32_t stop = ++g_stops;  // odd: stand still
            clock_gettime(CLOCK_MONOTONIC, &g_stopBegan);
            uint32_t asked = 0;
            const int program = getpid(), self = int(syscall(SYS_gettid));
            siginfo_t info{};
            info.si_signo = number;
            info.si_code = SI_QUEUE;
            info.si_pid = program;
            info.si_uid = getuid();
            info.si_value.sival_int = int(stop);
            if (DIR* threads = opendir("/proc/self/task"))
            {
                while (const dirent* entry = readdir(threads))
                {
                    const int thread = atoi(entry->d_name);
                    if (thread <= 0 || thread == self)
                        continue;
                    Signals& signals = g_signals[thread % kThreads];
                    if (signals == Signals::Unknown)
                        signals = BlocksSignal(thread, number) ? Signals::Blocked : Signals::Taken;
                    if (signals == Signals::Taken)
                        asked += syscall(SYS_rt_tgsigqueueinfo, program, thread, number, &info) == 0;
                }
                closedir(threads);
            }
            while (g_standing < asked && NanosecondsSinceStop() < kLongestWait)
                ;
            return g_standing >= asked;
        }

        void LetOthersGoOn()
        {
            ++g_stops;  // even: go on
            syscall(SYS_futex, reinterpret_cast<uint32_t*>(&g_stops), FUTEX_WAKE_PRIVATE, INT32_MAX, nullptr, nullptr, 0);
        }

        uint32_t g_skipped = 0;  // how often that didn't work

        // Stops them at a moment when none of them holds a lock. False if there is no such moment
        bool StopOthersWithoutLocks()
        {
            for (int attempt = 0; attempt < 20; ++attempt)
            {
                if (StopOthers() && !kernel::OthersHoldLocks())
                    return true;
                LetOthersGoOn();
                usleep(50);
            }
            ++g_skipped;
            return false;
        }

        // Brings the second copy up to date. Each comparison that is going on keeps what was in the changed pages before
        void Update()
        {
            ChangedPages([](uint32_t page) {
                uint8_t *now = g_base + page, *then = g_shadow + page;
                if (memcmp(now, then, kPage) == 0)
                    return;
                Page old;
                for (Comparison& comparison : g_comparisons)
                {
                    if (comparison.before.count(page))
                        continue;
                    if (!old)
                    {
                        old = Page(new uint8_t[kPage]);
                        memcpy(old.get(), then, kPage);
                    }
                    comparison.before.emplace(page, old);
                }
                memcpy(then, now, kPage);
            });
        }

        // Gets everything ready, at the first call. False when Linux is too old for it
        bool Start()
        {
            const char* path = EnvString("H3_LIVE_CHECK");
            if (!path || !g_base)
                return false;
            g_out = fopen(path, "w");
            setvbuf(g_out, nullptr, _IOLBF, 0);
            if (const char* console = EnvString("H3_LIVE_CHECK_CONSOLE"))
            {
                if (FILE* file = fopen(console, "r"))
                {
                    char name[256];
                    while (fscanf(file, "%255s", name) == 1)
                        g_console.insert(name);
                    fclose(file);
                }
                g_consoleFile = fopen(console, "a");
            }
            if (const char* only = EnvString("H3_LIVE_CHECK_ONLY"))
                if (FILE* file = fopen(only, "r"))
                {
                    char name[256];
                    while (fscanf(file, "%255s", name) == 1)
                        g_only.insert(name);
                    fclose(file);
                }
            g_pagemap = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
            const int marks = int(syscall(SYS_userfaultfd, O_CLOEXEC | O_NONBLOCK | UFFD_USER_MODE_ONLY));
            uffdio_api api{ UFFD_API, UFFD_FEATURE_WP_ASYNC | UFFD_FEATURE_WP_UNPOPULATED | UFFD_FEATURE_WP_HUGETLBFS_SHMEM, 0 };
            uffdio_register all{ { reinterpret_cast<uint64_t>(g_base), 0x100000000 - 0x1000 }, UFFDIO_REGISTER_MODE_WP, 0 };
            madvise(g_base, 0x100000000 - 0x1000, MADV_NOHUGEPAGE);
            if (g_pagemap < 0 || marks < 0 || ioctl(marks, UFFDIO_API, &api) != 0 || ioctl(marks, UFFDIO_REGISTER, &all) != 0)
            {
                perror("[live check] can't follow the memory");
                _exit(1);
            }
            g_shadow = static_cast<uint8_t*>(mmap(nullptr, 0x100000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
            Update();
            fprintf(stderr, "[live check] on, %zu names that ask the console\n", g_console.size());
            return true;
        }

        // Which thread is asking? They get numbers in the order of their first call. The log says how many calls each one makes
        bool IsOurThread(const char* name)
        {
            static std::atomic<int> count{ 0 };
            static const int wanted = int(EnvNumber("H3_LIVE_CHECK_THREAD", 1));
            thread_local const int number = count++;
            thread_local uint64_t calls = 0;
            if (++calls == 1 || calls == 100000 || calls == 10000000)
                fprintf(stderr, "[live check] thread %d: call %llu is %s\n", number, (unsigned long long)calls, name);
            return number == wanted;
        }

        // Adds a name to the file, for the next run
        void AddName(const char* sign, const Function& function)
        {
            if (!g_consoleFile)
                return;
            fprintf(g_consoleFile, "%s%s\n", sign, function.name);
            fflush(g_consoleFile);
        }

        // This function, or one that it calls, asks the console for something
        void Remember(Function& function)
        {
            if (!function.asksConsole)
                AddName("", function);
            function.asksConsole = true;
        }

        // A function has returned. If it asked for nothing, it can be compared from now on
        void Finished(const Running& running)
        {
            if (running.askedConsole || !running.function->isUnsure)
                return;
            running.function->isUnsure = false;
            if (!running.function->asksConsole)
                AddName("+", *running.function);
        }

        // The console is asked for something now: note that for all functions that are running
        void NoteConsole()
        {
            for (Running& running : g_running)
            {
                Remember(*running.function);
                running.askedConsole = true;
            }
            for (Comparison& comparison : g_comparisons)
            {
                Remember(*comparison.function);
                comparison.askedConsole = true;
            }
        }

        // Compare this call? The first four of each function, and then ever fewer. With H3_LIVE_CHECK_CALLS=<n>, the first n, then half of the
        // next n, a third of the n after that, and so on
        bool IsDue(uint32_t call)
        {
            static const uint32_t first = EnvString("H3_LIVE_CHECK_CALLS") ? uint32_t(atoi(EnvString("H3_LIVE_CHECK_CALLS"))) : 0;
            if (first == 0)
                return call <= 4 || (call & (call - 1)) == 0;
            return (call - 1) % ((call - 1) / first + 1) == 0;
        }

        // Whether the original runs alone. False = compare this call
        bool Decide(const char* name, uintptr_t frame)
        {
            if (!IsOurThread(name))
                return true;
            static const bool ready = Start();
            if (!ready)
                return true;
            // What has returned in the meantime?
            while (!g_running.empty() && g_running.back().frame <= frame)
            {
                Finished(g_running.back());
                g_running.pop_back();
            }
            while (!g_comparisons.empty() && g_comparisons.back().bodyIsDone && g_comparisons.back().frame <= frame)
            {
                // This one was never finished: our version gave no value, so that the original ran without a comparison
                fprintf(g_out, "NONE %s call %u\n", g_comparisons.back().function->name, g_comparisons.back().function->calls);
                g_comparisons.pop_back();
                if (!g_only.empty())
                {
                    g_inBody = false;
                    LetOthersGoOn();
                }
            }
            auto [entry, isNew] = g_functions.try_emplace(name, Function{ name });
            Function& function = entry->second;
            if (isNew)
            {
                const std::string text = name;
                function.isConsole = g_console.count("=" + text) != 0;
                function.asksConsole = function.isConsole || g_console.count(text) != 0;
                function.isUnsure = g_console.count("?" + text) != 0 && g_console.count("+" + text) == 0;
                function.isWanted = g_only.empty() || g_only.count(text) != 0;
            }
            g_running.push_back({ &function, frame });
            if (function.isConsole)
                NoteConsole();
            if (g_inBody)
                return true;
            if (function.asksConsole || function.isUnsure || !function.isWanted || !IsDue(++function.calls))
                return true;
            if (!StopOthersWithoutLocks())
            {
                --function.calls;  // try it at the next call
                return true;
            }
            g_next = &function;
            g_nextFrame = frame;
            return false;
        }

        // Places that don't count: this thread's stack below the function, and all that belongs to other threads and to the
        // console itself (their stacks, the clock). The system puts these into 0x70000000 to 0x7FFFFFFF
        bool DoesNotCount(uint32_t address, uint32_t stackPointer)
        {
            if (address - (stackPointer - kStackBelow) < kStackBelow || address - (stackPointer + kHomeStart) < kHomeEnd - kHomeStart)
                return true;
            if (address < 0x70000000 || address >= 0x80000000)
                return false;
            const kernel::GuestThread& thread = *kernel::CurrentThread();
            constexpr uint32_t kSlots = 64 * 4;
            const bool isOurs = (address >= thread.stackLimit && address < thread.stackBase) ||
                (address >= thread.tlsStatic && address < thread.tlsSlots + kSlots);
            return !isOurs;
        }
    }

    bool On()
    {
        static const bool on = EnvString("H3_LIVE_CHECK") != nullptr;
        return on;
    }

    bool BeginBody()
    {
        Update();
        g_comparisons.push_back({ g_next, g_nextFrame, {}, {}, false });
        g_inBody = true;
        // The last such line tells where the game was when it stops for good
        fprintf(g_out, "RUN %s call %u (%u skipped)\n", g_next->name, g_next->calls, g_skipped);
        return true;
    }

    void EndBody(uint32_t)
    {
        g_inBody = false;
        Comparison& comparison = g_comparisons.back();
        comparison.bodyIsDone = true;
        // Note what our version has changed, and put it back. (The pages count as written again after that, but Update sees
        // that they are the same)
        ChangedPages([&](uint32_t page) {
            uint8_t *now = g_base + page, *then = g_shadow + page;
            for (uint32_t i = 0; i < kPage; i += 8)
            {
                if (memcmp(now + i, then + i, 8) == 0)
                    continue;
                for (uint32_t k = i; k < i + 8; k++)
                {
                    if (now[k] == then[k])
                        continue;
                    comparison.ours.emplace_back(page + k, now[k]);
                    now[k] = then[k];
                }
            }
        });
        if (NanosecondsSinceStop() > kLongestStop * 900'000'000)
            fprintf(g_out, "LATE %s: the other threads were running again, their memory may be broken now\n", comparison.function->name);
        if (g_only.empty())
            LetOthersGoOn();
        else
            g_inBody = true;  // the functions that the original calls aren't compared then
    }

    bool BeginOriginal() { return true; }

    bool EndOriginal(const char* name, uint32_t stackPointer, bool (*covered)(const void* stores, uint32_t address), const void* stores)
    {
        // Comparisons that were begun inside of this one and never ended (our version gave no value)
        while (g_comparisons.size() > 1 && strcmp(g_comparisons.back().function->name, name) != 0)
            g_comparisons.pop_back();
        Update();
        Comparison comparison = std::move(g_comparisons.back());
        g_comparisons.pop_back();
        // The places that differ, and what is in them: our bytes, a slash, the original's
        std::map<uint32_t, std::pair<uint8_t, uint8_t>> places;
        const auto Differs = [&](uint32_t address, uint8_t ours, uint8_t original) { places[address] = { ours, original }; };
        // First our bytes: does the original's memory have the same? Whatever they cover is done after that
        std::unordered_map<uint32_t, bool> done;
        for (const auto& [address, value] : comparison.ours)
        {
            done.emplace(address, true);
            if (g_base[address] != value && !DoesNotCount(address, stackPointer) && !(covered && covered(stores, address)))
                Differs(address, value, g_base[address]);
        }
        // Then what the original has changed and ours hasn't
        for (const auto& [page, before] : comparison.before)
            for (uint32_t i = 0; i < kPage; i++)
            {
                const uint32_t address = page + i;
                if (g_base[address] == before[i] || done.count(address) || DoesNotCount(address, stackPointer) || (covered && covered(stores, address)))
                    continue;
                Differs(address, before[i], g_base[address]);
            }
        if (!g_only.empty())
        {
            g_inBody = false;
            LetOthersGoOn();
        }
        // Bytes that lie next to each other make one place
        std::string text;
        uint32_t shown = 0;
        for (auto at = places.begin(); at != places.end() && shown < kShown; ++shown)
        {
            std::string ours, original;
            const uint32_t start = at->first;
            uint32_t next = start;
            for (; at != places.end() && at->first <= next + 2; ++at)  // a byte that is the same by chance doesn't end it
            {
                for (; next < at->first; ++next)
                    ours += "..", original += "..";
                char two[4];
                snprintf(two, sizeof(two), "%02X", at->second.first);
                ours += two;
                snprintf(two, sizeof(two), "%02X", at->second.second);
                original += two;
                ++next;
            }
            char head[32];
            snprintf(head, sizeof(head), " %08X+%u:", start, next - start);
            text += head + ours.substr(0, 32) + "/" + original.substr(0, 32);
        }
        fprintf(g_out, "%s %s call %u%s bytes %zu%s\n", places.empty() ? "same" : "DIFF", name, comparison.function->calls,
            comparison.askedConsole ? " (console)" : "", places.size(), text.c_str());
        return places.empty();
    }
}

namespace h3::native
{
    // Whether the original of this function runs instead of ours. Asked at every call of each of our functions
    bool UseOriginal(const char* name)
    {
        if (live::On())
            return live::Decide(name, reinterpret_cast<uintptr_t>(__builtin_frame_address(0)));
        return ForceOriginal() || NamedAsOriginal(name);
    }
}

#else

namespace h3::native
{
    bool UseOriginal(const char* name) { return ForceOriginal() || NamedAsOriginal(name); }
}

namespace h3::native::live
{
    bool On() { return false; }
    bool BeginBody() { return false; }
    void EndBody(uint32_t) {}
    bool BeginOriginal() { return false; }
    bool EndOriginal(const char*, uint32_t, bool (*)(const void*, uint32_t), const void*) { return true; }
}

#endif
