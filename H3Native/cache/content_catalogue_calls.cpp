// Functions for the catalogue of the files that users have stored: levels, rules, films, clips and pictures on the storage of the
// console. Each user has one catalogue (672 bytes); each of its entries has 576 bytes. A lock makes sure that only one thread changes it
// at a time.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cache/stored_file.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821AC700, atomic_set_bit);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E8D88, film_head_is_in_order);
H3_GAME_FUNCTION(82282838, content_catalogue_ready);
H3_GAME_FUNCTION(82283A98, content_catalogue_free_slots);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(822842E0, content_catalogue_create_item);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284858, content_file_get_kind);
H3_GAME_FUNCTION(822848E0, content_file_get_name);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284EF0, stored_file_works_end);
H3_GAME_FUNCTION(82285448, stored_file_get_entry);
H3_GAME_FUNCTION(822854A0, content_catalogue_find_reference);
H3_GAME_FUNCTION(822F5F20, content_file_make);
H3_GAME_FUNCTION(822F6270, content_file_delete);
H3_GAME_FUNCTION(822F6348, content_entry_flush);
H3_GAME_FUNCTION(822F63E8, content_entry_open);
H3_GAME_FUNCTION(822F6640, content_entry_close);
H3_GAME_FUNCTION(822F6830, content_entry_get_title);
H3_GAME_FUNCTION(822F6BD0, content_entry_read_head);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8258F740, game_wcsnicmp);
H3_GAME_FUNCTION(82590998, game_strcspn);  // strcspn
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using namespace h3::native::vars;
    namespace stored_file = h3::native::cache::stored_file;
    using stored_file::ReleaseCatalogues;
    using stored_file::TakeCatalogues;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kTextInfection = 0x82040864;  // the text "infection"
    constexpr uint32_t kTextAssault = 0x82040870;  // the text "assault"
    constexpr uint32_t kTextTerritories = 0x82040878;  // the text "territories"
    constexpr uint32_t kTextVip = 0x82040884;  // the text "vip"
    constexpr uint32_t kTextOddball = 0x82040898;  // the text "oddball"
    constexpr uint32_t kTextSlayer = 0x820408A0;  // the text "slayer"
    constexpr uint32_t kTextCtf = 0x820408A8;  // the text "ctf"
    constexpr uint32_t kTextJuggernaut = 0x820408AC;  // the text "juggernaut"
    constexpr uint32_t kTextUsermap016lXLX = 0x82040B78;  // the text "usermap%016lX%lX"
    constexpr uint32_t kTextPersonal016lXLX = 0x82040B8C;  // the text "personal%016lX%lX"
    constexpr uint32_t kTextCtf016lXLX = 0x82040BA0;  // the text "ctf%016lX%lX"
    constexpr uint32_t kTextSlayer016lXLX = 0x82040BB0;  // the text "slayer%016lX%lX"
    constexpr uint32_t kTextOddball016lXLX = 0x82040BC0;  // the text "oddball%016lX%lX"
    constexpr uint32_t kTextKoth016lXLX = 0x82040BD4;  // the text "koth%016lX%lX"
    constexpr uint32_t kTextJuggernaut016lXLX = 0x82040BE4;  // the text "juggernaut%016lX%lX"
    constexpr uint32_t kTextTerritories016lXLX = 0x82040BF8;  // the text "territories%016lX%lX"
    constexpr uint32_t kTextAssault016lXLX = 0x82040C10;  // the text "assault%016lX%lX"
    constexpr uint32_t kTextVip016lXLX = 0x82040C24;  // the text "vip%016lX%lX"
    constexpr uint32_t kTextInfection016lXLX = 0x82040C34;  // the text "infection%016lX%lX"
    constexpr uint32_t kTextFilm016lXLX = 0x82040C48;  // the text "film%016lX%lX"
    constexpr uint32_t kTextClip016lXLX = 0x82040C58;  // the text "clip%016lX%lX"
    constexpr uint32_t kTextScreenshot016lXLX = 0x82040C68;  // the text "screenshot%016lX%lX"
    constexpr uint32_t kTextUsermap = 0x82040C7C;  // the text "usermap"
    constexpr uint32_t kTextPersonal = 0x82040C84;  // the text "personal"
    constexpr uint32_t kTextKoth = 0x82040C90;  // the text "koth"
    constexpr uint32_t kTextFilm = 0x82040C98;  // the text "film"
    constexpr uint32_t kTextClip = 0x82040CA0;  // the text "clip"
    constexpr uint32_t kTextScreenshot = 0x82040CA8;  // the text "screenshot"
    constexpr uint32_t kScenarioTag = 0x827CFF08;  // the scenario (the level) that is loaded
    constexpr uint32_t kCatalogues = 0x82F02FD8;  // the catalogues of the four users (672 bytes each)
    constexpr uint32_t kCatalogueMemoryMark = 0x82F03A5C;  // a number that says whether that memory is used
    constexpr uint32_t kMessages = 0x83143B50;  // the messages for the players
    constexpr uint32_t kFileCounter = 0x8319A430;  // counts the files that were made, so that each gets another name

    // In a catalogue: the table of its entries, how far the reading of the storage is (2 bytes), and some marks
    constexpr uint32_t kEntries = 4, kReadingStep = 622, kCatalogueMarks = 664;

    // Holds the lock for the catalogues as long as it exists, so that no other thread changes them meanwhile
    struct HeldCatalogues
    {
        PPCContext& ctx;
        uint8_t* base;
        HeldCatalogues(PPCContext& context, uint8_t* memory) : ctx(context), base(memory) { TakeCatalogues(ctx, base); }
        ~HeldCatalogues() { ReleaseCatalogues(ctx, base); }
    };

    // The entry of a stored file, or 0 if there is none, or if nobody has this catalogue any more
    uint32_t FindEntry(PPCContext& ctx, uint8_t* base, uint32_t catalogue, uint32_t file)
    {
        return True(Call(ctx, base, allocation_is_live, catalogue)) ? Call(ctx, base, stored_file_get_entry, catalogue, file) : 0;
    }
}

