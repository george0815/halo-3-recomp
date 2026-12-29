// Network: bandwidth, connection quality and session timeouts (docs/ROADMAP.md 6.4).
//
// Small pieces of the online code that the simulation calls every tick.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_network.h"

#include <climits>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208F688, network_get_own_address);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B53B8, frame_rate_quality_get);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(8246C470, network_session_has_player);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8259E500, XeCryptShaFinal);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;

    // The time in milliseconds: the frozen one while the clock is frozen, else the system's (sub_82080608).
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        // The time can be stopped; then the clock's own copy counts
        return Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    }
}

// Keeps track of whether a connection is overloaded, and of how much it has carried.
// Every time the overloaded / not overloaded state has lasted a set time (+528), that state's counter goes up.
//   In:  r3 connection {+16 its settings}; r4 bytes per second now; r5 and r6 what is sent and what there is room for
//        (skipped when r5 is 0 or less)
//   Out: the state, its start time and counters (from +0x21E1C); +0x21E10 the most seen; +0x21E14 an estimate
//        that rises part of the way toward r4
// (name unconfirmed)
H3_REPLACE_INT(821265D8, network_note_bandwidth, {
    uint32_t link = ctx.r3.u32, bytes = ctx.r4.u32, r3 = link;
    int32_t count = int32_t(ctx.r5.u32), limit = int32_t(ctx.r6.u32);
    GuestFrame frame(ctx, base, 80);
    // Is there more to send than there is room for?
    if (count > 0)
    {
        bool over;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // There is some reserve, which is in the settings (+524)
            double rate = Single(Real(Load32(link + 16) + 524) * Single(double(count)));
            over = Single(double(limit)) > rate;
        }
        uint32_t timer = link + 138776, flag = link + 138780, state = over ? 1u : 0u;
        // The state has changed (or this is the first time): note since when
        if (Load32(timer) == kNone || Load8(flag) != state)
        {
            Store8(flag, state);
            r3 = Now(ctx, base);
            Store32(timer, r3);
        }
        // Has it lasted long enough?
        uint32_t started = Load32(timer);
        r3 = Now(ctx, base);
        if (int32_t(r3 - started) >= int32_t(Load32(Load32(link + 16) + 528)))
        {
            // Then count it, and start again. There is one counter for each of the two states
            uint32_t counter = (Load8(flag) + 34696) * 4 + link;
            Store32(counter, Load32(counter) + 1);
            r3 = Now(ctx, base);
            Store32(timer, r3);
        }
    }
    // The most we have seen
    uint32_t peak = link + 138768;
    if (int32_t(bytes) > int32_t(Load32(peak)))
        Store32(peak, bytes);
    // The estimate: only goes up here, and only part of the way. "Part" is a half, a quarter, an eighth... (>>
    // shift)
    uint32_t smooth = link + 138772, value = Load32(smooth);
    if (value != kNone && int32_t(bytes) > int32_t(value))
    {
        uint32_t shift = Load32(Load32(link + 16) + 532) & 63;
        int32_t step = int32_t(bytes - value);
        // The CPU gives this for a shift of 32 or more; C++ doesn't say what happens then
        step = shift >= 32 ? (step >> 31) : (step >> shift);
        Store32(smooth, uint32_t(step) + value);
    }
    return r3;
})

// Sums up how good the connection and the game's speed are, for display.
//   In:  r3 out, four words
//   Out: +0 a tenth of the ping (5 to 50), +4 the ping's grade (1 good, 2, 3 bad), +8 the host's value while in a
//        game, +12 the frame rate's grade (sub_823B53B8). All 0 when not shown (0x827F1957)
// (name unconfirmed)
H3_REPLACE_INT(823B5468, network_quality_summary, {
    uint32_t out = ctx.r3.u32;
    // Start with nothing to show
    Store32(out, 0);
    uint32_t shown = Load8(0x827F1957);
    Store32(out + 4, 0);
    Store32(out + 8, 0);
    Store32(out + 12, 0);
    if (shown == 0)
        return out;
    GuestFrame frame(ctx, base, 32);
    // Is the network code up?
    uint32_t peers = Load32(kLifeCycle + 100);
    if (Load8(kLifeCycle) != 0 && peers != 0)
    {
        for (uint32_t i = 0, peer = peers + 4136; i < 32; ++i, peer += 4328)
        {
            // Look for the first connection that is in use
            if (Load32(peer - 1408) == 0 || Load8(peer) == 0)
                continue;
            int32_t ping = int32_t(Load32(peer - 1324));
            // Its ping (the time to the other console and back, in milliseconds) isn't known yet
            if (ping == -1)
                break;
            int32_t bar;
            if (ping <= 50)
                bar = 5;
            else if (ping >= 500)
                bar = 50;
            else
                bar = ping / 10;
            Store32(out, uint32_t(bar));
            // Its grade
            Store32(out + 4, ping < 150 ? 1u : ping < 200 ? 2u : 3u);
            break;
        }
    }
    uint32_t game = 0;
    bool live = false;
    if (Load8(kLifeCycle) != 0)
    {
        // Is there a session?
        uint32_t candidate = Load32(kLifeCycle + 88);
        if (Load32(candidate + 424440) != 0)
        {
            game = candidate;
            live = true;
        }
    }
    if (live)
    {
        // And a game running in it (states 4 to 9)?
        uint32_t state = Load32(game + 424440);
        if (state >= 4 && state < 10 && !True(Call(ctx, base, session_is_host, game)))
        {
            // The host sends how good its connection is, if it is known (bit 0)
            uint32_t host = game + 20232;
            if ((Load32(host + 403756) & 1) != 0)
            {
                uint32_t quality = host + 403716;
                uint32_t source = (Load32(quality + 40) & 1) != 0 ? quality + 44 : 0u;
                Store32(out + 8, Load32(source));
            }
        }
    }
    // And how smoothly the game runs here
    uint32_t result = Call(ctx, base, frame_rate_quality_get);
    Store32(out + 12, result);
    return result;
})

