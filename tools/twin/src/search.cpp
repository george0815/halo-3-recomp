// Looks for inputs that lead the original into ways that it hasn't gone yet.
//
// Random inputs reach the beginning of a function well enough, but not what comes behind "if the state is 7". So each branch that went only one way
// so far is a goal. The numbers that were loaded shortly before it (sources.cpp) get other values, one after the other, until the branch goes the other
// way. Such an input is kept, and the search goes on from there: behind the branch there may be new ones.
//
// Only the original runs here. The native isn't needed to find out where the original goes.
#include "sources.h"

#include <algorithm>
#include <array>

namespace twin
{
    namespace
    {
        constexpr uint32_t kMostStepsInSearch = 40000;
        constexpr size_t kMostPages = 180;  // more of them make each run slower than beginning anew
        constexpr int kMostTries = 6;       // so many inputs that reach a branch are tried for its other way

        // The run went round and round, or through all of the memory
        bool IsEndless()
        {
            return g_stopReason == kTooLong || g_stopReason == kTooMuchMemory || g_stopReason == kTooManyCalls;
        }

        // While the search runs, the pages stay between two runs, without the numbers that an input puts in (memory.cpp)
        struct SearchMode
        {
            SearchMode()
            {
                ForgetPages();
                g_searches = true;
            }
            ~SearchMode()
            {
                ForgetPages();
                g_searches = false;
            }
        };

        // Do both have the same memory, apart from numbers that are put in?
        bool HaveSamePages(const Input& a, const Input& b)
        {
            const auto Style = [](const Input& input) {
                for (const Put& put : input.puts)
                    if (put.kind == kStyle)
                        return int(put.value);
                return -1;
            };
            return a.seed == b.seed && Style(a) == Style(b);
        }

        // One run of the original. false: it didn't come to its end
        bool Look(PPCFunc* original, const Input& input)
        {
            g_mostSteps = kMostStepsInSearch * g_options.limits;
            if (g_pages.size() > kMostPages || !HaveSamePages(input, *g_input))
                ForgetPages();
            const bool hasPages = !g_pages.empty();
            Begin(input);
            ResetPages();
            if (RunOriginal(original))
                return true;
            // Too many pages? Perhaps only because of those from the runs before
            if (g_stopReason != kTooMuchMemory || !hasPages)
                return false;
            ForgetPages();
            Begin(input);
            return RunOriginal(original);
        }

        // A number that somebody only sets for the program itself, or that the function has put away: changing it makes no sense
        bool IsNoSource(uint32_t address)
        {
            return IsFixed(address) || IsOwnStack(address) || IsKeptArgument(address) || IsThread(address) || IsTableList(address);
        }

        // Finds the way out of a loop. It mostly waits for something that a called function changes
        class LoopLeaver
        {
        public:
            LoopLeaver(PPCFunc* original, Input& input, uint32_t way, double seconds)
                : m_original(original), m_input(input), m_from(input), m_way(way), m_end(Seconds() + seconds), m_last(g_compares[6])
            {
                FindReads();
                FindCalls();
                FindSources(GoalAtEnd(way), m_sources);
                SortByTime(m_sources);
            }

            bool Leave()
            {
                return ByChange() || ByAnswer() || BySource();
            }

        private:
            // The numbers that it reads again and again
            void FindReads()
            {
                constexpr uint32_t kLoads = 3000;
                std::unordered_map<uint32_t, int> count;
                const uint32_t end = g_loadCount, begin = end > kLoads ? end - kLoads : 0;
                for (uint32_t i = begin; i < end; ++i)
                    ++count[g_loads[i & (kTwinLoads - 1)].address];
                for (uint32_t i = end; i-- > begin && m_reads.size() < 10;)
                {
                    const TwinLoad& load = g_loads[i & (kTwinLoads - 1)];
                    int& times = count[load.address];
                    if (times < 3)
                        continue;
                    times = 0;  // each address once
                    if (!IsNoSource(load.address))
                        m_reads.push_back(load);
                }
            }

