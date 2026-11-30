// Structure cluster lookups through a cluster reference (u16: high byte
// the s8 bsp index, low byte the cluster index), reading the scenario and
// its BSPs in guest memory the way the originals do (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism).
//
// Both originals store their cluster reference argument in their caller's
// parameter area (sth r3,22(r1)) to split its bytes; the ports record that
// store too.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <optional>
#include <vector>
#include <map>
#include <utility>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    // Guest globals (lis -32131 = 0x827D0000 - 248; lis -32118 =
    // 0x828A0000 + 7884; lis -32139 = 0x82750000 - 18532).
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // scenario tag address
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;   // one bit per loaded bsp (0-15)
    constexpr uint32_t kCurrentZoneSet = 0x8274B79C;  // index into the scenario's +88 block (36 bytes)
    constexpr uint32_t kParameterArea = 22;           // the callers' r1 + 22: where the originals store r3's low half

    constexpr uint32_t kLowestGuestAddress = 0x10000;
}

// structure_cluster_get_sound_environment(r3 cluster reference, r4 out
// name or null) -> guest address of the 164-byte element of the
// scenario's +1756 tag (+52 count, +56 elements; acoustics palette
// probably) the cluster uses: the sbsp cluster's (+184, 220 bytes) s8
// +25 picks an entry (8 bytes) of the sbsp's +136 block whose u16 +4
// indexes the palette (0 past its count); a cluster with none uses the
// palette's first element and stores "global_default" (lis -32252 =
// 0x82040000 - 5740 = 0x8203E994) in r4. 0 (r4 gets 0) while the
// rasterizer game state's +1 byte is clear, for no bsp or an unloaded one,
// or no tag (name unconfirmed).
H3_REPLACE_STORES(82165860, structure_cluster_get_sound_environment, {
    constexpr uint32_t kGlobalDefault = 0x8203E994;
    uint32_t reference = ctx.r3.u32, outName = ctx.r4.u32;
    if (run == h3::native::Run::Check && outName >= kLowestGuestAddress)
        stores.Watch(outName, 4);
    stores.Store16(ctx.r1.u32 + kParameterArea, uint16_t(reference));
    if (outName != 0)
        stores.Store32(outName, 0);
    if (objects::Load8(objects::TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return 0u;
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    if (bsp == -1)
        return 0u;
    if (uint32_t(bsp) > 15 || (objects::ShiftBit(uint32_t(bsp)) & objects::Load32(kLoadedBspMask)) == 0)
        return 0u;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t paletteDatum = objects::Load32(scenario + 1756);
    if (paletteDatum == objects::kNone)
        return 0u;
    uint32_t palette = objects::RawTagAddress(paletteDatum);
    if (palette == 0)
        return 0u;
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + uint32_t(bsp) * 108 + 12));
    uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(reference & 0xFF) * 220;
    int32_t index = objects::LoadS8(cluster + 25);
    if (index != -1)
    {
        int32_t entry = objects::Load16(objects::Load32(sbsp + 136) + uint32_t(index) * 8 + 4);
        if (entry >= int32_t(objects::Load32(palette + 52)))
            return 0u;
        return objects::Load32(palette + 56) + uint32_t(entry) * 164;
    }
    if (int32_t(objects::Load32(palette + 52)) <= 0)
        return 0u;
    if (outName != 0)
        stores.Store32(outName, kGlobalDefault);
    return objects::Load32(palette + 56);
})

// structure_cluster_get_zone_set_entry(r3 cluster reference, r4 out) ->
// the second word of the cluster's 12-byte entry, the first stored in r4:
// the current zone set's (scenario +88 block, 36 bytes, at the index in
// kCurrentZoneSet) +4 index picks a 44-byte element of the scenario's +64
// block whose +24 block (84 bytes) is indexed by the bsp's position among
// the zone set's +12 bsp mask (the popcount of the bits below it); its +76
// array, 12 bytes per cluster (name unconfirmed).
H3_REPLACE_STORES(821550D0, structure_cluster_get_zone_set_entry, {
    uint32_t reference = ctx.r3.u32, out = ctx.r4.u32;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    stores.Store16(ctx.r1.u32 + kParameterArea, uint16_t(reference));
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t zoneSet = objects::Load32(scenario + 88) + objects::Load32(kCurrentZoneSet) * 36;
    uint32_t below = objects::ShiftBit(uint32_t(int32_t(int8_t(uint8_t(reference >> 8))))) - 1;
    uint32_t position = uint32_t(std::popcount(below & objects::Load32(zoneSet + 12)));
    uint32_t structures = objects::Load32(objects::Load32(scenario + 64) + objects::Load32(zoneSet + 4) * 44 + 24);
    uint32_t entry = objects::Load32(structures + position * 84 + 76) + (reference & 0xFF) * 12;
    stores.Store32(out, objects::Load32(entry));
    return objects::Load32(entry + 4);
})

