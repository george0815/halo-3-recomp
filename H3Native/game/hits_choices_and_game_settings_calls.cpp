// What was hit, how hard somebody is hit by a thing that flies against them, and the settings of games: they are copied, and every value
// that can't be right is replaced.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820BAAE8, matrix4x3_transform_plane);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);  // sets the velocity of a part of a physics body
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820EF7D8, contact_get_material);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82104E90, havok_body_get_property_2004);
H3_GAME_FUNCTION(82106610, hit_get_material_type);
H3_GAME_FUNCTION(821066C8, lightmap_sample_for_surface);
H3_GAME_FUNCTION(821067C0, surface_get_material);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(82261E38, objects_may_touch);
H3_GAME_FUNCTION(82262FC8, choices_collect);
H3_GAME_FUNCTION(82264088, player_traits_set_unchanged);
H3_GAME_FUNCTION(82264120, game_options_copy_validated);
H3_GAME_FUNCTION(82264418, option_flags_copy);
H3_GAME_FUNCTION(822645F0, four_part_record_initialize);
H3_GAME_FUNCTION(822648F8, map_options_copy);
H3_GAME_FUNCTION(82264C58, map_variant_set_weapon_set);
H3_GAME_FUNCTION(82264CD0, map_variant_set_vehicle_set);
H3_GAME_FUNCTION(82265878, game_names_copy);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(822DFC60, shared_store_create);
H3_GAME_FUNCTION(822E0168, small_memory_store_initialize);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(82625AF0, havok_filter_let_layers_collide);
H3_GAME_FUNCTION(82625B60, havok_filter_keep_layers_apart);
PPC_EXTERN_FUNC(sub_8260C448);
PPC_EXTERN_FUNC(sub_82625A98);
PPC_EXTERN_FUNC(sub_82625B28);
PPC_EXTERN_FUNC(sub_82625C50);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kUp = 0x8203AAE4, kNoDirection = 0x8203AA90, kThousandth = 0x8203AA78;

    uint32_t Body(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, 144); }

    using namespace h3::native::cseries::vectors;
    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
    Vector Scaled(const Vector& v, double by) { return {Single(v.x * by), Single(v.y * by), Single(v.z * by)}; }
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }

    // The game's own: gives a vector in memory the length 1, and says how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }

    // Something was hit {place, .., +16 direction, .., +28 how far, +32 the ground's side, +36 the chain of shapes {what, ..,
    // +12 the next}}.
    // The last one of the chain knows the body {.., +16 (byte) how far away it is, .., +24 (byte) 1: there is one}, or 0
    uint32_t BodyOfHit(uint32_t shape)
    {
        while (Load32(shape + 12) != 0)
            shape = Load32(shape + 12);
        return Load8(shape + 24) == 1 ? shape + uint32_t(Byte(shape + 16)) : 0;
    }
    // The first bits of a surface's number say how to read the rest
    constexpr uint32_t kHowToRead = 0xE0000000, kOfLevel = 0x20000000;
}

