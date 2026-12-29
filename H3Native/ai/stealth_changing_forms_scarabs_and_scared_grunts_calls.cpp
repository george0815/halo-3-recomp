// Functions for guardians that rush, for hidden attackers, for flood actors that change their form, for scarabs, and for grunts that an
// elite scares.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "ai/what_actors_know.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/character_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820CB4A8, behavior_search_wants);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82505260, ranged_record_initialize);
H3_GAME_FUNCTION(825052D0, ai_find_nearby_actor);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(8250B6E8, actor_may_change_form);
H3_GAME_FUNCTION(8250C430, actor_find_place_and_go);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82536BA0, actor_find_place_to_search);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);
H3_GAME_FUNCTION(82558DB0, joint_invite_actor);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(825722D0, actor_perceived_target_priority_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::ai::knowledge;
    using namespace h3::native::objects::call_helpers;
    namespace characters = h3::native::characters;  // the kinds of characters
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kLooksThere = 0x82022160;  // 0.8660254: how well two directions must fit
    constexpr uint32_t kNearDistance = 0x82022BBC;  // 15.0: a short distance, or some seconds
    constexpr uint32_t kFive = 0x82024264;  // 5.0: a distance, or seconds
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kMostTurtleSeconds = 0x82024440;  // 9.0: how long it stays closed at most
    constexpr uint32_t kWishedDistance = 0x82026480;  // 8.0: the distance that is liked best
    constexpr uint32_t kFarPlace = 0x82026484;  // 1.5: a place farther than this is reached in another form
    constexpr uint32_t kSearchSeconds = 0x8202A318;  // 40.0: how long it searches if the character names no time
    constexpr uint32_t kLongestWay = 0x82033B90;  // 50.0: the longest way
    constexpr uint32_t kNearPlace = 0x820397E8;  // 7.0: a place nearer than this is reached as it is
    constexpr uint32_t kLooksAtOther = 0x82058970;  // how well two directions must fit
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing

    // The forms of a flood creature that can change: it shoots, it is slow and strong, or it is fast and hides
    enum Form : uint32_t { kShoots = 0, kTank = 1, kSneaks = 2 };
    constexpr uint32_t kWantedForm = 1168;  // in an actor (2 bytes): the form that it will take

    bool CanChangeForm(uint32_t actor)
    {
        constexpr uint32_t kChangingKinds = 1 << characters::kPureFormStealth | 1 << characters::kPureFormTank | 1 << characters::kPureFormRanged;
        return (ShiftBit(SignedShort(actor + 4)) & kChangingKinds) != 0;
    }

    // While a shooting form is closed up like a turtle, its actor remembers this
    constexpr uint32_t kIsClosedUp = 19, kNotes = 816, kNotePlaces = 776;
    bool IsClosedUp(uint32_t actor) { return (Load32(actor + kNotes) >> kIsClosedUp & 1) != 0; }

    // The choice of a place where to go: {(2 bytes) why, .., +112 how many places to keep away from, +116 those, 20 bytes each, ..}
    constexpr uint32_t kChoiceSize = 5924;

    // Begins the description of a destination: all of it 0. (The original clears the second half twice)
    void ClearDestination(PPCContext& ctx, uint8_t* base, uint32_t destination)
    {
        Call(ctx, base, memory_fill, destination + 56, 0u, 48u);
        SetToZero(destination, 104);
    }

    // Two that do something together: {.., +144 the grunt, +148 the elite, +152 (byte) 1 when the elite has made its gesture}
    constexpr uint32_t kGrunt = 144, kElite = 148, kGestureIsMade = 152;
    uint32_t Joint(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kJointStates, handle, 204); }
}

