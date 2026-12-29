// Small jobs that the game keeps going beside the match: saving settings, files from the internet, and the lists of who plays on which console.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>
#include <atomic>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

// H3Recomp/hooks/random_seed.cpp: the network code has a seed of its own when a saved film is compared
void NetworkRandomSeedBase(PPCRegister& reg);

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82096650, file_queue_update);
H3_GAME_FUNCTION(820968C8, local_user_ids_update);
H3_GAME_FUNCTION(82119DE8, bit_set_lowest);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822281D0, stored_work_is_running);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B70E8, transfers_dispose);
H3_GAME_FUNCTION(823B75F0, local_users_are_all_ready);
H3_GAME_FUNCTION(823B7AA0, file_transfer_show_result);
H3_GAME_FUNCTION(823B7B30, transfers_begin_reading_queue);
H3_GAME_FUNCTION(823B7C30, transfers_begin_next);
H3_GAME_FUNCTION(823BB120, file_share_begin_reading_queue);
H3_GAME_FUNCTION(823C2628, voice_remove);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823DCC78, measurements_get_typical);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826BD210, XOnlineGetNatType);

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
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kMembers = 16;  // most consoles or players in a session

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    // Is a bit on in a set of several words?
    bool InSet(uint32_t set, uint32_t which) { return Bit(Load32(set + uint32_t(int32_t(which) >> 5) * 4), which & 31); }

    // Is a job still waiting or at work?
    //   job {+0 its functions, .., +6 how far it is (2 bytes), +8 its own numbers}
    bool IsBusy(uint32_t job)
    {
        const int32_t state = Short(job + 6);
        return state >= 1 && state <= 3;
    }

    // The memory is also written by another thread: what is read after this was written before it
    uint32_t LoadShared(uint32_t address)
    {
        const uint32_t value = Load32(address);
        std::atomic_thread_fence(std::memory_order_acquire);  // the original's lwsync
        return value;
    }
}

// Begins to save the settings of a player when they have changed: once for the settings of the console, once for those of the
// player. While a menu is open it waits for some time.
//   In:  f1 how long the last frame took
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A5160, settings_save_changed, {
    ppc::FlushModeOff flushModeOff(ctx);
    // {+0 the two jobs, +8 which of 4 players changed (a byte each), +12 the same for the other settings (8 bytes each, a bit for each
    // setting), +44 how long to wait}
    constexpr uint32_t kFlags = kAchievementTask + 8, kSets = kAchievementTask + 12, kWait = kAchievementTask + 44;
    constexpr uint32_t kPlayers4 = 4, kSettings = 49, kBegin = 28;  // .., a job's function
    const double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    // The first player of each kind
    uint32_t first = kNone;
    uint32_t second = kNone;
    for (uint32_t i = 0; i < kPlayers4; ++i)
    {
        if (first == kNone && Load8(kFlags + i) != 0)
            first = i;
        if (second == kNone && Call(ctx, base, bit_set_lowest, kSets + i * 8, kSettings) != kNone)
            second = i;
    }
    const auto Begin = [&](uint32_t jobAt) {
        const uint32_t job = Load32(jobAt);
        CallMethod(ctx, base, job, kBegin);
    };
    if (const uint32_t job = Load32(kAchievementTask); first < kPlayers4 && job != 0 && !IsBusy(job))
    {
        Begin(kAchievementTask);
        Store32(Load32(kAchievementTask) + 8, first);
        if (True(Call(ctx, base, shared_places_add, Load32(kAchievementTask))))
            Store8(kFlags + first, 0);
    }

    // The settings of the player wait: not at all while the game stands still or the guide is open, two seconds during a cinematic
    const uint32_t menu = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kStartMenu);
    uint32_t result = Call(ctx, base, game_time_paused);
    double wait = Real(kWait);
    if (!True(result) && Load8(kGuideIsOpen) == 0 && menu == 0)
    {
        const uint32_t notes = TlsSlot(ctx, tls::kCinematics);
        if (notes != 0 && Load8(notes + 5) != 0)
            wait = 2.0;
        else if (wait > 0.0)
            wait = Single(wait - seconds);
    }
    else
        wait = 0.0;
    StoreFloat(kWait, wait);

    // Nobody's settings have changed
    if (second >= kPlayers4)
        return result;
    const uint32_t job = Load32(kAchievementTask + 4);
    if (job == 0 || IsBusy(job) || wait > 0.0)
        return job;
    Begin(kAchievementTask + 4);
    const uint32_t set = kSets + second * 8, begun = Load32(kAchievementTask + 4);
    // Tell the job whose settings, and which of them
    Store32(begun + 8, second);
    Copy(begun + 12, set, 8);
    result = Call(ctx, base, shared_places_add, Load32(kAchievementTask + 4));
    // It is on its way: from now on collect changes anew
    if (True(result))
    {
        Store32(set, 0);
        Store32(set + 4, 0);
    }
    return result;
})

