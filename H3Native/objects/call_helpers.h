// Small helpers for functions that read and change the game's memory and call other functions of the game.
//
//   using namespace h3::native::objects::call_helpers;   inside an anonymous namespace of the .cpp file
//
// The game's memory is reached by address (a uint32_t), so most helpers take one: Real(address) reads a float there,
// StoreFloat(address, value) writes one. H3Native/README.md explains the rest.

#pragma once

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"

#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);  // the console's: a value that each thread has for itself
PPC_EXTERN_FUNC(sub_8260A380);
PPC_EXTERN_FUNC(sub_82147618);  // device_begin_command_part
PPC_EXTERN_FUNC(sub_8224DAC0);  // script_arguments_evaluate

namespace h3::native::objects::call_helpers
{
    // "Nothing": no object, no tag, no entry
    inline constexpr uint32_t kNone = 0xFFFFFFFF;

    // Slots of the thread's own storage that hold one of the game's tables or states each
    inline constexpr uint32_t kActors = 92, kPlayers = 96, kProps = 104, kGame = 128, kTargets = 144, kActorSquads = 160,
                              kGameTime = 188, kTrackings = 360, kRandomSeed = 700;

    // Numbers that the game keeps in its read-only memory
    inline constexpr uint32_t kZero = 0x8202251C, kOne = 0x820221FC, kHalf = 0x82022DC0, kLargest = 0x82021694;
    inline constexpr uint32_t kRandomToUnit = 0x82000B34;  // 0.000015259022: makes 0..65535 to 0..1
    inline constexpr uint32_t kAlmostNothing = 0x8202490C;  // a shorter direction has no useful direction
    inline constexpr uint32_t kZeroVector = 0x8203AA90;     // three zeros

