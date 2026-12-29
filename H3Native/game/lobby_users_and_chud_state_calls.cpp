// Who is in the lobby and at this console, what the host may change, and what the display in front of the player keeps for each user.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/open_sessions.h"
#include "game/start_status.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208D880, controller_has_profile);
H3_GAME_FUNCTION(8208E208, user_plays_own_music);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E5620, campaign_count_levels);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B0E20, other_session_get_membership);
H3_GAME_FUNCTION(823B1298, session_choose_map);
H3_GAME_FUNCTION(823B1FF8, session_get_openness);
H3_GAME_FUNCTION(823B29E0, session_name_set);
H3_GAME_FUNCTION(823B2AD0, user_clear_state);
H3_GAME_FUNCTION(823B2E38, countdown_set_for_user);
H3_GAME_FUNCTION(823B2F20, group_session_get_countdown);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246C2F8, session_has_player);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246CD60, lobby_choose_changed_map);
H3_GAME_FUNCTION(8246D168, lobby_choose_rules);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(8246DE58, after_match_get_session);
H3_GAME_FUNCTION(8246DED8, session_find_player_who_stays);
H3_GAME_FUNCTION(824713A8, chud_user_state_initialize);
H3_GAME_FUNCTION(82471690, chud_state_initialize);
H3_GAME_FUNCTION(82471900, range_set_from_duration);
H3_GAME_FUNCTION(82473028, chud_state_memory_make);
H3_GAME_FUNCTION(82473100, chud_shared_state_memory_make);
H3_GAME_FUNCTION(8247AEC8, list_clear_lines);
H3_GAME_FUNCTION(8247BD98, user_set_is_guest);
H3_GAME_FUNCTION(824889D8, chud_state_allocate);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kEmptyName = 0x82000A74;  // a text without a letter
    constexpr uint32_t kUnnamedText = 0x8204DD10;  // the pattern "%S": the text that is given (here an empty one), with 16-bit letters
    constexpr uint32_t kWidgets = 0x827C1AE4;  // the memory for the parts of each user's display, 12 bytes for each of the four users
    constexpr uint32_t kChudMemory = 0x827C1B14;
    constexpr uint32_t kChudSharedMemory = 0x827C1B20;
    constexpr uint32_t kCortanaMemory = 0x827C1B98;
    constexpr uint32_t kUserStates3 = 0x828974D8;  // more of what was sent to the others about a user (see kUserSettings). Not known what it is
    constexpr uint32_t kUserStates4 = 0x828974E0;
    constexpr uint32_t kUserStates5 = 0x828974E1;
}

// Tells whether somebody else leads the group after a match.
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246B2B8, after_match_other_leads, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t isThere = Call(ctx, base, after_match_get_session, frame.Address(0));
    // Only while there is such a group
    if (!True(isThere))
        return 0;
    const uint32_t ownSession = Load32(frame.Address(0));
    if (ownSession == 0)
        return 0;
    const uint32_t isOwnLeaving = Call(ctx, base, session_is_leaving, ownSession);
    if (!True(isOwnLeaving))
        return 1;
    return 0;
})

// Tells whether a user of this console is already in a game that was found.
//   In:  r3 foundGame: +316 how many players, +320 their entries
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246B578, found_game_has_user, {
    const uint32_t foundGame = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kUserBytes = 2512, kGamePlayerBytes = 280, kIsGuest = 4;
    if (foundGame == 0)
        return 0;
    // Compare each player of the game with each user of this console who is signed in, or a guest
    for (uint32_t i = 0; int32_t(i) < Short(foundGame + 316); ++i)
        for (uint32_t user = 0; user != kNone; user = NextUser(user))
        {
            const uint32_t state = kConsoleUsers + user * kUserBytes;
            if (!True(Call(ctx, base, user_is_signed_in, state)) && (Load16(state) & kIsGuest) == 0)
                continue;
            // The same account?
            const uint32_t account = Call(ctx, base, controller_get_account_number, state, frame.Address(0));
            if (CompareBytes(foundGame + 320 + i * kGamePlayerBytes, account, 8) == 0)
                return 1;
        }
    return 0;
})

// Tells whether this console is the host and the group is in a state in which it may be changed.
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246B698, lobby_host_may_change, {
    GuestFrame frame(ctx, base, 16);
    // Only when the network is ready
    if (Load8(kNetworkIsReady) == 0)
        return 0;
    const uint32_t isHost = Call(ctx, base, network_session_is_host);
    if (!True(isHost))
        return 0;
    const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycleState) : 0;
    const uint32_t stateNow = state - 1;
    if (stateNow <= 10 && (stateNow == 0 || stateNow == 2 || stateNow == 7 || stateNow == 8 || stateNow == 9 || stateNow == 10))
        return 1;
    return 0;
})

// Tells for whom the lobby is open.
//   Out: r3 = 0 to 3
H3_REPLACE_INT(8246B750, lobby_get_privacy, {
    GuestFrame frame(ctx, base, 16);
    // 0 for all, 1 for friends, 2 by invitation only, 3 if nobody can join now. Any other number counts as 3
    const uint32_t kindForReport = Call(ctx, base, session_get_openness);
    if (kindForReport == 0)
        return 0;
    if (kindForReport == 1)
        return 1;
    if (kindForReport == 2)
        return 2;
    return 3;
})

