// Functions that make a new element in one of the game's lists and fill it in: a script's thread, a particle system, what
// an actor knows about somebody...
//
// The game keeps almost everything in "data arrays": lists of a fixed size, whose elements are used again. An element is
// named by a handle: the lower half is its number, the upper half a "salt" that changes each time, so that an old handle
// is noticed. Making one is always the same (DatumNewCall below): find a free place, mark it as used, empty it, give it a
// salt.
//
// The original functions store some things in single bytes and others in whole words. To compare the two versions, only
// what is there at the end matters. So these functions write into a FlatMemory, a map from address to byte, and hand it
// all over at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // Guest reads through the stores made so far, and the final contents of every stored byte (see the file comment).
    class FlatMemory
    {
    public:
        uint8_t Load8(uint32_t address) const
        {
            auto found = m_bytes.find(address);
            return found != m_bytes.end() ? found->second : objects::Load8(address);
        }
        // A word or halfword none of whose bytes were stored is read whole (as StoreOverlay does: NONE pointers read
        // past 4 GB, not wrapped). Numbers are read as the game has them: the highest byte first. What was stored is
        // taken from our copy, the rest from the game's memory
        uint16_t Load16(uint32_t address) const
        {
            if (!Stored(address, 2))
                return objects::Load16(address);
            return uint16_t(Load8(address) << 8 | Load8(address + 1));
        }
        uint32_t Load32(uint32_t address) const
        {
            if (!Stored(address, 4))
                return objects::Load32(address);
            return uint32_t(Load16(address)) << 16 | Load16(address + 2);
        }
        // The same four bytes, taken as a float
        float LoadFloat(uint32_t address) const
        {
            uint32_t bits = Load32(address);
            float value;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        // Stores go into our copy only
        void Store8(uint32_t address, uint8_t value) { m_bytes[address] = value; }
        void Store16(uint32_t address, uint16_t value) { Bytes(address, value, 2); }
        void Store32(uint32_t address, uint32_t value) { Bytes(address, value, 4); }
        // Stores a register: 64 bits, the upper half first
        void Store64(uint32_t address, uint64_t value)
        {
            Store32(address, uint32_t(value >> 32));
            Store32(address + 4, uint32_t(value));
        }

        // Records the final contents: a word at each 4-aligned address whose four bytes were all stored, single bytes
        // elsewhere.
        void Flush(GuestStores& stores) const
        {
            for (auto it = m_bytes.begin(); it != m_bytes.end();)
            {
                uint32_t address = it->first;
                // Four bytes in a row that make up a word: hand them over as one
                if ((address & 3) == 0 && m_bytes.count(address + 1) && m_bytes.count(address + 2) && m_bytes.count(address + 3))
                {
                    stores.Store32(address, Load32(address));
                    std::advance(it, 4);
                    continue;
                }
                stores.Store8(address, it->second);
                ++it;
            }
        }

    private:
        // Whether any of these bytes was stored before
        bool Stored(uint32_t address, uint32_t size) const
        {
            if (m_bytes.empty())
                return false;
            for (uint32_t i = 0; i < size; i++)
                if (m_bytes.count(address + i))
                    return true;
            return false;
        }
        // Takes a number apart into bytes, the highest first, as the console does
        void Bytes(uint32_t address, uint32_t value, uint32_t size)
        {
            for (uint32_t i = 0; i < size; i++)
                m_bytes[address + i] = uint8_t(value >> (8 * (size - 1 - i)));
        }

        // What was stored so far: address and byte
        std::map<uint32_t, uint8_t> m_bytes;
    };

    // At the end: writes the stores, when this version is the one that counts
    std::optional<uint32_t> Finish(const FlatMemory& memory, GuestStores& stores, std::optional<uint32_t> result)
    {
        if (result)
            memory.Flush(stores);
        return result;
    }

    // What a function leaves on the stack: the registers in the list, and the return address
    void SaveGprLr(FlatMemory& memory, uint32_t sp, uint32_t lr, std::initializer_list<uint64_t> registers)
    {
        // The original leaves its registers on the stack; so do we
        uint32_t at = sp - 8 - 8 * uint32_t(registers.size());
        for (uint64_t value : registers)
        {
            memory.Store64(at, value);
            at += 8;
        }
        memory.Store32(sp - 8, lr);
    }

    // The same with the registers as they are at our own beginning
    void SaveEntryGprLr(FlatMemory& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            memory.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    namespace da = h3::native::cseries::data_array;

    constexpr uint32_t kMaxScan = 0x100000;       // free-index scan steps (a longer one is stale)
    constexpr uint32_t kMaxElementBytes = 0x10000;  // as datum_new's native

    // Takes a free place in one of the game's arrays. The original calls a function for this (datum_new), which
    // leaves some registers on the stack; so do we. Returns the handle, or -1 when the array is full; no value
    // when it can't be right
    std::optional<uint32_t> DatumNewCall(FlatMemory& memory, GuestStores& stores, Run run, uint32_t sp, uint32_t lr, uint64_t r29,
        uint64_t r30, uint64_t r31, uint32_t array)
    {
        // What the original function leaves on the stack
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(sp - 112, sp);
        int32_t first = int32_t(memory.Load32(array + da::kFirstUnallocated));
        int32_t index = int32_t(memory.Load32(array + da::kNextIndex));
        bool found = false;
        // There may be a free place among those that have been used already: look from where the last search ended
        if (index < first)
        {
            uint32_t bits = memory.Load32(array + da::kActiveBits);
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > kMaxScan)
                    return std::nullopt;
                // >> 5 picks the word (32 bits in each), & 31 the bit
                uint32_t word = memory.Load32(bits + (uint32_t(index >> 5) << 2));
                if (((word >> (uint32_t(index) & 31)) & 1) == 0)
                {
                    found = index != -1;
                    break;
                }
                index++;
                if (index >= int32_t(memory.Load32(array + da::kFirstUnallocated)))
                    break;
            }
        }
        // None: take the first place that was never used, if there is one
        if (!found)
        {
            if (first >= int32_t(memory.Load32(array + da::kMaximumCount)))
                return 0xFFFFFFFFu;
            index = first;
            if (first == -1)
                return 0xFFFFFFFFu;
        }
        // Each array has its own size of element. A size that can't be right is left to the original
        uint32_t size = memory.Load32(array + da::kElementBytes);
        if (size > kMaxElementBytes || size < 2)
            return std::nullopt;
        uint32_t element = size * uint32_t(index) + memory.Load32(array + da::kElements);
        // Only for the tests: say which memory may change
        if (run == Run::Check)
        {
            if (array >= 0x10000)
                stores.Watch(array + da::kNextIndex, 16);
            if (element >= 0x10000)
                stores.Watch(element, size);
        }
        // Mark it as used
        uint32_t bitsWord = memory.Load32(array + da::kActiveBits) + (uint32_t(index >> 5) << 2);
        memory.Store32(bitsWord, memory.Load32(bitsWord) | 1u << (uint32_t(index) & 31));
        // Count it, and note where to search next time
        uint32_t count = memory.Load32(array + da::kActualCount) + 1;
        int32_t firstNow = int32_t(memory.Load32(array + da::kFirstUnallocated));
        memory.Store32(array + da::kNextIndex, uint32_t(index + 1));
        memory.Store32(array + da::kActualCount, count);
        if (!(firstNow > index))
            memory.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
        uint32_t clear = memory.Load32(array + da::kElementBytes);
        if (clear > kMaxElementBytes)
            return std::nullopt;
        // Empty it
        for (uint32_t i = 0; i < clear; i++)
            memory.Store8(element + i, 0);
        // The salt goes up each time, and starts again at 0x8000. It is never 0: that means "free"
        if (memory.Load16(array + da::kNextSalt) == 0xFFFF)
            memory.Store16(array + da::kNextSalt, 0x8000);
        memory.Store16(element, memory.Load16(array + da::kNextSalt));
        memory.Store16(array + da::kNextSalt, uint16_t(memory.Load16(array + da::kNextSalt) + 1));
        // The handle: salt above, number below
        return uint32_t(memory.Load16(element)) << 16 | uint32_t(index);
    }

    constexpr uint32_t kElementsOffset = 68;  // data array: the elements

    // A data array element by handle (index = the low half), with the array read through memory.
    uint32_t Element(const FlatMemory& memory, uint32_t array, uint32_t handle, uint32_t size)
    {
        return memory.Load32(array + kElementsOffset) + (handle & 0xFFFF) * size;
    }

    uint64_t Zext(uint32_t value) { return value; }

    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kLimitsDefinition = 0x828C43A8;  // how many of each kind of effect there may be
    constexpr uint32_t kRoomBytes440 = 0x8319A42C;  // whether there was still room
    constexpr uint32_t kRoomByte596 = 0x8319A443;  // whether there was still room
    constexpr uint32_t kRoomBytes340 = 0x8319A434;  // whether there was still room
    constexpr uint32_t kRoomBytes400 = 0x8319A448;  // whether there was still room
    constexpr uint32_t kArray425C = 0x828C425C;  // the physics bodies, 144 bytes each
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMax = 0x82021694;  // the largest number there is
    constexpr uint32_t kRealOneOver65535 = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kReal65535 = 0x82000A80;  // 65535.0

    // The game's random step (seed x 0x19660D + 0x3C6EF35F).
    constexpr uint32_t kRandomMultiplier = 0x0019660D;
    constexpr uint32_t kRandomIncrement = 0x3C6EF35F;

    // The limit row's count for the definition's table at offset and slot: the array's count + 1 must not pass it
    // (unsigned).
    bool HasRoom(const FlatMemory& memory, uint32_t array, uint32_t tableOffset, uint32_t slot)
    {
        // Each kind of effect may only have so many at once; a definition holds a table with the limits
        uint32_t body = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
        uint32_t limit = memory.Load32(memory.Load32(body + tableOffset) + (slot << 4) + 12);
        return !(memory.Load32(array + da::kActualCount) + 1 > limit);
    }
}

