// Functions for menus: joining other games, short names, players' looks, texts for ranks, sizes and dates, and parts of menus that move.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219F340, game_options_clear);
H3_GAME_FUNCTION(8219F8A0, shared_state_set_next_game);
H3_GAME_FUNCTION(821AB068, wide_string_to_upper);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2A88, session_stop_waiting_after_match);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(82406DF8, party_ask_to_join);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246B8E8, lobby_count_players_here);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8247A690, next_game_forget);
H3_GAME_FUNCTION(8247B9A8, video_get_path);
H3_GAME_FUNCTION(8247D7A0, user_settings_get_armor);
H3_GAME_FUNCTION(8247DA50, short_name_is_valid);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(824825A8, menu_screen_get_behind);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483608, menu_get_text);
H3_GAME_FUNCTION(82483FA8, rank_get_text);
H3_GAME_FUNCTION(82484068, rank_get_grade_text);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(824872E0, fill_in_forget);
H3_GAME_FUNCTION(824874D8, fill_in_add);
H3_GAME_FUNCTION(82488C80, screen_update_safe_scale);
H3_GAME_FUNCTION(82489AF0, widget_takes_controller);
H3_GAME_FUNCTION(8248CB08, widget_get_fixed_point);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258FE98, localtime64_s);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::menu_pages::CopyText;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kPerMegabyte = 0x82000968;  // 0.000000953674: 1 divided by 1024 * 1024
    constexpr uint32_t kPerKilobyte = 0x82000978;  // 0.0009765625: 1 divided by 1024
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kHundred = 0x82022BA4;  // 100
    constexpr uint32_t kDegreesToTurn = 0x82024FD4;  // 0.017453292: makes degrees the angle that is used
    constexpr uint32_t kPerDegree = 0x8202867C;  // 57.29578: makes the angle that is used degrees
    constexpr uint32_t kWholeSizeFormat = 0x8204E5BC;  // how a whole size is written
    constexpr uint32_t kPartSizeFormat = 0x8204E5C8;  // how a size with a digit behind the point is written
    constexpr uint32_t kPercentFormat = 0x8204E5D8;  // how a percentage is written
    constexpr uint32_t kDatePart1 = 0x8204E5E4;  // the name of the first part of a date
    constexpr uint32_t kDatePart2 = 0x8204E5F8;  // the name of the second one
    constexpr uint32_t kDatePart3 = 0x8204E610;  // the name of the third one
    constexpr uint32_t kDateFunctions = 0x8204E7D8;  // the functions of such a part of a text
    constexpr uint32_t kPerGigabyte = 0x820588CC;  // 0.000000000931: 1 divided by 1024 * 1024 * 1024
    constexpr uint32_t kDateFill1 = 0x82484C40;  // writes the first part
    constexpr uint32_t kDateFill2 = 0x82484C80;  // writes the second one
    constexpr uint32_t kDateFill3 = 0x82484CC0;  // writes the third one
    constexpr uint32_t kScaleY = 0x82730438;  // the scale down
    constexpr uint32_t kLastFilm = 0x827C8740;  // which of the three films was shown last, or -1
    constexpr uint32_t kAskedQuestion = 0x828975CC;  // the question that was shown before joining
    constexpr uint32_t kMenuMemoryLockDepth = 0x82949DA8;  // how often the lock is taken
    constexpr uint32_t kMenuMemoryLock = 0x82949DAC;  // only one thread may use it

    // The next random number from 0 to 65535, of the row for things that need not be the same on all consoles
    uint32_t NextLocalRandom()
    {
        const uint32_t seed = LocalRandomSeed();
        Store32(seed, Load32(seed) * 0x19660D + 0x3C6EF35F);
        return Load16(seed);
    }

    // Reads one of the texts that all menus share, by its name. 0 if there is none
    uint32_t ReadSharedText(PPCContext& ctx, uint8_t* base, uint32_t name, uint32_t textAt)
    {
        const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
        const uint32_t texts = globals != 0 ? Load32(globals + 28) : kNone;
        return texts != kNone ? Call(ctx, base, text_list_read, texts, name, textAt) : 0;
    }

    // Sets one of the two short names of a player: a large letter and two digits, such as "A12". Two bytes for each letter, and a 0 at the end
    //   name: room for the name, 8 bytes; at: where it belongs in the profile
    //   Out: a leftover, or 0 if it wasn't a good name
    uint32_t SetShortName(PPCContext& ctx, uint8_t* base, uint32_t name, uint32_t profile, uint32_t text, uint32_t savesIt, uint32_t at)
    {
        constexpr uint32_t kLetters = 4, kSize = 8, kOtherNotes = 248;
        if (!True(Call(ctx, base, short_name_is_valid, text)))
            return 0;
        SetToZero(name, kSize);
        CopyText(name, text, kLetters);
        Call(ctx, base, wide_string_to_upper, name, kLetters);
        // Save the profile only if it is another name than before
        const uint32_t isChanged = True(savesIt) && CompareBytes(name, profile + at, kSize) != 0 ? 1 : 0;
        const uint32_t last = Call(ctx, base, user_settings_note_change, profile, isChanged);
        Store64(profile + at, Load64(name));
        Store16(profile + kOtherNotes, 0);
        return last;
    }
}

