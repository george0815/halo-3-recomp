// Writers of small results: locations, rectangles, quads, draw lists,
// texture sizes, rotations (docs/ROADMAP.md 6.4; addresses 8208-8254).
// Decompiled with H3_REPLACE_STORES (replace.h): stores go through a
// StoreOverlay, with the original's stack frame (call_frame.h). Callees are
// called (guest_call.h), their outputs in a GuestFrame. Names are guesses
// ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82081358);  // sin
PPC_EXTERN_FUNC(sub_82081428);  // cos
PPC_EXTERN_FUNC(sub_82086FF0);
PPC_EXTERN_FUNC(sub_8208AA70);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820A7970);  // the next player of an iterator
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820ADF48);
PPC_EXTERN_FUNC(sub_820BB2A8);  // angle between vectors
PPC_EXTERN_FUNC(sub_820C04A8);
PPC_EXTERN_FUNC(sub_820FCF30);  // an object's markers by name
PPC_EXTERN_FUNC(sub_82153830);
PPC_EXTERN_FUNC(sub_82183848);
PPC_EXTERN_FUNC(sub_821AAF98);  // string length
PPC_EXTERN_FUNC(sub_82201440);
PPC_EXTERN_FUNC(sub_823513E8);
PPC_EXTERN_FUNC(sub_8258F570);  // wide string: find a character

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500
    constexpr uint32_t kHalf = 0x82022DC0;  // lis -32254 + 11712
    constexpr uint32_t kCamera = 0x828C46DC;

    uint64_t Bits(double value)
    {
        uint64_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    void CopyVector(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
}

// packed_counts_get(r3 record, r4, r5, r6 out) -> r3: 0 and the two 7-bit
// counts of +10920 (bits 12 and 4).
H3_REPLACE_STORES(82192F30, packed_counts_get, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32;
    memory.Store32(ctx.r4.u32, 0);
    memory.Store32(ctx.r5.u32, memory.Load32(record + 10920) >> 12 & 0x7F);
    memory.Store32(ctx.r6.u32, memory.Load32(record + 10920) >> 4 & 0x7F);
    return record;
})

// frame_flash_is_on() -> the byte at 0x82809DF0 on odd values of
// sub_8208AA70 (kept at 0x8319A484), else 0. r31, a 96-byte frame.
H3_REPLACE_STORES(823A74A0, frame_flash_is_on, {
    StoreOverlay memory(stores);
    constexpr uint32_t kLast = 0x8319A484;  // lis -31974 - 23420
    uint32_t on = Load8(0x82809DF0);        // lis -32127 - 25104
    PushFrame(memory, ctx, 31, 96);
    uint32_t value = Call(ctx, base, sub_8208AA70);
    if (Load32(kLast) != value)
        memory.Store32(kLast, value);
    return (value & 1) != 0 ? on : 0u;
})

// markup_tag_parse(r3 parser, r4 wide text, r5 out length, r6 out s16, r8
// out found) -> bool: up to the '>'; the parser's s16 +8. r26-r31, a
// 144-byte frame.
H3_REPLACE_STORES(82487450, markup_tag_parse, {
    StoreOverlay memory(stores);
    uint32_t parser = ctx.r3.u32, text = ctx.r4.u32, length = ctx.r5.u32, kind = ctx.r6.u32, found = ctx.r8.u32;
    PushFrame(memory, ctx, 26, 144);
    uint32_t end = Call(ctx, base, sub_8258F570, text, 62u);
    if (end == 0)
        return 0;
    memory.Store32(length, uint32_t((int32_t(end - text) >> 1) + 1));
    memory.Store16(kind, memory.Load16(parser + 8));
    memory.Store32(found, 1);
    return 1;
})

// string_copy_part(r3 text, r4 from, r5 length, r6 out 256) -> bool: the
// part is inside the text; ended with a 0. r27-r31, a 128-byte frame.
H3_REPLACE_STORES(8208FD80, string_copy_part, {
    StoreOverlay memory(stores);
    uint32_t text = ctx.r3.u32, out = ctx.r6.u32;
    int32_t from = ctx.r4.s32, length = ctx.r5.s32;
    PushFrame(memory, ctx, 27, 128);
    if (from < 0 || length <= 0 || from + length > int32_t(Call(ctx, base, sub_821AAF98, text)))
        return 0;
    uint32_t size = length + 1 <= 256 ? uint32_t(length + 1) : 256u;
    bool ended = false;
    for (uint32_t i = 0; i < size; i++)
    {
        uint8_t letter = ended ? uint8_t(0) : memory.Load8(text + uint32_t(from) + i);
        ended = letter == 0;
        memory.Store8(out + i, letter);
    }
    memory.Store8(out + size - 1, 0);
    return 1;
})