            // The first two calls of each function that is called near the end
            void FindCalls()
            {
                std::vector<uint32_t> targets;
                const size_t size = g_calls.size();
                for (size_t k = size; k-- > (size > 60 ? size - 60 : 0) && targets.size() < 8;)
                    if (std::find(targets.begin(), targets.end(), g_calls[k].target) == targets.end())
                        targets.push_back(g_calls[k].target);
                for (uint32_t target : targets)
                {
                    int found = 0;
                    for (size_t k = 0; k < size && found < 2; ++k)
                    {
                        const Call& call = g_calls[k];
                        if (call.target != target)
                            continue;
                        ++found;
                        if (call.hasAnswer)
                            m_answers.push_back(uint32_t(k));
                        if (CanChangeMemory(target, call.isIndirect))
                            m_changers.push_back(uint32_t(k));
                    }
                }
            }

            // One try. The run has to come to its end, and still go the wanted way
            bool Try(const Put& put, int mostRuns)
            {
                if (m_runs > mostRuns || Seconds() > m_end)
                {
                    m_isOver = true;
                    return false;
                }
                ++m_runs;
                Input now = m_from;
                AddPut(now, put);
                if (!Look(m_original, now) || !IsGone(m_way))
                    return false;
                m_input = now;
                return true;
            }

            // One of the calls changes one of the numbers
            bool ByChange()
            {
                for (const TwinLoad& read : m_reads)
                    for (uint32_t call : m_changers)
                        for (uint64_t value : std::array<uint64_t, 6>{ 0, 1, ~0ull, read.value + 1, m_last.a, m_last.b })
                        {
                            const int size = int(read.Bytes());
                            value &= MaskOf(size);
                            if (value == read.value)
                                continue;
                            if (Try({ kChanged, uint8_t(size), read.address, value, call }, 500))
                                return true;
                            if (m_isOver)
                                return false;
                        }
                return false;
            }

            // One of the calls gives another answer
            bool ByAnswer()
            {
                for (uint32_t call : m_answers)
                    for (uint64_t value : { uint64_t(0), uint64_t(1), uint64_t(0xFFFFFFFF) })
                        if (!m_isOver && Try({ kAnswer, 4, call, value }, 700))
                            return true;
                return false;
            }

            // One of the numbers that were read last is one that the function itself works with
            bool BySource()
            {
                const std::vector<uint32_t> numbers = NumbersToTry();
                for (size_t i = 0; i < std::min<size_t>(4, m_sources.size()); ++i)
                {
                    Put put = m_sources[i].put;
                    if (IsFractionSource(m_sources[i]))
                        continue;
                    const uint64_t old = put.value;
                    for (uint32_t number : numbers)
                    {
                        put.value = number & MaskOf(put.size);
                        if (put.value != old && !m_isOver && Try(put, 1000))
                            return true;
                    }
                }
                return false;
            }

            static std::vector<uint32_t> NumbersToTry()
            {
                constexpr size_t kMost = 160;
                std::vector<uint32_t> all = g_tested->hiddenNumbers;
                all.insert(all.end(), g_tested->numbers.begin(), g_tested->numbers.end());
                all.resize(std::min(all.size(), kMost));
                return all;
            }

            PPCFunc* const m_original;
            Input& m_input;
            const Input m_from;
            const uint32_t m_way;
            const double m_end;
            const TwinCompare m_last;  // what was compared last
            std::vector<TwinLoad> m_reads;
            std::vector<uint32_t> m_changers, m_answers;  // calls
            std::vector<Source> m_sources;
            int m_runs = 0;
            bool m_isOver = false;
        };

        // Two loops, one inside of the other. First a small number goes into one of the last or first ones that were read behind the branch, and then
        // the way out of the remaining loop is looked for once more
        // before: how many numbers had been loaded when the branch was reached
        bool LeaveTwoLoops(PPCFunc* original, Input& input, uint32_t way, uint32_t before, double end)
        {
            Look(original, input);
            const Input from = input;
            std::vector<Source> near;
            FindSources(GoalAtEnd(way), near);
            SortByTime(near);
            if (near.size() > 6)
                near.resize(6);
            constexpr uint32_t kFirstLoads = 3000;
            for (uint32_t i = before, found = 0; i < std::min(g_loadCount, before + kFirstLoads) && found < 10; ++i)
            {
                const TwinLoad& load = g_loads[i & (kTwinLoads - 1)];
                const auto IsThis = [&](const Source& source) { return source.put.kind == kMemory && source.put.where == load.address; };
                if (IsNoSource(load.address) || std::any_of(near.begin(), near.end(), IsThis))
                    continue;
                near.push_back({ { kMemory, uint8_t(load.Bytes()), load.address, load.value }, i, false });
                ++found;
            }
            for (size_t i = near.size(); i-- > 0;)
                for (uint64_t value : { uint64_t(1), uint64_t(0), uint64_t(2) })
                {
                    Put put = near[i].put;
                    if (IsFractionSource(near[i]) || put.value == value || Seconds() > end)
                        continue;
                    put.value = value;
                    input = from;
                    AddPut(input, put);
                    const bool isDone = Look(original, input);
                    if (IsGone(way) && (isDone || (IsEndless() && LoopLeaver(original, input, way, 0.3).Leave())))
                        return true;
                }
            input = from;
            Look(original, input);
            return false;
        }

