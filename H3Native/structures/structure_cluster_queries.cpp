// Clusters: a level is divided into parts (BSPs), and each of them into rooms (clusters) that are connected by portals,
// such as doors and windows. With that the game knows what can be seen and heard from where.
//
// A cluster is named by a number: the upper byte is the part of the level, the lower byte the cluster in it. NONE (-1) is
// "outside of everything".
//
// Most of these functions write their results; they keep what they want to change in "stores", and it is written at the
// end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // scenario tag address
    constexpr uint32_t kLoadedBspMask = 0x828A1ECC;   // one bit per loaded bsp (0-15)
    constexpr uint32_t kCurrentZoneSet = 0x8274B79C;  // index into the scenario's +88 block (36 bytes)
    constexpr uint32_t kParameterArea = 22;           // the callers' r1 + 22: where the originals store r3's low half

    constexpr uint32_t kLowestGuestAddress = 0x10000;
}

// Gives how it sounds in a cluster: with echo like a cave, for example.
//   In:  r3 cluster; r4 where to put a name, or 0
//   Out: r3 = address of the definition, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82165860, structure_cluster_get_sound_environment, {
    constexpr uint32_t kGlobalDefault = 0x8203E994;  // the text "global_default"
    uint32_t reference = ctx.r3.u32, outName = ctx.r4.u32;
    if (run == h3::native::Run::Check && outName >= kLowestGuestAddress)
        stores.Watch(outName, 4);
    // The original leaves the number on the stack; so do we
    stores.Store16(ctx.r1.u32 + kParameterArea, uint16_t(reference));
    if (outName != 0)
        stores.Store32(outName, 0);
    if (objects::Load8(objects::TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return 0u;
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    if (bsp == -1)
        return 0u;
    // Is that part of the level loaded? One bit for each
    if (uint32_t(bsp) > 15 || (objects::ShiftBit(uint32_t(bsp)) & objects::Load32(kLoadedBspMask)) == 0)
        return 0u;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    // All sounds of rooms are in one tag of the level
    uint32_t paletteDatum = objects::Load32(scenario + 1756);
    if (paletteDatum == objects::kNone)
        return 0u;
    uint32_t palette = objects::RawTagAddress(paletteDatum);
    if (palette == 0)
        return 0u;
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + uint32_t(bsp) * 108 + 12));
    uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(reference & 0xFF) * 220;
    // Which one does this cluster use?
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
        // None: the first one, which is for the whole level
        stores.Store32(outName, kGlobalDefault);
    return objects::Load32(palette + 56);
})

// Gives what is known about a cluster in the zone set that is loaded: which others can be seen from it, for
// example.
//   In:  r3 cluster; r4 where to put the first number
//   Out: r3 = the second number
// (name unconfirmed)
H3_REPLACE_STORES(821550D0, structure_cluster_get_zone_set_entry, {
    uint32_t reference = ctx.r3.u32, out = ctx.r4.u32;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    // The original leaves the number on the stack; so do we
    stores.Store16(ctx.r1.u32 + kParameterArea, uint16_t(reference));
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t zoneSet = objects::Load32(scenario + 88) + objects::Load32(kCurrentZoneSet) * 36;
    // The zone set only has data for the parts it consists of, one bit each. So count the bits before this one to
    // find its place
    uint32_t below = objects::ShiftBit(uint32_t(int32_t(int8_t(uint8_t(reference >> 8))))) - 1;
    uint32_t position = uint32_t(std::popcount(below & objects::Load32(zoneSet + 12)));
    uint32_t structures = objects::Load32(objects::Load32(scenario + 64) + objects::Load32(zoneSet + 4) * 44 + 24);
    uint32_t entry = objects::Load32(structures + position * 84 + 76) + (reference & 0xFF) * 12;
    stores.Store32(out, objects::Load32(entry));
    return objects::Load32(entry + 4);
})

namespace
{
    // A list of rooms: how many, then for each the part of the level and the number. What is added is kept here; the
    // rest is read from the game's memory
    struct ClusterList
    {
        uint32_t address;
        int32_t count;
        std::map<int32_t, std::pair<uint8_t, uint8_t>> added;

        std::pair<uint8_t, uint8_t> Entry(int32_t index) const
        {
            // What was added here isn't in the game's memory yet
            auto it = added.find(index);
            if (it != added.end())
                return it->second;
            // Else read it: each entry has two bytes, the part of the level and the cluster in it
            uint32_t entry = address + 4 + uint32_t(index) * 2;
            return { objects::Load8(entry), objects::Load8(entry + 1) };
        }
        void Add(h3::native::GuestStores& stores, uint8_t bsp, uint8_t cluster)
        {
            uint32_t entry = address + 4 + uint32_t(count) * 2;
            // Remember it here, and store it for the game as well
            added[count] = { bsp, cluster };
            count++;
            stores.Store32(address, uint32_t(count));
            stores.Store8(entry, bsp);
            stores.Store8(entry + 1, cluster);
        }
    };
}

