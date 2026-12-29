// The memory that the physics library asks for; a line that goes through a flat piece; textures that are made for the picture; sounds of
// animations; and the camera of a player: whom it follows, how it is changed with a controller, and how a film is played, stopped and
// wound with it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82087828, texture_addresses_move);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A3C8, unit_is_seen_in_third_person);
H3_GAME_FUNCTION(8209A590, unit_get_view);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BB38, place_get_cluster);
H3_GAME_FUNCTION(8209EB08, cluster_pieces_line_test);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A62F8, film_write_step);
H3_GAME_FUNCTION(820A6598, file_writer_put);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B0B70, thread_hash_table_add);
H3_GAME_FUNCTION(820B0D20, collision_test_instance_piece);
H3_GAME_FUNCTION(8212A658, controller_is_taken);
H3_GAME_FUNCTION(8212AB00, director_get_view_kind);
H3_GAME_FUNCTION(8212ABB8, menu_close_for_controller);
H3_GAME_FUNCTION(8212AC98, director_update_camera);
H3_GAME_FUNCTION(82153458, cinematic_get_object);
H3_GAME_FUNCTION(821B6F48, ray_plane_intersection);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821BD5E0, physics_write_statistics);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E15F0, session_seconds_get);
H3_GAME_FUNCTION(821E16F0, film_request_jump);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(821E20F0, cameras_restore);
H3_GAME_FUNCTION(821E26B8, drawing_set_request);
H3_GAME_FUNCTION(821E2728, film_has_chapter);
H3_GAME_FUNCTION(821E2DA0, film_set_speed);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EE360, stream_read);
H3_GAME_FUNCTION(82201588, director_camera_is_free);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82201C60, director_choose_player);
H3_GAME_FUNCTION(822020D8, sign_in_window_update);
H3_GAME_FUNCTION(82211CF8, latched_value_get_real);
H3_GAME_FUNCTION(82211E28, game_counts);
H3_GAME_FUNCTION(82215358, game_counts_and_is_shown);
H3_GAME_FUNCTION(822202A0, polygon2d_contains_point);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82281610, film_clip_forget);
H3_GAME_FUNCTION(82281700, film_note_camera);
H3_GAME_FUNCTION(822872E0, texture_header_fill_in);
H3_GAME_FUNCTION(82287530, bitmap_make_header_pair);
H3_GAME_FUNCTION(82289C58, reals_scatter_scaled);
H3_GAME_FUNCTION(82291B40, scripted_camera_fill_wish);
H3_GAME_FUNCTION(82292A18, scripted_camera_get_animation_place);
H3_GAME_FUNCTION(82292D28, scripted_camera_get_picture_place);
H3_GAME_FUNCTION(82293350, camera_choose_for_dead_player);
H3_GAME_FUNCTION(82293B10, camera_step);
H3_GAME_FUNCTION(822941D0, unit_weapon_feature_available);
H3_GAME_FUNCTION(822942F8, camera_check_target);
H3_GAME_FUNCTION(82294460, camera_change_by_buttons);
H3_GAME_FUNCTION(82294AF0, film_camera_check_place);
H3_GAME_FUNCTION(823AE760, bitstream_write_camera_change);
H3_GAME_FUNCTION(823AE7F8, message_read_player_request);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
PPC_EXTERN_FUNC(sub_825F2190);
PPC_EXTERN_FUNC(sub_825F22C0);
PPC_EXTERN_FUNC(sub_825F23F0);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);
PPC_EXTERN_FUNC(sub_82625D50);  // hkGroupFilter__vf1_at20

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace vars = h3::native::vars;  // this file has its own kFilmSpeed, so the names that it needs are taken one by one
    using vars::kButtons, vars::kCameraFovScale, vars::kCampaigns, vars::kClipFile, vars::kFilm, vars::kFilmTick, vars::kGameEngines,
        vars::kMenus, vars::kPhysicsMemoryKind, vars::kPhysicsStoreFirst, vars::kPhysicsStoreSecond, vars::kPhysicsStoreThird;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // The library's stores of memory: one that is used while it begins, then a small and a large one
    enum : uint32_t { kGetMemory = 12, kFreeMemory = 16 };  // functions of a store

    // The game's own kind of mode (slaying, a ball ..): 1 to 10 if there is one

    // The film that is played or stored: what it is doing (+0x1057C), at which tick it is, and how fast it runs
    constexpr uint32_t kFilmStep = kClipFile + 0x1057C;
    constexpr uint32_t kFilmSpeed = kFilm + 0x101FC, kFilmBegin = kClipFile + 0x10438, kFilmEnd = kClipFile + 0x1043C;
    constexpr uint32_t kFilmLast = kClipFile + 0x10238;

    // The camera of a user: {functions, +4 what leads it (the director's way) with functions of its own, .., +52 bits, .., +320 which user,
    // +324 which player, .., +332 the wanted way, +336 which of three things the controller changes, .., +341 1 if it has somebody, ..,
    // +344 1 if the film's speed is changed with the controller}
    constexpr uint32_t kInputBytes = 256;
    enum : uint32_t { kGetWay = 0, kGetTarget = 12, kSetTarget = 16, kSetPlace = 24 };  // functions of what leads the camera
    enum : uint32_t { kFollows = 0, kCircles = 1, kIsScene = 2, kIsDead = 3, kFliesFree = 4, kIsOwn = 6, kIsFirstPerson = 7 };  // ways
    uint32_t AskWay(PPCContext& ctx, uint8_t* base, uint32_t camera, uint32_t function, auto... arguments)
    {
        const uint32_t way = camera + 4;
        return CallMethod(ctx, base, way, function, arguments...);
    }
    // Changes to another way of looking, in the time given
    uint32_t ChangeWay(PPCContext& ctx, uint8_t* base, uint32_t camera, uint32_t to, double time)
    {
        ctx.f1.f64 = time;
        return Call(ctx, base, director_set_camera, camera, to, 0u, 0u);
    }
    bool WasPressed(PPCContext& ctx, uint8_t* base,
        uint32_t button) { return (Call(ctx, base, latched_value_get_byte, button) & 0xFF) == 1; }
    uint32_t MenuPage(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        constexpr uint32_t kAnyUser = 4;
        return Call(ctx, base, slot_list_find_last, kMenus, kAnyUser, which);
    }
}

