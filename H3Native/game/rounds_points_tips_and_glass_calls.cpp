// Functions for the rounds of a multiplayer game, points in the campaign, the cameras at the beginning of a level, tips for new players,
// breaking glass, and effects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <cstring>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(8212A4A0, camera_set_director);
H3_GAME_FUNCTION(821F3BF8, level_copy_open_files);
H3_GAME_FUNCTION(821F5530, level_copy_read_header);
H3_GAME_FUNCTION(821F55F0, map_shared_files_match);
H3_GAME_FUNCTION(821F5970, map_copy_close);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821F6488, sound_samples_get_milliseconds);
H3_GAME_FUNCTION(821F7410, user_next_active_get);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(822008F0, player_controller_claim);
H3_GAME_FUNCTION(82201398, cameras_set_free);
H3_GAME_FUNCTION(82206560, round_begin);
H3_GAME_FUNCTION(822192B0, campaign_scoring_add_points);
H3_GAME_FUNCTION(82223C78, mask_merge_256);
H3_GAME_FUNCTION(82224338, user_both_bits_set);
H3_GAME_FUNCTION(8222A230, glass_piece_collect_surfaces);
H3_GAME_FUNCTION(8222A6B0, glass_mark_surfaces_that_hang_together);
H3_GAME_FUNCTION(8222AA38, glass_break_connected);
H3_GAME_FUNCTION(8222CC80, structure_bsp_get_instance_geometry);
H3_GAME_FUNCTION(82234120, record_112_set);
H3_GAME_FUNCTION(82250160, game_get_rules);
H3_GAME_FUNCTION(8229ACB8, points_share_everything);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace atomics = h3::native::cseries::atomics;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kPlayerSize = 880;
    constexpr uint32_t kLockOfFiles = 24;        // one of the game's locks

    // slot 100: the present round of a multiplayer game
    constexpr uint32_t kRoundWished = 0x13D3C, kRoundEnds = 0x13D38;
    constexpr uint32_t kRoundState = 0xE108, kRoundNumber = 0xE10A, kRoundBegan = 0xE10C;
    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Opens a level's file, and checks that it fits the files that it shares with other levels.
//   In:  r3 which of the records for such files {.., +8 the head of the file, .., +36 the path}
//        r4 the level's name
//   Out: r3 = 1, or 0 when it can't be used
// (name unconfirmed)
H3_REPLACE_INT(821F35F8, map_file_open, {
    constexpr uint32_t kFileSize = 12304, kPathSize = 256;
    const uint32_t which = ctx.r3.u32, name = ctx.r4.u32, file = kLevelCopies + which * kFileSize;
    GuestFrame frame(ctx, base, 336);
    const uint32_t wrong = frame.Address(0), path = frame.Address(16);
    // (Both times aren't used; they were for measuring)
    Call(ctx, base, system_milliseconds);
    Store8(path, 0);
    Call(ctx, base, map_name_make_path, name, path);
    // Each step is only done if the one before has worked
    const bool fits = True(Call(ctx, base, level_copy_open_files, file, path)) && True(Call(ctx, base, level_copy_read_header, which))
        && True(Call(ctx, base, map_shared_files_match, file + 8, wrong));
    if (!fits)
    {
        Call(ctx, base, map_copy_close, which);
        return 0;
    }
    // Keep the path
    Call(ctx, base, csstrncpy, file + 36, path, kPathSize);
    Store8(file + 36 + kPathSize - 1, 0);
    Call(ctx, base, system_milliseconds);
    return 1;
})

