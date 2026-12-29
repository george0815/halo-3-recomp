// Where did the numbers come from that decided a branch?
//
// Nobody follows a number through the additions and shifts of a function here. It is much simpler, and works in most cases: the numbers that were
// loaded shortly before the comparison are likely to be the ones, above all if one of them is equal to one of its sides.
//
// For each such number it must be known how to give it another value the next time. For one in memory that is easy. But one on the function's own part of
// the stack was written there by somebody: by the function itself, or by a called function that got the address of the place.
#include "sources.h"

#include <algorithm>
#include <cmath>

namespace twin
{
    uint64_t MaskOf(int size)
    {
        return size == 8 ? ~0ull : (1ull << (size * 8)) - 1;
    }

    bool IsFractionSource(const Source& source)
    {
        return source.put.kind == kFractionAnswer || source.put.kind == kFraction;
    }

    namespace
    {
        constexpr uint32_t kNear = 40;     // so many loads before the comparison are always looked at ..
        constexpr uint32_t kFar = 4000;    // .. and so many if they are equal to one of its sides, and not by chance
        constexpr size_t kEnough = 48;     // sources
        constexpr uint64_t kSmall = 255;   // numbers up to this one are often equal by chance
        // The places of the ninth and later arguments, seen from r1
        constexpr uint32_t kNinthArgument = 84, kEndOfArguments = 148;

        class SourceFinder
        {
        public:
            SourceFinder(const Goal& goal, std::vector<Source>& sources)
                : m_goal(goal), m_sources(sources), m_calls(std::min(goal.calls, g_calls.size())), m_written(std::min(goal.written, g_written.size()))
            {
            }

            void Find()
            {
                m_sources.clear();
                FromLoads();
                FromAnswers();
                FromArguments();
            }

        private:
            // Is this number one side of the comparison?
            bool IsEqual(uint64_t value, int size) const
            {
                const TwinCompare& compare = m_goal.compare;
                if (compare.kind == 0)
                {
                    const double fraction = FloatOf(uint32_t(value));
                    return size == 4 && (fraction == DoubleOf(compare.a) || fraction == DoubleOf(compare.b));
                }
                const uint64_t mask = MaskOf(std::min(size, compare.kind));
                return ((value ^ compare.a) & mask) == 0 || ((value ^ compare.b) & mask) == 0;
            }

            void Add(const Put& put, uint32_t time)
            {
                for (const Source& known : m_sources)
                    if (known.put.kind == put.kind && known.put.where == put.where && known.put.call == put.call)
                        return;
                m_sources.push_back({ put, time, IsEqual(put.value, put.size) });
            }

            // From the newest load back to older ones
            void FromLoads()
            {
                const uint32_t end = m_goal.loads, oldest = end > kFar ? end - kFar : 0;
                for (uint32_t time = end; time-- > oldest && m_sources.size() <= kEnough;)
                {
                    const TwinLoad& load = g_loads[time & (kTwinLoads - 1)];
                    const int size = int(load.Bytes());
                    const bool isNear = end - time <= kNear;
                    if (!isNear && (!IsEqual(load.value, size) || load.value <= kSmall || load.value == MaskOf(size)))
                        continue;
                    if (IsFixed(load.address) || IsThread(load.address))
                        continue;
                    if (IsKeptArgument(load.address) && load.address < kStack + 80)
                        FromKeptArgument(load, time);
                    else if (IsOwnStack(load.address))
                        FromOwnStack(load, time);
                    else
                        FromMemory(load, time, isNear);
                }
            }

            // The function has put its own arguments away and got one back. Each has 8 bytes there, the upper half first
            void FromKeptArgument(const TwinLoad& load, uint32_t time)
            {
                const uint32_t distance = load.address - kStack - 16, index = distance / 8;
                PPCRegister* const all[] = { &g_start.r3, &g_start.r4, &g_start.r5, &g_start.r6, &g_start.r7, &g_start.r8, &g_start.r9, &g_start.r10 };
                const bool isUpper = (distance & 4) == 0;
                Add({ isUpper ? kUpperHalf : kRegister, 4, index, isUpper ? all[index]->u64 >> 32 : all[index]->u32 }, time);
            }

