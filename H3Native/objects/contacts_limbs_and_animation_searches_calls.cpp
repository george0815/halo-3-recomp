// Contacts in the physics: which bodies touch where, with which materials and which parts. Also a list of kept things that remembers what was used
// last, looking whether a place is inside of the level, bones that reach for a point, melee attacks, and walking through lists of animations.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(820DBDC8, object_animation_has_playback_flag);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(820EF7D8, contact_get_material);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82104E90, havok_body_get_property_2004);
H3_GAME_FUNCTION(821050D0, contact_note_fill);
H3_GAME_FUNCTION(82106A50, body_add_contact);
H3_GAME_FUNCTION(8210B140, model_nodes_transform_below);
H3_GAME_FUNCTION(8219E430, limb_reach);
H3_GAME_FUNCTION(822FC468, animation_graph_find_mode_class);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    // Shapes in the physics can consist of others: {type, .., +4 which part, .., +12 the whole that it belongs to, +16 where the body begins
    // from here, .., +24 (byte) 1: it belongs to a body}
    constexpr uint32_t kIsNoPart = 0xCABCABB0;  // a mark at +8 of a type: from there on, wholes are no longer what we look for
    constexpr uint32_t kBodySize = 144, kPartSize = 72, kContactSize = 68, kPointSize = 48;

    // The body to which a shape belongs, or 0
    uint32_t BodyOfWhole(uint32_t whole) { return Load8(whole + 24) == 1 ? whole + uint32_t(int32_t(int8_t(Load8(whole + 16)))) : 0; }

    // Which part of its whole a shape is, or -1
    uint32_t PartOfShape(uint32_t shape)
    {
        uint32_t part = shape;
        for (uint32_t whole = Load32(part + 12); whole != 0; whole = Load32(part + 12))
        {
            if (Load32(Load32(whole) + 8) == kIsNoPart)
                break;
            part = whole;
        }
        return Load32(part + 12) != 0 ? Load32(part + 4) : kNone;
    }

    // Asks an object of the physics for the data of one of its contacts
    uint32_t PointOfContact(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t contact)
    {
        return CallMethod(ctx, base, manager, 40, contact);
    }
}

// Begins a new round in a list of kept things that remembers for each one when it was used last. The numbers of the rounds must never become too
// big, so sometimes all are made small again.
//   In:  r3 list {.., +68 number of the round, .., +80 eight numbers, +112 table of the things {.., +20 last used in round, ..}, .., +124 lock}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82101518, used_list_begin_round, {
    constexpr uint32_t kLastRound = 0x7FFFFFFF, kKeptRounds = 256;
    const uint32_t cache = ctx.r3.u32, lock = Load32(cache + 124);
    GuestFrame frame(ctx, base, 64);
    // Some lists are used by several threads
    if (lock != kNone)
        Call(ctx, base, lock_take, lock);
    if (const uint32_t round = Load32(cache + 68); round != kLastRound)
        Store32(cache + 68, round + 1);
    else
    {
        const uint32_t thingAt = frame.Address(0), search = frame.Address(4);
        const auto NextThing = [&] {
            const uint32_t thing = Call(ctx, base, data_iterator_next, search);
            Store32(thingAt, thing);
            return thing;
        };
        BeginTableSearch(search, Load32(cache + 112));
        // Too big: the last 256 rounds become 1 to 256, whatever is older becomes 0
        Store32(cache + 68, kKeptRounds + 1);
        while (const uint32_t thing = NextThing())
        {
            const uint32_t age = kLastRound - Load32(thing + 20);
            Store32(thing + 20, age > kKeptRounds ? 0 : kKeptRounds - age);
        }
    }
    // (What these eight are isn't known; they begin at the largest number)
    for (uint32_t i = 0; i < 8; ++i)
        Store32(cache + 80 + i * 4, kLastRound);
    return Call(ctx, base, lock_release, lock);
})

