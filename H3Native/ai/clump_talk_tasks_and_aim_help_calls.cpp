// What groups of AI characters say about what they notice, when a task of theirs is finished, the help that players get with aiming, finding
// all objects near a place, and two parts of the network session: keeping the connections in order and reading its description.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82097990, network_game_host_update);
H3_GAME_FUNCTION(82097FA8, simulation_world_get_actor_bits);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(82099D70, unit_get_aiming_object);
H3_GAME_FUNCTION(82099EE0, object_get_lightmap_probe);
H3_GAME_FUNCTION(82099F30, object_get_marker_position);
H3_GAME_FUNCTION(8209A3C8, unit_is_seen_in_third_person);
H3_GAME_FUNCTION(8209A590, unit_get_view);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A2EB0, player_action_read);
H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820A5E58, block_list_read);
H3_GAME_FUNCTION(820AAA70, scenario_tree_iterator_next);
H3_GAME_FUNCTION(820AACD8, script_evaluate_for_unit);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820FB958, clump_find_prop_of);
H3_GAME_FUNCTION(8210AA60, vector3d_turn_toward);
H3_GAME_FUNCTION(8219CC18, vector3d_blend_normalize);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82278C28, unit_get_aim_help);
H3_GAME_FUNCTION(8227A9F8, target_can_be_reached);
H3_GAME_FUNCTION(8227AD98, unit_find_vehicle_or_turret);
H3_GAME_FUNCTION(82295B08, following_camera_get_place);
H3_GAME_FUNCTION(82340AB8, projectile_get_travel_time);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);  // session_state_flag_get
H3_GAME_FUNCTION(823AE670, message_read_addresses);
H3_GAME_FUNCTION(823AE7F8, message_read_player_request);
H3_GAME_FUNCTION(823AEC78, message_read_player_state);
H3_GAME_FUNCTION(823BE090, simulation_restart);
H3_GAME_FUNCTION(823BE188, simulation_wait_for_consoles);
H3_GAME_FUNCTION(823BE590, simulation_restart_joined_consoles);
H3_GAME_FUNCTION(823BE658, session_restart_connection);
H3_GAME_FUNCTION(823BE7A0, simulation_wait_for_host);
H3_GAME_FUNCTION(823BEE08, network_state_send_to_first);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFBB0, simulation_set_wait_state);
H3_GAME_FUNCTION(823D5A30, session_player_matches);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D7330, simulation_view_check_parts);
H3_GAME_FUNCTION(8240FE48, motion_read);
H3_GAME_FUNCTION(82511808, objective_task_run_script);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E728, ai_dialogue_find_fitting);
H3_GAME_FUNCTION(8251E7D0, speech_pick_line);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82564A18, clump_choose_line_for_change);
H3_GAME_FUNCTION(82564C58, clump_line_fits_situation);
H3_GAME_FUNCTION(8257E750, message_read_numbers);

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    using namespace h3::native::cseries::vectors;
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }
    // way * how far + start
    Vector Along(const Vector& start, const Vector& way, double far)
    {
        return {Single(way.x * far + start.x), Single(way.y * far + start.y), Single(way.z * far + start.z)};
    }
    // Keeps a number between 0 and 1; one that isn't a number becomes 0
    double Unit(double value)
    {
        const double zero = Real(kZero), one = Real(kOne);
        return !(value > zero) ? zero : !(value < one) ? one : value;
    }
}

