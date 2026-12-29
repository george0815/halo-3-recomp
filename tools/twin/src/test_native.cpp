// Tests one native: makes the inputs, compares both functions with each of them, and prints one line about it (README.md explains the line).
//
// The inputs come in three steps:
//   1. random ones (-n)
//   2. those that go new ways, which the search finds (-t, search.cpp)
//   3. a few variants of each of these
//   4. the same inputs, but numbers in memory change during a call: does the native read them at the right time?
// For each kind of difference the first input that shows it is kept, and in the end everything that isn't needed for it is taken out.
#include "twin.h"

#include "../../../H3Native/original_stack_room.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <unordered_set>

namespace twin
{
    namespace
    {
        constexpr int kVariants = 6;            // of each input that was found
        constexpr double kMostSeconds = 15;     // for the random inputs, if each takes very long
        constexpr int kMostTameInputs = 1500, kMostStopped = 60, kMostStoppedTame = 3000;

        // The first input that shows one kind of difference
        struct Example
        {
            Input input;
            bool isAfterChange;  // numbers were changed by called functions
            std::string text;
        };

        class NativeTest
        {
        public:
            NativeTest(const Native& native, PPCFunc* original)
                : m_native(native), m_original(original), m_pair{ &native, original, h3::native::OriginalStackRoom(native.address) }
            {
                ForgetPages();  // (the one with its code was read)
                ForgetWays();
                for (const Branch& branch : g_tested->branches)
                    m_ways += branch.ways;
            }

            void WithOneInput(const char* text)
            {
                Do(ReadInput(text));
            }

            void WithManyInputs()
            {
                WithRandomInputs();
                if (g_options.seconds > 0 && m_gone.size() < m_ways)
                {
                    // Nothing came to its end so far: then begin with any input
                    if (m_kept.empty())
                        for (int i = 0; i < 4; ++i)
                            m_kept.push_back(SeedFor(i, i > 1));
                    Search(m_original, m_kept, g_options.seconds);
                    WithKeptInputs();
                }
                if (g_options.seconds > 0)
                    WithChangesDuringCalls();
                TakeOutNeedless();
            }

            void Print(Totals& totals, bool isOneInput) const;

        private:
            Input SeedFor(int number, bool isEven) const
            {
                Input input;
                input.seed = Mix(uint64_t(m_native.address) << 20 | uint32_t(number)) >> 20 | (isEven ? kEven : 0);
                return input;
            }

            // Every second one with numbers that change during calls, half of them with places for vectors, and now and then nearly empty memory
            Input RandomInput(int number) const
            {
                Input input = SeedFor(number, number % 4 > 1);
                input.changes = number % 2 != 0;
                const int style = number % 16 == 7 ? 1 : number % 16 == 15 ? 0 : number % 32 == 12 ? 2 : -1;
                if (style >= 0)
                    input.puts.push_back({ kStyle, 4, 0, uint64_t(style) });
                return input;
            }

            // Is it worth going on? Not if hardly any input leads somewhere
            bool WantsMore(int number, double end) const
            {
                const bool isEnough = g_options.isTame ? m_compared >= g_options.inputs || number >= kMostTameInputs : number >= g_options.inputs;
                const bool isHopeless = m_stopped >= (g_options.isTame ? kMostStoppedTame : kMostStopped) && m_compared * 3 <= m_stopped;
                return !isEnough && !isHopeless && (number < 8 || Seconds() < end);
            }

            void WithRandomInputs()
            {
                const double end = Seconds() + kMostSeconds * (g_options.limits > 1 ? 4 : 1);
                for (int number = 0; WantsMore(number, end); ++number)
                {
                    Input input = RandomInput(number);
                    Result result = Do(input);
                    if (g_options.isTame && result == Result::kStopped && g_stopReason == kWildAddress && MakeTame(m_original, input))
                        result = Do(input);
                    // It went round and round: find the way out for a few of these
                    const bool isEndless = g_stopReason == kTooLong || g_stopReason == kTooMuchMemory || g_stopReason == kTooManyCalls;
                    if (result == Result::kStopped && isEndless && m_rescues < (input.puts.empty() ? 3 : 9))
                    {
                        ++m_rescues;
                        if (MakeItEnd(m_original, input))
                            result = Do(input);
                    }
                    if ((result == Result::kSame || result == Result::kDiffers) && FindNewWays())
                    {
                        input.changes = false;
                        m_kept.push_back(input);
                    }
                }
            }

            // Each input that goes a new way: without and with changes during calls, and then a few variants
            void WithKeptInputs()
            {
                Random random{ Mix(uint64_t(m_native.address) * 131) };
                const double end = Seconds() + g_options.seconds * 2;
                for (size_t i = 0; i < m_kept.size() && Seconds() < end; ++i)
                {
                    Input input = m_kept[i];
                    const Result result = Do(input);
                    input.changes = true;
                    Do(input);
                    input.changes = false;
                    if (result == Result::kStopped)
                        continue;
                    for (const Input& variant : MakeVariants(m_original, input, kVariants, random))
                        Do(variant);
                }
            }

