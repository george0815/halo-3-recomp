// The weapon in front of the eyes, the lines of text that the display shows, notices about guests and saved games, and who may start a
// match.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/page_parts.h"
#include "game/open_sessions.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace questions = h3::native::questions;  // the game's own names of questions with an answer

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(82134408, output_user_get_prompt);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(8228EE88, animation_start_custom);
H3_GAME_FUNCTION(8228F1A8, animations_restart);
H3_GAME_FUNCTION(822FC740, animation_graph_find_keyed_entry);
H3_GAME_FUNCTION(8239D6E0, player_name_choose);
H3_GAME_FUNCTION(823A0A50, connection_quality_get_level);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823A2A88, session_stop_waiting_after_match);
H3_GAME_FUNCTION(823A2B78, session_group_ask_to_start);
H3_GAME_FUNCTION(823B1390, session_choose_lobby_kind);
H3_GAME_FUNCTION(823CD980, session_set_who_may_join);
H3_GAME_FUNCTION(82406DF8, party_ask_to_join);
H3_GAME_FUNCTION(8246B1E0, lobby_open_new);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BE08, lobby_get_user_of_player);
H3_GAME_FUNCTION(8246C2F8, session_has_player);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(82473028, chud_state_memory_make);
H3_GAME_FUNCTION(82473100, chud_shared_state_memory_make);
H3_GAME_FUNCTION(824731F8, first_person_weapons_reset);
H3_GAME_FUNCTION(82474C60, first_person_begin_blending);
H3_GAME_FUNCTION(82474D58, first_person_event);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(82476CA0, first_person_weapon_reset);
H3_GAME_FUNCTION(82476F50, first_person_set_weapon);
H3_GAME_FUNCTION(82477D50, player_display_begin_to_leave);
H3_GAME_FUNCTION(82477E90, view_weapon_pause_animations);
H3_GAME_FUNCTION(82478170, first_person_play_custom_animation);
H3_GAME_FUNCTION(82478448, first_person_weapons_memory_make);
H3_GAME_FUNCTION(82478520, first_person_orientations_memory_make);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(8247AB18, list_of_four_get_place);
H3_GAME_FUNCTION(8247AB80, ui_message_store);
H3_GAME_FUNCTION(8247AEC8, list_clear_lines);
H3_GAME_FUNCTION(8247BCF8, user_choose_player_number);
H3_GAME_FUNCTION(8247BD98, user_set_is_guest);
H3_GAME_FUNCTION(8247C0D0, user_choose_guest_name);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495CF0, objectives_state_allocate);
H3_GAME_FUNCTION(824A2B10, lobby_choose_network);
H3_GAME_FUNCTION(824A2C08, lobby_keep_kind_settings);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(8259FF80, XShowSigninUI);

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
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kEmptyName = 0x82000A74;
    constexpr uint32_t kUnitFrame = 0x8203AAC8;
    constexpr uint32_t kVideoPath = 0x8204E048;
    constexpr uint32_t kEmptyAnimation = 0x8279D7E2;
    constexpr uint32_t kLowestVersion = 0x8279E200;
    constexpr uint32_t kWeaponsMemory = 0x827C1B44;
    constexpr uint32_t kOrientationsMemory = 0x827C1B50;
    constexpr uint32_t kObjectivesMemory = 0x827C1BD4;
    // In the list of who is signed in (see kSignedInPlayers): (byte) they may play online, but not because of their membership
    constexpr uint32_t kPlaysOnFreeDay = 0x82806463;
    constexpr uint32_t kNoticeKind = 0x828975AC;
    constexpr uint32_t kIsNoticeKept = 0x828975C8;
    constexpr uint32_t kIsNoticeAsked = 0x828975C9;
    constexpr uint32_t kRequests = 0x8313E5A8;  // one for each of four users, 2408 bytes
    constexpr uint32_t kHasPaidMembership = 0x8319AFF0;  // (byte) for each user, see user_has_paid_membership

    // What the four players at this console see in front of their eyes: the weapon and the arms. 9,264 bytes for each: {bits, +4 the character ..}
    constexpr uint32_t kViewSize = 9264, kPlaysOwnAnimation = 0x80;

    // Who sees through the eyes of this character? kNone if nobody at this console does
    uint32_t FindUserOfView(const PPCContext& ctx, uint32_t unit)
    {
        const uint32_t views = TlsSlot(ctx, tls::kFirstPersonWeapons);
        for (uint32_t user = 0; user < 4; ++user)
            if (Load32(views + user * kViewSize + 4) == unit)
                return user;
        return kNone;
    }

    constexpr uint32_t kOwnUserSize = 392;   // for each user of this console, see kOwnUsers
    constexpr uint32_t kSignedInAt = 1;      // the state of such a user: signed in to the service
    constexpr uint32_t kGoesOnWithout = 13;  // and this one plays without it

    using h3::native::menu_pages::CopyText;
}

// Gives back the part of the memory that a saved game keeps for the list of the parts of the display of the third user.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82472F30, chud_widgets_3_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(688 + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Takes a piece of the game state for the list of the parts of the fourth user's display, and connects the list with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82472F58, chud_widgets_4_connect_memory, {
    constexpr uint32_t kGameStateConnectChudWidgets692 = 0x82471318, kWidgets4 = 692;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, kWidgets4, kGameStateConnectChudWidgets692);
})