// Works out how long one recording of a sound takes to play, at the lowest pitch that can be chosen for it.
//   In:  r3 the sound's tag; r4 which of its pitch ranges; r5 which recording of that
//   Out: f1 = how many thousandths of a second
// (name unconfirmed)
H3_REPLACE_FLOAT(821F6600, sound_permutation_get_milliseconds, {
    // Where the common data of all sounds is {.., +52 numbers for each pitch range, 14 bytes: {its natural pitch, ..}, +64 pitch ranges, 12
    // bytes: {.., +2 (short) which numbers, .., +8 the first recording}, .., +76 recordings, 16 bytes: {.., +4 how many samples, ..}, ..}
    constexpr uint32_t kCents = 0x82058804;  // -0.0005776227 (-ln 2 / 1200): makes a power of e from a pitch in hundredths of a semitone
    const uint32_t definition = TagOf(ctx.r3.u32), recording = ctx.r5.u32, sounds = Load32(kSoundTags);
    const uint32_t range = Load32(sounds + 64) + (uint32_t(Short(definition + 6)) + ctx.r4.u32) * 12;
    GuestFrame frame(ctx, base, 48);
    const int32_t first = int32_t(Load32(range + 8) << 12) >> 12;  // the lowest 20 bits, with a sign
    Call(ctx, base, sound_samples_get_milliseconds, definition, range, Load32(Load32(sounds + 76) + (uint32_t(first) + recording) * 16 + 4));
    // The function above has multiplied by the natural pitch, which is taken out here again
    const double withPitch = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t naturalPitch = Short(Load32(Load32(kSoundTags) + 52) + uint32_t(Short(range + 2)) * 14);
    ctx.f1.f64 = Single(double(naturalPitch) * Real(kCents));
    Call(ctx, base, game_exp);
    return Single(Single(ctx.f1.f64) * withPitch);
})

// Begins to play a sound whose place is asked for anew while it plays, because what it belongs to can move.
//   In:  r3 the object that it belongs to, or -1
//        r4 the sound
//        r5 (byte) how it is heard, unless a user holds the object
//        r6 where it comes from, 40 bytes
//        r7 the functions that tell its place, the first one is asked at once
//        r9 the number of a filter, or -1
//        r10 which recording, or 0
//        f1 how loud
//   Out: r3 = the playing sound, or -1 when there is none
// (name unconfirmed)
H3_REPLACE_INT(821FCB08, sound_start_tracked, {
    const uint32_t owner = ctx.r3.u32, definition = ctx.r4.u32, which = ctx.r5.u32, sixth = ctx.r6.u32, functions = ctx.r7.u32;
    const uint32_t ninth = ctx.r9.u32, tenth = ctx.r10.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t controller = frame.Address(0), shot = frame.Address(16);
    Store8(controller, which);
    // What the sound system wants to know: {bits, +2, +3 who hears it, +4 how loud, .., +76 filter, .., +92 recording, +96}
    Store16(shot, 0);
    Store32(shot + 96, 0);
    // Does a player hold the object? Then it is heard as that player's
    Call(ctx, base, player_controller_claim, owner, controller, 0u);
    StoreFloat(shot + 4, ctx.f1.f64);
    // The controller goes into the byte twice, 4 bits each
    const uint32_t bits = uint32_t(Byte(controller));
    Store8(shot + 2, 0);
    Store16(shot, 0);
    Store32(shot + 8, 0);
    Store32(shot + 52, kNone);
    Store32(shot + 92, tenth);
    Store8(shot + 3, bits << 4 | (bits & 15));
    // Where is it now? If it can't be anywhere there is nothing to hear
    if (!True(CallIndirect(ctx, base, Load32(functions), owner, definition, sixth, shot)))
        return kNone;
    // All that is needed for asking again later
    Store32(shot + 80, owner);
    Store32(shot + 88, sixth);
    Store32(shot + 76, ninth);
    Store32(shot + 84, functions);
    return Call(ctx, base, sound_begin, definition, shot);
})