// Gets memory for the physics library.
//   In:  r4 how much; r5 what for
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(8225EC30, physics_library_memory_get, {
    const uint32_t bytes = ctx.r4.u32, purpose = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const auto GetFrom = [&](uint32_t store) { return CallMethod(ctx, base, store, kGetMemory, bytes, purpose); };
    if (Load32(kPhysicsMemoryKind) == 1)
        return GetFrom(Load32(kPhysicsStoreFirst));
    if (const uint32_t memory = GetFrom(Load32(kPhysicsStoreSecond)))
        return memory;
    if (const uint32_t memory = GetFrom(Load32(kPhysicsStoreThird)))
        return memory;
    // There is none: the game notes that and stops, by using a store that doesn't exist
    Call(ctx, base, physics_write_statistics);
    return GetFrom(0);
})

// Gives memory of the physics library back to the store that it lies in.
//   In:  r4 the memory; r5 how much; r6 what for
// (name unconfirmed)
H3_REPLACE_INT(8225ED00, physics_memory_free, {
    const uint32_t memory = ctx.r4.u32, bytes = ctx.r5.u32, purpose = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    if (memory == 0)
        return ctx.r3.u32;
    // In which of the three stores is it? Two have a fixed size, the third says where its memory is and how much
    const auto IsIn = [&](uint32_t first, uint32_t last) { return memory >= first && memory <= last; };
    const uint32_t small = Load32(kPhysicsStoreSecond), begin = Load32(kPhysicsStoreFirst), large = Load32(kPhysicsStoreThird);
    uint32_t store = 0;
    if (IsIn(small + 0xD50, small + 0x384D50))
        store = small;
    else if (IsIn(begin + 0xA70, begin + 0x25670))
        store = begin;
    else if (IsIn(Load32(large + 2608), Load32(large + 2608) + Load32(large + 2612)))
        store = large;
    else
        Call(ctx, base, physics_write_statistics);  // it's from nowhere: the game notes that and stops
    // Each store has its own way to take it back
    return CallMethod(ctx, base, store, kFreeMemory, memory, bytes, purpose);
})

// Where does a line go through a flat piece with several corners?
//   In:  r3 where to put 1 if it does, else 0; r4 the piece {.., +26 how many corners, +27 which of them to begin with, .., +36 how much
//        larger it is told than it is, or 0, .., +48 the corners, 16 bytes each}; r5 the line: from and, +16, to; r6 the nearest hit so far
//        {the direction that the piece faces, +16 how far along the line}, which is changed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8225F038, line_hits_flat_piece, {
    constexpr uint32_t kFlatAxes = 0x8203AB30;  // which two numbers to use, for the largest of the three and its sign
    const uint32_t result = ctx.r3.u32, piece = ctx.r4.u32, line = ctx.r5.u32, hit = ctx.r6.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t flatPoint = frame.Address(0), along = frame.Address(16), facing = frame.Address(32), corners = frame.Address(48);
    double from[3] = {Real(line), Real(line + 4), Real(line + 8)}, to[3] = {Real(line + 16), Real(line + 20), Real(line + 24)};
    Store8(result, 0);
    const int32_t count = Byte(piece + 26), first = int32_t(Load8(piece + 27));
    const auto Corner = [&](int32_t which) { return piece + 48 + uint32_t(which) * 16; };
    // The corners go around. (A piece without any has nothing to go around; the console's division gives 0 then)
    const auto Around = [&](int32_t which) { return count == 0 ? which : which % count; };
    const uint32_t a = Corner(first), b = Corner(Around(first + 1)), c = Corner(Around(first + 2));
    double origin[3], toB[3], toC[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        origin[i] = Real(a + i * 4);
        toB[i] = Single(Real(b + i * 4) - origin[i]);
        toC[i] = Single(Real(c + i * 4) - origin[i]);
    }
    if (const double scale = Real(piece + 36); scale != Real(kZero))
    {
        for (uint32_t i = 0; i < 3; ++i)
        {
            from[i] = Single(scale * from[i]);
            to[i] = Single(scale * to[i]);
        }
    }
    double step[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        step[i] = Single(to[i] - from[i]);
        StoreFloat(along + i * 4, step[i]);
    }
    // It faces at a right angle to two of its sides
    StoreFloat(facing, std::fma(toC[2], toB[1], -Single(toC[1] * toB[2])));
    StoreFloat(facing + 4, std::fma(toB[2], toC[0], -Single(toC[2] * toB[0])));
    StoreFloat(facing + 8, std::fma(toC[1], toB[0], -Single(toB[1] * toC[0])));
    Call(ctx, base, vector3d_normalize, facing);
    // All corners are on one line, so it is no piece at all
    if (ctx.f1.f64 == Real(kZero))
        return result;
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(flatPoint + i * 4, from[i] - origin[i]);
    // Where does the line go through the plane? Not if that is behind its beginning, after its end, or farther than another hit
    StoreFloat(facing + 12, Real(kZero));
    Call(ctx, base, ray_plane_intersection, flatPoint, along, facing);
    const double far = ctx.f1.f64;
    if (!(far < Real(hit + 16)) || far < Real(kZero) || far > Real(kOne))
        return result;

    // Look at it from the side where it is largest, and see if the point is between the corners
    const double x = Real(facing), y = Real(facing + 4), z = Real(facing + 8);
    uint32_t axis = 2;
    if (std::fabs(z) < std::fabs(y) || std::fabs(z) < std::fabs(x))
        axis = std::fabs(y) < std::fabs(x) ? 0 : 1;
    const uint32_t axes = kFlatAxes + (axis * 2 + (Real(facing + axis * 4) > Real(kZero) ? 1 : 0)) * 6;
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(along + i * 4, std::fma(step[i], far, from[i]));
    const uint32_t firstAxis = uint32_t(Short(axes)) * 4, secondAxis = uint32_t(Short(axes + 2)) * 4;
    StoreFloat(flatPoint, Real(along + firstAxis));
    StoreFloat(flatPoint + 4, Real(along + secondAxis));
    for (int32_t i = 0; i < count; ++i)
    {
        StoreFloat(corners + uint32_t(i) * 8, Real(Corner(i) + firstAxis));
        StoreFloat(corners + uint32_t(i) * 8 + 4, Real(Corner(i) + secondAxis));
    }
    ctx.f1.f64 = Real(kZero);
    if (!True(Call(ctx, base, polygon2d_contains_point, uint32_t(count), corners, flatPoint)))
        return result;
    // Yes: note how far, and which way the piece faces
    StoreFloat(hit + 16, far);
    Store8(result, 1);
    StoreFloat(hit, x);
    StoreFloat(hit + 4, y);
    StoreFloat(hit + 8, z);
    StoreFloat(hit + 12, Real(kZero));
    return result;
})

