// Questions about animation states, hierarchies, engines and bit sets (docs/
// ROADMAP.md 6.3 readers; addresses 820D-8211). Decompiled with
// H3_REPLACE_INT / _FLOAT (replace.h); those with an output or an argument
// left on the stack as H3_REPLACE_STORES. Callees are called
// (guest_call.h), their outputs in a GuestFrame. Names are guesses ("name
// unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AFAF0);  // a target's flags
PPC_EXTERN_FUNC(sub_820CA4E0);  // team_difficulty_value_get
PPC_EXTERN_FUNC(sub_820D93F8);
PPC_EXTERN_FUNC(sub_820E20F8);  // animation_movement_open
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_820F82A8);
PPC_EXTERN_FUNC(sub_820F95E0);  // logarithm to base 10
PPC_EXTERN_FUNC(sub_820F9790);
PPC_EXTERN_FUNC(sub_8211F818);
PPC_EXTERN_FUNC(sub_822626A0);
PPC_EXTERN_FUNC(sub_8232FF10);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::Store64;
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

    constexpr uint32_t kNames = 0x8273D504;  // lis -32140 - 11004: five animation modes
    constexpr uint32_t kUnitKinds = 4099;

    bool Playing(uint32_t state)
    {
        return Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < 0x8000;
    }
    // Held at its end: flag 1 (u16 +12) without flags 1 and 4 of byte +50
    // (820DF848).
    bool Holds(uint32_t state) { return Playing(state) && (Load16(state + 12) & 1) != 0 && (Load8(state + 50) & 5) == 0; }
    // The outermost object it hangs on; nullopt for NONE or a circle.
    std::optional<uint32_t> Root(const PPCContext& ctx, uint32_t object)
    {
        if (object == kNone)
            return std::nullopt;
        for (uint32_t steps = 0; steps < 256; steps++)
        {
            uint32_t parent = Load32(Data(ctx, object) + 16);
            if (parent == kNone)
                return object;
            object = parent;
        }
        return std::nullopt;
    }
    // Whether the game engine runs (state +81228 of TLS 100 from 1 to 10
    // with a definition).
    bool EngineRuns(const PPCContext& ctx)
    {
        int32_t state = int32_t(Load32(objects::TlsSlot(ctx, 100) + 81228));
        return state >= 1 && state <= 10 && Load32(0x827C5F00 + uint32_t(state) * 4) != 0;
    }
    // Of TLS 216's four words from +184 the first from one on that isn't
    // NONE.
    uint32_t UserFrom(const PPCContext& ctx, int32_t first)
    {
        for (int32_t i = first; i < 4; i++)
            if (Load32(objects::TlsSlot(ctx, 216) + uint32_t(i + 46) * 4) != kNone)
                return uint32_t(i);
        return kNone;
    }
    // Whether the memory pool's two counts are above a share (821036D0).
    bool PoolIsFull(uint32_t pool)
    {
        int32_t used = int32_t(Load32(pool + 0x384D84) + Load32(pool + 0x384D80));
        return Single(Single(double(used)) * Real(0x82000A28)) > Real(0x8202B1F8);
    }
    uint32_t LowMask(uint32_t bits) { return (bits & 31) != 0 ? 0xFFFFFFFFu >> (32 - (bits & 31)) : 0xFFFFFFFFu; }
}

// emitter_find_type(r3 system, r4 type) -> the first of its emitters (s16
// +68 at +64) of it (+0), or 0.
H3_REPLACE_INT(820DC038, emitter_find_type, {
    uint32_t system = ctx.r3.u32;
    for (int32_t i = 0; i < Short(system + 68); i++)
        if (uint32_t emitter = Load32(Load32(system + 64) + uint32_t(i) * 4); Load32(emitter) == ctx.r4.u32)
            return emitter;
    return 0;
})