// Joins another game. If that would break up the lobby, or a match is running, a question comes first.
//   In:  r3 kind: how the game was found
//        r4 sessionClass: the class of its session
//        r5 numberAt: its number
//        r6 address: its address, 36 bytes
//        r7 key: its key, 16 bytes
//   Out: r3 = whether it was begun
// (name unconfirmed)
H3_REPLACE_INT(824797F8, lobby_join_game, {
    const uint32_t kind = ctx.r3.u32, sessionClass = ctx.r4.u32, numberAt = ctx.r5.u32, address = ctx.r6.u32, key = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    enum State : uint32_t { kLooksForMatch = 1, kInLobby = 2, kInGame = 3, kJoins = 4 };
    enum Mode : uint32_t { kCampaign = 0, kMatchmaking = 1, kCustomGame = 2, kEditor = 3, kTheater = 4 };
    constexpr uint32_t kRequestSize = 76, kAnyUser = 255, kMiddle = 4;
    // Joins at once
    const auto Join = [&]() -> uint32_t {
        // The search for a match is over then, and the choice of the next game stays as it is
        const bool looksForMatch = Call(ctx, base, session_get_menu_state) == kLooksForMatch;
        if (looksForMatch)
            Call(ctx, base, session_stop_waiting_after_match);
        const uint32_t isGuest = !True(Call(ctx, base, network_session_is_host)) ? 1u : 0u;
        const uint32_t hasBegun = Call(ctx, base, party_ask_to_join, isGuest, kind, 1u, sessionClass, numberAt, key, address);
        return looksForMatch ? hasBegun : Call(ctx, base, next_game_forget);
    };
    // Asks first. What was chosen is kept until the answer comes
    const auto Ask = [&](uint32_t question) {
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, kRequestSize);
        // A small page with the question, and "joining .." on the page behind it
        const uint32_t request = memory == 0 ? 0 : Call(ctx, base, question_request_construct, memory, kAnyUser, kMiddle, menu::kTopMost, question,
            menu::kJoiningMessage);
        if (request != 0)
        {
            Store32(kAskedQuestion, question);
            Store8(kAskedKind, kind);
            Store32(kAskedClass, sessionClass);
            Store64(kAskedNumber, Load64(numberAt));
            Call(ctx, base, memory_copy, kAskedAddress, address, 36u);
            Call(ctx, base, memory_copy, kAskedKey, key, 16u);
            Call(ctx, base, menu_message_post, request);
        }
        return Call(ctx, base, next_game_forget);
    };
    if (!True(Call(ctx, base, session_is_active)))
        return Join();
    // Are there players of other consoles in the lobby, and does this console lead them?
    const int32_t playersHere = int32_t(Call(ctx, base, lobby_count_players_here));
    const bool isAlone = int32_t(Call(ctx, base, session_get_player_count)) <= playersHere;
    const bool leads = !isAlone && True(Call(ctx, base, network_session_is_host)) && Call(ctx, base, network_session_get_class) == sessionClass;
    switch (Call(ctx, base, session_get_menu_state))
    {
    // Not in a game yet: the lobby is all that can be left
    case kLooksForMatch:
    case kInLobby:
    case kJoins:
    {
        // Only those who would leave others behind are asked
        const uint32_t here = Call(ctx, base, lobby_count_players_here), all = Call(ctx, base, session_get_player_count);
        if (int32_t(all - here) <= 0 || (!leads && isAlone))
            return Join();
        return Ask(leads ? questions::kJoinPartyFromPartyLeader : questions::kJoinPartyFromPartyMember);
    }
    case kInGame:
        break;
    default:
        return Join();
    }
    // In a game: what is lost by leaving depends on what is played
    switch (Call(ctx, base, network_session_get_mode))
    {
    case kCampaign:
        return Ask(isAlone ? questions::kJoinPartyWhileInLocalCampaign
            : leads ? questions::kJoinPartyFromPartyLeaderInCampaign : questions::kJoinPartyFromPartyMemberInCampaign);
    case kMatchmaking:
    {
        // Leaving a match early costs experience, and in ranked ones also skill
        const uint32_t list = frame.Address(0);
        if (!True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), list)))
            return Join();
        const bool losesSkill = Load8(list + 82) != 0, losesXp = Load8(list + 83) != 0;
        if (losesSkill && losesXp)
            return Ask(leads ? questions::kJoinPartyFromPartyLeaderInMatchLoseSkillAndXp
                : questions::kJoinPartyFromPartyMemberInMatchLoseSkillAndXp);
        if (losesSkill)
            return Ask(leads ? questions::kJoinPartyFromPartyLeaderInMatchLoseSkill : questions::kJoinPartyFromPartyMemberInMatchLoseSkill);
        if (losesXp)
            return Ask(leads ? questions::kJoinPartyFromPartyLeaderInMatchLoseXp : questions::kJoinPartyFromPartyMemberInMatchLoseXp);
        return Ask(leads ? questions::kJoinPartyFromPartyLeaderInMatch : questions::kJoinPartyFromPartyMemberInMatch);
    }
    // A game with the own rules, or changing a map
    case kCustomGame:
    case kEditor:
        return Ask(isAlone ? questions::kJoinPartyWhileInLocalGame
            : leads ? questions::kJoinPartyFromPartyLeader : questions::kJoinPartyFromPartyMember);
    case kTheater:
        return Ask(isAlone ? questions::kJoinPartyWhileInLocalTheater
            : leads ? questions::kJoinPartyFromPartyLeaderInTheater : questions::kJoinPartyFromPartyMemberInTheater);
    default:
        return Join();
    }
})