            // Has a stand-in written it? Then the newest one that did
            const Written* WhoHasWritten(uint32_t address) const
            {
                for (size_t k = m_written; k-- > 0;)
                    if (const Written& written = g_written[k]; address - written.address < written.size)
                        return &written;
                return nullptr;
            }

            void FromMemory(const TwinLoad& load, uint32_t time, bool isNear)
            {
                const uint8_t size = uint8_t(load.Bytes());
                if (const Written* written = WhoHasWritten(load.address))
                    Add({ kWritten, written->size, written->code, load.address == written->address && size == written->size ? load.value : 0 }, time);
                else
                    Add({ kMemory, size, load.address, load.value }, time);
                // If it was read once before, and a function was called in between, that one can have changed it
                if (isNear && !IsTable(load.address) && !IsTableList(load.address))
                    FromChange(load, time);
            }

            void FromChange(const TwinLoad& load, uint32_t time)
            {
                constexpr uint32_t kMostBack = 2000;
                for (size_t k = m_calls; k-- > 0;)
                {
                    // (Only quiet functions are left out here: a function of the system can wait, and then others go on)
                    const Call& call = g_calls[k];
                    const Facts* facts = FindFacts(call.target);
                    if (call.loads > time || (!call.isIndirect && facts && facts->isQuiet))
                        continue;
                    const uint32_t end = std::min(call.loads, g_loadCount);
                    for (uint32_t earlier = end; earlier-- > (end > kMostBack ? end - kMostBack : 0);)
                    {
                        const TwinLoad& other = g_loads[earlier & (kTwinLoads - 1)];
                        if (other.address < load.address + load.Bytes() && load.address < other.address + other.Bytes())
                        {
                            Add({ kChanged, uint8_t(load.Bytes()), load.address, load.value, uint32_t(k) }, time);
                            break;
                        }
                    }
                    return;
                }
            }

            // A place on the function's own part of the stack
            void FromOwnStack(const TwinLoad& load, uint32_t time)
            {
                const uint8_t size = uint8_t(load.Bytes());
                if (const Written* written = WhoHasWritten(load.address))
                {
                    const Put* put = FindPut(kWritten, written->code);
                    const bool isWhole = load.address == written->address && size == written->size;
                    Add({ kWritten, written->size, written->code, put ? put->value : isWhole ? load.value : 0 }, time);
                    return;
                }
                const Page* page = FindPage(load.address);
                if (!page || FromCopy(load, time))
                    return;
                // Nobody has written it, as far as this test knows. Then a called function has surely done that, one that got this place or one shortly
                // before it. If the function itself may have written it, only a place that was handed over nearly exactly is a good guess
                const uint32_t inPage = load.address % sizeof page->first;
                const uint64_t atStart = inPage + size <= sizeof page->first ? LoadBytes(page->first + inPage, size) : 0;
                const bool wasWritten = atStart != load.value || atStart == 0 || atStart == MaskOf(size);
                if (!FromPlaceHandedOver(load, time, wasWritten ? 64 : 4096) && !FromLaterArgument(load, time))
                    FromPlaceInside(load, time);
            }

            // It was copied there from somewhere else
            bool FromCopy(const TwinLoad& load, uint32_t time)
            {
                for (size_t k = g_copies.size(); k-- > 0;)
                    if (const Copy& copy = g_copies[k]; copy.loads <= time && load.address - copy.to < copy.size)
                    {
                        const uint32_t from = copy.from + (load.address - copy.to);
                        if (!IsOwnStack(from) && !IsFixed(from))
                            Add({ kMemory, uint8_t(load.Bytes()), from, load.value }, time);
                        return true;
                    }
                return false;
            }

            // Which arguments of a call count
            static uint32_t ArgumentsOf(const Call& call)
            {
                const Facts* facts = FindFacts(call.target);
                return call.isIndirect ? call.ready : facts ? facts->arguments : 0;
            }