// Does this console's part in keeping a network session together: the console that leads it looks after all others, and one that follows keeps
// its connection to the leader, and gives up when nothing was heard for too long.
//   In:  r3 the session {+0 its members, .., +8 state (4, 6, 8: this console follows), .., +24 how far the connection is: 1 closed, 3 opening, 4
//        joining, 5 and 6 there, .., +40 the next message's number, +44 the last one confirmed, .., +56 tries, +60 since when, .., +148 the
//        16 players, 160 bytes each {who, .., +12 key, .., +32 leaving, +33 known to all}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82097580, session_keep_together, {
    constexpr uint32_t kClosed = 1, kOpening = 3, kJoining = 4, kStarting = 5;  // values of kStep
    constexpr uint32_t kState = 8, kStep = 24, kNextMessage = 40, kConfirmed = 44, kTries = 56, kSince = 60, kPlayers = 148, kPlayerSize = 160;
    constexpr uint32_t kLimits = kNetworkSettings + 1124;   // {the most tries, +4 the longest time}
    constexpr uint32_t kIsQuiet = kSimulation + 13;    // 1: don't send anything
    constexpr uint32_t kToLeader = 10, kToAll = kNone;  // kinds of connections, one bit each
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = frame.Address(0), walk = frame.Address(8);
    const auto State = [&] { return Load32(session + kState); };
    const auto Step = [&] { return Load32(session + kStep); };
    const auto IsJoined = [](uint32_t step) { return step >= 4 && step <= 6; };
    // Has nothing begun yet, though it should?
    const auto MustBegin = [&] {
        const uint32_t step = Step();
        return !IsJoined(step) && step != kOpening && step != kClosed && !True(Call(ctx, base, simulation_world_flag_get, session));
    };
    // Gives the connection to the leader, or 0
    const auto Leader = [&] {
        Store32(found, 0);
        Store32(walk, kToLeader);
        Store32(walk + 4, 0);
        Call(ctx, base, masked_entry_next, session, walk, found);
        return Load32(found);
    };
    const auto IsOpen = [](uint32_t connection) { return Load32(connection + 64) != 0 && Load8(connection + 121) != 0; };

    if (const uint32_t state = State(); state != 4 && state != 6 && state != 8)
    {
        // This console leads
        if (MustBegin())
            Call(ctx, base, simulation_restart, session);
        if (Step() == kOpening)
            Call(ctx, base, simulation_wait_for_consoles, session);
        if (Step() == kJoining)
            Call(ctx, base, network_game_host_update, session);
        if (Step() == kStarting)
            Call(ctx, base, simulation_restart_joined_consoles, session);
        // Mark the players that by now are in the game on all consoles
        const uint32_t onAll = Call(ctx, base, simulation_world_get_actor_bits, session);
        const uint32_t key = frame.Address(8);
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t player = session + kPlayers + i * kPlayerSize;
            if (Load32(player) == kNone || Load8(player + 33) != 0)
                continue;
            Store64(key, Load64(player + 12));
            if (True(Call(ctx, base, session_player_matches, Load32(session), i, key)) && (onAll >> i & 1) != 0 && Load8(player + 32) == 0)
                Store8(player + 33, 1);
        }
    }
    else
    {
        // This console follows
        if (MustBegin())
            Call(ctx, base, session_restart_connection, session);
        if (Step() == kOpening)
            Call(ctx, base, simulation_wait_for_host, session);
        // Give up after too many tries, or too long a time
        if (const uint32_t step = Step(); step != kJoining && step != kClosed)
        {
            const uint32_t since = Load32(session + kSince);
            const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
            const bool isTooLate = int32_t(Load32(session + kTries)) >= int32_t(Load32(kLimits)) ||
                                   int32_t(now - since) >= int32_t(Load32(kLimits + 4));
            if (isTooLate && Step() != kClosed)
            {
                Call(ctx, base, session_stop, session);
                Call(ctx, base, simulation_set_wait_state, session, kClosed);
            }
        }
        // There is no connection to the leader, or it isn't open any more (while it is being opened that is all right)
        if (const uint32_t step = Step(); IsJoined(step) || step == kOpening)
        {
            const uint32_t leader = Leader();
            if (leader == 0 || (!IsOpen(leader) && step != kOpening))
                Call(ctx, base, session_stop, session);
        }
        if (Load8(kIsQuiet) == 0)
        {
            Call(ctx, base, network_state_send_to_first, session, 0u);
            if (const uint32_t state = State(); state == 3 || state == 5 || state == 6)
                if (const uint32_t leader = Leader(); leader != 0 && IsOpen(leader))
                {
                    // Tell the leader up to which message all came in, once for each
                    constexpr uint32_t kConfirm = 41, kConfirmSize = 4;
                    const uint32_t last = Load32(session + kNextMessage) - 1;
                    if (last != Load32(session + kConfirmed))
                    {
                        Store32(found, last);
                        Call(ctx, base, simulation_view_send, leader, kConfirm, kConfirmSize, found, 1u);
                        Store32(session + kConfirmed, last);
                    }
                }
        }
    }
    // Every connection does its own work
    Store32(walk + 4, 0);
    Store32(walk, kToAll);
    uint32_t result = 0;
    while (True(result = Call(ctx, base, masked_entry_next, session, walk, found)))
        Call(ctx, base, simulation_view_check_parts, Load32(found));
    return result;
})

