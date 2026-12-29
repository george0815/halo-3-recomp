// Functions for agreements between sides of the AI, finding and copying stored files, glass that breaks, marks on walls, and the start
// and end of effects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F5770, game_globals_get_damage_scale);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(8219E8C8, vector3d_normalize_in_place);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE198, file_get_size);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BE390, physics_add_level_shapes);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7FC0, content_file_begin_writing);
H3_GAME_FUNCTION(821E81D0, stored_file_get_ending);
H3_GAME_FUNCTION(821E82E8, stored_file_read_head);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821E9CA8, stored_file_kind_get_name);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821EFCA8, text_append_256);
H3_GAME_FUNCTION(822239F0, game_allegiance_set_pair);
H3_GAME_FUNCTION(82223D60, failure_count_set);
H3_GAME_FUNCTION(822281D0, stored_work_is_running);
H3_GAME_FUNCTION(82228790, stored_file_name_is_of_kind);
H3_GAME_FUNCTION(82229BF0, breakable_surfaces_initialize_for_new_map);
H3_GAME_FUNCTION(8222B760, breakable_surface_is_whole);
H3_GAME_FUNCTION(8222BBD0, surface_edge_is_shortest);
H3_GAME_FUNCTION(8222BDE8, breakable_hits_add);
H3_GAME_FUNCTION(8222CC80, structure_bsp_get_instance_geometry);
H3_GAME_FUNCTION(8222CD88, breakable_surface_break);
H3_GAME_FUNCTION(8222ECD8, clusters_seen_changed);
H3_GAME_FUNCTION(8222F760, decal_system_delete);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(82232B08, seen_rooms_add);
H3_GAME_FUNCTION(82232B88, seen_rooms_copy);
H3_GAME_FUNCTION(822349B8, effect_delete);
H3_GAME_FUNCTION(82236068, thing_find_map_part);
H3_GAME_FUNCTION(8223C898, effect_lightprobes_take_state);
H3_GAME_FUNCTION(8223C970, effect_counts_take_state);
H3_GAME_FUNCTION(8223CA48, effect_messages_take_state);
H3_GAME_FUNCTION(8223CB20, shared_queue_make_empty);
H3_GAME_FUNCTION(8223CB78, shared_list_add_92);
H3_GAME_FUNCTION(8223CC98, shared_bit_set);
H3_GAME_FUNCTION(8223CD08, damage_notes_copy);
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(822B3E30, particles_initialize);
H3_GAME_FUNCTION(822B3F08, particles_initialize_for_new_map);
H3_GAME_FUNCTION(822B3FC0, particles_dispose_from_old_map);
H3_GAME_FUNCTION(822B4060, particles_find_places_again);
H3_GAME_FUNCTION(822B4548, contrails_initialize);
H3_GAME_FUNCTION(822B4620, contrails_initialize_for_new_map);
H3_GAME_FUNCTION(822B46D8, contrails_dispose_from_old_map);
H3_GAME_FUNCTION(822B6598, light_volumes_initialize_for_new_map);
H3_GAME_FUNCTION(822B6AD0, beams_initialize_for_new_map);
H3_GAME_FUNCTION(823AD410, file_write_content_block);
H3_GAME_FUNCTION(824638F0, light_volume_gpu_stores_make);
H3_GAME_FUNCTION(824646B0, beam_gpu_stores_make);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // The shapes of the level: {.., +64 the surfaces, .., +76 the edges, .., +88 the corners}. A surface has 12 bytes {.., +2 (2 bytes) its first
    // edge,
    // +4 (2 bytes) its material, +6 (2 bytes) its number in a set, +8 (2 bytes) the set, +10 (byte) bits: 8 it can break}, a corner 16 {its place,
    // ..}
    constexpr uint32_t kSurfaceBytes = 12, kEdgeBytes = 12, kCornerBytes = 16;
    // An edge lies between two surfaces, and both use it. Numbers of 2 bytes each: {+0 and +2 its corners, +4 the next edge around the surface on
    // the left, +6 the same for the right one, +8 the surface on the left, +10 the one on the right}
    bool IsOnRight(uint32_t edge, uint32_t surface) { return SignedShort(edge + 10) == surface; }
    uint32_t NextEdge(uint32_t edge, bool isOnRight) { return uint32_t(Load16(edge + (isOnRight ? 6 : 4))); }
}

// Notes that somebody of one side has hurt a friend of the other. When that happened too often, the two sides are no longer friends. One
// deed counts only once in 0.2 seconds.
//   In:  r3 side: the side that did it
//        r4 other: the side that it was done to
//        r5 deed: how bad it was: 0 a little, 1 more, 2 it was good and takes a point away, 3 so bad that it is enough at once
//   Out: r3 = 1 when they have just become enemies
H3_REPLACE_INT(82223638, ai_allegiance_break, {
    constexpr uint32_t kSecondsBetweenDeeds = 0x8203385C;  // 0.2
    constexpr uint32_t kAgreementBytes = 20, kNeverForgotten = 0xFFFF;
    enum Deed : int16_t { kLittle, kMore, kGood, kEnoughAtOnce };
    const uint32_t deed = ctx.r5.u32, other = ctx.r4.u32, side = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Not on a console that only follows the one that leads the game: that one decides
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    // {how many, +4 the agreements: {one side, +2 the other, +4 the limit, +6 how long the points are remembered, +8 and +9 (bytes) for each side
    // whether its deeds count, .., +12 the points so far, +14 the time left, +16 when the last deed was}}
    const uint32_t agreements = TlsSlot(ctx, tls::kAllegiances);
    const int32_t count = Short(agreements);
    const double seconds = Real(kSecondsBetweenDeeds), half = Real(kHalf);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t agreement = agreements + 4 + uint32_t(i) * kAgreementBytes, first = SignedShort(agreement),
            second = SignedShort(agreement + 2);
        // Is it this agreement? The two sides can stand in it either way around
        if (!(first == side && second == other && Load8(agreement + 9) != 0) && !(second == side && first == other && Load8(agreement + 8) != 0))
            continue;
        // Too soon after the last deed?
        const uint32_t last = Load32(agreement + 16), time = TlsSlot(ctx, kGameTime), perSecond = SignedShort(time + 4), now = Load32(time + 12);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(perSecond))));
        Store32(frame.Address(0), ToWhole(Single(ToReal(perSecond) * seconds + half)));
        if (int32_t(now - last) <= int32_t(Load32(frame.Address(0))))
            continue;
        Store32(agreement + 16, now);
        // How many points this deed is worth
        uint32_t worth = 0;
        switch (int16_t(deed))
        {
        case kLittle:
            worth = 1;
            break;
        case kMore:
            worth = 3;
            break;
        case kGood:
            worth = uint32_t(-1);
            break;
        case kEnoughAtOnce:
            // As many as are missing, but at least one
            const int32_t missing = Short(agreement + 4) - Short(agreement + 12);
            worth = missing < 1 ? 1 : uint32_t(missing);
            break;
        }
        const uint32_t points = Load16(agreement + 12) + worth, remembered = Load16(agreement + 6);
        Store16(agreement + 12, points);
        if (remembered != kNeverForgotten)
            Store16(agreement + 14, remembered);
        // Enough: from now on they are enemies
        const int32_t limit = Short(agreement + 4);
        if (limit == -1 || int16_t(points) < limit)
            return 0;
        Call(ctx, base, game_allegiance_set_pair, agreement, 1u, 0u, 1u);
        return 1;
    }
    return 0;
})

