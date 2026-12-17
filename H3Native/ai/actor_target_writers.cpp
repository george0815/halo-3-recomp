// Actor / prop-target writers (docs/ROADMAP.md 6.4 AI; addresses
// 8211B-82563): a prop reference's target state classified and stored, an
// actor's target offset read when its target state is high enough, and
// the actor's per-tick activity counters raised against the AI globals'
// once-per-tick limits, decompiled as H3_REPLACE_STORES (replace.h). The
// frameless leaves they call are inlined as their originals read guest
// memory: prop_reference_get_target_record 820AF9F0, the target state of
// a prop reference handle 820AFAF0, actor_find_slot_with_key 820AE5E0 and
// the actor activity test 820AE198. Actors are TLS 92 (2700 bytes), prop
// references TLS 104 (60), props TLS 144 (196), prop targets TLS 360 (256;
// +116 a state record), objects TLS 168 (16-byte headers, +12 data); AI
// globals TLS 112; game time TLS 188 (+8 seconds per tick, +12 the tick).
// Float compares follow the recompiled branches (NaN as there) and decline
// in flush mode (ppc::FlushModeOn). Each original's frame (LR, saved
// registers as 64-bit std pairs, back chain, its int-to-real spill) is
// recorded. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kElements = 68;         // data array: the elements
    constexpr uint32_t kTlsActors = 92;        // 2700-byte actors
    constexpr uint32_t kTlsPropRefs = 104;     // 60-byte prop references
    constexpr uint32_t kTlsAiGlobals = 112;    // AI globals
    constexpr uint32_t kTlsProps = 144;        // 196-byte props
    constexpr uint32_t kTlsObjects = 168;      // 16-byte object headers (+3 type, +12 data)
    constexpr uint32_t kTlsGameTime = 188;     // +8 seconds per tick, +12 the tick
    constexpr uint32_t kTlsPropTargets = 360;  // 256-byte prop targets (+116 the state record)

    // lis -32254 (0x82020000) + 8700 = 0x820221FC (1.0), + 9500 =
    // 0x8202251C (0.0), + 11712 = 0x82022DC0 (0.5); lis -32253
    // (0x82030000) - 20224 = 0x8202B100 (12.0), - 28200 more = 0x820242D8
    // (2.0); lis -32254 + 14816 + 15 = 0x820239EF: a byte in a table of
    // 20-byte entries indexed by 82563C90's r4 (all zero in the image).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwelve = 0x8202B100;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kOwnerCheckTable = 0x820239EF;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    uint32_t Array(const StoreOverlay& memory, uint32_t tls, uint32_t slot) { return memory.Load32(memory.Load32(tls + slot) + kElements); }

    uint32_t Element(const StoreOverlay& memory, uint32_t tls, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Array(memory, tls, slot) + (handle & 0xFFFF) * size;
    }

    // The prop target element of a prop reference's +20 handle (TLS 360,
    // index (handle << 8) & 0xFFFF00 bytes in), 0 when +20 is NONE.
    uint32_t TargetElement(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        uint32_t target = memory.Load32(reference + 20);
        if (target == kNone)
            return 0;
        return Array(memory, tls, kTlsPropTargets) + ((target << 8) & 0x00FFFF00);
    }

    // prop_reference_get_target_record (820AF9F0, frameless): the target
    // element + 4, or the +12 prop's element + 84 when +20 is NONE.
    uint32_t TargetRecord(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        if (memory.Load32(reference + 20) != kNone)
            return TargetElement(memory, tls, reference) + 4;
        return Element(memory, tls, kTlsProps, memory.Load32(reference + 12), 196) + 84;
    }

    // The target state record (820AFAF0 for a reference handle; inlined in
    // 82563C90): the target element + 116, 0 when +20 is NONE or the element
    // address is 0.
    uint32_t TargetState(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        uint32_t element = TargetElement(memory, tls, reference);
        return element != 0 ? element + 116 : 0;
    }

    // actor_find_slot_with_key (820AE5E0, frameless): the first index i in
    // 0 .. s16 +644 (inclusive; a negative count -> -1) whose slot (i < 8:
    // the s16 at actor + s16 (+628 + 2i) + 116; else -1) equals the key
    // (s16); -1 when none.
    int32_t ActorFindSlot(const StoreOverlay& memory, uint32_t tls, uint32_t handle, int32_t key)
    {
        uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
        int32_t count = int16_t(memory.Load16(actor + 644));
        for (int32_t i = 0; i <= count; i++)
        {
            int32_t slot = -1;
            if (i < 8)
            {
                int32_t offset = int16_t(memory.Load16(actor + uint32_t(314 + i) * 2));
                slot = int16_t(memory.Load16(actor + uint32_t(offset) + 116));
            }
            if (slot == int32_t(int16_t(key)))
                return i;
        }
        return -1;
    }

    // The actor activity test (820AE198, frameless): 1 when byte +825 is
    // set, +904 isn't NONE, the +20 object is NONE or its header type (+3)
    // isn't 0, or the object's byte +1218 isn't 1; else 0 when byte +154 is
    // set, else 1 when s16 +1216's bit 1 is clear.
    uint32_t ActorActive(const StoreOverlay& memory, uint32_t tls, uint32_t handle)
    {
        uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
        if (memory.Load8(actor + 825) != 0 || memory.Load32(actor + 904) != kNone)
            return 1;
        uint32_t object = memory.Load32(actor + 20);
        if (object == kNone)
            return 1;
        uint32_t header = Array(memory, tls, kTlsObjects) + ((object << 4) & 0x000FFFF0);
        if (memory.Load8(header + 3) != 0)
            return 1;
        uint32_t data = memory.Load32(header + 12);
        if (memory.Load8(data + 1218) != 1)
            return 1;
        if (memory.Load8(data + 154) != 0)
            return 0;
        return ((~uint32_t(int32_t(int16_t(memory.Load16(data + 1216))))) >> 1) & 1;
    }

    // seconds = single(single(ticks) x the seconds per tick), the ticks
    // spilled as 64 bits at frame + 80 (std / lfd / fcfid / frsp / fmuls).
    double TicksToSeconds(StoreOverlay& memory, uint32_t tls, uint32_t frame, int64_t ticks)
    {
        cseries::StoreRegister(memory, frame + 80, uint64_t(ticks));
        return Single(Real(memory, memory.Load32(tls + kTlsGameTime) + 8) * Single(double(ticks)));
    }
}

