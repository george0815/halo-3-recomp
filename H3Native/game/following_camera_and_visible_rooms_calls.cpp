// The camera that looks over a character's shoulder, which rooms of a level can be seen through its openings, how a level's solid parts are
// searched, and how a place's light is read from pictures.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sine of f1
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine of f1
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820993F0, player_get_look_direction);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BCB8, plane3d_distance_to_point);
H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0738, unit_get_camera_info);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(8212BC50, hud_intro_scale_get);
H3_GAME_FUNCTION(82155020, cluster_list_insert);
H3_GAME_FUNCTION(821550D0, structure_cluster_get_zone_set_entry);
H3_GAME_FUNCTION(821551D8, visible_window_get);
H3_GAME_FUNCTION(82155C40, polygon_cut_by_polygon);
H3_GAME_FUNCTION(82156290, bounds2d_add_points);
H3_GAME_FUNCTION(8215FD00, picture_read_color);
H3_GAME_FUNCTION(82161F78, weighted_vector_combine_normalize);
H3_GAME_FUNCTION(82161FF0, light_find_main_lamp);
H3_GAME_FUNCTION(822824A0, projectile_owner_is_player);
H3_GAME_FUNCTION(82295D08, camera_track_evaluate);
H3_GAME_FUNCTION(82295FA8, camera_track_find_angle);
H3_GAME_FUNCTION(82296078, speed_approach_wish);
H3_GAME_FUNCTION(822B0078, list256_add_copy);
H3_GAME_FUNCTION(822B2578, solid_tree_search_ball);
H3_GAME_FUNCTION(822B29A8, sphere_test_surface_tree);
H3_GAME_FUNCTION(822B2F50, solid_tree_search_line);
H3_GAME_FUNCTION(822B3340, collision_find_surface_on_plane);
H3_GAME_FUNCTION(822B4EE8, particle_systems_delete);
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
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    // The halves of a branch of a level's search tree: 64 bits {24 bits: behind the plane, 24 bits: before it, 16 bits: which plane}. The
    // numbers are signed; one with kLeaf is an end
    constexpr uint32_t kLeaf = 0x800000, kLeafNumber = 0x7FFFFF;
    uint32_t Behind(uint64_t branch) { return uint32_t(int64_t(branch) >> 40); }
    uint32_t Before(uint64_t branch) { return uint32_t(int64_t(branch << 24) >> 40); }
}

