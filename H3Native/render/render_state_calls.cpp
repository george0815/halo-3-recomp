// Render state: the state stack, blend modes, lights, shaders and the camera (docs/ROADMAP.md 6.4).
//
// What the renderer is told before it draws: a stack of saved render states, blend and viewport settings, light
// vectors, shader parameter picks, visible cluster lists and the camera setup.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <atomic>
#include <optional>

PPC_EXTERN_FUNC(sub_820800C8);  // large_memset
PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_82081228);  // atan2
PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_82086FF0);  // format_get_element_sizes
PPC_EXTERN_FUNC(sub_82088CD0);  // player_mapping_get_appearance
PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_820EDF18);  // ceil
PPC_EXTERN_FUNC(sub_8211A438);  // tan
PPC_EXTERN_FUNC(sub_8214CF40);
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_8214EA28);
PPC_EXTERN_FUNC(sub_82152750);  // hud_widget_get_state
PPC_EXTERN_FUNC(sub_8215EB80);
PPC_EXTERN_FUNC(sub_8215EC70);
PPC_EXTERN_FUNC(sub_8216FBF8);  // scenario_object_palette_get_light
PPC_EXTERN_FUNC(sub_8244D370);  // texture_camera_set_field_of_view
PPC_EXTERN_FUNC(sub_824572C8);  // slot_table_allocate
PPC_EXTERN_FUNC(sub_82464A28);  // rasterizer_chain_delete2
PPC_EXTERN_FUNC(sub_8258E5C0);  // memset

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::DatumTryAndGet;
    using h3::native::GuestFunction;

    constexpr uint32_t kDevice = 0x828C4694;  // the graphics chip's data

    // The render state stack (render_state_push / pop): the top index, its 18-byte records, and the live counters
    // they are copied from and to.
    constexpr uint32_t kStackCount = 0x82745D38;  // how many steps the level was loaded in so far

    constexpr uint32_t kStackRecords = 0x827E88B8;  // how far the table went at the end of each step, 18 bytes for each

    constexpr uint32_t kState = 0x82761558;  // what a level needs: groups of 16 bytes, and their items

    // Looks up `count` parameters by name in a list {+0 how many, +4 entries {name, value}}. `keys` is a table of the
    // names, `flags` a table with one byte for each. Each one found is copied to its slot (12 bytes each from self
    // +16), its byte beside it; self +12 tells whether any byte was set.
    uint32_t PickEntries(uint32_t self, uint32_t list, uint32_t keys, uint32_t flags, int32_t count)
    {
        Store32(self, list);
        // For each name we want...
        for (int32_t i = 0; i < count; ++i)
        {
            uint32_t slot = self + 24 + uint32_t(i) * 12, header = Load32(self);
            int32_t entries = int32_t(Load32(header));
            // ... look through the list until it is there
            for (int32_t j = 0; j < entries; ++j)
            {
                uint32_t entry = Load32(header + 4) + uint32_t(j) * 8;
                if (Load32(keys + uint32_t(i) * 4) == Load32(entry))
                {
                    entry = Load32(header + 4) + uint32_t(j) * 8;
                    // Copy the name and the value
                    Store32(slot - 8, Load32(entry));
                    Store32(slot - 4, Load32(entry + 4));
                    break;
                }
            }
            // Note the byte beside it, and whether any was set so far
            uint32_t flag = Load8(flags + uint32_t(i));
            Store8(slot, flag);
            Store8(self + 12, (Load8(self + 12) != 0 || flag != 0) ? 1u : 0u);
        }
        return self;
    }

    // Where each of the nine counters is, in a record and in the live block, in the order the original copies them.
    struct StackField
    {
        uint32_t record, state;
    };

    constexpr StackField kPushOrder[] = {
        { 8, 121874 }, { 4, 91146 }, { 6, 103438 }, { 10, 127446 }, { 2, 12294 }, { 0, 2 }, { 16, 127650 },
        { 12, 129724 }, { 14, 129726 } };

    // Changes one clamp field of a texture slot's word in the device, and marks the word to be sent to the GPU.
    void SetClampField(uint32_t offset, uint32_t value, int sh, int mb, int me, uint64_t dirty)
    {
        uint32_t device = Load32(kDevice);
        // Change only some bits of the copy (see Insert in native_helpers.h)
        Store32(device + offset, Insert(Load32(device + offset), value, sh, mb, me));
        Store64(device + 24, Load64(device + 24) | dirty);
    }

    // Resource hash: (12287 slots of 0x830F5D70 + 61444) the probe start of a key and its tag.
    // What is left after dividing by 12287. The compiler of the original did it with a multiplication, which is
    // faster
    uint32_t HashSlot(uint32_t value) { return value - uint32_t((uint64_t(value) * 0xAAAE38F7u) >> 45) * 12287; }

    // Marks something as changed in the mask at `address`, so it is sent to the GPU again.
    void OrDirty(uint32_t address, uint64_t bit) { Store64(address, Load64(address) | bit); }

    // Goes over the shader constants a shader uses (12-byte entries: +4 first float, +6 how many, +8 used) and
    // sets or clears their "changed" bits in the device: one bit per four constants, in the vertex or the pixel
    // shader's mask.
    uint32_t WalkDirtyRanges(uint32_t list, bool set)
    {
        // The list isn't filled in, or is empty
        if (Load8(list + 12) == 0 || Load32(list + 8) == 0)
            return list;
        for (uint32_t i = 0, offset = 0; i < Load32(list + 8); ++i, offset += 12)
        {
            uint32_t entry = Load32(list + 4) + offset;
            // The shader doesn't use this one
            if (Load8(entry + 8) == 0)
                continue;
            // Four constants share one bit. Which is the first bit and which the last?
            uint32_t second = Load8(Load32(list) + 12), start = Load16(entry + 4);
            uint32_t from = start >> 2, to = (uint32_t(Load8(entry + 6)) + start - 1) >> 2;
            // A trick to get that many bits in a row: start with only the top bit on, and move it down as a signed
            // number, which fills in ones behind it. Then move the row to the right place
            uint32_t shift = (to - from) & 127;
            uint64_t bits = uint64_t(shift >= 64 ? int64_t(1ull << 63) >> 63 : int64_t(1ull << 63) >> shift);
            bits = ppc::Srd(bits, from);
            // There is one mask for the vertex shader's constants, and one (at +8) for the pixel shader's
            uint32_t device = Load32(kDevice), mask = device + (second != 0 ? 8 : 0);
            Store64(mask, set ? (bits | Load64(mask)) : (Load64(mask) & ~bits));
        }
        return list;
    }
}

