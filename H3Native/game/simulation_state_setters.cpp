// Small functions that change the state of the simulation. They come from many places: random numbers, sets of bits,
// the network's statistics, the main loop's flags, a hash table, a few fields of objects and actors.
//
// Random numbers in the game aren't really random: each one is worked out from the last (the "seed"), so a saved film
// that starts with the same seed plays the same again. It only does so if every number is drawn at the same moment.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_82280130);  // the last used entry of 16 (reads only)

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::Store64;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kRandomSeedSlot = 700;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRandomScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kKeyTable = 0x82F02E40;  // a table of keys
    constexpr uint32_t kMainGlobals = 0x82948F78;  // the main loop: what was asked of it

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
H3_REPLACE_STORES(821B98B8, requests_random_seed_advance, {
    StoreOverlay memory(stores);
    // The original leaves a register on the stack
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals), requests = ctx.r3.u32;
    // Only in the campaign (1)
    if (!GameRunning(globals) || Load32(globals + 16) != 1)
        return requests;
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot), seed = Load32(seedAddress), steps = 0;
    double zero = double(objects::LoadFloat(kRealZero));
    for (uint32_t i = 0; i < 16; i++)
    {
        if ((Load32(requests + 8) & (1u << i)) == 0)
            continue;
        double first = double(objects::LoadFloat(requests + i * 116 + 32)), second = double(objects::LoadFloat(requests + i * 116 + 28));
        // 1 or 2 for the sign of the first number, plus 4 or 8 for that of the second
        uint32_t count = (first > zero ? 1u : first < zero ? 2u : 0u) | (second > zero ? 4u : 8u);
        steps += count;
        while (count-- != 0)
            seed = RandomNext(seed);
    }
    if (steps != 0)
        memory.Store32(seedAddress, seed);
    return requests;
})

// Turns on the bits for some lists of numbers: ranges in a table, and single ones.
//   In:  r3 owner; r4 record; r5 the bits; r6 first entry; r7 row; r8 ranges {address, how many}; r9 numbers {the
//        same}
//   Out: r3 = 1 when there was anything to do, else 0
// (name unconfirmed)
H3_REPLACE_STORES(822AFF48, index_ranges_to_bits, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, bits = ctx.r5.u32, ranges = ctx.r8.u32, list = ctx.r9.u32;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 6; i++)
        Store64(memory, sp - 56 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t record = memory.Load32(ctx.r3.u32 + 68) + (ctx.r4.u32 << 5), row = ctx.r7.u32 * 2;
    uint32_t any = int32_t(memory.Load32(ranges + 4)) > 0 || int32_t(memory.Load32(list + 4)) > 0 ? 1 : 0;
    // Turn on one bit of a word
    auto set = [&](uint32_t word, uint32_t bit) { memory.Store32(word, memory.Load32(word) | (1u << bit)); };
    for (int32_t i = 0; i < int32_t(memory.Load32(ranges + 4)); i += 2)
    {
        // A range has two bounds, which are places in the record's table
        uint32_t pair = memory.Load32(ranges) + uint32_t(i) * 4, table = memory.Load32(record + 24);
        uint32_t low = uint32_t(int32_t(int16_t(memory.Load32(pair)))) + row + ctx.r6.u32;
        uint32_t high = uint32_t(int32_t(int16_t(memory.Load32(pair + 4)))) + row + ctx.r6.u32;
        int32_t from = memory.Load16(low * 2 + table), to = memory.Load16(high * 2 + table);
        for (int32_t value = from; value <= to; value++)
        {
            // Between them the table is used once more. (index >> 3) without its lowest two bits is the address of
            // the word
            uint32_t index = memory.Load16((uint32_t(int32_t(int16_t(value))) + row) * 2 + memory.Load32(record + 24));
            set(bits + ((index >> 3) & 0x1FFFFFFC), index & 31);
        }
    }
    for (int32_t i = 0; i < int32_t(memory.Load32(list + 4)); i++)
    {
        // The single ones: >> 5 picks the word (32 bits in each), & 31 the bit
        int32_t index = int32_t(memory.Load32(memory.Load32(list) + uint32_t(i) * 4));
        set(bits + uint32_t(index >> 5) * 4, uint32_t(index) & 31);
    }
    return any;
})

