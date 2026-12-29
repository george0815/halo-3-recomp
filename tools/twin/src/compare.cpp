// Runs the original and its native with one input, and compares what they have done.
//
// The calls are compared while the native runs (calls.cpp). Here comes the rest: what lies in memory afterwards, and the result.
#include "twin.h"

#include <cstdio>

namespace twin
{
    namespace
    {
        constexpr int kTimeForNative = 40000;  // microseconds. More than the original gets: comparing the calls takes time, too
        constexpr uint32_t kWordsOfPage = 1024;

        // What the original has given back
        struct Outcome
        {
            uint64_t r3;
            double f1;
            size_t pages;     // how many it has touched. The native may touch more
            bool isCrooked;   // it used a vector at an odd place
        };

        void ShowWays()
        {
            printf("  ways of the original (+ jumps, - doesn't):");
            for (uint32_t way : g_path)
                for (const Branch& branch : g_tested->branches)
                    if (way - branch.firstWay < branch.ways)
                        printf(" %X%s", branch.address,
                            branch.isSwitch ? ("#" + std::to_string(way - branch.firstWay)).c_str() : way == branch.firstWay ? "+" : "-");
            puts("");
        }

        void ShowLoads()
        {
            size_t calls = 0;
            for (uint32_t i = 0; i < std::min(g_loadCount, kTwinLoads); ++i)
            {
                while (calls < g_calls.size() && g_calls[calls].loads <= i)
                    ++calls;
                const TwinLoad& load = g_loads[i];
                printf("    %08X loads after %zu calls from %08X: %llX\n", load.Site(), calls, load.address, static_cast<unsigned long long>(load.value));
            }
        }

        // Where is this address, seen from the arguments and from the game's tables?
        std::string PlaceOfAddress(uint32_t address)
        {
            std::string text;
            for (int i = 0; i < 8; ++i)
                if (const uint32_t distance = address - StartRegister(i); distance < 0x10000)
                    text += " r" + std::to_string(i + 3) + "+" + std::to_string(distance);
            for (uint32_t place = 0; FindPage(kTableList) && place < kTableListSize; place += 4)
                if (const uint32_t table = Load32(kTableList + place); address - table < 0x30000 && table > 0x10000)
                    text += " table" + std::to_string(place) + "+" + std::to_string(address - table);
            return text;
        }

        // Keeps what the original has left in memory, and puts back what was there before
        // false: it has written into the program itself. That can't happen in the game, so this input says nothing
        bool KeepMemory()
        {
            bool isPossible = true;
            for (Page* page : g_pages)
            {
                memcpy(page->after, PageBytes(page), sizeof page->after);
                memcpy(PageBytes(page), page->first, sizeof page->first);
                if (IsFixed(page->number * uint32_t(sizeof page->first)) && memcmp(page->after, page->first, sizeof page->first) != 0)
                    isPossible = false;
            }
            return isPossible;
        }

        // Two words that differ only because each has a part of a fraction that is "not a number", at an odd place
        bool DiffersOnlyInNaN(const uint8_t* want, const uint8_t* is, uint32_t at)
        {
            uint32_t left = uint32_t(LoadBytes(want + at, 4)) ^ uint32_t(LoadBytes(is + at, 4));
            for (int by = -3; by <= 3; ++by)
            {
                if (by == 0 || int(at) + by < 0 || at + uint32_t(by) > sizeof(Page::first) - 4)
                    continue;
                const uint32_t x = uint32_t(LoadBytes(want + at + by, 4)), y = uint32_t(LoadBytes(is + at + by, 4));
                // Take away the bytes that both words share with this fraction
                if (x != y && SameWord(x, y))
                    left &= by < 0 ? ~0u >> (8 * (4 + by)) : ~0u << (8 * (4 - by));
            }
            return left == 0;
        }

        // Calls Say(address, original, native, before) for each word of memory that differs
        template <typename Say>
        void ForDifferentWords(size_t pagesOfOriginal, Say&& say)
        {
            for (size_t i = 0; i < g_pages.size(); ++i)
            {
                // A page that only the native has touched must be as it was
                const Page* page = g_pages[i];
                const uint8_t* want = i < pagesOfOriginal ? page->after : page->first;
                const uint8_t* is = PageBytes(page);
                if (memcmp(want, is, sizeof page->first) == 0)
                    continue;
                for (uint32_t word = 0; word < kWordsOfPage; ++word)
                {
                    const uint32_t at = word * 4, address = page->number * uint32_t(sizeof page->first) + at;
                    // What a function leaves on its own part of the stack is nobody's business
                    if (memcmp(want + at, is + at, 4) == 0 || IsOwnStack(address) || IsKeptArgument(address))
                        continue;
                    const uint32_t original = uint32_t(LoadBytes(want + at, 4)), native = uint32_t(LoadBytes(is + at, 4));
                    if ((IsNaN(original) && IsNaN(native)) || DiffersOnlyInNaN(want, is, at))
                        continue;
                    if (!say(address, original, native, uint32_t(LoadBytes(page->first + at, 4))))
                        return;
                }
            }
        }