// Gives the shaders the position and size of a view's rectangle and depth range.
//   In:  r3 view {+4 to +24 three pairs of limits, +28 to +40 two more}
//   Out: 12 floats of shader constants in the device (+2112 on), marked to be sent to the GPU
// (name unconfirmed)
H3_REPLACE_INT(82170F30, device_set_viewport_planes, {
    constexpr uint32_t kDirty = 0x8319AFA0;  // which bit says "changed", worked out the first time
    uint32_t view = ctx.r3.u32;
    // The first time, work out which "changed" bit these constants have. The game remembers that in a bit of its own
    uint32_t once = Load32(kDirty + 16);
    if ((once & 1) == 0)
    {
        Store32(kDirty + 16, once | 1);
        Store64(kDirty, 1ull << 60);
        Store32(kDirty + 8, 0);
    }
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t one = Load32(kOne), zero = Load32(kZero);
    // How large the view is in each direction
    double width = Single(Real(view + 16) - Real(view + 12)), height = Single(Real(view + 24) - Real(view + 20));
    double depth = Single(Real(view + 8) - Real(view + 4));
    uint32_t device = Load32(kDevice);
    // The first constant (four numbers): the sizes
    StoreFloat(device + 2116, width);
    StoreFloat(device + 2112, depth);
    Store32(device + 2124, one);
    StoreFloat(device + 2120, height);
    device = Load32(kDevice);
    // The second: where each begins
    uint32_t a = Load32(view + 20), b = Load32(view + 12), c = Load32(view + 4);
    Store32(device + 2128, c);
    Store32(device + 2140, zero);
    Store32(device + 2136, a);
    Store32(device + 2132, b);
    device = Load32(kDevice);
    // The third: the other two pairs, as where they begin and how large they are
    uint32_t near = Load32(view + 36), left = Load32(view + 28);
    double far = Single(Real(view + 40) - Real(view + 36)), right = Single(Real(view + 32) - Real(view + 28));
    Store32(device + 2156, near);
    StoreFloat(device + 2144, right);
    Store32(device + 2152, left);
    StoreFloat(device + 2148, far);
    // Mark all three as changed
    uint32_t offset = Load32(kDirty + 8) * 8;
    device = Load32(kDevice);
    Store64(device + offset, Load64(device + offset) | Load64(kDirty));
    return view;
})

// Sorts the particle systems into four lists, one for each time particles are drawn in a frame.
//   In:  r3 which player's view, or NONE
//   Out: the lists at 0x827F1A10 (2564 bytes each: 8-byte entries {handle, a byte}, the count at +2560);
//        0x828C43B0 = the player's appearance, or a default one
// (name unconfirmed)
H3_REPLACE_INT(82152610, particle_system_lists_build, {
    constexpr uint32_t kLists = 0x827F1A10;  // lists of particle systems, sorted for drawing
    uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Make the four lists empty
    for (uint32_t list = kLists + 2560; int32_t(list) < int32_t(kLists + 12816); list += 2564)
        Store32(list, 0);
    // Is this view one player's own? Then some systems are only for that player
    bool alone = player != kNone && Load32(objects::TlsSlot(ctx, 268) + player * 12 + 1412) == 0;
    uint32_t who = alone ? player : kNone;
    // Set up a cursor over all particle systems on the stack
    uint32_t sort = frame.Address(0), current = frame.Address(16), iterator = frame.Address(20);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 340));
    uint32_t cluster = Call(ctx, base, sub_82084740, iterator);
    Store32(current, cluster);
    // Go through all of them
    while (cluster != 0)
    {
        // When should it be drawn? 0 to 3 is one of the lists, everything else means not at all
        int32_t kind = int32_t(Call(ctx, base, sub_82152750, cluster, who, sort));
        if (kind < 4)
        {
            uint32_t list = uint32_t(kind) * 2564 + kLists;
            uint32_t handle = Load32(iterator + 4), byte = Load8(sort);
            // Add it at the end of the list
            Store32(list + Load32(list + 2560) * 8, handle);
            Store8(list + Load32(list + 2560) * 8 + 4, byte);
            Store32(list + 2560, Load32(list + 2560) + 1);
        }
        cluster = Call(ctx, base, sub_82084740, iterator);
        Store32(current, cluster);
    }
    // The player's own colours and so on, or a default from the game's data
    uint32_t result = Call(ctx, base, sub_82088CD0, player);
    Store32(0x828C43B0, result);
    if (result == 0)
        Store32(0x828C43B0, 0x820416F8);
    return result;
})

// Finds where a key is, or where it should go, in a hash table with 12287 places.
// Mixes the key's bits to pick a place; when another key is there it tries places 1, 3, 5... further on.
//   In:  r3 unused; r4 the key (64-bit); r5 a number (0 to 63) that has to match too
//   Out: r3 = the address of the place (empty, or holding the key), or 0 after 11 tries
//        +0x4713C counts the extra tries, +0x47138 the failures
// (name unconfirmed)
H3_REPLACE_INT(821717A0, resource_hash_find_slot, {
    constexpr uint32_t kCounters = 0x830F5D70, kTable = kCounters + 65536 - 4092;  // tables for drawing: entries, and how many
    uint64_t key = ctx.r4.u64;
    uint32_t tag = ctx.r5.u32, low = uint32_t(key), high = uint32_t(key >> 32);
    // Mix the bits of the key well, so that keys that are almost the same end up in very different places
    uint32_t mix = low - high - tag;
    mix ^= tag >> 13;
    uint32_t second = high - mix - tag;
    second ^= mix << 8;
    uint32_t third = tag - second;
    mix = third - mix;
    mix ^= second >> 13;
    // The first place to try. An empty one means that the key isn't in the table
    uint32_t index = HashSlot(mix);
    uint32_t entry = Load32(kTable + index * 4);
    if (entry == 0)
        return kTable + index * 4;
    uint32_t probes = Load32(kCounters + 291132);
    for (uint32_t step = 0;;)
    {
        // Is it this key? The number has to be the same as well (the upper 6 bits of +12)
        uint64_t stored = (uint64_t(Load32(entry + 4)) << 32) + Load32(entry);
        if (stored == key && (Load32(entry + 12) >> 26) == tag)
            return kTable + index * 4;
        // No: try the next place, and count that we had to
        uint32_t next = step + index + 1;
        ++probes;
        step += 2;
        Store32(kCounters + 291132, probes);
        index = HashSlot(next);
        // 11 tries are enough
        if (int32_t(step) > 20)
        {
            Store32(kCounters + 291128, Load32(kCounters + 291128) + 1);
            return 0;
        }
        entry = Load32(kTable + index * 4);
        if (entry == 0)
            return kTable + index * 4;
    }
})

// Picks the values of five shader parameters out of a list. See PickEntries above.
// (name unconfirmed)
H3_REPLACE_INT(82460330, shader_parameters_pick_5, {
    return PickEntries(ctx.r3.u32, ctx.r4.u32, 0x82024CFC, 0x82024CD8, 5);
})

// Picks the values of two shader parameters out of a list. See PickEntries above.
// (name unconfirmed)
H3_REPLACE_INT(82465540, shader_parameters_pick_2, {
    return PickEntries(ctx.r3.u32, ctx.r4.u32, 0x82024BC8, 0x82024BA8, 2);
})

