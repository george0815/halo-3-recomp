// Notes that are shown to players, and the caches for sounds and pictures: what is in them, what is still needed, and what can go.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(8221D6C0, block_unload_resources);
H3_GAME_FUNCTION(8229CCC0, teleporter_check_players);
H3_GAME_FUNCTION(8229CF40, teleporter_check_things);
H3_GAME_FUNCTION(8229D0C0, teleporter_check_vehicles);
H3_GAME_FUNCTION(822A02E0, game_event_find_text_for_player);
H3_GAME_FUNCTION(822A0630, note_show_to_user);
H3_GAME_FUNCTION(822AC8E0, cache_block_release);
H3_GAME_FUNCTION(822AD008, data_source_get_size);
H3_GAME_FUNCTION(822AD068, cache_block_is_needed);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // A cache: {table of its blocks, +4 size of a page (as a number of bits), .., +24 table of what is read now, .., +48 who knows the
    // sounds, +52 and who the pictures}. A block: 20 bytes {.., +2 (byte) bits, +3 (byte) how far it is, .., +6 (16 bits) what is done with
    // it: 0 = nothing special, 1 = useful, but may go out when the room is needed}
    constexpr uint32_t kBlockBytes = 20, kIsKept = 8, kIsReady = 3;

    constexpr uint32_t kNothing = 0, kMayGoOut = 1;

    // Is it a block that has to stay, and is nothing else done with it?
    bool HasToStay(uint32_t block) { return Load16(block + 6) == kNothing && (Load8(block + 2) & kIsKept) != 0; }

    // What functions that ask about a block get: {its handle, the block, +8 and +12 whom to ask}
    void DescribeBlock(uint32_t out, uint32_t cache, uint32_t handle)
    {
        Store32(out, handle);
        Store32(out + 4, Element(Load32(cache), handle, kBlockBytes));
        Store32(out + 8, Load32(cache + 48));
        Store32(out + 12, Load32(cache + 52));
    }
}

// One tick of a teleporter: sends what is inside of it to another one.
//   In:  r3 the teleporter {.., +96 its object, +100 ticks until it works again, +104 ticks until it says again that it is blocked, +108
//          (byte) something waits in it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229CB40, teleporter_update, {
    constexpr uint32_t kSecondsBetween = 4;
    enum { kNotPlayers = 1, kVehicles1 = 2, kVehicles2 = 4, kVehicles3 = 8, kThings = 16 };  // bits of the object's state
    const uint32_t teleporter = ctx.r3.u32;
    const auto Bits = [&]() {
        const uint32_t data = Data(ctx, Load32(teleporter + 96));
        return Load8(data + uint32_t(Short(data + 340)) + 6);
    };
    GuestFrame frame(ctx, base, 128 - 80);
    uint32_t result = teleporter;
    // It has to rest for a moment, for example after somebody went through
    if (const uint32_t wait = Load32(teleporter + 100); wait != 0)
        Store32(teleporter + 100, wait - 1);
    else
    {
        Store8(teleporter + 108, 0);
        if ((Bits() & kNotPlayers) == 0)
            result = Call(ctx, base, teleporter_check_players, teleporter);
        // In a network game the host decides the rest
        if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        {
            if ((Bits() & (kVehicles1 | kVehicles2 | kVehicles3)) != 0)
                result = Call(ctx, base, teleporter_check_vehicles, teleporter);
            if ((Bits() & kThings) != 0)
                result = Call(ctx, base, teleporter_check_things, teleporter);
        }
    }
    // While something waits, this runs down from four seconds, again and again
    if (Load8(teleporter + 108) == 0)
        Store32(teleporter + 104, 0);
    else if (const uint32_t left = Load32(teleporter + 104); left != 0)
        Store32(teleporter + 104, left - 1);
    else
        Store32(teleporter + 104, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)) * kSecondsBetween);
    return result;
})