// Helps a player with aiming, as games with thumbsticks do: when something that can be attacked is close to where the player aims, the shots go
// a bit toward it, and ahead of it if it moves.
//   In:  r3 player; r4 the aim {.., +4 on which object, or -1, +8 at which part of it, .., +20 how far beside that, +32 bits: 1 passed on when the
//        weapon's help is looked up, 4 +4 is used}; r5 what is shot (tag), or -1; r6 1: the first kind of help, for some weapons; r7 where shots
//        begin; r8 the place to use instead when something is very near; r9 the direction, which is changed
//   Out: *r9 = the new direction; r3 = 1 if it is fully on a target. The player then remembers which (+656), and when (+660)
// (name unconfirmed)
H3_REPLACE_INT(8209B368, player_help_aiming, {
    constexpr uint32_t kUnit = 40, kTeam = 312, kLastTarget = 656, kLastTargetTime = 660;  // in a player
    constexpr uint32_t kPlayerSize = 880, kSeat = 582;
    constexpr uint32_t kFarAway = 0x82033558, kNear = 0x820242D4, kVeryNear = 0x820242D8;  // 128, 3 and 2
    constexpr uint32_t kStartPart = 0x820265BC, kLeastTurn = 0x82783394;
    const uint32_t playerHandle = ctx.r3.u32, aim = ctx.r4.u32, projectile = ctx.r5.u32, isFirstKind = ctx.r6.u32;
    const uint32_t startAt = ctx.r7.u32, nearStartAt = ctx.r8.u32, directionAt = ctx.r9.u32;
    const uint32_t player = TlsElement(ctx, kPlayers, playerHandle, kPlayerSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 624);
    const uint32_t look = frame.Address(0), best = frame.Address(16), way = frame.Address(32), ahead = frame.Address(48);
    const uint32_t partPlace = frame.Address(64), eyes = frame.Address(80), rayStart = frame.Address(96), ray = frame.Address(112);
    // How this weapon helps {.., +28 angle by which the shots can turn, +32 bits, .., +52 a place}
    const uint32_t help = frame.Address(128);
    // What it found {which, .., +8 place, +20 how it moves, .., +52 a byte: can't be used, .., +80 how far, .., +88 and +92 how much help}
    const uint32_t target = frame.Address(192);
    const uint32_t hit = frame.Address(304);  // {.., +4 which part of the way, +8 place, .., +32 on what}
    const double zero = Real(kZero), one = Real(kOne);
    // Makes a direction one long. One that has no length becomes `instead`
    const auto Normalize = [&](uint32_t direction, uint32_t instead) {
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 == zero)
            Copy(direction, instead, 12);
    };

    // What the player's body aims with, and what the outermost thing it belongs to, such as a vehicle, is linked with
    const uint32_t shooter = Call(ctx, base, unit_get_aiming_object, Load32(player + kUnit));
    uint32_t probe = kNone;
    if (shooter != kNone)
    {
        uint32_t outer = shooter;
        for (uint32_t i = shooter; i != kNone; i = Load32(Data(ctx, i) + 16))
            outer = i;
        probe = Call(ctx, base, object_get_lightmap_probe, outer);
    }
    const uint32_t otherHelp = Load32(aim + 32) & 1;
    Store8(help, 0);
    if (!True(Call(ctx, base, unit_get_aim_help, shooter, otherHelp, uint32_t(Byte(Data(ctx, shooter) + 656)), help)))
        return 0;  // this weapon has no such help

    // From where and to where the player looks
    const uint32_t unit = Load32(player + kUnit);
    if (Call(ctx, base, unit_is_seen_in_third_person, unit, way) == 0)
        Call(ctx, base, unit_get_view, unit, eyes, look);
    else
        Call(ctx, base, following_camera_get_place, unit, eyes, look);
    if ((Load32(aim + 32) & 4) != 0)
    {
        if (const uint32_t aimedAt = Load32(aim + 4); aimedAt != kNone && Call(ctx, base, object_try_and_get_and_verify_type, aimedAt,
            kNone) != 0)
        {
            // It is locked on something: straight to that
            Call(ctx, base, object_get_marker_position, aimedAt, Load32(aim + 8), partPlace);
            const Vector part = ReadVector(partPlace), beside = ReadVector(aim + 20);
            const Vector place = {Single(beside.x + part.x), Single(beside.y + part.y), Single(beside.z + part.z)};
            WriteVector(look, Difference(place, ReadVector(eyes)));
            Call(ctx, base, vector3d_normalize, look);
        }
    }

    // Two directions to begin with: `best` to where the target is, `ahead` to where it will be when the shot arrives. Without a target, both are
    // the old direction
    Copy(best, directionAt, 12);
    Copy(ahead, directionAt, 12);
    double howMuch = zero;
    uint32_t targetObject = kNone;
    const uint32_t team = Load32(player + kTeam), owner = Call(ctx, base, unit_find_vehicle_or_turret, Load32(player + kUnit));
    const bool hasTarget = True(Call(ctx, base, target_can_be_reached, help, eyes, look, probe, owner, team, aim, target));
    if (hasTarget && Load8(target + 52) == 0)
    {
        const Vector start = ReadVector(startAt), place = ReadVector(target + 8);
        WriteVector(best, Difference(place, start));
        Normalize(best, directionAt);
        howMuch = Real((isFirstKind & 0xFF) != 0 ? target + 88 : target + 92);
        targetObject = Load32(target);
        if (projectile != kNone)
        {
            ctx.f1.f64 = Real(target + 80);
            Call(ctx, base, projectile_get_travel_time, projectile);
            const double needed = ctx.f1.f64, most = Real(TagData(projectile) + 620);
            const double seconds = most > needed ? needed : most;
            WriteVector(ahead, Difference(Along(place, ReadVector(target + 20), seconds), start));
            Normalize(ahead, best);
        }
    }

    // What does the player look at? The shots should go there, even though they don't begin at the eyes. The search begins a bit in front of the
    // eyes, so that it doesn't find the player's own body
    {
        const Vector eye = ReadVector(eyes), direction = ReadVector(look), offset = Difference(ReadVector(help + 52), eye);
        double before = Single(offset.y * direction.y);
        before = Single(offset.z * direction.z + before);
        before = Single(offset.x * direction.x + before);
        before = Single(before * Real(kStartPart));
        if (!(before > zero))
            before = zero;
        constexpr uint32_t kAlsoHit = 0x00202000;  // two more kinds of things than usual
        const uint64_t whatToHit = uint64_t(Load32(kLineTestShot) | kAlsoHit) << 32 | Load32(kLineTestShot + 4);
        Store64(way, whatToHit);
        Store16(hit + 32, kNone);
        const double far = Real(kFarAway);
        WriteVector(ray, {Single(direction.x * far), Single(direction.y * far), Single(direction.z * far)});
        WriteVector(rayStart, Along(eye, direction, before));
    }
    const uint32_t ignored = Call(ctx, base, unit_find_vehicle_or_turret, Load32(player + kUnit));
    Call(ctx, base, collision_test_vector, Whole{Load64(way)}, 0u, rayStart, ray, ignored, kNone, kNone, hit);
    const double distance = Single(Real(hit + 4) * Real(kFarAway));
    Copy(look, startAt, 12);
    Vector from = ReadVector(look);
    if (distance < Real(kNear))
    {
        // Something is so near that the difference matters: go over to the other place, completely below 2 units
        const double part = Single(one - Unit(Single(distance - Real(kVeryNear))));
        from = Along(from, Difference(ReadVector(nearStartAt), ReadVector(startAt)), part);
    }
    WriteVector(way, Difference(ReadVector(hit + 8), from));
    Normalize(way, directionAt);

    // Everything between `best` and `ahead` hits the target. Take what is nearest to where the player wants to shoot
    const Vector first = ReadVector(best), change = Difference(ReadVector(ahead), first);
    WriteVector(partPlace, change);
    Copy(look, partPlace, 12);
    Call(ctx, base, vector3d_normalize, look);
    const double length = ctx.f1.f64;
    if (length > Real(kAlmostNothing))
    {
        const Vector wish = Difference(ReadVector(way), first), line = ReadVector(look);
        double along = Single(line.z * wish.z);
        along = Single(wish.x * line.x + along);
        along = Single(line.y * wish.y + along);
        if (along > zero)
        {
            if (along < length)
            {
                WriteVector(look, Along(first, change, Single(along / length)));
                Normalize(look, best);
                Copy(best, look, 12);
            }
            else
                Copy(best, ahead, 12);
        }
    }
    // Then go only a part of the way there
    ctx.f1.f64 = howMuch;
    Call(ctx, base, vector3d_blend_normalize, way, best, 0u, look);

    // Calls the function that turns a direction by at most this angle
    const auto TurnToward = [&](uint32_t wanted, uint32_t now, double angle, uint32_t to) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        return Call(ctx, base, vector3d_turn_toward, wanted, now, 0u, 0u, to);
    };
    const double mostTurn = Real(help + 28);
    // In a seat the weapon is part of the vehicle, and can't jump to a new direction
    const auto SitsInSeat = [&] {
        const uint32_t now = Load32(player + kUnit);
        if (now == kNone)
            return true;
        const uint32_t body = Data(ctx, now);
        return Load32(body + 16) != kNone && Load16(body + kSeat) != 0xFFFF;
    };
    bool hasArrived = true;
    if (SitsInSeat())
    {
        const double least = Real(kLeastTurn);
        hasArrived = !True(TurnToward(look, directionAt, least > mostTurn ? least : mostTurn, directionAt));
    }
    else
    {
        constexpr uint32_t kIsLimited = 0x40;
        if ((Load32(help + 32) & kIsLimited) != 0)
            TurnToward(look, way, mostTurn, look);
        Copy(directionAt, look, 12);
    }
    if (howMuch < one || !hasArrived)
        return 0;
    Store32(player + kLastTarget, targetObject);
    Store32(player + kLastTargetTime, Load32(TlsSlot(ctx, kGameTime) + 12));
    return 1;
})

