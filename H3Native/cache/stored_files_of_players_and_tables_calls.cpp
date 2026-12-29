// Functions for what players store (films, rules, changed maps), for packing data, and for the game's tables of things ("data arrays").
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/page_parts.h"
#include "iterator"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's numbers of names
namespace saves = h3::native::saves;  // the game's own names of texts about stored files

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E8170, stored_file_get_path);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821EA1C0, stored_file_work_note_end);
H3_GAME_FUNCTION(821EADA8, save_texts_set);
H3_GAME_FUNCTION(821EAE38, save_texts_clear);
H3_GAME_FUNCTION(821EBC40, memory_stage_tell_users);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(821EC360, data_fill_header);
H3_GAME_FUNCTION(821ED7A8, file_read_whole_begin);
H3_GAME_FUNCTION(821ED870, file_write_whole_begin);
H3_GAME_FUNCTION(82283D78, content_catalogue_find_profile_file);
H3_GAME_FUNCTION(82283F88, stored_file_name_is_free);
H3_GAME_FUNCTION(822842E0, content_catalogue_create_item);
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(82284CC0, content_file_get_path);
H3_GAME_FUNCTION(82284E08, stored_file_get_path_by_number);
H3_GAME_FUNCTION(82285D30, memory_pool_initialize);
H3_GAME_FUNCTION(823975B8, deflate_pack_all);
H3_GAME_FUNCTION(82397660, inflate_unpack_all);
H3_GAME_FUNCTION(82397730, deflate_begin);
H3_GAME_FUNCTION(82399120, inflate_begin);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483608, menu_get_text);
H3_GAME_FUNCTION(824872E0, fill_in_forget);
H3_GAME_FUNCTION(824874D8, fill_in_add);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F848, game_iswdigit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kPackMemory = 0x8203D3A4;  // the functions that packing takes its memory with
    constexpr uint32_t kStoreNow = 0x8296E768;  // which of the two is used now
    constexpr uint32_t kStoreUsersBits = 0x8296E79C;  // one bit for each of them that has some

    // The list of texts about stored files, in which the menus look for the names and descriptions: "save"
    constexpr uint32_t kListOfSaveTexts = 0x73617665;

    // Writes a text that describes a new film, with the words for it filled in: who has played, on which map, with which rules, and how difficult
    // it was. There are four such texts, for the campaign, matchmaking, own games and Forge
    uint32_t PrintFilmText(PPCContext& ctx, uint8_t* base, const uint32_t (&texts)[4], uint32_t controller, uint32_t gameGroup, uint32_t mapName,
        uint32_t rulesName, uint32_t difficulty, uint32_t out, uint32_t size)
    {
        constexpr uint32_t kUserSize = 2512;
        GuestFrame frame(ctx, base, 64);
        // {the user, the map from Forge, the rules, the level of the campaign, how difficult}
        const uint32_t words = frame.Address(0), user = SignedShort(kUserPlayer + controller * kUserSize);
        Store32(words + 4, mapName);
        Store32(words + 8, rulesName);
        Store32(words + 12, mapName);
        Store32(words + 16, difficulty);
        Store32(words, user);
        Call(ctx, base, save_texts_set, words);
        const uint32_t isWritten = Call(ctx, base, menu_get_text, user, kListOfSaveTexts, gameGroup < 4 ? texts[gameGroup] : 0u, out, size);
        Call(ctx, base, save_texts_clear);
        return isWritten;
    }

    using h3::native::menu_pages::CopyText;

    constexpr uint32_t kCatalogueSize = 672;  // of the stored files of a user, see kStoredFiles

    // The head of a stored file, which says what is in it, has two forms. The long one: {a number (64 bits), +8 the name, 16 letters of 2 bytes, +40
    // the description, 128 letters of 2 bytes, +296 who made it, 16 letters, +312 numbers}, 376 bytes. In the short one a letter of the
    // description has one byte: {.., +40 the description, +168 who made it, +184 numbers}, 248 bytes
    namespace head
    {
        constexpr uint32_t kName = 8, kNameLetters = 16, kText = 40, kTextLetters = 128, kMakerLetters = 16;
        constexpr uint32_t kMaker = 296, kNumbers = 312, kSize = 376;
        constexpr uint32_t kShortMaker = 168, kShortNumbers = 184, kShortSize = 248;

        // The numbers {what kind of file, +4 (byte) its maker is online, +8 its length, the kind of game, the level and the like}, 64 bytes. (The
        // three bytes between the first two and the rest aren't used, and are left out)
        void CopyNumbers(uint32_t to, uint32_t from)
        {
            Store32(to, Load32(from));
            Store8(to + 4, Load8(from + 4));
            Copy(to + 8, from + 8, 56);
        }
    }
}

// Opens a file that a player has stored.
//   In:  r3 controller: whose it is
//        r4 item: which one
//        r5 to: this and the rest are handed on
//        r6 size: how much room is there
//        r7 hasWorked: gets 1 when it worked
//        r8 isDone: gets 1 when it is over
//   Out: r3 = the work that opens it, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E7BE8, stored_file_open_for_reading, {
    const uint32_t controller = ctx.r3.u32, item = ctx.r4.u32, to = ctx.r5.u32, size = ctx.r6.u32, hasWorked = ctx.r7.u32, isDone = ctx.r8.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    // As long as it is open, nobody can take the storage device's file away
    const uint32_t isLocked = Call(ctx, base, content_file_open, list, item, 1u);
    if (!True(isLocked))
        return kNone;
    const uint32_t path = Call(ctx, base, stored_file_get_path, controller, item, frame.Address(0));
    if (True(path))
    {
        // Read all of it in the background. When that is over, stored_file_work_is_over lets the file go
        return Call(ctx, base, file_read_whole_begin, frame.Address(0), to, size, 0u, 8u, 0u, hasWorked, isDone);
    }
    Call(ctx, base, content_file_let_go, list, item, 1u);
    return kNone;
})

