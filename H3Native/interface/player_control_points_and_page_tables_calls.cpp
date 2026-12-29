// Functions for what a player's controller does, for shaking the controller, for points in the campaign, and for the tables of
// data that is read when needed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084DD0, io_queue_update);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(821018A0, datum_new_at_index);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(8218EC50, menu_is_open_for_user);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D6FE8, game_time_set_paused);
H3_GAME_FUNCTION(821E10C0, game_options_allow_scoring);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC680, data_new_at_index);
H3_GAME_FUNCTION(82216EB0, player_control_take_state);
H3_GAME_FUNCTION(82216F88, player_control_same_take_state);
H3_GAME_FUNCTION(82217230, rumble_stop_all);
H3_GAME_FUNCTION(82217568, rumble_take_state);
H3_GAME_FUNCTION(82218CE8, campaign_metagame_get_multiplier);
H3_GAME_FUNCTION(82218DA8, campaign_metagame_add_up);
H3_GAME_FUNCTION(82219360, campaign_metagame_take_state);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(82219ED8, status_line_end);
H3_GAME_FUNCTION(8221BC58, range_list_map_offset);
H3_GAME_FUNCTION(8221CE40, used_code_add);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(822ACEB0, cache_memory_resize);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(824FD490, cs_point_get_place);  // player_control_lock_gaze_helper
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E500, XeCryptShaFinal);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
}

// Tells whether a message about a rank or grade is still to be seen, so that a new one must wait.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822119C0, rank_message_must_wait, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t rankMessage = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kSpartanRankDialog);
    const uint32_t gradeMessage = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kSpartanMilestoneDialog);
    if (rankMessage != 0)
    {
        // Function 47 of a window: is it about to close? Then it doesn't count. A new rank (rank_..) and a new grade (milestone_..)
        // each have a window
        const uint32_t isClosing = CallMethod(ctx, base, rankMessage, 188, 4u, menu::kSpartanMilestoneDialog, kMenus);
        if (!True(isClosing))
            return 1;
    }
    if (gradeMessage != 0)
    {
        const uint32_t isClosingToo = CallMethod(ctx, base, gradeMessage, 188);
        if (!True(isClosingToo))
            return 1;
    }
    // Neither is open. Are they about to be opened?
    const uint32_t isRankOpen = Call(ctx, base, menu_is_open_for_user, menu::kSpartanRankDialog, 4u);
    if (True(isRankOpen))
        return 1;
    const uint32_t isGradeOpen = Call(ctx, base, menu_is_open_for_user, menu::kSpartanMilestoneDialog, 4u);
    if (!True(isGradeOpen))
        return 0;
    return 1;
})

// Takes two pieces of the game state for what the players do with their controllers.
//   Out: r3 = where the second one is
H3_REPLACE_INT(82211D70, player_control_initialize, {
    constexpr uint32_t kControlName = 0x8203E304, kSameName = 0x8203E31C, kControlTaken = 0x827614F4, kSameTaken = 0x82761500;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The first piece is the console's own, the second one is the same on all consoles
    const uint32_t control = Call(ctx, base, player_control_take_state, kControlTaken, kControlName, 0u, 1420u);
    Store32(Load32(ctx.r13.u32) + tls::kPlayerControlGlobals, control);
    const uint32_t same = Call(ctx, base, player_control_same_take_state, kSameTaken, kSameName, 0u, 4u);
    // Behind the four users (236 bytes each): factors for the view that scripts can change, 1 and 0 as they are at first
    Store8(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1419, 0);
    const double zero = Real(kZero);
    const double one = Real(kOne);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1396, one);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1400, one);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1404, zero);
    Store8(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1392, 0);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1408, zero);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1412, zero);
    Store32(Load32(ctx.r13.u32) + tls::kPlayerControlDeterministic, same);
    return same;
})

// Tells how the first user of this console looks up or down.
//   Out: f1 = the angle, 0 if nobody plays
// (name unconfirmed)
H3_REPLACE_DOUBLE(822166D8, player0_get_looking_up, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t playerAt = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 4;
    // The first of the four users who has a player; +32 of what the controller does is the angle up or down
    for (uint32_t user = 0; user < 4; ++user)
    {
        if (Load32(playerAt) != kNone)
            return Real(TlsSlot(ctx, tls::kPlayerControlGlobals) + user * 236 + 32);
        playerAt = playerAt + 4;
    }
    // The compiler left this question here; nobody was found
    return Real(kZero);
})

// Turns a player's view to a place in the level and holds it there.
//   In:  r3 user: which user
//        r4 the place
//        f1 speed: how fast
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82216B08, player_control_lock_gaze, {
    constexpr uint32_t kSlowest = 0x8202490C, kRadiansPerDegree = 0x82024FD4, kFastest = 0x82058954;
    const double speed = ctx.f1.f64;
    const uint32_t user = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    uint32_t answer = user;
    if (place == kNone)
        return answer;
    // A place that the designers have named
    const uint32_t isThere = Call(ctx, base, cs_point_get_place, place, frame.Address(0), frame.Address(32), frame.Address(16));
    if (!True(isThere))
        return isThere;
    // From 0.0001 to 5000 degrees per second
    const double slowest = Real(kSlowest);
    double speedNow = 0;
    if (speed > slowest)
    {
        const double fastest = Real(kFastest);
        if (speed < fastest)
        {
            speedNow = speed;
            if (!(speed > slowest))
                speedNow = slowest;
        }
        else
            speedNow = fastest;
    }
    else
    {
        speedNow = speed;
        if (!(speed > slowest))
            speedNow = slowest;
    }
    const uint32_t x = Load32(frame.Address(0));
    const uint32_t y = Load32(frame.Address(4));
    const uint32_t z = Load32(frame.Address(8));
    // Hold the view there
    const uint32_t offset = user * 236;
    // 236 bytes for each user {.., +232 the view is held, +236 where to, +248 how fast}
    const uint32_t control = offset + TlsSlot(ctx, tls::kPlayerControlGlobals);
    StoreFloat(control + 248, Single(speedNow * Real(kRadiansPerDegree)));
    Store32(control + 236, x);
    Store8(control + 232, 1);
    Store32(control + 240, y);
    Store32(control + 244, z);
    return isThere;
})