// Finds the next player of the lobby who stays for another match.
//   In:  r3 before: the one before
//   Out: r3 = the player's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8246B830, lobby_find_player_who_stays, {
    const uint32_t before = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t isThere = Call(ctx, base, session_get_active, frame.Address(0));
    if (True(isThere))
        return Call(ctx, base, session_find_player_who_stays, before, Load32(frame.Address(0)));
    return kNone;
})

// Counts the players of the lobby who play at this console.
H3_REPLACE_INT(8246B8E8, lobby_count_players_here, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kMostPlayers = 16, kPlayerBytes = 312;
    // The list of the players {.., +12 at which console}, one bit for each player that is there, and which console this one is
    const uint32_t listAt = frame.Address(16), bitsAt = frame.Address(20), ownAt = frame.Address(24);
    Store32(frame.Address(4), bitsAt);
    Store32(frame.Address(12), listAt);
    if (!True(Call(ctx, base, current_session_get_membership, 0u, ownAt, 0u, 0u, 0u, 0u, 0u, 0u)))
        return 0;  // no session
    const uint32_t own = Load32(ownAt), players = Load32(listAt), isThere = Load32(bitsAt);
    uint32_t count = 0;
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if ((ShiftBit(i) & isThere) != 0 && Load32(players + i * kPlayerBytes + 12) == own)
            ++count;
    return count;
})

// Finds the player who belongs to a user of this console.
//   In:  r3 user: 0 to 3
//   Out: r3 = the player's number in the session, or -1
H3_REPLACE_INT(8246BC58, lobby_find_player_of_user, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(4), frame.Address(28));
    Store32(frame.Address(12), frame.Address(24));
    const uint32_t membership = Call(ctx, base, current_session_get_membership, 0u, frame.Address(16), 0u, 0u, frame.Address(40),
        frame.Address(36), frame.Address(20), frame.Address(32));
    if (!True(membership))
        return kNone;
    // {players of 312 bytes: .., +28 which user of its console}, {consoles of 280 bytes: .., +260 the numbers of its four players}
    const uint32_t players = Load32(frame.Address(24));
    uint32_t playerNumberAt = Load32(frame.Address(16)) * 280 + Load32(frame.Address(20)) + 260;
    // The four players of this console
    for (uint32_t slot = 0; slot < 4; ++slot)
    {
        const uint32_t playerNumber = Load32(playerNumberAt);
        if (playerNumber != kNone && Load32(playerNumber * 312 + players + 28) == user)
            return playerNumber;
        playerNumberAt = playerNumberAt + 4;
    }
    return kNone;
})

// Gives the user of the console who belongs to a player of the lobby.
//   In:  r3 player
//   Out: r3 = the user, or -1
H3_REPLACE_INT(8246BE08, lobby_get_user_of_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(12), frame.Address(20));
    Store32(frame.Address(4), frame.Address(16));
    // Who is in the session: +0 one bit for each player, +4 the list of them, 312 bytes each {.., +28 the user}
    const uint32_t membership = Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    if (True(membership) && (ShiftBit(uint32_t(uint16_t(player))) & Load32(frame.Address(16))) != 0)
        return Load32(uint32_t(uint16_t(player)) * 312 + Load32(frame.Address(20)) + 28);
    return kNone;
})

// Tells whether a player of the lobby plays at this console.
//   In:  r3 player
//   Out: r3 = 1 if so
H3_REPLACE_INT(8246C010, lobby_player_is_here, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(4), frame.Address(16));
    Store32(frame.Address(12), frame.Address(20));
    // Who is in the session: one bit for each player, the list of them {312 bytes: .., +12 at which console}, and which console this is
    const uint32_t membership = Call(ctx, base, current_session_get_membership, 0u, frame.Address(24), 0u, 0u, 0u, 0u, 0u, 0u);
    if (True(membership) && (ShiftBit(player) & Load32(frame.Address(16))) != 0
        && Load32(player * 312 + Load32(frame.Address(20)) + 12) == Load32(frame.Address(24)))
        return 1;
    return 0;
})

// Tells whether a player of the other group plays at this console.
//   In:  r3 player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246C0C0, next_lobby_player_is_here, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(4), frame.Address(16));
    Store32(frame.Address(12), frame.Address(20));
    // Who is in the session: one bit for each player, the list of them {312 bytes: .., +12 at which console}, and which console this is
    const uint32_t membership = Call(ctx, base, other_session_get_membership, 0u, frame.Address(24), 0u, 0u, 0u, 0u, 0u, 0u);
    if (True(membership) && (ShiftBit(player) & Load32(frame.Address(16))) != 0
        && Load32(player * 312 + Load32(frame.Address(20)) + 12) == Load32(frame.Address(24)))
        return 1;
    return 0;
})

// Finds the next player who stays with the group after a match.
//   In:  r3 before: the one before
//   Out: r3 = the player's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8246C298, after_match_find_player_who_stays, {
    const uint32_t before = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t session = Call(ctx, base, after_match_get_session, frame.Address(0));
    if (True(session))
        return Call(ctx, base, session_find_player_who_stays, before, Load32(frame.Address(0)));
    return kNone;
})

// Gives what is known about a player of the lobby.
//   In:  r3 player
//   Out: r3 = where it is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8246C5E0, lobby_get_player_entry, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isThere = Call(ctx, base, session_has_player, player);
    if (True(isThere))
    {
        Store32(frame.Address(4), frame.Address(16));
        Store32(frame.Address(12), frame.Address(20));
        const uint32_t membership = Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
        // Is there a player at this place?
        if (True(membership) && (ShiftBit(player) & Load32(frame.Address(16))) != 0)
            return player * 312 + Load32(frame.Address(20)) + 4;
    }
    return 0;
})