// Draws one of several things at random; one with twice the weight comes up twice as often.
//   In:  r3 how many; r4 the things (28 bytes each, +24 weight)
//   Out: r3 = which one, or -1 without any
// (name unconfirmed)
H3_REPLACE_STORES(82263AF8, weighted_index_pick, {
    int32_t count = ctx.r3.s32;
    // Nothing to draw: there is none, or only one
    if (count <= 1)
        return count == 1 ? 0u : kNone;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto weight = [&](int32_t i) { return double(memory.LoadFloat(ctx.r4.u32 + uint32_t(i) * 28 + 24)); };
    double total = double(memory.LoadFloat(kRealZero)), running = total;
    // All weights together
    for (int32_t i = 0; i < count; i++)
        total = Single(weight(i) + total);
    if (std::isnan(total))
        return std::nullopt;
    // The next random number. Only its upper 16 bits are used
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot), seed = RandomNext(memory.Load32(seedAddress));
    memory.Store32(seedAddress, seed);
    Store64(memory, ctx.r1.u32 - 16, seed >> 16);
    // Make that 0 to 1, and then a part of all weights together
    double roll = Single(Single(Single(double(seed >> 16)) * double(memory.LoadFloat(kRandomScale))) * total);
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
H3_REPLACE_STORES(823D91D0, bit_history_percentages, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, histories = ctx.r3.u32 + 0x20000 + 7488;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 5; i++)
        Store64(memory, sp - 48 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    // A history has one bit for each packet. Count those that are on
    auto percent = [&](uint32_t address) {
        int set = 0;
        for (uint32_t i = 0; i < 16; i += 4)
            set += std::popcount(memory.Load32(address + i));
        return set * 100 / 128;
    };
    // For two of the numbers there are two histories: take the larger
    int first = percent(histories + 64), even = std::max({ 0, percent(histories), percent(histories + 32) });
    int odd = std::max({ 0, percent(histories + 16), percent(histories + 48) });
    memory.Store32(ctx.r4.u32, uint32_t(first));
    memory.Store32(ctx.r5.u32, uint32_t(odd));
    memory.Store32(ctx.r6.u32, uint32_t(even));
    return histories + 64;
})

// Puts a value into the multiplayer game's small table of keys and values.
//   In:  r3 address of the key; r4 the value {+4, +8}
//   Out: r3 = the entry's number, or -1 when it is full; as it came outside a running multiplayer game
// (name unconfirmed)
H3_REPLACE_STORES(820A6118, key_table_entry_set, {
    StoreOverlay memory(stores);
    uint32_t key = ctx.r3.u32, values = ctx.r4.u32, globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 96);
    // Only in multiplayer (2)
    if (!GameRunning(globals) || Load32(globals + 16) != 2)
        return key;
    if ((Call(ctx, base, sub_820807A0) & 0xFF) == 0)
        return 0;
    // Find a place for it
    uint32_t index = Call(ctx, base, sub_82280130, kKeyTable + 4);
    if (index != kNone)
    {
        uint32_t entry = kKeyTable + 4 + index * 24;
        memory.Store32(entry + 0, memory.Load32(values + 4));
        memory.Store32(entry + 4, memory.Load32(values + 8));
        memory.Store32(entry + 12, memory.Load32(key));
        memory.Store8(entry + 22, 0);
        // In use now
        memory.Store8(entry + 23, 1);
    }
    memory.Store8(kKeyTable + 396, 0);
    return index;
})

// Decides whether an event may be sent on.
//   In:  r3 address of the answer (one byte); r4 filter {+8 kinds it stops, +72 how many}; r5 the event's kind
//   Out: r3 as it came; the answer is 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82260998, event_filter_check, {
    // Eight kinds are never sent. (They are hashes of names)
    const uint32_t fixed[] = { 13535u << 16 | 21652, 12280u << 16 | 49516, 12280u << 16 | 49517, 12280u << 16 | 49519,
        uint32_t(-21179) << 16 | 54337, 14577u << 16 | 10093, 22412u << 16 | 61264, 28301u << 16 | 5691 };
    uint32_t id = ctx.r5.u32, filter = ctx.r4.u32;
    stores.Store8(ctx.r3.u32, 1);
    bool blocked = std::find(std::begin(fixed), std::end(fixed), id) != std::end(fixed);
    if (blocked)
        stores.Store8(ctx.r3.u32, 0);
    int32_t count = int32_t(Load32(filter + 72));
    // Can't be right: let the original function handle it
    if (count > 0x10000)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
        if (Load32(filter + 8 + uint32_t(i) * 4) == id)
        {
            stores.Store8(ctx.r3.u32, 0);
            break;
        }
    return ctx.r3.u32;
})

