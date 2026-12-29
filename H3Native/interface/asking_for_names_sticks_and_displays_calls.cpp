// Asking for the name of a film, a map or rules before they are saved, who may play online, moving through menus with a stick, and how the
// display of a player begins.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__XNotifyPositionUI);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A348, controller_get_player_number);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208D880, controller_has_profile);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821984D8, storage_open);
H3_GAME_FUNCTION(821A9C70, render_draw_black_frame);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEB10, saved_thing_set_name);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(821E1450, film_file_test);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(82243AD8, built_in_rules_count);
H3_GAME_FUNCTION(82243C38, built_in_rules_get);
H3_GAME_FUNCTION(822659A8, record_set_wide_name);
H3_GAME_FUNCTION(82265A38, record_set_description);
H3_GAME_FUNCTION(82281BE8, text16_copy_16);
H3_GAME_FUNCTION(82281D38, text16_copy_128);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B1298, session_choose_map);
H3_GAME_FUNCTION(823B1480, session_choose_map_variant);
H3_GAME_FUNCTION(823B15A0, session_choose_rules);
H3_GAME_FUNCTION(823B1740, session_set_film);
H3_GAME_FUNCTION(823B2D08, own_report_set);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823C0F48, controller_get_network_value);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(82448640, device_give_to_other_thread);
H3_GAME_FUNCTION(8246F9B8, user_describe);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82471900, range_set_from_duration);
H3_GAME_FUNCTION(8247AEC8, list_clear_lines);
H3_GAME_FUNCTION(8247BA48, user_find_signed_in);
H3_GAME_FUNCTION(8247EC30, menus_take_button);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E540, Sleep);
H3_GAME_FUNCTION(8259FFD0, XShowDirtyDiscErrorUI);
PPC_EXTERN_FUNC(sub_825A80C8);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kEmpty = 0x82000A74;                          // a text without letters
    constexpr uint32_t kUserSize = 2512;
    constexpr uint32_t kSlotSize = 392;
    constexpr uint32_t kTextLength = 128;

    // Reads one of the game's texts in the player's language
    bool ReadText(PPCContext& ctx, uint8_t* base, uint32_t number, uint32_t to)
    {
        Store16(to, 0);
        const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
        if (globals == 0 || Load32(globals + 28) == kNone)
            return false;
        return True(Call(ctx, base, text_list_read, Load32(globals + 28), number, to));
    }

    // The next number of a simple series that looks random
    uint32_t NextOf(uint32_t number) { return number * 0x0019660D + 0x3C6EF35F; }

    bool IsEditing(PPCContext& ctx)
    {
        const uint32_t editor = TlsSlot(ctx, tls::kCinematics);
        return editor != 0 && Load8(editor + 5) != 0;
    }
    enum : uint32_t { kIsGuest = 4, kIsOnline = 32, kIsPaying = 64 };  // bits of a player at this console
}

// Gives the game up because something from the disc can't be read: the console shows its message about a dirty disc, and there is no way
// back from it. Only the main thread can do that. Thread 2, and any thread before the game runs, asks for it and waits forever.
//   In:  nothing
//   Out: doesn't come back
// (name unconfirmed)
H3_REPLACE_INT(8246B000, game_stop_for_bad_disc, {
    constexpr uint32_t kWantsExit = 0x828C484F, kOtherThread = 2;
    constexpr uint32_t kForever = 0xFFFFFFFF;
    GuestFrame frame(ctx, base, 16);
    // Thread 2 (and any before the game runs) only says that the game has to end, and waits for that
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kOtherThread)
    {
        if (Load32(kDeviceThread) == TlsSlot(ctx, tls::kThreadIndex))
            Call(ctx, base, device_give_to_other_thread);
        Store8(kWantsExit, 1);
        for (;;)
            Call(ctx, base, Sleep, kForever);
    }
    // Nothing may be drawn any more, so take the graphics chip away from whoever uses it. The last picture is black
    Call(ctx, base, storage_open, 1u);
    if (Load32(kDevice) != 0)
    {
        Call(ctx, base, graphics_chip_take);
        if (Load8(kDrawingHasEnded) == 0)
            Call(ctx, base, render_draw_black_frame);
        Call(ctx, base, sub_825A80C8, Load32(kDevice));
    }
    // The console shows the message to the first user who is signed in
    const uint32_t next = Call(ctx, base, user_find_signed_in);
    return Call(ctx, base, XShowDirtyDiscErrorUI, next == kNone ? 0u : next);
})

