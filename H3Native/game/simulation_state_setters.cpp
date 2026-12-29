// Small functions that change the state of the simulation. They come from many places: random numbers, sets of bits,
// the network's statistics, the main loop's flags, a hash table, a few fields of objects and actors.
//
// Random numbers in the game aren't really random: each one is worked out from the last (the "seed"), so a saved film
// that starts with the same seed plays the same again. It only does so if every number is drawn at the same moment.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82280130, list16_find_last_used);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;
    using objects::LoadS8;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0

    // The next seed. The two numbers are well known ("linear congruential generator")
    uint32_t RandomNext(uint32_t seed) { return seed * 0x0019660Du + 0x3C6EF35Fu; }

    // A game is running: globals, flashlights allowed (+63520), not initializing (+0), a map loaded (+1).
    bool GameRunning(uint32_t globals)
    {
        return globals != 0 && Load8(globals + 63520) != 0 && Load8(globals) == 0 && Load8(globals + 1) != 0;
    }
}

// Draws as many random numbers as the pushes in some requests stand for, so that films stay in step.
//   In:  r3 requests {+8 which of the 16 are in use, one bit each; 116 bytes each with two numbers at +28 and +32}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821B98B8, requests_random_seed_advance, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves a register on the stack
    Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    const uint32_t globals = TlsSlot(ctx, tls::kGameGlobals), requests = ctx.r3.u32;
    // Only in the campaign (1)
    if (!GameRunning(globals) || Load32(globals + 16) != 1)
        return requests;
    uint32_t seedAddress = TlsSlot(ctx, tls::kRandomState), seed = Load32(seedAddress), steps = 0;
    const double zero = Real(kZero);
    for (uint32_t i = 0; i < 16; i++)
    {
        if ((Load32(requests + 8) & (1u << i)) == 0)
            continue;
        const double first = Real(requests + i * 116 + 32), second = Real(requests + i * 116 + 28);
        // 1 or 2 for the sign of the first number, plus 4 or 8 for that of the second
        uint32_t count = (first > zero ? 1u : first < zero ? 2u : 0u) | (second > zero ? 4u : 8u);
        steps += count;
        while (count-- != 0)
            seed = RandomNext(seed);
    }
    if (steps != 0)
        Store32(seedAddress, seed);
    return requests;
})

// Turns on the bits for some lists of numbers: ranges in a table, and single ones.
//   In:  r3 owner; r4 record; r5 the bits; r6 first entry; r7 row; r8 ranges {address, how many}; r9 numbers {the
//        same}
//   Out: r3 = 1 when there was anything to do, else 0
// (name unconfirmed)
H3_REPLACE_INT(822AFF48, index_ranges_to_bits, {
    const uint32_t sp = ctx.r1.u32, bits = ctx.r5.u32, ranges = ctx.r8.u32, list = ctx.r9.u32;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 6; i++)
        Store64(sp - 56 + i * 8, registers[i]->u64);
    Store32(sp - 8, uint32_t(ctx.lr));
    const uint32_t record = Load32(ctx.r3.u32 + 68) + (ctx.r4.u32 << 5), row = ctx.r7.u32 * 2;
    const uint32_t any = int32_t(Load32(ranges + 4)) > 0 || int32_t(Load32(list + 4)) > 0 ? 1 : 0;
    // Turn on one bit of a word
    auto set = [&](uint32_t word, uint32_t bit) { Store32(word, Load32(word) | (1u << bit)); };
    for (int32_t i = 0; i < int32_t(Load32(ranges + 4)); i += 2)
    {
        // A range has two bounds, which are places in the record's table
        const uint32_t pair = Load32(ranges) + uint32_t(i) * 4, table = Load32(record + 24);
        const uint32_t low = uint32_t(int32_t(int16_t(Load32(pair)))) + row + ctx.r6.u32;
        const uint32_t high = uint32_t(int32_t(int16_t(Load32(pair + 4)))) + row + ctx.r6.u32;
        const int32_t from = Load16(low * 2 + table), to = Load16(high * 2 + table);
        for (int32_t value = from; value <= to; value++)
        {
            // Between them the table is used once more. (index >> 3) without its lowest two bits is the address of
            // the word
            uint32_t index = Load16((uint32_t(int32_t(int16_t(value))) + row) * 2 + Load32(record + 24));
            set(bits + ((index >> 3) & 0x1FFFFFFC), index & 31);
        }
    }
    for (int32_t i = 0; i < int32_t(Load32(list + 4)); i++)
    {
        // The single ones: >> 5 picks the word (32 bits in each), & 31 the bit
        int32_t index = int32_t(Load32(Load32(list) + uint32_t(i) * 4));
        set(bits + uint32_t(index >> 5) * 4, uint32_t(index) & 31);
    }
    return any;
})

