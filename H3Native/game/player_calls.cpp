// Players, profiles and game options (docs/ROADMAP.md 6.4).
//
// Per-player state (controllers, teams, look springs, follow targets, target locks), and profile flags and hashes.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_820AC7C0);  // datum_try_and_get
PPC_EXTERN_FUNC(sub_820D5BC8);  // user_first_controller_get
PPC_EXTERN_FUNC(sub_820F5268);  // game_engine_is_running
PPC_EXTERN_FUNC(sub_8212F520);
PPC_EXTERN_FUNC(sub_821F7410);  // user_next_active_get
PPC_EXTERN_FUNC(sub_822072B0);
PPC_EXTERN_FUNC(sub_8259E4F0);
PPC_EXTERN_FUNC(sub_8259E4F8);
PPC_EXTERN_FUNC(sub_8259E500);
PPC_EXTERN_FUNC(sub_8259EB68);

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Checks whether the files that a map shares with others (mainmenu.map, shared.map and campaign.map) are the versions that it was
// made for.
//   In:  r3 the map's header {+360 one bit for each file that it needs, +372 three dates, 8 bytes each}; r4 where to put the bits
//   Out: a bit in *r4 for each file that doesn't fit; r3 = 1 when all fit
// (name unconfirmed)
H3_REPLACE_INT(821F55F0, map_shared_files_match, {
    constexpr uint32_t kFiles = 0x829AE8C0;  // the open map files, 12304 bytes each {.., +36 its path, .., +372 its dates}
    uint32_t map = ctx.r3.u32, out = ctx.r4.u32, same = 1;
    GuestFrame frame(ctx, base, 64);
    // Start with no differences
    Store32(out, 0);
    for (uint32_t i = 0; i < 3; ++i)
    {
        // The map doesn't need this file
        if ((Load8(map + 360) & (1u << i)) == 0)
            continue;
        // The file in the table
        uint32_t slot = (i < 1 ? 0u : i == 1 ? 1u : 2u) * 12304;
        bool matches = false;
        // Is it there, and does it have the same date? (0 means equal)
        if (Load8(kFiles + 36 + slot) != 0)
            matches = Call(ctx, base, sub_8259EB68, slot + kFiles + 372, i * 8 + map + 372) == 0;
        // Turn on its bit
        if (!matches)
        {
            same = 0;
            Store32(out, (1u << i) | Load32(out));
        }
    }
    return same;
})

// Counts the teams that have players, and the teams that still have one in play.
// Players that have left (+4 flag 2) don't count. "In play" is sub_822072B0's answer or flag 1 clear.
//   In:  r3 out player; r4 and r5 where to put the counts, or 0
//   Out: *r3 = the last player in play, *r5 = teams with players, *r4 = teams with one in play; r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822074A8, players_count_teams, {
    uint32_t out = ctx.r3.u32, second = ctx.r4.u32, first = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    // Set up a cursor over all players on the stack
    uint32_t current = frame.Address(0), iterator = frame.Address(4);
    // Two sets of teams with one bit each, and how many are in them
    uint32_t teams = 0, others = 0, seen = 0, counted = 0;
    Store32(iterator, objects::TlsSlot(ctx, 96));
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    uint32_t player = Call(ctx, base, sub_82084740, iterator);
    Store32(current, player);
    // Go through all players
    while (player != 0)
    {
        uint32_t flags = Load32(player + 4), team = Load32(player + 312);
        // Skip those that have left. There are 16 teams
        if ((flags & 2) == 0 && team <= 15)
        {
            uint32_t bit = 1u << team;
            // The first one of this team
            if ((bit & teams) == 0)
            {
                teams |= bit;
                ++seen;
            }
            uint32_t handle = Load32(iterator + 4);
            // Is this one still in play?
            if (True(Call(ctx, base, sub_822072B0, handle)) || (flags & 1) == 0)
            {
                Store32(out, handle);
                if ((bit & others) == 0)
                {
                    others |= bit;
                    ++counted;
                }
            }
        }
        player = Call(ctx, base, sub_82084740, iterator);
        Store32(current, player);
    }
    // Give the counts to the caller, if they are wanted
    if (first != 0)
        Store32(first, seen);
    if (second != 0)
        Store32(second, counted);
    return player;
})

