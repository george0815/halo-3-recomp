// What happens when the original or its native calls another function.
//
// The called function doesn't run. A stand-in takes its place, so that only the two functions themselves are compared. For the original the stand-in
// notes the call with all its arguments. For the native it compares the call with the one that the original has made at the same place. Then it does
// what the real function could have done: it writes to the places that the real one writes to (facts.py knows them), and gives an answer. All of that is
// made from the seed and the number of the call, so both runs get the same.
//
// Some functions do run: copying and filling memory, and those that the native doesn't call because it does their work itself.
#include "twin.h"

#include <algorithm>
#include <cstdio>

namespace twin
{
    std::vector<Call> g_calls;
    size_t g_callsOfNative;
    bool g_wasChanged;
    std::vector<Written> g_written;
    std::vector<Copy> g_copies;
    uint32_t g_lastStackPointer;
    char g_kind;
    std::string g_difference;

    namespace
    {
        constexpr uint32_t kCopyMemory = 0x8258E090, kFillMemory = 0x8258E5C0;  // (to, from, size), (to, value, size)
        constexpr uint32_t kMostCalls = 3000;
        constexpr int kMostDepth = 200;  // of functions that run for real
        constexpr uint32_t kWordsAtPlace = 6;
        int g_depth;

        // Everything about the call that is going on
        struct CallNow
        {
            CallNow(PPCContext& context, uint32_t target, bool isIndirect, int given);

            PPCContext& context;
            const uint32_t target;
            const bool isIndirect;
            const Facts& facts;
            uint32_t arguments = 0;  // which of r3 to r10 count (bit 3 is r3)
            const size_t index;      // which call of this run it is
            PPCRegister* const r[8] = { &context.r3, &context.r4, &context.r5, &context.r6, &context.r7, &context.r8, &context.r9, &context.r10 };
            PPCRegister* const f[8] = { &context.f1, &context.f2, &context.f3, &context.f4, &context.f5, &context.f6, &context.f7, &context.f8 };

            bool Counts(int i) const { return (arguments >> (i + 3) & 1) != 0; }
            bool CountsFraction(int i) const { return (facts.fractions >> (i + 1) & 1) != 0; }
            bool IsCopy() const { return !isIndirect && target == kCopyMemory; }
            bool IsFill() const { return !isIndirect && target == kFillMemory; }
        };

        const Facts& FactsForCall(uint32_t target, bool isIndirect)
        {
            static const Facts unknown;
            static const Facts throughPointer = [] { Facts facts; facts.changesF1 = false; return facts; }();
            const Facts* found = isIndirect ? &throughPointer : FindFacts(target);
            return found ? *found : unknown;
        }

        CallNow::CallNow(PPCContext& context, uint32_t target, bool isIndirect, int given)
            : context(context), target(target), isIndirect(isIndirect), facts(FactsForCall(target, isIndirect)),
              index(g_isNative ? g_callsOfNative : g_calls.size())
        {
            // Nobody can say what a function behind a pointer looks at: so all that it is given
            arguments = isIndirect ? ((1u << given) - 1) << 3 : facts.arguments;
        }

        [[noreturn]] void Differ(char kind, const std::string& text)
        {
            g_kind = kind;
            g_difference = "call " + std::to_string(g_callsOfNative) + ": " + text;
            Stop(kDifference);
        }

        std::string NameOf(uint32_t target, bool isIndirect)
        {
            return (isIndirect ? "*" : "") + Hex(target);
        }

        // ---- for -v
        void ShowCall(const CallNow& call)
        {
            printf("  %s call %zu: %s (", g_isNative ? "native  " : "original", call.index, NameOf(call.target, call.isIndirect).c_str());
            for (int i = 0; i < 8; ++i)
                if (call.Counts(i))
                    printf("r%d=%08X ", i + 3, call.r[i]->u32);
            for (int i = 0; i < 8; ++i)
                if (call.CountsFraction(i))
                    printf("f%d=%g ", i + 1, call.f[i]->f64);
            puts(")");
            // What stands on the own stack behind an address that it hands over: up to the first place that nobody has written
            for (int i = 0; i < 8; ++i)
            {
                const uint32_t at = call.r[i]->u32 & ~3u;
                if (!call.Counts(i) || !IsOwnStack(at) || !ContentOf(at, 4).mask)
                    continue;
                printf("      r%d:", i + 3);
                for (uint32_t offset = 0; offset < 64 && at + offset < kStack; offset += 4)
                {
                    const Content content = ContentOf(at + offset, 4);
                    if (!content.mask)
                        break;
                    printf(" %08X", uint32_t(content.value));
                }
                puts("");
            }
        }