// Takes back the choice of the next game.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8247A690, next_game_forget, {
    GuestFrame frame(ctx, base, 180528);
    constexpr uint32_t kStateSize = 0x2C120;
    const uint32_t state = frame.Address(0);
    // The original prepares empty rules, an empty map and an empty description, and then copies the state of the lobby over them
    Call(ctx, base, game_options_clear, state + 32);
    Call(ctx, base, map_variant_construct, state + 58688);
    Call(ctx, base, game_description_clear, state + 117000);
    Call(ctx, base, memory_copy, state, Call(ctx, base, game_state_get_for_reading), kStateSize);
    // The same as now, but without a next game
    Store32(state + 116180, kNone);
    return Call(ctx, base, shared_state_set_next_game, state);
})

// Shows one of three films while nobody does anything in the menu, never the same twice in a row.
//   Out: r3 = whether one began
// (name unconfirmed)
H3_REPLACE_INT(8247B838, menu_begin_waiting_film, {
    GuestFrame frame(ctx, base, 272);
    constexpr uint32_t kFilmCount = 3, kHowToPlay = 30;
    const uint32_t lastFilm = Load32(kLastFilm), path = frame.Address(0);
    // The first time one of the three by chance, later one or two further than the last one
    uint32_t film = lastFilm == kNone ? NextLocalRandom() * kFilmCount >> 16 : uint32_t(int32_t(lastFilm + (NextLocalRandom() >> 15)
        + 1) % int32_t(kFilmCount));
    if (film >= kFilmCount)
        film = 0;
    Store32(kLastFilm, film);
    Store8(path, 0);
    uint32_t answer = Call(ctx, base, video_get_path, film, path);
    if (True(answer))
    {
        answer = Call(ctx, base, predict_bink_movie_from_tag, path, kNone, kHowToPlay);
        if (True(answer))
        {
            Call(ctx, base, film_begin_loading);
            Store32(kMovieIsWanted, 1);
            answer = Call(ctx, base, movie_begin, kHowToPlay);
        }
    }
    // No film came: begin to wait again, as if a button had been pressed now
    if (Load8(kMoviesAreReady) == 0 || Load8(kMovieRuns) == 0)
    {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        Store32(kLastInputTime, now);
    }
    return answer;
})

// Gives a user the first number of a player that no other user has.
//   In:  r3 the user: {.., +2 its number, or -1}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8247BCF8, user_choose_player_number, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kNumber = 2, kUsers = 4, kUserSize = 2512;
    if (const uint32_t number = SignedShort(user + kNumber); number != kNone)
        return number;
    // Which numbers do the four users of this console have?
    const uint32_t isUsed = frame.Address(0);
    Store32(isUsed, 0);
    for (uint32_t i = 0; i < kUsers; ++i)
        if (const uint32_t number = SignedShort(kUserPlayer + i * kUserSize); number != kNone)
            Store8(isUsed + number, 1);
    uint32_t free = 0;
    while (free < kUsers && Load8(isUsed + free) != 0)
        ++free;
    const uint32_t chosen = free < kUsers ? free : kNone;  // all four are taken
    Store16(user + kNumber, chosen);
    return chosen;
})