// Fills a player's traits with "unchanged", for rules that don't change anything.
//   In:  r3 traits (36 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82264088, player_traits_set_unchanged, {
    for (uint32_t i = 0; i < 36; i++)
    {
        // That is 0 for most, 5 for four of them, and -2 (0xFE) for two
        uint8_t value = i == 3 || i == 4 || i == 5 || i == 7 ? 5 : i == 18 || i == 19 ? 0xFE : 0;
        // These three are numbers of 16 bits
        if (i == 16 || i == 32 || i == 34)
            stores.Store16(ctx.r3.u32 + i++, 0);
        else
            stores.Store8(ctx.r3.u32 + i, value);
    }
    return ctx.r3.u32;
})

// Makes the main loop forget what it was asked to do with the level's pieces.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821AA2E8, main_pending_flags_clear, {
    for (uint32_t i = 0; i < 2; i++)
        // Two requests, each with a number...
        if (Load8(kMainGlobals + 77 + i) != 0)
        {
            stores.Store8(kMainGlobals + 77 + i, 0);
            stores.Store32(kMainGlobals + 92 + i * 4, kNone);
        }
    // ... and one with four sets of bits
    if (Load8(kMainGlobals + 82) != 0)
    {
        stores.Store8(kMainGlobals + 82, 0);
        for (uint32_t i = 100; i < 116; i += 4)
            stores.Store32(kMainGlobals + i, 0);
    }
    return ctx.r3.u32;
})

// Sets which part of a stream (data that is read piece by piece) is looked at.
//   In:  r3 stream; r4 where to put a copy {start, size}; r5 size
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821B2C28, stream_window_set, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32, size = ctx.r5.u32;
    uint32_t start = memory.Load32(stream + 0x2ACC0), rest = memory.Load32(stream + 0x2ACC4);
    // The original builds it on the stack first
    memory.Store32(sp - 12, size);
    memory.Store32(sp - 8, start);
    memory.Store32(sp - 4, rest);
    memory.Store32(sp - 16, start);
    // Write it into the stream, and give the caller a copy
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        memory.Store32(to, start);
        memory.Store32(to + 4, size);
    }
    return stream;
})

// Makes the part that is looked at as large as possible: up to what is loaded, but not past the limit.
//   In:  r3 stream; r4 where to put a copy {start, size}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821B2C60, stream_window_advance, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32;
    uint32_t filled = memory.Load32(stream + 0x2ACCC) + memory.Load32(stream + 0x2ACC8);
    uint32_t end = std::min(filled, memory.Load32(stream + 0x2ACD8)), start = memory.Load32(stream + 0x2ACC0);
    // The original builds it on the stack first
    memory.Store32(sp - 16, start);
    memory.Store32(sp - 12, end - start);
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        memory.Store32(to, start);
        memory.Store32(to + 4, end - start);
    }
    return stream;
})

// Turns on a flag of the cameras ("observer globals"), except when a film or a network client runs.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed: what the flag means isn't known)
H3_REPLACE_STORES(82202E88, observer_globals_byte_3878_set, {
    // +20 of the game globals says how the game runs; 2 to 5 don't need this
    int32_t kind = objects::LoadS8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20);
    if (kind < 2 || kind > 5)
        stores.Store8(objects::TlsSlot(ctx, 716) + 3878, 1);
    return ctx.r3.u32;
})

// Turns on flag 0x10 of the campaign's scoring when 0x400 is among the flags given.
//   In:  r3 flags
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82219288, campaign_metagame_flag_4_set, {
    if ((ctx.r3.u32 & 0x400) != 0)
    {
        uint32_t flags = objects::TlsSlot(ctx, 196) + 9260;
        stores.Store32(flags, Load32(flags) | 0x10);
    }
    return ctx.r3.u32;
})

// Has something happen in a cutscene after some time: puts it into one of four places.
//   In:  r3 what; f1 after how many seconds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8223F9F8, delayed_index_add, {
    uint32_t entries = objects::TlsSlot(ctx, 184) + 8, slot = 0;
    // Find a free place (0xFFFF)
    while (slot < 4 && Load16(entries + slot * 6) != 0xFFFF)
        slot++;
    if (slot == 4)
        return ctx.r3.u32;
    if (ppc::FlushModeOn() || std::isnan(ctx.f1.f64))
        return std::nullopt;
    StoreOverlay memory(stores);
    memory.Store16(entries + slot * 6, uint16_t(ctx.r3.u32));
    int32_t rate = objects::LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(rate)));
    // Seconds times ticks per second, plus a half to round to the nearest
    uint32_t ticks =
        uint32_t(objects::TruncateToInt32(Single(Single(double(rate)) * ctx.f1.f64 + double(objects::LoadFloat(kRealHalf)))));
    memory.Store32(ctx.r1.u32 - 16, ticks);
    // The timer counts up to 0, so it starts below that
    memory.Store16(entries + slot * 6 + 2, uint16_t(0u - ticks));
    return ctx.r3.u32;
})