namespace
{
    // A cluster reference list (s32 count, then 2-byte entries: s8 bsp, u8
    // cluster) as sub_8209C078 builds it: entries it adds are kept here, the
    // rest read from guest memory (the stores are only recorded).
    struct ClusterList
    {
        uint32_t address;
        int32_t count;
        std::map<int32_t, std::pair<uint8_t, uint8_t>> added;

        std::pair<uint8_t, uint8_t> Entry(int32_t index) const
        {
            auto it = added.find(index);
            if (it != added.end())
                return it->second;
            uint32_t entry = address + 4 + uint32_t(index) * 2;
            return { objects::Load8(entry), objects::Load8(entry + 1) };
        }
        void Add(h3::native::GuestStores& stores, uint8_t bsp, uint8_t cluster)
        {
            uint32_t entry = address + 4 + uint32_t(count) * 2;
            added[count] = { bsp, cluster };
            count++;
            stores.Store32(address, uint32_t(count));
            stores.Store8(entry, bsp);
            stores.Store8(entry + 1, cluster);
        }
    };
}

// structure_cluster_get_portal_neighbors(r3 scenario datum, r4 cluster
// reference, r5 add itself, r6 list) -> whether the list (s32 count, then
// s8 bsp / u8 cluster pairs, at most 32 added) is non-empty: optionally
// adds the cluster, then for each of the cluster's s8 entries (+160 count,
// +164 address) the 516-byte structure in TLS 372 (+1024: s8 bsp pair,
// s16 count, 16-byte entries with s8 cluster pairs at +12) joining its
// bsp to another loaded one adds the other side's cluster of each entry
// whose cluster on this side is the cluster (unless already there); with
// an entry missing the other side (-1), each entry whose this-side byte is
// 255 adds its other side, no duplicate check (name unconfirmed; bsp
// connections probably).
H3_REPLACE_STORES(8209C078, structure_cluster_get_portal_neighbors, {
    constexpr uint32_t kTlsBspConnections = 372;
    constexpr uint32_t kConnectionBytes = 516;
    constexpr uint32_t kConnectionPairs = 1024;
    constexpr int32_t kMaximum = 32;
    uint32_t reference = ctx.r4.u32 & 0xFFFF;
    bool addSelf = (ctx.r5.u32 & 0xFF) != 0;
    ClusterList list{ ctx.r6.u32, int32_t(objects::Load32(ctx.r6.u32)), {} };
    int32_t start = list.count;
    stores.Store16(ctx.r1.u32 + 30, uint16_t(reference));  // sth r4,30(r1): the caller's parameter area
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    int32_t clusterIndex = int32_t(reference & 0xFF);
    uint32_t scenario = objects::RawTagAddress(ctx.r3.u32);
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + uint32_t(bsp) * 108 + 12));
    uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(clusterIndex) * 220;
    if (addSelf)
        list.Add(stores, uint8_t(reference >> 8), uint8_t(reference));
    uint32_t connections = objects::TlsSlot(ctx, kTlsBspConnections);
    for (int32_t i = 0; i < int32_t(objects::Load32(cluster + 160)); i++)
    {
        int32_t connectionIndex = objects::LoadS8(objects::Load32(cluster + 164) + uint32_t(i));
        uint32_t pairs = connections + uint32_t(connectionIndex) * kConnectionBytes + kConnectionPairs;
        uint32_t side = objects::LoadS8(pairs + 1) == bsp ? 1 : 0;
        uint32_t other = 1 - side;
        if (objects::LoadS8(pairs + side) != bsp || objects::Load8(pairs + other) == 255)
            continue;
        bool missing = false;
        for (int32_t j = 0; j < int32_t(objects::LoadS16(pairs + 2)); j++)
        {
            uint32_t entry = pairs + 4 + uint32_t(j) * 16;
            if (objects::LoadS8(entry + 12 + side) != clusterIndex)
                continue;
            int32_t otherCluster = objects::LoadS8(entry + 12 + other);
            if (otherCluster == -1)
            {
                missing = true;
                continue;
            }
            if (list.count == kMaximum)
                continue;
            int32_t otherBsp = objects::LoadS8(pairs + other);
            bool unique = true;
            for (int32_t k = 0; k < list.count; k++)
            {
                auto [entryBsp, entryCluster] = list.Entry(k);
                if (int32_t(int8_t(entryBsp)) == otherBsp && int32_t(entryCluster) == otherCluster)
                {
                    unique = false;
                    break;
                }
            }
            if (unique)
                list.Add(stores, uint8_t(otherBsp), uint8_t(otherCluster));
        }
        if (!missing)
            continue;
        for (int32_t j = 0; j < int32_t(objects::LoadS16(pairs + 2)); j++)
        {
            uint32_t entry = pairs + 4 + uint32_t(j) * 16;
            if (objects::Load8(entry + 12 + side) != 255 || list.count == kMaximum)
                continue;
            list.Add(stores, objects::Load8(pairs + other), objects::Load8(entry + 12 + other));
        }
    }
    if (run == h3::native::Run::Check && list.address >= kLowestGuestAddress && start >= 0 && list.count >= start &&
        list.count <= 64)
        stores.Watch(list.address, 4 + uint32_t(list.count) * 2);
    return list.count != 0 ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_820F3050);  // matrix3x3_transform_vector (r3 matrix, r4 in, r5 out) (recompiled; writes the out only)