// What the console is doing in the network, as the menus see it.
//   In:  nothing
//   Out: r3 = 0 nothing, 1 it looks for a match, 2 it is in the lobby, 3 in a game, 4 the match is over
// (name unconfirmed)
H3_REPLACE_INT(8246CB28, session_get_menu_state, {
    if (Load8(kNetworkIsReady) == 0)
        return 0;
    // The life cycle knows 17 states; the menus only need these groups
    switch (Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0)
    {
    case 1: case 2: return 2;
    case 3: case 4: case 15: case 16: return 3;
    case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: return 1;
    case 17: return 4;
    default: return 0;
    }
})

// Chooses a changed map for the lobby. What the player has typed as its name and description is shown to others, so the console checks the
// words first; until the answer is there, the map is called "verifying".
//   In:  r3 map: the map's description: {.., +8 name, +40 text, .., +256 on which level it is, ..}
//        r4 (byte) asks: 1 = the words must be checked first
//   Out: r3 = 1 if the map was chosen
// (name unconfirmed)
H3_REPLACE_INT(8246CD60, lobby_choose_changed_map, {
    constexpr uint32_t kUsualName = 0x00010323, kUsualText = 0x00010324, kWhat = kNamesWanted + 4528, kPathLength = 256;
    const uint32_t map = ctx.r3.u32;
    const bool asks = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 62016);
    const uint32_t shortText = frame.Address(0), path = frame.Address(128), text = frame.Address(384), name = frame.Address(2432);
    const uint32_t copy = frame.Address(4480);
    // Change only a copy
    Call(ctx, base, map_variant_construct, copy);
    Call(ctx, base, forge_map_copy_for_storing, map, copy);
    if (asks)
    {
        if (True(Call(ctx, base, console_is_online)))
        {
            // "verifying" is shown for now
            Store16(text, 0);
            if (!ReadText(ctx, base, kUsualName, name) || !ReadText(ctx, base, kUsualText, text))
                return 0;
            // Keep what was typed: typed_names_update sends it to the console's check, and puts it in when it is decent
            Call(ctx, base, text16_copy_16, kWhat, map + 8);
            Call(ctx, base, utf8_string_to_wide, map + 40, kWhat + 32, kTextLength);
            // The copy gets the usual texts. The description has 8 bits for each letter
            Call(ctx, base, saved_thing_set_name, copy, name);
            Call(ctx, base, string16_to_utf8, text, shortText, kTextLength);
            Call(ctx, base, memory_fill, copy + 40, 0u, kTextLength);
            Call(ctx, base, csstrncpy, copy + 40, shortText, kTextLength);
            Store8(copy + 167, 0);
            Store8(copy + 297, 0);
            // From now on the second of the three requests waits
            Store32(kNamesWanted + 2408, 1);
        }
        else
            // Without the network nothing can be checked, so the map appears without its own name
            Call(ctx, base, map_variant_begin, copy, Load32(map + 256));
    }
    // Which file of the game has this level?
    Call(ctx, base, map_get_file_name, kNone, Load32(copy + 256), path, kPathLength);
    if (Load8(path) == 0)
        return 0;
    // Choose the level first, and then what was changed in it
    const uint32_t wasMade = Call(ctx, base, session_choose_map, kNone, Load32(copy + 256), path);
    return Call(ctx, base, session_choose_map_variant, copy) & 0xFF & wasMade;
})

