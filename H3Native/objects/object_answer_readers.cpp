// What riders, weapons and AI states answer, nearest objects of a list, a
// texture block's alpha (docs/ROADMAP.md 6.3 readers; addresses 821B-8257).
// Decompiled with H3_REPLACE_INT / _FLOAT (replace.h). Callees are called
// (guest_call.h), their outputs in a GuestFrame. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_820A1CB8);  // a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // and its next
PPC_EXTERN_FUNC(sub_820A4288);
PPC_EXTERN_FUNC(sub_820A9548);
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get
PPC_EXTERN_FUNC(sub_820AFB40);
PPC_EXTERN_FUNC(sub_820B7EB8);
PPC_EXTERN_FUNC(sub_820C0430);
PPC_EXTERN_FUNC(sub_820C5078);
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_8211BB78);
PPC_EXTERN_FUNC(sub_82120570);  // the next object of a list
PPC_EXTERN_FUNC(sub_8212B898);  // vector3d_is_normal
PPC_EXTERN_FUNC(sub_821E1E68);
PPC_EXTERN_FUNC(sub_8225A988);
PPC_EXTERN_FUNC(sub_822A6000);
PPC_EXTERN_FUNC(sub_82347268);  // unit_get_weapon_in_use
PPC_EXTERN_FUNC(sub_82351268);
PPC_EXTERN_FUNC(sub_8253DC98);  // vehicle_is_manned
PPC_EXTERN_FUNC(sub_825409A8);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kScenario = 0x827CFF08;

    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;       // lis -32254 + 8700
    constexpr uint32_t kFifteen = 0x82022BBC;   // lis -32254 + 11196
    constexpr uint32_t kFarthest = 0x82021694;  // lis -32254 + 5780
    constexpr uint32_t kNothing = 0x82032938;   // lis -32253 + 10552
    constexpr uint32_t kGroups = 460;           // object lists, 12 bytes each
    constexpr uint32_t kGroupEntries = 620;     // {.., +4 object, +8 next}

    // The distance from a point to the nearest object of a list, kNothing's
    // value without any.
    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z);
}

namespace
{
    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z)
    {
        GuestFrame buffer(ctx, base, 48);
        uint32_t point = buffer.Address(16), next = buffer.Address(0);
        double farthest = Real(kFarthest), nearest = farthest;
        h3::GuestRef<uint32_t>(next) = Load32(TlsElement(ctx, kGroups, group, 12) + 8);
        uint32_t object = Call(ctx, base, sub_82120570, group, next), entry = Load32(next);
        uint32_t entries = objects::TlsSlot(ctx, kGroupEntries);
        for (uint32_t steps = 0; object != kNone && steps < 0x4000; steps++)
        {
            Call(ctx, base, sub_8209A080, object, point);
            double dx = Single(Real(point) - x), dy = Single(Real(point + 4) - y), dz = Single(Real(point + 8) - z);
            double distance = Single(std::sqrt(Single(dy * dy + Single(dx * dx + Single(dz * dz)))));
            if (nearest > distance)
                nearest = distance;
            object = kNone;
            if (entry != kNone)
            {
                uint32_t element = Element(entries, entry, Load32(entries + 36));
                object = Load32(element + 4);
                entry = Load32(element + 8);
            }
        }
        return nearest == farthest ? objects::LoadFloat(kNothing) : float(nearest);
    }
}

// actor_choose_manned_vehicle_action(r3 actor) -> action 135 while
// vehicle_is_manned and sub_825409A8 counts any, or NONE.
H3_REPLACE_INT(8253DDE8, actor_choose_manned_vehicle_action, {
    uint32_t actor = ctx.r3.u32;
    if ((Call(ctx, base, sub_8253DC98, actor) & 0xFF) == 0)
        return kNone;
    return int16_t(uint16_t(Call(ctx, base, sub_825409A8, actor, 0u, 0u))) > 0 ? 135u : kNone;
})