// Copies how a player looks from the profile: human or Elite, the colors, the emblem, the armor and the short name ("service tag").
//   In:  r3 the profile: {bits, .., +200 three colors, +212 0 human, 1 Elite, +216 the emblem, .., +232 the short name for the online
//          service, +240 the one for this console, ..}
//        r4 where to put it, 30 bytes: {(byte) bit 4 of the profile, +1 the colors, +4 human or Elite, +6 the emblem, +14 the armor of
//          both, four parts each, +22 the short name}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247D3C0, profile_get_looks, {
    constexpr uint32_t kSpeciesCount = 2, kArmorParts = 4, kNameLetters = 4, kOnline = 2;
    const uint32_t profile = ctx.r3.u32, looks = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // {(byte) a bit of the profile whose meaning isn't known, +1 three colors, +4 human or Elite, +6 the emblem (8 bytes), +14 the pieces
    // of armor of both, four each, +22 the short name}
    Store8(looks, 0);
    Store8(looks, (Load32(profile) >> 4) & 1);
    for (uint32_t color = 0; color < 3; ++color)
        Store8(looks + 1 + color, Load32(profile + 200 + color * 4));
    // Anything but the two that exist counts as a human
    const uint32_t species = Load32(profile + 212);
    Store8(looks + 4, species < kSpeciesCount ? species : 0);
    Store64(looks + 6, Load64(profile + 216));
    for (uint32_t of = 0; of < kSpeciesCount; ++of)
        for (uint32_t part = 0; part < kArmorParts; ++part)
            Store8(looks + 14 + of * kArmorParts + part, Call(ctx, base, user_settings_get_armor, profile, of, part));
    // On the internet it is another short name than on this console. (Three letters fit, and a 0)
    const uint32_t kind = Call(ctx, base, network_session_get_class);
    CopyText(looks + 22, profile + (kind == kOnline ? 232 : 240), kNameLetters);
    return kind;
})

// Tells whether a text can be a short name: a large letter and two digits.
//   In:  r3 the text
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8247DA50, short_name_is_valid, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kLetters = 4;
    const auto IsBetween = [](uint32_t letterAt, char first, char last) {
        return Load16(letterAt) >= uint32_t(first) && Load16(letterAt) <= uint32_t(last);
    };
    // The rest of a longer text is cut off
    const uint32_t name = frame.Address(0);
    CopyText(name, text, kLetters);
    return IsBetween(name, 'A', 'Z') && IsBetween(name + 2, '0', '9') && IsBetween(name + 4, '0', '9') ? 1 : 0;
})

// Sets the short name of a player for games on this console, and saves the profile if it is another one.
//   In:  r3 the profile
//        r4 text: the name
//        r5 savesIt: 1 = save the profile
//   Out: r3 = a leftover, or 0 if it wasn't a good name
// (name unconfirmed)
H3_REPLACE_INT(8247DB28, profile_set_short_name, {
    const uint32_t profile = ctx.r3.u32, text = ctx.r4.u32, savesIt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kNameHere = 240;
    return SetShortName(ctx, base, frame.Address(0), profile, text, savesIt, kNameHere);
})

// Sets the short name of a player for games on the internet, and saves the profile if it is another one.
//   In:  r3 the profile
//        r4 text: the name
//        r5 savesIt: 1 = save the profile
//   Out: r3 = a leftover, or 0 if it wasn't a good name
// (name unconfirmed)
H3_REPLACE_INT(8247DC18, profile_set_short_name_for_internet, {
    const uint32_t profile = ctx.r3.u32, text = ctx.r4.u32, savesIt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kNameOnInternet = 232;
    return SetShortName(ctx, base, frame.Address(0), profile, text, savesIt, kNameOnInternet);
})

// Tells whether a screen is open that takes the buttons of a user, apart from four that don't count.
//   In:  r3 screens: the open screens: {.., +8 the lists, 10 each, .., +208 how many are in each}
//        r4 user: which user
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8247F500, menus_listen_to_user, {
    const uint32_t screens = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kUserSize = 2512, kIsGuest = 4, kWindows = 5, kMostScreens = 10, kLists = 8, kCounts = 208, kName = 64;
    const uint32_t offset = user * kUserSize, entry = kConsoleUsers + offset;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, entry);
    // Does anybody use this controller?
    if ((!True(isSignedIn) && (Load16(entry) & kIsGuest) == 0) || Load16(kUserPlayer + offset) == 0xFFFF)
        return 0;
    // Go through all windows, and in each through its open screens
    for (uint32_t window = 0; window < kWindows; ++window)
        for (uint32_t i = 0;; ++i)
        {
            const uint32_t count = Load32(screens + kCounts + window * 4);
            Barrier();
            if (int32_t(i) >= int32_t(count))
                break;
            const uint32_t screen = Load32(screens + kLists + (window * kMostScreens + i) * 4);
            if (screen == 0 || !True(Call(ctx, base, widget_takes_controller, screen, user)))
                continue;
            // These are only looked at
            const uint32_t name = Load32(screen + kName);
            if (name != menu::kObserverCameraListScreen && name != menu::kObserverCameraListSplitscreen && name != menu::kScoreboard
                && name != menu::kScoreboardHalf)
                return 1;
        }
    return 0;
})