// Takes a piece of the game state for what the players do with their controllers.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82216EB0, player_control_take_state, {
    constexpr uint32_t kGameStateSetPlayerControlGlobals = 0x82211D50;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayerControlGlobals, kGameStateSetPlayerControlGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82216F50, player_control_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, player_control_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82216F68, player_control_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPlayerControlGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the part of it that is the same on all consoles.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82216F88, player_control_same_take_state, {
    constexpr uint32_t kGameStateSetPlayerControlGlobalsDeterministic = 0x82211D60;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayerControlDeterministic,
        kGameStateSetPlayerControlGlobalsDeterministic);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82217028, player_control_same_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, player_control_same_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82217040, player_control_same_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPlayerControlDeterministic + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for how the controllers shake.
//   Out: r3 = where it is
H3_REPLACE_INT(82217070, rumble_initialize, {
    constexpr uint32_t kRumbleName = 0x820020F4, kRumbleTaken = 0x8276150C;
    GuestFrame frame(ctx, base, 16);
    // The console's own state: a film shakes no controller
    const uint32_t rumble = Call(ctx, base, rumble_take_state, kRumbleTaken, kRumbleName, 0u, 556u);
    Store32(tls::kRumble + Load32(ctx.r13.u32), rumble);
    return rumble;
})

// Clears all that shakes the controllers: eight entries for each of four users.
//   Out: r3 = where it is
H3_REPLACE_INT(822170B8, rumble_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kRumble), 0u, 556u);
    const double one = Real(kOne);
    // Each user has 136 bytes, which begin with eight entries {+0 which shaking, +4 since when, +8 how strong}
    for (uint32_t i = 0, userAt = TlsSlot(ctx, tls::kRumble) + 8; i < 4; ++i, userAt += 136)
    {
        for (uint32_t k = 0, entryAt = userAt; k < 8; ++k, entryAt += 12)
        {
            StoreFloat(entryAt, one);
            Store32(entryAt - 8, kNone);
            Store32(entryAt - 4, kNone);
        }
    }
    return TlsSlot(ctx, tls::kRumble);
})

// Stops all shaking when a level ends.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82217140, rumble_dispose_from_old_map, {
    return Call(ctx, base, rumble_stop_all);
})

// Clears all that shakes the controllers, and lets their motors stand still.
//   Out: r3 = where the state is
// (name unconfirmed)
H3_REPLACE_INT(82217230, rumble_stop_all, {
    constexpr uint32_t kUsers = 4, kEntries = 8, kUserSize = 136, kEntrySize = 12;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kRumble), 0u, 556u);
    // Each user has 136 bytes, which begin with eight entries {which shaking, +4 since when, +8 how strong}
    const double one = Real(kOne);
    const uint32_t state = TlsSlot(ctx, tls::kRumble);
    for (uint32_t user = 0; user < kUsers; ++user)
        for (uint32_t i = 0; i < kEntries; ++i)
        {
            const uint32_t entry = state + user * kUserSize + i * kEntrySize;
            Store32(entry, kNone);
            Store32(entry + 4, kNone);
            StoreFloat(entry + 8, one);
        }
    // The left and the right motor of each controller, 2 bytes each
    for (uint32_t motor = 0; motor < kUsers * 2; ++motor)
        Store16(kRumbleSpeeds + motor * 2, 0);
    return state;
})

// Takes a piece of the game state for how the controllers shake.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82217568, rumble_take_state, {
    constexpr uint32_t kGameStateSetRumble = 0x82217060;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kRumble, kGameStateSetRumble);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82217608, rumble_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, rumble_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82217620, rumble_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kRumble + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for the points of the campaign.
//   Out: r3 = where it is
H3_REPLACE_INT(82217650, campaign_metagame_initialize, {
    constexpr uint32_t kPointsName = 0x8203E35C, kPointsTaken = 0x82761524;
    GuestFrame frame(ctx, base, 16);
    // It is a part of the game state, so that it is saved with the game
    const uint32_t points = Call(ctx, base, campaign_metagame_take_state, kPointsTaken, kPointsName, 0u, 9272u);
    Store32(tls::kCampaignScore + Load32(ctx.r13.u32), points);
    return points;
})

// Forgets where the points of the campaign are.
H3_REPLACE_INT(82217698, campaign_metagame_dispose, {
    Store32(tls::kCampaignScore + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Clears the points for a new level.
//   Out: r3 = the address of the text about points
// (name unconfirmed)
H3_REPLACE_INT(822176B0, campaign_metagame_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kCampaignScore), 0u, 9272u);
    // Bits at +9260: 2 a level is running, 8 the page with the points is open, 32 this game has no points
    Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) | 2);
    const uint32_t isWithPoints = Call(ctx, base, game_options_allow_scoring, TlsSlot(ctx, kGame) + 16);
    const uint32_t flags = Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260);
    // Either way the sums over all levels begin anew
    if (!True(isWithPoints))
    {
        Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, flags | 32);
        Call(ctx, base, memory_fill, kCampaignTotalPoints, 0u, 104u);
        Store8(kCampaignHasPoints, 1);
        return kCampaignTotalPoints;
    }
    Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, flags & 0xFFFFFFDF);
    Call(ctx, base, memory_fill, kCampaignTotalPoints, 0u, 104u);
    Store8(kCampaignHasPoints, 1);
    return kCampaignTotalPoints;
})

// Notes that no level with points runs any more.
H3_REPLACE_INT(82217740, campaign_metagame_dispose_from_old_map, {
    Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 0xFFFFFFFD);
    Store8(kCampaignHasPoints, 0);
    return ctx.r3.u32;
})