// Turns a player's view up or down to an angle over a number of ticks.
//   In:  r3 which player, counting only active ones; r5 how many ticks (at least 1); f1 the angle in degrees
//   Out: the player's control entry +224 = how far to turn each tick, +228 = the ticks left. The angle is kept within
//        85.5 degrees; r3 = 1, or 0 when there is no such player
// (name unconfirmed)
H3_REPLACE_INT(82216740, player_control_set_pitch, {
    int32_t wanted = int32_t(ctx.r3.u32);
    int32_t ticks = int32_t(ctx.r5.u32);
    double degrees = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    // Find the first player at this console
    uint32_t slots = objects::TlsSlot(ctx, 216);
    int32_t player = -1;
    for (int32_t i = 0; i < 4; ++i)
        if (Load32(slots + 4 + uint32_t(i) * 4) != kNone)
        {
            player = i;
            break;
        }
    // Then go on to the next ones until we are at the one that was asked for
    for (int32_t count = 0; player != -1; count = int16_t(count + 1))
    {
        if (count == wanted)
        {
            uint32_t entry = objects::TlsSlot(ctx, 120) + uint32_t(player) * 236;
            ppc::FlushModeOff flushModeOff(ctx);
            // From degrees to radians, and no further than 85.5 degrees up or down
            double angle = Single(degrees * Real(0x82024FD4)), least = Real(0x820018E4);  // pi / 180: from degrees to radians; -1.492257
            if (angle > least)
            {
                double most = Real(0x82000AB4);  // + 2740
                if (!(angle < most))
                    angle = most;
            }
            else
                angle = least;
            // How far is it from where the view is now?
            angle = Single(angle - Real(entry + 32));
            // Spread that over the ticks
            int32_t steps = ticks < 1 ? 1 : ticks;
            Store32(entry + 228, uint32_t(steps));
            StoreFloat(entry + 224, Single(angle / Single(double(steps))));
            return 1;
        }
        player = int32_t(Call(ctx, base, sub_821F7410, uint32_t(player)));
    }
    return 0;
})

// Tells which other player a player without a body should follow, if any. The player's remembered target (+712) must
// be playing, not controlled on this console, not have left, and not be an enemy. Nothing is followed in some game
// states (4 to 9, during a session at +0x679F8).
//   In:  r3 player handle; r4 out player
//   Out: r3 = 1 with the target in *r4, else 0
// (name unconfirmed)
H3_REPLACE_INT(82209018, player_get_follow_target, {
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, players = objects::TlsSlot(ctx, 96);
    GuestFrame frame(ctx, base, 32);
    // A player with a body doesn't follow anybody
    uint32_t player = Load32(players + 68) + (handle & 0xFFFF) * 880;
    if (Load32(player + 40) != kNone)
        return 0;
    // Nobody is remembered
    uint32_t target = Load32(player + 712);
    if (target == kNone)
        return 0;
    // The function may look at r4, so it has what the original has there
    ctx.r4.u64 = target;
    if (True(Call(ctx, base, sub_820807A0, handle)))
        return 0;
    // During a session (states 4 to 9) nobody is followed, unless +24 of it is set
    uint32_t game = Load32(0x82F11308 + 88);  // the network games: whether there are any, +88 the first
    uint32_t state = Load32(game + 424440);
    if (state >= 4 && state < 10 && Load32(game + 24) == 0)
        return 0;
    // The other one has to exist and be playing
    uint32_t other = Call(ctx, base, sub_820AC7C0, players, target);
    if (other == 0 || Load8(other + 162) == 0)
        return 0;
    // ... not be controlled at this console
    if (Load32(objects::TlsSlot(ctx, 216) + ((target & 0xFFFF) + 29) * 4) != kNone)
        return 0;
    // ... not have left
    if ((Load32(other + 4) & 2) != 0)
        return 0;
    // ... and not be an enemy
    if (True(Call(ctx, base, sub_8209C9F8, Load32(player + 312), Load32(other + 312))))
        return 0;
    Store32(out, Load32(player + 712));
    return 1;
})