// Decides whether something that was hit counts, and describes it.
//   In:  r3 (byte) 1: surfaces that look away count, too; r4 (byte) 1: find the light or the material, too; r5 (byte) 1: moving things
//        count, too; r6 a thing that doesn't count, or -1; r7 the hit; f1 how far away the nearest one was until now; r9 where to put how
//        far away it is; r10 (byte) where to put 0; on the stack: where to put no direction, the place, the direction of the surface,
//        its material, the thing, its number, the part of the level, the surface's bits
//   Out: r3 = 1 if it counts
// (name unconfirmed)
H3_REPLACE_INT(8225B608, hit_describe, {
    constexpr uint32_t kPiece = 30;  // a piece of the ground
    constexpr uint32_t kTurnedRound = 0x8000, kIsDifferent = 32, kZeroHere = 0x8202251C;
    // Eight more places to write to wait on the caller's stack
    const uint32_t stack = ctx.r1.u32, hit = ctx.r7.u32, ignored = ctx.r6.u32, distanceAt = ctx.r9.u32, flagAt = ctx.r10.u32;
    const bool bothSides = True(ctx.r3.u32), wantsMaterial = True(ctx.r4.u32), alsoMoving = True(ctx.r5.u32);
    const uint32_t noneAt = Load32(stack + 84), placeAt = Load32(stack + 92), directionAt = Load32(stack + 100);
    const uint32_t materialAt = Load32(stack + 108), thingAt = Load32(stack + 116), numberAt = Load32(stack + 124);
    const uint32_t partAt = Load32(stack + 132), bitsAt = Load32(stack + 140);
    const double nearest = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t chain = Load32(hit + 36), side = Load32(hit + 32), sideShape = Load32(side);
    const uint32_t body = BodyOfHit(chain), thing = body != 0 ? Call(ctx, base, havok_body_get_object, body) : kNone;
    if (thing != kNone && Load32(Load32(chain) + 12) != kPiece)
        // A thing that may break has a mark
        if (const uint32_t more = Load32(Load32(chain) + 8); more > 16 && Load8(more + 30) != 0xFF)
            return 0;
    // (What kind 3 is isn't known)
    if (Load32(sideShape + 12) != 3 || body == 0)
        return 0;
    const uint32_t part = Call(ctx, base, havok_body_get_property_2004, body);
    const double distance = Single(Real(sideShape + 16) + Real(hit + 28));
    const uint32_t ray = Load32(side + 8) + 48;
    const Vector way = ReadVector(ray);
    // The thing that doesn't count, moving things if they aren't wanted, and what is farther away than the nearest so far
    if ((ignored != kNone && ignored == thing) || (!alsoMoving && part != kNone) || !(distance < nearest))
        return 0;

    // It counts: write down what is known already
    StoreFloat(distanceAt, distance);
    Store8(flagAt, 0);
    Store32(thingAt, thing);
    Copy(noneAt, kNoDirection, 12);
    Copy(placeAt, hit, 12);
    Copy(directionAt, hit + 16, 12);
    Store16(materialAt, Load16(kUsualMaterial));
    const uint32_t number = Call(ctx, base, havok_body_get_index, body);
    const uint32_t shape = Load32(chain);
    Store32(numberAt, number);
    Store32(partAt, part);
    Store32(bitsAt, 0);
    if (Load32(shape + 12) != kPiece)
    {
        // A thing: its body says what it is made of
        Call(ctx, base, contact_get_material, shape, BodyOfHit(chain), 0u, kNone, frame.Address(0), frame.Address(4), materialAt);
        return 1;
    }
    const uint32_t which = Load32(shape + 8);
    Store32(bitsAt, Load8(shape + 30));
    // A surface of the ground without a number
    if (which == kNone)
    {
        Store16(materialAt, Load16(Call(ctx, base, hit_get_material_type, frame.Address(4), shape)));
        return 1;
    }
    const uint32_t low = which & 0xFFFF, plane = frame.Address(16), parts = TlsSlot(ctx, tls::kThreadIndex);
    if ((which & kHowToRead) != kOfLevel)
    {
        // A surface of a piece that is built into the level many times. Its plane is moved to where the piece is
        const uint32_t piece = Load32(TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)) + 436) + low * 120;
        const uint32_t surface = (which >> 16) & 0x1FFF;
        const uint32_t shapes = Load32(kStructureTable + 68 + (parts << 8) + part * 12) + uint32_t(Short(piece + 52)) * 184;
        const uint32_t planes = Load32(shapes + 36), entry = Load32(shapes + 84) + surface * 12, index = Load16(entry);
        Store32(bitsAt, Load8(entry + 10));
        const uint32_t from = planes + (index & 0x7FFF) * 16;
        if ((index & kTurnedRound) != 0)
            for (uint32_t at = 0; at < 16; at += 4)
                StoreFloat(plane + at, ppc::Neg(Real(from + at)));
        else
            Copy(plane, from, 16);
        Call(ctx, base, matrix4x3_transform_plane, piece, plane, plane);
        uint32_t counts = 1;
        const Vector p = ReadVector(plane);
        if (bothSides || Single(Sum(p.y, way.y, p.z, way.z, p.x, way.x) - Real(plane + 12)) > Real(kZeroHere))
            Copy(directionAt, plane, 12);
        else
            counts = 0;
        if (!wantsMaterial)
            return counts;
        Store16(materialAt, Load16(Call(ctx, base, lightmap_sample_for_surface, frame.Address(4), part, placeAt, surface, low)));
        return counts;
    }
    // A surface of the level itself
    const uint32_t levelPartAt = kStructureTable + (parts * 64 + part) * 4, level = Load32(levelPartAt);
    const uint32_t planes = Load32(level + 16), entry = Load32(level + 64) + low * 12, index = Load16(entry), bits = Load8(entry + 10);
    Store32(bitsAt, bits);
    const uint32_t from = planes + (index & 0x7FFF) * 16;
    if ((index & kTurnedRound) != 0)
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(plane + at, ppc::Neg(Real(from + at)));
    else
        Copy(plane, from, 16);
    if ((bits & kIsDifferent) != 0)
        Store8(flagAt, 0);
    uint32_t counts = 1;
    const Vector p = ReadVector(plane), d = ReadVector(directionAt);
    // Does it look towards where the line comes from? Else it counts only if both sides were asked for
    if (bothSides || !(Sum(d.z, p.z, p.y, d.y, d.x, p.x) < Real(kZeroHere)))
        Copy(directionAt, plane, 12);
    else
        counts = 0;
    if (!wantsMaterial)
        return counts;
    Call(ctx, base, surface_get_material, frame.Address(0), part, Load32(levelPartAt), placeAt, low, kNone);
    Store16(materialAt, Load16(frame.Address(0)));
    return counts;
})