// The player's side becomes friends or enemies with a side: changes the player's agreements with all friends of that side in the same way.
//   In:  r3 side: the first side
//        r4 other: the second side; one of the two is the player's
//        r5 isBroken: 1 if they fight each other now
//        r6 isRemoved: 1 if the agreements end
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82223838, ai_allegiance_set_for_friends_of_player, {
    constexpr uint32_t kPlayerSide = 1, kAgreementBytes = 20;
    const uint32_t isRemoved = ctx.r6.u32, isBroken = ctx.r5.u32, other = ctx.r4.u32, side = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // {how many, +4 the agreements: {one side, +2 the other, ..}}
    const uint32_t agreements = TlsSlot(ctx, tls::kAllegiances);
    const auto ChangeFriendsOf = [&](uint32_t whom)
    {
        for (uint32_t i = 0; int32_t(i) < Short(agreements); ++i)
        {
            // The player can stand in the first or in the second place
            const uint32_t agreement = agreements + 4 + i * kAgreementBytes;
            if ((Load16(agreement) == kPlayerSide && True(Call(ctx, base, teams_are_allied, SignedShort(agreement + 2), whom)))
                || (Load16(agreement + 2) == kPlayerSide && True(Call(ctx, base, teams_are_allied, SignedShort(agreement), whom))))
                Call(ctx, base, game_allegiance_set_pair, agreement, isBroken, isRemoved, 0u);
        }
    };
    if (side == kPlayerSide)
        ChangeFriendsOf(other);
    else if (other == kPlayerSide)
        ChangeFriendsOf(side);
    return side;
})

// Notes that a player did what a hint told them ("press this button to throw a grenade"). After a rest the hint may come back, but when they did
// it often enough, it never does. How often they did it stands in two bits for each hint: the low ones first, the high ones two words later.
//   In:  r3 hint: its number
//        r4 data: what the console remembers about this user's hints {.., +444 the bits}
//        r5 settings of the hint: {.., +6 how often they have to do it (u16), +10 how many seconds it rests}, may be 0
//        r6 out: the hint's state {4 it rests or 5 never again, for how many ticks}
//   Out: r3 = 1 when it never comes back
// (name unconfirmed)
H3_REPLACE_INT(82225D50, hint_note_followed, {
    const uint32_t hint = ctx.r3.u32, data = ctx.r4.u32, settings = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kRests = 4, kNeverAgain = 5, kUsualRest = 5, kMostThatCounts = 3;
    GuestFrame frame(ctx, base, 32);
    // The hint may come back, but not before so many seconds are over
    const auto Rest = [&](uint32_t seconds) {
        Store16(out, kRests);
        Store16(out + 2, SignedShort(TlsSlot(ctx, kGameTime) + 4) * seconds);
    };
    if (settings == 0)
    {
        Rest(kUsualRest);
        return 0;
    }
    // Without a limit it always comes back. Two bits can't count further than 3
    const uint32_t most = Load16(settings + 6);
    if (most == 0 || most > kMostThatCounts)
    {
        Rest(SignedShort(settings + 10));
        return 0;
    }
    // How often did they do it, with this time?
    const uint32_t bits = data + 444, low = bits + uint32_t(int32_t(hint) >> 5) * 4, high = low + 8, bit = ShiftBit(hint & 0x1F);
    const uint32_t times = ((Load32(low) & bit) != 0 ? 1 : 0) + ((Load32(high) & bit) != 0 ? 2 : 0) + 1;
    if (times >= most)
    {
        // Often enough: they know it now. Both bits are set, which is the most that can be noted
        Store16(out + 2, 0);
        Store16(out, kNeverAgain);
        Store32(low, Load32(low) | bit);
        Store32(high, Load32(high) | bit);
        return 1;
    }
    Rest(SignedShort(settings + 10));
    Call(ctx, base, failure_count_set, bits, hint, times);
    return 0;
})

// Tells whether a place is near to a flat piece in space: near to its plane and inside of the ball around it.
//   In:  r3 kind: {which kind of piece; below 1 its plane may have no direction}
//        r4 plane: {plane, +16 the middle of the ball, +28 how large it is}
//        r5 place
//        r7 distance: gets how far the place is above the plane
//        f1 limit: how near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82227FB0, plane_with_ball_is_near, {
    const uint32_t kind = ctx.r3.u32, plane = ctx.r4.u32, place = ctx.r5.u32, distance = ctx.r7.u32;
    const double limit = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t whichKind = Load32(kind);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    const double planeX = Real(plane), planeY = Real(plane + 4), planeZ = Real(plane + 8);
    // How far is the place above the plane?
    const double along = Single(z * planeZ + Single(planeX * x + Single(y * planeY)));
    const double above = Single(along - Real(plane + 12));
    StoreFloat(distance, above);
    // A plane without a direction counts for nothing. (The other kinds have no such check)
    if (int32_t(whichKind) < 1 && Single(planeX * planeX + Single(planeY * planeY + Single(planeZ * planeZ))) == Real(kZero))
        return 0;
    // And how far from the ball?
    const double dx = Single(x - Real(plane + 16)), dy = Single(y - Real(plane + 20)), dz = Single(z - Real(plane + 24));
    const double fromMiddle = Single(std::sqrt(Single(dy * dy + Single(dx * dx + Single(dz * dz)))));
    return Single(fromMiddle - Real(plane + 28)) < limit && std::fabs(above) < limit ? 1 : 0;
})

// Begins to look in the background for the files that the game has stored on the hard disk for a user.
//   In:  r3 list: the list that gets the files
//        r4 kind: which kind of files
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822283F0, stored_file_search_begin, {
    constexpr uint32_t kNumberIsSet = 0x82084F90, kStoredFileSearchStep = 0x822284D0;
    const uint32_t list = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t task = list + 0x3A0C;
    // Waits until the last search has ended
    const uint32_t isOver = Call(ctx, base, wait_until_done, task, kNumberIsSet, 1u);
    if (Load8(kHasStorage) == 0)
        return isOver;
    // {the kind that was searched for before, the list}: what the search gets to know
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    const uint32_t kindBefore = Load32(list);
    Store32(frame.Address(4), list);
    Store32(list, kind);
    Store32(frame.Address(0), kindBefore);
    Barrier();
    // "It must end" is off, and the state is 1: not begun yet. Other threads read both
    Exchange(base, list + 0x3A10, 0u);
    Barrier();
    Exchange(base, list + 4, 1u);
    // The step below runs again and again in the background until it says that it is over
    const uint32_t started = Call(ctx, base, file_work_add, 5u, frame.Address(0), 8u, kStoredFileSearchStep, task, 1u);
    Store32(list + 14856, started);
    return started;
})