// Says whether a user's catalogue can be used: the storage isn't being read just now, and there is a table for the entries.
//   In:  r3 the catalogue
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82282838, content_catalogue_ready, {
    const uint32_t catalogue = ctx.r3.u32;
    constexpr uint32_t kTableIsReady = 41;
    const uint32_t step = SignedShort(catalogue + kReadingStep), entries = Load32(catalogue + kEntries);
    // The steps 1 to 3 are the reading: one asks the storage, waits, and fills the table
    if (step >= 1 && step <= 3)
        return 0;
    return entries != 0 && Load8(entries + kTableIsReady) != 0 ? 1 : 0;
})

// When a level begins: goes through the files of all four users, and has those checked again whose kind is wanted in this level.
// (name unconfirmed)
H3_REPLACE_INT(82282A38, content_catalogue_check_all, {
    enum : uint32_t { kFileKinds = 15, kFilm = 12, kFilmPart = 13, kConsoleUsers = 4, kUnused = 0xCACACACA };
    // Which kinds of files each kind of level has checked again: one bit for each kind of file
    constexpr uint32_t kForCampaign = 0x7FFA, kForMultiplayer = 0x7004, kForMenu = 0x7FFF;
    const uint32_t scenario = Load32(kScenarioTag);
    if (scenario == 0)
        return ctx.r3.u32;
    const uint32_t levelKind = uint32_t(SignedShort(scenario));
    if (levelKind > 2)
        return ctx.r3.u32;
    const uint32_t wanted = levelKind == 0 ? kForCampaign : levelKind == 1 ? kForMultiplayer : kForMenu;

    // While a film is shown, the films themselves stay as they are: one of them is being read
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    uint32_t last = isPlayback;
    for (uint32_t user = 0; user < kConsoleUsers; ++user)
        for (uint32_t kind = 0; kind < kFileKinds; ++kind)
        {
            if ((wanted >> kind & 1) == 0 || (True(isPlayback) && (kind == kFilm || kind == kFilmPart)))
                continue;
            // The user must have a catalogue: {its number, ..}, and memory for the entries
            const uint32_t catalogue = kCatalogues + user * 672, number = Load32(catalogue);
            if (number >= kConsoleUsers || Load32(kCatalogueMemoryMark + number * 40) == kUnused)
                continue;
            // Mark all of its files of this kind, while nobody else may change the catalogue
            TakeCatalogues(ctx, base);
            for (uint32_t entry = Call(ctx, base, content_catalogue_first, catalogue); entry != kNone;
                 entry = Call(ctx, base, content_catalogue_next, catalogue, entry))
                if (Call(ctx, base, content_file_get_kind, catalogue, entry) == kind)
                    Call(ctx, base, content_file_let_go, catalogue, entry, 1u);
            last = ReleaseCatalogues(ctx, base);
        }
    return last;
})