// prop_reference_state_update(r3 owner, r4 index, r5 reference) -> r3 the
// state (s16 caller): LR, r30 / r31 at -24 / -16 and the 112-byte frame
// recorded. record = the reference's target state (+20 not NONE and its
// TLS 360 element not 0: element + 116), else none. kind = s8 +28: 0 ->
// 0. s8 +2 not 1 / 6 -> 0. Target record (820AF9F0) byte +100 set -> 1.
// Byte +6 == 3 -> 13. Kind 1 or 2: r4 > 0 and the 0x820239EF byte of r4
// (20-byte entries) set: the prop's (+12) +36 actor (NONE: no) with its
// +1196 prop reference's prop +36 not the owner -> 2. Else distance +52
// below 2.0 (`bge` skips: NaN not) -> 12; below 12.0 -> 8, else 7; no
// record -> that, unstored; record s8 +52 above 2 -> that; else 9 when the
// target record's byte +104 is clear, 10 when s8 +52 is above 1, else 11.
// Kind 3 or more: no record -> 3, unstored; record s16 +0 bit 4 -> 3, bit
// 6 -> 4; else (tick - record +16) x seconds per tick below 1.0 (`bge`)
// and s16 record +2 at least 6 -> 6, else 5. Negative kinds -> 0. The
// result is stored to u16 record +2 when there is a record (name
// unconfirmed).
H3_REPLACE_STORES(82563C90, prop_reference_state_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t owner = ctx.r3.u32, reference = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 112;
    int32_t index = ctx.r4.s32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t record = TargetState(memory, tls, reference);
    auto finish = [&](uint32_t state) -> uint32_t {
        if (record != 0)
            memory.Store16(record + 2, uint16_t(state));
        return state;
    };
    int32_t kind = int8_t(memory.Load8(reference + 28));
    if (kind == 0)
        return finish(0);
    int32_t mode = int8_t(memory.Load8(reference + 2));
    if (mode != 1 && mode != 6)
        return finish(0);
    if (memory.Load8(TargetRecord(memory, tls, reference) + 100) != 0)
        return finish(1);
    if (memory.Load8(reference + 6) == 3)
        return finish(13);
    if (kind >= 1 && kind <= 2)
    {
        bool other = false;
        if (index > 0 && memory.Load8(kOwnerCheckTable + uint32_t(index) * 20) != 0)
        {
            uint32_t props = Array(memory, tls, kTlsProps);
            uint32_t actor = memory.Load32(props + (memory.Load32(reference + 12) & 0xFFFF) * 196 + 36);
            if (actor != kNone)
            {
                other = true;
                uint32_t held = memory.Load32(Element(memory, tls, kTlsActors, actor, 2700) + 1196);
                if (held != kNone)
                {
                    uint32_t heldReference = Element(memory, tls, kTlsPropRefs, held, 60);
                    if (memory.Load32(props + (memory.Load32(heldReference + 12) & 0xFFFF) * 196 + 36) == owner)
                        other = false;
                }
            }
        }
        if (other)
            return finish(2);
        double distance = Real(memory, reference + 52);
        if (distance < Real(memory, kRealTwo))
            return finish(12);
        uint32_t state = distance < Real(memory, kRealTwelve) ? 8 : 7;
        if (record == 0)
            return state;
        int32_t recordKind = int8_t(memory.Load8(record + 52));
        if (recordKind > 2)
            return finish(state);
        if (memory.Load8(TargetRecord(memory, tls, reference) + 104) == 0)
            return finish(9);
        return finish(recordKind > 1 ? 10 : 11);
    }
    if (kind < 3)
        return finish(0);
    if (record == 0)
        return 3u;
    int32_t flags = int16_t(memory.Load16(record));
    if ((flags & 0x10) != 0)
        return finish(3);
    if ((flags & 0x40) != 0)
        return finish(4);
    uint32_t time = memory.Load32(tls + kTlsGameTime);
    int32_t elapsed = int32_t(memory.Load32(time + 12) - memory.Load32(record + 16));
    double seconds = TicksToSeconds(memory, tls, frame, int64_t(elapsed));
    if (seconds < Real(memory, kRealOne) && int16_t(memory.Load16(record + 2)) >= 6)
        return finish(6);
    return finish(5);
})