// Prepares an object of the physics library by a function that does the work.
//   In:  r3 the object; r4, r5 and r6 what the function wants
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82262560, physics_object_prepare, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, sub_82625D50, object, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
    return object;
})

// Tells the game's mode that a player has touched a thing, if that belongs to the mode; else notes when the thing was touched.
//   In:  r3 the player; r4 the thing
// (name unconfirmed)
H3_REPLACE_INT(82275870, engine_note_touched_thing, {
    constexpr uint32_t kThings = 4, kNoteTouched = 136;
    const uint32_t player = ctx.r3.u32, thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Which kind of game is played? Without one there is nothing to tell
    if (EngineOfMatch(ctx) == 0)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, thing);
    // Only things that can be picked up {data: .., +154 (byte) which kind of object, .., +360 when it was touched}
    if ((ShiftBit(uint32_t(Byte(data + 154))) & kThings) == 0)
        return ctx.r3.u32;
    // {tag: .., +1028 (2 bytes) not 0 = it belongs to a match, such as a flag or a ball}
    if (Load16(TagData(Load32(data)) + 1028) == 0)
    {
        Store32(data + 360, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        return ctx.r3.u32;
    }
    const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
    return CallMethod(ctx, base, engine, kNoteTouched, player);
})

// How many teams there can be on a map in a certain kind of game.
//   In:  r3 the rules {the kind of game, .., +260 bit 0: with teams}; r4 the map
//   Out: r3 = that, or 0 if it is played without teams, or if there is no such map
// (name unconfirmed)
H3_REPLACE_INT(82278638, rules_get_most_teams_on_map, {
    constexpr uint32_t kNumbers = 850;
    const uint32_t rules = ctx.r3.u32, map = ctx.r4.u32;
    GuestFrame frame(ctx, base, 896);
    if ((Load8(rules + 260) & 1) == 0)
        return 0;
    const uint32_t kind = Load32(rules), data = frame.Address(0);
    if (!True(Call(ctx, base, level_table_find, Load32(kCampaigns + 12), map, data)))
        return 0;
    // What is known of the map {.., +850 how many teams for each kind of game (1 byte each), ..}
    return uint32_t(Byte(data + kNumbers + kind));
})

