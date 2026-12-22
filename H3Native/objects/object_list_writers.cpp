// Small functions about lists, and two about lights and speeds.
//
// A list here is a chain: each entry has a value (+4) and knows the next one (+8). These versions keep what they want to
// change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Data array header fields the list iterators read (cseries/data_array.h).
    constexpr uint32_t kArrayElementBytes = 36;
    constexpr uint32_t kArrayElements = 68;

    // Parts of the game's state that have no name yet
    constexpr uint32_t kTlsValueTable = 344;  // structure: +0 s32 count, +28 32-byte entries, +2052 bits, +2060 byte
    constexpr uint32_t kTlsLightBits = 452;   // structure: +12 one bit per light
    constexpr uint32_t kTlsList620 = 620;     // data array (game_state_connect_list_object_reference)
    constexpr uint32_t kLightBytes = 228;

    // Most entries table 344 is walked over; past it the original runs.
    constexpr int32_t kMaxEntries = 0x10000;

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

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
H3_REPLACE_STORES(8231AD80, datum_list_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t array = Load32(Load32(iterator) + 4);
    uint32_t handle = Load32(iterator + 4);
    if (handle == kNone)
        return kNone;
    uint32_t element = ListElement(array, handle);
    // The overlay lets us read back what we have just stored, in the original's order
    StoreOverlay memory(stores);
    Watch(stores, run, iterator + 4, 4);
    // Move the cursor to the next entry
    memory.Store32(iterator + 4, memory.Load32(element + 8));
    return uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
})

// Gives the next object of a list of objects that a script has made.
//   In:  r4 {the entry it is at}
//   Out: r3 = the object, or NONE at the end; the entry is now the next one
// (name unconfirmed)
H3_REPLACE_STORES(82120570, object_list_get_next, {
    uint32_t link = ctx.r4.u32;
    uint32_t handle = Load32(link);
    // The end of the list
    if (handle == kNone)
        return kNone;
    // An entry has the object at +4, and at +8 the handle of the next entry
    uint32_t element = ListElement(objects::TlsSlot(ctx, kTlsList620), handle);
    uint32_t next = Load32(element + 8);
    uint32_t value = Load32(element + 4);
    // When we are being checked: compare this place, too
    Watch(stores, run, link, 4);
    stores.Store32(link, next);
    return value;
})

// Takes an object out of the table of what has to be told to the other consoles.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821123E8, object_network_change_forget, {
    uint32_t table = objects::TlsSlot(ctx, kTlsValueTable);
    // The table isn't in use
    if (Load8(table + 2060) == 0)
        return ctx.r3.u32;
    // The overlay lets us read back what we have just stored: two of them can be in the same word
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < int32_t(memory.Load32(table)); i++)
    {
        if (i >= kMaxEntries)
            return std::nullopt;
        uint32_t entry = table + 28 + uint32_t(i) * 32;
        if (memory.Load32(entry) != ctx.r3.u32)
            continue;
        // The place is free: mark that in the bits, too. >> 5 picks the word (32 bits in each), & 31 the bit
        memory.Store32(entry, kNone);
        uint32_t word = table + 2052 + uint32_t(i >> 5) * 4;
        memory.Store32(word, (1u << (uint32_t(i) & 31)) | memory.Load32(word));
    }
    return ctx.r3.u32;
})

// Sets or clears a flag of a light, and the bit that says the same in a list of all lights.
//   In:  r3 light; r4 1 to set it, 0 to clear it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82333DA8, light_set_flag_2, {
    uint32_t index = ctx.r3.u32 & 0xFFFF;
    uint32_t light = objects::DataArrayElement(ctx, tls::kLights, index, kLightBytes);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    uint16_t flags = memory.Load16(light + 2);
    // 0xFFFD is all bits except this one
    memory.Store16(light + 2, set ? uint16_t(flags | 2) : uint16_t(flags & 0xFFFD));
    // >> 5 picks the word (32 bits in each), & 31 the bit
    uint32_t word = objects::TlsSlot(ctx, kTlsLightBits) + 12 + (index >> 5) * 4;
    uint32_t bit = 1u << (index & 31);
    uint32_t bits = memory.Load32(word);
    Watch(stores, run, word, 4);
    memory.Store32(word, set ? (bits | bit) : (bits & ~bit));
    return ctx.r3.u32;
})

// Turns a speed into what it is worth in a tick. When it is almost 0 it becomes 0.
//   In:  r3 address of the speed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82366590, object_scale_rate_by_tick, {
    using objects::LoadFloat;
    using objects::Single;
    using objects::SingleBits;
    namespace game_time = h3::native::game::game_time;
    uint32_t address = ctx.r3.u32;
    double value = double(LoadFloat(address));
    double secondsPerTick = double(LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + game_time::kSecondsPerTick));
    double ten = double(LoadFloat(0x82022850));
    double zero = double(LoadFloat(0x8202251C));
    // Ten times the length of a tick
    double scale = Single(secondsPerTick * ten);
    // How large is it, no matter in which direction? (Written so that "not a number" comes out like on the
    // Xbox)
    double magnitude = value < zero ? -value : value;
    double threshold = double(LoadFloat(0x82022838));
    // Too small counts as nothing
    if (!(magnitude < threshold))
        stores.Store32(address, SingleBits(Single(value * scale)));
    else
        stores.Store32(address, objects::FloatRegisterBits(Load32(0x8202251C)));
    return ctx.r3.u32;
})