// Makes a new thread for a script: it remembers where the script is, while it waits for something.
//   In:  r3 kind; r4 which script, or NONE
//   Out: r3 = thread, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(820AADA8, hs_thread_record_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = objects::TlsSlot(ctx, 108);
    // Take a new entry in the list of running scripts
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x820AADCC, Zext(tls), 108, ctx.r4.u64, array);
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, objects::TlsSlot(ctx, 108), *handle, 1316);
    uint32_t key = ctx.r4.u32;
    // Nothing on its stack yet, and no result
    memory.Store16(e + 16, 0);
    for (uint32_t o = 36; o <= 52; o += 4)
        memory.Store32(e + o, 0);
    memory.Store16(e + 50, 0xFFFF);
    memory.Store16(e + 48, 0xFFFF);
    memory.Store32(e + 40, 0xFFFFFFFF);
    memory.Store32(e + 36, 0xFFFFFFFF);
    // Then who it belongs to, and everything else at its beginning
    memory.Store8(e + 28, uint8_t(ctx.r3.u32));
    memory.Store16(e + 2, uint16_t(key));
    memory.Store16(e + 4, 0xFFFF);
    memory.Store8(e + 29, 0);
    memory.Store32(e + 24, *handle);
    memory.Store32(e + 32, 0);
    memory.Store8(e + 30, 0);
    memory.Store8(e + 31, 0);
    uint32_t value = 0;
    // A script that is "dormant" sleeps until another one wakes it: -2 means that
    if (key != 0xFFFFFFFF)
    {
        uint32_t entries = memory.Load32(memory.Load32(kScenario) + 1016);
        if (memory.Load16(entries + key * 52 + 32) == 1)
            value = 0xFFFFFFFE;
    }
    memory.Store32(e + 8, value);
    return Finish(memory, stores, handle);
})