// Gives a number that identifies the player in the current game without giving the player away. Hashes the player's
// own id and the game's id with SHA-1 and mixes the two results. The answer is kept until the game changes.
//   In:  r3 player record {+2 controller, +2480 the last answer, +2488 the game it was for}
//   Out: r3 = the hash (64-bit)
// (name unconfirmed)
H3_REPLACE_INT64(82132060, player_profile_hash, {
    uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    // Is a game running? Then +24 of the game globals is its id
    uint32_t network = objects::TlsSlot(ctx, 128);
    bool online = network != 0 && (Load8(network) != 0 || Load8(network + 1) != 0);
    uint64_t session = online && network + 16 != 0 ? Load64(network + 24) : 0;
    // Room on the stack for the two ids, the two results (20 bytes each) and what SHA-1 works with
    uint32_t id = frame.Address(0), controller = frame.Address(8), second = frame.Address(16), first = frame.Address(48);
    uint32_t sha = frame.Address(80);
    Store64(id, session);
    // We have worked it out for this game already
    if (Load64(player + 2480) != 0 && session == Load64(player + 2488))
        return Load64(player + 2480);
    // The player's own id: from the table of the four controllers
    int32_t index = int16_t(Load16(player + 2));
    Store64(player + 2488, session);
    uint64_t value = index >= 0 && index < 4 ? Load64(0x82F283C8 + 256 + uint32_t(index) * 392) : 0;
    Store64(controller, value);
    // SHA-1 in three steps: start, add the 8 bytes, finish. First for the player
    Call(ctx, base, sub_8259E4F0, sha);
    Call(ctx, base, sub_8259E4F8, sha, controller, 8u);
    Call(ctx, base, sub_8259E500, sha, first);
    // Then for the game
    Call(ctx, base, sub_8259E4F0, sha);
    Call(ctx, base, sub_8259E4F8, sha, id, 8u);
    Call(ctx, base, sub_8259E500, sha, second);
    // Take 14 bits of the game's and 16 bits of the player's result. Nobody can work out the id from that
    uint64_t hash = uint64_t(ppc::Rotl32(Load32(second), 16) & 0x3FFF0000u) | (Load32(first) & 0xFFFFu);
    Store64(player + 2480, hash);
    return Load64(player + 2480);
})

// Remembers that a player just hurt an enemy, for the training hints on the HUD.
// Only when the player is on this console, the victim is a unit and it is on another team. The kind of damage
// (table at 0x82033FB0) picks one of four timers.
//   In:  r3 player handle; r4 victim object; r5 damage: kind in the high bits, detail in the low two
//   Out: one of +480 to +483 of the player's training entry = one second in ticks
// (name unconfirmed)
H3_REPLACE_INT(82225F78, player_training_note_damage, {
    uint32_t handle = ctx.r3.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Which player at this console is it? NONE for one on another console
    uint32_t player = Load32(objects::TlsSlot(ctx, 216) + ((handle & 0xFFFF) + 29) * 4);
    uint32_t object = ObjectOf(ctx, ctx.r4.u32);
    if (player == kNone)
        return handle;
    // Is the victim a unit? (4099 has the bits of all unit types)
    uint32_t type = uint32_t(int32_t(int8_t(Load8(object + 154)))) & 63;
    if (type >= 32 || ((1u << type) & 4099) == 0)
        return handle;
    // On another team?
    uint32_t team = Load32(Load32(objects::TlsSlot(ctx, 96) + 68) + (handle & 0xFFFF) * 880 + 312);
    uint32_t enemy = Call(ctx, base, sub_8209C9F8, team, Load32(object + 376));
    if (!True(enemy))
        return enemy;
    // The kind of damage is in the upper six bits. A table tells which class it is
    uint32_t entry = objects::TlsSlot(ctx, 212) + player * 532;
    uint32_t group = (kind & 0xFF) >> 2, low = kind & 3, kindClass = 0;
    if (group <= 60)
        kindClass = Load32(0x82033FB0 + group * 4);  // 0.0
    // Every class has its own timer; one kind of damage has a special one
    uint32_t offset;
    if (group == 3 && low == 2)
        offset = 482;
    else if (kindClass == 4)
        offset = 480;
    else if (kindClass == 3)
        offset = 481;
    else if (kindClass == 2)
        offset = 483;
    else
        return enemy;
    // The ticks of one second
    Store8(entry + offset, Load16(objects::TlsSlot(ctx, 188) + 4));
    return enemy;
})