// Prepares the cameras of all parts of the screen for the beginning of a level.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822012B8, cameras_begin_level, {
    constexpr uint32_t kCameraSize = 352, kSpeeds = 1460;  // slot
    constexpr uint32_t kNoCamera = 3;                                   // slots; a kind of camera
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < 4; ++i)
        Store32(kWatchedPlayers + i * 4, kNone);
    for (uint32_t i = 0; i < 4; ++i)
        if (CallMethod(ctx, base, TlsSlot(ctx, tls::kDirectors) + i * kCameraSize, 0) != kNoCamera)
            Call(ctx, base, camera_set_director, i, True(Call(ctx, base, game_is_playback)) ? 1u : 0u);  // in a film a free one
    const uint32_t cameras = TlsSlot(ctx, tls::kDirectors), effects = TlsSlot(ctx, tls::kScriptedCamera);
    Copy(cameras + kSpeeds, kZero, 4);
    Copy(cameras + kSpeeds + 4, kZero, 4);
    Store16(effects + 2, 0);
    Store32(effects + 60, kNone);
    const bool isFree = Load8(TlsSlot(ctx, tls::kDirectorScripting)) != 0;
    const uint32_t result = Call(ctx, base, cameras_set_free, 0u);
    return isFree ? Call(ctx, base, cameras_set_free, 1u) : result;
})

// Takes a round of a multiplayer game to its next state, when that is wished: 1 it is played, 2 it is over, 3 the next one is prepared.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82209710, round_go_to_wished_state, {
    enum State : uint32_t { kPlaying = 1, kOver = 2, kNext = 3 };
    enum Message : uint32_t { kNewState = 4, kNewRound = 16 };
    constexpr uint32_t kChanged = 2, kTeamChanged = 512, kIsNew = 8;  // what changed about a player; a setting of a player
    const uint32_t before = TlsSlot(ctx, tls::kGameEngineGlobals), wished = Load32(before + kRoundWished);
    // Already in that state
    if (wished == uint32_t(Short(before + kRoundState)))
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t playerAt = frame.Address(0), walk = frame.Address(4);
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const auto PlayerNumber = [&] { return uint32_t(Short(walk + 6)); };  // the lower half of the handle
    const auto TicksPerSecond = [&] { return uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)); };
    // Prepare the next round: count it, give it a second, and tell all players' new settings
    if (wished == kNext)
    {
        Store16(before + kRoundNumber, Load16(before + kRoundNumber) + 1);
        Call(ctx, base, engine_state_note_change, uint32_t(kNewRound));
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kRoundEnds, TicksPerSecond());
        BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
        for (;;)
        {
            const uint32_t player = Call(ctx, base, data_iterator_next, walk);
            Store32(playerAt, player);
            if (player == 0)
                break;
            const uint32_t lives = Load8(Call(ctx, base, game_get_rules) + 312);
            // How many lives they have; more than 5 can't be, so that counts as none
            Store8(player + 724, lives <= 5 ? lives : 0);
            Call(ctx, base, player_rules_changed, PlayerNumber(), kChanged);
        }
    }
    // It is over: show the result for five seconds
    else if (wished == kOver)
    {
        if (const uint32_t state = Call(ctx, base, game_engine_get_state); state != 0)
            Store8(state + 1024, 0);
        // Only the console that leads the match has statistics to send
        if (!IsClient() && Load8(kKeepsStatistics) != 0)
            Store8(kKeepsStatistics + 1, 1);
        if (const uint32_t rules = Call(ctx, base, multiplayer_engine_get); rules != 0)
            CallMethod(ctx, base, rules, 232, kNone);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kRoundEnds, TicksPerSecond() * 5);
    }
    // It begins
    else if (wished == kPlaying)
    {
        Call(ctx, base, round_begin);
        if (const uint32_t state = Call(ctx, base, game_engine_get_state); state != 0)
            Call(ctx, base, points_share_everything, state);
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kRoundBegan, Load32(TlsSlot(ctx, kGameTime) + 12));
        if (!IsClient())
        {
            BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
            while (True(Call(ctx, base, players_iterator_next_active, playerAt)))
            {
                const uint32_t lives = Load8(Call(ctx, base, game_get_rules) + 265), player = Load32(playerAt);
                Store16(player + 710, lives != 0 ? lives : kNone);  // 0 in the settings is any number
                Call(ctx, base, player_rules_changed, PlayerNumber(), kTeamChanged);
                Store32(player + 4, Load32(player + 4) | kIsNew);
            }
        }
    }

    // Tell the kind of game
    const uint32_t round = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) != 0)
    {
        const uint32_t rules = Call(ctx, base, multiplayer_engine_get);
        CallMethod(ctx, base, rules, 216, Load32(round + kRoundWished));
    }
    const uint32_t now = TlsSlot(ctx, tls::kGameEngineGlobals);
    Store16(now + kRoundState, Load32(now + kRoundWished));
    return Call(ctx, base, engine_state_note_change, uint32_t(kNewState));
})