// Makes the two stores of memory that the physics uses, at the start of the game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225E5B0, physics_memory_create, {
    constexpr uint32_t kStoreKind = 0x82002110, kOtherKind = 0x82001A00;
    // Numbers at the end of the memory: is it in use, the first store, the second
    constexpr uint32_t kIsUsed = kPhysicsMemory + 0x3AB994, kFirst = kPhysicsMemory + 0x3AB998, kSecond = kPhysicsMemory + 0x3AB99C;
    GuestFrame frame(ctx, base, 32);
    Store32(kIsUsed, 1);
    Store8(kPhysicsMemory, 1);
    // The first store, of 0x24C00 bytes, then the second one
    Call(ctx, base, shared_store_create, kPhysicsMemory + 16, kPhysicsMemory + 2688, 0x24C00u);
    Store32(kPhysicsMemory + 16, kStoreKind);
    Store32(kFirst, kPhysicsMemory + 16);
    Store32(kSecond, Call(ctx, base, small_memory_store_initialize, kPhysicsMemory + 0x20000 + 22160));
    // And what looks after them: empty, then with its functions
    Call(ctx, base, memory_fill, kPhysicsMemoryManager, 0u, 0x32A40u);
    Call(ctx, base, sub_8260C448, kPhysicsMemoryManager);
    Store32(kPhysicsMemoryManager + 12, Load32(kPhysicsMemoryManager + 12) + 1);
    Store32(kPhysicsMemoryManager, kOtherKind);
    return ctx.r3.u32;
})