// texture_cache_find(r3, r4 key, r5 cache, r6 out texture, r7 out next) ->
// bool: either is there. The caches (9220 bytes) are at 0x8288E370, their
// entries 32 bytes. r28-r31, a 128-byte frame.
H3_REPLACE_STORES(821837B0, texture_cache_find, {
    StoreOverlay memory(stores);
    uint32_t cache = 0x8288E370 + ctx.r5.u32 * 9220, texture = ctx.r6.u32, next = ctx.r7.u32;  // lis -32119 - 7312
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32, which = ctx.r5.u32, result = 0;
    PushFrame(memory, ctx, 28, 128);
    uint32_t index = Call(ctx, base, sub_82183848, cache, first, second, which);
    memory.Store32(texture, 0);
    memory.Store32(next, kNone);
    if (index == kNone)
        return 0;
    uint32_t entry = cache + index * 32;
    if (Load8(entry + 5) != 0)
    {
        memory.Store32(texture, Load32(entry + 8));
        result = 1;
    }
    if (Load32(entry + 16) == kNone)
        return result;
    memory.Store32(next, Load32(entry + 16));
    return 1;
})

// shader_constants_reset_fog() -> r3: the device's (0x828C4694) four
// constants at +5664 to {0, 0, 0, large}, unless the last kind set
// (0x82745CB4) is -3 already, and their dirty bit.
H3_REPLACE_STORES(82180618, shader_constants_reset_fog, {
    StoreOverlay memory(stores);
    constexpr uint32_t kKind = 0x82745CB4;    // lis -32140 + 23732
    constexpr uint32_t kDirty = 0x8319AFD8;   // lis -31974 - 20520: {u64 bit, u32 word}, +16 set up
    uint32_t device = Load32(0x828C4694);     // lis -32116 + 18068
    if (device == 0 || Load32(kKind) == uint32_t(-3))
        return ctx.r3.u32;
    if ((Load32(kDirty + 16) & 1) == 0)
    {
        memory.Store32(kDirty + 16, Load32(kDirty + 16) | 1);
        Store64(memory, kDirty, 32);
        memory.Store32(kDirty + 8, 0);
    }
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(device + 5664 + i, Load32(kZero));
    memory.Store32(kKind, uint32_t(-3));
    memory.Store32(device + 5676, Load32(0x82032938));  // lis -32253 + 10552
    uint32_t word = device + memory.Load32(kDirty + 8) * 8;
    memory.Store32(word, memory.Load32(word) | memory.Load32(kDirty));
    memory.Store32(word + 4, memory.Load32(word + 4) | memory.Load32(kDirty + 4));
    return ctx.r3.u32;
})

// quaternion_transform_vector(r3 quaternion, r4 vector, r5 out) -> r3. f31
// (sp - 8) recorded.
H3_REPLACE_STORES(8219D018, quaternion_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t q = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    Store64(memory, ctx.r1.u32 - 8, Bits(ctx.f31.f64));
    double qx = Real(q), qy = Real(q + 4), qz = Real(q + 8), qw = Real(q + 12), two = Real(0x820242D8);
    double vx = Real(v), vy = Real(v + 4), vz = Real(v + 8);
    double dot = Single(vz * qz + Single(vx * qx + Single(vy * qy)));
    double keep = Single(Single(qw * qw) * two - Real(0x820221FC)), along = Single(dot * two), turn = Single(qw * two);
    double cx = Single(qy * vz - Single(vy * qz)), cy = Single(vx * qz - Single(qx * vz));
    double cz = Single(qx * vy - Single(vx * qy));
    memory.StoreFloat(out, float(Single(vx * keep + Single(cx * turn + Single(qx * along)))));
    memory.StoreFloat(out + 4, float(Single(cy * turn + Single(qy * along + Single(vy * keep)))));
    memory.StoreFloat(out + 8, float(Single(cz * turn + Single(qz * along + Single(vz * keep)))));
    return q;
})