// Gives points to the player who plays a figure.
//   In:  r3 unit: the figure
//        r4 points: how many; below 0 takes some away
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82217770, campaign_metagame_award_points, {
    const uint32_t unit = ctx.r3.u32, points = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (unit == kNone)
        return unit;
    // Only a character, a vehicle or a giant (kinds 0, 1 and 12) can have a player (+380)
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 0x1003) == 0)
        return unit;
    const uint32_t player = Load32(Data(ctx, unit) + 380);
    if (player == kNone)
        return unit;
    const uint32_t entry = Call(ctx, base, campaign_points_find_player, TlsSlot(ctx, tls::kCampaignScore), player, 1u);
    if (entry == 0)
        return 0;
    // The designers say how long new points are shown on the screen
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t settings = globals != 0 && Load32(globals + 432) == 1 ? Load32(globals + 436) : 0;
    const double showSeconds = Real(settings + 64);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    // Skulls and the difficulty multiply all points
    const uint32_t done = Call(ctx, base, campaign_metagame_get_multiplier);
    const double multiplier = ctx.f1.f64;
    const uint32_t oldPoints = Load32(entry + 20);
    Store32(entry + 972, ToWhole(Single(ToReal(ticksPerSecond) * showSeconds + half)));
    // {.., +20 all points, .., +968 those that are shown, +972 how many ticks}. Half a tick more, so that it is rounded
    const double pointsExact = double(int16_t(points));
    const double pointsNumber = Single(pointsExact);
    const double pointsAll = Single(multiplier * pointsNumber);
    const uint32_t added = ToWhole(pointsAll);
    Store32(entry + 968, added);
    Store32(entry + 20, oldPoints + added);
    return done;
})

// Gives a player the prize ("achievement") for a level that was finished.
//   In:  r3 controller: who gets it
//        r4 level: the number of the level
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822179D8, level_award_achievement, {
    const uint32_t controller = ctx.r3.u32, level = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // Nine levels, each with the number of its prize
    Store32(frame.Address(0), 3010);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(8), 3020);
    Store32(frame.Address(12), 1);
    Store32(frame.Address(16), 3030);
    Store32(frame.Address(20), 2);
    Store32(frame.Address(24), 3040);
    Store32(frame.Address(28), 3);
    Store32(frame.Address(32), 3050);
    Store32(frame.Address(36), 4);
    Store32(frame.Address(40), 3070);
    Store32(frame.Address(44), 5);
    Store32(frame.Address(48), 3100);
    Store32(frame.Address(52), 6);
    Store32(frame.Address(56), 3110);
    Store32(frame.Address(60), 7);
    Store32(frame.Address(64), 3120);
    Store32(frame.Address(68), 8);
    // Pairs of {number of the level, number of the prize}
    uint32_t entry = 0;
    uint32_t levelAt = frame.Address(0);
    uint32_t lastResult = controller;
    // Look for the level
    while (true)
    {
        if (Load32(levelAt) != level)
        {
            const uint32_t nextEntry = entry + 1;
            if (nextEntry >= 9)
                break;
            entry = nextEntry;
            levelAt = levelAt + 8;
            continue;
        }
        const uint32_t prize = Load32((entry << 3) + frame.Address(4));
        // The console notes it, and shows a message if it is new
        if (prize != kNone)
            lastResult = Call(ctx, base, user_unlock_achievement, lastResult, prize, 0u);
        return lastResult;
    }
    return lastResult;
})

// Gives a player one of the five silver skulls that change the look of the game, if the player doesn't have it yet.
//   In:  r3 unit: the figure that found it
//        r4 skull: which one, 0 to 4
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82217AD0, campaign_metagame_award_secondary_skull, {
    const uint32_t unit = ctx.r3.u32, skull = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    if (unit == kNone)
        return isPlayback;
    // Only a character, a vehicle or a giant (kinds 0, 1 and 12) can have a player (+380)
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 0x1003) == 0)
        return isPlayback;
    const uint32_t player = Load32(Data(ctx, unit) + 380);
    if (player == kNone)
        return isPlayback;
    // Which controller of this console it is; players on other consoles get it there
    const uint32_t controller = Load32(((uint32_t(uint16_t(player)) + 13) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
    if (controller == kNone)
        return isPlayback;
    const uint32_t profileOffset = controller * 2512;
    const uint32_t skulls = Load32(kUserSilverSkulls + profileOffset);
    if (int16_t(skull) < 0)
        return isPlayback;
    if (int16_t(skull) >= 5)
        return isPlayback;
    // The player has it already
    const uint32_t bit = ShiftBit(Signed16(skull));
    if ((bit | skulls) == skulls)
        return isPlayback;
    // Note that the settings have changed, so that they are saved
    const uint32_t stored = Call(ctx, base, user_settings_note_change, profileOffset + kUserSettingsKept,
        ((skulls - (bit | skulls)) != 0 ? 1u : 0u));
    Store32(kUserSilverSkulls + profileOffset, bit | skulls);
    return stored;
})