// The same for the rules of a game.
//   In:  r3 the rules: {which kind of game, .., +20 name, .., +52 text, ..}, or 0 to choose none
//        r4 (byte) asks: 1 = the words must be checked first
//   Out: r3 = 1 if they were chosen
// (name unconfirmed)
H3_REPLACE_INT(8246D168, lobby_choose_rules, {
    constexpr uint32_t kUsualName = 0x0001031B, kUsualText = 0x0001031C, kWhat = kNamesWanted + 2120, kRulesSize = 608, kIsChecked = 1;
    const uint32_t rules = ctx.r3.u32;
    const bool asks = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 4896);
    if (rules == 0)
        return Call(ctx, base, session_choose_rules, 0u);
    const uint32_t copy = frame.Address(0), bits = copy + 428, shortText = frame.Address(624), text = frame.Address(752);
    const uint32_t name = frame.Address(2800);
    // Change only a copy
    Store32(copy, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, copy + 4, 0u, kRulesSize);
    Call(ctx, base, memory_fill, copy + 4, 0u, kRulesSize);
    Call(ctx, base, game_rules_copy, copy, rules);
    if (asks)
    {
        if (True(Call(ctx, base, console_is_online)))
        {
            // "verifying" is shown for now
            Store16(text, 0);
            if (!ReadText(ctx, base, kUsualName, name) || !ReadText(ctx, base, kUsualText, text))
                return 0;
            // Keep what was typed, for the check
            Call(ctx, base, text16_copy_16, kWhat, rules + 20);
            Call(ctx, base, utf8_string_to_wide, rules + 52, kWhat + 32, kTextLength);
            // Every change makes the check of the whole rules invalid
            Store16(bits, uint16_t(Load16(bits) & ~kIsChecked));
            Call(ctx, base, record_set_wide_name, copy + 4, name);
            Call(ctx, base, string16_to_utf8, text, shortText, kTextLength);
            Store16(bits, uint16_t(Load16(bits) & ~kIsChecked));
            Call(ctx, base, record_set_description, copy + 4, shortText);
            // From now on the first of the three requests waits
            Store32(kNamesWanted, 1);
        }
        else
        {
            // Without a name it gets the usual rules of its kind
            const uint32_t kind = Load32(rules);
            if (int32_t(Call(ctx, base, built_in_rules_count, kind)) > 0)
                Call(ctx, base, built_in_rules_get, kind, 0u, copy);
            else
                Call(ctx, base, game_rules_make_default, copy, kind);
            if (const uint32_t wasSaved = Call(ctx, base, session_choose_rules, copy); !True(wasSaved))
                return wasSaved;
        }
    }
    return Call(ctx, base, session_choose_rules, copy);
})

// The same for a film, which has only a name. If the film can't be used, an empty one is chosen instead.
//   In:  r3 the film, 536 bytes: {which kind, .., +16 its path, .., +272 name, .., +528 on which device it is, or -1, ..}
//        r4 (byte) asks: 1 = the name must be checked first
//   Out: r3 = 1 if a film is chosen
// (name unconfirmed)
H3_REPLACE_INT(8246D3A8, lobby_choose_film, {
    enum : uint32_t { kNothing = 0, kNotUsable = 6 };
    constexpr uint32_t kUsualName = 0x00010314, kWhat = kNamesWanted + 6936, kFilmSize = 536;
    const uint32_t film = ctx.r3.u32;
    const bool asks = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 2640);
    const uint32_t copy = frame.Address(0), text = frame.Address(544);
    uint32_t exists = 1;
    // Is the file still there?
    if (const uint32_t kind = Load32(film); kind == kNotUsable)
        exists = 0;
    else if (const uint32_t place = Load32(film + 528); kind != kNothing && place != kNone)
        exists = Call(ctx, base, film_file_test, place, film + 16) & 0xFF;
    if (exists != 0)
    {
        bool isReady = true;
        // Change only a copy
        Call(ctx, base, memory_copy, copy, film, kFilmSize);
        if (asks)
        {
            isReady = false;
            // Keep what was typed, for the check, and show "verifying" for now
            if (True(Call(ctx, base, console_is_online)) && ReadText(ctx, base, kUsualName, text))
            {
                Call(ctx, base, text16_copy_16, kWhat, film + 272);
                Call(ctx, base, text16_copy_128, kWhat + 32, kEmpty);
                Call(ctx, base, memory_fill, copy + 272, 0u, 256u);
                Call(ctx, base, ustrncpy, copy + 272, text, kTextLength);
                Store32(kNamesWanted + 4816, 1);
                isReady = true;
            }
        }
        if (isReady && True(Call(ctx, base, session_set_film, copy)))
        {
            // Remember the film and the time, for the reports to the service
            Call(ctx, base, memory_copy, kOwnReports + 1892, copy, kFilmSize);
            Store32(kOwnReports + 2428, Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds));
            return 1;
        }
    }
    // There is no such film: choose an empty one
    Call(ctx, base, memory_fill, copy, 0u, kFilmSize);
    Store32(copy + 12, 1);
    Store32(copy + 528, kNone);
    Store32(copy, exists != 0 ? kNothing : kNotUsable);
    return Call(ctx, base, session_set_film, copy);
})