// Chooses where a guardian rushes: away from where it is and from its enemy.
//   In:  r3 actorHandle: the actor
//        r4 stateHandle: the behavior's state: {.., +36 1 = a place is chosen}
//   Out: r3 = 1
H3_REPLACE_INT(825718D8, behavior_guardian_surge_decide, {
    const uint32_t actorHandle = ctx.r3.u32, stateHandle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6160);
    constexpr uint32_t kGuardians = 336, kParent = 16, kIsChosen = 36;
    constexpr uint32_t kAvoidCount = 112, kAvoided = 116, kAvoidedSize = 20, kSurges = 0x2000000;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 60) == 0 || Load8(stateHandle + kIsChosen) != 0)
        return 1;
    // How far away from here, and how far from the enemy? If the character has no numbers for it, the one that it was made from may have them
    double fromHere = Real(kFive), fromEnemy = Real(kThree);
    for (uint32_t character = Load32(actor + 92); character != kNone; character = Load32(TagData(character) + kParent))
    {
        const uint32_t definition = TagData(character);
        if (int32_t(Load32(definition + kGuardians)) <= 0)
            continue;
        const uint32_t guardian = Load32(definition + kGuardians + 4);
        if (guardian == 0)
            break;
        if (Real(guardian + 16) > Real(kZero))
            fromHere = Real(guardian + 16);
        if (Real(guardian + 20) > Real(kZero))
            fromEnemy = Real(guardian + 20);
        break;
    }
    const uint32_t isNew = frame.Address(0), numberAt = frame.Address(4), memoryAt = frame.Address(8), way = frame.Address(16),
        choice = frame.Address(160);
    // Now describe the place: anywhere but near these two
    Call(ctx, base, memory_fill, choice, 0u, kChoiceSize);
    // A place to keep away from: {(byte) 1, +4 how far, +8 the place}
    const auto KeepAway = [&](uint32_t place, double distance) {
        const uint32_t entry = choice + kAvoided + Load32(choice + kAvoidCount) * kAvoidedSize;
        Store8(entry, 1);
        Copy(entry + 8, place, 12);
        StoreFloat(entry + 4, distance);
        Store32(choice + kAvoidCount, Load32(choice + kAvoidCount) + 1);
    };
    const uint32_t enemy = Load32(actor + kEnemyKnown);
    Store16(choice, 0);
    Store8(choice + 87, 1);
    KeepAway(actor + 856, fromHere);
    if (enemy != kNone)
        KeepAway(Call(ctx, base, prop_reference_get_state, enemy) + 4, fromEnemy);
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(memoryAt, memory);
    const uint32_t place = Call(ctx, base, actor_choose_position, actorHandle, choice, way, numberAt, memory, isNew);
    Call(ctx, base, shared_buffer_release, memoryAt);
    // Go there
    if (place != Load32(kNothing))
    {
        Call(ctx, base, actor_set_firing_position, actorHandle, place, way, Load32(numberAt), 0u, 0u);
        Copy(actor + 2564, Load32(way), 16);
        Store32(actor + 1720, Load32(actor + 1720) | kSurges);
    }
    // Chosen once for each surge, even if there was no place
    Store8(stateHandle + kIsChosen, 1);
    return 1;
})

// Lets a flood actor take its fast form to search for its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(82572190, impulse_search_morph, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Does it want to search at all, may it change, and isn't it in that form already?
    if (int16_t(Call(ctx, base, behavior_search_wants, actorHandle)) <= 0 || !True(Call(ctx, base, actor_may_change_form, actorHandle, 0u,
        uint32_t(kSneaks))) ||
        Call(ctx, base, actor_get_morph_form, actorHandle) == kSneaks)
        return kNone;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Not while its body reacts to a hit
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return kNone;
    const uint32_t enemy = Load32(actor + kEnemyKnown), view = OwnView(ctx, Known(ctx, enemy));
    // It hasn't seen them again since the time that it remembers (probably that of its last search; not certain)
    if (Load8(actor + 1164) != 0 && int32_t(Load32(view + 16)) <= int32_t(Load32(actor + 1152)))
        return kNone;
    Store8(actor + 1445, 1);
    if (True(Call(ctx, base, actor_find_place_to_search, actorHandle, enemy)))
        Call(ctx, base, actor_change_form, actorHandle, uint32_t(kSneaks), 0u, 0u);
    else
        // There is none: it gives the enemy up
        Call(ctx, base, actor_prop_acknowledge, actorHandle, Load32(actor + kEnemyKnown), 3u);
    return kNone;
})

// Tells how much an actor wants to follow its enemy hidden.
//   In:  r3 actorHandle: the actor
//   Out: r3 = how much
H3_REPLACE_INT(82572350, behavior_stealth_stalk_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    return Call(ctx, base, actor_perceived_target_priority_get, actorHandle);
})

// Begins to follow the enemy hidden.
//   In:  r3 actorHandle: the actor
//        r4 stateHandle: the behavior's state: {.., +36 in which direction the enemy looks, .., +48, +50}
//   Out: r3 = 1 if it wants that
H3_REPLACE_INT(82572358, behavior_stealth_stalk_begin, {
    const uint32_t actorHandle = ctx.r3.u32, stateHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (int16_t(Call(ctx, base, actor_perceived_target_priority_get, actorHandle)) <= 0)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Call(ctx, base, prop_reference_get_state, Load32(actor + kEnemyKnown));
    ForgetDestination(ctx, base, actor);
    Store8(stateHandle + 48, 0);
    Store16(stateHandle + 50, 0);
    // Remember in which direction the enemy looks now
    Copy(stateHandle + 36, enemy + 40, 12);
    return 1;
})

// Tells how much an actor wants to withdraw after it attacked from hiding.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if the enemy is near, otherwise 0
H3_REPLACE_INT(82572AA0, behavior_stealth_charge_recover_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + 1196);
    if (knownHandle == kNone)
        return 0;
    if (!(Real(TlsElement(ctx, kProps, knownHandle, 60) + 52) < Real(kThree)))
        return 0;
    return 3;
})