// Gives back the part of the memory that a saved game keeps for the list of the parts of the display of the fourth user.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82473000, chud_widgets_4_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(692 + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Makes the part of the memory that a saved game keeps for the display in front of the four players.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82473028, chud_state_memory_make, {
    constexpr uint32_t kGameStateSetTls220 = 0x82471330;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kChudUserData, kGameStateSetTls220);
})

// Makes the part of the memory that a saved game keeps for the display in front of the four players, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(824730C8, chud_state_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, chud_state_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the display in front of the four players.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(824730E0, chud_state_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kChudUserData + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Makes the part of the memory that a saved game keeps for what the displays of all players share.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82473100, chud_shared_state_memory_make, {
    constexpr uint32_t kGameStateSetTls348 = 0x82471340;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kChudGlobalData, kGameStateSetTls348);
})

// Makes the part of the memory that a saved game keeps for what the displays of all players share, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(824731A0, chud_shared_state_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, chud_shared_state_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for what the displays of all players share.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(824731B8, chud_shared_state_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kChudGlobalData + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Forgets what the four users at this console have in front of their eyes: the weapons, the arms and how they move. Used when a level begins.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(824731F8, first_person_weapons_reset, {
    constexpr uint32_t kUserCount = 4, kHandCount = 2, kHands = 48, kHandSize = 4540;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double zero = Real(kZero);
    for (uint32_t user = 0; user < kUserCount; ++user)
    {
        // {bits, +4 the character, +8 ten numbers of its body's parts, or kNone}
        const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kViewSize;
        Call(ctx, base, memory_fill, view, 0u, kViewSize);
        Store32(view + 4, kNone);
        FillWords(view + 8, kNone, 10);
        // {.., +9200 where it is and which way it is turned, 52 bytes}: at the beginning of the world for now
        Call(ctx, base, memory_copy, view + 9200, kUnitFrame, 52u);
        for (uint32_t i = 0; i < kHandCount; ++i)
        {
            // For each hand: {.., +12 the weapon, .., +44, +96, +220 and +272 four animations, .., +158 (2 bytes) how it moves now, .., +324 the
            // numbers of six animations, ..}. It has no weapon now
            const uint32_t hand = view + kHands + i * kHandSize;
            FillWords(hand + 4, kNone, 10);
            for (uint32_t at : { 4524, 4528, 4468, 164 })
                Store32(hand + at, kNone);
            // No animation runs, and none waits
            Call(ctx, base, animation_state_record_clear, hand + 44);
            Call(ctx, base, animation_state_record_clear, hand + 96);
            Store16(hand + 172, 0);
            Store16(hand + 174, 0);
            Store32(hand + 168, kNone);
            StoreFloat(hand + 148, zero);
            StoreFloat(hand + 152, zero);
            Store16(hand + 158, 0);
            // No sounds and no effects belong to it
            for (uint32_t at : { 176, 188, 180, 184, 160, 192, 196, 200, 204 })
                Store32(hand + at, kNone);
            Call(ctx, base, animation_state_record_clear, hand + 220);
            Call(ctx, base, animation_state_record_clear, hand + 272);
            for (uint32_t at = 324; at <= 334; at += 2)
                Store16(hand + at, kNone);
            Store32(hand + 4532, kNone);
        }
        // Nothing moves, and no other weapon is asked for
        StoreFloat(view + 9128, zero);
        StoreFloat(view + 9132, zero);
        Store16(view + 9138, 0);
        Store16(view + 9136, 1);
        Store32(view + 9252, kNone);
        Store32(view + 9256, kNone);
        Store16(view + 9260, kNone);
        Store16(view + 9262, kNone);
        // What these numbers mean isn't known. (+9142 is the +9140 from before)
        Store16(view + 9142, Load16(view + 9140));
        Store16(view + 9144, 0);
        Store16(view + 9146, 0);
        Store8(view + 9149, 0);
        Store8(view + 9149, 3);
        Store16(view + 9140, Load16(kEmptyAnimation));
    }
    return ctx.r3.u32;
})

// Tells the weapon in front of the eyes that something has happened, for one hand.
//   In:  r3 event
//        r4 user
// (name unconfirmed)
H3_REPLACE_INT(82473768, first_person_event_for_first, {
    const uint32_t event = ctx.r3.u32, user = ctx.r4.u32;
    return Call(ctx, base, first_person_event, user, event, 1u);
})

// Tells whether the arms of a character play an animation of their own in front of the eyes.
//   In:  r3 unit
//   Out: r3 = 1 if so
H3_REPLACE_INT(82477C88, unit_is_playing_custom_first_person_animation, {
    const uint32_t unit = ctx.r3.u32;
    if (unit == kNone)
        return 0;
    uint32_t userUnit = TlsSlot(ctx, tls::kFirstPersonWeapons) + 4;
    // Which user sees through the eyes of this character?
    for (uint32_t user = 0; user < 4; ++user)
    {
        if (Load32(userUnit) == unit)
            return (Load32(user * 9264 + TlsSlot(ctx, tls::kFirstPersonWeapons)) >> 7) & 1;
        userUnit = userUnit + 9264;
    }
    return 0;
})

