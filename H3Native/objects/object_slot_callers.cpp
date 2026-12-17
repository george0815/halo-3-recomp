// Object writers over verified natives (docs/ROADMAP.md 6.4 simulation,
// objects; addresses 8234-8254): linked animation flags, a weapon slot's
// charge ticks, a squad-cell object link, two AI conditions, decompiled as
// H3_REPLACE_STORES (replace.h). Callees: linked_flag_set (820ED108),
// object_slot_reset (8234E840) and object_set_flag_364 (820D3CE0)
// inlined (frameless); floor (820EDED8), object_is_upended (820A1AD0) and
// actor_get_squad_leader_relation (820CB738), which only read, called.
// Frames (LR, saved registers, back chain) and stack stores are recorded.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820EDED8);  // floor
PPC_EXTERN_FUNC(sub_820A1AD0);  // object_is_upended
PPC_EXTERN_FUNC(sub_820CB738);  // actor_get_squad_leader_relation

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kRealOne = 0x820221FC;

    void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // rN .. r31 at -8 x (33 - N), LR at -8, the back chain; returns the
    // frame (first = 32: LR only).
    uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        const PPCRegister* registers[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        for (int n = first; n <= 31; n++)
            Store64(memory, sp - 8 * uint32_t(33 - n), registers[n - 26]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0) + 12);
    }
    uint32_t Block(const StoreOverlay& memory, uint32_t data, uint32_t field)
    {
        return data + uint32_t(int32_t(int16_t(memory.Load16(data + field))));
    }

    // linked_flag_set (820ED108, frameless): byte +50 bit 0 of the second
    // record (+52), and of the first unless clearing with a second active.
    void LinkedFlagSet(StoreOverlay& memory, uint32_t record, bool on)
    {
        auto active = [&](uint32_t at) {
            return memory.Load8(at + 17) != 0 && memory.Load32(at) != kNone && memory.Load16(at + 10) < 0x8000;
        };
        auto set = [&](uint32_t at) {
            if (active(at) && (memory.Load16(at + 12) & 1) != 0)
                memory.Store8(at + 50, on ? uint8_t(memory.Load8(at + 50) | 1) : uint8_t(memory.Load8(at + 50) & ~1));
        };
        set(record + 52);
        if (on || !active(record + 52))
            set(record);
    }

    uint32_t LinkedFlagAndState(StoreOverlay& memory, const PPCContext& ctx, uint16_t state)
    {
        PushFrame(memory, ctx, 32, 96);
        uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
        uint32_t block = Block(memory, data, 358);
        LinkedFlagSet(memory, Block(memory, data, 336), true);
        memory.Store16(block + 8, state);
        return 1;
    }
}

// object_animation_state_3_set / _1_set(r3 object) -> 1: linked_flag_set
// on the block at s16 +336, then u16 +8 of the block at s16 +358 = 3 / 1
// (names unconfirmed).
H3_REPLACE_STORES(8238F1F0, object_animation_state_3_set, {
    StoreOverlay memory(stores);
    return LinkedFlagAndState(memory, ctx, 3);
})
H3_REPLACE_STORES(8238F3F0, object_animation_state_1_set, {
    StoreOverlay memory(stores);
    return LinkedFlagAndState(memory, ctx, 1);
})

// object_slot_charge_start(r3 object, r4 s16 slot) -> r3 as it came: the
// slot's (52 bytes) byte +437 = 4, u16 +438 = floor(ticks of the
// definition slot's (+1120, 308 bytes) +32 seconds) - floor(ticks of (1.0
// - its +36) x +32); at 0, object_slot_reset. Saves r26-r31, conversions
// at frame +80 / +88 (name unconfirmed).
H3_REPLACE_STORES(8234E8B8, object_slot_charge_start, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t frame = PushFrame(memory, ctx, 26, 160), object = ctx.r3.u32;
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = ObjectData(memory, ctx, object), at = data + uint32_t(slot * 52);
    int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    Store64(memory, frame + 88, uint64_t(int64_t(rate)));
    uint32_t entry = memory.Load32(objects::RawTagAddress(memory.Load32(data)) + 1120) + uint32_t(slot * 308);
    double seconds = real(entry + 32), share = real(entry + 36);
    if (std::isnan(seconds) || std::isnan(share))
        return std::nullopt;
    auto floorOf = [&](double value) {
        ctx.f1.f64 = value;
        h3::native::Call(ctx, base, sub_820EDED8);
        return uint32_t(objects::TruncateToInt32(Single(ctx.f1.f64)));
    };
    uint32_t whole = floorOf(Single(Single(double(rate)) * seconds));
    double rest = Single(Single(real(kRealOne) - share) * seconds);
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    memory.Store32(frame + 88, whole);
    uint32_t start = floorOf(Single(rest * Single(double(rate))));
    memory.Store8(at + 437, 4);
    memory.Store32(frame + 80, start);
    memory.Store16(at + 438, uint16_t(whole - start));
    if (whole != start)
        return object;
    memory.Store8(at + 436, 0);
    memory.Store16(at + 442, 0);
    memory.Store8(at + 437, 0);
    if (((memory.Load32(entry) >> 11) & 1) == 0 && slot != -1)
        memory.Store16(at + 440, uint16_t(memory.Load16(at + 440) & 0xFFFE));
    return object;
})

