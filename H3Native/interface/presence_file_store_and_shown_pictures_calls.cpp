// What this console tells the internet about its players (what they do now, their files), a store of files that were loaded before, and the
// hand-over of the drawing between two threads.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "types/network_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(82141D58, code_read_and_compare);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821ED870, file_write_whole_begin);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823B11C0, session_get_map_choice);
H3_GAME_FUNCTION(823B1970, session_get_difficulty);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(824025A8, users_get_names_and_numbers);
H3_GAME_FUNCTION(82405E80, presence_describe_lobby);
H3_GAME_FUNCTION(82445178, event_report_send_local);
H3_GAME_FUNCTION(82445278, event_report_send_remote);
H3_GAME_FUNCTION(82448B28, screen_note_picture);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8259F5C0, SetEvent);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(825A0070, XUserSetContextEx);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A8078, D3DDevice_AcquireThreadOwnership);
H3_GAME_FUNCTION(825A80B8, D3DDevice_ReleaseThreadOwnership);
H3_GAME_FUNCTION(825A81E8, D3DDevice_UnsetAll);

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

    namespace atomics = cseries::atomics;

    // Another thread writes this memory: what is read after this was written before it
    uint32_t LoadShared(uint32_t address)
    {
        const uint32_t value = Load32(address);
        atomics::Barrier();
        return value;
    }
    uint64_t LoadShared64(uint32_t address)
    {
        const uint64_t value = Load64(address);
        atomics::Barrier();
        return value;
    }
    // Changes 8 bytes so that no other thread can come in between
    void Exchange64(uint8_t* base, uint32_t address, uint64_t value)
    {
        __atomic_exchange_n(reinterpret_cast<uint64_t*>(base + address), __builtin_bswap64(value), __ATOMIC_SEQ_CST);
    }
    void AddOne64(uint8_t* base, uint32_t address)
    {
        uint64_t* const place = reinterpret_cast<uint64_t*>(base + address);
        uint64_t found = __atomic_load_n(place, __ATOMIC_SEQ_CST);
        while (!__atomic_compare_exchange_n(place, &found, __builtin_bswap64(__builtin_bswap64(found) + 1), false, __ATOMIC_SEQ_CST,
            __ATOMIC_SEQ_CST))
        {
        }
    }

    // Copies a name of at most 16 letters of 2 bytes, up to its end
    void CopyName(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    }

    // Where each of the four players at this console is described for the internet (24 bytes)
    //   {+0 the lobby, +4 how the match is found, +8 the map, +12 the game type, +16 the film's, +20 what they do}
    constexpr uint32_t kWho = 4, kPlaceSize = 24;
    uint32_t Presence(uint32_t all, uint32_t player) { return all + kWho + player * kPlaceSize; }

    // Which map is played now, and its number for the internet
    uint32_t MapNumber(PPCContext& ctx, uint8_t* base, uint32_t map, uint32_t info)
    {
        if ((map & 0xFFFF) == 0xFFFF || !True(Call(ctx, base, session_find_game_list, map, info)))
            return 0;
        return Load8(info + 72);
    }
}