// The step of a film for one tick: reads or stores what the players did, begins it, or ends it.
//   In:  r3 what happens in this tick, 5288 bytes
//   Out: r3 = 1 if the game may go on with this tick
// (name unconfirmed)
H3_REPLACE_INT(82281228, film_step_tick, {
    enum : uint32_t { kNothing = 0, kStopped = 1, kBegins = 2, kStores = 3, kStands = 4, kWaits = 5, kPlays = 6, kEnds = 15 };
    constexpr uint32_t kTickBytes = 5288, kSeedsBytes = 36, kBufferBytes = 256;
    const uint32_t tickData = ctx.r3.u32, step = Load32(kFilmStep), tick = Load32(kFilmTick);
    if (step > kPlays && step != kEnds)
        return std::nullopt;
    GuestFrame frame(ctx, base, 5808);
    const uint32_t done = frame.Address(0), seeds = frame.Address(16), stream = frame.Address(64);
    const uint32_t buffer = frame.Address(224), whole = frame.Address(480);
    // The game's seeds of random numbers belong to each tick: with them it is seen if a film still does the same
    const auto EmptySeeds = [&] {
        Store32(done, 0);
        for (uint32_t i = 0; i < kSeedsBytes; i += 4)
            Store32(seeds + i, 0);
    };
    if (step == kBegins && tick == Load32(kFilmBegin))
    {
        Call(ctx, base, cameras_restore, kFilmLast);
        Store32(kFilmStep, kStores);
    }
    switch (step)
    {
        case kNothing: return 1;
        case kStopped:
        case kWaits: return 0;
        case kStands: return Real(kFilmSpeed) == Real(kZero) ? 1 : 0;

        case kBegins:
        case kStores:
            EmptySeeds();
            Call(ctx, base, film_note_camera, seeds);
            // The seeds are written into a stream and read from it again, so that they are as a film will have them
            Call(ctx, base, bitstream_initialize, stream, buffer, kBufferBytes);
            Call(ctx, base, bit_stream_start, stream, 1u);
            Call(ctx, base, bitstream_write_camera_change, stream, seeds);
            Call(ctx, base, bitstream_write_finish, stream);
            Call(ctx, base, bitstream_reset, stream, 3u);
            Call(ctx, base, message_read_player_request, stream, seeds);
            Call(ctx, base, file_writer_put, kClipFile, seeds, kSeedsBytes, done);
            if (Load32(done) != kSeedsBytes)
                return 0;
            Call(ctx, base, memory_copy, whole, tickData, kTickBytes);
            // In the film the tick stands together with its seeds, and a bit says that they are there
            Store32(whole + 5192, Load32(whole + 5192) | 1);
            Copy(whole + 5196, seeds, kSeedsBytes);
            return True(Call(ctx, base, film_write_step, kClipFile + 136, whole)) ? 1 : 0;

        case kPlays:
        {
            const int32_t last = int32_t(Load32(kFilmEnd));
            // Outside the film nothing can be played
            if (int32_t(tick) < 0 || int32_t(tick) > last)
                return 0;
            // At its end it stands still
            if (int32_t(tick) == last)
            {
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, film_set_speed, 0u, 1u);
                Store32(kFilmStep, kStands);
                return 1;
            }
            EmptySeeds();
            Call(ctx, base, stream_read, kClipFile, seeds, kSeedsBytes, done);
            if (Load32(done) != kSeedsBytes)
                return 0;
            // The thread that draws gets them, so that it can compare
            Call(ctx, base, drawing_set_request, 1u, seeds);
            return 1;
        }

        default:  // kEnds
            if (tick == Load32(kFilmBegin))
            {
                Call(ctx, base, cameras_restore, kFilmLast);
                Call(ctx, base, film_clip_forget);
            }
            return 1;
    }
})

// The step of a camera while a film is watched: the controller changes how fast the film runs, stops it, winds it and opens its page.
//   In:  r3 the camera; f1 how much time has gone by
// (name unconfirmed)
H3_REPLACE_INT(82281E18, film_camera_step, {
    constexpr uint32_t kPageBytes = 60, kNever = 0x82032938;
    // The buttons and sticks of the controller, by where they are in its data
    enum : uint32_t { kSpeed = 12, kLookUp = 24, kLookAside = 36, kBack = 48, kForward = 60, kPause = 120, kOpenPage = 144 };
    enum : uint32_t { kErrorSound = 0, kPageSound = 5 };
    const uint32_t camera = ctx.r3.u32;
    const double time = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    const auto FilmPlays = [&] { return True(Call(ctx, base, game_is_playback_not_3)); };
    const auto PlaySound = [&](uint32_t which) { Call(ctx, base, menu_play_sound, which, kNone); };
    const auto SetSpeed = [&](double speed) {
        ctx.f1.f64 = speed;
        Call(ctx, base, film_request_speed);
    };
    const auto Axis = [&](uint32_t button) {
        Call(ctx, base, latched_value_get_real, button);
        return ctx.f1.f64;
    };
    const double zero = Real(kZero), one = Real(kOne);

    // Only a controller that nobody else uses at the moment, for example a menu
    const uint32_t controller = Call(ctx, base, signed_in_user_find, Load32(camera + 320));
    if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
    {
        const uint32_t input = kButtons + controller * kInputBytes;
        bool pageIsOpen = MenuPage(ctx, base, menu::kSavedFilmControlPad) != 0 || MenuPage(ctx, base, menu::kSavedFilmSnippet) != 0;
        if (FilmPlays())
        {
            // The trigger: the more it is pressed, the faster it runs
            const double pressed = Axis(input + kSpeed);
            if (!True(Call(ctx, base, game_counts_and_is_shown)) && pressed > zero)
            {
                Store8(camera + 344, 1);
                ctx.f1.f64 = Single(Real(kCameraFovScale + 124) + one);
                ctx.f2.f64 = pressed;
                Call(ctx, base, game_pow);  // to the power of
                SetSpeed(Single(Single(ctx.f1.f64) - one));
            }
            else if (Load8(camera + 344) != 0)
            {
                Store8(camera + 344, 0);
                SetSpeed(zero);
            }
        }

        if (!pageIsOpen)
        {
            bool opens = false, isAtEnd = false;
            if (WasPressed(ctx, base, input + kOpenPage))
            {
                if (FilmPlays())
                    opens = true;
                else
                    PlaySound(kErrorSound);
            }
            // At the end of the film, or if something went wrong, it opens by itself
            if (FilmPlays() && (Load32(kFilm + 64) != 0 || Load32(kFilm + 0xFAF8) == Load32(kFilm + 0x1004C)) &&
                Call(ctx, base, film_clip_get_state) == 0)
            {
                opens = true;
                isAtEnd = true;
            }
            if (True(Call(ctx, base, session_seconds_get, 0u)))
                opens = false;
            uint32_t page = 0;
            if (opens)
            {
                if (const uint32_t memory = Call(ctx, base, menu_memory_allocate, kPageBytes))
                    page = Call(ctx, base, screen_request_construct, memory, menu::kSavedFilmControlPad, 0xFFu, 4u, menu::kTopMost);
            }
            // The line of the page that has the light at first is what one probably wants now
            if (page != 0)
            {
                uint32_t text;
                const uint32_t state = Call(ctx, base, film_clip_get_state);
                if (state == 5 || state == 6)
                    text = menu::kEndPreview;
                else if (state == 3 || state == 1)
                    text = menu::kStopRecording;
                else if (isAtEnd)
                    text = menu::kEject;
                else
                    text = Real(kFilmSpeed) > zero ? menu::kPauseFilm : menu::kPlayFilm;
                PlaySound(kPageSound);
                Store32(page + 44, text);
                Store32(page + 32, menu::kButtonList);
                Store32(page + 40, menu::kItem);
                Call(ctx, base, menu_message_post, page);
                pageIsOpen = true;
            }
        }

        if (!pageIsOpen)
        {
            // Stop the film, or let it go on
            if (WasPressed(ctx, base, input + kPause))
            {
                if (!FilmPlays())
                    PlaySound(kErrorSound);
                else if (Real(kFilmSpeed) == zero)
                {
                    SetSpeed(one);
                    Store8(camera + 344, 0);
                }
                else
                    SetSpeed(zero);
            }
            const bool isLocked = True(Call(ctx, base, game_counts)) && Load8(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1416) != 0;
            // Not while the camera is moved
            if (!isLocked && Axis(input + kLookUp) == zero && Axis(input + kLookAside) == zero)
            {
                uint32_t jump = 0;
                if (WasPressed(ctx, base, input + kBack))
                    jump = 1;
                else if (WasPressed(ctx, base, input + kForward))
                    jump = 2;
                // Back to the chapter before, or on to the next one, if there is one
                if (jump != 0)
                {
                    if (FilmPlays() && True(Call(ctx, base, film_has_chapter, jump)))
                        Call(ctx, base, film_request_jump, jump);
                    else
                        PlaySound(kErrorSound);
                }
            }
        }
    }

    // While it is wound to a tick that hasn't come yet, nothing shakes
    const uint32_t goal = Call(ctx, base, game_or_film_position_get);
    if (goal != kNone && int32_t(Load32(kFilmTick)) < int32_t(goal))
    {
        const uint32_t inputs = TlsSlot(ctx, tls::kDirectors);
        StoreFloat(inputs + 1460, Real(kNever));
        StoreFloat(inputs + 1464, Real(kNever));
    }
    // Then the same as for each other camera
    ctx.f1.f64 = time;
    Call(ctx, base, camera_step, camera);
    if (AskWay(ctx, base, camera, kGetWay) == kIsFirstPerson)
    {
        const uint32_t user = TlsSlot(ctx, tls::kDirectors) + Load32(camera + 320) * 12;
        Store32(user + 1412, Call(ctx, base, director_get_view_kind, camera));
    }
    if (Load8(TlsSlot(ctx, tls::kDirectorScripting)) != 0)
        ChangeWay(ctx, base, camera, kIsOwn, zero);
    else if (AskWay(ctx, base, camera, kGetWay) == kIsOwn)
        ChangeWay(ctx, base, camera, kIsDead, zero);
    return ctx.r3.u32;
})