// Ends an animation of its own that the arms of a character play in front of the eyes.
//   In:  r3 unit
H3_REPLACE_INT(82477CE8, unit_stop_first_person_custom_animation, {
    const uint32_t unit = ctx.r3.u32;
    // Only if somebody at this console sees through its eyes
    const uint32_t user = unit != kNone ? FindUserOfView(ctx, unit) : kNone;
    if (user == kNone)
        return unit;
    // The bit off, and let the weapon go on at once
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kViewSize;
    Store32(view, Load32(view) & ~kPlaysOwnAnimation);
    return Call(ctx, base, view_weapon_pause_animations, user, 0u);
})

// Lets the arms of a character play an animation of their own in front of the eyes.
//   In:  r3 unit
//        r4 graphTag: where the animation is
//        r5 animationName
//        r6 isSmooth: 1 if the weapon goes away first
//   Out: r3 = 1 if it plays
H3_REPLACE_INT(82478078, unit_start_first_person_custom_animation, {
    const uint32_t unit = ctx.r3.u32, graphTag = ctx.r4.u32, animationName = ctx.r5.u32, isSmooth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kGraph = 9252, kAnimation = 9260;
    const uint32_t user = FindUserOfView(ctx, unit);
    if (user == kNone)
        return 0;
    // Is there such an animation?
    const uint32_t definition = TagData(graphTag), found = frame.Address(0);
    if (definition == 0)
        return 0;
    Call(ctx, base, animation_graph_find_keyed_entry, found, definition, animationName);
    if (Short(found + 2) < 0)
        return 0;
    // Note what is to be played
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kViewSize, bits = Load32(view);
    Store32(view + kGraph, graphTag);
    Store32(view + kAnimation, Load32(found));
    Store32(view, bits | kPlaysOwnAnimation);
    // If it shall look smooth, the weapon goes away first, and the animation begins after that
    if (True(isSmooth) && True(Call(ctx, base, player_display_begin_to_leave, user, 0u)))
        return 1;
    return Call(ctx, base, first_person_play_custom_animation, user);
})

// Begins the animation of its own that was chosen for the arms in front of the eyes.
//   In:  r3 user
//   Out: r3 = 1 if it plays
// (name unconfirmed)
H3_REPLACE_INT(82478170, first_person_play_custom_animation, {
    constexpr uint32_t k0_26666668 = 0x8202AEE0;
    const uint32_t user = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    if (user > 3)
        return 0;
    const uint32_t userOffset = user * 9264;
    const uint32_t userEntry = userOffset + TlsSlot(ctx, tls::kFirstPersonWeapons);
    // An animation is chosen
    if ((Load32(userEntry) & 0x80) != 0)
    {
        // One hand after the other: loads the arms with the animations of the other graph
        for (uint32_t handNumber = 0; handNumber < 2; ++handNumber)
        {
            const uint32_t hand = userEntry + 52 + handNumber * 4540;
            Call(ctx, base, first_person_weapon_reset, user, handNumber);
            Copy(frame.Address(0), hand, 40);
            const uint32_t graphTag = Load32(userEntry + 9252);
            Store32(frame.Address(16), kNone);
            Store32(frame.Address(20), graphTag);
            Call(ctx, base, first_person_set_weapon, user, handNumber, frame.Address(0), 1u);
        }
        const uint32_t animationNumber = Load32(userEntry + 216);
        const uint32_t animationState = animationNumber + 1;
        uint32_t isPlaying = (animationState != 0 ? 1u : 0u);
        // Plays it, and hides the weapon softly
        if (animationState != 0)
        {
            const uint32_t animationResult = Call(ctx, base, animation_start_custom, userEntry + 92, Load32(userEntry + 9260), 1u);
            ctx.f1.f64 = Real(k0_26666668);
            Call(ctx, base, first_person_begin_blending, user, 0u);
            isPlaying = animationResult;
        }
        if (True(isPlaying))
            return isPlaying;
        Store32(userOffset + TlsSlot(ctx, tls::kFirstPersonWeapons), Load32(userOffset + TlsSlot(ctx, tls::kFirstPersonWeapons)) & 0xFFFFFF7F);
        Call(ctx, base, view_weapon_pause_animations, user, 0u);
        return isPlaying;
    }
    uint32_t animations = userEntry + 92;
    uint32_t handsLeft = 2;
    // None is chosen: goes on with the usual ones
    do
    {
        Call(ctx, base, animations_restart, animations);
        animations = animations + 4540;
        handsLeft = handsLeft - 1;
    } while (handsLeft != 0);
    return 1;
})

// Makes the part of the memory that a saved game keeps for the weapons in front of the eyes.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82478448, first_person_weapons_memory_make, {
    constexpr uint32_t kGameStateSetFpWeapons = 0x824731D8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kFirstPersonWeapons, kGameStateSetFpWeapons);
})

