// Functions for menus: lists that keep their lines in a table, choosing what to play, hints, and the settings in a user's profile.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(821189A8, user_get_relation_to_object);
H3_GAME_FUNCTION(8219FAA0, shared_state_get_last_network_kind);
H3_GAME_FUNCTION(8219FB40, shared_state_set_last_network_kind);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(8247C8A0, user_settings_set_look_inversion);
H3_GAME_FUNCTION(8247C928, user_settings_set_crouch_lock);
H3_GAME_FUNCTION(8247C9B0, user_settings_set_look_centering);
H3_GAME_FUNCTION(8247CA38, user_settings_set_button_layout);
H3_GAME_FUNCTION(8247CAA0, user_settings_set_stick_layout);
H3_GAME_FUNCTION(8247CB08, user_settings_set_look_sensitivity);
H3_GAME_FUNCTION(8247CB70, user_settings_set_camera_horizontal_inversion);
H3_GAME_FUNCTION(8247CBD8, user_settings_set_camera_panning);
H3_GAME_FUNCTION(8247CC40, user_settings_set_camera_look_sensitivity);
H3_GAME_FUNCTION(8247CCA8, user_settings_set_camera_speed);
H3_GAME_FUNCTION(8247CD10, user_settings_set_camera_thrust);
H3_GAME_FUNCTION(8247CD78, user_settings_set_difficulty);
H3_GAME_FUNCTION(8247CDE0, user_settings_set_last_level);
H3_GAME_FUNCTION(8247CED0, user_settings_set_level_finished);
H3_GAME_FUNCTION(8247CF80, user_settings_set_insertion_point);
H3_GAME_FUNCTION(8247D0E8, user_settings_set_level_flag);
H3_GAME_FUNCTION(8247D270, user_settings_set_looks_flag);
H3_GAME_FUNCTION(8247D698, user_settings_set_emblem);
H3_GAME_FUNCTION(8247D8A0, user_settings_set_armor);
H3_GAME_FUNCTION(8247DB28, profile_set_short_name);
H3_GAME_FUNCTION(8247DC18, profile_set_short_name_for_internet);
H3_GAME_FUNCTION(8247DDD8, user_settings_set_voice_proximity);
H3_GAME_FUNCTION(8247DF40, user_settings_set_tips_seen);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(8247E968, user_apply_controls);
H3_GAME_FUNCTION(82482078, menu_find_screen);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(826BE288, XUserReadProfileSettings);
H3_GAME_FUNCTION(826BE2F0, XUserWriteProfileSettings);

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    // Places in the game's memory
    constexpr uint32_t kProfileSettingNames = 0x82024684;  // the numbers of the 14 settings that the console keeps for all games

    // Functions of a list with data
    enum DataFunction : uint32_t { kFirstLine = 24, kNextLine = 28, kGetEntry = 40, kGetName = 52, kShowAll = 92, kLeaveOut = 96 };
    constexpr uint32_t kPageClose = 192;

    // The table of a list {.., +36 the size of a line, .., +56 how many places are in use, .., +68 the lines}. The first two bytes of a line
    // belong to the table: 0 means that the place is free
    constexpr uint32_t kTable = 8, kLineSize = 36, kPlaces = 56, kLines = 68;

    // The description of a line in a list from the level's data, 40 bytes: how many numbers and where {name of the column, number}, how many
    // texts and where {name of the column, 32 bytes}, how many others and where {name of the column, ..}, .., +36 the picture
    enum Entry : uint32_t { kNumbers = 0, kTexts = 12, kOthers = 24, kPicture = 36, kEntrySize = 40 };

    // The lines of a list that aren't shown: up to 31 rules {column, number}, and how many there are
    constexpr uint32_t kRules = 8, kRuleCount = 264;

    // What a user sees around: 20 objects {object, distance (squared)}, .., the user, .., how near something has to be
    constexpr uint32_t kSeen = 20, kSeenSize = 12, kSeenBy = 3248, kNear = 3260;
    constexpr uint32_t kEnemy = 3, kUserSize = 2512, kPlayerSize = 880;

    // The character that a user controls, or kNone
    uint32_t UnitOf(PPCContext& ctx, uint32_t user)
    {
        const uint32_t player = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) : kNone;
        return player != kNone ? Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 40) : kNone;
    }

    // Did the console give a whole number for this setting? {where it comes from: 1 the console's own settings, .., +24 its kind: 1 a whole
    // number, .., +32 the value}
    bool IsWholeNumber(uint32_t setting) { return Load8(setting + 24) == 1; }
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824A0FF4, do_nothing_0ff4, {
    return ctx.r3.u32;
})

// Gives the address of something that never moves.
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(824A4988, profile_read_task_get_name, {
    constexpr uint32_t kPlace = 0x82050754;
    return kPlace;
})