// Chooses a map of a campaign for the lobby.
//   In:  r3 campaign
//        r4 mapNumber
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8246CD08, lobby_choose_map, {
    const uint32_t campaign = ctx.r3.u32, mapNumber = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    Call(ctx, base, map_get_file_name, campaign, mapNumber, frame.Address(0), 256u);
    if (Load8(frame.Address(0)) != 0)
        return Call(ctx, base, session_choose_map, campaign, mapNumber, frame.Address(0));
    return 0;
})

// Saves a variant of a map, and asks for its name if this is a network game and it has none yet.
//   In:  r3 mapVariant
// (name unconfirmed)
H3_REPLACE_INT(8246CF38, lobby_save_map, {
    const uint32_t mapVariant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kindOfSession = Call(ctx, base, network_session_get_class);
    const uint32_t mustAsk = kindOfSession != 2 || Load8(mapVariant + 297) != 0 ? 0u : 1u;
    return Call(ctx, base, lobby_choose_changed_map, mapVariant, mustAsk);
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(8246D038, lobby_step_nothing, {
    return ctx.r3.u32;
})

// Saves the rules of a match, and asks for their name if this is a network game and they have none yet.
//   In:  r3 rules
// (name unconfirmed)
H3_REPLACE_INT(8246D358, lobby_save_rules, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kindOfSession = Call(ctx, base, network_session_get_class);
    const uint32_t mustAsk = kindOfSession != 2 || (uint32_t(Load16(rules + 428)) & 1) != 0 ? 0u : 1u;
    return Call(ctx, base, lobby_choose_rules, rules, mustAsk);
})

// Stops the countdown to a match because a user wants that.
//   In:  r3 user
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8246D680, lobby_stop_countdown, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUserBytes = 2512, kStop = 6;
    // Only while a countdown runs
    const uint32_t player = SignedShort(kUserPlayer + user * kUserBytes);
    if (player == kNone || Call(ctx, base, group_session_get_countdown) == kNone)
        return 0;
    // The host does it at once, the others ask the host
    const bool isHost = True(Call(ctx, base, network_session_is_host));
    if (!isHost && Call(ctx, base, lobby_get_start_status, 0u, 0u) != h3::native::game::start_status::kCountdownRuns)
        return 0;
    const uint32_t asks = isHost ? 0 : 1;
    return True(Call(ctx, base, countdown_set_for_user, asks, kStop, asks, player)) ? 1 : 0;
})

// Sets the name and the description under which other players find the lobby.
//   In:  r3 name: 16 letters, or 0 for an empty one
//        r4 description: 32 letters
// (name unconfirmed)
H3_REPLACE_INT(8246DC78, lobby_set_name, {
    const uint32_t name = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kNoText = 0x820009C0, kNameLetters = 16, kDescriptionLetters = 32;
    if (Load8(kNetworkIsReady) == 0)
        return 0;
    const uint32_t nameHere = frame.Address(32), descriptionHere = frame.Address(64);
    // The last letter is always the end
    const auto CopyText = [&](uint32_t to, uint32_t from, uint32_t size)
    {
        uint32_t letter = 0;
        do
            Store16(to + letter * 2, Load16(from + letter * 2));
        while (Load16(from + letter * 2) != 0 && ++letter < size);
        Store16(to + (size - 1) * 2, 0);
    };
    if (name != 0)
        CopyText(nameHere, name, kNameLetters);
    else
        Call(ctx, base, wide_text_print, nameHere, kNameLetters, kUnnamedText, kNoText);
    CopyText(descriptionHere, description, kDescriptionLetters);
    // Tell it to the session
    Call(ctx, base, session_name_set, nameHere, descriptionHere);
    return 1;
})

// Gives the group that stays together after a match.
//   In:  r3 sessionAt: its session goes here
//   Out: r3 = 1 if it is ready
// (name unconfirmed)
H3_REPLACE_INT(8246DE58, after_match_get_session, {
    const uint32_t sessionAt = ctx.r3.u32;
    constexpr uint32_t kState = 424440, kIsEstablished = 4;  // in a session, see open_sessions.h
    const uint32_t session = h3::native::game::open_sessions::OpenSession(kThirdSession);
    if (session == 0)
        return 0;
    if (sessionAt != 0)
        Store32(sessionAt, session);
    // It isn't, as long as its consoles still try to find each other
    return Load32(Load32(sessionAt) + kState) < kIsEstablished ? 0 : 1;
})

// Is this a test version of the game that has only three levels for matches? The first byte says whether it is a test version at all (nobody
// sets it, so the finished game never is one), the third number is what the server allows.
//   In:  nothing
//   Out: r3 = 1 or 0. The finished game always gives 0
// (name unconfirmed)
H3_REPLACE_INT(8246F138, test_version_has_few_levels, {
    const uint32_t versionKind = Load32(kTestVersionAllows);
    if (Load8(kIsTestVersion) != 0 && (versionKind == 0 || versionKind == 3 || Load8(kTestNoticeWasRead) == 0))
        return 1;
    return 0;
})

// Is this a test version of the game without the campaign, the level editor and stored films? It is the same question as the one above, but
// also yes for kind 2. The finished game always gives 0.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246F190, test_version_lacks_campaign, {
    const uint32_t versionKind = Load32(kTestVersionAllows);
    if (Load8(kIsTestVersion) != 0 && (versionKind == 0 || versionKind == 3 || versionKind == 2 || Load8(kTestNoticeWasRead) == 0))
        return 1;
    return 0;
})

