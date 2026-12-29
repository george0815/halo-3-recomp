// What happens when a player picks something in one of the lists for the lobby: a map, rules, a film, or what the group is going to do.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_network.h"
#include "types/variables_menus.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8219F938, shared_state_set_part);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821E1450, film_file_test);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B1850, session_choose_film);
H3_GAME_FUNCTION(823B19E8, lobby_set_difficulty);
H3_GAME_FUNCTION(823B1B00, lobby_set_gold_skulls);
H3_GAME_FUNCTION(823B1BD8, lobby_set_silver_skulls);
H3_GAME_FUNCTION(823B1CB0, lobby_set_scoring);
H3_GAME_FUNCTION(823B1D88, lobby_set_beginning);
H3_GAME_FUNCTION(823B1F10, lobby_set_kind);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(8246CD08, lobby_choose_map);
H3_GAME_FUNCTION(8246CF38, lobby_save_map);
H3_GAME_FUNCTION(8246D358, lobby_save_rules);
H3_GAME_FUNCTION(8246D3A8, lobby_choose_film);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82482078, menu_find_screen);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824953B0, session_set_choice);
H3_GAME_FUNCTION(824A2A20, lobby_choose_who_may_join);
H3_GAME_FUNCTION(824EBAC0, map_file_entry_load);
H3_GAME_FUNCTION(824ECF40, rules_file_entry_load);
H3_GAME_FUNCTION(824EE3F0, film_file_entry_load);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using h3::native::Choose;

    using namespace h3::native::vars;

    struct LobbyChoice
    {
        // What can be picked
        enum { kLevel = 0, kDifficulty = 1, kMap = 2, kRules = 3, kGameList = 4, kFilm = 5, kGroupPlan = 7 };
        // What the group is going to do. The part of the next game that is told to the other threads has the same number, and its contents
        // another size each: {which part, +4 the contents}
        enum { kCampaign = 0, kMatchmaking = 1, kOwnGame = 2, kEditor = 3, kWatchesFilm = 4 };
        static constexpr uint32_t kCampaignSize = 28, kOwnGameSize = 58648, kEditorSize = 57768, kFilmSize = 64064;
        // Where these are in the copy of the next game
        static constexpr uint32_t kOwnGameAt = 32, kEditorAt = 58680, kFilmAt = 116448;
        // About a stored thing, 272 bytes: {(byte) 1 there is one, +4 where it is stored, +8 the player, +16 its path}
        static constexpr uint32_t kFileSize = 272, kPathSize = 256;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t choices, controller, thing, isFirstGroup, page;
        uint32_t part;                               // for the other threads
        uint32_t rules, facts, emptyMap, numbers;    // room for these
        uint32_t nextGame = 0;                       // the copy of the next game
        bool hasChanged = false;

        // ---- small things ----

        uint32_t Ask(uint32_t which) { return CallIndirect(ctx, base, Load32(Load32(thing) + which * 4), thing); }
        void GetPath(uint32_t to) { CallMethod(ctx, base, thing, 8, to, kPathSize); }
        void GetPlayer(uint32_t to) { Call(ctx, base, controller_get_account_number, kConsoleUsers + controller * 2512, to); }
        void Clear(uint32_t at, uint32_t bytes) { Call(ctx, base, memory_fill, at, 0u, bytes); }
        void CopyBytes(uint32_t to, uint32_t from, uint32_t bytes) { Call(ctx, base, memory_copy, to, from, bytes); }
        void KeepChoice() { Store8(choices + Load32(thing + 8), isFirstGroup); }
        // The sound for "that isn't possible"
        void Refuse() { Call(ctx, base, menu_play_sound, 0u, kNone); }
        // The page stays open below a message
        void Tell(uint32_t text, uint32_t who = 255)
        {
            Call(ctx, base, player_message_show, kPlayerMessages, text, 0u, 0u, who, 0u, 1u);
            page = kNone;
        }

        // ---- the campaign ----

        void ChooseLevel()
        {
            constexpr uint32_t kIsForCampaign = 4;  // {.., +2 (2 bytes) bits, ..}
            const uint32_t campaign = Load32(thing + 400), level = Load32(thing + 404);
            const bool isThere = True(Call(ctx, base, level_table_find, Load32(kCampaigns + 4), level, facts));
            if (!isThere || (Load16(facts + 2) & kIsForCampaign) == 0 || !True(Call(ctx, base, lobby_choose_map, campaign, level)))
                return Refuse();
            hasChanged = true;
            Copy(part + 4, nextGame, kCampaignSize);
            Store32(part + 8, Load32(thing + 400));
            Store32(part + 12, Load32(thing + 404));
            KeepChoice();
            Call(ctx, base, lobby_set_beginning, uint32_t(Load16(thing + 410)));
        }
        void ChooseDifficulty()
        {
            if (!True(Call(ctx, base, lobby_set_difficulty, Load32(thing + 400))))
                return Refuse();
            hasChanged = true;
            Copy(part + 4, nextGame, kCampaignSize);
            Store32(part + 16, Load32(thing + 400));
            KeepChoice();
        }

        // ---- maps and rules ----

        void ChooseMap()
        {
            constexpr uint32_t kNotGood = alerts::kPregameSelectedMapVariantInvalid;  // a message
            uint32_t map;
            if (Load32(part) == kOwnGame)
            {
                CopyBytes(part + 4, nextGame + kOwnGameAt, kOwnGameSize);
                map = part + 892;  // behind the rules
            }
            else
            {
                CopyBytes(part + 4, nextGame + kEditorAt, kEditorSize);
                map = part + 12;
            }
            hasChanged = true;
            const uint32_t file = map + 57488;
            Clear(file, kFileSize);
            Store8(file, 1);
            const uint32_t place = Ask(1);
            Store32(file + 4, place);
            // Either it is a file, or the map as it comes with the game
            if (place == 1 || place == 2)
            {
                Call(ctx, base, map_file_entry_load, thing, map);
                GetPath(file + 16);
            }
            else
            {
                Call(ctx, base, map_variant_begin, map, Load32(thing + 376));
                Store8(file + 16, 0);
            }
            GetPlayer(file + 8);
            if (!True(Call(ctx, base, map_variant_is_valid, map)))
                return Tell(kNotGood);
            if (!True(Call(ctx, base, lobby_save_map, map)))
                return Refuse();
            KeepChoice();
        }
        void ChooseRules()
        {
            constexpr uint32_t kSize = 608, kNotGood = alerts::kPregameSelectedGameVariantInvalid;  // a message
            Store32(rules, 0);
            Clear(rules + 4, kSize);
            Clear(rules + 4, kSize);
            if (!True(Call(ctx, base, rules_file_entry_load, thing, rules)))
                return;
            if (!True(Call(ctx, base, network_session_is_host)))
                return Refuse();
            if (!True(Call(ctx, base, rules_are_valid, rules)))
                return Tell(kNotGood);
            if (!True(Call(ctx, base, lobby_save_rules, rules)))
                return Refuse();
            hasChanged = true;
            CopyBytes(part + 4, nextGame + kOwnGameAt, kOwnGameSize);
            const uint32_t file = part + 620;
            Clear(file, kFileSize);
            Store8(file, 1);
            Call(ctx, base, game_rules_copy_as_kind, part + 8, rules);
            Store32(file + 4, Ask(1));
            GetPath(file + 16);
            GetPlayer(file + 8);
            KeepChoice();
        }

        void ChooseGameList()
        {
            if (!True(Call(ctx, base, session_set_choice, uint32_t(Load16(thing + 464)))))
                return Refuse();
            hasChanged = true;
            Store32(part + 4, Load32(nextGame + 28));
            Call(ctx, base, lobby_set_kind, 0u);
            Store16(part + 6, Load16(thing + 464));
            KeepChoice();
        }

        // ---- films ----

        void ChooseFilm()
        {
            constexpr uint32_t kNotGood = alerts::kPregameSelectedFilmInvalid;  // a message
            hasChanged = true;
            CopyBytes(part + 4, nextGame + kFilmAt, kFilmSize);
            if (!TakeFilm())
                Tell(kNotGood);
        }
        // Gives false if the film can't be used
        bool TakeFilm()
        {
            // What is known about the film {.., +8 (2 bytes)..}, and two numbers that belong to it
            const uint32_t game = part + 556, first = numbers, second = numbers + 4;
            if (!True(Call(ctx, base, film_file_entry_load, thing, game, first, second)))
                return false;
            Store32(part + 8, Ask(1));
            GetPlayer(part + 12);
            Store32(part + 548, controller);
            const uint32_t film = part + 20, path = film + 16, name = film + 272;  // {4 numbers, +16 its path, +272 its name, 128 letters}
            Store32(film, Load32(thing + 688));
            Store32(film + 4, Load32(thing + 372));
            Store32(film + 12, Load32(thing + 384));
            Store32(film + 8, Load32(thing + 376));
            Store32(part + 552, Load32(thing + 368));
            Clear(path, kPathSize);
            GetPath(path);
            constexpr uint32_t kLongestName = 128;
            Clear(name, kLongestName * 2);
            const uint32_t from = Ask(3);
            for (uint32_t i = 0; i < kLongestName; i++)
            {
                const uint32_t letter = Load16(from + i * 2);
                Store16(name + i * 2, letter);
                if (letter == 0)
                    break;
            }
            Store16(name + (kLongestName - 1) * 2, 0);
            KeepChoice();
            if (!True(Call(ctx, base, film_file_test, controller, path)))
                return false;

            constexpr uint32_t kOnline = 2;
            const uint32_t kindOfSession = Call(ctx, base, network_session_get_class);
            Call(ctx, base, lobby_choose_film, film, kindOfSession == kOnline ? 1u : 0u);
            Call(ctx, base, session_choose_film, Load32(first), Load32(second), game);
            // The other choices become those of the film
            const uint32_t campaign = Load32(game + 28), level = game + 32;
            if (campaign != kNone)
            {
                Call(ctx, base, lobby_choose_map, campaign, Load32(level));
                Call(ctx, base, lobby_set_difficulty, SignedShort(game + 316));
                Call(ctx, base, lobby_set_gold_skulls, Load32(game + 324));
                Call(ctx, base, lobby_set_silver_skulls, Load32(game + 328));
                Call(ctx, base, lobby_set_scoring, uint32_t(Load16(game + 320)));
                Call(ctx, base, lobby_set_beginning, uint32_t(Load16(game + 318)));
                return true;
            }
            const uint32_t map = game + 1168;
            Call(ctx, base, lobby_save_rules, game + 552);
            if (Load32(map + 256) != kNone)
            {
                Call(ctx, base, lobby_save_map, map);
                return true;
            }
            if (Load32(level) == kNone)
                return false;
            Call(ctx, base, map_variant_construct, emptyMap);
            Call(ctx, base, map_variant_begin, emptyMap, Load32(level));
            Call(ctx, base, lobby_save_map, emptyMap);
            return true;
        }

        // ---- what the group is going to do ----

        // Is one of the players signed in? Then the game must be allowed to take input
        bool MayGoOnline()
        {
            bool isSomebodyThere = false;
            for (uint32_t i = 0; i < 4 && !isSomebodyThere; i++)
                isSomebodyThere = Load8(kSignedInPlayers + i * 72 + 1) != 0;
            return !isSomebodyThere || True(Call(ctx, base, console_is_online));
        }
        void ChoosePlan()
        {
            // messages
            constexpr uint32_t kNotNow = alerts::kSwitchedToLiveWithNoLiveConnection, kNotInThisVersion = alerts::kAlphaNetworkModeDisabled;
            // The pages for that in the list, and how the console has to be connected
            enum { kPlanOwnFilm = 4, kPlanFilm = 5 };
            enum { kAlone = 0, kNear = 1, kOnline = 2 };
            const uint32_t network = Call(ctx, base, network_session_get_class), plan = Load32(thing + 404);
            const auto Go = [&](uint32_t what, uint32_t newNetwork) {
                Call(ctx, base, lobby_choose_who_may_join, choices, what, network, newNetwork, page);
                page = kNone;
            };
            if (plan <= kOwnGame)
                return MayGoOnline() ? Go(plan, kOnline) : Tell(kNotNow, controller);
            if (plan > kPlanFilm)
                return;
            if (True(Call(ctx, base, test_version_lacks_campaign)))
                return Tell(kNotInThisVersion, controller);
            if (plan == kEditor)
                return Go(kEditor, kNear);
            if (plan == kPlanFilm)
                return Go(kWatchesFilm, kAlone);
            // This one is another list that opens
            constexpr uint32_t kSize = 68, kFunctions = 0x82054AF4;
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, kSize);
            if (memory == 0)
                return;
            const uint32_t request = Call(ctx, base, screen_request_construct, memory, menu::kGameBrowser, controller, 4u, menu::kTopMost);
            Store32(request + 60, 0);
            Store32(request + 64, 0);
            Store32(request, kFunctions);
            Call(ctx, base, menu_message_post, request);
        }

        void Choose()
        {
            switch (Load32(thing + 8))
            {
            case kLevel: return ChooseLevel();
            case kDifficulty: return ChooseDifficulty();
            case kMap: return ChooseMap();
            case kRules: return ChooseRules();
            case kGameList: return ChooseGameList();
            case kFilm: return ChooseFilm();
            case kGroupPlan: return ChoosePlan();
            }
        }
    };
}