// Draws one of several things at random; one with twice the weight comes up twice as often.
//   In:  r3 how many; r4 the things (28 bytes each, +24 weight)
//   Out: r3 = which one, or -1 without any
// (name unconfirmed)
H3_REPLACE_INT(82263AF8, weighted_index_pick, {
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = ctx.r3.s32;
    // Nothing to draw: there is none, or only one
    if (count <= 1)
        return count == 1 ? 0u : kNone;
    auto weight = [&](int32_t i) { return Real(ctx.r4.u32 + uint32_t(i) * 28 + 24); };
    double total = Real(kZero), running = total;
    // All weights together
    for (int32_t i = 0; i < count; i++)
        total = Single(weight(i) + total);
    // The next random number. Only its upper 16 bits are used
    const uint32_t seedAddress = TlsSlot(ctx, tls::kRandomState), seed = RandomNext(Load32(seedAddress));
    Store32(seedAddress, seed);
    Store64(ctx.r1.u32 - 16, seed >> 16);
    // Make that 0 to 1, and then a part of all weights together
    const double roll = Single(Single(Single(double(seed >> 16)) * Real(kRandomToUnit)) * total);
    for (int32_t i = 0; i < count; i++)
    {
        // Go through them, adding up the weights, until that is past the number
        running = Single(weight(i) + running);
        if (!(roll > running) || i == count - 1)
            return uint32_t(i);
    }
    return kNone;
})

// Works out three percentages for a connection: how many of the last 128 packets were sent, came late, and so on.
//   In:  r3 session; r4, r5 and r6 where to put them
//   Out: r3 = the address of one of the histories
// (name unconfirmed: what each history stands for isn't known)
H3_REPLACE_INT(823D91D0, bit_history_percentages, {
    const uint32_t sp = ctx.r1.u32, histories = ctx.r3.u32 + 0x20000 + 7488;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 5; i++)
        Store64(sp - 48 + i * 8, registers[i]->u64);
    Store32(sp - 8, uint32_t(ctx.lr));
    // A history has one bit for each packet. Count those that are on
    auto percent = [&](uint32_t address) {
        int set = 0;
        for (uint32_t i = 0; i < 16; i += 4)
            set += std::popcount(Load32(address + i));
        return set * 100 / 128;
    };
    // For two of the numbers there are two histories: take the larger
    int first = percent(histories + 64), even = std::max({ 0, percent(histories), percent(histories + 32) });
    int odd = std::max({ 0, percent(histories + 16), percent(histories + 48) });
    Store32(ctx.r4.u32, uint32_t(first));
    Store32(ctx.r5.u32, uint32_t(odd));
    Store32(ctx.r6.u32, uint32_t(even));
    return histories + 64;
})

// Puts a value into the multiplayer game's small table of keys and values.
//   In:  r3 address of the key; r4 the value {+4, +8}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820A6118, key_table_entry_set, {
    const uint32_t keyAt = ctx.r3.u32, valueAt = ctx.r4.u32;
    constexpr uint32_t kMultiplayer = 2,
                       kTable = kFilmStates + 4;  // the entries have 24 bytes {+0 and +4 the value, +12 the key, +22 0, +23 it is in use}
    GuestFrame frame(ctx, base, 16);
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    if (!GameRunning(game) || Load32(game + 16) != kMultiplayer || !True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    // Find a place for it. The original asks for the same place three times
    if (Call(ctx, base, list16_find_last_used, kTable) != kNone)
    {
        const uint32_t entry = kTable + Call(ctx, base, list16_find_last_used, kTable) * 24;
        Store32(entry, Load32(valueAt + 4));
        Store32(entry + 4, Load32(valueAt + 8));
        Store32(entry + 12, Load32(keyAt));
        const uint32_t sameEntry = kTable + Call(ctx, base, list16_find_last_used, kTable) * 24;
        Store8(sameEntry + 22, 0);
        Store8(sameEntry + 23, 1);
    }
    Store8(kFilmStates + 396, 0);
    return ctx.r3.u32;
})

// Decides whether an event may be sent on.
//   In:  r3 address of the answer (one byte); r4 filter {+8 kinds it stops, +72 how many}; r5 the event's kind
//   Out: r3 as it came; the answer is 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82260998, event_filter_check, {
    // Eight kinds are never sent. (They are hashes of names)
    const uint32_t fixed[] = { 13535u << 16 | 21652, 12280u << 16 | 49516, 12280u << 16 | 49517, 12280u << 16 | 49519,
        uint32_t(-21179) << 16 | 54337, 14577u << 16 | 10093, 22412u << 16 | 61264, 28301u << 16 | 5691 };
    const uint32_t id = ctx.r5.u32, filter = ctx.r4.u32;
    Store8(ctx.r3.u32, 1);
    const bool blocked = std::find(std::begin(fixed), std::end(fixed), id) != std::end(fixed);
    if (blocked)
        Store8(ctx.r3.u32, 0);
    // Nor is one that the filter stops
    const int32_t count = int32_t(Load32(filter + 72));
    for (int32_t i = 0; i < count; i++)
        if (Load32(filter + 8 + uint32_t(i) * 4) == id)
        {
            Store8(ctx.r3.u32, 0);
            break;
        }
    return ctx.r3.u32;
})