// Gives the address of something that never moves.
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(824A4E68, profile_write_task_get_name, {
    constexpr uint32_t kPlace = 0x82050770;
    return kPlace;
})

// Adds a line to a list that keeps its lines in a table.
//   In:  r3 list: the list {.., +8 the table}
//   Out: r3 = the new line
// (name unconfirmed)
H3_REPLACE_INT(824A0E50, stored_list_new_line, {
    const uint32_t list = ctx.r3.u32;
    return Call(ctx, base, datum_new, Load32(list + 8));
})

// Deletes a line of a list that keeps its lines in a table.
//   In:  r3 list: the list {.., +8 the table}
//        r4 line: which line
// (name unconfirmed)
H3_REPLACE_INT(824A0E58, stored_list_delete_line, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    return Call(ctx, base, datum_delete, Load32(list + 8), line);
})

// How many lines a list can keep.
//   In:  r3 list: the list {.., +8 the table}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A0E60, stored_list_get_room, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t table = Load32(list + 8);
    if (table != 0)
        return Load32(table + 32);
    return 0;
})

// How many lines a list has.
//   In:  r3 list: the list {.., +8 the table}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A0E80, stored_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t table = Load32(list + 8);
    if (table != 0)
        return Load32(table + 60);
    return 0;
})

// Gives the first line of a list.
//   In:  r3 list: the list {.., +8 the table}
//   Out: r3 = the line, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A0EA0, stored_list_get_first, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t table = Load32(list + 8);
    if (table != 0)
        return Call(ctx, base, data_next_handle, table, kNone);
    return kNone;
})

// Gives the next line of a list.
//   In:  r3 list: the list {.., +8 the table}
//        r4 line: the line before
//   Out: r3 = the line, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A0EC0, stored_list_get_next, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    const uint32_t table = Load32(list + 8);
    if (table != 0)
        return Call(ctx, base, data_next_handle, table, line);
    return kNone;
})

// Gives the line before a line of a list, or the last one.
//   In:  r3 list: the list {.., +8 the table}
//        r4 the line, or kNone for the last one
//   Out: r3 = the line, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A0ED8, stored_list_get_previous, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    const uint32_t table = Load32(list + kTable);
    if (table == 0)
        return kNone;
    const uint32_t places = Load32(table + kPlaces), place = (line == kNone ? places : uint16_t(line)) - 1;
    if (int32_t(place) < 0 || int32_t(place) >= int32_t(places))
        return kNone;
    // Go backwards to one that is in use. (The game also looks at the place before the first one)
    // (A line's handle: the number at its beginning in the upper half, its place in the lower one)
    const uint32_t lineSize = Load32(table + kLineSize), lines = Load32(table + kLines);
    for (int32_t now = int32_t(place); now >= -1; --now)
        if (const uint32_t number = Load16(lines + uint32_t(now) * lineSize); number != 0)
            return (number << 16) | uint32_t(now);
    return kNone;
})

// Copies the data of a line of a list.
//   In:  r3 list: the list {.., +8 the table}
//        r4 the line
//        r5 to: where to put it
//        r6 size: how many bytes
//   Out: r3 = 1 if there is such a line
// (name unconfirmed)
H3_REPLACE_INT(824A0F58, stored_list_copy_line, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // The table checks whether the line still exists
    const uint32_t table = Load32(list + kTable);
    const uint32_t data = table != 0 ? Call(ctx, base, datum_try_and_get, table, line) : 0;
    if (data == 0)
        return 0;
    Call(ctx, base, memory_copy, to, data, size);
    return 1;
})

// Replaces the data of a line of a list; its first two bytes, which belong to the table, stay.
//   In:  r3 list: the list {.., +8 the table}
//        r4 the line
//        r5 from: the new data
//        r6 size: how many bytes
// (name unconfirmed)
H3_REPLACE_INT(824A0FC0, stored_list_set_line, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, from = ctx.r5.u32, size = ctx.r6.u32;
    // The first two bytes stay as they are
    constexpr uint32_t kOfTheTable = 2;
    if (int32_t(size - kOfTheTable) <= 0)
        return list;
    const uint32_t table = Load32(list + kTable), place = Load32(table + kLines) + uint16_t(line) * Load32(table + kLineSize);
    return Call(ctx, base, memory_copy, place + kOfTheTable, from + kOfTheTable, size - kOfTheTable);
})

// Gives the place of a line in the table.
//   In:  r3 list: the list {.., +8 the table}
//        r4 the line
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is such a line
// (name unconfirmed)
H3_REPLACE_INT(824A1098, stored_list_get_line_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Load32(list + kTable);
    if (table == 0 || Call(ctx, base, datum_try_and_get, table, line) == 0)
        return 0;
    // The lower half of a line's handle is its place
    Store32(numberAt, uint16_t(line));
    return 1;
})