// Does one step of the search for stored files: begins it, or looks at the next file and puts it into the list when it is of the right
// kind. There is room for 26.
//   In:  r3 task: {.., +4 the list, +8 (byte) whether the search is open}
//   Out: r3 = 1 when it is over, 0 as long as there are more files
// (name unconfirmed)
H3_REPLACE_INT(822284D0, stored_file_search_step, {
    constexpr uint32_t kAllFiles = 0x8203BAF8, kFolder = 0x8203E674;  // "*.*", ..
    constexpr uint32_t kFileBytes = 536, kMostFiles = 26;
    enum State : uint32_t { kNotBegun = 1, kSearches = 2, kIsOver = 3 };
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 864);
    // {the wanted kind, +4 the state, +8 the files (536 bytes each), +13944 how many, +13952 the search, +14864 not 0: somebody stops it}
    const uint32_t list = Load32(task + 4), search = list + 13952, file = frame.Address(0);
    const auto Read = [&](uint32_t at)
    {
        const uint32_t value = Load32(list + at);
        Barrier();
        return value;
    };
    const auto SetState = [&](State state)
    {
        Barrier();
        Exchange(base, list + 4, state);
    };
    if (Read(4) == kNotBegun)
    {
        if (Read(14864) == 0)
        {
            // Opens the folder of saved files
            const uint32_t folder = frame.Address(544);
            Call(ctx, base, file_reference_make, folder, kFolder, 1u);
            Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
            SetState(kSearches);
            Store8(task + 8, 1);
        }
        else
            SetState(kIsOver);
    }
    else if (Read(4) == kSearches)
    {
        // One more file, unless somebody stops the search or there is none
        if (Read(14864) != 0 || !True(Call(ctx, base, file_search_next, search, file, frame.Address(528))))
            SetState(kIsOver);
        else if (True(Call(ctx, base, stored_file_name_is_of_kind, Load32(list), file)))
        {
            if (True(Call(ctx, base, stored_file_read_head, file, frame.Address(280))))
            {
                // Copies the description first and counts it afterwards, so that nobody reads half of one
                Store32(frame.Address(272), 1);
                Call(ctx, base, memory_copy, list + 8 + Read(13944) * kFileBytes, file, kFileBytes);
                Barrier();
                Add(base, list + 13944, 1);
            }
            else
                Call(ctx, base, file_delete, file);  // a broken file is thrown away
        }
    }
    if (Read(13944) == kMostFiles)
        SetState(kIsOver);
    // It is over: closes the folder
    const bool isOver = Read(4) != kSearches;
    if (isOver && Load8(task + 8) != 0)
        Call(ctx, base, file_search_end, search);
    return isOver ? 1 : 0;
})

// Makes the path for a new stored file: the folder, the time as its name, and the ending that belongs to its kind.
//   In:  r3 kind: which kind of file
//        r4 out: gets the path, 256 letters
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82228908, stored_file_make_new_path, {
    constexpr uint32_t kFormat = 0x820020FC, kBackslash = 0x8203CEF4, kFolder = 0x8203E674;
    const uint32_t kind = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, csstrncpy, out, kFolder, 256u);
    Store8(out + 255, 0);
    Call(ctx, base, text_append_256, out, kBackslash);
    // The time as a number; so every file gets a name of its own
    const uint32_t name = Call(ctx, base, time_get_seconds, 0u);
    const uint32_t ending = Call(ctx, base, stored_file_get_ending, kind, 0u);
    return Call(ctx, base, text_print_more_256, out, kFormat, name, ending);
})

// Copies a file, such as a film or a map, to the storage device of a user and gives it a new name on the way. Each call does one step: 0
// makes the new file, 1 waits for the device, 2 opens both, 3 copies one piece, 4 writes the end and closes both.
//   In:  r3 task: {the step, the user, +8 from, +12 to, +16 the description, +20 the file on the device, +24 the size, +28 gets whether
//          it is over}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(82229270, stored_file_copy_step, {
    const uint32_t task = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8608);
    enum Step : uint32_t { kMakeFile, kWaitForDevice, kOpenBoth, kCopyPiece, kWriteEnd };
    enum class Result { kFailed, kGoesOn, kIsOver };
    constexpr uint32_t kUserBytes = 672, kMostBytes = 8192, kPieceHead = 12, kHead = 264, kEnd = 17, kMostLetters = 16;
    constexpr uint32_t kNameOfHead = 0x63686472, kNameOfEnd = 0x5F656F66;  // "chdr", "_eof"
    const uint32_t user = Load32(task + 4), device = kStoredFiles + user * kUserBytes;
    const auto Source = [&] { return Load32(task + 8); };
    const auto Target = [&] { return Load32(task + 12); };
    // Reads the next bytes of the old file, if it has so many (+268 says how far it has been read)
    const auto Read = [&](uint32_t bytes, uint32_t to)
    {
        const uint32_t source = Source();
        return Load32(task + 24) - Load32(source + 268) >= bytes && True(Call(ctx, base, file_read_bytes, source, bytes, 1u, to));
    };
    const auto Write = [&](uint32_t bytes, uint32_t from) { return True(Call(ctx, base, file_write, Target(), bytes, from)); };
    const auto GoTo = [&](Step step) { Store32(task, step); return Result::kGoesOn; };

    // Gives the new file the name from the description, and asks the device for it
    const auto MakeFile = [&]
    {
        const uint32_t description = Load32(task + 16), kind = Load32(description + 184), contentKind = Call(ctx, base, stored_kind_to_list_kind,
            kind);
        if (contentKind > 14)
            return Result::kFailed;
        const uint32_t name = Call(ctx, base, stored_file_kind_get_name, kind);
        Call(ctx, base, stored_file_make_name_free, user, kind, description + 8, kMostLetters);
        const uint32_t isMade = Call(ctx, base, content_file_begin_writing, Load32(task + 4), contentKind, Load32(task + 16) + 8, name, Target(),
            task + 20);
        return True(isMade) && Load32(task + 20) != kNone ? GoTo(kWaitForDevice) : Result::kFailed;
    };
    // Opens the new file for writing (2) and the old one for reading (1), and notes how long it is
    const auto OpenBoth = [&]
    {
        const uint32_t failure = frame.Address(12);
        if (!True(Call(ctx, base, file_create, Target())) || !True(Call(ctx, base, file_open, Target(), 2u, failure))
            || !True(Call(ctx, base, file_open, Source(), 1u, failure)))
            return Result::kFailed;
        return True(Call(ctx, base, file_get_size_by_name, Source(), task + 24)) ? GoTo(kCopyPiece) : Result::kFailed;
    };
    // The head of the file with the description. The new name goes into it
    const auto CopyHead = [&](uint32_t piece)
    {
        const uint32_t head = frame.Address(48), nameInHead = head + 24;
        Call(ctx, base, file_write_content_block, head);
        Call(ctx, base, memory_fill, head, 0u, kHead);
        Call(ctx, base, memory_copy, head, piece, kPieceHead);
        if (Load32(piece + 4) < kHead || !True(Call(ctx, base, file_read_bytes, Source(), kHead - kPieceHead, 1u, head + kPieceHead)))
            return Result::kFailed;
        const uint32_t name = Load32(task + 16) + 8;
        FillWords(nameInHead, 0, 8);
        // (One letter more than there is room for, as in the original)
        for (uint32_t i = 0; i <= kMostLetters; ++i)
        {
            const uint32_t letter = Load16(name + i * 2);
            Store16(nameInHead + i * 2, letter);
            if (letter == 0)
                break;
        }
        Call(ctx, base, content_file_set_description, device, Load32(task + 20), head + 16);
        return Write(kHead, head) ? Result::kGoesOn : Result::kFailed;
    };
    // A file is made of pieces {a name of 4 letters, +4 the length with this head, +8 (2 bytes) version}. Each call copies one of them
    const auto CopyPiece = [&]
    {
        const uint32_t piece = frame.Address(0), part = frame.Address(320);
        if (!Read(kPieceHead, piece))
            return Result::kFailed;
        const uint32_t name = Load32(piece);
        if (name == kNameOfHead && Load16(piece + 8) == 9)
            return CopyHead(piece);
        // The end is written anew in the next step. (An end in another version is copied like any other piece)
        if (name == kNameOfEnd && Load16(piece + 8) == 1)
            return GoTo(kWriteEnd);
        if (!Write(kPieceHead, piece))
            return Result::kFailed;
        // The rest of the piece, 8192 bytes at a time
        for (uint32_t left = Load32(piece + 4) - kPieceHead; int32_t(left) > 0;)
        {
            const uint32_t size = left >= kMostBytes ? kMostBytes : left;
            if (!Read(size, part) || !Write(size, part))
                return Result::kFailed;
            left -= size;
        }
        return Result::kGoesOn;
    };
    // Writes a new end with the length of the new file, and closes both
    const auto WriteEnd = [&]
    {
        // {the name, +4 the length, +8 and +10 (2 bytes each) the version, +12 how long the file is without this piece, +16 (byte) 0}
        const uint32_t end = frame.Address(16), target = Target();
        Store16(end + 8, 1);
        Store16(end + 10, 1);
        Store32(end + 12, 0);
        Store8(end + 16, 0);
        Store32(end, kNameOfEnd);
        Store32(end + 4, kEnd);
        Store32(end + 12, Call(ctx, base, file_get_size, target));
        const bool isWritten = Write(kEnd, end);
        const bool isTargetClosed = True(Call(ctx, base, file_close, Target())), isSourceClosed = True(Call(ctx, base, file_close, Source()));
        return isWritten && isTargetClosed && isSourceClosed ? Result::kIsOver : Result::kFailed;
    };

    auto result = Result::kFailed;
    if (True(Call(ctx, base, allocation_is_live, device)))
    {
        if (True(Call(ctx, base, stored_work_is_running, device)))
            result = Result::kGoesOn;
        else
        {
            switch (Load32(task))
            {
            case kMakeFile:
                result = MakeFile();
                break;
            case kWaitForDevice:
                if (True(Call(ctx, base, content_file_open, device, Load32(task + 20), 0u)))
                    result = GoTo(kOpenBoth);
                break;
            case kOpenBoth:
                result = OpenBoth();
                break;
            case kCopyPiece:
                result = CopyPiece();
                break;
            case kWriteEnd:
                result = WriteEnd();
                break;
            }
            // It is over, well or not: let go of the file
            if (const uint32_t file = Load32(task + 20); result != Result::kGoesOn && file != kNone)
            {
                Call(ctx, base, content_file_let_go, device, file, 1u);
                if (result == Result::kFailed)
                    Call(ctx, base, content_catalogue_remove, device, Load32(task + 20));
            }
        }
    }
    // Tell the one who waits for it whether it worked
    const uint32_t isOverAt = Load32(task + 28);
    Barrier();
    Exchange(base, isOverAt, result == Result::kIsOver ? 1 : 0);
    return result != Result::kGoesOn ? 1 : 0;
})