// bitmap_element_get(r3 record) -> the sprite (s16 +184 sequence, +186
// index) of its bitmap (+264, shown also while +200 is one), else the
// bitmap (48 bytes, +100) of the index, or 0.
H3_REPLACE_INT(824E6E08, bitmap_element_get, {
    uint32_t record = ctx.r3.u32, tag = Load32(record + 264);
    if (tag == kNone && Load32(record + 200) == kNone)
        return 0;
    uint32_t bitmap = objects::RawTagAddress(tag);
    int32_t sequence = Short(record + 184), index = Short(record + 186);
    if (bitmap == 0 || index < 0)
        return 0;
    if (sequence >= 0 && sequence < int32_t(Load32(bitmap + 84)))
    {
        if (index >= int32_t(Load32(Load32(bitmap + 88) + uint32_t(sequence) * 64 + 52)))
            return 0;
        return Call(ctx, base, sub_822A6000, tag, sequence, index);
    }
    return index < int32_t(Load32(bitmap + 96)) ? Load32(bitmap + 100) + uint32_t(index) * 48 : 0u;
})

// behavior_choose_next(r4 state) -> its wanted behavior (u16 +40 of 197)
// when that may run (its definition at 0x8272D358: not of the kind at
// 0x8272DFB4, all the flags at 0x82897E68, its bit at 0x8315FBB4); else -1
// to leave the current one (s16 +0), -2 to keep it.
H3_REPLACE_INT(8252C2A8, behavior_choose_next, {
    uint32_t state = ctx.r4.u32, none = Load32(0x8272DFB4);
    auto definition = [](int32_t behavior) { return Load32(0x8272D358 + uint32_t(behavior) * 12); };
    if (int32_t wanted = Short(state + 40); wanted >= 0 && wanted < 197)
    {
        uint32_t flags = Load32(0x82897E68);
        if (Load32(definition(wanted) + 8) != none && (Load32(definition(wanted) + 4) & flags) == flags
            && (Load32(0x8315FBB4 + uint32_t(wanted >> 5) * 4) >> (wanted & 31) & 1) != 0)
            return uint32_t(wanted);
    }
    if (Load32(definition(Short(state)) + 8) == none)
        return kNone;
    if (Load8(state + 42) == 0 || (Load8(state + 12) == 4 && Load16(state + 16) == 36))
        return uint32_t(-2);
    return kNone;
})

// visibility_region_is_done(r3 region) -> bool: started (u8 +84), and at
// its limit (+92 of +88) or no element left (20 bytes; its refs in +24)
// with flag 8 (u8 +2) and no count (u16 +6).
H3_REPLACE_INT(822ABE48, visibility_region_is_done, {
    uint32_t region = ctx.r3.u32, references = Load32(region + 24), handle = kNone, pending = 0;
    if (Load8(region + 84) == 0)
        return 0;
    if (Load32(region + 92) >= Load32(region + 88))
        return 1;
    while ((handle = h3::native::cseries::DataNextHandle(references, handle)) != kNone)
    {
        uint32_t element = Element(Load32(region), Load32(Element(references, handle, Load32(references + 36)) + 4), 20);
        if (Load16(element + 6) == 0 && (Load8(element + 2) & 8) != 0)
            pending = 1;
    }
    return pending ^ 1;
})

