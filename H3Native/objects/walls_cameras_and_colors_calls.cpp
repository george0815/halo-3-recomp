// Who holds which controller, what a sound has to pass on its way to a listener, where a sound of an object is, the cameras and how they
// glide from one place to another, and a player's colors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sine of f1
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine of f1
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820FB3F8, game_audibility_lookup_new);
H3_GAME_FUNCTION(820FB5B0, game_audibility_get_room_distance);
H3_GAME_FUNCTION(820FE0B0, object_get_total_velocity);
H3_GAME_FUNCTION(82122710, point_get_depth_in_water);
H3_GAME_FUNCTION(8212A4A0, camera_set_director);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821F3228, copy_writer_check);
H3_GAME_FUNCTION(821F4698, kept_memory_release);
H3_GAME_FUNCTION(821F7290, player_set_local_place);
H3_GAME_FUNCTION(821F74F0, user_set_unit);  // user_ambience_change
H3_GAME_FUNCTION(821FBD20, cluster_portal_get_audibility);
H3_GAME_FUNCTION(822002E8, zone_set_portal_map_offset);
H3_GAME_FUNCTION(822008F0, player_controller_claim);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82202C80, shared_entries_clear);
H3_GAME_FUNCTION(82203208, camera_view_prepare);
H3_GAME_FUNCTION(822032F0, camera_prepare);
H3_GAME_FUNCTION(82205690, camera_aim_through_crosshair);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(8239D920, object_get_change_colors);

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

    constexpr uint32_t kCameraSize = 968;  // slot: a camera for each player here
    constexpr uint32_t kUsers = 4;               // how many can play on one console
    constexpr uint32_t kTiny = 0x8203AA78;       // 0.001
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;  // two directions
    constexpr uint32_t kUsualView = 0x82761454;  // how wide a camera usually sees
    // One piece of memory that is kept for the next one who needs as much {.., +12348 the memory, +12352 its size}
    constexpr uint32_t kKept = kLevelCopying + 12348, kKeptSize = kKept + 4;

    void Clear(uint32_t address, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(address + i, 0);
    }
}

// Waits until something that runs in the background has finished, and forgets it.
//   In:  r3 the work {.., +20 (byte) its answer}; r4 two words about it, which become 0
//   Out: r3 (byte) = the answer
// (name unconfirmed)
H3_REPLACE_INT(821F31C0, background_work_wait_and_forget, {
    const uint32_t work = ctx.r3.u32, about = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    while (!True(Call(ctx, base, copy_writer_check, work)))
        ;
    Store32(about, 0);
    Store32(about + 4, 0);
    return Load8(work + 20);
})

// Gets the kept piece of memory with a certain size: a new one if the size is another one than before.
//   In:  r3 how many bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F4628, kept_memory_get, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // There is one of that size already
    if (Load32(kKeptSize) == size)
        return size;
    Call(ctx, base, kept_memory_release);
    const uint32_t memory = Call(ctx, base, big_memory_get, 0u, 0u, size, kLevelCopyMemoryUser);
    Store32(kKept, memory);
    if (memory != 0)
        Store32(kKeptSize, size);
    return memory;
})

// Gives the kept piece of memory back.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F4698, kept_memory_release, {
    GuestFrame frame(ctx, base, 16);
    if (const uint32_t memory = Load32(kKept); memory != 0)
    {
        Call(ctx, base, big_memory_release, 0u, memory);
        Store32(kKept, 0);
        Store32(kKeptSize, 0);
    }
    return ctx.r3.u32;
})

// Gives a player one of the four places on this console, or takes it away.
//   In:  r3 which player; r4 which place, or -1: none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F7290, player_set_local_place, {
    // Who plays here {how many (16 bits), .., +4 the player of each place, +20 the object of each, .., +116 the place of each player}
    constexpr uint32_t kPlayerOf = 4, kObjectOf = 20, kPlaceOf = 116;
    const uint32_t player = ctx.r3.u32, place = ctx.r4.u32, unit = TlsElement(ctx, kPlayers, player, 880) + 40;
    GuestFrame frame(ctx, base, 64);
    const auto Local = [&] { return TlsSlot(ctx, tls::kPlayerMappingGlobals); };
    const uint32_t ofPlayer = kPlaceOf + (player & 0xFFFF) * 4, before = Load32(Local() + ofPlayer);
    // Nothing changes
    if (before == place)
        return player;
    if (place == kNone)
    {
        // Take it away, and the object with it
        const uint32_t object = kObjectOf + before * 4;
        if (Load32(Local() + object) != kNone)
        {
            Call(ctx, base, player_control_begin, before, kNone);
            Store32(Local() + object, kNone);
        }
        const uint32_t local = Local();
        Store32(local + kPlayerOf + before * 4, kNone);
        Store32(local + ofPlayer, kNone);
        Store16(local, Load16(local) - 1u);
        return ctx.r3.u32;
    }
    // Off the old place first, then onto the new one
    Call(ctx, base, player_set_local_place, player, kNone);
    const uint32_t local = Local();
    Store32(local + ofPlayer, place);
    Store32(local + kPlayerOf + place * 4, player);
    Store16(local, Load16(local) + 1u);
    return Call(ctx, base, user_set_unit, place, Load32(unit));
})