    // Reads a float from the game's memory
    inline double Real(uint32_t address) { return double(LoadFloat(address)); }
    // Read numbers that can be below 0
    inline int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    inline int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }

    // The same as a whole register: the game's processor fills the upper bits of a register with the sign
    inline uint32_t SignedShort(uint32_t address) { return uint32_t(int32_t(Short(address))); }
    inline uint32_t SignedByte(uint32_t address) { return uint32_t(Byte(address)); }

    // The lower 16 or 8 bits of a number, with their sign, as a whole register
    inline uint32_t Signed16(uint32_t number) { return uint32_t(int32_t(int16_t(number))); }
    inline uint32_t Signed8(uint32_t number) { return uint32_t(int32_t(int8_t(number))); }

    // An object's entry in the table of all objects: 16 bytes {.., +2 bits, +3 type, .., +12 its data}
    inline uint32_t ObjectEntry(const PPCContext& ctx, uint32_t object)
    {
        return Load32(TlsSlot(ctx, game::tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    inline uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(ObjectEntry(ctx, object) + 12); }
    // Where the content of a tag starts. Tags are the game's data files: one for each kind of object, weapon, ...
    inline uint32_t TagData(uint32_t tag) { return RawTagAddress(tag); }
    // An element of a table: the table's address, which element, and how large each one is
    inline uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    inline uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(TlsSlot(ctx, slot), handle, size);
    }
    // An AI character's data
    inline uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kActors, handle, 2700); }

    inline void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    inline void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    inline void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    inline void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    // A whole register: the console's are 64 bits wide
    inline void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }

    // For functions with any number of values, such as those that put numbers into a text. The first eight values come in
    // registers; this puts them on the stack, where the rest already is, from the one with this number (0 = r3) on.
    // Returns where they begin: the list that the called function walks through
    inline uint32_t StoreArgumentList(PPCContext& ctx, uint32_t first)
    {
        const uint32_t places = ctx.r1.u32 + 16;  // the caller always leaves room for all eight, 8 bytes each
        for (uint32_t i = first; i < 8; ++i)
            Store64(places + i * 8, h3::native::detail::ArgumentRegister(ctx, int(i)).u64);
        return places + first * 8;
    }

    // The four users of a console one after the other: 0, 1, 2, 3, and then NONE
    [[gnu::always_inline]] inline uint32_t NextUser(uint32_t user) { return user + 1 > 3 ? kNone : user + 1; }

    // A whole number (it may be below 0) as a real one, with as many digits as the console keeps
    [[gnu::always_inline]] inline double ToReal(uint32_t number) { return Single(double(int32_t(number))); }

    // And back: what comes after the point is cut off
    [[gnu::always_inline]] inline uint32_t ToWhole(double number) { return uint32_t(h3::native::cseries::ppc::Fctiwz(number)); }

    // Calls one of the functions that a thing brings along. Menus, buttons, cameras and many others begin with the address of a list of their
    // own functions, 4 bytes each; `at` is the place in this list, in bytes. The thing itself is always the first argument
    template <typename... Args>
    [[gnu::always_inline]] inline uint32_t CallMethod(PPCContext& ctx, uint8_t* base, uint32_t thing, uint32_t at, Args... args)
    {
        return CallIndirect(ctx, base, Load32(Load32(thing) + at), thing, args...);
    }

    // Copies whole words, in order
    inline void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The same, byte by byte, for any number of bytes
    [[gnu::always_inline]] inline void CopyBytes(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            Store8(to + i, Load8(from + i));
    }

    // Sets so many bytes to 0
    [[gnu::always_inline]] inline void SetToZero(uint32_t address, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            Store8(address + i, 0);
    }

    // Writes the same number into so many words of 4 bytes
    [[gnu::always_inline]] inline void FillWords(uint32_t address, uint32_t value, uint32_t words)
    {
        for (uint32_t i = 0; i < words; ++i)
            Store32(address + i * 4, value);
    }

    // Many functions answer yes or no in the lowest byte only
    inline bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // Shifts right as the console does: by 32 or more, nothing is left (in C++ that would be undefined). To the left, for one
    // bit: ShiftBit
    inline uint32_t ShiftRight(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value >> (by & 63); }

    // The next random number of a seed, as a whole; its upper 16 bits are the ones to use.
    // The game has one seed for what happens (TlsSlot(ctx, kRandomSeed)), and another for what is only seen and heard
    // (h3::hooks::LocalRandomSeedAddress()), so that pictures and sounds can't change the game itself
    inline uint32_t NextRandom(uint32_t seed)
    {
        uint32_t next = Load32(seed) * 0x19660D + 0x3C6EF35F;
        Store32(seed, next);
        return next;
    }
    // The same as a number from 0 to 1
    inline double NextRandomUnit(uint32_t seed)
    {
        return Single(Single(double(NextRandom(seed) >> 16)) * Real(kRandomToUnit));
    }
    // The same as a whole number from 0 to count - 1
    inline uint32_t NextRandomBelow(uint32_t seed, int32_t count)
    {
        return (NextRandom(seed) >> 16) * uint32_t(count) >> 16;
    }

    // Keeps a number between 0 and 1. A number that isn't one (NaN) becomes 0, as in the original
    inline double ClampToUnit(double value)
    {
        if (!(value > Real(kZero)))
            return Real(kZero);
        return value < Real(kOne) ? value : Real(kOne);
    }

    // Gives a piece of memory back to the store that this thread uses.
    //   kind: a number that says what it was used for
    inline uint32_t ReleaseMemory(PPCContext& ctx, uint8_t* base, uint32_t memoryAt, uint32_t size, uint32_t kind)
    {
        const uint32_t store = Call(ctx, base, __imp__KeTlsGetValue, Load32(0x827CE55C));
        return Call(ctx, base, sub_8260A380, store, Load32(memoryAt), size, kind);
    }
    // The end of an object that has functions of its own: its first word is the address of their list, +4 its size. Bit 0 of
    // `how` also gives its memory back
    inline void ReleaseSelf(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t how, uint32_t kind)
    {
        if ((how & 1) == 0)
            return;
        const uint32_t store = Call(ctx, base, __imp__KeTlsGetValue, Load32(0x827CE55C));
        Call(ctx, base, sub_8260A380, store, object, uint32_t(Load16(object + 4)), kind);
    }

    // Prepares a search through all objects of some types (one bit for each type). object_iterator_next then moves it on and
    // leaves the object's data at +0 and its handle at +20
    inline void BeginObjectSearch(uint32_t search, uint32_t types)
    {
        Store32(search, 0);
        Store32(search + 4, types);
        for (uint32_t i = 8; i <= 16; i += 4)
            Store32(search + i, 0);
        Store32(search + 20, kNone);
        Store32(search + 24, 0x86868686);  // marks a search that was prepared
    }

    // Prepares a walk through all entries of a table, for data_iterator_next: {table, handle of the last one, its index}
    inline void BeginTableSearch(uint32_t search, uint32_t table)
    {
        Store32(search, table);
        Store32(search + 4, kNone);
        Store32(search + 8, kNone);
    }

    // Is an animation playing?
    //   animation {+0 which tag, .., +10 which animation in it, .., +17 switched on}
    inline bool AnimationIsPlaying(uint32_t animation)
    {
        return Load8(animation + 17) != 0 && Load32(animation) != kNone && Load16(animation + 10) < 0x8000;
    }

    // Gives one of the registers that functions must leave as they were (r14 to r31, f14 to f31) a value, and puts the old one back at the
    // end. Only needed where a called function reads what the original's registers left on the stack
    class KeptRegister
    {
    public:
        KeptRegister(PPCRegister& kept, uint32_t value) : reg(kept), before(kept.u64) { reg.u64 = value; }
        // The same for one of those with fractions (f14 to f31)
        KeptRegister(PPCRegister& kept, double value) : reg(kept), before(kept.u64) { reg.f64 = value; }
        ~KeptRegister() { reg.u64 = before; }
        KeptRegister(const KeptRegister&) = delete;
        KeptRegister& operator=(const KeptRegister&) = delete;

    private:
        PPCRegister& reg;
        const uint64_t before;
    };

    // The address of the graphics chip's state, through which everything is drawn
    inline constexpr uint32_t kDevice = 0x828C4694;

    // Reads one register, all 64 bits of it, from the game's memory
    inline uint64_t Load64(uint32_t address) { return uint64_t(Load32(address)) << 32 | Load32(address + 4); }

    // Where the next command for the graphics chip goes. Each is written behind the last word, so the place is one word before.
    // Makes room if there isn't enough
    inline uint32_t CommandPlace(PPCContext& ctx, uint8_t* base, uint32_t device)
    {
        const uint32_t place = Load32(device + 48);
        return place > Load32(device + 56) ? Call(ctx, base, sub_82147618, device) : place;
    }

    // An address as the graphics chip counts it: some parts of the memory lie 4096 bytes further there
    inline uint32_t ChipPlace(uint32_t address) { return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF); }

    // Tells the graphics chip which parts of the picture to draw now, when it is drawn in several pieces; and whether it may skip
    // what an earlier pass found hidden.
    //   left: how many such settings are active inside each other
    // Returns what the original leaves in r3
    inline uint32_t SendPieces(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t left)
    {
        constexpr uint32_t kSetPieces = 0xC0006000, kSetVisible = 0xC0006100;
        const uint32_t pieces = Load32(device + 10932), visible = Load32(device + 10936), bits = Load8(device + 10940);
        Store8(device + 12179, left);
        if (pieces == 0 && visible == 0)
        {
            // Nothing special. Hidden parts may only be skipped if nothing speaks against it, and if the five things that this
            // depends on are the same as in that pass
            const auto AllSame = [&] {
                for (uint32_t i = 0; i < 20; i += 4)
                    if (const uint32_t now = Load32(device + 12432 + i); Load32(device + 12720 + i) != now && now != 0)
                        return false;
                return true;
            };
            bool skip = false;
            if ((bits & 0x0C) == 0 && left == 0)
                skip = (bits & 0x10) != 0 || ((bits & 0x20) != 0 && AllSame());
            Store32(device + 12708, 0);
            Store32(device + 12704, 0);
            Store32(device + 12700, kNone);
            Store8(device + 10940, (bits & 0xFE) | (skip ? 1 : 0));
        }
        else
        {
            Store32(device + 12700, pieces);
            Store32(device + 12704, visible);
            Store32(device + 12708, 1);
            Store8(device + 10940, bits & 0xFE);
        }
        const bool full = Load32(device + 48) > Load32(device + 56);
        uint32_t place = CommandPlace(ctx, base, device);
        const uint32_t result = full ? place : device;
        for (const uint32_t word : {kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)})
            Store32(place += 4, word);
        Store32(device + 48, place);
        return result;
    }

    // Before the graphics chip gets another small program (shader): notes until when the last one is in use, because its memory
    // must not be used again before that. Gives what the last called function leaves in r3
    inline uint32_t NoteShaderUse(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t last)
    {
        if (Load32(device + 10908) != 0)
        {
            Store32(last + 8, Load32(device + 10908));
            return device;
        }
        if ((Load32(device + 10912) & Load32(last)) == 0)
            return device;
        GuestFrame frame(ctx, base, 48);
        uint32_t note = Load32(device + 13508);
        if (note >= Load32(device + 13512))
            note = Call(ctx, base, sub_825AA870, device);
        // The highest bit is whatever was on the stack, as in the original
        const uint32_t words = frame.Address(0);
        Store32(words, (Load32(words) & 0x80000000) | last >> 2);
        Store32(words + 4, kNone);
        Copy(note, words, 8);
        Store32(device + 13508, note + 8);
        return note;
    }

    // Gives the graphics chip the numbers that belong to a shader {two words of bits that say which of our own they replace, ..,
    // +16 how many bytes follow, +20 three lists}. Gives what the last called function leaves in r3, or `result`
    inline uint32_t SetShaderNumbers(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t changedAt, uint32_t numbers,
                                     uint32_t result)
    {
        const uint32_t values = device + 1152;
        Store64(changedAt, Load64(changedAt) & ~Load64(numbers));
        if (Load64(numbers + 8) != 0)
            Store64(device + 32, Load64(device + 32) | uint64_t(1) << 56);
        uint32_t at = numbers + 20;
        const uint32_t end = Load32(numbers + 16) + at;
        // The first list, up to an empty entry, is for somebody else
        while (at < end)
        {
            const uint32_t count = Load16(at + 2);
            at += 4;
            if (count == 0)
                break;
            at += 4;
        }
        // The second one: {where, +2 how many words} and the words
        while (at < end)
        {
            const uint32_t where = Load16(at), bytes = Load16(at + 2) * 4;
            at += 4;
            if (bytes == 0)
                break;
            result = Call(ctx, base, sub_8258E090, values + where, at, bytes);
            at += bytes;
        }
        // The third one: words of which only some bits are changed {which bits stay, +4 which are set}
        while (at < end)
        {
            uint32_t where = Load16(at) + values, count = Load16(at + 2);
            at += 4;
            if (count == 0)
                break;
            do
            {
                Store32(where, (Load32(where) & Load32(at)) | Load32(at + 4));
                at += 8;
                where += 4;
                count = (count - 2) & 0xFFFF;
            } while (count != 0);
        }
        return result;
    }

    // Things that lie exactly on each other flicker. So what comes next is drawn a tiny bit closer
    inline void DrawCloser(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kLess = 0x828C46BC, kLessNow = 0x828C46AF, kPushBack = 0x828C46D0, kPushed = 0x8281DAB0;
        constexpr uint32_t kLessPart = 0x82032938;
        const uint32_t less = Load8(kLess);
        if (Load32(kPushed) == 2 && less == Load8(kLessNow))
            return;  // it is set like that already
        GuestFrame frame(ctx, base, 48);
        const uint32_t first = frame.Address(0), second = frame.Address(4);
        const double push = Single(Real(kPushBack) * Real(less != 0 ? kLessPart : kOne));
        Store8(kLessNow, less);
        Store32(kPushed, 2);
        Call(ctx, base, sub_821689E8, Load32(kDevice), 0u);
        StoreFloat(first, push);
        StoreFloat(second, push);
        Call(ctx, base, sub_82168A58, Load32(kDevice), Load32(first));
        Call(ctx, base, sub_82168B00, Load32(kDevice), Load32(second));
    }

    // Compares two texts, letter by letter: 0 if they are the same, otherwise the difference of the first letters that aren't
    inline uint32_t CompareTexts(uint32_t one, uint32_t two)
    {
        while (true)
        {
            const uint32_t letter = Load8(one), difference = letter - Load8(two);
            if (letter == 0 || difference != 0)
                return difference;
            one++;
            two++;
        }
    }

    // Compares some bytes: 0 if they are the same, otherwise the difference of the first two that aren't
    inline uint32_t CompareBytes(uint32_t one, uint32_t two, uint32_t count)
    {
        for (uint32_t i = 0; i < count; i++)
        {
            if (const uint32_t difference = uint32_t(Load8(one + i)) - Load8(two + i); difference != 0)
                return difference;
        }
        return 0;
    }

    // The arguments that a script gives to one of the game's script functions, or 0 when they aren't ready: the thread has to work
    // them out first, and calls the function again afterwards
    inline uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t threadId, uint32_t isFirstTime)
    {
        constexpr uint32_t kFunctions = 0x8273E758;  // table of the script functions {.., +12 how many arguments, +14 their types}
        const uint32_t function = Load32(kFunctions + uint32_t(int16_t(which)) * 4);
        return Call(ctx, base, sub_8224DAC0, threadId, uint32_t(Load16(function + 12)), function + 14, isFirstTime);
    }
}