// Works out what the camera shows that looks over a character's shoulder, or from the seat of a vehicle.
//   In:  r3 its state {.., +4 the character, .., +16 and +20 angles that are added, +24 how much of the distance, +28 how it moves on, +40
//        whom it looked at last, +45 and +47 (bytes) how, +50 (16 bits) which seat}; r4 the player, or -1; f1 how long; r6 where to put
//        the camera {bits, +4 place, +16 aside, .., +36 how far away, +40 how wide it sees, +44 ahead, +56 up, +68 speed, .., +136 the
//        middle, +148 how long it takes to get there, +152 the object at the bottom, .., +160, +185 and +189 (bytes), +196, +212}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82295318, shoulder_camera_update, {
    constexpr uint32_t kWide = 0x82761454, kLeastWide = 0x827939C4, kMostWide = 0x827939C8;  // 70 degrees, 1 and 150
    constexpr uint32_t kDown = 0x82000A18, kUpAngle = 0x82000A90, kSoon = 0x82022838;
    constexpr uint32_t kVehicleKind = 2, kLives = 4099, kMultiplayer = 2;
    constexpr uint32_t kHasPlace = 1, kHasBottom = 32, kHasUp = 512, kHasMiddle = 1024, kHasWide = 2048;
    const uint32_t state = ctx.r3.u32, player = ctx.r4.u32, camera = ctx.r6.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t unit = Load32(state + 4);
    if (unit == kNone)
        return unit;
    // {whom it looks at, +4 (16 bits) which seat, +8 the settings of the camera, +12 the place}
    const uint32_t view = frame.Address(48), angles = frame.Address(0), ahead = frame.Address(8), track = frame.Address(24);
    const uint32_t own = player == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 50) * 4);
    if (unit == own)
    {
        // The player's own character: with the angles that the player holds
        Call(ctx, base, unit_get_camera_info, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + player * 108 + 960), view);
        const uint64_t held = Load64(TlsSlot(ctx, tls::kPlayerControlGlobals) + player * 108 + 972);
        const uint32_t entry = ObjectEntry(ctx, Load32(state + 4));
        Store64(angles, held);
        if (Load8(entry + 3) == 0)
        {
            // Somebody who leans, looks around the corner
            const uint32_t data = Load32(entry + 12);
            const double far = Real(TagData(Load32(data)) + 1212);
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(view + 12 + axis, Single(Real(data + 1348 + axis) * far + Real(view + 12 + axis)));
        }
    }
    else
    {
        Call(ctx, base, unit_get_camera_info, unit, view);
        Copy(ahead, Data(ctx, Load32(view)) + 424, 12);
        Call(ctx, base, vector3d_to_angles, angles, ahead);
    }
    const double half = Real(kHalf);
    const auto AddBit = [&](uint32_t bit) { Store32(camera, Load32(camera) | bit); };
    StoreFloat(camera + 40, Real(kWide));
    Copy(camera + 4, view + 12, 12);
    StoreFloat(camera + 148, Real(kZero));
    Store32(camera, 0);
    Call(ctx, base, hud_intro_scale_get);
    const double wide = Single(ctx.f1.f64 * Real(camera + 40)), leastWide = Real(kLeastWide), mostWide = Real(kMostWide);
    StoreFloat(camera + 40, wide);
    const double atLeast = wide > leastWide ? wide : leastWide;
    StoreFloat(camera + 40, atLeast < mostWide ? atLeast : mostWide);
    AddBit(kHasWide);

    // After a change, it takes half a second to get there
    const auto TakeTime = [&](uint32_t at) {
        const double now = Real(at);
        StoreFloat(at, now < half ? half : now);
    };
    const uint32_t seat = Load16(view + 4), watched = Load32(view);
    if (watched != Load32(state + 40) || seat != Load16(state + 50))
        TakeTime(camera + 148);
    Store16(state + 50, seat);
    Store32(state + 40, watched);
    // The object at the bottom of all that sit in or hang on each other
    const auto Bottom = [&](uint32_t object) {
        while (Load32(Data(ctx, object) + 16) != kNone)
            object = Load32(Data(ctx, object) + 16);
        return object;
    };
    if (int16_t(seat) != -1)
    {
        const uint32_t bottomOf = Load32(state + 4);
        Store32(camera + 152, bottomOf == kNone ? kNone : Bottom(bottomOf));
        Store32(camera + 160, 1);
        AddBit(kHasBottom);
    }

    const auto FollowTrack = [&] {
        // In which state the character is, and what it drives
        const uint32_t data = Data(ctx, watched), motor = Load32(data + uint32_t(Short(data + 358)));
        const bool isCarried = motor == 7 || motor == 8;
        bool turnsAlong = false;
        if ((ShiftBit(Load8(ObjectEntry(ctx, watched) + 3)) & kVehicleKind) != 0)
            if (Call(ctx, base, vehicle_get_physics_type, watched) == 3)
                turnsAlong = (Load8(Load32(TagData(Load32(data)) + 824) + 41) & 1) != 0;
        const uint32_t crouches = (Load32(data + 392) & 3) != 0 ? 1 : 0;
        if (crouches != Load8(state + 45))
        {
            Store8(camera + 185, 1);
            TakeTime(camera + 196);
        }
        Store8(state + 45, crouches);
        const uint32_t alive = Call(ctx, base, object_try_and_get_and_verify_type, watched, kLives);
        const bool isSpecial = alive != 0 && (Load16(alive + 372) & 1) != 0;
        const uint32_t second = isSpecial || True(Call(ctx, base, game_is_playback)) ? 1 : 0;
        if (second != Load8(state + 47))
            TakeTime(camera + 148);
        Store8(state + 47, second);

        // The place on the camera's track belongs to the angle up or down
        const double wanted = Single(Real(state + 20) + Real(angles + 4)), down = Real(kDown), up = Real(kUpAngle);
        const double angle = !(wanted > down) ? down : !(wanted < up) ? up : wanted;
        ctx.f1.f64 = angle;
        Call(ctx, base, camera_track_find_angle, Load32(view + 8), ctx.r4.u32, second);
        Call(ctx, base, camera_track_evaluate, Load32(view + 8), ctx.r4.u32, ahead, track, second);
        const double around = Single(Real(state + 16) + Real(angles));
        StoreFloat(angles + 4, angle);
        StoreFloat(angles, around);
        const uint32_t direction = camera + 44;
        if (isCarried)
            Call(ctx, base, player_get_look_direction, Load32(data + 380), angles, direction);
        else
            Call(ctx, base, vector3d_from_angles, direction, angles);
        if (turnsAlong)
        {
            // Around: as the vehicle looks
            Call(ctx, base, vector3d_to_angles, angles, direction);
            Call(ctx, base, vector3d_to_angles, ahead, data + 96);
            Copy(angles, ahead, 4);
            Call(ctx, base, vector3d_from_angles, direction, angles);
        }
        const Vector on = ReadVector(track);
        StoreFloat(camera + 36, Single(std::sqrt(Sum(on.y, on.y, on.z, on.z, on.x, on.x))));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        StoreFloat(camera + 16, Single(Single(Real(camera + 36) * cosine + on.x) * Real(state + 24)));
        StoreFloat(camera + 20, ppc::Neg(Single(Real(state + 24) * on.y)));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        StoreFloat(camera + 24, Single(Single(Real(camera + 36) * sine + on.z) * Real(state + 24)));
        Call(ctx, base, object_get_velocities, Load32(view), camera + 68, 0u);
        AddBit(kHasPlace);
        if (!isCarried)
        {
            Call(ctx, base, vector3d_up_perpendicular, direction, camera + 56);
            return;
        }
        // Up is what the character's up leaves, at a right angle to where it looks
        Call(ctx, base, object_get_orientation, Load32(view), ahead, track);
        const Vector d = ReadVector(direction);
        WriteVector(camera + 56, Cross(d, Cross(ReadVector(track), d)));
        Call(ctx, base, vector3d_normalize, camera + 56);
        AddBit(kHasUp);
    };
    if (Load32(view + 8) != 0)
        FollowTrack();
    if (Load32(view) != kNone)
    {
        if (const uint32_t settings = Load32(view + 8); settings != 0 && Load32(settings + 48) != 0)
        {
            // It lags behind a little when the character runs
            const uint32_t moved = state + 28;
            ctx.f1.f64 = time;
            Call(ctx, base, speed_approach_wish, ctx.r3.u32, moved, camera + 44, camera + 56, camera + 68, Load32(settings + 52));
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(camera + 4 + axis, Single(Real(camera + 4 + axis) + Real(moved + axis)));
        }
        const auto LookAtBottom = [&] {
            const uint32_t seen = Load32(view);
            if (seen == kNone)
                return;
            Call(ctx, base, object_get_center_of_mass, Bottom(seen), camera + 136);
            AddBit(kHasMiddle);
            // In the film of a match that plays at its normal speed: gently, unless the player shoots
            if (!True(Call(ctx, base, game_is_playback)) || Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer || Real(kFilmSpeed) != Real(kOne))
                return;
            const uint32_t object = Load32(state + 4);
            if (object == kNone || (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kLives) == 0)
                return;
            if (True(Call(ctx, base, projectile_owner_is_player, object)))
                return;
            const double before = Real(camera + 148), soon = Real(kSoon);
            Store8(camera + 189, 1);
            StoreFloat(camera + 212, soon);
            StoreFloat(camera + 148, Single(before + soon));
        };
        LookAtBottom();
    }
    return Call(ctx, base, camera_observer_repair, camera);
})