// Closes all screens, apart from those that are named.
//   In:  r3 screens: the open screens
//        r4 keep: the screens that stay
//        r5 count: how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82482480, menus_close_all_except, {
    const uint32_t screens = ctx.r3.u32, keep = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kWindows = 5, kMostScreens = 10, kLists = 8, kCounts = 208, kIsClosing = 188, kClose = 192;
    // Is this one of those that stay?
    const auto Stays = [&](uint32_t screen) {
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (screen == Load32(keep + i * 4))
                return true;
        return false;
    };
    uint32_t answer = screens;
    for (uint32_t window = 0; window < kWindows; ++window)
    {
        // From the screen in front to the one at the back
        const uint32_t countAt = screens + kCounts + window * 4;
        const auto Count = [&] {
            const uint32_t open = Load32(countAt);
            Barrier();
            return open;
        };
        uint32_t screen = int32_t(Count()) > 0 ? Load32(screens + kLists + (window * kMostScreens + Count() - 1) * 4) : 0;
        while (screen != 0)
        {
            // Ask it to close, if it doesn't do that already
            if (!Stays(screen) && !True(CallMethod(ctx, base, screen, kIsClosing)))
                CallMethod(ctx, base, screen, kClose, 0u, 1u);
            screen = Call(ctx, base, menu_screen_get_behind, screens, window, screen);
            answer = screen;
        }
    }
    return answer;
})

// Finds the figure in the background of the main menu that shows a player: by the name of the body, or by the squad and the place where
// it began. There are two: the Master Chief for the first player, and an Elite for the second one.
//   In:  r3 player: which player: {.., +4 (byte) number from 0 to 3}
//   Out: r3 = its handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(82483A10, menu_find_player_figure, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kMainMenu = 3, kBipeds = 1, kItsHandle = 20, kNameInMap = 156, kItsActor = 364;
    constexpr uint32_t kChief = 200, kElite = 268, kSquadName = 32, kPlaceName = 64;  // the names of each: body, squad and place in it
    constexpr uint32_t kMapNames = 180, kMapSquads = 912;
    // Only the main menu has them, for the first two players
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMainMenu)
        return kNone;
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get), number = Load8(player + 4);
    if (globals == 0 || number > 1)
        return kNone;
    const uint32_t names = globals + (number == 0 ? kChief : kElite), squadName = names + kSquadName, placeName = Load32(names + kPlaceName);
    const auto IsText = [](uint32_t text) { return text != 0 && Load8(text) != 0; };
    const auto IsSame = [&](uint32_t one, uint32_t two) { return Call(ctx, base, csstricmp, one, two) == 0; };
    // Has it the right name in the level?
    const auto HasBodyName = [&](uint32_t data) {
        const uint32_t which = SignedShort(data + kNameInMap);
        if (which == kNone)
            return false;
        const uint32_t name = Load32(Load32(kScenario) + kMapNames) + which * 36;
        return IsText(name) && IsSame(name, names);
    };
    // Without such a name, the squad and the place in it count
    const auto HasBegunThere = [&](uint32_t data) {
        const uint32_t actorHandle = Load32(data + kItsActor);
        if (actorHandle == kNone)
            return false;
        const uint32_t actor = Actor(ctx, actorHandle), squad = Load32(actor + 48), group = SignedShort(actor + 56), place = SignedShort(actor + 58);
        if (squad == kNone || group == kNone || place == kNone)
            return false;
        const uint32_t mapSquad = Load32(Load32(kScenario) + kMapSquads) + (squad & 0xFFFF) * 64;
        const uint32_t places = Load32(Load32(mapSquad + 52) + group * 96 + 88);
        return IsSame(mapSquad, squadName) && Load32(places + place * 136 + 4) == placeName;
    };
    const bool byBody = IsText(names);
    if (!byBody && (!IsText(squadName) || placeName == kNone))
        return kNone;
    const uint32_t search = frame.Address(0);
    // Look through all bodies until one fits
    BeginObjectSearch(search, kBipeds);
    uint32_t found = kNone;
    while (True(Call(ctx, base, object_iterator_next, search)) && found == kNone)
        if (byBody ? HasBodyName(Load32(search)) : IsText(squadName) && placeName != kNone && HasBegunThere(Load32(search)))
            found = Load32(search + kItsHandle);
    return found;
})

// Puts the names of a rank and of its grade together to a text.
//   In:  r3 the rank
//        r4 the grade
//        r6 textAt: where to put the text
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(82484158, rank_get_full_text, {
    const uint32_t rank = ctx.r3.u32, grade = ctx.r4.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6192);
    const uint32_t gradeText = frame.Address(0), rankText = frame.Address(2048), format = frame.Address(4096);
    Store16(rankText, 0);
    if (!True(Call(ctx, base, rank_get_text, rank, grade, rankText)))
        return 0;
    Store16(gradeText, 0);
    if (!True(Call(ctx, base, rank_get_grade_text, rank, grade, 1u, 0u, gradeText)))
    {
        // It has no grades
        Call(ctx, base, wchar_string_copy_1024, textAt, rankText);
        return 1;
    }
    // Which of the two comes first depends on the language, so there is a text for that
    const uint32_t hasFormat = ReadSharedText(ctx, base, menu::kPlayerRankAndGrade, format);
    if (!True(hasFormat))
        return 0;
    Call(ctx, base, wide_text_print_1024, textAt, format, rankText, gradeText);
    return 1;
})