// collision_result_get_surface_normal(r3 result, r4 out vector) -> r3,
// or for instanced geometry the original's own stack buffer (entry r1 -
// 32): out = the result's +36 vector, then for a surface reference (+0:
// type in the top 3 bits, index in the low 16; s8 bsp +67) the surface's
// plane normal (s16 plane index in the surface's +84 block (12 bytes),
// bit 15 = flipped; planes 16 bytes at +36) from the per-thread
// collision bsp tables at 0x827CF608 (lis -32131 = 0x827D0000 - 2552;
// type 1: words at + (thread x 64 + bsp) x 4, +64 surfaces and +16
// planes; types 2 / 3: instance geometry, words at +68 + thread x 256 +
// bsp x 12 plus the 184-byte definition at s16 +52 of the sbsp's +436
// instance (120 bytes), surface index +8 (type 2) or bits 16-28, rotated
// by the instance's +4 matrix) (name unconfirmed).
H3_REPLACE_STORES(8210C1D0, collision_result_get_surface_normal, {
    constexpr uint32_t kCollisionBsps = 0x827CF608;
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    uint32_t result = ctx.r3.u32, out = ctx.r4.u32, entryStack = ctx.r1.u32;
    if (out + 12 > result && out < result + 68)
        return std::nullopt;  // the stores would change what it reads
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + i, objects::Load32(result + 36 + i));
    uint32_t reference = objects::Load32(result);
    if (reference == objects::kNone)
        return result;
    uint32_t type = reference >> 29;
    int32_t bsp = objects::LoadS8(result + 67);
    uint32_t index = reference & 0xFFFF;
    uint32_t thread = objects::TlsSlot(ctx, h3::native::game::tls::kThreadIndex);
    // The plane: a flipped one's four reals negated (through a float
    // register), else its words as they are.
    auto plane = [](uint32_t surfaces, uint32_t planes, uint32_t surface, uint32_t words[4]) {
        int32_t value = objects::LoadS16(surfaces + surface * 12);
        uint32_t address = planes + ((uint32_t(value) << 4) & 0x7FFF0);
        for (uint32_t i = 0; i < 4; i++)
        {
            uint32_t word = objects::Load32(address + i * 4);
            words[i] = (value & 0x8000) ? objects::FloatRegisterBits(word) ^ 0x80000000u : word;
        }
    };
    uint32_t words[4];
    uint32_t r3 = result;
    if (type == 1)
    {
        uint32_t bspData = objects::Load32(kCollisionBsps + (thread * 64 + uint32_t(bsp)) * 4);
        plane(objects::Load32(bspData + 64), objects::Load32(bspData + 16), index, words);
    }
    else if (type == 2 || type == 3)
    {
        uint32_t surface = type == 2 ? objects::Load32(result + 8) : (reference >> 16) & 0x1FFF;
        uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
        uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
        uint32_t instance = objects::Load32(sbsp + 436) + index * 120;
        uint32_t definitions = objects::Load32(kCollisionBsps + 68 + (thread << 8) + uint32_t(bsp) * 12);
        uint32_t definition = definitions + uint32_t(int32_t(objects::LoadS16(instance + 52))) * 184;
        plane(objects::Load32(definition + 84), objects::Load32(definition + 36), surface, words);
        h3::native::GuestFrame frame(ctx, base, 16);
        for (uint32_t i = 0; i < 4; i++)
            h3::GuestRef<uint32_t>(frame.Address(i * 4)) = words[i];
        h3::native::Call(ctx, base, sub_820F3050, instance + 4, frame.Address(0), frame.Address(0));
        for (uint32_t i = 0; i < 3; i++)
            words[i] = objects::Load32(frame.Address(i * 4));
        r3 = entryStack - 32;  // the original's r1 + 80
    }
    else
        return result;
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(out + i * 4, words[i]);
    return r3;
})