// Tells whether an actor still withdraws.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, -1 if it is there
H3_REPLACE_INT(82572B00, behavior_stealth_charge_recover_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    return (((SignedShort(Actor(ctx, actorHandle) + 1828) - 2) == 0 ? 1u : 0u)) - 2;
})

// Begins to withdraw; notes in which direction the enemy looks.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the direction}
//   Out: r3 = 1
H3_REPLACE_INT(82572B38, behavior_stealth_charge_recover_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUnits = 1 << 0 | 1 << 1 | 1 << 12, kLooks = 424;  // kinds of objects: living beings, vehicles and creatures
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    const uint32_t enemy = Load32(Known(ctx, Load32(actor + kEnemyKnown)) + kObject);
    // Somebody can look in another direction than the body points; things can't
    if ((ShiftBit(Load8(ObjectEntry(ctx, enemy) + 3)) & kUnits) != 0)
        Copy(state + 36, Data(ctx, enemy) + kLooks, 12);
    else
        Call(ctx, base, object_get_orientation, enemy, state + 36, frame.Address(0));
    return 1;
})

// Chooses the place to which an actor withdraws, not where the enemy looks.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the direction}
//   Out: r3 = 1
H3_REPLACE_INT(82572C20, behavior_stealth_charge_recover_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6144);
    constexpr uint32_t kHasWay = 1836, kHowFar = 1828, kOnTheWay = 1, kForHiding = 7;
    const uint32_t actor = Actor(ctx, actorHandle);
    // It is on its way already, or it can't go now
    if ((Load8(actor + kHasWay) != 0 && Load16(actor + kHowFar) == kOnTheWay) || Load32(actor + 20) == kNone || Load8(actor + 60) == 0)
        return 1;
    const uint32_t isNew = frame.Address(0), memoryAt = frame.Address(4), numberAt = frame.Address(8), way = frame.Address(16),
        choice = frame.Address(160);
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(memoryAt, memory);
    // What to look for: {(2 bytes) why, .., +8 the shortest distance, +12 the best one, +16 the longest one, .., +28 the longest way, ..,
    // +1900 (byte) 1 = not in a direction, .., +1904 that direction}
    Call(ctx, base, memory_fill, choice, 0u, kChoiceSize);
    Store8(choice + 92, 1);
    Store8(choice + 85, 1);
    Store8(choice + 1900, 1);
    StoreFloat(choice + 8, Real(kFive));
    StoreFloat(choice + 12, Real(kWishedDistance));
    StoreFloat(choice + 16, Real(kNearDistance));
    StoreFloat(choice + 28, Real(kLongestWay));
    // The direction in which the enemy looks
    Copy(choice + 1904, state + 36, 12);
    Store16(choice, kForHiding);
    Store8(choice + 1901, 0);
    const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actorHandle, choice, way, numberAt, memory, isNew);
    if (place != Load32(kNothing))
        Call(ctx, base, actor_set_firing_position, actorHandle, place, way, Load32(numberAt), Load8(isNew) == 0 ? 0 : memory, 1u);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return 1;
})

// What an actor does each moment while it withdraws: it looks at its enemy.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82572DD0, behavior_stealth_charge_recover_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    LookAt(actor, wishes::kAims, wishes::kWayAhead);
    return ctx.r3.u32;
})

// Tells whether an actor still changes into the form that shoots.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(825730C8, behavior_ranged_morph_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (!CanChangeForm(actor) || Call(ctx, base, character_get_morph_form, Load32(actor + 92)) != kShoots)
        return behaviors::kIsOver;
    // It has the form when nothing more is wanted
    return Load16(actor + kWantedForm) == 0xFFFF ? behaviors::kIsOver : behaviors::kGoOn;
})

// Looks for a place to change the form. A far one is reached in the fast form.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82573158, behavior_ranged_morph_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t isThere = frame.Address(0), leavesGround = frame.Address(1), lengthAt = frame.Address(4);
    Store8(isThere, 0);
    Store8(leavesGround, 0);
    const uint32_t actor = Actor(ctx, actorHandle), wantedForm = SignedShort(actor + kWantedForm);
    if (wantedForm != kSneaks)
    {
        // First to a good place
        if (Load8(actor + 60) == 0)
            return 1;
        const uint32_t hasPlace = Call(ctx, base, actor_find_place_and_go, actorHandle, wantedForm, isThere, leavesGround, lengthAt, 1u, 1u);
        if (Load8(isThere) == 0)
        {
            if (!True(hasPlace) || (wantedForm != kShoots && wantedForm != kTank))
                return 1;
            // The strong form is slow and can't climb, the shooting one can hardly walk
            const double length = Real(lengthAt);
            const bool isTooFar = wantedForm == kTank ? Load8(leavesGround) != 0 || length > Real(kNearPlace) : length > Real(kFarPlace);
            if (isTooFar)
            {
                Call(ctx, base, actor_change_form, actorHandle, uint32_t(kSneaks), 0u, 0u);
                return 1;
            }
        }
    }
    Call(ctx, base, actor_change_form, actorHandle, wantedForm, uint32_t(Load8(actor + 1166)), 1u);
    return 1;
})

