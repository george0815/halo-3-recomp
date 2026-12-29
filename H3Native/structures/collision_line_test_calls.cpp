// The game's main question about the world: what does a straight line hit first?
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8209E200, material_flags_get_stages);
H3_GAME_FUNCTION(8209E280, segment_clip_to_bounds);
H3_GAME_FUNCTION(8209E5D0, collision_bsp_test_line);
H3_GAME_FUNCTION(8209EC98, physics_world_line_test);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820BA9B8, collision_plane_result_build);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820F3DB0, hit_get_physics_shape);
H3_GAME_FUNCTION(821067C0, surface_get_material);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(82122D90, structure_summary_get);
H3_GAME_FUNCTION(8228AED8, animation_begin_effects);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kStructures = 16;             // the most parts ("structures") that a level has

    // What to look for: bits in the first of the two flag words, and one in the second
    enum : uint32_t
    {
        kLevel = 0x1,            // the level's walls and floors
        kPlacedPieces = 0x2,     // pieces that stand in it several times
        kObjects = 0x8,
        kSides = 0x1800,         // two kinds of surfaces, both when none is given
        kAnyIsEnough = 0x10000,  // stop at the first hit, not at the nearest
        kWantsCluster = 0x20000  // it matters in which part of the level the hit is
    };
    constexpr uint32_t kPhysics = 0x1;  // second word: also ask the physics library

    // A thing that is found in several clusters is tested only once: each thread notes for each cluster in which test it was seen last {.., +1 (bool)
    // in use, +4 number of the test, +8 for each cluster}, and the same for objects
    constexpr uint32_t kNotes = 0x82A0C91C, kNotesSize = 0xC414, kObjectNotes = 0x4008;

    // The tag with the definition of one of the level's structures
    uint32_t StructureTag(uint32_t structure)
    {
        constexpr uint32_t kReferenceSize = 108;
        return TagData(Load32(Load32(Load32(kScenario) + 24) + structure * kReferenceSize + 12));
    }

    // The cluster that a leaf belongs to: structure * 256 + number, 16 bits
    uint32_t ClusterOfLeaf(uint32_t structure, uint32_t leaf)
    {
        return leaf != kNone ? structure << 8 | Load8(Load32(StructureTag(structure) + 52) + leaf) : 0xFFFF;
    }
}