// Fills a player's traits with "unchanged", for rules that don't change anything.
//   In:  r3 traits (36 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82264088, player_traits_set_unchanged, {
    for (uint32_t i = 0; i < 36; i++)
    {
        // That is 0 for most, 5 for four of them, and -2 (0xFE) for two
        const uint8_t value = i == 3 || i == 4 || i == 5 || i == 7 ? 5 : i == 18 || i == 19 ? 0xFE : 0;
        // These three are numbers of 16 bits
        if (i == 16 || i == 32 || i == 34)
            Store16(ctx.r3.u32 + i++, 0);
        else
            Store8(ctx.r3.u32 + i, value);
    }
    return ctx.r3.u32;
})

// Makes the main loop forget what it was asked to do with the level's pieces.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821AA2E8, main_pending_flags_clear, {
    for (uint32_t i = 0; i < 2; i++)
        // Two requests, each with a number...
        if (Load8(kMainRequests + 77 + i) != 0)
        {
            Store8(kMainRequests + 77 + i, 0);
            Store32(kMainRequests + 92 + i * 4, kNone);
        }
    // ... and one with four sets of bits
    if (Load8(kMainRequests + 82) != 0)
    {
        Store8(kMainRequests + 82, 0);
        for (uint32_t i = 100; i < 116; i += 4)
            Store32(kMainRequests + i, 0);
    }
    return ctx.r3.u32;
})

// Sets which part of a stream (data that is read piece by piece) is looked at.
//   In:  r3 stream; r4 where to put a copy {start, size}; r5 size
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821B2C28, stream_window_set, {
    const uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32, size = ctx.r5.u32;
    const uint32_t start = Load32(stream + 0x2ACC0), rest = Load32(stream + 0x2ACC4);
    // The original builds it on the stack first
    Store32(sp - 12, size);
    Store32(sp - 8, start);
    Store32(sp - 4, rest);
    Store32(sp - 16, start);
    // Write it into the stream, and give the caller a copy
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        Store32(to, start);
        Store32(to + 4, size);
    }
    return stream;
})

// Makes the part that is looked at as large as possible: up to what is loaded, but not past the limit.
//   In:  r3 stream; r4 where to put a copy {start, size}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821B2C60, stream_window_advance, {
    const uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32;
    const uint32_t filled = Load32(stream + 0x2ACCC) + Load32(stream + 0x2ACC8);
    const uint32_t end = std::min(filled, Load32(stream + 0x2ACD8)), start = Load32(stream + 0x2ACC0);
    // The original builds it on the stack first
    Store32(sp - 16, start);
    Store32(sp - 12, end - start);
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        Store32(to, start);
        Store32(to + 4, end - start);
    }
    return stream;
})

// Turns on a flag of the cameras ("observer globals"), except when a film or a network client runs.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed: what the flag means isn't known)
H3_REPLACE_INT(82202E88, observer_globals_byte_3878_set, {
    // +20 of the game globals says how the game runs; 2 to 5 don't need this
    const int32_t kind = LoadS8(TlsSlot(ctx, tls::kGameGlobals) + 20);
    if (kind < 2 || kind > 5)
        Store8(TlsSlot(ctx, tls::kObservers) + 3878, 1);
    return ctx.r3.u32;
})

// Turns on flag 0x10 of the campaign's scoring when 0x400 is among the flags given.
//   In:  r3 flags
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82219288, campaign_metagame_flag_4_set, {
    if ((ctx.r3.u32 & 0x400) != 0)
    {
        const uint32_t flags = TlsSlot(ctx, tls::kCampaignScore) + 9260;
        Store32(flags, Load32(flags) | 0x10);
    }
    return ctx.r3.u32;
})

// Has something happen in a cutscene after some time: puts it into one of four places.
//   In:  r3 what; f1 after how many seconds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223F9F8, delayed_index_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t what = ctx.r3.u32;
    constexpr uint32_t kPlaces = 4;
    const uint32_t places = TlsSlot(ctx, tls::kCinematics) + 8;
    // Find a free place (0xFFFF). Each has 6 bytes {what, a timer}
    uint32_t number = 0;
    while (number < kPlaces && Load16(places + number * 6) != 0xFFFF)
        number++;
    if (number == kPlaces)
        return what;
    Store16(places + number * 6, what);
    // Seconds times ticks per second, plus a half to round to the nearest
    const uint32_t rate = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4), scratch = ctx.r1.u32 - 16;
    Store64(scratch, int32_t(rate));
    const uint32_t ticks = ToWhole(Single(ToReal(rate) * ctx.f1.f64 + Real(kHalf)));
    Store32(scratch, ticks);
    // The timer counts up to 0, so it starts below that
    Store16(places + number * 6 + 2, 0 - ticks);
    return what;
})