// Saves nine counters of what has been collected for drawing, so render_state_pop can go back to them.
// Lets a nested view (a mirror, another player's screen) add its own things and drop them afterwards.
//   In:  nothing
//   Out: the saved copy on the stack at 0x827E88B8; r3 = the first counter
// (name unconfirmed)
H3_REPLACE_INT(82153D28, render_state_push, {
    // One more on the stack
    uint32_t count = Load32(kStackCount) + 1;
    Store32(kStackCount, count);
    // Read all nine first, then store them: the original does it in that order too
    uint16_t values[9];
    for (int i = 0; i < 9; ++i)
        values[i] = uint16_t(Load16(kState + kPushOrder[i].state));
    uint32_t record = kStackRecords + count * 18;
    for (int i = 0; i < 9; ++i)
        Store16(record + kPushOrder[i].record, values[i]);
    // The original has one of them left in r3
    return values[5];
})

// Goes back to the nine counters render_state_push saved last.
//   In:  nothing
//   Out: the counters (in the block at 0x82761558); nothing when nothing was saved
// (name unconfirmed)
H3_REPLACE_INT(82172E70, render_state_pop, {
    int32_t count = int32_t(Load32(kStackCount));
    // Nothing was saved
    if (count < 0)
        return ctx.r3.u32;
    Store32(kStackCount, uint32_t(count - 1));
    uint32_t record = kStackRecords + uint32_t(count) * 18;
    // Copy the nine counters back
    for (const StackField& field : kPushOrder)
        Store16(kState + field.state, Load16(record + field.record));
    return kStackRecords + 2;
})

// Resets the parts added since the last render_state_push.
// Goes over the groups added since then, and clears the first word of every 88-byte part they hold.
//   In:  nothing
//   Out: the parts cleared; flag 8 on each group that has any
// (name unconfirmed)
H3_REPLACE_INT(82162750, render_state_clear_pending, {
    // Where are we now, and where were we when the stack was last pushed?
    uint32_t last = Load16(kState + 2);
    int32_t index = int32_t(Load16(kStackRecords + Load32(kStackCount) * 18)) - 1;
    uint32_t entry;
    if (index < int32_t(last) - 1)
    {
        // Begin with the first group after that
        index = index + 1;
        entry = kState + 4 + uint32_t(index) * 16;
    }
    else
    {
        // None was added
        index = -1;
        entry = 0;
    }
    if (entry == 0)
        return ctx.r3.u32;
    uint32_t next = kState + 4 + uint32_t(index) * 16;
    for (;;)
    {
        // Which parts belong to this group?
        int32_t first = int32_t(Load32(entry + 4)), end = int32_t(Load16(entry + 8)) + first;
        if (first < end)
        {
            // Clear the first word of each (88 bytes) and set flag 8 on the group
            uint32_t at = kState + 12376 + uint32_t(first) * 88;
            uint32_t left = uint32_t(end - first);
            do
            {
                Store32(at, 0);
                --left;
                Store16(entry, Load16(entry) | 8);
                at += 88;
            } while (left != 0);
        }
        // That was the last group
        if (index >= int32_t(Load16(kState + 2)) - 1)
            return ctx.r3.u32;
        next += 16;
        ++index;
        entry = next;
        if (entry == 0)
            return ctx.r3.u32;
    }
})

// Switches the shaders to one of the scenario's lights.
// Only looks the light up (sub_8216FBF8) when it isn't the current one.
//   In:  r3 which light
//   Out: its direction and colour in the shader constants (device +5872 and +5888), marked to be sent
// (name unconfirmed)
H3_REPLACE_INT(8216FB18, render_set_palette_light, {
    constexpr uint32_t kMode = 0x8273A190, kVectors = 0x8281DC14, kDirty = 0x8319B000;
    uint32_t result = ctx.r3.u32;
    // Another light than last time: get its direction and colour
    if (Load32(kMode) != result)
    {
        GuestFrame frame(ctx, base, 16);
        result = Call(ctx, base, sub_8216FBF8, result, kVectors, kVectors + 16);
        Store32(kMode, result);
    }
    // The first time, work out which "changed" bits these constants have (6 is bits 1 and 2)
    uint32_t once = Load32(kDirty + 16);
    if ((once & 1) == 0)
    {
        Store32(kDirty + 16, once | 1);
        Store64(kDirty, 6);
        Store32(kDirty + 8, 0);
    }
    uint32_t device = Load32(kDevice);
    // Copy both into the shader constants
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(device + 5872 + i, Load32(kVectors + 16 + i));
    device = Load32(kDevice);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(device + 5888 + i, Load32(kVectors + i));
    // Mark them as changed
    uint32_t offset = Load32(kDirty + 8) * 8;
    device = Load32(kDevice);
    Store64(device + offset, Load64(device + offset) | Load64(kDirty));
    return result;
})

// Sets how texture coordinates outside 0 to 1 behave for one of the 26 texture slots.
// Does nothing when the slot already has these settings.
//   In:  r3 slot; r4, r5 and r6 the setting for each of the three directions
//   Out: three fields of the slot's word in the device, marked to be sent to the GPU
// (name unconfirmed)
H3_REPLACE_INT(82167BE0, device_set_texture_clamp, {
    constexpr uint32_t kCache = 0x827C6110, kCodes = 0x8273A1C8;
    uint32_t slot = ctx.r3.u32, source = ctx.r4.u32, op = ctx.r5.u32, destination = ctx.r6.u32;
    // Put the three settings into one number, to compare with what the slot has. Nothing to do if that is the same
    uint32_t packed = (((source << 4) | op) << 4) | destination;
    if (Load32(kCache + slot * 4) == packed || int32_t(slot) < 0 || slot >= 26)
        return slot;
    Store32(kCache + slot * 4, packed);
    // Each slot has six words (24 bytes) in the device, and one "changed" bit
    uint32_t offset = (slot + 48) * 24;
    uint64_t dirty = ppc::Srd(1ull << 63, uint64_t(slot + 32));
    // One field for each direction; a table turns the game's setting into the hardware's
    SetClampField(offset, Load32(kCodes + source * 4), 10, 19, 21, dirty);
    SetClampField(offset, Load32(kCodes + op * 4), 13, 16, 18, dirty);
    SetClampField(offset, Load32(kCodes + destination * 4), 16, 13, 15, dirty);
    return 0;
})