// The console calls this when a piece of a file has been read: notes how that went for who waits.
//   In:  r3 the error or 0; r4 how many bytes; r5 the request {.., +16 what waits: 1 when done, +4 the error, +8 the bytes}
// (name unconfirmed)
H3_REPLACE_INT(822865A8, file_read_done, {
    const uint32_t waiting = Load32(ctx.r5.u32 + 16);
    if (waiting == 0)
        return ctx.r3.u32;
    Store32(waiting + 4, ctx.r3.u32);
    Store32(waiting + 8, ctx.r4.u32);
    h3::native::cseries::atomics::Barrier();
    h3::native::cseries::atomics::Exchange(base, waiting, 1);
    return ctx.r3.u32;
})

// Fills in the header of a texture as the graphics chip wants it.
//   In:  r3 the description {width, +2 height, +4 depth, +5 how many smaller copies, +6 its kind, +7 1 if its data stay in order, +8 how
//        its colors are stored}; r4 the header; r5 1 if the header shall stay as it is made
// (name unconfirmed)
H3_REPLACE_INT(822872E0, texture_header_fill_in, {
    enum : uint32_t { kFlat = 0, kDeep = 1, kCube = 2, kArray = 3 };
    constexpr uint32_t kOwnMemory = 4;
    const uint32_t texture = ctx.r3.u32, header = ctx.r4.u32, stays = ctx.r5.u32 & 0xFF;
    const uint32_t kind = Load8(texture + 6);
    // Other kinds don't exist
    if (kind > kArray)
        return std::nullopt;
    GuestFrame frame(ctx, base, 112);
    const uint32_t isInOrder = Load8(texture + 7), format = Load32(texture + 8), pitch = isInOrder == 0 ? kNone : 0;
    const uint32_t first = frame.Address(48), second = frame.Address(52);  // how much memory the texture and its copies need
    Store32(second, 0);
    Store32(first, 0);
    const uint32_t width = uint32_t(Short(texture)), height = uint32_t(Short(texture + 2));
    const uint32_t depth = uint32_t(Byte(texture + 4)), copies = uint32_t(Byte(texture + 5));
    // Arguments for which there are no registers go onto the stack
    const auto OnStack = [&](std::initializer_list<uint32_t> values) {
        uint32_t at = 4;
        for (const uint32_t value : values)
        {
            Store32(frame.Address(at), value);
            at += 8;
        }
    };
    switch (kind)
    {
        case kFlat:
            OnStack({0, header, second, first});
            Call(ctx, base, texture_describe_flat, width, height, copies, kOwnMemory, format, 0u, 0u, pitch);
            break;
        case kDeep:
            OnStack({pitch, header, second, first});
            Call(ctx, base, sub_825F23F0, width, height, int32_t(depth) > 1 ? depth : 1u, copies, kOwnMemory, format, 0u, 0u);
            break;
        case kCube:
            OnStack({second, first});
            Call(ctx, base, sub_825F2190, width, copies, kOwnMemory, format, 0u, 0u, pitch, header);
            break;
        default:
            OnStack({pitch, 0, header, second, first});
            Call(ctx, base, sub_825F22C0, width, height, depth, copies, kOwnMemory, format, 0u, 0u);
            break;
    }
    // Four bits in the header's last part say how it is stored in memory (their exact meaning isn't known)
    if (isInOrder != 0 && stays == 0)
        Store32(header + 44, (Load32(header + 44) & ~0x3Cu) | 4);
    return ctx.r3.u32;
})