// Finds the player with a number in a session. Those who are about to leave it don't count.
//   In:  r3 the player's number (8 bytes), or 0, r4 the session, or 0
//   Out: r3 = which player, or -1
// (name unconfirmed)
H3_REPLACE_INT(8246DED8, session_find_player_who_stays, {
    enum : uint32_t { kFirstState = 4, kEndState = 10, kIsLeaving = 1, kIsGone = 8 };
    constexpr uint32_t kState = 0x679F8, kConsoleSize = 280, kPlayerSize = 312, kPlayers16 = 16;
    const uint32_t number = ctx.r3.u32, session = ctx.r4.u32, members = session + 32;
    if (number == 0 || session == 0)
        return kNone;
    // Only while the session exists: its states from "created" to "ends"
    if (const uint32_t state = Load32(session + kState); state < kFirstState || state >= kEndState)
        return kNone;
    GuestFrame frame(ctx, base, 48);
    // Takes out the players of each console that isn't there any more
    uint32_t players = Load32(members + 4524);
    for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone; console = Call(ctx, base,
        bit_vector16_next_set, members, console))
    {
        const uint32_t entry = members + console * kConsoleSize, state = Load32(entry + 76);
        if (state == kIsGone || state == kIsLeaving || console == Load32(members + 19060))
            continue;
        for (uint32_t i = 0; i < 4; ++i)
            // Up to four players sit at one console
            if (const uint32_t player = Load32(entry + 300 + i * 4); player != kNone)
                players &= ~ShiftBit(player);
    }
    // Of the others, who has this number?
    uint32_t found = kNone;
    for (uint32_t player = 0; player < kPlayers16; ++player)
        if ((players & (1u << player)) != 0 && Load64(members + 4532 + player * kPlayerSize) == Load64(number))
            found = player;
    return found;
})

// Chooses where on the screen the console shows its own messages, so that they don't hide the game's display.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246EDF0, console_messages_choose_place, {
    enum : uint32_t { kBottom = 2, kTopRight = 9 };
    constexpr uint32_t kIsMenu = 3;
    GuestFrame frame(ctx, base, 48);
    uint32_t place = kBottom;
    if (Load32(TlsSlot(ctx, kGame) + 16) != kIsMenu && (IsEditing(ctx) || Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) > 1))
        place = kTopRight;
    return Call(ctx, base, __imp__XNotifyPositionUI, place);
})

// Tells the others how a player at this console looks: colors, armor and the like.
//   In:  r3 which controller
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246FC30, user_send_looks, {
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t key = frame.Address(0), looks = frame.Address(16);
    const uint32_t slot = uint32_t(int32_t(Short(kConsoleUsers + controller * kUserSize + 2)));
    if (slot == kNone || Load32(kOwnUsers + slot * kSlotSize) != 1)
        return ctx.r3.u32;
    // Begin with everything 0
    Call(ctx, base, memory_fill, looks, 0u, 200u);
    Call(ctx, base, memory_fill, looks + 200, 0u, 72u);
    Store32(looks + 236, kNone);
    Store32(looks + 232, kNone);
    const uint32_t networkValue = Call(ctx, base, controller_get_network_value, controller);
    Call(ctx, base, user_describe, controller, key, looks);
    if (True(Call(ctx, base, controller_get_player_number, slot, key, 0u)))
        Call(ctx, base, own_report_set, slot, controller, looks, networkValue);
    return ctx.r3.u32;  // whatever the last function left
})