// Opens a file that a player has stored to write it anew. First its name in the list changes.
//   In:  r3 controller: whose it is
//        r4 item: which one
//        r6 head: the new description
//        r7 size: this and the rest are handed on
//        r8 hasWorked: gets 1 when it worked
//        r9 isDone: gets 1 when it is over
//   Out: r3 = the work that writes it, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E7CA8, stored_file_open_for_writing, {
    const uint32_t controller = ctx.r3.u32, item = ctx.r4.u32, head = ctx.r6.u32, size = ctx.r7.u32, hasWorked = ctx.r8.u32, isDone = ctx.r9.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    // As long as it is open, nobody can take the storage device's file away
    const uint32_t isLocked = Call(ctx, base, content_file_open, list, item, 1u);
    uint32_t answer = kNone;
    if (True(isLocked))
    {
        const uint32_t path = Call(ctx, base, stored_file_get_path, controller, item, frame.Address(0));
        if (True(path))
        {
            // The console shows this name in its own list of files, too (+64 of the description)
            const uint32_t isNamed = Call(ctx, base, content_file_set_description, list, item, head + 64);
            if (True(isNamed))
            {
                const uint32_t work = Call(ctx, base, file_write_whole_begin, frame.Address(0), head, size, 0u, 8u, 0u, hasWorked, isDone);
                if (work != kNone)
                    return work;
                answer = work;
            }
        }
        // It didn't work: let the file go again
        Call(ctx, base, content_file_let_go, list, item, 1u);
    }
    return answer;
})

// Gives the path of a file that a player has stored.
//   In:  r3 controller: whose it is
//        r4 item: which one
//        r5 out: gets the path
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(821E8170, stored_file_get_path, {
    const uint32_t controller = ctx.r3.u32, item = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store8(out, 0);
    // 672 bytes for each controller: the list of their files
    const uint32_t isThere = Call(ctx, base, stored_file_get_path_by_number, controller * 672 + kStoredFiles, item, out);
    if (True(isThere))
        return 1;
    return 0;
})

// Gives the ending of the names of a kind of stored files, such as ".film".
//   In:  r3 kind: 0 to 13
//        r4 withoutDot: 1 to leave the dot out (1 byte)
//   Out: r3 = the text, or 0
H3_REPLACE_INT(821E81D0, stored_file_get_ending, {
    // A saved game of the campaign; own rules for Capture the Flag, Slayer, Oddball, King of the Hill, Juggernaut, Territories, Assault,
    // Infection and VIP; a changed map; a film, a piece of one, and a picture
    static constexpr uint32_t kEndings[] = { 0x8203D258, 0x8203D260, 0x8203D268, 0x8203D270, 0x8203D27C, 0x8203D284, 0x8203D28C, 0x8203D298,
        0x8203D2A4, 0x8203D2B0, 0x8203AF20, 0x8203D2B8, 0x8203D2C0, 0x8203D2C8 };
    const uint32_t kind = ctx.r3.u32, withoutDot = ctx.r4.u32;
    if (kind >= std::size(kEndings))
        return 0;
    // The dot is the first letter
    return kEndings[kind] + (True(withoutDot) ? 1 : 0);
})

// Turns the number of a kind of stored files into the number that the console's list uses.
//   In:  r3 kind: 1 to 13
//   Out: r3 = 1 to 14, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E83E0, stored_kind_to_list_kind, {
    const uint32_t kind = ctx.r3.u32;
    const uint32_t index = kind - 1;
    if (index > 12)
        return kNone;
    // Rules: Capture the Flag, Slayer, Oddball, King of the Hill, Juggernaut, Territories, Assault
    if (index == 0)
        return 3;
    if (index == 1)
        return 4;
    if (index == 2)
        return 5;
    if (index == 3)
        return 6;
    if (index == 4)
        return 7;
    if (index == 5)
        return 8;
    if (index == 6)
        return 9;
    // Infection and VIP stand in the other order there
    if (index == 7)
        return 11;
    if (index == 8)
        return 10;
    // A changed map, a film, a piece of a film, and at last a picture
    if (index == 9)
        return 1;
    if (index == 10)
        return 12;
    if (index == 11)
        return 13;
    return 14;
})

// Turns a number of the console's list of stored files into the game's own number for that kind (see stored_file_get_ending).
//   In:  r3 listKind: 1 to 14
//   Out: r3 = the kind, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821E84A8, list_kind_to_stored_kind, {
    // A changed map; a kind that doesn't exist here; the rules, with VIP before Infection; a film, a piece of one, and a picture
    static constexpr uint32_t kKinds[] = { 10, kNone, 1, 2, 3, 4, 5, 6, 7, 9, 8, 11, 12, 13 };
    const uint32_t place = ctx.r3.u32 - 1;
    return place < std::size(kKinds) ? kKinds[place] : kNone;
})

// Tells as which kind of file the rules of a kind of game are stored.
//   In:  r3 gameKind: 1 to 10
//   Out: r3 = the kind of file, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E8578, rules_kind_to_stored_kind, {
    const uint32_t gameKind = ctx.r3.u32;
    const uint32_t index = gameKind - 1;
    if (index > 9)
        return kNone;
    // Capture the Flag, Slayer, Oddball, King of the Hill
    if (index == 0)
        return 1;
    if (index == 1)
        return 2;
    if (index == 2)
        return 3;
    if (index == 3)
        return 4;
    // Forge (5) has no rules that could be stored
    if (index == 4)
        return kNone;
    // VIP, Juggernaut, Territories, Assault, and at last Infection
    if (index == 5)
        return 9;
    if (index == 6)
        return 5;
    if (index == 7)
        return 6;
    if (index == 8)
        return 7;
    return 8;
})

// Tells which picture belongs to a kind of game.
//   In:  r3 gameKind: 1 to 10
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E8618, rules_kind_to_picture, {
    const uint32_t gameKind = ctx.r3.u32;
    const uint32_t index = gameKind - 1;
    if (index > 9)
        return kNone;
    // Capture the Flag, Slayer, Oddball, King of the Hill
    if (index == 0)
        return 3;
    if (index == 1)
        return 4;
    if (index == 2)
        return 5;
    if (index == 3)
        return 6;
    // Forge (5) has no picture
    if (index == 4)
        return kNone;
    // VIP, Juggernaut, Territories, Assault, and at last Infection
    if (index == 5)
        return 10;
    if (index == 6)
        return 7;
    if (index == 7)
        return 8;
    if (index == 8)
        return 9;
    return 11;
})

