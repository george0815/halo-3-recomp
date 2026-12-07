// Player state queries (a player's team / respawn state classes and the
// local user lookups built on them), decompiled (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). Game state is read in guest
// memory. Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820A08C0);  // player multiplayer state test (recompiled; with r4 = r5 = 0 it stores nothing)

namespace
{
    namespace objects = h3::native::objects;

    // sub_82119EA0 (r3 player): 0-5. In a campaign game (game globals, TLS
    // 128: +16 game mode 1) with its +63520 byte set, +0 clear and +1 set,
    // by the player's s8 +687: 0 -> 0, 1 -> 1, else 4. Otherwise 5 when
    // sub_820A08C0(player, 0, 0) holds, else by the player's s8 +116: 1 ->
    // 3, else 2.
    uint32_t PlayerStateClass(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        uint32_t address = objects::PlayerAddress(ctx, player);
        int32_t team = objects::LoadS8(address + 116);
        uint32_t game = objects::TlsSlot(ctx, 128);
        bool special = game != 0 && objects::Load8(game + 63520) != 0 && objects::Load8(game) == 0 &&
            objects::Load8(game + 1) != 0;
        if (special && objects::Load32(game + 16) == 1)
        {
            uint32_t state = uint32_t(int32_t(objects::LoadS8(address + 687)));
            if (state < 1)
                return 0;
            return state == 1 ? 1u : 4u;
        }
        if (h3::native::Call(ctx, base, sub_820A08C0, player, 0, 0) & 0xFF)
            return 5;
        return uint32_t(team) == 1 ? 3u : 2u;
    }

    // sub_8212F388 (r3 output user or -1): the class of the user's player
    // (player mapping globals, TLS 216, +184 per user) mapped 0 / 2 -> 0,
    // 1 / 3 / 4 -> 1, 5 -> 2; 0 without a player.
    uint32_t OutputUserStateClass(PPCContext& ctx, uint8_t* base, uint32_t user)
    {
        uint32_t player = objects::kNone;
        if (user != objects::kNone)
            player = objects::Load32(objects::TlsSlot(ctx, 216) + (user + 46) * 4);
        if (player == objects::kNone)
            return 0;
        switch (PlayerStateClass(ctx, base, player))
        {
        case 1:
        case 3:
        case 4:
            return 1;
        case 5:
            return 2;
        default:
            return 0;
        }
    }
}

// player_get_state_class(r3 player) -> see PlayerStateClass (name
// unconfirmed).
H3_REPLACE_INT(82119EA0, player_get_state_class, {
    return PlayerStateClass(ctx, base, ctx.r3.u32);
})

// output_user_get_state_class(r3 output user) -> see
// OutputUserStateClass (name unconfirmed).
H3_REPLACE_INT(8212F388, output_user_get_state_class, {
    return OutputUserStateClass(ctx, base, ctx.r3.u32);
})

// output_user_find_state_entry(r3 output user) -> the index of the first
// 520-byte entry of the list at 0x828C48DC (lis -32116 = 0x828C0000 +
// 18652: s32 count, +4 elements) whose +0 word is the user's nonzero
// state class, else 0 (name unconfirmed).
H3_REPLACE_INT(8212F300, output_user_find_state_entry, {
    constexpr uint32_t kStateList = 0x828C48DC;
    uint32_t state = OutputUserStateClass(ctx, base, ctx.r3.u32);
    if (state == 0)
        return 0u;
    uint32_t list = objects::Load32(kStateList);
    int32_t count = int32_t(objects::Load32(list));
    uint32_t entry = objects::Load32(list + 4);
    for (int32_t i = 0; i < count; i++, entry += 520)
        if (objects::Load32(entry) == state)
            return uint32_t(i);
    return 0u;
})

// output_user_find_state_flag_entry(r3 output user, r4 bit) -> guest
// address of the first 96-byte element of the user's state entry (the
// 520-byte entry output_user_find_state_entry picks: s32 +116 count, +120
// elements) whose +0 word has bit r4 (slw) set, else the first element
// (name unconfirmed).
H3_REPLACE_INT(82134E68, output_user_find_state_flag_entry, {
    constexpr uint32_t kStateList = 0x828C48DC;  // lis -32116 = 0x828C0000 + 18652
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    uint32_t index = h3::native::Call(ctx, base, sub_8212F300, ctx.r3.u32);
    uint32_t entry = objects::Load32(objects::Load32(kStateList) + 4) + index * 520;
    int32_t count = int32_t(objects::Load32(entry + 116));
    uint32_t elements = objects::Load32(entry + 120);
    int32_t i = 0;
    for (; i < count; i++)
        if (objects::Load32(elements + uint32_t(i) * 96) & bit)
            break;
    if (i >= count)
        i = 0;
    return objects::Load32(entry + 120) + uint32_t(i) * 96;
})

// player_get_descriptor_value(r3 player index, r4 a, r5 b, r6 object, r7
// out) -> whether the word stored to *out is positive; 0 with no store
// when neither a nor b has its +8 set. b's then a's +12 block (when +8 is
// set): its u16 +16 bits 0-3 pick the player's word (TLS 220, 10368 bytes
// per player) +8096 / +8100 / +8104 / +8108; else with bit 1 of its u16
// +24, the value paired with the object's definition (the object as a
// weapon, type mask 4; object_try_and_get_and_verify_type inlined) in the
// player's +8068 table of (key, value) words, +8092 entries; 0 without
// one. Neither: the other block, then 0 (name unconfirmed).
H3_REPLACE_STORES(82136D30, player_get_descriptor_value, {
    constexpr uint32_t kTlsPlayerRecords = 220;
    constexpr uint32_t kPlayerRecordBytes = 10368;
    namespace cseries = h3::native::cseries;
    uint32_t player = ctx.r3.u32, object = ctx.r6.u32, out = ctx.r7.u32;
    uint32_t a = objects::Load32(ctx.r4.u32 + 8) != 0 ? objects::Load32(ctx.r4.u32 + 12) : 0;
    uint32_t b = objects::Load32(ctx.r5.u32 + 8) != 0 ? objects::Load32(ctx.r5.u32 + 12) : 0;
    if (a == 0 && b == 0)
        return 0u;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    uint32_t record = objects::TlsSlot(ctx, kTlsPlayerRecords) + player * kPlayerRecordBytes;
    auto answer = [&](uint32_t value) {
        stores.Store32(out, value);
        return int32_t(value) > 0 ? 1u : 0u;
    };
    for (uint32_t block : { b, a })
    {
        if (block == 0)
            continue;
        uint32_t flags = objects::Load16(block + 16);
        for (uint32_t bit = 0; bit < 4; bit++)
            if (flags & (1u << bit))
                return answer(objects::Load32(record + 8096 + bit * 4));
        if ((objects::Load16(block + 24) & 2) == 0)
            continue;
        uint32_t value = 0;
        int32_t count = int32_t(objects::Load32(record + 8092));
        if (object != objects::kNone && count > 0)
        {
            uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
            uint32_t header = cseries::DatumTryAndGet(array, object);
            uint32_t type = header != 0 ? objects::Load8(header + 3) & 63u : 32;
            if (header != 0 && type < 32 && ((1u << type) & 4) != 0)
            {
                uint32_t key = objects::Load32(objects::Load32(header + 12));
                for (int32_t i = 0; i < count; i++)
                    if (objects::Load32(record + 8068 + uint32_t(i) * 8) == key)
                    {
                        value = objects::Load32(record + 8068 + uint32_t(i) * 8 + 4);
                        break;
                    }
            }
        }
        return answer(value);
    }
    return 0u;
})

#endif