PPC_EXTERN_FUNC(sub_82127C50);  // (r3 sbsp, r4 cluster portal, r5 point) -> f1 distance to the portal (recompiled, pure)

namespace
{
    // sub_8213B698's search: the cluster and its portal neighbors
    // (sub_8209C078 into a stack list, the cluster itself first), and
    // among their portals (cluster +60 s16 indexes into the sbsp's +112
    // cluster portals, 40 bytes, centroid +8) the one whose centroid is
    // nearest the point, starting from 0x82021694 (lis -32254, +5780).
    // Returns the s16 portal reference (bsp << 10 | portal index) or NONE;
    // bestBits gets the distance as stored after each cluster with portals
    // (the first entry: the starting value), nullopt for an overlong list.
    std::optional<uint32_t> NearestClusterPortal(PPCContext& ctx, uint8_t* base, uint32_t point, uint32_t reference,
        std::vector<uint32_t>& bestBits)
    {
        constexpr uint32_t kRealFar = 0x82021694;
        constexpr uint32_t kScenarioDatum = 0x8274B794;  // lis -32139 = 0x82750000 - 18540
        constexpr int32_t kMaximumList = 32;
        bestBits.push_back(objects::FloatRegisterBits(objects::Load32(kRealFar)));
        std::pair<uint8_t, uint8_t> clusters[kMaximumList];
        int32_t count;
        {
            h3::native::GuestFrame frame(ctx, base, 4 + kMaximumList * 2 + 4);
            h3::GuestRef<uint32_t>(frame.Address(0)) = 0;
            h3::native::Call(ctx, base, sub_8209C078, objects::Load32(kScenarioDatum), reference, 1u, frame.Address(0));
            count = int32_t(objects::Load32(frame.Address(0)));
            if (count > kMaximumList)
                return std::nullopt;
            for (int32_t i = 0; i < count; i++)
                clusters[i] = { objects::Load8(frame.Address(4 + i * 2)), objects::Load8(frame.Address(5 + i * 2)) };
        }
        int32_t result = -1;
        uint32_t bits = bestBits.back();
        float bestFloat;
        std::memcpy(&bestFloat, &bits, sizeof(bestFloat));
        double best = bestFloat;
        uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
        double x = objects::LoadFloat(point), y = objects::LoadFloat(point + 4), z = objects::LoadFloat(point + 8);
        for (int32_t i = 0; i < count; i++)
        {
            int32_t bsp = int8_t(clusters[i].first);
            uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
            uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(clusters[i].second) * 220;
            int32_t portals = int32_t(objects::Load32(cluster + 60));
            if (portals <= 0)
                continue;
            uint32_t indexes = objects::Load32(cluster + 64), clusterPortals = objects::Load32(sbsp + 112);
            for (int32_t j = 0; j < portals; j++)
            {
                int32_t index = objects::LoadS16(indexes + uint32_t(j) * 2);
                uint32_t portal = clusterPortals + uint32_t(index) * 40;
                double dz = objects::Single(z - double(objects::LoadFloat(portal + 16)));
                double dx = objects::Single(x - double(objects::LoadFloat(portal + 8)));
                double dy = objects::Single(y - double(objects::LoadFloat(portal + 12)));
                double distance = objects::Single(dz * dz);
                distance = objects::Single(dx * dx + distance);
                distance = objects::Single(dy * dy + distance);
                distance = objects::Single(std::sqrt(distance));
                if (best > distance)
                {
                    result = int16_t(uint16_t(((uint32_t(bsp) << 10) & 0xFC00) | (uint32_t(index) & 0x3FF)));
                    best = distance;
                }
            }
            bestBits.push_back(objects::SingleBits(best));
        }
        return uint32_t(result);
    }
}

