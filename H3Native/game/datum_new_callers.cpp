// datum_new callers (docs/ROADMAP.md 6.4 simulation; addresses 820AA-82557):
// game state records allocated from their data arrays and filled in
// (script records, linked list entries, effect / sound records seeded
// from a record's random seed, prop references), decompiled as
// H3_REPLACE_STORES (replace.h). datum_new (sub_820AAE70, a verified
// H3_REPLACE_STORES native, data_array.cpp) is inlined as its original
// runs it: its __savegprlr_29 frame below ours (r29 .. r31 as the caller
// holds them at the bl, LR, back chain), the first free index from the
// array's next index (else the first unallocated one below the maximum
// count), the active bit, next index / count / first unallocated stores,
// the element zeroed (memset 8258E5C0, frameless) and the next salt.
//
// The callers then store into the fresh element at other sizes than the
// memset's pieces, so every native here records through FlatMemory: a
// byte map of what the original leaves in memory, handed to GuestStores
// at the end as aligned words and single bytes (GuestStores::Match pairs
// stores only at the same address and size; the final contents don't
// depend on the original's store order). Our own frames (saved registers,
// LR, back chain, spills) are recorded the same way. Float steps (the
// seeded ones) follow the listings one single-precision rounding at a
// time and decline in flush mode (ppc::FlushModeOn); lfs / stfs constant
// copies are word copies. Names are guesses ("name unconfirmed").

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

    // Guest reads through the stores made so far, and the final contents
    // of every stored byte (see the file comment).
    class FlatMemory
    {
    public:
        uint8_t Load8(uint32_t address) const
        {
            auto found = m_bytes.find(address);
            return found != m_bytes.end() ? found->second : objects::Load8(address);
        }
        // A word or halfword none of whose bytes were stored is read whole
        // (as StoreOverlay does: NONE pointers read past 4 GB, not wrapped).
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
        float LoadFloat(uint32_t address) const
        {
            uint32_t bits = Load32(address);
            float value;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        void Store8(uint32_t address, uint8_t value) { m_bytes[address] = value; }
        void Store16(uint32_t address, uint16_t value) { Bytes(address, value, 2); }
        void Store32(uint32_t address, uint32_t value) { Bytes(address, value, 4); }
        // std: the 64-bit register big-endian, high word first.
        void Store64(uint32_t address, uint64_t value)
        {
            Store32(address, uint32_t(value >> 32));
            Store32(address + 4, uint32_t(value));
        }

        // Records the final contents: a word at each 4-aligned address
        // whose four bytes were all stored, single bytes elsewhere.
        void Flush(GuestStores& stores) const
        {
            for (auto it = m_bytes.begin(); it != m_bytes.end();)
            {
                uint32_t address = it->first;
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
        bool Stored(uint32_t address, uint32_t size) const
        {
            if (m_bytes.empty())
                return false;
            for (uint32_t i = 0; i < size; i++)
                if (m_bytes.count(address + i))
                    return true;
            return false;
        }
        void Bytes(uint32_t address, uint32_t value, uint32_t size)
        {
            for (uint32_t i = 0; i < size; i++)
                m_bytes[address + i] = uint8_t(value >> (8 * (size - 1 - i)));
        }

        std::map<uint32_t, uint8_t> m_bytes;
    };

    // Records the stores when the native stands (result set).
    std::optional<uint32_t> Finish(const FlatMemory& memory, GuestStores& stores, std::optional<uint32_t> result)
    {
        if (result)
            memory.Flush(stores);
        return result;
    }

    // __savegprlr_N / std rN.. at the stack pointer sp: the registers
    // (64 bits, listed from rN) at -8 x (count + 1) .. -16, LR at -8.
    void SaveGprLr(FlatMemory& memory, uint32_t sp, uint32_t lr, std::initializer_list<uint64_t> registers)
    {
        uint32_t at = sp - 8 - 8 * uint32_t(registers.size());
        for (uint64_t value : registers)
        {
            memory.Store64(at, value);
            at += 8;
        }
        memory.Store32(sp - 8, lr);
    }

    // __savegprlr_N with rN .. r31 taken from the entry registers.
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

    // datum_new (sub_820AAE70) called with the stack pointer sp (our r1 at
    // the bl), return address lr and r29 .. r31 as they are at the bl:
    // its frame, then the allocation (see the file comment). The handle,
    // -1 when the array is full; nullopt (decline) for a stale scan or an
    // element size outside [2, 0x10000].
    std::optional<uint32_t> DatumNewCall(FlatMemory& memory, GuestStores& stores, Run run, uint32_t sp, uint32_t lr, uint64_t r29,
        uint64_t r30, uint64_t r31, uint32_t array)
    {
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(sp - 112, sp);
        int32_t first = int32_t(memory.Load32(array + da::kFirstUnallocated));
        int32_t index = int32_t(memory.Load32(array + da::kNextIndex));
        bool found = false;
        if (index < first)
        {
            uint32_t bits = memory.Load32(array + da::kActiveBits);
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > kMaxScan)
                    return std::nullopt;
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
        if (!found)
        {
            if (first >= int32_t(memory.Load32(array + da::kMaximumCount)))
                return 0xFFFFFFFFu;
            index = first;
            if (first == -1)
                return 0xFFFFFFFFu;
        }
        uint32_t size = memory.Load32(array + da::kElementBytes);
        if (size > kMaxElementBytes || size < 2)
            return std::nullopt;
        uint32_t element = size * uint32_t(index) + memory.Load32(array + da::kElements);
        if (run == Run::Check)
        {
            if (array >= 0x10000)
                stores.Watch(array + da::kNextIndex, 16);
            if (element >= 0x10000)
                stores.Watch(element, size);
        }
        uint32_t bitsWord = memory.Load32(array + da::kActiveBits) + (uint32_t(index >> 5) << 2);
        memory.Store32(bitsWord, memory.Load32(bitsWord) | 1u << (uint32_t(index) & 31));
        uint32_t count = memory.Load32(array + da::kActualCount) + 1;
        int32_t firstNow = int32_t(memory.Load32(array + da::kFirstUnallocated));
        memory.Store32(array + da::kNextIndex, uint32_t(index + 1));
        memory.Store32(array + da::kActualCount, count);
        if (!(firstNow > index))
            memory.Store32(array + da::kFirstUnallocated, uint32_t(index + 1));
        uint32_t clear = memory.Load32(array + da::kElementBytes);
        if (clear > kMaxElementBytes)
            return std::nullopt;
        for (uint32_t i = 0; i < clear; i++)
            memory.Store8(element + i, 0);
        if (memory.Load16(array + da::kNextSalt) == 0xFFFF)
            memory.Store16(array + da::kNextSalt, 0x8000);
        memory.Store16(element, memory.Load16(array + da::kNextSalt));
        memory.Store16(array + da::kNextSalt, uint16_t(memory.Load16(array + da::kNextSalt) + 1));
        return uint32_t(memory.Load16(element)) << 16 | uint32_t(index);
    }

    constexpr uint32_t kElementsOffset = 68;  // data array: the elements

    // A data array element by handle (index = the low half), with the
    // array read through memory.
    uint32_t Element(const FlatMemory& memory, uint32_t array, uint32_t handle, uint32_t size)
    {
        return memory.Load32(array + kElementsOffset) + (handle & 0xFFFF) * size;
    }

    uint64_t Zext(uint32_t value) { return value; }

    // lis -32131 - 248 = 0x827CFF08: the scenario pointer. lis -32131 -
    // 244 = 0x827CFF0C: the tag table (8-byte entries, +4 the address).
    // lis -32116 + 17320 = 0x828C43A8: a pointer to a definition (+4: its
    // body, with +72 / +352 / +432 16-byte limit rows, +12 the count
    // limit). lis -31974 - 23508 / - 23485 / - 23500 / - 23480 =
    // 0x8319A42C / 0x8319A443 / 0x8319A434 / 0x8319A448: "array full"
    // bytes. lis -32116 + 16988 = 0x828C425C: a data array (144-byte
    // elements).
    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kLimitsDefinition = 0x828C43A8;
    constexpr uint32_t kRoomBytes440 = 0x8319A42C;
    constexpr uint32_t kRoomByte596 = 0x8319A443;
    constexpr uint32_t kRoomBytes340 = 0x8319A434;
    constexpr uint32_t kRoomBytes400 = 0x8319A448;
    constexpr uint32_t kArray425C = 0x828C425C;
    // lis -32254 + 9500 = 0x8202251C (0.0), - 3720 = 0x82021694 (FLT_MAX);
    // lis -32256 + 2868 = 0x82000B34 (1/65535), + 2688 = 0x82000A80
    // (65535.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealMax = 0x82021694;
    constexpr uint32_t kRealOneOver65535 = 0x82000B34;
    constexpr uint32_t kReal65535 = 0x82000A80;

    // The game's random step (seed x 0x19660D + 0x3C6EF35F).
    constexpr uint32_t kRandomMultiplier = 0x0019660D;
    constexpr uint32_t kRandomIncrement = 0x3C6EF35F;

    // The limit row's count for the definition's table at offset and
    // slot: the array's count + 1 must not pass it (unsigned).
    bool HasRoom(const FlatMemory& memory, uint32_t array, uint32_t tableOffset, uint32_t slot)
    {
        uint32_t body = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
        uint32_t limit = memory.Load32(memory.Load32(body + tableOffset) + (slot << 4) + 12);
        return !(memory.Load32(array + da::kActualCount) + 1 > limit);
    }
}

// tls108_record_new(r3 byte, r4 index) -> the new TLS 108 record's
// handle (1316-byte elements), -1 when full: __savegprlr_28 and the
// 128-byte frame recorded; datum_new; u16 +16 = 0, +32 .. +52 words
// zeroed then +36 / +40 / u16 +48 / +50 = NONE, byte +28 = r3, u16 +2 =
// r4, u16 +4 = NONE, +24 = handle, bytes +29 .. +31 = 0; +8 = -2 when r4
// isn't -1 and the scenario's +1016 52-byte entry r4 has u16 +32 == 1,
// else 0 (name unconfirmed).
H3_REPLACE_STORES(820AADA8, tls108_record_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = objects::TlsSlot(ctx, 108);
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x820AADCC, Zext(tls), 108, ctx.r4.u64, array);
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, objects::TlsSlot(ctx, 108), *handle, 1316);
    uint32_t key = ctx.r4.u32;
    memory.Store16(e + 16, 0);
    for (uint32_t o = 36; o <= 52; o += 4)
        memory.Store32(e + o, 0);
    memory.Store16(e + 50, 0xFFFF);
    memory.Store16(e + 48, 0xFFFF);
    memory.Store32(e + 40, 0xFFFFFFFF);
    memory.Store32(e + 36, 0xFFFFFFFF);
    memory.Store8(e + 28, uint8_t(ctx.r3.u32));
    memory.Store16(e + 2, uint16_t(key));
    memory.Store16(e + 4, 0xFFFF);
    memory.Store8(e + 29, 0);
    memory.Store32(e + 24, *handle);
    memory.Store32(e + 32, 0);
    memory.Store8(e + 30, 0);
    memory.Store8(e + 31, 0);
    uint32_t value = 0;
    if (key != 0xFFFFFFFF)
    {
        uint32_t entries = memory.Load32(memory.Load32(kScenario) + 1016);
        if (memory.Load16(entries + key * 52 + 32) == 1)
            value = 0xFFFFFFFE;
    }
    memory.Store32(e + 8, value);
    return Finish(memory, stores, handle);
})