// Gives a line's own name as its number.
//   In:  r5 line: the name
//        r6 numberAt: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A1160, list_get_same_number, {
    const uint32_t line = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, line);
    return 1;
})

// A list begins if it is known where its lines come from.
//   In:  r3 list: the list {.., +4 its name, .., +268 where the lines come from}
//        r4 name: its name
//   Out: r3 = 1 if it can begin
// (name unconfirmed)
H3_REPLACE_INT(824A1170, list_begin_if_known, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    if (Load32(list + 268) != kNone)
    {
        Store32(list + 4, name);
        return 1;
    }
    return 0;
})

// Collects the names of all columns that the lines of a list have: numbers, texts and others. Each name is written down once.
//   In:  r3 the list
//        r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A11D0, data_list_get_columns, {
    const uint32_t list = ctx.r3.u32, columns = ctx.r4.u32, countAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t entry = frame.Address(0);
    Store32(countAt, 0);
    uint32_t line = CallMethod(ctx, base, list, kFirstLine, columns);
    // Every line of the list: its description says which columns it has
    for (; line != kNone; line = CallMethod(ctx, base, list, kNextLine, line))
    {
        if (!True(CallMethod(ctx, base, list, kGetEntry, line, entry, kEntrySize)))
            continue;
        // Its three kinds of columns, and how large each of them is. The name comes first
        struct Kind { uint32_t at, size; };
        for (const auto [at, size] : { Kind{ kNumbers, 8 }, Kind{ kTexts, 36 }, Kind{ kOthers, 8 } })
        {
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(entry + at)); ++i)
            {
                const uint32_t column = Load32(Load32(entry + at + 4) + i * size), count = Load32(countAt);
                bool isKnown = false;
                for (uint32_t k = 0; int32_t(k) < int32_t(count); ++k)
                    isKnown |= Load32(columns + k * 4) == column;
                if (isKnown)
                    continue;
                // A new one
                Store32(columns + count * 4, column);
                Store32(countAt, Load32(countAt) + 1);
            }
        }
    }
    return line;
})

// Looks up a number in a line of a list by the name of its column.
//   In:  r3 the list
//        r4 the line
//        r5 column: the name of the column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if the line has such a column
// (name unconfirmed)
H3_REPLACE_INT(824A14B0, data_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t entry = frame.Address(0);
    // The description of the line
    if (!True(CallMethod(ctx, base, list, kGetEntry, line, entry, kEntrySize)))
        return 0;
    // {name of the column, number}
    const uint32_t count = Load32(entry + kNumbers), numbers = Load32(entry + kNumbers + 4);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        if (Load32(numbers + i * 8) != column)
            continue;
        Store32(numberAt, Load32(numbers + i * 8 + 4));
        return 1;
    }
    return 0;
})

// Looks up which picture belongs to a line of a list.
//   In:  r3 the list
//        r4 the line
//        r5 pictureAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A1668, data_list_get_picture, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, pictureAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t entry = frame.Address(0);
    if (!True(CallMethod(ctx, base, list, kGetEntry, line, entry, kEntrySize)))
        return 0;
    // Not every line has one
    const uint32_t picture = Load32(entry + kPicture);
    if (picture == kNone || picture == 0)
        return 0;
    Store32(pictureAt, picture);
    return 1;
})

// Is a line of a list shown? Not if one of its numbers is among those that shall be hidden.
//   In:  r3 list: the list {.., +8 pairs of column and number, .., +264 how many}
//        r4 the line
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824A1958, data_list_line_is_shown, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t numberAt = frame.Address(0);
    Store32(numberAt, kNone);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + kRuleCount)); ++i)
    {
        // Has the line such a column, and the number of the rule in it?
        const uint32_t rule = list + kRules + i * 8;
        if (True(CallMethod(ctx, base, list, kGetName, line, Load32(rule), numberAt)) && Load32(numberAt) == Load32(rule + 4))
            return 0;
    }
    return 1;
})

// No lines of a list are hidden any more.
//   In:  r3 the list
// (name unconfirmed)
H3_REPLACE_INT(824A19F8, data_list_show_all, {
    const uint32_t list = ctx.r3.u32;
    Store32(list + 264, 0);
    return ctx.r3.u32;
})

// Hides all lines of a list that have a certain number in a column. There can be 31 such rules.
//   In:  r3 list: the list {.., +8 pairs of column and number, .., +264 how many}
//        r4 the column
//        r5 the number
// (name unconfirmed)
H3_REPLACE_INT(824A1A08, data_list_hide, {
    const uint32_t list = ctx.r3.u32, column = ctx.r4.u32, number = ctx.r5.u32;
    constexpr uint32_t kMostRules = 31;
    const uint32_t count = Load32(list + kRuleCount);
    if (count + 1 > kMostRules)
        return ctx.r3.u32;
    // A new rule behind the others
    Store32(list + kRules + count * 8, column);
    Store32(list + kRules + Load32(list + kRuleCount) * 8 + 4, number);
    Store32(list + kRuleCount, Load32(list + kRuleCount) + 1);
    return ctx.r3.u32;
})

