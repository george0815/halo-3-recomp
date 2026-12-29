// Functions for matches and menus: who is ahead, the marks over players' heads, places to spawn, the scoreboard, the letters on a
// player's armor, the lists of the choosers, and what the tool for measuring the drawing wants to know.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8209C4F0, hashed_lookup_first);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(82146F70, chip_counters_read_back);
H3_GAME_FUNCTION(8219E8C8, vector3d_normalize_in_place);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AB068, wide_string_to_upper);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821F0DD8, slot_candidates_sort);
H3_GAME_FUNCTION(82206E50, player_get_score_for_limit);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(8220BD88, players_compare_for_places);
H3_GAME_FUNCTION(8220BF98, teams_compare_standing);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(8229D478, teleporter_has_sender);
H3_GAME_FUNCTION(8229D558, teleporter_has_receiver);
H3_GAME_FUNCTION(8229DFF8, teleporter_find_by_object);
H3_GAME_FUNCTION(8229E930, leaders_compare_players);
H3_GAME_FUNCTION(822B1E90, point_in_sphere);
H3_GAME_FUNCTION(822B1EF8, cylinder_test_point);
H3_GAME_FUNCTION(822B2090, capsule_contains_point);
H3_GAME_FUNCTION(822B2170, box_contains_point);
H3_GAME_FUNCTION(822B2368, place_is_in_cone);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8247DA50, short_name_is_valid);
H3_GAME_FUNCTION(8247DB28, profile_set_short_name);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(8248A3B0, widget_make_line);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BF08, widget_find_first_to_light);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824B4050, text_narrow_256);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E3188, list_widget_remove_inner_list);
H3_GAME_FUNCTION(824EB6C0, difficulty_list_construct);
H3_GAME_FUNCTION(824F3AE0, network_mode_entries_construct);
H3_GAME_FUNCTION(8259E468, GetProcAddress);
H3_GAME_FUNCTION(8259E4A8, LoadLibraryA);
PPC_EXTERN_FUNC(sub_825AF080);
H3_GAME_FUNCTION(826F3680, uint64_to_double);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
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
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::Four;

    // Where the addresses of some of the game's tables are in the thread's list
    // the table that says in which groups of rooms each object is: {.., +36 the size of an entry, .., +68 the entries}
    constexpr uint32_t kPlacesOfObjects = 12;

    // Places in the game's memory
    constexpr uint32_t kDisallowedTags = 0x0002005C;  // "service_tag_disallowed": the texts with letters that nobody may have
    constexpr uint32_t kTagIsWrong = 0x0002005D;  // "service_tag_invalid_format"
    constexpr uint32_t kReservedTags = 0x0002005E;  // "service_tag_reserved": the texts with letters that are kept for others
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kHundred = 0x82000AA0;  // 100
    constexpr uint32_t kLeastPercent = 0x82000AF8;  // 0
    constexpr uint32_t kWhole = 0x82000AFC;  // 1
    constexpr uint32_t kAboveHead = 0x82022838;  // 0.05: so much higher than the head the mark is
    constexpr uint32_t kInvisible = 0x820265BC;  // 0.9: a body that has faded more than this can't be seen
    constexpr uint32_t kLibraryVersions = 0x8202B040;  // the version that each library must have, 8 bytes each
    constexpr uint32_t kAhead = 0x8203AACC;  // the direction to the front
    constexpr uint32_t kOrderNow = 0x82041002;  // by what the players are put in order at the moment: numbers of rules, 255 at the end
    constexpr uint32_t kOrderByRound = 0x82041004;  // the same for a round
    constexpr uint32_t kOrderByMatch = 0x8204100C;  // the same for the whole match
    constexpr uint32_t kMapGroupList = 0x82056600;  // the functions of the list with groups of maps
    constexpr uint32_t kGameGroupList = 0x82056710;  // the functions of the list with groups of games
    constexpr uint32_t kFilmGroupList = 0x82056820;  // the functions of the list with groups of films
    constexpr uint32_t kMissionList = 0x82056900;  // the functions of the list with the campaigns
    constexpr uint32_t kFileEntry = 0x82056C64;  // the functions of an entry of that list
    constexpr uint32_t kInternetGroupList = 0x82056C90;  // the functions of the list with groups of games on the internet
    constexpr uint32_t kNetworkModeList = 0x82056D78;  // the functions of the list with who can join
    constexpr uint32_t kLibraryNames = 0x8273E718;  // the names of the files with sound effects
    constexpr uint32_t kCountersAtStart = 0x827CE02C;  // what the graphics chip has counted at the start of the measured time; +480 at its end
    constexpr uint32_t kLastWalk = 0x827F0310;  // for each object: the number of the last walk that met it

    // How many units the graphics chip has counted between the start and the end of the measured time.
    //   which: how far the counter is from the first one, in bytes
    uint64_t Counted(uint32_t which)
    {
        return Load64(kCountersAtStart + 480 + which) - Load64(kCountersAtStart + which);
    }

    // A whole number of 64 bits as one with a fraction
    double AsNumber(PPCContext& ctx, uint8_t* base, uint64_t number)
    {
        Call(ctx, base, uint64_to_double, h3::native::Whole{ number });
        return ctx.f1.f64;
    }

    // A part of the whole in percent, from 0 to 100
    double InPercent(double part)
    {
        const double percent = Single(part * Real(kHundred));
        if (percent < Real(kLeastPercent))
            return Real(kLeastPercent);
        return percent > Real(kHundred) ? Real(kHundred) : percent;
    }

    // Whether one entry of the list with things to delete comes before another: by the time, and at the same time actors come first.
    //   Each entry has 12 bytes: {1 for an actor, handle, time}
    bool IsBefore(uint32_t one, uint32_t other)
    {
        const int32_t time = int32_t(Load32(one + 8)), otherTime = int32_t(Load32(other + 8));
        if (time != otherTime)
            return time < otherTime;
        return Load8(other) < Load8(one);
    }

    // Two of these entries change places
    void SwapEntries(uint32_t one, uint32_t other)
    {
        for (uint32_t word = 0; word < 12; word += 4)
        {
            const uint32_t kept = Load32(one + word);
            Store32(one + word, Load32(other + word));
            Store32(other + word, kept);
        }
    }

    // Finds the settings for a kind of object in a list {+0 how many, +4 the entries, 32 bytes each: {.., +12 the kind, +16 how far, ..}}.
    //   Gives 0 if there are none
    uint32_t FindSettings(uint32_t list, uint32_t kind)
    {
        const int32_t count = int32_t(Load32(list));
        uint32_t entry = Load32(list + 4);
        for (int32_t i = 0; i < count; i++, entry += 32)
        {
            if (Load32(entry + 12) == kind)
                return entry;
        }
        return 0;
    }

    // Compares two teams for the scoreboard: by how they stand if both are real ones, and otherwise by their numbers
    uint32_t CompareTeams(PPCContext& ctx, uint8_t* base, uint32_t one, uint32_t other, bool hasTeams)
    {
        if (hasTeams && one < 8 && other < 8)
        {
            const uint32_t standing = Call(ctx, base, teams_compare_standing, one, other);
            if (standing != 0)
                return standing;
        }
        return one - other;
    }

    // Whether a list of words contains the letters that a player has typed. The list is one long text; big and small letters are the same.
    //   wide: the list; narrow: 256 bytes of memory for a copy with one byte for each letter
    bool IsListed(PPCContext& ctx, uint8_t* base, uint32_t letters, uint32_t wide, uint32_t narrow)
    {
        Store8(narrow, 0);
        Call(ctx, base, text_narrow_256, narrow, wide);
        for (uint32_t i = 0; i < 256; i++)
        {
            const uint32_t letter = Load8(narrow + i);
            if (letter >= 'a' && letter <= 'z')
                Store8(narrow + i, letter - 32);
        }
        const uint32_t length = Call(ctx, base, string_length_256, narrow);
        return int32_t(length) > 0 && Call(ctx, base, csstrstr, narrow, letters) != 0;
    }

    // Begins a list and gives it to the screen. If it can't begin, it is deleted again.
    //   Returns 1 if the screen has it, or what the function that frees the memory leaves
    uint32_t GiveListToScreen(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t list)
    {
        const uint32_t isReady = CallMethod(ctx, base, list, 4, 254u);
        if (True(isReady))
        {
            Store32(((Load32(screen + 532) + 101) << 2) + screen, list);
            Store32(screen + 532, Load32(screen + 532) + 1);
            return isReady;
        }
        CallMethod(ctx, base, list, 0, 0u);
        return Call(ctx, base, menu_memory_free, list);
    }

    // The first numbers of every list: its functions, and nobody who listens to it yet
    void SetUpList(uint32_t list, uint32_t functions)
    {
        Store32(list + 4, 0);
        Store32(list + 264, 0);
        Store32(list, functions);
    }

    // Four pieces of memory for the names and descriptions of the first two groups in a list
    struct GroupTexts
    {
        uint32_t name, description, ownerName, ownerDescription;
    };

    // Makes a list with groups of files: maps or games. Its first two groups are the files used last and those of the person whose
    // files on the internet are shown; their names are given to the list.
    //   nameText, descriptionText: the numbers of the texts for the first group
    //   last: the number of the last entry; countAt: where the list keeps how many entries it has
    uint32_t MakeGroupList(PPCContext& ctx, uint8_t* base, uint32_t screen, const GroupTexts& texts, uint32_t nameText,
                           uint32_t descriptionText, uint32_t size, uint32_t functions, uint32_t last, uint32_t countAt)
    {
        constexpr uint32_t kOwner = menu::kFileShareOwner, kOwnerDescription = menu::kFileShareOwnerDescription;
        // Get the four texts from the screen
        const uint32_t firstFunction = Load32(Load32(screen) + 124);
        Store16(texts.name, 0);
        Store16(texts.description, 0);
        Store16(texts.ownerName, 0);
        Store16(texts.ownerDescription, 0);
        CallIndirect(ctx, base, firstFunction, screen, nameText, texts.name);
        CallMethod(ctx, base, screen, 124, descriptionText, texts.description);
        CallMethod(ctx, base, screen, 124, kOwner, texts.ownerName);
        CallMethod(ctx, base, screen, 124, kOwnerDescription, texts.ownerDescription);
        const uint32_t list = Call(ctx, base, menu_memory_allocate, size);
        if (list == 0)
            return 0;
        SetUpList(list, functions);
        Call(ctx, base, wide_string_copy_48, list + 268, texts.name);
        Call(ctx, base, wide_string_copy_256, list + 364, texts.description);
        Call(ctx, base, wide_string_copy_48, list + 876, texts.ownerName);
        Call(ctx, base, wide_string_copy_256, list + 972, texts.ownerDescription);
        // All entries without names
        for (uint32_t i = 0; i <= last; i++)
        {
            Store16(list + 1492 + i * 620, 0);
            Store16(list + 1588 + i * 620, 0);
        }
        Store32(list + countAt, 0);
        return GiveListToScreen(ctx, base, screen, list);
    }
}