// Makes the name of a new file for a level, for rules, a film or a picture: a word for its kind, the time, and a number that is never
// the same.
//   In:  r3 the kind, from 1 on
//        r4 name: gets the name
//   Out: r3 = the name
H3_REPLACE_INT(82282E18, content_make_file_name, {
    constexpr uint32_t kNameSize = 42;
    // Each kind of file has its own beginning
    constexpr uint32_t kFormats[] = {kTextUsermap016lXLX, kTextPersonal016lXLX, kTextCtf016lXLX, kTextSlayer016lXLX, kTextOddball016lXLX,
        kTextKoth016lXLX, kTextJuggernaut016lXLX, kTextTerritories016lXLX, kTextAssault016lXLX, kTextVip016lXLX, kTextInfection016lXLX,
        kTextFilm016lXLX, kTextClip016lXLX, kTextScreenshot016lXLX};
    const uint32_t kind = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The time makes the name different from others, and so does the number
    const uint32_t time = Call(ctx, base, time_get_seconds, 0u);
    const uint32_t number = Load32(kFileCounter) + 1;
    Store32(kFileCounter, number);
    Call(ctx, base, text_print_limited, name, kNameSize, kFormats[std::min<uint32_t>(kind - 1, std::size(kFormats) - 1)], time, number);
    return name;
})

// Finds out by the first letters of its name what kind of file something is.
//   In:  r3 the name
//   Out: r3 = the kind, from 1 on; -1 for none of them
H3_REPLACE_INT(82282F70, content_kind_from_file_name, {
    // The kinds in their order; the first is 1
    constexpr struct
    {
        uint32_t text, length;
    } kKinds[] = {
        {kTextUsermap, 7}, {kTextPersonal, 8}, {kTextCtf, 3}, {kTextSlayer, 6}, {kTextOddball, 7}, {kTextKoth, 4}, {kTextJuggernaut, 10},
        {kTextTerritories, 11}, {kTextAssault, 7}, {kTextVip, 3}, {kTextInfection, 9}, {kTextFilm, 4}, {kTextClip, 4}, {kTextScreenshot, 10},
    };
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t kind = 1;
    // Only the first letters count; a number follows them that makes each name different
    for (const auto& [text, length] : kKinds)
    {
        if (Call(ctx, base, game_strncmp, name, text, length) == 0)
            return kind;
        ++kind;
    }
    return kNone;
})