// Hides all lines of a list, each by its number in a column.
//   In:  r3 the list
//        r4 the column
// (name unconfirmed)
H3_REPLACE_INT(824A1A48, data_list_hide_all, {
    const uint32_t list = ctx.r3.u32, column = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t numberAt = frame.Address(0);
    CallMethod(ctx, base, list, kShowAll, column);
    for (uint32_t line = CallMethod(ctx, base, list, kFirstLine); line != kNone; line = CallMethod(ctx, base, list, kNextLine, line))
    {
        // A rule for the number of this line
        Store32(numberAt, kNone);
        if (True(CallMethod(ctx, base, list, kGetName, line, column, numberAt)) && Load32(numberAt) != kNone)
            CallMethod(ctx, base, list, kLeaveOut, column, Load32(numberAt));
    }
    return ctx.r3.u32;
})

// The lines of a list that have a certain number in a column aren't hidden any more.
//   In:  r3 list: the list {.., +8 pairs of column and number, .., +264 how many}
//        r4 the column
//        r5 the number
// (name unconfirmed)
H3_REPLACE_INT(824A1B10, data_list_show_again, {
    const uint32_t list = ctx.r3.u32, column = ctx.r4.u32, number = ctx.r5.u32;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + kRuleCount)); ++i)
    {
        const uint32_t rule = list + kRules + i * 8;
        // Is it the rule for this column and number?
        if (Load32(rule) != column || Load32(rule + 4) != number)
            continue;
        // One rule less; those behind it move forward
        const uint32_t left = Load32(list + kRuleCount) - 1;
        Store32(list + kRuleCount, left);
        return Call(ctx, base, memory_move, rule, rule + 8, (left - i) * 8);
    }
    return list;
})

// A list takes over the name of the list that it gets its lines from; that one gets a common name.
//   In:  r3 list: the list {.., +4 its name, +8 its source}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A1B88, list_take_name_of_source, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t source = Load32(list + 8);
    Store32(list + 4, Load32(source + 4));
    Store32(source + 4, menu::kProxiedDatasource);
    return 1;
})

// Gives what the lobby has chosen for one of the things that can be set before a game: the campaign, the map, the rules and so on.
//   In:  r3 list: {for each part 1: it isn't shown (byte), ..}
//        r4 part: which part (below)
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A1E00, lobby_get_chosen, {
    const uint32_t list = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    enum Part : uint32_t { kCampaign = 0, kDifficulty = 1, kMap = 2, kKindOfGame = 3, kGameList = 4, kUnused1 = 5, kUnused2 = 6 };
    constexpr uint32_t kIdInGameList = 68;
    // The function for the campaign and the map gives both numbers; only one of them is wanted
    const uint32_t one = frame.Address(0), other = frame.Address(4), gameList = frame.Address(16);
    // A part that isn't shown has nothing chosen
    if (Load8(part + list) != 0)
        return kNone;
    switch (part)
    {
    case kCampaign: return True(Call(ctx, base, network_session_get_map_ids, one, other)) ? Load32(one) : kNone;
    case kDifficulty: return Call(ctx, base, lobby_get_difficulty);
    case kMap: return True(Call(ctx, base, network_session_get_map_ids, other, one)) ? Load32(one) : kNone;
    case kKindOfGame:
    {
        // The rules begin with the kind of game
        const uint32_t rules = Call(ctx, base, active_session_get_rules);
        return rules != 0 ? Load32(rules) : kNone;
    }
    case kGameList:
    {
        const uint32_t number = Call(ctx, base, session_get_game_list_number);
        if (uint16_t(number) != 0xFFFF && True(Call(ctx, base, session_find_game_list, number, gameList)))
            return Load32(gameList + kIdInGameList);
        return kNone;
    }
    case kUnused1: return kNone;
    // Nobody asks for this one: the original has no answer and would run on into the function that comes next
    case kUnused2: return kNone;
    default:
        // Where the lobby is open: 0 on the internet, 1 in the network of the house, 2 only on this console
        switch (Call(ctx, base, session_kind_get))
        {
        case 0:
        case 1:
        case 2: return 0;
        case 3: return 1;
        default: return 2;
        }
    }
})