// Finds the objects near a place. The level is divided into rooms (clusters), and each has a list of what is in it, so only the rooms close to
// the place have to be looked at.
//   In:  r3 which lists: 1 things that move, 2 things that stay, 0 both; r4 which types of objects, one bit each, 0 all; r5 address of the room
//        that the place is in; r6 the place; f1 how far around it; r8 where to put the objects; r9 how many fit there
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(820A0D80, objects_find_near, {
    constexpr uint32_t kMoving = 12, kStaying = 24;  // slots: {table of entries, .., +8 the first entry for each room}
    constexpr uint32_t kSearchSize = 16392;
    constexpr uint32_t kMostRooms = 256;
    const uint32_t types = ctx.r4.u32 != 0 ? ctx.r4.u32 : kNone, lists = ctx.r3.u32 != 0 ? ctx.r3.u32 : kNone;
    const uint32_t room = ctx.r5.u32, place = ctx.r6.u32, objectsAt = ctx.r8.u32;
    const int32_t most = int16_t(ctx.r9.u32);
    const double radius = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 672);
    const uint32_t rooms = frame.Address(16);
    const int32_t roomCount = int32_t(Call(ctx, base, clusters_find_connected, uint32_t(Load16(room)), place, room, kMostRooms, rooms, 0u));
    int32_t count = 0;

    // A large object can be in several rooms, but should be found once. So each search has a number, and notes it at every object it has seen
    // {+0 1: active, +4 the number, +8 a word for each object}
    const uint32_t search = kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kSearchSize;
    const uint32_t number = Load32(search + 4) + 1;
    Store8(search, 1);
    Store32(search + 4, number);

    // Looks at everything on one list of a room. False if there is no more space for objects.
    // An entry: {.., +4 the object, +8 the next entry, +12 its type, .., +16 its middle, +28 its size}
    const auto SearchList = [&](uint32_t slot, uint32_t roomNumber, bool asksForOwner) {
        const uint32_t list = Load32(ctx.r13.u32) + slot;
        uint32_t entry = Load32(Load32(list + 8) + uint32_t(int32_t(int16_t(roomNumber))) * 4);
        while (entry != kNone)
        {
            const uint32_t table = Load32(list), record = Load32(table + 68) + (entry & 0xFFFF) * Load32(table + 36);
            const uint32_t object = Load32(record + 4);
            entry = Load32(record + 8);
            if (object == kNone)
                break;
            if ((ShiftBit(uint32_t(Byte(record + 12))) & types) == 0)
                continue;
            const uint32_t mark = search + 8 + (object & 0xFFFF) * 4;
            const bool isSeen = Load32(mark) == number;
            Store32(mark, number);
            if (isSeen)
                continue;
            // Do the two spheres touch? Compared without a root: both sides are squares
            const Vector way = Difference(ReadVector(record + 16), ReadVector(place));
            const double reach = Single(Real(record + 28) + radius);
            double distance = Single(way.y * way.y);
            distance = Single(way.z * way.z + distance);
            distance = Single(way.x * way.x + distance);
            if (distance > Single(reach * reach))
                continue;
            // Not those that belong to a player in one certain kind of game
            if (asksForOwner && True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)))
                continue;
            if (count >= most)
                return false;
            Store32(objectsAt + uint32_t(count) * 4, object);
            ++count;
        }
        return true;
    };
    for (int32_t i = 0; i < roomCount; ++i)
    {
        const uint32_t roomNumber = Load16(rooms + uint32_t(i) * 2);
        if ((lists & 1) != 0 && !SearchList(kMoving, roomNumber, true))
            break;
        if ((lists & 2) != 0 && !SearchList(kStaying, roomNumber, false))
            break;
    }
    Store8(search, 0);
    return uint32_t(int32_t(int16_t(count)));
})