// Begins to close itself up; others near it do the same a little later.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(825734E0, behavior_ranged_turtle_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kImportance = 3, kWaits = 1172;
    const uint32_t actor = Actor(ctx, actorHandle), form = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
    if (IsClosedUp(actor))
        return 1;
    // How long it stays closed, and how far around it the others are told: from its tag, if there is something above 0
    const auto Choose = [&](uint32_t offset, double usual) { return form != 0 && Real(form + offset) > Real(kZero) ? Real(form + offset) : usual; };
    const double radius = Choose(216, Real(kFive)), least = Choose(208, Real(kFive)), most = Choose(212, Real(kMostTurtleSeconds));
    const double range = Single(most - least);
    const auto CloseUp = [&](uint32_t which, double chance) {
        Call(ctx, base, actor_key_slot_set, which, kIsClosedUp, Signed16(Ticks(ctx, Single(chance * range + least))), kImportance);
    };
    CloseUp(actorHandle, Random(ctx));
    // Tell the others of its kind
    const uint32_t search = frame.Address(48);
    ctx.f1.f64 = radius;
    Call(ctx, base, ranged_record_initialize, search, actor + 856, 0u, uint32_t(Load16(actor + 32)), 0u);
    for (uint32_t other = Call(ctx, base, ai_find_nearby_actor, search); other != 0; other = Call(ctx, base, ai_find_nearby_actor, search))
    {
        if (Load16(other + 4) != Load16(actor + 4) || actor == other)
            continue;
        if (!IsClosedUp(Actor(ctx, Load32(search + 72))))
        {
            // The farther away it is, the later it closes: up to one second
            const double x = Single(Real(actor + 856) - Real(other + 856)), y = Single(Real(actor + 860) - Real(other + 860));
            const double z = Single(Real(actor + 864) - Real(other + 864));
            const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
            Store16(other + kWaits, Ticks(ctx, Single(distance / radius)));
        }
        const double chance = Random(ctx);
        CloseUp(Load32(search + 72), chance);
    }
    return 1;
})

// Tells whether an actor stays closed up; it opens when its enemy is near.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82573790, behavior_ranged_turtle_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kNotePlaceCount = 5, kAbortDistance = 220;
    const uint32_t actor = Actor(ctx, actorHandle), form = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
    // The time is over
    if (!IsClosedUp(actor))
        return behaviors::kIsOver;
    const uint32_t enemy = Load32(actor + kEnemyKnown);
    if (form == 0 || enemy == kNone || !(Real(Known(ctx, enemy) + kDistance) < Real(form + kAbortDistance)))
        return behaviors::kGoOn;
    // The enemy is near: open, and forget the note
    for (uint32_t i = 0; i < kNotePlaceCount; ++i)
        if (const uint32_t note = actor + kNotePlaces + i * 8; Load32(note) == kIsClosedUp)
        {
            Store32(actor + kNotes, Load32(actor + kNotes) & ~ShiftBit(kIsClosedUp));
            Store32(note, kNone);
            break;
        }
    return behaviors::kIsOver;
})

// What an actor does each moment while it is closed up: it crouches.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82573890, behavior_ranged_turtle_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store8(Actor(ctx, actorHandle) + 1628, 1);
    return ctx.r3.u32;
})

// Tells how much a flood actor that shoots wants to go after an enemy that hides.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(825738B8, behavior_ranged_uncover_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHowSure = 28, kWantsIt = 3;
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + kEnemyKnown);
    if (enemy == kNone || !True(Call(ctx, base, actor_may_change_form, actorHandle, 0u, uint32_t(kSneaks))) ||
        Call(ctx, base, actor_get_morph_form, actorHandle) == kSneaks)
        return 0;
    // Not while its body reacts to a hit
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return 0;
    // It must have seen the enemy itself, and have lost them
    const uint32_t known = Known(ctx, enemy);
    return OwnView(ctx, known) != 0 && Byte(known + kHowSure) >= 3 ? kWantsIt : 0;
})

// Tells whether an actor still changes into the strong form.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82573B18, behavior_tank_morph_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (!CanChangeForm(actor) || Call(ctx, base, character_get_morph_form, Load32(actor + 92)) != kTank)
        return behaviors::kIsOver;
    // It has the form when nothing more is wanted
    return Load16(actor + kWantedForm) == 0xFFFF ? behaviors::kIsOver : behaviors::kGoOn;
})