// Repairs a hash table after it has been copied to another place in memory (when a saved game is loaded).
//   In:  r3 table {+32 how many lists, +36 how many elements, +40 their size, +56 where the elements were, +60 the first free one, +64 the
//          first of each list}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82286FB0, hash_table_relocate, {
    const uint32_t table = ctx.r3.u32;
    // The elements come after the lists. Each has 12 bytes more than its size, and +8 leads to the next one
    const uint32_t elements = table + (Load32(table + 32) + 16) * 4, bytesEach = Load32(table + 40) + 12;
    // An address that led into the old place: work out which element it was, and count from the new place
    const auto Repair = [&](uint32_t at) {
        const uint32_t address = Load32(at), each = Load32(table + 40) + 12;
        if (address != 0)
            Store32(at, (address - Load32(table + 56)) / each * each + elements);
    };
    // First the lists, then that of the free elements, then each element's link to the next
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table + 32)); i++)
        Repair(table + 64 + i * 4);
    Repair(table + 60);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table + 36)); i++)
        Repair(elements + 8 + i * bytesEach);
    Store32(table + 56, elements);
    return table;
})

// Something has ended a character's jump before it left the ground. What the number is for isn't known.
//   In:  r3 object
//   Out: r3 = 1; +1704 is 1.0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82382348, motor_task_biped_ground_jump_interrupted, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    StoreFloat(data + 1704, Real(kOne));
    return 1;
})

// Lets a script's thread go on that was waiting.
//   In:  r3 thread (1316 bytes each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824FBDF0, hs_thread_wait_clear, {
    const uint32_t element = TlsElement(ctx, tls::kScriptThreads, ctx.r3.u32, 1316);
    const uint8_t flags = Load8(element + 29);
    Store32(element + 8, 0);
    // 0xC0 is both upper flags; 0x3F keeps the lower six
    if ((flags & 0x80) == 0)
        Store8(element + 29, uint8_t(0xC0 | (flags & 0x3F)));
    return ctx.r3.u32;
})

// Copies one number from one record to another.
//   In:  r3 to (+36); r4 from (+4)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8252AC08, record_real_36_copy, {
    StoreFloat(ctx.r3.u32 + 36, Real(ctx.r4.u32 + 4));
    return ctx.r3.u32;
})

// Begins to fight from a vehicle.
//   In:  r4 the behavior's state {+36 it keeps going: cleared}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "vehicle_fight")
H3_REPLACE_INT(825404D8, behavior_vehicle_fight_begin, {
    Store8(ctx.r4.u32 + 36, 0);
    return 1;
})

// Turns a number with a point into a whole one of 16 bits.
//   In:  r5 from (+4); r6 to (+2)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82565048, real_to_short_2, {
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t value = TruncateToInt32(Real(ctx.r5.u32 + 4));
    // The original leaves this on the stack too
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(value)));
    Store16(ctx.r6.u32 + 2, uint16_t(value));
    return 1;
})

// Makes an order for an actor to look in a direction for two seconds.
//   In:  r3 actor; r4 unit; r5 the direction {+4, +8 two angles}; r6 where to put the order
//   Out: r3 = 1, or 0 when the unit is the actor's own and sits in a vehicle
// (name unconfirmed)
H3_REPLACE_INT(82566708, look_order_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (ctx.r4.u32 == Load32(actor + 20) && Load32(actor + 904) != kNone)
        return 0;
    const uint32_t order = ctx.r6.u32, source = ctx.r5.u32, sp = ctx.r1.u32;
    // 0xE0 is bits 5 to 7, which say what kind of order it is: 5
    Store16(order + 6, uint16_t((Load16(order + 6) & ~0xE0) | 0xA0));
    Store16(order + 8, 0);
    StoreFloat(order + 12, Real(source + 4));
    StoreFloat(order + 16, Real(source + 8));
    const int32_t rate = LoadS16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(sp - 16, uint64_t(int64_t(rate)));
    // 2 seconds times ticks per second, plus a half to round to the nearest
    const uint32_t ticks = uint32_t(TruncateToInt32(
        Single(Single(double(rate)) * Real(kRealTwo) + Real(kHalf))));
    Store32(sp - 16, ticks);
    Store16(order + 2, uint16_t(ticks));
    return 1;
})
