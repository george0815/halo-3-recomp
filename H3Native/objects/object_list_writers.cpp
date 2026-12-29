// Small functions about lists, and two about lights and speeds.
//
// A list here is a chain: each entry has a value (+4) and knows the next one (+8).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    // Data array header fields the list iterators read (cseries/data_array.h).
    constexpr uint32_t kArrayElementBytes = 36;
    constexpr uint32_t kArrayElements = 68;

    // Parts of the game's state that have no name yet
    constexpr uint32_t kLightBytes = 228;

    // Most entries table 344 is walked over; past it the original runs.

    // The element of a list handle (mullw by the array's element size).
    uint32_t ListElement(uint32_t array, uint32_t handle)
    {
        return Load32(array + kArrayElements) + (handle & 0xFFFF) * Load32(array + kArrayElementBytes);
    }
}

// Gives the next value of a list.
//   In:  r3 cursor {+0 which list, +4 the entry it is at}
//   Out: r3 = the value, or -1 at the end
// (name unconfirmed)
H3_REPLACE_INT(8231AD80, datum_list_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    const uint32_t array = Load32(Load32(iterator) + 4);
    const uint32_t handle = Load32(iterator + 4);
    if (handle == kNone)
        return kNone;
    const uint32_t element = ListElement(array, handle);
    // Move the cursor to the next entry
    Store32(iterator + 4, Load32(element + 8));
    return uint32_t(int32_t(int16_t(uint16_t(Load32(element + 4)))));
})

// Gives the next object of a list of objects that a script has made.
//   In:  r4 {the entry it is at}
//   Out: r3 = the object, or NONE at the end; the entry is now the next one
// (name unconfirmed)
H3_REPLACE_INT(82120570, object_list_get_next, {
    const uint32_t link = ctx.r4.u32;
    const uint32_t handle = Load32(link);
    // The end of the list
    if (handle == kNone)
        return kNone;
    // An entry has the object at +4, and at +8 the handle of the next entry
    const uint32_t element = ListElement(TlsSlot(ctx, tls::kObjectListEntries), handle);
    const uint32_t next = Load32(element + 8);
    const uint32_t value = Load32(element + 4);
    // When we are being checked: compare this place, too
    Store32(link, next);
    return value;
})

// Takes an object out of the table of what has to be told to the other consoles.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821123E8, object_network_change_forget, {
    const uint32_t table = TlsSlot(ctx, tls::kDamageGlobals);
    // The table isn't in use
    if (Load8(table + 2060) == 0)
        return ctx.r3.u32;
    for (int32_t i = 0; i < int32_t(Load32(table)); i++)
    {
        const uint32_t entry = table + 28 + uint32_t(i) * 32;
        if (Load32(entry) != ctx.r3.u32)
            continue;
        // The place is free: mark that in the bits, too. >> 5 picks the word (32 bits in each), & 31 the bit
        Store32(entry, kNone);
        const uint32_t word = table + 2052 + uint32_t(i >> 5) * 4;
        Store32(word, (1u << (uint32_t(i) & 31)) | Load32(word));
    }
    return ctx.r3.u32;
})

// Sets or clears a flag of a light, and the bit that says the same in a list of all lights.
//   In:  r3 light; r4 1 to set it, 0 to clear it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82333DA8, light_set_flag_2, {
    const uint32_t index = ctx.r3.u32 & 0xFFFF;
    const uint32_t light = objects::DataArrayElement(ctx, tls::kLights, index, kLightBytes);
    const bool set = (ctx.r4.u32 & 0xFF) != 0;
    const uint16_t flags = Load16(light + 2);
    // 0xFFFD is all bits except this one
    Store16(light + 2, set ? uint16_t(flags | 2) : uint16_t(flags & 0xFFFD));
    // >> 5 picks the word (32 bits in each), & 31 the bit
    const uint32_t word = TlsSlot(ctx, tls::kLightGlobals) + 12 + (index >> 5) * 4;
    const uint32_t bit = 1u << (index & 31);
    const uint32_t bits = Load32(word);
    Store32(word, set ? (bits | bit) : (bits & ~bit));
    return ctx.r3.u32;
})

// Turns a speed into what it is worth in a tick. When it is almost 0 it becomes 0.
//   In:  r3 address of the speed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82366590, object_scale_rate_by_tick, {
    ppc::FlushModeOff flushModeOff(ctx);
    using objects::LoadFloat;
    using objects::Single;
    using objects::SingleBits;
    namespace game_time = h3::native::game::game_time;
    const uint32_t address = ctx.r3.u32;
    const double value = Real(address);
    const double secondsPerTick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + game_time::kSecondsPerTick);
    const double ten = Real(0x82022850);
    const double zero = Real(0x8202251C);
    // Ten times the length of a tick
    const double scale = Single(secondsPerTick * ten);
    // How large is it, no matter in which direction? (Written so that "not a number" comes out like on the
    // Xbox)
    const double magnitude = value < zero ? -value : value;
    const double threshold = Real(0x82022838);
    // Too small counts as nothing
    if (!(magnitude < threshold))
        StoreFloat(address, Single(value * scale));
    else
        StoreFloat(address, Real(0x8202251C));
    return ctx.r3.u32;
})