// Gives up on online requests that have taken too long.
//   In:  nothing (the state at 0x83090D40: +12 waiting, +16 since when)
//   Out: once the limit has passed: no longer waiting, and each of the four requests still in state 3 (waiting)
//        moves to 4 (failed, it seems)
// (name unconfirmed)
H3_REPLACE_INT(823C6020, online_session_timeout_check, {
    // Nothing waits
    if (Load8(kNetworkSaves + 12) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // How long has it been waiting?
    uint32_t started = Load32(kNetworkSaves + 16);
    uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    // Read these now, because the original does so before it compares
    uint32_t fixed = Load32(kClockIsHeld + 4), frozen = Load8(kClockIsHeld);
    if (int32_t(now - started) < int32_t(Load32(kNetworkSettings + 896)))  // the network connections
        return now;
    // Too long: stop waiting
    now = frozen != 0 ? fixed : Call(ctx, base, system_milliseconds);
    Store32(kNetworkSaves + 16, now);
    Store8(kNetworkSaves + 12, 0);
    // The four requests, 2336 bytes each
    for (uint32_t player : { 80u, 2416u, 4752u, 7088u })
        if (Load32(kNetworkSaves + player) == 3)
            Store32(kNetworkSaves + player, 4);
    return now;
})

// Tells whether a player is in the current game session and connected.
//   In:  r3 which player (0 to 15)
//   Out: r3 = 1 or 0; always 0 outside a session (states 4 to 9)
// (name unconfirmed)
H3_REPLACE_INT(8246C470, network_session_has_player, {
    uint32_t index = ctx.r3.u32;
    if (index == kNone)
        return 0;
    GuestFrame frame(ctx, base, 48);
    // The function writes the session's address to the stack
    uint32_t slot = frame.Address(0);
    Store32(slot, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, slot)))
        return 0;
    // Only while a game is running or about to
    uint32_t session = Load32(slot), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 10)
        return 0;
    // Which places for players are taken: one bit each
    uint32_t peers = session + 32, mask = Load32(peers + 4524);
    ctx.r5.u64 = mask;  // the leaf callees keep it there, as in the original
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    // Go through all consoles in the session
    while (peer != kNone)
    {
        // Is this one really connected (kinds 1 and 8), or our own? Otherwise its players don't count
        uint32_t entry = peer * 280 + peers, kind = Load32(entry + 76);
        if (kind != 8 && kind != 1 && peer != Load32(peers + 19060))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                // A console can have four players; take each one's bit away
                uint32_t bit = Load32(entry + 300 + i * 4);
                if (bit != kNone)
                    mask &= ~objects::ShiftBit(bit);
            }
        }
        ctx.r5.u64 = mask;
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    if (index > 15)
        // Is the bit still there?
        return 0;
    return (objects::ShiftBit(index) & mask) != 0 ? 1u : 0u;
})