// Chooses where the lobby is open and who may join. If that needs another session and others are in this one, it asks first.
//   In:  r3 state: the lobby's state {.., +8 the wanted kind, kept until the question is answered}
//        r4 kind: 0 on the internet for everybody, 1 for friends, 2 for those who are invited, 3 in the network of the house, 4 only here
//        r5 oldNetwork: which class of session it is now
//        r6 newNetwork: which class it has to be for that
//        r7 screen: the screen that asks, or kNone; it is closed
// (name unconfirmed)
H3_REPLACE_INT(824A2A20, lobby_choose_who_may_join, {
    const uint32_t state = ctx.r3.u32, kind = ctx.r4.u32, oldNetwork = ctx.r5.u32, newNetwork = ctx.r6.u32, screen = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    if (oldNetwork != newNetwork && int32_t(Call(ctx, base, network_game_get_number)) > 1)
    {
        // The others would be left behind. Without memory for the question nothing happens
        constexpr uint32_t kAllUsers = 255, kAnyWindow = 4;
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
        const uint32_t question = memory != 0 ? Call(ctx, base, question_request_construct, memory, kAllUsers, kAnyWindow, menu::kTopMost,
            questions::kActionWillCauseLeaveParty, menu::kPregameSetupManager) : 0;
        if (question == 0)
            return 0;
        // The question remembers which screen asked
        Store32(question + 72, screen);
        Store32(state + 8, kind);
        return Call(ctx, base, menu_message_post, question);
    }
    // Do it at once. What is chosen for the internet is remembered for the next time
    uint32_t last = Call(ctx, base, lobby_set_network_kind, kind);
    if (kind <= 2)
        last = Call(ctx, base, shared_state_set_last_network_kind, kind);
    if (screen == kNone)
        return last;
    const uint32_t foundScreen = Call(ctx, base, menu_find_screen, kMenus, screen);
    return foundScreen != 0 ? CallMethod(ctx, base, foundScreen, kPageClose, 0u, 1u) : 0;
})

// Chooses who can join the lobby that was just opened: as far as possible the same as the last time.
//   In:  r3 the kind of the lobby; it is only handed on
//        r4 (byte) 1 if the group was made just now
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824A2B10, lobby_choose_network, {
    const uint32_t isNewGroup = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Of a user of this console: {signed in to the service, .., 89 bytes later: may their account use it}
    constexpr uint32_t kOwnUserSize = 392, kSignedInAt = 89, kOwnUsers = 4;
    enum Kind : uint32_t { kNetworkOfTheHouse = 3, kOnlyHere = 4 };
    // The service can only be used if everybody at this console may
    bool canAllUseIt = true;
    for (uint32_t i = 0; i < kOwnUsers && canAllUseIt; ++i)
    {
        const uint32_t mayUseIt = kOwnUserIsInNetwork + i * kOwnUserSize;
        canAllUseIt = Load32(mayUseIt - kSignedInAt) != 1 || Load8(mayUseIt) != 0;
    }
    const bool isOnline = canAllUseIt && True(Call(ctx, base, console_is_online));
    uint32_t wanted = kOnlyHere;
    if (True(isNewGroup))
    {
        // As it was the last time: for everybody, for friends, or for those who are invited
        if (isOnline)
            wanted = Call(ctx, base, shared_state_get_last_network_kind);
    }
    else
    {
        // Keep the class of the session
        const uint32_t sessionClass = Call(ctx, base, network_session_get_class);
        if (sessionClass == 2)
            wanted = Call(ctx, base, shared_state_get_last_network_kind);
        else if (sessionClass == 1)
            wanted = kNetworkOfTheHouse;
    }
    const uint32_t present = Call(ctx, base, session_kind_get);
    return present != wanted ? Call(ctx, base, lobby_set_network_kind, wanted) : present;
})

// Is an enemy near, on foot or in a vehicle, so that a hint about hitting them makes sense?
//   In:  r3 hints: what is known about the user's surroundings: 20 objects {object, distance (squared), ..}, .., +3248 the user, .., +3260
//          how near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824A3B18, hint_enemy_is_near, {
    const uint32_t hints = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kUnits = 0x1003;  // kinds of objects, one bit each: 0 characters, 1 vehicles, 12 giants
    if (UnitOf(ctx, Load32(hints + kSeenBy)) == kNone)
        return 0;
    for (uint32_t i = 0; i < kSeen; ++i)
    {
        const uint32_t seen = hints + i * kSeenSize, object = Load32(seen);
        if (object == kNone)
            continue;
        const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (data == 0 || (ShiftBit(Signed8(Load8(data + 154))) & kUnits) == 0 || Call(ctx, base, user_get_relation_to_object, hints,
            object) != kEnemy)
            continue;
        // The distance is a square, to save the root
        const double range = Real(hints + kNear);
        if (Real(seen + 4) < Single(range * range))
            return 1;
    }
    return 0;
})