// Brings the known contacts of an object up to date with the points where two bodies touch now.
//   In:  r3 contacts of a part {list, +4 how many}; r4 what the physics tells {shape, +4 the other one, +8 body, +12 points, .., +1040 manager}
//        r5, r7, r8 and r9 which contact it has to be; r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82104F30, object_update_contacts, {
    const uint32_t contacts = ctx.r3.u32, event = ctx.r4.u32, passedOn = ctx.r6.u32, otherObject = ctx.r7.u32;
    const int32_t otherMaterial = ctx.r5.s32, part = ctx.r8.s32, otherPart = ctx.r9.s32;
    GuestFrame frame(ctx, base, 128);
    // The points stand behind a head of 16 bytes; the first word tells where they end
    const auto PointCount = [&] {
        const uint32_t points = Load32(event + 12);
        return int32_t(Load32(points) - points - 16) / int32_t(kPointSize);
    };
    for (int32_t i = 0; i < PointCount(); ++i)
    {
        // Each point: is there a contact for it already?
        const uint32_t point = Load32(event + 12) + 16 + uint32_t(i) * kPointSize;
        for (int32_t k = 0; k < int32_t(Load32(contacts + 4)); ++k)
        {
            const uint32_t contact = Load32(contacts) + uint32_t(k) * kContactSize;
            const bool isTheOne = Load16(contact + 60) == (Load32(point + 32) & 0xFFFF) && int8_t(Load8(contact + 67)) == otherMaterial &&
                                  Load32(contact + 16) == otherObject && part == int8_t(Load8(contact + 65)) &&
                                  otherPart == int8_t(Load8(contact + 66));
            if (!isTheOne)
                continue;
            const uint32_t shape = Load32(event), body = BodyOfWhole(shape);
            if (body == 0)
                continue;
            const bool isTurnedAround = Load32(event + 8) != body;
            const uint32_t otherType = isTurnedAround ? Load32(shape) : Load32(Load32(event + 4)), manager = Load32(event + 1040);
            // Where it is, and how strongly both press on each other, may have changed
            Store32(frame.Address(4), uint32_t(part));
            Call(ctx, base, contact_note_fill, contact, 0u, point, point + 16, manager, otherType, isTurnedAround ? 1u : 0u, passedOn);
        }
    }
    return ctx.r3.u32;
})