// Collects the objects that a player can aim at from several groups of rooms. An object that stands in more than one of them comes only
// once.
//   In:  r6 groupCount: how many groups of rooms
//        r7 groups: their numbers, 2 bytes each
//        r9 out: gets the objects, 2,048 at most
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8209C390, objects_collect_from_room_groups, {
    const uint32_t groupCount = ctx.r6.u32, groups = ctx.r7.u32, out = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    // This walk gets a number of its own, and each object that is met is marked with it
    const uint32_t thread = TlsSlot(ctx, tls::kThreadIndex) * 0x4008;
    const uint32_t numberBefore = Load32(kClusterWalkNumber + thread);
    Store8(kClusterWalkRuns + thread, 1);
    Store32(kClusterWalkNumber + thread, numberBefore + 1);
    uint32_t count = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(groupCount); i++)
    {
        // The first object of this group, the next one, and where the facts about it are
        uint32_t object = Call(ctx, base, hashed_lookup_first, Load32(ctx.r13.u32) + tls::kClusterCollideables, frame.Address(4),
            uint32_t(Load16(groups + i * 2)), 0u, frame.Address(0));
        uint32_t next = Load32(frame.Address(4));
        uint32_t facts = Load32(frame.Address(0));
        while (object != kNone)
        {
            // Only what a player can aim at
            if ((Load16(facts + 2) & 0x200) != 0)
            {
                const uint32_t walk = Load32(kClusterWalkNumber + thread);
                const uint32_t markAt = kLastWalk + thread + (object & 0xFFFF) * 4;
                const uint32_t mark = Load32(markAt);
                Store32(markAt, walk);
                if (mark != walk)
                {
                    // The list is full
                    if (int32_t(count) >= 2048)
                    {
                        Store8(kClusterWalkRuns + thread, 0);
                        return count;
                    }
                    Store32(out + count * 4, object);
                    count++;
                }
            }
            if (next == kNone)
                break;
            // On to the next entry of this group: {.., +4 the object, +8 the next entry, +12 the facts}
            const uint32_t entry = (next & 0xFFFF) * Load32(TlsSlot(ctx, tls::kClusterCollideables) + 36) + Load32(TlsSlot(ctx,
                kPlacesOfObjects) + 68);
            next = Load32(entry + 8);
            facts = entry + 12;
            object = Load32(entry + 4);
            Store32(frame.Address(0), facts);
            Store32(frame.Address(4), next);
        }
    }
    Store8(kClusterWalkRuns + thread, 0);
    return count;
})