// Works out the hardest difficulty at which a player has finished all levels of the campaign, alone or with others.
//   In:  r3 controller: the player's controller
//   Out: r3 = 0 to 3, or kNone if the campaign isn't finished
// (name unconfirmed)
H3_REPLACE_INT(82217BD0, profile_get_campaign_finished_difficulty, {
    constexpr uint32_t kSettingsBytes = 2512, kDifficulties = 4, kLevelsAlone = 64, kLevelsWithOthers = 96;
    const uint32_t settings = ctx.r3.u32 * kSettingsBytes;
    GuestFrame frame(ctx, base, 96);
    const uint32_t withOthers = frame.Address(0), alone = frame.Address(16);
    // The last level of the campaign, and whether this controller has a profile
    const int32_t lastLevel = int16_t(Call(ctx, base, campaign_get_index_of_level, 1u, 3120u));
    const bool hasProfile = True(Call(ctx, base, user_is_signed_in, kConsoleUsers + settings)) || (Load16(kConsoleUsers + settings) & 4) != 0;
    if (!hasProfile || lastLevel < 0)
        return kNone;
    // The settings have a byte for each level, with a bit for each difficulty. Turn them around: for each difficulty a number with a bit
    // for each level
    const auto Turn = [&](uint32_t to, uint32_t levels, uint32_t level, uint32_t difficulty) {
        const uint32_t old = Load32(to + difficulty * 4), bit = ShiftBit(level);
        const bool isDone = level < 32 && (Load8(kUserSettingsKept + settings + levels + level) & ShiftBit(difficulty)) != 0;
        Store32(to + difficulty * 4, isDone ? old | bit : old & ~bit);
    };
    FillWords(alone, 0, kDifficulties);
    FillWords(withOthers, 0, kDifficulties);
    for (uint32_t difficulty = 0; difficulty < kDifficulties; ++difficulty)
        for (uint32_t level = 0; int32_t(level) <= lastLevel; ++level)
        {
            Turn(alone, kLevelsAlone, level, difficulty);
            Turn(withOthers, kLevelsWithOthers, level, difficulty);
        }
    // From the hardest one down: is there a 1 for each level? A level done at a harder one counts, too
    const uint32_t allLevels = ShiftBit(uint32_t(lastLevel) + 1) - 1;
    uint32_t levelsDone = 0;
    for (uint32_t difficulty = kDifficulties; difficulty-- != 0;)
    {
        levelsDone |= Load32(withOthers + difficulty * 4) | Load32(alone + difficulty * 4);
        if ((levelsDone & allLevels) == allLevels)
            return difficulty;
    }
    return kNone;
})

// Finds the highest difficulty at which any player of the session has finished the campaign.
//   In:  r3 out: gets it: 0 to 3, or -1 if nobody has
// (name unconfirmed)
H3_REPLACE_INT(82217E10, session_get_highest_finished_difficulty, {
    const uint32_t out = ctx.r3.u32;
    Store8(out, 4);
    for (uint32_t i = 0, playerAt = TlsSlot(ctx, kGame) + 0xE60B; i < 16; ++i, playerAt += 296)
    {
        // 296 bytes for each of the 16 players; is somebody there?
        if (Load8(playerAt - 107) != 0)
        {
            const uint32_t ofThisPlayer = Load8(playerAt);
            if (Signed8(ofThisPlayer) < 4)
            {
                const uint32_t lowest = Load8(out);
                // 4 means that no player was looked at yet
                if (Signed8(lowest) == 4 || int8_t(ofThisPlayer) > int8_t(lowest))
                    Store8(out, ofThisPlayer);
            }
        }
    }
    return ctx.r3.u32;
})

// After a level is won: gives the prizes, and shows all players the page with the points.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82219140, campaign_metagame_end_level, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kCampaignScore) == 0)
        return first;
    if ((Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) == 0)
        return first;
    Call(ctx, base, campaign_metagame_add_up);
    // Take memory for it; without memory it is left out
    const uint32_t page = Call(ctx, base, menu_memory_allocate, 60u);
    if (page == 0)
        return 0;
    Call(ctx, base, screen_request_construct, page, menu::kCarnageReport, 255u, 4u, menu::kTopMost);
    const uint32_t shown = Call(ctx, base, menu_message_post, page);
    // The page is open; the game waits as long
    Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) | 8);
    const uint32_t simulation = Load8(TlsSlot(ctx, kGame) + 20);
    if (Signed8(simulation) == 2 || Signed8(simulation) == 4)
        return shown;
    return Call(ctx, base, game_time_set_paused, 1u, 8u);
})

// Closes the page with the points, and lets the game go on.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82219228, campaign_metagame_close_page, {
    const uint32_t first = ctx.r3.u32;
    const uint32_t flags = Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260);
    // Bit 8: the page is open
    Store32(TlsSlot(ctx, tls::kCampaignScore) + 9260, flags & 0xFFFFFFF7);
    const uint32_t simulation = Load8(TlsSlot(ctx, kGame) + 20);
    // Only a game that this console plays alone can stand still (not 2 a client, and not 4)
    const uint32_t mayStop = Signed8(simulation) == 2 || Signed8(simulation) == 4 ? 0u : 1u;
    if (!True(mayStop))
        return first;
    return Call(ctx, base, game_time_set_paused, 0u, 8u);
})

// Does nothing.
H3_REPLACE_INT(82219280, campaign_do_nothing_1, {
    return ctx.r3.u32;
})

// Takes a piece of the game state for the points of the campaign.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82219360, campaign_metagame_take_state, {
    constexpr uint32_t kGameStateSetCampaignMetaGameGlobals = 0x82217640;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kCampaignScore, kGameStateSetCampaignMetaGameGlobals);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82219400, campaign_metagame_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kCampaignScore + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Tells which part of the shared memory is still free.
//   In:  r3 out: gets {where it begins, how much it is}
//   Out: r3 = 1 if there is some
// (name unconfirmed)
H3_REPLACE_INT(82219B30, shared_memory_get_rest, {
    const uint32_t out = ctx.r3.u32;
    const uint32_t used = Load32(kNetworkMemoryLowest);
    const uint32_t size = Load32(kNetworkMemoryHighest);
    // All is used
    if (size <= used)
        return 0;
    Store32(out, used);
    Store32(out + 4, size - used);
    return 1;
})

