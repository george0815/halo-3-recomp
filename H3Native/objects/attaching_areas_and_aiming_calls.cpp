// Larger functions from many places: attaching one object to another, the areas in which squads fight, where AI characters aim, broken
// joints, and the picture that fades while a player waits to come back.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(82098308, simulation_is_active);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820C00C0, prop_get_object);
H3_GAME_FUNCTION(820C01A8, actor_choose_aim_point);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C14A8, scenario_get_bsp_at);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CC0C0, zone_get_area);
H3_GAME_FUNCTION(820CC120, squad_group_matches);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FC768, object_root_has_flag_40);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821C0BE8, physics_model_joint_iterator_first);
H3_GAME_FUNCTION(821C0C58, physics_model_joint_iterator_next);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(821E15F0, session_seconds_get);
H3_GAME_FUNCTION(822072B0, player_is_in_round);
H3_GAME_FUNCTION(8220BD50, game_engine_get_ticks_since_start);
H3_GAME_FUNCTION(82253FC8, body_joint_make);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(8231ABC8, object_disconnect_from_map);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231B138, object_axes_orthonormalize);
H3_GAME_FUNCTION(8231E6B0, object_update_sphere_and_place);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(8233C5D0, object_damage_constraint_is_set);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2D58, session_open);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
}

// One step of a job that ends sessions: tells the running ones to stop, and notes how it went when they have.
//   In:  r3 the job {which step, +4 the steps {.., +16 bits: what to do}, .., +80 the group's session, .., +88 the party's session, ..,
//        +96 1: finished, +100 its result, +104 how many bytes of result follow, +108 up to 16 of them}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82093A80, session_leave_step, {
    constexpr uint32_t kLeaveParty = 2, kStay = 4, kLeaveGroup = 16, kLoadLevel = 8, kNeedsInput = 32, kWait = 1;
    constexpr uint32_t kPhase = 424440;              // in a session: 0 it is over, 4 to 9 it is running
    constexpr uint32_t kIsHosting = 0x60000 + 27568, kStopSoon = 0x60000 + 33552, kShared = 20232;
    constexpr uint32_t kLevelResult = 0x820266C0;
    constexpr uint32_t kFailed = 5, kChanged = 7;    // results
    const uint32_t job = ctx.r3.u32, party = Load32(job + 88), group = Load32(job + 80);
    const uint32_t step = Load32(job + (Load32(job) + 1) * 4);
    GuestFrame frame(ctx, base, 80);
    uint32_t result = job;

    // The end of the job
    const auto Finish = [&](uint32_t code, uint32_t bytes, uint32_t from) {
        const uint32_t to = job + 108;
        Store32(job + 104, bytes);
        Store8(job + 96, 1);
        Store32(job + 100, code);
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(to + i, 0);
        if (bytes != 0)
            Call(ctx, base, memory_copy, to, from, bytes);
        result = to;
    };
    const auto Fail = [&] {
        const uint32_t no = frame.Address(0);
        Store8(no, 0);
        Finish(kFailed, 1, no);
    };
    const auto Bits = [&] { return uint32_t(Load8(step + 16)); };
    // Leaves the group's session, or if there is none any more, just goes back to the menu
    const auto LeaveGroup = [&](uint32_t phase) {
        if (phase != 0)
            Call(ctx, base, session_become_only_host, group, 0u);
        else
            Call(ctx, base, session_open, 2u);
        Finish(0, 0, 0);
        result = Call(ctx, base, session_parameter_set_number, group + kShared, 1u);
    };
    const auto IsRunning = [](uint32_t phase) { return phase >= 4 && phase < 10; };

    if ((Bits() & kNeedsInput) != 0)
    {
        result = Call(ctx, base, console_is_online);
        if (!True(result))
            Fail();
    }
    const uint32_t bits = Bits();
    if ((bits & kLeaveParty) != 0)
    {
        // Only once the party's session is over
        if (Load32(party + kPhase) == 0)
        {
            if ((bits & kLeaveGroup) != 0)
            {
                const uint32_t phase = Load32(group + kPhase);
                if (IsRunning(phase) && (Load32(group + kIsHosting) & 1) != 0)
                {
                    // This console leads it: the others must be told first
                    Store32(kJoiningState + 240, 1);
                    result = Call(ctx, base, memory_fill, kJoiningState + 136, 0u, 104u);
                    Store8(kJoiningState + 128, 1);
                    Store8(kJoiningState + 130, 0);
                    Store32(kJoiningState + 224, 2);
                }
                else
                    LeaveGroup(phase);
            }
            // The next step begins a level: only the host does that, and only when no other console is in the group
            if ((Bits() & kLoadLevel) != 0)
            {
                const uint32_t phase = Load32(group + kPhase);
                bool canLoad = false;
                if (IsRunning(phase))
                    canLoad = True(Call(ctx, base, session_is_host, group)) && Load32(group + 64) == 1;
                if (canLoad)
                {
                    Finish(kChanged, 12, kLevelResult);
                    result = Call(ctx, base, session_parameter_set_number, group + kShared, 6u);
                }
                else
                    LeaveGroup(phase);
            }
        }
    }
    else if ((bits & kStay) == 0 && Load32(party + kPhase) != 0)
    {
        // The party's session still runs: leave it, but ask only once
        result = Call(ctx, base, session_is_leaving, party);
        if (!True(result))
        {
            Store32(party + kStopSoon, 1);
            result = Call(ctx, base, session_leave, party, 0u);
        }
    }
    // Wait until the group's session is over, too
    if ((Bits() & kWait) != 0)
    {
        result = Call(ctx, base, session_is_leaving, group);
        if (True(result))
            Fail();
        else if (Load32(group + kPhase) == 0)
            Finish(0, 0, 0);
    }
    return result;
})