// tls292_object_link(r3 owner, r4 object) -> bool: an object whose +368 is
// 0 and whose block (s16 +374) has no owner (+8 NONE) goes first in the
// owner's (52 bytes) chain (+24, next +12): block +8 = the owner, +4 = the
// owner's +4; object_set_flag_364(object, 1); with bit 9 of its u16 +364
// the TLS 640 count goes up; the owner's u16 +20 too. LR and the 96-byte
// frame recorded (name unconfirmed).
H3_REPLACE_STORES(82524F48, tls292_object_link, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t object = ctx.r4.u32, owner = Element(memory, ctx, 292, ctx.r3.u32, 52);
    uint32_t data = ObjectData(memory, ctx, object);
    if (memory.Load32(data + 368) != 0)
        return 0;
    uint32_t block = Block(memory, data, 374);
    if (block == 0 || memory.Load32(block + 8) != kNone)
        return 0;
    memory.Store32(block + 12, memory.Load32(owner + 24));
    memory.Store32(owner + 24, object);
    memory.Store32(block + 8, ctx.r3.u32);
    memory.Store32(block + 4, memory.Load32(owner + 4));
    uint16_t flags = memory.Load16(data + 364);
    bool held = ((memory.Load32(data + 276) >> 2) & 1) != 0;
    memory.Store16(data + 364, held ? uint16_t(flags & ~1) : uint16_t(flags | 1));
    if (((memory.Load16(data + 364) >> 9) & 1) != 0)
    {
        uint32_t count = objects::TlsSlot(ctx, 640);
        memory.Store16(count, uint16_t(memory.Load16(count) + 1));
    }
    memory.Store16(owner + 20, uint16_t(memory.Load16(owner + 20) + 1));
    return 1;
})

// vehicle_entry_give_up_check(r4 state) -> -1 (the TLS 180 element's
// (state +36, 204 bytes) byte +128 = 2) when its vehicle (+144) is NONE or
// isn't upended, or while +128 is 1 and s16 +126 is below +150; else -2.
// Saves r29-r31, a 112-byte frame (name unconfirmed).
H3_REPLACE_STORES(825419C0, vehicle_entry_give_up_check, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t element = Element(memory, ctx, 180, memory.Load32(ctx.r4.u32 + 36), 204), vehicle = memory.Load32(element + 144);
    bool stop = vehicle == kNone || (h3::native::Call(ctx, base, sub_820A1AD0, vehicle) & 0xFF) == 0 ||
        (memory.Load8(element + 128) == 1 && int16_t(memory.Load16(element + 126)) < int16_t(memory.Load16(element + 150)));
    if (!stop)
        return uint32_t(-2);
    memory.Store8(element + 128, 2);
    return kNone;
})

// actor_squad_objective_flag_10_set(r3 actor) -> the actor's relation to
// its squad's leader (820CB738): 1 or 2 -> the squad's objective task
// record (TLS 732, 56 bytes, index from TLS 368 and the squad's +96 / +98)
// gets u16 +10 bit 10 unless bit 9 or 10 is set. LR, r31 and the 96-byte
// frame recorded (name unconfirmed).
H3_REPLACE_STORES(8253B018, actor_squad_objective_flag_10_set, {
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32;
    PushFrame(memory, ctx, 31, 96);
    uint32_t relation = h3::native::Call(ctx, base, sub_820CB738, index);
    if (uint32_t(int32_t(int16_t(uint16_t(relation))) - 1) > 1)
        return relation;
    uint32_t actor = Element(memory, ctx, tls::kActors, index, 2700);
    uint32_t squad = Element(memory, ctx, tls::kSquads, memory.Load32(actor + 48), 176);
    uint32_t objective = Element(memory, ctx, 368, memory.Load16(squad + 96), 10);
    int32_t task = int16_t(uint16_t(memory.Load16(objective + 2) + memory.Load16(squad + 98)));
    uint32_t record = objects::TlsSlot(ctx, 732) + uint32_t(task * 56);
    uint16_t flags = memory.Load16(record + 10);
    if ((flags & 0x600) == 0)
        memory.Store16(record + 10, uint16_t(flags | 0x400));
    return relation;
})