// async_task_begin_step(r3 task) -> 2 and the request of the task's data
// (+12) set to step 4, or 1 while it must not (0x8295E608 +270; flag 1 of
// the parent's +20272 with state 3). LR, a 96-byte frame.
H3_REPLACE_STORES(823E1B80, async_task_begin_step, {
    StoreOverlay memory(stores);
    uint32_t data = Load32(ctx.r3.u32 + 12);
    PushFrame(memory, ctx, 32, 96);
    if (Load8(0x8295E608 + 270) != 0)  // lis -32106 - 6648
        return 1;
    uint32_t parent = Load32(data + 80);
    if ((Load32(parent + 20272) & 1) != 0 && Load32(parent + 20280) == 3)
        return 1;
    memory.Store32(data + 104, 0);
    memory.Store8(data + 96, 1);
    memory.Store32(data + 100, 4);
    for (uint32_t i = 108; i < 124; i += 4)
        memory.Store32(data + i, 0);
    return 2;
})

// unit_get_head_position(r3 object, r4 out) -> 1: its marker 972's, or
// sub_820ADF48's, sub_820C04A8's or its origin. r30 / r31, a 224-byte frame.
H3_REPLACE_STORES(820BF368, unit_get_head_position, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    PushFrame(memory, ctx, 30, 224);
    GuestFrame buffer(ctx, base, 144);
    uint32_t marker = buffer.Address(0), point = buffer.Address(96);
    if ((Call(ctx, base, sub_820FCF30, object, 972u, marker, 1u, 0u) & 0xFFFF) != 1)
        if ((Call(ctx, base, sub_820ADF48, object, point) & 0xFF) == 0
            && (Call(ctx, base, sub_820C04A8, object, 1u, point) & 0xFF) == 0)
            Call(ctx, base, sub_8209A080, object, point);
    CopyVector(memory, out, point);
    return 1;
})

// rectangle2d_scale(r3 rectangle {s16 y, x, y, x}, r4 scale {x, y}) -> r3.
// The converted values (sp - 32 to - 8) recorded.
H3_REPLACE_STORES(8218E800, rectangle2d_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t rectangle = ctx.r3.u32, scale = ctx.r4.u32, slot = ctx.r1.u32 - 8;
    double x = Real(scale), y = Real(scale + 4);
    int32_t values[4];
    for (uint32_t i : {2u, 6u, 0u, 4u})
    {
        int32_t value = objects::TruncateToInt32(Single(double(Short(rectangle + i)) * ((i & 2) != 0 ? x : y)));
        values[i / 2] = value;
        Store64(memory, slot, uint64_t(int64_t(value)));
        slot -= 8;
    }
    for (uint32_t i = 0; i < 4; i++)
        memory.Store16(rectangle + i * 2, uint16_t(values[i]));
    return rectangle;
})

// scissor_set_rectangle(r3 state, r4 rectangle or 0) -> r3: its {left,
// right, top, bottom} as floats at +104, unless it is inside out; zeros
// without one. The last converted value (sp - 16) recorded.
H3_REPLACE_STORES(821898A0, scissor_set_rectangle, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, rectangle = ctx.r4.u32;
    if (rectangle == 0)
    {
        for (uint32_t i = 104; i < 120; i += 4)
            memory.Store32(state + i, 0);
        return state;
    }
    int32_t top = Short(rectangle), left = Short(rectangle + 2), bottom = Short(rectangle + 4), right = Short(rectangle + 6);
    if (right < left || bottom < top)
        return state;
    uint32_t to = state + 104;
    for (int32_t value : {left, right, top, bottom})
    {
        memory.StoreFloat(to, float(value));
        to += 4;
    }
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(bottom)));
    return state;
})