// actor_target_offset_get(r3 actor handle, r4 out) -> bool: LR, r30 / r31
// at -24 / -16 and the 112-byte frame recorded. The actor's (TLS 92) +1196
// prop reference's target state (820AFAF0, inlined: 0 for NONE) s16 +2 (0
// without one) at most 7 -> 0. actor_find_slot_with_key(handle, 25)
// (820AE5E0, inlined) -1 -> 0; s16 +2342 at most 0 -> 0. Else out = the
// words at +2392 .. +2400 (+4, +0, +8 order) and r3 = its squared length
// (fmuls y, fmadds x, fmadds z) above 0.0 (`bgt`: NaN 0) (name
// unconfirmed).
H3_REPLACE_STORES(8211BA70, actor_target_offset_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
    int32_t level = 0;
    uint32_t held = memory.Load32(actor + 1196);
    if (held != kNone)
    {
        uint32_t state = TargetState(memory, tls, Element(memory, tls, kTlsPropRefs, held, 60));
        if (state != 0)
            level = int16_t(memory.Load16(state + 2));
    }
    if (level <= 7)
        return 0u;
    if (ActorFindSlot(memory, tls, handle, 25) == -1)
        return 0u;
    if (int16_t(memory.Load16(actor + 2342)) <= 0)
        return 0u;
    uint32_t y = memory.Load32(actor + 2396), x = memory.Load32(actor + 2392), z = memory.Load32(actor + 2400);
    memory.Store32(out + 4, y);
    memory.Store32(out + 0, x);
    memory.Store32(out + 8, z);
    double fy = Real(memory, out + 4), fx = Real(memory, out + 0), fz = Real(memory, out + 8);
    double squared = Single(fy * fy);
    squared = Single(fx * fx + squared);
    squared = Single(fz * fz + squared);
    return squared > Real(memory, kRealZero) ? 1u : 0u;
})

// actor_activity_counters_update(r3 actor handle) -> r3 the activity
// test (820AE198, inlined): LR, r31 at -16 and the 112-byte frame
// recorded. u16 +64 and +62 each + 1 (stored +64 first). Active: AI
// globals (TLS 112) byte +10 clear and s16 +62 above s16 +6 and +62 x
// seconds per tick above 0.5 (`ble` skips: NaN not) -> +62 = 0, globals
// +10 = 1, flag 1; else s16 +62 above globals s16 +8 -> +8 = +62. Byte +60
// = the flag. Then globals byte +16 clear and s16 +64 above s16 +12 and
// its seconds above 0.5 -> +64 = 0, globals +16 = 1, byte +61 = 1; else
// s16 +64 above s16 +14 -> +14 = +64, and byte +61 = 0 (name
// unconfirmed).
H3_REPLACE_STORES(82504330, actor_activity_counters_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
    uint16_t first = uint16_t(memory.Load16(actor + 62) + 1);
    uint16_t second = uint16_t(memory.Load16(actor + 64) + 1);
    memory.Store16(actor + 64, second);
    memory.Store16(actor + 62, first);
    uint32_t active = ActorActive(memory, tls, handle);
    double half = Real(memory, kRealHalf);
    uint8_t flag = 0;
    if ((active & 0xFF) != 0)
    {
        uint32_t globals = memory.Load32(tls + kTlsAiGlobals);
        bool raised = false;
        if (memory.Load8(globals + 10) == 0 && int16_t(first) > int16_t(memory.Load16(globals + 6)) &&
            TicksToSeconds(memory, tls, frame, int16_t(first)) > half)
        {
            memory.Store16(actor + 62, 0);
            memory.Store8(globals + 10, 1);
            flag = 1;
            raised = true;
        }
        if (!raised && int16_t(memory.Load16(actor + 62)) > int16_t(memory.Load16(globals + 8)))
            memory.Store16(globals + 8, memory.Load16(actor + 62));
    }
    memory.Store8(actor + 60, flag);
    uint32_t globals = memory.Load32(tls + kTlsAiGlobals);
    if (memory.Load8(globals + 16) == 0)
    {
        int32_t count = int16_t(memory.Load16(actor + 64));
        if (count > int16_t(memory.Load16(globals + 12)) && TicksToSeconds(memory, tls, frame, count) > half)
        {
            memory.Store16(actor + 64, 0);
            memory.Store8(globals + 16, 1);
            memory.Store8(actor + 61, 1);
            return active;
        }
    }
    uint16_t now = memory.Load16(actor + 64);
    if (int16_t(now) > int16_t(memory.Load16(globals + 14)))
        memory.Store16(globals + 14, now);
    memory.Store8(actor + 61, 0);
    return active;
})