// Makes the part of the memory that a saved game keeps for the weapons in front of the eyes, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(824784E8, first_person_weapons_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, first_person_weapons_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the weapons in front of the eyes.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82478500, first_person_weapons_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kFirstPersonWeapons + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Takes a piece of the game state for how the bones of the arms in front of the eyes are turned.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82478520, first_person_orientations_memory_make, {
    constexpr uint32_t kGameStateSetFpOrientations = 0x824731E8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kFirstPersonBones, kGameStateSetFpOrientations, alignment);
})

// Makes the part of the memory that a saved game keeps for how the bones of the arms in front of the eyes are turned, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(824785C0, first_person_orientations_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, first_person_orientations_memory_make, part, kind, kPlace, size, 0u);
})

// Gives back the part of the memory that a saved game keeps for how the bones of the arms in front of the eyes are turned.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(824785D8, first_person_orientations_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kFirstPersonBones + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Stops the requests that still run for each user when the network goes away.
// (name unconfirmed)
H3_REPLACE_INT(824785F8, user_requests_stop, {
    GuestFrame frame(ctx, base, 32);
    uint32_t request = kRequests;
    // One user after the other
    do
    {
        Call(ctx, base, system_task_cancel, request);
        request = request + 2408;
    } while (request < 0x831401E0u);
    return ctx.r3.u32;
})

// Does what the player has chosen in a message about signing in or about guests.
//   In:  r3 event: what was chosen: {.., +16 the user, .., +24 which answer, from 0, +28 which question}
//   Out: r3 = 1 if the message belongs here
// (name unconfirmed)
H3_REPLACE_INT(82478C48, guest_notice_handle_answer, {
    constexpr uint32_t kUserSize = 2512, kAnswer = 24, kQuestion = 28, kSeats = 4, kOnlyHere = 4;
    constexpr uint32_t kSignInUsual = 0x80000, kSignInForService = 0x80002;  // what the window for signing in offers
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t question = Load32(event + kQuestion), answer = Load32(event + kAnswer);
    const auto User = [&] { return kConsoleUsers + Load32(event + 16) * kUserSize; };
    // The system's own window. The message stays noted until it is known whether somebody has signed in
    const auto ShowSignIn = [&](uint32_t offers) {
        Call(ctx, base, XShowSigninUI, kSeats, offers);
        Store8(kIsNoticeAsked, 1);
    };
    bool isDecided = false;  // those who wait for this answer go on now
    uint32_t newState = 0;
    switch (question)
    {
    case questions::kNotSignedInBringUpGuide:
        // Yes, or no
        if (answer == 0)
            ShowSignIn(kSignInUsual);
        else
            isDecided = Load8(kIsNoticeKept) == 0;
        break;
    case questions::kNotSignedInBringUpGuideOrUseTemporaryAccount:
        // Sign in, play without an account, or not at all
        if (answer == 0)
            ShowSignIn(kSignInUsual);
        else if (answer == 1)
        {
            const uint32_t state = kOwnUsers + Signed16(Call(ctx, base, user_choose_player_number, User())) * kOwnUserSize;
            if (Load32(state) != kSignedInAt)
                Store32(state, kGoesOnWithout);
        }
        else
            isDecided = Load8(kIsNoticeKept) == 0;
        break;
    case questions::kConfirmTheUseOfATemporaryAccount:
        if (answer == 0)
            Call(ctx, base, user_set_is_guest, User(), 1u);
        isDecided = true;
        break;
    case questions::kSignInFailedOnlinePermissions1Player:
    case questions::kSignInFailedOnlinePermissions1Player + 1:
    case questions::kSignInFailedOnlinePermissions1Player + 2:
    case questions::kSignInFailedOnlinePermissions1Player + 3:
        // An account without the right to play online: go on only on this console, or sign in with another one
        if (answer == 1)
        {
            Call(ctx, base, lobby_set_network_kind, kOnlyHere);
            newState = kSignedInAt;
            isDecided = true;
        }
        else
            ShowSignIn(kSignInForService);
        break;
    default:
        // Another message, which doesn't belong here
        return 0;
    }
    if (isDecided)
    {
        const uint32_t waitingState = Load32(kNoticeKind);
        for (uint32_t user = 0; user < 4; ++user)
            if (const uint32_t state = kOwnUsers + user * kOwnUserSize; Load32(state) == waitingState && Load32(state) != kSignedInAt)
                Store32(state, newState);
    }
    // The message is done
    Store32(kNoticeNumber, kNone);
    Store32(kNoticeKind, 0);
    Store32(kNoticeUser, kNone);
    Store8(kIsNoticeKept, 0);
    return 1;
})

// Tells how good the connection of a user is, for the report about a match.
//   In:  r3 user: which user
//   Out: r3 = the level, from 1 up; -1 if nothing was measured
// (name unconfirmed)
H3_REPLACE_INT(82479060, report_get_number_for_user, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kConnections = 0x10438, kConnectionSize = 16;  // in the data of the match: what was measured for each
    const uint32_t level = frame.Address(0), measured = TlsSlot(ctx, tls::kGameEngineGlobals) + kConnections + user * kConnectionSize;
    Store32(level, kNone);
    // Ask for the level
    if (!True(Call(ctx, base, connection_quality_get_level, user, measured, level)))
        return kNone;
    return Load32(level);
})