// Is a player allowed to play online with others now? In a session of players who were found for a match, the service may forbid it.
//   In:  r3 which controller
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246FF20, user_can_play_online, {
    constexpr uint32_t kRightsSize = 4056, kAllows = 128;
    const uint32_t controller = ctx.r3.u32, user = kConsoleUsers + controller * kUserSize;
    GuestFrame frame(ctx, base, 16);
    // In a local network everybody may play
    if (const uint32_t kind = Call(ctx, base, network_session_get_class); kind == 1)
        return kind;
    // Guests may not, and neither may those who aren't signed in to the service or don't pay for it
    if (True(Call(ctx, base, user_is_online_guest, user)) || (Load16(user) & (kIsPaying | kIsOnline)) == 0)
        return 0;
    // Only a match against strangers can be forbidden, as a punishment for example
    if (!True(Call(ctx, base, life_cycle_is_matchmaking)))
        return 1;
    // The service's file about this user says it, together with what holds for all
    const uint32_t own = kUserFiles + 16 + controller * kRightsSize;
    const uint32_t taken = (Load8(own) & 1) != 0 ? Load32(own + 48) | Load32(kUserFiles + 8) : 0;
    return (taken & kAllows) == 0 ? 1 : 0;
})

// Is there a player at this console who is signed in, but may not play online?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82470108, users_any_without_online_rights, {
    GuestFrame frame(ctx, base, 48);
    if (Call(ctx, base, network_session_get_class) == 1)
        return 0;
    for (uint32_t user = kConsoleUsers; user < kConsoleUsers + 4 * kUserSize; user += kUserSize)
        if (True(Call(ctx, base, user_is_signed_in, user)) && True(Call(ctx, base, local_user_is_online, user))
            && !True(Call(ctx, base, user_is_online_guest, user)) && (Load16(user) & (kIsPaying | kIsOnline)) == 0)
            return 1;
    return 0;
})

// Is there a player at this console who pays for playing online?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824701E0, users_any_with_paid_rights, {
    GuestFrame frame(ctx, base, 48);
    if (Call(ctx, base, network_session_get_class) == 1)
        return 0;
    for (uint32_t user = kConsoleUsers; user < kConsoleUsers + 4 * kUserSize; user += kUserSize)
        if (True(Call(ctx, base, user_is_signed_in, user)) && True(Call(ctx, base, local_user_is_online, user))
            && !True(Call(ctx, base, user_is_online_guest, user)) && (Load16(user) & kIsPaying) != 0)
            return 1;
    return 0;
})

// A controller was pulled out, or its batteries are empty: tells the player so. In the main menu this needs no message.
//   In:  r3 controller: which one
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824702C0, controller_note_detached, {
    constexpr uint32_t kNoProfile = 0x00020014, kIsMenu = 3;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Does somebody play with it?
    if (True(Call(ctx, base, controller_has_profile, controller))
        && ((Load16(kConsoleUsers + controller * kUserSize) & kIsGuest) != 0 || !True(Call(ctx, base, game_in_progress))
            || Load32(TlsSlot(ctx, kGame) + 16) != kIsMenu))
    {
        Store8(kControllerHasGone + controller, 1);
        // It says that the controller has gone
        Call(ctx, base, player_message_show, kPlayerMessages, kNoProfile, 0u, 0u, controller, 1u, 1u);
    }
    else
        Store8(kControllerHasGone + controller, 0);
    return Call(ctx, base, user_send_looks, controller);
})

