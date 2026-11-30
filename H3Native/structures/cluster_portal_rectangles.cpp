// Per-bsp visibility work buffers on the caller's stack (the big render
// visibility pass sub_82154B00 sets them up and merges their screen
// rectangles), decompiled as H3_REPLACE_STORES (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). Reads the scenario and its
// BSPs in guest memory the way the originals do. Names are guesses ("name
// unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>
#include <unordered_map>

PPC_EXTERN_FUNC(sub_8209C078);  // structure_cluster_get_portal_neighbors (native STORES; writes r6's list)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // lis -32131 = 0x827D0000 - 248; lis -32118 = 0x828A0000 + 7884.
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;
    // lis -32254 = 0x82020000 + 9500; lis -32253 = 0x82030000 + 10552;
    // 0x82020000 + 25732.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kRealOneAndHalf = 0x82026484;

    // A loaded bsp's structure tag (the scenario's +24 block, 108 bytes,
    // +12 datum).
    uint32_t BspTag(uint32_t bsp)
    {
        uint32_t scenario = objects::Load32(kGlobalScenario);
        return objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + bsp * 108 + 12));
    }
}

// visibility_bsp_buffers_new(r3 buffers, r4 value) -> r3: +0 = r4, +4..+16
// = 0, 0, -1, 0, +17428 and the 16 bytes at +37920 = 0, and for each
// loaded bsp b one bit per cluster (sbsp +108 count, rounded up to words)
// cleared at +20 + 64 b (name unconfirmed).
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
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t minusOne = objects::FloatRegisterBits(objects::Load32(kRealMinusOne));
    stores.Store32(buffers, ctx.r4.u32);
    stores.Store32(buffers + 17428, 0);
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(buffers + 37920 + i, 0);
    stores.Store32(buffers + 4, zero);
    stores.Store32(buffers + 8, zero);
    stores.Store32(buffers + 12, minusOne);
    stores.Store32(buffers + 16, zero);
    uint32_t mask = objects::Load32(kLoadedBspMask);
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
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

// visibility_merge_cluster_rectangles(r3 lists, r4 rectangles) -> r3. For
// each loaded bsp and each of its clusters (sbsp +180 count) whose bit is
// set in the bsp's 8-word row of lists, walks the cluster's chain of
// rectangles (s16 head at lists + 2 ((bsp + 1) 256 + cluster), next links
// at lists + 2 (index + 4352); rectangle i at r4 + 44 i + 4: +12..+24
// x0, x1, y0, y1, +36 a real, +40 merged-into index) and merges a
// rectangle A into the first later one B in its chain whose union's area
// is below 1.5 x the sum of both areas: A +40 = B, B = the union, B +36 =
// the smaller +36 (name unconfirmed).
H3_REPLACE_STORES(822B09E0, visibility_merge_cluster_rectangles, {
    uint32_t lists = ctx.r3.u32, rectangles = ctx.r4.u32;
    // Rectangles change while the walk reads them: read through what's
    // been stored so far.
    std::unordered_map<uint32_t, uint32_t> written;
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
    auto put = [&](uint32_t address, uint32_t bits) {
        written[address] = bits;
        stores.Store32(address, bits);
    };
    auto link = [&](int32_t index) { return int32_t(int16_t(objects::Load16(lists + uint32_t(index + 4352) * 2))); };
    double scale = double(objects::LoadFloat(kRealOneAndHalf));
    uint32_t mask = objects::Load32(kLoadedBspMask);
    constexpr int kMaxSteps = 1 << 20;
    int steps = 0;
    for (uint32_t bsp = 0; bsp < 32; bsp++)
    {
        if (((mask >> bsp) & 1) == 0)
            continue;
        int32_t count = int32_t(objects::Load32(BspTag(bsp) + 180));
        if (count <= 0)
            continue;
        if (count > 255)
            return std::nullopt;  // the original's byte counter never reaches it
        for (int32_t cluster = 0; cluster < count; cluster++)
        {
            uint32_t bits = objects::Load32(lists + (uint32_t(cluster >> 5) + bsp * 8) * 4);
            if (((bits >> (cluster & 31)) & 1) == 0)
                continue;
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
                    double a0 = real(first + 12), a1 = real(first + 16), a2 = real(first + 20), a3 = real(first + 24);
                    double b0 = real(second + 12), b1 = real(second + 16), b2 = real(second + 20), b3 = real(second + 24);
                    uint32_t u0 = objects::FloatRegisterBits(b0 > a0 ? word(first + 12) : word(second + 12));
                    uint32_t u1 = objects::FloatRegisterBits(b1 > a1 ? word(second + 16) : word(first + 16));
                    uint32_t u2 = objects::FloatRegisterBits(b2 > a2 ? word(first + 20) : word(second + 20));
                    uint32_t u3 = objects::FloatRegisterBits(b3 > a3 ? word(second + 24) : word(first + 24));
                    double t0 = b0 > a0 ? a0 : b0, t1 = b1 > a1 ? b1 : a1;
                    double t2 = b2 > a2 ? a2 : b2, t3 = b3 > a3 ? b3 : a3;
                    double united = Single(Single(t3 - t2) * Single(t1 - t0));
                    double areas = Single(Single(b3 - b2) * Single(b1 - b0));
                    areas = Single(Single(a3 - a2) * Single(a1 - a0) + areas);
                    areas = Single(areas * scale);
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

// cluster_list_new_with_neighbors(r3 list (72 bytes), r4 scenario datum,
// r5 cluster reference pointer) -> r3: +68 = -1, then the list (s32
// count, byte pairs) filled by structure_cluster_get_portal_neighbors
// with the cluster itself; count 0 when that finds nothing. Built in a
// stack copy (the callee writes it), then recorded word by word (name
// unconfirmed).
H3_REPLACE_STORES(82141130, cluster_list_new_with_neighbors, {
    constexpr uint32_t kListBytes = 72;
    uint32_t list = ctx.r3.u32;
    if (list & 3)
        return std::nullopt;
    if (run == Run::Check && list >= 0x10000)
        stores.Watch(list, kListBytes);
    uint16_t reference = objects::Load16(ctx.r5.u32);
    h3::native::GuestFrame frame(ctx, base, kListBytes);
    uint32_t copy = frame.Address(0);
    for (uint32_t i = 0; i < kListBytes; i += 4)
        h3::GuestRef<uint32_t>(copy + i) = objects::Load32(list + i);
    h3::GuestRef<uint32_t>(copy + 68) = objects::kNone;
    h3::GuestRef<uint32_t>(copy) = 0;
    uint32_t found = h3::native::Call(ctx, base, sub_8209C078, ctx.r4.u32, reference, 1, copy);
    if ((found & 0xFF) == 0)
        h3::GuestRef<uint32_t>(copy) = 0;
    for (uint32_t i = 0; i < kListBytes; i += 4)
        stores.Store32(list + i, objects::Load32(copy + i));
    return list;
})

#endif