// Goes to the lobby of one kind. If this console is in no group yet, it makes one of its own first.
//   In:  r3 kind: 0 campaign, 1 matchmaking, 2 own games, 3 level editor, 4 films
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824790C8, lobby_open_of_kind, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = ctx.r3.u32;
    constexpr uint32_t kOffline = 0, kOnline = 2;  // where a new group can be found
    constexpr uint32_t kMayUseIt = 89;             // in an own user (byte): their account may use the service
    bool isNew = false;
    if (!True(Call(ctx, base, session_is_active)))
    {
        // Online only if everybody here who is signed in may use the service
        bool canAllUseIt = true;
        for (uint32_t user = 0; user < 4 && canAllUseIt; ++user)
        {
            const uint32_t own = kOwnUsers + user * kOwnUserSize;
            canAllUseIt = Load32(own) != kSignedInAt || Load8(own + kMayUseIt) != 0;
        }
        const bool isOnline = canAllUseIt && True(Call(ctx, base, console_is_online));
        const uint32_t isMade = Call(ctx, base, lobby_open_new, isOnline ? kOnline : kOffline);
        if (!True(isMade))
            return isMade;
        isNew = true;
    }
    // Now the kind, with the settings that it had the last time
    bool isOpen = false;
    if (True(Call(ctx, base, session_choose_lobby_kind, kind)))
    {
        Call(ctx, base, lobby_keep_kind_settings, kLobbyChoices, kind);
        if (True(Call(ctx, base, session_is_active)))
        {
            Call(ctx, base, lobby_choose_network, kind, isNew ? 1u : 0u);
            isOpen = true;
        }
    }
    Store8(kLobbyMatchSettingsUsed, 0);
    return isOpen ? 1 : 0;
})

// Gives the user of the only player in the lobby.
//   In:  nothing
//   Out: r3 = the user, or -1 if there are more or none
// (name unconfirmed)
H3_REPLACE_INT(824791E0, lobby_get_only_user, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kMostPlayers = 16;
    if (Call(ctx, base, session_get_player_count) != 1)
        return kNone;
    // Which of the sixteen places is taken?
    for (uint32_t player = 0; player < kMostPlayers; ++player)
        if (True(Call(ctx, base, session_has_player, player)) && Call(ctx, base, lobby_get_user_of_player, player) != kNone)
            return Call(ctx, base, lobby_get_user_of_player, player);
    return kNone;
})

// Tells whether a file of a certain version can be read.
//   In:  r3 kindOfVersion: must be 5
//        r4 version
//        r5 oldestReader
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82479260, version_is_known, {
    const uint32_t kindOfVersion = ctx.r3.u32, version = ctx.r4.u32, oldestReader = ctx.r5.u32;
    const uint32_t isNewEnough = (kindOfVersion - 5) != 0 || int32_t(version) < int32_t(Load32(kLowestVersion)) ? 0u : 1u;
    return !True(isNewEnough) || int32_t(oldestReader) > 11855 ? 0 : 1;
})

// Lets the group begin the next match, if this console is the host.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824792B0, lobby_ask_to_start, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isHost = Call(ctx, base, network_session_is_host);
    if (!True(isHost))
        return 0;
    const uint32_t isStarted = Call(ctx, base, session_group_ask_to_start);
    if (True(isStarted))
        return 1;
    return 0;
})

// Gives how many players are in the lobby now.
//   In:  nothing
//   Out: r3 = how many; 1 if there is no session
// (name unconfirmed)
H3_REPLACE_INT(824796B0, lobby_count_all_players, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t playerCount = frame.Address(16);
    // (Two of the values that nobody wants here go on the stack)
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    return True(Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, playerCount)) ? Load32(playerCount) : 1;
})

// Opens the lobby for others, or closes it.
//   In:  r3 isClosed (byte): 1 if nobody else may join
//   Out: r3 = 1 if there is a lobby
// (name unconfirmed)
H3_REPLACE_INT(82479710, lobby_set_who_may_join, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isClosed = ctx.r3.u32;
    const uint32_t session = h3::native::game::open_sessions::OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // The other three parts of the setting stay as they are
    Call(ctx, base, session_set_who_may_join, session, kNone, kNone, uint8_t(isClosed) != 0 ? 1u : 0u, kNone);
    return 1;
})