// When parts of the level go away, forgets where the glass that breaks there lay in memory.
//   In:  r3 parts: a bit for each part
//   Out: r3 = 0
H3_REPLACE_INT(82229D98, breakable_surfaces_dispose_from_old_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    constexpr uint32_t kNoteBytes = 56;
    GuestFrame frame(ctx, base, 80);
    // Something asked for making everything whole again
    if (Load8(TlsSlot(ctx, tls::kBreakableSurfaces) + 1) != 0)
    {
        Call(ctx, base, breakable_surfaces_initialize_for_new_map);
        Store8(TlsSlot(ctx, tls::kBreakableSurfaces) + 1, 0);
    }
    // Go through all pieces of glass that break now {.., +1116 which note of its set, +1120 (2 bytes) which set, +1122 (byte) the part of the level}
    const uint32_t iterator = frame.Address(4), handleAt = frame.Address(8);
    BeginTableSearch(iterator, TlsSlot(ctx, tls::kBrokenSurfaces));
    const auto Next = [&] {
        const uint32_t entry = Call(ctx, base, data_iterator_next, iterator);
        Store32(frame.Address(0), entry);
        return entry;
    };
    for (uint32_t glass = Next(); glass != 0; glass = Next())
    {
        const uint32_t part = Signed8(Load8(glass + 1122));
        if ((ShiftBit(part) & parts) == 0)
            continue;
        // The piece goes, and the note of its set doesn't lead to it any more
        const uint32_t notes = Call(ctx, base, breakable_surface_set_get, part, SignedShort(glass + 1120));
        const uint32_t note = notes != 0 ? notes + Load32(glass + 1116) * kNoteBytes : 0;
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kBrokenSurfaces), Load32(handleAt));
        Store32(note, kNone);
    }
    return 0;
})

// Chooses where a splinter of breaking glass begins and which way it flies: a random place on the broken piece, moved into its plane,
// and a direction away from the hit.
//   In:  r3 set_: the piece that breaks
//        r4 at_: gets the place
//        r5 direction: gets the direction
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222B078, breakable_surface_choose_particle_start, {
    constexpr uint32_t kOneOver65535 = 0x82000B34, kHalfSpread = 0x82022DBC, kMinusOne = 0x82032938, kSpread = 0x8203385C, kEmptyBox = 0x827C5D34;
    constexpr uint32_t kPlaneIsTurned = 0x8000, kPartBytes = 108, kInstanceBytes = 120, kShapeBytes = 184;
    const uint32_t direction = ctx.r5.u32, at_ = ctx.r4.u32, set_ = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // Does this break still exist? The upper half of its number has to be the same as in the entry
    const uint32_t breaks = TlsSlot(ctx, tls::kBrokenSurfaces), index = uint16_t(set_);
    if (set_ == kNone || int32_t(index) >= int32_t(Load32(breaks + 56)))
        return set_;
    // {.., +36 how many surfaces are broken, +40 which (2 bytes each), .., +1080 where it was hit, +1092 the direction, .., +1116 the set, +1120
    // (2 bytes) which body in the level, +1122 (byte) which part of the level}
    const uint32_t entry = Load32(breaks + 68) + index * Load32(breaks + 36), salt = SignedShort(entry);
    if (salt == 0 || salt != uint32_t(int32_t(set_) >> 16))
        return set_;
    const uint32_t sets = Call(ctx, base, breakable_surface_set_get, Signed8(Load8(entry + 1122)), SignedShort(entry + 1120));
    if (sets == 0 || sets + Load32(entry + 1116) * 56 == 0)
        return sets;
    // The random numbers for what only looks nice; this thread may have a row of its own
    const uint32_t seed = h3::native::cseries::random_seeds::LocalRandomSeed();
    uint32_t random = Load32(seed);
    const auto Next = [&]
    {
        random = random * 0x19660D + 0x3C6EF35F;
        Store32(seed, random);
        return random >> 16;
    };
    // .. as a number from 0 to 1
    const double toUnit = Real(kOneOver65535);
    const auto Chance = [&]
    {
        const uint32_t number = Next();
        Store64(frame.Address(0), uint64_t(number));
        return Single(Single(double(number)) * toUnit);
    };
    // One of the surfaces that are broken in it
    const uint32_t surface = SignedShort(entry + 40 + Remainder(Next(), Load32(entry + 36)) * 2), instance = SignedShort(entry + 1120);
    const uint32_t part = Signed8(Load8(entry + 1122)), thread = TlsSlot(ctx, tls::kThreadIndex);
    // Where the shapes are: those of the part of the level itself, or of the kind of body that this one is a copy of
    uint32_t shape = 0;
    if (instance == kNone)
        shape = Load32(kStructureTable + thread * 256 + part * 4);
    else
    {
        const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12));
        const uint32_t kind = SignedShort(Load32(level + 436) + instance * kInstanceBytes + 52);
        shape = Load32(kStructurePieces + thread * 256 + part * 12) + kind * kShapeBytes + 20;
    }
    const uint32_t surfaceEntry = Load32(shape + 64) + surface * kSurfaceBytes, firstEdge = Load16(surfaceEntry + 2), box = frame.Address(16);
    Copy(box, kEmptyBox, 24);
    // The plane that the surface lies in {its direction, +12 how far away from the middle of the level}. The highest bit turns it around
    const uint32_t planeNumber = SignedShort(surfaceEntry);
    const bool isTurned = (planeNumber & kPlaneIsTurned) != 0;
    const uint32_t plane = Load32(shape + 16) + (planeNumber & (kPlaneIsTurned - 1)) * 16;
    if (!isTurned)
        Copy(frame.Address(0), plane, 16);
    const auto OfPlane = [&](uint32_t i) { const double number = Real(plane + i * 4); return isTurned ? -number : number; };
    const double planeX = OfPlane(0), planeY = OfPlane(1), planeZ = OfPlane(2), planeOffset = OfPlane(3);
    // The box around all corners of the surface: walk around its edges
    const uint32_t edges = Load32(shape + 76), corners = Load32(shape + 88);
    uint32_t edge = firstEdge;
    do
    {
        const uint32_t edgeEntry = edges + edge * kEdgeBytes;
        const bool isOnRight = IsOnRight(edgeEntry, surface);
        Call(ctx, base, real_rectangle3d_enclose_point, box, corners + Load16(edgeEntry + (isOnRight ? 2 : 0)) * kCornerBytes);
        edge = NextEdge(edgeEntry, isOnRight);
    } while (edge != firstEdge);
    // A random place in that box {the lowest and the highest x, y, z}
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        const double lowest = Real(box + axis * 8), highest = Real(box + axis * 8 + 4);
        StoreFloat(at_ + axis * 4, Single(Single(highest - lowest) * Chance() + lowest));
    }
    // Straight onto the plane of the surface: along the plane's own direction, by as much as the place is away from the plane
    const double nothing = Real(kZero);
    const double lengthSquared = Single(planeY * planeY + Single(planeX * planeX + Single(planeZ * planeZ)));
    double distance = nothing;
    if (lengthSquared != nothing)
    {
        const double along = Single(Real(at_ + 4) * planeY + Single(Real(at_) * planeX + Single(Real(at_ + 8) * planeZ)));
        distance = Single(Single(along - planeOffset) * Single(Real(kMinusOne) / lengthSquared));
    }
    StoreFloat(at_ + 8, Single(distance * planeZ + Real(at_ + 8)));
    StoreFloat(at_ + 4, Single(distance * planeY + Real(at_ + 4)));
    StoreFloat(at_, Single(distance * planeX + Real(at_)));
    // The direction of the damage if there was one, otherwise away from where it was hit
    const uint32_t hitAt = entry + 1080, hitDirection = entry + 1092;
    const double flyX = Real(hitDirection), flyY = Real(hitDirection + 4), flyZ = Real(hitDirection + 8);
    if (Single(flyZ * flyZ + Single(flyX * flyX + Single(flyY * flyY))) == nothing)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(direction + axis * 4, Single(Real(at_ + axis * 4) - Real(hitAt + axis * 4)));
        Call(ctx, base, vector3d_normalize_in_place, direction);
        random = Load32(seed);
    }
    else
        Copy(direction, hitDirection, 12);
    // And a little chance for the direction
    const double spread = Real(kSpread), halfSpread = Real(kHalfSpread);
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        const double share = Single(Chance() * spread - halfSpread);
        StoreFloat(direction + axis * 4, Single(share + Real(direction + axis * 4)));
    }
    return direction;
})