// Reads what happened in one tick, as the leading console sent it: what each player pressed, who came or went, and what changed in the world.
// Everything is packed bit by bit, without space between.
//   In:  r3 where to read from {.., +8 how many bytes, .., +20 1: it read past the end, +24 how many bits were read}; r4 where to put it {tick, +4
//        bits for its kind, +8 players with input, one bit each, +12 .., +16 input, 116 bytes each, .., +1872 players whose place is sent, +1876
//        and +1940 those, .., +3924 a change of the options, .., +4028 changes of players, +4032 .., +5184 .., +5192 .., +5232 and +5260
//        two lists of changes in the world}
//   Out: r3 = 1 if all of it makes sense. If not, the two lists are given back
// (name unconfirmed)
H3_REPLACE_INT(820A5A00, simulation_update_read, {
    const uint32_t stream = ctx.r3.u32, update = ctx.r4.u32;
    const uint32_t firstList = update + 5232, secondList = update + 5260;
    GuestFrame frame(ctx, base, 208);
    const uint32_t unused = frame.Address(0);
    bool isGood = true;
    // Read it from the message, each number with as many bits as it was written with
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto Bit = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    // Reads a part with a function of its own. After the first mistake there is no sense in reading more, but the simple numbers are still read
    const auto Part = [&](h3::native::GuestFunction read, auto... values) {
        isGood = isGood && True(Call(ctx, base, read, values...));
    };

    // The tick, its kind, and who has pressed something
    Store32(update, Bits(32));
    Store16(update + 4, Bits(4));
    Store32(update + 8, Bits(16));
    Store32(update + 12, Bits(27));
    for (uint32_t i = 0; i < 16; ++i)
        if ((Load32(update + 8) >> i & 1) != 0)
            Part(player_action_read, stream, update + 16 + i * 116);
    // Whose place is sent, and the places
    Store32(update + 1872, Bits(16));
    for (uint32_t i = 0; i < 16; ++i)
        if ((Load32(update + 1872) >> i & 1) != 0)
        {
            Store32(update + 1876 + i * 4, Bits(32));
            Part(message_read_player_state, stream, update + 1940 + i * 124);
        }
    // A change of the match's options, if there is one
    const uint32_t hasOptions = Bit();
    Store8(update + 3924, hasOptions);
    if (True(hasOptions))
        Part(message_read_addresses, stream, update + 3928);
    // Who has come, gone or changed
    Store32(update + 4028, Bits(16));
    for (uint32_t i = 0; i < 16; ++i)
        if ((Load32(update + 4028) >> i & 1) != 0)
            Part(motion_read, stream, update + 4032 + i * 72, 0u);
    const uint32_t hasMore = Bits(1);
    Store32(update + 5192, hasMore);
    if ((hasMore & 1) != 0)
        Part(message_read_player_request, stream, update + 5196);
    Store32(update + 5184, Bits(32));
    Store32(update + 5188, Bits(32));
    if (True(Bit()))
        Part(message_read_numbers, stream, unused);  // read, but not used
    // What has changed in the world: things that came, and things that have gone
    Part(block_list_read, firstList, stream);
    Part(block_list_read, secondList, stream);

    // Was there enough to read, and can the numbers be true?
    isGood = isGood && int32_t(Load32(stream + 24)) <= int32_t(Load32(stream + 8) << 3) && Load8(stream + 20) == 0;
    isGood = isGood && int32_t(Load32(update + 5184)) >= 0 && int32_t(Load32(update)) >= 0 && (Load16(update + 4) & 0xFFF0) == 0;
    if (isGood)
        return 1;
    // It makes no sense: throw the lists away
    for (const uint32_t list : {firstList, secondList})
        if (Load8(list) != 0)
        {
            Call(ctx, base, message_list_empty, list);
            Store8(list, 0);
        }
    return 0;
})