// Somebody has picked a thing in a list: a level of the campaign, how difficult it is, a changed map, rules, a game list, a film, or
// what the group is going to do. It is loaded and becomes the group's choice, if this console may decide that. The threads that draw the
// lobby are told as well.
//   In:  r3 choices: for each kind of thing (byte) whether the own list isn't shown (see lobby_get_chosen)
//        r4 controller: who has picked it
//        r5 thing: the thing {its functions, .., +8 its kind, .., +368 to +384 numbers of a film, +400 and +404 its number, .., +410 (2
//          bytes) where to begin, .., +464 (2 bytes) the game list, .., +688 a number of a film}. Its functions: 1 where it is stored, 2
//          its path, 3 its name
//        r6 isFirstGroup: (byte) kept for this kind of thing
//        r7 page: the page with the list, or kNone. It is closed
//   Out: r3 as it was
H3_REPLACE_INT(824A1F10, lobby_choose_thing, {
    constexpr uint32_t kRoom = 123216 - 80;
    const uint32_t choices = ctx.r3.u32, controller = ctx.r4.u32, thing = ctx.r5.u32, isFirstGroup = ctx.r6.u32, page = ctx.r7.u32;
    GuestFrame frame(ctx, base, kRoom);
    LobbyChoice choice{ctx, base, choices, controller, thing, isFirstGroup, page, frame.Address(58976), frame.Address(0),
        frame.Address(624),
        frame.Address(1488), frame.Address(123036)};
    choice.nextGame = Call(ctx, base, game_state_get_for_reading);
    Store32(choice.part, Call(ctx, base, network_session_get_mode));
    constexpr uint32_t kNoKind = 6;  // doesn't exist: the original has no code for it
    if (Load32(thing + 8) == kNoKind)
        return ctx.r3.u32;
    choice.Choose();
    // Tell the other threads, and close the page
    if (choice.hasChanged)
        Call(ctx, base, shared_state_set_part, choice.part);
    if (choice.page != kNone)
        if (const uint32_t screen = Call(ctx, base, menu_find_screen, kMenus, choice.page); screen != 0)
            CallMethod(ctx, base, screen, 192, 0u, 1u);
    return ctx.r3.u32;
})