// Makes steps in a menu from a stick: one when it is moved, and more while it is held.
//   In:  r3 0 for the left stick, r4 which controller, r5 {x, y} (2 bytes each), r6 the time, r7 a number for the menu
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82470A18, menu_stick_update, {
    enum : uint32_t { kUp = 1, kLeft = 2, kDown = 3, kRight = 4, kOtherStick = 8 };
    constexpr uint32_t kLast = 0x8319A52C, kMovedSince = 0x8319A51C, kLastStep = 0x8319A50C, kBothWays = 0x8319A53C;
    constexpr int32_t kFar = 15000;
    const uint32_t isOther = ctx.r3.u32, controller = ctx.r4.u32, stick = ctx.r5.u32, now = ctx.r6.u32, number = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    // The event for the menus
    const uint32_t event = frame.Address(0);  // {which step, controller, number, -1 (2 bytes)}
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    if (globals == 0)
        return 0;
    const uint32_t last = kLast + controller * 4, movedSince = kMovedSince + controller * 4, lastStep = kLastStep + controller * 4;
    // Does the stick lean far enough now, and did it the last time?
    const int32_t x = Short(stick), y = Short(stick + 2);
    const bool isAside = std::abs(x) >= kFar, wasAside = std::abs(int32_t(Short(last))) > kFar;
    const bool isUp = std::abs(y) >= kFar, wasUp = std::abs(int32_t(Short(last + 2))) > kFar;

    // The first step comes at once, the second one after a while, and after a longer time they come faster
    const uint32_t since = Load32(movedSince), stepAt = Load32(lastStep);
    const bool isFast = since != 0 && now - since >= Load32(globals + 340);
    const bool isTime = stepAt != 0 && now - stepAt >= Load32(globals + (isFast ? 344 : 336));
    // Usually only one direction counts: while the stick leans to the side, up and down are ignored
    bool makesStep;
    if (Load8(kBothWays) == 0)
        makesStep = (isAside && (!wasAside || isTime) && !isUp && !wasUp) || (isUp && (!wasUp || isTime) && !isAside && !wasAside);
    else
        makesStep = (isAside && !wasAside) || (isUp && !wasUp) || isTime;

    // Let go: the next step comes at once again
    if (x == 0 && y == 0)
    {
        Store32(lastStep, 0);
        Store32(movedSince, 0);
    }
    else if (makesStep)
    {
        Store32(event + 4, controller);
        Store32(event + 8, number);
        Store16(event + 12, 0xFFFF);
        if (isAside || isUp)
        {
            const uint32_t step = isAside ? (x > 0 ? kRight : kLeft) : (y > 0 ? kUp : kDown);
            Store32(event, step + (isOther != 0 ? kOtherStick : 0));
            Call(ctx, base, menus_take_button, kMenus, event);
            const uint32_t first = Load32(movedSince);
            Store32(lastStep, now);
            if (first == 0)
                Store32(movedSince, now);
        }
    }
    // Remember for the next time
    Store16(last, Load16(stick));
    Store16(last + 2, Load16(stick + 2));
    return ctx.r3.u32;  // whatever the last function left
})

// Makes the display of a player ready for a new life: nothing is shown, nothing is aimed at, and no message waits.
//   In:  r3 the display {+100 which player}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82471440, player_display_reset, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWeaponsSize = 12, kFades = 120, kFadeSize = 112, kHits = 580, kSounds = 820, kSoundSize = 260;
    constexpr uint32_t kMessages = 5684, kMessageSize = 112, kLists = 8068, kLines = 8112, kLineSize = 36, kAiming = 3848, kAimingSize = 1836;
    const uint32_t display = ctx.r3.u32, messages = display + kMessages, lists = display + kLists, aiming = display + kAiming;
    const float zero = LoadFloat(kZero), one = LoadFloat(kOne);
    GuestFrame frame(ctx, base, 64);
    // Eight places for {what, since when, whose}
    for (uint32_t i = 0; i < 8; ++i)
    {
        Store32(display + i * 12, kNone);
        Store32(display + i * 12 + 4, 0);
        Store32(display + i * 12 + 8, kNone);
    }
    // Four parts that appear and go away slowly
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t fade = display + kFades + i * kFadeSize;
        Store8(fade, 0);
        StoreFloat(fade + 40, zero);
        Store32(fade + 56, 0);
        Store32(fade + 60, 0);
        for (uint32_t j = 100; j < 112; j += 4)
            StoreFloat(fade + j, zero);
    }
    // One number goes to 1 at once
    ctx.f1.f64 = one;
    ctx.f2.f64 = zero;
    Call(ctx, base, range_set_from_duration, display + 568);
    // Hits that the player has taken, and warning sounds
    for (uint32_t i = 0; i < 20; ++i)
        Store32(display + kHits + i * 12, kNone);
    for (uint32_t i = 0; i < 10; ++i)
        Store32(display + kSounds + i * kSoundSize, 0);
    Store32(display + 3832, 0);

    // Messages
    for (uint32_t i = 0; i < 20; ++i)
        Store8(messages + 44 + i * kMessageSize, 0);
    for (const uint32_t none : { 2240u, 2288u, 2324u, 2328u, 2332u, 2336u, 2340u })
        Store32(messages + none, kNone);
    Store32(messages + 2376, 0);
    Store8(messages + 2380, 1);
    for (uint32_t i = 0; i < 8; ++i)
        Store32(messages + 2344 + i * 4, 0);
    // The lists of what has happened
    for (uint32_t i = 24; i <= 40; i += 4)
        Store32(lists + i, 0);
    Call(ctx, base, list_clear_lines, display + kLines);
    for (uint32_t i = 0; i < 4; ++i)
        Store8(display + kLines + i * kLineSize, 0);
    for (uint32_t i = 108; i < 111; ++i)
        Store8(display + i, 0);

    // What the player aims at
    Call(ctx, base, memory_fill, aiming, 0u, kAimingSize);
    StoreFloat(aiming + 1512, zero);
    StoreFloat(aiming + 1516, zero);
    StoreFloat(aiming + 1372, one);
    for (const uint32_t none : { 1520u, 1524u, 1528u, 1532u, 1656u, 1660u })
        Store32(aiming + none, kNone);
    Store32(aiming + 1536, 0);
    Store32(aiming + 1540, 0);
    // The cross is shown at once only when they look through the eyes of their character
    const uint32_t isHidden = Load32(TlsSlot(ctx, tls::kDirectors) + Load32(display + 100) * kWeaponsSize + 1412);
    StoreFloat(aiming + 1296, isHidden == 0 ? one : zero);
    Store8(aiming + 1300, 0);
    return ctx.r3.u32;  // whatever the last function left
})