// Attaches an object to a part of another one, such as a weapon to a hand. From then on it moves along with it. Its place stays the same,
// but is now counted from that part.
//   In:  r3 the other object (the new parent); r4 the object; r5 which part (node) of the parent
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231B438, object_attach_to_node, {
    const uint32_t parent = ctx.r3.u32, object = ctx.r4.u32;
    const int32_t node = int16_t(ctx.r5.u32);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);

    // Not if it is attached to something already, or waits for that. A weapon or equipment that is reserved (+353) only goes to its owner
    bool isAllowed = Load32(data + 16) == kNone && Load32(data + 8) == kNone;
    if ((ShiftBit(uint32_t(Byte(data + 154))) & 0x0C) != 0 && Load8(data + 353) != 0 && Load32(data + 364) != parent)
        isAllowed = false;
    // And never in a circle
    for (uint32_t i = parent; i != kNone; i = Load32(Data(ctx, i) + 16))
        if (i == object)
        {
            isAllowed = false;
            break;
        }
    if (!isAllowed)
        return parent;

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t up = frame.Address(16), forward = frame.Address(32), place = frame.Address(48), inverse = frame.Address(64);
    const uint32_t parentData = Data(ctx, parent);
    const bool wasActive = (Load8(entry + 2) & 4) != 0;
    // Take it out of the world: it must not be frozen, active, or listed in a part of the level
    if ((Load32(data + 4) >> 7 & 1) != 0)
        Call(ctx, base, object_set_frozen, object, 0u);
    Call(ctx, base, object_deactivate, object, 1u);
    if ((Load32(data + 4) >> 8 & 1) != 0)
        Call(ctx, base, object_disconnect_from_map, object, 1u);
    if ((Load32(data + 172) >> 7 & 1) != 0 && Load8(entry + 3) != 7)
        Call(ctx, base, object_remove_bodies_from_world, object);

    // Put it at the front of the parent's list {+12 the first, +8 of each one: the next}
    const uint32_t now = Data(ctx, parent), matrix = now + uint32_t(Short(now + 316)) + uint32_t(node * 52);
    Store32(data + 16, parent);
    Store8(data + 20, uint32_t(node));
    Store32(Data(ctx, object) + 8, Load32(parentData + 12));
    Store32(parentData + 12, object);
    Store8(entry + 2, Load8(entry + 2) | 0x80);
    Store32(data + 28, kNone);

    // Its place and directions, seen from the parent's part. The inverse matrix has {scale, +4 forward, +16 left, +28 up, +40 place}
    Call(ctx, base, matrix4x3_inverse, matrix, inverse);
    Call(ctx, base, matrix4x3_transform_point, inverse, data + 84, place);
    const auto Turn = [&](uint32_t to, uint32_t from) {
        double turned[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t row = inverse + 4 + i * 4;
            double sum = Single(Real(row + 12) * Real(from + 4));
            sum = Single(Real(row + 24) * Real(from + 8) + sum);
            turned[i] = Single(Real(row) * Real(from) + sum);
        }
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(to + i * 4, turned[i]);
    };
    Turn(forward, data + 96);
    Turn(up, data + 108);
    Call(ctx, base, object_axes_orthonormalize, object, forward, up);
    Store8(frame.Address(7), 0);  // the ninth value, which has no register
    Call(ctx, base, object_set_place, object, place, forward, up, 0u, 1u, 1u, 0u);

    // From now on it moves with the parent, and not by itself
    Call(ctx, base, object_set_fixed_in_physics, object, 1u);
    if (True(Call(ctx, base, object_root_has_flag_40, parent)))
        Call(ctx, base, object_update_lights, object, 0u, 1u, 0u, 0u);
    Call(ctx, base, object_place_with_children, object);
    if (Load32(TlsSlot(ctx, tls::kObjectGlobals) + 28) == (object & 0xFFFF))
        Store8(entry + 2, Load8(entry + 2) | 0x20);

    // Wake up everything that hangs together, from the outermost one on, if this one was awake
    uint32_t outer = kNone;
    for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
        outer = i;
    if (wasActive && (Load8(ObjectEntry(ctx, outer) + 2) & 4) == 0)
        Call(ctx, base, object_family_wake, outer);
    Call(ctx, base, object_wake, parent);
    Call(ctx, base, object_wake, object);
    return Call(ctx, base, object_update_sphere_and_place, outer);
})