// Finds out how much is between a place where a sound comes from and a listener: walls, and doors between rooms.
//   In:  r3 which rooms belong together {how many parts, .., +8 a list for each part, 8 bytes each}; r4 a number for each group of rooms;
//        r5 the listener {.., +4 its place, +16 its room}; r6 the sound {.., +4 and +16 where the wall begins and ends, +28 and +32 the
//        same as parts of the way, +36 its place, +48 how much is in between, +52 .., +56 .., +60 .., +64 what is under it, .., +72 its
//        room, +76 (byte) it is everywhere in its room, +77 there is a wall, .., +79 (byte) search the simple way}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FB868, sound_find_walls, {
    constexpr uint32_t kFree = 0x82022DBC;                 // 0.1: so much longer may the way through the doors be
    constexpr uint64_t kWhatStops = uint64_t(2049) << 32;  // which things a line stops at
    const uint32_t groups = ctx.r3.u32, numbers = ctx.r4.u32, listener = ctx.r5.u32, sound = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t from = listener + 4, to = sound + 36;
    if (Load32(listener + 16) != Load32(sound + 72))
    {
        double held = zero;
        // The way there and back. Lines through the level: does one hit something, and after which part of the way (+4)?
        const uint32_t there = frame.Address(16), back = frame.Address(32), hitThere = frame.Address(48), hitBack = frame.Address(208);
        const uint32_t answer = frame.Address(8);
        const auto Line = [&](uint32_t start, uint32_t way, uint32_t hit) {
            Store16(hit + 32, 0xFFFF);
            return True(Call(ctx, base, collision_test_vector, Whole{kWhatStops}, 0u, start, way, kNone, kNone, kNone, hit));
        };
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(there + axis, Single(Real(to + axis) - Real(from + axis)));
        Store64(answer, kWhatStops);
        const bool isBlocked = Line(from, there, hitThere);
        if (Load8(sound + 79) == 0)
        {
            if (isBlocked)
            {
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(back + axis, ppc::Neg(Real(there + axis)));
                if (Line(to, back, hitBack))
                {
                    // From both sides: what is in between is the wall
                    const double farPart = Real(hitBack + 4), nearPart = Real(hitThere + 4);
                    held = Single(Single(one - farPart) - nearPart);
                    if (held > zero && !(held < one))
                        held = one;
                    if (held > zero)
                    {
                        Store8(sound + 77, 1);
                        for (uint32_t axis = 0; axis < 12; axis += 4)
                            StoreFloat(sound + 4 + axis, Single(Real(there + axis) * nearPart + Real(from + axis)));
                        StoreFloat(sound + 28, nearPart);
                        for (uint32_t axis = 0; axis < 12; axis += 4)
                            StoreFloat(sound + 16 + axis, Single(Real(back + axis) * farPart + Real(to + axis)));
                        StoreFloat(sound + 32, farPart);
                    }
                    else
                        held = zero;
                }
                else
                    held = Single(one - Real(hitThere + 4));
            }
        }
        else if (const uint32_t ours = Load16(listener + 16), its = Load16(sound + 72);
                 Load8(sound + 76) == 0 && ours != its && groups != 0)
        {
            // The simple way: how much longer is the way through the doors than the straight one?
            Call(ctx, base, game_audibility_get_room_distance, groups, ours, its);
            const double y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
            const double x = Single(Real(to) - Real(from));
            const double straight = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
            const double through = Single(straight + ctx.f1.f64), least = Real(kTiny);
            double more = Single(one - Single(straight / (through > least ? through : least)));
            if (Load16(hitThere + 90) != 0xFFFF)
                more = Single(more + Real(kHalf));
            const double usual = Real(kFree);
            held = !(more < usual) ? Single(more - usual) : zero;
        }

        // Rooms that belong together have no doors between them
        const auto GroupOf = [&](uint32_t roomAt) {
            if (Load32(groups) == 0)
                return -1;
            return Short(Load32(groups + uint32_t(Byte(roomAt) + 1) * 8) + Load8(roomAt + 1) * 2);
        };
        const uint32_t ourRoom = listener + 16, itsRoom = sound + 72;
        if (Load8(ourRoom) != 0xFF && Load8(itsRoom) != 0xFF && GroupOf(ourRoom) != GroupOf(itsRoom))
        {
            if (Load8(sound + 76) != 0)
            {
                StoreFloat(sound + 52, zero);
                StoreFloat(sound + 60, zero);
                Store16(sound + 64, 0xFFFF);
                StoreFloat(sound + 56, Real(numbers + uint32_t(GroupOf(itsRoom)) * 4));
            }
            else
            {
                Call(ctx, base, cluster_portal_get_audibility, groups, numbers, from, uint32_t(Load16(ourRoom)), to,
                    uint32_t(Load16(itsRoom)), answer);
                // Does the same background sound play in both rooms? A room is {which part of the level, which room of it}
                const auto Background = [](uint32_t roomAt) {
                    const uint32_t part = Load32(Load32(kScenario) + 24) + uint32_t(Byte(roomAt)) * 108;
                    return Load16(Load32(TagData(Load32(part + 12)) + 184) + Load8(roomAt + 1) * 220 + 30);
                };
                const bool isSame = Byte(ourRoom) == Byte(itsRoom) && Background(ourRoom) == Background(itsRoom);
                StoreFloat(sound + 52, isSame ? zero : Real(answer));
                StoreFloat(sound + 56, Real(answer + 4));
            }
        }
        StoreFloat(sound + 48, Single(Real(sound + 48) + held));
    }

    // What is under the sound, and how deep?
    if (Load8(sound + 72) != 0xFF)
    {
        const uint32_t ground = frame.Address(144);
        ctx.f1.f64 = zero;  // (takes the place of r5)
        Store16(ground + 60, 0xFFFF);
        if (True(Call(ctx, base, water_find_at, 1u, to, ctx.r5.u32, ground)))
        {
            Store16(sound + 64, Load16(ground + 60));
            Call(ctx, base, point_get_depth_in_water, to);
            StoreFloat(sound + 60, ctx.f1.f64);
        }
    }
    return ctx.r3.u32;
})