// Hurts a piece of glass in the level. Small damage breaks only a part of it; when it was enough, the whole surface falls out, and those
// behind its edges as well.
//   In:  r3 part: which part of the level
//        r4 instance: which body in it
//        r5 set: which set of surfaces that break together
//        r6 number: which one in the set
//        r7 damage: what hurts it {its tag, +4 bits: 0x100 breaks whatever is weak, .., +32 the direction, +48 the place, .., +84 how strong}
//        r8 surface: which surface was hit
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222BF40, breakable_surface_give_damage, {
    // .., 10, 2.5, ..
    constexpr uint32_t kOneOver65535 = 0x82000B34, kStrongest = 0x82022850, kHowMuchMore = 0x82022C0C, kAlmostNothing = 0x8203AA78;
    constexpr uint32_t kPartBytes = 108, kMaterialBytes = 24, kPropertyBytes = 368, kBreaks = 8, kBreaksTheWeak = 0x100;
    const uint32_t surface = ctx.r8.u32, damage = ctx.r7.u32, number = ctx.r6.u32, set = ctx.r5.u32, instance = ctx.r4.u32, part = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t hitAt = damage + 48, hitDirection = damage + 32;
    // The surface falls out, and its neighbors with it
    const auto Break = [&](uint32_t shape)
    {
        uint32_t last = Call(ctx, base, breakable_surface_break, part, instance, set, number, surface, hitAt, hitDirection, damage + 60);
        const uint32_t own = Load32(shape + 64) + surface * kSurfaceBytes, edges = Load32(shape + 76), corners = Load32(shape + 88),
            first = Load16(own + 2);
        // Which of its edges is the shortest?
        double shortest = Real(kLargest);
        uint32_t shortestEdge = kNone, edge = first;
        do
        {
            const uint32_t entry = edges + edge * kEdgeBytes, from = corners + Load16(entry) * kCornerBytes,
                to = corners + Load16(entry + 2) * kCornerBytes;
            const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
            const double lengthSquared = Single(y * y + Single(x * x + Single(z * z)));
            if (lengthSquared < shortest)
            {
                shortest = lengthSquared;
                shortestEdge = edge;
            }
            edge = NextEdge(entry, IsOnRight(entry, surface));
        } while (edge != first);
        // Over every other edge: the surface behind it falls out too, if it belongs to the same set, and if this isn't the shortest edge of that one
        edge = first;
        do
        {
            const uint32_t entry = Load32(shape + 76) + edge * kEdgeBytes;
            const bool isOnRight = IsOnRight(entry, surface);
            if (edge != shortestEdge)
            {
                const uint32_t other = SignedShort(entry + (isOnRight ? 8 : 10)), behind = Load32(shape + 64) + other * kSurfaceBytes;
                const uint32_t itsNumber = SignedShort(behind + 6), itsSet = SignedShort(behind + 8);
                if ((Load8(behind + 10) & kBreaks) != 0 && itsNumber != SignedShort(own + 6) && itsSet == SignedShort(own + 8))
                {
                    last = Call(ctx, base, surface_edge_is_shortest, shape, other, edge);
                    if (!True(last))
                        last = Call(ctx, base, breakable_surface_break, part, instance, itsSet, itsNumber, other, hitAt, hitDirection, 0u);
                }
            }
            edge = NextEdge(entry, isOnRight);
        } while (edge != Load16(own + 2));
        return last;
    };
    const auto Hurt = [&]
    {
        // Only a surface that is still whole
        const uint32_t isWhole = Call(ctx, base, breakable_surface_is_whole, part, instance, set, number);
        if (!True(isWhole))
            return isWhole;
        const uint32_t shape = Call(ctx, base, structure_bsp_get_instance_geometry, part, instance, frame.Address(0));
        // Its material, and what the game's list says about that {.., +12 and +16 two kinds, .., +60 the tag about breaking}
        const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12)), globals = Load32(kGameGlobalsTag);
        const uint32_t which = SignedShort(Load32(shape + 64) + surface * kSurfaceBytes + 4);
        const int32_t material = Short(Load32(level + 40) + which * kMaterialBytes + 16);
        const bool isKnown = material >= 0 && material < int32_t(Load32(globals + 380));
        const uint32_t properties = isKnown ? Load32(globals + 384) + uint32_t(material) * kPropertyBytes : 0;
        const uint32_t breakTag = Load32(properties + 60);
        if (breakTag == kNone)
            return shape;
        // {how much it can stand, ..}. Without that it can't break
        const uint32_t breakable = TagData(breakTag);
        double strength = Real(breakable), share = Real(kZero);
        if (!(strength > share))
            return shape;
        const bool breaksTheWeak = (Load32(damage + 4) & kBreaksTheWeak) != 0;
        const uint32_t damageTag = Load32(damage), seed = TlsSlot(ctx, tls::kRandomState), random = frame.Address(0);
        uint32_t last = shape;
        // How strong is this damage for this material?
        if (damageTag != kNone)
        {
            // {.., +28 the least amount, +32 to +36 the usual amount, .., +80 and +84 what kind of damage it is}
            const uint32_t definition = TagData(damageTag);
            const double from = Real(definition + 32), to = Real(definition + 36), least = Real(definition + 28), scale = Real(damage + 84);
            // By chance, but the same each time when a film is played
            Store64(random, NextRandom(seed) >> 16);
            const double chance = Single(Single(double(Load64(random))) * Real(kOneOver65535));
            const double amount = Single(Single(Single(chance * Single(to - from) + from) - least) * scale + least);
            last = Call(ctx, base, game_globals_get_damage_scale, Load32(definition + 80), Load32(definition + 84), Load32(properties + 12),
                Load32(properties + 16));
            const double amountForMaterial = Single(ctx.f1.f64 * amount);
            // How likely it is that the surface breaks: the damage against 2.5 times what it can stand
            strength = Real(breakable);
            const double most = Single(strength * Real(kHowMuchMore));
            if (most > Real(kAlmostNothing))
                share = Single(amountForMaterial / most);
        }
        // Damage that breaks whatever is weak: only what can stand more than 10 holds
        if (breaksTheWeak)
            return strength > Real(kStrongest) ? last : Break(shape);
        // The usual damage: by chance. If the surface holds, only a crack is drawn
        Store64(random, NextRandom(seed) >> 16);
        if (Single(Single(double(Load64(random))) * Real(kOneOver65535)) > share)
            return Call(ctx, base, breakable_hits_add, hitAt, part, instance, surface);
        return Break(shape);
    };
    // {(byte) the level has such surfaces, .., +2 (byte) something broke}
    const uint32_t surfaces = TlsSlot(ctx, tls::kBreakableSurfaces);
    uint32_t last = Load8(surfaces) != 0 ? Hurt() : part;
    // Something broke: the physics needs the shapes of the level again, now without it
    if (Load8(surfaces + 2) != 0)
    {
        last = Call(ctx, base, physics_add_level_shapes);
        Store8(surfaces + 2, 0);
    }
    return last;
})