// Sets a render camera up from the player's camera, or with default values.
//   In:  r3 render camera; r4 {+0 position, +40 forward, +52 up, +104 and +108 field of view}, or 0
//   Out: +0 position, +12 forward, +24 up, +40 and +44 field of view and shape, +92 and +96 the nearest and
//        farthest distance drawn (1/128 and 10240)
// (name unconfirmed)
H3_REPLACE_INT(82148798, camera_init_from, {
    uint32_t camera = ctx.r3.u32, source = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Copy position, forward and up
    if (source != 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + i, Load32(source + i));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + 12 + i, Load32(source + 40 + i));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + 24 + i, Load32(source + 52 + i));
        // And the field of view, times a constant
        Store32(camera + 40, Load32(source + 104));
        double vertical = Real(source + 108);
        Store32(camera + 44, Load32(source + 108));
        ppc::FlushModeOff flushModeOff(ctx);
        double scale = Real(0x8204B80C);  // 0.785
        StoreFloat(camera + 40, Single(Real(camera + 40) * scale));
        StoreFloat(camera + 44, Single(vertical * scale));
    }
    else
    {
        // No camera: the default ones from the game's data
        uint32_t width = Load32(0x8273A248), height = Load32(0x8273A24C);  // 1152 and 640, to divide by
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + i, Load32(0x8203AA90 + i));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + 12 + i, Load32(0x8203AACC + i));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + 24 + i, Load32(0x8203AAE4 + i));
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // How much we see from top to bottom, worked out from how much we see from side to side and the screen's
            // shape: the tangent of half the angle...
            ctx.f1.f64 = Single(Real(0x827BE754) * Real(kHalf));
        }
        Call(ctx, base, sub_8211A438);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // ... divided by width / height...
            double tangent = Single(ctx.f1.f64);
            double aspect = Single(Single(double(int16_t(width))) / Single(double(int16_t(height))));
            ctx.f1.f64 = Single(tangent / aspect);
            ctx.f2.f64 = ppc::LoadDouble(0x82000C88);  // 1.0
        }
        Call(ctx, base, sub_82081228);
        ppc::FlushModeOff flushModeOff(ctx);
        // ... and back to an angle (arctangent), times two
        double angle = Single(ctx.f1.f64);
        Store32(camera + 44, Load32(kOne));
        StoreFloat(camera + 40, Single(angle * Real(0x820242D8)));
    }
    Store8(camera + 36, 0);
    // The nearest and farthest distance drawn
    Store32(camera + 92, Load32(0x8273A240));
    Store8(camera + 116, 0);
    Store32(camera + 96, Load32(0x8273A244));
    return camera;
})

// Works out the numbers that an effect's curves can depend on (its age, the time and so on), as far as that wasn't done yet for
// this drawing.
//   In:  r3 the numbers {+0 and +8 the sources, +52 what is done, +56 what is available}; r4 what is asked for
//   Out: +16 on: the values; +52 now includes them
// (name unconfirmed)
H3_REPLACE_INT(8214BCF0, effect_inputs_update, {
    uint32_t inputs = ctx.r3.u32, done = Load32(inputs + 52);
    // What is asked for, is available, and isn't done yet
    uint32_t bits = Load32(inputs + 56) & ~done & ctx.r4.u32;
    if ((bits & 2) != 0)
    {
        uint32_t time = objects::TlsSlot(ctx, 188);
        int32_t ticks = int16_t(Load16(time + 4)), now = int32_t(Load32(time + 12));
        // A division that has no answer: let the original do what it does there
        if (ticks == 0 || (now == INT_MIN && ticks == -1))
            return std::nullopt;  // divw undefined: the original's
    }
    if (bits != 0)
    {
        // Two values straight from the source
        if ((bits & 0x30) != 0)
        {
            uint32_t source = Load32(inputs + 8);
            Store32(inputs + 28, Load32(source + 44));
            Store32(inputs + 32, Load32(source + 48));
        }
        // Four more from the other source (452 is bits 2, 6, 7 and 8)
        if ((bits & 452) != 0)
        {
            uint32_t source = Load32(inputs);
            Store32(inputs + 20, Load32(source + 28));
            StoreFloat(inputs + 36, Single(double(int32_t(Load32(source + 40)))));
            Store32(inputs + 40, Load32(source + 32));
            Store32(inputs + 44, Load32(source + 36));
        }
        // And the time within the current second, which repeats
        if ((bits & 2) != 0)
        {
            uint32_t time = objects::TlsSlot(ctx, 188);
            int32_t ticks = int16_t(Load16(time + 4)), now = int32_t(Load32(time + 12));
            double scale = Real(time + 8);
            Store32(inputs + 52, done | bits);
            // What is left of the ticks after whole seconds are taken away
            int32_t within = now - (now / ticks) * ticks;
            ppc::FlushModeOff flushModeOff(ctx);
            StoreFloat(inputs + 16, Single(Single(double(within)) * scale));
            return inputs;
        }
    }
    Store32(inputs + 52, done | bits);
    return inputs;
})

// Goes back to the previous of two render settings that were saved together.
//   In:  nothing (the stack at 0x8281DC68: +30860 how many are saved)
//   Out: +6276 (also copied to 0x827BB5F8 +1032) and +30856 = the values saved last
// (name unconfirmed: what the two settings are isn't known)
H3_REPLACE_INT(82163450, render_state_stack_pop, {
    constexpr uint32_t kStack = 0x8281DC68, kMirror = 0x827BB5F8;
    // One fewer on the stack
    uint32_t depth = Load32(kStack + 30860) - 1;
    Store32(kStack + 30860, depth);
    // Copy both settings back
    uint32_t value = Load32(kStack + 30868 + depth * 4);
    Store32(kStack + 6276, value);
    uint32_t other = Load32(kStack + 30892 + depth * 4);
    Store16(kMirror + 1032, value);
    Store32(kStack + 30856, other);
    return ctx.r3.u32;
})

// Drops the object parts a nested view added, by going back to the previous list position.
//   In:  nothing ("render object": +0x3C00C how many positions are saved)
//   Out: +16384 and +0x3C004 (how many parts, see render_object_part_add) = the values saved last
// (name unconfirmed)
H3_REPLACE_INT(82172F50, render_object_stack_pop, {
    uint32_t block = objects::TlsSlot(ctx, 740), counter = block + 0x3C00C;
    // One fewer on the stack
    uint32_t depth = Load32(counter) - 1;
    Store32(counter, depth);
    // Copy both positions back; what came after them in the lists no longer counts
    Store32(block + 16384, Load32(block + (depth + 61445) * 4));
    Store32(block + 0x3C004, Load32(block + (depth + 61451) * 4));
    return ctx.r3.u32;
})