// Works out where in the level a sound of an object is now, and in which room.
//   In:  r3 the object; r4 the sound's tag; r5 where on the object {(byte) which part of its skeleton, or 255, +4 the place, +16 the
//        direction}; r6 what is filled in {.., +3 (byte) its upper half: who hears it, .., +12 place, +24 .., +40 how it moves, +52 the
//        room}
//   Out: r3 = 1, or 0 if it can't be heard now
// (name unconfirmed)
H3_REPLACE_INT(821FF7F0, object_sound_find_place, {
    constexpr uint32_t kBone = 52;
    constexpr uint32_t kHasRoom = 4099, kDoor = 7;  // kinds of objects: bits of those that move through rooms; a door
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32, where = ctx.r5.u32, result = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t seen = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (seen == 0 || True(Call(ctx, base, object_or_parent_is_hidden, object)))
        return 0;
    if ((Load32(seen + 276) & 4) != 0)
    {
        // Some kinds of sounds aren't made by an object like this
        const uint32_t soundClass = Call(ctx, base, sound_class_get, Byte(TagData(tag) + 2));
        if ((Load16(soundClass + 10) & 0x800) != 0)
            return 0;
    }
    const uint32_t hears = frame.Address(0), room = frame.Address(4), direction = frame.Address(8), groupsAt = frame.Address(32);
    Call(ctx, base, object_get_root_location, object, room);
    if (Load8(room) == 0xFF)
        return 0;
    const uint32_t kind = Load8(ObjectEntry(ctx, object) + 3), data = Data(ctx, object), place = result + 12;
    // Turn it as this part of the skeleton {scale, +4 three directions, +40 place} is turned
    const uint32_t part = Load8(where) == 0xFF ? 0 : Load8(where);
    const uint32_t bone = data + uint32_t(Short(data + 316)) + part * kBone;
    Call(ctx, base, matrix4x3_transform_point, bone, where + 4, place);
    const double x = Real(where + 16), y = Real(where + 20), z = Real(where + 24);
    for (uint32_t axis = 4; axis <= 12; axis += 4)
    {
        const double sum = Single(Real(bone + axis + 24) * z + Single(Real(bone + axis + 12) * y));
        StoreFloat(direction + axis - 4, Single(Real(bone + axis) * x + sum));
    }
    Call(ctx, base, node_rotation_from_direction, place, direction);
    Call(ctx, base, object_get_total_velocity, object, result + 40);

    // A door is between two rooms. Its sound is in the one from which the first listener here can hear it
    const auto FindDoorRoom = [&] {
        const int32_t door = Short(data + 562), level = Short(data + 566);
        if (door == -1)
            return;
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        uint32_t user = 0;
        while (user < kUsers && Load32(players + user * 4) == kNone)
            ++user;
        if (user == kUsers)
            return;
        const uint32_t listener = Load32(kSoundSystem) + user * 80 + 172;
        if (Load8(listener + 10) == 0 || Load8(listener + 4) == 0xFF)
            return;
        const uint32_t levelNow = Load32(kZoneSet);
        Call(ctx, base, game_audibility_lookup_new, groupsAt, Load32(kScenarioTagNumber), levelNow);
        const uint32_t groups = Load32(groupsAt);  // {.., +4 how many, .., +20 for each side of a door: one bit for each group}
        if (groups == 0)
            return;
        const int32_t group = Short(Load32(groupsAt + 8 + uint32_t(Byte(listener + 4)) * 8) + Load8(listener + 5) * 2);
        const uint32_t sides = Call(ctx, base, zone_set_portal_map_offset, level, door) * 2;
        const uint32_t words = uint32_t(int32_t(Load32(groups + 4) + 31) >> 5), bit = ShiftBit(uint32_t(group) & 31);
        const auto IsOnSide = [&](uint32_t side) {
            const uint32_t word = words * side + uint32_t(group >> 5);
            return (Load32(Load32(groups + 20) + word * 4) & bit) != 0;
        };
        uint32_t side = 0;
        if (!IsOnSide(sides))
        {
            if (!IsOnSide(sides + 1))
                return;
            side = 1;
        }
        // Which opening of the level is this door in? {which part of the level: 6 bits, which opening: 10 bits}
        const uint32_t scenario = Load32(kScenario);
        const uint32_t zone = Load32(Load32(scenario + 88) + levelNow * 36 + 4);
        const uint32_t part = Load32(Load32(scenario + 64) + zone * 44 + 36) + uint32_t(level) * 24;
        const uint32_t both = (Load16(Load32(part + 16) + uint32_t(door) * 2) & 0x3FF) | uint32_t(level) << 10;
        const int32_t levelPart = int32_t(both << 16) >> 26, opening = int32_t(both << 22) >> 22;
        if (levelPart == -1)
            return;
        // The room behind that side of the opening
        Store8(room, uint32_t(levelPart));
        Store16(room + 2, 0xFFFF);
        const uint32_t partData = TagData(Load32(Load32(scenario + 24) + uint32_t(levelPart) * 108 + 12));
        Store8(room + 1, Load16(Load32(partData + 112) + uint32_t(opening) * 40 + side * 2));
    };
    if ((ShiftBit(kind) & kHasRoom) != 0)
    {
        if (object != kNone && True(Call(ctx, base, unit_does_action, object, 1u)))
            Call(ctx, base, cluster_reference_from_point, room, place);
    }
    else if (kind == kDoor)
        FindDoorRoom();

    // Who hears it: a number of 4 bits, which one function can change
    Store32(result + 52, Load32(room));
    Store8(hears, uint32_t(int32_t(Load8(result + 3) << 28) >> 28));
    if ((Load16(TagData(tag)) & 2) == 0)
        Call(ctx, base, player_controller_claim, object, hears, 0u);
    Store8(result + 3, Load8(hears) << 4 | (Load8(result + 3) & 0x0F));
    return 1;
})