// Prepares a walk through all the places where a squad may stand (firing positions). They come from its task, its own area, or its zone.
//   In:  r3 the walk {+0 how: 1 around a leader, 2 areas, 3 a zone, +2 the squad, +4, +6 where it is, .., +10 which zone, +12 bits, +14
//        who, +16 side, +20 only good ones, +24 list of areas}; r4 the squad (-1: none); r5 bits: 4 prefer the areas in front; r6 who asks;
//        r7 1: prefer areas that are marked; r8 which side, or -1
//   Out: r3 = 1 if there are any
// (name unconfirmed)
H3_REPLACE_INT(820CBA08, firing_places_begin, {
    constexpr uint32_t kSquadSize = 176;
    const uint32_t walk = ctx.r3.u32, squadIndex = ctx.r4.u32, wishes = ctx.r5.u32, who = ctx.r6.u32, onlyMarked = ctx.r7.u32;
    const uint32_t side = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    Store16(walk, 0);
    Store16(walk + 6, kNone);
    Store32(walk + 24, 0);
    Store32(walk + 16, kNone);
    // Whoever has no squad has no places
    if (int16_t(squadIndex) == -1)
        return 0;
    // Does its task say that it follows another squad?
    const uint32_t squad = TlsElement(ctx, tls::kSquads, squadIndex, kSquadSize);
    const auto HasTask = [&] { return True(Call(ctx, base, objective_task_reference_valid, squad)); };
    int32_t leader = -1;
    if (HasTask())
        if (const uint32_t task = Call(ctx, base, objective_task_get, squad); Load16(task + 8) == 2)
            leader = Short(task + 10);
    Store16(walk + 4, kNone);
    Store16(walk + 14, who);
    Store16(walk + 2, squadIndex);
    if (Load32(squad + 132) != kNone)
    {
        // It has places of its own around somebody (+50 how many; 0: they aren't ready yet)
        const int32_t count = Byte(squad + 50);
        if (count == 0)
            return 1;
        if (count < 0)
            return 0;
        Store16(walk + 10, kNone);
        Store16(walk + 6, 0);
        Store16(walk, 1);
        return 1;
    }
    if (leader != -1)
        return Call(ctx, base, firing_places_begin, walk, uint32_t(leader), wishes, who, onlyMarked, side);

    const int32_t objective = Short(squad + 96);
    const uint32_t scenario = Load32(kScenario);
    if (objective == -1)
    {
        // No task at all: the zone in which it was placed
        const uint32_t zone = Load16(Load32(scenario + 912) + (squadIndex & 0xFFFF) * 64 + 40);
        if (zone == 0xFFFF || int32_t(Load32(Load32(scenario + 924) + zone * 64 + 52)) <= 0)
            return 0;
        Store16(walk + 10, zone);
        Store16(walk + 6, 0);
        Store16(walk, 3);
        return 1;
    }
    if (HasTask())
    {
        const uint32_t tasks = Load32(Load32(scenario + 1824) + uint32_t(objective) * 20 + 12);
        Store32(walk + 24, tasks + uint32_t(Short(squad + 98)) * 204 + 180);
    }
    // The task's areas {how many, +4 the list: 10 bytes for each {+0 kind, +2 bits, +4 sides, +6 zone, +8 which area}}
    const uint32_t areas = Load32(walk + 24);
    // A task without areas
    if (areas == 0 || int32_t(Load32(areas)) <= 0)
        return 0;
    const bool wantsFront = (wishes & 4) != 0 && (wishes & 1) == 0, wantsMarked = True(onlyMarked), wantsSide = side != kNone;
    Store16(walk + 10, kNone);
    Store16(walk + 6, 0);
    Store8(walk + 20, onlyMarked);
    Store16(walk + 12, wishes);
    Store16(walk, 2);
    if (!wantsFront && !wantsMarked && !wantsSide)
        return 1;
    // Is there at least one area for each of the wishes? One that can't be fulfilled is given up
    bool hasFront = !wantsFront, hasMarked = !wantsMarked, hasSide = !wantsSide;
    for (int32_t i = 0; i < int32_t(Load32(Load32(walk + 24))); i = int16_t(i + 1))
    {
        const uint32_t record = Load32(areas + 4) + uint32_t(i) * 10;
        const uint32_t area = Call(ctx, base, zone_get_area, uint32_t(Load16(record + 6)), uint32_t(Load16(record + 8)));
        if (area != 0)
        {
            if (True(Call(ctx, base, squad_group_matches, who, area)))
            {
                hasFront = hasFront || Short(record) == 2;
                hasMarked = hasMarked || (Load16(record + 2) & 1) != 0;
            }
            if (!hasSide && (uint32_t(Short(record + 4)) & ShiftBit(side)) != 0)
            {
                hasSide = true;
                Store32(walk + 16, side);
            }
        }
        if (hasFront && hasMarked && hasSide)
            break;
    }
    if (!hasFront)
        Store16(walk + 12, wishes | 1);
    if (!hasMarked)
        Store8(walk + 20, 0);
    return 1;
})