// Adds one part of an object to the list of things to draw.
//   In:  r3 the object's draw record (bits 1 to 15 of its first word count its parts); r4 to r10 what to draw, stored
//        as they are
//   Out: r3 = the part's index in the list (room for 8192, 28 bytes each), or NONE when full
// (name unconfirmed)
H3_REPLACE_INT(821644B8, render_object_part_add, {
    uint32_t owner = ctx.r3.u32, block = objects::TlsSlot(ctx, 740), counter = block + 0x3C004;
    uint32_t index = Load32(counter);
    // The list is full
    if (int32_t(index) >= 8192)
        return kNone;
    Store32(counter, index + 1);
    // Fill in the entry (28 bytes)
    uint32_t command = block + index * 28;
    Store32(command + 16388, ctx.r10.u32);
    Store32(command + 16392, ctx.r4.u32);
    Store32(command + 16396, ctx.r5.u32);
    Store16(command + 16400, ctx.r7.u32);
    Store16(command + 16402, ctx.r6.u32);
    Store16(command + 16404, ctx.r8.u32);
    Store32(command + 16408, ctx.r9.u32);
    Store32(command + 16412, 0);
    // One more part for this object. The count starts at bit 1, so 2 is one; the top 16 bits and bit 0 stay as they
    // are
    uint32_t word = Load32(owner);
    Store32(owner, Insert((word & ~1u) + 2, word, 0, 31, 15));
    return index;
})

// Forgets every ripple on the water, and three values the renderer remembers with them.
//   In:  nothing ("interaction ripples": 128 entries of 40 bytes)
// (name unconfirmed)
H3_REPLACE_INT(8244ACE8, water_ripples_initialize_for_new_map, {
    uint32_t entries = objects::TlsSlot(ctx, 480);
    if (entries != 0)
    {
        // "None" in all 128 of them
        for (uint32_t i = 0; i < 128; ++i)
            Store32(entries + 36 + i * 40, kNone);
    }
    Store32(0x8281DC64, 0);
    Store32(0x828C46F0, 0);
    Store32(0x8273A184, kNone);
    return ctx.r3.u32;
})

// Puts ten of the renderer's remembered values back to "none" or 0, so nothing counts as already set.
// (name unconfirmed)
H3_REPLACE_INT(82170020, render_globals_reset, {
    // Each of these remembers what the graphics chip was last told. "None" is -1, with 16 or 32 bits
    Store32(0x82738D1C, kNone);
    // And this one is a real number: 0.0
    Store32(0x828C4708, Load32(0x8202251C));
    Store16(0x827BBAA4, 0xFFFF);
    Store32(0x82737704, kNone);
    Store16(0x827BBAA8, 0xFFFF);
    Store32(0x8273A150, kNone);
    Store16(0x827BBAAC, 0xFFFF);
    Store32(0x8273A154, kNone);
    Store32(0x828C470C, 0);
    Store32(0x8273A158, kNone);
    return ctx.r3.u32;
})

// Puts the renderer's debugging settings back to their defaults, if they were changed (0x828C4838).
// (name unconfirmed: "debug" is a guess)
H3_REPLACE_INT(82172B88, render_reset_debug_state, {
    uint32_t pending = Load8(0x828C4838);
    Store8(0x828C482F, 0);  // + 18479
    // Nothing was changed
    if (pending == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The defaults
    Store32(0x8281DAB8, 13);
    Store32(0x8281DAB4, 5);
    Store32(0x8281DAB0, 8);
    Store32(0x8281DAAC, 17);
    uint32_t result = Call(ctx, base, sub_820800C8, 0x8273A1D8u, 0u, 104u);
    Store8(0x828C4838, 0);
    // And a vector (16 bytes), copied from where the original is kept
    for (uint32_t i = 0; i < 16; i += 4)
    {
        uint32_t word = Load32(0x8273A160 + i);
        Store32(0x830F5D20 + i, word);
    }
    return result;
})

// Starts a colour effect over the whole screen, if one is waiting (0x828C4843).
//   In:  r3 the colour, 8 bytes
//   Out: the effect at 0x8286531C, covering 0 to 1 in both directions
// (name unconfirmed)
H3_REPLACE_INT(8217FDD0, render_fade_start, {
    constexpr uint32_t kPending = 0x828C4843, kColor = 0x8286532C, kFade = 0x8286531C;
    // None is waiting
    if (Load8(kPending) == 0)
        return ctx.r3.u32;
    Store64(kColor, Load64(ctx.r3.u32));
    Store8(kPending, 0);
    Store8(0x828C4848, 1);
    // The whole screen: from 0 to 1 in both directions
    uint32_t zero = Load32(0x8202251C), one = Load32(0x820221FC);  // 0.0; 1.0
    Store32(kFade, zero);
    Store32(kFade + 4, zero);
    Store32(kFade + 8, one);
    Store32(kFade + 12, one);
    return ctx.r3.u32;
})

// Sets how bright the scene is shown, in camera stops: one more stop is twice as bright.
//   In:  f1 stops
//   Out: TLS 224 ("scripted exposure globals") +4 = 2 to the power of the stops, +8 = minus the stops
// (name unconfirmed)
H3_REPLACE_INT(8244D778, scripted_exposure_set, {
    double stops = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    h3::GuestRef<float>(objects::TlsSlot(ctx, 224) + 8) = float(ppc::Neg(stops));
    // 2 to the power of the stops. (The game's power function takes f1 and f2)
    ctx.f1.f64 = ppc::LoadDouble(0x82001258);  // 2.0
    ctx.f2.f64 = stops;
    Call(ctx, base, sub_82098C90);
    h3::GuestRef<float>(objects::TlsSlot(ctx, 224) + 4) = float(ctx.f1.f64);
    return ctx.r3.u32;
})

// Starts a scripted change of the scene's brightness that takes some time.
//   In:  f1 to f4 the four values the change uses; f5 how long, in seconds
//   Out: TLS 224: flag 4 on, +20 to +32 the values, +36 now, +40 when it ends (in ticks, rounded up)
// (name unconfirmed)
H3_REPLACE_INT(8244D6D0, scripted_exposure_start, {
    uint32_t time = objects::TlsSlot(ctx, 188), marker = objects::TlsSlot(ctx, 224);
    // Note what was asked for, and that it starts now
    Store32(marker, Load32(marker) | 4);
    StoreFloat(marker + 28, ctx.f3.f64);
    StoreFloat(marker + 32, ctx.f4.f64);
    StoreFloat(marker + 20, ctx.f1.f64);
    StoreFloat(marker + 24, ctx.f2.f64);
    Store32(marker + 36, Load32(time + 12));
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How many ticks it takes, rounded up
        double ticks = Single(double(int16_t(Load16(time + 4))));
        ctx.f1.f64 = Single(ticks * ctx.f5.f64);
    }
    uint32_t result = Call(ctx, base, sub_820EDF18);
    int32_t rounded = ppc::Fctiwz(Single(ctx.f1.f64));
    marker = objects::TlsSlot(ctx, 224);
    Store32(marker + 40, Load32(marker + 36) + uint32_t(rounded));
    return result;
})

// Gives the two sizes sub_82086FF0 knows for a texture format, into the places given.
//   In:  r3 format; r4 and r5 where to put them, or 0
// (name unconfirmed)
H3_REPLACE_INT(82161858, texture_format_get_element_sizes, {
    uint32_t first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Always ask for both, on the stack, and then copy those that are wanted
    uint32_t result = Call(ctx, base, sub_82086FF0, ctx.r3.u32, frame.Address(0), frame.Address(4));
    if (first != 0)
        Store32(first, Load32(frame.Address(0)));
    if (second != 0)
        Store32(second, Load32(frame.Address(4)));
    return result;
})