// Finds all rooms of the level that can be seen: from the ones where the camera is, through their openings, from room to room. Each time
// the part of the picture that is left gets smaller.
//   In:  r4 the list of what is seen {how many, up to 256, +4 one after the other, 44 bytes each {(16 bits) from which one, +2 (16 bits)
//        through which opening, +4 (16 bits) the room, +6 (16 bits) , +8 (byte) 1: it goes no further, +12 the rectangle in the picture,
//        +28 (16 bits) how many corners, +32 the corners, +36 how far away, +40}, .., +11280 how many corners are used, +11296 they};
//        r5 the lists of each room; r6 which ones wait {the first, +4 behind the last, +8 (16 bits each) they}; r7 the notes about the
//        openings
//   Out: r3 = 1, or 0: something had no room, so that there may be more
// (name unconfirmed)
H3_REPLACE_INT(822B0110, visible_rooms_collect, {
    constexpr uint32_t kEmptyRectangle = 0x827C5D34;
    constexpr uint32_t kMostSeen = 256, kEntrySize = 44, kCorners = 11280, kMostCorners = 5120, kRoomForCorners = 128;
    constexpr uint32_t kIsClosed = 8;
    const uint32_t stack = ctx.r1.u32, seen = ctx.r4.u32, lists = ctx.r5.u32, waiting = ctx.r6.u32, notes = ctx.r7.u32;
    Store32(stack + 52, notes);  // the original leaves it on the stack; so do we
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    bool isQueueFull = false, isListFull = false, isUnknown = false;
    const uint32_t map = Load32(kScenario), corners = seen + kCorners;
    const auto EntryAt = [&](uint32_t which) { return seen + uint32_t(int32_t(int16_t(which))) * kEntrySize + 4; };
    // Is there a bit for it?
    const auto HasBit = [](uint32_t bits, int32_t which) {
        return (Load32(bits + uint32_t(which >> 5) * 4) & (1u << (uint32_t(which) & 31))) != 0;
    };
    // This one is looked at later
    const auto Enqueue = [&](uint32_t which) {
        const uint32_t last = Load32(waiting + 4), first = Load32(waiting);
        if (uint32_t(int32_t(last + 1) % int32_t(kMostSeen)) == first)
        {
            isQueueFull = true;
            return;
        }
        Store32(waiting + 4, last + 1);
        if (last + 1 == kMostSeen)
            Store32(waiting + 4, 0);
        Store16(waiting + (last + 4) * 2, which);
    };
    // One more room that is seen just as well as another one
    const auto AddCopy = [&](uint32_t of, uint32_t room, uint32_t goesNoFurther) {
        const uint32_t added = uint32_t(int32_t(int16_t(Call(ctx, base, list256_add_copy, seen, of, room, goesNoFurther))));
        if (added == kNone)
        {
            isListFull = true;
            return;
        }
        Call(ctx, base, cluster_list_insert, lists, room, added);
        Enqueue(added);
    };
    // Did one of those before it already have this?
    const auto IsBefore = [&](uint32_t which, uint32_t at, uint32_t value) {
        while (int16_t(which) != -1)
        {
            const uint32_t entry = EntryAt(which);
            if (Short(entry + at) == int16_t(value))
                return true;
            which = Load16(entry);
        }
        return false;
    };

    const auto LookFrom = [&](uint32_t from) {
        const uint32_t entry = EntryAt(from);
        if (Load8(entry + 8) != 0)
            return;
        const uint32_t place = Load16(entry + 4), part = uint32_t(int32_t(int8_t(place >> 8))), room = place & 0xFF;
        const uint32_t partData = TagData(Load32(Load32(map + 24) + part * 108 + 12));
        // Which rooms of this part can be seen at all, in the level's set of parts that is loaded
        const uint32_t zoneSet = Load32(map + 88) + Load32(kZoneSet) * 36;
        const uint32_t before = uint32_t(std::popcount(Load32(zoneSet + 12) & (ShiftBit(part) - 1)));
        const uint32_t zoneRooms = Load32(Load32(map + 64) + Load32(zoneSet + 4) * 44 + 24) + before * 84;
        const uint32_t roomData = Load32(partData + 184) + room * 220;

        const auto LookThrough = [&](uint32_t opening) {
            // {(16 bits) and +2 (16 bits) the rooms on both sides, .., +24 bits}
            const int32_t number = int32_t(opening << 22) >> 22;
            const uint32_t data = Load32(partData + 112) + uint32_t(number) * 40, bits = Load32(zoneRooms + 64);
            const uint32_t isSecond = Short(data + 2) == int32_t(room) ? 1 : 0;
            if ((Load32(data + 24) & kIsClosed) != 0)
                return;
            if (HasBit(bits, Short(data + (isSecond != 0 ? 0 : 2))) && !HasBit(bits, Short(data + isSecond * 2)))
                return;
            // How the opening is seen {bits, +4 (byte) how, +6 and +8 (16 bits) the rooms, +12 how far, +16 its rectangle, +32 corners}
            const uint32_t sight = Call(ctx, base, visible_window_get, notes, opening);
            if (sight == 0)
            {
                isUnknown = true;
                return;
            }
            const uint32_t sightBits = Load32(sight), how = Load8(sight + 4);
            const bool isBehind = Short(sight + 8) == int32_t(room), first = (sightBits & 2) != 0, second = (sightBits & 16) != 0;
            // Only from the right side
            const auto IsFromHere = [&] {
                if (how == 1)
                    return !isBehind && !first;
                if (how == 2)
                    return isBehind && !second;
                if (how != 3)
                    return false;
                if (first)
                    return isBehind || second;
                return !second || !isBehind;
            };
            if (!IsFromHere())
                return;
            // Is some of it in the part of the picture that is left?
            const uint32_t area = entry + 12;
            if (Real(area) > Real(sight + 20) || Real(area + 4) < Real(sight + 16) || Real(area + 8) > Real(sight + 28) ||
                Real(area + 12) < Real(sight + 24))
                return;
            if (IsBefore(from, 2, opening))
                return;
            if (!HasBit(TlsSlot(ctx, tls::kActivePortals) + uint32_t(int32_t(int16_t(opening)) >> 10) * 64, number))
                return;
            const uint32_t count = Load32(seen);
            if (count == kMostSeen || int32_t(kMostCorners - Load32(corners)) < int32_t(kRoomForCorners))
            {
                isListFull = true;
                return;
            }

            // A new one: the opening, as far as it is in that part of the picture
            const uint32_t added = uint32_t(int32_t(int16_t(count))), next = EntryAt(added), nextArea = next + 12;
            Store32(seen, count + 1);
            const uint32_t used = Load32(corners);
            Store32(corners, used + kRoomForCorners);
            Store32(next + 32, corners + (used + 2) * 8);
            ctx.f1.f64 = Real(kAlmostNothing);
            const uint32_t left = Call(ctx, base, polygon_cut_by_polygon, Load16(area + 16), Load32(area + 20), Load16(sight + 32),
                                       Load32(sight + 36), kRoomForCorners, Load32(nextArea + 20));
            Store16(nextArea + 16, left);
            if (int16_t(left) == -1)
            {
                // It has too many corners: the whole part
                const uint32_t to = Load32(nextArea + 20);
                Store16(nextArea + 16, Load16(area + 16));
                Call(ctx, base, memory_copy, to, Load32(area + 20), uint32_t(Short(area + 16)) * 8);
            }
            // How many corners are used up to the ones of this entry
            const auto Used = [&] { return uint32_t(int32_t(Load32(next + 32) - corners - 16) >> 3); };
            if (Short(nextArea + 16) < 3)
            {
                Store32(corners, Used());
                Store32(seen, Load32(seen) - 1);
                return;
            }
            uint32_t other = Load16(sight + 6);
            if (int16_t(other) == int32_t(room))
                other = Load16(sight + 8);
            other = (place & 0xFF00) | (other & 0xFF);
            Store16(next, from);
            Store16(next + 2, opening);
            Store16(next + 4, other);
            Store32(next + 40, kNone);
            Store16(next + 6, 0xFFFF);
            Copy(nextArea, kEmptyRectangle, 16);
            StoreFloat(next + 36, Real(sight + 12));
            Store8(next + 8, 0);
            Store32(corners, ((uint32_t(Short(next + 28)) + 1) & ~1u) + Used());
            Call(ctx, base, bounds2d_add_points, nextArea, uint32_t(Short(next + 28)), Load32(next + 32));
            Call(ctx, base, cluster_list_insert, lists, other, added);
            Enqueue(added);

            // Rooms that are open to that one (through doors) are seen the same way
            const uint32_t open = frame.Address(48);
            Store32(open, 0);
            if (True(Call(ctx, base, structure_cluster_get_portal_neighbors, Load32(kScenarioTagNumber), other, 0u, open)))
                for (uint32_t i = 0, many = Load32(open); int32_t(i) < int32_t(many); ++i)
                    AddCopy(added, Load16(open + 4 + i * 2), 0);
            // And the rooms that go with it, but from there it goes no further
            const uint32_t manyAt = frame.Address(36), others = Call(ctx, base, structure_cluster_get_zone_set_entry, other, manyAt);
            const uint32_t many = Load32(manyAt);
            for (uint32_t i = 0; int32_t(i) < int32_t(many); ++i)
                if (const uint32_t with = (place & 0xFF00) | Load8(others + i); !IsBefore(added, 4, with))
                    AddCopy(added, with, 1);
        };
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(roomData + 60)); ++i)
            LookThrough(uint32_t(int32_t(int16_t((Load16(Load32(roomData + 64) + i * 2) & 0x3FF) | part << 10))));
    };
    while (Load32(waiting) != Load32(waiting + 4))
    {
        const uint32_t first = Load32(waiting);
        Store32(waiting, first + 1);
        if (first + 1 == kMostSeen)
            Store32(waiting, 0);
        LookFrom(Load16(waiting + (first + 4) * 2));
    }
    return isQueueFull || isListFull || isUnknown ? 0 : 1;
})