// Counts how long a player has kept looking at the same other player. Looking at the same one raises +708 (256 is
// full, after a quarter of a second). Looking away lowers it over a second, or over a quarter when looking at someone
// else. At 0 the new target takes over.
//   In:  r3 player handle
//   Out: +696 = the target, +708 = the count
// (name unconfirmed)
H3_REPLACE_INT(8220C1A8, player_update_target_lock, {
    uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Two places on the stack for how fast the count changes, as the original has them
    uint32_t gain = frame.Address(0), drop = frame.Address(8);
    uint32_t players = objects::TlsSlot(ctx, 96);
    uint32_t player = Load32(players + 68) + (handle & 0xFFFF) * 880;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How much to add or take off each tick, to get from 0 to 256 in a quarter of a second, or in a whole one
        double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, 188) + 4))));
        double quarter = Single(count * Real(0x82033BC0)), most = Real(0x820332B0);  // 0.25; 256.0
        double a = Single(most / count), b = Single(most / quarter), half = Real(kHalf);
        Store32(gain, uint32_t(ppc::Fctiwz(Single(b + half))));
        Store32(drop, uint32_t(ppc::Fctiwz(Single(a + half))));
    }
    // Which controller is the player's? From that we get whom the player is looking at
    uint32_t r3 = Call(ctx, base, sub_820D5BC8, handle, drop, kNone);
    uint32_t target = kNone;
    if (r3 != kNone)
    {
        uint32_t other = Load32(objects::TlsSlot(ctx, 120) + r3 * 108 + 1016);
        if (other != kNone)
        {
            // That one has to exist and have a body
            r3 = Call(ctx, base, sub_820AC7C0, players, other);
            if (r3 != 0 && Load32(r3 + 40) != kNone)
                target = other;
        }
    }
    // The same one as before
    int32_t lock = int16_t(Load16(player + 708));
    if (Load32(player + 696) == target)
    {
        // Count up, to 256 at most
        int32_t value = lock + int32_t(Load32(gain));
        Store16(player + 708, uint32_t(value > 256 ? 256 : value));
        return r3;
    }
    // Another one, or nobody: count down first, not below 0
    if (lock > 0)
    {
        int32_t value = lock - int32_t(Load32(target == kNone ? drop : gain));
        Store16(player + 708, uint32_t(value > 0 ? value : 0));
    }
    // At 0 the new one takes over
    if (Load16(player + 708) == 0)
        Store32(player + 696, target);
    return r3;
})