// actor_is_near_goal(r3 actor) -> bool: its unit is within its radius (and
// a little) of its goal (+1492 if u8 +1508, else of the area +1488), on
// the ground.
H3_REPLACE_INT(82562410, actor_is_near_goal, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize), area = Load32(data + 1488);
    if (area == Load32(0x8272D274))  // lis -32141 - 11660
        return 0;
    uint32_t goal = Call(ctx, base, sub_820C5078, area);
    if (goal == 0)
        return 0;
    Call(ctx, base, sub_820B7EB8, actor);
    double radius = Single(ctx.f1.f64 + Real(0x82033BC0));  // lis -32253 + 15296
    if (Load8(data + 1508) != 0)
        goal = data + 1492;
    GuestFrame buffer(ctx, base, 48);
    uint32_t from = buffer.Address(0), to = buffer.Address(16);
    Call(ctx, base, sub_8209A080, Load32(data + 20), from);
    Call(ctx, base, sub_820C51D0, goal, to);
    double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4));
    return Single(x * x + Single(y * y)) < Single(radius * radius) ? 1u : 0u;
})

// object_impact_kind_get(r3 record {+8 object}, r4 part, r5 size, r6 kind)
// -> for kind 7 by the object's type (u8 +3) and flags, else
// sub_8225A988's.
H3_REPLACE_INT(82257AD0, object_impact_kind_get, {
    uint32_t object = Load32(ctx.r3.u32 + 8), header = Header(ctx, object), data = Load32(header + 12);
    if (ctx.r6.u32 != 7)
        return Call(ctx, base, sub_8225A988, object, ctx.r5.u32, ctx.r5.u32, ctx.r6.u32);
    switch (Load8(header + 3))
    {
    case 1:
        return 15 + (Load32(objects::RawTagAddress(Load32(data)) + 780) >> 11 & 1);
    case 6:
        return (Load32(data + 172) >> 20 & 1) != 0 ? 24u : 1u;
    case 10:
        if ((Load32(Load32(ctx.r4.u32 + 72)) & 2) == 0)
            return 1;
        return ctx.r5.s32 <= 1 ? 18u : 17u;
    default:
        return 1;
    }
})

// actor_passes_combat_test(r3 actor, r4 test 1 to 3) -> bool: by the
// actor's kind (u16 +2342) and sub_8211BB78's level.
H3_REPLACE_INT(8251C120, actor_passes_combat_test, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    int32_t test = int16_t(uint16_t(ctx.r4.u32));
    if (test < 1 || test > 3 || Load16(data + 2342) != (test == 2 ? 0 : 1))
        return 0;
    int32_t level = int16_t(uint16_t(Call(ctx, base, sub_8211BB78, data)));
    if (test == 1)
        return level >= 7 ? 1u : 0u;
    if (test == 3)
        return level >= 7 && Load8(data + 901) != 0 ? 1u : 0u;
    if (level < 5)
        return 0;
    double seconds = Single(Real(objects::TlsSlot(ctx, 188) + 8) * double(float(int32_t(Load32(data + 1212)))));
    return !(seconds < Real(0x82022C0C)) ? 1u : 0u;  // lis -32254 + 11276
})

// actor_sees_target_facing(r3 actor, r4 definition, r6 prop ref, r7 strict,
// f1 margin) -> bool: the ref's distance (+52) is past the definition's
// (+140, else 15.0), or the target (+20: 256 bytes) doesn't face against
// the actor's (+940) direction.
H3_REPLACE_INT(8252F9E0, actor_sees_target_facing, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    uint32_t reference = TlsElement(ctx, 104, ctx.r6.u32, 60), target = Load32(reference + 20);
    if (target == kNone)
        return 0;
    uint32_t facing = TlsElement(ctx, 360, target, 256) + 116 + 40;
    double beyond = Single(Real(reference + 52) - ctx.f1.f64);
    double scale = Real((ctx.r7.u32 & 0xFF) != 0 ? 0x82022510 : kOne);  // lis -32254 + 9488
    double limit = Real(ctx.r4.u32 + 140);
    if (!(limit > Real(kZero)))
        limit = Real(kFifteen);
    if (!(beyond < Single(limit * scale)))
        return 1;
    double dot = Single(Real(data + 948) * Real(facing + 8) + Single(Real(data + 944) * Real(facing + 4)));
    dot = Single(Real(facing) * Real(data + 940) + dot);
    return dot < Single(scale * Real(0x82022DC0)) ? 0u : 1u;  // lis -32254 + 11712
})