// Tells which kind of game stored rules belong to.
//   In:  r3 listKind: 3 to 11
//   Out: r3 = the kind of game, 0 for others
// (name unconfirmed)
H3_REPLACE_INT(821E86B8, list_kind_to_rules_kind, {
    const uint32_t listKind = ctx.r3.u32;
    const uint32_t index = listKind - 3;
    if (index > 8)
        return 0;
    // Capture the Flag, Slayer, Oddball, King of the Hill
    if (index == 0)
        return 1;
    if (index == 1)
        return 2;
    if (index == 2)
        return 3;
    if (index == 3)
        return 4;
    // Juggernaut, Territories, Assault, VIP, and at last Infection
    if (index == 4)
        return 7;
    if (index == 5)
        return 8;
    if (index == 6)
        return 9;
    if (index == 7)
        return 6;
    return 10;
})

// Gives the name of a kind of stored files in the player's language.
//   In:  r3 kind: 0 to 13
//        r4 out: where to put it, 128 letters
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E8750, stored_kind_get_text, {
    // The same order as in stored_file_get_ending
    static constexpr uint32_t kTexts[] = { menu::kDashMetadataSavedGameCampaign, menu::kDashMetadataSavedGameVariantCtf,
        menu::kDashMetadataSavedGameVariantSlayer, menu::kDashMetadataSavedGameVariantOddball, menu::kDashMetadataSavedGameVariantKing,
        menu::kDashMetadataSavedGameVariantJuggernaut, menu::kDashMetadataSavedGameVariantTerritories,
        menu::kDashMetadataSavedGameVariantAssault, menu::kDashMetadataSavedGameVariantInfection, menu::kDashMetadataSavedGameVariantVip,
        menu::kDashMetadataSavedGameMapVariant, menu::kDashMetadataSavedGameFilm, menu::kDashMetadataSavedGameFilmClip,
        menu::kDashMetadataSavedGameScreenShot };
    constexpr uint32_t kLetters = 128;
    const uint32_t kind = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2064);
    const uint32_t text = frame.Address(0);
    // Empty, in case there is no such kind or no text for it
    Store16(out, 0);
    if (kind >= std::size(kTexts))
        return kind;
    Store16(text, 0);
    const uint32_t isFound = Call(ctx, base, string_id_get_text, kTexts[kind], text);
    if (!True(isFound))
        return isFound;
    Call(ctx, base, ustrncpy, out, text, kLetters);
    return out;
})

// Makes the name that a film gets by itself when it is stored, such as the one of the mission.
//   In:  r3 controller: whose film it is
//        r4 gameGroup: what was played: 0 campaign, 1 matchmaking, 2 an own game, 3 Forge
//        r5 mapName: the name of the map
//        r6 rulesName: the name of the rules
//        r7 difficulty: how difficult it was, 0 to 3
//        r9 out: where to put the name, 16 letters
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E88A8, film_make_default_name, {
    GuestFrame frame(ctx, base, 64);
    static constexpr uint32_t kTexts[4] = { saves::kDefaultFilmSaveNameFormatCampaign, saves::kDefaultFilmSaveNameFormatMatchmaking,
        saves::kDefaultFilmSaveNameFormatCustomGame, saves::kDefaultFilmSaveNameFormatEditor };
    constexpr uint32_t kLetters = 16;
    const uint32_t controller = ctx.r3.u32, gameGroup = ctx.r4.u32, mapName = ctx.r5.u32, rulesName = ctx.r6.u32, difficulty = ctx.r7.u32,
        out = ctx.r9.u32;
    // The game's texts say how it is put together
    return PrintFilmText(ctx, base, kTexts, controller, gameGroup, mapName, rulesName, difficulty, out, kLetters);
})

// Makes the description that a film gets by itself when it is stored.
//   In:  r3 controller: whose film it is
//        r4 gameGroup: what was played: 0 campaign, 1 matchmaking, 2 an own game, 3 Forge
//        r5 mapName: the name of the map
//        r6 rulesName: the name of the rules
//        r7 difficulty: how difficult it was, 0 to 3
//        r8 out: where to put the text, 128 letters
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E8980, film_make_default_description, {
    GuestFrame frame(ctx, base, 64);
    static constexpr uint32_t kTexts[4] = { saves::kDefaultFilmSaveDescriptionFormatCampaign, saves::kDefaultFilmSaveDescriptionFormatMatchmaking,
        saves::kDefaultFilmSaveDescriptionFormatCustomGame, saves::kDefaultFilmSaveDescriptionFormatEditor };
    constexpr uint32_t kLetters = 128;
    const uint32_t controller = ctx.r3.u32, gameGroup = ctx.r4.u32, mapName = ctx.r5.u32, rulesName = ctx.r6.u32, difficulty = ctx.r7.u32,
        out = ctx.r8.u32;
    // The game's texts say how it is put together
    return PrintFilmText(ctx, base, kTexts, controller, gameGroup, mapName, rulesName, difficulty, out, kLetters);
})

// Tells which group a kind of stored files belongs to: all rules are one group.
//   In:  r3 kind: 0 to 13
//   Out: r3 = 0 films, 1 pieces of films, 2 changed maps, 3 pictures, 4 rules, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E9240, stored_kind_get_group, {
    const uint32_t kind = ctx.r3.u32;
    // 1 to 9 are the rules of the nine kinds of matches
    if ((kind - 1) <= 8)
        return 4;
    const uint32_t index = kind - 10;
    if (index > 3)
        return kNone;
    // A changed map, a film, a piece of a film, and at last a picture
    if (index == 0)
        return 2;
    if (index == 1)
        return 0;
    if (index == 2)
        return 1;
    return 3;
})

// Tells what was played when a film was made.
//   In:  r3 head: the description of the file
//   Out: r3 = 0 campaign, 1 matchmaking, 2 a match with own rules, 3 Forge, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E94A8, stored_head_get_game_group, {
    const uint32_t head = ctx.r3.u32;
    // It has a level of the campaign, and it says how difficult that was
    if (Load32(head + 220) != kNone)
    {
        const uint32_t difficulty = Load32(head + 232);
        if (int32_t(difficulty) >= 0 && int32_t(difficulty) < 4)
            return 0;
    }
    const uint32_t gameKind = Load32(head + 228);
    if (int32_t(gameKind) < 1)
        return kNone;
    if (int32_t(gameKind) > 10)
        return kNone;
    // +236 is the list of matches that they searched in (a "hopper")
    if (Load16(head + 236) != 0xFFFF)
        return 1;
    if (gameKind != 5)
        return 2;
    return 3;
})