// Works out how much time is left in a round. The kind of game can change that; if it does, all players get a message.
//   In:  r3 (byte) send the message
//   Out: r3 = the time in ticks
// (name unconfirmed)
H3_REPLACE_INT(8220C330, round_get_time_left, {
    constexpr uint32_t kMultiplayer = 2, kOptions = 568;     // game: +16 kind; its rules {.., +261 (byte) how many minutes, ..}
    constexpr uint32_t kIsChanged = 2;                       // a setting of the round
    const uint32_t send = ctx.r3.u32, game = TlsSlot(ctx, kGame), time = TlsSlot(ctx, kGameTime), round = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t options = Load32(game + 16) == kMultiplayer ? game + kOptions : 0;
    const int32_t limit = Short(time + 4) * int32_t(Load8(options + 261)) * 60;
    // How much time has gone by, never less than nothing
    int32_t gone = int32_t(Load32(time + 12) - Load32(round + kRoundBegan));
    if (gone < 0)
        gone = 0;
    const uint32_t left = limit - gone < 0 ? 0 : uint32_t(limit - gone);
    GuestFrame frame(ctx, base, 96);
    const uint32_t event = frame.Address(0);
    // The kind of game can add some, for example while a flag is on its way
    const uint32_t result = CallMethod(ctx, base, EngineOfMatch(ctx), 168, left, send, 1u);
    if (!True(send))
        return result;
    const uint32_t now = TlsSlot(ctx, tls::kGameEngineGlobals);
    // Nothing was added, so the next time counts as new
    if (result == left)
        Store32(now, Load32(now) & ~kIsChanged);
    else if ((Load32(now) & kIsChanged) == 0)
    {
        // The message goes only once
        match_news::Send(ctx, base, event, { .kind = match_news::kAnyGame, .which = match_news::any::kSuddenDeath });
        const uint32_t roundNow = TlsSlot(ctx, tls::kGameEngineGlobals);
        Store32(roundNow, Load32(roundNow) | kIsChanged);
    }
    return result;
})

// Puts something into the first free one of 64 places that threads share.
//   In:  r3 what {.., +6 (2 bytes) becomes 1}
//   Out: r3 = 1, or 0 when all are taken
// (name unconfirmed)
H3_REPLACE_INT(8220E6A0, shared_places_add, {
    constexpr uint32_t kPlaceSize = 40, kPlaceCount = 64;
    constexpr uint32_t kLockSize = 36, kLock = kLocks + kLockOfFiles * kLockSize;
    const uint32_t what = ctx.r3.u32;
    uint32_t wasAdded = 0;
    Call(ctx, base, lock_take, kLockOfFiles);
    for (uint32_t i = 0; i < kPlaceCount; ++i)
        // {.., +28 what is there, or 0}
        if (const uint32_t place = kSystemTasks + i * kPlaceSize; Load32(place + 28) == 0)
        {
            Store32(place + 28, what);
            Store16(what + 6, 1);
            wasAdded = 1;
            break;
        }
    // Let the lock go
    atomics::Add(base, kLock + 8, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock + 12);
    return wasAdded;
})

// Works out all players' points in the campaign once more, without new ones.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82218020, campaign_points_refresh, {
    constexpr uint32_t kCampaign = 1, kBits = 9260;  // game: +16 kind; slot {.., bits: 1 it is over}
    const uint32_t level = Load32(kGameGlobalsTag);
    // Only in the campaign, as long as it goes on, and only if the game's settings have points at all
    if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign || (Load32(TlsSlot(ctx, tls::kCampaignScore) + kBits) & 1) != 0 || level == 0
        || Load32(level + 432) != 1 || Load32(level + 436) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t playerAt = frame.Address(0), walk = frame.Address(4);
    BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, walk);
        Store32(playerAt, player);
        if (player == 0)
            return 0;
        // Add nothing: that alone brings the sums up to date
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, campaign_scoring_add_points, Load32(walk + 4));
    }
})