// Searches the solid parts of the level that a ball touches: goes down the tree, on both sides of a plane if it is near enough.
//   In:  r3 the search {bits: 1: one is enough, 2: rooms, too, 4: surfaces, too, +4 the solid parts, .., +16 the middle, +20 how large, +24
//        what was found {four lists: how many, .. each}, +28 how deep, +32 the planes until now, .., +544 (16 bits) which axis is the
//        flattest, +546 (byte) from which side, +548 the middle on that plane}; r4 which branch
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B2578, solid_tree_search_ball, {
    constexpr uint32_t kOneIsEnough = 1, kWantsRooms = 2, kWantsSurfaces = 4, kRooms = 6156, kMostRooms = 256;
    constexpr uint32_t kFlatAxes = 0x8203AB30;  // which two axes are left if one is left out, three numbers of 16 bits for each side
    const uint32_t search = ctx.r3.u32, branch = ctx.r4.u32, planesAt = search + 32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t solids = Load32(search + 4);
    if ((branch & kLeaf) == 0)
    {
        const uint32_t at = Load32(solids + 4) + branch * 8;
        const uint64_t halves = Load64(at);
        const uint32_t number = uint32_t(int32_t(int16_t(halves)));
        const Vector n = ReadVector(Load32(solids + 16) + number * 16), p = ReadVector(Load32(search + 16));
        const double size = Real(search + 20);
        const double distance = Single(Sum(p.y, n.y, p.z, n.z, n.x, p.x) - Real(Load32(solids + 16) + number * 16 + 12));
        const bool isNearBehind = distance < size, isNearBefore = distance > ppc::Neg(size);
        // The ball is all on one side: only that half
        if (!isNearBehind || !isNearBefore)
        {
            Call(ctx, base, solid_tree_search_ball, search, isNearBefore ? Behind(halves) : Before(halves));
            return ctx.r3.u32;
        }
        // Both. The plane is noted: a surface on it is only looked at if the ball goes through it
        const auto Go = [&](uint32_t plane, uint32_t to) {
            Store32(planesAt + Load32(search + 28) * 4, plane);
            Store32(search + 28, Load32(search + 28) + 1);
            Call(ctx, base, solid_tree_search_ball, search, to);
            if ((Load32(search) & kOneIsEnough) != 0)
                for (const uint32_t list : {0u, 2052u, 4104u, kRooms})
                    if (Load32(Load32(search + 24) + list) != 0)
                        return false;
            Store32(search + 28, Load32(search + 28) - 1);
            return true;
        };
        if (Go(number | 0xFFFF8000, Before(halves)))
            Go(uint32_t(Load64(at)) & 0x7FFF, Behind(halves));
        return ctx.r3.u32;
    }
    // Solid all through, there is no room
    if (branch == kNone)
        return ctx.r3.u32;

    // A room {.., +2 (16 bits) how many surfaces, +4 the first one}
    const uint32_t which = branch & kLeafNumber, room = Load32(solids + 28) + which * 8;
    if ((Load32(search) & kWantsRooms) != 0)
        if (const uint32_t found = Load32(search + 24), count = Load32(found + kRooms); int32_t(count) < int32_t(kMostRooms))
        {
            Store32(found + kRooms + 4 + count * 4, which);
            Store32(Load32(search + 24) + kRooms, Load32(Load32(search + 24) + kRooms) + 1);
        }
    if ((Load32(search) & kWantsSurfaces) == 0)
        return ctx.r3.u32;
    for (uint32_t i = Load32(room + 4); i < Load16(room + 2) + Load32(room + 4); ++i)
    {
        const uint32_t now = Load32(search + 4), surface = Load32(now + 40) + i * 4;
        const auto IsNoted = [&] {
            for (int32_t k = 0; k < int32_t(Load32(search + 28)); ++k)
                if (Load32(planesAt + uint32_t(k) * 4) == uint32_t(Short(surface)))
                    return true;
            return false;
        };
        if (!IsNoted())
            continue;
        // The point of the plane that is nearest to the middle
        const uint32_t plane = Load32(now + 16) + (Load16(surface) & 0x7FFF) * 16, nearest = frame.Address(0);
        const Vector n = ReadVector(plane), p = ReadVector(Load32(search + 16));
        const double back = ppc::Neg(Single(Sum(p.z, n.z, p.y, n.y, n.x, p.x) - Real(plane + 12)));
        WriteVector(nearest, {Single(n.x * back + p.x), Single(n.y * back + p.y), Single(n.z * back + p.z)});
        // Without the axis along which the plane is the flattest, it is a picture with two numbers for each point
        const double x = std::fabs(n.x), y = std::fabs(n.y), z = std::fabs(n.z);
        const uint32_t axis = !(z < y) && !(z < x) ? 2 : !(y < x) ? 1 : 0;
        Store16(search + 544, axis);
        const uint32_t isBefore = Real(plane + axis * 4) > Real(kZero) ? 1 : 0, isTurned = Load16(surface) >> 15;
        const uint32_t side = isBefore != isTurned ? 1 : 0, axes = kFlatAxes + (axis * 2 + side) * 6;
        Store8(search + 546, side);
        const double u = Real(nearest + uint32_t(Short(axes)) * 4), v = Real(nearest + uint32_t(Short(axes + 2)) * 4);
        StoreFloat(search + 548, u);
        StoreFloat(search + 552, v);
        Call(ctx, base, sphere_test_surface_tree, search, uint32_t(Short(surface + 2)), which);
    }
    return ctx.r3.u32;
})