// Shows a note on the screen of the player it is for, or of every player.
//   In:  r3 note {.., +12 player, or -1 for all, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229FDF8, note_show_to_players, {
    const uint32_t note = ctx.r3.u32, only = Load32(note + 12);
    GuestFrame frame(ctx, base, 128 - 80);
    // A player can be named in the note in several ways; then the text is another one
    const auto Show = [&](uint32_t player) {
        const uint32_t text = Call(ctx, base, game_event_find_text_for_player, player, note);
        return text == 0 ? 0 : Call(ctx, base, note_show_to_user, player, note, text);
    };
    if (only != kNone)
        return Show(only);
    const uint32_t search = frame.Address(0);  // {player, +4 table, +8 handle, +12 index}
    BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
    uint32_t result;
    while (True(result = Call(ctx, base, players_iterator_next_active, search)))
        Show(Load32(search + 8));
    return result;
})

// Counts how much of the cache for the data of the level is needed: for pieces that are in use, and for those that only have to stay.
//   In:  r3 cache; r4 where to put the bytes for those in use; r5 the same for those that stay
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822ABA70, sound_cache_count_needed, {
    const uint32_t cache = ctx.r3.u32, playsOut = ctx.r4.u32, heldOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t search = frame.Address(4), block = frame.Address(16);
    BeginTableSearch(search, Load32(cache));
    uint32_t plays = 0, held = 0;
    while (Call(ctx, base, data_iterator_next, search) != 0)
    {
        const uint32_t who = Load32(cache + 48);
        DescribeBlock(block, cache, Load32(search + 4));
        const uint32_t doing = Load16(Load32(block + 4) + 6);
        bool isHeld = HasToStay(Load32(block + 4));
        if (!isHeld && !True(Call(ctx, base, cache_block_is_needed, block)))
        {
            // Nobody uses it. A block that may go out still has its memory, so it counts as one that stays
            if (doing != kMayGoOut)
                continue;
            isHeld = true;
        }
        // Whole pages only
        const uint32_t bytes = CallMethod(ctx, base, who, 4, Load32(block)), page = ShiftBit(Load32(cache + 4));
        (isHeld ? held : plays) += (bytes + page - 1) & (0u - page);
    }
    Store32(playsOut, plays);
    Store32(heldOut, held);
    return 0;
})

// Gives how much of what a cache has to read is there already, for a progress bar.
//   In:  r3 cache {.., +84 (byte) not 0 = nothing to wait for, +88 how many bytes there are to read, +92 how many of them are there}
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(822ABD18, cache_get_progress, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing to wait for
    if (Load8(cache + 84) != 0 || Load32(cache + 88) == 0)
        return h3::native::objects::LoadFloat(kOne);
    const uint32_t search = frame.Address(20);
    BeginTableSearch(search, Load32(cache + 24));
    uint32_t read = Load32(cache + 92);
    // What is read at the moment: {.., +4 the block, +8 how many bytes of it are there}
    while (const uint32_t now = Call(ctx, base, data_iterator_next, search))
        if (HasToStay(Element(Load32(cache), Load32(now + 4), kBlockBytes)))
        {
            read += Load32(now + 8);
            std::atomic_thread_fence(std::memory_order_acq_rel);
        }
    const double part = Single(Single(double(int64_t(read))) / Single(double(int64_t(Load32(cache + 88)))));
    return float(ClampToUnit(part));
})