// Tells which part of the memory the level file takes.
//   In:  r3 out: gets {where it begins, how much it is}
//   Out: r3 = 1 if a level's memory is in use
// (name unconfirmed)
H3_REPLACE_INT(82219BC0, cache_file_get_memory, {
    constexpr uint32_t kLevelMemory = 0x82945F54, kLevelMemorySize = 0x82945F78;
    const uint32_t out = ctx.r3.u32;
    if (Load8(kMayUseFileMemory) == 0)
        return 0;
    // Is a level open?
    if (Load8(kLevelFile) != 0)
    {
        Store32(out, Load32(kLevelMemory));
        if (Load8(kLevelFile) != 0)
        {
            Store32(out + 4, Load32(kLevelMemorySize));
            return 1;
        }
        Store32(out + 4, 0);
        return 1;
    }
    // Without a level that is open both numbers are 0
    Store32(out, 0);
    if (Load8(kLevelFile) != 0)
    {
        Store32(out + 4, Load32(kLevelMemorySize));
        return 1;
    }
    Store32(out + 4, 0);
    return 1;
})

// Shows a line that says what the loading works on, in place of the one before.
//   In:  r3 text: the line
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82219D28, status_line_begin, {
    constexpr uint32_t kMainShowFunction = 0x827E8798, kTextEnd = 0x827E88A9;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The text has room for 256 letters, and the last one is a 0
    Call(ctx, base, status_line_end);
    Store8(kStatusIsShown, 1);
    Call(ctx, base, csstrncpy, kStatusText, text, 256u);
    const uint32_t isQuiet = Load8(kStatusIsQuiet);
    Store8(kTextEnd, 0);
    Store32(kStatusValueFirst, kNone);
    Store32(kStatusValueSecond, 0);
    if (isQuiet != 0)
        return kStatusText;
    const uint32_t mainShow = Load32(kMainShowFunction);
    // One of two functions shows it, if somebody has set one: the first is called with a number, the second with another
    if (mainShow != 0)
        return CallIndirect(ctx, base, mainShow, kStatusText, Load32(kStatusOtherValue));
    const uint32_t otherShow = Load32(kStatusShowFunction);
    if (otherShow == 0)
        return kStatusText;
    return CallIndirect(ctx, base, otherShow, kStatusText, Load32(kStatusFunctionValue));
})

// Takes the line about the loading away.
//   In:  r3 first: only handed back
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82219ED8, status_line_end, {
    constexpr uint32_t kMainHideFunction = 0x827E87A0;
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kStatusIsShown) == 0)
        return first;
    uint32_t answer = first;
    // The function that belongs to the one that has shown it
    if (Load8(kStatusIsQuiet) == 0)
    {
        const uint32_t mainHide = Load32(kMainHideFunction);
        if (mainHide != 0)
        {
            const uint32_t hidden = CallIndirect(ctx, base, mainHide, kStatusText, Load32(kStatusOtherValue));
            Store8(kStatusIsShown, 0);
            return hidden;
        }
        const uint32_t otherHide = Load32(kStatusHideFunction);
        // Or the second one
        if (otherHide != 0)
            answer = CallIndirect(ctx, base, otherHide, kStatusText, Load32(kStatusFunctionValue));
    }
    Store8(kStatusIsShown, 0);
    return answer;
})

// Ends a group of tasks: waits until all its tasks are done, then makes its place free.
//   In:  r3 groups: up to 64 groups, 12 bytes each, and a bit for each one that is used
//        r4 index: which one
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221A7A0, async_groups_dispose_one, {
    const uint32_t groups = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t word = uint32_t(int32_t(index) >> 5);
    const uint32_t wordOffset = word << 2;
    const uint32_t bit = ShiftBit(index & 0x1F);
    if ((Load32(wordOffset + groups + 4) & bit) == 0)
        return groups;
    // It was the one to which new tasks are added: now there is none
    if (index == Load32(groups + 404))
    {
        Store32(groups + 396, 0);
        Store32(groups + 404, kNone);
    }
    const uint32_t offset = index * 12;
    const uint32_t group = offset + groups;
    // +12 how many tasks are left; let them work meanwhile
    if (Load32(group + 12) > 0)
    {
        do
        {
            Call(ctx, base, io_queue_update, groups, 1u);
        } while (Load32(group + 12) > 0);
    }
    // +8 the signal for its end
    const uint32_t time = Call(ctx, base, CloseHandle, Load32(group + 8));
    const uint32_t bits = groups + 4;
    Store32(wordOffset + bits, Load32(wordOffset + bits) & ~bit);
    return time;
})

// Lets a list of tasks work; it may wait if no certain task is named.
//   In:  r3 owner: +64 the list
//        r4 the task, or kNone
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221ABA0, forward_work_on_tasks, {
    const uint32_t owner = ctx.r3.u32, task = ctx.r4.u32;
    return Call(ctx, base, io_queue_update, Load32(owner + 64), ((kNone - task) == 0 ? 1u : 0u));
})

// Waits until all parts of a file that are being read are there.
//   In:  r3 file: the file's state
//        r4 reader: who reads: an object with functions
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221B050, packed_file_wait_all, {
    const uint32_t file = ctx.r3.u32, reader = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // +144 the check number of the file is worked out along with reading, +142 all is read, +143 it is finished
    if (Load8(file + 144) != 0 && Load8(file + 142) != 0 && Load8(file + 143) == 0)
    {
        Call(ctx, base, XeCryptShaFinal, file, frame.Address(16));
        Store8(file + 143, 1);
    }
    // Go on until each part is done or has failed: +92 how many parts, +93 one bit for each that is done, +94 one for each that has failed.
    // Function 2 of the reader: is this part there? Function 1: go on reading
    for (uint32_t part = 0; part < Load8(file + 92); ++part)
        if (((Load8(file + 93) | Load8(file + 94)) & ShiftBit(part)) == 0)
            while (!True(CallMethod(ctx, base, reader, 8, part, frame.Address(4), frame.Address(0))))
                CallMethod(ctx, base, reader, 4, 0u);
    return ctx.r3.u32;
})