        void CompareMemory(const Outcome& outcome)
        {
            ForDifferentWords(outcome.pages, [](uint32_t address, uint32_t original, uint32_t native, uint32_t before) {
                g_kind = 'M';
                g_difference = "memory " + Hex(address) + " native " + Hex(native) + ", original " + Hex(original) + ", before " + Hex(before);
                return false;  // the first one is enough
            });
            if (g_kind != 'M' || !g_options.isVerbose)
                return;
            int shown = 0;
            constexpr int kMostShown = 24;
            ForDifferentWords(outcome.pages, [&](uint32_t address, uint32_t original, uint32_t native, uint32_t before) {
                printf("  %08X native %08X original %08X before %08X%s\n", address, native, original, before, PlaceOfAddress(address).c_str());
                return ++shown < kMostShown;
            });
        }

        void CompareResult(const Native& native, const Outcome& outcome)
        {
            const bool givesFraction = native.kind == kFloat || native.kind == kDouble;
            if (givesFraction)
            {
                if (SameFraction(g_registers.f1.f64, outcome.f1))
                    return;
                g_kind = 'F';
                g_difference = "f1 native " + std::to_string(g_registers.f1.f64) + ", original " + std::to_string(outcome.f1);
                return;
            }
            const uint32_t is = g_registers.r3.u32, want = uint32_t(outcome.r3);
            if (!SameWord(is, want) || (native.kind == kInt64 && g_registers.r3.u64 != outcome.r3))
            {
                g_kind = 'R';
                g_difference = "r3 native " + Hex(is) + ", original " + Hex(want);
                if (g_tested->answer == Answer::kUnclear)
                    g_difference += " (it is only called through tables: perhaps nobody reads r3)";
            }
            else if (g_tested->answersWithFraction)
            {
                // The game gets only r3 from a native of the other kinds
                g_kind = 'L';
                g_difference = "the original answers with the fraction f1 (" + std::to_string(outcome.f1) + "); this native must be FLOAT or DOUBLE";
            }
        }

        // Pages near address 0 are touched when a number that isn't an address is used as one. There all such records lie on top of each other
        bool TouchesLowPages(size_t from, size_t to)
        {
            for (size_t i = from; i < to; ++i)
                if (g_pages[i]->number < 16 || g_pages[i]->number >= 0xFFFF0)
                    return true;
            return false;
        }

        // Some differences say little: the input was impossible, or nobody looks at the result
        void JudgeDifference(const Outcome& outcome)
        {
            if (g_kind == 'R' && g_tested->answer == Answer::kUnused)
            {
                g_kind = '~';
                g_difference += " (nobody reads it)";
            }
            if (TouchesLowPages(0, outcome.pages))
            {
                g_kind = '~';
            }
            else if (TouchesLowPages(outcome.pages, g_pages.size()))
            {
                // Only the native looks there: it may have forgotten to ask if there is anything at all
                g_difference = std::string(1, g_kind) + ": " + g_difference + ", but only the native looks at address " + Hex(g_lowAddress);
                g_kind = 'N';
            }
            if (g_kind != '~' && outcome.isCrooked)
            {
                g_kind = '~';
                g_difference += " (a vector at an odd place)";
            }
            if (g_kind != '~')
                for (const Put& put : g_input->puts)
                    if (put.kind == kMemory && IsTable(put.where))
                        g_kind = 'T';
        }
    }

    Result Compare(const Pair& pair, const Input& input)
    {
        ForgetPages();
        g_mostSteps = 400000 * g_options.limits;
        Begin(input);
        const bool isDone = RunOriginal(pair.original);
        if (g_options.isVerbose)
        {
            ShowWays();
            if (g_options.showsLoads)
                ShowLoads();
            if (!isDone)
                printf("  the original didn't come to its end: %s\n", WhyStopped());
        }
        const Outcome outcome{ g_registers.r3.u64, g_registers.f1.f64, g_pages.size(), g_isCrooked };
        if (!isDone || !KeepMemory())
            return Result::kStopped;

        // The native: with the same registers and memory. In the game the upper half of r1 says how much room on the stack the original takes for
        // itself, because the native moves r1 as far down before it calls somebody (H3Native/original_stack_room.h)
        memcpy(static_cast<void*>(&g_registers), &g_start, sizeof g_registers);
        g_registers.r1.u64 = uint64_t(pair.stackRoom) << 32 | kStack;
        g_isNative = true;
        if (!Run(pair.native->body, kTimeForNative))
        {
            if (g_stopReason == kFellBack)
                return Result::kFellBack;
            if (g_stopReason != kDifference)
            {
                g_kind = 'H';
                g_difference = std::string("the native didn't come to its end: ") + WhyStopped();
            }
        }
        else if (g_callsOfNative < g_calls.size())
        {
            const Call& next = g_calls[g_callsOfNative];
            g_kind = 'C';
            g_difference = "native ends after " + std::to_string(g_callsOfNative) + " calls, the original goes on with " + (next.isIndirect ? "*" : "") + Hex(next.target);
        }
        else
        {
            CompareMemory(outcome);
            if (!g_kind)
                CompareResult(*pair.native, outcome);
        }
        if (!g_kind)
            return Result::kSame;
        JudgeDifference(outcome);
        return Result::kDiffers;
    }

    bool IsReal(char kind)
    {
        return kind != 0 && kind != '~' && kind != 'T';
    }
}