// Tells how well this console can be reached from the internet, as the system says it.
//   In:  nothing
//   Out: r3 = 1 open, 2 moderate, 3 strict, or 0 if it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823A72D0, network_get_nat_type, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t type = Call(ctx, base, XOnlineGetNatType);
    return type >= 1 && type <= 3 ? type : 0;
})

// Collects from all consoles of a session who is ready, and how much data each can send.
//   In:  r3 session, r4 where to put it {+0 and +2 a bit for each console: connected, and to be asked, +4 least, +8 what
//        measurements_get_typical makes of all, +12 most}
//   Out: r3 = that value, or none if no console told anything
// (name unconfirmed)
H3_REPLACE_INT(823B24D8, session_collect_bandwidth, {
    constexpr uint32_t kChannelSize = 4328, kConsoleSize = 280;
    constexpr uint32_t kUnknown = 0xFFFF;
    constexpr int32_t kLeast = 50, kMost = 2000;
    const uint32_t session = ctx.r3.u32, out = ctx.r4.u32, members = session + 32;
    const uint32_t channels = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + 100) : 0;
    GuestFrame frame(ctx, base, 240);
    const uint32_t numbers = frame.Address(32);
    // +19060 is this console's own place, +250 which others it knows
    const uint32_t knownToMe = Load16(members + Load32(members + 19060) * kConsoleSize + 250);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(out + i, 0);
    uint32_t console = Call(ctx, base, bit_vector16_first_set, members);
    if (console == kNone)
        return console;
    int32_t least = 0x7FFFFFFF;
    int32_t most = int32_t(0x80000000);
    uint32_t count = 0;
    while (console != kNone)
    {
        bool isConnected = false;
        bool asks = false;
        if (console == Load32(members + 19060))
            isConnected = asks = true;  // this console itself
        else if (InSet(session + 68, console))
        {
            if (const uint32_t which = Load32(session + (console + 1592) * 12); which != kNone)
            {
                const uint32_t channel = channels + which * kChannelSize, state = Load32(channel + 2728);
                // (The names of these states aren't known; 7 seems to be the last one before a connection is complete)
                if ((state >= 7 && state <= 9) || state == 1)
                {
                    asks = true;
                    // While a match runs, everybody counts who isn't just being connected
                    const auto Runs = [&] { return True(Call(ctx, base, session_is_host, session)); };
                    isConnected = (!Runs() && state == 7) || (Runs() && state != 1);
                }
                const uint32_t told = channel + 56, bits = Load8(told + 2680);
                // Has it told how much it can send? Numbers beyond all reason are brought back
                if (Bit(bits, 3) && Bit(bits, 4))
                {
                    const uint32_t bandwidth = Load32(told + 2792 + 12);
                    if (bandwidth != kUnknown)
                    {
                        const int32_t value = std::clamp(int32_t(bandwidth), kLeast, kMost);
                        Store32(numbers + count * 4, uint32_t(value));
                        ++count;
                        most = std::max(most, value);
                        least = std::min(least, value);
                    }
                }
            }
        }
        const uint32_t bit = ShiftBit(console);
        // Note it down
        if (isConnected)
            Store16(out, Load16(out) | bit);
        if (asks || (bit & knownToMe) != 0)
            Store16(out + 2, Load16(out + 2) | bit);
        console = Call(ctx, base, bit_vector16_next_set, members, console);
    }
    if (count == 0)
        return console;
    Store32(out + 4, uint32_t(least));
    Store32(out + 12, uint32_t(most));
    const uint32_t result = Call(ctx, base, measurements_get_typical, count, numbers);
    Store32(out + 8, result);
    return result;
})

