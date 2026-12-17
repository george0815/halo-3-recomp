// Fixed-record copies with the game's memcpy (docs/ROADMAP.md 6.4;
// addresses 823B-823C): a 392-byte record table's 272-byte block read
// and changed-only write and a 280-byte entry's 36-byte key / 192-byte
// block set when they differ, decompiled as H3_REPLACE_STORES
// (replace.h). The memcpy calls (sub_8258E090) go through
// cseries::Memcpy (guest_memcpy.h): its red-zone save of the dest
// register (all 64 bits, as the original computes them) and the copy are
// recorded; overlapping ranges decline. Frames (__savegprlr_29, or LR /
// r31 and the back chain) are recorded. No float. Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    // lis -32013 (0x82F30000, sign-extended: the register's high word is
    // 0xFFFFFFFF) - 31800 = 0x82F283C8: 392-byte records (+176 state, +188
    // key, +192 the 272-byte block, +464 a change count, +532 a word).
    constexpr uint64_t kRecordsRegister = 0xFFFFFFFF82F283C8ull;
    constexpr uint32_t kRecords = uint32_t(kRecordsRegister);
    constexpr uint32_t kRecordBytes = 392;
    constexpr uint32_t kBlockBytes = 272;
    // lis -32127 (0x82810000) - 30808 = 0x828087A8 (+4280 a limit word,
    // +4288 a flag byte).
    constexpr uint32_t kEntryGlobals = 0x828087A8;

    // __savegprlr_29: r29 .. r31 at -32 .. -16 from the caller's r1, LR
    // (r12) at -8.
    void SaveGprLr29(GuestStores& stores, const PPCContext& ctx)
    {
        stores.Store64(ctx.r1.u32 - 32, ctx.r29.u64);
        stores.Store64(ctx.r1.u32 - 24, ctx.r30.u64);
        stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // A frame of size bytes below the caller's r1 (stwu): the back chain.
    uint32_t PushFrame(GuestStores& stores, const PPCContext& ctx, uint32_t size)
    {
        stores.Store32(ctx.r1.u32 - size, ctx.r1.u32);
        return ctx.r1.u32 - size;
    }

    // Whether count bytes at a and b match (the originals' lbz / subf. loop).
    bool BytesEqual(const StoreOverlay& memory, uint32_t a, uint32_t b, uint32_t count)
    {
        for (uint32_t i = 0; i < count; i++)
            if (memory.Load8(a + i) != memory.Load8(b + i))
                return false;
        return true;
    }
}

// record_block_get(r3 index, r4 out key, r5 out block, r6 out word) -> 1
// when record (0x82F283C8 + 392 index) +176 == 1, else 0: then *r4 = +188
// (r4 not null), memcpy(r5, +192, 272) (r5 not null), *r6 = +532 (r6 not
// null). __savegprlr_29 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(823B2C80, record_block_get, {
    uint32_t record = uint32_t(ctx.r3.u64 * kRecordBytes) + kRecords;
    uint32_t key = ctx.r4.u32, block = ctx.r5.u32, word = ctx.r6.u32;
    SaveGprLr29(stores, ctx);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    if (memory.Load32(record + 176) != 1)
        return 0;
    if (key != 0)
        memory.Store32(key, memory.Load32(record + 188));
    if (block != 0 && !Memcpy(memory, sp, ctx.r5.u64, record + 192, kBlockBytes))
        return std::nullopt;
    if (word != 0)
        memory.Store32(word, memory.Load32(record + 532));
    return 1;
})