            // If it is known at which places a function writes through this argument, it writes nowhere else. --wide: it may do so all the same
            static bool MayWrite(uint32_t target, int argument, uint32_t offset, uint32_t size)
            {
                const Facts* facts = FindFacts(target);
                if (g_options.writesAnywhere || !facts)
                    return true;
                bool isKnown = false;
                for (const Place& place : facts->writes)
                    if (place.argument == argument)
                    {
                        isKnown = true;
                        if (int64_t(offset) < place.offset + place.size && int64_t(offset) + size > place.offset)
                            return true;
                    }
                return !isKnown;
            }

            // The nearest place in front of it that one of the last 30 calls got
            bool FromPlaceHandedOver(const TwinLoad& load, uint32_t time, uint32_t farthest)
            {
                uint32_t least = farthest, code = 0;
                const size_t first = m_calls > 30 ? m_calls - 30 : 0;
                for (size_t k = m_calls; k-- > first;)
                {
                    const Call& call = g_calls[k];
                    for (int i = 0; i < 8; ++i)
                    {
                        const uint32_t distance = load.address - call.r[i];
                        if (!(ArgumentsOf(call) >> (i + 3) & 1) || !IsOwnStack(call.r[i]) || distance >= least)
                            continue;
                        if (!call.isIndirect && !MayWrite(call.target, i + 3, distance, load.Bytes()))
                            continue;
                        least = distance;
                        code = CodeOf(k, i + 3, int(distance));
                    }
                }
                if (least < farthest)
                    Add({ kWritten, uint8_t(load.Bytes()), code, load.value }, time);
                return least < farthest;
            }

            // Its address is the ninth argument of one of the last calls, or a later one
            bool FromLaterArgument(const TwinLoad& load, uint32_t time)
            {
                if (g_lastStackPointer == 0)
                    return false;
                for (uint32_t offset = kNinthArgument; offset < kEndOfArguments; offset += 4)
                {
                    const uint32_t at = g_lastStackPointer + offset;
                    const uint32_t distance = FindPage(at) ? load.address - Load32(at) : 64;
                    if (distance >= 64 || m_calls == 0)
                        continue;
                    const size_t first = m_calls > 4 ? m_calls - 4 : 0;
                    for (size_t k = m_calls; k-- > first;)
                        Add({ kWrittenNinth, uint8_t(load.Bytes()), uint32_t(k) << 16 | distance << 8 | offset, load.value }, time);
                    return true;
                }
                return false;
            }

            // Its address stands in a small structure that one of the last calls got
            void FromPlaceInside(const TwinLoad& load, uint32_t time)
            {
                const size_t first = m_calls > 6 ? m_calls - 6 : 0;
                for (size_t k = m_calls; k-- > first;)
                    for (int i = 0; i < 8; ++i)
                    {
                        const Call& call = g_calls[k];
                        const uint32_t structure = call.r[i];
                        if (!(call.isIndirect || (ArgumentsOf(call) >> (i + 3) & 1)) || !IsOwnStack(structure) || (structure & 3))
                            continue;
                        for (uint32_t offset = 0; offset < 128 && IsOwnStack(structure + offset + 3) && FindPage(structure + offset); offset += 4)
                            if (Load32(structure + offset) == load.address)
                            {
                                Add({ kWrittenInside, uint8_t(load.Bytes()), CodeOf(k, i + 3, int(offset)), load.value }, time);
                                return;
                            }
                    }
            }

            // What the last calls have given back
            void FromAnswers()
            {
                const size_t first = m_calls > 12 ? m_calls - 12 : 0;
                for (size_t k = m_calls; k-- > first;)
                {
                    const Call& call = g_calls[k];
                    if (call.hasAnswer)
                        Add({ kAnswer, 4, uint32_t(k), call.answer }, call.loads);
                    if (call.hasFraction)
                        Add({ kFractionAnswer, 4, uint32_t(k), BitsOf(call.fraction) }, call.loads);
                }
            }