// Changes how the cameras of this console work: free, or as the game says.
//   In:  r3 (byte) 1: free
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82201398, cameras_set_free, {
    constexpr uint32_t kDirectorSize = 352, kFree = 6;
    const uint32_t value = ctx.r3.u32, state = TlsSlot(ctx, tls::kDirectorScripting);
    const bool isFree = True(value);
    GuestFrame frame(ctx, base, 48);
    // It is so already
    if (Load8(state) == (value & 0xFF))
        return value;
    Store8(state, value);
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        if (isFree)
        {
            ctx.f1.f64 = Real(kZero);  // at once (takes the place of r5)
            Call(ctx, base, director_set_camera, TlsSlot(ctx, tls::kDirectors) + i * kDirectorSize, kFree, ctx.r5.u32, 0u);
        }
        else
        {
            const bool runs = True(Call(ctx, base, game_is_playback));
            Call(ctx, base, camera_set_director, i, runs ? 1u : 0u);
        }
    }
    return ctx.r3.u32;
})

// Notes in which rooms the cameras of this console are.
//   In:  r3 bits {8: do nothing}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82202D78, cameras_note_rooms, {
    constexpr uint32_t kNothing = 8;  // {for which groups, +4 a room for each, 16 bits}
    if ((ctx.r3.u32 & kNothing) != 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t noted = TlsSlot(ctx, tls::kObserverGameState), room = frame.Address(0);
    Store32(noted, Load32(kActiveParts));
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        Store16(noted + 4 + i * 2, 0xFFFF);
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + i * 4) == kNone)
            continue;
        Call(ctx, base, cluster_reference_from_point, room, TlsSlot(ctx, tls::kObservers) + i * kCameraSize + 272);
        Store16(noted + 4 + i * 2, Load16(room));
    }
    return ctx.r3.u32;
})