// Gives a session player's record, if network_session_has_player would say yes.
//   In:  r3 which player
//   Out: r3 = the record (312 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(8246C9D0, network_session_get_player, {
    uint32_t index = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The function writes the session's address to the stack
    uint32_t slot = frame.Address(0);
    Store32(slot, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, slot)))
        return 0;
    // Only while a game is running or about to
    uint32_t session = Load32(slot), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 10)
        return 0;
    // From here on the same as network_session_has_player: the original has a copy of it
    uint32_t peers = session + 32, mask = Load32(peers + 4524);
    ctx.r5.u64 = mask;  // the leaf callees keep it there, as in the original
    // Go over all the other consoles in the game
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    while (peer != kNone)
    {
        uint32_t entry = peer * 280 + peers, kind = Load32(entry + 76);
        // This one isn't there any more, or not yet: its players don't count
        if (kind != 8 && kind != 1 && peer != Load32(peers + 19060))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                uint32_t bit = Load32(entry + 300 + i * 4);
                if (bit != kNone)
                    mask &= ~objects::ShiftBit(bit);
            }
        }
        ctx.r5.u64 = mask;
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    // Is our player still among those that are left?
    if ((objects::ShiftBit(index) & mask) == 0)
        return 0;
    // A player's record is 312 bytes
    return peers + 4528 + index * 312 + 32;
})

// Gives where the settings start (+4) in a session player's record.
//   In:  r3 which player
//   Out: r3 = record +4, or 0
// (name unconfirmed)
H3_REPLACE_INT(8246C698, network_session_get_player_entry, {
    uint32_t index = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The function writes the session's address to the stack
    uint32_t slot = frame.Address(0);
    Store32(slot, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, slot)))
        return 0;
    // Ask the question once...
    if (!True(Call(ctx, base, network_session_has_player, index)))
        return 0;
    uint32_t session = Load32(slot), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 10)
        return 0;
    // ... and then again: the original also has a copy of network_session_has_player here
    uint32_t peers = session + 32, mask = Load32(peers + 4524);
    ctx.r5.u64 = mask;  // the leaf callees keep it there, as in the original
    // Go over all the other consoles in the game
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    while (peer != kNone)
    {
        uint32_t entry = peer * 280 + peers, kind = Load32(entry + 76);
        // This one isn't there any more, or not yet: its players don't count
        if (kind != 8 && kind != 1 && peer != Load32(peers + 19060))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                uint32_t bit = Load32(entry + 300 + i * 4);
                if (bit != kNone)
                    mask &= ~objects::ShiftBit(bit);
            }
        }
        ctx.r5.u64 = mask;
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    // Is our player still among those that are left?
    if ((objects::ShiftBit(index) & mask) == 0)
        return 0;
    // A player's record is 312 bytes
    return peers + 4528 + index * 312 + 4;
})

// Gives +28 of a session player's record.
//   In:  r3 which player (its low 16 bits)
//   Out: r3 = the value, or NONE (name unconfirmed: "unit" is a guess)
H3_REPLACE_INT(8246BEB0, network_session_get_player_unit, {
    uint32_t index = ctx.r3.u32 & 0xFFFF;
    GuestFrame frame(ctx, base, 48);
    // The function writes the session's address to the stack
    uint32_t slot = frame.Address(0);
    Store32(slot, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, slot)))
        return kNone;
    // Only while a game is running or about to
    uint32_t session = Load32(slot), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 10)
        return kNone;
    // From here on the same as network_session_has_player: the original has a copy of it
    uint32_t peers = session + 32, mask = Load32(peers + 4524);
    ctx.r5.u64 = mask;  // the leaf callees keep it there, as in the original
    // Go over all the other consoles in the game
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    while (peer != kNone)
    {
        uint32_t entry = peer * 280 + peers, kind = Load32(entry + 76);
        // This one isn't there any more, or not yet: its players don't count
        if (kind != 8 && kind != 1 && peer != Load32(peers + 19060))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                uint32_t bit = Load32(entry + 300 + i * 4);
                if (bit != kNone)
                    mask &= ~objects::ShiftBit(bit);
            }
        }
        ctx.r5.u64 = mask;
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    // Is our player still among those that are left?
    if ((objects::ShiftBit(index) & mask) == 0)
        return kNone;
    // A player's record is 312 bytes
    return Load32(peers + 4528 + index * 312 + 28);
})

// Empties the 16 slots (4 groups of 4) of a session record.
// No recording calls this one, so it has never been checked against the original.
//   In:  r3 record; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(823BEF68, session_slots_clear, {
    uint32_t session = ctx.r3.u32;
    for (uint32_t group = 0; group < 4; ++group)
    {
        for (uint32_t slot = 0; slot < 4; ++slot)
        {
            // A slot is 160 bytes, a group 640
            uint32_t entry = session + 148 + group * 640 + slot * 160;
            // Empty already
            if (Load32(entry) == kNone)
                continue;
            Store32(entry, kNone);
            Store32(entry + 4, kNone);
            Store32(entry + 8, kNone);
            Store32(entry + 28, 0);
        }
    }
    return session;
})

