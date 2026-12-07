// Object-area list iterators and small state writers (docs/ROADMAP.md 6.4
// simulation): leaf functions called from object, light and AI code that
// walk singly linked data array lists (element +4 value, +8 next handle),
// clear matching entries of a TLS table, set a light's flag and its bit,
// or scale a rate by the tick length. Decompiled as H3_REPLACE_STORES
// (replace.h); none of them calls anything (the dcbt prefetches the list
// iterators issue have no effect to model). The game state is read in
// guest memory the way the originals read it (by index, no salt check).
// Names are guesses ("name unconfirmed").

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

    // TLS slots not named in game/game_state_layout.h yet.
    constexpr uint32_t kTlsValueTable = 344;  // structure: +0 s32 count, +28 32-byte entries, +2052 bits, +2060 byte
    constexpr uint32_t kTlsLightBits = 452;   // structure: +12 one bit per light
    constexpr uint32_t kTlsList620 = 620;     // data array (game_state_connect_tls_620)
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

// datum_list_iterator_next(r3 iterator) -> the s16 (sign-extended) low
// half of the current element's +4, or -1 at the end. The iterator: +0 a
// structure whose +4 is the data array, +4 the current handle (NONE at the
// end), advanced to the element's +8 next handle (name unconfirmed).
H3_REPLACE_STORES(8231AD80, datum_list_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t array = Load32(Load32(iterator) + 4);
    uint32_t handle = Load32(iterator + 4);
    if (handle == kNone)
        return kNone;
    uint32_t element = ListElement(array, handle);
    // Through an overlay: the element's +4 is read after the iterator's
    // store (they can't overlap in practice; the original's order kept).
    StoreOverlay memory(stores);
    Watch(stores, run, iterator + 4, 4);
    memory.Store32(iterator + 4, memory.Load32(element + 8));
    return uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
})

// list_620_iterator_next(r3, r4 handle *) -> the current element's +4, or
// NONE when *r4 is NONE; *r4 advances to the element's +8 next handle.
// The list is in the data array of TLS 620 (name unconfirmed).
H3_REPLACE_STORES(82120570, list_620_iterator_next, {
    uint32_t link = ctx.r4.u32;
    uint32_t handle = Load32(link);
    if (handle == kNone)
        return kNone;
    uint32_t element = ListElement(objects::TlsSlot(ctx, kTlsList620), handle);
    uint32_t next = Load32(element + 8);
    uint32_t value = Load32(element + 4);
    Watch(stores, run, link, 4);
    stores.Store32(link, next);
    return value;
})

// value_table_344_forget(r3 value): when the TLS 344 structure's byte
// +2060 is set, every one of its count (+0, re-read each step) 32-byte
// entries at +28 whose first word is r3 gets NONE there and its bit set in
// the bit vector at +2052. r3 as it came (name unconfirmed).
H3_REPLACE_STORES(821123E8, value_table_344_forget, {
    uint32_t table = objects::TlsSlot(ctx, kTlsValueTable);
    if (Load8(table + 2060) == 0)
        return ctx.r3.u32;
    // Through an overlay: two matches in one bit word read it back.
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < int32_t(memory.Load32(table)); i++)
    {
        if (i >= kMaxEntries)
            return std::nullopt;
        uint32_t entry = table + 28 + uint32_t(i) * 32;
        if (memory.Load32(entry) != ctx.r3.u32)
            continue;
        memory.Store32(entry, kNone);
        uint32_t word = table + 2052 + uint32_t(i >> 5) * 4;
        memory.Store32(word, (1u << (uint32_t(i) & 31)) | memory.Load32(word));
    }
    return ctx.r3.u32;
})

// light_set_flag_2(r3 light, r4 u8 set): the light's (TLS 232, 228
// bytes) u16 +2 bit 1 (0x2) and its bit in the TLS 452 structure's bit
// vector at +12 set when r4's low byte is nonzero, cleared otherwise. r3
// as it came (name unconfirmed).
H3_REPLACE_STORES(82333DA8, light_set_flag_2, {
    uint32_t index = ctx.r3.u32 & 0xFFFF;
    uint32_t light = objects::DataArrayElement(ctx, tls::kLights, index, kLightBytes);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    uint16_t flags = memory.Load16(light + 2);
    memory.Store16(light + 2, set ? uint16_t(flags | 2) : uint16_t(flags & 0xFFFD));
    uint32_t word = objects::TlsSlot(ctx, kTlsLightBits) + 12 + (index >> 5) * 4;
    uint32_t bit = 1u << (index & 31);
    uint32_t bits = memory.Load32(word);
    Watch(stores, run, word, 4);
    memory.Store32(word, set ? (bits | bit) : (bits & ~bit));
    return ctx.r3.u32;
})

// object_scale_rate_by_tick(r3 real *): *r3 = 0.0 when |*r3| < 0.05, else
// *r3 * (seconds per tick * 10.0) (fmuls twice). Constants: lis -32254 =
// 0x82020000 + 10296 = 0x82022838 (0.05), +24 = 0x82022850 (10.0), -796 =
// 0x8202251C (0.0). NaN: |NaN| < 0.05 is false, so NaN * scale (the bge
// is taken). r3 as it came (name unconfirmed).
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
    double scale = Single(secondsPerTick * ten);
    // fcmpu f0,f11; blt: fneg only when value < 0.0 (NaN keeps fmr).
    double magnitude = value < zero ? -value : value;
    double threshold = double(LoadFloat(0x82022838));
    // fcmpu f13,f12; bge (taken unless lt: NaN takes it).
    if (!(magnitude < threshold))
        stores.Store32(address, SingleBits(Single(value * scale)));
    else
        stores.Store32(address, objects::FloatRegisterBits(Load32(0x8202251C)));  // lfs / stfs of f11: not a C++ round trip
    return ctx.r3.u32;
})