// Works out how large a flat surface of the level is: cuts it into triangles that share the first corner and adds them up by the lengths
// of their sides.
//   In:  r3 the shape
//        r4 surface: which surface
//        f1 scale: how many units a length of 1 is
//   Out: f1 = its area
// (name unconfirmed)
H3_REPLACE_DOUBLE(8222CF40, surface_get_area, {
    const double scale = ctx.f1.f64;
    const uint32_t surface = ctx.r4.u32, shape = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Collect the corners by walking around the edges. It begins with the corner where an edge starts, seen from this surface
    const uint32_t edges = Load32(shape + 76), corners = Load32(shape + 88), first = Load16(Load32(shape + 64) + surface * kSurfaceBytes + 2);
    const uint32_t list = frame.Address(0);
    uint32_t count = 0, edge = first;
    do
    {
        const uint32_t entry = edges + edge * kEdgeBytes;
        const bool isOnRight = IsOnRight(entry, surface);
        Store32(list + count * 4, corners + Load16(entry + (isOnRight ? 2 : 0)) * kCornerBytes);
        edge = NextEdge(entry, isOnRight);
        ++count;
    } while (edge != first);

    const auto Distance = [&](uint32_t from, uint32_t to)
    {
        const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
        return Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) * scale);
    };
    // Add up the triangles: the first corner with each two that follow each other
    const double half = Real(kHalf);
    double area = Real(kZero);
    const uint32_t corner0 = Load32(list);
    for (uint32_t i = 2; int32_t(i) < int32_t(count); ++i)
    {
        // The three sides of the triangle, and its area by Heron's formula
        const uint32_t corner1 = Load32(list + (i - 1) * 4), corner2 = Load32(list + i * 4);
        const double a = Distance(corner0, corner2), b = Distance(corner1, corner2), c = Distance(corner0, corner1);
        const double halfAround = Single(Single(Single(a + b) + c) * half);
        const double product = Single(Single(Single(Single(halfAround - a) * Single(halfAround - b)) * Single(halfAround - c)) * halfAround);
        area = Single(Single(std::sqrt(product)) + area);
    }
    return area;
})

// Is told that parts of the level have come. The loop over all marks does nothing in the finished game.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222E9C0, decals_initialize_for_new_structure_bsp, {
    GuestFrame frame(ctx, base, 32);
    // {the table, two numbers for the place in it}
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kDecalSystems));
    // Go through all entries of the table that are in use
    const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), entry);
    uint32_t lastResult = 0;
    if (entry == 0)
        return 0;
    do
    {
        const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), next);
        lastResult = next;
    } while (lastResult != 0);
    return lastResult;
})

// When parts of the level go away, deletes the marks on their walls and forgets what was noted for these parts.
//   In:  r3 parts: a bit for each part
//   Out: r3 = 0
H3_REPLACE_INT(8222EA20, decals_dispose_from_old_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    constexpr uint32_t kHasPlace = 1, kParts = 16, kNoteBytes = 32;
    GuestFrame frame(ctx, base, 48);
    // Go through all systems of marks {.., +12 bits, +16 (byte) the part of the level}
    const uint32_t iterator = frame.Address(4), handleAt = frame.Address(8);
    BeginTableSearch(iterator, TlsSlot(ctx, tls::kDecalSystems));
    const auto Next = [&] {
        const uint32_t entry = Call(ctx, base, data_iterator_next, iterator);
        Store32(frame.Address(0), entry);
        return entry;
    };
    for (uint32_t marks = Next(); marks != 0; marks = Next())
        if ((Load32(marks + 12) & kHasPlace) != 0 && (ShiftBit(Signed8(Load8(marks + 16))) & parts) != 0)
            Call(ctx, base, decal_system_delete, Load32(handleAt));
    // What was noted for these parts
    for (uint32_t part = 0; part < kParts; ++part)
        if ((ShiftBit(part) & parts) != 0)
            SetToZero(kDecalClusters + part * kNoteBytes, kNoteBytes);
    return 0;
})

// Deletes all marks whose tag isn't in the parts of the level that stay in memory.
//   In:  r5 staying: a bit for each tag that stays
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222EB18, decals_zones_will_change, {
    const uint32_t staying = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // One entry after the other
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kDecalSystems));
    // Go through all entries of the table that are in use
    const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), entry);
    uint32_t lastResult = entry;
    if (entry != 0)
    {
        do
        {
            const uint32_t tag = Load32(lastResult + 4);
            // One bit for each tag, 32 in a word
            if ((ShiftBit(tag & 0x1F) & (Load32(((uint32_t(int32_t(uint32_t(uint16_t(tag))) >> 5)) << 2) + staying))) == 0)
                Call(ctx, base, decal_system_delete, Load32(frame.Address(8)));
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            lastResult = next;
        } while (lastResult != 0);
    }
    return lastResult;
})