// Finds out in which of its two pages a place of a resource is, and where it is in the memory.
//   In:  r3 layout: the tag with all pages
//        r4 resource: which resource
//        r5 offset: the place in it
//        r7 isSecondOut: gets 1 if it is in the second page
//        r8 out: gets where
//   Out: r3 = 1 if it was found
// (name unconfirmed)
H3_REPLACE_INT(8221BA88, resource_page_find_place, {
    const uint32_t layout = ctx.r3.u32, resource = ctx.r4.u32, offset = ctx.r5.u32, isSecondOut = ctx.r7.u32, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t resources = Load32(layout + 20);
    const uint32_t resourceOffset = resource << 4;
    const uint32_t resourceAt = resourceOffset + resources;
    // 16 bytes for each resource {+0 its page, .., +12 and +14 (2 bytes each) which lists of pieces tell where it lies}; 88
    // bytes for each page
    const uint32_t firstPart = SignedShort(resourceAt + 12);
    // It is in one page only
    if (firstPart == kNone)
    {
        const uint32_t page = SignedShort(resourceAt);
        const uint32_t pages = Load32(layout + 12);
        Store8(isSecondOut, 0);
        const uint32_t wholePart = SignedShort(page * 88 + pages + 86);
        // +86 a list of pieces for the whole page; without one the place is the same
        if (wholePart != kNone)
            return Call(ctx, base, range_list_map_offset, layout, wholePart, offset, 0u, out);
        Store32(out, offset);
        return 1;
    }
    const uint32_t secondPart = SignedShort(resourceAt + 14);
    // First look in the needed part, then in the optional one
    if (secondPart != kNone)
    {
        const uint32_t isInSecond = Call(ctx, base, range_list_map_offset, layout, secondPart, offset, 0u, out);
        if (True(isInSecond))
        {
            Store8(isSecondOut, 1);
            return 1;
        }
    }
    const uint32_t isInFirst = Call(ctx, base, range_list_map_offset, layout, firstPart, offset, 0u, out);
    if (True(isInFirst))
    {
        Store8(isSecondOut, 0);
        return 1;
    }
    return 0;
})

// Fills the table of pages from the list in a level file: where in the file each page is, how it is packed, and its check numbers.
//   In:  r3 the table
//        r4 list: the list in the level file
//        r5 codecs: the kinds of packing that the tag knows, 16 bytes each
//        r6 file: which file
//        r7 firstShared: the number of the first page in the shared file, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221BCD0, resource_pages_fill, {
    // An entry in the list of the level {bits: 1 packed, 2 a mark, and above them the size in the file; +4 the size when unpacked; +8 five check
    // numbers}
    constexpr uint32_t kFirstEntry = 40, kEntryBytes = 28, kIsPacked = 1, kHasMark = 2;
    constexpr uint32_t kCodecBytes = 16, kPageBytes = 88, kFilePage = 4096;
    const uint32_t table = ctx.r3.u32, list = ctx.r4.u32, codecs = ctx.r5.u32, file = ctx.r6.u32, firstShared = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    // +41 of a table: it may be used now
    Store8(Load32(table) + 41, 1);
    Call(ctx, base, piece_store_reset, Load32(table));
    if (list == 0)
        return ctx.r3.u32;
    // The list of the level says where its pages begin in the file, and which kind of packing it uses: 16 bytes that belong to this kind alone
    uint32_t placeInFile = Load32(list + 20);
    const uint32_t wantedCodec = frame.Address(16);
    Copy(wantedCodec, list + 24, kCodecBytes);
    for (uint32_t page = 0; page < Load16(list + 18); ++page)
    {
        const uint32_t entry = list + kFirstEntry + page * kEntryBytes;
        const auto Bits = [entry] { return Load32(entry); };
        // A packed page: which of the known kinds of packing is it?
        uint32_t codec = kNone;
        const bool isPacked = (Bits() & kIsPacked) != 0;
        if (isPacked)
        {
            const uint32_t codecCount = Load32(codecs);
            codec = 0;
            while (codec < codecCount && CompareBytes(wantedCodec, Load32(codecs + 4) + codec * kCodecBytes, kCodecBytes) != 0)
                ++codec;
            if (codec == codecCount)
                codec = kNone;
        }
        // A page with an unknown kind of packing stays out of the table
        if (!isPacked || codec != kNone)
        {
            // 88 bytes for each page {+2 bits, +3 kind of packing, +4 file, +6 its number in the shared file, +8 where in the file, +12 and
            // +16 its sizes, +24 the check numbers, .., +84 used how often, +86 list of pieces}
            const uint32_t handle = Call(ctx, base, data_new_at_index, Load32(table), page);
            const uint32_t to = Element(Load32(table), handle, kPageBytes);
            Store8(to + 2, Load8(to + 2) | 0x22 | ((Bits() & kHasMark) != 0 ? 4 : 0));
            Store8(to + 3, codec);
            Store16(to + 4, file);
            Store16(to + 6, firstShared == kNone ? kNone : page + firstShared);
            Store32(to + 8, placeInFile);
            Store32(to + 12, Bits() >> 2);
            Store32(to + 16, Load32(entry + 4));
            Call(ctx, base, memory_copy, to + 24, entry + 8, 20u);
            Store16(to + 84, 0);
            Store16(to + 86, kNone);
        }
        // The next page begins at a multiple of 4096 bytes
        placeInFile += ((Bits() >> 2) + kFilePage - 1) & ~(kFilePage - 1);
    }
    return ctx.r3.u32;
})