// Turns the long head of a stored file into the short one.
//   In:  r3 where to put the short head
//        r4 the long head
//   Out: r3 = where the name of its maker is
H3_REPLACE_INT(821E99A0, stored_head_make_short, {
    const uint32_t out = ctx.r3.u32, from = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, out, 0u, head::kShortSize);
    // The number and the name are the same in both forms
    Store64(out, Load64(from));
    CopyText(out + head::kName, from + head::kName, head::kNameLetters);
    // In the description one byte is enough for most letters
    Call(ctx, base, string16_to_utf8, from + head::kText, out + head::kText, head::kTextLetters);
    // Who has made it, always with a 0 at the end
    Call(ctx, base, csstrncpy, out + head::kShortMaker, from + head::kMaker, head::kMakerLetters);
    Store8(out + head::kShortMaker + head::kMakerLetters - 1, 0);
    head::CopyNumbers(out + head::kShortNumbers, from + head::kNumbers);
    return out + head::kShortMaker;
})

// Turns the short head of a stored file into the long one: the opposite of stored_head_make_short.
//   In:  r3 where to put the long head
//        r4 the short head
//   Out: r3 = where the name of its maker is
H3_REPLACE_INT(821E9AE0, stored_head_make_long, {
    const uint32_t out = ctx.r3.u32, from = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, out, 0u, head::kSize);
    // The number and the name are the same in both forms
    Store64(out, Load64(from));
    CopyText(out + head::kName, from + head::kName, head::kNameLetters);
    // The description gets 2 bytes for each letter again
    Call(ctx, base, utf8_string_to_wide, from + head::kText, out + head::kText, head::kTextLetters);
    // Who has made it, always with a 0 at the end
    Call(ctx, base, csstrncpy, out + head::kMaker, from + head::kShortMaker, head::kMakerLetters);
    Store8(out + head::kMaker + head::kMakerLetters - 1, 0);
    head::CopyNumbers(out + head::kNumbers, from + head::kShortNumbers);
    return out + head::kMaker;
})

// Finds the place where a player stores their things.
//   In:  r3 controller: whose it is
//        r4 mayMake: 1 to make it if there is none
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821E9D80, controller_get_storage, {
    const uint32_t controller = ctx.r3.u32, mayMake = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t controllerOffset = controller * 2512;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, controllerOffset + kConsoleUsers);
    // Only somebody who is signed in can store things
    if (!True(isSignedIn))
        return kNone;
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    const uint32_t device = controllerOffset + kUserName;
    // It is a file of 10 MB in which the other files lie, on the device that they chose
    const uint32_t storage = Call(ctx, base, content_catalogue_find_profile_file, list, device);
    // There is one. Otherwise only make it when that is wanted
    if (storage != kNone)
        return storage;
    if (!True(mayMake))
        return storage;
    return Call(ctx, base, content_catalogue_create_item, list, device, 0u, 2u, 1u, 0xA00000u, 1u);
})

// Puts the path of a file together that belongs to a user. Such files lie in the user's own container on the device; if there is none yet, it is
// made.
//   In:  r3 the user
//        r4 the device where they store
//        r5 the name of the file
//        r6 where to put the description of the file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E9E28, controller_make_storage_path, {
    constexpr uint32_t kPathSize = 256, kContainerSize = 10 * 1024 * 1024;
    const uint32_t user = ctx.r3.u32, device = ctx.r4.u32, name = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t path = frame.Address(0), catalogue = kStoredFiles + user * kCatalogueSize;
    // The user's own container on this device
    uint32_t container = Call(ctx, base, content_catalogue_find_profile_file, catalogue, device);
    if (container == kNone)
        container = Call(ctx, base, content_catalogue_create_item, catalogue, device, 0u, 2u, 1u, kContainerSize, 1u);
    if (container == kNone || !True(Call(ctx, base, content_file_get_path, catalogue, container, path)))
        return 0;
    // Put the name behind the path of the container
    uint32_t length = 0;
    while (length < kPathSize && Load8(path + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, path + length, name, kPathSize - length);
    Store8(path + kPathSize - 1, 0);
    // This is what the functions for files work with
    Call(ctx, base, file_reference_make, out, path, 0u);
    return 1;
})

// Is called when a work with a stored file is over: lets the file go and tells who waits.
//   In:  r3 work: {controller, two numbers for who waits, the file}
//   Out: r3 = what the telling leaves
// (name unconfirmed)
H3_REPLACE_INT(821EA3F8, stored_file_work_is_over, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t controller = Load32(work);
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    // Is this list of files still in use? They may have signed out meanwhile
    const uint32_t isLive = Call(ctx, base, allocation_is_live, list);
    if (True(isLive))
    {
        Call(ctx, base, content_file_let_go, list, Load32(work + 12), 1u);
        Call(ctx, base, content_catalogue_remove, list, Load32(work + 12));
        return Call(ctx, base, stored_file_work_note_end, 1u, 0u, Load32(work + 4), Load32(work + 8));
    }
    return Call(ctx, base, stored_file_work_note_end, 0u, 0u, Load32(work + 4), Load32(work + 8));
})

// Sets the words that texts about saving can contain, such as the name of the file.
//   In:  r3 texts: five numbers and texts
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EADA8, save_texts_set, {
    const uint32_t texts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Copy(kSaveTexts, texts, 20);
    // Tell the part for texts that there are four functions for such words
    Call(ctx, base, fill_in_add, kFillInCount, kFillInMapVariantName, 0x73617665u);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInGameVariantName, 0x73617665u);
    Call(ctx, base, fill_in_add, kFillInCount, kFillInCampaignMapName, 0x73617665u);
    return Call(ctx, base, fill_in_add, kFillInCount, kFillInDifficulty, 0x73617665u);
})

// Forgets the words for the texts about saving again, see save_texts_set.
//   Out: r3 = the address of the last function's description
// (name unconfirmed)
H3_REPLACE_INT(821EAE38, save_texts_clear, {
    GuestFrame frame(ctx, base, 16);
    // "save" (0x73617665) tells for which texts they were
    Call(ctx, base, fill_in_forget, kFillInMapVariantName, 0x73617665u);
    Call(ctx, base, fill_in_forget, kFillInGameVariantName, 0x73617665u);
    Call(ctx, base, fill_in_forget, kFillInCampaignMapName, 0x73617665u);
    Call(ctx, base, fill_in_forget, kFillInDifficulty, 0x73617665u);
    Store32(kSaveTexts, 0);
    Store32(kSaveTextMapVariant, 0);
    Store32(kSaveTextGameVariant, 0);
    Store32(kSaveTextCampaignMap, 0);
    Store32(kSaveTextDifficulty, 0);
    return kFillInDifficulty;
})