// tls460_entry_new() -> the new TLS 460 entry's handle (12-byte
// elements), -1 when full: LR, r30 / r31 and the 112-byte frame
// recorded; datum_new; u16 +6 = 0, +8 = NONE, TLS 336 byte +2 = 1 (name
// unconfirmed).
namespace
{
    // tls460_entry_new's body (82120380) called with the stack pointer sp,
    // return address lr and the caller's r29 .. r31 (at the bl): what it
    // stores (into memory, not flushed), and r3.
    std::optional<uint32_t> Tls460EntryNew(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31)
    {
        uint32_t frame = sp - 112;
        SaveGprLr(memory, sp, lr, { r30, r31 });
        memory.Store32(frame, sp);
        uint32_t tls = objects::Load32(ctx.r13.u32);
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x821203A4, r29, 460, Zext(tls), memory.Load32(tls + 460));
        if (!handle || *handle == 0xFFFFFFFF)
            return handle;
        uint32_t gate = memory.Load32(tls + 336);
        uint32_t e = Element(memory, memory.Load32(tls + 460), *handle, 12);
        memory.Store16(e + 6, 0);
        memory.Store32(e + 8, 0xFFFFFFFF);
        memory.Store8(gate + 2, 1);
        return handle;
    }
}

H3_REPLACE_STORES(82120380, tls460_entry_new, {
    FlatMemory memory;
    return Finish(memory, stores,
        Tls460EntryNew(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64));
})

