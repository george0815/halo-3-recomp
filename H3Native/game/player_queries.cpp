// What a player's body is (the Master Chief, the Arbiter, a Spartan, an Elite, or the floating monitor of Forge), and which
// of the three displays on the screen (the HUD: health, radar, ammunition) goes with it.
//
// The kinds of body are the places in the list "player representation" of the globals tag, which has the arms and the body that
// the player sees, and the character that the others see:
//   0 the Master Chief, 1 the Arbiter ("dervish"), 4 one of the two Elites of the third and fourth player: for the campaign
//   2 a Spartan, 3 an Elite: for multiplayer (the campaign's maps have nothing in these places)
//   5 the monitor of Forge
//
// An "output user" is one of the up to four parts of the screen.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820A08C0);  // player_is_forge_monitor: player multiplayer state test

namespace
{
    namespace objects = h3::native::objects;

    // What body a player has now, 0 to 5: see the list at the top of this file
    uint32_t PlayerBodyKind(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        uint32_t address = objects::PlayerAddress(ctx, player);
        int32_t team = objects::LoadS8(address + 116);
        uint32_t game = objects::TlsSlot(ctx, 128);
        // The campaign has bodies of its own...
        bool special = game != 0 && objects::Load8(game + 63520) != 0 && objects::Load8(game) == 0 &&
            objects::Load8(game + 1) != 0;
        // ... by which player it is: the first is the Master Chief, the second the Arbiter, the others are Elites
        if (special && objects::Load32(game + 16) == 1)
        {
            uint32_t state = uint32_t(int32_t(objects::LoadS8(address + 687)));
            if (state < 1)
                return 0;
            return state == 1 ? 1u : 4u;
        }
        // Is the player editing a map, as the monitor?
        if (h3::native::Call(ctx, base, sub_820A08C0, player, 0, 0) & 0xFF)
            return 5;
        // Otherwise the body they have chosen
        return uint32_t(team) == 1 ? 3u : 2u;
    }

    // The same for a player at this console, but only 0, 1 or 2; 0 without a player
    uint32_t OutputUserStateClass(PPCContext& ctx, uint8_t* base, uint32_t user)
    {
        uint32_t player = objects::kNone;
        // Which player is seen in this part of the screen? + 46 words is +184 bytes
        if (user != objects::kNone)
            player = objects::Load32(objects::TlsSlot(ctx, 216) + (user + 46) * 4);
        if (player == objects::kNone)
            return 0;
        switch (PlayerBodyKind(ctx, base, player))
        {
        // All Elites have the same display
        case 1:
        case 3:
        case 4:
            return 1;
        // The monitor has its own
        case 5:
            return 2;
        default:
            return 0;
        }
    }
}

// Gives what kind of body a player has. See PlayerBodyKind above.
//   In:  r3 player
//   Out: r3 = 0 to 5 (see the list at the top of this file)
// (name unconfirmed)
H3_REPLACE_INT(82119EA0, player_get_representation, {
    return PlayerBodyKind(ctx, base, ctx.r3.u32);
})

// Gives which kind of display belongs to a part of the screen. See OutputUserStateClass above.
//   In:  r3 part of the screen, or NONE
//   Out: r3 = 0 (Spartan), 1 (Elite) or 2 (monitor)
// (name unconfirmed)
H3_REPLACE_INT(8212F388, output_user_get_state_class, {
    return OutputUserStateClass(ctx, base, ctx.r3.u32);
})

// Finds the definition of the display for a part of the screen: its colours, sounds and so on.
//   In:  r3 part of the screen
//   Out: r3 = the definition's index; 0 when there is none for this kind
// (name unconfirmed)
H3_REPLACE_INT(8212F300, output_user_find_state_entry, {
    constexpr uint32_t kStateList = 0x828C48DC;  // what the players at this console see, 520 bytes for each kind
    uint32_t state = OutputUserStateClass(ctx, base, ctx.r3.u32);
    // Kind 0 is always the first
    if (state == 0)
        return 0u;
    // 520 bytes for each. Look for the one of this kind
    uint32_t list = objects::Load32(kStateList);
    int32_t count = int32_t(objects::Load32(list));
    uint32_t entry = objects::Load32(list + 4);
    for (int32_t i = 0; i < count; i++, entry += 520)
        if (objects::Load32(entry) == state)
            return uint32_t(i);
    return 0u;
})