            void WithChangesDuringCalls()
            {
                std::set<uint64_t> tried;
                const double end = Seconds() + g_options.seconds * 2;
                for (size_t i = 0; i < m_kept.size() && Seconds() < end; ++i)
                    for (const Input& variant : MakeChangesDuringCalls(m_original, m_kept[i], tried))
                        if (Seconds() < end)
                            Do(variant);
            }

            // Compares both functions with this input, and counts what it shows
            Result Do(const Input& input)
            {
                const Result result = Compare(m_pair, input);
                if (result == Result::kStopped)
                    ++m_stopped;
                if (result == Result::kFellBack)
                    ++m_fellBack;
                if (result == Result::kStopped || result == Result::kFellBack)
                    return result;

                ++m_compared;
                for (const Branch& branch : g_tested->branches)
                    for (uint32_t way = branch.firstWay; way < branch.firstWay + branch.ways; ++way)
                        if (IsGone(way))
                            m_gone.insert(way);
                if (result == Result::kDiffers)
                    Count(input);
                return result;
            }

            void Count(const Input& input)
            {
                if (IsReal(g_kind))
                    ++(g_wasChanged ? m_realAfterChange : m_real);
                ++m_kinds[g_kind];
                const auto known = m_examples.find(g_kind);
                // One without changes during calls is better: it is easier to understand
                if (known == m_examples.end() || (known->second.isAfterChange && !g_wasChanged))
                    m_examples[g_kind] = MakeExample(input);
            }

            static Example MakeExample(const Input& input)
            {
                return { input, g_wasChanged, (g_wasChanged ? "with changes, seed " : "seed ") + TextOf(input) + " " + g_difference };
            }

            // Takes numbers out of the examples as long as the difference stays
            void TakeOutNeedless()
            {
                std::map<char, Example> others;
                for (auto& [kind, example] : m_examples)
                    for (size_t i = example.input.puts.size(); i-- > 0;)
                    {
                        Input input = example.input;
                        input.puts.erase(input.puts.begin() + long(i));
                        if (Compare(m_pair, input) != Result::kDiffers)
                            continue;
                        if (g_kind == kind)
                            example = MakeExample(input);
                        else if (kind == 'T' && IsReal(g_kind) && !m_examples.count(g_kind) && !others.count(g_kind))
                            others[g_kind] = MakeExample(input);
                    }
                // It was there without another number in one of the game's tables: so it does count
                for (const auto& [kind, example] : others)
                {
                    m_examples[kind] = example;
                    ++m_kinds[kind];
                    ++(example.isAfterChange ? m_realAfterChange : m_real);
                }
            }

            // The ways that no input has gone, for example "820B3710-": the branch at this address always jumped
            std::string MissingWays() const
            {
                constexpr size_t kMostLetters = 110;
                std::string text;
                for (const Branch& branch : g_tested->branches)
                    for (uint32_t i = 0; i < branch.ways && text.size() < kMostLetters; ++i)
                        if (!m_gone.count(branch.firstWay + i))
                            text += " " + Hex(branch.address) + (branch.isSwitch ? "#" + std::to_string(i) : i ? "-" : "+");
                return text;
            }

            const Native& m_native;
            PPCFunc* const m_original;
            const Pair m_pair;
            std::vector<Input> m_kept;            // inputs that go new ways
            std::unordered_set<uint32_t> m_gone;  // the ways that were gone when both were compared
            size_t m_ways = 0;
            int m_compared = 0, m_stopped = 0, m_fellBack = 0, m_rescues = 0;
            int m_real = 0, m_realAfterChange = 0;  // differences that count
            std::map<char, int> m_kinds;
            std::map<char, Example> m_examples;
        };

        void NativeTest::Print(Totals& totals, bool isOneInput) const
        {
            const bool isDifferent = m_real > 0 || m_realAfterChange > 0;
            const char* outcome = m_compared == 0 ? "NOTHING" : m_real ? "DIFFERS" : m_realAfterChange ? "REREADS" : "same";
            printf("%08X %s %s inputs %d stopped %d fell %d ways %zu/%zu", m_native.address, m_native.name, outcome, m_compared, m_stopped, m_fellBack,
                m_gone.size(), m_ways);
            for (const auto& [kind, count] : m_kinds)
                printf(" %c%d", kind, count);
            puts("");
            for (const auto& [kind, example] : m_examples)
                printf("    %c %s\n", kind, example.text.c_str());
            if (const std::string missing = MissingWays(); !missing.empty() && !isOneInput)
                printf("    not gone:%s\n", missing.c_str());
            fflush(stdout);

            ++(m_compared == 0 ? totals.nothing : isDifferent ? totals.differ : totals.same);
            totals.waysGone += m_gone.size();
            totals.ways += m_ways;
        }
    }

    void TestNative(const Native& native, const char* oneInput, Totals& totals)
    {
        g_testedAddress = native.address;
        g_tested = FindFacts(native.address);
        PPCFunc* const original = FindOriginal(native.address);
        if (!original || !g_tested)
        {
            printf("%08X %s NO ORIGINAL\n", native.address, native.name);
            fflush(stdout);
            return;
        }
        NativeTest test(native, original);
        if (oneInput)
            test.WithOneInput(oneInput);
        else
            test.WithManyInputs();
        ForgetPages();
        test.Print(totals, oneInput != nullptr);
    }
}