// tls620_entry_link_new(r3 owner, r4 value) -> the new TLS 620 entry's
// handle, -1 when full: __savegprlr_29 and the 112-byte frame recorded;
// owner = TLS 460 element r3 (12 bytes); datum_new(TLS 620); a new
// entry gets +4 = r4 and +8 = the owner's +8, and becomes the owner's
// +8; the owner's u16 +6 + 1 either way (name unconfirmed).
namespace
{
    // tls620_entry_link_new's body (82120400) called with the stack pointer
    // sp, return address lr, the caller's r29 .. r31 (at the bl), r3 and the
    // r4 register (64 bits): what it stores (not flushed), and r3.
    std::optional<uint32_t> Tls620EntryLinkNew(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r29, uint64_t r30, uint64_t r31, uint32_t r3, uint64_t r4)
    {
        uint32_t frame = sp - 112;
        SaveGprLr(memory, sp, lr, { r29, r30, r31 });
        memory.Store32(frame, sp);
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t owners = memory.Load32(tls + 460);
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
            memory.Store32(e + 4, uint32_t(r4));
            memory.Store32(e + 8, memory.Load32(owner + 8));
            memory.Store32(owner + 8, *handle);
        }
        memory.Store16(owner + 6, uint16_t(memory.Load16(owner + 6) + 1));
        return handle;
    }
}

H3_REPLACE_STORES(82120400, tls620_entry_link_new, {
    FlatMemory memory;
    return Finish(memory, stores,
        Tls620EntryLinkNew(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, ctx.r3.u32,
            ctx.r4.u64));
})

// players_list_new() -> a new TLS 460 object list of every player's unit
// (hs players), or -1 when the list array is full: __savegprlr_27 and the
// 192-byte frame recorded; Tls460EntryNew (82120380, LR 0x82120298, r29
// .. r31 as on entry); the players (TLS 96, 880 bytes) walked with
// data_next_handle(-1) / data_next_index (frameless natives) and their +40
// units (not NONE) gathered at frame +80 (stwx; s16 count); then
// Tls620EntryLinkNew(list, unit) from the last to the first (LR
// 0x82120360; r29 = the TLS block, r30 = 96, r31 = the index). More than
// 28 units (past the frame) decline (name unconfirmed).
H3_REPLACE_STORES(82120288, players_list_new, {
    constexpr uint32_t kTlsPlayers = 96;
    constexpr uint32_t kPlayerBytes = 880;
    constexpr int32_t kMaxUnits = 28;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 192;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    std::optional<uint32_t> list = Tls460EntryNew(memory, stores, run, ctx, frame, 0x82120298, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64);
    if (!list)
        return std::nullopt;
    if (*list == 0xFFFFFFFF)
        return Finish(memory, stores, list);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    int32_t count = 0;
    uint32_t players = memory.Load32(tls + kTlsPlayers);
    uint32_t handle = h3::native::cseries::DataNextHandle(players, 0xFFFFFFFF);
    while (handle != 0xFFFFFFFF)
    {
        players = memory.Load32(tls + kTlsPlayers);
        uint32_t unit = memory.Load32(Element(memory, players, handle, kPlayerBytes) + 40);
        if (unit != 0xFFFFFFFF)
        {
            if (count >= kMaxUnits)
                return std::nullopt;
            memory.Store32(frame + 80 + uint32_t(count) * 4, unit);
            count = int16_t(uint16_t(count + 1));
        }
        int32_t index = h3::native::cseries::DataNextIndex(players, int32_t((handle + 1) & 0xFFFF));
        handle = 0xFFFFFFFF;
        if (index != -1)
            handle = uint32_t(memory.Load16(memory.Load32(players + 36) * uint32_t(index) + memory.Load32(players + kElementsOffset))) << 16 |
                uint32_t(index);
    }
    for (int32_t i = int16_t(uint16_t(count - 1)); i >= 0; i = int16_t(uint16_t(i - 1)))
    {
        std::optional<uint32_t> linked = Tls620EntryLinkNew(memory, stores, run, ctx, frame, 0x82120360, Zext(tls), kTlsPlayers,
            uint64_t(int64_t(i)), *list, Zext(memory.Load32(frame + 80 + uint32_t(i) * 4)));
        if (!linked)
            return std::nullopt;
    }
    return Finish(memory, stores, list);
})

// tls440_entry_new_if_flagged(r3 record): LR, r30 / r31 and the 112-byte
// frame recorded; definition = the tag of the record's +8 (tag table +4);
// its word +0 bit 10 or 11 set: slot = its byte +20; the TLS 440 array's
// count + 1 above the limit row (+72) slot -> 0x8319A42C[slot] = 0; else
// +124 = datum_new(TLS 440) (-1 too) and 0x8319A42C[slot] = 1. r3 as it
// came, or datum_new's result (name unconfirmed).
H3_REPLACE_STORES(8223B868, tls440_entry_new_if_flagged, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t record = ctx.r3.u32;
    uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(record + 8) << 3) & 0x7FFF8) + 4);
    uint32_t flags = memory.Load32(definition);
    if (((flags >> 10) & 1) == 0 && ((flags >> 11) & 1) == 0)
        return Finish(memory, stores, ctx.r3.u32);
    uint32_t slot = memory.Load8(definition + 20);
    uint32_t array = objects::TlsSlot(ctx, 440);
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

// value_list_append(r3 owner, r4 value): __savegprlr_27 and the 128-byte
// frame recorded; owner +16 NONE -> datum_new(TLS 492) (136-byte lists;
// -1 is used as index 0xFFFF, as the original): list +132 = the owner's
// +8, u16 +2 = 0, owner +16 = the handle; then the list's word (s16 +2 +
// 1) = r4 and u16 +2 + 1. r3 as it came, or datum_new's handle (name
// unconfirmed).
H3_REPLACE_STORES(821B9E60, value_list_append, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    uint32_t owner = ctx.r3.u32;
    uint32_t result = ctx.r3.u32;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    if (memory.Load32(owner + 16) == 0xFFFFFFFF)
    {
        uint32_t source = memory.Load32(owner + 8);
        std::optional<uint32_t> handle =
            DatumNewCall(memory, stores, run, frame, 0x821B9E94, Zext(tls), 492, ctx.r3.u64, memory.Load32(tls + 492));
        if (!handle)
            return std::nullopt;
        uint32_t list = Element(memory, memory.Load32(tls + 492), *handle, 136);
        memory.Store32(list + 132, source);
        memory.Store16(list + 2, 0);
        memory.Store32(owner + 16, *handle);
        result = *handle;
    }
    uint32_t list = Element(memory, memory.Load32(tls + 492), memory.Load32(owner + 16), 136);
    int32_t count = int16_t(memory.Load16(list + 2));
    memory.Store32(list + ((uint32_t(count + 1) << 2) & 0xFFFFFFFC), ctx.r4.u32);
    memory.Store16(list + 2, uint16_t(memory.Load16(list + 2) + 1));
    return Finish(memory, stores, result);
})