// player_list_build_same(r3 list, r4 key) -> r3 the iterator left: {player,
// 2} (8 bytes, +272, count +268) for each player of sub_82201440's same
// value. r30 / r31, a 144-byte frame.
H3_REPLACE_STORES(82489200, player_list_build_same, {
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32 + 268, key = ctx.r4.u32, more = 0;
    PushFrame(memory, ctx, 30, 144);
    uint32_t wanted = Call(ctx, base, sub_82201440, key), count = 0;
    GuestFrame buffer(ctx, base, 48);
    uint32_t iterator = buffer.Address(16);
    h3::GuestRef<uint32_t>(iterator + 4) = objects::TlsSlot(ctx, 96);
    h3::GuestRef<uint32_t>(iterator + 8) = kNone;
    h3::GuestRef<uint32_t>(iterator + 12) = kNone;
    memory.Store32(list, 0);
    while (((more = Call(ctx, base, sub_820A7970, iterator)) & 0xFF) != 0)
    {
        uint32_t player = Load32(iterator + 8);
        if (Call(ctx, base, sub_82201440, player) != wanted)
            continue;
        memory.Store32(list + 4 + count * 8, player);
        memory.Store32(list + 8 + count * 8, 2);
        memory.Store32(list, ++count);
    }
    return more;
})

// sound_class_gains_update(f1 seconds) -> r3: 54 classes (TLS 552, 68
// bytes) of five gains {wanted, +20 now, +40 seconds left}. r28-r31, f30,
// f31, a 144-byte frame.
H3_REPLACE_STORES(82139698, sound_class_gains_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    double seconds = ctx.f1.f64;
    PushFrame(memory, ctx, 28, 144);
    Store64(memory, ctx.r1.u32 - 56, Bits(ctx.f30.f64));
    Store64(memory, ctx.r1.u32 - 48, Bits(ctx.f31.f64));
    if (!(seconds > Real(kZero)))
        return ctx.r3.u32;
    for (uint32_t i = 0; i < 54 * 68; i += 68)
        for (uint32_t gain = objects::TlsSlot(ctx, 552) + i, end = gain + 20; gain != end; gain += 4)
        {
            double left = Real(gain + 40);
            if (left > seconds)
            {
                double part = Single(seconds / left), now = Real(gain + 20);
                memory.StoreFloat(gain + 40, float(Single(left - seconds)));
                memory.StoreFloat(gain + 20, float(Single(Single(Real(gain) - now) * part + now)));
            }
            else
            {
                memory.Store32(gain + 40, Load32(kZero));
                memory.Store32(gain + 20, Load32(gain));
            }
        }
    return 54;
})

// actor_set_weapon_raised(r3 actor, r4 raised, r5 at once) -> r3: u8 +837,
// unless it is held (u8 +834) or the weapon of its unit's right hand may
// not (sub_823513E8). r30 / r31, a 112-byte frame.
H3_REPLACE_STORES(8254F7D0, actor_set_weapon_raised, {
    StoreOverlay memory(stores);
    uint32_t actor = ctx.r3.u32, raised = ctx.r4.u32 & 0xFF;
    bool atOnce = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t data = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700;
    PushFrame(memory, ctx, 30, 112);
    uint32_t unit = memory.Load32(data + 20), result = 1;
    if (memory.Load8(data + 837) == raised || (!atOnce && memory.Load8(data + 834) != 0) || unit == kNone)
        return actor;
    if (raised != 0)
    {
        uint32_t unitData = Data(ctx, unit);
        int32_t slot = Byte(unitData + 602);
        uint32_t weapon = slot != -1 ? Load32(unitData + uint32_t(slot + 152) * 4) : kNone;
        if (weapon != kNone)
            result = Call(ctx, base, sub_823513E8, weapon, unit);
    }
    if ((result & 0xFF) != 0)
        memory.Store8(data + 837, uint8_t(raised));
    return result;
})

// controller_bindings_refresh(r3 state) -> r3: 16 entries (36 bytes,
// 0x82809F3C; flags u8 -4: 1 in use, 2 keeps its own) from the state's (312
// bytes, +4792 and +4832).
H3_REPLACE_STORES(823C2080, controller_bindings_refresh, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i++)
    {
        uint32_t entry = 0x82809E78 + 196 + i * 36, from = state + 4832 + i * 312;  // lis -32127 - 24968
        uint32_t flags = Load8(entry - 4);
        if ((flags & 1) == 0)
            continue;
        memory.Store32(entry - 24, Load32(from - 40));
        if ((flags & 2) == 0)
            memory.Store32(entry, Load32(from));
    }
    return state;
})