// Follows a straight line through the level and finds the first thing it hits: the level itself, pieces that stand in it, or objects. Shots, cameras,
// walking and much more use it.
//   In:  r3 what to look for, two words of bits; r4 (byte) the exact material is wanted too; r5 where the line begins; r6 where to and how far; r7,
//        r8 and r9 objects that don't count; r10 the answer {what was hit: 1 the level, +4 how far, 0 to 1, +8 the place, +20 cluster and +22 leaf
//        where it begins, +24 and +26 where it ends, +28 the structure's shape, +32 (short) material, +36 the plane, +52 to +80 more about what was
//        hit, +92}
//   Out: r3 (bool) something was hit
// (ElDorito: collision_test_vector)
H3_REPLACE_INT(8209D600, collision_test_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEmptyBox = 0x827C5D34, kSmallerFirst = 0x8228AEA8, kNoMaterial = 0x827832DC;
    constexpr uint32_t kSmallStep = 0x8200215C, kBackStep = 0x82000AE8;  // 1/4096 and 1/32
    constexpr uint32_t kPassSize = 1056;                                 // {how far, .., +22 material, +24 how many leaves, +28 which}
    const uint32_t start = ctx.r5.u32, way = ctx.r6.u32, firstIgnored = ctx.r7.u32, secondIgnored = ctx.r8.u32, thirdIgnored = ctx.r9.u32;
    const uint32_t hit = ctx.r10.u32, end = hit + 24, place = hit + 8;
    const bool wantsMaterial = (ctx.r4.u32 & 0xFF) != 0;

    // The original keeps its arguments in the caller's part of the stack
    const uint32_t kept = ctx.r1.u32 + 16, lookFor = kept, alsoLookFor = kept + 4;
    Store64(kept, ctx.r3.u64);
    Store8(kept + 15, ctx.r4.u32);
    Store32(kept + 20, start);
    Store32(kept + 28, way);
    Store32(kept + 36, firstIgnored);
    Store32(kept + 44, secondIgnored);
    Store32(kept + 52, thirdIgnored);
    if ((Load32(lookFor) & kSides) == 0)
        Store32(lookFor, Load32(lookFor) | kSides);
    const auto Wants = [&](uint32_t bit) { return (Load32(lookFor) & bit) != 0; };

    GuestFrame frame(ctx, base, 17424);
    // Begin with: nothing was hit, the whole way is free
    StoreFloat(hit + 4, Real(kOne));
    Store32(hit, 0);
    Store32(hit + 28, 0);
    for (uint32_t field : {20, 24, 68, 52, 56, 60, 80, 76, 72})
        Store32(hit + field, kNone);
    Store8(hit + 92, 255);
    const uint32_t stages = Call(ctx, base, material_flags_get_stages, Load32(lookFor));

    // Which structures does the line touch at all? {where it comes in, which}, the nearest first
    const uint32_t touched = frame.Address(224), box = frame.Address(80), passes = frame.Address(352);
    uint32_t touchedCount = 0;
    const uint32_t loaded = Load32(kActiveParts);
    for (uint32_t i = 0; i < kStructures; ++i)
    {
        // (this part of the level isn't loaded)
        if ((loaded & 1u << i) == 0)
            continue;
        const uint32_t corners = StructureTag(i) + 648, entry = touched + touchedCount * 8;
        for (uint32_t k = 0; k < 24; k += 4)
            Store32(box + k, Load32(kEmptyBox + k));
        Call(ctx, base, real_rectangle3d_enclose_point, box, corners + 16);
        Call(ctx, base, real_rectangle3d_enclose_point, box, corners + 28);
        Store32(entry + 4, i);
        ctx.f1.f64 = Real(kOne);
        if (True(Call(ctx, base, segment_clip_to_bounds, box, start, way, 0u, entry, frame.Address(44))))
            ++touchedCount;
    }
    Call(ctx, base, crt_sort, touched, touchedCount, 8u, kSmallerFirst);

    // First the level itself. For each structure the leaves that the line goes through are noted for later
    bool isHit = false;
    double nearest = Real(kOne);
    const auto IsDone = [&] { return isHit && Wants(kAnyIsEnough); };
    for (uint32_t i = 0; i < touchedCount && !IsDone(); ++i)
    {
        const uint32_t structure = Load32(touched + i * 8 + 4), pass = passes + structure * kPassSize;
        // Something was hit before the line even reaches this one
        if (nearest < Real(touched + i * 8))
            continue;
        const uint32_t tag = StructureTag(structure), changes = TlsSlot(ctx, tls::kBreakableSurfaces);
        const uint32_t shape = Load32(kStructureTable + ((TlsSlot(ctx, tls::kThreadIndex) << 6) + structure) * 4);
        const int32_t breakable = int32_t(Load32(tag + 228));  // how many surfaces can break, such as glass
        // Glass that was broken lets the line through; which surfaces those are is noted for each structure
        uint32_t broken = 0;
        if ((Load32(changes + 8) & 1u << structure) != 0 && breakable > 0)
            if (const int32_t which = Short(changes + (structure + 0xE6FC) * 2); which != -1)
                broken = changes + uint32_t(which) * 56 + 3576;
        Store32(frame.Address(4), pass);
        ctx.f1.f64 = Real(kLargest);
        const uint32_t about = TlsSlot(ctx, tls::kStructureSeams) + structure * 64;
        if (!True(Call(ctx, base, collision_bsp_test_line, stages, shape, about, uint32_t(int32_t(int16_t(breakable))), broken, start,
            way))) continue;
        // The nearest hit until now: write down what it was
        if (Wants(kLevel) && Real(hit + 4) > Real(pass))
        {
            Store32(hit, 1);
            Store32(hit + 28, shape);
            const int32_t material = Short(pass + 22);
            Store16(hit + 32, Load16(material != -1 ? Load32(tag + 40) + uint32_t(material) * 24 + 16 : kNoMaterial));
            Store32(hit + 52, kNone);
            Store32(hit + 56, kNone);
            Store32(hit + 60, kNone);
            Store32(hit + 72, structure);
            Call(ctx, base, collision_plane_result_build, hit, pass, 0u);
            isHit = true;
        }
        // Which small rooms (leaves) lie at both ends of the line?
        const int32_t leaves = int32_t(Load32(pass + 24));
        if (nearest > Real(pass) && leaves > 0)
        {
            const uint32_t firstLeaf = Load32(pass + 28), lastLeaf = Load32(pass + 24 + uint32_t(leaves) * 4);
            Store16(hit + 22, firstLeaf);
            Store16(hit + 20, ClusterOfLeaf(structure, firstLeaf));
            Store16(end + 2, lastLeaf);
            Store16(end, ClusterOfLeaf(structure, lastLeaf));
            nearest = Real(pass);
        }
    }

    // Then what stands in the clusters that the line goes through, and in clusters of other structures that are connected to them
    const uint32_t summary = frame.Address(112), otherSummary = frame.Address(80), neighbors = frame.Address(144);
    const auto TestCluster = [&](uint32_t about, uint32_t cluster) {
        Store32(frame.Address(12), hit);
        Store32(frame.Address(4), thirdIgnored);
        if (!True(Call(ctx, base, animation_begin_effects, about, cluster, Whole{Load64(kept)}, stages, start, way))) return false;
        isHit = true;
        return Wants(kAnyIsEnough);
    };
    for (uint32_t i = 0; i < touchedCount && !IsDone(); ++i)
    {
        const uint32_t structure = Load32(touched + i * 8 + 4), pass = passes + structure * kPassSize;
        // (nothing of this structure lies on the way)
        if (nearest < Real(touched + i * 8) || int32_t(Load32(pass + 24)) <= 0)
            continue;
        if (!Wants(kPlacedPieces) && !Wants(kObjects) && (Load32(alsoLookFor) & kPhysics) == 0)
            continue;
        Call(ctx, base, structure_summary_get, structure, summary);
        const uint32_t notes = kNotes + TlsSlot(ctx, tls::kThreadIndex) * kNotesSize, objectNotes = notes + kObjectNotes;
        // Each search has a number of its own. What carries this number was tested already
        const uint32_t number = Load32(notes + 4);
        Store8(notes + 1, 1);
        Store32(notes + 4, number + 1);
        if (Wants(kObjects))
        {
            const uint32_t objectNumber = Load32(objectNotes + 4);
            Store8(objectNotes, 1);
            Store32(objectNotes + 4, objectNumber + 1);
            Call(ctx, base, memory_fill, objectNotes + 8, kNone, 1024u);
            Store16(objectNotes + 8 + 33792, 0);
        }
        if (const uint32_t also = Load32(alsoLookFor); (also & kPhysics) != 0 && (also & Load32(kLineTestObjects + 4)) == 0)
        {
            Store32(lookFor, Load32(lookFor) | Load32(kLineTestObjects));
            Store32(alsoLookFor, also | Load32(kLineTestObjects + 4));
        }
        // Has this cluster been tested already?
        const auto IsNew = [&](uint32_t cluster) {
            const uint32_t note = notes + 8 + uint32_t(int32_t(int16_t(cluster))) * 4, before = Load32(note), now = Load32(notes + 4);
            Store32(note, now);
            return before != now;
        };
        const auto TestLeaf = [&](uint32_t leaf) {
            // The room, then the rooms of other structures that one can see from there
            const uint32_t cluster = ClusterOfLeaf(structure, leaf);
            Store32(neighbors, 0);
            if (!IsNew(cluster))
                return false;
            if (TestCluster(summary, cluster))
                return true;
            if (!True(Call(ctx, base, structure_cluster_get_portal_neighbors, Load32(kScenarioTagNumber), cluster, 0u, neighbors)))
                return false;
            const int32_t count = int32_t(Load32(neighbors));
            for (int32_t k = 0; k < count; ++k)
            {
                const uint32_t neighbor = Load16(neighbors + 4 + uint32_t(k) * 2);
                Call(ctx, base, structure_summary_get, uint32_t(int32_t(int8_t(neighbor >> 8))), otherSummary);
                if (IsNew(neighbor) && TestCluster(otherSummary, neighbor))
                    break;
            }
            return IsDone();
        };
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(pass + 24)); ++k)
            if (TestLeaf(Load32(pass + 28 + k * 4)))
                break;
        if (Wants(kObjects))
            Store8(objectNotes, 0);
        Store8(notes + 1, 0);
    }
    uint32_t result = isHit ? 1 : 0;
    const uint32_t wanted = Load32(lookFor);
    if ((Load32(alsoLookFor) & kPhysics) != 0)
        result |= Call(ctx, base, physics_world_line_test, Whole{Load64(kept)}, stages, start, way, firstIgnored, secondIgnored,
            thirdIgnored, hit) & 0xFF;

    // The place
    const auto SetPlace = [&](double along) {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(way + i) * along + Real(start + i)));
    };
    const auto FindCluster = [&] { Call(ctx, base, cluster_reference_from_point, end, place); };
    SetPlace(Real(hit + 4));
    // Nothing was hit
    if (result == 0)
    {
        if ((wanted & kWantsCluster) != 0)
            FindCluster();
        return result;
    }
    bool mustFindCluster = Load32(hit) != 1 && (wanted & kAnyIsEnough) == 0;
    if (wantsMaterial && Load32(hit + 72) != kNone && Load32(hit + 60) == kNone)
    {
        // The exact material, such as metal or earth, for sounds and marks
        const uint32_t material = Load16(Call(ctx, base, surface_get_material, frame.Address(20), Load32(hit + 72), Load32(hit + 28), place,
            Load32(hit + 80), Load32(hit + 56)));
        if (material != Load16(kNoMaterial))
            Store16(hit + 32, material);
    }
    // Without the wish for the room it is done
    if ((wanted & kWantsCluster) == 0)
    {
        if (mustFindCluster)
            FindCluster();
        return result;
    }

    // The place is exactly on the surface; because of rounding it can lie a bit inside of it, where no cluster is. Then it is moved out
    const uint32_t shapeAt = frame.Address(24), matrixAt = frame.Address(28);
    Store32(shapeAt, 0);
    Store32(matrixAt, 0);
    if (Load32(hit) != 1)
        Call(ctx, base, hit_get_physics_shape, hit, shapeAt, matrixAt);
    const uint32_t shape = Load32(shapeAt), matrix = Load32(matrixAt);
    const auto LeafInShape = [&] {
        const uint32_t seenFromShape = Call(ctx, base, matrix4x3_inverse_transform_point, matrix, place, frame.Address(56));
        return Call(ctx, base, bsp3d_find_leaf, shape, 0u, seenFromShape);
    };
    const auto IsOutside = [&] { return Load8(end) == 255; };
    // Does the place lie in another leaf than where the line has hit?
    const auto IsWrong = [&] {
        if (const uint32_t structure = Load32(hit + 72); structure != kNone && !IsOutside())
        {
            const uint32_t tree = Call(ctx, base, structure_bsp_get_resources, structure);
            if (Call(ctx, base, bsp3d_find_leaf, tree, 0u, place) != Load16(end + 2))
                return true;
        }
        return shape != 0 && Load32(hit + 76) != kNone && LeafInShape() != Load32(hit + 76);
    };
    if (IsWrong())
    {
        // First a small step away from the surface
        mustFindCluster = false;
        const double step = Real(kSmallStep);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(hit + 36 + i) * step + Real(place + i)));
        FindCluster();
        const auto IsStillInside = [&] { return IsOutside() || (shape != 0 && LeafInShape() == kNone); };
        if (IsStillInside())
        {
            // Then back along the line, step by step
            const double sideways = Single(Real(hit + 40) * Real(way + 4));
            const double toward = Single(Real(way) * Real(hit + 36) + Single(Real(hit + 44) * Real(way + 8) + sideways));
            const double back = toward == Real(kZero) ? Real(kBackStep) : Single(step / std::fabs(toward));
            do
            {
                const double shorter = Single(Real(hit + 4) - back);
                const double along = shorter > Real(kZero) ? shorter : Real(kZero);
                StoreFloat(hit + 4, along);
                SetPlace(along);
                FindCluster();
            } while (Real(hit + 4) > Real(kZero) && IsStillInside());
        }
    }
    if (mustFindCluster)
        FindCluster();
    return result;
})