// Looks among the files of the four users for the one that belongs to a path, and has it opened.
//   In:  r3 the path
//   Out: r3 = 1 if it was found and opened, else 0
// (name unconfirmed)
H3_REPLACE_INT(82283260, content_open_file_on_storage, {
    constexpr uint32_t kColonAndBackslash = 0x82000AE4;  // the text ":\\"
    constexpr uint32_t kUserCount = 4, kUserSize = 2512, kCatalogueSize = 672, kAccounts = 4, kAccountSize = 392;
    constexpr uint32_t kIsSignedInWithoutAccount = 1 << 2;  // a bit of a user
    constexpr uint32_t kTextSize = 256, kLock = 21;
    const uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 624);
    const uint32_t file = frame.Address(0), text = frame.Address(16), reference = frame.Address(272);
    const auto SetText = [&](uint32_t at, uint32_t from, uint32_t size) {
        Call(ctx, base, csstrncpy, at, from, size);
        Store8(text + kTextSize - 1, 0);
    };
    const auto Length = [&] {
        uint32_t length = 0;
        while (length < kTextSize && Load8(text + length) != 0)
            ++length;
        return length;
    };

    // Only the name of the drive is needed: what stands before ":\". Then exactly that is put behind it again
    SetText(text, path, kTextSize);
    for (;;)
    {
        const uint32_t length = Length(), end = Call(ctx, base, game_strcspn, text, kColonAndBackslash);
        if (int32_t(end) >= int32_t(length))
            break;
        Store8(text + end, 0);
    }
    const uint32_t length = Length();
    SetText(text + length, kColonAndBackslash, kTextSize - length);
    Call(ctx, base, file_reference_make, reference, text, 1u);

    // Ask the catalogue of each user
    uint32_t wasOpened = 0;
    for (uint32_t i = 0; i < kUserCount && !True(wasOpened); ++i)
    {
        const uint32_t user = i * kUserSize, catalogue = kCatalogues + i * kCatalogueSize;
        if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user)) && (Load16(kConsoleUsers + user) & kIsSignedInWithoutAccount) == 0)
            continue;
        // Guests have no files of their own. (The first 16 bits of an account's number say that: 9 in the lowest four is an online account,
        // 0xC0 the number of a guest of it)
        if (const uint32_t account = SignedShort(kUserPlayer + user); account < kAccounts)
        {
            const uint32_t number = Load16(kOwnUserAccounts + account * kAccountSize);
            if ((number & 0xF) == 9 && (number & 0xC0) != 0)
                continue;
        }
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, kLock);
        wasOpened = 0;
        if (True(Call(ctx, base, allocation_is_live, catalogue)))
        {
            const uint32_t entry = Call(ctx, base, content_catalogue_find_reference, catalogue, reference, file);
            if (entry != 0 && Load32(entry + 8) == 0)
                wasOpened = Call(ctx, base, content_file_open, catalogue, Load32(file), 1u);
        }
        ReleaseCatalogues(ctx, base);
    }
    return wasOpened;
})

// Empties a user's catalogue. Two of its marks stay as they are.
//   In:  r3 the catalogue
//        r4 user: whose it is
//   Out: r3 = where its data begin
H3_REPLACE_INT(82283800, content_catalogue_clear, {
    const uint32_t catalogue = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kData = 16, kDataSize = 576, kStays = 4, kStaysToo = 8;  // what these two marks mean isn't known
    const uint32_t marks = catalogue + kCatalogueMarks, oldMarks = Load32(marks), data = catalogue + kData;
    Store32(catalogue, user);
    Call(ctx, base, memory_fill, data, 0u, kDataSize);
    Store32(catalogue + 656, kNone);
    // Other threads look at this number, so it is changed in one step
    Barrier();
    Exchange(base, catalogue + 660, 0u);
    Store32(marks, 0);
    Store32(marks, oldMarks & kStays);
    Store32(marks, Load32(marks) | (oldMarks & kStaysToo));
    return data;
})