// Finds the measures of the display for one size of the picture (full screen, half, a quarter, ...).
//   In:  r3 part of the screen; r4 which size
//   Out: r3 = address of the measures
// (name unconfirmed)
H3_REPLACE_INT(82134E68, output_user_find_state_flag_entry, {
    constexpr uint32_t kStateList = 0x828C48DC;  // what the players at this console see, 520 bytes for each kind
    // Each set (96 bytes) says for which sizes it is, one bit for each
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    uint32_t index = h3::native::Call(ctx, base, sub_8212F300, ctx.r3.u32);
    uint32_t entry = objects::Load32(objects::Load32(kStateList) + 4) + index * 520;
    int32_t count = int32_t(objects::Load32(entry + 116));
    uint32_t elements = objects::Load32(entry + 120);
    int32_t i = 0;
    for (; i < count; i++)
        if (objects::Load32(elements + uint32_t(i) * 96) & bit)
            break;
    // None for this size: the first
    if (i >= count)
        i = 0;
    return objects::Load32(entry + 120) + uint32_t(i) * 96;
})

// Gives how many of something a player has just picked up (for "Picked up 12 rounds", probably): grenades of one of
// four kinds, or ammunition for a weapon.
//   In:  r3 player; r4 and r5 two parts of a display, one of which says what is wanted; r6 the weapon, or NONE; r7
//        where to put the number
//   Out: r3 = 1 when it is more than 0, else 0
// (name unconfirmed; the purpose is a guess)
H3_REPLACE_STORES(82136D30, player_get_descriptor_value, {
    constexpr uint32_t kTlsPlayerRecords = 220;
    constexpr uint32_t kPlayerRecordBytes = 10368;
    namespace cseries = h3::native::cseries;
    uint32_t player = ctx.r3.u32, object = ctx.r6.u32, out = ctx.r7.u32;
    // Is there anything in them?
    uint32_t a = objects::Load32(ctx.r4.u32 + 8) != 0 ? objects::Load32(ctx.r4.u32 + 12) : 0;
    uint32_t b = objects::Load32(ctx.r5.u32 + 8) != 0 ? objects::Load32(ctx.r5.u32 + 12) : 0;
    if (a == 0 && b == 0)
        return 0u;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    uint32_t record = objects::TlsSlot(ctx, kTlsPlayerRecords) + player * kPlayerRecordBytes;
    // Puts the number where it is wanted
    auto answer = [&](uint32_t value) {
        stores.Store32(out, value);
        return int32_t(value) > 0 ? 1u : 0u;
    };
    // The second one goes first
    for (uint32_t block : { b, a })
    {
        if (block == 0)
            continue;
        uint32_t flags = objects::Load16(block + 16);
        // One of the four kinds of grenades
        for (uint32_t bit = 0; bit < 4; bit++)
            if (flags & (1u << bit))
                return answer(objects::Load32(record + 8096 + bit * 4));
        // Or ammunition?
        if ((objects::Load16(block + 24) & 2) == 0)
            continue;
        uint32_t value = 0;
        int32_t count = int32_t(objects::Load32(record + 8092));
        if (object != objects::kNone && count > 0)
        {
            uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
            // The object has to exist, and be a weapon (type 2, so bit 2, which is 4)
            uint32_t header = cseries::DatumTryAndGet(array, object);
            uint32_t type = header != 0 ? objects::Load8(header + 3) & 63u : 32;
            if (header != 0 && type < 32 && ((1u << type) & 4) != 0)
            {
                uint32_t key = objects::Load32(objects::Load32(header + 12));
                // A table with a line for each kind of weapon: which one, and how much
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