// Looks for a place to change the form. A far one is reached in the fast form.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82573BA8, behavior_tank_morph_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t leavesGround = frame.Address(0), isThere = frame.Address(1), lengthAt = frame.Address(4);
    Store8(isThere, 0);
    Store8(leavesGround, 0);
    const uint32_t actor = Actor(ctx, actorHandle), wantedForm = SignedShort(actor + kWantedForm);
    if (wantedForm != kSneaks)
    {
        // It can't go anywhere now
        if (Load8(actor + 60) == 0)
            return 1;
        const uint32_t hasPlace = Call(ctx, base, actor_find_place_and_go, actorHandle, wantedForm, isThere, leavesGround, lengthAt, 1u, 1u);
        // Too far for a slow creature, or it would have to climb
        if (True(hasPlace) && (Load8(leavesGround) != 0 || Real(lengthAt) > Real(kFive)))
        {
            Call(ctx, base, actor_change_form, actorHandle, uint32_t(kSneaks), 0u, 0u);
            return 1;
        }
        if (Load8(isThere) == 0)
            return 1;
    }
    // It is there: change here
    Call(ctx, base, actor_change_form, actorHandle, wantedForm, uint32_t(Load8(actor + 1166)), 1u);
    return 1;
})

// Tells whether a scarab still stands outside of where it can find its way.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82574110, behavior_scarab_cure_isolation_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, actor_update_own_location, actorHandle);
    const uint32_t isValid = Call(ctx, base, pathfinding_sector_reference_valid, Actor(ctx, actorHandle) + 936);
    if (True(isValid))
        return behaviors::kIsOver;
    return behaviors::kGoOn;
})

// Lets a scarab go straight back to the last place where it could find its way.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82574180, behavior_scarab_cure_isolation_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLastGoodPlace = 1124, kGoesStraight = 1568, kStraightTo = 1576, kRadius = 36, kHowSure = 28;
    const uint32_t actor = Actor(ctx, actorHandle), unit = Load32(actor + 20);
    if (unit != kNone)
    {
        // In which direction is that place, and how far? Up and down doesn't count
        const uint32_t data = Data(ctx, unit), way = frame.Address(0);
        Call(ctx, base, point_to_marker_point_vector, data + 32, actor + kLastGoodPlace, way);
        StoreFloat(way + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, way);
        const double length = ctx.f1.f64;
        if (length > Real(kZero))
        {
            // Go a little farther than there: half of the room that the vehicle needs
            const uint32_t vehicle = Call(ctx, base, actor_get_vehicle_properties, actorHandle, Load32(data));
            const double more = vehicle != 0 ? Single(Real(vehicle + kRadius) * Real(kHalf)) : Real(kTwo);
            const double factor = Single(more + length);
            for (uint32_t i = 0; i < 3; ++i)
                StoreFloat(way + i * 4, Single(factor * Real(way + i * 4)));
            Store8(actor + kGoesStraight, 1);
            Copy(actor + kStraightTo, way, 12);
        }
    }
    // Meanwhile it looks at its enemy, if it knows more or less where they are
    const uint32_t enemy = Load32(actor + kEnemyKnown);
    if (enemy != kNone)
        if (const int32_t sureness = Byte(Known(ctx, enemy) + kHowSure); sureness == 1 || sureness == 2)
            LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    return 1;
})

// Tells how much a scarab wants to fight.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it sees its enemy, otherwise 0
H3_REPLACE_INT(825742E0, behavior_scarab_fight_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    if (int32_t(((uint32_t(Load8(TlsElement(ctx, kProps, Load32(Actor(ctx, actorHandle) + 1196),
        60) + 30))) << 24) & 0xF0000000) < 268435456)
        return 0;
    return 3;
})

// Begins the fight of a scarab.
//   In:  r4 state: the behavior's state: {.., +36, +37}
//   Out: r3 = 1
H3_REPLACE_INT(825743B0, behavior_scarab_fight_begin, {
    const uint32_t state = ctx.r4.u32;
    Store8(state + 37, 0);
    Store8(state + 36, 0);
    return 1;
})

// Tells how much a scarab wants to be in combat.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if so, otherwise 0
H3_REPLACE_INT(82574AD0, behavior_scarab_combat_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 1196) == kNone)
        return 0;
    if (((Load32(actor + 816) >> 18) & 1) == 0)
        return 0;
    return 3;
})

// Begins the combat of a scarab.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82574B50, behavior_scarab_combat_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    Store16(actor + 1188, uint32_t(Load16(actor + 1188)) | 4);
    return 1;
})