// Tells how a user's part of a split screen is cut: 1 for the whole width or height, 2 for half of it.
//   In:  r3 user
//        r4 acrossAt: goes here
//        r5 downAt: goes here
// (name unconfirmed)
H3_REPLACE_INT(8246F3A8, user_get_screen_parts, {
    const uint32_t user = ctx.r3.u32, acrossAt = ctx.r4.u32, downAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kPartsInRow = 4, kPartBytes = 20, kRowsUntilWide = 4;
    const uint32_t count = Call(ctx, base, output_user_count_clamped);
    // One player has the whole screen
    if (int32_t(count) <= 1)
    {
        Store32(acrossAt, 1);
        Store32(downAt, 1);
        return count;
    }
    const uint32_t number = Call(ctx, base, controller_get_output_user, Call(ctx, base, signed_in_user_find, user));
    const uint32_t screen = int32_t(number) < 0 || int32_t(number) >= int32_t(count) ? 0 : number;
    // With a wide picture the screen is split in another way: that is the second half of the table, for 1 to 4 players again
    const uint32_t videoMode = Call(ctx, base, video_mode_get);
    const uint32_t players = count + (Load32(videoMode + 12) != 0 ? kRowsUntilWide : 0);
    // The part: where it lies on the screen, from 0 to 1 {+0 left, +4 top, +8 right, +12 bottom, ..}
    const uint32_t part = kSplitScreenParts + ((players - 1) * kPartsInRow + screen) * kPartBytes;
    const double half = Real(kHalf);
    Store32(acrossAt, Single(Real(part + 8) - Real(part)) > half ? 1 : 2);
    Store32(downAt, Single(Real(part + 12) - Real(part + 4)) > half ? 1 : 2);
    return videoMode;
})

// Tells the player once that music of their own, which they play from the console's menu, goes on in the campaign, too.
//   In:  r3 isShownAt: where to put 1 if the message was shown now, else 0; or 0
// (name unconfirmed)
H3_REPLACE_INT(8246F570, custom_music_show_message_once, {
    const uint32_t isShownAt = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (isShownAt != 0)
        Store8(isShownAt, 0);
    // It was shown already
    if (Load8(kIsMusicMessageShown) != 0)
        return isShownAt;
    const uint32_t isIdle = Call(ctx, base, user_plays_own_music);
    // The game plays its own music
    if (!True(isIdle))
        return isIdle;
    const uint32_t shown = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kCustomMusicInCampaign, 0u, 0u, 255u, 0u, 1u);
    Store8(kIsMusicMessageShown, 1);
    if (isShownAt == 0)
        return shown;
    Store8(isShownAt, 1);
    return shown;
})

// Finds the first user who is signed in with an account of their own, not as somebody's guest.
//   Out: r3 = the user, or -1
// (name unconfirmed)
H3_REPLACE_INT(8246FD00, user_find_with_own_account, {
    GuestFrame frame(ctx, base, 16);
    uint32_t rights = kOwnReports;
    uint32_t users = kConsoleUsers;
    uint32_t user = 0;
    // One user after the other
    do
    {
        const uint32_t userOffset = user * 2512;
        const uint32_t userEntry = userOffset + users;
        // Is somebody signed in there?
        const uint32_t isThere = Call(ctx, base, user_account_can_go_online, userEntry);
        if (True(isThere))
        {
            const uint32_t playerNumber = SignedShort(userEntry + 2);
            uint32_t mayPlay = 0;
            if (int32_t(playerNumber) >= 0 && int32_t(playerNumber) < 4)
            {
                // The first 16 bits of the account's number: 0009 is an account of the online service, and the bits C0 say which guest it is
                const uint32_t rightWord = Load16(playerNumber * 392 + rights + 256);
                mayPlay = (rightWord & 0xF) != 9 || (rightWord & 0xC0) == 0 ? 0u : 1u;
            }
            if (!True(mayPlay))
                return user;
        }
        user = NextUser(user);
    } while (user != kNone);
    return kNone;
})

// Gives the name of a user of this console.
//   In:  r3 user: 0 to 3
//   Out: r3 = the name, or an empty one if nobody is signed in there
// (name unconfirmed)
H3_REPLACE_INT(8246FDE8, user_get_name, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t userOffset = user * 2512;
    const uint32_t userEntry = userOffset + kConsoleUsers;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, userEntry);
    // Is anybody signed in?
    if (True(isSignedIn) || ((uint32_t(Load16(kConsoleUsers + userOffset)) >> 2) & 1) != 0)
        // The user's name stands behind the rest of what is known about them, 2512 bytes for each user
        return userOffset + kUserName;
    return kEmptyName;
})

// Forgets everything about a user who has left.
//   In:  r3 user: 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(82470E68, user_forget_state, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUserBytes = 2512, kSentBytes = 28;
    const auto IsGuest = [](uint32_t state) { return (Load16(state) & 4) != 0; };
    Call(ctx, base, controller_has_profile, user);
    // What was sent to the others about this user: rank, settings, vote and so on
    const uint32_t sent = user * kSentBytes, offset = user * kUserBytes, state = kConsoleUsers + offset;
    Store8(kUserRankSent + sent, 0);
    Store32(kUserSettings + sent, 0);
    Store8(kUserMark + sent, 0);
    Store8(kUserStates3 + sent, 0);
    Store8(kUserStates4 + sent, 0);
    SetToZero(kUserStates5 + sent, 8);
    // The player has gone
    uint32_t last = Call(ctx, base, user_is_signed_in, state);
    if (True(last) || IsGuest(state))
        last = Call(ctx, base, user_clear_state, SignedShort(kUserPlayer + offset));
    // A guest: gives the place free
    if (IsGuest(state) && int16_t(user) >= 0 && int16_t(user) < 4)
    {
        last = kConsoleUsers + Signed16(user) * kUserBytes;
        if (IsGuest(last))
            last = Call(ctx, base, user_set_is_guest, last, 0u);
    }
    // From now on the user has no player
    Store16(kUserPlayer + offset, kNone);
    return last;
})