// table_425c_entry_new(r3 value) -> the new handle: LR, r30 / r31 and
// the 112-byte frame recorded; datum_new(0x828C425C's array, 144-byte
// elements); +8 = r3, +4 = 0, bytes +12 / +13 = 0xFF, +14 = 0, +16 =
// NONE, +116 .. +136 = (0, 0, 0x80000000, 0, 0, 0); +32 heads a list of
// three 12-byte nodes at +44 / +56 / +68 (next, 0, 0x80000000 | kind);
// +108 = 0. A full array (-1) is used as the original uses it: index
// 0xFFFF's element (name unconfirmed).
H3_REPLACE_STORES(82250618, table_425c_entry_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveGprLr(memory, sp, uint32_t(ctx.lr), { ctx.r30.u64, ctx.r31.u64 });
    memory.Store32(frame, sp);
    uint32_t array = memory.Load32(kArray425C);
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82250640, ctx.r29.u64, ctx.r3.u64, Zext(array), array);
    if (!handle)
        return std::nullopt;
    uint32_t e = Element(memory, array, *handle, 144);
    if (e == 0)
        return Finish(memory, stores, handle);
    memory.Store32(e + 8, ctx.r3.u32);
    memory.Store32(e + 4, 0);
    memory.Store8(e + 12, 0xFF);
    memory.Store8(e + 13, 0xFF);
    memory.Store8(e + 14, 0);
    memory.Store32(e + 16, 0xFFFFFFFF);
    memory.Store32(e + 116, 0);
    memory.Store32(e + 120, 0);
    memory.Store32(e + 124, 0x80000000);
    memory.Store32(e + 128, 0);
    memory.Store32(e + 132, 0);
    memory.Store32(e + 136, 0);
    uint32_t head = e + 32;
    if (head == 0)
        return Finish(memory, stores, handle);
    memory.Store32(head + 4, 0);
    memory.Store32(head + 0, head + 12);
    memory.Store32(head + 8, 0x80000001);
    memory.Store32(head + 12, 0);
    memory.Store32(head + 16, 0);
    memory.Store32(head + 20, 0x80000000);
    memory.Store32(head + 28, 0);
    memory.Store32(head + 32, 0x80000004);
    memory.Store32(head + 24, head + 36);
    memory.Store32(head + 76, 0);
    return Finish(memory, stores, handle);
})

// prop_reference_new(r3 prop) -> the new prop reference's handle (TLS
// 104, 60 bytes), -1 when full: __savegprlr_29 and the 112-byte frame
// recorded; prop = TLS 144 element r3 (196 bytes); datum_new; +24 / +56
// = 0.0, +52 = FLT_MAX, u16 +32 / +34 = 0, +8 / +12 / +20 / +36 .. +48 =
// NONE, byte +6 = 0xFF, +16 = the prop's +8, bytes +2 / +28 = the low
// bytes of its u16 +2 / +4, bytes +30 = 4, +3 / +4 / +5 / +7 / +29 / +31
// = 0 (name unconfirmed).
H3_REPLACE_STORES(82557150, prop_reference_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 112;
    SaveEntryGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint64_t propRegister = Zext(memory.Load32(memory.Load32(tls + 144) + kElementsOffset)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 196;
    uint32_t prop = uint32_t(propRegister);
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x82557184, 104, Zext(tls), propRegister, memory.Load32(tls + 104));
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, memory.Load32(tls + 104), *handle, 60);
    uint32_t zero = objects::Load32(kRealZero), max = objects::Load32(kRealMax);
    memory.Store32(e + 24, zero);
    memory.Store16(e + 32, 0);
    memory.Store16(e + 34, 0);
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 6, 0xFF);
    memory.Store32(e + 16, memory.Load32(prop + 8));
    memory.Store8(e + 2, uint8_t(memory.Load16(prop + 2)));
    uint16_t kind = memory.Load16(prop + 4);
    memory.Store32(e + 52, max);
    memory.Store32(e + 56, zero);
    memory.Store32(e + 12, 0xFFFFFFFF);
    memory.Store32(e + 8, 0xFFFFFFFF);
    memory.Store8(e + 31, 0);
    memory.Store8(e + 30, 4);
    memory.Store8(e + 29, 0);
    memory.Store32(e + 36, 0xFFFFFFFF);
    memory.Store8(e + 28, uint8_t(kind));
    memory.Store32(e + 40, 0xFFFFFFFF);
    memory.Store32(e + 44, 0xFFFFFFFF);
    memory.Store32(e + 48, 0xFFFFFFFF);
    memory.Store8(e + 7, 0);
    memory.Store8(e + 3, 0);
    memory.Store8(e + 4, 0);
    memory.Store8(e + 5, 0);
    return Finish(memory, stores, handle);
})

// tls596_entry_new_random(r3 seeded) -> the new TLS 596 entry's handle
// (76 bytes), -1 when full (0x8319A443 = 0 then): __savegprlr_29 and the
// 128-byte frame recorded; datum_new; +4 = NONE, +12 = 0.0, +8 = 0; four
// u16 at +20 .. +26 = fctiwz(single(single(r) x 1/65535) x 65535.0) with
// r = the high half of r3's +28 seed advanced each time (std r, then
// stfiwx, at the frame +80); 0x8319A443 = 1 before the last (name
// unconfirmed).
H3_REPLACE_STORES(822B5E68, tls596_entry_new_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128, seeded = ctx.r3.u32;
    SaveEntryGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x822B5E88, Zext(tls), 596, ctx.r3.u64, memory.Load32(tls + 596));
    if (!handle)
        return std::nullopt;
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
        uint32_t seed = memory.Load32(seeded + 28) * kRandomMultiplier + kRandomIncrement;
        memory.Store32(seeded + 28, seed);
        if (i == 3)
            memory.Store8(kRoomByte596, 1);
        uint32_t r = seed >> 16;
        memory.Store64(frame + 80, r);
        double value = Single(Single(Single(double(r)) * scale) * range);
        memory.Store32(frame + 80, uint32_t(ppc::Fctiwz(value)));
        memory.Store16(e + 20 + 2 * i, uint16_t(memory.Load32(frame + 80)));
    }
    return Finish(memory, stores, handle);
})

