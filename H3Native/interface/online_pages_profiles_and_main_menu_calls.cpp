// Functions for menus: the lobby's first settings, pages and offers from the internet, reading and saving profiles, pictures from files,
// the menus of the level editor, and the main menu.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820928B0, controllers_get_active_mask);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82187780, crt_wide_print);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219C310, saved_game_read_header);
H3_GAME_FUNCTION(8219F938, shared_state_set_part);
H3_GAME_FUNCTION(821AC700, atomic_set_bit);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821E5768, multiplayer_level_get_first);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E7B48, controller_update_files_of_player);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E7E8, system_task_let_run_alone);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(82243AD8, built_in_rules_count);
H3_GAME_FUNCTION(82243C38, built_in_rules_get);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(823B10E0, lobby_choose_difficulty_value);
H3_GAME_FUNCTION(823B1298, session_choose_map);
H3_GAME_FUNCTION(823B1390, session_choose_lobby_kind);
H3_GAME_FUNCTION(823B19E8, lobby_set_difficulty);
H3_GAME_FUNCTION(823B1B00, lobby_set_gold_skulls);
H3_GAME_FUNCTION(823B1BD8, lobby_set_silver_skulls);
H3_GAME_FUNCTION(823B1CB0, lobby_set_scoring);
H3_GAME_FUNCTION(823B1D88, lobby_set_beginning);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823BC8E0, server_text_get);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C39A8, text_reader_get_number);
H3_GAME_FUNCTION(823C3BF0, text_reader_get_long_number);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246CF38, lobby_save_map);
H3_GAME_FUNCTION(8246D358, lobby_save_rules);
H3_GAME_FUNCTION(8246D3A8, lobby_choose_film);
H3_GAME_FUNCTION(8246DC78, lobby_set_name);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(8246FDE8, user_get_name);
H3_GAME_FUNCTION(82478E48, lobby_choose_level);
H3_GAME_FUNCTION(8247E968, user_apply_controls);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(824953B0, session_set_choice);
H3_GAME_FUNCTION(824A5398, profile_apply_console_settings);
H3_GAME_FUNCTION(824A55F8, profile_take_console_settings);
H3_GAME_FUNCTION(824A57B8, profile_apply);
H3_GAME_FUNCTION(824A86E0, wide_text_print_more);
H3_GAME_FUNCTION(824A8AD0, main_menu_remember_users);
H3_GAME_FUNCTION(824A8C18, main_menu_update_list);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824EF9C8, dynamic_picture_fill);
H3_GAME_FUNCTION(824EFF20, dynamic_picture_give_back);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kOfferPath = 0x82045438;  // the name of the file with the offers
    constexpr uint32_t kWordStatus = 0x820505E8;  // "Status: "
    constexpr uint32_t kStatusNeverSubscribed = 0x820505F4;  // "NeverSubscribed"
    constexpr uint32_t kStatusSubscribed = 0x82050614;  // "Subscribed"
    constexpr uint32_t kStatusSubscribedRenew = 0x8205062C;  // "SubscribedRenew"
    constexpr uint32_t kStatusExpired = 0x8205064C;  // "Expired"
    constexpr uint32_t kWordNextOffer = 0x8205065C;  // "NextOfferID: "
    constexpr uint32_t kWordHeadquartersButton = 0x8205066C;  // "HQButton: "
    constexpr uint32_t kWordHeadquartersMessage = 0x82050678;  // "HQMessage: "
    constexpr uint32_t kWordFileShareButton = 0x82050684;  // "FileShareButton: "
    constexpr uint32_t kWordFileShareMessage = 0x82050698;  // "FileShareMessage: "
    constexpr uint32_t kWordFileShareHelp = 0x820506AC;  // "FileShareHelp: "
    constexpr uint32_t kWordJustSubscribedMessage = 0x820506BC;  // "JustSubscribedMessage: "
    constexpr uint32_t kWordCurrentlySubscribedMessage = 0x820506D4;  // "CurrentlySubscribedMessage: "
    constexpr uint32_t kWordOverQuotaMessage = 0x820506F4;  // "OverQuotaMessage: "
    constexpr uint32_t kWordSubscriptionSeconds = 0x82050708;  // "SubscriptionSecondsPast19700101: "
    constexpr uint32_t kWordSubscriptionHash = 0x82044D7C;  // "SubscriptionHash: "
    constexpr uint32_t kReadFunctions = 0x820507B8;  // the functions of the work of reading
    constexpr uint32_t kWriteFunctions = 0x820507DC;  // the functions of the work of writing
    constexpr uint32_t kContentRequestState = 0x827C32CA;  // how far it is
    constexpr uint32_t kContentNumbers = 0x827C32D8;  // their numbers
    constexpr uint32_t kContentCounts = 0x827C32DC;  // how many of each there are
    constexpr uint32_t kContentCount = 0x827C33D8;  // how many things were found
    constexpr uint32_t kShopRequestState = 0x827C33F6;  // how far it is
    constexpr uint32_t kContentUser = 0x827C33F8;  // for which user
    constexpr uint32_t kShopNumber = 0x827C3400;  // what it shall show
    constexpr uint32_t kShopResult = 0x827C3408;  // what came out
    constexpr uint32_t kProfileReadWork = 0x82897864;  // the work of reading
    constexpr uint32_t kProfileWriteWork = 0x82897868;  // the work of writing
    constexpr uint32_t kPictureLockDepth = 0x82949DCC;  // how often the lock is taken
    constexpr uint32_t kPictureLock = 0x82949DD0;  // only one thread may use the pictures
}