// animation_state_holds(r3 state) / animation_state_moves_on(r3) /
// animation_layers_move_on(r3 layers) -> bool: Holds; playing and not that;
// that of the second layer (+52), else the first, or flag 1 of u16 +128.
H3_REPLACE_INT(820DF848, animation_state_holds, { return Holds(ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_INT(820DCFC8, animation_state_moves_on, { return Playing(ctx.r3.u32) && !Holds(ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_INT(820EDF58, animation_layers_move_on, {
    uint32_t layers = ctx.r3.u32;
    if ((Load16(layers + 128) & 1) != 0)
        return 1;
    uint32_t state = Playing(layers + 52) ? layers + 52 : layers;
    return Playing(state) && !Holds(state) ? 1u : 0u;
})

// animation_state_needs_start(r3 state) -> 1 when nothing plays, else flag
// 4 of byte +50.
H3_REPLACE_INT(8211A238, animation_state_needs_start,
    { return Playing(ctx.r3.u32) ? Load8(ctx.r3.u32 + 50) >> 2 & 1u : 1u; })

// animation_frame_in_other(r3 animation, r4 other, f1 frame) -> f1: the
// frame at the same part of the other's length; animation_part_frame(r3,
// f1 part) -> the frame at that part. Their numbers below sp recorded.
H3_REPLACE_STORES_FLOAT(820E01E0, animation_frame_in_other, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t frames = Short(ctx.r3.u32 + 16), others = Short(ctx.r4.u32 + 16);
    stores.Store64(ctx.r1.u32 - 8, uint64_t(int64_t(others)));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(others) - 1));
    double value = Single(Single(double(others) / double(frames)) * ctx.f1.f64), last = double(others - 1);
    value = value > 0.0 ? value : 0.0;
    return float(value < last ? value : last);
})
H3_REPLACE_STORES_FLOAT(820EDA90, animation_part_frame, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t frames = Short(ctx.r3.u32 + 16);
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(frames) - 1));
    double last = double(frames - 1), value = Single(last * ctx.f1.f64);
    value = value > 0.0 ? value : 0.0;
    return float(value < last ? value : last);
})

// animation_state_seconds_get(r3 state) -> f1: its frame (+24) / 30, 0.0
// when nothing plays.
H3_REPLACE_FLOAT(82102AC0, animation_state_seconds_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Playing(ctx.r3.u32) ? float(Single(Real(ctx.r3.u32 + 24) * Real(0x8202AED4))) : 0.0f;  // lis -32253 - 20780
})

// animation_state_movement_open(r3 state, r4 out accessor) -> bool:
// animation_movement_open of what it plays.
H3_REPLACE_STORES(820E2080, animation_state_movement_open, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, graph = Playing(state) ? objects::RawTagAddress(Load32(state)) : 0;
    if (graph == 0)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E20F8, graph, Load32(state + 8), buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + i, Load32(buffer.Address(i)));
    return result;
})

// animation_movement_has_data(r3 accessor) -> bool: frames (s16 +10) and
// sizes in its header (+4) that add up above 0.
H3_REPLACE_INT(820E2220, animation_movement_has_data, {
    uint32_t accessor = ctx.r3.u32, header = Load32(accessor + 4);
    if (Load32(accessor) == 0 || header == 0 || Short(accessor + 10) <= 0)
        return 0;
    uint32_t bytes = uint32_t(Short(header + 6) + Short(header + 4) + Short(header + 2) + Byte(header + 1) + Byte(header));
    return int32_t(bytes + Load32(header + 12) + Load32(header + 8)) > 0 ? 1u : 0u;
})

// object_function_override_get(r3 object, r4 name, r5 out value) -> bool:
// sub_8232FF10, for objects with flag 0x800 (+172). LR and the 96-byte frame
// recorded.
H3_REPLACE_STORES(820E4318, object_function_override_get, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r5.u32;
    PushFrame(memory, ctx, 32, 96);
    if ((Load32(Data(ctx, object) + 172) & 0x800) == 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(16)) = Load32(out);
    uint32_t result = Call(ctx, base, sub_8232FF10, object, ctx.r4.u32, buffer.Address(16), buffer.Address(0));
    memory.Store32(out, Load32(buffer.Address(16)));
    return result;
})

// object_frame_event_iterator_is_valid(r3 iterator) -> bool: its group (s16
// +8) and entry (+10) exist in the body of its object (+4).
H3_REPLACE_INT(820E7990, object_frame_event_iterator_is_valid, {
    uint32_t iterator = ctx.r3.u32, body = Load32(Data(ctx, Load32(iterator + 4)) + 160);
    int32_t group = Short(iterator + 8), entry = Short(iterator + 10);
    if (body == kNone)
        return 0;
    uint32_t element = Load32(Load32(0x828C425C) + 68) + (body & 0xFFFF) * 144;
    if (group < 0 || group >= int32_t(Load32(element + 36)) || entry < 0)
        return 0;
    return entry < int32_t(Load32(Load32(element + 32) + uint32_t(group) * 72 + 4)) ? 1u : 0u;
})