namespace
{
    // tls340_entry_new_random's body (82142920) at sp with return address
    // lr, r20 .. r31 (64 bits) as the caller holds them at the bl, the
    // owner register (r3, 64 bits) and the fields r4 .. r9: what it stores
    // and returns (the handle or -1).
    std::optional<uint32_t> Tls340EntryNewRandom(FlatMemory& memory, GuestStores& stores, Run run, const PPCContext& ctx,
        uint32_t sp, uint32_t lr, const uint64_t saved[12], uint64_t ownerRegister, const uint32_t fields[6])
    {
        uint32_t frame = sp - 192, owner = uint32_t(ownerRegister);
        for (int n = 20; n <= 31; n++)
            memory.Store64(sp - 8 * uint32_t(33 - n), saved[n - 20]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        uint32_t ownerFlags = memory.Load16(owner + 34);
        uint32_t slot = memory.Load8(owner + 0);
        if (((ownerFlags >> 5) & 1) != 0)
            return 0xFFFFFFFFu;
        uint32_t tag = memory.Load32(owner + 16);
        bool usable = false;
        if (tag != 0xFFFFFFFF && memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4) != 0)
            usable = int32_t(memory.Load32(owner + 76)) > 0;
        if (!usable)
            return 0xFFFFFFFFu;
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t array = memory.Load32(tls + 340);
        if (!HasRoom(memory, array, 432, slot))
        {
            memory.Store8(kRoomBytes340 + slot, 0);
            return 0xFFFFFFFFu;
        }
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x821429F8, ownerRegister, Zext(tls), 340, array);
        if (!handle)
            return std::nullopt;
        uint32_t e = Element(memory, memory.Load32(tls + 340), *handle, 88);
        uint32_t bits = (memory.Load16(e + 8) & 0xFF84) | 0x79;
        memory.Store16(e + 8, uint16_t(bits));
        uint32_t flags = memory.Load16(owner + 34);
        if (((flags >> 12) & 1) != 0 || (flags & 1) != 0)
            bits |= 4;
        else
            bits &= 0xFFFB;
        memory.Store16(e + 8, uint16_t(bits));
        memory.Store32(e + 44, fields[5]);
        double scale = double(objects::LoadFloat(kRealOneOver65535));
        for (uint32_t i = 0; i < 4; i++)
        {
            uint32_t seed = memory.Load32(e + 44) * kRandomMultiplier + kRandomIncrement;
            memory.Store32(e + 44, seed);
            uint32_t r = seed >> 16;
            memory.Store64(frame + 80, r);
            memory.Store32(e + 48 + 4 * i, objects::SingleBits(Single(Single(double(r)) * scale)));
        }
        memory.Store32(e + 20, fields[0]);
        memory.Store32(e + 12, fields[1]);
        uint8_t ownerByte = memory.Load8(owner + 0);
        memory.Store32(e + 72, 0xFFFFFFFF);
        memory.Store32(e + 76, 0xFFFFFFFF);
        memory.Store32(e + 64, 0xFFFFFFFF);
        memory.Store32(e + 68, 0xFFFFFFFF);
        memory.Store8(e + 17, ownerByte);
        memory.Store16(e + 10, uint16_t(fields[2]));
        memory.Store8(e + 16, uint8_t(fields[3]));
        memory.Store16(e + 18, uint16_t(fields[4]));
        memory.Store16(e + 86, 0);
        memory.Store8(kRoomBytes340 + slot, 1);
        return handle;
    }
}

// tls340_entry_new_random(r3 owner, r4 .. r9 fields) -> the new TLS 340
// entry's handle (88 bytes), or -1: __savegprlr_20 and the 192-byte frame
// recorded; owner u16 +34 bit 5 set -> -1; owner +16 must be a tag with
// an address and s32 +76 > 0, else -1; slot = owner byte +0: the count +
// 1 above the limit row (+432) slot -> 0x8319A434[slot] = 0, -1. Else
// datum_new: u16 +8 = (+8 & 0xFF84) | 0x79, | 4 when the owner's u16 +34
// has bit 12 or bit 0 set, else & ~4; +44 = r9 (the seed), four reals
// +48 .. = single(single(r) x 1/65535) with r = the advanced seed's high
// half (std at the frame +80); +20 = r4, +12 = r5, +64 .. +76 = NONE, byte
// +17 = owner byte +0, u16 +10 = r6, byte +16 = r7, u16 +18 = r8, u16
// +86 = 0; 0x8319A434[slot] = 1. A full array (-1): index 0xFFFF's
// element, as the original (Tls340EntryNewRandom; name unconfirmed).
H3_REPLACE_STORES(82142920, tls340_entry_new_random, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    const uint64_t saved[12] = { ctx.r20.u64, ctx.r21.u64, ctx.r22.u64, ctx.r23.u64, ctx.r24.u64, ctx.r25.u64, ctx.r26.u64,
        ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    const uint32_t fields[6] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32 };
    return Finish(memory, stores, Tls340EntryNewRandom(memory, stores, run, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, fields));
})