// Fades the picture of each player at this console while they wait to come back into the game, and shows it again when they play.
//   In:  f1 how much of a second has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220A6C0, players_update_wait_fade, {
    constexpr uint32_t kFade = 63888, kForced = 63904, kDelay = 63906, kStarted = 57612;  // in the views' data
    constexpr uint32_t kThree = 0x820242D4, kPerSecond = 0x820008D8;
    const double seconds = ctx.f1.f64;
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t user = 0; user < 4; ++user)
    {
        const auto Fade = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + kFade + user * 4; };  // 0 the game, 1 only the background
        const uint32_t handle = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4);
        if (handle == kNone)
        {
            StoreFloat(Fade(), zero);
            continue;
        }
        const uint32_t time = TlsSlot(ctx, kGameTime), player = TlsElement(ctx, kPlayers, handle, 880);
        const int32_t ticks = Short(time + 4), fourSeconds = ticks * 4;
        const int32_t sinceStart = int32_t(Call(ctx, base, game_engine_get_ticks_since_start));
        const uint32_t views = TlsSlot(ctx, tls::kGameEngineGlobals);
        const bool hasJustBegun = int32_t(Load32(time + 12) - Load32(views + kStarted)) < fourSeconds;
        const bool isDelayed = Short(views + kDelay) > fourSeconds;
        const auto IsOnline = [&] {
            result = Call(ctx, base, game_in_progress);
            if (True(result))
                result = Call(ctx, base, game_is_playback);
            return True(result);
        };
        const bool isFilm = IsOnline() && Load8(TlsSlot(ctx, kGame) + 63528) != 0;

        // Should this one see the background now?
        const auto IsWaiting = [&] {
            if (!True(Call(ctx, base, simulation_is_active)))
                return true;  // the game doesn't run
            if (Call(ctx, base, multiplayer_engine_get) == 0)
                return false;  // the campaign
            const uint32_t unit = Load32(player + 40);
            if (hasJustBegun)
                return unit == kNone;
            if (isDelayed && !isFilm)
                return true;
            const auto MayPlay = [&] { return True(Call(ctx, base, player_is_in_round, handle)); };
            // Dead, with no time left to wait, while the camera is in one of its first two states
            if (unit == kNone && int32_t(Load32(player + 644)) <= 0 && MayPlay() &&
                (ShiftBit(Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412)) & 3) != 0)
                return true;
            if ((Load8(views + kForced) & 1u << user) != 0)
                return true;
            if (unit != kNone)
                return false;
            const bool isOut = (Load32(player + 4) & 8) != 0;
            if (!MayPlay() && !(Load32(player + 312) != kNone && isOut) && sinceStart > ticks)
                return false;
            return isOut;
        };
        double fade;
        if (IsWaiting())
        {
            fade = Single(Real(Fade()) + seconds);
            fade = fade < one ? fade : one;
        }
        else if (sinceStart < 5)
            fade = one;  // the game begins behind the background
        else
        {
            // Back into the game, three times as fast
            fade = Single(-(seconds * Real(kThree) - Real(Fade())));
            fade = fade < zero ? zero : fade;
        }
        StoreFloat(Fade(), fade);

        // Online, a round that is about to end fades, too
        if (!IsOnline())
            continue;
        const uint32_t left = frame.Address(0);
        result = Call(ctx, base, session_seconds_get, left);
        if (!True(result))
            continue;
        double other = Single(Real(left) * Real(kPerSecond));
        other = !(other > zero) ? zero : !(other < one) ? one : other;
        const double old = Real(Fade());
        StoreFloat(Fade(), other > old ? other : old);
    }
    return result;
})