// Finds a player's points in the campaign. There is room for four players; one who is new can get the place of one who left.
//   In:  r3 the points of all {.., +104 1008 bytes for each player, which begin with the player's name in the network, 8 bytes}
//        r4 the player
//        r5 (byte) give a new player a place
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82219420, campaign_points_find_player, {
    constexpr uint32_t kFirst = 104, kEntrySize = 1008, kCount = 4, kNameSize = 8, kLeft = 2;
    const uint32_t points = ctx.r3.u32, players = TlsSlot(ctx, kPlayers), name = Element(players, ctx.r4.u32, kPlayerSize) + 8;
    const bool isWanted = True(ctx.r5.u32);
    const auto Entry = [&](uint32_t i) { return points + kFirst + i * kEntrySize; };
    const auto IsSame = [&](uint32_t one, uint32_t other) { return std::memcmp(base + one, base + other, kNameSize) == 0; };
    uint32_t found = kNone;
    // Has the player one? If several fit the last one counts
    for (uint32_t i = 0; i < kCount; ++i)
        if (IsSame(name, Entry(i)))
            found = i;
    if (found != kNone)
        return Entry(found);
    if (!isWanted)
        return 0;

    // Which places belong to somebody who is still there?
    GuestFrame frame(ctx, base, 80);
    const uint32_t playerAt = frame.Address(0), walk = frame.Address(4);
    uint32_t taken = 0;
    BeginTableSearch(walk, players);
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, walk);
        Store32(playerAt, player);
        if (player == 0)
            break;
        for (uint32_t i = 0; i < kCount; ++i)
            if ((Load32(player + 4) & kLeft) == 0 && IsSame(player + 8, Entry(i)))
                taken |= 1u << i;
    }
    for (uint32_t i = 0; i < kCount; ++i)
        // Free: only the name is written here; the points stay as they are
        if ((taken >> i & 1) == 0)
        {
            Copy(Entry(i), name, kNameSize);
            return Entry(i);
        }
    return 0;
})

// Adds something to a list for the physics, unless it is there already.
//   In:  r3 the lists {.., +0x32030 the entries, 4 bytes each, .., +0x42030 how many, ..}
//        r4 from which entry on it could be there
//        r5 (2 bytes) counts the new ones
//        r6 what {the upper 16 bits: which one}
//        r7 1 for the first of two kinds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8221E910, pair_list_add, {
    constexpr uint32_t kEntries = 0x32030, kCount = 0x42030, kMost = 16384, kWasFull = 0xBE044, kIsFull = 0xBE040;
    const uint32_t lists = ctx.r3.u32, counter = ctx.r5.u32, what = ctx.r6.u32, number = ~(what >> 16) & 0xFFFF;
    const bool isFirstKind = ctx.r7.u32 == 1;
    // An entry has the number turned round (all bits), the kind in its highest and lowest bit, and the lower half of "what" between them
    const uint32_t entry = (isFirstKind ? number | 0x8000 : number & 0x7FFF) << 16 | (what << 1 & 0x1FFFE) | (isFirstKind ? 0 : 1);
    const uint32_t count = Load32(lists + kCount), end = lists + kEntries + count * 4;
    // Is it there already?
    for (uint32_t at = lists + kEntries + ctx.r4.u32 * 4; at != end; at += 4)
        if (Load32(at) == entry)
            return lists;
    // No room: note that, for a message to the game's makers perhaps
    if (count == kMost)
    {
        Store8(lists + kWasFull, 1);
        if (Load8(lists + kIsFull) == 0)
            Store8(lists + kIsFull, 1);
        return lists;
    }
    Store32(lists + kCount, count + 1);
    Store32(end, entry);
    Store16(counter, Load16(counter) + 1);
    return lists;
})