// Does what the player has chosen in a message about joining another game.
//   In:  r3 event: {.., +24 which answer, +28 which question it was}
//   Out: r3 = 1 if the question belongs here
// (name unconfirmed)
H3_REPLACE_INT(82479B58, join_notice_handle_answer, {
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t message = Load32(event + 28);
    const uint32_t messageNumber = message - questions::kJoinPartyFromPartyLeader;
    // Not one of these messages
    if (messageNumber > 54)
        return 0;
    if (message == questions::kJoinPartyFromPartyLeader || message == questions::kJoinPartyFromPartyLeaderInCampaign
        || message == questions::kJoinPartyFromPartyLeaderInTheater)
    {
        const uint32_t answer = Load32(event + 24);
        // Alone or with the whole group
        if (answer < 1)
        {
            Call(ctx, base, party_ask_to_join, 0u, uint32_t(Load8(kAskedKind)), 1u, Load32(kAskedClass), kAskedNumber, kAskedKey,
                kAskedAddress);
        }
        else if (answer == 1)
        {
            Call(ctx, base, party_ask_to_join, 1u, uint32_t(Load8(kAskedKind)), 1u, Load32(kAskedClass), kAskedNumber, kAskedKey,
                kAskedAddress);
        }
        return 1;
    }
    if (message != questions::kJoinPartyFromPartyMember && message != questions::kJoinPartyFromPartyMemberInCampaign
        && message != questions::kJoinPartyFromPartyLeaderInMatch && message != questions::kJoinPartyFromPartyMemberInMatch
        && message != questions::kJoinPartyFromPartyLeaderInMatchLoseSkill && message != questions::kJoinPartyFromPartyMemberInMatchLoseSkill
        && message != questions::kJoinPartyFromPartyLeaderInMatchLoseSkillAndXp
        && message != questions::kJoinPartyFromPartyMemberInMatchLoseSkillAndXp && message != questions::kJoinPartyFromPartyLeaderInMatchLoseXp
        && message != questions::kJoinPartyFromPartyMemberInMatchLoseXp && message != questions::kJoinPartyFromPartyMemberInTheater
        && message != questions::kJoinPartyWhileInLocalGame && message != questions::kJoinPartyWhileInLocalCampaign
        && message != questions::kJoinPartyWhileInLocalTheater)
        return 0;
    // Goes on although something isn't right
    if (Load32(event + 24) != 0)
        return 1;
    const uint32_t menuState = Call(ctx, base, session_get_menu_state);
    if (menuState == 1)
        Call(ctx, base, session_stop_waiting_after_match);
    Call(ctx, base, party_ask_to_join, 1u, uint32_t(Load8(kAskedKind)), 1u, Load32(kAskedClass), kAskedNumber, kAskedKey,
        kAskedAddress);
    return 1;
})

// Tells the player that they were thrown out of a session, and closes it.
//   In:  r3 session: only given back
//        r4 why: 0 the host has done it, 4 the others wanted it
// (name unconfirmed)
H3_REPLACE_INT(82479CE8, session_tell_thrown_out, {
    const uint32_t session = ctx.r3.u32, why = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The others wanted it
    if (why != 0)
    {
        if (why != 4)
            return session;
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBootedFromSession, 0u, 0u, 255u, 0u, 1u);
        return Call(ctx, base, network_request_leaving, 0u);
    }
    // The host has done it
    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBootedFromGame, 0u, 0u, 255u, 0u, 1u);
    return Call(ctx, base, network_request_leaving, 0u);
})

// Shows a message that begins with the name of a player.
//   In:  r3 player: +8 the name
//        r4 textNumber
// (name unconfirmed)
H3_REPLACE_INT(82479D50, player_message_show_with_name, {
    const uint32_t player = ctx.r3.u32, textNumber = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4128);
    Store16(frame.Address(2048), 0);
    Store16(frame.Address(0), 0);
    // First the name, then the text behind it
    Call(ctx, base, wchar_string_copy_1024, frame.Address(0), player + 8);
    Call(ctx, base, string_id_get_text, textNumber, frame.Address(2048));
    Call(ctx, base, wide_text_append, frame.Address(0), frame.Address(2048), 1024u);
    Store16(frame.Address(2046), 0);
    return Call(ctx, base, player_message_show, kPlayerMessages, textNumber, 0u, frame.Address(0), 255u, 0u, 0u);
})

// Shows a line of text about something that a player has picked up.
//   In:  r3 user
//        r4 thing
//        r5 kindOfLine
// (name unconfirmed)
H3_REPLACE_INT(8247A720, chud_show_pickup_text, {
    const uint32_t user = ctx.r3.u32, thing = ctx.r4.u32, kindOfLine = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    if (user > 3)
        return user;
    // The text for the thing
    Store16(frame.Address(0), 0);
    Call(ctx, base, output_user_get_prompt, user, thing, frame.Address(0));
    // Into the lines of this user's display
    const uint32_t displayOffset = user * 0x2880;
    const uint32_t display = displayOffset + TlsSlot(ctx, tls::kChudUserData);
    const uint32_t lines = display + 8112;
    Call(ctx, base, ui_message_store, lines, frame.Address(0), kindOfLine);
    return lines;
})