// A new, empty list of objects: its handle, or -1 when there are too many
namespace
{
    // The original calls a function for this (object_list_new), which leaves some registers on the stack; so do
    // we
    std::optional<uint32_t> Tls460EntryNew(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31)
    {
        uint32_t frame = sp - 112;
        // The original leaves its registers on the stack; so do we
        SaveGprLr(memory, sp, lr, { r30, r31 });
        memory.Store32(frame, sp);
        uint32_t tls = objects::Load32(ctx.r13.u32);
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x821203A4, r29, 460, Zext(tls), memory.Load32(tls + 460));
        if (!handle || *handle == 0xFFFFFFFF)
            return handle;
        uint32_t gate = memory.Load32(tls + 336);
        uint32_t e = Element(memory, memory.Load32(tls + 460), *handle, 12);
        // Empty: nobody uses it, and it has no first link
        memory.Store16(e + 6, 0);
        memory.Store32(e + 8, 0xFFFFFFFF);
        // Tell the script system that there is something to clean up
        memory.Store8(gate + 2, 1);
        return handle;
    }
}

// Makes an empty list of objects for a script.
//   Out: r3 = list, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82120380, object_list_new, {
    FlatMemory memory;
    return Finish(memory, stores,
        Tls460EntryNew(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64));
})

namespace
{
    // Puts an object into such a list. The original calls a function for this (object_list_link_new), which
    // leaves some registers on the stack; so do we
    std::optional<uint32_t> Tls620EntryLinkNew(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31, uint32_t r3, uint64_t r4)
    {
        uint32_t frame = sp - 112;
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(frame, sp);
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t owners = memory.Load32(tls + 460);
        // Three times four is 12, the size of a list
        uint32_t ownerOffset = ((((r3 & 0xFFFF) << 1) + (r3 & 0xFFFF)) << 2) & 0xFFFFFFFC;
        uint64_t ownerRegister = Zext(memory.Load32(owners + kElementsOffset)) + Zext(ownerOffset);
        uint32_t owner = uint32_t(ownerRegister);
        uint32_t array = memory.Load32(tls + 620);
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82120444, r4, ownerRegister, Zext(array), array);
        if (!handle)
            return std::nullopt;
        if (*handle != 0xFFFFFFFF)
        {
            uint32_t e = memory.Load32(array + 36) * (*handle & 0xFFFF) + memory.Load32(array + kElementsOffset);
            // Put it at the head of the list: it points to the one that was first
            memory.Store32(e + 4, uint32_t(r4));
            memory.Store32(e + 8, memory.Load32(owner + 8));
            memory.Store32(owner + 8, *handle);
        }
        // One more
        memory.Store16(owner + 6, uint16_t(memory.Load16(owner + 6) + 1));
        return handle;
    }
}

// Adds an object to a script's list.
//   In:  r3 list; r4 object
//   Out: r3 = the new link, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82120400, object_list_link_new, {
    FlatMemory memory;
    return Finish(memory, stores,
        Tls620EntryLinkNew(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, ctx.r3.u32,
            ctx.r4.u64));
})

// Makes a list with the units of all players, for scripts: "players()".
//   Out: r3 = list, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82120288, players_list_new, {
    constexpr uint32_t kTlsPlayers = 96;
    constexpr uint32_t kPlayerBytes = 880;
    constexpr int32_t kMaxUnits = 28;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 192;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    // An empty list
    std::optional<uint32_t> list = Tls460EntryNew(memory, stores, run, ctx, frame, 0x82120298, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64);
    if (!list)
        return std::nullopt;
    if (*list == 0xFFFFFFFF)
        return Finish(memory, stores, list);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    int32_t count = 0;
    // Note all players who have a body
    uint32_t players = memory.Load32(tls + kTlsPlayers);
    uint32_t handle = h3::native::cseries::DataNextHandle(players, 0xFFFFFFFF);
    while (handle != 0xFFFFFFFF)
    {
        // +40 is the player's unit (the body)
        players = memory.Load32(tls + kTlsPlayers);
        uint32_t unit = memory.Load32(Element(memory, players, handle, kPlayerBytes) + 40);
        if (unit != 0xFFFFFFFF)
        {
            if (count >= kMaxUnits)
                // One more; the original counts with 16 bits
                return std::nullopt;
            memory.Store32(frame + 80 + uint32_t(count) * 4, unit);
            count = int16_t(uint16_t(count + 1));
        }
        // Go on to the next one, and make its handle
        int32_t index = h3::native::cseries::DataNextIndex(players, int32_t((handle + 1) & 0xFFFF));
        handle = 0xFFFFFFFF;
        if (index != -1)
            handle = uint32_t(memory.Load16(memory.Load32(players + 36) * uint32_t(index) + memory.Load32(players + kElementsOffset))) << 16 |
                uint32_t(index);
    }
    // Each one is added at the head: so begin with the last one, that they come in the right order
    for (int32_t i = int16_t(uint16_t(count - 1)); i >= 0; i = int16_t(uint16_t(i - 1)))
    {
        std::optional<uint32_t> linked = Tls620EntryLinkNew(memory, stores, run, ctx, frame, 0x82120360, Zext(tls), kTlsPlayers,
            uint64_t(int64_t(i)), *list, Zext(memory.Load32(frame + 80 + uint32_t(i) * 4)));
        if (!linked)
            return std::nullopt;
    }
    return Finish(memory, stores, list);
})