// Keeps for each player at this console which tips for new players they have had, when somebody else takes a controller, and adds what
// their profile knows about it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82223E98, training_update_users, {
    // Slots; an entry of the second one: {name in the network, +8 the steps, 4 bytes each, .., +444 bits, +488}
    constexpr uint32_t kTrainingSize = 532;
    constexpr uint32_t kProfileSize = 2512, kProfileBits = 296;
    constexpr uint32_t kBits = 444, kBitWords = 8, kNameSize = 8, kSteps = 35, kIsDone = 5;
    const uint32_t users = TlsSlot(ctx, tls::kPlayerMappingGlobals);
    uint32_t user = kNone;
    // The first player at this console
    for (uint32_t i = 0; i < 4 && user == kNone; ++i)
        if (Load32(users + 4 + i * 4) != kNone)
            user = i;
    if (user == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t name = frame.Address(0), nobody = frame.Address(8), known = frame.Address(16);
    for (; user != kNone; user = Call(ctx, base, user_next_active_get, user))
    {
        // Which controller do they have?
        const uint32_t controller = Load32(users + ((Load32(users + (user + 1) * 4) & 0xFFFF) + 13) * 4);
        if (controller > 3)
            continue;
        const uint32_t profile = kConsoleUsers + controller * kProfileSize;
        // 8 bytes of 0 are the name of somebody who isn't signed in
        Store64(nobody, 0);
        Copy(known, profile + kProfileBits, kBitWords * 4);
        Call(ctx, base, controller_get_account_number, profile, name);
        const uint32_t training = TlsSlot(ctx, tls::kPlayerTraining) + user * kTrainingSize, bits = training + kBits;
        const auto ClearBits = [&] {
            for (uint32_t k = 0; k < kBitWords; ++k)
                Store32(bits + k * 4, 0);
        };
        // Not signed in: begin anew each time, because it can always be somebody else
        if (std::memcmp(base + nobody, base + name, kNameSize) == 0)
        {
            ClearBits();
            Store8(training + 488, 0);
        }
        // Still the same player: only add what the profile knows
        else if (std::memcmp(base + name, base + training, kNameSize) == 0)
            Call(ctx, base, mask_merge_256, bits, known);
        else
        {
            // Somebody else
            Copy(training, name, kNameSize);
            ClearBits();
            Call(ctx, base, mask_merge_256, bits, known);
            Store8(training + 488, 0);
            for (uint32_t step = 0; step < kSteps; ++step)
            {
                const uint32_t entry = training + 8 + step * 4;
                Store16(entry + 2, 0);
                Store16(entry, True(Call(ctx, base, user_both_bits_set, user, step)) ? kIsDone : 0);
            }
        }
    }
    return kNone;
})

// Breaks a piece of the level's glass, and looks which other pieces lose their hold because of that.
//   In:  r3 which map; r4 which of the things that are placed in it, or -1; r5 the piece's surface; r6 and r7 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222AE28, glass_break_piece, {
    constexpr uint32_t kSurfaceSize = 12;  // {.., +6 (2 bytes) which piece, +8 (2 bytes) of which pane, ..}
    constexpr uint32_t kStateSize = 56;    // of a pane {.., +8 one bit for each piece that is there}
    const uint32_t map = ctx.r3.u32, placed = ctx.r4.u32, surface = ctx.r5.u32, point = ctx.r6.u32, seventh = ctx.r7.u32;
    GuestFrame frame(ctx, base, 8304);
    const uint32_t countAt = frame.Address(0), done = frame.Address(16), beside = frame.Address(4112);
    const uint32_t shape = Call(ctx, base, structure_bsp_get_instance_geometry, map, placed, 0u);  // {.., +60 how many surfaces, +64 those}
    const uint32_t entry = Load32(shape + 64) + surface * kSurfaceSize;
    uint32_t state = Call(ctx, base, breakable_surface_set_get, map, placed);
    const auto Pane = [&] { return uint32_t(Short(entry + 8)); };
    if (state != 0)
        state += Pane() * kStateSize;
    Call(ctx, base, memory_fill, done, 0u, uint32_t(int32_t(Load32(shape + 60) + 31) >> 5) * 4);
    Call(ctx, base, glass_piece_collect_surfaces, map, placed, Pane(), surface, shape, countAt, beside);

    const auto HasBit = [](uint32_t bits, int32_t number) { return (Load32(bits + uint32_t(number >> 5) * 4) >> (number & 31) & 1) != 0; };
    const int32_t count = int32_t(Load32(countAt));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t other = Load32(beside + uint32_t(i) * 4);
        if (HasBit(done, int32_t(other)))
            continue;
        if (HasBit(state + 8, Short(Load32(shape + 64) + other * kSurfaceSize + 6)))
            Call(ctx, base, glass_mark_surfaces_that_hang_together, state, Pane(), other, shape, done);
    }
    return Call(ctx, base, glass_break_connected, map, placed, Pane(), surface, shape, done, point, seventh);
})