// Says how many more files a user can store: 100, or 50 for pictures. If there is room for few or none, the user gets a message.
//   In:  r3 catalogue: the catalogue of the user
//        r4 kind: the kind of file; 14 is a picture
//   Out: r3 = how many
H3_REPLACE_INT(82283A98, content_catalogue_free_slots, {
    constexpr uint32_t kPicture = 14, kLastKind = 14, kLockNumber = 21;
    constexpr uint32_t kPictureInDescription = 13;  // the description of a file counts its kinds from 0
    constexpr int32_t kFew = 6;
    const uint32_t catalogue = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    Call(ctx, base, lock_take, kLockNumber);
    const bool isPicture = kind == kPicture;
    int32_t left = isPicture ? 50 : 100;

    // Is the catalogue there, and has it been read?
    const auto IsReady = [&] {
        if (!True(Call(ctx, base, allocation_is_live, catalogue)) || ((Load32(catalogue + 664) >> 1) & 1) == 0)
            return false;
        const uint32_t entries = Load32(catalogue + 4);
        return entries != 0 && Load8(entries + 41) != 0;
    };
    // Every file takes one place: pictures among pictures, all others together
    if (IsReady())
        for (uint32_t file = Call(ctx, base, content_catalogue_first, catalogue); file != kNone; file = Call(ctx, base,
            content_catalogue_next, catalogue, file))
        {
            const uint32_t description = frame.Address(0);  // 248 bytes {.., +184 the kind, ..}
            if (!True(Call(ctx, base, content_file_get_description, catalogue, file, description)))
                continue;
            const bool isStoredPicture = Load32(description + 184) == kPictureInDescription;
            if (isPicture ? isStoredPicture : kind - 1 < kLastKind && !isStoredPicture)
                --left;
        }

    // Tell the user when it is full, or nearly
    const auto Tell = [&](uint32_t message) { Call(ctx, base, player_message_show, kMessages, message, 0u, 0u, Load32(catalogue), 0u,
        1u); };
    if (left <= 0)
        Tell(isPicture ? alerts::kContentOutOfSlotsForScreenshot : alerts::kContentOutOfSlots);
    else if (left <= kFew)
        Tell(isPicture ? alerts::kContentAlmostOutOfSlotsForScreenshot : alerts::kContentAlmostOutOfSlots);
    // Give the lock back
    ReleaseCatalogues(ctx, base);
    return uint32_t(left);
})

// Gives the first file of a catalogue.
//   In:  r3 the catalogue
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(82283C38, content_catalogue_first, {
    const uint32_t catalogue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Nobody may change the catalogue between the questions and the search
    const HeldCatalogues held(ctx, base);
    if (!True(Call(ctx, base, allocation_is_live, catalogue)) || !True(Call(ctx, base, content_catalogue_ready, catalogue)))
        return kNone;
    return Call(ctx, base, data_next_handle, Load32(catalogue + kEntries), kNone);
})

// Gives the file of a catalogue that follows another one.
//   In:  r3 the catalogue
//        r4 file: the handle of the file before
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(82283CE0, content_catalogue_next, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Nobody may change the catalogue between the questions and the search
    const HeldCatalogues held(ctx, base);
    if (!True(Call(ctx, base, allocation_is_live, catalogue)) || !True(Call(ctx, base, content_catalogue_ready, catalogue)))
        return kNone;
    return Call(ctx, base, data_next_handle, Load32(catalogue + kEntries), file);
})

// Looks for a file of kind 2 (what belongs to a user) by its name.
//   In:  r3 the catalogue
//        r4 the name
//   Out: r3 = its handle, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82283D78, content_catalogue_find_profile_file, {
    constexpr uint32_t kConsoleUsers = 4, kProfile = 2, kMostLetters = 128;
    constexpr uint32_t kNotInUse = 0xCACACACA;  // a mark: this user has no catalogue
    const uint32_t catalogue = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t itsName = frame.Address(0);
    // Gets the name of a file; false if it has none
    const auto GetName = [&](uint32_t file) {
        Call(ctx, base, __imp__RtlEnterCriticalSection, kCatalogueLock);
        Exchange(base, kCatalogueLockOwner, TlsSlot(ctx, tls::kThreadIndex));
        Add(base, kCatalogueLockDepth, 1);
        bool hasName = false;
        const uint32_t user = Load32(catalogue);
        if (user < kConsoleUsers && Load32(kCatalogueMemoryMark + user * 40) != kNotInUse
            && True(Call(ctx, base, content_catalogue_ready, catalogue))) if (const uint32_t entry = Call(ctx, base, datum_try_and_get,
            Load32(catalogue + 4), file); entry != 0) {
                Call(ctx, base, content_entry_get_title, entry, itsName);
                hasName = Load16(itsName) != 0;
            }
        ReleaseCatalogues(ctx, base);
        return hasName;
    };
    // Go through all files
    for (uint32_t file = Call(ctx, base, content_catalogue_first, catalogue); file != kNone; file = Call(ctx, base, content_catalogue_next,
        catalogue, file)) if (Call(ctx, base, content_file_get_kind, catalogue, file) == kProfile && GetName(file)
        && Call(ctx, base, game_wcsnicmp, name, itsName, kMostLetters) == 0) return file;
    return kNone;
})