// Makes the joints between the bodies of an object, as the physics model says; not those that are broken. (Joints of a chain are already
// there.) Then notes if something from outside holds one of the bodies.
//   In:  r3 the parts {.., +4 bits, +8 the object, +12 and +13 which part is held, .., +32 the bodies (72 bytes each), .., +116 what holds
//        them together (12 bytes each), +120 how many}; r4 the object's physics {.., +68 its model, +72 its shapes}; r5 {.., +4 to which
//        part each node now belongs (one byte each), .., +260 the one for nodes without a number}
//   Out: r3 = 0, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82258DE0, body_joints_make, {
    constexpr uint32_t kHeldTogether = 0x80;
    constexpr uint32_t kJoint = 6;  // the kind of thing that holds two parts together
    const uint32_t parts = ctx.r3.u32, physics = ctx.r4.u32, belongsTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t walk = frame.Address(0), place = frame.Address(4);
    // Can this part not move by itself?
    const auto IsFixed = [&](int32_t part) {
        const uint32_t kind = Load8(Load32(Load32(parts + 32) + uint32_t(part) * 72 + 64) + 168);
        return kind == 6 || kind == 7;
    };
    // One of the model's joints {.., +4 and +6 the two nodes, .., +112 its shape}
    const auto CheckJoint = [&](uint32_t joint) {
        const int32_t group = Short(place), which = Short(place + 2);
        if (True(Call(ctx, base, object_damage_constraint_is_set, Load32(parts + 8), uint32_t(group), uint32_t(which))))
            return;  // it is broken already
        const int32_t firstNode = Short(joint + 4), secondNode = Short(joint + 6);
        if (firstNode == -1)
            return;
        // Are its two ends in different parts now? (-1: such a part isn't there any more)
        const int32_t first = Byte(belongsTo + 4 + uint32_t(firstNode));
        const int32_t second = Byte(secondNode == -1 ? belongsTo + 260 : belongsTo + 4 + uint32_t(secondNode));
        if (first == second || first == -1 || (second == -1) != (secondNode == -1))
            return;
        if (IsFixed(first) && (second == -1 || IsFixed(second)))
            return;
        // Something else may still hold the same two together: a chain in which they are neighbors
        const uint32_t shapes = Load32(physics + 72), shape = Load32(shapes + 80) + uint32_t(Short(joint + 112)) * 28;
        const auto IsHeld = [&] {
            const int32_t count = int32_t(Load32(parts + 120));
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t holder = Load32(parts + 116) + uint32_t(i) * 12;
                if (Load8(holder + 1) != kJoint)
                    continue;
                const uint32_t chain = Load32(shapes + 68) + uint32_t(Byte(holder + 2)) * 24;
                const int32_t pairs = int32_t(Load32(chain) - 1), a = Short(shape + 4);
                uint32_t at = Load32(chain + 4);
                for (int32_t k = 0; k < pairs; ++k, at += 2)
                {
                    const int32_t x = Short(at), y = Short(at + 2);
                    if ((x == a && y == Short(shape + 6)) || (y == a && x == Short(shape + 6)))
                        return true;
                }
            }
            return false;
        };
        if (IsHeld())
            return;
        // Make it, if the model says how {+0 kind, +2 which, .. 36 bytes}
        const int32_t count = int32_t(Load32(shape + 8));
        uint32_t link = Load32(shape + 12);
        for (int32_t i = 0; i < count; ++i, link += 36)
            if (Short(link) == group && Short(link + 2) == which)
            {
                Call(ctx, base, body_joint_make, parts, physics, belongsTo, link);
                return;
            }
    };
    Store32(walk, TagData(Load32(Load32(physics + 68) + 60)));
    Call(ctx, base, physics_model_joint_iterator_first, walk);
    while (const uint32_t joint = Call(ctx, base, physics_model_joint_get, Load32(walk), place))
    {
        CheckJoint(joint);
        Call(ctx, base, physics_model_joint_iterator_next, walk);
    }

    // Is anything left that holds parts together?
    const uint32_t bits = Load32(parts + 4) & ~kHeldTogether;
    Store32(parts + 4, bits);
    const uint32_t own = Load32(kHavokWorld);
    for (int32_t i = 0; i < int32_t(Load32(parts + 120)); ++i)
    {
        const uint32_t holder = Load32(parts + 116) + uint32_t(i) * 12;
        if (Load8(holder + 1) == kJoint || Load32(Load32(holder + 8) + 24) != Load32(own + 36))
            continue;
        // The part that is held in place by it isn't any more
        const int32_t held = Byte(parts + 12);
        if (held != -1 && Load32(Load32(parts + 32) + uint32_t(held) * 72 + 64) == Load32(Load32(holder + 8) + 20))
        {
            Store8(parts + 12, kNone);
            Store8(parts + 13, kNone);
        }
        Store32(parts + 4, bits | kHeldTogether);
        break;
    }
    return 0;
})