// Sends what has changed in the files of the four players at this console, and in up to 64 more entries, to the place where they are kept.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824026A8, player_files_send_changed, {
    // {+4 bits for all, +16 four files: 4056 bytes each {+0 bit 1: in use, +8 id, +16 name, +56 bits, +60 what was sent},
    // +16240 64 entries: 72 bytes each {+0 in use, +8 and +16 ids, +24 name, +56 for whom, +64 bits, +68 was sent}}
    constexpr uint32_t kFileSize = 4056, kEntries = kUserFiles + 16240, kEntrySize = 72;
    GuestFrame frame(ctx, base, 320);
    const uint32_t bytesAt = frame.Address(0), message = frame.Address(16), packed = frame.Address(80);
    // {+0, +8 ids, +16 name, +48 bits}
    const auto Prepare = [&] {
        Store32(bytesAt, 0);
        for (uint32_t i = 0; i < 56; i += 4)
            Store32(message + i, 0);
        Call(ctx, base, users_get_names_and_numbers, packed, 4u, bytesAt);
    };
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t file = kUserFiles + 16 + i * kFileSize;
        if ((Load8(file) & 1) == 0)
            continue;
        const uint32_t bits = Load32(file + 56) | Load32(kUserFiles + 4);
        if (bits == Load32(file + 60))
            continue;
        Prepare();
        Store32(message + 48, bits);
        Store32(message, i);
        CopyName(message + 16, file + 16);
        Store16(message + 46, 0);
        Copy(message + 8, file + 8, 8);
        if (True(Call(ctx, base, event_report_send_local, message, packed, Load32(bytesAt))))
            Store32(file + 60, bits);
    }
    for (uint32_t i = 0; i < 64; ++i)
    {
        const uint32_t entry = kEntries + i * kEntrySize;
        if (Load8(entry) == 0 || Load8(entry + 68) != 0)
            continue;
        Prepare();
        Store32(message + 48, Load32(entry + 64));
        CopyName(message + 16, entry + 24);
        Store16(message + 46, 0);
        Copy(message + 8, entry + 8, 8);
        Copy(message, entry + 16, 8);
        Store8(entry + 68, Call(ctx, base, event_report_send_remote, Whole{ Load64(entry + 56) }, message, packed, Load32(bytesAt)));
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Looks after the web cache, the files from the internet that are kept on the disk: writes the list of them, and notes which work has ended.
//   In:  r3 {.., +12 128 files: 180 bytes each {+0 what it does, +8 its request, +12 it worked, +16 it ended, +28 .., +32 148 bytes about
//        it}, +23052 1: write the list, +23053 the list, +42000 its size, +42004 the request, +42008 it ended, +42012}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82404948, file_store_update, {
    enum : uint32_t { kEmpty = 0, kThere = 1, kIsRead = 2, kIsWritten = 3, kIsDeleted = 4 };
    constexpr uint32_t kFiles = 128, kFileSize = 180, kNoteSize = 148, kLock = 50, kLockCount = 0x8294A204, kFileName = 0x82046D7C;
    const uint32_t store = ctx.r3.u32, list = store + 23053, request = store + 42004;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, lock_take, kLock);
    // The list is being written: has that ended?
    if (Load32(request) != kNone)
    {
        if (LoadShared(request + 4) != 0)
            Store32(request, kNone);
    }
    else if (Load8(store + 23052) != 0)
    {
        uint32_t end = list + 4;
        Store32(list, 0);
        for (uint32_t i = 0; i < kFiles; ++i)
        {
            const uint32_t file = store + 12 + i * kFileSize;
            if (Load32(file) != kThere && Load32(file) != kIsWritten)
                continue;
            Store32(list, Load32(list) + 1);
            Call(ctx, base, memory_copy, end, file + 32, kNoteSize);
            end += kNoteSize;
        }
        // Everything together goes to the hard disk in the background
        Store32(store + 42000, end - list);
        Store32(request, Call(ctx, base, file_write_whole_begin, kFileName, list, end - list, 1u, 9u, 5u, request + 8, request + 4));
        Store8(store + 23052, 0);
    }
    for (uint32_t i = 0; i < kFiles; ++i)
    {
        const uint32_t file = store + 12 + i * kFileSize, state = Load32(file);
        // Which files are done?
        if ((state != kIsRead && state != kIsWritten && state != kIsDeleted) || LoadShared(file + 16) == 0)
            continue;
        uint32_t next = kEmpty;
        if (state == kIsRead)
        {
            // Is what was read still what came from the internet? Its check number tells
            if (LoadShared(file + 12) != 0 &&
                True(Call(ctx, base, code_read_and_compare, Load32(file + 28), Load32(file + 132), 1u, file + 112, 0u)))
                next = kThere;
            Store32(file + 28, 0);
        }
        else if (state == kIsWritten)
            next = LoadShared(file + 12) != 0 ? uint32_t(kThere) : uint32_t(kEmpty);
        Store32(file, next);
        Store32(file + 8, kNone);
    }
    atomics::Add(base, kLockCount, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockCount + 4);
})