// Ends the combat of a scarab.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82574B80, behavior_scarab_combat_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t bits = SignedShort(actor + 1188);
    Store16(actor + 1188, bits & 0xFFFFFFF7);
    Store16(actor + 1188, Signed16(bits & 0xFFFFFFF7) & 0xFFFFFFFB);
    return ctx.r3.u32;
})

// Tells how much a scarab wants to search for its enemy.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it lost it, otherwise 0
H3_REPLACE_INT(82574BC0, behavior_scarab_search_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    constexpr uint32_t kHowSure = 28, kWasSearched = 0x10, kWantsIt = 3;
    const uint32_t enemy = Load32(Actor(ctx, actorHandle) + kEnemyKnown);
    if (enemy == kNone)
        return 0;
    // It has seen them itself, doesn't know any more where they are, and hasn't searched there yet
    const uint32_t known = Known(ctx, enemy), view = OwnView(ctx, known);
    return view != 0 && Byte(known + kHowSure) >= 3 && (Load16(view) & kWasSearched) == 0 ? kWantsIt : 0;
})

// Tells whether a scarab still searches; after some time it gives up.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 how long, .., +40 when it began}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82574C60, behavior_scarab_search_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kHowSure = 28, kWasSearched = 0x10, kSearches = 8;
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + kEnemyKnown), known = Known(ctx, enemy), view = OwnView(ctx, known);
    // It has found them, or there is nothing more to search
    if (Byte(known + kHowSure) < 3 || view == 0 || (Load16(view) & kWasSearched) != 0)
        return behaviors::kIsOver;
    if (int32_t(SignedShort(state + 36) + Load32(state + 40)) >= int32_t(Now(ctx)))
        return behaviors::kGoOn;
    // The time is over: it gives up
    Call(ctx, base, actor_prop_acknowledge, actorHandle, enemy, 1u);
    Store16(actor + 1188, Load16(actor + 1188) & ~kSearches);
    return behaviors::kIsOver;
})

// Begins the search of a scarab, for a time by chance.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 how long, .., +40 when it began, +44 the place}
//   Out: r3 = 1
H3_REPLACE_INT(82574D68, behavior_scarab_search_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSearchTime = 4;  // in its tag: the shortest and the longest time
    const uint32_t search = Call(ctx, base, actor_get_search_properties, actorHandle);
    const double seconds = search != 0 ? Between(Random(ctx), search + kSearchTime) : Real(kSearchSeconds);
    Store16(state + 36, Ticks(ctx, seconds));
    // No place yet
    Store32(state + 44, kNone);
    Store32(state + 40, Now(ctx));
    Store8(Actor(ctx, actorHandle) + 831, 1);
    return 1;
})

// Ends the search of a scarab.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82574E68, behavior_scarab_search_end, {
    const uint32_t actorHandle = ctx.r3.u32;
    Store8(Actor(ctx, actorHandle) + 831, 0);
    return ctx.r3.u32;
})

// Lets a scarab stand still for a while during its search.
//   In:  r3 actorHandle: the actor
//        r4 stateHandle: the behavior's state: {.., +36 until when, +40 1 = the enemy is below it}
//   Out: r3 = 1
H3_REPLACE_INT(82574E90, behavior_scarab_search_pause_begin, {
    const uint32_t actorHandle = ctx.r3.u32, stateHandle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUntilWhen = 36, kIsBelow = 40;
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Call(ctx, base, prop_reference_get_state, Load32(actor + kEnemyKnown));
    // More than 2 below its own body?
    Store8(stateHandle + kIsBelow, Single(Real(actor + 852) - Real(enemy + 12)) > Real(kTwo) ? 1 : 0);
    Store32(stateHandle + kUntilWhen, Ticks(ctx, Real(kNearDistance)) + Now(ctx));
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Tells whether a scarab still stands still during its search.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 until when}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82574F90, behavior_scarab_search_pause_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSearches = 8;
    if (int32_t(Now(ctx)) <= int32_t(Load32(state + 36)))
        return behaviors::kGoOn;
    // Nobody has come: it has done with this place
    const uint32_t actor = Actor(ctx, actorHandle), enemy = Load32(actor + kEnemyKnown);
    if (enemy != kNone)
    {
        Call(ctx, base, actor_prop_acknowledge, actorHandle, enemy, 0u);
        Store16(actor + 1188, Load16(actor + 1188) & ~kSearches);
    }
    return behaviors::kIsOver;
})

// What a scarab does each moment while it stands still: it crouches if it looks to where the enemy was, otherwise it looks there.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +40 1 = the enemy is below it}
H3_REPLACE_INT(82575030, behavior_scarab_search_pause_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCrouches = 1628, kIsBelow = 40;
    // Does its body point to where the enemy was last? Only left and right counts
    const uint32_t actor = Actor(ctx, actorHandle), view = OwnView(ctx, Known(ctx, Load32(actor + kEnemyKnown)));
    const double fit = Single(Real(view + 44) * Real(actor + 944) + Single(Real(view + 40) * Real(actor + 940)));
    if (fit > Real(kLooksThere))
        Store8(actor + kCrouches, Load8(state + kIsBelow));
    else
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    return actorHandle;
})