// Keeps the settings of the present game for one kind of lobby, to put them back later.
//   In:  r3 the screen: {.., +12 the settings, .., +64080 1 = used already}
//        r4 kind: which kind: 0 campaign, 1 matches, 2 own games, 3 level editor, 4 films
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A2C08, lobby_keep_kind_settings, {
    const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64096);
    const uint32_t forReading = Call(ctx, base, game_state_get_for_reading);
    Store32(frame.Address(0), kind);
    // Each kind has a part of its own in the description of the game.
    switch (kind)
    {
    case 0:
        // Which part of the settings.
        Copy(frame.Address(4), forReading, 28);
        break;
    case 1:
        Store32(frame.Address(4), Load32(forReading + 28));
        break;
    case 2:
    case 3:
    case 4:
    {
        uint32_t source = 0;
        uint32_t size = 0;
        if (kind == 2)
        {
            source = forReading + 32;
            size = 0xE518;
        }
        else if (kind == 3)
        {
            source = forReading + 0xE538;
            size = 0xE1A8;
        }
        else
        {
            source = forReading + 0x1C6E0;
            size = 0xFA40;
        }
        Call(ctx, base, memory_copy, frame.Address(4), source, size);
        break;
    }
    }
    // Keep everything on the page as well.
    const uint32_t copied = Call(ctx, base, memory_copy, screen + 12, frame.Address(0), 0xFA44u);
    Store8(screen + 64080, 0);
    return copied;
})