// Shows a line on the display of each player at this console, when the next part of a campaign level begins to load ("Loading...") and when that
// is done.
//   In:  r3 (byte) 1 when it begins, 0 when it is done
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A860, chud_show_saving_text, {
    constexpr uint32_t kCampaign = 1, kUserCount = 4, kPlayerOfUser = 184, kDisplaySize = 0x2880, kLines = 8112, kLineKind = 3;
    constexpr uint32_t kLoadingBegins = 699, kLoadingIsDone = 700;  // names of texts: hud_loading_begin, hud_loading_end
    const uint32_t isBeginning = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign)
        return isBeginning;
    // The first user who plays
    const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + kPlayerOfUser;
    uint32_t user = 0;
    while (user < kUserCount && Load32(players + user * 4) == kNone)
        ++user;
    if (user == kUserCount)
        return isBeginning;
    // And all others
    for (; user != kNone; user = Call(ctx, base, user_next_with_player, user))
    {
        if (int32_t(user) < 0 || int32_t(user) >= int32_t(kUserCount))
            continue;
        // The new line takes the place of all older ones
        const uint32_t text = frame.Address(0);
        const auto Lines = [&] { return TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kLines; };
        Call(ctx, base, list_clear_lines, Lines());
        Store16(text, 0);
        Call(ctx, base, output_user_get_prompt, user, uint8_t(isBeginning) != 0 ? kLoadingBegins : kLoadingIsDone, text);
        Call(ctx, base, ui_message_store, Lines(), text, kLineKind);
    }
    return kNone;
})

// Notes for the display that a player has earned a medal, so that its picture is shown for a while.
//   In:  r3 list: the last four messages and medals, 36 bytes each: {(byte) 1 = in use, +4 which medal, +8 since when, .., +16 (byte) 0 for a
//          medal, .., +20 and +24 two numbers for its movement}
//        r4 look: which look the display has, such as that of a Spartan or of an Elite
//        r5 medal: the name of the medal
//   Out: r3 = its place in the list, or a leftover
// (name unconfirmed)
H3_REPLACE_INT(8247ACD0, chud_note_medal, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = ctx.r3.u32, look = ctx.r4.u32, medal = ctx.r5.u32;
    constexpr uint32_t kLookSize = 520, kMedalPictures = 376, kMedalCount = 380, kMedalNames = 384, kEntrySize = 36;
    // Does this look have pictures of medals, and one of this medal?
    const uint32_t settings = Load32(Load32(kDisplaySettings) + 4) + look * kLookSize;
    bool isKnown = false;
    if (Load32(settings + kMedalPictures) != kNone)
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(settings + kMedalCount)) && !isKnown; ++i)
            isKnown = Load32(Load32(settings + kMedalNames) + i * 4) == medal;
    if (!isKnown)
        return list;
    // Take a free entry, or the oldest one
    const uint32_t place = Call(ctx, base, list_of_four_get_place, list), entry = list + place * kEntrySize;
    const double zero = Real(kZero);
    Store8(entry, 1);
    Store32(entry + 4, medal);
    Store8(entry + 16, 0);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    StoreFloat(entry + 20, zero);
    StoreFloat(entry + 24, zero);
    Store32(entry + 8, now);
    return place;
})

// Makes the path of a video, such as "d:\bink\intro_60.bik".
//   In:  r3 which: 0 to 2 the ones for the menu, 3 the intro, 4 the credits; r4 path: goes here
// (name unconfirmed)
H3_REPLACE_INT(8247B9A8, video_get_path, {
    constexpr uint32_t kNames[] = { 0x8204E024, 0x8204E030, 0x8204E03C, 0x8204E014, 0x8204E01C };  // "attract_1" to "attract_3", "intro", "credits"
    constexpr uint32_t kPicturesPerSecond = 60;
    const uint32_t which = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, text_print_256, path, kVideoPath, kNames[which], kPicturesPerSecond);
    return 1;
})

// Finds the first user of this console who is signed in.
//   Out: r3 = the user, or -1
H3_REPLACE_INT(8247BA48, user_find_signed_in, {
    GuestFrame frame(ctx, base, 32);
    uint32_t user = 0;
    // One user after the other
    do
    {
        const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, user * 2512 + kConsoleUsers);
        if (True(isSignedIn))
            return user;
        user = NextUser(user);
    } while (user != kNone);
    return user;
})

// Finds the first user of this console who is signed in and isn't only a guest of another account. Only such a user can keep films.
//   In:  nothing
//   Out: r3 = the user, or -1
// (name unconfirmed)
H3_REPLACE_INT(8247BAB8, user_find_who_may_keep_films, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUserSize = 2512, kAccountSize = 392;
    // The first bits of an account's number: whether it is one of the service, and which guest of it
    constexpr uint32_t kOnlineMask = 0xF, kIsOnline = 9, kGuestNumber = 0xC0;
    uint32_t user = 0;
    do
    {
        if (True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * kUserSize)))
        {
            // Is it a guest?
            const uint32_t account = SignedShort(kUserPlayer + user * kUserSize);
            const uint32_t number = account < 4 ? Load16(kOwnUserAccounts + account * kAccountSize) : 0;
            if ((number & kOnlineMask) != kIsOnline || (number & kGuestNumber) == 0)
                return user;
        }
        user = NextUser(user);
    } while (user != kNone);
    return user;
})

// Makes a user a guest of this console, with a name that the game chooses, or takes that back.
//   In:  r3 the user: {(2 bytes) bits, .., +2448 the name for a guest, 32 bytes}
//        r4 isGuest (byte): 1 or 0
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247BD98, user_set_is_guest, {
    const uint32_t user = ctx.r3.u32, isGuest = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsGuest = 4, kGuestName = 2448;
    if (True(isGuest))
    {
        // A name that nobody here has yet
        const uint32_t leftover = Call(ctx, base, user_choose_guest_name, user);
        Store16(user, Load16(user) | kIsGuest);
        return leftover;
    }
    // Forget the name
    for (uint32_t i = 0; i < 32; i += 8)
        Store64(user + kGuestName + i, 0);
    Store16(user, Load16(user) & ~kIsGuest);
    return user;
})