// Where a mark on the display is that moves around a place without rest, such as one that shows where noise comes from.
//   In:  r3 the marks, 40 bytes each {+8 since when, +12 a random number, +16 place, +28 how far it moves}, r4 which one, r5 another
//        number, r6 where to put the place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82471A70, restless_mark_get_place, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMarkSize = 40, kTwentieth = 0x82022838, kHundredth = 0x820334A8, kThousandth = 0x8203AA78, kMinusOne = 0x82032938;
    constexpr uint32_t kMostTurn = 0x82058764, kNoise = 10;  // 0.94 (54 degrees); a wave that looks random
    const uint32_t mark = ctx.r3.u32 + ctx.r4.u32 * kMarkSize, seed = ctx.r5.u32, to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);

    // Four random numbers from 0 to 999, always the same for this mark
    const uint32_t time = TlsSlot(ctx, kGameTime);
    uint32_t random = ((seed << 12) ^ seed) << 4 ^ Load32(mark + 12) ^ Load32(mark + 8);
    double numbers[4];
    for (double& number : numbers)
    {
        random = NextOf(random);
        number = Single(double((random >> 16) % 1000));
    }
    const double age = ToReal(Load32(time + 12) - Load32(mark + 8)), rate = Single(double(Short(time + 4)));
    const double wave = Single(Single(age * LoadFloat(kTwentieth)) / rate), hundredth = LoadFloat(kHundredth);
    const double side = Single(numbers[3] * LoadFloat(kThousandth)) > LoadFloat(kHalf) ? LoadFloat(kOne) : LoadFloat(kMinusOne);

    // The angle and how far away: both change with the time
    ctx.f1.f64 = Single(Single(numbers[1] * hundredth) + wave);
    Call(ctx, base, periodic_function_evaluate, kNoise);
    const double angle = Single(Single(ctx.f1.f64 * side) * LoadFloat(kMostTurn) + Single(numbers[0] * hundredth));
    ctx.f1.f64 = Single(Single(numbers[2] * hundredth) + wave);
    Call(ctx, base, periodic_function_evaluate, kNoise);
    const double far = Single(ctx.f1.f64 * LoadFloat(mark + 28));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    StoreFloat(to, Single(Single(ctx.f1.f64) * far + LoadFloat(mark + 16)));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    StoreFloat(to + 8, LoadFloat(mark + 24));
    StoreFloat(to + 4, Single(Single(ctx.f1.f64) * far + LoadFloat(mark + 20)));
    return ctx.r3.u32;  // whatever the last function left
})