// Looks for the file that belongs to a path.
//   In:  r3 the catalogue
//        r4 the path
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(82283F08, content_catalogue_find_by_path, {
    const uint32_t catalogue = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    TakeCatalogues(ctx, base);
    Call(ctx, base, content_catalogue_find_reference, catalogue, path, frame.Address(0));
    ReleaseCatalogues(ctx, base);
    return Load32(frame.Address(0));
})

// Looks for a file of one kind by the name that users see. Large and small letters are the same here.
//   In:  r3 the catalogue
//        r4 the name
//        r5 the kind
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(822841F8, content_catalogue_find_by_name, {
    const uint32_t catalogue = ctx.r3.u32, name = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kLastKind = 14, kLetters = 128;
    const uint32_t itsName = frame.Address(0);
    const HeldCatalogues held(ctx, base);
    if (kind > kLastKind)
        return kNone;
    for (uint32_t file = Call(ctx, base, content_catalogue_first, catalogue); file != kNone; file = Call(ctx, base, content_catalogue_next,
        catalogue, file))
    {
        // Two files of different kinds may have the same name
        if (Call(ctx, base, content_file_get_kind, catalogue, file) != kind || !True(Call(ctx, base, content_file_get_name, catalogue, file, itsName,
            kLetters)))
            continue;
        // The right kind: is it the name?
        if (Call(ctx, base, game_wcsnicmp, name, itsName, kLetters) == 0)
            return file;
    }
    return kNone;
})

// Makes a new file in a user's catalogue, if there is room and none with this name.
//   In:  r3 the catalogue
//        r4 the name
//        r5 text: the text for the user
//        r6 the kind
//        r7 isHidden: 1: one more mark is set
//        r8 facts: more facts
//        r9 isAtOnce: 1: doesn't wait for the work that goes on
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(822842E0, content_catalogue_create_item, {
    constexpr uint32_t kFileSize = 576;
    constexpr uint32_t kMakeNew = 1 << 0, kHidden = 1 << 2;  // how it is opened
    const uint32_t catalogue = ctx.r3.u32, name = ctx.r4.u32, text = ctx.r5.u32, kind = ctx.r6.u32;
    const uint32_t isHidden = ctx.r7.u32, facts = ctx.r8.u32, isAtOnce = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    // First, finish what is going on with the files
    if (!True(isAtOnce))
        Call(ctx, base, stored_file_works_end, catalogue, 0u, 1u);
    TakeCatalogues(ctx, base);  // take the lock
    // Is it there already?
    uint32_t file = kNone;
    const uint32_t files = catalogue + 4;
    if (True(Call(ctx, base, content_catalogue_ready, catalogue)))
    {
        file = Call(ctx, base, content_catalogue_find_by_name, catalogue, name, kind);
        // No: make a new entry, if the user may have one more, and the file for it
        if (file == kNone && int32_t(Call(ctx, base, content_catalogue_free_slots, catalogue, kind)) > 0)
        {
            file = Call(ctx, base, datum_new, Load32(files));
            if (file != kNone)
            {
                const uint32_t entry = Load32(Load32(files) + 68) + (file & 0xFFFF) * kFileSize;
                Barrier();
                Exchange(base, entry + 4, 0u);
                const uint32_t flags = True(isHidden) ? kMakeNew | kHidden : kMakeNew;
                if (!True(Call(ctx, base, content_file_make, entry, kind, catalogue, name, text, flags, facts, isAtOnce)))
                {
                    Call(ctx, base, datum_delete, Load32(files), file);
                    file = kNone;
                }
            }
        }
    }
    // Give the lock back
    ReleaseCatalogues(ctx, base);
    return file;
})