// record_block_set(r3 index, r4 key, r5 block, r6 word) -> the record's
// +192 (the dest register, or memcpy's result): the 272 bytes at +192
// matching r5's, +188 == key and +532 == word -> nothing. Else +188 =
// key, +464 + 1, memcpy(+192, r5, 272), +532 = word. __savegprlr_29 and
// the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(823B2D08, record_block_set, {
    uint64_t blockRegister = ctx.r3.u64 * kRecordBytes + kRecordsRegister + 192;
    uint32_t block = uint32_t(blockRegister), record = block - 192;
    uint32_t key = ctx.r4.u32, source = ctx.r5.u32, word = ctx.r6.u32;
    SaveGprLr29(stores, ctx);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    if (BytesEqual(memory, block, source, kBlockBytes) && memory.Load32(record + 188) == key && memory.Load32(record + 532) == word)
        return block;
    memory.Store32(record + 188, key);
    memory.Store32(record + 464, memory.Load32(record + 464) + 1);
    if (!Memcpy(memory, sp, blockRegister, source, kBlockBytes))
        return std::nullopt;
    memory.Store32(record + 532, word);
    return block;
})

// entry_key_set(r3 table, r4 index, r5 key) -> the entry's key (table +
// 280 index + 40): its 36 bytes matching r5's -> nothing; else memcpy
// (key, r5, 36), table +8 and +19064 + 1 (both read first). LR, r31 at
// -16 and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(823CA380, entry_key_set, {
    uint64_t keyRegister = ctx.r4.u64 * 280 + ctx.r3.u64 + 40;
    uint32_t table = ctx.r3.u32, key = uint32_t(keyRegister), source = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    uint32_t sp = PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    if (BytesEqual(memory, key, source, 36))
        return key;
    if (!Memcpy(memory, sp, keyRegister, source, 36))
        return std::nullopt;
    uint32_t changes = memory.Load32(table + 8), total = memory.Load32(table + 19064);
    memory.Store32(table + 8, changes + 1);
    memory.Store32(table + 19064, total + 1);
    return key;
})

// entry_block_set(r3 table, r4 index, r5 block) -> the entry's block
// (table + 280 index + 88), or 823CA598's result: its 192 bytes matching
// r5's -> nothing. Else memcpy(block, r5, 192); the index's slot word
// (table + 12 index + 19072) not NONE: flag byte 0x828087A8 +4288 clear
// -> 823CA598 (inlined: 1 when the entry's s32 +244 is above the limit
// +4280 or any of its four handles at +300 picks a 312-byte table
// record (+4660) with bit 0x20, else 0) stored as byte +2832 of the
// slot's 4328-byte record ((table +0) +8), r3 = that; then the record's
// +2836 / +2840 = r5 +136 / +132. Then table +8 / +19064 + 1.
// __savegprlr_28 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(823CA4A0, entry_block_set, {
    uint64_t blockRegister = ctx.r4.u64 * 280 + ctx.r3.u64 + 88;
    uint32_t table = ctx.r3.u32, index = ctx.r4.u32, block = uint32_t(blockRegister), source = ctx.r5.u32;
    const PPCRegister* saved[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t n = 0; n < 4; n++)
        stores.Store64(ctx.r1.u32 - 40 + 8 * n, saved[n]->u64);
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    uint32_t sp = PushFrame(stores, ctx, 128);
    StoreOverlay memory(stores);
    uint32_t owner = memory.Load32(table);
    if (BytesEqual(memory, block, source, 192))
        return block;
    if (!Memcpy(memory, sp, blockRegister, source, 192))
        return std::nullopt;
    uint32_t result = block;
    int32_t slot = int32_t(memory.Load32(index * 12 + table + 19072));
    if (slot != -1)
    {
        if (memory.Load8(kEntryGlobals + 4288) == 0)
        {
            uint32_t entry = index * 280 + table + 40;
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
        uint32_t record = uint32_t(slot) * 4328 + memory.Load32(owner + 8);
        uint32_t a = memory.Load32(source + 132), b = memory.Load32(source + 136);
        memory.Store32(record + 2836, b);
        memory.Store32(record + 2840, a);
    }
    memory.Store32(table + 8, memory.Load32(table + 8) + 1);
    memory.Store32(table + 19064, memory.Load32(table + 19064) + 1);
    return result;
})