        // ---- the original: note everything about the call
        // Copying memory reads all of it, in pieces of 4 bytes
        const std::vector<Place>& PlacesRead(const CallNow& call)
        {
            static std::vector<Place> places;
            if (!call.IsCopy())
                return call.facts.reads;
            places.clear();
            constexpr uint32_t kMostCopied = 0x4000;
            if (const uint32_t size = call.r[2]->u32; size < kMostCopied)
                for (uint32_t at = 0; at < size; at += 4)
                    places.push_back({ 4, uint8_t(std::min(size - at, 4u)), false, false, int16_t(at) });
            return places;
        }

        void NoteContent(const CallNow& call, Call& noted)
        {
            constexpr Content kNothing{ 0, 0 };
            for (int i = 0; i < 8; ++i)
                for (uint32_t word = 0; word < kWordsAtPlace; ++word)
                    noted.firstWords.push_back(
                        call.Counts(i) && IsOwnStack(call.r[i]->u32) ? ContentOf(call.r[i]->u32 + word * 4, 4) : kNothing);
            for (const Place& place : PlacesRead(call))
                noted.content.push_back(ContentOf(call.r[place.argument - 3]->u32 + place.offset, place.size));
            // Behind a pointer: at least the first word at each place that was surely meant for the function
            if (call.isIndirect)
                for (int i = 0; i < 8; ++i)
                    noted.content.push_back(noted.ready >> (i + 3) & 1 && IsOwnStack(call.r[i]->u32) ? ContentOf(call.r[i]->u32, 4) : kNothing);
        }

        // One of the numbers that were read just before gets a new value during the call. A native that has kept the old one, where the original
        // reads it again, will do something else from here on
        void ChooseChange(const CallNow& call, Call& noted)
        {
            Random random{ Mix(g_input->seed * 31 + call.index) };
            if (!g_input->changes || g_loadCount == 0 || random() % 3 != 0 || (!call.isIndirect && call.facts.isQuiet))
                return;
            const uint32_t back = uint32_t(random() % std::min(g_loadCount, 64u));
            const uint32_t address = g_loads[(g_loadCount - 1 - back) & (kTwinLoads - 1)].address & ~3u;
            if (IsFixed(address) || IsStack(address) || IsPlaceOfTable(address, call.target))
                return;
            noted.hasChange = true;
            noted.changedAddress = address;
            noted.changedValue = RandomWord(random);
        }

        void NoteCall(const CallNow& call)
        {
            if (g_calls.size() > kMostCalls * g_options.limits)
                Stop(kTooManyCalls);
            g_calls.emplace_back();
            Call& noted = g_calls.back();
            noted.target = call.target;
            noted.isIndirect = call.isIndirect;
            noted.back = uint32_t(call.context.lr);
            noted.ready = call.isIndirect ? RegistersBeforeCall(noted.back) : 0;
            noted.loads = g_loadCount;
            for (int i = 0; i < 8; ++i)
            {
                noted.r[i] = call.r[i]->u32;
                noted.upper[i] = uint32_t(call.r[i]->u64 >> 32);
                noted.f[i] = call.f[i]->f64;
            }
            if (!g_searches)
                NoteContent(call, noted);
            ChooseChange(call, noted);
        }