// Tells whether a teleporter leads somewhere now, as a number for its lights and sounds.
//   In:  r3 object: the object that may be a teleporter
//   Out: f1 = 1 if one can go in and come out somewhere, or come out of it; otherwise 0
// (name unconfirmed)
H3_REPLACE_DOUBLE(8229C820, teleporter_get_open_share, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    uint32_t isOpen = 0;
    const uint32_t teleporter = Call(ctx, base, teleporter_find_by_object, object);
    if (teleporter != 0)
    {
        // Which way does it work? 9: both, 10: only in, 11: only out
        const uint32_t data = Data(ctx, Load32(teleporter + 96));
        const uint32_t kind = Load8(SignedShort(data + 340) + data + 2);
        if (kind == 9 || kind == 10)
            isOpen = Call(ctx, base, teleporter_has_receiver, teleporter);
        if ((kind == 9 || kind == 11) && !True(isOpen))
            isOpen = Call(ctx, base, teleporter_has_sender, teleporter);
    }
    // As a number, because it moves lights and sounds
    return True(isOpen) ? Real(kOne) : Real(kZero);
})

// Tells whether one player must come after another in the list of leaders. The function that sorts the list calls this.
//   In:  r3 first: the one player
//        r4 second: the other
//        r5 order: how to compare: {+0 the rules, a byte each, 255 at the end; +4 (byte) 1 once the match has begun}
//   Out: r3 = 1 if the first one comes after the second one
// (name unconfirmed)
H3_REPLACE_INT(8229EFA0, leaders_is_behind, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only in a match that has rules
    if (EngineOfMatch(ctx) == 0)
        return 0;
    // One rule after the other, until one of them makes a difference
    const uint32_t isStarted = Load8(order + 4);
    uint32_t difference = 0;
    for (uint32_t rule = Load32(order); difference == 0 && Load8(rule) != 255; rule++)
        difference = Call(ctx, base, leaders_compare_players, first, second, uint32_t(Load8(rule)), isStarted);
    return int32_t(difference) > 0 ? 1u : 0u;
})

// Finds a player's place among all players of a match.
//   In:  r3 the player
//        r4 leaders: all players in their order {+0 the players, .., +120 (2 bytes) how many}
//        r5 order: 0 for the round, 1 for the match, others for the moment
//   Out: r3 = twice the number of those who are ahead of them, plus 1 if somebody stands equal
// (name unconfirmed)
H3_REPLACE_INT(8229F0C8, leaders_get_place, {
    const uint32_t player = ctx.r3.u32, leaders = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t rules = order == 0 ? kOrderByRound : order == 1 ? kOrderByMatch : kOrderNow;
    uint32_t ahead = 0;
    uint32_t equal = 0;
    for (uint32_t i = 0; int32_t(i) < Short(leaders + 120); i++)
    {
        // Everybody else who has a team
        const uint32_t other = Load32(leaders + i * 4);
        if (player == other)
            continue;
        if (other != kNone && Load32(TlsElement(ctx, kPlayers, other, 880) + 312) == kNone)
            continue;
        // One rule after the other, until one of them makes a difference
        uint32_t difference = 0;
        for (uint32_t rule = rules; difference == 0 && Load8(rule) != 255; rule++)
            difference = Call(ctx, base, leaders_compare_players, player, other, uint32_t(Load8(rule)), 0u);
        if (int32_t(difference) > 0)
            ahead++;
        else if (difference == 0)
            equal++;
        else
            break;  // The first one who is behind them: the rest is, too
    }
    return ahead * 2 + (int32_t(equal) > 0 ? 1 : 0);
})