// Finds the highest difficulty on which a player has finished the whole campaign.
//   In:  r3 progress: {.., +64 for each mission a byte with one bit for each difficulty on which it was finished alone, +96 the same for those that
//           were finished together with others, ..}
//   Out: r3 = 0 to 3 if all missions are finished on this difficulty or a higher one; 5 to 8 (the difficulty + 5) if only some are; 4 if none is
// (name unconfirmed)
H3_REPLACE_INT(82470F68, campaign_progress_update, {
    constexpr uint32_t kNothing = 4;
    const uint32_t progress = ctx.r3.u32;
    GuestFrame frame(ctx, base, 352);
    const uint32_t missionCount = Call(ctx, base, campaign_count_levels);
    if (int32_t(missionCount) <= 0)
        return kNothing;
    // Which missions were finished on which difficulty
    bool isDone[4][32] = {};
    bool areAllDone[4], isAnyDone[4];
    for (uint32_t difficulty = 3; int32_t(difficulty) >= 0; --difficulty)
    {
        areAllDone[difficulty] = true;
        isAnyDone[difficulty] = false;
        for (uint32_t mission = 0; int32_t(mission) < int32_t(missionCount); ++mission)
        {
            // There are only bytes for 32 missions
            bool isDoneHereOrHigher = false;
            if (mission < 32)
            {
                const auto IsDone = [&](uint32_t list) { return (Load8(progress + list + mission) & ShiftBit(difficulty)) != 0; };
                isDone[difficulty][mission] = IsDone(64) || IsDone(96);
                isAnyDone[difficulty] = isAnyDone[difficulty] || isDone[difficulty][mission];
                // A mission that was finished on a higher difficulty counts for this one, too
                for (uint32_t higher = difficulty; higher < 4; ++higher)
                    isDoneHereOrHigher = isDoneHereOrHigher || isDone[higher][mission];
            }
            areAllDone[difficulty] = areAllDone[difficulty] && isDoneHereOrHigher;
        }
    }
    // The highest difficulty on which all are done; if there is none, the highest on which at least one is
    for (uint32_t difficulty = 3; int32_t(difficulty) >= 0; --difficulty)
    {
        if (areAllDone[difficulty])
            return difficulty;
    }
    for (uint32_t difficulty = 3; int32_t(difficulty) >= 0; --difficulty)
    {
        if (isAnyDone[difficulty])
            return difficulty + 5;
    }
    return kNothing;
})

// Sets the state of a part of the display back.
// (name unconfirmed)
H3_REPLACE_INT(82471240, part_state_reset, {
    Store32(kCaptionFont, 9);
    Store32(kCaptionPlace, 0);
    Call(ctx, base, memory_fill, kCaptionLines, 0u, 60u);
    return kCaptionLines;
})

// Translates a kind of value of the display.
//   In:  r3 kindOfValue
//   Out: r3 = 1, 0, or -1 for none
// (name unconfirmed)
H3_REPLACE_INT(82471350, hud_number_from_kind, {
    const uint32_t kindOfValue = ctx.r3.u32;
    if (kindOfValue > 3)
        return kNone;
    // 0 and 1 have none
    if (kindOfValue == 0 || kindOfValue == 1)
        return kNone;
    if (kindOfValue == 2)
        return 1;
    return 0;
})