// Searches the first solid surface on a line: goes down the tree, first on the side from which the line comes.
//   In:  r3 the search {bits: 1: also from outside, 2: from inside, 4: not between two rooms, 8 and 16: not some surfaces, +4 the solid
//        parts, +8 (16 bits), +12, +16 from where, +20 how far and where to, +24, +28 what was found, +32 the last room, +36 (byte) of what
//        kind: 3: solid, +40 the last plane}; r4 which branch; f1 and f2 which part of the line
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(822B2F50, solid_tree_search_line, {
    constexpr uint32_t kFromOutside = 1, kFromInside = 2, kNotBetween = 4, kNoSecond = 8, kNoFourth = 16;
    constexpr uint32_t kSolid = 3, kMostRooms = 256;
    const uint32_t search = ctx.r3.u32;
    uint32_t branch = ctx.r4.u32;
    double from = ctx.f1.f64;
    const double to = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero);
    while ((branch & kLeaf) == 0)
    {
        const uint32_t solids = Load32(search + 4), at = Load32(solids + 4) + (branch & kLeafNumber) * 8;
        const uint64_t halves = Load64(at);
        const uint32_t plane = Load32(solids + 16) + uint32_t(int32_t(int16_t(halves))) * 16;
        Call(ctx, base, plane3d_distance_to_point, plane, Load32(search + 16));
        const double distance = ctx.f1.f64;
        const Vector n = ReadVector(plane), way = ReadVector(Load32(search + 20));
        const double slope = Sum(way.y, n.y, way.z, n.z, way.x, n.x);
        const bool startsBefore = !(Single(slope * from + distance) < zero), endsBefore = !(Single(slope * to + distance) < zero);
        // Both ends are on one side
        if (startsBefore == endsBefore)
        {
            branch = startsBefore ? Behind(halves) : Before(halves);
            continue;
        }
        // It goes through the plane: first the part before it
        const bool goesUp = slope > zero;
        const double through = ppc::Neg(Single(distance / slope));
        ctx.f1.f64 = from;
        ctx.f2.f64 = through;
        if (True(Call(ctx, base, solid_tree_search_line, search, goesUp ? Before(halves) : Behind(halves))))
            return 1;
        // Something nearer was found already
        if (!(Real(Load32(search + 28)) > through))
            return 0;
        Store32(search + 40, uint32_t(int32_t(int16_t(Load64(at)))));
        const uint64_t again = Load64(at);
        branch = goesUp ? Behind(again) : Before(again);
        from = through;
    }

    // A room. What kind is it, and what was the one before?
    uint32_t room = kNone, kind = kSolid;
    if (branch != kNone)
    {
        room = branch & kLeafNumber;
        kind = (Load8(Load32(Load32(search + 4) + 28) + room * 8) & 1) != 0 ? 2 : 1;
    }
    const uint32_t bits = Load32(search), lastKind = Load8(search + 36);
    uint32_t of = kNone, isBetween = 0;
    if ((bits & kFromOutside) != 0 && (lastKind == 1 || lastKind == 2) && kind == kSolid)
        of = Load32(search + 32);
    else if ((bits & kFromInside) != 0 && lastKind == kSolid && (kind == 1 || kind == 2))
        of = room;
    else if ((bits & kNotBetween) == 0 && lastKind == 2 && kind == 2)
    {
        of = (bits & kFromOutside) != 0 ? Load32(search + 32) : room;
        isBetween = 1;
    }
    // Is there a surface where the kinds of rooms change?
    const auto FindSurface = [&] {
        if (of == kNone)
            return false;
        const uint32_t solids = Load32(search + 4);
        Store8(frame.Address(15), isBetween);  // the last argument
        ctx.f1.f64 = from;
        const uint32_t found = Call(ctx, base, collision_find_surface_on_plane, solids, Load32(search + 24), Load16(search + 8),
            Load32(search + 12), Load32(search + 16), Load32(search + 20), of, Load32(search + 40));
        if (found == kNone)
            return false;
        // {(16 bits) its plane, .., +4, +6 and +8 (16 bits) .., +10 (byte) bits}
        const uint32_t surface = Load32(solids + 64) + found * 12, surfaceBits = Load8(surface + 10);
        // Some kinds of surfaces were not wanted
        if (((surfaceBits & 2) != 0 && (bits & kNoSecond) != 0) || ((surfaceBits & 8) != 0 && (bits & kNoFourth) != 0))
            return false;
        const auto Out = [&] { return Load32(search + 28); };
        StoreFloat(Out(), from);
        const uint32_t plane = Load32(search + 40) * 16 + Load32(Load32(search + 4) + 16);
        Store32(Out() + 4, plane);
        Store32(Out() + 8, of);
        Store32(Out() + 12, found);
        Store32(Out() + 16, uint32_t(Short(surface)));
        Store8(Out() + 20, Load8(surface + 10));
        Store8(Out() + 21, Load16(surface + 6));
        Store8(Out() + 1052, Load16(surface + 8));
        Store16(Out() + 22, Load16(surface + 4));
        return true;
    };
    if (FindSurface())
        return 1;
    if (room != kNone)
    {
        // Notes the rooms through which it goes; if there are too many, only the last one
        const uint32_t out = Load32(search + 28);
        if (const uint32_t count = Load32(out + 24); count < kMostRooms)
        {
            Store32(out + 28 + count * 4, room);
            const uint32_t now = Load32(search + 28);
            Store32(now + 24, Load32(now + 24) + 1);
        }
        else
            Store32(out + 1048, room);
    }
    Store32(search + 32, room);
    Store8(search + 36, kind);
    return 0;
})