// Makes the header of a texture and lets it use the memory where its data are.
//   In:  r3 {the texture {.., +12 its data, .., +32 its smaller copies or 0, .., +40 the description, see texture_make_header}, +4 the
//        header}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(822874A8, texture_begin_using, {
    const uint32_t texture = Load32(ctx.r3.u32), header = Load32(ctx.r3.u32 + 4);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, texture_header_fill_in, texture + 40, header, Load32(texture + 32) != 0 ? 1u : 0u);
    // Its data stay in order: the smaller copies lie at a place of their own. Otherwise all of it is one after the other
    if (Load8(texture + 47) != 0)
    {
        const uint32_t copies = Load32(texture + 32), data = Load32(texture + 12);
        Call(ctx, base, texture_addresses_move, header, copies != 0 ? copies : data, data);
    }
    else
        Call(ctx, base, XGOffsetResourceAddress, header, Load32(texture + 12));
    return 1;
})

// The same for two textures that share their memory.
//   In:  r3 {the textures {.., +12 their data, .., +32 the smaller copies or 0, .., +40 and +52 the descriptions}, +4 two headers, 52 bytes
//        each}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(822877E8, texture_pair_begin_using, {
    constexpr uint32_t kHeaderBytes = 52, kDescriptionBytes = 12;
    const uint32_t texture = Load32(ctx.r3.u32), headers = Load32(ctx.r3.u32 + 4);
    GuestFrame frame(ctx, base, 48);
    // Both have the same data, but each its own description, for example another way of storing colors
    const uint32_t hasCopies = Load32(texture + 32) != 0 ? 1 : 0;
    Call(ctx, base, bitmap_make_header_pair, texture + 40, headers, hasCopies, texture + 52, headers + kHeaderBytes, hasCopies);
    // Then tell each header where its data are; the smaller copies can lie at a place of their own
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t header = headers + i * kHeaderBytes;
        if (Load8(texture + 47 + i * kDescriptionBytes) != 0)
            Call(ctx, base, texture_addresses_move, header, Load32(texture + 32), Load32(texture + 12));
        else
            Call(ctx, base, XGOffsetResourceAddress, header, Load32(texture + 12));
    }
    return 1;
})

// Makes the table of factors that turns the corners' numbers of a surface into another form.
//   In:  r3 the surface {.., +24 to +36 the range of its two numbers}; r4 which form, 1 to 6: how many numbers a corner has; r5 where to
//        put 6 times as many factors, and at +144 how many these are
// (name unconfirmed)
H3_REPLACE_INT(82289A10, corner_factors_make, {
    const uint32_t surface = ctx.r3.u32, count = ctx.r4.u32, factors = ctx.r5.u32;
    if (count < 1 || count > 6)
        return std::nullopt;
    GuestFrame frame(ctx, base, 32);
    // All 0 at first
    Store32(factors + 144, count * 6);
    for (uint32_t i = 0; i < count * 6; ++i)
        StoreFloat(factors + i * 4, Real(kZero));
    const double one = Real(kOne);
    const auto SetRow = [&](uint32_t which, double low, double high) {
        ctx.f1.f64 = low;
        ctx.f2.f64 = high;
        Call(ctx, base, reals_scatter_scaled, surface, factors, which, count);
    };
    const auto SetOne = [&](uint32_t row, uint32_t column) { StoreFloat(factors + (row * count + column) * 4, one); };
    // One or two numbers have to be moved into their range
    if (count == 1)
        SetRow(0, one, one);
    else if (count == 2)
    {
        SetRow(0, Real(surface + 24), Real(surface + 28));
        SetRow(1, Real(surface + 32), Real(surface + 36));
    }
    // Four or six only change their places
    else if (count == 4 || count == 6)
    {
        SetOne(1, 0);
        SetOne(0, 1);
        SetOne(5, 2);
        SetOne(4, 3);
        if (count == 6)
        {
            SetOne(2, 4);
            SetOne(3, 5);
        }
    }
    return ctx.r3.u32;
})