// Takes a file out of a user's catalogue, and off the disc.
//   In:  r3 catalogue: the catalogue {.., +4 the table of its files, .., +16 its own entry, for a file that is being taken away}
//        r4 file: the handle of the file
//   Out: r3 = a leftover
H3_REPLACE_INT(82284458, content_catalogue_remove, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, removed = catalogue + stored_file::kOwnEntry;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, allocation_is_live, catalogue)))
        return ctx.r3.u32;
    // The last file that was taken away is still being worked on: end that
    if (stored_file::IsUsed(removed) && (stored_file::MarksOf(removed) & stored_file::kIsBusy) != 0)
        Call(ctx, base, stored_file_works_end, catalogue, removed, 0u);

    TakeCatalogues(ctx, base);
    if (True(Call(ctx, base, content_catalogue_ready, catalogue)))
        if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file); entry != 0)
        {
            // The work goes on with a copy, so that the entry is free at once
            Call(ctx, base, memory_copy, removed, entry, stored_file::kEntrySize);
            Call(ctx, base, atomic_set_bit, removed + stored_file::kMarks, stored_file::kIsBusyBit, 0u);
            Call(ctx, base, content_file_delete, removed);
            Call(ctx, base, datum_delete, Load32(catalogue + 4), file);
        }
    return ReleaseCatalogues(ctx, base);
})

// Makes sure that everything that was written into a stored file is really on the storage.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82284598, content_file_flush, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Without the user there is nothing to do
    const uint32_t isLive = Call(ctx, base, allocation_is_live, catalogue);
    if (!True(isLive))
        return isLive;
    TakeCatalogues(ctx, base);
    if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file); entry != 0)
        Call(ctx, base, content_entry_flush, entry);
    return ReleaseCatalogues(ctx, base);
})

// Opens a stored file, so that it can be read and nobody deletes it meanwhile. What is in it stays.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 isAtOnce: 1: waits until it is open, 0: it is opened as work for later
//   Out: r3 = 1 if it is open or will be, else 0
H3_REPLACE_INT(82284630, content_file_open, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isAtOnce = ctx.r5.u32;
    if (!True(Call(ctx, base, allocation_is_live, catalogue)))
        return 0;
    const HeldCatalogues held(ctx, base);
    // It isn't emptied, it can go to another user, and it needn't grow: the three zeros
    const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file);
    return entry != 0 ? Call(ctx, base, content_entry_open, entry, 0u, 0u, 0u, isAtOnce) : 0;
})

// Opens the file with a name and empties it, or makes it if there is none.
//   In:  r3 the catalogue
//        r4 name: the name that users see
//        r5 text: the text for the user
//        r6 the kind
//        r7 isHidden: 1: it can't be moved to another user
//        r8 facts: how large it may become
//   Out: r3 = its handle, or kNone
H3_REPLACE_INT(822846D0, content_file_create_or_open, {
    const uint32_t catalogue = ctx.r3.u32, name = ctx.r4.u32, text = ctx.r5.u32, kind = ctx.r6.u32, isHidden = ctx.r7.u32, facts = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEntryAddresses = 68;
    if (!True(Call(ctx, base, allocation_is_live, catalogue)))
        return kNone;
    const HeldCatalogues held(ctx, base);
    const uint32_t old = Call(ctx, base, content_catalogue_find_by_name, catalogue, name, kind);
    // None with this name: make it
    if (old == kNone)
        return Call(ctx, base, content_catalogue_create_item, catalogue, name, text, kind, isHidden, facts, 0u);
    // There is one already: empty it
    const uint32_t entry = (old & 0xFFFF) * stored_file::kEntrySize + Load32(Load32(catalogue + kEntries) + kEntryAddresses);
    return True(Call(ctx, base, content_entry_open, entry, 1u, isHidden, facts, 0u)) ? old : kNone;
})