// quad_list_add(r3 list, r4 texture {x0, x1, y0, y1}, r5 bounds {x0, x1, y0,
// y1}, f1 scale) -> r3: four vertices {x, y, u, v} (+88, count +84, 96 at
// most), the bounds scaled about their center.
H3_REPLACE_STORES(8218B750, quad_list_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, texture = ctx.r4.u32, bounds = ctx.r5.u32, count = Load32(list + 84);
    if (int32_t(count) >= 96)
        return list;
    double scale = ctx.f1.f64, half = Real(kHalf), texel = Real(0x82000AD8);  // lis -32256 + 2776
    float position[2][2];
    float coordinate[2][2];
    for (uint32_t axis = 0; axis < 2; axis++)
    {
        double low = Real(bounds + axis * 8), extent = Single(Single(Real(bounds + axis * 8 + 4) - low) * half);
        double center = Single(low + extent), reach = Single(extent * scale);
        position[axis][0] = float(Single(center - reach));
        position[axis][1] = float(Single(center + reach));
        for (uint32_t side = 0; side < 2; side++)
            coordinate[axis][side] = float(Single(Real(texture + axis * 8 + side * 4) * texel));
    }
    memory.Store32(list + 84, count + 1);
    uint32_t vertex = list + 88 + count * 64;
    for (uint32_t i = 0; i < 4; i++, vertex += 16)
    {
        uint32_t right = i == 1 || i == 2 ? 1 : 0, bottom = i >> 1;
        memory.StoreFloat(vertex, position[0][right]);
        memory.StoreFloat(vertex + 4, position[1][bottom]);
        memory.StoreFloat(vertex + 8, coordinate[0][right]);
        memory.StoreFloat(vertex + 12, coordinate[1][bottom]);
    }
    return list;
})

// vertices_scale(r3 vertices of 20 bytes, r4 count, r5 scale {x, y}) -> r3.
H3_REPLACE_STORES(82190190, vertices_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < ctx.r4.s32; i++)
        for (uint32_t axis = 0; axis < 8; axis += 4)
        {
            uint32_t value = ctx.r3.u32 + uint32_t(i) * 20 + axis;
            memory.StoreFloat(value, float(Single(Real(value) * Real(ctx.r5.u32 + axis))));
        }
    return ctx.r3.u32;
})

// draw_list_partition(r3 u16 list, r4, r5 u16 range, r6 out u16 middle) ->
// r3: the entries whose record (164 bytes, 0x82865340) has its first byte
// set go first. Both lists (u16, up to 1024 each) are in the 4144-byte
// frame, recorded with r29-r31.
H3_REPLACE_STORES(82180018, draw_list_partition, {
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, first = ctx.r4.u32 & 0xFFFF, end = ctx.r5.u32 & 0xFFFF, middle = ctx.r6.u32;
    if (end > first + 1024)
        return std::nullopt;
    uint32_t front = PushFrame(memory, ctx, 29, 4144) + 16, back = front + 2048, fronts = 0, backs = 0;
    for (uint32_t i = first; i < end; i++)
    {
        uint16_t entry = Load16(list + i * 2);
        if (Load8(0x82865340 + uint32_t(entry) * 164) != 0)  // lis -32122 + 21312
            memory.Store16(front + fronts++ * 2, entry);
        else
            memory.Store16(back + backs++ * 2, entry);
    }
    for (uint32_t i = 0; i < fronts; i++)
        memory.Store16(list + (first + i) * 2, memory.Load16(front + i * 2));
    uint32_t start = (first + fronts) & 0xFFFF;
    memory.Store16(middle, uint16_t(start));
    for (uint32_t i = 0; i < backs; i++)
        memory.Store16(list + (start + i) * 2, memory.Load16(back + i * 2));
    return list;
})