            void FromArguments()
            {
                PPCRegister* const fractions[] = { &g_start.f1, &g_start.f2, &g_start.f3, &g_start.f4, &g_start.f5, &g_start.f6, &g_start.f7, &g_start.f8 };
                for (uint32_t i = 0; i < 8; ++i)
                {
                    if (g_tested->arguments >> (i + 3) & 1)
                        Add({ kRegister, 4, i, StartRegister(int(i)) }, 0);
                    if (g_tested->fractions >> (i + 1) & 1)
                        Add({ kFraction, 4, i, BitsOf(float(fractions[i]->f64)) }, 0);
                }
            }

            const Goal& m_goal;
            std::vector<Source>& m_sources;
            const size_t m_calls, m_written;  // how many there were at the goal
        };

        // Collects numbers for one source: each once, and never the one that it has already
        class ValueList
        {
        public:
            ValueList(const Source& source, std::vector<uint64_t>& values)
                : m_old(source.put.value), m_mask(MaskOf(source.put.size)), m_size(source.put.size), m_values(values)
            {
                m_values.clear();
            }
            void Add(uint64_t value)
            {
                value &= m_mask;
                if (value != m_old && std::find(m_values.begin(), m_values.end(), value) == m_values.end())
                    m_values.push_back(value);
            }
            void AddFraction(double value)
            {
                if (m_size == 4)
                    Add(BitsOf(float(value)));
            }

        private:
            const uint64_t m_old, m_mask;
            const int m_size;
            std::vector<uint64_t>& m_values;
        };

        // Two fractions were compared. Try the other side and the next numbers on both sides of it, and what an addition or a multiplication
        // in between would need
        void AddForFractions(const Source& source, const TwinCompare& compare, ValueList& list)
        {
            const double a = DoubleOf(compare.a), b = DoubleOf(compare.b), old = FloatOf(uint32_t(source.put.value)), missing = b - a;
            for (double side : { b, a })
            {
                list.AddFraction(side);
                list.AddFraction(std::nextafterf(float(side), 1e30f));
                list.AddFraction(std::nextafterf(float(side), -1e30f));
                list.AddFraction(side + 1);
                list.AddFraction(side - 1);
            }
            for (double change : { missing, -missing, 2 * missing, -2 * missing })
                list.AddFraction(old + change);
            if (a != 0)
                list.AddFraction(old * b / a);
            if (b != 0)
                list.AddFraction(old * a / b);
            for (double value : { -old, 0., 1., -1., 1000., -1000., 0.001 })
                list.AddFraction(value);
            if (IsFractionSource(source))
                return;
            // Perhaps it is a whole number in memory that was turned into a fraction
            constexpr double kLargest = 1e9;
            for (double side : { a, b })
                if (std::fabs(side) < kLargest)
                    for (int64_t change : { 0, 1, -1 })
                        list.Add(uint64_t(int64_t(side) + change));
            const uint64_t mask = MaskOf(source.put.size);
            for (uint64_t value : { uint64_t(0), uint64_t(1), uint64_t(30), uint64_t(60), mask, mask >> 1 })
                list.Add(value);
        }

        // Two whole numbers were compared
        void AddForWholeNumbers(const Source& source, const TwinCompare& compare, ValueList& list)
        {
            const uint64_t old = source.put.value, a = compare.a, b = compare.b, missing = b - a, mask = MaskOf(source.put.size);
            if (IsFractionSource(source))
            {
                // A fraction that was turned into a whole number
                const double side = double(int32_t(b));
                for (double value : { side, side + 1, side - 1, -1., 0., 1. })
                    list.AddFraction(value);
                return;
            }
            for (uint64_t value : { b, b + 1, b - 1, old + missing, old + missing + 1, old + missing - 1, old - missing, a, a + 1, a - 1, old ^ a ^ b,
                     uint64_t(0), uint64_t(1), mask, old + 1, old - 1, uint64_t(2), uint64_t(3), mask >> 1, (mask >> 1) + 1 })
                list.Add(value);
            // Only the upper 4 of 8 bytes were compared
            if (source.put.size == 8)
                list.Add(b << 32 | (old & 0xFFFFFFFF));
            constexpr size_t kMostHidden = 120;
            const std::vector<uint32_t>& hidden = g_tested->hiddenNumbers;
            for (size_t i = 0; i < std::min(hidden.size(), kMostHidden); ++i)
                list.Add(hidden[i]);
        }