// Closes a stored file that was opened with content_file_open: others may change or delete it again.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 how: 1: waits until it is closed, 0: it is closed as work for later
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822847D0, content_file_let_go, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, how = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Without the user there is nothing to do
    const uint32_t isLive = Call(ctx, base, allocation_is_live, catalogue);
    if (!True(isLive))
        return isLive;
    TakeCatalogues(ctx, base);
    if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file); entry != 0)
        Call(ctx, base, content_entry_close, entry, how);
    return ReleaseCatalogues(ctx, base);
})

// Gives the kind of a stored file: a level, rules, a film ...
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//   Out: r3 = the kind, or kNone
H3_REPLACE_INT(82284858, content_file_get_kind, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const HeldCatalogues held(ctx, base);
    // A file that isn't there has no kind
    const uint32_t entry = FindEntry(ctx, base, catalogue, file);
    return entry != 0 ? Load32(entry + stored_file::kKind) : kNone;
})

// Gives the name of a stored file.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 name: gets the name
//        r6 size: how many letters fit
//   Out: r3 = 1 if it has a name, else 0
H3_REPLACE_INT(822848E0, content_file_get_name, {
    constexpr uint32_t kName = 24;
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, name = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    TakeCatalogues(ctx, base);
    bool hasName = false;
    if (True(Call(ctx, base, allocation_is_live, catalogue)))
        if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file); entry != 0)
        {
            // Without a file, or without a name, the text stays empty
            Store16(name, 0);
            if (stored_file::IsUsed(entry))
            {
                // (Here the lock is taken for the second time. The same thread may do that)
                TakeCatalogues(ctx, base);
                Call(ctx, base, ustrncpy, name, entry + kName, size);
                ReleaseCatalogues(ctx, base);
            }
            hasName = Load16(name) != 0;
        }
    ReleaseCatalogues(ctx, base);
    return hasName;
})

// Says whether a stored file is known to be broken. One that isn't there counts as broken.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82284A10, content_file_is_broken, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const HeldCatalogues held(ctx, base);
    const uint32_t entry = FindEntry(ctx, base, catalogue, file);
    // The mark is set when the reading of its head has failed
    return entry == 0 || (stored_file::MarksOf(entry) & stored_file::kIsBroken) != 0 ? 1 : 0;
})

// Says whether a stored file is new: made by the game since it has read the catalogue, not found on the storage. For one that isn't there the
// answer is yes, too.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82284AA0, content_file_is_new, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const HeldCatalogues held(ctx, base);
    const uint32_t entry = FindEntry(ctx, base, catalogue, file);
    return entry == 0 ? 1 : stored_file::MarksOf(entry) >> stored_file::kIsNewBit & 1;
})

// Gives the head of a stored file (248 bytes): its title, a text about it, who has made it. Checks whether it makes sense.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 description: gets the head
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(82284B30, content_file_get_description, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const HeldCatalogues held(ctx, base);
    const uint32_t entry = FindEntry(ctx, base, catalogue, file);
    // The head could be read, but is what stands in it possible?
    return entry != 0 && True(Call(ctx, base, content_entry_read_head, entry, description))
        && True(Call(ctx, base, film_head_is_in_order, description)) ? 1 : 0;
})

// Gives a stored file a new head (248 bytes) in the catalogue. The file itself isn't written here.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 description: the new head
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(82284BF0, content_file_set_description, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHeadSize = 248;
    // A head that makes no sense isn't taken
    if (!True(Call(ctx, base, film_head_is_in_order, description)))
        return 0;
    const HeldCatalogues held(ctx, base);
    const uint32_t entry = FindEntry(ctx, base, catalogue, file);
    if (entry == 0)
        return 0;
    const uint32_t head = entry + stored_file::kHead;
    Call(ctx, base, memory_copy, head, description, kHeadSize);
    // Note that it was checked, with the result
    Call(ctx, base, atomic_set_bit, entry + stored_file::kMarks, stored_file::kIsCheckedBit, Call(ctx, base, film_head_is_in_order, head));
    return 1;
})