// A thing flies against somebody: works out how much that hurts, does the damage, and pushes the one who was hit away.
//   In:  r3 how much it hurts {.., +8 and +12 from which to which speed, +16 and +20 from how much to how much}; r4 factors {for others, +4
//        for friends}; r5 where; r6 the one who is hit; f1 how fast the thing was; r8 how it pushes, or 0; r9 the direction of the surface;
//        r10 the thing; f2 one more factor; on the stack (16 bits): of what it is made
//   Out: r3 = 1 if it hurts
// (name unconfirmed)
H3_REPLACE_INT(82260F70, object_hit_by_thing, {
    constexpr uint32_t kSlow = 0x82026484, kMore = 0x8203385C, kEffect = 0x827832DC;
    constexpr uint32_t kPushAtLeast = 0x8202A254;  // 1.6
    constexpr uint32_t kLives = 4099, kMayBeHit = 6147, kPerson = 1, kVehicle = 2, kIsWeakBit = 0x8000, kPinnedPlace = 5;
    const uint32_t stack = ctx.r1.u32, limits = ctx.r3.u32, factors = ctx.r4.u32, where = ctx.r5.u32, target = ctx.r6.u32;
    const uint32_t push = ctx.r8.u32, wall = ctx.r9.u32, thing = ctx.r10.u32;
    const double speedBefore = ctx.f1.f64, factor = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves these on the stack; so do we
    Store32(stack + 60, push);
    Store32(stack + 36, where);
    GuestFrame frame(ctx, base, 560);
    const uint32_t damageKind = Load32(Load32(kGameGlobalsTag) + 1320), data = Data(ctx, target), thingData = Data(ctx, thing);
    const uint32_t definition = TagData(Load32(data));
    if (damageKind == kNone || Load32(thingData + 160) == kNone)
        return 0;
    const uint32_t type = ShiftBit(Load8(ObjectEntry(ctx, target) + 3));
    // Nobody who sits somewhere, is held, or is thrown away already
    const auto MayBeHit = [&] {
        if ((type & kPerson) == 0 || Load32(data + 16) != kNone)
            return true;
        if (Load8(data + 1219) != 0)
            return false;
        if ((type & kMayBeHit) != 0 && Load32(data + uint32_t(Short(data + 358))) == 11)
            return false;
        return Load8(data + 1218) != 6;
    };
    if (!MayBeHit())
        return 0;
    const uint32_t body = Body(Load32(thingData + 160));
    if (!True(Call(ctx, base, objects_may_touch, target, Load32(body + 8))) || int32_t(Load32(body + 36)) <= 0)
        return 0;
    const uint32_t thingDefinition = TagData(Load32(thingData));

    // How fast it flies. What it already lost at the surface is taken off
    const uint32_t speedAt = frame.Address(16), vector = frame.Address(32);
    const double little = Real(kThousandth), zero = Real(kZero);
    Copy(speedAt, Load32(body + 32) + 40, 12);
    const Vector speed = ReadVector(speedAt);
    const double speedNow = Single(std::sqrt(Sum(speed.y, speed.y, speed.x, speed.x, speed.z, speed.z)));
    if (!(speedBefore < little))
    {
        const Vector n = ReadVector(wall);
        const double into = Sum(speed.y, n.y, n.z, speed.z, n.x, speed.x);
        if (into > zero)
        {
            const double by = ppc::Neg(Single(into / Single(speedBefore * speedBefore)));
            WriteVector(speedAt, {Single(n.x * by + speed.x), Single(n.y * by + speed.y), Single(n.z * by + speed.z)});
        }
    }
    const double fastest = speedBefore > speedNow ? speedBefore : speedNow, slow = Real(kSlow);
    if (speedBefore < slow && speedNow < slow)
        return 0;
    const double share = Single(speedNow / fastest);
    uint32_t areFriends = 0;
    if ((type & kLives) != 0 && (ShiftBit(Load8(ObjectEntry(ctx, thing) + 3)) & kLives) != 0)
        areFriends = Call(ctx, base, teams_are_allied, Load32(data + 376), Load32(thingData + 376));
    const double hardness = Single(Single(Real(factors + (True(areFriends) ? 4 : 0)) * share) * factor);
    if (fastest < little || !(hardness > Real(limits + 8)) || Single(Real(limits + 12) - Real(limits + 8)) < Real(kAlmostNothing))
        return 0;

    // The record of the damage {what, +4 bits, +8 whose, 12 bytes, +20 the thing, .., +60 direction, .., +84 how much, ..,
    // +92 how strong it looks, .., +128 (16 bits) a place, .., +136 (byte) what kind}
    const uint32_t record = frame.Address(80), amountAt = record + 84;
    const double least = Real(limits + 16), most = Real(limits + 20), range = Single(most - least);
    const bool isLight = ((Load32(data + 276) >> 2) & 1) != 0;
    Store16(record + 128, kNone);
    // In a multiplayer game: a vehicle that stands on something fixed
    const auto IsPinned = [&] {
        if (Load32(TlsSlot(ctx, kGame) + 16) != 1 || isLight || ((Load32(data + 172) >> 7) & 1) == 0 ||
            (ShiftBit(Load8(ObjectEntry(ctx, target) + 3)) & kVehicle) == 0)
            return false;
        // The first way to drive that it has
        const uint32_t ways = TagData(Load32(data)) + 784;
        uint32_t way = 0;
        while (way < 10 && Load32(ways + way * 12) == 0)
            ++way;
        if (way != kPinnedPlace || Load32(data + 160) == kNone)
            return false;
        const uint32_t ownBody = Body(Load32(data + 160));
        const int32_t root = Byte(ownBody + 12);
        if (root < 0 || root >= int32_t(Load32(ownBody + 36)))
            return false;
        return Load8(Load32(Load32(ownBody + 32) + uint32_t(root) * 72 + 64) + 168) == 7;
    };
    const bool isPinned = IsPinned();
    Call(ctx, base, object_placement_data_initialize, record, damageKind);
    Call(ctx, base, object_get_origin, target, vector);
    Call(ctx, base, object_get_origin, thing, frame.Address(64));
    WriteVector(record + 60, Difference(ReadVector(vector), ReadVector(frame.Address(64))));
    Call(ctx, base, vector3d_normalize, record + 60);
    Store8(record + 136, 8);
    if (const uint32_t model = Load32(thingDefinition + 64); model != kNone)
        if (const uint32_t modelData = TagData(model); Load32(modelData + 136) != 0)
            if (const uint32_t kind = Load8(Load32(modelData + 140) + 16); kind != 0)
                Store8(record + 136, kind << 2 | 3);
    // The faster, the more, but never less or more than allowed
    const double from = Real(limits + 8);
    const double amount = Single(Single(Single(Single(hardness - from) * range) / Single(Real(limits + 12) - from)) + least);
    if ((amount > least ? amount : least) < most)
        StoreFloat(amountAt, amount > least ? amount : least);
    else
        StoreFloat(amountAt, most);
    Call(ctx, base, unit_get_damage_owner, Load32(body + 8), record + 8);
    const uint32_t bits = Load32(record + 4) | 0x10101;
    const double hurts = Real(amountAt), one = Real(kOne);
    Store32(record + 4, bits);
    Store32(record + 20, Load32(body + 8));
    const uint32_t kindData = TagData(Load32(record)), targetData = Data(ctx, target);
    // How strong it looks: more than what the armor and the body can take
    const double full = Real(kindData + 36);
    const double canTake = Single(Real(targetData + 252) * Real(targetData + 244) +
                                  Single(Real(targetData + 248) * Real(targetData + 240)));
    const bool isMuch = !(hurts < one);
    double looks = one;
    if (full > little)
        if (looks = Single(Single(canTake / full) + Real(kAlmostNothing)); !(looks > zero))
            looks = zero;
    if (isMuch)
        looks = Single(looks + Real(kMore));
    StoreFloat(record + 92, looks);
    Store32(record + 4, isMuch ? bits & ~kIsWeakBit : bits | kIsWeakBit);
    if (const uint32_t sounds = Load32(definition + 140); sounds != kNone && ((Load32(data + 172) >> 7) & 1) != 0)
    {
        // The sound: of what is hit, and by what
        const uint32_t found = frame.Address(240), whose = data + 28;
        Copy(vector, speedAt, 12);
        Call(ctx, base, vector3d_normalize_with_fallback, vector, kUp);
        const uint32_t size = Load8(thingDefinition + 26);
        Store32(frame.Address(4), found);  // the last argument
        Call(ctx, base, material_hit_find_effects, 0u, where, sounds, Load16(kEffect), Load16(stack + 86), 1u, 21u, size < 2 ? size : 2u);
        Call(ctx, base, effects_start_three_at_place, found, where, vector, vector, whose, 0u);
        ctx.f1.f64 = hurts;
        Call(ctx, base, sound_play_three_at_point, found, where, vector, vector, whose, target);
    }
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    Call(ctx, base, object_cause_damage, record, target, kNone, kNone, kNone, 0u);
    if (Load16(definition) == 0 && Load16(thingDefinition) == 1)
    {
        // A person hit by a vehicle: a message to the state in which it is {(byte) 1, +1 (byte), +4 which message, +8 -1}
        const uint32_t message = frame.Address(272);
        Store8(message + 1, 0);
        Store32(message + 8, kNone);
        Store32(message + 4, motor_tasks::kBipedStun);
        Store8(message, 1);
        Call(ctx, base, motor_submit_task, target, message);
    }
    const auto IsLight = [&] { return ((Load32(data + 276) >> 2) & 1) != 0; };
    if (IsLight() && isPinned)
        // The thing isn't slowed down by it
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 36)); ++i)
        {
            const uint32_t part = Load32(body + 32) + i * 72;
            Call(ctx, base, body_part_set_speed, body, i, part + 40);
            Call(ctx, base, body_part_push, body, i, part + 52);
        }
    if (push == 0 || isLight || !IsLight() || (ShiftBit(uint32_t(Short(definition))) & 1) == 0)
        return 1;

    // The push, but never against the way that the thing flies, and not faster than it
    Copy(vector, speedAt, 12);
    const double length = Normalize(ctx, base, vector);
    if (length == zero)
        return 1;
    Vector away = Scaled(ReadVector(push), factor);
    const Vector n = ReadVector(vector);
    WriteVector(speedAt, away);
    const uint32_t person = Data(ctx, target);
    const double along = Sum(n.y, away.y, n.z, away.z, away.x, n.x);
    if (along < zero)
    {
        const double back = ppc::Neg(along);
        away = {Single(n.x * back + away.x), Single(n.y * back + away.y), Single(n.z * back + away.z)};
        WriteVector(speedAt, away);
    }
    ctx.f1.f64 = length;
    Call(ctx, base, vector3d_clamp_length, speedAt);
    if (Load8(person + 1218) != 3)
        return 1;
    // Somebody who is thrown through the air: with this speed from now on
    Copy(vector, speedAt, 12);
    if (const double size = Normalize(ctx, base, vector); size != zero)
    {
        const double by = Single(size + Real(kPushAtLeast));
        Store8(person + 522, 4);
        Store32(person + 1224 + 52, 0);
        WriteVector(speedAt, Scaled(ReadVector(vector), by));
        Store32(person + 1224 + 48, Load32(TlsSlot(ctx, kGameTime) + 12));
        Copy(person + 1224 + 56, speedAt, 12);
    }
    return 1;
})