// Sets back everything that the display in front of a player keeps.
//   In:  r3 display: {.., +100 the user, +108 marks, +120 four parts that come and go, +568 how much of all is shown, +580 what is recorded, ..,
//        +3848 what the player aims at, +5684 messages, +8028 arrows, +8068 what was picked up, +8112 lines of text, .., +10332 sounds}
//        r4 user
// (name unconfirmed)
H3_REPLACE_INT(824713A8, chud_user_state_initialize, {
    const uint32_t display = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The record of what the player did (see player_input_history_reset): 20 short entries and 10 long ones, and how many are in use
    const auto EmptyHistory = [&]
    {
        for (uint32_t i = 0; i < 20; ++i)
            Store32(display + 580 + i * 12, kNone);
        for (uint32_t i = 0; i < 10; ++i)
            Store32(display + 820 + i * 260, 0);
        Store32(display + 3832, 0);
    };
    Store32(display + 100, user);
    Store32(display + 104, kNone);
    Store32(display + 3828, user);
    // Three numbers of which it isn't known what they are for
    StoreFloat(display + 3836, 10.0);
    StoreFloat(display + 3840, 8.0);
    StoreFloat(display + 3844, 0.125);
    EmptyHistory();
    Store32(display + 3820, 0);
    FillWords(display + 10332, kNone, 8);  // no sounds
    Store16(display + 10364, 0);
    // Eight entries of three words at the beginning are empty
    for (uint32_t i = 0; i < 8; ++i)
    {
        const uint32_t entry = display + i * 12;
        Store32(entry, kNone);
        Store32(entry + 4, 0);
        Store32(entry + 8, kNone);
    }
    // Four parts of the display that come and go, 112 bytes each: nothing is shown and nothing blends in
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t part = display + 120 + i * 112;
        Store8(part, 0);
        StoreFloat(part + 40, 0.0);
        FillWords(part + 56, 0, 2);
        for (uint32_t j = 0; j < 3; ++j)
            StoreFloat(part + 100 + j * 4, 0.0);
    }
    // Then a value that goes from 0 to 1 or back within some time
    ctx.f1.f64 = 1.0;
    ctx.f2.f64 = 0.0;
    Call(ctx, base, range_set_from_duration, display + 568);
    // The game empties the record twice
    EmptyHistory();
    // The 20 messages (112 bytes each) are not in use
    for (uint32_t i = 0; i < 20; ++i)
        Store8(display + 5728 + i * 112, 0);
    Store32(display + 7924, kNone);
    Store32(display + 7972, kNone);
    Store32(display + 8008, kNone);
    // No arrows, and the arrow to the arbiter is shown
    Store32(display + 8060, 0);
    Store8(display + 8064, 1);
    FillWords(display + 8012, kNone, 4);
    SetToZero(display + 8028, 32);
    // Nothing was picked up
    FillWords(display + 8092, 0, 5);
    // No lines of text, in none of the four lists
    const uint32_t lines = display + 8112;
    Call(ctx, base, list_clear_lines, lines);
    for (uint32_t i = 0; i < 4; ++i)
        Store8(lines + i * 36, 0);
    // No picture of another camera
    SetToZero(display + 108, 3);
    // What the player aims at: nothing
    const uint32_t aim = display + 3848;
    Call(ctx, base, memory_fill, aim, 0u, 1836u);
    StoreFloat(aim + 1512, 0.0);
    StoreFloat(aim + 1516, 0.0);
    Store32(aim + 1520, kNone);
    StoreFloat(aim + 1372, 1.0);
    FillWords(aim + 1524, kNone, 3);
    FillWords(aim + 1536, 0, 2);
    FillWords(aim + 1656, kNone, 2);
    // The kind 0 of a camera looks through the player's eyes
    const bool isThroughEyes = Load32(TlsSlot(ctx, tls::kDirectors) + 1412 + Load32(display + 100) * 12) == 0;
    StoreFloat(aim + 1296, isThroughEyes ? 1.0 : 0.0);
    Store8(aim + 1300, 0);
    return aim;
})

// Gets the memory for the display in front of the players and sets it back.
// (name unconfirmed)
H3_REPLACE_INT(82471690, chud_state_initialize, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUsers = 4, kWidgetsSlot = 680, kThings = 8, kThingBytes = 40, kDisplayBytes = 0x2880;
    constexpr uint32_t kTextChudWidgets = 0x8204DD6C, kTextPersistentUserData = 0x8204DD7C, kTextChud = 0x8204DD94;
    const uint32_t slots = Load32(ctx.r13.u32);
    // The parts of the display, one list for each user
    for (uint32_t i = 0; i < kUsers; ++i)
        Store32(slots + kWidgetsSlot + i * 4, Call(ctx, base, data_make, kTextChudWidgets, 128u, 24u, 0u, kWidgets + i * 12));
    // What all of them share: eight things {.., +1 (byte) .., 40 bytes}, and a number
    const uint32_t shared = Call(ctx, base, chud_shared_state_memory_make, kChudSharedMemory, kTextChud, kTextPersistentUserData, 432u);
    Store32(slots + tls::kChudGlobalData, shared);
    Call(ctx, base, memory_fill, shared, 0u, 324u);
    Store32(shared + 320, 0);
    for (uint32_t i = 0; i < kThings; ++i)
        Store8(shared + i * kThingBytes + 1, 0);
    // The state of each user's display
    const uint32_t displays = Call(ctx, base, chud_state_memory_make, kChudMemory, kTextChud, kTextPersistentUserData, kUsers * kDisplayBytes);
    Store32(slots + tls::kChudUserData, displays);
    for (uint32_t i = 0; i < kUsers; ++i)
        Call(ctx, base, chud_user_state_initialize, displays + i * kDisplayBytes, i);
    return ctx.r3.u32;
})

// Finds the entry of a piece of equipment in a list of eight, or an empty one.
//   In:  r3 entries: 40 bytes each
//        r4 object
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(82471998, chud_equipment_find_place, {
    const uint32_t entries = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kEntries = 8, kEntryBytes = 40;  // {(byte) it is used, .., +12 which object, ..}
    uint32_t empty = kNone;
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = entries + i * kEntryBytes;
        // Remember the first empty entry, for the case that the object has none
        if (Load8(entry) == 0 && empty == kNone)
            empty = i;
        if (Load32(entry + 12) == object)
            return i;
    }
    return empty;
})

// Sets up the display in front of the players when the program starts.
H3_REPLACE_INT(82471F20, chud_initialize, {
    constexpr uint32_t kTextChud = 0x8204DD94, kTextCortanaEffect = 0x8204E7E4;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, chud_state_initialize);
    const uint32_t cortanaState = Call(ctx, base, chud_state_allocate, kCortanaMemory, kTextChud, kTextCortanaEffect, 16u);
    Store32(tls::kCortanaEffect + Load32(ctx.r13.u32), cortanaState);
    return cortanaState;
})