// actor_vehicle_range_get(r3 actor) -> f1: of its definition (sub_820AFB40:
// +24, or 0.0), down to the least among the weapons of its vehicle's
// (+904) riders (u8 +154 0; sub_820C0430: +24).
H3_REPLACE_FLOAT(8252FD48, actor_vehicle_range_get, {
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t properties = Call(ctx, base, sub_820AFB40, actor);
    float range = objects::LoadFloat(properties != 0 ? properties + 24 : kZero);
    GuestFrame buffer(ctx, base, 48);
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(data + 904));
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        if (steps > 256)
            return std::nullopt;
        uint32_t rider = Load32(iterator + 16), riderData = Data(ctx, rider);
        if (Load8(riderData + 154) != 0)
            continue;
        uint32_t weapon = Call(ctx, base, sub_82347268, rider);
        if (weapon == kNone)
            continue;
        uint32_t other = Load32(riderData + 364);
        uint32_t otherData = TlsElement(ctx, tls::kActors, other != kNone ? other : actor, kActorSize);
        uint32_t found = Call(ctx, base, sub_820C0430, Load32(otherData + 92), Load32(Data(ctx, weapon)));
        if (found != 0 && range > objects::LoadFloat(found + 24))
            range = objects::LoadFloat(found + 24);
    }
    return range;
})

// weapon_is_usable(r3 weapon) -> bool: sub_82351268's amount is at least
// 1.0, but for kind 7 (u16 +1030) not with a loaded magazine (52 bytes: u16
// +442) while one of the definition's (308 bytes, +1120: +228) takes time.
H3_REPLACE_INT(823512D0, weapon_is_usable, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    Call(ctx, base, sub_82351268, weapon, definition, 0u);
    if (ctx.f1.f64 < Real(kOne))
        return 0;
    if (Load16(definition + 1030) != 7)
        return 1;
    bool loaded = false;
    bool timed = false;
    for (int32_t i = 0; i < int32_t(Load32(definition + 1116)); i++)
    {
        if (Load16(data + uint32_t(i) * 52 + 442) == 0)
            continue;
        loaded = true;
        if (Real(Load32(definition + 1120) + uint32_t(i) * 308 + 228) > Real(kZero))
            timed = true;
    }
    return loaded && timed ? 0u : 1u;
})

// game_current_level_get() -> in a game (TLS 128) with sub_820807A0: the
// session's level (0x82793810) in its states 1 to 6 and 15, else the last
// one set (0x8295E5C8); otherwise NONE.
H3_REPLACE_INT(821E1EC0, game_current_level_get, {
    uint32_t game = objects::TlsSlot(ctx, 128);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return kNone;
    if ((Call(ctx, base, sub_820807A0) & 0xFF) == 0)
        return kNone;
    uint32_t level = Load32(0x8295E5C8);
    if ((Call(ctx, base, sub_820A4288) & 0xFF) == 0 || Call(ctx, base, sub_821E1E68) == 0)
        return level;
    int32_t state = int32_t(Load32(0x82793954));
    return (state > 0 && state <= 6) || state == 15 ? Load32(0x82793810) : level;
})