// Makes the table that says which kinds of things can touch each other.
//   Out: r3 = the table
// (name unconfirmed)
H3_REPLACE_INT(82262880, touch_table_create, {
    constexpr uint32_t kSize = 256, kPurpose = 37;
    GuestFrame frame(ctx, base, 32);
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    const uint32_t table = Call(ctx, base, havok_memory_allocate, memory, kSize, kPurpose);
    Store16(table + 4, kSize);
    Call(ctx, base, sub_82625C50, table);
    // The addresses of its functions
    Store32(table, 0x8200233C);
    Store32(table + 8, 0x82040690);
    Store32(table + 12, 0x82000C98);
    Store32(table + 16, 0x82040698);
    Store32(table + 20, 0x820406A0);
    Call(ctx, base, sub_82625A98, table, kNone, kNone);  // everything touches everything, except:
    // Two kinds that don't touch
    const auto Never = [&](uint32_t kind, std::initializer_list<uint32_t> others) {
        for (const uint32_t other : others)
            Call(ctx, base, sub_82625B28, table, kind, other);
    };
    // A kind that touches nothing but these
    const auto Only = [&](uint32_t kind, std::initializer_list<uint32_t> others) {
        Call(ctx, base, havok_filter_keep_layers_apart, table, 1u << kind, uint32_t(-2));
        for (const uint32_t other : others)
            Call(ctx, base, havok_filter_let_layers_collide, table, kind, other);
    };
    Never(4, {4, 21, 11, 15, 20, 6});
    Never(21, {21, 11, 6});
    Only(12, {1, 5, 10, 9, 16});
    Only(14, {1, 10, 16});
    Only(13, {1, 9, 10, 16});
    Never(9, {9, 10, 1});
    Never(10, {10, 1});
    Only(2, {1});
    Never(20, {11, 21, 6, 7, 4, 8});
    Never(6, {6, 11, 15});
    Only(22, {3, 5, 9, 10, 6, 7, 8, 15, 16});
    for (const uint32_t other : {5u, 16u, 10u, 9u})
        Call(ctx, base, havok_filter_let_layers_collide, table, 8u, other);
    Only(19, {});
    Only(17, {19});
    Only(18, {});
    Only(23, {1, 23, 16});
    return table;
})