// Makes the mark over a player's head: whether they are a friend, the letters on their armor, where it is, and whether they speak. All kinds
// of match begin with this one, and some change it afterwards.
//   In:  r3 engine: the rules
//        r4 controller: the controller of the one who looks, or kNone
//        r5 player: the player with the mark
//        r6 lookedAt: the player whom they aim at, or kNone
//        r7 isPlain: (byte) 1 for a mark without a picture
//        r8 mark: gets the mark: {+0 the player, +4 the picture, +8 a kind, +12 how to draw it, +16 bits, +20 how clear, +24 the
//          letters, +32 the position}
//   Out: r3 = 1 if there is a mark
// (name unconfirmed)
H3_REPLACE_INT(822E1300, engine_make_player_mark, {
    const uint32_t engine = ctx.r3.u32, controller = ctx.r4.u32, player = ctx.r5.u32, lookedAt = ctx.r6.u32, isPlain = ctx.r7.u32;
    const uint32_t mark = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The one who looks
    const uint32_t viewer = controller != kNone ? Load32(((controller + 46) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals)) : kNone;
    const uint32_t areEnemiesFunction = Load32(Load32(engine) + 180);
    Store16(frame.Address(0), 0);
    const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
    const uint32_t viewerTeam = Load32(TlsElement(ctx, kPlayers, viewer, 880) + 312);
    const uint32_t areEnemies = CallIndirect(ctx, base, areEnemiesFunction, engine, viewerTeam, Load32(data + 312), lookedAt,
        areEnemiesFunction);
    const uint32_t matchData = TlsSlot(ctx, tls::kGameEngineGlobals) + (player & 0xFFFF) * 24 + 66228;
    Store32(mark + 16, 0);
    Store32(mark + 4, True(isPlain) ? kNone : True(areEnemies) ? 1u : 0u);
    const double clear = Real(kOne);
    Store32(mark + 8, kNone);
    StoreFloat(mark + 20, clear);
    Store32(mark + 12, True(areEnemies) ? 2u : 0u);
    // A plain mark isn't drawn if the one who is aimed at is almost invisible
    if (lookedAt != kNone && True(isPlain))
    {
        const uint32_t body = Load32(TlsElement(ctx, kPlayers, lookedAt, 880) + 40);
        if (body != kNone && Real(Data(ctx, body) + 856) > Real(kInvisible))
            StoreFloat(mark + 20, Real(kZero));
    }
    Store32(mark, player);
    Store32(mark + 16, lookedAt == player ? 0x20u : 0u);
    // Enemies don't see the letters
    if (True(areEnemies))
        Store16(mark + 24, 0);
    else
    {
        // The three letters on their armor
        for (uint32_t i = 0; i < 4; i++)
        {
            const uint32_t letter = Load16(data + 134 + i * 2);
            Store16(frame.Address(i * 2), letter);
            if (letter == 0)
                break;
        }
        Store16(frame.Address(6), 0);
        Call(ctx, base, ustrncpy, mark + 24, frame.Address(0), 4u);
    }
    const uint32_t unit = Load32(data + 40);
    if (unit != kNone)
    {
        // They live: the mark is a bit above their head
        Call(ctx, base, object_get_head_position, unit, mark + 32);
        StoreFloat(mark + 40, Single(Real(mark + 40) + Real(kAboveHead)));
        if (True(areEnemies))
            return 1;
        // Do they speak, with the voice of this console or as the match says?
        const uint32_t canSpeak = Load8(kVoicesAreReady) != 0 && int32_t(Load32(kVoiceRules)) > 0
            && int32_t(Load32(kVoiceRules)) <= 2 ? 1u : 0u;
        uint32_t bits = 0;
        if (True(canSpeak) && True(Call(ctx, base, voice_player_speaks, player & 0xFFFF)))
            bits = 0x10;
        else
        {
            const uint32_t state = Load8(matchData + 20);
            bits = state == 1 ? 4u : state == 2 ? 0x10u : state == 3 ? 8u : 0u;
        }
        if (bits != 0)
            Store32(mark + 16, Load32(mark + 16) | bits);
        return 1;
    }
    // They are dead. The mark stays where the match says, or for three seconds where their body lies
    uint32_t isShown = 0;
    if (Load8(matchData) != 0 && Load16(matchData + 16) != 0)
    {
        Store32(mark + 32, Load32(matchData + 4));
        Store32(mark + 36, Load32(matchData + 8));
        Store32(mark + 40, Load32(matchData + 12));
        isShown = 1;
    }
    else
    {
        const uint32_t deadBody = Load32(data + 44);
        if (deadBody != kNone)
        {
            const uint32_t ticksDead = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(Data(ctx, deadBody) + 908);
            if (int32_t(ticksDead) < Short(TlsSlot(ctx, kGameTime) + 4) * 3)
            {
                Call(ctx, base, object_get_head_position, deadBody, mark + 32);
                StoreFloat(mark + 40, Single(Real(mark + 40) + Real(kAboveHead)));
                isShown = 1;
            }
        }
    }
    // A friend who is dead has a mark of their own
    if (!True(areEnemies))
    {
        Store32(mark + 12, 3);
        Store32(mark + 8, 1);
    }
    return isShown;
})

// Tells whether the match can go on, because no team or player has reached the number of points that wins.
//   Out: r3 = 1 if nobody has
// (name unconfirmed)
H3_REPLACE_INT(822E1D20, match_nobody_has_enough_points, {
    GuestFrame frame(ctx, base, 48);
    // In a match with teams it is the points of the teams that count
    if (True(Call(ctx, base, engine_has_teams)))
    {
        for (uint32_t team = 0; team < 8; team++)
        {
            const uint32_t points = Call(ctx, base, team_get_points, team);
            if (int32_t(points) >= int32_t(Call(ctx, base, game_engine_get_points_to_win)))
                return 0;
        }
        return 1;
    }
    // No teams: each player for themselves
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t points = Call(ctx, base, player_get_score_for_limit, Load32(frame.Address(8)));
        if (int32_t(points) >= int32_t(Call(ctx, base, game_engine_get_points_to_win)))
            return 0;
    }
    return 1;
})