// Gives an effect a place to remember a surface on which its particles appear, if its definition wants that.
//   In:  r3 a record about it {+8 tag, +124 the place}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8223B868, effect_geometry_sample_new_if_flagged, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t record = ctx.r3.u32;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(record + 8) << 3) & 0x7FFF8) + 4);
    // Does it want one?
    uint32_t flags = memory.Load32(definition);
    if (((flags >> 10) & 1) == 0 && ((flags >> 11) & 1) == 0)
        return Finish(memory, stores, ctx.r3.u32);
    uint32_t slot = memory.Load8(definition + 20);
    uint32_t array = objects::TlsSlot(ctx, 440);
    // There are too many already. Note that, for whoever measures it
    if (!HasRoom(memory, array, 72, slot))
    {
        memory.Store8(kRoomBytes440 + slot, 0);
        return Finish(memory, stores, array);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x8223B8F4, ctx.r29.u64, ctx.r3.u64, Zext(definition), array);
    if (!handle)
        return std::nullopt;
    memory.Store32(record + 124, *handle);
    memory.Store8(kRoomBytes440 + memory.Load8(definition + 20), 1);
    return Finish(memory, stores, handle);
})

// Adds a number to a list that belongs to something (an impact, probably). The list is made with the first one.
//   In:  r3 owner {+8, +16 its list}; r4 number
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821B9E60, value_list_append, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    uint32_t owner = ctx.r3.u32;
    uint32_t result = ctx.r3.u32;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // It has none yet
    if (memory.Load32(owner + 16) == 0xFFFFFFFF)
    {
        // Take a new, empty list, and note in it whom it belongs to
        uint32_t source = memory.Load32(owner + 8);
        std::optional<uint32_t> handle =
            DatumNewCall(memory, stores, run, frame, 0x821B9E94, Zext(tls), 492, ctx.r3.u64, memory.Load32(tls + 492));
        if (!handle)
            return std::nullopt;
        uint32_t list = Element(memory, memory.Load32(tls + 492), *handle, 136);
        // The list starts without anything in it. The owner remembers which list it has
        memory.Store32(list + 132, source);
        memory.Store16(list + 2, 0);
        memory.Store32(owner + 16, *handle);
        result = *handle;
    }
    uint32_t list = Element(memory, memory.Load32(tls + 492), memory.Load32(owner + 16), 136);
    // The first word is for the count; the numbers come after it
    int32_t count = int16_t(memory.Load16(list + 2));
    memory.Store32(list + ((uint32_t(count + 1) << 2) & 0xFFFFFFFC), ctx.r4.u32);
    memory.Store16(list + 2, uint16_t(memory.Load16(list + 2) + 1));
    return Finish(memory, stores, result);
})

// Makes the record of a new physics body.
//   In:  r3 the object it belongs to
//   Out: r3 = physics body
// (name unconfirmed)
H3_REPLACE_STORES(82250618, physics_body_record_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t array = memory.Load32(kArray425C);
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82250640, ctx.r29.u64, ctx.r3.u64, Zext(array), array);
    if (!handle)
        return std::nullopt;
    uint32_t e = Element(memory, array, *handle, 144);
    // Can't happen
    if (e == 0)
        return Finish(memory, stores, handle);
    // Nothing is known about it yet (NONE in every link, and 0 in every counter)
    memory.Store32(e + 8, ctx.r3.u32);
    memory.Store32(e + 4, 0);
    memory.Store8(e + 12, 0xFF);
    memory.Store8(e + 13, 0xFF);
    memory.Store8(e + 14, 0);
    memory.Store32(e + 16, 0xFFFFFFFF);
    // Zero for the counters; +124 gets only its highest bit
    memory.Store32(e + 116, 0);
    memory.Store32(e + 120, 0);
    memory.Store32(e + 124, 0x80000000);
    memory.Store32(e + 128, 0);
    memory.Store32(e + 132, 0);
    memory.Store32(e + 136, 0);
    // A few records of the physics library, that point to each other; the highest bit says that they aren't to be
    // freed
    uint32_t head = e + 32;
    if (head == 0)
        return Finish(memory, stores, handle);
    // The list's head: it points to the room right behind it, where its first few entries fit
    memory.Store32(head + 4, 0);
    memory.Store32(head + 0, head + 12);
    memory.Store32(head + 8, 0x80000001);
    memory.Store32(head + 12, 0);
    memory.Store32(head + 16, 0);
    memory.Store32(head + 20, 0x80000000);
    memory.Store32(head + 28, 0);
    // A second list, with room for four
    memory.Store32(head + 32, 0x80000004);
    memory.Store32(head + 24, head + 36);
    memory.Store32(head + 76, 0);
    return Finish(memory, stores, handle);
})

// Makes a record in which an actor notes what it knows about somebody ("prop reference").
//   In:  r3 the prop: what a whole group of actors knows about it
//   Out: r3 = prop reference, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82557150, prop_reference_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveEntryGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint64_t propRegister = Zext(memory.Load32(memory.Load32(tls + 144) + kElementsOffset)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 196;
    uint32_t prop = uint32_t(propRegister);
    // Take a new entry in the list of prop references
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x82557184, 104, Zext(tls), propRegister, memory.Load32(tls + 104));
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, memory.Load32(tls + 104), *handle, 60);
    // Nothing is known yet: it was never seen, and is very far away
    uint32_t zero = objects::Load32(kRealZero), max = objects::Load32(kRealMax);
    memory.Store32(e + 24, zero);
    memory.Store16(e + 32, 0);
    memory.Store16(e + 34, 0);
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 6, 0xFF);
    // Which object it is, and what kind
    memory.Store32(e + 16, memory.Load32(prop + 8));
    memory.Store8(e + 2, uint8_t(memory.Load16(prop + 2)));
    uint16_t kind = memory.Load16(prop + 4);
    // It counts as very far away until somebody looks
    memory.Store32(e + 52, max);
    memory.Store32(e + 56, zero);
    // Nothing is linked to it yet
    memory.Store32(e + 12, 0xFFFFFFFF);
    memory.Store32(e + 8, 0xFFFFFFFF);
    memory.Store8(e + 31, 0);
    memory.Store8(e + 30, 4);
    memory.Store8(e + 29, 0);
    memory.Store32(e + 36, 0xFFFFFFFF);
    // Which kind of thing it is, from what the group knows about it
    memory.Store8(e + 28, uint8_t(kind));
    memory.Store32(e + 40, 0xFFFFFFFF);
    memory.Store32(e + 44, 0xFFFFFFFF);
    memory.Store32(e + 48, 0xFFFFFFFF);
    memory.Store8(e + 7, 0);
    memory.Store8(e + 3, 0);
    memory.Store8(e + 4, 0);
    memory.Store8(e + 5, 0);
    // Hand all of it over to the game's memory at once
    return Finish(memory, stores, handle);
})