// Begins the sounds and effects that an animation has at one of its places.
//   In:  r3 who plays it {.., +4 the animations' data}; r4 which animation, two bytes; r5 bits, in the upper half; r6, r7 and r8 more for
//        them; on the stack one more
//   Out: r3 = 1 if one began
// (name unconfirmed)
H3_REPLACE_INT(8228AED8, animation_begin_effects, {
    constexpr uint32_t kHasEffects = 0x8, kOnlyFirst = 0x10000;
    const uint32_t player = ctx.r3.u32, animation = ctx.r4.u32, bits = uint32_t(ctx.r5.u64 >> 32), caller = ctx.r1.u32;
    const uint32_t first = ctx.r6.u32, start = ctx.r7.u32, way = ctx.r8.u32;
    Store64(caller + 32, ctx.r5.u64);
    Store16(caller + 30, animation);
    GuestFrame frame(ctx, base, 144);
    // The caller has seen that there are none
    if ((bits & kHasEffects) == 0)
        return 0;
    const uint32_t data = Load32(player + 4), last = Load32(caller + 92);
    if (int32_t(Load32(data + 4)) >= 3)
        return True(Call(ctx, base, cluster_pieces_line_test, player, animation, bits, first, start, way, last)) ? 1 : 0;

    // Older data: groups of effects {how to begin, +4 how many, +8 their numbers}
    const uint32_t sequence = Load32(data + 184) + Load8(caller + 31) * 220;
    const uint32_t effects = Load32(data + 744) + uint32_t(Short(sequence + 156)) * 76, place = uint32_t(Byte(caller + 30));
    uint32_t began = 0;
    // {.., +52 how many groups, +56 the groups, 16 bytes each}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(effects + 52)); ++i)
    {
        const uint32_t group = Load32(effects + 56) + i * 16;
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(group + 4)); ++k)
        {
            const uint32_t effect = Load16(Load32(group + 8) + k * 2);
            // Each effect only once at the same place
            if (!True(Call(ctx, base, thread_hash_table_add, place, effect)))
                continue;
            if (True(Call(ctx, base, collision_test_instance_piece, player, effect, bits, first, start, way, last)))
                began = 1;
            if (began != 0 && (bits & kOnlyFirst) != 0)
                return 1;
        }
    }
    return began;
})

// In which part of the level the camera for looking around is, when nobody plays.
//   Out: r3 = that, or -1
// (name unconfirmed)
H3_REPLACE_INT(82292930, director_get_level_part, {
    enum : uint32_t { kAtPlace = 1, kAtOther = 2, kOnWay = 3, kAtObject = 4, kAtStart = 5 };
    GuestFrame frame(ctx, base, 128);
    const uint32_t director = TlsSlot(ctx, tls::kScriptedCamera), camera = frame.Address(48);
    uint32_t place = 0;
    // It depends on what the camera does. Its place always stands with the part of the level next to it
    switch (Load16(director + 2))
    {
        case kAtPlace: place = director + 24; break;
        case kAtOther: place = director + 64; break;
        case kOnWay:
            if (True(Call(ctx, base, scripted_camera_get_animation_place, camera, frame.Address(0))))
                place = camera + 40;
            break;
        case kAtObject:
        {
            const uint32_t object = Call(ctx, base, cinematic_get_object);
            if (object == kNone)
                break;
            place = frame.Address(8);
            Call(ctx, base, unit_get_view, object, place, frame.Address(24));
            break;
        }
        case kAtStart:
            // Where it begins is only known when a cutscene says so
            if (Load32(director + 64) == kNone)
                break;
            Call(ctx, base, scripted_camera_get_picture_place, 0u, camera);
            place = camera + 40;
            break;
        default: break;
    }
    // Without a camera there is no such part
    return place != 0 ? Call(ctx, base, place_get_cluster, place) : kNone;
})

// Moves a camera that flies free for one step, without a player and without limits.
//   In:  r6 the camera's data; other arguments go on as they are
// (name unconfirmed)
H3_REPLACE_INT(822930D8, free_camera_step, {
    return Call(ctx, base, scripted_camera_fill_wish, 0u, 0u, ctx.r6.u32);
})

// Does a camera's player want that their view is turned upside down when they fly?
//   In:  r3 the camera
//   Out: r3 = 1 if yes, or if there is no player
// (name unconfirmed)
H3_REPLACE_INT(82293668, camera_is_flying_turned, {
    const uint32_t user = Load32(ctx.r3.u32 + 320);
    if (user == kNone)
        return 1;
    const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4);
    return player == kNone ? 1 : uint32_t(Load8(TlsElement(ctx, kPlayers, player, 880) + 764));
})