// tls340_entry_new_from_record(r3 record) -> the new entry's handle or -1
// (also stored to 0x82745CC8): tls340_entry_new_random (82142920,
// Tls340EntryNewRandom, LR 0x82236888, r31 = r3) with owner = the record
// +8 tag's +48 block (68-byte entries by byte +16) +60 + 92 x record +56,
// fields +4, +8, +56, byte +16, u16 +18, +28. A handle -> its 88-byte
// element (TLS 340): u16 +32 / +34 = record u16 +24 / +26, +24 =
// fctiwz(record +36) (stfiwx), +28 = +60, +36 / +40 = +40 / +44 (lfs /
// stfs), +80 = +48, u16 +84 = +52's low half; u16 +8 bit 7 = record +20
// bit 2, bit 8 = bit 3, | 4 with bit 1 (re-read each time). LR, r31 and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82236820, tls340_entry_new_from_record, {
    // lis -32140 + 23752 = 0x82745CC8 (the last handle).
    constexpr uint32_t kLastHandle = 0x82745CC8;
    if (ppc::FlushModeOn())
        return std::nullopt;
    FlatMemory memory;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t datum = memory.Load32(record + 8);
    uint32_t byte16 = memory.Load8(record + 16);
    uint32_t index = memory.Load32(record + 56);
    uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    uint32_t block = memory.Load32(tag + 48) + byte16 * 68;
    uint64_t ownerRegister = Zext(memory.Load32(block + 60)) + Zext(index) * 92;
    const uint32_t fields[6] = { memory.Load32(record + 4), datum, index, byte16, memory.Load16(record + 18), memory.Load32(record + 28) };
    const uint64_t saved[12] = { ctx.r20.u64, ctx.r21.u64, ctx.r22.u64, ctx.r23.u64, ctx.r24.u64, ctx.r25.u64, ctx.r26.u64,
        ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r3.u64 };
    std::optional<uint32_t> handle = Tls340EntryNewRandom(memory, stores, run, ctx, frame, 0x82236888, saved, ownerRegister, fields);
    if (!handle)
        return std::nullopt;
    if (*handle == 0xFFFFFFFF)
    {
        memory.Store32(kLastHandle, 0xFFFFFFFF);
        return Finish(memory, stores, *handle);
    }
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t e = Element(memory, memory.Load32(tls + 340), *handle, 88);
    memory.Store16(e + 32, memory.Load16(record + 24));
    memory.Store16(e + 34, memory.Load16(record + 26));
    double value = double(memory.LoadFloat(record + 36));
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(e + 24, uint32_t(ppc::Fctiwz(value)));
    memory.Store32(e + 28, memory.Load32(record + 60));
    memory.Store32(e + 36, objects::FloatRegisterBits(memory.Load32(record + 40)));
    memory.Store32(e + 40, objects::FloatRegisterBits(memory.Load32(record + 44)));
    memory.Store32(e + 80, memory.Load32(record + 48));
    memory.Store16(e + 84, uint16_t(memory.Load32(record + 52)));
    uint32_t flags = memory.Load16(e + 8);
    flags = ((memory.Load32(record + 20) >> 2) & 1) != 0 ? (flags | 0x80) : (flags & 0xFF7F);
    memory.Store16(e + 8, uint16_t(flags));
    flags = memory.Load16(e + 8);
    flags = ((memory.Load32(record + 20) >> 3) & 1) != 0 ? (flags | 0x100) : (flags & 0xFEFF);
    memory.Store16(e + 8, uint16_t(flags));
    if ((memory.Load32(record + 20) & 2) != 0)
        memory.Store16(e + 8, uint16_t(memory.Load16(e + 8) | 4));
    memory.Store32(kLastHandle, *handle);
    return Finish(memory, stores, *handle);
})

// tls400_entry_new(r3 slot byte, r4 .. r7, r9 fields) -> the new TLS 400
// entry's handle (44 bytes), or -1: __savegprlr_22 and the 176-byte frame
// recorded; the count + 1 above the limit row (+352) (r3 & 0xFF) ->
// 0x8319A448[slot] = 0, -1. Else datum_new: +28 / +32 / +36 = 0.0, +16 =
// r4, byte +9 = r3, +4 = r5, byte +8 = r6, u16 +10 = r7, +20 = NONE,
// byte +26 = r9, byte +27 = 0xFF, +40 = 0, u16 +24 = (u16 +24 & 0xFFF0)
// | 7 (rlwimi mask 0xFFFF000F); 0x8319A448[slot] = 1. A full array (-1):
// index 0xFFFF's element, as the original (name unconfirmed).
H3_REPLACE_STORES(821460C0, tls400_entry_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t slot = ctx.r3.u32 & 0xFF;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + 400);
    if (!HasRoom(memory, array, 352, slot))
    {
        memory.Store8(kRoomBytes400 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82146130, 400, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = Element(memory, memory.Load32(tls + 400), *handle, 44);
    uint32_t zero = objects::Load32(kRealZero);
    uint32_t bits = (memory.Load16(e + 24) & 0x0000FFF0) | 7;
    memory.Store32(e + 28, zero);
    memory.Store32(e + 32, zero);
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 36, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 26, uint8_t(ctx.r9.u32));
    memory.Store8(e + 27, 0xFF);
    memory.Store32(e + 40, 0);
    memory.Store16(e + 24, uint16_t(bits));
    memory.Store8(kRoomBytes400 + slot, 1);
    return Finish(memory, stores, handle);
})

// tls4_entry_new(r3 owner, r4 value) -> the new TLS 4 entry's handle (28
// bytes), -1 for owner NONE or a full array: __savegprlr_27 and the
// 128-byte frame recorded; datum_new(TLS 4) (LR 0x821FE54C; r29 = -1, r30
// = the TLS block, r31 = 4); bytes +3 = 2, +2 = 3, u16 +4 = 0 then 0x200,
// +8 = 0.0, +12 = owner, +16 = NONE, u16 +6 = 0xFFFF, +20 = r4, u16 +4 |=
// 1 (name unconfirmed).
H3_REPLACE_STORES(821FE518, tls4_entry_new, {
    constexpr uint32_t kTlsEntries4 = 4;
    constexpr uint32_t kRealZero = 0x8202251C;
    FlatMemory memory;
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    if (owner == 0xFFFFFFFF)
        return Finish(memory, stores, 0xFFFFFFFFu);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t array = memory.Load32(tls + kTlsEntries4);
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x821FE54C, 0xFFFFFFFFFFFFFFFFull, Zext(tls), kTlsEntries4, array);
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries4) + kElementsOffset) + (*handle & 0xFFFF) * 28;
    memory.Store8(e + 3, 2);
    memory.Store8(e + 2, 3);
    memory.Store16(e + 4, 0);
    memory.Store16(e + 4, 0x200);
    memory.Store32(e + 8, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store32(e + 12, owner);
    memory.Store32(e + 16, 0xFFFFFFFF);
    memory.Store16(e + 6, 0xFFFF);
    memory.Store32(e + 20, ctx.r4.u32);
    memory.Store16(e + 4, uint16_t(memory.Load16(e + 4) | 1));
    return Finish(memory, stores, handle);
})

