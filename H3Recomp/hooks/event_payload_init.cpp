// In short: When a character wants to say something, the game fills in a small record, but not all
// of it: some bytes stay as they happened to be. This sets them to 0, so that it is the same every
// time.
//
// Zeroes the parts of an AI dialogue event record that the game leaves
// uninitialized (H3_NO_EVENT_PAYLOAD_FIX=1 turns this off).
//
// sub_8251E3B0(r3 record, r4 s16 type, r5 source, r6 target, r7, r8 s16,
// r9 payload) initializes an 80-byte dialogue event on its caller's stack
// (it sits with the AI dialogue code, ai_dialogue_get_involuntary_
// vocalization 8251E658; the queue below is the vocalization records,
// TLS 252; names unconfirmed). With a payload it copies the payload's 6 words into +16;
// without one (r9 = 0, as several callers pass) it writes only +16 and
// leaves +20..+39 holding whatever the stack held. +8 is stored as a
// halfword, so +10..+11 is never written either.
//
// The record is copied whole down a chain: sub_8251E898 -> sub_8251F900's
// 100-byte candidates (record at +20) -> sub_825205D0 -> sub_82523550's
// queue element (TLS 252 array, +40) -> at its tick sub_82524070's 52-byte
// struct -> sub_82352658, into the unit's speech record (at the unit's
// s16 +1022 offset, +12; the stale words at struct +0x20..+0x33). So stale stack bytes land
// in unit game state. Nothing was seen to read them (over a whole halo
// replay, zeroing them changed only those words), but they made film
// replays depend on what earlier code left on the stack: a decompiled
// replacement (H3Native) that leaves different bytes there than its
// original made halo's film differ from level time 5325 on. With them
// zeroed the replays no longer depend on it; the film references are
// recorded with this fix on.

#include "config/env.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>

PPC_FUNC_IMPL(__imp__sub_8251E3B0);
PPC_FUNC(sub_8251E3B0)
{
    static const bool off = h3::EnvFlag("H3_NO_EVENT_PAYLOAD_FIX");
    uint32_t record = ctx.r3.u32, payload = ctx.r9.u32;
    __imp__sub_8251E3B0(ctx, base);
    if (off)
        return;
    // The original has written most of the record. These two bytes it never writes
    h3::GuestRef<uint16_t>(record + 10) = 0;
    // And these 20 it only writes when there is something to go in there
    if (payload == 0)
        for (uint32_t offset = 20; offset < 40; offset += 4)
            h3::GuestRef<uint32_t>(record + offset) = 0;
}

// The same kind of hole in the multiplayer game engine events (names
// unconfirmed): sub_8229FEC0(r3 event, r4) copies a 40-byte event whole
// into TLS 100's 48-byte table at +0x14BE8 (+8). The events are built on
// the callers' stacks (about 70 call sites, most through sub_8224FC40),
// all storing +36 as a halfword and never writing +38..+39: struct padding
// that carried stale stack bytes into the game state (oddball_lr differed
// from its first tick whenever a decompiled replacement left other bytes
// there; the original's own leftovers were 0 in the film references).
// Zeroed on every copy.
PPC_FUNC_IMPL(__imp__sub_8229FEC0);
PPC_FUNC(sub_8229FEC0)
{
    static const bool off = h3::EnvFlag("H3_NO_EVENT_PAYLOAD_FIX");
    if (!off)
        h3::GuestRef<uint16_t>(ctx.r3.u32 + 38) = 0;
    __imp__sub_8229FEC0(ctx, base);
}

// The same in a projectile's target (names unconfirmed): sub_8234EBA0 fires
// a weapon's barrel. It builds the target {u32 object, s16 index} at +104 of
// its 9024-byte frame, loads it as 8 bytes and stores those at the new
// projectile's +380 (sub_82351588 says whether it has one), so the struct's
// last two bytes, never written, go into the object's +386. They held what
// earlier code had left on the stack (or the pellet count, when the function
// had converted it there): Floodgate's replays differed from level time 2379
// on with the time spent in the menus. The target's readers seen use only the
// object and the index.
// Zeroed before the call: only this function's own code writes there
// (sub_8251C360, which also gets the address, sets the object alone).
PPC_FUNC_IMPL(__imp__sub_8234EBA0);
PPC_FUNC(sub_8234EBA0)
{
    static const bool off = h3::EnvFlag("H3_NO_EVENT_PAYLOAD_FIX");
    if (!off)
        h3::GuestRef<uint16_t>(ctx.r1.u32 - 9024 + 110) = 0;
    __imp__sub_8234EBA0(ctx, base);
}