// actor_is_beside_slow_object(r3 actor, r4 object, r5 any speed) -> bool:
// the top of the object's parents is within 15.0 of the actor's head
// (+856), the object slow unless any speed will do.
H3_REPLACE_INT(8255A230, actor_is_beside_slow_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize), object = ctx.r4.u32, top = object;
    bool anySpeed = (ctx.r5.u32 & 0xFF) != 0;
    for (uint32_t steps = 0; Load32(Data(ctx, top) + 16) != kNone; steps++)
    {
        if (steps > 64)
            return std::nullopt;
        top = Load32(Data(ctx, top) + 16);
    }
    if (!anySpeed)
    {
        GuestFrame buffer(ctx, base, 32);
        uint32_t velocity = buffer.Address(0);
        Call(ctx, base, sub_8209CB80, object, velocity, 0u);
        double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
        if (!(Single(x * x + Single(y * y + Single(z * z))) < Real(0x82058714)))  // lis -32250 - 30956
            return 0;
    }
    uint32_t position = Data(ctx, top) + 32;
    double x = Single(Real(data + 856) - Real(position)), y = Single(Real(data + 860) - Real(position + 4));
    double z = Single(Real(data + 864) - Real(position + 8));
    return Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x))))) < Real(kFifteen) ? 1u : 0u;
})

// game_has_several_players() -> bool: in a campaign (TLS 128: +16 is 1),
// over one of its 16 players (296 bytes: u8) or of the players' array
// (TLS 96).
H3_REPLACE_INT(821B8B08, game_has_several_players, {
    uint32_t game = objects::TlsSlot(ctx, 128) + 16, players = objects::TlsSlot(ctx, 96), handle = kNone;
    if (Load32(game) != 1)
        return 0;
    uint32_t joined = 0;
    uint32_t present = 0;
    for (uint32_t i = 0; i < 16; i++)
        joined += Load8(game + 58768 + i * 296) != 0 ? 1 : 0;
    while ((handle = h3::native::cseries::DataNextHandle(players, handle)) != kNone)
        present++;
    return joined > 1 || present > 1 ? 1u : 0u;
})

// dxt5_alpha_get(r3 block of 8 bytes, r4 x, r5 y) -> 0 to 255. The block
// (sp - 16) recorded.
H3_REPLACE_STORES(822FEAC8, dxt5_alpha_get, {
    uint32_t block = ctx.r3.u32, bytes[8];
    for (uint32_t i = 0; i < 8; i++)
        bytes[i] = Load8(block + i);
    stores.Store64(ctx.r1.u32 - 16, uint64_t(Load32(block)) << 32 | Load32(block + 4));
    // Little-endian halfwords, as the GPU reads them.
    uint64_t bits = 0;
    for (uint32_t i = 0; i < 8; i++)
        bits |= uint64_t(bytes[i ^ 1]) << (i * 8);
    uint32_t shift = (ctx.r5.u32 * 4 + ctx.r4.u32) * 3 + 16;
    if (shift > 61)
        return std::nullopt;
    int32_t first = int32_t(bits & 0xFF), second = int32_t(bits >> 8 & 0xFF), step = second - first;
    uint32_t code = uint32_t(bits >> shift) & 7;
    if (code == 0)
        return uint32_t(first);
    if (code == 1)
        return uint32_t(second);
    int32_t part = (int32_t(code) - 1) * step;
    if (step < 0)
        return uint32_t((part + 3) / 7 + first);
    if (code == 6)
        return 0;
    return code == 7 ? 255u : uint32_t((part + 2) / 5 + first);
})

// weapon_may_hit_region(r3 weapon, r4 hit {object, s16 +4 region}) -> bool:
// by the weapon definition's (s16 +1032) limit 1 or 2, the flags (+24) of
// the region's entry (32 bytes, +152, count +148) in the model (+64).
H3_REPLACE_INT(82351588, weapon_may_hit_region, {
    uint32_t hit = ctx.r4.u32;
    int32_t limit = Short(objects::RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 1032);
    if (limit == 0 || Load32(hit) == kNone)
        return 1;
    uint32_t data = Call(ctx, base, sub_820AC748, Load32(hit), kNone);
    int32_t region = Short(hit + 4);
    if (data == 0 || region < 0)
        return 1;
    uint32_t tag = Load32(objects::RawTagAddress(Load32(data)) + 64);
    if (tag == kNone)
        return 1;
    uint32_t model = objects::RawTagAddress(tag);
    if (region >= int32_t(Load32(model + 148)) || (limit != 1 && limit != 2))
        return 1;
    uint32_t flags = Load32(Load32(model + 152) + uint32_t(region) * 32 + 24);
    return limit == 1 ? flags & 1 : (flags & 0x12) != 0 ? 1u : 0u;
})