// Notes a new contact at the object to which a body belongs: with whom, at which parts, with which materials, how rough and how bouncy both are.
//   In:  r4 (bool) the bodies are in the other order; r5 the manager of the contacts; r6 contact; r7 and r8 both shapes; r9 body; r10 the other body
//        the ninth value: the other shape as the physics gives it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82106280, physics_contact_add, {
    constexpr uint32_t kNotesNothing = 0x8, kSpecialShape = 30;  // a bit of a part, a kind of shape
    const uint32_t isTurnedAround = ctx.r4.u32, manager = ctx.r5.u32, contact = ctx.r6.u32, shape = ctx.r7.u32, otherShape = ctx.r8.u32;
    const uint32_t body = ctx.r9.u32, otherBody = ctx.r10.u32, otherAt = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 240);
    ppc::FlushModeOff flushModeOff(ctx);
    // Which objects are they? The other one can also be the ground, which has none
    const uint32_t objectBody = Call(ctx, base, havok_body_get_object, body), otherObjectBody = Call(ctx, base, havok_body_get_object,
        otherBody);
    const uint32_t otherProperty = Call(ctx, base, havok_body_get_property_2004, otherBody);
    const uint32_t bodies = Load32(Load32(kPhysicsBodies) + 68), bodyData = bodies + (objectBody & 0xFFFF) * kBodySize;
    const uint32_t bodyPart = Call(ctx, base, havok_body_get_index, body);
    if ((Load8(Load32(bodyData + 32) + bodyPart * kPartSize + 68)
 & kNotesNothing) != 0 || (otherProperty == kNone && otherObjectBody == kNone))
        return ctx.r3.u32;
    uint32_t otherObject = kNone;
    if (otherObjectBody != kNone)
        if (const uint32_t otherData = bodies + (otherObjectBody & 0xFFFF) * kBodySize; otherData != 0)
            otherObject = Load32(otherData + 8);

    // The material, how rough and how bouncy: for both shapes
    const uint32_t materials = frame.Address(48), handleAt = frame.Address(56), shapes = frame.Address(64);
    const uint32_t roughness = frame.Address(80), bounciness = frame.Address(88);
    const uint32_t noMaterial = Load16(kUsualMaterial);
    Store16(materials + 2, noMaterial);
    Store16(materials, noMaterial);
    const uint32_t point = PointOfContact(ctx, base, manager, contact);
    const uint32_t parts[] = {PartOfShape(shape), PartOfShape(otherShape)}, materialAt[] = {materials + 2, materials};
    Store32(shapes, shape);
    Store32(shapes + 4, otherShape);
    Store32(shapes + 8, parts[0]);
    Store32(shapes + 12, parts[1]);
    Store32(handleAt, materialAt[0]);
    Store32(handleAt + 4, materialAt[1]);
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t at = i * 4, first = Load32(shapes + at);
        uint32_t whole = first;
        while (Load32(whole + 12) != 0)
            whole = Load32(whole + 12);
        const uint32_t type = Load32(first), part = Load32(shapes + 8 + at), materialTo = Load32(handleAt + at);
        Call(ctx, base, contact_get_material, type, BodyOfWhole(whole), point, part, roughness + at, bounciness + at, materialTo);
    }

    // For both together the mean that is made by multiplying
    const uint32_t otherType = Load32(otherAt);
    const double together = Single(std::sqrt(Single(Real(roughness) * Real(roughness + 4))));
    const double bounce = Single(std::sqrt(Single(Real(bounciness) * Real(bounciness + 4))));
    const bool isSpecial = Load32(otherType + 12) == kSpecialShape;
    const uint32_t specialPart = isSpecial ? Load8(otherType + 30) : 0, specialOwner = isSpecial ? Load32(otherType + 20) : kNone;

    // Values nine, ten, thirteen and fourteen go on the stack; eleven and twelve are the fractions
    Store32(frame.Address(12), otherBody);
    Store32(frame.Address(4), body);
    Store16(frame.Address(46), Load16(materials));
    Store16(frame.Address(38), Load16(materials + 2));
    ctx.f1.f64 = together;
    ctx.f2.f64 = bounce;
    const uint32_t added = Call(ctx, base, body_add_contact, shapes, bodyData, contact, otherProperty, PartOfShape(otherShape),
        specialOwner, otherObject, specialPart);
    const uint32_t handle = Load32(added);  // {part, contact of this part}
    Store32(handleAt, handle);
    // There was no room for it
    if (handle >> 16 == 0xFFFF)
        return ctx.r3.u32;
    const uint32_t newPart = Call(ctx, base, havok_body_get_index, body);
    const uint32_t list = Load32(Load32(bodyData + 32) + uint32_t(int32_t(int16_t(handle >> 16))) * kPartSize);
    const uint32_t pointNow = PointOfContact(ctx, base, manager, contact);
    Store32(frame.Address(4), newPart);
    return Call(ctx, base, contact_note_fill, list + uint32_t(int32_t(int16_t(handle))) * kContactSize, 0u, pointNow, pointNow + 16,
        manager, Load32(otherAt), isTurnedAround, objectBody);
})

// Tells whether an object that moves to its new place stays inside of the level. If it passes through a wall, it gets the place there.
//   In:  r3 object; r4 old place; r5 passed on
//   Out: r3 (bool) it is inside
// (name unconfirmed)
H3_REPLACE_INT(821077C0, object_stays_in_level, {
    constexpr uint32_t kAlsoThis = 0x20000, kOutside = 0xFF;  // .., no part of the level
    const uint32_t object = ctx.r3.u32, oldPlace = ctx.r4.u32, alsoExcept = ctx.r5.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 144);
    // From the old place to the new one
    const uint32_t hit = frame.Address(16), hitPlace = hit + 8, hitCluster = hit + 24;
    const uint64_t flags = uint64_t(Load32(kLineTestLevelOnly) | kAlsoThis) << 32 | Load32(kLineTestLevelOnly + 4);
    Store64(frame.Address(0), flags);
    Store16(hit + 32, 0xFFFF);
    const bool hits = True(Call(ctx, base, collision_test_between, h3::native::Whole{flags}, oldPlace, data + 84, object, alsoExcept, hit));
    // Nothing in between, and the new place is in a known room
    if (!hits && Load8(data + 28) != kOutside)
        return 1;
    // Not even the wall is inside
    if (Load8(hitCluster) == kOutside)
        return 0;
    Call(ctx, base, object_move_and_tell, object, hitPlace, 0u, 0u, hitCluster, 0u);
    return 1;
})