// Prepares the cameras of this console for a new game.
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82202E38, cameras_prepare, {
    GuestFrame frame(ctx, base, 32);
    Store8(TlsSlot(ctx, tls::kObservers) + 3876, 1);
    for (uint32_t i = 0; i < kUsers; ++i)
        Call(ctx, base, camera_prepare, TlsSlot(ctx, tls::kObservers) + i * kCameraSize + 4);
    return Call(ctx, base, shared_entries_clear);
})

// Fills in what a camera sees with usual values.
//   In:  r3 the view {place, +12 the room, +16 how it moves, .., +40 forward, +52 up, +64 how wide, +68 bits, .., +88 .., +92 two numbers}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82203208, camera_view_prepare, {
    constexpr uint32_t kSomeNumber = 0x82025888;  // 1.3333334
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Copy(view, kZeroVector, 12);
    Store32(view + 12, kNone);
    Copy(view + 16, kZeroVector, 12);
    Copy(view + 40, kForward, 12);
    Copy(view + 52, kUp, 12);
    StoreFloat(view + 64, Real(kUsualView));
    StoreFloat(view + 88, Real(kSomeNumber));
    StoreFloat(view + 92, Real(kZero));
    StoreFloat(view + 96, Real(kZero));
    // (What this bit says isn't known)
    Store32(view + 68, Load32(view + 68) & ~1u);
    return Call(ctx, base, camera_aim_through_crosshair, view);
})

// Prepares one camera: nothing it glides to, and usual values everywhere.
//   In:  r3 the camera, 968 bytes
//   Out: r3 = 1, a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822032F0, camera_prepare, {
    constexpr uint32_t kMark = 0x72616421;  // "rad!": stands at both ends, to find out when something writes over it
    const uint32_t camera = ctx.r3.u32, wanted = camera + 8;
    GuestFrame frame(ctx, base, 48);
    // Where it is now
    Copy(camera + 420, kForward, 12);
    Copy(camera + 432, kUp, 12);
    StoreFloat(camera + 416, Real(kUsualView));
    // How it moves
    Clear(camera + 496, 104);
    Store8(camera + 264, 0);
    Call(ctx, base, camera_view_prepare, camera + 268);
    // Where it has to go
    Clear(wanted, 236);
    Copy(wanted + 44, kForward, 12);
    Copy(wanted + 56, kUp, 12);
    StoreFloat(wanted + 40, Real(kUsualView));
    StoreFloat(camera + 248, Real(kOne));
    StoreFloat(camera + 252, Real(kZero));
    Store32(camera + 964, kMark);
    Store32(camera, kMark);
    Store8(camera + 244, 1);
    for (uint32_t i = 245; i < 248; ++i)
        Store8(camera + i, 0);
    Store32(camera + 256, kNone);
    Store32(camera + 260, kNone);
    return 1;
})