// Tells whether an elite still scares a grunt. The elite makes a gesture when it looks at the grunt; then the grunt runs away.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 what they do together, .., +44 1 = this is the grunt}
//        r5 nextState: the state for the next behavior: {.., +40 from whom it runs, .., +48 how long, .., +55}
//   Out: r3 = -2 if so, -1 if it is over, or the next behavior
H3_REPLACE_INT(825752B8, behavior_grunt_scared_by_elite_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, nextState = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kIsGrunt = 44, kGesture = 51, kFearSeconds = 3;
    const uint32_t joint = Joint(ctx, Load32(state + 36)), grunt = Load32(joint + kGrunt), elite = Load32(joint + kElite);
    // One of them is gone
    if (grunt == kNone || elite == kNone)
        return behaviors::kIsOver;
    if (Load8(state + kIsGrunt) != 0)
    {
        // The grunt waits for the gesture, then it runs away for three seconds: {.., +40 from whom, .., +48 (2 bytes) how long, .., +55}
        if (Load8(joint + kGestureIsMade) == 0)
            return behaviors::kGoOn;
        const uint32_t ticksPerSecond = Load16(TlsSlot(ctx, kGameTime) + 4);
        Store8(nextState + 55, 1);
        Store32(nextState + 40, elite);
        Store16(nextState + 48, ticksPerSecond * kFearSeconds);
        return behaviors::kFlee;
    }
    // The elite: does it look at the grunt?
    const uint32_t actor = Actor(ctx, actorHandle), other = Actor(ctx, grunt), way = frame.Address(0);
    StoreFloat(way + 8, Real(kZero));
    StoreFloat(way, Single(Real(other + 856) - Real(actor + 856)));
    StoreFloat(way + 4, Single(Real(other + 860) - Real(actor + 860)));
    Call(ctx, base, vector3d_normalize, way);
    const double fit =
        Single(Real(actor + 940) * Real(way) + Single(Real(actor + 944) * Real(way + 4) + Single(Real(actor + 948) * Real(way + 8))));
    if (!(fit > std::bit_cast<double>(Load64(kLooksAtOther))) || !True(Call(ctx, base, actor_make_gesture, actorHandle, kGesture, 0u, way)))
        return behaviors::kGoOn;
    Store8(joint + kGestureIsMade, 1);
    return behaviors::kIsOver;
})

// Looks for a pair of an elite and a grunt near each other, so that the one scares the other.
//   In:  r3 actorHandle: the actor
//        r4 state
//   Out: r3 = the handle of what they do together, or -1
// (name unconfirmed)
H3_REPLACE_INT(82575428, behavior_grunt_scared_by_elite_wants_together, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kClump = 108, kNextMember = 112, kFirstMember = 32, kLastScare = 100;
    const uint32_t actor = Actor(ctx, actorHandle), kind = SignedShort(actor + 4);
    if (kind == characters::kElite)
    {
        // The elite waits until a grunt asks for one: {who, +4 (2 bytes) any squad, +6 (2 bytes) for which behavior, +8 (byte)}
        const uint32_t search = frame.Address(0);
        Store32(search, actorHandle);
        Store16(search + 4, kNone);
        Store16(search + 6, behaviors::kGruntScaredByElite);
        Store8(search + 8, 0);
        while (const uint32_t found = Call(ctx, base, actor_slot_iterator_next, search))
            if (const uint32_t joined = Call(ctx, base, joint_state_try_to_join, actorHandle, found, state); joined != kNone)
                return joined;
        return kNone;
    }
    const uint32_t clumpHandle = Load32(actor + kClump);
    if (kind != characters::kGrunt || clumpHandle == kNone)
        return kNone;
    // The grunt looks for the nearest elite around it, not farther away than 1
    const uint32_t clump = TlsElement(ctx, kActorSquads, clumpHandle, 264);
    double nearest = Real(kLargest);
    uint32_t elite = kNone;
    for (uint32_t member = Load32(clump + kFirstMember); member != kNone; member = Load32(Actor(ctx, member) + kNextMember))
    {
        const uint32_t other = Actor(ctx, member);
        if (other == actor || Load16(other + 4) != characters::kElite)
            continue;
        const double x = Single(Real(other + 856) - Real(actor + 856)), y = Single(Real(other + 860) - Real(actor + 860));
        const double z = Single(Real(other + 864) - Real(actor + 864));
        const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        if (distance < Real(kOne) && distance < nearest)
        {
            nearest = distance;
            elite = member;
        }
    }
    // Nobody there
    if (elite == kNone)
        return kNone;
    const uint32_t jointHandle = Call(ctx, base, joint_state_new, actorHandle, uint32_t(behaviors::kGruntScaredByElite), state);
    if (jointHandle == kNone)
        return kNone;
    // Note who the two are, and when it was, so that it doesn't happen all the time
    const uint32_t joint = Joint(ctx, jointHandle);
    Store32(joint + kGrunt, actorHandle);
    Store32(joint + kElite, elite);
    Store32(clump + kLastScare, Now(ctx));
    return jointHandle;
})