// Tells the internet what each player at this console does: which lobby, which map, which game type. At most once in a second.
//   In:  r3 {+0 when it was told, +4 what each does: 24 bytes each, +100 the same, as it was told last}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82405AA8, presence_update, {
    constexpr uint32_t kUserSize = 2512, kControllerSize = 392;
    constexpr uint32_t kNames = 0x8273A7AC, kNumbers = 6, kSecond = 1000;
    enum : uint32_t { kInMenu = 0, kInLobby = 1, kPlays = 2, kPlaysUnknown = 10, kIsAway = 11 };
    const uint32_t all = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);

    // Is there a session that isn't just being left?
    const bool hasNetwork = Load8(kLifeCycle) != 0;
    bool inSession = false;
    if (hasNetwork)
        if (const uint32_t session = Load32(kLifeCycle + 88); Load32(session + 0x679F8) != 0)
            inSession = session != 0 && !True(Call(ctx, base, session_is_leaving, session));
    // Without a session: in the menus
    if (!inSession)
    {
        for (uint32_t i = 0; i < 4; ++i)
            Store32(Presence(all, i) + 20, kInMenu);
    }
    else
    {
        const uint32_t does = hasNetwork ? Load32(kLifeCycle + life_cycle::kState) : 0;
        switch (does)
        {
        case life_cycle::kPreGame:
        {
            const uint32_t lobby = Call(ctx, base, network_session_get_mode);
            for (uint32_t i = 0; i < 4; ++i)
            {
                if (lobby <= 4)
                    Store32(Presence(all, i), lobby);
                Store32(Presence(all, i) + 20, kInLobby);
            }
            break;
        }
        case 2: case 3: case 4: case 15: case 16: Call(ctx, base, presence_describe_lobby, all); break;
        case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 17:
        {
            const uint32_t map = Call(ctx, base, session_get_game_list_number);
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t number = MapNumber(ctx, base, map, frame.Address(0));
                if (number != 0)
                    Store32(Presence(all, i) + 8, number);
                Store32(Presence(all, i) + 20, number != 0 ? uint32_t(kPlays) : uint32_t(kPlaysUnknown));
            }
            break;
        }
        default: break;
        }
    }

    // Players whose controller isn't connected are away
    const auto IsAway = [&](uint32_t player) {
        const int32_t controller = Short(kConsoleUsers + player * kUserSize + 2);
        return controller >= 0 && controller < 4 && Load32(kOwnUsers + uint32_t(controller) * kControllerSize) == 2;
    };
    for (uint32_t i = 0; i < 4; ++i)
        if (IsAway(i))
            Store32(Presence(all, i) + 20, kIsAway);

    // Not again within a second
    if (Call(ctx, base, system_milliseconds) <= Load32(all) + kSecond)
        return ctx.r3.u32;
    bool told = false;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t now = Presence(all, i), before = now + 96;
        const uint32_t isOnline = Call(ctx, base, local_user_is_online, kConsoleUsers + i * kUserSize);
        if (!True(isOnline) && !(True(Call(ctx, base, console_is_online)) && IsAway(i)))
        {
            // Nobody there: everything is to be told again later
            for (uint32_t k = 0; k < kNumbers; ++k)
                Store32(before + k * 4, kNone);
            continue;
        }
        for (uint32_t k = 0; k < kNumbers; ++k)
        {
            const uint32_t value = Load32(now + k * 4);
            if (value == Load32(before + k * 4) || value == kNone)
                continue;
            Call(ctx, base, XUserSetContextEx, i, Load32(kNames + k * 4), value, 0u);
            told = true;
            Store32(before + k * 4, Load32(now + k * 4));
        }
    }
    if (told)
        Store32(all, Call(ctx, base, system_milliseconds));
    return ctx.r3.u32;  // whatever the last function left
})