// object_has_mode_animation(r3 object, r4 / r5 / r6 modes) -> bool:
// object_animation_find (name 12, flag 2) finds one.
H3_REPLACE_INT(820E8418, object_has_mode_animation, {
    uint32_t data = Data(ctx, ctx.r3.u32), animations = data + uint32_t(Short(data + 336));
    GuestFrame buffer(ctx, base, 80);
    uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(handle) = kNone;
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
    Call(ctx, base, sub_820E84A8, animations, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, 12u, 2u, buffer.Address(48),
        buffer.Address(32));
    return Short(handle + 2) >= 0 ? 1u : 0u;
})

// animation_table_find(r3 {count, entries}, r4 name, r5 bytes) -> the entry
// of a sorted table that begins with the name, or 0. r31 (sp - 8) recorded.
H3_REPLACE_STORES(820E8850, animation_table_find, {
    uint32_t table = ctx.r3.u32, entries = Load32(table + 4);
    int32_t low = 0, high = int32_t(Load32(table)) - 1, name = ctx.r4.s32;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    while (low <= high)
    {
        int32_t middle = (high + low) >> 1;
        bool last = high == low;
        uint32_t entry = entries + uint32_t(middle) * ctx.r5.u32;
        int32_t key = int32_t(Load32(entry));
        if (key == name)
            return entry;
        if (key > name)
            high = middle - 1;
        else
            low = middle + 1;
        if (last)
            break;
    }
    return 0;
})

// object_is_in_boarding_mode(r3 object) -> bool: a unit's mode (+144 of its
// animations, s16 +336) is one of five; another's is 84.
H3_REPLACE_INT(820ED230, object_is_in_boarding_mode, {
    uint32_t data = Data(ctx, ctx.r3.u32), mode = Load32(data + uint32_t(Short(data + 336)) + 144);
    if ((objects::ShiftBit(Load8(Header(ctx, ctx.r3.u32) + 3)) & kUnitKinds) == 0)
        return mode == 84 ? 1u : 0u;
    for (uint32_t i = 0; i < 5; i++)
        if (Load32(kNames + i * 4) == mode)
            return 1;
    return 0;
})

// animation_graph_sound_get(r3 graph, r4 {s16 inherited, s16 animation}) ->
// the address of its sound reference (28 bytes + 4; by s8 +12 of the 136-
// byte animation), or 0. r4's home (sp + 28) recorded.
H3_REPLACE_STORES(820EDDC0, animation_graph_sound_get, {
    uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32;
    int32_t inherited = int16_t(uint16_t(handle >> 16)), animation = int16_t(uint16_t(handle));
    stores.Store32(ctx.r1.u32 + 28, handle);
    if (animation < 0)
        return 0;
    if (inherited != -1)
    {
        if (inherited >= int32_t(Load32(graph + 128)))
            return std::nullopt;  // the original reads through null
        uint32_t tag = Load32(Load32(graph + 132) + uint32_t(inherited * 48) + 12);
        if (tag == kNone)
            return std::nullopt;
        graph = objects::RawTagAddress(tag);
    }
    int32_t sound = Byte(Load32(graph + 84) + uint32_t(animation) * 136 + 12);
    return sound == -1 ? 0u : Load32(graph + 60) + uint32_t(sound * 28) + 4;
})

// body_shape_is_solid(r3 body, r4 shape) -> bool: its material (byte +168)
// is neither 6 nor 7.
H3_REPLACE_INT(820EFBA8, body_shape_is_solid, {
    uint32_t kind = Load8(Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64) + 168);
    return kind != 6 && kind != 7 ? 1u : 0u;
})

// object_is_map_variant_placed(r3 object) -> bool, in game type 4: it has a
// placement (+208).
H3_REPLACE_INT(820F4228, object_is_map_variant_placed, {
    return Load8(objects::TlsSlot(ctx, 128) + 20) == 4 && Load32(Data(ctx, ctx.r3.u32) + 208) != kNone ? 1u : 0u;
})

// game_engine_is_running().
H3_REPLACE_INT(820F5268, game_engine_is_running, { return EngineRuns(ctx) ? 1u : 0u; })

// object_body_vitality_get(r3 object, r4 bool raw) -> f1: +240, for a unit
// x its team's (+376) difficulty value 1 unless raw.
H3_REPLACE_FLOAT(820F5A58, object_body_vitality_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32);
    float vitality = objects::LoadFloat(data + 240);
    if ((ctx.r4.u32 & 0xFF) != 0 || (objects::ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) == 0)
        return vitality;
    Call(ctx, base, sub_820CA4E0, 1u, Load32(data + 376));
    return float(Single(ctx.f1.f64 * double(vitality)));
})