// object_list_distance_to_object(r3 list, r4 object) -> f1: from the object
// to the nearest of the list.
H3_REPLACE_FLOAT(822BA710, object_list_distance_to_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t list = ctx.r3.u32, object = ctx.r4.u32;
    if (list == kNone || object == kNone)
        return objects::LoadFloat(kNothing);
    GuestFrame buffer(ctx, base, 16);
    uint32_t point = buffer.Address(0);
    Call(ctx, base, sub_8209A080, object, point);
    return NearestInGroup(ctx, base, list, Real(point), Real(point + 4), Real(point + 8));
})

// object_list_distance_to_flag(r3 list, r4 s16 flag) -> f1: from the
// scenario's cutscene flag (28 bytes, +1076, count +1072: +8) to the
// nearest of the list.
H3_REPLACE_FLOAT(822BA858, object_list_distance_to_flag, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t list = ctx.r3.u32, scenario = Load32(kScenario);
    int32_t index = int16_t(uint16_t(ctx.r4.u32));
    if (list == kNone || index < 0 || index >= int32_t(Load32(scenario + 1072)))
        return objects::LoadFloat(kNothing);
    uint32_t flag = Load32(scenario + 1076) + uint32_t(index) * 28 + 8;
    return NearestInGroup(ctx, base, list, Real(flag), Real(flag + 4), Real(flag + 8));
})

// axes_are_valid(r3, r4, r5 vectors) -> bool: each normal, all at right
// angles.
H3_REPLACE_INT(821ED030, axes_are_valid, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32;
    for (uint32_t axis : {a, b, c})
        if ((Call(ctx, base, sub_8212B898, axis) & 0xFF) == 0)
            return 0;
    auto apart = [](uint32_t u, uint32_t v) {
        double dot = Single(Real(u + 4) * Real(v + 4));
        dot = Single(Real(u) * Real(v) + dot);
        dot = Single(Real(u + 8) * Real(v + 8) + dot);
        return std::isfinite(dot) && std::fabs(dot) < Real(0x8203AA78);  // lis -32252 - 21896
    };
    return apart(b, a) && apart(c, b) && apart(c, a) ? 1u : 0u;
})

// weapon_barrel_error_scale_get(r3 weapon, r4 s16 barrel, r5, r6, r7 how it
// is held) -> f1: by the flags of the barrel (228 bytes, +676).
H3_REPLACE_FLOAT(8251A6D8, weapon_barrel_error_scale_get, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    uint32_t barrel = uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 228);
    bool second = (ctx.r5.u32 & 0xFF) != 0;
    bool third = (ctx.r6.u32 & 0xFF) != 0;
    bool fourth = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t state = Call(ctx, base, sub_820A9548, weapon, data), flags = Load32(Load32(definition + 676) + barrel);
    if (state == 5 && (flags & 8) != 0)
        return objects::LoadFloat(0x82024440);  // lis -32254 + 17472
    if ((flags & 4) != 0)
    {
        if (Load8(data + 154) == 1 && (Load32(definition + 780) >> 5 & 1) == 0)
            return objects::LoadFloat(kZero);
        return objects::LoadFloat((flags & 8) != 0 || third ? 0x82024264 : 0x820242D4);
    }
    if ((flags & 8) != 0)
    {
        if (second)
            return objects::LoadFloat(fourth ? 0x8202A1A4 : 0x82022850);
        return objects::LoadFloat(third ? 0x820242D4 : kZero);
    }
    if ((flags & 0x800) != 0 || !second)
        return objects::LoadFloat(kZero);
    return objects::LoadFloat(fourth ? kFifteen : kOne);
})