// tls392_entry_new_if_room(r3 byte slot (and its full word), r4 .. r7, r9)
// -> the new TLS 392 entry's handle (48 bytes), or -1 when the array's
// count + 1 is above the limit (0x828C43A8 +4 -> +192 + 16 slot +12,
// unsigned; 0x8319A438[slot] = 0 then). Else datum_new(TLS 392) (LR
// 0x822B48B0; r29 = 392, r30 = r3, r31 = the slot), not checked for -1
// (as listed: index 0xFFFF); +32 / +36 / +40 = 0.0, +16 = r4, byte +9 =
// r3, +4 = r5, byte +8 = r6, u16 +10 = r7, +24 = -1, byte +30 = r9, +31 =
// 0xFF, +44 = 0, u16 +28 = (u16 +28 & 0xFFE0) | 3 (rlwimi 0,27,15);
// 0x8319A438[slot] = 1. __savegprlr_22 and the 176-byte frame recorded
// (name unconfirmed).
H3_REPLACE_STORES(822B4840, tls392_entry_new_if_room, {
    constexpr uint32_t kTlsEntries392 = 392;
    constexpr uint32_t kRoomBytes392 = 0x8319A438;
    constexpr uint32_t kRealZero = 0x8202251C;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 192) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTlsEntries392);
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes392 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x822B48B0, kTlsEntries392, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries392) + kElementsOffset) + (*handle & 0xFFFF) * 48;
    uint16_t bits = memory.Load16(e + 28);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    memory.Store32(e + 32, zero);
    memory.Store32(e + 36, zero);
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 40, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    memory.Store32(e + 24, 0xFFFFFFFF);
    memory.Store8(e + 30, uint8_t(ctx.r9.u32));
    memory.Store8(e + 31, 0xFF);
    memory.Store32(e + 44, 0);
    memory.Store16(e + 28, uint16_t((bits & 0xFFE0) | 3));
    memory.Store8(kRoomBytes392 + slot, 1);
    return Finish(memory, stores, handle);
})

namespace
{
    // 82461308 / 82145B68 (the same code over TLS 544 / 464): r3 byte slot,
    // r4 key -> the new 20-byte entry's handle, or -1 when the array's count
    // + 1 is above the limit (0x828C43A8 +4 -> +limits + 16 slot +12,
    // unsigned; room[slot] = 0 then). Else datum_new (LR lr; r29 = the TLS
    // slot, r30 = r4, r31 as on entry), not checked for -1 (index 0xFFFF,
    // as 822B4840); +16 = 0.0, u16 +12 = the handle, byte +14 = 0, +4 =
    // NONE, +8 = key; the key's own element in the same array (8245F268 /
    // 82460FF8, inlined, frameless: key not NONE, index below s32 +56,
    // nonzero s16 salt == key >> 16, else none) gets +4 = the handle;
    // room[slot] = 1. __savegprlr_27 and the 128-byte frame recorded.
    std::optional<uint32_t> KeyedEntryNewIfRoom(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t tlsSlot,
        uint32_t limitsOffset, uint32_t roomBytes, uint32_t lr)
    {
        constexpr uint32_t kRealZero = 0x8202251C;
        FlatMemory memory;
        uint32_t sp = ctx.r1.u32, frame = sp - 128, key = ctx.r4.u32;
        uint32_t slot = ctx.r3.u32 & 0xFF;
        SaveEntryGprLr(memory, ctx, 27);
        memory.Store32(frame, sp);
        uint32_t tls = objects::Load32(ctx.r13.u32);
        uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
        uint32_t limit = memory.Load32(memory.Load32(limits + limitsOffset) + (slot << 4) + 12);
        uint32_t array = memory.Load32(tls + tlsSlot);
        if (memory.Load32(array + 60) + 1 > limit)
        {
            memory.Store8(roomBytes + slot, 0);
            return Finish(memory, stores, 0xFFFFFFFFu);
        }
        std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, lr, tlsSlot, ctx.r4.u64, ctx.r31.u64, array);
        if (!handle)
            return std::nullopt;
        uint32_t e = memory.Load32(memory.Load32(tls + tlsSlot) + kElementsOffset) + (*handle & 0xFFFF) * 20;
        memory.Store32(e + 16, objects::FloatRegisterBits(objects::Load32(kRealZero)));
        memory.Store16(e + 12, uint16_t(*handle));
        memory.Store8(e + 14, 0);
        memory.Store32(e + 4, 0xFFFFFFFF);
        memory.Store32(e + 8, key);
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
        memory.Store8(roomBytes + slot, 1);
        return Finish(memory, stores, handle);
    }
}

// tls544_entry_new_if_room(r3 byte slot, r4 key) -> the handle or -1:
// KeyedEntryNewIfRoom over TLS 544, limits +252, room bytes 0x8319A4F4
// (lis -31974 - 23308), datum_new's LR 0x82461360 (name unconfirmed).
H3_REPLACE_STORES(82461308, tls544_entry_new_if_room, {
    return KeyedEntryNewIfRoom(ctx, stores, run, 544, 252, 0x8319A4F4, 0x82461360);
})

// tls464_entry_new_if_room(r3 byte slot, r4 key) -> the handle or -1:
// KeyedEntryNewIfRoom over TLS 464, limits +512, room bytes 0x8319A4EC
// (lis -31974 - 23316), datum_new's LR 0x82145BC0 (name unconfirmed).
H3_REPLACE_STORES(82145B68, tls464_entry_new_if_room, {
    return KeyedEntryNewIfRoom(ctx, stores, run, 464, 512, 0x8319A4EC, 0x82145BC0);
})

// tls428_entry_new_linked(r3 byte slot, r4 TLS 396 handle, r5 value) ->
// the new TLS 428 entry's handle (144 bytes), or -1 when the array's
// count + 1 is above the limit (0x828C43A8 +4 -> +472 + 16 slot +12,
// unsigned; 0x8319A460[slot] = 0 then). Else datum_new(TLS 428) (LR
// 0x82143340; r29 as on entry, r30 = the TLS block, r31 = 428): +88 =
// 0.0, u16 +4 = 0, +12 = NONE, u16 +2 = 0, +8 = NONE, +20 = r4, +24 = r5;
// then datum_new(TLS 420) (LR 0x821433B8; r29 = the first handle (all
// ones for -1), r30 = the TLS block, r31 = the entry): its 24-byte entry
// +4 = the r4 TLS 396 element's (96 bytes) +20, +8 = r5, +12 = the first
// handle, +16 = NONE, u16 +20 = 0; entry +16 = the second handle; memset
// (8258E5C0, frameless) entry +28 .. +87 to 0xFF; 0x8319A460[slot] = 1.
// Neither handle is checked for -1 (index 0xFFFF, as 822B4840).
// __savegprlr_23 and the 160-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821432E0, tls428_entry_new_linked, {
    constexpr uint32_t kTls428 = 428, kTls396 = 396, kTls420 = 420;
    constexpr uint32_t kRoomBytes428 = 0x8319A460;
    constexpr uint32_t kRealZero = 0x8202251C;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 160, value = ctx.r5.u32, link = ctx.r4.u32;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 23);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 472) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTls428);
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes428 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x82143340, ctx.r29.u64, Zext(tls), kTls428, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTls428) + kElementsOffset) + (*handle & 0xFFFF) * 144;
    memory.Store32(e + 88, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    memory.Store16(e + 4, 0);
    memory.Store32(e + 12, 0xFFFFFFFF);
    memory.Store16(e + 2, 0);
    memory.Store32(e + 8, 0xFFFFFFFF);
    memory.Store32(e + 20, link);
    memory.Store32(e + 24, value);
    uint32_t linked = memory.Load32(memory.Load32(memory.Load32(tls + kTls396) + kElementsOffset) + (link & 0xFFFF) * 96 + 20);
    uint64_t first = *handle == 0xFFFFFFFF ? 0xFFFFFFFFFFFFFFFFull : Zext(*handle);
    std::optional<uint32_t> second = DatumNewCall(memory, stores, run, frame, 0x821433B8, first, Zext(tls), Zext(e), memory.Load32(tls + kTls420));
    if (!second)
        return std::nullopt;
    uint32_t e2 = memory.Load32(memory.Load32(tls + kTls420) + kElementsOffset) + (*second & 0xFFFF) * 24;
    memory.Store32(e2 + 4, linked);
    memory.Store32(e2 + 8, value);
    memory.Store32(e2 + 12, *handle);
    memory.Store32(e2 + 16, 0xFFFFFFFF);
    memory.Store16(e2 + 20, 0);
    memory.Store32(e + 16, *second);
    for (uint32_t i = 0; i < 60; i++)
        memory.Store8(e + 28 + i, 0xFF);
    memory.Store8(kRoomBytes428 + slot, 1);
    return Finish(memory, stores, handle);
})