// object_definition_sample_count(r3 object) -> 4 x byte +424 of its
// definition, as a byte; 0 for NONE.
H3_REPLACE_INT(820F6478, object_definition_sample_count, {
    if (ctx.r3.u32 == kNone)
        return 0;
    return (uint32_t(Load8(objects::RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 424)) << 2) & 0xFF;
})

// user_first_with_player() / user_next_with_player(r3 after or NONE) -> of
// the four users one with a player, or NONE.
H3_REPLACE_INT(820F68C0, user_first_with_player, { return UserFrom(ctx, 0); })
H3_REPLACE_INT(820FC278, user_next_with_player, { return UserFrom(ctx, ctx.r3.u32 == kNone ? 0 : ctx.r3.s32 + 1); })

// node_rotation_from_direction(r3 node, r4 direction) -> the r3 the last
// call leaves: the rotation (+12) from (1, 0, 0) to it. LR and the 112-byte
// frame recorded.
H3_REPLACE_STORES(820F8248, node_rotation_from_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    constexpr uint32_t kForward = 0x8203AACC;  // lis -32252 - 21812
    uint32_t out = ctx.r3.u32 + 12, direction = ctx.r4.u32;
    PushFrame(memory, ctx, 32, 112);
    GuestFrame buffer(ctx, base, 32);
    uint32_t vector = buffer.Address(0), rotation = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(vector + i) = Load32(direction + i);
    Call(ctx, base, sub_820D93F8, vector, kForward);
    uint32_t result = Call(ctx, base, sub_820F82A8, rotation, kForward, vector);
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + i, Load32(rotation + i));
    return result == rotation ? out : result;
})

// gain_to_decibels(f1 gain) -> sub_820F9790 of the bits of 20 x its
// logarithm, held between the least there is and 0.0.
H3_REPLACE_INT(820F9528, gain_to_decibels, {
    ppc::FlushModeOff flushModeOff(ctx);
    double gain = ctx.f1.f64, least = Real(0x8203AA58), decibels = least;  // lis -32252 - 21928
    if (gain > 0.0)
    {
        ctx.f1.f64 = gain < 1.0 ? gain : 1.0;
        Call(ctx, base, sub_820F95E0, ctx.r3.u32);
        decibels = Single(Single(ctx.f1.f64) * 20.0);
        decibels = !(decibels > least) ? least : decibels < 0.0 ? decibels : 0.0;
    }
    return Call(ctx, base, sub_820F9790, objects::SingleBits(decibels));
})

// object_root_has_flag_40(r3 object) -> header flag 0x40 (+2) of what it
// hangs on.
H3_REPLACE_INT(820FC768, object_root_has_flag_40, {
    std::optional<uint32_t> root = Root(ctx, ctx.r3.u32);
    if (!root)
        return std::nullopt;
    return Load8(Header(ctx, *root) + 2) >> 6 & 1u;
})

// object_cluster_payload_set(r3 partition, r4 object, r5 first reference,
// r7 20 bytes) -> the r3 that leaves: into the data (+12) of its reference
// in each cluster it is in. Saves r28-r31, a 128-byte frame.
H3_REPLACE_STORES(820FC958, object_cluster_payload_set, {
    StoreOverlay memory(stores);
    uint32_t partition = ctx.r3.u32, object = ctx.r4.u32, payload = ctx.r7.u32, result = partition, steps = 0;
    PushFrame(memory, ctx, 28, 128);
    uint32_t clusters = Load32(partition + 4), members = Load32(partition);
    for (uint32_t reference = ctx.r5.u32, next; reference != kNone; reference = next)
    {
        uint32_t element = Load32(clusters + 68) + Load32(clusters + 36) * (reference & 0xFFFF), cluster = Load32(element + 4);
        next = Load32(element + 8);
        uint32_t place = uint32_t(int32_t(int8_t(uint8_t(cluster >> 8))) * 256) + (cluster & 0xFF);
        for (uint32_t member = Load32(Load32(partition + 8) + place * 4); member != kNone;)
        {
            if (++steps > 0x4000)
                return std::nullopt;
            uint32_t entry = Load32(members + 68) + (member & 0xFFFF) * Load32(members + 36);
            if (Load32(entry + 4) == object)
            {
                for (uint32_t i = 0; i < 20; i += 4)
                    memory.Store32(entry + 12 + i, memory.Load32(payload + i));
                result = entry + 12;
                break;
            }
            member = Load32(entry + 8);
        }
        if (++steps > 0x4000)
            return std::nullopt;
    }
    return result;
})