// Finds out what the players at this console do in a lobby, for the function before this one.
//   In:  r3 as there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82405E80, presence_describe_lobby, {
    enum : uint32_t { kMatchmaking = 0, kCampaign = 1, kCustomGames = 2, kForge = 3, kTheater = 4 };  // which lobby
    enum : uint32_t
    {
        kSearchesAlone = 3, kSearchesInParty = 4, kInCampaign = 5, kInCustomGame = 6, kInForge = 7, kInTheater = 8, kCampaignUnknown = 9
    };
    constexpr uint32_t kMostTypes = 10;
    const uint32_t all = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1168);
    const uint32_t countAt = frame.Address(16), info = frame.Address(32), mapInfo = frame.Address(160);
    const uint32_t lobby = Call(ctx, base, network_session_get_mode);
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t player = Presence(all, i), does = player + 20;
        // What it is depends on the kind of lobby
        switch (lobby)
        {
        case kMatchmaking:
        {
            const uint32_t how = Call(ctx, base, session_get_difficulty);
            if (how > 3)
                break;
            Store32(player + 4, how);
            // How many players are there?
            Store32(frame.Address(12), 0);
            Store32(frame.Address(4), 0);
            Store32(countAt, 0);
            const bool known = True(Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, countAt));
            Store32(does, known && int32_t(Load32(countAt)) > 1 ? uint32_t(kSearchesInParty) : uint32_t(kSearchesAlone));
            break;
        }
        case kCampaign:
        {
            const uint32_t number = MapNumber(ctx, base, Call(ctx, base, session_get_game_list_number), info);
            if (number != 0)
                Store32(player + 8, number);
            Store32(does, number != 0 ? uint32_t(kInCampaign) : uint32_t(kCampaignUnknown));
            break;
        }
        case kCustomGames:
            // Which kind of match: slayer, oddball and so on
            if (const uint32_t gameType = Call(ctx, base, active_session_get_rules); gameType != 0)
            {
                const uint32_t kind = Load32(gameType);
                Store32(player + 12, kind >= 1 && kind <= kMostTypes ? kind : kNone);
                Store32(does, kInCustomGame);
            }
            break;
        case kForge:
        {
            const uint32_t campaignAt = countAt, numberAt = frame.Address(20);
            Store32(campaignAt, kNone);
            Store32(numberAt, kNone);
            Call(ctx, base, session_get_map_choice, campaignAt, numberAt, info);
            const uint32_t chosen = Load32(kScenario);
            if (Load32(campaignAt) != kNone || chosen == 0)
                break;
            if (True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(chosen + 8), mapInfo)))
            {
                Store32(does, kInForge);
                Store32(player + 16, Load32(mapInfo + 840));
            }
            break;
        }
        case kTheater: Store32(does, kInTheater); break;
        default: break;
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// A number that belongs to one kind of thing: always 1.
//   In:  nothing
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8242D380, kind_get_number_1, { return 1; })

// The same for another kind: always 6.
//   In:  nothing
//   Out: r3 = 6
// (name unconfirmed)
H3_REPLACE_INT(824311B0, kind_get_number_6, { return 6; })

// Sends all that was drawn to the graphics chip, and waits for it if that is wished.
//   In:  r3 (byte) 1: wait
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82447A68, device_finish_drawing, {
    const uint32_t waits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, textures_clear_all);
    const uint32_t result = Call(ctx, base, D3DDevice_UnsetAll, Load32(kDevice));
    return True(waits) ? Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice)) : result;
})

// The graphics chip has shown a picture (see the last function in this file). The system calls this.
//   In:  r3 {.., +4 the picture's number}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824482A0, picture_shown_callback, { return Call(ctx, base, screen_note_picture, Load32(ctx.r3.u32 + 4)); })

// This thread stops drawing, so that another one can go on with it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82448640, device_give_to_other_thread, {
    GuestFrame frame(ctx, base, 16);
    atomics::Exchange(base, kDeviceThread, kNone);
    Call(ctx, base, textures_clear_all);
    Call(ctx, base, D3DDevice_UnsetAll, Load32(kDevice));
    Call(ctx, base, device_begin_command_list, Load32(kDevice));
    Call(ctx, base, D3DDevice_ReleaseThreadOwnership, Load32(kDevice));
    return Call(ctx, base, D3DDevice_ReleaseThreadOwnership, Load32(kPictureDevice));
})