// Tells whether a user has paid for their membership at the online service ("Gold"). It is asked before the page with the files that a player
// shares. Somebody can also play online without one, on some free days; that doesn't count here.
//   In:  r3 the user {.., +2 (short) the controller, ..}, 2512 bytes each, see kConsoleUsers
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8247BE10, user_has_paid_membership, {
    constexpr uint32_t kUserSize = 2512, kSignedInSize = 72;
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (const uint32_t controller = SignedShort(user + 2); int32_t(controller) < 0 || int32_t(controller) >= 4)
        return 0;
    // While the console shows its own menu, the last answer counts
    const uint32_t number = uint32_t(int32_t(user - kConsoleUsers) / int32_t(kUserSize)), lastAnswer = kHasPaidMembership + number;
    if (Load8(kGuideIsOpen) != 0)
        return uint32_t(Load8(lastAnswer));
    // Can they play online, although it isn't one of the free days? A guest of somebody who has paid doesn't count either
    const uint32_t signedIn = number * kSignedInSize;
    const bool hasPaid = True(Call(ctx, base, user_account_can_go_online, user)) && Load8(kSignedInIsOnline + signedIn) != 0
        && !True(Call(ctx, base, user_is_online_guest, user)) && Load8(kPlaysOnFreeDay + signedIn) == 0;
    Store8(lastAnswer, hasPaid ? 1 : 0);
    return hasPaid ? 1 : 0;
})

// Gives a guest a name that nobody else at this console has: one of the game's names for players, chosen by chance.
//   In:  r3 the user; the name goes to +2448
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247C0D0, user_choose_guest_name, {
    constexpr uint32_t kMostTries = 20, kUserCount = 4, kUserSize = 2512, kName = 2448, kNameLetters = 16;
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t name = frame.Address(0), ownName = user + kName;
    // Begin with an empty name
    Store16(name, Load16(kEmptyName));
    Call(ctx, base, memory_fill, name + 2, 0u, kNameLetters * 2 - 2);
    uint32_t result = 0;
    bool isFree = false;
    for (uint32_t i = 0; i < kMostTries && !isFree; ++i)
    {
        result = Call(ctx, base, player_name_choose, name);
        if (!True(result))
            continue;
        // Has another user the same one? Then try it again
        isFree = true;
        for (uint32_t other = 0; other < kUserCount && isFree; ++other)
        {
            result = Call(ctx, base, game_wcsncmp, name, kUserName + other * kUserSize, kNameLetters);
            isFree = result != 0;
        }
    }
    // After 20 tries the last name is taken in any case, even if somebody else has it too
    SetToZero(ownName, kNameLetters * 2);
    CopyText(ownName, name, kNameLetters);
    return result;
})

// Gets the memory for the weapons in front of the eyes, the bones of the arms, and the tasks of the campaign.
H3_REPLACE_INT(8247C298, first_person_weapons_initialize, {
    constexpr uint32_t kTextFpWeapons = 0x8204DFD8, kTextFpOrientations = 0x8204DFE4, kTextCampaignObjectives = 0x8204FD64;
    GuestFrame frame(ctx, base, 16);
    // Each part gets its memory, and then the thread's list gets its place
    const uint32_t weapons = Call(ctx, base, first_person_weapons_memory_make, kWeaponsMemory, kTextFpWeapons, 0u, 0x90C0u);
    Store32(Load32(ctx.r13.u32) + tls::kFirstPersonWeapons, weapons);
    const uint32_t orientations = Call(ctx, base, first_person_orientations_memory_make, kOrientationsMemory, kTextFpOrientations, 0u,
        0x8000u, 4u);
    Store32(Load32(ctx.r13.u32) + tls::kFirstPersonBones, orientations);
    const uint32_t objectives = Call(ctx, base, objectives_state_allocate, kObjectivesMemory, kTextCampaignObjectives, 0u, 20u);
    Store32(Load32(ctx.r13.u32) + tls::kCampaignObjectives, objectives);
    return objectives;
})

// Sets back the weapons in front of the eyes and the tasks of the campaign for a new map.
H3_REPLACE_INT(8247C348, first_person_weapons_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = Call(ctx, base, first_person_weapons_reset);
    // Empty this part
    SetToZero(TlsSlot(ctx, tls::kCampaignObjectives), 10);
    // Empty this part
    SetToZero(TlsSlot(ctx, tls::kCampaignObjectives) + 10, 10);
    return last;
})

// Takes the weapons in front of the eyes away when a map ends.
H3_REPLACE_INT(8247C3B0, first_person_weapons_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 16);
    // One user after the other
    for (uint32_t user = 0; user < 4; ++user)
        Call(ctx, base, first_person_set_body, user, kNone, 1u);
    return ctx.r3.u32;
})