// Loads one of the program files with sound effects and checks that it has the right version. The game ends if something is wrong with
// it.
//   In:  r3 which: which one
//   Out: r3 = the loaded file
// (name unconfirmed)
H3_REPLACE_INT(822F7D08, sound_effect_library_load, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t library = Call(ctx, base, LoadLibraryA, Load32(kLibraryNames + (which << 2)));
    if (library == 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    // Its first function tells who has made it and which version it is
    const uint32_t getVersion = Call(ctx, base, GetProcAddress, library, 1u);
    if (getVersion == 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    if (CallIndirect(ctx, base, getVersion, 0u, frame.Address(0), frame.Address(4)) == 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    // The version has two numbers, both must be the right ones
    const uint32_t wanted = kLibraryVersions + (which << 3);
    if (Load32(frame.Address(0)) != Load32(wanted) || Load32(frame.Address(4)) != Load32(wanted + 4))
        return Call(ctx, base, game_stop_for_bad_disc);
    return library;
})

// Tells how much one thing changes how good a place is: 1 in the middle of its shape, less to the edge, and 0 outside of it.
//   In:  r3 position: the place
//        r4 influence: the thing {+0 (byte) the shape, +4 the inner radius, +8 the outer one, +12 the height, +16 where it is and how it
//          is turned}
//        r5 out: gets the number
//   Out: r3 = 1 if the place is inside
// (name unconfirmed)
H3_REPLACE_INT(8227BD90, spawn_influence_get_share, {
    const uint32_t position = ctx.r3.u32, influence = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t shape = Load8(influence);
    const uint32_t matrix = influence + 16;
    StoreFloat(out, Real(kZero));
    uint32_t isInside = 0;
    if (shape == 0 || shape == 2)
    {
        // A cylinder or a cone. The bigger one of both radii counts
        // A cone needs the direction in which it looks
        if (shape == 2)
        {
            Call(ctx, base, matrix4x3_transform_vector, matrix, kAhead, frame.Address(8));
            Call(ctx, base, vector3d_normalize_in_place, frame.Address(8));
        }
        const double inner = Real(influence + 4);
        const double outer = Real(influence + 8);
        ctx.f1.f64 = inner > outer ? inner : outer;
        ctx.f2.f64 = Real(influence + 12);
        if (shape == 0)
            isInside = Call(ctx, base, cylinder_test_point, position, matrix, 0u, 0u, frame.Address(0));
        else
            isInside = Call(ctx, base, place_is_in_cone, position, matrix, frame.Address(8), 0u, 0u, frame.Address(0));
        // Outside it changes nothing
        if (!True(isInside))
            return isInside;
        // Between the inner and the outer radius the number goes down from 1 to 0
        const double distance = Real(frame.Address(0));
        const float width = float(outer - inner);
        if (distance > inner && width > Real(kAlmostNothing))
            StoreFloat(out, ClampToUnit(Single(Single(outer - distance) / width)));
        else
            StoreFloat(out, Real(kOne));
        return isInside;
    }
    // The other shapes have no edge where it gets less: a tube with round ends, a box or a ball
    ctx.f1.f64 = Real(influence + 4);
    if (shape == 1)
    {
        ctx.f2.f64 = Real(influence + 8);
        isInside = Call(ctx, base, capsule_contains_point, position, matrix);
    }
    else if (shape == 3)
    {
        ctx.f2.f64 = Real(influence + 8);
        ctx.f3.f64 = Real(influence + 12);
        isInside = Call(ctx, base, box_contains_point, position, matrix);
    }
    else
        isInside = Call(ctx, base, point_in_sphere, position, influence + 56);
    if (True(isInside))
        StoreFloat(out, Real(kOne));
    return isInside;
})

// Finds how a thing that flies or explodes changes the places where players appear: the settings for its kind, its speed and how far it
// reaches.
//   In:  r3 the object
//        r4 velocity: gets how fast it moves
//        r5 radius: gets how far it reaches
//   Out: r3 = the settings {.., +12 the kind, +16 how far, +20 how many seconds ahead, +24 the slowest speed}, or 0 if it has none
// (name unconfirmed)
H3_REPLACE_INT(8227DEC0, vehicle_get_spawn_influence, {
    const uint32_t object = ctx.r3.u32, velocity = ctx.r4.u32, radius = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t kind = Load32(Data(ctx, object));
    // The level can have settings of its own
    const uint32_t scenario = Load32(kScenario);
    uint32_t settings = scenario != 0 ? FindSettings(scenario + 716, kind) : 0;
    if (settings == 0)
    {
        // Otherwise those for all levels, from the data about multiplayer
        const uint32_t globals = Load32(kGameGlobalsTag);
        if (globals == 0 || Load32(globals + 416) == kNone)
            return 0;
        const uint32_t multiplayer = TagData(Load32(globals + 416));
        if (multiplayer == 0 || int32_t(Load32(multiplayer + 12)) <= 0)
            return 0;
        const uint32_t universal = Load32(multiplayer + 16);
        if (universal == 0)
            return 0;
        const uint32_t spawning = Load32(universal + 280);
        if (spawning == 0)
            return 0;
        settings = FindSettings(spawning + 116, kind);
        if (settings == 0)
            return 0;
    }
    Call(ctx, base, object_get_velocities, object, velocity, 0u);
    // Without a number of their own, take the size of the object
    const double ownRadius = Real(settings + 16);
    StoreFloat(radius, ownRadius > Real(kAlmostNothing) ? ownRadius : Real(Data(ctx, object) + 44));
    return settings;
})

// Compares two lines of the scoreboard. Teams stand by their points, each team stands before its players, and players stand by their
// place.
//   In:  r3 one: the one line {+0 1 for a team or 0 for a player, +4 the player, +8 a number for those without one, .., +240 the team}
//        r4 other: the other line
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one does, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248F2B8, scoreboard_compare_lines, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const uint32_t kind = Load32(one);
    const uint32_t otherKind = Load32(other);
    const uint32_t team = Load32(one + 240);
    const uint32_t otherTeam = Load32(other + 240);
    if (kind == 1 && otherKind == 1)
        return CompareTeams(ctx, base, team, otherTeam, hasTeams);
    // A team and a player: the player comes after their own team
    if (kind == 1 && otherKind == 0)
        return team == otherTeam ? kNone : CompareTeams(ctx, base, team, otherTeam, hasTeams);
    if (kind == 0 && otherKind == 1)
        return team == otherTeam ? 1 : CompareTeams(ctx, base, team, otherTeam, hasTeams);
    // Two players
    if (hasTeams && team != otherTeam)
        return CompareTeams(ctx, base, team, otherTeam, hasTeams);
    const uint32_t player = Load32(one + 4);
    const uint32_t otherPlayer = Load32(other + 4);
    // Lines without a player are at the end, those with a bigger number first
    if (player == kNone && otherPlayer == kNone)
        return Load32(other + 8) - Load32(one + 8);
    if (player == kNone)
        return 1;
    if (otherPlayer == kNone)
        return kNone;
    const uint32_t places = Call(ctx, base, players_compare_for_places, player, otherPlayer);
    if (places != 0)
        return places;
    return team != otherTeam ? team - otherTeam : player - otherPlayer;
})