// Makes a new point of a contrail (the trail of a rocket or a banshee), with four random numbers by which it differs
// from the others.
//   In:  r3 the contrail {+28 its random seed}
//   Out: r3 = point, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(822B5E68, contrail_profile_new_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128, seeded = ctx.r3.u32;
    SaveEntryGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // Take a new entry in the list of contrail profiles
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x822B5E88, Zext(tls), 596, ctx.r3.u64, memory.Load32(tls + 596));
    if (!handle)
        return std::nullopt;
    // Full. Note that, for whoever measures it
    if (*handle == 0xFFFFFFFF)
    {
        memory.Store8(kRoomByte596, 0);
        return Finish(memory, stores, handle);
    }
    uint32_t e = Element(memory, memory.Load32(tls + 596), *handle, 76);
    memory.Store32(e + 4, 0xFFFFFFFF);
    memory.Store32(e + 12, objects::Load32(kRealZero));
    memory.Store32(e + 8, 0);
    double scale = double(objects::LoadFloat(kRealOneOver65535)), range = double(objects::LoadFloat(kReal65535));
    for (uint32_t i = 0; i < 4; i++)
    {
        // The game's random step. The upper half is the number, 0 to 65535
        uint32_t seed = memory.Load32(seeded + 28) * kRandomMultiplier + kRandomIncrement;
        memory.Store32(seeded + 28, seed);
        if (i == 3)
            memory.Store8(kRoomByte596, 1);
        uint32_t r = seed >> 16;
        memory.Store64(frame + 80, r);
        // To 0 to 1 and back again: it stays the same, but for rounding. The original does it, so we do too
        double value = Single(Single(Single(double(r)) * scale) * range);
        memory.Store32(frame + 80, uint32_t(ppc::Fctiwz(value)));
        memory.Store16(e + 20 + 2 * i, uint16_t(memory.Load32(frame + 80)));
    }
    return Finish(memory, stores, handle);
})

namespace
{
    // A new particle system with a random beginning: its handle, or -1. (The code of particle_system_new_random.) The
    // original calls it as a function, which leaves some registers on the stack; so do we
    std::optional<uint32_t> Tls340EntryNewRandom(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx,
        uint32_t sp, uint32_t lr, const uint64_t saved[12], uint64_t ownerRegister, const uint32_t fields[6])
    {
        uint32_t frame = sp - 192, owner = uint32_t(ownerRegister);
        // The original leaves its registers on the stack; so do we
        for (int n = 20; n <= 31; n++)
            memory.Store64(sp - 8 * uint32_t(33 - n), saved[n - 20]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        uint32_t ownerFlags = memory.Load16(owner + 34);
        uint32_t slot = memory.Load8(owner + 0);
        // This one is turned off
        if (((ownerFlags >> 5) & 1) != 0)
            return 0xFFFFFFFFu;
        uint32_t tag = memory.Load32(owner + 16);
        // Is there something to draw it with, and does it have any emitters?
        bool usable = false;
        if (tag != 0xFFFFFFFF && memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4) != 0)
            usable = int32_t(memory.Load32(owner + 76)) > 0;
        if (!usable)
            return 0xFFFFFFFFu;
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t array = memory.Load32(tls + 340);
        // There are too many already. Note that, for whoever measures it
        if (!HasRoom(memory, array, 432, slot))
        {
            memory.Store8(kRoomBytes340 + slot, 0);
            return 0xFFFFFFFFu;
        }
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x821429F8, ownerRegister, Zext(tls), 340, array);
        if (!handle)
            return std::nullopt;
        uint32_t e = Element(memory, memory.Load32(tls + 340), *handle, 88);
        // How it begins: a few flags
        uint32_t bits = (memory.Load16(e + 8) & 0xFF84) | 0x79;
        memory.Store16(e + 8, uint16_t(bits));
        // A flag of the owner's goes over to it
        uint32_t flags = memory.Load16(owner + 34);
        if (((flags >> 12) & 1) != 0 || (flags & 1) != 0)
            bits |= 4;
        else
            bits &= 0xFFFB;
        memory.Store16(e + 8, uint16_t(bits));
        memory.Store32(e + 44, fields[5]);
        double scale = double(objects::LoadFloat(kRealOneOver65535));
        // Four random numbers from 0 to 1, by which it will differ from others of its kind
        for (uint32_t i = 0; i < 4; i++)
        {
            uint32_t seed = memory.Load32(e + 44) * kRandomMultiplier + kRandomIncrement;
            memory.Store32(e + 44, seed);
            uint32_t r = seed >> 16;
            memory.Store64(frame + 80, r);
            memory.Store32(e + 48 + 4 * i, objects::SingleBits(Single(Single(double(r)) * scale)));
        }
        // What the caller has given, and "none" for the links to others
        memory.Store32(e + 20, fields[0]);
        memory.Store32(e + 12, fields[1]);
        uint8_t ownerByte = memory.Load8(owner + 0);
        memory.Store32(e + 72, 0xFFFFFFFF);
        memory.Store32(e + 76, 0xFFFFFFFF);
        memory.Store32(e + 64, 0xFFFFFFFF);
        memory.Store32(e + 68, 0xFFFFFFFF);
        // The first byte of the owner is copied, too
        memory.Store8(e + 17, ownerByte);
        memory.Store16(e + 10, uint16_t(fields[2]));
        memory.Store8(e + 16, uint8_t(fields[3]));
        memory.Store16(e + 18, uint16_t(fields[4]));
        memory.Store16(e + 86, 0);
        // Say that this slot has room again, and give the handle back
        memory.Store8(kRoomBytes340 + slot, 1);
        return handle;
    }
}