// Writes how much experience ("xp") a player has.
//   In:  r3 the number
//        r4 textAt: where to put the text
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82484240, number_get_text_with_words, {
    const uint32_t number = ctx.r3.u32, textAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t format = frame.Address(0);
    Store16(format, 0);
    // The words around the number come from the texts that all menus share
    if (!True(ReadSharedText(ctx, base, menu::kXpFormat, format)))
        return 0;
    Call(ctx, base, wide_text_print_1024, textAt, format, number);
    return 1;
})

// Writes a size in bytes as bytes, KB, MB or GB, with one digit behind the point if it isn't 0.
//   In:  r3 the size
//        r4 textAt: where to put the text
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82484370, size_get_text, {
    const uint32_t size = ctx.r3.u32, textAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2096);
    uint32_t unitName = 0;
    double sizeInUnit = 0;
    // Which unit fits best?
    if (int32_t(size) < 0)
    {
        unitName = menu::kBytes;
        sizeInUnit = ToReal(0);
    }
    else if (int32_t(size) < 1024)
    {
        // Less than one kilobyte.
        unitName = menu::kBytes;
        sizeInUnit = ToReal(size);
    }
    else
    {
        double perUnit = 0;
        double bytes = 0;
        // Kilobytes, megabytes or gigabytes.
        if (int32_t(size) < 1048576)
        {
            unitName = menu::kKilobytes;
            perUnit = Real(kPerKilobyte);
            bytes = ToReal(size);
        }
        else if (int32_t(size) < 1073741824)
        {
            unitName = menu::kMegabytes;
            perUnit = Real(kPerMegabyte);
            bytes = ToReal(size);
        }
        else
        {
            unitName = menu::kGigabytes;
            perUnit = Real(kPerGigabyte);
            bytes = ToReal(size);
        }
        sizeInUnit = Single(bytes * perUnit);
    }
    Store16(frame.Address(16), 0);
    const uint32_t text = Call(ctx, base, string_id_get_text, unitName, frame.Address(16));
    if (!True(text))
        return 0;
    // Is there a digit behind the point that isn't 0?
    const double ten = Real(kTen);
    const double tenths = Single(sizeInUnit * ten);
    const uint32_t tenths2 = ToWhole(tenths);
    if ((uint32_t(int32_t(tenths2) % 10)) == 0)
    {
        const uint32_t unit = frame.Address(16);
        Call(ctx, base, wide_text_print_1024, textAt, kWholeSizeFormat, ToWhole(sizeInUnit), unit);
    }
    else
    {
        const uint32_t unit2 = frame.Address(16);
        Call(ctx, base, wide_text_print_1024, textAt, kPartSizeFormat, h3::native::Whole{std::bit_cast<uint64_t>(double(sizeInUnit))},
            unit2);
    }
    return 1;
})

// Writes a part from 0 to 1 as a percentage.
//   In:  r4 textAt: where to put the text
//        f1 the part
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82484520, part_get_percent_text, {
    const double part = ctx.f1.f64;
    const uint32_t textAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2096);
    const uint32_t sign = frame.Address(16);
    const double inRange = !(part > Real(kZero)) ? Real(kZero) : part < Real(kOne) ? part : Real(kOne);
    Store16(sign, 0);
    // The number, and then the sign for percent of this language
    const uint32_t hasSign = ReadSharedText(ctx, base, menu::kPercentage, sign);
    if (!True(hasSign))
        return 0;
    Call(ctx, base, wide_text_print_1024, textAt, kPercentFormat, ToWhole(Single(inRange * Real(kHundred))), sign);
    return 1;
})

// Writes a point in time as a date, in the order that is usual in the language.
//   In:  r4 textAt: where to put the text
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824845F0, time_get_date_text, {
    const uint32_t textAt = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t whole1 = ctx.r3.u64;
    GuestFrame frame(ctx, base, 2240);
    Store64(home + 16, whole1);
    const uint32_t failed = Call(ctx, base, localtime64_s, frame.Address(96), home + 16);
    uint32_t answer = 0;
    if (failed == 0)
    {
        // Three words of the text are filled in: year, month and day.
        Store16(frame.Address(144), Load16(kNoText));
        // Begin with everything 0
        Call(ctx, base, memory_fill, frame.Address(146), 0u, 2046u);
        Store16(frame.Address(40), 0);
        Store16(frame.Address(72), 0);
        Store16(frame.Address(8), 0);
        Store32(frame.Address(36), kDatePart1);
        Store32(frame.Address(32), kDateFunctions);
        Store32(frame.Address(64), kDateFunctions);
        Store32(frame.Address(44), frame.Address(96));
        Store32(frame.Address(0), kDateFunctions);
        Store32(frame.Address(68), kDatePart2);
        Store32(frame.Address(4), kDatePart3);
        Store32(frame.Address(48), kDateFill1);
        Store32(frame.Address(12), frame.Address(96));
        Store32(frame.Address(76), frame.Address(96));
        Store32(frame.Address(16), kDateFill3);
        Store32(frame.Address(80), kDateFill2);
        Call(ctx, base, fill_in_add, kFillInCount, frame.Address(32), 0x64617465u);
        Call(ctx, base, fill_in_add, kFillInCount, frame.Address(64), 0x64617465u);
        Call(ctx, base, fill_in_add, kFillInCount, frame.Address(0), 0x64617465u);
        const uint32_t text = Call(ctx, base, menu_get_text, kNone, 0x64617465u, names::kUiDateFormat, frame.Address(144), 1024u);
        if (True(text))
        {
            Call(ctx, base, wchar_string_copy_1024, textAt, frame.Address(144));
            answer = (uint32_t(Load16(frame.Address(144))) != 0 ? 1u : 0u);
        }
        // Take the three words out again.
        Call(ctx, base, fill_in_forget, frame.Address(32), 0x64617465u);
        Call(ctx, base, fill_in_forget, frame.Address(64), 0x64617465u);
        Call(ctx, base, fill_in_forget, frame.Address(0), 0x64617465u);
    }
    return answer;
})