// Sets up the display in front of the players for a new map.
H3_REPLACE_INT(82471F70, chud_initialize_for_new_map, {
    constexpr uint32_t kUsers = 4, kDisplaySize = 0x2880, kWidgetsOfUsers = 680;  // the last one: places in the list of the thread
    constexpr uint32_t kShownFrom = 324, kShownTo = 332;                          // bytes that say which parts of the display are shown
    GuestFrame frame(ctx, base, 96);
    // Which display this game has: its description hangs on the description of the menus
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t menus = Load32(globals + 308) != 0 ? Load32(globals + 312) : 0, chudTag = Load32(menus + 284);
    Store32(kDisplaySettings, chudTag != kNone ? TagData(chudTag) : 0);
    // Each user has a list of parts that are drawn, and a state
    uint32_t answer = 0;
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t widgets = TlsSlot(ctx, kWidgetsOfUsers + user * 4);
        Store8(widgets + 41, 1);
        Call(ctx, base, piece_store_reset, widgets);
        const uint32_t display = TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize;
        answer = Call(ctx, base, chud_user_state_initialize, display, user);
        FillWords(display + 0x285C, kNone, 8);
        Store16(display + 0x287C, 0);
    }
    // Everything is shown, and Cortana doesn't speak into it
    for (uint32_t part = kShownFrom; part <= kShownTo; ++part)
        Store8(TlsSlot(ctx, tls::kChudGlobalData) + part, 1);
    Store32(TlsSlot(ctx, tls::kCortanaEffect), kNone);
    return answer;
})

// Clears the display in front of the players when a map goes away.
//   In:  nothing
H3_REPLACE_INT(82472090, chud_dispose_from_old_map, {
    constexpr uint32_t kUsers = 4, kDisplaySize = 0x2880, kAim = 5360, kWidgetsOfUsers = 680;  // the last one: places in the list of the thread
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        // {(-140) a fraction, .., what the player aims at: two numbers, +8 four handles, +24 two more numbers}
        const uint32_t aim = TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kAim;
        Store8(TlsSlot(ctx, kWidgetsOfUsers + user * 4) + 41, 0);
        StoreFloat(aim - 140, one);
        StoreFloat(aim, zero);
        StoreFloat(aim + 4, zero);
        FillWords(aim + 8, kNone, 4);
        FillWords(aim + 24, 0, 2);
    }
    // No level's settings any more, and Cortana isn't seen
    Store32(kDisplaySettings, 0);
    Store32(TlsSlot(ctx, tls::kCortanaEffect), kNone);
    return ctx.r3.u32;
})

// Lays the noise that some looks of the display have ("chud turbulence") over the picture.
//   In:  r3 left
//        r4 top
// (name unconfirmed)
H3_REPLACE_INT(82472440, chud_turbulence_draw, {
    const uint32_t left = ctx.r3.u32, top = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t globals = Load32(kDisplaySettings);
    const uint32_t shaderCount = Load32(globals + 12);
    // The display's settings have a list of shaders: +12 how many, +16 those, 32 bytes each {program for corners, for dots}. This is the 20th
    const uint32_t cornerShader = int32_t(shaderCount) > 20 ? Load32(globals + 16) + 640 : 0;
    const uint32_t dotShader = int32_t(shaderCount) > 20 ? Load32(globals + 16) + 656 : 0;
    // The tags of the two programs: for the corners and for the dots
    const uint32_t cornerProgram = cornerShader != 0 ? Load32(cornerShader + 12) : kNone;
    const uint32_t dotProgram = dotShader != 0 ? Load32(dotShader + 12) : kNone;
    Call(ctx, base, device_choose_vertex_shader, TagData(cornerProgram), 13u, 0u, 1u);
    Call(ctx, base, device_choose_pixel_shader, TagData(dotProgram), 1u);
    // The way 1 of mixing: its color is added to what is there already. Set it only if it isn't set
    if (Load32(kBlendWay) != 1)
    {
        const uint32_t deviceNow = Load32(kGraphicsDevice);
        Store32(kBlendWay, 1);
        Call(ctx, base, device_set_blend_enable, deviceNow, 1u);
        Call(ctx, base, device_set_blend_operation, deviceNow, 0u);
        Call(ctx, base, device_set_source_blend, deviceNow, 1u);
        Call(ctx, base, device_set_destination_blend, deviceNow, 1u);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    // No comparing of depth, and all four colors are written
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kGraphicsDevice), 15u);
    // The surface 58 has the noise ("chud turbulence")
    Call(ctx, base, texture_choose_surface, 3u, 58u);
    return Call(ctx, base, device_draw_whole_picture, left, top);
})

// Notes that a player has picked up ammunition, so that the display shows how much.
//   In:  r3 user: 0 to 3
//        r4 kindOfThing: the weapon's tag
//        r5 amountPicked: how many bullets
// (name unconfirmed)
H3_REPLACE_INT(82472580, chud_note_ammunition, {
    const uint32_t user = ctx.r3.u32, kindOfThing = ctx.r4.u32, amountPicked = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Only players at this console have a display
    if (user > 3)
        return user;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // Not in a film
    if (True(isPlayback))
        return isPlayback;
    const uint32_t displayOffset = user * 0x2880;
    const uint32_t display = displayOffset + TlsSlot(ctx, tls::kChudUserData);
    const uint32_t entryCount = Load32(display + 8092);
    const uint32_t entries = display + 8068;
    // Up to three kinds at a time
    for (uint32_t entryNumber = 0; entryNumber < 3; ++entryNumber)
    {
        const uint32_t entry = entries + entryNumber * 8;
        // A new one
        if (int32_t(entryNumber) >= int32_t(entryCount))
        {
            const uint32_t entryOffset = entryNumber << 3;
            const uint32_t newEntry = entryOffset + entries;
            Store32(newEntry, kindOfThing);
            Store32(newEntry + 4, Signed16(amountPicked));
            Store32(display + 8092, Load32(display + 8092) + 1);
            return isPlayback;
        }
        // It is in the list already: add to it
        if (Load32(entry) != kindOfThing)
            continue;
        const uint32_t entryOffset2 = entryNumber << 3;
        const uint32_t oldEntry = entryOffset2 + entries;
        Store32(oldEntry + 4, Signed16(amountPicked) + Load32(oldEntry + 4));
        return isPlayback;
    }
    return isPlayback;
})