// object_hangs_on(r3 other, r4 object) -> bool: the object or one up its
// parents is the other.
H3_REPLACE_INT(820FD350, object_hangs_on, {
    uint32_t other = ctx.r3.u32, object = ctx.r4.u32;
    for (uint32_t steps = 0; other != kNone && object != kNone; steps++)
    {
        if (object == other)
            return 1;
        if (steps > 256)
            return std::nullopt;
        object = Load32(Data(ctx, object) + 16);
    }
    return 0;
})

// memory_pool_is_full(r3 pool) / texture_pool_extra_get() -> bool; 16 MB
// while the texture pool isn't. The count (sp - 16) recorded.
H3_REPLACE_STORES(821036D0, memory_pool_is_full, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t pool = ctx.r3.u32;
    if (pool == 0)
        return 0;
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(Load32(pool + 0x384D84) + Load32(pool + 0x384D80)))));
    return PoolIsFull(pool) ? 1u : 0u;
})
H3_REPLACE_INT(821045B0, texture_pool_extra_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t pool = Load32(0x82A430E0 + 0x3AB99C);
    return pool != 0 && PoolIsFull(pool) ? 0u : 0x01000000u;
})

// content_item_size_get(r3 list) -> the low word (+12) of the first item
// (16 bytes, +76, count +80) of type 0x2004, or NONE.
H3_REPLACE_INT(82104E90, content_item_size_get, {
    uint32_t list = ctx.r3.u32;
    for (int32_t i = 0; i < int32_t(Load32(list + 80)); i++)
        if (Load32(Load32(list + 76) + uint32_t(i) * 16) == 0x2004)
            return Load32(Load32(list + 76) + uint32_t(i) * 16 + 12);
    return kNone;
})

// shapes_touch(r4, r5 shapes, r6 out byte) -> bool: one of type 2 (byte +24)
// against the other by sub_822626A0, either way round. Saves r29-r31, a
// 112-byte frame.
H3_REPLACE_STORES(82105678, shapes_touch, {
    StoreOverlay memory(stores);
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32, out = ctx.r6.u32;
    PushFrame(memory, ctx, 29, 112);
    if (Load8(a + 24) != 2 && Load8(b + 24) != 2)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint8_t>(buffer.Address(0)) = Load8(out);
    bool touch = (Call(ctx, base, sub_822626A0, a, b, buffer.Address(0)) & 0xFF) != 0
        || (Call(ctx, base, sub_822626A0, b, a, buffer.Address(0)) & 0xFF) != 0;
    memory.Store8(out, Load8(buffer.Address(0)));
    return touch ? 1 : 0;
})

// bit_set_highest(r3 bits, r4 count) / bit_set_lowest -> the index of the
// highest / lowest bit set below the count, or NONE.
H3_REPLACE_INT(821099A8, bit_set_highest, {
    int32_t words = (ctx.r4.s32 + 31) >> 5;
    if (words <= 0)
        return std::nullopt;  // the original reads the word before
    for (int32_t i = words - 1; i >= 0; i--)
        if (uint32_t word = Load32(ctx.r3.u32 + uint32_t(i) * 4) & (i == words - 1 ? LowMask(ctx.r4.u32) : kNone))
            return uint32_t(i * 32 + 31 - __builtin_clz(word));
    return kNone;
})
H3_REPLACE_INT(82119DE8, bit_set_lowest, {
    int32_t words = (ctx.r4.s32 + 31) >> 5;
    if (words <= 0)
        return std::nullopt;
    for (int32_t i = 0; i < words; i++)
        if (uint32_t word = Load32(ctx.r3.u32 + uint32_t(i) * 4) & (i == words - 1 ? LowMask(ctx.r4.u32) : kNone))
            return uint32_t(i * 32 + __builtin_ctz(word));
    return kNone;
})

// object_group_index_get(r3 object) -> where the group (+164) of what it
// hangs on (with flag 2 or 4, +172) is in TLS 264's list (+9728, count
// +9856), or NONE.
H3_REPLACE_INT(8210DF38, object_group_index_get, {
    std::optional<uint32_t> root = Root(ctx, ctx.r3.u32);
    if (!root)
        return std::nullopt;
    uint32_t data = Data(ctx, *root), groups = objects::TlsSlot(ctx, 264);
    if ((Load32(data + 172) & 6) == 0)
        return kNone;
    for (int32_t i = 0; i < int32_t(Load32(groups + 9856)); i++)
        if (Load32(groups + 9728 + uint32_t(i) * 4) == Load32(data + 164))
            return uint32_t(i);
    return kNone;
})

