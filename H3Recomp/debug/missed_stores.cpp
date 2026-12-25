// missed_stores.h: guest memory stays write-protected from the first body on;
// a page written to is let go, and protected again before the next phase
// (protecting all of it every time would cost more than the calls).

#include "missed_stores.h"

#include "memory.h"

#if defined(__linux__)
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace h3::native
{
    namespace
    {
        constexpr uint32_t kPage = 4096;
        constexpr uint32_t kMaxPages = 4096;  // a call that writes more isn't compared
        // How far below the stack pointer the call's frames may reach. Some functions take 200 KB for themselves.
        constexpr uint32_t kStackBelow = 0x60000;
        // The caller's space for the arguments in registers.
        constexpr uint32_t kHomeStart = 16, kHomeEnd = 80;

        struct Page
        {
            uint32_t address;
            bool watched;  // bytes: from before the phase
            uint8_t bytes[kPage];
        };

        bool g_enabled = false, g_busy = false, g_active = false, g_overflow = true, g_skip = false;
        Page* g_pages = nullptr;
        uint32_t g_count = 0;
        std::unordered_map<uint32_t, uint8_t> g_callees;  // what the body's callees stored

        // A write to a protected page: let it through, with a copy of its bytes
        // during a phase.
        void OnFault(int, siginfo_t* info, void*)
        {
            uint8_t* at = static_cast<uint8_t*>(info->si_addr);
            uint64_t offset = uint64_t(at - g_base);
            if (at < g_base || offset >= kGuestMemorySize)
            {
                signal(SIGSEGV, SIG_DFL);  // a real crash: happens again, for good
                return;
            }
            uint32_t address = uint32_t(offset) & ~(kPage - 1);
            if (g_count == kMaxPages)
            {
                g_overflow = true;  // all of it, until the next phase
                mprotect(g_base, kGuestMemorySize, PROT_READ | PROT_WRITE);
                return;
            }
            // Keep a copy of the page before it is changed, then allow the change
            Page& page = g_pages[g_count++];
            page.address = address;
            page.watched = g_active;
            if (g_active)
                memcpy(page.bytes, g_base + address, kPage);
            mprotect(g_base + address, kPage, PROT_READ | PROT_WRITE);
        }

        void BeginPhase()
        {
            // Everything that was opened is locked again
            if (g_overflow)
                mprotect(g_base, kGuestMemorySize, PROT_READ);
            else
                for (uint32_t i = 0; i < g_count; i++)
                    mprotect(g_base + g_pages[i].address, kPage, PROT_READ);
            g_count = 0;
            g_overflow = false;
            g_active = true;
        }

        // Calls change(address, before, now) for each byte that the phase
        // changed, but those of the call's own stack.
        template <typename Change>
        void EachChange(uint32_t stackPointer, Change&& change)
        {
            for (uint32_t i = 0; i < g_count; i++)
            {
                // Compare each page with its copy
                const Page& page = g_pages[i];
                const uint8_t* now = g_base + page.address;
                if (!page.watched || memcmp(now, page.bytes, kPage) == 0)
                    continue;
                for (uint32_t offset = 0; offset < kPage; offset++)
                {
                    uint32_t address = page.address + offset;
                    // Leave out the function's own piece of the stack: what is there doesn't matter to
                    // anybody else
                    bool own = address < stackPointer && address >= stackPointer - kStackBelow;
                    bool home = address - stackPointer >= kHomeStart && address - stackPointer < kHomeEnd;
                    if (now[offset] != page.bytes[offset] && !own && !home)
                        change(address, page.bytes[offset], now[offset]);
                }
            }
        }
    }

    void EnableMissedStores()
    {
        // Room for the copies. Without it, the check stays off
        void* pages = mmap(nullptr, sizeof(Page) * kMaxPages, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (pages == MAP_FAILED || sysconf(_SC_PAGESIZE) != kPage)
            return;
        g_pages = static_cast<Page*>(pages);
        // From now on, OnFault is called whenever somebody writes to a locked page
        struct sigaction action{};
        action.sa_flags = SA_SIGINFO;
        action.sa_sigaction = OnFault;
        g_enabled = sigaction(SIGSEGV, &action, nullptr) == 0;
    }

    bool BeginBody()
    {
        if (!g_enabled || g_busy)
            return false;
        g_busy = true;
        g_skip = false;
        g_callees.clear();
        BeginPhase();
        return true;
    }

    void EndBody(uint32_t stackPointer)
    {
        // What our version has stored directly was done by the functions that it calls. Note it, then
        // undo it all
        g_active = false;
        g_busy = false;
        g_skip = g_overflow;
        EachChange(stackPointer, [](uint32_t address, uint8_t, uint8_t now) { g_callees[address] = now; });
        for (uint32_t i = 0; i < g_count; i++)
            if (g_pages[i].watched)
                memcpy(g_base + g_pages[i].address, g_pages[i].bytes, kPage);
    }

    bool BeginOriginal()
    {
        if (!g_enabled || g_busy)
            return false;
        g_busy = true;
        BeginPhase();
        return true;
    }

    bool EndOriginal(const char* name, uint32_t stackPointer, bool (*covered)(const void* stores, uint32_t address),
        const void* stores)
    {
        g_active = false;
        g_busy = false;
        // Too much has changed to keep up with it: say nothing
        if (g_overflow || g_skip)
            return true;
        bool same = true;
        // Only the first difference is printed, unless somebody wants to see them all
        static const bool all = getenv("H3_MISSED_STORES_ALL") != nullptr;
        auto isCovered = [&](uint32_t address) { return covered && covered(stores, address); };
        // The original has changed something that we have neither noted nor done
        EachChange(stackPointer, [&](uint32_t address, uint8_t before, uint8_t now) {
            if (isCovered(address) || g_callees.count(address))
                return;
            if (same || all)
                fprintf(stderr, "[native] %s: MISSED STORE at %08X (r1 %08X): %02X became %02X in the original\n", name, address,
                    stackPointer, before, now);
            same = false;
        });
        // And the other way round: something that our version has done isn't as the original leaves it
        for (const auto& [address, value] : g_callees)
        {
            if (isCovered(address) || g_base[address] == value)
                continue;
            if (same || all)
                fprintf(stderr, "[native] %s: CALLEE STORE at %08X (r1 %08X): native %02X, original %02X\n", name, address, stackPointer,
                    value, g_base[address]);
            same = false;
        }
        return same;
    }
}

#else

namespace h3::native
{
    void EnableMissedStores() {}
    bool BeginBody() { return false; }
    void EndBody(uint32_t) {}
    bool BeginOriginal() { return false; }
    bool EndOriginal(const char*, uint32_t, bool (*)(const void*, uint32_t), const void*) { return true; }
}

#endif