// Gives back a piece of the menus' memory.
//   In:  r3 the piece
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82484F88, menu_memory_free, {
    const uint32_t piece = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 19u);
    const uint32_t memory = Load32(kMenuMemory);
    const uint32_t offset = piece == 0 ? 0 : piece - memory;
    Call(ctx, base, offset_list_unlink, memory, offset);
    Add(base, kMenuMemoryLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kMenuMemoryLock, offset);
})

// Tells in which of the five windows a screen is.
//   In:  r3 the screen
//   Out: r3 = the window, or -1
// (name unconfirmed)
H3_REPLACE_INT(82486578, screen_get_window, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kWindows = 5, kMostScreens = 10;
    uint32_t answer = kNone;
    for (uint32_t window = 0; window < kWindows; ++window)
        for (uint32_t i = 0;; ++i)
        {
            // Other threads may open screens meanwhile, so it asks each time how many there are
            const uint32_t count = Load32(kMenuScreenCounts + window * 4);
            Barrier();
            if (int32_t(i) >= int32_t(count))
                break;
            // Found. (It still looks through the other windows, because the last one counts)
            if (screen == Load32(kMenuScreens + (window * kMostScreens + i) * 4))
            {
                answer = window;
                break;
            }
        }
    return answer;
})

// Makes a rectangle larger or smaller by the scale of the screen, but keeps one edge or corner where it is.
//   In:  r4 the rectangle: {left, right, top, bottom}
//        r5 edge: which edge or corner: 2 top, 3 bottom, 4 left, 5 right, 6 top left, 7 top right, 8 bottom right, 9 bottom left; for
//          all others nothing stays, so the zero point of the screen does
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8248C970, rectangle_scale_at_edge, {
    const uint32_t rectangle = ctx.r4.u32, edge = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    enum Edge : uint32_t { kTop = 2, kBottom, kLeft, kRight, kTopLeft, kTopRight, kBottomRight, kBottomLeft };
    // Work on a copy; the rectangle itself stays as it was until the end
    const uint32_t old = frame.Address(0);
    Copy(old, rectangle, 16);
    const uint32_t result = Call(ctx, base, screen_update_safe_scale);
    const double scaleX = Real(kSafeAreaScale), scaleY = Real(kScaleY);
    // How far to move it so that this edge stays in its place
    const auto Move = [&](uint32_t at, double scale) { return Single(Real(rectangle + at) - Single(scale * Real(old + at))); };
    double moveX = Real(kZero), moveY = Real(kZero);
    if (edge == kLeft || edge == kTopLeft || edge == kBottomLeft)
        moveX = Move(0, scaleX);
    else if (edge == kRight || edge == kTopRight || edge == kBottomRight)
        moveX = Move(4, scaleX);
    if (edge == kTop || edge == kTopLeft || edge == kTopRight)
        moveY = Move(8, scaleY);
    else if (edge == kBottom || edge == kBottomLeft || edge == kBottomRight)
        moveY = Move(12, scaleY);
    // Scale all four edges, and move them back
    for (const uint32_t x : {0u, 4u})
        StoreFloat(old + x, Single(Single(scaleX * Real(old + x)) + moveX));
    for (const uint32_t y : {8u, 12u})
        StoreFloat(old + y, Single(Single(scaleY * Real(old + y)) + moveY));
    Copy(rectangle, old, 16);
    return result;
})