// Lets a player feel now and then that something burns or shoots nearby: the picture shakes, and there is a sound.
//   In:  r3 the marks (see restless_mark_get_place), r4 the player, r5 which mark
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82471CB0, restless_mark_shake_player, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMarkSize = 40, kKindSize = 520, kWholeBody = 0x82029720;
    constexpr uint32_t kMostTurn = 0x82058800, kPerNumber = 0x82000B34, kLowest = 0x82000A18, kHighest = 0x82000A90;  // 15 degrees; 90 degrees
    const uint32_t user = ctx.r4.u32, mark = ctx.r3.u32 + ctx.r5.u32 * kMarkSize;
    GuestFrame frame(ctx, base, 128);
    const uint32_t angles = frame.Address(16), head = frame.Address(24), way = frame.Address(40);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t random = NextOf((now - Load32(mark + 8)) << 4 ^ Load32(mark + 12)), bits = random >> 16;
    if (True(Call(ctx, base, game_time_paused)))
        return ctx.r3.u32;
    // About one time in 21
    const bool isTime = (bits & 0x0004) != 0 && (bits & 0x0050) != 0 && (bits & 0x0100) != 0 && (bits & 0x0200) != 0 && (bits & 0x0800) != 0;
    if (!isTime || user == kNone)
        return ctx.r3.u32;
    const uint32_t body = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 50) * 4), match = Load32(kDisplaySettings);
    if (body == kNone || match == 0)
        return ctx.r3.u32;
    const uint32_t kind = Load32(match + 4) + Call(ctx, base, output_user_find_state_entry, user) * kKindSize;
    if (Load32(kind + 468) == kNone)
        return ctx.r3.u32;

    // The way from the mark to the player's head, turned a little by chance
    Call(ctx, base, object_get_head_position, body, head);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(LoadFloat(head + i) - LoadFloat(mark + 16 + i)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, way);
    Call(ctx, base, vector3d_to_angles, angles, way);
    const uint32_t second = NextOf(random), third = NextOf(second);
    const double most = LoadFloat(kMostTurn), lowest = LoadFloat(kLowest), highest = LoadFloat(kHighest);
    const auto Turn = [&](uint32_t number) {
        return Single(Single(Single(double(number >> 16)) * LoadFloat(kPerNumber)) * most - most);
    };
    StoreFloat(angles, Single(Turn(second) + LoadFloat(angles)));
    const double upwards = Single(Turn(third) + LoadFloat(angles + 4));
    StoreFloat(angles + 4, upwards);
    if (upwards > lowest)
    {
        if (!(upwards < highest))
            StoreFloat(angles + 4, highest);
    }
    else
        StoreFloat(angles + 4, lowest);
    Call(ctx, base, vector3d_from_angles, way, angles);

    Store8(frame.Address(7), 1);
    ctx.f1.f64 = ctx.f2.f64 = LoadFloat(kOne);
    Call(ctx, base, damage_response_start_for_users, body, user, Load32(kind + 468), kWholeBody, way, 0u, 0u, 1u);
    if (const uint32_t sound = Load32(kind + 484); sound != kNone)
    {
        ctx.f1.f64 = LoadFloat(kOne);
        Call(ctx, base, sound_play_without_place, sound);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Does this player see their helmet's display and their own weapon? Only when they look through the eyes of their character, not while they
// change a level, and not with the skull "Blind".
//   In:  r3 user: which player, or -1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82472128, player_sees_through_helmet, {
    constexpr uint32_t kCameraSize = 352, kIsFirstPerson = 8, kCampaign = 1, kMoreSkulls = 344, kSkullBlind = 2;
    const uint32_t user = ctx.r3.u32;
    if (user == kNone)
        return 0;
    GuestFrame frame(ctx, base, 32);
    // Each player has something that chooses their camera ("director"); it knows whether that is the view of their character
    const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * kCameraSize;
    if (!True(CallMethod(ctx, base, director, kIsFirstPerson)) || IsEditing(ctx))
        return 0;
    const uint32_t game = TlsSlot(ctx, kGame);
    return Load32(game + 16) == kCampaign && (Load32(game + kMoreSkulls) & kSkullBlind) != 0 ? 0 : 1;
})
