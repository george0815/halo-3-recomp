// Notes for finding out which rooms can be seen.
//
// A level is made of parts (BSPs), and those of rooms (clusters). The game goes from the room with the camera through the
// openings (portals) into the next ones, and notes for each room through which rectangle of the screen it can be seen.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>
#include <unordered_map>

PPC_EXTERN_FUNC(sub_8209C078);  // structure_cluster_get_portal_neighbors

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealOneAndHalf = 0x82026484;  // 1.5

    // A loaded bsp's structure tag (the scenario's +24 block, 108 bytes,
    // +12 datum).
    uint32_t BspTag(uint32_t bsp)
    {
        // The level's file has the list of its parts
        uint32_t scenario = objects::Load32(kGlobalScenario);
        return objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + bsp * 108 + 12));
    }
}

// Clears the notes about which rooms can be seen.
//   In:  r3 notes {+0 value, +4 to +16 usual plane, +20 bits: rooms, 16 words for each part, +17428 how many}; r4
//        value
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82154F20, visibility_bsp_buffers_new, {
    uint32_t buffers = ctx.r3.u32;
    if (buffers & 3)
        return std::nullopt;
    if (run == Run::Check && buffers >= 0x10000)
    {
        stores.Watch(buffers, 20);
        stores.Watch(buffers + 17428, 4);
        stores.Watch(buffers + 37920, 16);
    }
    // 0 and -1 through a register for numbers with a point, as the original does it
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t minusOne = objects::FloatRegisterBits(objects::Load32(kRealMinusOne));
    // The lists start without anything in them
    stores.Store32(buffers, ctx.r4.u32);
    stores.Store32(buffers + 17428, 0);
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(buffers + 37920 + i, 0);
    // The first rectangle has no size: from 0 to -1
    stores.Store32(buffers + 4, zero);
    stores.Store32(buffers + 8, zero);
    stores.Store32(buffers + 12, minusOne);
    stores.Store32(buffers + 16, zero);
    // For each part that is loaded: no room can be seen yet
    uint32_t mask = objects::Load32(kLoadedBspMask);
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
        // How many words does it take, with 32 bits in each?
        int32_t words = (int32_t(objects::Load32(BspTag(bsp) + 108)) + 31) >> 5;
        if (words < 0 || words > 4096)
            return std::nullopt;
        // memset (sub_8258E5C0) of whole words at a word boundary.
        uint32_t row = buffers + 20 + bsp * 64;
        for (int32_t i = 0; i < words; i++)
            stores.Store32(row + uint32_t(i) * 4, 0);
    }
    return buffers;
})