// Gives the first of the words for texts about saving: the name of the changed map.
//   In:  r3 texts: the five words
//        r4 out: where to put it
//        r5 size: how many letters fit there
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821EAEA0, save_text_get_map_variant, {
    const uint32_t texts = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t text = Load32(texts + 4);
    // Without a name the text gets nothing in this place
    if (text != 0)
    {
        Call(ctx, base, ustrncpy, out, text, size);
        return 1;
    }
    Store16(out, 0);
    return 1;
})

// Gives the second of those words: the name of the rules.
//   In:  r3 texts: the five words
//        r4 out: where to put it
//        r5 size: how many letters fit there
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821EAEF8, save_text_get_rules, {
    const uint32_t texts = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t text = Load32(texts + 8);
    // Without a name the text gets nothing in this place
    if (text != 0)
    {
        Call(ctx, base, ustrncpy, out, text, size);
        return 1;
    }
    Store16(out, 0);
    return 1;
})

// Gives the third of those words: the name of the campaign's level.
//   In:  r3 texts: the five words
//        r4 out: where to put it
//        r5 size: how many letters fit there
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821EAF50, save_text_get_campaign_level, {
    const uint32_t texts = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t text = Load32(texts + 12);
    // Without a name the text gets nothing in this place
    if (text != 0)
    {
        Call(ctx, base, ustrncpy, out, text, size);
        return 1;
    }
    Store16(out, 0);
    return 1;
})

// Gives the word for how difficult a game was, for the name or the description of a stored file.
//   In:  r3 words: {who, .., +16 how difficult: 0 easy to 3 legendary}
//        r4 out: where to put it
//        r5 size: how many letters fit there
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821EAFA8, save_text_get_difficulty, {
    static constexpr uint32_t kNames[] = { names::kEasy, names::kNormal, names::kHeroic, names::kLegendary };
    const uint32_t words = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32, difficulty = Load32(words + 16);
    // In the language of this user
    return Call(ctx, base, menu_get_text, Load32(words), kListOfSaveTexts, difficulty < std::size(kNames) ? kNames[difficulty] : 0u, out, size);
})

// Changes a name for a stored file until no other file has it, by putting a number behind it: "Name", "Name 001", "Name 002" and so on.
//   In:  r3 the user
//        r4 the kind of file
//        r5 the name; is changed
//        r6 how many letters fit there
//   Out: r3 = 1 if the name is free now
// (name unconfirmed)
H3_REPLACE_INT(821EB020, stored_file_make_name_free, {
    constexpr uint32_t kNumberLetters = 5, kHighestNumber = 999;  // a space, three digits and the end
    const uint32_t user = ctx.r3.u32, kind = ctx.r4.u32, name = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    uint32_t length = 0;
    while (length < size && Load16(name + length * 2) != 0)
        ++length;
    const uint32_t catalogue = kStoredFiles + user * kCatalogueSize;
    if (const uint32_t isLive = Call(ctx, base, allocation_is_live, catalogue); !True(isLive))
        return isLive;
    const uint32_t listKind = Call(ctx, base, stored_kind_to_list_kind, kind);
    if (const uint32_t isFree = Call(ctx, base, stored_file_name_is_free, catalogue, name, listKind); True(isFree))
        return isFree;

    // It is taken. Does the name end with a space and three digits already? Then cut them off
    const auto IsDigit = [&](uint32_t at) { return Call(ctx, base, game_iswdigit, uint32_t(Load16(name + at * 2))) != 0; };
    uint32_t end = length;
    if (IsDigit(length - 1) && IsDigit(length - 2) && IsDigit(length - 3) && Load16(name + (length - 4) * 2) == ' ')
    {
        end = length - 4;
        Store16(name + end * 2, 0);
    }
    // The number goes to the end, or as far back as needed
    uint32_t numberAt = name + (end + 4 < size ? end : size - 6) * 2;
    if (numberAt < name)
        numberAt = name;

    // Go on from the number that was used last time for this kind of file, up to 999, and then from 1 on
    const uint32_t text = frame.Address(0), lastNumber = kNextFileNumbers + kind * 4;
    const uint32_t firstTried = int32_t(Load32(lastNumber)) >= 1 ? Load32(lastNumber) : 1;
    uint32_t tried = firstTried, isFree = 0;
    bool isSecondRound = false;
    while (true)
    {
        if (int32_t(tried) > int32_t(kHighestNumber))
        {
            tried = 1;
            isSecondRound = true;
        }
        // All of them are taken
        if (isSecondRound && tried == firstTried)
            break;
        const int32_t number = int32_t(tried);
        Store16(text, ' ');
        Store16(text + 2, uint32_t(number / 100) + '0');
        Store16(text + 4, uint32_t(number % 100 / 10) + '0');
        Store16(text + 6, uint32_t(number % 10) + '0');
        Store16(text + 8, 0);
        CopyText(numberAt, text, kNumberLetters);
        isFree = Call(ctx, base, stored_file_name_is_free, catalogue, name, listKind);
        if (True(isFree))
            break;
        ++tried;
    }
    // Remember the number for the next time
    if (Load32(lastNumber) != tried)
    {
        Store32(lastNumber, tried);
        Store8(kNextNumbersAreKnown, 1);
    }
    return isFree;
})

// Lets a stored file go that was used, and brings the list up to date.
//   In:  r3 controller: whose it is
//        r4 item: which one
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EBA38, stored_file_let_go, {
    const uint32_t controller = ctx.r3.u32, item = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    Call(ctx, base, content_file_let_go, list, item, 1u);
    return Call(ctx, base, content_catalogue_remove, list, item);
})