        // The last run went the wanted way, but then it didn't come to its end. Mostly it has used a number as an address that isn't one. So the numbers
        // that were read last get other values, one after the other, as long as the run comes farther each time
        bool Repair(PPCFunc* original, Input& input, uint32_t way, Random& random, uint32_t before)
        {
            if (IsEndless())
            {
                const double end = Seconds() + 3;
                if (LoopLeaver(original, input, way, 1.5).Leave() || LeaveTwoLoops(original, input, way, before, end))
                    return true;
            }
            std::vector<Source> sources;
            for (int round = 0, runs = 0; round < 10 && runs < 150; ++round)
            {
                const uint32_t reached = g_loadCount;
                const bool wasEndless = IsEndless();
                if (wasEndless && round > 2)
                    return false;
                FindSources(GoalAtEnd(way), sources);
                SortByTime(sources);
                const Input from = input;
                bool isFarther = false;
                for (size_t i = 0; i < std::min<size_t>(6, sources.size()) && !isFarther; ++i)
                    for (int k = 0; k < 8 && !isFarther; ++k)
                    {
                        // Three addresses, then 0, 1, 2 and 3, then anything
                        Put put = sources[i].put;
                        const uint64_t value = MaskOf(put.size) &
                            (IsFractionSource(sources[i])     ? BitsOf(float(k))
                                    : k < 3 && put.size >= 4 ? RandomPointer(random)
                                    : k < 7                  ? uint64_t(k - 3)
                                                             : RandomWord(random));
                        if (value == put.value)
                            continue;
                        put.value = value;
                        Input now = from;
                        AddPut(now, put);
                        ++runs;
                        const bool isDone = Look(original, now);
                        if (!IsGone(way))
                            continue;
                        isFarther = !wasEndless && g_loadCount > reached;
                        if (isDone || isFarther)
                            input = now;
                        if (isDone)
                            return true;
                    }
                if (!isFarther)
                    return false;
            }
            return false;
        }

        // A goal and the numbers that could lead there. They are found in what was noted during a run, and every try overwrites that: so they are
        // collected first
        struct Work
        {
            Goal goal;
            std::vector<Source> sources;
        };

        class Searcher
        {
        public:
            Searcher(PPCFunc* original, std::vector<Input>& kept, double seconds)
                : m_original(original), m_kept(kept), m_end(Seconds() + seconds), m_random{ Mix(uint64_t(g_testedAddress) * 77) }
            {
            }

            void Run()
            {
                constexpr int kMostRounds = 400;
                for (int round = 0; !IsOver() && round < kMostRounds; ++round)
                {
                    for (; m_next < m_kept.size() && Seconds() < m_end; ++m_next)
                        TryGoalsOf(Input(m_kept[m_next]));
                    TryAnything();
                }
            }

        private:
            bool IsOver() const
            {
                if (Seconds() >= m_end || m_kept.empty())
                    return true;
                for (const Branch& branch : g_tested->branches)
                    for (uint32_t way = branch.firstWay; way < branch.firstWay + branch.ways; ++way)
                        if (!IsKnownWay(way))
                            return false;
                return true;  // all ways were gone
            }

            void TryGoalsOf(const Input& from)
            {
                if (!Look(m_original, from) && g_goals.empty())
                    return;
                std::vector<Work> work;
                for (const Goal& goal : g_goals)
                    if (m_tries[goal.way] < kMostTries)
                    {
                        work.push_back({ goal, {} });
                        FindSources(goal, work.back().sources);
                    }
                for (const Work& one : work)
                    if (!IsKnownWay(one.goal.way) && Seconds() <= m_end)
                        TryGoal(from, one);
            }