// Tells whether a number is within three tables that are used as one, one behind the other.
//   In:  r3 tables: the three tables
//        r4 index: the number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8221BED8, joined_table_has, {
    const uint32_t tables = ctx.r3.u32, index = ctx.r4.u32;
    if (!(int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(Load32(tables) + 8))))
        return 1;
    // Where the first table ends, the second begins
    const uint32_t firstCount = Load32(Load32(tables) + 8);
    uint32_t isInSecond = 1;
    const uint32_t inSecond = index - firstCount;
    if (int32_t(inSecond) < 0 || int32_t(inSecond) >= int32_t(Load32(Load32(Load32(tables + 4)) + 60)))
        isInSecond = 0;
    // The original asks again in another way
    if (True(isInSecond))
    {
        if (int32_t(index) < int32_t(firstCount))
            return 0;
        return int32_t(index) >= int32_t(Load32(Load32(Load32(tables + 4)) + 60) + firstCount) ? 0 : 1;
    }
    // The third one goes on behind the second
    const uint32_t secondCount = Load32(Load32(Load32(tables + 4)) + 32);
    const uint32_t firstTwo = secondCount + firstCount;
    const uint32_t inThird = index - firstTwo;
    if (int32_t(inThird) < 0 || int32_t(inThird) >= int32_t(Load32(Load32(Load32(tables + 8)) + 60)))
        return 0;
    if (int32_t(index) >= int32_t(firstTwo) && int32_t(index) < int32_t(Load32(Load32(Load32(tables + 8)) + 60) + secondCount + firstCount))
        return 1;
    return 0;
})

// Gives the full number (with the part that tells old from new) of an entry in three tables that are used as one.
//   In:  r3 tables: the three tables
//        r4 index: the entry
//   Out: r3 = the full number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8221BFD8, joined_table_get_handle, {
    const uint32_t tables = ctx.r3.u32, index = ctx.r4.u32;
    // The first table holds the first numbers. It has no part that tells old from new: the original works one out from the place in the table
    const uint32_t first = Load32(tables), firstCount = Load32(first + 8);
    if (int32_t(index) >= 0 && int32_t(index) < int32_t(firstCount))
        return uint32_t(int32_t((firstCount - index) * 88) / 88) << 16 | index;
    // The other two go on where the one before ends {.., +32 how many, +36 how large an entry is, .., +60 how many are in use, .., +68 the entries}
    const auto Find = [&](uint32_t tableAt, uint32_t before) {
        const uint32_t place = index - before;
        if (int32_t(place) < 0)
            return kNone;
        const uint32_t table = Load32(Load32(tableAt));
        if (int32_t(place) >= int32_t(Load32(table + 60)))
            return kNone;
        // The part that tells old from new is in the upper half, the place in the lower one
        const uint32_t handle = Load16(Load32(table + 68) + Load32(table + 36) * place) << 16 | place;
        return ((handle & 0xFFFF) + before) | (handle & 0xFFFF0000);
    };
    const uint32_t inSecond = Find(tables + 4, firstCount);
    return inSecond != kNone ? inSecond : Find(tables + 8, firstCount + Load32(Load32(Load32(tables + 4)) + 32));
})

// Gives the address of an entry in three tables that are used as one.
//   In:  r3 tables: the three tables
//        r4 index: the entry
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8221C278, joined_table_get_entry, {
    const uint32_t tables = ctx.r3.u32, index = ctx.r4.u32;
    if (!(int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(Load32(tables) + 8))))
        return Load32(Load32(tables) + 12) + index * 88;
    // Where the first table ends, the second begins. The second and the third are tables of the usual kind: +36 the size of an
    // entry, +60 how many, +68 the entries
    const uint32_t firstCount = Load32(Load32(tables) + 8);
    uint32_t isInSecond = 1;
    const uint32_t inSecond = index - firstCount;
    if (int32_t(inSecond) < 0 || int32_t(inSecond) >= int32_t(Load32(Load32(Load32(tables + 4)) + 60)))
        isInSecond = 0;
    const uint32_t second = Load32(Load32(tables + 4));
    if (True(isInSecond))
    {
        // It makes the full number of the entry only to use its lower half
        uint32_t handle = kNone;
        const uint32_t secondIndex = index - firstCount;
        if (secondIndex != kNone)
            handle = std::rotl(uint32_t(Load16(Load32(second + 36) * secondIndex + Load32(second + 68))), 16) | secondIndex;
        return uint32_t(uint16_t(handle)) * 88 + Load32(second + 68);
    }
    // The third one goes on behind the second
    const uint32_t secondCount = Load32(second + 32);
    const uint32_t firstTwo = secondCount + firstCount;
    const uint32_t inThird = index - firstTwo;
    if (int32_t(inThird) < 0 || int32_t(inThird) >= int32_t(Load32(Load32(Load32(tables + 8)) + 60)))
        return 0;
    const uint32_t third = Load32(Load32(tables + 8));
    uint32_t handleToo = kNone;
    const uint32_t lessSecond = index - secondCount;
    const uint32_t thirdIndex = lessSecond - firstCount;
    if (thirdIndex != kNone)
        handleToo = std::rotl(uint32_t(Load16(Load32(third + 36) * thirdIndex + Load32(third + 68))), 16) | thirdIndex;
    return uint32_t(uint16_t(handleToo)) * 88 + Load32(third + 68);
})

// Opens a signal as wide as its settings say, so that so many threads can go on at the same time.
//   In:  r3 out: notes {first number, which signal, how many}
//        r4 first: the number to note
//        r5 kind: which signal
// (name unconfirmed)
H3_REPLACE_INT(8221C560, signal_open_fully, {
    constexpr uint32_t kSignalSettings = 0x8274B3E8;
    const uint32_t out = ctx.r3.u32, first = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // 16 bytes for each signal; the first number is how many threads it lets in
    const uint32_t count = Load32(kSignalSettings + (kind << 4));
    Store32(out, first);
    Store32(out + 4, kind);
    Store32(out + 8, count);
    // Let in one after the other
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(out + 8)); ++i)
        Call(ctx, base, signal_release, Load32(out + 4));
    return ctx.r3.u32;
})