// Chooses by chance from a tree of choices: which parts of a thing are there and how they look, one bit each.
//   In:  r3 the tree {.., +116 its nodes, 24 bytes each {.., +4 1: take all, else one of them, +8 how many choices, +12 the choices,
//        20 bytes each {a node below, or -1, .., +8 how likely, +12 and +16 bits}, .., +20 the sum of how likely they are}}; r4 which node; r5 the
//        bits, 64 of them; the new ones are added
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82262FC8, choices_collect, {
    const uint32_t tree = ctx.r3.u32, bits = ctx.r5.u32, node = Load32(tree + 116) + ctx.r4.u32 * 24;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Throws the dice: a number up to the sum of all
    double left = Single(NextRandomUnit(h3::hooks::LocalRandomSeedAddress()) * Real(node + 20));
    const bool takesAll = Load32(node + 4) == 1;
    const auto Add = [&](uint32_t from) {
        const uint32_t first = Load32(from) | Load32(bits), second = Load32(from + 4) | Load32(bits + 4);
        Store32(bits, first);
        Store32(bits + 4, second);
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(node + 8)); ++i)
    {
        const uint32_t choice = Load32(node + 12) + i * 20;
        // Not this one: go on with what is left of the number
        if (const double chance = Real(choice + 8); !takesAll && !(left < chance))
        {
            left = Single(left - chance);
            continue;
        }
        // Behind this choice there can be more to choose
        if (const uint32_t below = Load32(choice); below != kNone)
        {
            const uint32_t found = frame.Address(0);
            Store32(found, 0);
            Store32(found + 4, 0);
            Call(ctx, base, choices_collect, tree, below, found);
            Add(found);
        }
        Add(choice + 12);
        if (!takesAll)
            break;
    }
    return ctx.r3.u32;
})