// Chooses the settings for a lobby that opens: mission and difficulty, map and rules, or a film. The last ones of the player are taken if they
// still exist.
//   In:  r3 out: where to put 8 bytes; they are emptied
//        r4 wish: what is wanted {the kind: 0 campaign, 1 matchmaking, 2 a game with own rules, 3 the level editor, otherwise a film, +4
//        (byte) 1 = there is something, ..}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A2F48, lobby_choose_first_settings, {
    constexpr uint32_t kFirstCampaign = 1, kFirstMission = 3005, kUserBytes = 2512, kFileBytes = 272;
    constexpr uint32_t kCampaign = 0, kMatchmaking = 1, kOwnRules = 2, kLevelEditor = 3;  // kinds of lobbies
    constexpr uint32_t kSlayer = 2, kForge = 5;                                           // kinds of rules
    const uint32_t out = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128816);
    SetToZero(out, 8);
    if (!True(Call(ctx, base, session_choose_lobby_kind, Load32(wish))))
        return ctx.r3.u32;
    // What the lobby is told if the wish can't be used: it has the same form as the wish
    const uint32_t choice = frame.Address(64624), rules = frame.Address(256), map = frame.Address(1120);
    const uint32_t kind = Load32(wish);
    Store32(choice, kind);
    const auto TellLobby = [&] { Call(ctx, base, shared_state_set_part, choice); };

    // The lobby is named after the first user who has a name
    const auto NameLobby = [&] {
        for (uint32_t user = 0; user != kNone; user = NextUser(user))
        {
            const uint32_t name = Call(ctx, base, user_get_name, user);
            if (name == 0 || Call(ctx, base, ustrlen, name) == 0)
                continue;
            Call(ctx, base, lobby_set_name, name, name);
            return;
        }
    };
    // The first rules of a kind that come with the game
    const auto MakeRules = [&](uint32_t to, uint32_t kindOfRules) {
        if (int32_t(Call(ctx, base, built_in_rules_count, kindOfRules)) > 0)
            Call(ctx, base, built_in_rules_get, kindOfRules, 0u, to);
        else
            Call(ctx, base, game_rules_make_default, to, kindOfRules);
    };
    const auto MakeFirstMap = [&](uint32_t to) {
        const uint32_t level = Call(ctx, base, multiplayer_level_get_first);
        Call(ctx, base, map_variant_begin, to, level);
    };
    const auto SaveMap = [&](uint32_t wanted) {
        if (True(Call(ctx, base, lobby_save_map, wanted)))
            return;
        Call(ctx, base, map_variant_construct, map);
        MakeFirstMap(map);
        Call(ctx, base, lobby_save_map, map);
    };
    const auto ClearRules = [&] {
        Store32(rules, 0);
        Call(ctx, base, memory_fill, rules + 4, 0u, 608u);
        Call(ctx, base, memory_fill, rules + 4, 0u, 608u);
    };
    // Where rules or a map are stored: {(byte) 1 = known, +4 kNone: nowhere, or 0 to 2, .., 272 bytes in all}
    const auto IsFileGood = [](uint32_t file) { return Load8(file) == 0 || Load32(file + 4) == kNone || Load32(file + 4) < 3; };
    const auto MakeFile = [&](uint32_t file, uint32_t place) {
        Call(ctx, base, memory_fill, file, 0u, kFileBytes);
        Store8(file, 1);
        Store32(file + 4, place);
    };

    switch (kind)
    {
    case kCampaign:
    {
        uint32_t campaign = kFirstCampaign, mission = kFirstMission, difficulty = kNone, beginning = 0, skulls = 0, moreSkulls = 0;
        // A player who is alone goes on where the game was saved
        bool isSaved = false;
        if (Call(ctx, base, session_get_player_count) == 1)
            for (uint32_t user = 0; user < 4; ++user)
            {
                const uint32_t userAt = kConsoleUsers + user * kUserBytes;
                if (!True(Call(ctx, base, user_is_signed_in, userAt)) && (Load16(userAt) & 4) == 0)
                    continue;
                // {.., +28 the campaign, +32 the mission, .., +316 (2 bytes) how hard, +318 (2 bytes) where it begins, .., +324, +328 skulls}
                const uint32_t saved = frame.Address(1120);
                Call(ctx, base, game_description_clear, saved);
                isSaved = True(Call(ctx, base, saved_game_read_header, user, saved));
                if (!isSaved)
                {
                    Call(ctx, base, controller_update_files_of_player, user);
                    break;
                }
                beginning = Load16(saved + 318);
                moreSkulls = Load32(saved + 328);
                skulls = Load32(saved + 324);
                difficulty = SignedShort(saved + 316);
                mission = Load32(saved + 32);
                campaign = Load32(saved + 28);
                break;
            }
        if (!isSaved)
        {
            // {(byte) 1 = there is something, +4 the campaign, +8 the mission, +12 how hard}. Without a wish it is the first mission
            uint32_t wanted = wish + 4;
            if (Load8(wanted) == 0 || int32_t(Load32(wanted + 4)) < 0 || Load32(wanted + 12) >= 4 || int32_t(Load32(wanted + 8)) < 0)
            {
                wanted = choice + 4;
                Store32(wanted + 4, kFirstCampaign);
                Store32(wanted + 12, 1);
                Store8(wanted, 1);
                Store32(wanted + 8, kFirstMission);
                TellLobby();
            }
            difficulty = Load32(wanted + 12);
            // Another mission must be one that somebody at this console has played already (a bit for each mission at +164 of the user).
            // Bit 2 of a level: it belongs to the campaign
            const uint32_t level = frame.Address(256);
            const bool isFirst = Load32(wanted + 4) == kFirstCampaign && Load32(wanted + 8) == kFirstMission;
            if (!isFirst && True(Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(wanted + 8), level))
                && (Load16(level + 2) & 4) != 0)
                for (uint32_t user = 0; user < 4; ++user)
                {
                    const uint32_t userAt = kConsoleUsers + user * kUserBytes;
                    if (!True(Call(ctx, base, user_is_present, userAt)))
                        continue;
                    const int32_t index = int16_t(Call(ctx, base, campaign_get_index_of_level, Load32(wanted + 4), Load32(wanted + 8)));
                    if (index < 0 || index >= 32 || (Load32(userAt + 164) & ShiftBit(uint32_t(index))) == 0)
                        continue;
                    mission = Load32(wanted + 8);
                    campaign = Load32(wanted + 4);
                    break;
                }
        }
        // If this mission isn't there, the first one
        const auto ChooseMission = [&](uint32_t itsCampaign, uint32_t itsMission) {
            const uint32_t fileName = frame.Address(0);
            Call(ctx, base, map_get_file_name, itsCampaign, itsMission, fileName, 256u);
            return Load8(fileName) != 0 && True(Call(ctx, base, session_choose_map, itsCampaign, itsMission, fileName));
        };
        Call(ctx, base, lobby_choose_level, 0u);
        if (!ChooseMission(campaign, mission))
            ChooseMission(kFirstCampaign, kFirstMission);
        Call(ctx, base, lobby_set_difficulty, difficulty);
        Call(ctx, base, lobby_set_scoring, 0u);
        Call(ctx, base, lobby_set_gold_skulls, skulls);
        Call(ctx, base, lobby_set_silver_skulls, moreSkulls);
        Call(ctx, base, lobby_set_beginning, beginning);
        break;
    }
    case kMatchmaking:
    {
        // {(byte) 1 = there is something, +2 (2 bytes) which list of games}
        uint32_t wanted = wish + 4;
        if (Load8(wanted) == 0)
        {
            wanted = choice + 4;
            Store8(wanted, 1);
            Store16(wanted + 2, kNone);
            TellLobby();
        }
        NameLobby();
        Call(ctx, base, lobby_choose_difficulty_value, 2u);
        Call(ctx, base, session_set_choice, uint32_t(Load16(wanted + 2)));
        break;
    }
    case kOwnRules:
    {
        // {(byte) 1 = there is something, +4 the rules, .., +616 their file, .., +888 the map, .., +58376 its file}
        uint32_t wanted = wish + 4;
        const bool isGood = Load8(wanted) != 0 && IsFileGood(wanted + 616) && True(Call(ctx, base, rules_are_valid, wanted + 4))
            && IsFileGood(wanted + 58376) && True(Call(ctx, base, map_variant_is_valid, wanted + 888));
        if (!isGood)
        {
            wanted = choice + 4;
            MakeRules(wanted + 4, kSlayer);
            MakeFile(wanted + 616, 0);
            MakeFirstMap(wanted + 888);
            MakeFile(wanted + 58376, kNone);
            Store8(wanted, 1);
            TellLobby();
        }
        Call(ctx, base, lobby_choose_level, 1u);
        if (!True(Call(ctx, base, lobby_save_rules, wanted + 4)))
        {
            ClearRules();
            MakeRules(rules, kSlayer);
            Call(ctx, base, lobby_save_rules, rules);
        }
        SaveMap(wanted + 888);
        break;
    }
    case kLevelEditor:
    {
        // {(byte) 1 = there is something, .., +8 the map, .., +57496 its file}
        uint32_t wanted = wish + 4;
        const bool isGood = Load8(wanted) != 0 && IsFileGood(wanted + 57496) && True(Call(ctx, base, map_variant_is_valid, wanted + 8));
        if (!isGood)
        {
            wanted = choice + 4;
            MakeFirstMap(wanted + 8);
            MakeFile(wanted + 57496, kNone);
            Store8(wanted, 1);
            TellLobby();
        }
        ClearRules();
        Call(ctx, base, lobby_choose_level, 1u);
        SaveMap(wanted + 8);
        MakeRules(rules, kForge);
        Call(ctx, base, lobby_save_rules, rules);
        break;
    }
    default:
    {
        // A film: none is chosen yet {0, +4 kNone, +8 kNone, +12 1, .., +528 kNone, .., 536 bytes in all}
        const uint32_t film = choice + 20;
        Call(ctx, base, memory_fill, film, 0u, 536u);
        Store32(film, 0);
        Store32(film + 4, kNone);
        Store32(film + 8, kNone);
        Store32(film + 12, 1);
        Store32(film + 528, kNone);
        Store8(choice + 4, 1);
        TellLobby();
        NameLobby();
        Call(ctx, base, lobby_choose_difficulty_value, 3u);
        const uint32_t sessionClass = Call(ctx, base, network_session_get_class);
        Call(ctx, base, lobby_choose_film, film, sessionClass == 2 ? 1u : 0u);
        break;
    }
    }
    // Tell the others how the players look
    for (uint32_t user = 0; user < 4; ++user)
        Call(ctx, base, user_send_looks, user);
    return ctx.r3.u32;
})