// Works out the place and the angle of a part of a menu between two steps of its movement.
//   In:  r3 widget: the part
//        r4 settings: its settings: {.., +76 angle, +80 sine, +84 cosine, +88 x, +92 y}
//        r6 addsToOld: 1 = add it to the values that are there
//        r7 from: the step before: {.., +4 (2 bytes) fixed point, +8 x, +12 y, +16 angle in degrees, +20 1 = it has +24 a curve of its own}
//        r8 to: the step after
//        r9 curve: the usual curve
//        f1: how much of the time between the steps has passed
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8248D128, widget_animation_apply_place, {
    const uint32_t widget = ctx.r3.u32, settings = ctx.r4.u32, addsToOld = ctx.r6.u32, from = ctx.r7.u32, to = ctx.r8.u32, curve = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kAngle = 76, kSine = 80, kCosine = 84, kPlace = 88, kHasOwnCurve = 1, kFixedPoints = 10;
    const double nothing = Real(kZero);
    const auto Before = [&](double value) { return True(addsToOld) ? value : nothing; };
    // The curve tells how far the movement is between the two steps
    const uint32_t usedCurve = Load32(from + 20) == kHasOwnCurve ? Load32(from + 24) : curve;
    double way = nothing;
    if (Load32(usedCurve + 12) != 0 && int32_t(Load32(usedCurve)) > 0)
    {
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, tag_function_evaluate, usedCurve);
        Call(ctx, base, function_interpolate_linear, usedCurve);
        way = ctx.f1.f64;
    }
    // The angle, and from it what is needed to turn things
    const double oldAngle = Before(Single(Real(settings + kAngle) * Real(kPerDegree)));
    const double angle = Single(Single(Real(to + 16) - Real(from + 16)) * way + Real(from + 16));
    StoreFloat(settings + kAngle, Single(Single(angle + oldAngle) * Real(kDegreesToTurn)));
    ctx.f1.f64 = Real(settings + kAngle);
    Call(ctx, base, math_sine);
    const double sine = ctx.f1.f64;
    ctx.f1.f64 = Real(settings + kAngle);
    StoreFloat(settings + kSine, Single(sine));
    Call(ctx, base, math_cosine);
    StoreFloat(settings + kCosine, Single(ctx.f1.f64));
    // A step can name a fixed point, such as a corner of the screen, instead of numbers
    const auto PlaceOf = [&](uint32_t step, uint32_t place) {
        if (const int32_t point = Short(step + 4); point > 0 && point < int32_t(kFixedPoints))
            Call(ctx, base, widget_get_fixed_point, widget, uint32_t(point), place);
        else
            Store64(place, Load64(step + 8));
    };
    // Then the place, in the same way as the angle
    const uint32_t fromPlace = frame.Address(0), toPlace = frame.Address(8);
    PlaceOf(from, fromPlace);
    PlaceOf(to, toPlace);
    for (const uint32_t axis : {0u, 4u})
    {
        const double old = Before(Real(settings + kPlace + axis)), begin = Real(fromPlace + axis);
        StoreFloat(settings + kPlace + axis, Single(Single(Single(Real(toPlace + axis) - begin) * way + old) + begin));
    }
    return ctx.r3.u32;
})

// Adds a line to a list of players, if there is still room for one of the 25.
//   In:  r3 the list: {.., +272 the lines, 552 bytes each, .., +14072 how many}
//        r4 to r6: the first three words of the line
//        r7 looks: how the player looks, 30 bytes
//        r8 name: the player's name
//        r9 name2: another text
//        r10 to 9th: two more words
//        10th to 17th: a yes or no, three words, three texts, and two more yes or no (what they mean isn't known)
//   Out: r3 = 1 if there was room
// (name unconfirmed)
H3_REPLACE_INT(8248E268, roster_add_line, {
    constexpr uint32_t kLines = 272, kLineSize = 552, kCount = 14072, kMostLines = 25;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where the arguments behind the eighth are
    const uint32_t ninth = Load32(home + 84), word1 = Load32(home + 100), word2 = Load32(home + 108), word3 = Load32(home + 116);
    const uint32_t text1 = Load32(home + 124), text2 = Load32(home + 132), text3 = Load32(home + 140);
    const uint32_t eighth = ctx.r10.u32, name2 = ctx.r9.u32, name = ctx.r8.u32, looks = ctx.r7.u32, fourth = ctx.r6.u32, third = ctx.r5.u32;
    const uint32_t second = ctx.r4.u32, list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (int32_t(Load32(list + kCount)) >= int32_t(kMostLines))
        return 0;
    // The first free line. Its place is worked out anew each time, as in the original
    const auto Line = [&] { return list + kLines + Load32(list + kCount) * kLineSize; };
    Store32(Line(), second);
    Store32(Line() + 4, third);
    Store32(Line() + 8, fourth);
    Call(ctx, base, memory_copy, Line() + 12, looks, 30u);
    Call(ctx, base, wide_string_copy_48, Line() + 42, name);
    Call(ctx, base, wide_string_copy_48, Line() + 138, name2);
    Store32(Line() + 236, eighth);
    Store32(Line() + 240, ninth);
    Store8(Line() + 244, Load8(home + 95));
    Store32(Line() + 248, word1);
    Store32(Line() + 252, word2);
    Store32(Line() + 256, word3);
    Call(ctx, base, wide_string_copy_48, Line() + 260, text1);
    Call(ctx, base, wide_string_copy_48, Line() + 356, text2);
    Call(ctx, base, wide_string_copy_48, Line() + 452, text3);
    Store8(Line() + 548, Load8(home + 151));
    Store8(Line() + 549, Load8(home + 159));
    // Only now the line counts
    Store32(list + kCount, Load32(list + kCount) + 1);
    return 1;
})