        // ---- the native: is it the same call?
        // Its own place on the stack may lie somewhere else than the original's, as long as it is known what the called function does with it. If that isn't
        // known, the first words there must be the same, as far as both have written them
        bool IsAsGood(const CallNow& call, const Call& wanted, int i)
        {
            for (const std::vector<Place>* places : { &call.facts.writes, &call.facts.reads })
                for (const Place& place : *places)
                    if (place.argument == i + 3)
                        return true;
            for (uint32_t word = 0; word < kWordsAtPlace; ++word)
            {
                const Content want = wanted.firstWords[size_t(i) * kWordsAtPlace + word], is = ContentOf(call.r[i]->u32 + word * 4, 4);
                const bool isSame = ((want.value ^ is.value) & want.mask & is.mask) == 0;
                if (!isSame && !(IsOwnStack(uint32_t(want.value)) && IsOwnStack(uint32_t(is.value))))
                    return false;
            }
            return true;
        }

        void CompareArguments(const CallNow& call, const Call& wanted)
        {
            const std::string name = NameOf(call.target, call.isIndirect);
            const auto Say = [&](char kind, const std::string& which, const std::string& native, const std::string& original) {
                Differ(kind, name + " " + which + " native " + native + ", original " + original);
            };
            for (int i = 0; i < 8; ++i)
            {
                const uint32_t is = call.r[i]->u32, want = wanted.r[i];
                // A native hands 0 to a function behind a pointer where it knows of no argument
                if (!call.Counts(i) || SameWord(is, want) || (call.isIndirect && i > 0 && is == 0))
                    continue;
                const bool isOwnPlace = IsOwnStack(is) && IsOwnStack(want);
                if (!isOwnPlace || !IsAsGood(call, wanted, i))
                    Say(isOwnPlace ? 'S' : 'A', "r" + std::to_string(i + 3), Hex(is), Hex(want));
            }
            if (!call.isIndirect)
                for (int i = 0; i < 8; ++i)
                    if (const uint32_t is = uint32_t(call.r[i]->u64 >> 32); (call.facts.wholeArguments >> (i + 3) & 1) && is != wanted.upper[i])
                        Say('U', "upper half of r" + std::to_string(i + 3), Hex(is), Hex(wanted.upper[i]));
            for (int i = 0; i < 8; ++i)
                if (call.CountsFraction(i) && !SameFraction(call.f[i]->f64, wanted.f[i]))
                    Say('A', "f" + std::to_string(i + 1), std::to_string(call.f[i]->f64), std::to_string(wanted.f[i]));
        }

        // What does the called function find in the places that it reads?
        void CompareContent(const CallNow& call, const Call& wanted)
        {
            const std::vector<Place>& places = PlacesRead(call);
            for (size_t k = 0; k < places.size() && k < wanted.content.size(); ++k)
            {
                const Place& place = places[k];
                const Content want = wanted.content[k];
                if (!want.mask || !call.Counts(place.argument - 3))
                    continue;
                const uint32_t address = call.r[place.argument - 3]->u32 + place.offset;
                const uint64_t is = ContentOf(address, place.size).value;
                if (((is ^ want.value) & want.mask) == 0 || (place.size == 4 && IsNaN(uint32_t(is)) && IsNaN(uint32_t(want.value))))
                    continue;
                char text[160];
                snprintf(text, sizeof text, "%08X reads %d bytes at r%d%+d (%08X): native %llX, original %llX", call.target, place.size, place.argument,
                    place.offset, address, static_cast<unsigned long long>(is), static_cast<unsigned long long>(want.value));
                Differ('B', text);
            }
            if (!call.isIndirect)
                return;
            for (int i = 0; i < 8; ++i)
            {
                const Content want = wanted.content[size_t(i)];
                if (!want.mask || !IsOwnStack(call.r[i]->u32))
                    continue;
                const uint32_t is = uint32_t(ContentOf(call.r[i]->u32, 4).value), wantedWord = uint32_t(want.value);
                if (((is ^ wantedWord) & uint32_t(want.mask)) == 0 || (IsNaN(is) && IsNaN(wantedWord)))
                    continue;
                Differ('B', NameOf(call.target, true) + " gets at r" + std::to_string(i + 3) + " native " + Hex(is) + ", original " + Hex(wantedWord));
            }
        }