// Gives a texture's width, height and depth in pixels. The hardware stores each minus 1, packed into one word in one
// of three ways. A texture with a border (+40 bit 31) counts 2 pixels more.
//   In:  r3 texture; r4, r5 and r6 where to put width, height and depth
// (name unconfirmed)
H3_REPLACE_INT(82161260, texture_get_dimensions, {
    uint32_t texture = ctx.r3.u32, width = ctx.r4.u32, height = ctx.r5.u32, depth = ctx.r6.u32;
    // Which of the three ways? (0 is one-dimensional, 2 three-dimensional, the others flat.) `extra` is what the
    // hardware's numbers lack: 1, or 3 with a border
    uint32_t kind = (Load32(texture + 48) >> 9) & 3, extra = ((Load32(texture + 40) >> 31) & 1) * 2 + 1;
    if (kind == 0)
    {
        // One number of 24 bits
        Store32(width, (Load32(texture + 36) & 0x00FFFFFF) + extra);
        Store32(height, 1);
        Store32(depth, 1);
    }
    else if (kind == 2)
    {
        // Three numbers of 11, 11 and 10 bits
        Store32(width, (Load32(texture + 36) & 0x7FF) + extra);
        Store32(height, ((Load32(texture + 36) >> 11) & 0x7FF) + extra);
        Store32(depth, ((Load32(texture + 36) >> 22) & 0x3FF) + extra);
    }
    else
    {
        // Two numbers of 13 bits
        Store32(width, (Load32(texture + 36) & 0x1FFF) + extra);
        Store32(height, ((Load32(texture + 36) >> 13) & 0x1FFF) + extra);
        Store32(depth, 1);
    }
    return texture;
})

// Frees what the GPU keeps for a beam.
//   In:  r3 handle ("c_beam_gpu"), or NONE
// (name unconfirmed)
H3_REPLACE_INT(824649C8, beam_gpu_delete, {
    uint32_t handle = ctx.r3.u32;
    if (handle == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 48);
    // Free the chain of data that hangs from it, note that it has none, and then delete the entry itself
    uint32_t entry = Load32(objects::TlsSlot(ctx, 488) + 68) + ((handle << 4) & 0x000FFFF0);
    Call(ctx, base, sub_82464A28, Load32(entry + 8), 1u);
    Store32(entry + 8, kNone);
    Store16(entry + 12, 0);
    return Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 488), handle);
})

// Takes some memory that lasts for one frame, in pieces of 32 bytes.
//   In:  r3 how many bytes
//   Out: r3 = its record in the pool at 0x82761558, or 0 for none; a full pool (512 pieces) gives the pool's first
//        record again
// (name unconfirmed)
H3_REPLACE_INT(82157A88, render_scratch_allocate, {
    int32_t bytes = int32_t(ctx.r3.u32);
    if (bytes <= 0)
        return 0;
    constexpr uint32_t kPool = 0x82761558, kUsed = kPool + 0x1FABC, kBlocks = kPool + 0x1F2BC;
    uint32_t used = Load16(kUsed);
    // How many pieces of 32 bytes that is, rounded up
    int32_t total = int32_t(used) + ((bytes + 31) >> 5);
    if (total >= 512)
        return kBlocks;
    Store16(kUsed, uint32_t(total));
    // Each piece has a word in the list of records
    return used * 4 + kBlocks;
})

// Takes some memory from a 164 KB heap that is emptied as a whole.
//   In:  r5 how many bytes, rounded up to a multiple of 4
//   Out: r3 = where it starts in the heap (at 0x8283C2D0), or NONE when it is full; +0x2900C remembers the most ever
//        used
// (name unconfirmed)
H3_REPLACE_INT(8215ADD8, render_heap_allocate, {
    int32_t bytes = int32_t(ctx.r5.u32);
    // Round up to a multiple of 4
    int32_t whole = bytes / 4 * 4, size = bytes;
    if (bytes - whole != 0)
        size = bytes - (bytes - whole) + 4;
    constexpr uint32_t kHeap = 0x8283C2D0;  // memory for drawing: +8 how much is used
    uint32_t used = Load32(kHeap + 8);
    int32_t end = int32_t(used + uint32_t(size));
    // Full: 0x29000 is 164 KB
    if (end > 0x29000)
        return kNone;
    Store32(kHeap + 8, uint32_t(end));
    // A new record
    if (end > int32_t(Load32(kHeap + 0x2900C)))
        Store32(kHeap + 0x2900C, uint32_t(end));
    // The start of our piece: what was used before
    return used & 0x0FFFFFFF;
})

// Stores where the renderer's per-frame records are (see render_frame_record_start).
// (name unconfirmed)
H3_REPLACE_INT(8219A960, global_828E3DB0_set, {
    Store32(0x828E3DB0, ctx.r3.u32);
    return ctx.r3.u32;
})

// Notes at the start of a frame which pieces of the level (BSPs) are loaded and which zone is active.
//   In:  nothing
//   Out: the record at +0xF940 of *0x828E3DB0
// (name unconfirmed)
H3_REPLACE_INT(8219B2A0, render_frame_record_start, {
    uint32_t record = Load32(0x828E3DB0) + 0xF940;
    // Read everything first and then store it, as the original does
    uint32_t a = Load32(0x828A1ECC), b = Load32(0x828A1ED4), c = Load32(0x828A1ED0), d = Load32(0x828A1ED8), e = Load32(0x828A1EDC);
    uint32_t f = Load32(0x8274B79C);
    // (the first 1 says that the rest is filled in)
    Store32(record, 1);
    Store32(record + 12, a);
    Store32(record + 4, f);
    Store32(record + 8, b);
    Store32(record + 16, c);
    Store32(record + 20, d);
    Store32(record + 24, e);
    return ctx.r3.u32;
})

// Gives the sets of BSPs (pieces of the level) that are loaded, wanted and shown now, one bit each.
//   In:  nothing
//   Out: r3 {+4 loaded, +8 to +16 the three sets kept at 0x828A1ED0, +20 to +28 from the active zone set (the
//        scenario's +88, 36 bytes each)}; without a zone set those are 0
// (name unconfirmed)
H3_REPLACE_INT(82199A80, structure_bsp_masks_get, {
    uint32_t out = ctx.r3.u32;
    // Three sets as they are
    uint32_t a = Load32(0x828A1ED0), b = Load32(0x828A1ED4), c = Load32(0x828A1ED8);
    int32_t map = int32_t(Load32(0x8274B79C));  // which set of the level's parts is loaded
    Store8(out, 1);
    Store32(out + 8, a);
    Store32(out + 12, b);
    Store32(out + 16, c);
    // No zone set is active
    if (map == -1)
    {
        Store32(out + 4, 0);
        Store32(out + 24, 0);
        Store32(out + 28, 0);
        Store32(out + 20, 0);
        return out;
    }
    Store32(out + 4, Load32(0x828A1ECC));
    // What the zone set asks for, with the present state: `|` adds the ones in b, `& ~` takes away the ones in
    // `without`
    uint32_t entry = Load32(Load32(0x827CFF08) + 88) + uint32_t(map) * 36;  // the level's definition (the "scenario")
    uint32_t without = Load32(0x828A1EDC);
    uint32_t sixteen = Load32(entry + 16), twentyFour = Load32(entry + 24), twelve = Load32(entry + 12);
    Store32(out + 24, sixteen | b);
    Store32(out + 28, twentyFour & ~without);
    Store32(out + 20, twelve);
    return out;
})