// Begins to load the offer that the internet has for an account, in the language of the console.
//   In:  r3 page: the page {.., +16 1 = it is loading, .., +20 (byte) 1 = it is there}
//        r4 user: whose {.., +2 its player, 2 bytes}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A42B8, offer_page_begin_loading, {
    const uint32_t page = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    // Which file: {its name, 256 letters, +256, +260, +264, +268}. What the four numbers behind the name mean isn't known
    const uint32_t file = frame.Address(0), numbers = frame.Address(256);
    constexpr uint32_t kPlayers = 4, kAccountBytes = 392;
    Store8(page + 20, 0);
    Store32(numbers + 8, 600);
    Store32(page + 16, 1);
    const uint32_t player = Load16(user + 2);
    Store8(file, 0);
    Store32(numbers, 0);
    Store32(numbers + 4, 0);
    Store32(numbers + 12, 0);
    // The number of an account has 64 bits
    const uint64_t account = player < kPlayers ? Load64(kOwnUserAccounts + player * kAccountBytes) : 0;
    // The language is asked for only once
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    // The name of the file is made from the account and the short name of the language
    const uint32_t shortName = Call(ctx, base, language_get_short_name, language, 0u);
    Call(ctx, base, text_print_256, file, kOfferPath, h3::native::Whole{account}, shortName);
    Store32(numbers + 4, 0);
    Store32(numbers + 12, 1);
    Store32(numbers, 2);
    Call(ctx, base, wanted_file_end, kOfferRequest);
    Call(ctx, base, wanted_file_set, kOfferRequest, file);
    return 1;
})

// Reads the answer of the server about a player's subscription, when it was loaded: how it stands, and the texts that the menus show about it.
// Tells the player when a subscription has just begun.
//   In:  r3 record: the record {the user, .., +12 how many answers have come, +16 loads, +20 (byte) all of it is there, +24 how it stands: 1
//        never subscribed, 2 subscribed, 3 the subscription goes on by itself, 4 it has ended, 0 not known, .., +32 the number of the next
//        offer, +40 eight texts, 512 bytes each, +4136 since when (seconds since 1970), +4144 a number made from the answer}
//        r5 isWanted: 0 = forget it all
//        r6 notReady: what to give back as long as it loads
//   Out: r3 = 0, or that number
// (name unconfirmed)
H3_REPLACE_INT(824A4390, offer_page_read, {
    constexpr uint32_t kNever = 1, kSubscribed = 2, kRenews = 3, kExpired = 4, kTexts = 8, kTextBytes = 512;
    const uint32_t record = ctx.r3.u32, isWanted = ctx.r5.u32, notReady = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 592);
    // Nobody wants it any more
    if (!True(isWanted))
    {
        Call(ctx, base, wanted_file_end, kOfferRequest);
        Store8(record + 20, 0);
        Store32(record + 24, 0);
        Store32(record + 16, 0);
        return 0;
    }
    const uint32_t dataAt = frame.Address(24), bytesAt = frame.Address(16);
    // Has the file come?
    Store32(dataAt, 0);
    Store32(bytesAt, 0);
    const uint32_t fileState = Call(ctx, base, wanted_file_get_state, kOfferRequest, dataAt, bytesAt);
    if (fileState == 1)
        return notReady;
    const uint32_t data = Load32(dataAt);
    if (fileState != 2 || data == 0)
        return 0;
    // The answer is a text with lines such as "Status: Subscribed". The reader: {where it begins, +4 where it is, +8 how many bytes}
    const uint32_t reader = frame.Address(0), seconds = frame.Address(16), status = frame.Address(32);
    const uint32_t oldStatus = Load32(record + 24), bytes = Load32(bytesAt);
    Store32(reader, data);
    Store32(reader + 4, data);
    Store64(seconds, 0);
    Store16(status, 0);
    Store32(reader + 8, bytes);
    const auto ReadText = [&](uint32_t word, uint32_t to) { return True(Call(ctx, base, server_text_get, reader, word, to)); };
    const auto ReadLongNumber = [&](uint32_t word, uint32_t to) {
        return True(Call(ctx, base, text_reader_get_long_number, reader, word, to));
    };
    bool isComplete = ReadText(kWordStatus, status);
    if (isComplete)
    {
        const uint32_t words[] = {kStatusNeverSubscribed, kStatusSubscribed, kStatusSubscribedRenew, kStatusExpired};
        uint32_t found = 0;
        for (uint32_t i = 0; i < 4 && found == 0; ++i)
            if (Call(ctx, base, game_wcsncmp, status, words[i], 256u) == 0)
                found = i + 1;
        Store32(record + 24, found);
        isComplete = found != 0;
    }
    // All the others must be there, too; the reading ends at the first one that isn't
    isComplete = isComplete && ReadLongNumber(kWordNextOffer, record + 32);
    const uint32_t texts[] = {kWordHeadquartersButton, kWordHeadquartersMessage, kWordFileShareButton, kWordFileShareMessage, kWordFileShareHelp,
        kWordJustSubscribedMessage, kWordCurrentlySubscribedMessage, kWordOverQuotaMessage};
    for (uint32_t i = 0; i < kTexts; ++i)
        isComplete = isComplete && ReadText(texts[i], record + 40 + i * kTextBytes);
    isComplete = isComplete && ReadLongNumber(kWordSubscriptionSeconds, seconds)
        && True(Call(ctx, base, text_reader_get_number, reader, kWordSubscriptionHash, record + 4144));
    // Note what has come, even if something is missing
    Store8(record + 20, isComplete ? 1 : 0);
    Store64(record + 4136, Load64(seconds));
    Store32(record + 12, Load32(record + 12) + 1);
    // The subscription has just begun: show the text for that, the sixth
    const uint32_t newStatus = Load32(record + 24);
    if ((oldStatus == kNever || oldStatus == kExpired) && (newStatus == kSubscribed || newStatus == kRenews))
    {
        const uint32_t message = record + 40 + 5 * kTextBytes;
        if (int32_t(Call(ctx, base, ustrnlen_256, message)) > 0)
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBnetJustSubscribedCustomMessage, 0u, message, Load32(record), 0u, 1u);
    }
    return 0;
})