// cluster_find_nearest_portal(r3 point, r4 cluster reference, r5 out
// real) -> s16 portal reference (bsp << 10 | portal index) of the cluster
// portal nearest the point among the cluster's and its portal neighbors'
// (sub_8209C078) portals, or NONE; r5 = the distance (0x82021694 when
// none is nearer) (name unconfirmed).
H3_REPLACE_STORES(8213B698, cluster_find_nearest_portal, {
    uint32_t point = ctx.r3.u32, out = ctx.r5.u32;
    if (out + 4 > point && out < point + 12)
        return std::nullopt;  // the stores would change what it reads
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    std::vector<uint32_t> bestBits;
    std::optional<uint32_t> result = NearestClusterPortal(ctx, base, point, ctx.r4.u32, bestBits);
    if (!result)
        return std::nullopt;
    for (uint32_t bits : bestBits)
        stores.Store32(out, bits);
    return result;
})

// cluster_portal_get_audibility(r3 audibility lookup (sub_820FB3F8), r4
// reals by room, r5 point, r6 cluster reference, r7 listener point, r8
// listener cluster reference, r9 out two reals) -> r3: the portal nearest
// the point (sub_8213B698); none: out = { 1, 0 } and its result. Else out
// +4 = the reals' entry for the listener cluster's room (-1 without an
// audibility element: the word before the array), out +0 = 1 - 1 / (1 +
// distance from the listener point to the portal (sub_82127C50) / the
// portal's +20 real) in double; r3 = what sub_82127C50 left (name
// unconfirmed). Stores r8 in the caller's parameter area (sth r8,62).
H3_REPLACE_STORES(821FBD20, cluster_portal_get_audibility, {
    constexpr uint32_t kRealOne = 0x820221FC;     // lis -32254 = 0x82020000 + 9500 - 800
    constexpr uint32_t kRealZero = 0x8202251C;    // + 9500
    constexpr uint32_t kDoubleOne = 0x82000C88;   // lis -32256, +3208 (lfd)
    uint32_t lookup = ctx.r3.u32, reals = ctx.r4.u32, point = ctx.r5.u32, reference = ctx.r6.u32;
    uint32_t listener = ctx.r7.u32, listenerReference = ctx.r8.u32 & 0xFFFF, out = ctx.r9.u32;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 8);
    stores.Store16(ctx.r1.u32 + 62, uint16_t(listenerReference));
    std::vector<uint32_t> bestBits;
    std::optional<uint32_t> nearest = NearestClusterPortal(ctx, base, point, reference, bestBits);
    if (!nearest)
        return std::nullopt;
    int32_t portalReference = int16_t(uint16_t(*nearest));
    int32_t bsp = portalReference >> 10;
    if (bsp == -1)
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        stores.Store32(out + 4, objects::FloatRegisterBits(objects::Load32(kRealZero)));
        return *nearest;
    }
    int32_t room = -1;
    if (objects::Load32(lookup) != 0)
    {
        int32_t listenerBsp = int8_t(uint8_t(listenerReference >> 8));
        uint32_t rooms = objects::Load32(lookup + uint32_t(listenerBsp + 1) * 8);
        room = objects::LoadS16(rooms + (listenerReference & 0xFF) * 2);
    }
    uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
    int32_t portalIndex = int32_t(uint32_t(portalReference) << 22) >> 22;
    uint32_t value = objects::FloatRegisterBits(objects::Load32(reals + uint32_t(room) * 4));
    uint32_t portal = objects::Load32(sbsp + 112) + uint32_t(portalIndex) * 40;
    uint32_t r3;
    double distance;
    {
        // At the original's r1 (entry - 128): sub_82127C50 can return an
        // address in its own frame.
        h3::native::GuestFrame frame(ctx, base, 48);
        r3 = h3::native::Call(ctx, base, sub_82127C50, sbsp, portal, listener);
        distance = ctx.f1.f64;
    }
    double ratio = objects::Single(distance / double(objects::LoadFloat(portal + 20)));
    stores.Store32(out + 4, value);
    double one = objects::LoadFloat(kRealOne);
    ratio = objects::Single(ratio + one);
    ratio = objects::Single(one / ratio);
    uint64_t doubleBits = (uint64_t(objects::Load32(kDoubleOne)) << 32) | objects::Load32(kDoubleOne + 4);
    double doubleOne;
    std::memcpy(&doubleOne, &doubleBits, sizeof(doubleOne));
    stores.Store32(out, objects::SingleBits(doubleOne - ratio));
    return r3;
})

#endif