// Updates the main loop's clocks for a new frame.
// The millisecond clock starts again at 0 after 49 days; when it does, the 64-bit count goes on.
//   In:  nothing ("main_timing")
//   Out: +16, +24 and +32 = the time at 0x830EA118; +40 = the milliseconds; r3 = the clock
// (name unconfirmed)
H3_REPLACE_INT(821A81B8, render_frame_time_update, {
    GuestFrame frame(ctx, base, 32);
    uint64_t stamp = Load64(0x830EA118);  // how long the last 15 frames took; +24 which is next
    // Another thread writes this value: don't read anything after it earlier than it
    std::atomic_thread_fence(std::memory_order_acquire);  // the original's lwsync
    uint32_t times = objects::TlsSlot(ctx, 312);
    Store64(times + 16, stamp);
    Store64(times + 24, stamp);
    Store64(times + 32, stamp);
    uint32_t now = Call(ctx, base, sub_82080608);
    times = objects::TlsSlot(ctx, 312);
    // Put the new 32 bits below the upper half of the old 64. If that is less than before, the clock has started
    // again at 0: add 1 to the upper half
    uint64_t last = Load64(times + 8), current = (last & 0xFFFFFFFF00000000ull) | now;
    Store64(times + 40, int64_t(current) < int64_t(last) ? current + (1ull << 32) : current);
    return now;
})

// Gives one of the 48-byte matrices kept from +68 on, in the game's own layout if asked.
//   In:  r3 device; r4 which matrix; r5 where to put a copy (scale 1, then 3 axes and position), or 0
//   Out: r3 = the matrix itself
// (name unconfirmed)
H3_REPLACE_INT(821744F0, device_get_transposed_matrix, {
    uint32_t matrix = ctx.r3.u32 + ctx.r4.u32 * 48 + 68, out = ctx.r5.u32;
    if (out == 0)
        return matrix;
    // Which place in the copy gets which place of the matrix: rows and columns are exchanged
    static constexpr uint32_t kPairs[][2] = { { 4, 0 },   { 16, 4 },  { 28, 8 },  { 8, 16 },  { 20, 20 }, { 32, 24 },
                                              { 12, 32 }, { 24, 36 }, { 36, 40 }, { 40, 12 }, { 44, 28 }, { 48, 44 } };
    for (const auto& pair : kPairs)
        Store32(out + pair[0], Load32(matrix + pair[1]));
    // The scale is 1
    Store32(out, Load32(0x820221FC));  // 1.0
    return matrix;
})

// Points the texture camera (a camera whose picture goes onto a texture) somewhere.
//   In:  r4 position; r5 forward; r6 up; f1 field of view
//   Out: TLS 164 ("render texture globals"); r3 is what sub_8244D370 left
// (name unconfirmed)
H3_REPLACE_INT(8244D4B0, texture_camera_set_view, {
    uint32_t probe = objects::TlsSlot(ctx, 164), zero = Load32(0x8202251C);  // 0.0
    // Switch it on
    Store32(probe + 8, 1);
    Store32(probe + 12, 1);
    Store32(probe + 16, 3);
    Store32(probe + 20, 0);
    // Position, no offset, forward and up
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(probe + 28 + i, Load32(ctx.r4.u32 + i));
    Store32(probe + 40, zero);
    Store32(probe + 44, zero);
    Store32(probe + 48, zero);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(probe + 64 + i, Load32(ctx.r5.u32 + i));
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(probe + 76 + i, Load32(ctx.r6.u32 + i));
    // Then the field of view, which is still in f1
    ctx.r3.u64 = 0;
    Call(ctx, base, sub_8244D370);
    return ctx.r3.u32;
})

// Gives the shaders two vectors, each with 1 as its fourth number.
//   In:  r3 and r4 the vectors
//   Out: shader constants in the device (+6192 and +6224), marked to be sent to the GPU
// (name unconfirmed)
H3_REPLACE_INT(8217A270, device_set_light_vectors, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, one = Load32(0x820221FC);  // 1.0
    uint32_t device = Load32(kDevice);
    // Read all three before storing any, as the original does
    uint32_t a0 = Load32(a), a1 = Load32(a + 4), a2 = Load32(a + 8);
    Store32(device + 6192, a0);
    Store32(device + 6196, a1);
    Store32(device + 6200, a2);
    Store32(device + 6204, one);
    // Mark this constant as changed
    OrDirty(device + 8, 1ull << 61);
    device = Load32(kDevice);
    uint32_t b0 = Load32(b), b1 = Load32(b + 4), b2 = Load32(b + 8);
    Store32(device + 6224, b0);
    Store32(device + 6228, b1);
    Store32(device + 6232, b2);
    Store32(device + 6236, one);
    OrDirty(device + 8, 1ull << 60);
    return a;
})

// Marks the shader constants a shader uses as already sent to the GPU. See WalkDirtyRanges above.
// (name unconfirmed)
H3_REPLACE_INT(8214D060, shader_constants_clear_dirty, { return WalkDirtyRanges(ctx.r3.u32, false); })

// Marks the shader constants a shader uses as changed, so they are sent again. See WalkDirtyRanges above.
// (name unconfirmed)
H3_REPLACE_INT(8214DDE0, shader_constants_set_dirty, { return WalkDirtyRanges(ctx.r3.u32, true); })

// Sends up to eight linked values to the shaders as one block of constants.
//   In:  r3 owner {+8 the first value's handle}; r4 shader state
//   Out: r3 is what sub_8214D8E0 (which sends them) left. The first value goes last
// (name unconfirmed)
H3_REPLACE_INT(82466398, shader_send_function_values, {
    uint32_t owner = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    // Start with 0 for all eight (16 bytes each)
    Store32(at(96), Load32(0x8202251C));  // 0.0
    Call(ctx, base, sub_8258E5C0, at(112), 0u, 112u);
    uint32_t values = objects::TlsSlot(ctx, 568), first = Load32(owner + 8);
    uint32_t count = 0;
    // Count the values: each has the handle of the next one at +8
    for (uint32_t handle = first; count < 8;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        handle = Load32(value + 8);
        ++count;
    }
    // Then go through them again and fill the block from its end
    uint32_t entry = at(96) + count * 16 - 16;
    for (uint32_t handle = first;;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        // A 16-bit whole number becomes a float. (The original does that through the stack)
        int64_t number = int64_t(int32_t(Load16(value + 2)));
        Store64(at(80), uint64_t(number));
        StoreFloat(entry, Single(double(number)));
        handle = Load32(value + 8);
        entry -= 16;
    }
    // Send the block
    return Call(ctx, base, sub_8214D8E0, state, Load32(state + 4), at(96));
})