// Deletes all marks on walls and what was noted for them.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222EBC0, decals_clear_all, {
    GuestFrame frame(ctx, base, 544);
    // One entry after the other
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kDecalSystems));
    // Go through all entries of the table that are in use
    const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), entry);
    if (entry != 0)
    {
        while (true)
        {
            Call(ctx, base, decal_system_delete, Load32(frame.Address(8)));
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            if (next == 0)
                break;
        }
    }
    // No room has marks in it. The same function also gets which rooms can be seen
    Call(ctx, base, memory_fill, frame.Address(16), 0u, 512u);
    Call(ctx, base, clusters_seen_changed, frame.Address(16), TlsSlot(ctx, kGame) + 0xFA38, 1u);
    Call(ctx, base, memory_fill, kDecalClusters, 0u, 512u);
    return kDecalClusters;
})

// Gives the notes about rooms that were seen in this step to those who drew them, and takes over what they hadn't looked at.
//   In:  r3 notes: the notes that were kept
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222EC70, seen_rooms_exchange, {
    const uint32_t notes = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t count = Load32(notes);
    Barrier();
    // First the notes of this step to the kept ones, then the list is emptied ..
    Call(ctx, base, seen_rooms_copy, notes, TlsSlot(ctx, tls::kDecalMessages));
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    // .. then all back again. In the end the kept list is as long as before
    const uint32_t leftOver = Call(ctx, base, seen_rooms_copy, TlsSlot(ctx, tls::kDecalMessages), notes);
    Barrier();
    Exchange(base, notes, count);
    return leftOver;
})

// Adds a note about a room that was seen, so that other threads only see it when it is complete.
//   In:  r3 notes: {how many, bits, +36 the notes}
//        r4 note: 8 bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82232B08, seen_rooms_add, {
    const uint32_t notes = ctx.r3.u32, note = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Barrier();
    // Takes a place; no other thread can get the same one
    const uint32_t countNow = Add(base, notes, 1);
    const uint32_t bits = notes + 4;
    const uint32_t index = countNow - 1;
    // "Not complete", writes the note, then "complete"
    Call(ctx, base, shared_bit_set, bits, index, 0u);
    const uint32_t noteBytes = index << 3;
    const uint32_t target = noteBytes + notes;
    Store32(target + 36, Load32(note));
    Store32(target + 40, Load32(note + 4));
    Call(ctx, base, shared_bit_set, bits, index, 1u);
    return bits;
})

// Copies all complete notes about rooms from one list to another.
//   In:  r3 to: the list that gets them
//        r4 from: the other list
//   Out: r3 = how many had no room
// (name unconfirmed)
H3_REPLACE_INT(82232B88, seen_rooms_copy, {
    constexpr uint32_t kMostNotes = 256, kNoteBytes = 8;
    const uint32_t from = ctx.r4.u32, to = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // {how many, +4 one bit for each note that is complete, +36 the notes}
    const uint32_t count = Load32(from);
    Barrier();
    uint32_t lost = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t bits = Load32(from + 4 + (i >> 5) * 4);
        Barrier();
        if ((ShiftBit(i & 31) & bits) == 0)
            continue;
        const uint32_t countThere = Load32(to);
        Barrier();
        // Is there room for one more?
        if (int32_t(countThere + 1) < int32_t(kMostNotes))
            Call(ctx, base, seen_rooms_add, to, from + 36 + i * kNoteBytes);
        else
            ++lost;
    }
    return lost;
})

// Makes the tables that effects need: of the effects that run, their steps, places and particles, of trails and beams of light, and 128
// free notes.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82232D60, effects_initialize, {
    constexpr uint32_t kNameEffect = 0x8203E770, kNameEvent = 0x8203E778, kNameLocation = 0x8203E788, kNameSample = 0x8203E798;
    constexpr uint32_t kNameLightProbes = 0x8203E7B0, kNameCounters = 0x8203E7C4, kNameDamage = 0x8203E7D4, kNameVolumeSystem = 0x820417DC;
    constexpr uint32_t kNameVolume = 0x820417F0, kNameBeamSystem = 0x82041818, kNameBeam = 0x82041824;
    constexpr uint32_t kOwnerEffect = 0x82783130, kOwnerEvent = 0x8278313C, kOwnerLocation = 0x82783148, kOwnerSample = 0x82783154;
    constexpr uint32_t kOwnerLightProbes = 0x82783160, kOwnerCounters = 0x8278316C, kOwnerDamage = 0x82783178, kOwnerVolumeSystem = 0x8279D380;
    constexpr uint32_t kOwnerVolume = 0x8279D38C, kOwnerVolumeToo = 0x8279D398, kOwnerBeamSystem = 0x8279D3A8, kOwnerBeam = 0x8279D3B4;
    constexpr uint32_t kOwnerBeamToo = 0x8279D3C0, kNotesAreMade = 0x82A33F70, kNoteCount = 0x82A33F74;
    constexpr uint32_t kNotes = 128, kNoteBytes = 80;
    GuestFrame frame(ctx, base, 48);
    const auto SetSlot = [&](uint32_t slot, uint32_t value) { Store32(Load32(ctx.r13.u32) + slot, value); };
    const auto MakeTable = [&](uint32_t slot, uint32_t name, uint32_t most, uint32_t bytesEach, uint32_t owner) { SetSlot(slot,
        Call(ctx, base, data_make, name, most, bytesEach, 0u, owner)); };
    // The tables of effects, and the parts of them that films have to know
    MakeTable(tls::kEffects, kNameEffect, 640, 156, kOwnerEffect);
    MakeTable(tls::kEffectEvents, kNameEvent, 640, 20, kOwnerEvent);
    MakeTable(tls::kEffectLocations, kNameLocation, 1152, 64, kOwnerLocation);
    MakeTable(tls::kEffectSamples, kNameSample, 128, 40, kOwnerSample);
    SetSlot(tls::kEffectLightprobes, Call(ctx, base, effect_lightprobes_take_state, kOwnerLightProbes, kNameLightProbes, 0u, 0xFE00u));
    SetSlot(tls::kEffectCounts, Call(ctx, base, effect_counts_take_state, kOwnerCounters, kNameCounters, 0u, 24u));
    const uint32_t messages = Call(ctx, base, effect_messages_take_state, kOwnerDamage, kNameDamage, 0u, 0xB844u, 4u);
    SetSlot(tls::kEffectMessages, messages);
    Call(ctx, base, shared_queue_make_empty, messages);
    // The list of free notes: all 128 are in it. The last one goes in first, so that the first one is taken first
    Store64(kHitNotes, 0);
    Store64(kHitNotesFree, 0);
    for (uint32_t i = 0; i < kNotes; ++i)
        Store32(kEffectNotes + i * kNoteBytes, 0);
    Store8(kNotesAreMade, 1);
    Store32(kNoteCount, kNotes);
    for (uint32_t i = kNotes; i-- > 0;)
    {
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kHitNotesFree, kEffectNotes + i * kNoteBytes);
    }
    // Nothing is counted yet
    for (uint32_t i = 0; i < 6; ++i)
        Store32(TlsSlot(ctx, tls::kEffectCounts) + i * 4, 0);
    Store32(kEffectMessageCount, 0);
    // Particles and trails make their tables themselves
    Call(ctx, base, particles_initialize);
    Call(ctx, base, contrails_initialize);
    // The tables of light volumes and beams: a system, its parts, and what the graphics chip knows of them
    MakeTable(tls::kLightVolumeSystems, kNameVolumeSystem, 160, 44, kOwnerVolumeSystem);
    MakeTable(tls::kLightVolumes, kNameVolume, 160, 44, kOwnerVolume);
    MakeTable(tls::kLightVolumesSecond, kNameVolume, 160, 52, kOwnerVolumeToo);
    Call(ctx, base, light_volume_gpu_stores_make);
    MakeTable(tls::kBeamSystems, kNameBeamSystem, 160, 44, kOwnerBeamSystem);
    MakeTable(tls::kBeams, kNameBeam, 160, 48, kOwnerBeam);
    MakeTable(tls::kBeamsSecond, kNameBeam, 160, 52, kOwnerBeamToo);
    return Call(ctx, base, beam_gpu_stores_make);
})