// Looks whether the search for things that can be bought is over, and notes the first one that was found.
//   In:  r3 page: the page {.., +4148, +4152 (byte) 1 = found, +4156 its number, +4160 how many}
//        r5 isWanted: 0 = stop it
//        r6 notReady: what to give back as long as it runs
//   Out: r3 = 2 if something was found, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(824A47D0, content_page_read, {
    const uint32_t page = ctx.r3.u32, isWanted = ctx.r5.u32, notReady = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsDone = 4, kHasFailed = 5;  // states of the search
    constexpr uint32_t kFound = 2;
    // Nobody wants it any more: stop
    if (!True(isWanted))
    {
        Call(ctx, base, system_task_let_run_alone, kContentRequest);
        Store32(page + 4148, 0);
        return 0;
    }
    const uint32_t state = SignedShort(kContentRequestState);
    if (state == kHasFailed)
        return 0;
    if (state != kIsDone)
        return notReady;
    // The first thing of which there is one at least {its number, how many}. The message that asks to wait for it goes away
    const uint32_t count = Load32(kContentCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        if (Load32(kContentCounts + i * 8) == 0)
            continue;
        Call(ctx, base, player_message_remove, kPlayerMessages, alerts::kBnetBoughtSubscriptionWaitForDownload, Load32(kContentUser), 0u);
        Store8(page + 4152, 1);
        Store32(page + 4156, Load32(kContentNumbers + i * 8));
        Store32(page + 4160, Load32(kContentCounts + i * 8));
        break;
    }
    return Load8(page + 4152) != 0 ? kFound : 0;
})

// Lets the console show something from its shop.
//   In:  r3 page: the page {the user, .., +4172 (byte) 1 = asked}
//        r4 product: which one, a number with 64 bits
//   Out: r3 = whether it was begun
// (name unconfirmed)
H3_REPLACE_INT(824A48E8, shop_page_show, {
    const uint32_t page = ctx.r3.u32;
    const uint64_t product = ctx.r4.u64;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kNotKnownYet = 0x80004005;  // the console's number for "an error that isn't described"
    // Not while the console is still busy with the last one
    const uint32_t state = SignedShort(kShopRequestState);
    if (state == 1 || state == 2 || state == 3)
        return 0;
    Store32(kContentUser, Load32(page));
    Store64(kShopNumber, product);
    Store32(kShopResult, kNotKnownYet);
    const uint32_t isBegun = Call(ctx, base, shared_places_add, kShopRequest);
    Store8(page + 4172, 1);
    return isBegun;
})

// The settings of a profile were read from the console: takes them over, or notes that the profile must be written anew.
//   In:  r3 work: the work {.., +12 which user}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A4A20, profile_read_finished, {
    constexpr uint32_t kReadBytes = 360, kUserBytes = 2512, kSettingBytes = 40, kAllSettings = 13;
    constexpr uint32_t kOwnSetting = 0x63E83FFF, kFromProfile = 2, kIsData = 6;  // which one it is, where it comes from, the kind of its value
    constexpr uint32_t kOwnBytes = 304, kOwnVersion = 15;
    constexpr uint32_t kWasRead = 512, kMustBeWritten = 1024;  // bits of a profile
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, lock_take, 24u);
    // What the console has read: {how many, +4 the settings, 40 bytes each {where from, .., +16 which one, .., +24 (byte) kind of value, .., +32
    // how many bytes, +36 where}}
    const uint32_t read = kProfileReads + Load32(work + 12) * kReadBytes, settings = Load32(read);
    Store32(read, 0);
    const uint32_t profile = kUserSettingsKept + Load32(work + 12) * kUserBytes, oldBits = Load32(profile);
    const bool hasAll = Load32(settings) >= kAllSettings;
    if (hasAll)
        Store32(profile, oldBits & ~kMustBeWritten);
    const auto MustBeWritten = [profile] { Store32(profile, Load32(profile) | kMustBeWritten); };
    // Look for the game's own setting: 304 bytes that only this game understands
    const uint32_t count = Load32(settings);
    uint32_t data = 0, bytes = 0;
    bool isFound = false;
    for (uint32_t i = 0; i < count && !isFound; ++i)
    {
        const uint32_t setting = Load32(settings + 4) + i * kSettingBytes;
        if (Load32(setting + 16) != kOwnSetting || Load32(setting) != kFromProfile || Load8(setting + 24) != kIsData)
            continue;
        isFound = true;
        bytes = Load32(setting + 32);
        data = int32_t(bytes) > 0 ? Load32(setting + 36) : 0;
    }
    if (data == 0 && (isFound || (oldBits & kWasRead) != 0))
        MustBeWritten();
    if (hasAll)
    {
        // Use the game's own settings, unless they are old or damaged. Without them the console's usual settings for games count
        const bool isGood = data != 0 && bytes == kOwnBytes && Load32(data) == kOwnVersion;
        if (isGood)
        {
            Call(ctx, base, profile_apply, data, profile);
            Store32(profile, Load32(profile) | kWasRead);
        }
        else
        {
            if (data != 0)
                MustBeWritten();
            Call(ctx, base, profile_apply_console_settings, profile, settings);
        }
        Call(ctx, base, profile_take_console_settings, profile, settings);
    }
    else
        MustBeWritten();
    Call(ctx, base, shared_heap_free, settings);
    Add(base, kTasksLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
})

