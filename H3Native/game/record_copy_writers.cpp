// Records about the consoles in a network game. They are only written, and counted as changed, when something is really
// different: each change has to be sent to the others.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/guest_memcpy.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;

    constexpr uint64_t kRecordsRegister = 0xFFFFFFFF82F283C8ull;  // the network connections, 392 bytes for each of their records
    constexpr uint32_t kRecords = uint32_t(kRecordsRegister);
    constexpr uint32_t kRecordBytes = 392;
    constexpr uint32_t kBlockBytes = 272;
    constexpr uint32_t kEntryGlobals = 0x828087A8;  // the network connections

    // What the original function leaves on the stack: three registers and the return address
    void SaveGprLr29(GuestStores& stores, const PPCContext& ctx)
    {
        stores.Store64(ctx.r1.u32 - 32, ctx.r29.u64);
        stores.Store64(ctx.r1.u32 - 24, ctx.r30.u64);
        stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Takes room on the stack: at the new top it notes where the old one was
    uint32_t PushFrame(GuestStores& stores, const PPCContext& ctx, uint32_t size)
    {
        stores.Store32(ctx.r1.u32 - size, ctx.r1.u32);
        return ctx.r1.u32 - size;
    }

    // Whether the bytes in two places are the same
    bool BytesEqual(const StoreOverlay& memory, uint32_t a, uint32_t b, uint32_t count)
    {
        // Byte by byte, until one is different
        for (uint32_t i = 0; i < count; i++)
            if (memory.Load8(a + i) != memory.Load8(b + i))
                return false;
        return true;
    }
}

// Gives what is noted at a place, if that is in use.
//   In:  r3 which one; r4, r5 and r6 where to put its key, its data (272 bytes) and a number, or 0
//   Out: r3 = 1, or 0 when it isn't in use
// (name unconfirmed)
H3_REPLACE_STORES(823B2C80, record_block_get, {
    // Where its data is
    uint32_t record = uint32_t(ctx.r3.u64 * kRecordBytes) + kRecords;
    uint32_t key = ctx.r4.u32, block = ctx.r5.u32, word = ctx.r6.u32;
    SaveGprLr29(stores, ctx);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    // Is this place in use?
    if (memory.Load32(record + 176) != 1)
        return 0;
    // Give the caller each thing that they have asked for
    if (key != 0)
        memory.Store32(key, memory.Load32(record + 188));
    if (block != 0 && !Memcpy(memory, sp, ctx.r5.u64, record + 192, kBlockBytes))
        return std::nullopt;
    if (word != 0)
        memory.Store32(word, memory.Load32(record + 532));
    return 1;
})

// Notes something at a place, if it is different.
//   In:  r3 which one; r4 key; r5 data (272 bytes); r6 a number
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(823B2D08, record_block_set, {
    uint64_t blockRegister = ctx.r3.u64 * kRecordBytes + kRecordsRegister + 192;
    uint32_t block = uint32_t(blockRegister), record = block - 192;
    uint32_t key = ctx.r4.u32, source = ctx.r5.u32, word = ctx.r6.u32;
    SaveGprLr29(stores, ctx);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    // All as before
    if (BytesEqual(memory, block, source, kBlockBytes) && memory.Load32(record + 188) == key && memory.Load32(record + 532) == word)
        return block;
    memory.Store32(record + 188, key);
    // Count how often it was changed
    memory.Store32(record + 464, memory.Load32(record + 464) + 1);
    if (!Memcpy(memory, sp, blockRegister, source, kBlockBytes))
        return std::nullopt;
    memory.Store32(record + 532, word);
    return block;
})

// Notes the network address of a console in the game, if it is different.
//   In:  r3 list; r4 which console; r5 address (36 bytes)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(823CA380, session_peer_address_set, {
    // The list has 280 bytes for each console, and its address is at +40 of that
    uint64_t keyRegister = ctx.r4.u64 * 280 + ctx.r3.u64 + 40;
    uint32_t table = ctx.r3.u32, key = uint32_t(keyRegister), source = ctx.r5.u32;
    // What the original leaves on its stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    uint32_t sp = PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    // It is the same: nothing to do
    if (BytesEqual(memory, key, source, 36))
        return key;
    // Write the new address
    if (!Memcpy(memory, sp, keyRegister, source, 36))
        return std::nullopt;
    // Count how often the list was changed
    uint32_t changes = memory.Load32(table + 8), total = memory.Load32(table + 19064);
    memory.Store32(table + 8, changes + 1);
    memory.Store32(table + 19064, total + 1);
    return key;
})

// Notes how a console in the game is doing (its connection and so on), if it is different.
//   In:  r3 list {+0 owner, +40 consoles of 280 bytes, +19072 which connection each has}; r4 which console; r5 data
//        (192 bytes)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(823CA4A0, entry_block_set, {
    uint64_t blockRegister = ctx.r4.u64 * 280 + ctx.r3.u64 + 88;
    uint32_t table = ctx.r3.u32, index = ctx.r4.u32, block = uint32_t(blockRegister), source = ctx.r5.u32;
    // What the original function leaves on the stack
    const PPCRegister* saved[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t n = 0; n < 4; n++)
        stores.Store64(ctx.r1.u32 - 40 + 8 * n, saved[n]->u64);
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    uint32_t sp = PushFrame(stores, ctx, 128);
    StoreOverlay memory(stores);
    uint32_t owner = memory.Load32(table);
    // Is it the same as before? Then there is nothing to do
    if (BytesEqual(memory, block, source, 192))
        return block;
    if (!Memcpy(memory, sp, blockRegister, source, 192))
        return std::nullopt;
    uint32_t result = block;
    // Is there a connection to it?
    int32_t slot = int32_t(memory.Load32(index * 12 + table + 19072));
    if (slot != -1)
    {
        if (memory.Load8(kEntryGlobals + 4288) == 0)
        {
            uint32_t entry = index * 280 + table + 40;
            // Should it get less at a time? When one of its numbers is too high, or one of its up to four players
            // has a flag
            uint32_t busy = 0;
            if (int32_t(memory.Load32(entry + 204)) > int32_t(memory.Load32(kEntryGlobals + 4280)))
                busy = 1;
            for (uint32_t i = 0; i < 4 && busy == 0; i++)
            {
                int32_t handle = int32_t(memory.Load32(entry + 260 + 4 * i));
                if (handle != -1 && (memory.Load32(uint32_t(handle) * 312 + table + 4660) & 0x20) != 0)
                    busy = 1;
            }
            result = busy;
            memory.Store8(uint32_t(slot) * 4328 + memory.Load32(owner + 8) + 2832, uint8_t(busy));
        }
        // Tell the connection how much it can take
        uint32_t record = uint32_t(slot) * 4328 + memory.Load32(owner + 8);
        uint32_t a = memory.Load32(source + 132), b = memory.Load32(source + 136);
        memory.Store32(record + 2836, b);
        memory.Store32(record + 2840, a);
    }
    // Count how often the list was changed
    memory.Store32(table + 8, memory.Load32(table + 8) + 1);
    memory.Store32(table + 19064, memory.Load32(table + 19064) + 1);
    return result;
})