// Sets a web address up with the default server name and path, and no other settings.
//   In:  r3 {+0, +4 name (32 characters), +36 path (260 characters), +296 to +308}
// (name unconfirmed)
H3_REPLACE_INT(823C4130, network_address_initialize, {
    uint32_t address = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(address, 0);
    // The default server name from the game's data. It can be cut off, so put a 0 at its end
    Call(ctx, base, csstrncpy, address + 4, 0x8204509Cu, 32u);
    Store8(address + 4 + 31, 0);
    // The same for the path
    Call(ctx, base, csstrncpy, address + 36, 0x820450A8u, 260u);
    Store8(address + 36 + 259, 0);
    // Four words of settings
    for (uint32_t i = 296; i <= 308; i += 4)
        Store32(address + i, 0);
    return address;
})

// Makes a message for the menus that asks for a screen to be opened.
//   In:  r3 request: the memory for it, 60 bytes and more
//        r4 name: which screen
//        r5 user: for which controller; 255 for nobody
//        r6 window: in which window
//        r7 above: over which screen, or where in the pile
//   Out: r3 = the message {+0 functions, +4 when, +8 kind (3), +12 name, +16 user, +20 window, .., +48 where the light was, +52 above, ..}
// (name unconfirmed)
H3_REPLACE_INT(82483240, screen_request_construct, {
    // The first word is the address of the object's functions (its C++ vtable). First that of the general kind of
    // request...
    uint32_t self = ctx.r3.u32, globals = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    Store32(self, 0x8204E480);
    // When it was made: the tick, if a game is running
    uint32_t id = globals != 0 && Load8(globals) != 0 ? Load32(globals + 12) : 0u;
    Store32(self + 4, id);
    Store32(self + 12, ctx.r4.u32);
    Store32(self + 16, ctx.r5.u32);
    Store32(self + 20, ctx.r6.u32);
    Store32(self + 24, 1);
    Store8(self + 28, 1);
    Store32(self + 52, ctx.r7.u32);
    // ... then that of this special one. That is how C++ builds objects
    Store32(self, 0x8204E48C);
    Store32(self + 8, 3);
    // Five handles: none
    for (uint32_t offset = 32; offset <= 48; offset += 4)
        Store32(self + offset, 0xFFFFFFFF);
    Store8(self + 56, 0);
    return self;
})

// Asks the console for a status and keeps the answer at 0x827FC368.
//   In:  nothing
//   Out: r3 = 1 when there is something new to handle
// (name unconfirmed: "sign-in" is a guess)
H3_REPLACE_INT(8208F5E0, online_signin_update, {
    GuestFrame frame(ctx, base, 64);
    uint32_t buffer = frame.Address(0);
    // Ask; 36 bytes of details go to the stack
    uint32_t answer = Call(ctx, base, network_get_own_address, buffer);
    // Nothing new: forget the old answer
    if (answer == 0 || answer == 1)
    {
        Store8(kTransportIsReady + 1, 0);
        Store64(kTransportIsReady + 40, 0);
        Store64(kTransportIsReady + 48, 0);
        Store32(kTransportIsReady + 56, 0);
    }
    else
    {
        Store8(kTransportIsReady + 1, 1);
        // 0x1C is bits 2, 3 and 4: three things that need more work
        if ((answer & 0x1C) != 0)
        {
            Store16(kTransportIsReady + 58, 4);
            Store32(kTransportIsReady + 40, Load32(buffer));
            Store16(kTransportIsReady + 56, 0);
        }
    }
    // Keep the details
    Call(ctx, base, memory_copy, kTransportIsReady + 2, buffer, 36u);
    return Load8(kTransportIsReady + 1);
})

// Checks that downloaded or saved content hasn't been changed, by its SHA-1 checksum.
//   In:  r3 content {+142 has a checksum, +143 checked already, +144 loaded}; r4 what it should be, or 0
//   Out: r3 = 1 when it matches. Each content is only checked once
// (name unconfirmed)
H3_REPLACE_INT(8221AFB8, content_check_signature, {
    uint32_t item = ctx.r3.u32, expected = ctx.r4.u32, same = 0;
    GuestFrame frame(ctx, base, 64);
    // Loaded, with a checksum, and not checked before
    if (Load8(item + 144) != 0 && Load8(item + 142) != 0 && Load8(item + 143) == 0)
    {
        // Finish the SHA-1 checksum (20 bytes) of what was loaded
        uint32_t digest = frame.Address(0);
        Call(ctx, base, XeCryptShaFinal, item, digest);
        if (expected != 0)
        {
            // Compare it byte by byte, up to the first difference
            int32_t difference = 0;
            for (uint32_t i = 0; i < 20; ++i)
            {
                difference = int32_t(Load8(expected + i)) - int32_t(Load8(digest + i));
                if (difference != 0)
                    break;
            }
            same = difference == 0 ? 1 : 0;
        }
        Store8(item + 143, 1);
    }
    return same;
})