namespace
{
    // The four users' profiles are read and written in the background. Only one thread at a time may use what is noted about it: this lets it go
    uint32_t ReleaseTasks(PPCContext& ctx, uint8_t* base)
    {
        Add(base, kTasksLockDepth, -1);
        return Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
    }
    constexpr uint32_t kTasks = 24, kReadBytesOfUser = 360, kBytesOfUser = 2512;

}

// The settings of a profile couldn't be read: tells it with a message, and notes that they must be written anew.
//   In:  r3 work: the work {.., +12 which user}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A4C80, profile_read_failed, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kMustBeWritten = 1024;
    // There is a message for each controller
    const uint32_t messages[] = {alerts::kPlayerProfileReadFailedController0, alerts::kPlayerProfileReadFailedController1,
        alerts::kPlayerProfileReadFailedController2, alerts::kPlayerProfileReadFailedController3};
    const uint32_t user = Load32(work + 12);
    Call(ctx, base, player_message_show, kPlayerMessages, messages[user < 4 ? user : 0], 0u, 0u, user, 0u, 1u);
    Call(ctx, base, lock_take, kTasks);
    // The memory for what would have been read isn't needed any more
    const uint32_t readAt = kProfileReads + Load32(work + 12) * kReadBytesOfUser, settings = Load32(readAt);
    Store32(readAt, 0);
    const uint32_t profile = kUserSettingsKept + Load32(work + 12) * kBytesOfUser;
    Store32(profile, Load32(profile) | kMustBeWritten);
    Call(ctx, base, shared_heap_free, settings);
    return ReleaseTasks(ctx, base);
})

// Reading a profile was stopped: gives back the memory, and uses the settings that are there.
//   In:  r3 the work: {.., +12 which user}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A4DA0, profile_read_stopped, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, lock_take, kTasks);
    if (const uint32_t settings = Load32(kProfileReads + Load32(work + 12) * kReadBytesOfUser); settings != 0)
    {
        Call(ctx, base, shared_heap_free, settings);
        Store32(kProfileReads + Load32(work + 12) * kReadBytesOfUser, 0);
    }
    // Three marks of the profile go away (what each means isn't known), and the way in which the player plays is set from it
    const uint32_t profile = kUserSettingsKept + Load32(work + 12) * kBytesOfUser;
    Store32(profile, Load32(profile) & ~0x160u);
    Call(ctx, base, user_apply_controls, profile);
    return ReleaseTasks(ctx, base);
})

// Makes the work for reading and for writing the profiles of the four users.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A4F20, profile_work_initialize, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUsers = 4;
    // {functions, +4 (2 bytes) its state, +6 (2 bytes), ..}
    const auto MakeWork = [&](uint32_t bytes, uint32_t functions) {
        const uint32_t work = Call(ctx, base, shared_heap_allocate, bytes);
        if (work != 0)
        {
            Store16(work + 4, 0);
            Store16(work + 6, 0);
            Store32(work, functions);
        }
        return work;
    };
    Call(ctx, base, lock_take, kTasks);
    Call(ctx, base, memory_fill, kProfileReads, 0u, kUsers * kReadBytesOfUser);
    // Two for each user: one reads and one writes
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        Store32(kProfileReadWork + user * kReadBytesOfUser, MakeWork(24, kReadFunctions));
        Store32(kProfileWriteWork + user * kReadBytesOfUser, MakeWork(16, kWriteFunctions));
    }
    return ReleaseTasks(ctx, base);
})

// Gives back the work for reading and for writing the profiles.
// (name unconfirmed)
H3_REPLACE_INT(824A5018, profile_work_dispose, {
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kUsers = 4;
    // Its first function takes it apart; then the memory goes back
    const auto DeleteWork = [&](uint32_t at) {
        const uint32_t work = Load32(at);
        if (work == 0)
            return;
        CallMethod(ctx, base, work, 0, 0u);
        Call(ctx, base, shared_heap_free, work);
        Store32(at, 0);
    };
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        // Take the lock; it is let go after each user, so that others don't wait long
        Call(ctx, base, __imp__RtlEnterCriticalSection, kTasksLock);
        Exchange(base, kTasksLockOwner, TlsSlot(ctx, tls::kThreadIndex));
        Add(base, kTasksLockDepth, 1);
        const uint32_t offset = user * kReadBytesOfUser;
        if (const uint32_t settings = Load32(kProfileReads + offset); settings != 0)
        {
            Call(ctx, base, shared_heap_free, settings);
            Store32(kProfileReads + offset, 0);
        }
        DeleteWork(kProfileReadWork + offset);
        DeleteWork(kProfileWriteWork + offset);
        ReleaseTasks(ctx, base);
    }
    return ctx.r3.u32;
})

// Deletes all pictures that come from files; waits for those that are still being unpacked.
//   In:  r3 pictures: the store {the table, +4 memory}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A6330, dynamic_pictures_delete_all, {
    const uint32_t pictures = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kPictures = 20;  // the lock
    constexpr uint32_t kIsBeingUnpacked = 1;
    const auto Release = [&] {
        Add(base, kPictureLockDepth, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kPictureLock);
    };
    // Always the first one of the table, until none is left. The lock is let go in between, since another thread may need it to finish a picture
    const uint32_t search = frame.Address(4), handleAt = search + 4;
    for (;;)
    {
        Call(ctx, base, lock_take, kPictures);
        BeginTableSearch(search, Load32(pictures));
        // {.., +8 its state, +12 what the chip uses, .., +72 (byte), .., +84 memory}
        const uint32_t picture = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), picture);
        if (picture != 0 && Load32(picture + 8) != kIsBeingUnpacked)
        {
            Call(ctx, base, dynamic_picture_give_back, picture + 12);
            Call(ctx, base, lock_take, kPictures);
            if (const uint32_t memory = Load32(picture + 84); memory != 0)
            {
                Call(ctx, base, menu_memory_free, memory);
                Store32(picture + 84, 0);
            }
            Store8(picture + 72, 0);
            Release();
            Call(ctx, base, datum_delete, Load32(pictures), Load32(handleAt));
        }
        Release();
        if (picture == 0)
            break;
        // Let the other threads work a little, then look again
        Call(ctx, base, SwitchToThread);
    }
    // Now the memory of the store itself
    const uint32_t memory = Load32(pictures + 4);
    if (memory == 0)
        return 0;
    const uint32_t freed = Call(ctx, base, menu_memory_free, memory);
    Store32(pictures + 4, 0);
    return freed;
})