// Turns a text with one byte for each letter into one with two bytes, up to 1024 letters. Letters that aren't plain ones become a small
// box.
//   In:  r3 out: where to put it
//        r4 the text
H3_REPLACE_INT(821EBA98, text_widen_1024, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32;
    uint32_t letterOut = out;
    uint32_t letterIn = text;
    uint32_t room = 1024;
    do
    {
        const uint32_t letter = Load8(letterIn);
        // The last place is always for the end of the text
        if (room == 1)
        {
            Store16(letterOut, 0);
        }
        else if (letter <= 127)
            Store16(letterOut, Signed8(letter));
        else
            // 9633 is the sign for a box
            Store16(letterOut, 9633);
        if (Load8(letterIn) == 0)
            return ctx.r3.u32;
        letterOut = letterOut + 2;
        letterIn = letterIn + 1;
        room = room - 1;
    } while (int32_t(room) > 0);
    return ctx.r3.u32;
})

// Sets the stores of memory at the start of the program: only the main one, and nobody has any yet.
// (name unconfirmed)
H3_REPLACE_INT(821EBB68, memory_stages_initialize, {
    constexpr uint32_t kMainStoreObject = 0x8275DE54;
    Store32(kMainStore, kMainStoreObject);
    Store32(kStoreNow, 0);
    Store32(kStoreUsersBits, 0);
    return ctx.r3.u32;
})

// Shares the memory out when another part of the program begins (menu, level and so on). First everybody is asked how much they want,
// then the store gives it to them.
//   In:  r3 stage: the kind of level
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EBB90, memory_stage_arrange, {
    const uint32_t stage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t store = 0;
    // The menu and one more always use the main store
    if (stage != 1 && stage != 6)
    {
        const uint32_t value = Load32(kLevelStore);
        store = value == 0 ? Load32(kMainStore) : value;
    }
    else
        store = Load32(kMainStore);
    Store32(kStoreNow, store);
    // Six parts of the program use this memory. Each one says {how much, ..}, 8 bytes
    uint32_t userAt = 0;
    do
    {
        const uint32_t user = Load32(kStoreUsers + userAt);
        if (user == 0)
        {
            const uint32_t wishesToo = frame.Address(0);
            Store32(userAt + wishesToo, 0);
            Store32(userAt + frame.Address(4), 0);
        }
        else
        {
            const uint32_t wishes = frame.Address(0);
            CallMethod(ctx, base, user, 0, stage, userAt + wishes);
        }
        userAt = userAt + 8;
    } while (int32_t(userAt) < 48);
    const uint32_t storeNow = Load32(kStoreNow);
    // Function 0 of a store shares its memory out
    return CallMethod(ctx, base, storeNow, 0, stage, frame.Address(0));
})

// Tells everybody who got memory that this part of the program ends.
//   In:  r3 stage: the kind of level
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EBC40, memory_stage_tell_users, {
    const uint32_t stage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = stage;
    // Go through the six that can use the memory
    uint32_t user = 0;
    uint32_t userAt = kStoreUsers;
    do
    {
        // One bit for each: has it got any?
        if ((ShiftBit(user & 0x1F) & (Load32(kStoreUsersBits + (uint32_t(int32_t(user) >> 5) << 2)))) != 0)
        {
            const uint32_t userNow = Load32(userAt);
            answer = CallMethod(ctx, base, userNow, 8, Load32(userAt + 4));
        }
        user = user + 1;
        userAt = userAt + 8;
    } while (int32_t(userAt) < int32_t(kStoreUsers + 6 * 8));
    return answer;
})

// Takes all the memory back at the end of a part of the program.
//   Out: r3 = what the store leaves, 0 if there was none
// (name unconfirmed)
H3_REPLACE_INT(821EBCB8, memory_stage_release, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_stage_tell_users);
    const uint32_t store = Load32(kStoreNow);
    if (store == 0)
        return 0;
    // Function 4 of the store: everything back
    const uint32_t done = CallMethod(ctx, base, store, 4);
    Store32(kStoreNow, 0);
    return done;
})

// Packs data so that it needs less space (with "zlib"). The size of the unpacked data comes first.
//   In:  r3 data: what to pack
//        r4 size: how large it is
//        r5 out: where to put it
//        r6 sizeOut: gets how large it is packed
//        r7 room: how much space there is
//        r8 level: how hard to pack
//        r9 workSize: how much memory it may use
//        r10 work: that memory
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(821EBE20, data_pack, {
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, out = ctx.r5.u32, sizeOut = ctx.r6.u32, room = ctx.r7.u32, level = ctx.r8.u32;
    const uint32_t workSize = ctx.r9.u32, work = ctx.r10.u32;
    GuestFrame frame(ctx, base, 144);
    if (room < 4)
        return 0;
    // The library may only use the memory that it is given: a small store of its own is made there
    const uint32_t workRoom = workSize - 84;
    if (int32_t(workRoom) < 0)
        return 0;
    Call(ctx, base, memory_pool_initialize, work, kPackMemory, workRoom, 0u, 0u);
    if (work == 0)
        return 0;
    Store32(frame.Address(0), work);
    // {what to pack, +4 how large, .., +12 where to, +16 how much room}
    Store32(frame.Address(16), data);
    Store32(frame.Address(20), size);
    const uint32_t packedRoom = room - 4;
    Store32(frame.Address(32), packedRoom);
    Store8(work + 60, 1);
    Store8(work + 61, 1);
    Store32(out, size);
    Store32(frame.Address(28), out + 4);
    Store32(sizeOut, packedRoom);
    const uint32_t error = Call(ctx, base, deflate_pack_all, sizeOut, level, frame.Address(0), frame.Address(16));
    // The 4 bytes with the size count, too
    if (error == 0)
    {
        Store32(sizeOut, Load32(sizeOut) + 4);
        return 1;
    }
    return 0;
})

// Unpacks what the function before has packed.
//   In:  r3 data: the packed data
//        r4 size: how large it is
//        r5 out: where to put it
//        r6 sizeOut: gets how large it is unpacked
//        r8 workSize: how much memory it may use
//        r9 work: that memory
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(821EBEE8, data_unpack, {
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, out = ctx.r5.u32, sizeOut = ctx.r6.u32, workSize = ctx.r8.u32, work = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    // Memory for the library, as in the function before
    const uint32_t workRoom = workSize - 84;
    if (int32_t(workRoom) < 0)
        return 0;
    Call(ctx, base, memory_pool_initialize, work, kPackMemory, workRoom, 0u, 0u);
    if (work == 0)
        return 0;
    Store32(frame.Address(0), work);
    Store8(work + 60, 1);
    Store8(work + 61, 1);
    // The size stands at the beginning
    const uint32_t unpackedSize = size >= 4 ? Load32(data) : 0;
    Store32(sizeOut, unpackedSize);
    const uint32_t error = Call(ctx, base, inflate_unpack_all, out, sizeOut, data + 4, size, 0u, 0u, frame.Address(0));
    if (error == 0)
        return 1;
    return 0;
})