// The same for the values in TLS 544, whose number is at +12.
// (name unconfirmed)
H3_REPLACE_INT(824632B0, shader_send_function_scalars, {
    uint32_t owner = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Store32(at(96), Load32(0x8202251C));  // 0.0
    Call(ctx, base, sub_8258E5C0, at(112), 0u, 112u);
    uint32_t values = objects::TlsSlot(ctx, 544), first = Load32(owner + 8);
    uint32_t count = 0;
    // See shader_send_function_values: count them, then fill the block from its end
    for (uint32_t handle = first; count < 8;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        handle = Load32(value + 8);
        ++count;
    }
    // The chain is read from the first to the last, but the block is filled from the last to the first
    uint32_t entry = at(96) + count * 16 - 16;
    for (uint32_t handle = first;;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        int64_t number = int64_t(int32_t(Load16(value + 12)));
        Store64(at(80), uint64_t(number));
        StoreFloat(entry, Single(double(number)));
        handle = Load32(value + 8);
        entry -= 16;
    }
    return Call(ctx, base, sub_8214D8E0, state, Load32(state + 4) + 12, at(96));
})

// The same as shader_send_function_values for another kind of shader.
// (name unconfirmed)
H3_REPLACE_INT(82465F48, shader_send_function_colors, {
    uint32_t owner = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Store32(at(96), Load32(0x8202251C));  // 0.0
    Call(ctx, base, sub_8258E5C0, at(112), 0u, 112u);
    uint32_t values = objects::TlsSlot(ctx, 568), first = Load32(owner + 8);
    uint32_t count = 0;
    // See shader_send_function_values: count them, then fill the block from its end
    for (uint32_t handle = first; count < 8;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        handle = Load32(value + 8);
        ++count;
    }
    // The chain is read from the first to the last, but the block is filled from the last to the first
    uint32_t entry = at(96) + count * 16 - 16;
    for (uint32_t handle = first;;)
    {
        uint32_t value = DatumTryAndGet(values, handle);
        if (value == 0)
            break;
        int64_t number = int64_t(int32_t(Load16(value + 2)));
        Store64(at(80), uint64_t(number));
        StoreFloat(entry, Single(double(number)));
        handle = Load32(value + 8);
        entry -= 16;
    }
    return Call(ctx, base, sub_8214D8E0, state, Load32(state + 4) + 12, at(96));
})

// Prepares one part of an object to be drawn: takes a place in the draw queue and sets its textures.
//   In:  r5 geometry; r6 the part {+24 to +30 vertex data, +40 index data}; r7 where to put a kind byte
//   Out: r3 = 1, or, when the queue is full, what the failed call left in r7
// (name unconfirmed)
H3_REPLACE_INT(82457368, render_object_add_textures, {
    uint32_t object = ctx.r5.u32, parts = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // Set the registers by hand: when the call fails, the answer is what it leaves in r7
    ctx.r7.u64 = 0;
    ctx.r3.u64 = 0x830F5D70;  // tables for drawing: entries, and how many
    Call(ctx, base, sub_824572C8);
    uint32_t entry = ctx.r3.u32;
    if (entry == 0)
        return ctx.r7.u32;
    constexpr uint32_t kDevice = 0x828368CC;  // the graphics chip's data
    // Find the geometry's data. Every thread has its own table
    uint32_t table = Load32(Load32(0x8274B898 + 8) + 0x2B074);  // +8 leads to what is known about the loaded file
    uint32_t values = Load32(Load32(table + objects::TlsSlot(ctx, 116) * 4) + 4);
    uint32_t value = values + (Load32(object + 124) & 0xFFFF) * 8;
    Store64(entry, uint64_t(Load32(value)) << 32 | Load32(value + 4));
    // Which index data to use, and what kind it is
    uint32_t first = Call(ctx, base, sub_8215EC70, object, uint32_t(Load16(parts + 40)));
    Call(ctx, base, sub_8214EA28, Load32(kDevice), Load32(first + 4));
    Store32(out, Load8(first));
    // Set one of the streams of vertex data
    auto send = [&](uint32_t index, uint32_t stage, uint32_t kind) {
        uint32_t texture = Call(ctx, base, sub_8215EB80, object, index);
        Call(ctx, base, sub_8214CF40, Load32(kDevice), stage, Load32(texture + 4), 0u, uint32_t(Load8(texture + 1)), kind);
    };
    // The points themselves
    send(Load16(parts + 24), 0, 1);
    // One of two others, whichever it has (65535 is the 16-bit "none")
    uint32_t second = Load16(parts + 28);
    if (second == 65535)
        second = Load16(parts + 26);
    if (second != 65535)
        send(second, 4, 2);
    // And a third, if it has one
    if (Load16(parts + 30) != 65535)
        send(Load16(parts + 30), 2, 1);
    return 1;
})

// Puts something in the list of one cluster (a small area of the level). Every cluster has the first entry of its
// list in a table, and every entry the next one. A bit per cluster says whether its list has been started, so the
// table never has to be cleared.
//   In:  r3 lists; r4 cluster {BSP, cluster}; r5 what to add; it becomes the first entry
// (name unconfirmed)
H3_REPLACE_INT(82155020, cluster_list_insert, {
    uint32_t map = ctx.r3.u32, value = ctx.r5.u32;
    // The original takes the two bytes apart by way of the stack, and leaves them there
    Store16(ctx.r1.u32 + 30, ctx.r4.u32);
    uint32_t low = Load8(ctx.r1.u32 + 31), high = uint32_t(int32_t(int8_t(Load8(ctx.r1.u32 + 30))));
    // Which bit is the cluster's? 32 bytes for each BSP, >> 5 finds the word in it (32 bits in each), & 31 the bit
    uint32_t bit = 1u << (low & 31), word = (high * 8 + (low >> 5)) * 4;
    // Where the cluster's first entry and our entry's "next" are kept
    uint32_t slot = (((high + 1) << 8) + low) * 2, back = (value + 4352) * 2;
    // The list isn't started: we are its only entry
    if ((Load32(map + word) & bit) == 0)
    {
        Store16(map + back, 0xFFFF);
        Store16(map + slot, value);
        uint32_t bits = map + (high << 5) + (low >> 5) * 4;
        Store32(bits, (1u << (low & 31)) | Load32(bits));
        return map;
    }
    // We come first, and the one that was first comes after us
    Store16(map + back, Load16(map + slot));
    Store16(map + slot, value);
    return map;
})