// Is a task of an AI objective open now, so that squads may be sent there? The people who made the level gave conditions for that: how many may
// take part, how strong they must still be, and a piece of script.
//   In:  r3 which objective; r4 which of its tasks; r5 where the number of squads that are there already is, or 0; r6 1: also note what comes out;
//        r7 where to put if it is over for good (1), or 0
//   Out: r3 = not 0: open; *r7
// (name unconfirmed)
H3_REPLACE_INT(820AA658, objective_task_is_open, {
    constexpr uint32_t kWasOpened = 1, kIsOver = 2, kIsOpen = 32;  // bits in a task's state (+10)
    constexpr uint32_t kOnceOpenStays = 1, kOnceClosedStays = 2, kOnlyFirst = 8, kIsOff = 0x400;  // bits in a task (+0)
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, squadsAt = ctx.r5.u32, noteAt = ctx.r6.u32, overAt = ctx.r7.u32;
    const auto State = [&](uint32_t inObjective, uint32_t which) {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, inObjective, 10) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + which))) * 56;
    };
    const uint32_t scenario = Load32(kScenario);
    const uint32_t tasks = Load32(Load32(scenario + 1824) + uint32_t(int32_t(int16_t(objective))) * 20 + 12);
    const uint32_t definition = tasks + uint32_t(int32_t(int16_t(task))) * 204, state = State(objective, task);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    if (overAt != 0)
        Store8(overAt, 0);
    const auto End = [&](uint32_t isOpen, bool isOver) {
        if (overAt != 0)
            Store8(overAt, isOver ? 1 : 0);
        return isOpen;
    };
    const uint32_t before = Load16(state + 10), bits = Load16(definition);
    if ((before & kIsOver) != 0)
        return End(0, true);
    // Not at this difficulty, or not at all
    const uint32_t game = TlsSlot(ctx, kGame);
    const int32_t difficulty = Load32(game + 16) == 1 ? Short(game + 332) : 1;
    if ((ShiftBit(uint32_t(difficulty)) & uint32_t(Short(definition + 4))) != 0 || (bits & kIsOff) != 0)
        return End(0, false);

    // Did more die in it than it may cost?
    const auto LostTooMany = [&] {
        const int32_t most = Short(definition + 172);
        return most > 0 && Short(state + 4) >= most;
    };
    // Are those who are left in the squads of this task too weak? The average counts squads by their size
    const auto IsTooWeak = [&] {
        const double least = Real(definition + 176), zero = Real(kZero);
        if (least < zero)
            return false;
        double strength = zero, members = zero;
        bool hasSquad = false;
        int32_t i = Short(TlsElement(ctx, tls::kObjectives, objective, 10) + 4);
        while (i != -1)
        {
            const uint32_t squad = TlsElement(ctx, tls::kSquads, uint32_t(i), 176);
            if (Short(squad + 98) == int16_t(task))
            {
                const double size = Real(squad + 8);
                hasSquad = true;
                members = Single(size + members);
                strength = Single(Real(squad + 24) * size + strength);
            }
            i = Short(squad + 168);
        }
        if (!hasSquad)
            strength = Real(kOne);
        else if (members > zero)
            strength = Single(strength / members);
        return strength < least;
    };
    // Did enough take part in it already, and all of them left?
    const auto WasUsedUp = [&] {
        if (squadsAt == 0 || Load16(squadsAt) != 0)
            return false;
        const int32_t sofar = Short(state + 30), most = Short(definition + 162);
        return sofar > 0 && ((bits & kOnlyFirst) != 0 || (most > 0 && sofar >= most));
    };
    uint32_t isOpen = 0;
    bool isOver = false;
    if (LostTooMany() || IsTooWeak() || WasUsedUp())
        isOver = true;
    else if ((before & kWasOpened) == 0)
    {
        // Ask the script. Its answer, yes or no, is in the highest byte
        isOpen = 1;
        const int32_t script = Short(definition + 160);
        if (script >= 0 && script < int32_t(Load32(scenario + 1012)))
            isOpen = Call(ctx, base, script_evaluate_for_unit, Load32(Load32(scenario + 1016) + uint32_t(script) * 52 + 36)) >> 24;
        if (True(noteAt))
        {
            const uint32_t bitsNow = Load16(definition);
            if ((bitsNow & kOnceOpenStays) != 0 && isOpen != 0)
                Store16(state + 10, Load16(state + 10) | kWasOpened);
            else if ((bitsNow & kOnceClosedStays) != 0 && isOpen == 0)
                isOver = true;
        }
    }
    else
        isOpen = 1;

    if (!True(noteAt))
        return End(isOpen, isOver);
    if (isOpen == 0)
    {
        if (isOver && (Load16(state + 10) & kIsOver) == 0)
        {
            // Close it, and all the smaller tasks that are parts of it
            Call(ctx, base, objective_task_run_script, objective, task);
            const uint32_t walk = frame.Address(0);  // {objective, +2 how deep, +4 the next task, +6 this one}
            Store16(walk, objective);
            Store16(walk + 2, 0);
            Store16(walk + 6, kNone);
            Store16(walk + 4, Load16(definition + 142));
            while (Call(ctx, base, scenario_tree_iterator_next, walk) != 0)
            {
                const uint32_t inObjective = Load16(walk), part = Load16(walk + 6);
                if ((Load16(State(inObjective, part) + 10) & kIsOver) == 0)
                    Call(ctx, base, objective_task_run_script, inObjective, part);
            }
        }
    }
    else
        Store16(state + 10, Load16(state + 10) | kIsOpen);
    return End(isOpen, isOver);
})