// Begins to pack or unpack data piece by piece.
//   In:  r3 pack: 1 to pack, 0 to unpack
//        r4 storeOut: gets the store of memory for it
//        r5 work: that memory
//        r6 workSize: how large it is
//        r7 stream: the state, 56 bytes
//        r8 level: how hard to pack
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(821EBF98, data_stream_begin, {
    constexpr uint32_t kTakeMemory = 0x82286540, kGiveMemory = 0x82286590;
    const uint32_t pack = ctx.r3.u32, storeOut = ctx.r4.u32, work = ctx.r5.u32, workSize = ctx.r6.u32, stream = ctx.r7.u32, level = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t store = 0;
    // Memory for the library, as in data_pack
    const uint32_t workRoom = workSize - 84;
    if (int32_t(workRoom) >= 0)
    {
        Call(ctx, base, memory_pool_initialize, work, kPackMemory, workRoom, 0u, 0u);
        store = work;
    }
    Call(ctx, base, memory_fill, stream, 0u, 56u);
    if (store == 0)
        return 0;
    Store8(store + 60, 1);
    Store8(store + 61, 1);
    Store32(storeOut, store);
    // The functions with which the library takes and gives back memory
    Store32(stream + 36, kGiveMemory);
    Store32(stream + 32, kTakeMemory);
    Store32(stream + 40, storeOut);
    if (True(pack))
    {
        // 15: it looks back 32 KB for the same bytes
        const uint32_t error = Call(ctx, base, deflate_begin, stream, level, 0u, 15u);
        if (error == 0)
            return 1;
        Store32(storeOut, 0);
        return 0;
    }
    const uint32_t faultToo = Call(ctx, base, inflate_begin, stream);
    if (faultToo == 0)
        return 1;
    Store32(storeOut, 0);
    return 0;
})

// Makes a table for things of one kind ("data array") in memory that it takes from a store.
//   In:  r3 name: the name of the table
//        r4 count: how many things at most
//        r5 size: how large each one is
//        r6 alignment: each table begins at a multiple of this power of two
//        r7 store: where the memory comes from
//   Out: r3 = the table, or 0
H3_REPLACE_INT(821EC160, data_make, {
    const uint32_t name = ctx.r3.u32, count = ctx.r4.u32, size = ctx.r5.u32, alignment = ctx.r6.u32, store = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t extra = alignment != 0 ? ShiftBit(alignment) - 1 : 0;
    const uint32_t take = Load32(Load32(store));
    // Room for: the description (84 bytes), one bit for each thing, the things, and what is lost by the alignment
    const uint32_t table = CallIndirect(ctx, base, take, store, ((uint32_t(int32_t(count + 31) >> 5) + 21) << 2) + count * size + extra, name,
        alignment, store, take);
    if (table != 0)
    {
        Call(ctx, base, data_initialize, table, name, count, size, alignment, store);
        // Bit 2: the memory belongs to the table itself, so it goes back when the table goes away
        Store16(table + 42, uint32_t(Load16(table + 42)) | 4);
    }
    return table;
})

// Makes a table whose things are somewhere else, for example in the game state. Only the table itself and its bits need memory.
//   In:  r3 name: the name of the table
//        r4 count: how many things at most
//        r5 size: how large each one is
//        r6 alignment: handed on
//        r7 store: where the memory comes from
//   Out: r3 = the table, or 0
H3_REPLACE_INT(821EC210, data_make_without_entries, {
    const uint32_t name = ctx.r3.u32, count = ctx.r4.u32, size = ctx.r5.u32, alignment = ctx.r6.u32, store = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t take = Load32(Load32(store));
    // Room for the description (84 bytes) and one bit for each thing
    const uint32_t table = CallIndirect(ctx, base, take, store, (uint32_t(int32_t(count + 31) >> 5) + 21) << 2, name, alignment, store, 0u, 0u, take);
    if (table == 0)
        return 0;
    // The bits lie right behind the description
    Call(ctx, base, data_fill_header, table, name, count, size, 0u, store, table + 84);
    return table;
})

// Deletes a table and gives its memory back.
//   In:  r3 the table
H3_REPLACE_INT(821EC288, data_dispose, {
    const uint32_t table = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t store = Load32(table + 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, table, 0u, 84u);
    if (store == 0)
        return table;
    return CallMethod(ctx, base, store, 4, table);
})

// Prepares a table: the things come first, behind them one bit for each that says whether it is in use.
//   In:  r3 table: the memory for it
//        r4 name: the name of the table
//        r5 count: how many things at most
//        r6 size: how large each one is
//        r7 alignment: the things begin at a multiple of this power of two
//        r8 store: where the memory came from
//   Out: r3 = the address of the bits
H3_REPLACE_INT(821EC2E8, data_initialize, {
    const uint32_t table = ctx.r3.u32, name = ctx.r4.u32, count = ctx.r5.u32, size = ctx.r6.u32, alignment = ctx.r7.u32, store = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t power = alignment;
    // The things begin behind the description, at the next multiple of the wanted number
    const uint32_t step = ShiftBit(power);
    const uint32_t stepLess = step - 1;
    const uint32_t end = stepLess + table;
    const uint32_t endRoundedUp = end + 84;
    const uint32_t entries = endRoundedUp & ~stepLess;
    Call(ctx, base, data_fill_header, table, name, count, size, alignment, store, count * size + entries);
    const uint32_t flags = Load16(table + 42);
    const uint32_t bits = Load32(table + 72);
    // +68 where the things are, +76 the same counted from the table, so that it can be moved
    Store32(table + 68, entries);
    Store32(table + 76, entries - table);
    Store16(table + 42, flags & 0xFFFFFFFC);
    Call(ctx, base, memory_fill, bits, 0u, uint32_t(int32_t(count + 31) >> 5) << 2);
    return bits;
})