        void CompareCall(const CallNow& call)
        {
            const std::string name = NameOf(call.target, call.isIndirect);
            if (g_callsOfNative >= g_calls.size())
                Differ('C', "native calls " + name + ", the original nothing more");
            const Call& wanted = g_calls[g_callsOfNative];
            if (wanted.target != call.target || wanted.isIndirect != call.isIndirect)
                Differ('C', "native calls " + name + ", original " + NameOf(wanted.target, wanted.isIndirect));
            CompareArguments(call, wanted);
            CompareContent(call, wanted);
        }

        // ---- what the called function does
        // Numbers that change somewhere else during the call: by chance (ChooseChange), or because the search wants it
        void ChangeMemory(const CallNow& call)
        {
            const Call& noted = g_calls[call.index];
            if (noted.hasChange)
            {
                StoreBytes(noted.changedAddress, noted.changedValue, 4);
                g_wasChanged |= g_isNative;
            }
            for (const Put& put : g_input->puts)
                if (put.kind == kChanged && put.call == call.index)
                {
                    StoreBytes(put.where, put.value, put.size);
                    g_wasChanged |= g_isNative;
                }
        }

        void CopyOrFill(const CallNow& call, PPCFunc* real)
        {
            if (!g_isNative && call.IsCopy())
            {
                constexpr size_t kMostCopies = 4000;
                if (g_copies.size() > kMostCopies)
                    g_copies.clear();
                g_copies.push_back({ call.r[0]->u32, call.r[1]->u32, call.r[2]->u32, g_loadCount });
            }
            // A size that is made up can be anything
            constexpr uint32_t kMostBytes = 0x8000;
            if (call.r[2]->u32 >= kMostBytes)
                return;
            // --fill: another number than the wanted one. Then it shows if only one of the two stores the same number there once more
            const uint64_t value = call.r[1]->u64;
            if (g_options.fillsWrongly && call.IsFill())
                call.r[1]->u64 = (value ^ 0xA5) & 0xFF;
            real(call.context, g_memory);
            if (g_options.fillsWrongly && call.IsFill())
                call.r[1]->u64 = value;
        }

        void WriteTo(uint32_t address, uint64_t value, int size, uint32_t code)
        {
            StoreBytes(address, value, size);
            if (!g_isNative)
                g_written.push_back({ address, uint8_t(size), code });
        }

        // The places that the real function writes to. Now and then only those that it writes in any case: many functions leave early
        void WriteKnownPlaces(const CallNow& call, std::vector<uint32_t>& done)
        {
            const bool leavesEarly = Mix(g_input->seed * 53 + call.index) % 5 == 0;
            for (const Place& place : call.facts.writes)
            {
                const uint32_t address = call.r[place.argument - 3]->u32 + place.offset;
                if (!call.Counts(place.argument - 3) || (leavesEarly && !place.isAlways) || IsFixed(address))
                    continue;
                const uint32_t code = CodeOf(call.index, place.argument, place.offset);
                Random random{ Mix(g_input->seed * 59 + code) };
                uint64_t value = place.isFraction ? RandomFraction(random) : place.size >= 4 ? RandomWord(random) : RandomSmall(random, place.size * 8);
                if (place.size == 8 && !place.isFraction)
                    value = value << 32 | RandomWord(random);
                if (const Put* put = FindPut(kWritten, code))
                    value = put->value;
                WriteTo(address, value, place.size, code);
                done.push_back(code);
            }
        }

        // The word at an address on the own stack is another such address: gives that one, or 0
        uint32_t OwnPlaceFrom(uint32_t at)
        {
            if (!IsOwnStack(at) || !IsOwnStack(at + 3))
                return 0;
            const uint32_t address = Load32(at);
            return IsOwnStack(address) ? address : 0;
        }