// object_memory_free_get() -> the bytes left in the objects' heap (TLS 8).
H3_REPLACE_INT(82112C68, object_memory_free_get, {
    uint32_t heap = objects::TlsSlot(ctx, 8), last = Load32(heap + 56), first = Load32(heap + 48), size = Load32(heap + 40);
    if (last == 0)
        return size;
    uint32_t block = heap + last;
    return size - (Load32(block) - (first != 0 ? heap + first : 0) + block);
})

// biped_has_contacts(r3 contacts) -> bool: one of five handles isn't NONE.
H3_REPLACE_INT(821154A8, biped_has_contacts, {
    for (uint32_t offset : { 56u, 64u, 72u, 76u, 80u })
        if (Load32(ctx.r3.u32 + offset) != kNone)
            return 1;
    return 0;
})

// looping_sound_state_get(r3 record) -> s16 +2 of its element (+16, TLS
// 492, 136 bytes), 0 without one.
H3_REPLACE_INT(821159A0, looping_sound_state_get, {
    uint32_t sound = Load32(ctx.r3.u32 + 16);
    if (sound == kNone)
        return 0;
    return uint32_t(Short(Load32(objects::TlsSlot(ctx, 492) + 68) + (sound & 0xFFFF) * 136 + 2));
})

// Two fields of a user's input (TLS 120, 108 bytes each): the larger of its
// triggers (+1028, +1032) as f1; u16 +1002, NONE for none.
H3_REPLACE_FLOAT(8211A288, user_trigger_get, {
    uint32_t input = objects::TlsSlot(ctx, 120) + ctx.r3.u32 * 108;
    return Real(input + 1028) > Real(input + 1032) ? objects::LoadFloat(input + 1028) : objects::LoadFloat(input + 1032);
})
H3_REPLACE_INT(8211A2B8, user_input_weapon_get, {
    return ctx.r3.u32 == kNone ? kNone : uint32_t(Load16(objects::TlsSlot(ctx, 120) + ctx.r3.u32 * 108 + 1002));
})

// actor_target_memory_get(r3 actor data) -> u16 +2 of its target's (+1196)
// flags, 0 without.
H3_REPLACE_INT(8211BB78, actor_target_memory_get, {
    uint32_t target = Load32(ctx.r3.u32 + 1196), flags = target != kNone ? Call(ctx, base, sub_820AFAF0, target) : 0;
    return flags != 0 ? uint32_t(Load16(flags + 2)) : 0u;
})

// actor_recently_used_point(r3 actor, r4 point) -> bool: among its last
// four (6 bytes each at +1466), not one of two that mean none.
H3_REPLACE_INT(8211D998, actor_recently_used_point, {
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700, point = ctx.r4.u32;
    if (point == Load32(0x8272D274) || point == Load32(0x8272D278))  // lis -32141 - 11660 / - 11656
        return 0;
    for (uint32_t i = 0; i < 4; i++)
        if (Load32(actor + 1466 + i * 6) == point)
            return 1;
    return 0;
})

// squad_member_before(r3 squad, r4 member, r5) -> the index the iterator
// (sub_8211F818) gives before the member, or 0xFFFF.
H3_REPLACE_INT(8211F788, squad_member_before, {
    uint32_t member = ctx.r4.u32, before = kNone;
    GuestFrame buffer(ctx, base, 48);
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint16_t>(iterator) = 0xFFFF;
    h3::GuestRef<uint16_t>(iterator + 2) = uint16_t(member);
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(member);
    h3::GuestRef<uint32_t>(iterator + 8) = ctx.r5.u32;
    h3::GuestRef<uint32_t>(iterator + 12) = kNone;
    h3::GuestRef<uint32_t>(iterator + 20) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(iterator + 24) = 0;
    Call(ctx, base, sub_8211F818, iterator);
    for (uint32_t steps = 0; Call(ctx, base, sub_8211F818, iterator) != 0 && Load16(iterator) != member; steps++)
    {
        if (steps > 0x1000)
            return std::nullopt;
        before = Load16(iterator);
    }
    return before & 0xFFFF;
})