// texture_align_dimensions(r3, r4, r5 in and out width, height, depth, r6
// bits per pixel, r7 format, r8 dimension, r9 tiled) -> bytes: aligned to
// the format's blocks (sub_82086FF0) and the GPU's tiles, each slice to 4
// KB, but a volume's (dimension 2) only as a whole. r23-r31, a 176-byte
// frame.
H3_REPLACE_STORES(82087708, texture_align_dimensions, {
    StoreOverlay memory(stores);
    uint32_t width = ctx.r3.u32, height = ctx.r4.u32, depth = ctx.r5.u32, bits = ctx.r6.u32, format = ctx.r7.u32;
    uint32_t dimension = ctx.r8.u32, tiled = ctx.r9.u32;
    PushFrame(memory, ctx, 23, 176);
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_82086FF0, format, buffer.Address(4), buffer.Address(0));
    uint32_t blockWidth = Load32(buffer.Address(4)), blockHeight = Load32(buffer.Address(0)), across = 32;
    if (uint32_t bytes = blockWidth * blockHeight * bits >> 3; tiled == 0 && bytes != 0 && 256 / bytes >= 32)
        across = 256 / bytes;
    auto align = [&](uint32_t address, uint32_t to) {
        uint32_t value = (memory.Load32(address) + to - 1) & ~(to - 1);
        memory.Store32(address, value);
        return value;
    };
    uint32_t w = align(width, blockWidth * across), h = align(height, blockHeight * (dimension != 0 ? 32 : 1));
    uint32_t d = align(depth, dimension == 2 ? 4 : 1), slice = (w * bits >> 3) * h;
    return dimension == 2 ? (slice * d + 4095) & ~4095u : ((slice + 4095) & ~4095u) * d;
})

// light_get_position(r3 light, r4 out, r5 definition, r6 view) -> the out,
// with its place (+132) in the first-person space (flag 1 of its element's
// +4, u16 +24 of the view) or the camera's (flag 0x80 of u16 +8), or the
// place itself. LR, a 144-byte frame.
H3_REPLACE_STORES(82180D90, light_get_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t light = ctx.r3.u32, out = ctx.r4.u32, definition = ctx.r5.u32, view = ctx.r6.u32, place = light + 132;
    PushFrame(memory, ctx, 32, 144);
    uint32_t element = Load32(objects::TlsSlot(ctx, 396) + 68) + (Load32(light + 20) & 0xFFFF) * 96;
    if ((Load32(element + 4) & 1) != 0 && Load16(view + 24) != 0)
    {
        GuestFrame buffer(ctx, base, 80);
        uint32_t matrix = buffer.Address(0), point = buffer.Address(64);
        Call(ctx, base, sub_82153830, matrix);
        Call(ctx, base, sub_820ADE58, matrix, place, point);
        CopyVector(memory, out, point);
        return out;
    }
    if ((Load16(definition + 8) & 0x80) == 0)
        return place;
    uint32_t camera = Load32(kCamera);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.StoreFloat(out + i, float(Single(Real(place + i) + Real(camera + 4 + i))));
    return out;
})

// vector3d_turn_toward(r3 vector, r4 other, r6 out, f1 part) -> r3: turned
// by that part of the angle to the other, about their cross product. r29-
// r31, f31, a 144-byte frame.
H3_REPLACE_STORES(8218ECD8, vector3d_turn_toward, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r6.u32, frame = PushFrame(memory, ctx, 29, 144);
    double part = ctx.f1.f64;
    Store64(memory, ctx.r1.u32 - 40, Bits(ctx.f31.f64));
    Call(ctx, base, sub_820BB2A8, from, to);
    double angle = Single(ctx.f1.f64 * part);
    double x = Real(from), y = Real(from + 4), z = Real(from + 8), bx = Real(to), by = Real(to + 4), bz = Real(to + 8);
    GuestFrame buffer(ctx, base, 16);
    uint32_t axis = buffer.Address(0);
    h3::GuestRef<float>(axis) = float(Single(bz * y - Single(by * z)));
    h3::GuestRef<float>(axis + 4) = float(Single(bx * z - Single(x * bz)));
    h3::GuestRef<float>(axis + 8) = float(Single(x * by - Single(bx * y)));
    Call(ctx, base, sub_8209B308, axis);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    double sine = Single(ctx.f1.f64), ax = Real(axis), ay = Real(axis + 4), az = Real(axis + 8);
    double cx = Single(y * az - Single(z * ay)), cy = Single(z * ax - Single(x * az)), cz = Single(x * ay - Single(y * ax));
    double along = Single(y * ay + Single(x * ax + Single(z * az)));
    along = Single(along * Single(Real(0x820221FC) - cosine));
    auto turned = [&](double value, double axisValue, double cross) {
        return float(Single(-(cross * sine - Single(value * cosine + Single(along * axisValue)))));
    };
    memory.StoreFloat(out, turned(x, ax, cx));
    memory.StoreFloat(out + 4, turned(y, ay, cy));
    memory.StoreFloat(out + 8, turned(z, az, cz));
    return frame + 80;
})