        // Places that only the search knows about: it has seen that the original reads something there that nobody has written
        void WriteFoundPlaces(const CallNow& call, const std::vector<uint32_t>& done)
        {
            for (const Put& put : g_input->puts)
                if (put.kind == kWritten && put.where >> 16 == call.index && std::find(done.begin(), done.end(), put.where) == done.end())
                    if (const uint32_t address = call.r[ArgumentOf(put.where) - 3]->u32 + uint32_t(OffsetOf(put.where)); IsOwnStack(address))
                        WriteTo(address, put.value, put.size, put.where);
            for (const Put& put : g_input->puts)
                if (put.kind == kWrittenInside && put.where >> 16 == call.index)
                    if (const uint32_t address = OwnPlaceFrom(call.r[ArgumentOf(put.where) - 3]->u32 + uint32_t(OffsetOf(put.where))))
                        StoreBytes(address, put.value, put.size);
        }

        // The ninth argument and later ones lie on the stack
        void WriteBehindLaterArguments(const CallNow& call)
        {
            for (const Put& put : g_input->puts)
                if (put.kind == kWrittenNinth && put.where >> 16 == call.index)
                    if (const uint32_t address = OwnPlaceFrom(call.context.r1.u32 + (put.where & 0xFF)))
                        if (const uint32_t place = address + (put.where >> 8 & 0xFF); IsOwnStack(place))
                            StoreBytes(place, put.value, put.size);
        }

        // Nobody knows what a function behind a pointer writes: so mostly one word at each place on the stack that it gets
        void WriteBehindPointer(const CallNow& call)
        {
            if (!call.isIndirect || Mix(g_input->seed * 53 + call.index) % 5 == 0)
                return;
            for (int i = 0; i < 8; ++i)
            {
                const uint32_t address = call.r[i]->u32;
                if (!(g_calls[call.index].ready >> (i + 3) & 1) || !IsOwnStack(address) || (address & 3))
                    continue;
                const uint32_t code = CodeOf(call.index, i + 3, 0);
                Random random{ Mix(g_input->seed * 59 + code) };
                uint64_t value = RandomWord(random);
                if (const Put* put = FindPut(kWritten, code))
                    value = put->value;
                WriteTo(address, value, 4, code);
            }
        }

        void GiveAnswer(const CallNow& call)
        {
            Random random{ Mix(g_input->seed * 7919 + call.index * 131 + call.target) };
            if (call.facts.changesR3)
            {
                // Mostly 0 ("no", "nothing"), 1 ("yes") or an address
                const uint32_t dice = random() % 10;
                uint64_t answer = dice < 3 ? 0 : dice < 5 ? 1 : dice < 8 ? RandomPointer(random) : RandomWord(random);
                if (const Put* put = FindPut(kAnswer, uint32_t(call.index)))
                    answer = put->value;
                if (call.facts.hasWholeAnswer && answer >> 32 == 0)
                {
                    Random upper{ Mix(g_input->seed * 7907 + call.index) };
                    answer |= (upper() % 2 ? upper() : upper() % 3) << 32;
                }
                call.context.r3.u64 = answer;
            }
            if (call.facts.changesF1)
            {
                float answer = FloatOf(RandomFraction(random));
                if (const Put* put = FindPut(kFractionAnswer, uint32_t(call.index)))
                    answer = FloatOf(uint32_t(put->value));
                call.context.f1.f64 = answer;
            }
            if (g_isNative)
                return;
            Call& noted = g_calls[call.index];
            noted.hasAnswer = call.facts.changesR3;
            noted.hasFraction = call.facts.changesF1;
            noted.answer = call.context.r3.u32;
            noted.fraction = noted.hasFraction ? float(call.context.f1.f64) : 0;
        }

        // Clearing a place on its own stack is a function's own business: the native may do that without a call. What lies there is compared when
        // somebody reads it
        bool FillsOwnStack(const CallNow& call)
        {
            const uint32_t to = call.r[0]->u32, size = call.r[2]->u32;
            return call.IsFill() && size < 0x10000 && IsOwnStack(to) && (size == 0 || IsOwnStack(to + size - 1));
        }