// Bends an arm or a leg so that its last bone reaches a target, for example the left hand that holds a weapon. The two bones above are turned, and
// all bones below follow.
//   In:  r3 model (tag); r4 bone; r5 matrix from which and r6 matrix to which the bone goes; r8 passed on; r9 matrices of all bones; f1 how far, 0 to
//        1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210AC98, model_bend_limb_to_target, {
    constexpr uint32_t kBoneSize = 96, kMatrixSize = 52, kPlaceInMatrix = 40;
    const uint32_t bone = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32, matrices = ctx.r9.u32;
    const double part = ctx.f1.f64;
    const uint32_t model = TagData(ctx.r3.u32), bones = Load32(model + 52);
    const auto ParentOf = [&](uint32_t which) { return uint32_t(int32_t(Short(bones + which * kBoneSize + 4))); };
    GuestFrame frame(ctx, base, 256);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t middle = ParentOf(bone);
    // The two bones above it, in an arm the lower and the upper one
    if (middle == kNone)
        return ctx.r3.u32;
    const uint32_t upper = ParentOf(middle);
    if (upper == kNone)
        return ctx.r3.u32;
    const uint32_t target = frame.Address(0), change = frame.Address(64), inverse = frame.Address(128);
    Call(ctx, base, matrix4x3_inverse, from, change);
    Call(ctx, base, matrix4x3_multiply, to, change, target);
    const uint32_t matrix = matrices + bone * kMatrixSize;
    Call(ctx, base, matrix4x3_inverse, matrix, inverse);
    if (const double one = Real(kOne); !(std::fabs(Single(part - one)) < Real(kAlmostNothing)))
    {
        // Not all of the way: a place between both
        const double rest = Single(one - part);
        for (uint32_t i = kPlaceInMatrix; i < kMatrixSize; i += 4)
            StoreFloat(target + i, Single(Real(matrix + i) * rest + Single(Real(target + i) * part)));
    }
    uint32_t upperMatrix = matrices + upper * kMatrixSize;
    if (upper == 0)
    {
        // The first bone carries the whole body and must stay as it is, so only a copy is turned
        Call(ctx, base, memory_copy, change, matrices, kMatrixSize);
        upperMatrix = change;
    }
    // Turn both, then take along what hangs on the last one
    Call(ctx, base, limb_reach, target, upperMatrix, matrices + middle * kMatrixSize, matrix);
    Call(ctx, base, matrix4x3_multiply, matrix, inverse, change);
    return Call(ctx, base, model_nodes_transform_below, model, change, bone, 0u, matrices);
})