// Repairs a hash table after it has been copied to another place in memory (when a saved game is loaded).
//   In:  r3 table {+32 how many buckets, +36 how many elements, +40 their size, +56 where they were}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82286FB0, hash_table_relocate, {
    StoreOverlay memory(stores);
    uint32_t table = ctx.r3.u32, stride = memory.Load32(table + 40) + 12;
    uint32_t buckets = memory.Load32(table + 32), elements = (buckets + 16) * 4 + table;
    // Can't be right: let the original function handle it
    if (stride == 0 || int32_t(buckets) > 0x100000 || int32_t(memory.Load32(table + 36)) > 0x100000)
        return std::nullopt;
    // An address that led into the old place: keep how far it was from the start, and count from the new place
    auto move = [&](uint32_t at) {
        uint32_t pointer = memory.Load32(at);
        if (pointer != 0)
            memory.Store32(at, (pointer - memory.Load32(table + 56)) / stride * stride + elements);
    };
    // First the buckets, then the list of free elements, then each element's link to the next
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 32)); i++)
        move(table + 64 + uint32_t(i) * 4);
    move(table + 60);
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 36)); i++)
        move(elements + 8 + uint32_t(i) * stride);
    memory.Store32(table + 56, elements);
    return table;
})

// Something has ended a character's jump before it left the ground. What the number is for isn't known.
//   In:  r3 object
//   Out: r3 = 1; +1704 is 1.0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_STORES(82382348, motor_task_biped_ground_jump_interrupted, {
    uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    uint32_t data = Load32(headers + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    stores.Store32(data + 1704, FloatRegisterBits(Load32(kRealOne)));
    return 1;
})

// Lets a script's thread go on that was waiting.
//   In:  r3 thread (1316 bytes each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824FBDF0, hs_thread_wait_clear, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 108) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 1316;
    uint8_t flags = Load8(element + 29);
    stores.Store32(element + 8, 0);
    // 0xC0 is both upper flags; 0x3F keeps the lower six
    if ((flags & 0x80) == 0)
        stores.Store8(element + 29, uint8_t(0xC0 | (flags & 0x3F)));
    return ctx.r3.u32;
})

// Copies one number from one record to another.
//   In:  r3 to (+36); r4 from (+4)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8252AC08, record_real_36_copy, {
    stores.Store32(ctx.r3.u32 + 36, FloatRegisterBits(Load32(ctx.r4.u32 + 4)));
    return ctx.r3.u32;
})

// Begins to fight from a vehicle.
//   In:  r4 the behavior's state {+36 it keeps going: cleared}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "vehicle_fight")
H3_REPLACE_STORES(825404D8, behavior_vehicle_fight_begin, {
    stores.Store8(ctx.r4.u32 + 36, 0);
    return 1;
})

// Turns a number with a point into a whole one of 16 bits.
//   In:  r5 from (+4); r6 to (+2)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(82565048, real_to_short_2, {
    int32_t value = objects::TruncateToInt32(double(objects::LoadFloat(ctx.r5.u32 + 4)));
    // The original leaves this on the stack too
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(value)));
    stores.Store16(ctx.r6.u32 + 2, uint16_t(value));
    return 1;
})

// Makes an order for an actor to look in a direction for two seconds.
//   In:  r3 actor; r4 unit; r5 the direction {+4, +8 two angles}; r6 where to put the order
//   Out: r3 = 1, or 0 when the unit is the actor's own and sits in a vehicle
// (name unconfirmed)
H3_REPLACE_STORES(82566708, look_order_initialize, {
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (ctx.r4.u32 == Load32(actor + 20) && Load32(actor + 904) != kNone)
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t order = ctx.r6.u32, source = ctx.r5.u32, sp = ctx.r1.u32;
    // 0xE0 is bits 5 to 7, which say what kind of order it is: 5
    memory.Store16(order + 6, uint16_t((memory.Load16(order + 6) & ~0xE0) | 0xA0));
    memory.Store16(order + 8, 0);
    memory.Store32(order + 12, FloatRegisterBits(memory.Load32(source + 4)));
    memory.Store32(order + 16, FloatRegisterBits(memory.Load32(source + 8)));
    int32_t rate = objects::LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(memory, sp - 16, uint64_t(int64_t(rate)));
    // 2 seconds times ticks per second, plus a half to round to the nearest
    uint32_t ticks = uint32_t(objects::TruncateToInt32(
        Single(Single(double(rate)) * double(objects::LoadFloat(kRealTwo)) + double(objects::LoadFloat(kRealHalf)))));
    memory.Store32(sp - 16, ticks);
    memory.Store16(order + 2, uint16_t(ticks));
    return 1;
})