// Deletes the particles that belong to things that aren't there any more.
//   In:  r5 one bit for each thing that is still there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B4770, particles_delete_of_gone_things, {
    const uint32_t there = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kContrailSystems));
    while (true)
    {
        const uint32_t system = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), system);
        if (system == 0)
            return 0;
        // Is the thing still there?
        const uint32_t thing = Load32(system + 16) & 0xFFFF, handle = Load32(search + 4);
        if ((Load32(there + (thing >> 5) * 4) & (1u << (thing & 31))) != 0 || handle == kNone)
            continue;
        // First its particles, then the trail itself
        const uint32_t firstAt = Load32(TlsSlot(ctx, tls::kContrailSystems) + 68) + (handle & 0xFFFF) * 48 + 24, first = Load32(firstAt);
        Store32(firstAt, kNone);
        if (first != kNone)
            Call(ctx, base, particle_systems_delete, first);
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kContrailSystems), handle);
    }
})

// Reads the light at a place of a surface from the level's pictures of light: how much red, green and blue comes from each direction.
//   In:  r4 the part of the level {.., +8 and on: how strong each picture is, 24 bytes each, .., +104 the same for the lamp, .., +236 and
//        +252 the pictures}; r5 (16 bits) which picture; r6 where in it; r7, r8 and r9 where to put red, green and blue, 36 numbers each;
//        r10 where to put the main direction; on the stack: where to put the lamp's color, and how well it fits
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B7EC0, light_picture_read, {
    constexpr uint32_t kTwo = 0x820242D8;
    const uint32_t stack = ctx.r1.u32, level = ctx.r4.u32, whichAt = ctx.r5.u32, where = ctx.r6.u32, red = ctx.r7.u32;
    const uint32_t green = ctx.r8.u32, blue = ctx.r9.u32, direction = ctx.r10.u32, lamp = Load32(stack + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t pictures = Load32(level + 236), lampPictures = Load32(level + 252);
    // This surface has no picture
    if (Load16(whichAt) == 0xFFFF || pictures == kNone || lampPictures == kNone)
        return ctx.r3.u32;
    for (const uint32_t out : {red, green, blue})
        Call(ctx, base, memory_fill, out, 0u, 144u);
    const uint32_t which = uint32_t(Short(whichAt));
    // Of how many layers each picture is: 8: two for each direction, that share the numbers; 4: one for each
    const uint32_t layersAt = Load32(TagData(pictures) + 100) + which * 48 + 8;
    const uint32_t lampLayersAt = Load32(TagData(lampPictures) + 100) + which * 48 + 8;
    const double half = Real(kHalf), two = Real(kTwo), one = Real(kOne);
    struct Color
    {
        double strength, red, green, blue;
    };
    const auto Read = [&](uint32_t from, uint32_t layer, uint32_t room) {
        const uint32_t color = Call(ctx, base, picture_read_color, room, from, which, where, layer, 0u, 1u);
        return Color{Real(color), Real(color + 4), Real(color + 8), Real(color + 12)};
    };
    // The two layers together are finer than one alone
    const auto ReadTwo = [&](uint32_t from, uint32_t layer, uint32_t room, uint32_t strengthAt) {
        const Color a = Read(from, layer, room), b = Read(from, layer + 1, frame.Address(48));
        const double all = Single(Single(Real(strengthAt) * b.strength) * a.strength);
        const auto Both = [&](double x, double y) {
            return Single(Single(Single(Single(y + x) - half) * two - one) * all);
        };
        return Color{0, Both(a.red, b.red), Both(a.green, b.green), Both(a.blue, b.blue)};
    };
    if (const int32_t layers = Byte(layersAt); layers == 8)
        for (uint32_t i = 0; i < 4; ++i)
        {
            const Color color = ReadTwo(pictures, i * 2, frame.Address(32), level + 8 + i * 24);
            StoreFloat(red + i * 4, color.red);
            StoreFloat(green + i * 4, color.green);
            StoreFloat(blue + i * 4, color.blue);
        }
    else if (layers == 4)
        for (uint32_t i = 0; int32_t(i) < Byte(layersAt); ++i)
        {
            const Color color = Read(pictures, i, frame.Address(48));
            StoreFloat(red + i * 4, color.strength);
            StoreFloat(green + i * 4, color.blue);
            StoreFloat(blue + i * 4, color.green);
        }
    // The same for the lamp, which has only one direction
    if (const int32_t layers = Byte(lampLayersAt); layers == 2)
    {
        const Color color = ReadTwo(lampPictures, 0, frame.Address(48), level + 104);
        StoreFloat(lamp, color.red);
        StoreFloat(lamp + 4, color.green);
        StoreFloat(lamp + 8, color.blue);
    }
    else if (layers == 1)
    {
        const Color color = Read(lampPictures, 0, frame.Address(48));
        StoreFloat(lamp, color.strength);
        StoreFloat(lamp + 4, color.blue);
        StoreFloat(lamp + 8, color.green);
    }
    // From where does most of it come?
    Call(ctx, base, weighted_vector_combine_normalize, red, green, blue, direction);
    return Call(ctx, base, light_find_main_lamp, red, green, blue, lamp, direction, Load32(stack + 92));
})