// Tells whether a creature's body is moved by its animation in a way that needs special care: a melee attack, or an animation that carries it along.
//   In:  r3 creature
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(8210E5F0, unit_animation_leads_body, {
    // The game's own names of the animations
    constexpr uint32_t kDefault = kNone, kMelee[] = {4,   5,   6,   7,   8,   9,   10,   // chamber_1 and _2, fire_1 and _2, charged_1 and _2, melee
                                                     70,  78,                            // melee_airborne, leap_melee
                                                     119, 120, 121, 122, 123,            // melee_1sthit to melee_3rdhit
                                                     588, 589, 590, 591,                 // melee_lunge ..
                                                     599, 600, 601, 604, 605,            // melee_back, _left, _right, _dash, _dash_airborne
                                                     637, 638, 639, 640,                 // melee_strike_1 to _4
                                                     664, 713, 736};                     // melee_off_hand, melee_flurry, melee_tackle
    constexpr uint32_t kOthers[] = {72, 73, 74, 76, 77,  // resurrect_front, resurrect_back, melee_continuous, leap_start, leap_airborne
                                    79, 80, 85,          // airborne_dead, landing_dead, exit
                                    92, 93, 94, 95,      // flying_front, _back, _left, _right
                                    148, 182};           // h_ping, user_animation
    constexpr uint32_t kKindSize = 300;
    constexpr uint32_t kStopsIt = 3, kCarriesBody = 7;  // what an animation can say of itself
    const uint32_t creature = ctx.r3.u32, data = Data(ctx, creature), animation = data + uint32_t(Short(data + 336));
    GuestFrame frame(ctx, base, 32);
    const auto IsOneOf = [](const auto& list, uint32_t name) {
        for (const uint32_t one : list)
            if (one == name)
                return true;
        return false;
    };

    // What the second layer of animations plays; where it stands depends on the kind of creature
    const uint32_t kind = Load32(animation + 116), kindData = kind > 2 ? 0 : kMixingBoards + kind * kKindSize;
    const uint32_t action = Load32(Load32(kindData + 28) + animation + 180);
    bool leads = action == kDefault || IsOneOf(kMelee, action);

    const uint32_t movement = Load32(animation + 144);
    if (True(Call(ctx, base, object_is_in_boarding_mode, creature)) || IsOneOf(kOthers, movement))
        leads = false;
    else if (movement == names::kExitAndDetach)
        leads = true;
    if (True(Call(ctx, base, object_animation_has_playback_flag, creature, kStopsIt)))
        leads = false;
    if (True(Call(ctx, base, object_animation_has_playback_flag, creature, kCarriesBody)))
        leads = true;
    return leads ? 1 : 0;
})

// Goes to the next animation of a list that fits a weapon. First those for exactly this class and weapon come, then those for any weapon, then for
// any class, and at last those for all.
//   In:  r3 list of animations (tag); r4 the search {animation, +4 more of it, +8 which entry, +10 how exactly it fits, +12 class, +16 weapon}
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(8210F950, animation_search_next, {
    constexpr uint32_t kClassSize = 40, kWeaponSize = 28;
    constexpr int32_t kLevels = 4;
    enum : uint32_t { kExact, kAnyWeapon, kAnyClass, kAnything };
    const uint32_t graph = ctx.r3.u32, search = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Find = [&](uint32_t whichClass, uint32_t weapon) -> uint32_t {
        const uint32_t found = Call(ctx, base, animation_table_find, graph + 92, whichClass, kClassSize);
        return found == 0 ? 0 : Call(ctx, base, animation_table_find, found + 4, weapon, kWeaponSize);
    };
    const auto FindForLevel = [&](uint32_t level) -> uint32_t {
        switch (level)
        {
        case kExact:
            return Find(Load32(search + 12), Load32(search + 16));
        case kAnyWeapon:
            return Find(Load32(search + 12), names::kAny);
        case kAnyClass:
            return Find(names::kAny, Load32(search + 16));
        case kAnything:
            return Call(ctx, base, animation_graph_find_mode_class, graph, names::kAny, names::kAny);
        default:
            return 0;
        }
    };
    // Go on behind the last one
    int32_t entry = Short(search + 8) + 1;
    for (;;)
    {
        // The next level that has any entries {.., +16 how many, +20 entries}
        uint32_t list = 0;
        while (list == 0 && Short(search + 10) < kLevels)
        {
            const int32_t level = Short(search + 10);
            list = FindForLevel(uint32_t(level));
            if (list != 0)
                break;
            entry = 0;
            Store16(search + 10, uint32_t(level) + 1);
        }
        if (list == 0)
            return 0;
        // One more in this list
        if (entry < int32_t(Load32(list + 16)))
        {
            const uint32_t found = Load32(list + 20) + uint32_t(entry) * 8;
            Store32(search, Load32(found));
            const uint32_t more = Load32(found + 4);
            Store16(search + 8, uint32_t(entry));
            Store32(search + 4, more);
            return 1;
        }
        // This list is at its end
        Store16(search + 10, Load16(search + 10) + 1);
    }
})