// Is a slow enemy vehicle nearby that can be boarded, while the player's character doesn't look straight at it?
//   In:  r3 hints: what is known about the user's surroundings: 20 objects {object, distance (squared), ..}, .., +3248 the user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824A3C20, hint_vehicle_can_be_boarded, {
    const uint32_t hints = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kAngle = 0x82000CB8, kRange = 0x82022BA0, kMostSpeed = 0x82026484;  // 30 degrees (as a double), 16 (4 times 4), 1.5
    constexpr uint32_t kVehicle = 2, kSeats = 672, kSeatSize = 228, kBoardingSeat = 11;    // a kind of object as a bit; a flag's number
    constexpr uint32_t kCenter = 32, kForward = 96;                                       // of an object: its middle, and where it looks
    const uint32_t unit = UnitOf(ctx, Load32(hints + kSeenBy));
    if (unit == kNone)
        return 0;
    const uint32_t toVehicle = frame.Address(0), velocity = frame.Address(16), unitData = Data(ctx, unit);
    for (uint32_t i = 0; i < kSeen; ++i)
    {
        // An enemy vehicle, not too far away
        const uint32_t seen = hints + i * kSeenSize, object = Load32(seen);
        if (object == kNone)
            continue;
        const uint32_t vehicle = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (vehicle == 0 || (ShiftBit(Signed8(Load8(vehicle + 154))) & kVehicle) == 0 || Call(ctx, base, user_get_relation_to_object, hints,
            object) != kEnemy
            || !(Real(seen + 4) < Real(kRange)))
            continue;
        // It has to be slow
        Call(ctx, base, object_get_velocities, Load32(seen), velocity, 0u);
        const double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
        if (!(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) < Real(kMostSpeed)))
            continue;
        // Not within 30 degrees of the direction in which the character looks: the product of the two directions is the cosine of the angle
        ctx.f1.f64 = std::bit_cast<double>(Load64(kAngle));
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(toVehicle + k, Single(Real(vehicle + kCenter + k) - Real(unitData + kCenter + k)));
        Call(ctx, base, vector3d_normalize, toVehicle);
        if (!(Single(Real(toVehicle) * Real(unitData + kForward) + Single(Real(unitData + kForward + 8) * Real(toVehicle + 8)
                + Single(Real(unitData + kForward + 4) * Real(toVehicle + 4)))) < cosine))
            continue;
        // One of its seats must be made for boarding
        const uint32_t definition = TagData(Load32(vehicle));
        const uint32_t seatCount = Load32(definition + kSeats), seats = Load32(definition + kSeats + 4);
        for (uint32_t k = 0; int32_t(k) < int32_t(seatCount); ++k)
            if (((Load32(seats + k * kSeatSize) >> kBoardingSeat) & 1) != 0)
                return 1;
    }
    return 0;
})

// Starts to read the settings from a user's profile.
//   In:  r3 task: what to do {.., +8 whose settings (a game's number, 0 this one), +12 which user, +16 size, +20 to}
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = what the console answers, or an error if the user isn't signed in
// (name unconfirmed)
H3_REPLACE_INT(824A4998, profile_read_task, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFailed = 0x80004005, kSettingCount = 14;
    // Only the profile of somebody who is signed in can be read
    const uint32_t userOffset = Load32(task + 12) * kUserSize;
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + userOffset)))
        return kFailed;
    // The answer has a head and the values behind it; +16 says how much room there is
    return Call(ctx, base, XUserReadProfileSettings, Load32(task + 8), Load32(task + 12), kSettingCount, kProfileSettingNames, task + 20,
        Load32(task + 16), overlapped);
})

// Starts to write the settings into a user's profile.
//   In:  r3 task: what to do {.., +8 which user, +12 the data}
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = what the console answers, or an error if the user isn't signed in
H3_REPLACE_INT(824A4E78, profile_write_task, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFailed = 0x80004005;
    // Only the profile of somebody who is signed in can be changed
    const uint32_t userOffset = Load32(task + 8) * kUserSize;
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + userOffset)))
        return kFailed;
    // One setting: the game's own data in one piece
    return Call(ctx, base, XUserWriteProfileSettings, Load32(task + 8), 1u, Load32(task + 12), overlapped);
})

// The settings of a user are read or written: from now on they count.
//   In:  r3 task: what was done {.., +8 which user}
// (name unconfirmed)
H3_REPLACE_INT(824A4EF0, profile_task_is_done, {
    const uint32_t task = ctx.r3.u32;
    const uint32_t user = Load32(task + 8);
    const uint32_t userOffset = user * 2512;
    Store32(kUserSettingsKept + userOffset, Load32(kUserSettingsKept + userOffset) & 0xFFFFFE9F);
    const uint32_t settingsToo = userOffset + kUserSettingsKept;
    return Call(ctx, base, user_apply_controls, settingsToo);
})