// Works out where an AI character should aim to hit its target: at the ground in front of it, at a special place such as the head, or at
// the middle.
//   In:  r3 the character's handle; r4 what it knows about the target (handle); r5 where to put the place, or 0; r6 where to put it as seen
//        from what the target stands on {place, +12 on what, +14 where there}, or 0
//   Out: r3 = 1, or 0 if there is no such place there
// (name unconfirmed)
H3_REPLACE_INT(820C0DD8, actor_get_target_aim_place, {
    const uint32_t handle = ctx.r3.u32, prop = ctx.r4.u32, placeTo = ctx.r5.u32, localTo = ctx.r6.u32;
    const uint32_t actor = Actor(ctx, handle), known = TlsElement(ctx, kProps, prop, 60);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t place = frame.Address(0), marker = frame.Address(16);
    // What it remembers of the target, or if it sees it, how it is now {.., +12 a height, +16 its middle, .., +76 its feet, .., +88 on
    // what}
    const uint32_t memory = Load32(known + 20);
    const uint32_t target = memory != kNone ? TlsElement(ctx, kTrackings, memory, 256) + 4
                                            : TlsElement(ctx, kTargets, Load32(known + 12), 196) + 84;
    const uint32_t object = Call(ctx, base, prop_get_object, Load32(known + 12)), entry = ObjectEntry(ctx, object);
    const uint32_t data = Load32(entry + 12), type = Load8(entry + 3);
    uint32_t standsOn = kNone;
    if (localTo != 0 && type != 12)
    {
        Call(ctx, base, target_find_way_place, handle, prop);
        standsOn = Load16(target + 88);
    }
    bool found = false;

    // Weapons whose shots explode are better aimed at the feet
    if ((Load32(Call(ctx, base, actor_get_current_weapon_properties, handle)) & 0x10) != 0)
    {
        const auto IsOnGround = [&] {
            if (type == 0 && Load32(data + 16) == kNone)
                return true;  // somebody who walks
            if (type != 1)
                return false;
            // Vehicles with wheels, but none that is marked as an exception
            const uint32_t physics = Call(ctx, base, vehicle_get_physics_type, object);
            return (ShiftBit(physics) & 0x10B) != 0 && Byte(TagData(Load32(data)) + 1001) <= 0;
        };
        const auto IsJumping = [&] {
            if ((ShiftBit(type) & 0x1803) == 0)
                return false;
            const uint32_t now = Load32(entry + 12), state = Load32(now + uint32_t(Short(now + 358)));
            return state == 7 || state == 8;
        };
        if (IsOnGround() && !IsJumping())
        {
            Call(ctx, base, target_find_way_place, handle, prop);
            Call(ctx, base, ai_point_get_world_position, target + 76, place);
            // From above: at the feet. From below, the ground hides them: the lower the character is, the closer to the middle
            const double height = Single(Real(target + 12) - Real(actor + 864));
            const double part = !(height > Real(kZero)) ? Real(kZero) : !(height < Real(kOne)) ? Real(kOne) : height;
            double mixed[3];
            for (uint32_t i = 0; i < 3; ++i)
            {
                const double feet = Real(place + i * 4);
                mixed[i] = Single(Single(Real(target + 16 + i * 4) - feet) * part + feet);
            }
            for (uint32_t i = 0; i < 3; ++i)
                StoreFloat(place + i * 4, mixed[i]);
            found = true;
        }
    }
    // The enemy that it fights: a marked place on the model, which it chooses once and then keeps
    if (!found && Load32(actor + 1196) == prop)
    {
        if ((Load16(actor + 1188) & 2) == 0)
        {
            Call(ctx, base, actor_choose_aim_point, handle, object);
            Store16(actor + 1188, Load16(actor + 1188) | 2);
        }
        if (const uint32_t name = Load32(actor + 1200); name != 0)
            if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) != 0)
            {
                Copy(place, marker + 96, 12);
                found = true;
            }
    }
    if (!found)
        Copy(place, target + 16, 12);
    if (placeTo != 0)
        Copy(placeTo, place, 12);
    if (localTo == 0)
        return 1;
    if (!True(Call(ctx, base, reference_frame_point_to_local, standsOn, place, localTo)))
        return 0;
    Store16(localTo + 12, standsOn);
    Store16(localTo + 14, Call(ctx, base, scenario_get_bsp_at, place));
    return 1;
})