// tls404_entry_new_if_room(r3 byte slot (and its full word), r4 .. r7,
// r9) -> the new TLS 404 entry's handle (44 bytes), or -1 when the array's
// count + 1 is above the limit (0x828C43A8 +4 -> +112 + 16 slot +12,
// unsigned; 0x8319A454[slot] = 0 then). Else datum_new(TLS 404) (LR
// 0x822B6BC8; r29 = 404, r30 = r3, r31 = the slot), not checked for -1
// (index 0xFFFF, as 822B4840, its sibling): +28 / +32 / +36 = 0.0, +16 =
// r4, byte +9 = r3, +4 = r5, byte +8 = r6, u16 +10 = r7, +20 = -1, byte
// +26 = r9, +27 = 0xFF, +40 = 0, u16 +24 = (u16 +24 & 0xFFF0) | 7
// (rlwimi 0,28,15 keeps 0xFFF0); 0x8319A454[slot] = 1. __savegprlr_22 and
// the 176-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822B6B58, tls404_entry_new_if_room, {
    constexpr uint32_t kTlsEntries404 = 404;
    constexpr uint32_t kRoomBytes404 = 0x8319A454;
    constexpr uint32_t kRealZero = 0x8202251C;
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 176;
    uint32_t slot = ctx.r3.u32 & 0xFF;
    SaveEntryGprLr(memory, ctx, 22);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t limits = memory.Load32(memory.Load32(kLimitsDefinition) + 4);
    uint32_t limit = memory.Load32(memory.Load32(limits + 112) + (slot << 4) + 12);
    uint32_t array = memory.Load32(tls + kTlsEntries404);
    if (memory.Load32(array + 60) + 1 > limit)
    {
        memory.Store8(kRoomBytes404 + slot, 0);
        return Finish(memory, stores, 0xFFFFFFFFu);
    }
    std::optional<uint32_t> handle = DatumNewCall(memory, stores, run, frame, 0x822B6BC8, kTlsEntries404, ctx.r3.u64, slot, array);
    if (!handle)
        return std::nullopt;
    uint32_t e = memory.Load32(memory.Load32(tls + kTlsEntries404) + kElementsOffset) + (*handle & 0xFFFF) * 44;
    uint16_t bits = memory.Load16(e + 24);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    memory.Store32(e + 28, zero);
    memory.Store32(e + 32, zero);
    memory.Store32(e + 16, ctx.r4.u32);
    memory.Store32(e + 36, zero);
    memory.Store8(e + 9, uint8_t(ctx.r3.u32));
    memory.Store32(e + 4, ctx.r5.u32);
    memory.Store8(e + 8, uint8_t(ctx.r6.u32));
    memory.Store16(e + 10, uint16_t(ctx.r7.u32));
    memory.Store32(e + 20, 0xFFFFFFFF);
    memory.Store8(e + 26, uint8_t(ctx.r9.u32));
    memory.Store8(e + 27, 0xFF);
    memory.Store32(e + 40, 0);
    memory.Store16(e + 24, uint16_t((bits & 0xFFF0) | 7));
    memory.Store8(kRoomBytes404 + slot, 1);
    return Finish(memory, stores, handle);
})

// tls180_group_new(r3 leader, r4 s16 kind, r5 state) -> the new TLS 180
// element's (204 bytes) handle, -1 when full: its ten 12-byte members
// cleared (+4 NONE, u16 +8 = 0), the first the leader with u16 +8 = 3;
// u16 +124 = the kind, +126 = 1, +140 = 0, byte +128 = 0, +132 = 0, +136 =
// NONE; state byte +44 = 1, +36 = the handle, u16 +42 / +40 = 0.
// __savegprlr_27, 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(82558F60, tls180_group_new, {
    FlatMemory memory;
    uint32_t sp = ctx.r1.u32, frame = sp - 128, state = ctx.r5.u32;
    SaveEntryGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    std::optional<uint32_t> handle =
        DatumNewCall(memory, stores, run, frame, 0x82558F88, ctx.r5.u64, Zext(tls), 180, objects::TlsSlot(ctx, 180));
    if (!handle || *handle == 0xFFFFFFFF)
        return Finish(memory, stores, handle);
    uint32_t e = Element(memory, objects::TlsSlot(ctx, 180), *handle, 204);
    for (uint32_t i = 1; i < 10; i++)
    {
        memory.Store32(e + i * 12 + 4, 0xFFFFFFFF);
        memory.Store16(e + i * 12 + 8, 0);
    }
    memory.Store16(e + 124, uint16_t(ctx.r4.u32));
    memory.Store32(e + 132, 0);
    memory.Store8(e + 128, 0);
    memory.Store32(e + 4, ctx.r3.u32);
    memory.Store16(e + 126, 1);
    memory.Store16(e + 8, 3);
    memory.Store32(e + 136, 0xFFFFFFFF);
    memory.Store16(e + 140, 0);
    memory.Store8(state + 44, 1);
    memory.Store32(state + 36, *handle);
    memory.Store16(state + 42, 0);
    memory.Store16(state + 40, 0);
    return Finish(memory, stores, handle);
})