// Takes over the settings that the console keeps for all games, such as whether up and down are swapped and how fast the view turns.
//   In:  r3 settings: the user's settings
//        r4 results: what the console gave: {how many, the settings, 40 bytes each}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A5398, profile_apply_console_settings, {
    const uint32_t settings = ctx.r3.u32, results = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The console's numbers for them. The other nine that were asked for aren't used
    enum Setting : uint32_t { kInvertedLook = 0x10040002, kVoiceFromTheSpeakers = 0x1004000D, kDifficulty = 0x10040015, kSensitivity = 0x10040018,
        kCenteredLook = 0x10040023 };
    constexpr uint32_t kSettingCount = 14, kResultSize = 40, kFromTheConsole = 1;
    uint32_t last = settings;
    if (Load32(results) != kSettingCount)
        return last;
    for (uint32_t i = 0; i < kSettingCount; ++i)
    {
        const uint32_t setting = Load32(results + 4) + i * kResultSize;
        if (Load32(setting) != kFromTheConsole)
            continue;
        // Anything else than a whole number counts as the usual value
        const bool isWhole = IsWholeNumber(setting);
        switch (Load32(kProfileSettingNames + i * 4))
        {
        case kInvertedLook:
            last = Call(ctx, base, user_settings_set_look_inversion, settings, isWhole && Load32(setting + 32) != 0 ? 1u : 0u, 0u);
            break;
        case kVoiceFromTheSpeakers:
            // (The game doesn't look at the value)
            last = Call(ctx, base, user_settings_set_voice_proximity, settings, 0u, 0u);
            break;
        case kDifficulty:
        {
            // The console knows normal, easy and hard; the game takes them for normal, easy and legendary
            const uint32_t choice = isWhole ? Load32(setting + 32) : 0;
            last = Call(ctx, base, user_settings_set_difficulty, settings, choice == 1 ? 0u : choice == 2 ? 3u : 1u, 0u);
            break;
        }
        case kSensitivity:
        {
            // The console knows medium, low and high; the game has ten steps
            const uint32_t choice = isWhole ? Load32(setting + 32) : 0;
            last = Call(ctx, base, user_settings_set_look_sensitivity, settings, choice == 1 ? 0u : choice == 2 ? 7u : 2u, 0u);
            break;
        }
        case kCenteredLook:
            last = Call(ctx, base, user_settings_set_look_centering, settings, isWhole && Load32(setting + 32) != 0 ? 1u : 0u, 0u);
            break;
        default:
            break;
        }
    }
    return last;
})