        // given: how many arguments a call through a pointer has. real: the called function itself, nullptr for one of the console's system
        void HandleCall(PPCContext& context, uint32_t target, bool isIndirect, int given, PPCFunc* real)
        {
            const Busy busy;
            const CallNow call(context, target, isIndirect, given);
            if (FillsOwnStack(call))
            {
                if (g_options.isVerbose)
                    printf("  %s clears %u bytes of its stack at %08X\n", g_isNative ? "native  " : "original", call.r[2]->u32, call.r[0]->u32);
                real(context, g_memory);
                return;
            }
            if (g_options.isVerbose)
                ShowCall(call);
            if (g_isNative)
                CompareCall(call);
            else
                NoteCall(call);

            ChangeMemory(call);
            if (call.IsCopy() || call.IsFill())
            {
                CopyOrFill(call, real);
            }
            else
            {
                if (!g_isNative)
                    g_lastStackPointer = context.r1.u32;
                WriteBehindLaterArguments(call);
                std::vector<uint32_t> done;
                WriteKnownPlaces(call, done);
                WriteFoundPlaces(call, done);
                WriteBehindPointer(call);
                GiveAnswer(call);
            }
            if (g_isNative)
                ++g_callsOfNative;
        }
    }

    void BeginCalls()
    {
        g_calls.clear();
        g_written.clear();
        g_copies.clear();
        g_callsOfNative = 0;
        g_wasChanged = false;
        g_lowAddress = 0;
        g_depth = 0;
        g_kind = 0;
        g_difference.clear();
    }

    // The bytes of a place as one number. On the own stack only those count that were written since the start, and not the registers of the caller,
    // which lie at the top
    Content ContentOf(uint32_t address, int size)
    {
        Content content{ 0, 0 };
        for (int i = 0; i < size; ++i)
        {
            const uint32_t at = address + uint32_t(i);
            content.value <<= 8;
            content.mask <<= 8;
            const Page* page = FindPage(at);
            if (!page)
                continue;
            content.value |= g_memory[at];
            const bool wasWritten = at < kStack - g_tested->roomForRegisters && g_memory[at] != page->first[at % sizeof page->first];
            if (!IsOwnStack(at) || wasWritten)
                content.mask |= 0xFF;
        }
        return content;
    }

    bool CanChangeMemory(uint32_t target, bool isIndirect)
    {
        if (isIndirect)
            return true;
        const Facts* facts = FindFacts(target);
        return target != kCopyMemory && target != kFillMemory && !(facts && (facts->isHarmless || facts->isQuiet));
    }

    // "Not a number", the result of 0 / 0. There are many of them, and which one comes out may differ between two ways of working out the same
    bool IsNaN(uint32_t bits)
    {
        return (bits & 0x7F800000) == 0x7F800000 && (bits & 0x7FFFFF) != 0;
    }
    // The processors of the console and of a PC set one bit of a NaN at different times. It can come up in a whole number, too, if that is really a
    // fraction that is handed on
    bool SameWord(uint32_t a, uint32_t b)
    {
        constexpr uint32_t kQuiet = 0x400000;
        return a == b || ((a ^ b) == kQuiet && IsNaN(a) && IsNaN(b));
    }
    bool SameFraction(double a, double b)
    {
        return a == b || (a != a && b != b);
    }

    void FellBack()
    {
        Stop(kFellBack);
    }

    // Does the native call this function, too? If it doesn't, it does the work itself, so the function runs, and what it does is compared
    static bool IsCalledByNative(uint32_t target)
    {
        const std::vector<uint32_t>& calls = g_tested->callsOfNative;
        return std::find(calls.begin(), calls.end(), target) != calls.end();
    }
}

void twinIndirect(PPCContext& ctx, uint8_t*, uint32_t target, int arguments)
{
    twin::HandleCall(ctx, target, true, arguments, nullptr);
}

// Every call of a fixed function comes here (stand_ins.cpp). real: the original, or nullptr for a function of the console's system
void twinCall(PPCContext& __restrict ctx, uint8_t* base, uint32_t target, PPCFunc* real)
{
    if (real == nullptr || twin::IsCalledByNative(target))
    {
        twin::HandleCall(ctx, target, false, 0, real);
        return;
    }
    if (++twin::g_depth > twin::kMostDepth)
        twin::Stop(twin::kTooManyCalls);
    real(ctx, base);
    --twin::g_depth;
}