// This thread begins to draw. The one that did it before must have stopped (see the function before this one).
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824486B8, device_take_for_this_thread, {
    GuestFrame frame(ctx, base, 16);
    atomics::Exchange(base, kDeviceThread, TlsSlot(ctx, tls::kThreadIndex));
    Call(ctx, base, D3DDevice_AcquireThreadOwnership, Load32(kDevice));
    Call(ctx, base, D3DDevice_AcquireThreadOwnership, Load32(kPictureDevice));
    return Call(ctx, base, device_begin_command_list, Load32(kDevice));
})

// Notes that a new picture is on the screen: wakes those who wait for it, gives the notes about older pictures back, and writes down
// for how many refreshes of the screen each picture was shown.
//   In:  r3 the picture's number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82448B28, screen_note_picture, {
    // {+0 refreshes of the screen (8 bytes), +8 at the last new picture, +16 how long that one was shown, +20 the last picture, +24
    // where to write next, +28 how long the last 15 were shown}
    constexpr uint32_t kLast = 15, kEventA = 0x8294A370;
    // Lists of notes (96 bytes each {+0 next, .., +64 when it was shown, +72, +88}): free ones to copy to, copies, three more
    constexpr uint32_t kCopies = kFrameTimes + 4416, kFree = kFrameTimes + 4424, kOld = kFrameTimes + 4832, kNew = kFrameTimes + 4840;
    constexpr uint32_t kShown = kFrameTimes + 4848;
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    atomics::Barrier();
    const uint32_t last = atomics::Exchange(base, kScreenPictures + 20, picture);
    atomics::Barrier();
    AddOne64(base, kScreenPictures);
    Call(ctx, base, SetEvent, Load32(kEventA));
    Call(ctx, base, SetEvent, Load32(kPictureEvent));
    if (picture == last)
        return ctx.r3.u32;
    const uint32_t now = uint32_t(LoadShared64(kScreenPictures)), before = uint32_t(LoadShared64(kScreenPictures + 8));
    const int32_t refreshes = int32_t(now - before);
    Exchange64(base, kScreenPictures + 8, LoadShared64(kScreenPictures));

    uint32_t note = Call(ctx, base, __imp__InterlockedFlushSList, kOld);
    atomics::Barrier();
    if (note == 0)
    {
        note = Call(ctx, base, __imp__InterlockedFlushSList, kNew);
        atomics::Barrier();
    }
    if (note != 0)
    {
        // The whole list came, the newest first: turn it around, and keep the oldest
        uint32_t oldest = 0;
        while (note != 0)
        {
            const uint32_t next = Load32(note);
            Store32(note, oldest);
            oldest = note;
            note = next;
        }
        for (uint32_t other = Load32(oldest); other != 0;)
        {
            const uint32_t next = LoadShared(other);
            Call(ctx, base, InterlockedPushEntrySList, kOld, other);
            other = next;
        }
        Store32(oldest, 0);
        Store64(oldest + 64, Call(ctx, base, system_milliseconds));
        const uint32_t since = uint32_t(LoadShared64(kScreenPictures)) - uint32_t(Load64(oldest + 72));
        Store64(oldest + 88, uint64_t(int64_t(int32_t(since))));
        const uint32_t copy = Call(ctx, base, __imp__InterlockedPopEntrySList, kFree);
        atomics::Barrier();
        if (copy != 0)
        {
            Copy(copy, oldest, 96);
            atomics::Barrier();
            Call(ctx, base, InterlockedPushEntrySList, kCopies, copy);
        }
        atomics::Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kShown, oldest);
    }
    if (refreshes > 0)
    {
        atomics::Barrier();
        atomics::Exchange(base, kScreenPictures + 16, uint32_t(refreshes));
        const uint32_t place = Load32(kScreenPictures + 24);
        Store32(kScreenPictures + 28 + place * 4, uint32_t(refreshes));
        Store32(kScreenPictures + 24, uint32_t(int32_t(Load32(kScreenPictures + 24) + 1) % int32_t(kLast)));
    }
    return ctx.r3.u32;  // whatever the last function left
})