// Copies the settings of a map in a multiplayer game, and replaces what can't be right.
//   In:  r3 to; r4 from {two bits, +4, +36, +64 and +92 what players can do, 28 bytes each, +32 and +34 (16 bits) which weapons and
//        vehicles, +120, +121, +122 (bytes) three times in seconds, +123 (byte)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822648F8, map_options_copy, {
    constexpr uint32_t kLongest = 120, kUsual = 30;
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Two switches
    for (const uint32_t bit : {1u, 2u})
        Store32(to, (Load32(to) & ~bit) | (Load32(from) & bit));
    Call(ctx, base, player_traits_copy, to + 4, from + 4, 1u);
    Call(ctx, base, map_variant_set_weapon_set, to, Load16(from + 32));
    Call(ctx, base, map_variant_set_vehicle_set, to, Load16(from + 34));
    for (const uint32_t at : {36u, 64u, 92u})
        Call(ctx, base, player_traits_copy, to + at, from + at, 1u);
    // Times of more than two minutes can't be right
    const uint32_t first = Load8(from + 120);
    Store8(to + 120, first > kLongest ? 5 : first);
    const uint32_t second = Load8(from + 121);
    Store8(to + 121, second > kLongest ? kUsual : second);
    const uint32_t third = Load8(from + 122);
    Store8(to + 122, third > kLongest ? kUsual : third);
    Store8(to + 123, 0);
    return ctx.r3.u32;
})