// Unpacks a picture from a file into its place in the store.
//   In:  r3 pictures: the store {the table, +4 and +8 memory}
//        r4 picture: the picture's handle
//        r5 data: the packed picture
//        r6 size: how many bytes
//        r7 shape: which shape the picture has on the screen: 0 that of the file, 1 and 2 wide (16 to 9)
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824A64E8, dynamic_picture_unpack, {
    const uint32_t pictures = ctx.r3.u32, picture = ctx.r4.u32, data = ctx.r5.u32, size = ctx.r6.u32, shape = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kPictures = 20;  // the lock
    constexpr uint32_t kIsBeingUnpacked = 1, kIsThere = 2;
    Call(ctx, base, lock_take, kPictures);
    // Its place in the table {(2 bytes) the upper half of its handle, .., +8 its state, +12 what the chip uses, ..}, if it still exists
    const uint32_t table = Load32(pictures), index = picture & 0xFFFF;
    uint32_t entry = 0;
    if (picture != kNone && int32_t(index) < int32_t(Load32(table + 56)))
    {
        const uint32_t place = Load32(table + 68) + Load32(table + 36) * index;
        if (const uint32_t mark = SignedShort(place); mark != 0 && mark == uint32_t(int32_t(picture) >> 16))
        {
            // Meanwhile nobody may delete it
            Store32(place + 8, kIsBeingUnpacked);
            entry = place;
        }
    }
    Call(ctx, base, lock_release, kPictures);
    if (entry == 0)
        return 0;
    // This takes long, so others may use the store in the meantime
    const uint32_t isUnpacked = Call(ctx, base, dynamic_picture_fill, entry + 12, 0u, data, size, Load32(pictures + 4), Load32(pictures + 8), shape);
    Call(ctx, base, lock_take, kPictures);
    Store32(entry + 8, True(isUnpacked) ? kIsThere : 0);
    Call(ctx, base, lock_release, kPictures);
    return isUnpacked;
})

// Writes one of the five numbers about a kind of object for the level editor: how many stand there, the most and the fewest that there may be,
// how many there are in all, and what the most of them cost.
//   In:  r3 the list: {.., +8 its data, +12 its screen}
//        r4 line: which line
//        r5 name: which text
//        r6 textAt: where to put the text
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(824A6A00, forge_budget_get_text, {
    constexpr uint32_t kBudgetPlaced = menu::kBudgetPlaced;  // budget_placed, then ..maximum, ..minimum, ..total and ..total_price
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Store16(textAt, 0);
    if (line == kNone || name != names::kValue)
        return 0;
    const uint32_t data = Load32(list + 8);
    Store32(frame.Address(8), kNone);
    const uint32_t isKnown = CallMethod(ctx, base, data, 52, line, names::kName, frame.Address(8));
    // Which kind of object the line stands for.
    if (!True(isKnown))
        return 0;
    const uint32_t kind = Load32(Load32(list + 12) + 6792);
    if (kind == kNone)
        return 0;
    const uint32_t lineName = Load32(frame.Address(8));
    const uint32_t lineNumber = lineName - kBudgetPlaced;
    if (lineNumber > 4)
        return 0;
    if (lineNumber == 4)
    {
        // The price of all, with the name of the money
        Store16(textAt, 0);
        const uint32_t settings = Call(ctx, base, user_interface_shared_globals_get);
        if (settings != 0)
        {
            const uint32_t texts = Load32(settings + 28);
            if (texts != kNone)
                Call(ctx, base, text_list_read, texts, names::kHaloCurrency, textAt);
        }
        const uint32_t offset = kind * 12;
        const uint32_t kindEntry = offset + TlsSlot(ctx, tls::kGameEngineGlobals);
        const uint32_t count = Load8(kindEntry + 54217);
        const double price = Real(kindEntry + 54220);
        Call(ctx, base, wide_text_print_more, textAt, kNumberFormat,
            ToWhole(Single(Single(double(count)) * price)));
        return 0;
    }
    // For each kind of object 12 bytes: {the fewest, the most, how many stand there, how many in all, the price}
    constexpr uint32_t kPlaces[] = { 54218, 54217, 54216, 54219 };
    const uint32_t entry = kind * 12 + TlsSlot(ctx, tls::kGameEngineGlobals);
    Call(ctx, base, wide_text_print_1024, textAt, kNumberFormat, uint32_t(Load8(entry + kPlaces[lineNumber])));
    return 0;
})