// Lets a clump (AI characters who fight together) talk about what they notice. Of everything new that they know, only the most important thing is
// said, by the one who can say it best. Then they may also call out to enemies who hide or whom nobody saw for some time.
//   In:  r3 clump {.., +28 its first target, +32 its first character, .., +81 1: somebody spoke, +84 how important that was}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820ACE68, clump_update_talk, {
    constexpr uint32_t kClumpSize = 264, kActorSize = 2700, kPropSize = 60, kTargetSize = 196;
    constexpr uint32_t kNextActor = 112, kFirstProp = 100, kBody = 20;  // in a character
    // What one character knows about a target {.., +3 how important, +4 what to say, +5 ticks to wait, .., +12 the target, +16 its object, .., +31
    // bits, .., +36 the next}
    constexpr uint32_t kImportance = 3, kSays = 4, kDelay = 5, kTarget = 12, kObject = 16, kBits = 31, kNextProp = 36;
    constexpr uint32_t kIsReady = 2;
    constexpr int32_t kMostImportant = 5;
    constexpr uint32_t kSpeakerSize = 100;
    constexpr uint32_t kLeastChance = 0x82022DBC, kThreeSeconds = 0x820242D4;
    const uint32_t clumpHandle = ctx.r3.u32;
    uint32_t result = clumpHandle;
    // The settings for talking: {shortest, +4 longest time between calls}
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0 || int32_t(Load32(globals + 200)) <= 0)
        return result;
    const uint32_t settingsTag = Load32(Load32(globals + 204) + 120);
    if (settingsTag == kNone)
        return result;
    const uint32_t settings = TagData(settingsTag);
    if (settings == 0)
        return result;

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 10320);
    const uint32_t foundAt = frame.Address(0), countAt = frame.Address(4), about = frame.Address(32);
    const uint32_t speech = frame.Address(64), speakers = frame.Address(144);
    const uint32_t clump = TlsElement(ctx, kActorSquads, clumpHandle, kClumpSize);
    const auto ActorAt = [&](uint32_t handle) { return TlsElement(ctx, kActors, handle, kActorSize); };
    const auto Target = [&](uint32_t handle) { return TlsElement(ctx, kTargets, handle, kTargetSize); };
    const auto TicksPerSecond = [&] { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); };
    // Rounds seconds or ticks to whole ticks
    const auto ToTicks = [](double ticks) { return uint32_t(objects::TruncateToInt32(ticks)); };
    // Calls `act` for all that a character knows
    const auto ForEachProp = [&](uint32_t actor, const auto& act) {
        for (uint32_t i = Load32(actor + kFirstProp); i != kNone;)
        {
            const uint32_t prop = TlsElement(ctx, kProps, i, kPropSize);
            i = Load32(prop + kNextProp);
            act(prop);
        }
    };
    const auto ForEachActor = [&](const auto& act) {
        for (uint32_t i = Load32(TlsElement(ctx, kActorSquads, clumpHandle, kClumpSize) + 32); i != kNone;)
        {
            const uint32_t actor = ActorAt(i);
            i = Load32(actor + kNextActor);
            act(actor);
        }
    };
    // Can anybody say something about this target now? `to`: where to put how important it is, or 0
    const auto CanTalkAbout = [&](uint32_t prop, int32_t importance, uint32_t to) {
        result = Call(ctx, base, clump_choose_line_for_change, clumpHandle, Load32(prop + kTarget), 0u, uint32_t(importance), 0u, to);
        return True(result);
    };

    // What is the most important thing for which the waiting time has just ended?
    int32_t most = 0;
    uint32_t howImportant = 0;
    ForEachActor([&](uint32_t actor) {
        ForEachProp(actor, [&](uint32_t prop) {
            const uint32_t left = Load8(prop + kDelay);
            if (left == 0)
                return;
            Store8(prop + kDelay, left - 1);
            if (left != 1)
                return;
            Store8(prop + kBits, Load8(prop + kBits) | kIsReady);
            const int32_t importance = Byte(prop + kImportance);
            if (importance <= most)
                return;
            Store32(foundAt, 0);
            if (CanTalkAbout(prop, importance, foundAt))
            {
                most = Byte(prop + kImportance);
                howImportant = Load32(foundAt);
            }
        });
    });
    if (most > 0)
    {
        // Collect everybody who could say something that important
        Store16(countAt, 0);
        ForEachActor([&](uint32_t actor) {
            if (Load32(actor + kBody) == kNone)
                return;
            ForEachProp(actor, [&](uint32_t prop) {
                if (Byte(prop + kImportance) != most || !CanTalkAbout(prop, most, 0))
                    return;
                // Some things to say need to know what they are about {kind, .., +8 which object}
                constexpr uint32_t kAboutObject = 3;
                for (uint32_t i = 0; i < 24; i += 4)
                    Store32(about + i, 0);
                uint32_t aboutUsed = 0;
                if (Load8(prop + kImportance) == kMostImportant)
                {
                    Store32(about, kAboutObject);
                    Store32(about + 8, Load32(prop + kObject));
                    aboutUsed = about;
                }
                if (Load8(prop + kSays) != 0)
                {
                    Call(ctx, base, speech_event_begin, speech, uint32_t(Byte(prop + kSays)), Load32(actor + kBody), Load32(prop + kObject),
                        kNone, kNone, aboutUsed);
                    result = Call(ctx, base, ai_dialogue_find_fitting, speech, speakers, countAt);
                }
                Store8(prop + kBits, Load8(prop + kBits) | kIsReady);
            });
        });
        // One of them speaks
        if (const uint32_t count = Load16(countAt); int16_t(count) > 0)
        {
            result = Call(ctx, base, speech_pick_line, speakers, count);
            const int32_t chosen = int16_t(result);
            if (chosen != -1 && most == kMostImportant)
            {
                const uint32_t speaker = speakers + uint32_t(chosen) * kSpeakerSize;
                if (Load32(speaker + 68) != 0 && Load32(speaker + 76) != kNone)
                {
                    // Now everybody knows about this one
                    result = Call(ctx, base, clump_find_prop_of, clumpHandle, Load32(speaker + 76));
                    if (result != kNone)
                    {
                        const uint32_t target = Target(result);
                        Store8(target + 51, Load8(target + 51) | 1);
                    }
                }
                Store8(clump + 81, 1);
            }
        }
        if (int32_t(howImportant) > 0)
            Store32(clump + 84, howImportant);
    }

    // Whatever was ready is done now. But some characters repeat one kind of remark, so for those the waiting time begins again
    ForEachActor([&](uint32_t actor) {
        // How likely that is comes from the character's definition, or from the one that it is based on
        double chance = Real(kLeastChance);
        for (uint32_t tag = Load32(actor + 92); tag != kNone;)
        {
            const uint32_t definition = TagData(tag);
            if (int32_t(Load32(definition + 312)) > 0)
            {
                const uint32_t talk = Load32(definition + 316);
                if (talk != 0 && !(Real(talk) < Real(kLeastChance)))
                    chance = Real(talk);
                break;
            }
            tag = Load32(definition + 16);
        }
        ForEachProp(actor, [&](uint32_t prop) {
            constexpr uint32_t kCanRepeat = 3;
            if ((Load8(prop + kBits) & kIsReady) == 0)
                return;
            bool isDone = true;
            if (Load8(prop + kSays) == kCanRepeat)
            {
                result = TlsSlot(ctx, kTargets);
                if ((Load8(Target(Load32(prop + kTarget)) + 51) & 1) == 0)
                {
                    result = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16;
                    if (!(Single(Single(double(result)) * Real(kRandomToUnit)) < chance))
                    {
                        isDone = false;
                        Store8(prop + kDelay, ToTicks(Single(TicksPerSecond() + Real(kHalf))));  // one second
                    }
                }
            }
            if (isDone)
            {
                Store8(prop + kImportance, 0);
                Store8(prop + kSays, 0);
            }
            Store8(prop + kBits, Load8(prop + kBits) & ~kIsReady);
        });
    });

    // The first character stands for all of them when they call out to an enemy
    const uint32_t leader = Load32(clump + 32);
    if (leader == kNone)
        return result;
    const uint32_t leaderData = ActorAt(leader);
    if (Load32(leaderData + kBody) == kNone)
        return result;
    // A time that counts down to 0. True as long as it isn't there. A negative one stays as it is: that means never
    const auto MustWait = [](uint32_t timer) {
        if (const int32_t left = Short(timer); left > 0)
            Store16(timer, uint32_t(left - 1));
        return Load16(timer) != 0;
    };
    // Says something to or about this target, if somebody is near enough
    const auto CallOut = [&](uint32_t target, uint32_t handle, uint32_t what) {
        result = Call(ctx, base, clump_line_fits_situation, clumpHandle, handle, 3u);
        if (!True(result))
            return false;
        Call(ctx, base, speech_event_begin, speech, what, Load32(leaderData + kBody), Load32(target + 8), kNone, kNone, 0u);
        result = Call(ctx, base, ai_dialogue_say_fitting, speech);
        return true;
    };
    for (uint32_t next = Load32(clump + 28); next != kNone;)
    {
        constexpr uint32_t kSearchesFor = 89, kLostSight = 81;  // what to say
        constexpr uint32_t kSearchTimer = 56, kLostTimer = 54;
        const uint32_t handle = next, target = Target(handle);
        next = Load32(target + 28);
        if (Load8(target + 43) == 0)
            continue;
        const int32_t awareness = Short(target + 20);
        const bool isHiding = (Load8(target + 50) & 2) != 0 && (Load8(target + 51) & 2) == 0 && (Load16(target + 48) & 0x80) != 0 &&
                              awareness >= 8 && awareness <= 11;
        if (isHiding && !MustWait(target + kSearchTimer))
        {
            if (CallOut(target, handle, kSearchesFor))
                Store8(target + 51, Load8(target + 51) | 2);  // only once
            else
                Store16(target + kSearchTimer, ToTicks(Single(TicksPerSecond() * Real(kThreeSeconds) + Real(kHalf))));
        }
        if (Short(target + 20) < 7)
            continue;
        const uint32_t watcher = Load32(target + 36);
        if (watcher != kNone && Short(ActorAt(watcher) + 770) < 3)
            continue;
        if (MustWait(target + kLostTimer))
            continue;
        CallOut(target, handle, kLostSight);
        // The next time comes after a random time between the two in the settings
        const double shortest = Real(settings), range = Single(Real(settings + 4) - shortest);
        const uint32_t random = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16;
        const double seconds = Single(Single(Single(double(random)) * Real(kRandomToUnit)) * range + shortest);
        Store16(target + kLostTimer, seconds > Real(kZero) ? ToTicks(Single(TicksPerSecond() * seconds + Real(kHalf))) : kNone);
    }
    return result;
})