// Ends all effects that run and empties the tables of what belongs to them.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82233438, effects_clear_all, {
    GuestFrame frame(ctx, base, 48);
    // End each effect. A search through a table: {the entry, +4 the table, +8 its handle, +12 its number}
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kEffects));
    const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), entry);
    if (entry != 0)
    {
        while (true)
        {
            Call(ctx, base, effect_delete, Load32(frame.Address(8)), 1u);
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            if (next == 0)
                break;
        }
    }
    // Particles, trails, light volumes and beams: their tables are closed, then opened again and emptied
    Call(ctx, base, particles_dispose_from_old_map);
    Call(ctx, base, particles_initialize_for_new_map);
    Call(ctx, base, contrails_dispose_from_old_map);
    Call(ctx, base, contrails_initialize_for_new_map);
    // +41 allows to use a table. The tables of light volumes are closed, and the graphics chip has nothing to calculate for them
    Store8(TlsSlot(ctx, tls::kLightVolumeGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumeGpu) + 41, 0);
    Store32(kLightVolumeUpdateEntry, 0);
    Store32(kLightVolumeInputs, 0);
    Store32(kLightVolumeConstants, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumesSecond) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumes) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumeSystems) + 41, 0);
    Call(ctx, base, light_volumes_initialize_for_new_map);
    // The same for beams
    Store8(TlsSlot(ctx, tls::kBeamGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeamGpu) + 41, 0);
    Store32(kBeamUpdateEntry, 0);
    Store32(kBeamInputs, 0);
    Store32(kBeamDrawInputs, 0);
    Store8(TlsSlot(ctx, tls::kBeamsSecond) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeams) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeamSystems) + 41, 0);
    return Call(ctx, base, beams_initialize_for_new_map);
})

// When parts of the level have come, finds out anew where each running effect is. One whose thing or place is gone ends.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82233588, effects_initialize_for_new_structure_bsp, {
    GuestFrame frame(ctx, base, 80);
    // {the table, +4 .., +8 ..}
    const uint32_t iterator = frame.Address(4), running = TlsSlot(ctx, tls::kEffects);
    uint32_t effect = Call(ctx, base, data_next_handle, running, kNone);
    while (effect != kNone)
    {
        // {.., +4 (2 bytes) bits: 1 it needs no place in the level, .., +32 the room, .., +48 the object that it hangs on}
        const uint32_t entry = TlsElement(ctx, tls::kEffects, effect, 156), object = Load32(entry + 48);
        if (object != kNone)
        {
            // Then it is in the same room as the object
            const uint32_t thing = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
            if (thing == 0)
            {
                Store32(entry + 48, kNone);
                Store32(entry + 32, kNone);
                Call(ctx, base, effect_delete, effect, 1u);
            }
            else
            {
                Store16(entry + 32, Load16(thing + 28));
                Store16(entry + 34, Load16(thing + 30));
            }
        }
        // It lies outside of the level now?
        else if ((Load16(entry + 4) & 1) == 0 && !True(Call(ctx, base, thing_find_map_part, entry)))
            Call(ctx, base, effect_delete, effect, 1u);
        // The next one: its number in the table, with the salt in the upper half
        const uint32_t next = Call(ctx, base, data_next_index, TlsSlot(ctx, tls::kEffects), uint32_t(uint16_t(effect + 1))),
            table = TlsSlot(ctx, tls::kEffects);
        effect = next != kNone ? Load16(Load32(table + 68) + next * Load32(table + 36)) << 16 | next : kNone;
    }
    // The same for the particles
    Call(ctx, base, particles_find_places_again);
    // These ways through the other tables do nothing in the finished game
    for (uint32_t table : { tls::kContrailSystems, tls::kLightVolumeSystems, tls::kBeamSystems })
    {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, TlsSlot(ctx, table));
        uint32_t entry = 0;
        do
        {
            entry = Call(ctx, base, data_iterator_next, iterator);
            Store32(frame.Address(0), entry);
        } while (entry != 0);
    }
    return 0;
})

// Gives the notes about damage of this step to those who show it, and takes over what they hadn't looked at.
//   In:  r3 notes: the notes that were kept
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8223C530, damage_notes_exchange, {
    const uint32_t notes = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t count = Load32(notes);
    Barrier();
    // First the notes of this step to the kept ones, then the list is emptied ..
    Call(ctx, base, damage_notes_copy, notes, TlsSlot(ctx, tls::kEffectMessages));
    Call(ctx, base, shared_queue_make_empty, TlsSlot(ctx, tls::kEffectMessages));
    // .. then all back again. In the end the kept list is as long as before
    const uint32_t leftOver = Call(ctx, base, damage_notes_copy, TlsSlot(ctx, tls::kEffectMessages), notes);
    Barrier();
    Exchange(base, notes, count);
    return leftOver;
})

// Copies all complete notes about damage from one list to another.
//   In:  r3 to: the list that gets them
//        r4 from: the other list
//   Out: r3 = how many had no room
// (name unconfirmed)
H3_REPLACE_INT(8223CD08, damage_notes_copy, {
    constexpr uint32_t kNoteBytes = 92;
    const uint32_t from = ctx.r4.u32, to = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // {how many, +4 one bit for each note that is complete, +68 the notes}
    const uint32_t count = Load32(from);
    Barrier();
    uint32_t lost = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t bits = Load32(from + 4 + (i >> 5) * 4);
        Barrier();
        // A note that isn't complete yet is left out
        if ((ShiftBit(i & 31) & bits) != 0 && !True(Call(ctx, base, shared_list_add_92, to, from + 68 + i * kNoteBytes)))
            ++lost;
    }
    return lost;
})

// Begins a colored flash on the screen of a player who was hurt, unless a more important one still goes on.
//   In:  r4 response: what the player's screen does; +24 the flash, +128 how long it goes on
//        r5 flash: the new one: +2 how important, +4 how many seconds
//        f1 strength: how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223EC88, damage_response_set_flash, {
    const double strength = ctx.f1.f64;
    const uint32_t response = ctx.r4.u32, flash = ctx.r5.u32;
    constexpr uint32_t kAlmostNothing = 0x8202490C;
    constexpr uint32_t kFlash = 24, kTicksLeft = 128, kBits = 140, kHasFlash = 1 << 0;  // of the response
    ppc::FlushModeOff flushModeOff(ctx);
    // Does a more important one go on? Then the new one must last longer than that one still does
    if (Short(response + kFlash + 2) > Short(flash + 2))
    {
        const double secondsLeft = Single(ToReal(SignedShort(response + kTicksLeft)) * Real(TlsSlot(ctx, kGameTime) + 8));
        if (secondsLeft > Real(flash + 4))
            return ctx.r3.u32;
    }
    // Would anything of it be seen?
    if (Real(flash + 12) < Real(kAlmostNothing))
        return ctx.r3.u32;
    // Copy it, but with this strength, and with ticks instead of seconds
    Copy(response + kFlash, flash, 32);
    StoreFloat(response + kFlash + 12, Single(strength * Real(response + kFlash + 12)));
    Store8(response + kBits, Load8(response + kBits) | kHasFlash);
    const double ticks = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * Real(response + kFlash + 4));
    StoreFloat(response + kFlash + 4, ticks);
    Store16(response + kTicksLeft, ToWhole(ticks));
    return ctx.r3.u32;
})
