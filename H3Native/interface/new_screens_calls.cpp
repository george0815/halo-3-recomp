// Makes the screens of the menus: every screen has its own size, its own functions and its own first values.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses. The names of the screens are the ones of the game.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8239DC80, text_request_initialize);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(8239EBC8, keyboard_task_begin);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(8247F640, user_interface_find_screen);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(824912A0, boot_betrayer_screen_construct);
H3_GAME_FUNCTION(824977D0, lobby_screen_new);
H3_GAME_FUNCTION(824AB780, map_editor_screen_new);
H3_GAME_FUNCTION(824AFFD8, file_share_screen_construct);
H3_GAME_FUNCTION(824C0F38, choosing_screen_construct);
H3_GAME_FUNCTION(824C6390, wanted_small_file_construct);
H3_GAME_FUNCTION(824C7778, selection_screen_new);
H3_GAME_FUNCTION(824CD628, user_screen_construct);
H3_GAME_FUNCTION(824D3878, game_options_screen_new);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kWantedFile = 0x82044674;  // table of functions
    constexpr uint32_t kTextFlags = 256;

    void SetZero(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t size) { Call(ctx, base, memory_fill, to, 0u, size); }
    // Makes a part of the screen that loads a file into a buffer behind itself
    void MakeFile(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t size)
    {
        Call(ctx, base, wanted_file_construct, file, file + 1680, size);
        Store32(file, kWantedFile);
    }
    uint32_t FindTexts(PPCContext& ctx, uint8_t* base, uint32_t name, uint32_t count)
    {
        return Call(ctx, base, keyboard_task_begin, name, count, kNone, 0u, 0u, 0u, kTextFlags);
    }

    // What some screens need besides their first values
    using Setup = void (*)(PPCContext& ctx, uint8_t* base, uint32_t screen);
    void AddStartMenuFiles(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        MakeFile(ctx, base, screen + 6920, 2721);
        Store32(screen + 6920 + 4404, Load32(screen + 6920 + 1676));
        Store32(screen + 6920 + 4408, 0);
        Store32(screen + 6920 + 4412, 0);
        MakeFile(ctx, base, screen + 11336, 0xF000);
    }
    void AddFileShareTexts(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        constexpr uint32_t kName = 0x82051730;
        Call(ctx, base, text_request_initialize, screen + 7352);
        Store32(screen + 9472, FindTexts(ctx, base, kName, 223));
    }
    void AddScreenshotList(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        SetZero(ctx, base, screen + 8324, 19600);
        Store32(screen + 27928, FindTexts(ctx, base, 0x820518F0, 135));
    }
    void AddScreenshotTexts(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Store32(screen + 6796, FindTexts(ctx, base, 0x82051CE8, 33));
    }
    void AddAppearanceTexts(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Store32(screen + 6920, FindTexts(ctx, base, 0x820524B0, 29));
    }
    void AddFilmTexts(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Store32(screen + 6800, FindTexts(ctx, base, 0x82055CC0, 213));
    }
    void AddViewerFiles(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        MakeFile(ctx, base, screen + 7116, 4096);
        MakeFile(ctx, base, screen + 12892, 0x4D800);
    }
    // It closes after two seconds
    void AddEndTime(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Store32(screen + 6796, Call(ctx, base, system_milliseconds) + 2000);
    }
    void ClearPlayers(PPCContext& ctx, uint8_t* base, uint32_t screen) { SetZero(ctx, base, screen + 6804, 128); }
    void AddLobbyFiles(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Call(ctx, base, wanted_small_file_construct, screen + 6800);
        MakeFile(ctx, base, screen + 10964, 0x19000);
    }
    void AddOptionFiles(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        MakeFile(ctx, base, screen + 6792, 0x19000);
        Call(ctx, base, wanted_small_file_construct, screen + 110872);
    }
    void AddSmallFile(PPCContext& ctx, uint8_t* base, uint32_t screen) { Call(ctx, base, wanted_small_file_construct, screen + 6792); }
    void ClearDetails(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        SetZero(ctx, base, screen + 6800, 5064);
        Call(ctx, base, list16_initialize, screen + 6800);
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t player = screen + 11864 + i * 272;
            SetZero(ctx, base, player, 200);
            SetZero(ctx, base, player + 200, 72);
            Store32(player + 236, kNone);
            Store32(player + 232, kNone);
        }
        SetZero(ctx, base, screen + 6800, 5064);
    }
    // The results of a match look different in the campaign and in a film
    void SetReportKind(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        constexpr uint32_t kCampaign = 1;
        uint32_t kind = 2;
        if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign)
            kind = Call(ctx, base, match_statistics_get) != 0 ? 1 : 0;
        Store32(screen + 6796, kind);
    }
    void AddSearchFiles(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        Call(ctx, base, wanted_small_file_construct, screen + 7040);
        MakeFile(ctx, base, screen + 11200, 10401);
        Store32(screen + 11200 + 12084, Load32(screen + 11200 + 1676));
        SetZero(ctx, base, screen + 6792, 248);
    }

    // A value that a new screen starts with
    struct FirstValue
    {
        uint32_t offset, size, value;
    };
    constexpr FirstValue Word(uint32_t offset, uint32_t value = 0) { return { offset, 4, value }; }
    constexpr FirstValue Half(uint32_t offset, uint32_t value = 0) { return { offset, 2, value }; }
    constexpr FirstValue Byte(uint32_t offset, uint32_t value = 0) { return { offset, 1, value }; }
    struct Screen
    {
        uint32_t name, size;
        PPCFunc* make;       // some have their own function for all of this, the others have the rest of this list
        uint32_t functions;  // table of its functions
        FirstValue values[16];
        Setup setup;
    };
    constexpr Screen kScreens[] = {
        { menu::kErrorOk, 6808, nullptr, 0x82050B20, { Word(6792, kNone), Word(6796, 0xFFFF0000), Word(6800, kNone) }, nullptr },  // error_ok
        { menu::kMainMenu, 6840, nullptr, 0x82050BE8, { Word(6792), Byte(6796), Byte(6797), Byte(6798), Word(6832) }, nullptr },  // main_menu
        { menu::kStartMenu, 7000, lobby_screen_new, 0, {}, nullptr },  // start_menu
        // start_menu_game_campaign
        { menu::kStartMenuGameCampaign, 6920, nullptr, 0x82050D38, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        // start_menu_game_multiplayer
        { menu::kStartMenuGameMultiplayer, 7496, nullptr, 0x82050E48, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        { menu::kStartMenuGameEditor, 0x1E0D8, map_editor_screen_new, 0, {}, nullptr },  // start_menu_game_editor
        // start_menu_game_saved_film
        { menu::kStartMenuGameSavedFilm, 6928, nullptr, 0x820510C0, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        // start_menu_hq
        { menu::kStartMenuHq, 0x122E8, nullptr, 0x820511D8, { Word(6908), Word(6912), Word(6916, kNone), Word(11328), Word(11332), Byte(74456),
          Word(74460), Word(74464) }, AddStartMenuFiles },
        // start_menu_hq_service_record
        { menu::kStartMenuHqServiceRecord, 6920, nullptr, 0x82051308, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        { menu::kStartMenuHqServiceRecordFileShare, 31504, file_share_screen_construct, 0, {}, nullptr },  // start_menu_hq_service_record_file_share
        // start_menu_hq_service_record_file_share_bungie
        { menu::kStartMenuHqServiceRecordFileShareBungie, 31504, file_share_screen_construct, 0, {}, nullptr },
        // start_menu_hq_service_record_file_share_choose_category
        { menu::kStartMenuHqServiceRecordFileShareChooseCategory, 6824, nullptr, 0x82051668, {}, nullptr },
        // start_menu_hq_service_record_file_share_choose_item
        { menu::kStartMenuHqServiceRecordFileShareChooseItem, 10008, nullptr, 0x820517B8, { Word(6824), Word(6828), Byte(7096), Word(9992, kNone),
            Word(9996), Word(10000),
          Word(10004) }, AddFileShareTexts },
        // start_menu_hq_service_record_file_share_item_selected
        { menu::kStartMenuHqServiceRecordFileShareItemSelected, 27968, nullptr, 0x82051988, { Word(7216), Word(7220), Word(7224), Word(7228),
            Word(7232, kNone), Word(7272),
          Word(7276), Byte(8304), Half(8312), Half(8314), Word(8308, 0x82045838), Word(8316, kNone), Word(8320, kNone), Word(27924),
          Word(27932) }, AddScreenshotList },
        // start_menu_hq_screenshots
        { menu::kStartMenuHqScreenshots, 6928, nullptr, 0x82051B98, { Word(6908), Word(6912), Word(6916, kNone), Word(6920, kNone), Word(6924) },
            nullptr },
        // start_menu_hq_screenshots_item_options
        { menu::kStartMenuHqScreenshotsItemOptions, 7112, nullptr, 0x82051D50, { Word(6792, kNone), Word(7088), Word(7092), Word(7096, kNone),
            Word(7100, kNone),
          Word(7104, kNone) }, AddScreenshotTexts },
        // start_menu_hq_transfers
        { menu::kStartMenuHqTransfers, 6920, nullptr, 0x82051E18, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        { menu::kStartMenuHqTransfersItemSelected, 7120, nullptr, 0x82051F58, {}, nullptr },  // start_menu_hq_transfers_item_selected
        { menu::kStartMenuSettings, 6920, nullptr, 0x82052090, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },  // start_menu_settings
        // start_menu_settings_controls
        { menu::kStartMenuSettingsControls, 6920, nullptr, 0x820521D0, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        // start_menu_settings_controls_button
        { menu::kStartMenuSettingsControlsButton, 6920, nullptr, 0x82052310, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        // start_menu_settings_controls_thumbstick
        { menu::kStartMenuSettingsControlsThumbstick, 6920, nullptr, 0x820523E0, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        // start_menu_settings_appearance
        { menu::kStartMenuSettingsAppearance, 6928, nullptr, 0x82052540, { Word(6908), Word(6912), Word(6916, kNone) }, AddAppearanceTexts },
        // start_menu_settings_appearance_model
        { menu::kStartMenuSettingsAppearanceModel, 6920, nullptr, 0x82052680, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) },
            nullptr },
        // start_menu_settings_appearance_emblem
        { menu::kStartMenuSettingsAppearanceEmblem, 6920, nullptr, 0x82052830, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        // start_menu_settings_appearance_colors
        { menu::kStartMenuSettingsAppearanceColors, 6920, nullptr, 0x820529B0, { Word(6908), Word(6912), Word(6916, kNone) }, nullptr },
        // start_menu_settings_voice
        { menu::kStartMenuSettingsVoice, 6920, nullptr, 0x82052B40, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        // start_menu_settings_camera
        { menu::kStartMenuSettingsCamera, 6920, nullptr, 0x82052CB8, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        // start_menu_settings_display
        { menu::kStartMenuSettingsDisplay, 6928, nullptr, 0x82052E38, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel),
            Word(6920, kNone) }, nullptr },
        // start_menu_settings_film_autosave
        { menu::kStartMenuSettingsFilmAutosave, 6920, nullptr, 0x82052FC0, { Word(6908), Word(6912), Word(6916, menu::kAConfirmBCancel) }, nullptr },
        { menu::kScreenshotsViewer, 6808, nullptr, 0x82053130, { Word(6796), Word(6800, kNone) }, nullptr },  // screenshots_viewer
        { menu::kScreenshotsFileSharePreviewer, 0x9E8F0, nullptr, 0x82053200, { Word(7112) }, AddViewerFiles },  // screenshots_file_share_previewer
        { menu::kGuiAlertNonblocking, 7856, nullptr, 0x820532D0, { Byte(6792), Half(6824), Half(7336) }, nullptr },  // gui_alert_nonblocking
        { menu::kGuiAlertToast, 7856, nullptr, 0x820532D0, { Byte(6792), Half(6824), Half(7336) }, nullptr },  // gui_alert_toast
        { menu::kGuiAlertIngameFull, 7856, nullptr, 0x820532D0, { Byte(6792), Half(6824), Half(7336) }, nullptr },  // gui_alert_ingame_full
        { menu::kGuiAlertIngameSplit, 7856, nullptr, 0x820532D0, { Byte(6792), Half(6824), Half(7336) }, nullptr },  // gui_alert_ingame_split
        { menu::kGuiDialogTwoItems, 6848, choosing_screen_construct, 0, {}, nullptr },  // gui_dialog_two_items
        { menu::kGuiDialogFourItems, 6848, choosing_screen_construct, 0, {}, nullptr },  // gui_dialog_four_items
        { menu::kInProgress, 6808, nullptr, 0x820534D0, { Word(6792, kNone), Word(6796, kNone), Byte(6800) }, nullptr },  // in_progress
        { menu::kInProgressMini, 6808, nullptr, 0x820534D0, { Word(6792, kNone), Word(6796, kNone), Byte(6800) }, nullptr },  // in_progress_mini
        { menu::kInProgressMiniMe, 6808, nullptr, 0x820534D0, { Word(6792, kNone), Word(6796, kNone), Byte(6800) }, nullptr },  // in_progress_mini_me
        { menu::kSpartanMilestoneDialog, 6800, nullptr, 0x82053598, { Word(6792), Word(6796) }, AddEndTime },  // spartan_milestone_dialog
        { menu::kSpartanRankDialog, 6808, nullptr, 0x82053660, { Word(6792), Word(6796), Word(6800), Word(6804) }, nullptr },  // spartan_rank_dialog
        { menu::kCampaignSettings, 6792, nullptr, 0x82053728, {}, nullptr },  // campaign_settings
        // campaign_select_difficulty
        { menu::kCampaignSelectDifficulty, 6808, nullptr, 0x820538D0, { Word(6792), Word(6796, kNone), Word(6800, kNone) }, nullptr },
        // campaign_select_level
        { menu::kCampaignSelectLevel, 6808, nullptr, 0x82053998, { Word(6792), Word(6796, kNone), Word(6800, kNone) }, nullptr },
        // pregame_lobby_campaign
        { menu::kPregameLobbyCampaign, 6944, nullptr, 0x82053B68, { Word(6792, kNone), Byte(6796), Byte(6797), Byte(6798), Byte(6799),
            Word(6800, kNone),
          Word(6932, kNone), Word(6936) }, ClearPlayers },
        // pregame_lobby_matchmaking
        { menu::kPregameLobbyMatchmaking, 0x1C178, nullptr, 0x82053D30, { Word(6792, kNone), Byte(6796), Byte(6797), Byte(6798), Byte(6799),
            Word(10960),
          Byte(115044), Word(115048), Half(115052, kNone) }, AddLobbyFiles },
        // pregame_lobby_multiplayer
        { menu::kPregameLobbyMultiplayer, 6800, nullptr, 0x82053E80, { Word(6792, kNone), Byte(6796), Byte(6797), Byte(6798), Byte(6799) }, nullptr },
        // pregame_lobby_mapeditor
        { menu::kPregameLobbyMapeditor, 6800, nullptr, 0x82053F98, { Word(6792, kNone), Byte(6796), Byte(6797), Byte(6798), Byte(6799) }, nullptr },
        // pregame_lobby_theater
        { menu::kPregameLobbyTheater, 6808, nullptr, 0x82054138, { Word(6792, kNone), Byte(6796), Byte(6797), Byte(6798), Byte(6799), Byte(6800) },
          nullptr },
        { menu::kPregameSwitchLobby, 6792, nullptr, 0x82054228, {}, nullptr },  // pregame_switch_lobby
        { menu::kPregameSelection, 7664, selection_screen_new, 0, {}, nullptr },  // pregame_selection
        // pregame_advanced_options_matchmaking
        { menu::kPregameAdvancedOptionsMatchmaking, 0x1C168, nullptr, 0x820544E0, { Half(115044, kNone), Byte(115046) }, AddOptionFiles },
        { menu::kPostgameLobby, 11224, nullptr, 0x820545E8, { Word(11200, kNone), Word(11216, 1), Word(11220) }, AddSmallFile },  // postgame_lobby
        { menu::kPlayerSelect, 7104, user_screen_construct, 0, {}, nullptr },  // player_select
        { menu::kGameBrowser, 6800, nullptr, 0x82054B08, { Word(6792), Word(6796) }, nullptr },  // game_browser
        { menu::kBootBetrayer, 6816, boot_betrayer_screen_construct, 0, {}, nullptr },  // boot_betrayer
        { menu::kBootBetrayerSplitscreen, 6816, boot_betrayer_screen_construct, 0, {}, nullptr },  // boot_betrayer_splitscreen
        { menu::kMaximumPartySize, 6792, nullptr, 0x82054C58, {}, nullptr },  // maximum_party_size
        // game_details
        { menu::kGameDetails, 16752, nullptr, 0x82001FF8, { Half(16220), Half(16222), Word(16216, 0x82044130), Word(16224, kNone), Word(16232),
          Word(16236) }, ClearDetails },
        { menu::kGameOptions, 0x11568, game_options_screen_new, 0, {}, nullptr },  // game_options
        { menu::kAlphaLegal, 6800, nullptr, 0x82054F60, { Word(6792, 0x7FFFFFFF), Byte(6796), Byte(6797) }, nullptr },  // alpha_legal
        { menu::kAlphaMotd, 10896, nullptr, 0x82055028, {}, nullptr },  // alpha_motd
        { menu::kAlphaLockedDown, 6800, nullptr, 0x820550F0, { Word(6792, 0x7FFFFFFF) }, nullptr },  // alpha_locked_down
        { menu::kForgeLegal, 6800, nullptr, 0x820551B8, {}, nullptr },  // forge_legal
        { menu::kCarnageReport, 6808, nullptr, 0x820554C0, { Word(6792), Word(6800, kNone) }, SetReportKind },  // carnage_report
        { menu::kCarnageReportPlayerDetails, 7104, user_screen_construct, 0, {}, nullptr },  // carnage_report_player_details
        { menu::kScoreboard, 6800, nullptr, 0x8204EBB8, { Word(6792), Byte(6796), Byte(221, 1) }, nullptr },  // scoreboard
        { menu::kScoreboardHalf, 6800, nullptr, 0x8204EBB8, { Word(6792), Byte(6796), Byte(221, 1) }, nullptr },  // scoreboard_half
        { menu::kScoreboardPlayerSelect, 7104, user_screen_construct, 0, {}, nullptr },  // scoreboard_player_select
        { menu::kScoreboardPlayerSelectSplitscreen, 7104, user_screen_construct, 0, {}, nullptr },  // scoreboard_player_select_splitscreen
        // matchmaking_searching
        { menu::kMatchmakingSearching, 23344, nullptr, 0x82055730, { Word(23288), Word(23292), Word(23296), Word(23300, kNone), Word(23336) },
          AddSearchFiles },
        { menu::kMatchmakingMatchFound, 7056, nullptr, 0x82055988, { Word(7040), Byte(7044), Word(7048) }, nullptr },  // matchmaking_match_found
        { menu::kSandboxBudgetScreen, 6808, nullptr, 0x82050818, { Word(6800) }, nullptr },  // sandbox_budget_screen
        { menu::kSandboxBudgetScreenSplitscreen, 6808, nullptr, 0x82050818, { Word(6800) }, nullptr },  // sandbox_budget_screen_splitscreen
        { menu::kSandboxObjectsMenu, 6808, nullptr, 0x820508E0, {}, nullptr },  // sandbox_objects_menu
        { menu::kSandboxObjectsMenuSplitscreen, 6808, nullptr, 0x820508E0, {}, nullptr },  // sandbox_objects_menu_splitscreen
        // sandbox_object_properties_panel
        { menu::kSandboxObjectPropertiesPanel, 6800, nullptr, 0x82055A50, { Word(6792), Word(6796, kNone) }, nullptr },
        // sandbox_object_properties_panel_splitscreen
        { menu::kSandboxObjectPropertiesPanelSplitscreen, 6800, nullptr, 0x82055A50, { Word(6792), Word(6796, kNone) }, nullptr },
        // observer_camera_list_screen
        { menu::kObserverCameraListScreen, 6800, nullptr, 0x8204E800, { Word(6792), Word(6796, kNone), Byte(249), Byte(221, 1) }, nullptr },
        // observer_camera_list_splitscreen
        { menu::kObserverCameraListSplitscreen, 6800, nullptr, 0x8204E800, { Word(6792), Word(6796, kNone), Byte(249), Byte(221, 1) }, nullptr },
        { menu::kSavedFilmControlPad, 6800, nullptr, 0x82055BF8, { Word(6792) }, nullptr },  // saved_film_control_pad
        // saved_film_take_screenshot
        { menu::kSavedFilmTakeScreenshot, 7640, nullptr, 0x82055D28, { Word(6792), Word(7620, kNone), Word(7624), Word(7628) }, AddFilmTexts },
        { menu::kSavedFilmSnippet, 6792, nullptr, 0x82055DF0, {}, nullptr },  // saved_film_snippet
        // terminal_screen
        { menu::kTerminalScreen, 10920, nullptr, 0x8204E3B8, { Word(6792, kNone), Half(6796), Word(6800, 1), Half(6804), Half(6806), Byte(6808),
          Byte(6809), Half(6810), Half(6814), Byte(6816), Word(6820), Half(6824), Half(8872) }, nullptr },
    };
}

// Makes a new screen of the menus.
//   In:  r4 its name
//   Out: r3 = the screen, 0 if there is none with this name or no memory
// (name unconfirmed)
H3_REPLACE_INT(8247FB10, screen_new, {
    const uint32_t name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The file with the menus must know it, too
    if (Call(ctx, base, user_interface_find_screen, name) == kNone)
        return 0;
    for (const Screen& kind : kScreens)
    {
        if (kind.name != name)
            continue;
        const uint32_t screen = Call(ctx, base, menu_memory_allocate, kind.size);
        if (screen == 0)
            return 0;
        // Some kinds are made by a function of their own
        if (kind.make != nullptr)
            return Call(ctx, base, kind.make, screen, name);

        // What all screens have, then what only this one has
        Call(ctx, base, menu_screen_new, screen, name);
        Store32(screen, kind.functions);
        for (const FirstValue& first : kind.values)
        {
            if (first.size == 4)
                Store32(screen + first.offset, first.value);
            else if (first.size == 2)
                Store16(screen + first.offset, first.value);
            else if (first.size == 1)
                Store8(screen + first.offset, first.value);
        }
        if (kind.setup != nullptr)
            kind.setup(ctx, base, screen);
        return screen;
    }
    return 0;
})