// Notes when a grunt of this group was scared by an elite the last time.
//   In:  r3 actorHandle: the actor
// (name unconfirmed)
H3_REPLACE_INT(825755F8, behavior_grunt_scared_by_elite_note_time, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t group = Load32(Actor(ctx, actorHandle) + 108);
    if (group == kNone)
        return ctx.r3.u32;
    Store32(TlsElement(ctx, kActorSquads, group, 264) + 100, Load32(TlsSlot(ctx, kGameTime) + 12));
    return ctx.r3.u32;
})

// Sends the one of the two to the other one; the other one stays.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 1 = goes to the other one}
//        r5 joint: what they do together: {.., +144, +148 the two actors}
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(82575650, behavior_grunt_scared_by_elite_go, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, joint = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kIsGrunt = 44;
    const uint32_t grunt = Load32(joint + kGrunt), elite = Load32(joint + kElite);
    if (grunt == kNone || elite == kNone)
        return 0;
    // The elite stays where it is
    if (Load8(state + kIsGrunt) == 0)
    {
        const uint32_t other = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kActors), grunt);
        Call(ctx, base, actor_stay_here, actorHandle);
        return other != 0 ? 1 : 0;
    }
    if (Load8(Actor(ctx, actorHandle) + 60) == 0)
        return 1;
    const uint32_t other = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kActors), elite);
    if (other == 0)
        return 0;
    // The grunt goes to where the elite is now
    const uint32_t destination = frame.Address(0);
    ClearDestination(ctx, base, destination);
    Call(ctx, base, actor_update_own_location, elite);
    Call(ctx, base, path_point_record_initialize, destination, other + 920, other + 936);
    return Call(ctx, base, actor_set_destination, actorHandle, destination, 0u);
})

// Lets each of the two look at the other one.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 1 = looks at the second one}
//        r5 joint: what they do together: {.., +144, +148 the two actors}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82575770, behavior_grunt_scared_by_elite_look, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, joint = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsGrunt = 44, kHead = 844;
    const uint32_t other = Load32(joint + (Load8(state + kIsGrunt) != 0 ? kElite : kGrunt)), actors = TlsSlot(ctx, kActors);
    // Is the other one still there? An entry begins with the upper half of its handle, 0 when it is free
    if (other == kNone || int32_t(other & 0xFFFF) >= int32_t(Load32(actors + 56)))
        return actorHandle;
    const uint32_t otherActor = Element(actors, other, Load32(actors + 36)), mark = SignedShort(otherActor);
    if (mark == 0 || mark != uint32_t(int32_t(other) >> 16))
        return actorHandle;
    // Turn to their head
    const uint32_t actor = Actor(ctx, actorHandle), direction = frame.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(otherActor + kHead + i) - Real(actor + kHead + i)));
    Call(ctx, base, vector3d_normalize, direction);
    LookAtVector(actor, wishes::kTurns, wishes::kDirection, direction);
    return direction;
})

// Lets the second one take part.
//   In:  r3 actorHandle: the actor
//        r4 jointHandle: what they do together
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(82575878, behavior_grunt_scared_by_elite_join, {
    const uint32_t actorHandle = ctx.r3.u32, jointHandle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = Real(kOne);
    // (The elite can still say no: it joins by itself when it is its turn to choose what to do)
    return True(Call(ctx, base, joint_invite_actor, actorHandle, Load32(Joint(ctx, jointHandle) + kElite), jointHandle)) ? 1 : 0;
})

// One of the two is gone: nobody belongs to it any more.
//   In:  r4 state: the behavior's state: {.., +36 what they do together}
//        r5 gone: who is gone
// (name unconfirmed)
H3_REPLACE_INT(825758E8, behavior_grunt_scared_by_elite_forget, {
    const uint32_t state = ctx.r4.u32, gone = ctx.r5.u32;
    const uint32_t joint = Joint(ctx, Load32(state + 36));
    if (Load32(joint + kGrunt) == gone || Load32(joint + kElite) == gone)
    {
        Store32(joint + kGrunt, kNone);
        Store32(joint + kElite, kNone);
    }
    return ctx.r3.u32;
})