// Finds the clusters in other parts of the level that a cluster is directly connected to.
//   In:  r3 scenario; r4 cluster; r5 1 put itself into the list, too; r6 list {how many, then two bytes each}
//   Out: r3 = 1 when there is something in the list, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8209C078, structure_cluster_get_portal_neighbors, {
    constexpr uint32_t kTlsBspConnections = 372;
    constexpr uint32_t kConnectionBytes = 516;
    constexpr uint32_t kConnectionPairs = 1024;
    constexpr int32_t kMaximum = 32;
    uint32_t reference = ctx.r4.u32 & 0xFFFF;
    bool addSelf = (ctx.r5.u32 & 0xFF) != 0;
    ClusterList list{ ctx.r6.u32, int32_t(objects::Load32(ctx.r6.u32)), {} };
    int32_t start = list.count;
    stores.Store16(ctx.r1.u32 + 30, uint16_t(reference));  // The original leaves it on the stack; so do we
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    int32_t clusterIndex = int32_t(reference & 0xFF);
    uint32_t scenario = objects::RawTagAddress(ctx.r3.u32);
    // Find the cluster in its part of the level
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(objects::Load32(scenario + 24) + uint32_t(bsp) * 108 + 12));
    uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(clusterIndex) * 220;
    if (addSelf)
        list.Add(stores, uint8_t(reference >> 8), uint8_t(reference));
    uint32_t connections = objects::TlsSlot(ctx, kTlsBspConnections);
    // Go through its connections to other parts
    for (int32_t i = 0; i < int32_t(objects::Load32(cluster + 160)); i++)
    {
        int32_t connectionIndex = objects::LoadS8(objects::Load32(cluster + 164) + uint32_t(i));
        uint32_t pairs = connections + uint32_t(connectionIndex) * kConnectionBytes + kConnectionPairs;
        // Each connection has two sides. On which one are we?
        uint32_t side = objects::LoadS8(pairs + 1) == bsp ? 1 : 0;
        uint32_t other = 1 - side;
        if (objects::LoadS8(pairs + side) != bsp || objects::Load8(pairs + other) == 255)
            continue;
        bool missing = false;
        for (int32_t j = 0; j < int32_t(objects::LoadS16(pairs + 2)); j++)
        {
            uint32_t entry = pairs + 4 + uint32_t(j) * 16;
            // It belongs to another cluster
            if (objects::LoadS8(entry + 12 + side) != clusterIndex)
                continue;
            int32_t otherCluster = objects::LoadS8(entry + 12 + other);
            // On the other side it isn't exactly known: look at the rest below
            if (otherCluster == -1)
            {
                missing = true;
                continue;
            }
            if (list.count == kMaximum)
                continue;
            int32_t otherBsp = objects::LoadS8(pairs + other);
            // Is it in the list already?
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
        // Some portals didn't say which side is ours: go through them once more
        if (!missing)
            continue;
        for (int32_t j = 0; j < int32_t(objects::LoadS16(pairs + 2)); j++)
        {
            uint32_t entry = pairs + 4 + uint32_t(j) * 16;
            // Those that don't know our side: they could be ours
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

PPC_EXTERN_FUNC(sub_820F3050);  // matrix3x3_transform_vector (r3 matrix, r4 in, r5 out)

// Gives which way a surface looks that something has hit: a vector that points straight away from it.
//   In:  r3 hit {+0 which surface, +8, +36 vector of the hit, +67 part of the level}; r4 where to put it
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8210C1D0, collision_result_get_surface_normal, {
    constexpr uint32_t kCollisionBsps = 0x827CF608;  // where the shape of each part of the level is, for bumping into (256 bytes for each thread)
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    uint32_t result = ctx.r3.u32, out = ctx.r4.u32, entryStack = ctx.r1.u32;
    if (out + 12 > result && out < result + 68)
        return std::nullopt;  // the stores would change what it reads
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        // Unless it was a surface of the level: the vector of the hit itself
        stores.Store32(out + i, objects::Load32(result + 36 + i));
    uint32_t reference = objects::Load32(result);
    if (reference == objects::kNone)
        return result;
    // The upper three bits say what kind it is
    uint32_t type = reference >> 29;
    int32_t bsp = objects::LoadS8(result + 67);
    uint32_t index = reference & 0xFFFF;
    uint32_t thread = objects::TlsSlot(ctx, h3::native::game::tls::kThreadIndex);
    // The plane: a flipped one's four reals negated (through a float register), else its words as they are.
    auto plane = [](uint32_t surfaces, uint32_t planes, uint32_t surface, uint32_t words[4]) {
        // Two surfaces can share a plane, one for each side; the highest bit says that it is the other side: turn it
        // round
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
    // 1: the level itself
    if (type == 1)
    {
        uint32_t bspData = objects::Load32(kCollisionBsps + (thread * 64 + uint32_t(bsp)) * 4);
        plane(objects::Load32(bspData + 64), objects::Load32(bspData + 16), index, words);
    }
    else if (type == 2 || type == 3)
    {
        // 2 and 3: a piece that is there several times (an instance). It has its own surfaces, as seen from itself
        uint32_t surface = type == 2 ? objects::Load32(result + 8) : (reference >> 16) & 0x1FFF;
        // Find the piece in the level (120 bytes each), and its shape
        uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
        uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
        uint32_t instance = objects::Load32(sbsp + 436) + index * 120;
        uint32_t definitions = objects::Load32(kCollisionBsps + 68 + (thread << 8) + uint32_t(bsp) * 12);
        uint32_t definition = definitions + uint32_t(int32_t(objects::LoadS16(instance + 52))) * 184;
        plane(objects::Load32(definition + 84), objects::Load32(definition + 36), surface, words);
        h3::native::GuestFrame frame(ctx, base, 16);
        for (uint32_t i = 0; i < 4; i++)
            h3::GuestRef<uint32_t>(frame.Address(i * 4)) = words[i];
        // Turn the vector as this piece is turned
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

PPC_EXTERN_FUNC(sub_82127C50);  // disc_distance: (r3 sbsp, r4 cluster portal, r5 point) -> f1 distance to the portal

namespace
{
    // The opening between two rooms (a "portal") that is nearest to a point: looks at those of its own room and
    // of the rooms next to it, and compares the middles. "bestBits" gets the distance. NONE when there is none;
    // no value for a list that is too long
    std::optional<uint32_t> NearestClusterPortal(PPCContext& ctx, uint8_t* base, uint32_t point, uint32_t reference,
        std::vector<uint32_t>& bestBits)
    {
        constexpr uint32_t kRealFar = 0x82021694;  // the largest number there is
        constexpr uint32_t kScenarioDatum = 0x8274B794;  // number of the level's file in the tag table
        constexpr int32_t kMaximumList = 32;
        bestBits.push_back(objects::FloatRegisterBits(objects::Load32(kRealFar)));
        std::pair<uint8_t, uint8_t> clusters[kMaximumList];
        int32_t count;
        {
            h3::native::GuestFrame frame(ctx, base, 4 + kMaximumList * 2 + 4);
            h3::GuestRef<uint32_t>(frame.Address(0)) = 0;
            // Which clusters are next to this one? They can be in another part of the level
            h3::native::Call(ctx, base, sub_8209C078, objects::Load32(kScenarioDatum), reference, 1u, frame.Address(0));
            count = int32_t(objects::Load32(frame.Address(0)));
            if (count > kMaximumList)
                return std::nullopt;
            // Copy the list: each entry has one byte for the part of the level, and one for the
            // cluster
            for (int32_t i = 0; i < count; i++)
                clusters[i] = { objects::Load8(frame.Address(4 + i * 2)), objects::Load8(frame.Address(5 + i * 2)) };
        }
        // Begin with the best so far
        int32_t result = -1;
        uint32_t bits = bestBits.back();
        float bestFloat;
        std::memcpy(&bestFloat, &bits, sizeof(bestFloat));
        double best = bestFloat;
        // For each of these clusters: go through its portals
        uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
        double x = objects::LoadFloat(point), y = objects::LoadFloat(point + 4), z = objects::LoadFloat(point + 8);
        for (int32_t i = 0; i < count; i++)
        {
            // Find the cluster (220 bytes each), and how many portals it has
            int32_t bsp = int8_t(clusters[i].first);
            uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
            uint32_t cluster = objects::Load32(sbsp + 184) + uint32_t(clusters[i].second) * 220;
            int32_t portals = int32_t(objects::Load32(cluster + 60));
            if (portals <= 0)
                continue;
            uint32_t indexes = objects::Load32(cluster + 64), clusterPortals = objects::Load32(sbsp + 112);
            for (int32_t j = 0; j < portals; j++)
            {
                // A portal is the opening between two clusters (40 bytes each)
                int32_t index = objects::LoadS16(indexes + uint32_t(j) * 2);
                uint32_t portal = clusterPortals + uint32_t(index) * 40;
                // How far is the point from the middle of the portal? By Pythagoras
                double dz = objects::Single(z - double(objects::LoadFloat(portal + 16)));
                double dx = objects::Single(x - double(objects::LoadFloat(portal + 8)));
                double dy = objects::Single(y - double(objects::LoadFloat(portal + 12)));
                double distance = objects::Single(dz * dz);
                distance = objects::Single(dx * dx + distance);
                distance = objects::Single(dy * dy + distance);
                distance = objects::Single(std::sqrt(distance));
                if (best > distance)
                {
                    // Which part of the level (6 bits) and which portal (10 bits)
                    result = int16_t(uint16_t(((uint32_t(bsp) << 10) & 0xFC00) | (uint32_t(index) & 0x3FF)));
                    best = distance;
                }
            }
            bestBits.push_back(objects::SingleBits(best));
        }
        return uint32_t(result);
    }
}

// Finds the portal of a cluster that is nearest to a point; also in those next to it in other parts of the level.
//   In:  r3 point; r4 cluster; r5 where to put how far it is
//   Out: r3 = portal {upper 6 bits part of the level, lower 10 bits number}, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(8213B698, cluster_find_nearest_portal, {
    uint32_t point = ctx.r3.u32, out = ctx.r5.u32;
    if (out + 4 > point && out < point + 12)
        return std::nullopt;  // the stores would change what it reads
    // When we are being checked: compare this place, too
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    // The original stores the distance each time it finds a nearer one. The helper notes them all here
    std::vector<uint32_t> bestBits;
    std::optional<uint32_t> result = NearestClusterPortal(ctx, base, point, ctx.r4.u32, bestBits);
    if (!result)
        return std::nullopt;
    // Now store them in the same order; the last one counts
    for (uint32_t bits : bestBits)
        stores.Store32(out, bits);
    return result;
})

// Works out how well something can be heard that is in another room: through the nearest portal.
//   In:  r3 table for looking up rooms; r4 how well each room is heard; r5 where the sound is; r6 its cluster; r7
//        where the listener is; r8 their cluster; r9 where to put {how much is muffled, how loud}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821FBD20, cluster_portal_get_audibility, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    uint32_t lookup = ctx.r3.u32, reals = ctx.r4.u32, point = ctx.r5.u32, reference = ctx.r6.u32;
    uint32_t listener = ctx.r7.u32, listenerReference = ctx.r8.u32 & 0xFFFF, out = ctx.r9.u32;
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 8);
    stores.Store16(ctx.r1.u32 + 62, uint16_t(listenerReference));
    std::vector<uint32_t> bestBits;
    // Which opening between two clusters is the nearest?
    std::optional<uint32_t> nearest = NearestClusterPortal(ctx, base, point, reference, bestBits);
    if (!nearest)
        return std::nullopt;
    int32_t portalReference = int16_t(uint16_t(*nearest));
    int32_t bsp = portalReference >> 10;
    // There is no portal: completely muffled
    if (bsp == -1)
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        stores.Store32(out + 4, objects::FloatRegisterBits(objects::Load32(kRealZero)));
        return *nearest;
    }
    // In which room is the listener?
    int32_t room = -1;
    if (objects::Load32(lookup) != 0)
    {
        // The listener's part of the level has a table that says which room each cluster belongs to
        int32_t listenerBsp = int8_t(uint8_t(listenerReference >> 8));
        uint32_t rooms = objects::Load32(lookup + uint32_t(listenerBsp + 1) * 8);
        room = objects::LoadS16(rooms + (listenerReference & 0xFF) * 2);
    }
    uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
    // The portal's number is in the lower 10 bits; this keeps its sign
    int32_t portalIndex = int32_t(uint32_t(portalReference) << 22) >> 22;
    // How much is let through into this room
    uint32_t value = objects::FloatRegisterBits(objects::Load32(reals + uint32_t(room) * 4));
    uint32_t portal = objects::Load32(sbsp + 112) + uint32_t(portalIndex) * 40;
    uint32_t r3;
    double distance;
    {
        // At the original's r1 (entry - 128): sub_82127C50 can return an address in its own frame.
        h3::native::GuestFrame frame(ctx, base, 48);
        // How far is the listener from the portal?
        r3 = h3::native::Call(ctx, base, sub_82127C50, sbsp, portal, listener);
        distance = ctx.f1.f64;
    }
    // Measured by how large the portal is. Near a large opening it is hardly muffled at all
    double ratio = objects::Single(distance / double(objects::LoadFloat(portal + 20)));
    stores.Store32(out + 4, value);
    double one = objects::LoadFloat(kRealOne);
    // 1 - 1 / (1 + ratio): 0 right at the portal, and nearly 1 far away from it
    ratio = objects::Single(ratio + one);
    ratio = objects::Single(one / ratio);
    uint64_t doubleBits = (uint64_t(objects::Load32(kDoubleOne)) << 32) | objects::Load32(kDoubleOne + 4);
    double doubleOne;
    std::memcpy(&doubleOne, &doubleBits, sizeof(doubleOne));
    stores.Store32(out, objects::SingleBits(doubleOne - ratio));
    return r3;
})

#endif