// Takes over all settings from the game's own data in a user's profile. The other way round: profile_pack.
//   In:  r3 data: what was in the profile, 304 bytes
//        r4 settings: the user's settings
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824A57B8, profile_apply, {
    const uint32_t data = ctx.r3.u32, settings = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kLevels = 32, kDifficulties = 4, kPlacesToBegin = 4, kColors = 32;
    // Nothing here has to be written to the profile again: it comes from there. (The game says so for each setting)
    constexpr uint32_t kNotNoted = 0, kNotChanged = 0;
    const auto Note = [&](uint32_t isChanged) { return Call(ctx, base, user_settings_note_change, settings, isChanged); };
    const auto Set8 = [&](uint32_t at, uint32_t value) { Note(kNotChanged); Store8(settings + at, value); };
    const auto Set16 = [&](uint32_t at, uint32_t value) { Note(kNotChanged); Store16(settings + at, value); };
    const auto Set32 = [&](uint32_t at, uint32_t value) { Note(kNotChanged); Store32(settings + at, value); };
    const auto SetIfUpTo = [&](uint32_t most, uint32_t at, uint32_t value) { if (value <= most) Set32(at, value); };

    // The controller: swapped up and down, one that isn't understood (bit 1), the view goes back to the middle, how to crouch
    Call(ctx, base, user_settings_set_look_inversion, settings, Load8(data + 4), kNotNoted);
    const uint32_t bit1 = Load8(data + 5);
    Note(kNotChanged);
    Store32(settings, bit1 != 0 ? Load32(settings) | 2 : Load32(settings) & ~2u);
    Call(ctx, base, user_settings_set_look_centering, settings, Load8(data + 6), kNotNoted);
    Call(ctx, base, user_settings_set_crouch_lock, settings, Load8(data + 7), kNotNoted);
    // Buttons, sticks and how fast the view turns, one byte each
    Call(ctx, base, user_settings_set_button_layout, settings, Load8(data + 8), kNotNoted);
    Call(ctx, base, user_settings_set_stick_layout, settings, Load8(data + 9), kNotNoted);
    Call(ctx, base, user_settings_set_look_sensitivity, settings, Load8(data + 10), kNotNoted);

    // The camera of films: swapped left and right, which way it moves, how fast it turns and flies, how it gains speed. Only good values
    if (const uint32_t value = Load32(data + 12); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_camera_horizontal_inversion, settings, value, kNotNoted);
    if (const uint32_t value = Load32(data + 16); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_camera_panning, settings, value, kNotNoted);
    if (const uint32_t value = Load32(data + 20); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_camera_look_sensitivity, settings, value, kNotNoted);
    if (const uint32_t value = Load32(data + 24); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_camera_speed, settings, value, kNotNoted);
    if (const uint32_t value = Load32(data + 28); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_camera_thrust, settings, value, kNotNoted);

    // The campaign: the last difficulty and level
    if (const uint32_t value = Load32(data + 32); int32_t(value) >= 0)
        Call(ctx, base, user_settings_set_difficulty, settings, value, kNotNoted);
    Call(ctx, base, user_settings_set_last_level, settings, Signed16(Load32(data + 36)), kNotNoted);
    // Which levels were finished, alone and with others: a byte for each level, with a bit for each difficulty
    for (uint32_t together = 0; together < 2; ++together)
    {
        for (uint32_t level = 0; level < kLevels; ++level)
        {
            const uint32_t finished = data + 40 + together * kLevels + level;
            for (uint32_t difficulty = 0; difficulty < kDifficulties; ++difficulty)
                Call(ctx, base, user_settings_set_level_finished, settings, together, level, difficulty, (Load8(finished) >> difficulty) & 1,
                    kNotNoted);
        }
        // When the campaign was played the last time, in seconds
        const uint64_t when = Load64(data + 104 + together * 8);
        Note(kNotChanged);
        Store64(settings + 128 + together * 8, when);
    }
    // The levels that the user has reached, and at which of their four places they may begin
    Note(kNotChanged);
    Store32(settings + 156, 0);
    Store64(settings + 160, 0);
    Store64(settings + 168, 0);
    for (uint32_t level = 0; level < kLevels; ++level)
    {
        Call(ctx, base, user_settings_set_level_flag, settings, level, (Load32(data + 120) >> level) & 1, kNotNoted);
        for (uint32_t place = 0; place < kPlacesToBegin; ++place)
            Call(ctx, base, user_settings_set_insertion_point, settings, level, place, (Load8(data + 124 + level) >> place) & 1, kNotNoted);
    }
    // The skulls, gold and silver, and the terminals: seen, and read
    Set32(144, Load32(data + 156));
    Set32(148, Load32(data + 160));
    Set16(152, Load16(data + 164));
    Set16(154, Load16(data + 166));

    // Four numbers that aren't understood
    Set16(176, Load32(data + 168));
    if (const uint32_t value = Load32(data + 176), other = Load32(data + 180); value <= 10)
    {
        Note(Load32(settings + 188) != other ? 1u : 0u);
        Store32(settings + 184, value);
        Store32(settings + 188, other);
    }
    if (const uint32_t value = Load32(data + 172); int32_t(value) >= -1)
        Set32(180, value);

    // The looks: were they chosen, three colors, human or Elite, the emblem
    Call(ctx, base, user_settings_set_looks_flag, settings, Load8(data + 184), kNotNoted);
    SetIfUpTo(kColors - 1, 200, Load32(data + 188));
    SetIfUpTo(kColors - 1, 204, Load32(data + 192));
    SetIfUpTo(kColors - 1, 208, Load32(data + 196));
    SetIfUpTo(1, 212, Load32(data + 200));
    Call(ctx, base, user_settings_set_emblem, settings, data + 204, kNotNoted);
    // The two service tags, and two marks about them
    Call(ctx, base, profile_set_short_name, settings, data + 220, kNotNoted);
    Call(ctx, base, profile_set_short_name_for_internet, settings, data + 212, kNotNoted);
    Set8(248, Load8(data + 228));
    Set8(249, Load8(data + 229));
    // The armor: four pieces for the human and four for the Elite
    for (uint32_t character = 0; character < 2; ++character)
        for (uint32_t part = 0; part < 4; ++part)
            Call(ctx, base, user_settings_set_armor, settings, character, part, Load8(data + 248 + character * 4 + part), kNotNoted);
    // Voices only close by, and a yes or no that isn't understood
    SetIfUpTo(1, 256, Load32(data + 236));
    SetIfUpTo(1, 264, Load32(data + 244));
    // The hints that were seen; are films kept without asking (campaign, multiplayer, level editor); grade and rank
    Call(ctx, base, user_settings_set_tips_seen, settings, data + 256, kNotNoted);
    for (uint32_t i = 0; i < 3; ++i)
        Set8(276 + i, Load8(data + 288 + i));
    SetIfUpTo(4, 192, Load32(data + 292));
    const uint32_t rank = Load32(data + 296), last = Note(kNotChanged);
    Store32(settings + 196, rank);
    return last;
})