// Notes that a player has picked up a grenade, so that the display shows it.
//   In:  r3 user: 0 to 3
//        r4 grenadeTag: the tag of the grenade
// (name unconfirmed)
H3_REPLACE_INT(82472658, chud_note_grenade, {
    const uint32_t user = ctx.r3.u32, grenadeTag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only players at this console have a display
    if (user > 3)
        return user;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // Not in a film
    if (True(isPlayback))
        return isPlayback;
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t grenadeKindCount = Load32(globals + 284);
    // {.., +284 how many kinds of grenades, +288 those, 68 bytes each}
    if (int32_t(grenadeKindCount) <= 0)
        return isPlayback;
    // Which kind of grenade is it?
    for (uint32_t grenadeKind = 0; int32_t(grenadeKind) < int32_t(grenadeKindCount); ++grenadeKind)
    {
        const uint32_t kindOffset = grenadeKind * 68;
        if (grenadeKindCount == 0)
            continue;
        const uint32_t grenadeKinds = Load32(globals + 288);
        const uint32_t kindEntry = grenadeKinds + kindOffset;
        if (kindEntry == 0 || Load32(kindEntry + 48) != grenadeTag)
            continue;
        // Behind the three weapons: one count for each kind
        const uint32_t word = grenadeKind + 7;
        const uint32_t wordOffset = word << 2;
        const uint32_t displayOffset = user * 0x2880;
        const uint32_t display = displayOffset + TlsSlot(ctx, tls::kChudUserData);
        const uint32_t counts = display + 8068;
        Store32(wordOffset + counts, Load32(wordOffset + counts) + 1);
        return isPlayback;
    }
    return isPlayback;
})

// Shows a text with the new task on the display of each player for some time.
//   In:  r3 text: or 0 to take it away
//        f1 seconds
// (name unconfirmed)
H3_REPLACE_INT(82472788, chud_show_objective, {
    constexpr uint32_t kDisplaySize = 0x2880, kMostLetters = 256;
    const double seconds = ctx.f1.f64;
    const uint32_t text = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The first of the four users who plays
    uint32_t user = 0;
    while (user < 4 && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
        ++user;
    if (user == 4)
        return kNone;
    const double half = Real(kHalf);
    // Then each of them
    for (; user != kNone; user = Call(ctx, base, user_next_with_player, user))
    {
        if (text == 0)
        {
            // No text: the message goes away
            Store32(TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + 4364, 0);
            continue;
        }
        // For how many steps of the game it is shown
        const uint32_t stepsPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), display = TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize;
        Store32(display + 4364, ToWhole(Single(ToReal(stepsPerSecond) * seconds + half)));
        // The letters, and the end of the text in case that it was too long
        for (uint32_t index = 0; index < kMostLetters; ++index)
        {
            const uint32_t letter = Load16(text + index * 2);
            Store16(display + 4368 + index * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(display + 4368 + (kMostLetters - 1) * 2, 0);
    }
    return user;
})

// Switches the picture of another camera on the display on or off, for each player.
//   In:  r3 isOn: 1 or 0
H3_REPLACE_INT(824728E0, chud_texture_cam, {
    const uint32_t isOn = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kUsers = 4, kDisplayBytes = 0x2880;
    // The first user who plays
    const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
    uint32_t user = 0;
    while (user < kUsers && Load32(players + user * 4) == kNone)
        ++user;
    if (user == kUsers)
        return kNone;
    // For this user and all others who play
    const uint32_t displays = TlsSlot(ctx, tls::kChudUserData);
    do
    {
        Store8(displays + user * kDisplayBytes + 108, isOn);
        user = Call(ctx, base, user_next_with_player, user);
    } while (user != kNone);
    return user;
})

// Connects the list of the parts of the display of the first user with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82472CF8, chud_widgets_1_connect_memory, {
    constexpr uint32_t kGameStateConnectChudWidgets680 = 0x824712D0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, 680, kGameStateConnectChudWidgets680);
})

// Gives back the part of the memory that a saved game keeps for the list of the parts of the display of the first user.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82472D98, chud_widgets_1_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(680 + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Connects the list of the parts of the display of the second user with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82472DB8, chud_widgets_2_connect_memory, {
    constexpr uint32_t kGameStateConnectChudWidgets684 = 0x824712E8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, 684, kGameStateConnectChudWidgets684);
})

// Gives back the part of the memory that a saved game keeps for the list of the parts of the display of the second user.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82472E60, chud_widgets_2_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(684 + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Connects the list of the parts of the display of the third user with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82472E88, chud_widgets_3_connect_memory, {
    constexpr uint32_t kGameStateConnectChudWidgets688 = 0x82471300;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, 688, kGameStateConnectChudWidgets688);
})