// Looks after a file that the game loads from the internet (messages for the players): asks for it again after a while, takes it
// when it has arrived, and does the same for a second file.
//   In:  r3 {+0 is it in use, +4 what it does, +8 begin again, +9, +10 what went wrong, +20 when to ask, +24 .., +10592 the request {-1
//        when there is none, +4 has it ended, +8 is there an answer, +12 went it wrong}, +10612 another one, +16016 the second file, +21140
//        how often, +21144 something changed, +25320 the text}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823B71F8, online_file_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kWaits = 0, kAsks = 1, kLoads = 2, kChecks = 3, kReads = 4, kReadsMore = 5 };
    constexpr uint32_t kSeedBase = 0x827E0000, kSeedOffset = 13896, kMainMenu = 3, kTextSize = 5136;
    const uint32_t file = ctx.r3.u32, request = file + 10592, text = file + 25320;
    GuestFrame frame(ctx, base, 80);
    const uint32_t changedAt = frame.Address(0);
    const auto BeginAgain = [&] { Store8(file + 8, 1); };
    const auto NoteChange = [&] { Store8(file + 21144, 1); };
    // Has the request ended? Then it is forgotten
    const auto Ended = [&] {
        if (LoadShared(request + 4) == 0)
            return false;
        Store32(request, kNone);
        return true;
    };
    const auto Answered = [&] { return LoadShared(request + 8) != 0; };
    const auto WentWrong = [&] { return LoadShared(request + 12) != 0; };
    const auto Give = [&](uint32_t what, uint32_t from) { Call(ctx, base, file_transfer_show_result, file, what); };

    // The first file: only in the main menu, and when all players here are signed in
    if (Load8(file) != 0 && True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu &&
        True(Call(ctx, base, local_users_are_all_ready)))
    {
        const uint32_t state = Load32(file + 4);
        if (state == kWaits)
        {
            const int32_t now = int32_t(Call(ctx, base, system_milliseconds));
            if (Load8(file + 8) != 0)
            {
                // Begin from the start, with an empty text
                Call(ctx, base, memory_fill, text, 0u, kTextSize);
                Call(ctx, base, transfers_begin_reading_queue, file);
                Store8(file + 9, 0);
                Store8(file + 8, 0);
                // Ask in half a minute to a minute, not all consoles at the same time
                PPCRegister seedBase;
                seedBase.u64 = kSeedBase;
                NetworkRandomSeedBase(seedBase);  // the network can have a seed of its own
                const double random = Single(double(NextRandom(seedBase.u32 + kSeedOffset) >> 16) * Real(kRandomToUnit));
                const double part = Single(random * 1.5 + Real(kHalf));
                Store32(file + 20, ToWhole(Single(part * 30000.0 + Single(double(now)))));
            }
            else if (now >= int32_t(Load32(file + 20)))
            {
                BeginAgain();
                NoteChange();
            }
        }
        else if (state == kAsks)
        {
            if (Ended())
            {
                if (Answered())
                    // There is an answer: load what it names
                    Call(ctx, base, transfers_begin_next, file);
                else
                {
                    if (!WentWrong())
                        Give(0, 0);
                    Store32(file + 4, kWaits);
                }
            }
        }
        else if (state == kChecks || state == kReads)
        {
            if (Ended())
            {
                Store32(file + 4, kWaits);
                if (Answered())
                {
                    Store8(file + 10, 0);
                    BeginAgain();
                    if (state == kChecks)
                        Store32(file + 21140, Load32(file + 21140) + 1);
                    NoteChange();
                }
                else
                {
                    if (!WentWrong())
                        Give(Load8(file + 10608), text);
                    Store8(file + 8, 0);
                    Store32(file + 21140, Load32(file + 21140) + 1);
                    NoteChange();
                }
            }
        }
        else if (state == kLoads || state == kReadsMore)
        {
            if (LoadShared(request + 4) != 0)
            {
                BeginAgain();
                NoteChange();
                Store32(request, kNone);
                Store32(file + 4, kWaits);
                if (!Answered() && !WentWrong())
                    Give(Load8(file + 10608), text);
            }
        }
    }

    // If somebody signed in or out, everything is asked again
    Store8(changedAt, 0);
    uint32_t result = Call(ctx, base, file_queue_update, file + 10632, changedAt);
    bool changed = Load8(changedAt) != 0;
    if (!changed)
    {
        result = Call(ctx, base, local_user_ids_update, file + 15976);
        changed = True(result);
    }
    if (changed)
    {
        BeginAgain();
        NoteChange();
    }

    // The second file {.., +5124 how often, +5128 begin, +5132 1: a request runs, +5136 the request, +5152 who plays here}
    const uint32_t other = file + 16016;
    if (const uint32_t state = Load32(other + 5132); state == 0)
    {
        if (Load8(other + 5128) == 0)
        {
            result = Call(ctx, base, local_user_ids_update, other + 5152);
            Store8(other + 5128, result);
        }
        if (Load8(other + 5128) != 0)
        {
            result = Call(ctx, base, file_share_begin_reading_queue, other);
            Store8(other + 5128, 0);
            Store32(other + 5132, 1);
        }
    }
    else if (state == 1 && LoadShared(other + 5140) != 0)
    {
        Store32(other + 5136, kNone);
        Store32(other + 5132, 0);
        if (LoadShared(other + 5144) == 0)
            Store8(other + 5128, 1);
    }

    // A third request finds out whether there is anything to load at all
    const uint32_t question = file + 10612;
    if (Load32(question) != kNone && LoadShared(question + 4) != 0)
    {
        // It isn't in use yet
        if (Load8(file) == 0)
        {
            BeginAgain();
            NoteChange();
        }
        else
        {
            result = Call(ctx, base, transfers_dispose, file);
            if (Load32(file + 24) != 0 && Load8(file) == 0)
            {
                Store8(file, 1);
                BeginAgain();
                Store8(other + 5128, 1);
                Store32(other + 5124, Load32(other + 5124) + 1);
            }
        }
        Store32(question, kNone);
    }
    return result;
})