// Makes a new particle system.
//   In:  r3 its definition; r4 to r8 what it belongs to; r9 its random seed
//   Out: r3 = particle system, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(82142920, particle_system_new_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    // The function below also has to leave the registers on the stack like the original
    const uint64_t saved[12] = { ctx.r20.u64, ctx.r21.u64, ctx.r22.u64, ctx.r23.u64, ctx.r24.u64, ctx.r25.u64, ctx.r26.u64,
        ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    const uint32_t fields[6] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32 };
    return Finish(memory, stores, Tls340EntryNewRandom(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, fields));
})

// Makes a new particle system from a record that describes it: for one that begins later than its effect.
//   In:  r3 record {+4, +8 effect's tag, +16 event, +18, +20 flags, +28 seed, +56 which system of the event}
//   Out: r3 = particle system, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(82236820, particle_system_new_from_record, {
    constexpr uint32_t kLastHandle = 0x82745CC8;  // the last one that was made
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // From the effect to the event (68 bytes each) to the system (92 bytes each)
    uint32_t datum = memory.Load32(record + 8);
    uint32_t byte16 = memory.Load8(record + 16);
    uint32_t index = memory.Load32(record + 56);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    uint32_t block = memory.Load32(tag + 48) + byte16 * 68;
    uint64_t ownerRegister = Zext(memory.Load32(block + 60)) + Zext(index) * 92;
    const uint32_t fields[6] = { memory.Load32(record + 4), datum, index, byte16, memory.Load16(record + 18), memory.Load32(record + 28) };
    const uint64_t saved[12] = { ctx.r20.u64, ctx.r21.u64, ctx.r22.u64, ctx.r23.u64, ctx.r24.u64, ctx.r25.u64, ctx.r26.u64,
        ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r3.u64 };
    // Take a new entry, with everything filled in that the system says
    std::optional<uint32_t> handle = Tls340EntryNewRandom(memory, stores, run, ctx, frame, 0x82236888, saved, ownerRegister, fields);
    if (!handle)
        return std::nullopt;
    // There is no room: remember that too
    if (*handle == 0xFFFFFFFF)
    {
        memory.Store32(kLastHandle, 0xFFFFFFFF);
        return Finish(memory, stores, *handle);
    }
    // The new entry is 88 bytes long; now fill in the rest
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t e = Element(memory, memory.Load32(tls + 340), *handle, 88);
    // Copy the rest of the record
    memory.Store16(e + 32, memory.Load16(record + 24));
    memory.Store16(e + 34, memory.Load16(record + 26));
    // One number has a point in the request, but is stored as a whole number here
    double value = double(memory.LoadFloat(record + 36));
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(e + 24, uint32_t(ppc::Fctiwz(value)));
    memory.Store32(e + 28, memory.Load32(record + 60));
    memory.Store32(e + 36, objects::FloatRegisterBits(memory.Load32(record + 40)));
    memory.Store32(e + 40, objects::FloatRegisterBits(memory.Load32(record + 44)));
    memory.Store32(e + 80, memory.Load32(record + 48));
    memory.Store16(e + 84, uint16_t(memory.Load32(record + 52)));
    // Some flags sit in other places here
    uint32_t flags = memory.Load16(e + 8);
    flags = ((memory.Load32(record + 20) >> 2) & 1) != 0 ? (flags | 0x80) : (flags & 0xFF7F);
    memory.Store16(e + 8, uint16_t(flags));
    // The same for the next flag
    flags = memory.Load16(e + 8);
    flags = ((memory.Load32(record + 20) >> 3) & 1) != 0 ? (flags | 0x100) : (flags & 0xFEFF);
    memory.Store16(e + 8, uint16_t(flags));
    // This one is only turned on, never off
    if ((memory.Load32(record + 20) & 2) != 0)
        memory.Store16(e + 8, uint16_t(memory.Load16(e + 8) | 4));
    memory.Store32(kLastHandle, *handle);
    return Finish(memory, stores, *handle);
})

// Makes a new system of light volumes (light one can see from the side, like that of a torch in fog).
//   In:  r3 kind; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(821460C0, light_volume_system_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t slot = ctx.r3.u32 & 0xFF;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + 400);
    // There are too many already. Note that, for whoever measures it
    if (!HasRoom(memory, array, 352, slot))
    {
        memory.Store8(kRoomBytes400 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82146130, 400, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = Element(memory, memory.Load32(tls + 400), *handle, 44);
    // It has just begun, and has no volumes yet
    uint32_t zero = objects::Load32(kRealZero);
    // The lowest four bits are flags: turn on three of them, and off the fourth
    uint32_t bits = (memory.Load16(e + 24) & 0x0000FFF0) | 7;
    // It is 0 seconds old
    memory.Store32(e + 28, zero);
    memory.Store32(e + 32, zero);
    // Who it belongs to and what it is, as the caller says
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 36, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    // No first volume yet
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 26, uint8_t(ctx.r9.u32));
    memory.Store8(e + 27, 0xFF);
    memory.Store32(e + 40, 0);
    memory.Store16(e + 24, uint16_t(bits));
    // There was room for it this time
    memory.Store8(kRoomBytes400 + slot, 1);
    return Finish(memory, stores, handle);
})