// The usual settings of a multiplayer game.
//   In:  r3 the settings, see game_settings_copy
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82264D40, game_settings_set_usual, {
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, settings + 8, 0u, 248u);
    // Eight minutes and one round (+259: 2, what that is isn't known)
    Store8(settings + 257, 8);
    Store8(settings + 259, 2);
    Store8(settings + 256, 0);
    Store8(settings + 258, 1);
    // Those who come back are as strong as always
    Call(ctx, base, player_traits_set_unchanged, settings + 260);
    Store16(settings + 296, 7);
    Store16(settings + 298, 1);
    Call(ctx, base, four_part_record_initialize, settings + 300);
    Store16(settings + 424, 0);
    Store16(settings + 426, 0);
    return ctx.r3.u32;
})

// Copies the settings of a multiplayer game, and replaces what can't be right.
//   In:  r3 to; r4 from {.., +8 the names, see game_names_copy, +256 (byte) three bits, +257 (byte) minutes, +258 (byte) rounds,
//        +259 (byte), +260 the traits after coming back, +296 options, +300 the map's options, +424 (16 bits) a bit, +426 (16 bits) which teams}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822655F0, game_settings_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_names_copy, to, from + 8);
    Store16(to + 424, (Load16(to + 424) & ~1u) | (Load16(from + 424) & 1));
    // Only the bits that have a meaning
    for (const uint32_t bit : {1u, 2u, 4u})
        Store8(to + 256, (Load8(to + 256) & ~bit) | (Load8(from + 256) & bit));
    // The number itself, or the usual one if it is too large
    const auto Checked = [&](uint32_t at, uint32_t largest, uint32_t usual) {
        const uint32_t value = Load8(from + at);
        Store8(to + at, value > largest ? usual : value);
    };
    // At most an hour, and at most ten rounds
    Checked(257, 60, 8);
    Checked(258, 10, 1);
    Checked(259, 5, 2);
    Call(ctx, base, game_options_copy_validated, to + 260, from + 260);
    Call(ctx, base, option_flags_copy, to + 296, from + 296);
    Call(ctx, base, map_options_copy, to + 300, from + 300);
    // Which teams: 0 to 3
    const uint32_t teams = Load16(from + 426);
    Store16(to + 426, uint32_t(int32_t(int16_t(teams))) > 3 ? 0 : teams);
    return ctx.r3.u32;
})

// Copies what a file says about itself: its name, its description and who made it. Behind the end of each text only zeros are left.
//   In:  r3 to: the settings {.., +8 a number, 64 bits, +16 the name, 16 wide letters, +48 the description, 128 letters, +176 who, 16
//        letters, .., +424 (16 bits) a bit}; r4 from, 248 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82265878, game_names_copy, {
    constexpr uint32_t kNameLetters = 16, kDescriptionSize = 128, kMakerSize = 16;
    const uint32_t settings = ctx.r3.u32, from = ctx.r4.u32, names = settings + 8;
    const uint32_t name = settings + 16, description = settings + 48, maker = settings + 176;
    GuestFrame frame(ctx, base, 208);
    const uint32_t shortCopy = frame.Address(0), longCopy = frame.Address(32);
    Call(ctx, base, memory_copy, names, from, 248u);
    // Up to the first 0
    const auto CopyWide = [](uint32_t out, uint32_t in) {
        for (uint32_t i = 0; i < kNameLetters; ++i)
        {
            const uint32_t letter = Load16(in + i * 2);
            Store16(out + i * 2, letter);
            if (letter == 0)
                break;
        }
    };
    CopyWide(shortCopy, name);
    Store16(shortCopy + 30, 0);
    // Over a copy, so that nothing old stays behind the end
    Call(ctx, base, memory_fill, name, 0u, 32u);
    CopyWide(name, shortCopy);
    Store16(name + 30, 0);
    const auto Clean = [&](uint32_t text, uint32_t copy, uint32_t size) {
        Call(ctx, base, csstrncpy, copy, text, size);
        Store8(copy + size - 1, 0);
        Call(ctx, base, memory_fill, text, 0u, size);
        Call(ctx, base, csstrncpy, text, copy, size);
        Store8(text + size - 1, 0);
    };
    // The same for the two texts with small letters
    Clean(description, longCopy, kDescriptionSize);
    Clean(maker, shortCopy, kMakerSize);
    Store64(names, 0);
    Store16(settings + 424, Load16(settings + 424) & 0xFFFE);
    return ctx.r3.u32;
})