// Are all players at this console who are signed in ready for the internet? At least one must be.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B75F0, local_users_are_all_ready, {
    constexpr uint32_t kUserSize = 2512, kProfileSize = 672;
    bool any = false;
    bool all = true;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t profile = kStoredFiles + i * kProfileSize;
        // Those who don't play over the internet don't count
        if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + i * kUserSize))
            || !True(Call(ctx, base, allocation_is_live, profile))) continue;
        any = true;
        // Ready: signed in for the internet, and nothing is still being read or written for this player
        const bool isReady = True(Call(ctx, base, allocation_is_live, profile)) && Bit(Load32(profile + 664), 1)
            && !True(Call(ctx, base, stored_work_is_running, profile));
        all = all && isReady;
    }
    return any && all ? 1 : 0;
})

// Adds consoles that have come into the session to a table that the rest of the game reads:
// {.., +24 which console this is, .., +164 the consoles: 36 bytes each {+0 address (8 bytes), +8 number, +12 which one, +16 which player at
// it, +28 bits: 1 in use, 2 it is this console, 4 (seems to be: it has a voice)}, .., +740 the players at this console: 20 bytes each {+0 which
// console, .., +16 in use}, .., +953 is there one}
//   In:  r3 session, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823C1D08, network_users_add_new, {
    constexpr uint32_t kLocal = kVoices + 740;
    const uint32_t session = ctx.r3.u32;
    for (uint32_t i = 0; i < kMembers; ++i)
    {
        const uint32_t entry = kVoices + 164 + i * 36, flags = entry + 28, member = session + 4540 + i * 312;
        // Only who is in the session and isn't in the table yet
        if (session == 0 || !InSet(session + 4524, i) || Bit(Load8(flags), 0))
            continue;
        const bool isHere = Load32(member) == Load32(kVoices + 24);
        if (isHere)
        {
            // One at this console: only if its place is free
            const uint32_t player = Load32(member + 16);
            if (player == kNone || Bit(Load8(kLocal + player * 20 + 16), 0))
                continue;
        }
        Store8(flags, Load8(flags) | 1u);
        Store32(entry + 8, Load32(member + 252));
        Copy(entry, member - 8, 8);
        Store32(entry + 12, Load32(member));
        // Others need no more; for a player here both tables point at each other
        if (!isHere)
            continue;
        Store8(flags, Load8(flags) | 2u);
        const uint32_t local = kLocal + Load32(member + 16) * 20;
        Store8(local + 16, Load8(local + 16) | 1u);
        Store32(local, i);
        Store32(entry + 16, Load32(member + 16));
    }
    return session;
})