// Marks the blocks of a cache that have to stay, and counts how many bytes they have and how many of those are there.
//   In:  r3 cache {.., +88 and +92 the two counts}; r4 an object that says for each block whether it is needed
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822AC2F8, cache_keep_needed, {
    const uint32_t cache = ctx.r3.u32, judge = ctx.r4.u32;
    GuestFrame frame(ctx, base, 224 - 80);
    const uint32_t search = frame.Address(4), described = frame.Address(16), size = frame.Address(32);  // {.., +4 how many bytes}
    // Counts anew
    Store32(cache + 88, 0);
    Store32(cache + 92, 0);
    BeginTableSearch(search, Load32(cache));
    while (Call(ctx, base, data_iterator_next, search) != 0)
    {
        const uint32_t handle = Load32(search + 4), who = Load32(cache + 48);
        DescribeBlock(described, cache, handle);
        const uint32_t block = Load32(described + 4);
        if (!True(CallMethod(ctx, base, judge, 0, handle)))
        {
            Store8(block + 2, Load8(block + 2) & ~kIsKept);
            continue;
        }
        Store8(block + 2, Load8(block + 2) | kIsKept);
        if (!HasToStay(block))
            continue;
        // No answer counts as no bytes, but what is there is counted all the same
        const bool isKnown = True(CallMethod(ctx, base, who, 0, handle, size));
        Store32(cache + 88, (isKnown ? Load32(size + 4) : 0) + Load32(cache + 88));
        if (Load8(block + 3) >= kIsReady)
        {
            const uint32_t there = Call(ctx, base, data_source_get_size, described);
            Store32(cache + 92, there + Load32(cache + 92));
        }
    }
    return 0;
})

// Throws out the blocks of a cache that are on their way out.
//   In:  r3 cache
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822AC568, cache_release_unused, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, Load32(cache));
    while (Call(ctx, base, data_iterator_next, search) != 0)
    {
        // Only those that are marked for that
        const uint32_t handle = Load32(search + 4), block = Element(Load32(cache), handle, kBlockBytes);
        if (Load16(block + 6) != kMayGoOut)
            continue;
        // If something is in it, that goes first
        if (Load8(block + 3) >= kIsReady)
            Call(ctx, base, block_unload_resources, Load32(Load32(cache + 52)), handle);
        Call(ctx, base, cache_block_release, cache, handle);
    }
    return 0;
})

// Makes the memory of a cache larger or smaller.
//   In:  r3 memory {size of a page (as a number of bits), +4 who gives it, +8 the cache, +12 the memory, +16 its size}; r4 and r5 how many
//        bytes are needed, in two parts; r6 passed on; r7 (byte) not 0 = less than that is fine, too; r8 (byte) where to put whether there
//        is enough now, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822ACEB0, cache_memory_resize, {
    const uint32_t memory = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, passedOn = ctx.r6.u32, enoughOut = ctx.r8.u32;
    const bool lessIsFine = True(ctx.r7.u32);
    const uint32_t cache = Load32(memory + 8), page = ShiftBit(Load32(memory)), wanted = (page + first + second - 1) & (0u - page);
    GuestFrame frame(ctx, base, 144 - 80);
    const auto Resize = [&]() {
        // Not smaller than up to the end of the last entry
        uint32_t end = 0;
        if (Load32(cache + 72) != kNone)
        {
            const uint32_t last = Element(Load32(cache + 112), Load32(cache + 76), 24);  // {.., +4 how many pages, +8 the first page}
            end = Load32(last + 8) + Load32(last + 4);
        }
        const uint32_t by = Load32(cache + 60) & 63;
        if (wanted < (by > 31 ? 0 : end << by))
            return false;
        const uint32_t giver = Load32(memory + 4);
        if (!True(CallMethod(ctx, base, giver, 4, memory + 12, first, wanted, passedOn)))
            return false;
        if (!lessIsFine && Load32(memory + 16) < wanted)
            return false;
        const uint32_t pages = ShiftRight(Load32(memory + 16), Load32(memory));
        Store32(cache + 56, pages);
        // How many pages an entry has, on average, times 8; -1 when that can't be told
        uint32_t average = kNone;
        if (const uint32_t entries = Load32(cache + 112); pages != 0 && entries != 0)
        {
            const uint32_t most = Load32(entries + 32);
            average = (most != 0 ? pages / most : 0) * 8;
        }
        Store32(cache + 64, average);
        return true;
    };
    const bool isDone = Resize();
    if (enoughOut != 0)
        Store8(enoughOut, isDone && Load32(memory + 16) >= first + second);
    return isDone;
})