            void TryGoal(const Input& from, const Work& work)
            {
                ++m_tries[work.goal.way];
                int repairs = 12;
                // First what follows from the comparison, for many sources; then the rest for fewer of them
                for (const auto& [guess, most] : { std::pair{ Guess::kFromComparison, size_t(20) }, { Guess::kOneBit, size_t(8) }, { Guess::kAnything, size_t(14) } })
                    for (size_t i = 0; i < std::min(most, work.sources.size()); ++i)
                    {
                        std::vector<uint64_t> values;
                        ListValues(work.sources[i], work.goal, guess, m_random, values);
                        for (uint64_t value : values)
                            if (TryValue(from, work, i, value, guess, repairs))
                                return;
                    }
            }

            bool TryValue(const Input& from, const Work& work, size_t index, uint64_t value, Guess guess, int& repairs)
            {
                const uint32_t way = work.goal.way;
                Input input = from;
                Put put = work.sources[index].put;
                const uint64_t old = put.value;
                put.value = value;
                AddPut(input, put);
                bool isDone = Look(m_original, input);
                // Perhaps it must stay the same as another number that was equal before: then both
                const bool isSmall = old <= 3 || old == MaskOf(put.size);
                if (!IsGone(way) && guess != Guess::kAnything && !isSmall && AddEqualOnes(input, work, index, old, value))
                    isDone = Look(m_original, input);
                if (!IsGone(way))
                    return false;
                if (!isDone && repairs > 0)
                {
                    --repairs;
                    isDone = Repair(m_original, input, way, m_random, work.goal.loads);
                }
                if (!isDone)
                    return false;
                FindNewWays();
                RememberWay(way);
                m_kept.push_back(input);
                return true;
            }

            static bool AddEqualOnes(Input& input, const Work& work, size_t index, uint64_t old, uint64_t value)
            {
                bool isTwice = false;
                for (size_t i = 0; i < std::min<size_t>(48, work.sources.size()); ++i)
                {
                    Put other = work.sources[i].put;
                    if (i == index || other.value != old || other.size != work.sources[index].put.size || IsFractionSource(work.sources[i]))
                        continue;
                    other.value = value;
                    AddPut(input, other);
                    isTwice = true;
                }
                return isTwice;
            }

            // Several random changes at once, in one of the inputs that are kept
            void TryAnything()
            {
                if (m_kept.empty())
                    return;
                const Input from = m_kept[m_random() % m_kept.size()];
                if (!Look(m_original, from))
                    return;
                const RandomChanges changes(m_random);
                for (int k = 0; k < 40 && changes.ArePossible(); ++k)
                {
                    Input input = from;
                    changes.AddTo(input, m_random, 4);
                    if (Look(m_original, input) && FindNewWays())
                    {
                        m_kept.push_back(input);
                        return;
                    }
                }
            }

            PPCFunc* const m_original;
            std::vector<Input>& m_kept;
            const double m_end;
            Random m_random;
            size_t m_next = 0;  // the first input whose goals haven't been tried yet
            std::unordered_map<uint32_t, int> m_tries;
        };

        // The number that was used as an address came from somewhere. Finds the source that is nearest to it, or nullptr
        const Source* FindWild(const std::vector<Source>& sources)
        {
            // Records have up to 32 KB, and some functions count from the end of one
            constexpr uint32_t kBefore = 0x1000, kRange = 0x9000;
            const Source* best = nullptr;
            uint32_t leastDistance = 0;
            for (const Source& source : sources)
            {
                const uint32_t value = uint32_t(source.put.value), distance = g_wildAddress - value + kBefore;
                if (source.put.size < 4 || IsFractionSource(source) || source.put.kind == kUpperHalf || IsMemory(value) || distance >= kRange)
                    continue;
                if (!best || source.time > best->time || (source.time == best->time && distance < leastDistance))
                {
                    best = &source;
                    leastDistance = distance;
                }
            }
            return best;
        }