// Takes those out of the same table that have left the session or changed. If any did, the notes about all players begin anew.
//   In:  r3 session, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C1E88, network_users_remove_gone, {
    constexpr uint32_t kLocal = kVoices + 740, kNoteSize = 432;
    const uint32_t session = ctx.r3.u32;
    uint32_t result = session;
    bool changed = false;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; i < kMembers; ++i)
    {
        const uint32_t entry = kVoices + 164 + i * 36, flags = entry + 28, member = session + 4540 + i * 312;
        // In the table, but not in the session any more, or somebody else is in that place
        bool isGone = Bit(Load8(flags), 0);
        if (isGone && session != 0 && InSet(session + 4524, i))
        {
            const bool isSame = Load32(entry) == Load32(member - 8) && Load32(entry + 4) == Load32(member - 4);
            isGone = !isSame || Load32(entry + 12) != Load32(member);
        }
        if (!isGone)
            continue;
        // Its voice isn't needed any more
        if (Bit(Load8(flags), 2) && !Bit(Load8(flags), 1))
            result = Call(ctx, base, voice_remove, i);
        // One of this console: free the place there, too
        if (Bit(Load8(flags), 1))
        {
            const uint32_t player = Load8(kVoices + 953) != 0 ? Load32(entry + 16) : kNone, local = kLocal + player * 20;
            for (uint32_t k = 0; k < 20; k += 4)
                Store32(local + k, 0);
            Store32(local, kNone);
        }
        // Empty the entry
        for (uint32_t k = 0; k < 36; k += 4)
            Store32(entry + k, 0);
        Store32(entry + 16, kNone);
        Store32(entry + 8, kNone);
        Store32(entry + 12, kNone);
        changed = true;
    }
    // The notes about voices belong to places, and these have changed
    if (changed && Load8(kVoicePacketsAreReady) != 0)
        for (uint32_t i = 0; i < kMembers; ++i)
        {
            const uint32_t note = kVoicePacketsAreReady + 8 + i * kNoteSize;
            Store32(note, 0);
            Store16(note + 4, 0);
            Call(ctx, base, memory_fill, note + 12, 0u, 288u);
            result = Call(ctx, base, memory_fill, note + 300, 0u, 128u);
        }
    return result;
})

// Marks the jobs that have ended, so that their places can be used again: one place of its own, and 16 others.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823C6D68, jobs_mark_finished, {
    enum : uint32_t { kRuns = 1, kFinished = 2 };
    const auto Look = [](uint32_t place, uint32_t jobAt) {
        // It ran, and its job does nothing any more
        if (Load32(place) == kRuns && !IsBusy(Load32(jobAt)))
            Store32(place, kFinished);
    };
    Look(kStatisticsWork, kStatisticsJobs);
    for (uint32_t i = 0; i < 16; ++i)
        Look(kStatisticsWorkPlaces + i * 8, kStatisticsJobs + 4 + i * 4);
    return ctx.r3.u32;
})