        void AddAnything(const Source& source, Random& random, ValueList& list)
        {
            const bool isFraction = IsFractionSource(source);
            const int size = source.put.size;
            if (!isFraction)
            {
                // The function's own numbers; with more than 40 of them a random choice. The next ones on both sides only for the first few
                const std::vector<uint32_t>& numbers = g_tested->numbers;
                constexpr size_t kMostNumbers = 40;
                for (size_t i = 0; i < std::min(numbers.size(), kMostNumbers); ++i)
                {
                    const uint32_t number = numbers[numbers.size() > kMostNumbers ? random() % numbers.size() : i];
                    list.Add(number);
                    if (i < 12)
                    {
                        list.Add(number + 1);
                        list.Add(number - 1);
                    }
                }
                list.Add(RandomPointer(random));
            }
            for (int i = 0; i < 6; ++i)
            {
                if (!isFraction)
                    list.Add(size == 8 ? uint64_t(RandomWord(random)) << 32 | RandomWord(random)
                            : size == 4 ? RandomWord(random)
                                        : RandomSmall(random, size * 8));
                if (size == 4)
                    list.Add(RandomFraction(random));
            }
        }
    }

    void FindSources(const Goal& goal, std::vector<Source>& sources)
    {
        SourceFinder(goal, sources).Find();
        // The game's own tables come last: a difference that needs another number in one of them proves nothing
        const auto IsInTable = [](const Source& source) { return (source.put.kind == kMemory || source.put.kind == kChanged) && IsTable(source.put.where); };
        std::stable_sort(sources.begin(), sources.end(), [&](const Source& x, const Source& y) {
            if (IsInTable(x) != IsInTable(y))
                return IsInTable(y);
            return x.isEqual != y.isEqual ? x.isEqual : x.time > y.time;
        });
    }

    void SortByTime(std::vector<Source>& sources)
    {
        std::stable_sort(sources.begin(), sources.end(), [](const Source& x, const Source& y) { return x.time > y.time; });
    }

    void ListValues(const Source& source, const Goal& goal, Guess guess, Random& random, std::vector<uint64_t>& values)
    {
        ValueList list(source, values);
        if (guess == Guess::kFromComparison && goal.compare.kind == 0)
            AddForFractions(source, goal.compare, list);
        else if (guess == Guess::kFromComparison)
            AddForWholeNumbers(source, goal.compare, list);
        else if (guess == Guess::kAnything)
            AddAnything(source, random, list);
        else if (!IsFractionSource(source))
            for (int i = 0; i < source.put.size * 8; ++i)
                list.Add(source.put.value ^ 1ull << i);
    }

    Goal GoalAtEnd(uint32_t way)
    {
        return { way, g_loadCount, g_calls.size(), g_written.size(), g_compares[6] };  // (nearly all comparisons are kept in cr6)
    }

    RandomChanges::RandomChanges(Random& random) : m_point(GoalAtEnd(0))
    {
        if (g_loadCount)
            m_point.loads = 1 + uint32_t(random() % g_loadCount);
        FindSources(m_point, m_sources);
    }

    void RandomChanges::AddTo(Input& input, Random& random, int most) const
    {
        std::vector<uint64_t> values;
        for (uint64_t left = 1 + random() % uint64_t(most); left-- > 0;)
        {
            const Source& source = m_sources[random() % m_sources.size()];
            ListValues(source, m_point, random() % 2 ? Guess::kAnything : Guess::kFromComparison, random, values);
            if (values.empty())
                continue;
            Put put = source.put;
            put.value = values[random() % values.size()];
            AddPut(input, put);
        }
    }
}