// Makes the record of a sound that an object plays without end: an engine, for example.
//   In:  r3 object; r4 sound
//   Out: r3 = record, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(821FE518, looping_sound_entry_new, {
    constexpr uint32_t kTlsEntries4 = 4;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    FlatMemory memory;
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    // Nobody to make it for
    if (owner == 0xFFFFFFFF)
        return Finish(memory, stores, 0xFFFFFFFFu);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + kTlsEntries4);
    // Take a new entry
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x821FE54C, 0xFFFFFFFFFFFFFFFFull, Zext(tls), kTlsEntries4, array);
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries4) + kElementsOffset) + (*handle & 0xFFFF) * 28;
    // It isn't playing yet
    memory.Store8(e + 3, 2);
    memory.Store8(e + 2, 3);
    memory.Store16(e + 4, 0);
    memory.Store16(e + 4, 0x200);
    // It begins at 0, and belongs to the owner that the caller gave
    memory.Store32(e + 8, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store32(e + 12, owner);
    memory.Store32(e + 16, 0xFFFFFFFF);
    memory.Store16(e + 6, 0xFFFF);
    memory.Store32(e + 20, ctx.r4.u32);
    memory.Store16(e + 4, uint16_t(memory.Load16(e + 4) | 1));
    return Finish(memory, stores, handle);
})

// Makes a new system of contrails (trails).
//   In:  r3 kind; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(822B4840, contrail_system_new_if_room, {
    constexpr uint32_t kTlsEntries392 = 392;
    constexpr uint32_t kRoomBytes392 = 0x8319A438;  // whether there was still room
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // Are there too many of this kind already? The limit is in the game's settings, one entry for each kind
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 192) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTlsEntries392);
    // Full: note that there is no room for this kind, and give NONE
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes392 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    // Otherwise take a new one
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x822B48B0, kTlsEntries392, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries392) + kElementsOffset) + (*handle & 0xFFFF) * 48;
    // It has just begun, and has no trails yet. The lowest five bits are flags: turn on two of them, and off the others
    uint16_t bits = memory.Load16(e + 28);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    // It is 0 seconds old
    memory.Store32(e + 32, zero);
    memory.Store32(e + 36, zero);
    // Who it belongs to and what it is, as the caller says
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 40, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    // No first trail yet
    memory.Store32(e + 24, 0xFFFFFFFF);
    memory.Store8(e + 30, uint8_t(ctx.r9.u32));
    memory.Store8(e + 31, 0xFF);
    memory.Store32(e + 44, 0);
    memory.Store16(e + 28, uint16_t((bits & 0xFFE0) | 3));
    // There was room for it this time
    memory.Store8(kRoomBytes392 + slot, 1);
    return Finish(memory, stores, handle);
})

namespace
{
    // A new entry that belongs to another one (contrails and decals do it the same way): its handle, or -1 when
    // there are too many already. A definition says how many there may be. The other one then points to the new
    // one. For whoever measures it, a byte notes whether there was room
    std::optional<uint32_t> KeyedEntryNewIfRoom(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t tlsSlot,
        // Are there too many of this kind already?
        uint32_t limitsOffset, uint32_t roomBytes, uint32_t lr)
    {
        constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
        FlatMemory memory;
        uint32_t sp = ctx.r1.u32, frame = sp - 128, key = ctx.r4.u32;
        uint32_t slot = ctx.r3.u32 & 0xFF;
        SaveEntryGprLr(memory, ctx, 27);
        memory.Store32(frame, sp);
        // How many may this kind have? The list of limits has one entry for each kind
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
        uint32_t limit = memory.Load32(memory.Load32(limits + limitsOffset) + (slot << 4) + 12);
        // Too many already: say that this kind has no more room
        uint32_t array = memory.Load32(tls + tlsSlot);
        if (memory.Load32(array + 60) + 1 > limit)
        {
            memory.Store8(roomBytes + slot, 0);
            return Finish(memory, stores, 0xFFFFFFFFu);
        }
        // There is room: take a new entry
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, lr, tlsSlot, ctx.r4.u64, ctx.r31.u64, array);
        if (!handle)
            return std::nullopt;
        uint32_t e = memory.Load32(memory.Load32(tls + tlsSlot) + kElementsOffset) + (*handle & 0xFFFF) * 20;
        // Fill it in: to whom it belongs, and no next one
        memory.Store32(e + 16, objects::FloatRegisterBits(objects::Load32(kRealZero)));
        memory.Store16(e + 12, uint16_t(*handle));
        memory.Store8(e + 14, 0);
        memory.Store32(e + 4, 0xFFFFFFFF);
        memory.Store32(e + 8, key);
        // Does the one before still exist? Then it gets a link to the new one The handle's lower half is its number;
        // the upper half must be the same as in the element, or that is another one by now
        uint32_t keyed = 0;
        uint32_t entries = memory.Load32(tls + tlsSlot);
        if (key != 0xFFFFFFFF && int32_t(key & 0xFFFF) < int32_t(memory.Load32(entries + 56)))
        {
            uint32_t candidate = memory.Load32(entries + 68) + memory.Load32(entries + 36) * (key & 0xFFFF);
            int32_t salt = int16_t(memory.Load16(candidate));
            if (salt != 0 && salt == (int32_t(key) >> 16))
                keyed = candidate;
        }
        if (keyed != 0)
            memory.Store32(keyed + 4, *handle);
        // There is room for this kind
        memory.Store8(roomBytes + slot, 1);
        return Finish(memory, stores, handle);
    }
}

// Makes a new decal (a bullet hole, a scorch mark).
//   In:  r3 kind; r4 the decal before it in the same system, or NONE
//   Out: r3 = decal, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82461308, decal_new_if_room, {
    return KeyedEntryNewIfRoom(ctx, stores, run, 544, 252, 0x8319A4F4, 0x82461360);
})