// Moves one player's camera a step on its way from one place to another. The way is a curve, worked out before: for each value six
// numbers, for the powers of the time that is left.
//   In:  r3 whose, 0 to 3
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82203D10, camera_glide, {
    // The values come in six groups (place, distance, .., the last one is how it is turned). How many values, and how many that move
    constexpr uint32_t kValueCounts = 0x82745EA4, kMoveCounts = kValueCounts + 12, kGroups = 6, kTurned = 5;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t cameras = TlsSlot(ctx, tls::kObservers), camera = cameras + ctx.r3.u32 * kCameraSize + 4;
    GuestFrame frame(ctx, base, 288);
    const double zero = Real(kZero), one = Real(kOne), least = Real(kAlmostNothing);
    const double step = Real(cameras);  // how long this step is
    uint32_t values = camera + 380, wanted = camera + 12, speeds = camera + 496, moves = frame.Address(16);
    uint32_t factors = camera + 600;  // six lists of 13

    // Turns a direction around an axis (its length is 1) by an angle, of which only the sine and cosine are needed
    const auto Turn = [&](uint32_t vector, double axisX, double axisY, double axisZ, double sine, double cosine) {
        const double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        const double crossX = Single(y * axisZ - Single(axisY * z)), crossY = Single(axisX * z - Single(x * axisZ));
        const double crossZ = Single(axisY * x - Single(axisX * y));
        const double along = Single(Single(z * axisZ + Single(axisX * x + Single(axisY * y))) * Single(one - cosine));
        const double newX = Single(along * axisX + Single(cosine * x)), newY = Single(axisY * along + Single(cosine * y));
        const double newZ = Single(cosine * z + Single(along * axisZ));
        StoreFloat(vector, Single(-(crossX * sine - newX)));
        StoreFloat(vector + 4, Single(-(crossY * sine - newY)));
        StoreFloat(vector + 8, Single(-(crossZ * sine - newZ)));
    };
    const auto TurnBoth = [&] {
        const double x = Real(moves), y = Real(moves + 4), z = Real(moves + 8);
        const double angle = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        if (std::fabs(angle) < least || angle == zero)
            return;
        const double share = Single(one / angle);
        const double axisX = Single(share * x), axisY = Single(y * share), axisZ = Single(share * z);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        Turn(values, axisX, axisY, axisZ, sine, cosine);
        Turn(values + 12, axisX, axisY, axisZ, sine, cosine);
    };
    for (uint32_t group = 0; group < kGroups; ++group)
    {
        const int32_t valueCount = Short(kValueCounts + group * 2), moveCount = Short(kMoveCounts + group * 2);
        const double left = Single(Real(camera + 200 + group * 4) - step);
        if (!(left > zero) && (Load32(camera + 8) & 1) != 0)
        {
            // It has arrived
            for (int32_t i = 0; i < valueCount; ++i)
                StoreFloat(values + uint32_t(i) * 4, Real(wanted + uint32_t(i) * 4));
        }
        else
        {
            const double left2 = Single(left * left), left3 = Single(left2 * left);
            const double left4 = Single(left3 * left), left5 = Single(left4 * left);
            for (int32_t i = 0; i < moveCount; ++i)
            {
                const uint32_t at = uint32_t(i) * 4;
                const auto Factor = [&](uint32_t list) { return Real(factors + list * 52 + at); };
                double move;
                if (left > zero)
                {
                    move = Single(Factor(1) * left4);
                    move = Single(Factor(0) * left5 + move);
                    move = Single(Factor(2) * left3 + move);
                    move = Single(Factor(3) * left2 + move);
                    move = Single(Factor(4) * left + move);
                    move = Single(move + Factor(5));
                }
                else
                    move = ppc::Neg(Single(Real(speeds + at) * step));  // goes on as fast as before
                StoreFloat(moves + at, move);
            }
            if (group != kTurned)
                for (int32_t i = 0; i < moveCount; ++i)
                    StoreFloat(values + uint32_t(i) * 4, Single(Real(moves + uint32_t(i) * 4) + Real(values + uint32_t(i) * 4)));
            else
                TurnBoth();
        }
        values += uint32_t(valueCount) * 4;
        wanted += uint32_t(valueCount) * 4;
        speeds += uint32_t(moveCount) * 4;
        moves += uint32_t(moveCount) * 4;
        factors += uint32_t(moveCount) * 4;
    }

    // Forward and up must stay at a right angle, and 1 long
    const uint32_t forward = camera + 420, up = forward + 12;
    if (True(Call(ctx, base, vectors_are_perpendicular_units, forward, up)))
        return ctx.r3.u32;
    const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8), upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
    const double sideZ = Single(y * upX - Single(x * upY)), sideX = Single(z * upY - Single(y * upZ));
    const double sideY = Single(x * upZ - Single(z * upX));
    // The new up: at a right angle to forward and to the side
    StoreFloat(up + 4, Single(z * sideX - Single(x * sideZ)));
    StoreFloat(up + 8, Single(x * sideY - Single(y * sideX)));
    StoreFloat(up, Single(y * sideZ - Single(z * sideY)));
    // The original adds the second and third square in another order for each
    const auto MakeUnit = [&](uint32_t vector, uint32_t second, uint32_t third) {
        const double a = Real(vector + 8), b = Real(vector + second), c = Real(vector + third);
        const double length = Single(std::sqrt(Single(c * c + Single(b * b + Single(a * a)))));
        if (std::fabs(length) < least)
            return;
        const double share = Single(one / length);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(vector + axis, Single(Real(vector + axis) * share));
    };
    MakeUnit(forward, 4, 0);
    MakeUnit(up, 0, 4);
    return ctx.r3.u32;
})