// A room can be seen through several rectangles. Puts two together where that saves drawing the room twice: when the
// rectangle around both isn't much larger than the two.
//   In:  r3 notes {bits: which rooms, then for each its first rectangle, then for each rectangle the next one}; r4
//        rectangles (44 bytes: +16 left, right, +24 top, bottom, +40 distance, +44 put together with)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822B09E0, visibility_merge_cluster_rectangles, {
    uint32_t lists = ctx.r3.u32, rectangles = ctx.r4.u32;
    // Rectangles change while the walk reads them: read through what's been stored so far. Rectangles change while we
    // go through them: look first at what was changed
    std::unordered_map<uint32_t, uint32_t> written;
    // Reads a word: the changed one if there is one, or else the game's
    auto word = [&](uint32_t address) {
        auto it = written.find(address);
        return it != written.end() ? it->second : objects::Load32(address);
    };
    auto real = [&](uint32_t address) {
        uint32_t bits = word(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    };
    // Writes a word, and remembers it for the reads that follow
    auto put = [&](uint32_t address, uint32_t bits) {
        written[address] = bits;
        stores.Store32(address, bits);
    };
    // The rectangles hang together in lists; this gives the next one
    auto link = [&](int32_t index) { return int32_t(int16_t(objects::Load16(lists + uint32_t(index + 4352) * 2))); };
    double scale = double(objects::LoadFloat(kRealOneAndHalf));
    // One bit for each part of the level that is loaded
    uint32_t mask = objects::Load32(kLoadedBspMask);
    constexpr int kMaxSteps = 1 << 20;
    int steps = 0;
    // Go through the loaded parts
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
        // How many openings between rooms does it have?
        int32_t count = int32_t(objects::Load32(BspTag(bsp) + 180));
        if (count <= 0)
            continue;
        if (count > 255)
            return std::nullopt;  // the original's byte counter never reaches it
        for (int32_t cluster = 0; cluster < count; cluster++)
        {
            // Can this room be seen? ">> 5" picks the word (32 bits in each), & 31 the bit
            uint32_t bits = objects::Load32(lists + (uint32_t(cluster >> 5) + bsp * 8) * 4);
            if (((bits >> (cluster & 31)) & 1) == 0)
                continue;
            // Compare each of its rectangles with all that follow
            int32_t a = int16_t(objects::Load16(lists + ((bsp + 1) * 256 + uint32_t(cluster)) * 2));
            while (a != -1)
            {
                uint32_t first = rectangles + uint32_t(a) * 44 + 4;
                int32_t b = link(a);
                while (b != -1)
                {
                    if (++steps > kMaxSteps)
                        return std::nullopt;
                    uint32_t second = rectangles + uint32_t(b) * 44 + 4;
                    // The four edges of both
                    double a0 = real(first + 12), a1 = real(first + 16), a2 = real(first + 20), a3 = real(first + 24);
                    double b0 = real(second + 12), b1 = real(second + 16), b2 = real(second + 20), b3 = real(second + 24);
                    // The rectangle around both: the smaller left and top, the larger right and bottom
                    uint32_t u0 = objects::FloatRegisterBits(b0 > a0 ? word(first + 12) : word(second + 12));
                    uint32_t u1 = objects::FloatRegisterBits(b1 > a1 ? word(second + 16) : word(first + 16));
                    uint32_t u2 = objects::FloatRegisterBits(b2 > a2 ? word(first + 20) : word(second + 20));
                    uint32_t u3 = objects::FloatRegisterBits(b3 > a3 ? word(second + 24) : word(first + 24));
                    double t0 = b0 > a0 ? a0 : b0, t1 = b1 > a1 ? b1 : a1;
                    double t2 = b2 > a2 ? a2 : b2, t3 = b3 > a3 ? b3 : a3;
                    // How large is it, and how large are the two?
                    double united = Single(Single(t3 - t2) * Single(t1 - t0));
                    double areas = Single(Single(b3 - b2) * Single(b1 - b0));
                    areas = Single(Single(a3 - a2) * Single(a1 - a0) + areas);
                    areas = Single(areas * scale);
                    // Less than one and a half times: put them together. The first one points to the second, which
                    // gets the new size and the smaller distance
                    if (united < areas)
                    {
                        put(first + 40, uint32_t(b));
                        double own = real(first + 36), other = real(second + 36);
                        put(second + 36, objects::FloatRegisterBits(own > other ? word(second + 36) : word(first + 36)));
                        put(second + 12, u0);
                        put(second + 16, u1);
                        put(second + 20, u2);
                        put(second + 24, u3);
                        break;
                    }
                    // Together they would be too large: leave them as they are, and try the next one
                    b = link(b);
                }
                if (++steps > kMaxSteps)
                    return std::nullopt;
                a = link(a);
            }
        }
    }
    return lists;
})

// Makes a list of a room and those next to it.
//   In:  r3 where to put it {+0 how many, +4 two bytes for each: part, room}; r4 level; r5 where the room is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82141130, cluster_list_new_with_neighbors, {
    constexpr uint32_t kListBytes = 72;
    uint32_t list = ctx.r3.u32;
    if (list & 3)
        return std::nullopt;
    if (run == Run::Check && list >= 0x10000)
        stores.Watch(list, kListBytes);
    uint16_t reference = objects::Load16(ctx.r5.u32);
    // The function that is called writes; so it gets a copy
    h3::native::GuestFrame frame(ctx, base, kListBytes);
    uint32_t copy = frame.Address(0);
    for (uint32_t i = 0; i < kListBytes; i += 4)
        h3::GuestRef<uint32_t>(copy + i) = objects::Load32(list + i);
    h3::GuestRef<uint32_t>(copy + 68) = objects::kNone;
    h3::GuestRef<uint32_t>(copy) = 0;
    uint32_t found = h3::native::Call(ctx, base, sub_8209C078, ctx.r4.u32, reference, 1, copy);
    // Nothing found
    if ((found & 0xFF) == 0)
        h3::GuestRef<uint32_t>(copy) = 0;
    for (uint32_t i = 0; i < kListBytes; i += 4)
        stores.Store32(list + i, objects::Load32(copy + i));
    return list;
})

#endif