// The step of a player's camera when they can choose whom to watch: takes what they do with their controller, follows their body when they have
// one again, and finds somebody else when the one that it watched is gone.
//   In:  r3 the camera; f1 how much time has gone by
// (name unconfirmed)
H3_REPLACE_INT(82293B10, camera_step, {
    constexpr uint32_t kNextThing = 132, kFindTarget = 36, kPeople = 0x1003, kIsWatched = 1;
    const uint32_t camera = ctx.r3.u32;
    const double time = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero);
    const auto Way = [&](uint32_t function, auto... arguments) { return AskWay(ctx, base, camera, function, arguments...); };
    const auto IsLocked = [&] { return True(Call(ctx, base, director_camera_is_free, camera)); };

    // Only a controller that nobody else uses at the moment, for example a menu
    const uint32_t controller = Call(ctx, base, signed_in_user_find, Load32(camera + 320));
    Call(ctx, base, camera_check_target, camera);
    bool changesNext = false;
    if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
    {
        const uint32_t input = kButtons + controller * kInputBytes;
        // (What this byte is for isn't known)
        if (Load8(input + 9) != 0xFF)
            Store8(input + 9, kNone);
        bool choosesTarget = false;
        if (!IsLocked())
        {
            if (True(Call(ctx, base, director_choose_player, camera)))
            {
                Store32(camera + 332, kFollows);
                ChangeWay(ctx, base, camera, kFollows, zero);
            }
            choosesTarget = Load32(camera + 336) == 0;
        }
        if (choosesTarget)
            Call(ctx, base, sign_in_window_update, camera);
        else
            Call(ctx, base, menu_close_for_controller, camera);
        Call(ctx, base, camera_change_by_buttons, camera, input);
        changesNext = MenuPage(ctx, base, menu::kStartMenu) == 0 && WasPressed(ctx, base, input + kNextThing);
    }
    if (changesNext)
    {
        // The controller changes the next of three things; if it flies free only the first or the last
        const uint32_t way = Way(kGetWay);
        const bool hasThree = !IsLocked() && way != kFliesFree;
        const uint32_t now = Load32(camera + 336);
        Store32(camera + 336, hasThree ? uint32_t(int32_t(now + 1) % 3) : now == 0 ? 2 : 0);
    }

    if (Way(kGetWay) == kFliesFree)
    {
        // Somebody whom it may watch is there again
        const uint32_t target = Way(kGetTarget);
        if (target != kNone && Call(ctx, base, camera_choose_for_dead_player, target, Load32(camera + 320)) == kIsWatched &&
            True(ChangeWay(ctx, base, camera, kCircles, zero)))
        {
            Way(kSetTarget, target);
            Way(kSetPlace, camera + 124);
            Store8(camera + 4 + 34, 1);
            StoreFloat(camera + 4 + 24, Real(kCameraFovScale + 104));
        }
    }

    // A camera that follows a player looks at their body
    if (Way(kGetWay) != kIsOwn && Way(kGetWay) != kIsScene && Way(kGetWay) != kIsFirstPerson && Load32(camera + 324) != kNone)
    {
        // {.., +40 their body, +44 their dead body}
        const uint32_t player = TlsElement(ctx, kPlayers, Load32(camera + 324), 880);
        if (Load32(player + 40) != kNone)
        {
            if (Way(kGetTarget) != Load32(player + 40))
            {
                ChangeWay(ctx, base, camera, Load32(camera + 332), zero);
                Way(kSetTarget, Load32(player + 40));
            }
        }
        else if (Load32(player + 44) != kNone)
        {
            const uint32_t way = Way(kGetWay);
            bool looksAtBody = way == kIsDead || way == kFollows;
            if (way == kCircles)
            {
                const uint32_t body = Load32(player + 44);
                if (Call(ctx, base, object_try_and_get_and_verify_type, body, kPeople) != 0 &&
                    (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, body) + 3))) & 1) != 0)
                    looksAtBody = ((Load16(Data(ctx, body) + 1096) >> 4) & 1) != 0;
            }
            // Looks at the dead body, from anywhere
            if (looksAtBody)
            {
                ChangeWay(ctx, base, camera, kFliesFree, zero);
                Way(kSetTarget, Load32(player + 44));
            }
        }
    }

    // Is there somebody whom it can watch?
    bool findsOther = false;
    if (Way(kGetTarget) != kNone)
    {
        Store8(camera + 341, 1);
        const uint32_t where = frame.Address(0);
        Call(ctx, base, object_get_root_location, Way(kGetTarget), where);
        findsOther = Load8(where) == 0xFF;  // it is nowhere in the level
    }
    else if (!IsLocked())
    {
        findsOther = true;
        if (Load32(camera + 324) != kNone)
        {
            // A player who only looks on and has had no body yet
            const uint32_t player = TlsElement(ctx, kPlayers, Load32(camera + 324), 880);
            if (Load32(player + 40) == kNone && Load32(player + 44) == kNone && Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient &&
                True(Call(ctx, base, game_is_playback)) && (Load32(player + 4) & 8) == 0 && True(Call(ctx, base, forge_is_running)))
                findsOther = false;
        }
    }
    if (findsOther)
        CallMethod(ctx, base, camera, kFindTarget);

    if (Way(kGetWay) == kIsScene)
    {
        Store32(camera + 52, Load32(camera + 52) | 4);
        Call(ctx, base, film_camera_check_place, camera);
    }
    ctx.f1.f64 = time;
    return Call(ctx, base, director_update_camera, camera);
})

// May the player look around with their camera?
//   In:  r3 the camera
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(822940A8, camera_can_look_around, {
    const uint32_t camera = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    return Load32(camera + 336) != 2 && !True(Call(ctx, base, director_camera_is_free, camera)) ? 1 : 0;
})

// Goes back to following somebody when they have got up, or looks at them as at a dead one when they lie there.
//   In:  r3 the camera
// (name unconfirmed)
H3_REPLACE_INT(822942F8, camera_check_target, {
    constexpr uint32_t kPeople = 0x1003, kSettingsTime = 136;
    const uint32_t camera = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t way = AskWay(ctx, base, camera, kGetWay);
    const uint32_t watched = Call(ctx, base, object_try_and_get_and_verify_type, AskWay(ctx, base, camera, kGetTarget), kPeople);
    // Only for a player's character, and only if the camera looks from outside
    if (watched == 0 || Load32(watched + 380) == kNone || way == kIsFirstPerson || way == kIsOwn)
        return ctx.r3.u32;
    // {.., +40 their body, +44 their dead body}
    const uint32_t player = TlsElement(ctx, kPlayers, Load32(watched + 380), 880);
    const uint32_t body = Load32(player + 40) != kNone ? Load32(player + 40) : Load32(player + 44);
    const uint32_t state = Call(ctx, base, unit_is_seen_in_third_person, body, frame.Address(0));
    if (Load32(camera + 332) != kIsDead)
        return ctx.r3.u32;
    // The body is seen from outside: follow it, if it is alive
    if (state == 1)
    {
        if (body == kNone)
            return ctx.r3.u32;
        const uint32_t entry = ObjectEntry(ctx, body);
        if ((ShiftBit(uint32_t(Load8(entry + 3))) & kPeople) == 0 || ((Load32(Load32(entry + 12) + 276) >> 2) & 1) != 0)
            return ctx.r3.u32;
        return ChangeWay(ctx, base, camera, kFollows, Real(kCameraFovScale + kSettingsTime));
    }
    // Seen through its own eyes: the way changes with a short move
    if (state == 0 && True(Call(ctx, base, unit_weapon_feature_available, body)))
        ChangeWay(ctx, base, camera, kIsDead, Real(kCameraFovScale + kSettingsTime));
    return ctx.r3.u32;
})