// Works out the colors of a player's armor. In some games they are changed: a color for everybody who is chosen, such as the last one
// standing, or brighter, or darker.
//   In:  r3 which player, or -1; r4 the player's look {.., +1 which colors}; r5 the kind of body; r6 four colors, red, green and blue
//        each, are filled in; r7 where to put 1 if they were changed, else 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220AF70, player_get_colors, {
    constexpr uint32_t kDarker = 0x82022DBC, kBrighter = 0x8202A1A4, kMultiplayer = 2, kFirstColor = 2, kLastColor = 13, kColors = 12;
    const uint32_t player = ctx.r3.u32, look = ctx.r4.u32, body = ctx.r5.u32, colors = ctx.r6.u32, isChangedAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const bool hasRules = True(Call(ctx, base, game_engine_is_running));
    bool isChanged = hasRules;
    Call(ctx, base, object_get_change_colors, body, 0u, look + 1, colors);
    // Only in a match do the rules have a say
    if (hasRules && Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && player != kNone)
    {
        const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
        const bool hasTeams = True(Call(ctx, base, engine_has_teams));
        const double one = Real(kOne);
        const uint32_t color = frame.Address(16);
        const auto AtMostOne = [&](double value) { return value > one ? one : value; };
        // Mixes one color into all: the first `whole` numbers become it, the others get half of it added
        const auto Mix = [&](uint32_t from, uint32_t whole) {
            const uint32_t red = Load32(from), green = Load32(from + 4), blue = Load32(from + 8);
            const uint32_t parts = frame.Address(0);
            Store32(parts, red);
            Store32(parts + 4, green);
            Store32(parts + 8, blue);
            for (uint32_t i = 0; i < kColors; ++i)
            {
                const uint32_t part = parts + i % 3 * 4, at = colors + i * 4;
                if (i < whole)
                    Store32(at, Load32(part));
                else
                    StoreFloat(at, AtMostOne(Single(Real(at) + Single(Real(part) * Real(kHalf)))));
            }
            return blue;
        };
        // The rules have chosen one of twelve colors
        if (const uint32_t which = Load8(data + 743); which >= kFirstColor && which <= kLastColor)
        {
            ctx.r3.u64 = Mix(Call(ctx, base, multiplayer_color_get, color, which - kFirstColor), 6);  // (a leftover)
            isChanged = true;
        }
        const uint32_t how = Load8(data + 742);
        if (how == 4)
        {
            for (uint32_t i = 0; i < kColors * 4; i += 4)
                StoreFloat(colors + i, AtMostOne(Single(Real(colors + i) * Real(kBrighter))));
            isChanged = true;
        }
        else if (how == 3)
        {
            for (uint32_t i = 0; i < kColors * 4; i += 4)
                StoreFloat(colors + i, Single(Real(colors + i) * Real(kDarker)));
            isChanged = true;
        }
        else if (how == 2 && hasTeams)
        {
            Mix(Call(ctx, base, multiplayer_color_get, color, Load32(data + 312)), 3);  // the team's color
            isChanged = true;
        }
    }
    Store8(isChangedAt, isChanged ? 1 : 0);
    return ctx.r3.u32;
})