// Ends the store of data that is read when needed: closes all its tables, and gives the memory back.
//   In:  r3 cache: the store
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221C970, resource_cache_dispose, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto SetToNothing = [&](std::initializer_list<uint32_t> places) {
        for (const uint32_t at : places)
            Store32(cache + at, 0);
    };
    // Gives a piece of memory back to whom it belongs
    const auto GiveBack = [&](uint32_t ownerAt, uint32_t memoryAt) { CallMethod(ctx, base, Load32(ownerAt), 4, Load32(memoryAt)); };
    // +41 (byte) of a table: it may be used
    const auto CloseTable = [&](uint32_t at) { Store8(Load32(cache + at) + 41, 0); };
    // Nothing may be found any more
    SetToNothing({208, 216, 212, 264, 260, 228, 232, 244, 248});
    GiveBack(cache + 272, cache + 268);
    Store32(cache + 268, 0);
    // Three parts with 56 bytes each {six numbers, .., +24 whom its memory belongs to, +28 the memory}
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t part = cache + 552 + i * 56;
        SetToZero(part, 24);
        GiveBack(part + 24, part + 28);
    }
    SetToNothing({188, 128, 132, 120, 124, 168, 172, 160, 164, 152, 156});
    CloseTable(116);
    // The same for the memory of the lists behind them
    GiveBack(cache + 108, cache + 112);
    Store32(cache + 180, 0);
    CloseTable(292);
    SetToNothing({292, 288, 284});
    GiveBack(cache + 276, cache + 280);
    // The tables are empty from now on
    Store8(cache + 92, 1);
    Store32(cache + 72, 0);
    CloseTable(32);
    CloseTable(8);
    GiveBack(cache + 64, cache + 68);
    SetToNothing({36, 40, 44, 48});
    // And at last the memory itself
    Call(ctx, base, cache_memory_resize, cache + 12, 0u, 0u, 0u, 0u, 0u);
    const uint32_t list = Load32(cache + 20), owner = Load32(list + 120);
    Call(ctx, base, data_dispose, Load32(list + 112));
    const uint32_t left = CallMethod(ctx, base, owner, 4, list);
    SetToNothing({24, 28, 4, 0, 788});
    return left;
})

// Does nothing.
H3_REPLACE_INT(8221CBB4, campaign_do_nothing_2, {
    return ctx.r3.u32;
})

// The list of all that a level needs, which the loading of data works with: from now on what is noted belongs to one group (a part of the
// level). The group's list of pages begins where the last one has ended. See resource_wishes_end_group.
//   In:  r3 notes: the notes {.., +4 the store of data, .., +24592 the group that is noted}
//        r4 group: the number of the group, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8221CC40, resource_wishes_begin_group, {
    const uint32_t notes = ctx.r3.u32, group = ctx.r4.u32;
    if (group == kNone)
        return ctx.r3.u32;
    const uint32_t world = Load32(notes + 4);
    Store32(notes + 24592, group);
    const uint32_t state = Load32(world + 4);
    if (state == 0)
        return ctx.r3.u32;
    // Is it known already?
    const uint32_t groupOffset = group << 3;
    const uint32_t groupEntry = groupOffset + state;
    // 8 bytes for each group, from +712764 on {+0 how many pages, +2 where they begin, +4 how many members, +6 where they
    // begin}; 0xFFFF: no list yet
    if (Load16(groupEntry + 712766) != 0xFFFF)
        return ctx.r3.u32;
    const uint32_t nextFree = Load32(state + 712760);
    Store16(groupEntry + 712764, 0);
    Store16(groupEntry + 712770, kNone);
    Store16(groupEntry + 712768, 0);
    // +712760: how many places of the list of pages are used
    Store16(groupEntry + 712766, nextFree);
    return ctx.r3.u32;
})

// Notes for the loading that a thing is used, whose number is given by its address. See used_code_add.
//   In:  r3 the notes
//        r4 numberAt: where the number is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221CD70, used_code_add_optional_at, {
    const uint32_t notes = ctx.r3.u32, numberAt = ctx.r4.u32;
    return Call(ctx, base, used_code_add, notes, Load32(numberAt), 0u);
})

// Adds a resource to the store: it isn't loaded yet.
//   In:  r3 cache: the store
//        r4 resource: its number
//        r5 parts: how many parts it has
//   Out: r3 = the new entry's number
// (name unconfirmed)
H3_REPLACE_INT(8221D0C8, resource_cache_add_entry, {
    const uint32_t cache = ctx.r3.u32, resource = ctx.r4.u32, parts = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t index = resource & 0xFFFF;
    Call(ctx, base, datum_new_at_index, Load32(cache + 292), resource);
    // 8 bytes: {.., +2 where its parts begin in the list of all parts, +4 .., +6 how many parts}. They begin at its own number, or behind those of
    // the last one
    const uint32_t entry = Load32(Load32(cache + 292) + 68) + index * 8;
    if ((Load16(cache + 296) & 1) != 0)
        Store16(entry + 2, resource);
    else
    {
        Store16(entry + 2, Load16(cache + 298));
        Store16(cache + 298, Load16(cache + 298) + parts);
    }
    Store16(entry + 6, parts);
    Store16(entry + 4, 0);
    // 20 bytes for each resource {.., +3 how far it is: 0 not loaded, 3 and more wanted, 4 and more loaded}
    const uint32_t newEntry = Call(ctx, base, datum_new_at_index, Load32(cache + 8), resource), state = Load32(Load32(cache + 8) + 68) + index * 20,
                   oldState = Load8(state + 3);
    Store8(state + 3, 0);
    // It had a state: take it out of the lists of what is loaded and what is wanted. They have one bit for each resource, 32 in a word
    const auto TakeOut = [&](uint32_t list) {
        const uint32_t word = list + (index >> 5) * 4;
        Store32(word, Load32(word) & ~ShiftBit(index & 31));
    };
    if (oldState >= 4)
        TakeOut(Load32(cache + 44));
    if (oldState >= 3)
        TakeOut(Load32(cache + 36));
    return newEntry;
})