// Sorts the list with actors and squads that could be deleted to make room by their time. It divides the list in two parts around one
// entry, does the smaller part first, and keeps the other one for later. Eight entries or fewer are sorted by a simpler function.
//   In:  r3 first: the first entry, 12 bytes each: {1 for an actor, handle, time}
//        r4 count: how many
//        r6 compare: the function that compares them; not used, because the comparison is built in
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F0AC0, ai_erase_list_sort, {
    const uint32_t first = ctx.r3.u32, count = ctx.r4.u32, compare = ctx.r6.u32;
    // The original stores this argument in the part of the stack that belongs to the caller
    Store32(ctx.r1.u32 + 44, compare);
    GuestFrame frame(ctx, base, 320);
    if (count < 2)
        return first;
    uint32_t low = first;
    uint32_t high = first + count * 12 - 12;
    // The parts that wait: their first entries at 128, their last ones at 0
    uint32_t waiting = 0;
    while (true)
    {
        uint32_t isPart = 0;
        const uint32_t number = (high - low) / 12 + 1;
        if (number <= 8)
            Call(ctx, base, slot_candidates_sort, low, high);
        else
        {
            // The entry in the middle is the one to compare with; it waits at the beginning
            SwapEntries(low + (number >> 1) * 12, low);
            uint32_t up = low;
            uint32_t down = high + 12;
            while (true)
            {
                // From the left, look for one that comes after it, and from the right for one that comes before it
                do
                    up += 12;
                while (up <= high && !IsBefore(low, up));
                do
                    down -= 12;
                while (down > low && !IsBefore(down, low));
                if (down < up)
                    break;
                SwapEntries(up, down);
            }
            // It goes between both parts
            SwapEntries(low, down);
            const bool hasLeft = low + 12 < down;
            const bool hasRight = up < high;
            // The bigger part waits
            if (int32_t(down - low - 1) >= int32_t(high - up))
            {
                if (hasLeft)
                {
                    Store32(frame.Address(128 + waiting * 4), low);
                    Store32(frame.Address(waiting * 4), down - 12);
                    waiting++;
                }
                if (hasRight)
                    low = up;
                isPart = hasRight ? 1u : 0u;
            }
            else
            {
                if (hasRight)
                {
                    Store32(frame.Address(128 + waiting * 4), up);
                    Store32(frame.Address(waiting * 4), high);
                    waiting++;
                }
                if (hasLeft)
                    high = down - 12;
                isPart = hasLeft ? 1u : 0u;
            }
        }
        if (isPart != 0)
            continue;
        // This part is done. Is there another one?
        if (waiting == 0)
            return low;
        waiting--;
        low = Load32(frame.Address(128 + waiting * 4));
        high = Load32(frame.Address(waiting * 4));
    }
})

// Makes a list inside of a list, moves the light into it, and starts the animations: the other lines go to the background.
//   In:  r3 list: the list on the screen {.., +28 its first line, .., +312 the line that was lit}
//        r4 settings: how the inner list looks
//        r5 key: which entry of it gets the light, or 0 or kNone for the one that it has already
//   Out: r3 = 1 if there is an inner list now
// (name unconfirmed)
H3_REPLACE_INT(824E2FD8, list_widget_make_inner_list, {
    const uint32_t list = ctx.r3.u32, settings = ctx.r4.u32, key = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t screen = Call(ctx, base, widget_find_own_screen, list);
    const uint32_t litLine = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0;
    const uint32_t inner = Call(ctx, base, widget_make_line, litLine, settings);
    if (inner == 0)
        return 0;
    // Which entry gets the light?
    uint32_t entry = 0;
    if (key != kNone && key != 0)
    {
        entry = Call(ctx, base, ui_find_child_by_key, Call(ctx, base, widget_find_own_screen, list), key, frame.Address(0));
        if (entry != 0)
            Store32(inner + 284, key);
    }
    else
        entry = Call(ctx, base, list_widget_get_data, inner);
    // There must be a line that can be lit, and it must belong to the inner list. Otherwise, remove the list again
    const uint32_t part = entry != 0 ? Call(ctx, base, widget_find_first_to_light, inner) : 0;
    if (part == 0 || Load32(part + 8) != 5 || Call(ctx, base, triple_value_get, part + 16) != inner)
    {
        Call(ctx, base, list_widget_remove_inner_list, list, inner);
        return 0;
    }
    Call(ctx, base, screen_set_lit_part, screen, part, 1u, 0u);
    CallMethod(ctx, base, inner, 12);
    // All lines go to the background, except for the one where the inner list opens
    Call(ctx, base, widget_start_animation, list, 22u, kNone, 0u);
    for (uint32_t line = Call(ctx, base, triple_value_get, list + 28); line != 0; line = Call(ctx, base, triple_value_get, line + 40))
        Call(ctx, base, widget_start_animation, line, line != litLine ? 23u : 22u, kNone, 1u);
    Call(ctx, base, widget_start_animation, inner, 26u, kNone, 1u);
    Store8(inner + 316, 1);
    Store32(list + 312, litLine);
    CallMethod(ctx, base, screen, 180, inner);
    return 1;
})