// Looks in the level editor which objects can still be made: the lines of the others get dark, because there are enough of them already or too
// little money is left.
//   In:  r3 screen: the screen {.., +6792 which list}
//        r4 time: the time of the menus
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A7D50, forge_object_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSetIsUsable = 32, kIsActive = 60;
    Call(ctx, base, screen_update_and_check_user, screen, time);
    Call(ctx, base, screen_change_shown_part, screen, 0u, Load32(screen + 6792));
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(screen + 6792));
    if (list == 0)
        return 0;
    // Until the player uses the list, the light stays on the line that its data asks for
    if (!True(CallMethod(ctx, base, list, kIsActive)))
        if (const uint32_t lines = Call(ctx, base, list_widget_get_data, list); lines != 0)
            Call(ctx, base, list_go_to_data_line, screen, list, CallMethod(ctx, base, lines, 24), 1u, 0u);
    CallMethod(ctx, base, list, kSetIsUsable, 1u);
    // Go through the lines that can be seen. Each stands for an object {what it costs, +4 which object, +8 bits}, 12 bytes
    const uint32_t lines = Call(ctx, base, list_widget_get_data, list);
    const auto Rules = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0;
        line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        const uint32_t number = CallMethod(ctx, base, line, 20);
        if (number == kNone)
            continue;
        const uint32_t data = lines + number * 12, object = Load32(data + 272), bits = Load32(data + 276);
        Store32(frame.Address(0), Load32(data + 268));
        Store32(frame.Address(8), bits);
        // What the map says about this object {(byte) at least, +1 (byte) as many are paid already, +2 (byte) placed, +3 (byte) allowed, +4 the
        // price}
        const uint32_t which = Call(ctx, base, map_variant_find_quota, Rules() + 120, object);
        if (which == kNone)
            continue;
        const uint32_t quota = Rules() + 54216 + which * 12, placed = Load8(quota + 2);
        if (placed >= Load8(quota + 3))
            CallMethod(ctx, base, line, kSetIsUsable, 0u);
        // {.., +408 the money, +412 what is spent}
        else if (Single(Real(Rules() + 412) + Real(quota + 4)) > Real(Rules() + 408) && Load8(quota + 1) <= placed)
            CallMethod(ctx, base, line, kSetIsUsable, 0u);
    }
    return 0;
})

// Writes the price of a line of the list with the objects, with the sign for the game's money in front of it.
//   In:  r3 list: the list {.., +276 the prices of its lines, 12 bytes for each, .., +1036 how many}
//        r4 line: which line
//        r5 name: which text
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A8470, forge_price_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Only the price is written here
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 1036)) || name != menu::kItemCost)
        return 0;
    Store16(textAt, 0);
    // The sign for the money is a text of the menus
    if (const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get); globals != 0)
        if (const uint32_t texts = Load32(globals + 28); texts != kNone)
            Call(ctx, base, text_list_read, texts, names::kHaloCurrency, textAt);
    Call(ctx, base, wide_text_print_more, textAt, kNumberFormat, ToWhole(Real(list + 276 + line * 12)));
    return 1;
})

// Writes further text behind a text of at most 1023 letters.
//   In:  r3 the text
//        r4 format: how it is written; further arguments follow
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824A86E0, wide_text_print_more, {
    const uint32_t text = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 48);
    // Print behind what is there, and always end the text
    const uint32_t length = Call(ctx, base, wide_text_get_length, text);
    const uint32_t byteLength = length << 1;
    const uint32_t end = byteLength + text;
    const uint32_t roomLeft = 1024 - length;
    Call(ctx, base, crt_wide_print, end, roomLeft - 1, kNone, format, moreArguments);
    Store16((roomLeft << 1) + end - 2, 0);
    return text;
})

// Keeps the main menu up to date: who is signed in, whether something is missing, and which lines it has.
//   In:  r3 screen: the screen {.., +6792 the state, .., +6798 (byte) which controllers are used, +6799 the names of the users, 32 bytes}
//        r4 time: the time of the menus
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A8E88, main_menu_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kNamesBytes = 32, kFourthBit = 3;
    // Are other controllers used than before, or other users there?
    const uint32_t mask = Call(ctx, base, controllers_get_active_mask, frame.Address(0)), oldMask = Load8(screen + 6798);
    Store8(screen + 6798, mask);
    bool isChanged = oldMask != (mask & 0xFF);
    const uint32_t oldUsers = screen + 6799, users = frame.Address(16);
    Call(ctx, base, main_menu_remember_users, screen, users);
    if (CompareBytes(users, oldUsers, kNamesBytes) != 0)
    {
        Call(ctx, base, memory_copy, oldUsers, users, kNamesBytes);
        isChanged = true;
    }
    // A test version of the game shows a page first whose conditions must be accepted (the finished game isn't one)
    const auto IsTestVersion = [] { return Load8(kIsTestVersion) != 0; };
    const auto IsAccepted = [] { return Load8(kTestNoticeWasRead) != 0; };
    const auto ShortFilmRuns = [] { return Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0; };
    if (IsTestVersion() && !IsAccepted())
    {
        if (Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kAlphaLegal) == 0)
            if (const uint32_t request = Call(ctx, base, menu_memory_allocate, 60u); request != 0)
            {
                Call(ctx, base, screen_request_construct, request, menu::kAlphaLegal, 255u, 4u, Load32(screen + 64));
                Store32(request + 48, Load32(screen + 200));
                Call(ctx, base, menu_message_post, request);
            }
    }
    // The picture may come up again as soon as it is all dark and nothing else is shown
    else if (!ShortFilmRuns() && Load8(kLoadingPicture) == 0 && Real(kMenuFade) == Real(kOne))
        Store8(kMenuFadeIsOn, 0);
    // The part of the screen for players who are in the network, or the one for those who aren't
    Call(ctx, base, screen_change_shown_part, screen, 1u, True(Call(ctx, base, console_is_online)) ? menu::kMainMenuOnline : menu::kMainMenuOffline);
    // What this version may do decides which lines there are
    const uint32_t state = !IsTestVersion() ? 1 : IsAccepted() ? Load32(kTestVersionAllows) : 0;
    if (Load32(screen + 6792) != state)
        isChanged = true;
    // Bit 3 waits for the end of a short film; what it is for isn't known
    const uint32_t bits = Load32(kMenuState);
    Barrier();
    if ((bits >> kFourthBit & 1) != 0 && !ShortFilmRuns())
        Call(ctx, base, atomic_set_bit, kMenuState, kFourthBit, 0u);
    if (isChanged)
        Call(ctx, base, main_menu_update_list, screen);
    // The first line looks different when somebody uses a controller
    if (Load8(screen + 6798) != 0)
        if (const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kMainMenu); list != 0)
            if (const uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0)
                Call(ctx, base, widget_set_alternative_look, line, 1u);
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})