// Writes the description of a table.
//   In:  r3 the table
//        r4 name: its name, 32 letters
//        r5 count: how many things at most
//        r6 size: how large each one is
//        r7 alignment: a power of two
//        r8 store: where the memory came from
//        r9 bits: where the bits are
H3_REPLACE_INT(821EC360, data_fill_header, {
    const uint32_t table = ctx.r3.u32, name = ctx.r4.u32, count = ctx.r5.u32, size = ctx.r6.u32, alignment = ctx.r7.u32, store = ctx.r8.u32;
    const uint32_t bits = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    // Begin with everything 0
    Call(ctx, base, memory_fill, table, 0u, 84u);
    Call(ctx, base, csstrncpy, table, name, 32u);
    Store8(table + 31, 0);
    const uint32_t flags = Load16(table + 42);
    // {name, +32 how many, +36 how large each one is, +40 the alignment, +41 in use, +42 bits, +44 "d@t@", +48 the store, ..}
    Store32(table + 32, count);
    Store32(table + 36, size);
    Store8(table + 40, alignment);
    Store32(table + 44, 0x64407440);
    Store32(table + 68, 0);
    Store32(table + 76, 0);
    Store8(table + 41, 0);
    // Where the bits are, and the same counted from the table
    Store32(table + 72, bits);
    Store32(table + 80, bits - table);
    Store32(table + 48, store);
    Store16(table + 42, flags | 3);
    return table;
})

// Connects a table with things that are somewhere else already, and finds out which of them are in use.
//   In:  r3 the table: {name, .., +32 how many places, +36 the size of a thing, .., +41 (byte) it can be used, +42 bits, .., +52 the first free
//          place, +56 the place behind the last one in use, +60 how many are in use, +64 the numbers for the next things, +68 where they are,
//          +72 one bit for each: is it in use, +76 how far away from the table they are}
//        r4 how many things there are
//        r5 where they are
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EC3F8, data_connect, {
    constexpr uint32_t kIsInvalid = 2, kFillsUnused = 8, kUnusedByte = 186;  // the bits; what is written into places that aren't in use
    const uint32_t table = ctx.r3.u32, count = ctx.r4.u32, things = ctx.r5.u32, salt = table + 64;
    GuestFrame frame(ctx, base, 64);
    Store32(table + 68, things);
    Store32(table + 32, count);
    Store32(table + 76, things - table);
    Store32(table + 56, 0);
    Store8(table + 41, 1);
    Store32(table + 60, 0);
    Store32(table + 52, count);
    Store16(table + 42, Load16(table + 42) & ~kIsInvalid);
    // Each thing gets a number of its own ("salt"), so that an old one and a new one in the same place aren't confused. They begin with the first
    // two letters of the table's name, turned round, and always have their highest bit
    Call(ctx, base, csstrncpy, salt, table, 2u);
    const uint32_t first = uint32_t(Load16(salt)) << 8 | uint32_t(Load16(salt)) >> 8 | 0x8000;
    Store16(salt, first);
    Store16(salt + 2, ~first | 0x8000);
    uint32_t result = salt;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table + 32)); ++i)
    {
        // A number other than 0 means that the thing is in use
        const uint32_t size = Load32(table + 36), thing = Load32(table + 68) + i * size;
        const bool isUsed = Load16(thing) != 0;
        if (!isUsed && (Load16(table + 42) & kFillsUnused) != 0)
        {
            // So that mistakes are seen
            Call(ctx, base, memory_fill, thing, kUnusedByte, size);
            Store16(thing, 0);
            result = thing;
        }
        const uint32_t bits = Load32(table + 72) + (i >> 5) * 4, bit = ShiftBit(i & 31);
        Store32(bits, isUsed ? Load32(bits) | bit : Load32(bits) & ~bit);
        if (isUsed)
        {
            Store32(table + 56, i + 1);
            Store32(table + 60, Load32(table + 60) + 1);
        }
        else if (int32_t(i) < int32_t(Load32(table + 52)))
            Store32(table + 52, i);
    }
    return result;
})

// Fills in what a work needs that opens a file: the path, and how to open it, in the numbers that the console uses.
//   In:  r3 the path
//        r4 access: 1 read, 2 write, 8 others may read it while it is written
//        r5 how: 0 only if it exists, 1 always make a new one, 2 only if it doesn't exist, 3 and 4 open or make it, others: open and empty it
//        r6 options: 1, 2, 4, 8, 16: see below
//        r9 seventh: handed on
//        r10 out: where to put it, 288 bytes: {the path, +256 access, +260 who else may use it, +264 how, +268 hints, +272, +276 (byte)}
//   Out: r3 = out
H3_REPLACE_INT(821ED280, file_work_describe, {
    // The console's numbers for these things
    constexpr uint32_t kRead = 0x80000000, kWrite = 0x40000000, kOthersMayRead = 1, kOthersMayWrite = 2;
    constexpr uint32_t kWithoutBuffer = 0x20000000, kInBackground = 0x40000000, kInAnyOrder = 0x10000000, kFromBeginToEnd = 0x08000000;
    static constexpr uint8_t kHow[] = { 3, 2, 1, 4, 4 };  // 1 only a new one, 2 always a new one, 3 only an existing one, 4 open or make
    constexpr uint32_t kOpenAndEmpty = 5, kPathSize = 256;
    const uint32_t path = ctx.r3.u32, access = ctx.r4.u32, how = ctx.r5.u32, options = ctx.r6.u32, seventh = ctx.r9.u32, out = ctx.r10.u32;
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, memory_fill, out, 0u, 288u);
    Call(ctx, base, csstrncpy, out, path, kPathSize);
    Store8(out + kPathSize - 1, 0);
    // Others may always read a file that is only read here
    const bool writes = (access & 2) != 0;
    Store32(out + 256, ((access & 1) != 0 ? kRead : 0) | (writes ? kWrite : 0));
    Store32(out + 260, (!writes || (access & 8) != 0 ? kOthersMayRead : 0) | ((options & 16) != 0 ? kOthersMayWrite : 0));
    Store32(out + 264, how < std::size(kHow) ? kHow[how] : kOpenAndEmpty);
    // Hints how it will be used. Only one order can be meant, and "in any order" is stronger
    const uint32_t order = (options & 2) != 0 ? kInAnyOrder : (options & 4) != 0 ? kFromBeginToEnd : 0;
    Store32(out + 268, ((options & 1) != 0 ? kWithoutBuffer : 0) | ((options & 8) != 0 ? kInBackground : 0) | order);
    Store32(out + 272, seventh);
    Store8(out + 276, how == 4 ? 1 : 0);
    return out;
})