// Takes the three letters for the armor that a player has typed. They must be a letter and two digits; some are reserved for other
// people, and some are not allowed. The player gets a message if they can't be used.
//   In:  r3 the page
//        r4 user: which user
//        r5 typed: what they have typed
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(824BA2B0, looks_page_take_letters, {
    const uint32_t page = ctx.r3.u32, user = ctx.r4.u32, typed = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2624);
    // Four characters at most, as big letters, and a copy with one byte for each
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t letter = Load16(typed + i * 2);
        Store16(frame.Address(8 + i * 2), letter);
        if (letter == 0)
            break;
    }
    Store16(frame.Address(14), 0);
    Call(ctx, base, wide_string_to_upper, frame.Address(8), 4u);
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t letter = Load16(frame.Address(8 + i * 2));
        Store8(frame.Address(i), i == 3 ? 0u : letter <= 127 ? letter : uint32_t('?'));
        if (letter == 0)
            break;
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t letter = Load16(frame.Address(8 + i * 2));
        Store16(frame.Address(16 + i * 2), letter);
        if (letter == 0)
            break;
    }
    Store16(frame.Address(22), 0);
    if (!True(Call(ctx, base, short_name_is_valid, frame.Address(16))))
        return Call(ctx, base, player_message_show, kPlayerMessages, kTagIsWrong, 0u, 0u, user, 0u, 1u);
    // Are they reserved for somebody else?
    const uint32_t getText = Load32(Load32(page) + 124);
    Store16(frame.Address(544), 0);
    const uint32_t hasReserved = CallIndirect(ctx, base, getText, page, kReservedTags, frame.Address(544), 0u, 63u);
    if (!True(hasReserved))
        return hasReserved;
    if (IsListed(ctx, base, frame.Address(0), frame.Address(544), frame.Address(288)))
        return Call(ctx, base, player_message_show, kPlayerMessages, kReservedTags, 0u, 0u, user, 0u, 1u);
    // Or not allowed at all?
    const uint32_t hasDisallowed = CallMethod(ctx, base, page, 124, kDisallowedTags, frame.Address(544));
    if (!True(hasDisallowed))
        return hasDisallowed;
    if (IsListed(ctx, base, frame.Address(0), frame.Address(544), frame.Address(32)))
        return Call(ctx, base, player_message_show, kPlayerMessages, kDisallowedTags, 0u, 0u, user, 0u, 1u);
    // All is well: store them with the player's settings
    const uint32_t profile = kUserSettingsKept + user * 2512;
    return profile != 0 ? Call(ctx, base, profile_set_short_name, profile, frame.Address(16), 1u) : 0;
})

// Makes the lists of a chooser: what can be chosen in it depends on what it is for.
//   In:  r3 chooser: the page {.., +200 the user, .., +404 its lists, .., +532 how many, .., +6792 what is chosen: 0 a campaign, 1 a
//          difficulty, 2 a map, 3 a game, 4 a group of games on the internet, 5 a film, 6 nothing, 7 who can join}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(824C79C8, chooser_make_lists, {
    const uint32_t chooser = ctx.r3.u32;
    // Memory for texts
    GuestFrame frame(ctx, base, 16464);
    const uint32_t lists = Call(ctx, base, screen_make_lists, chooser);
    const uint32_t kind = Load32(chooser + 6792);
    if (kind > 7 || kind == 6)
        return lists;
    if (kind == 0)
    {
        const uint32_t list = Call(ctx, base, menu_memory_allocate, 26904u);
        if (list == 0)
            return 0;
        SetUpList(list, kMissionList);
        // 64 empty entries
        for (uint32_t entry = list + 272; entry != list + 272 + 64 * 416; entry += 416)
        {
            Call(ctx, base, listed_file_construct, entry, kNone, kNoText, kNoText, kNone, kNone);
            Store32(entry + 400, kNone);
            Store32(entry, kFileEntry);
            Store32(entry + 404, kNone);
            Store8(entry + 408, 0);
            Store16(entry + 410, 0);
        }
        Store32(list + 26896, 0);
        return GiveListToScreen(ctx, base, chooser, list);
    }
    if (kind == 1)
    {
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1912u);
        const uint32_t list = memory != 0 ? Call(ctx, base, difficulty_list_construct, memory) : 0;
        return list != 0 ? GiveListToScreen(ctx, base, chooser, list) : 0;
    }
    if (kind == 2)
    {
        // Maps: "recent_maps" and "recent_maps_description"
        const GroupTexts texts = { frame.Address(8192), frame.Address(4096), frame.Address(12288), frame.Address(0) };
        return MakeGroupList(ctx, base, chooser, texts, menu::kRecentMaps, menu::kRecentMapsDescription, 32488, kMapGroupList, 49, 32484);
    }
    if (kind == 3)
    {
        // Games: "recent_games" and "recent_games_description"
        const GroupTexts texts = { frame.Address(2048), frame.Address(6144), frame.Address(10240), frame.Address(14336) };
        return MakeGroupList(ctx, base, chooser, texts, menu::kRecentGames, menu::kRecentGamesDescription, 8308, kGameGroupList, 10, 8304);
    }
    if (kind == 4)
    {
        // Groups of games on the internet
        const uint32_t list = Call(ctx, base, menu_memory_allocate, 7280u);
        if (list == 0)
            return 0;
        SetUpList(list, kInternetGroupList);
        Store32(list + 7276, 0);
        return GiveListToScreen(ctx, base, chooser, list);
    }
    if (kind == 5)
    {
        // Films, which belong to a user
        const uint32_t list = Call(ctx, base, menu_memory_allocate, 4588u);
        if (list == 0)
            return 0;
        Store32(list + 4584, Load32(chooser + 200));
        SetUpList(list, kFilmGroupList);
        Store32(list + 4580, 0);
        return GiveListToScreen(ctx, base, chooser, list);
    }
    // Who can join
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 1792u);
    if (list == 0)
        return 0;
    SetUpList(list, kNetworkModeList);
    Call(ctx, base, network_mode_entries_construct, list + 560);
    Store32(list + 1784, 0);
    Store32(list + 1788, chooser);
    return GiveListToScreen(ctx, base, chooser, list);
})