        // It was counted from somewhere: then an index was too large. One of the last numbers that are neither small nor an address
        const Source* FindLargeIndex(std::vector<Source>& sources, Random& random)
        {
            SortByTime(sources);
            std::vector<const Source*> large;
            constexpr uint64_t kSmall = 63;
            for (const Source& source : sources)
                if (!IsFractionSource(source) && source.put.kind != kUpperHalf && source.put.value > kSmall && !IsMemory(uint32_t(source.put.value)) &&
                    large.size() < 6)
                    large.push_back(&source);
            if (large.empty())
                return nullptr;
            return large[random() % 2 ? 0 : random() % large.size()];
        }
    }

    void Search(PPCFunc* original, std::vector<Input>& kept, double seconds)
    {
        const SearchMode mode;
        Searcher(original, kept, seconds).Run();
    }

    bool MakeTame(PPCFunc* original, Input& input)
    {
        const SearchMode mode;
        Random random{ Mix(input.seed * 41 + 3) };
        std::vector<Source> sources;
        constexpr int kMostNumbers = 80;
        for (int i = 0; i < kMostNumbers; ++i)
        {
            if (Look(original, input))
                return true;
            if (g_stopReason != kWildAddress)
                return false;
            FindSources({ 0, g_loadCount, g_calls.size(), g_written.size(), { 0, 0, 4 } }, sources);
            Put put;
            if (const Source* wild = FindWild(sources))
            {
                put = wild->put;
                put.value = RandomPointer(random);
            }
            else if (const Source* index = FindLargeIndex(sources, random))
            {
                put = index->put;
                put.value = random() % 4;
            }
            else
            {
                return false;
            }
            AddPut(input, put);
        }
        return false;
    }

    bool MakeItEnd(PPCFunc* original, Input& input)
    {
        const SearchMode mode;
        const Input old = input;
        if (!Look(original, input) && IsEndless() && LoopLeaver(original, input, kAnyWay, 0.5).Leave())
            return true;
        input = old;
        return false;
    }

    std::vector<Input> MakeVariants(PPCFunc* original, const Input& input, int count, Random& random)
    {
        const SearchMode mode;
        std::vector<Input> variants;
        if (!Look(original, input))
            return variants;
        for (int i = 0; i < count; ++i)
        {
            const RandomChanges changes(random);
            if (!changes.ArePossible())
                break;
            Input variant = input;
            variant.changes = i % 3 == 2;
            changes.AddTo(variant, random, 3);
            variants.push_back(variant);
        }
        return variants;
    }

    // One changed number for each input. If the native has read this number before the call, or doesn't read it at all, it will do something else
    std::vector<Input> MakeChangesDuringCalls(PPCFunc* original, const Input& input, std::set<uint64_t>& tried)
    {
        constexpr uint32_t kMostLoads = 30000;
        const SearchMode mode;
        std::vector<Input> variants;
        if (!Look(original, input) || g_calls.empty())
            return variants;
        Random random{ Mix(input.seed * 211 + 9) };
        size_t calls = 0;  // that were made before this load
        for (uint32_t i = 0; i < std::min(g_loadCount, kMostLoads); ++i)
        {
            const TwinLoad& load = g_loads[i];
            while (calls < g_calls.size() && g_calls[calls].loads <= i)
                ++calls;
            if (IsFixed(load.address) || IsStack(load.address))
                continue;
            // The last call before it that can have changed something
            size_t call = calls;
            while (call > 0 && !CanChangeMemory(g_calls[call - 1].target, g_calls[call - 1].isIndirect))
                --call;
            if (call-- == 0 || IsPlaceOfTable(load.address, g_calls[call].target))
                continue;
            if (!tried.insert(uint64_t(load.Site()) << 32 | g_calls[call].back).second)
                continue;
            // Another address for an address, and for all others every bit turned around: that shows in each test of a bit
            const int size = int(load.Bytes());
            const bool isPointer = size == 4 && IsMemory(uint32_t(load.value));
            const uint64_t value = isPointer ? RandomPointer(random) & ~(load.value & 15 ? 0u : 15u) : ~load.value & MaskOf(size);
            Input variant = input;
            variant.changes = false;
            AddPut(variant, { kChanged, uint8_t(size), load.address, value, uint32_t(call) });
            variants.push_back(variant);
        }
        return variants;
    }
}