// Collects a profile's option bits into the 16 flags the game uses.
//   In:  r3 out flags (u16); r4 which profile (1592 bytes each at 0x827ADCD0)
//   Out: *r3; r3 unchanged
// Bit 4 of the word sets the flags to 2 instead of adding to them, but nothing is set before it.
// (name unconfirmed)
H3_REPLACE_INT(823FE040, player_profile_get_flags, {
    uint32_t out = ctx.r3.u32, profile = 0x827ADCD0 + ctx.r4.u32 * 1592;
    // Begin with no flag at all, and read the word that holds most of the profile's bits
    Store16(out, 0);
    uint32_t word = Load32(profile + 8);
    // Turn on one flag
    auto Or = [&](uint32_t bit) { Store16(out, Load16(out) | bit); };
    // A bit that counts when either of two halves has it
    auto Either = [&](int shift) {
        return ((Load16(profile + 12) >> shift) & 1) != 0 || ((Load16(profile + 14) >> shift) & 1) != 0;
    };
    // Now bit after bit: which one in the profile turns on which flag of the game. The order is the original's
    if ((word >> 4) & 1)
        Store16(out, 2);
    if ((word >> 5) & 1)
        Or(4);
    if (Either(2))
        Or(1);
    if ((word >> 6) & 1)
        Or(8);
    if ((word >> 7) & 1)
        Or(16);
    if (Either(4))
        Or(8);
    if ((word >> 11) & 1)
        Or(64);
    if ((word >> 12) & 1)
        Or(128);
    if ((word >> 10) & 1)
        Or(32);
    if (Either(10))
        Or(256);
    if ((word >> 13) & 1)
        Or(512);
    if ((word >> 14) & 1)
        Or(1024);
    if (Either(9))
        Or(2048);
    if ((word >> 15) & 1)
        Or(4096);
    if ((word >> 16) & 1)
        Or(8192);
    return out;
})

// Forgets what was recorded about one player's recent input.
//   In:  r3 which player (0 to 3); r3 unchanged
// (name unconfirmed: "input history" is a guess; it is the HUD's)
H3_REPLACE_INT(82472720, player_input_history_reset, {
    uint32_t player = ctx.r3.u32;
    // There are four players at one console
    if (player > 3)
        return player;
    uint32_t history = objects::TlsSlot(ctx, 220) + player * 10368 + 580;
    // 20 entries of 12 bytes: "none"
    for (uint32_t i = 0; i < 20; ++i)
        Store32(history + i * 12, kNone);
    // 10 entries of 260 bytes: empty
    for (uint32_t i = 0; i < 10; ++i)
        Store32(history + 240 + i * 260, 0);
    Store32(history + 3252, 0);
    return player;
})

// Tells whether a player at this console can use its equipment button now.
//   In:  r3 which player (0 to 3)
//   Out: r3 = 1 when it is playing, has a unit, isn't watching a scripted camera, and the control allows it
// (name unconfirmed)
H3_REPLACE_INT(82472B88, player_can_use_equipment, {
    uint32_t player = ctx.r3.u32, result = 0;
    GuestFrame frame(ctx, base, 16);
    if (player <= 3 && player != kNone)
    {
        // Which player uses this controller?
        uint32_t handle = Load32(objects::TlsSlot(ctx, 216) + (player + 46) * 4);
        if (handle != kNone)
        {
            // Does the control allow it? One of two things is needed, and a question to the HUD's data (what the 6
            // is isn't known)
            bool asks = Load16(objects::TlsSlot(ctx, 120) + player * 108 + 1002) == 65535 ||
                        Load32(objects::TlsSlot(ctx, 268) + player * 12 + 1412) != 0;
            if (asks && True(Call(ctx, base, sub_8212F520, objects::TlsSlot(ctx, 348) + 324, 6u)))
                result = 1;
            // r7 is set by the original here, and the next function may see it
            uint32_t units = Load32(objects::TlsSlot(ctx, 96) + 68), unit = units + (handle & 0xFFFF) * 880;
            ctx.r7.u64 = 1;
            bool allowed = true;
            // A multiplayer rule can switch it off
            if (True(Call(ctx, base, sub_820F5268)) && Load16(unit + 744) == 1)
                allowed = false;
            if (!allowed)
                result = 0;
            // Without a body there is nothing to use it with
            if (Load32(Load32(objects::TlsSlot(ctx, 96) + 68) + (handle & 0xFFFF) * 880 + 40) == kNone)
                result = 0;
        }
    }
    // In the campaign (1) flag 16 of the game's flags switches it off as well
    uint32_t game = objects::TlsSlot(ctx, 128);
    uint32_t flags = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    if ((flags >> 4) & 1)
        return 0;
    return result;
})