// Gives one of the numbers that the console's tool for measuring the drawing asks for: how often pictures come, how long the processor
// and the graphics chip wait for each other, and how busy the parts of the chip are.
//   In:  r3 device: the device {.., +10896 where the chip writes, .., +16544 how many pictures, .., +21556 how many ticks the last
//          picture took, .., +21568 how many ticks a second has, +21572 the same as a factor, .., +21592 and +21596 how long was waited,
//          +21600 the number of the last time, .., +21648 a number}
//        r4 which: which number, 0 to 18
//   Out: f1 = the number; if it isn't known, one that is no number (NaN)
// (name unconfirmed)
H3_REPLACE_DOUBLE(82146AA8, device_get_measurement, {
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(0), 0x7FFFFFFF);
    const double unknown = Real(frame.Address(0));
    // Numbers that the device keeps itself
    const uint32_t ticks = Load32(device + 21556);
    switch (which)
    {
        case 0: return Single(Single(double(ticks)) * Real(device + 21572));
        case 1: return ticks != 0 ? Single(Real(device + 21568) / Single(double(ticks))) : unknown;
        case 2: return Single(double(Load32(device + 16544)));
        // The waiting of the one, of the other, and the rest
        case 3: return InPercent(Single(Single(double(Load32(device + 21592))) / Single(double(ticks))));
        case 4: return InPercent(Single(Single(double(Load32(device + 21596))) / Single(double(ticks))));
        case 5:
        {
            const uint32_t rest = ticks - Load32(device + 21596) - Load32(device + 21592);
            return InPercent(Single(Single(double(rest)) / Single(double(ticks))));
        }
        case 6:
        {
            // Three of eight times that the chip has written, with the last byte first
            const uint32_t number = Load32(device + 21600);
            const uint32_t times = Load32(device + 10896) + 64;
            const uint32_t newest = __builtin_bswap32(Load32(times + ((number + 1) & 7) * 4));
            const uint32_t middle = __builtin_bswap32(Load32(times + (number & 7) * 4));
            const uint32_t oldest = __builtin_bswap32(Load32(times + ((number - 1) & 7) * 4));
            if (newest == 0)
                return unknown;
            Store32(device + 21600, number + 2);
            if (middle == 0 || oldest == 0)
                return unknown;
            // The chip's clock has 32 bits; a smaller number means that it began again
            constexpr uint64_t kOneRound = uint64_t(1) << 32;
            const uint64_t end = middle > oldest ? middle : middle + kOneRound;
            const uint64_t next = newest > end ? newest : newest + kOneRound;
            const double part = AsNumber(ctx, base, next - end);
            return InPercent(Single(part / AsNumber(ctx, base, next - oldest)));
        }
        default: break;
    }
    if (which == 17)
        return Single(double(Load32(device + 21648)));
    // The rest comes from the counters of the chip
    if (which > 18 || Call(ctx, base, chip_counters_read_back, device) == 0)
        return unknown;
    if (which == 7 || which == 18)
    {
        // How long it was not idle
        const uint64_t idle = which == 7 ? Counted(12) - Load32(kCountersAtStart) : Counted(12);
        if (idle == 0)
            return unknown;
        const uint64_t all = Counted(4);
        const double idleNumber = AsNumber(ctx, base, idle);
        return InPercent(Single(Real(kWhole) - Single(idleNumber / AsNumber(ctx, base, all))));
    }
    if (which >= 8 && which <= 10)
    {
        // How its work is shared between two kinds, and what neither of them does
        const uint64_t all = Counted(124);
        if (all == 0)
            return unknown;
        if (which != 9)
        {
            const double part = AsNumber(ctx, base, Counted(which == 8 ? 132 : 140));
            return InPercent(Single(part / AsNumber(ctx, base, all)));
        }
        const double allNumber = AsNumber(ctx, base, all);
        const double withoutOne = allNumber - AsNumber(ctx, base, Counted(132));
        return InPercent(Single((withoutOne - AsNumber(ctx, base, Counted(140))) / allNumber));
    }
    // How busy other parts were, measured by the whole time
    uint64_t busy = 0;
    switch (which)
    {
        case 11: busy = Counted(444) + Counted(436); break;
        case 12: busy = Counted(452); break;
        case 13: busy = Counted(236); break;
        case 14: busy = Counted(92); break;
        case 15: busy = Counted(460) << 1; break;
        default: busy = Counted(468) << 1; break;
    }
    Call(ctx, base, sub_825AF080, h3::native::Whole{ busy }, h3::native::Whole{ Counted(4) });
    return ctx.f1.f64;
})