// The same, for a list of another kind.
//   In:  r3 kind; r4 the one before it, or NONE
//   Out: r3 = the new one, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82145B68, tls464_list_entry_new_if_room, {
    return KeyedEntryNewIfRoom(ctx, stores, run, 464, 512, 0x8319A4EC, 0x82145BC0);
})

// Makes two records that belong together, for something that is drawn.
//   In:  r3 kind; r4 what they belong to; r5 a number that both get
//   Out: r3 = the first one, or NONE when there are too many
// (name unconfirmed: what they are for isn't known)
H3_REPLACE_STORES(821432E0, drawn_record_pair_new, {
    constexpr uint32_t kTls428 = 428, kTls396 = 396, kTls420 = 420;
    constexpr uint32_t kRoomBytes428 = 0x8319A460;  // whether there was still room
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 160, value = ctx.r5.u32, link = ctx.r4.u32;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 23);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // Are there too many of this kind already? The limit is in the game's settings, one entry for each kind
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 472) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTls428);
    // Full: note that there is no room for this kind, and give NONE
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes428 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    // Otherwise take a new one
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82143340, ctx.r29.u64, Zext(tls), kTls428, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTls428) + kElementsOffset) + (*handle & 0xFFFF) * 144;
    // The first one
    memory.Store32(e + 88, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store16(e + 4, 0);
    memory.Store32(e + 12, 0xFFFFFFFF);
    memory.Store16(e + 2, 0);
    memory.Store32(e + 8, 0xFFFFFFFF);
    memory.Store32(e + 20, link);
    memory.Store32(e + 24, value);
    // The second one, with a link to the first
    uint32_t linked = memory.Load32(memory.Load32(memory.Load32(tls + kTls396) + kElementsOffset) + (link & 0xFFFF) * 96 + 20);
    uint64_t first = *handle == 0xFFFFFFFF ? 0xFFFFFFFFFFFFFFFFull : Zext(*handle);
    std::optional<uint32_t> second = DatumNewCall(memory, stores, run, frame, 0x821433B8, first, Zext(tls), Zext(e), memory.Load32(tls + kTls420));
    if (!second)
        return std::nullopt;
    uint32_t e2 = memory.Load32(memory.Load32(tls + kTls420) + kElementsOffset) + (*second & 0xFFFF) * 24;
    // What it belongs to, its value, and the first one; there is no next one yet
    memory.Store32(e2 + 4, linked);
    memory.Store32(e2 + 8, value);
    memory.Store32(e2 + 12, *handle);
    memory.Store32(e2 + 16, 0xFFFFFFFF);
    memory.Store16(e2 + 20, 0);
    // And the first gets a link to the second
    memory.Store32(e + 16, *second);
    for (uint32_t i = 0; i < 60; i++)
        memory.Store8(e + 28 + i, 0xFF);
    memory.Store8(kRoomBytes428 + slot, 1);
    return Finish(memory, stores, handle);
})

// Makes a new system of beams (the Spartan laser, a sentinel's beam).
//   In:  r3 kind; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(822B6B58, beam_system_new_if_room, {
    constexpr uint32_t kTlsEntries404 = 404;
    constexpr uint32_t kRoomBytes404 = 0x8319A454;  // whether there was still room
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    // Are there too many of this kind already? The limit is in the game's settings, one entry for each kind
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 112) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTlsEntries404);
    // Full: note that there is no room for this kind, and give NONE
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes404 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    // Otherwise take a new one
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x822B6BC8, kTlsEntries404, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries404) + kElementsOffset) + (*handle & 0xFFFF) * 44;
    // It has just begun, and has no beams yet. The lowest four bits are flags: turn on three of them, and off the
    // fourth
    uint16_t bits = memory.Load16(e + 24);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    // It is 0 seconds old
    memory.Store32(e + 28, zero);
    memory.Store32(e + 32, zero);
    // Who it belongs to and what it is, as the caller says
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 36, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    // No first beam yet
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 26, uint8_t(ctx.r9.u32));
    memory.Store8(e + 27, 0xFF);
    memory.Store32(e + 40, 0);
    memory.Store16(e + 24, uint16_t((bits & 0xFFF0) | 7));
    // There was room for it this time
    memory.Store8(kRoomBytes404 + slot, 1);
    return Finish(memory, stores, handle);
})

// Makes a record for something that several actors do together: board a vehicle, or fight from cover.
//   In:  r3 actor who begins it; r4 what they do; r5 the actor's own state {+36 the record, +40, +42, +44}
//   Out: r3 = record, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_STORES(82558F60, joint_state_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128, state = ctx.r5.u32;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    // Take a new one from the array; there may be no room
    uint32_t tls = objects::Load32(ctx.r13.u32);
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x82558F88, ctx.r5.u64, Zext(tls), 180, objects::TlsSlot(ctx, 180));
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, objects::TlsSlot(ctx, 180), *handle, 204);
    // Nine free places for others
    for (uint32_t i = 1; i < 10; i++)
    {
        memory.Store32(e + i * 12 + 4, 0xFFFFFFFF);
        memory.Store16(e + i * 12 + 8, 0);
    }
    // The first place is for who begins it
    memory.Store16(e + 124, uint16_t(ctx.r4.u32));
    memory.Store32(e + 132, 0);
    memory.Store8(e + 128, 0);
    memory.Store32(e + 4, ctx.r3.u32);
    memory.Store16(e + 126, 1);
    memory.Store16(e + 8, 3);
    memory.Store32(e + 136, 0xFFFFFFFF);
    memory.Store16(e + 140, 0);
    // That one takes part now
    memory.Store8(state + 44, 1);
    memory.Store32(state + 36, *handle);
    memory.Store16(state + 42, 0);
    memory.Store16(state + 40, 0);
    return Finish(memory, stores, handle);
})