// Starts an effect where something hits a surface. The effect can use the surface's direction, the way of the shot, and others.
//   In:  r3 the effect's tag, or -1; r4 the place, or 0; r5 the way of the shot; r6 the surface's direction; r7 1 with one more direction;
//        r8, r9 and r10 passed on
//   Out: r3 is a leftover, which nobody uses; -1 when nothing was started
// (name unconfirmed)
H3_REPLACE_INT(82233D30, effect_start_at_hit, {
    constexpr uint32_t kDirections = 7, kDirectionSize = 28;  // {place, +12 direction, +24 name}
    constexpr uint32_t kAnyName = 200;                        // the text "any"
    const uint32_t effect = ctx.r3.u32, place = ctx.r4.u32, way = ctx.r5.u32, normal = ctx.r6.u32, seventh = ctx.r7.u32;
    const uint32_t kind = ctx.r8.u32, ninth = ctx.r9.u32, pair = ctx.r10.u32;
    if (effect == kNone || place == 0)
        return kNone;
    GuestFrame frame(ctx, base, 416);
    const uint32_t directions = frame.Address(0), record = frame.Address(224);
    Call(ctx, base, impact_make_effect_places, place, way, normal, directions);
    uint32_t count = kDirections;
    if (seventh == 1)
    {
        const uint32_t last = directions + kDirections * kDirectionSize;
        Copy(last, place, 12);
        Copy(last + 12, way, 12);
        Store32(last + 24, kAnyName);
        count = kDirections + 1;
    }
    Store32(record, 0);
    Call(ctx, base, record_112_set, record, effect, count, directions, ninth, pair, kind);
    Store8(record + 24, 0);
    return Call(ctx, base, effect_make, record);
})

// Gives up all places of an effect that were only made for it.
//   In:  r3 the effect {.., +4 settings (bit 14: for the player's own view), +8 tag, .., +92 the first place for each of its kinds of
//        places}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82234C90, effect_delete_places, {
    // Slot {.., +2 (2 bytes) which part of an object (bit 15: made for the effect), .., +8 the next}
    constexpr uint32_t kPlaceSize = 64;
    const uint32_t effect = ctx.r3.u32, view = Load32(effect + 4) >> 14 & 1, definition = TagOf(Load32(effect + 8));
    GuestFrame frame(ctx, base, 80);
    uint32_t result = effect;
    // The effect's tag says how many kinds of places there are
    for (int32_t i = 0; i < int32_t(Load32(definition + 32)); ++i)
    {
        uint32_t link = effect + 92 + uint32_t(i) * 4;
        // Each kind has a chain. "link" is where the address of the next one is written, so that one can be taken out
        while (Load32(link) != kNone)
        {
            const uint32_t handle = Load32(link), places = TlsSlot(ctx, tls::kEffectLocations);
            const uint32_t place = Element(places, handle, kPlaceSize), part = Load16(place + 2);
            result = places;
            // This one is on an object, and stays
            if (part == 0xFFFF || (part & 0x8000) == 0)
            {
                link = place + 8;
                continue;
            }
            const uint32_t next = Load32(place + 8);
            result = Call(ctx, base, datum_delete, places, handle);
            const uint32_t countAt = TlsSlot(ctx, tls::kEffectCounts) + view * 12 + 8;
            Store32(countAt, Load32(countAt) - 1);
            Store32(link, next);
        }
    }
    return result;
})
