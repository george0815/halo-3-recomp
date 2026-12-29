// Broken glass and other breakable surfaces, marks on the walls of a level, starting effects at a place or on a thing, shaders of things and
// scenery, and small helpers for sending data over the network.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820855F0, waiting_jobs_cancel);
H3_GAME_FUNCTION(82088058, resource_changes_begin_view);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F9610, game_log);  // log
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82140AA8, hash_table_find_triple_key);
H3_GAME_FUNCTION(82218B28, campaign_metagame_get_difficulty_multiplier);
H3_GAME_FUNCTION(82218BB0, campaign_metagame_get_skull_bonus);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221CB40, resource_loader_drop_wish_list);
H3_GAME_FUNCTION(8221DB60, stream_memory_tidy);
H3_GAME_FUNCTION(8221DCE0, resource_wish_list_walk);
H3_GAME_FUNCTION(8221ED10, group_table_add);
H3_GAME_FUNCTION(8221EFE8, collector_add_mesh_shaders);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221560, bitstream_write_bits_64);
H3_GAME_FUNCTION(82226D10, soft_ceiling_add_triangle);
H3_GAME_FUNCTION(82227F30, scenario_soft_ceiling_get_enabled);
H3_GAME_FUNCTION(82227FB0, plane_with_ball_is_near);
H3_GAME_FUNCTION(8222B760, breakable_surface_is_whole);
H3_GAME_FUNCTION(8222B810, breakable_surface_mark_broken);
H3_GAME_FUNCTION(8222B888, breakable_surface_add_to_break);
H3_GAME_FUNCTION(8222CC80, structure_bsp_get_instance_geometry);
H3_GAME_FUNCTION(8222CF40, surface_get_area);
H3_GAME_FUNCTION(8222D278, number_map_add);
H3_GAME_FUNCTION(8222D498, collision_result_surface_is_plain);
H3_GAME_FUNCTION(8222D9D0, surface_reference_build);
H3_GAME_FUNCTION(8222DB40, mark_cross_edge);
H3_GAME_FUNCTION(8222DFF0, cone_initialize);
H3_GAME_FUNCTION(8222E0A8, mark_bend_around_edge);
H3_GAME_FUNCTION(8222E550, keyed_table_append);
H3_GAME_FUNCTION(8222EFD8, cluster_make_decals);
H3_GAME_FUNCTION(8222F148, cluster_decals_delete);
H3_GAME_FUNCTION(82230A88, segment_is_near_center);
H3_GAME_FUNCTION(82232B08, seen_rooms_add);
H3_GAME_FUNCTION(82233C90, vector_pair_set_with_axes);
H3_GAME_FUNCTION(82263118, damage_part_add_parts_below);
H3_GAME_FUNCTION(8228AC38, projectile_test_way);
H3_GAME_FUNCTION(822AC808, block_store_finish);
H3_GAME_FUNCTION(822AE110, resources_need_all_ready);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_82677858);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // A level is made of up to 16 parts, and only some of them are in the memory at a time
    constexpr uint32_t kPartBytes = 108;  // their entries in the scenario
    // The lowest bit that is set, or -1
    uint32_t LowestBit(uint32_t bits) { return bits == 0 ? kNone : uint32_t(std::countr_zero(bits)); }
    // Those bits that come after one
    uint32_t BitsAfter(uint32_t bits, uint32_t bit) { return bits & ~(ShiftBit(bit + 1) - 1); }
    // Is a bit set in a list of words?
    bool HasBit(uint32_t words, uint32_t bit) { return (Load32(words + (bit >> 5) * 4) >> (bit & 31) & 1) != 0; }

    // The network's stream of bits: +48 counts how many bits were used for places
    constexpr uint32_t kDirectionBits = 19;

    // Shapes that things bump into: lists of surfaces (12 bytes {plane, +2 first edge, +4 material, +6 breakable, +8 set}), of edges
    // (12 bytes {start and end point, next edge for the left and the right surface, left and right surface}) and of points (16 bytes)
    constexpr uint32_t kSurfaces = 64, kEdges = 76, kPoints = 88;
    uint32_t Surface(uint32_t shape, uint32_t surface) { return Load32(shape + kSurfaces) + surface * 12; }
    uint32_t Edge(uint32_t shape, uint32_t edge) { return Load32(shape + kEdges) + edge * 12; }
    // Is a surface on the right side of an edge? Then 1
    uint32_t IsRight(uint32_t edge, uint32_t surface) { return uint32_t(Short(edge + 10)) == surface ? 1 : 0; }
    uint32_t EdgePoint(uint32_t shape, uint32_t edge, uint32_t right) { return Load32(shape + kPoints) + Load16(edge + right * 2) * 16; }
    uint32_t NextEdge(uint32_t edge, uint32_t right) { return Load16(edge + (right + 2) * 2); }
}

// Gives by how much the points of the campaign's scoring are multiplied.
//   In:  nothing
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(82218CE8, campaign_metagame_get_multiplier, {
    constexpr uint32_t kCampaign = 1, kDifficulty = 332;
    const uint32_t game = TlsSlot(ctx, kGame);
    const uint32_t difficulty = Load32(game + 16) == kCampaign ? uint32_t(Short(game + kDifficulty)) : 1;
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, campaign_metagame_get_difficulty_multiplier);
    const double forDifficulty = ctx.f1.f64;
    Call(ctx, base, campaign_metagame_get_skull_bonus);
    const double forSkulls = ctx.f1.f64;
    // Only four difficulties exist: 0 easy to 3 legendary
    if (difficulty > 3)
        return Real(kZero);
    // Easy and normal: both are multiplied; heroic and legendary: added
    if (difficulty < 2)
        return Single((forSkulls < Real(kOne) ? Real(kOne) : forSkulls) * forDifficulty);
    return Single(forSkulls + forDifficulty);
})

// Gives the campaign score's entry for a player (there are four), and makes one if they have none: one that no player in the game uses.
//   In:  r4 player
//   Out: r3 = address of the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(822195D8, campaign_metagame_get_player, {
    constexpr uint32_t kEntries = kCampaignTotalPoints + 8, kEntryBytes = 24, kEntryCount = 4, kHasLeft = 2;
    const uint32_t players = TlsSlot(ctx, kPlayers), number = Element(players, ctx.r4.u32, 880) + 8;  // 8 bytes: who they are
    GuestFrame frame(ctx, base, 144 - 80);
    // Does the player have an entry already?
    uint32_t found = kNone;
    for (uint32_t i = 0; i < kEntryCount; ++i)
        if (Load64(number) == Load64(kEntries + i * kEntryBytes))
            found = i;
    if (found != kNone)
        return kEntries + found * kEntryBytes;

    // Which ones belong to somebody who still plays?
    const uint32_t walk = frame.Address(0);
    BeginTableSearch(walk + 4, players);
    uint32_t used = 0;
    const auto Next = [&] {
        // Go through all entries of the table that are in use
        const uint32_t player = Call(ctx, base, data_iterator_next, walk + 4);
        Store32(walk, player);
        return player;
    };
    for (uint32_t player = Next(); player != 0; player = Next())
    {
        // Whoever has left the game gives up the entry
        if ((Load32(player + 4) & kHasLeft) != 0)
            continue;
        for (uint32_t i = 0; i < kEntryCount; ++i)
            if (Load64(player + 8) == Load64(kEntries + i * kEntryBytes))
            {
                // This one is taken
                used |= ShiftBit(i);
                break;
            }
    }
    // Take the first one that belongs to nobody
    for (uint32_t i = 0; i < kEntryCount; ++i)
    {
        if ((used & ShiftBit(i)) != 0)
            continue;
        const uint32_t entry = kEntries + i * kEntryBytes;
        Store64(entry, Load64(number));
        return entry;
    }
    return 0u;
})

// Counts how many bits are set in a list of words.
//   In:  r3 words; r4 how many bits count
//   Out: r3 = how many are set
// (name unconfirmed)
H3_REPLACE_INT(8221A520, bits_count_set, {
    const uint32_t words = ctx.r3.u32, bits = ctx.r4.u32, count = uint32_t(int32_t(bits + 31) >> 5);
    uint32_t set = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count - 1); ++i)
        set += uint32_t(std::popcount(Load32(words + i * 4)));
    // Of the last word only the bits that belong to the list
    const uint32_t inLast = bits & 31, mask = inLast == 0 ? ~0u : ~0u >> (32 - inLast);
    return set + uint32_t(std::popcount(Load32(words + count * 4 - 4) & mask));
})

// Throws away everything that waits to be loaded from the hard disk or the disc.
//   In:  r3 what loads {.., +4, +8, +108, +208, +304 who may forbid it, +716 a lock, +736 and +772 (bytes) it is being emptied}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221DA90, resource_loader_cancel_all, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112 - 80);
    // Just now it isn't allowed
    if (!True(CallMethod(ctx, base, Load32(loader + 304), 0)))
        return ctx.r3.u32;
    const uint32_t lock = loader + 716;
    Call(ctx, base, block_store_finish, loader + 8, loader + 4);
    // Nobody else may load anything while everything is thrown away
    Call(ctx, base, signal_take_all_places, lock);
    Store8(loader + 736, 1);
    Store8(loader + 772, 1);
    Call(ctx, base, resource_loader_drop_wish_list, loader);
    Call(ctx, base, waiting_jobs_cancel, loader, 1u);
    Call(ctx, base, stream_memory_tidy, loader, 1u);
    // What is there already must be complete
    Call(ctx, base, resources_need_all_ready, loader + 108, loader + 208);
    Call(ctx, base, resource_changes_begin_view, loader);
    Call(ctx, base, signal_release_as_often_as_needed, lock);
    // Finished: loading goes on
    Store8(loader + 736, 0);
    Store8(loader + 772, 0);
    return Call(ctx, base, resource_wish_list_walk, loader);
})

// Finds the chain of something that is known by three numbers, and begins a new one if there is none and room is left.
//   In:  r3 table {8192 entries of 16 bytes {.., +4 chain}, .., +712764 the chains, 8 bytes each {.., +2, .., +6}, +778300 how many};
//        r4 to r6 the three numbers
//   Out: r3 = number of the chain, or -1
// (name unconfirmed)
H3_REPLACE_INT(8221E0F0, resource_chain_find_or_add, {
    constexpr uint32_t kChains = 712764, kCount = 778300, kWasFull = 778311, kFirstTimeFull = 778307, kMostChains = 8192;
    const uint32_t table = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Is it known, and does it have a chain?
    if (const uint32_t place = Call(ctx, base, hash_table_find_triple_key, table, first, second, third); place != kNone)
        if (const uint32_t chain = Load32(table + place * 16 + 4); chain != kNone)
            return chain;
    // All chains are taken: note that, for the people who test the game
    if (Load32(table + kCount) == kMostChains)
    {
        Store8(table + kWasFull, 1);
        if (Load8(table + kFirstTimeFull) == 0)
            Store8(table + kFirstTimeFull, 1);
        return kNone;
    }
    // Make an entry in the table, and give it the next chain
    const uint32_t place = Call(ctx, base, group_table_add, table, first, second, third);
    if (place == kNone)
        return kNone;
    const uint32_t chain = Load32(table + kCount), entry = table + kChains + chain * 8;
    Store32(table + kCount, chain + 1);
    // The chain is empty: no first and no last page
    Store16(entry + 2, 0xFFFF);
    Store16(entry + 6, 0xFFFF);
    Store32(table + place * 16 + 4, chain);
    return chain;
})

// Shows the shaders that one form ("permutation") of one part ("region") of a thing's model needs to somebody who collects them, for
// example to load them in time.
//   In:  r3 collector {its functions: +0 gives a number for this form, +4 has it seen that already?, +8 begin, +12 end}; r4 the tag of the
//        thing, or -1; r5 which part of the model; r6 which form of it, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221F888, object_definition_visit_permutation, {
    const uint32_t collector = ctx.r3.u32, thing = ctx.r4.u32, region = ctx.r5.u32, form = ctx.r6.u32;
    // Nothing chosen
    if (form == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    // Every form has a number of its own. One that the collector has seen isn't shown again
    const uint32_t number = CallMethod(ctx, base, collector, 0, thing, region, form);
    if (True(CallMethod(ctx, base, collector, 4, number)))
        return ctx.r3.u32;
    CallMethod(ctx, base, collector, 8, number);
    // From the thing to its model (+64), and from there to the shape that is drawn (+12)
    const uint32_t model = thing == kNone ? kNone : Load32(TagData(thing) + 64);
    const uint32_t drawnModel = model == kNone ? kNone : Load32(TagData(model) + 12);
    if (drawnModel != kNone)
    {
        const uint32_t definition = TagData(drawnModel);
        const uint32_t entry = Load32(Load32(definition + 16) + region * 16 + 8) + form * 16;  // {.., +4 first, +6 how many}
        for (uint32_t i = 0; int32_t(i) < int32_t(Load16(entry + 6)); ++i)
            Call(ctx, base, collector_add_mesh_shaders, collector, definition + 100, definition + 72, uint32_t(Short(entry + 4)) + i);
    }
    return CallMethod(ctx, base, collector, 12);
})

// The same for the small shapes that a variant of the model has many times ("instances"): only the shaders of those that this variant
// shows.
//   In:  r3 collector {see object_definition_visit_permutation; +20 takes a shader}; r4 the tag of the thing; r5 which variant, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221F9C0, object_definition_visit_variant, {
    constexpr uint32_t kVariants = 16;
    const uint32_t collector = ctx.r3.u32, thing = ctx.r4.u32, variant = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // As in object_definition_visit_permutation: a number for this variant, and only if it is new
    const uint32_t number = CallMethod(ctx, base, collector, 0, thing, kVariants, variant);
    if (True(CallMethod(ctx, base, collector, 4, number)))
        return ctx.r3.u32;
    CallMethod(ctx, base, collector, 8, number);
    const auto Visit = [&] {
        const uint32_t modelAt = TagData(thing) + 64;
        if (Load32(modelAt) == kNone || variant == kNone)
            return;
        const uint32_t modelData = TagData(Load32(modelAt)), entry = Load32(modelData + 104) + variant * 56;
        if (Load32(entry + 44) == kNone || Load32(modelData + 12) == kNone)
            return;
        // The shape that is drawn {.., +28 which mesh, .., +76 shaders (36 bytes each), .., +108 meshes (76 bytes) {how many parts, the parts}}
        const uint32_t definition = TagData(Load32(modelData + 12));
        if (definition == 0 || Load32(definition + 28) == kNone)
            return;
        // One bit for each small shape that this variant has
        const uint32_t needed = frame.Address(0);
        Store64(needed, 0);
        Call(ctx, base, damage_part_add_parts_below, Load32(modelAt), Load32(entry + 44), needed);
        if (Load32(definition + 28) == kNone)
            return;
        const uint32_t mesh = Load32(definition + 108) + Load32(definition + 28) * 76;
        // Show their shaders to the collector
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(mesh)); ++i)
        {
            if (!HasBit(needed, i))
                continue;
            const uint32_t which = uint32_t(Short(Load32(mesh + 4) + i * 16));
            const uint32_t shader = Load32(Load32(definition + 76) + which * 36 + 12);
            if (shader != kNone)
                CallMethod(ctx, base, collector, 20, shader);
        }
    };
    Visit();
    return CallMethod(ctx, base, collector, 12);
})

// Writes a vector for the network in few bits: its direction, and how long it is (in steps that get larger). Short ones become 0.
//   In:  r3 stream; f1 the shortest and f2 the longest length; r5 vector; r8 how many bits for the length
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82220790, bitstream_write_vector, {
    const uint32_t stream = ctx.r3.u32, vector = ctx.r5.u32, bits = ctx.r8.u32;
    const double shortest = ctx.f1.f64, longest = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t direction = frame.Address(0);
    Copy(direction, vector, 12);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    const double length = ctx.f1.f64 > longest ? longest : ctx.f1.f64;
    // Too short to matter: a single bit says so
    if (length < shortest)
        return Call(ctx, base, bitstream_write_bool, stream, 1u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, 0u);
    Call(ctx, base, bitstream_write_bits, stream, Call(ctx, base, vector3d_pack_19_bits, direction), kDirectionBits);
    const auto Log = [&](double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, game_log);
        return Single(ctx.f1.f64);
    };
    // The length is sent as its logarithm: then short ones are as exact as long ones
    const double highest = Log(longest), lowest = Log(shortest), value = Log(length);
    ctx.f1.f64 = value;
    ctx.f2.f64 = lowest;
    ctx.f3.f64 = highest;
    const uint32_t step = Call(ctx, base, real_quantize, 0u, 0u, 0u, bits, 0u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, step, bits);
    // Count how many bits were written
    Store32(stream + 48, Load32(stream + 48) + bits);
    return ctx.r3.u32;
})

// Writes a piece of memory to a stream of bits.
//   In:  r3 stream; r4 memory; r5 how many bits
//   Out: r3 = the stream
// (name unconfirmed)
H3_REPLACE_INT(82221228, bitstream_write_memory, {
    const uint32_t stream = ctx.r3.u32;
    uint32_t from = ctx.r4.u32, bits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112 - 80);
    // 64 bits at once as long as there are so many
    for (; bits >= 64; bits -= 64, from += 8)
        Call(ctx, base, bitstream_write_bits_64, stream, Whole{Load64(from)}, 64u);
    if (int32_t(bits) == 0)
        return stream;
    // The rest: whole bytes, and then the upper bits of the last one
    uint64_t value = 0;
    uint32_t left = bits;
    for (; left >= 8; left -= 8)
        value = value << 8 | Load8(from++);
    if (left != 0)
        value = value << left | Load8(from) >> (8 - left);
    Call(ctx, base, bitstream_write_bits_64, stream, Whole{value}, bits);
    return stream;
})

// Notes in which rooms (clusters) of a level a door or machine is: those that belong to its group.
//   In:  r3 object; r4 where to put a bit for each room (32 bytes for each of the 16 parts of the level)
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(822266A8, object_get_group_clusters, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 160 - 80);
    const uint32_t scenario = Load32(kScenario);
    // Begin with everything 0
    Call(ctx, base, memory_fill, out, 0u, 512u);
    const uint32_t loaded = Load32(kActiveParts), zoneSet = Load32(kZoneSet);
    for (uint32_t part = LowestBit(loaded); part != kNone; part = LowestBit(BitsAfter(loaded, part)))
    {
        const uint32_t structure = TagData(Load32(Load32(scenario + 24) + part * kPartBytes + 12)), group = Load32(data + 148);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(structure + 180)); ++i)
        {
            // The groups of the rooms are kept for each set of parts, and in it only for the parts that it has
            const uint32_t set = Load32(scenario + 88) + zoneSet * 36;
            const uint32_t before = uint32_t(std::popcount(Load32(set + 12) & (ShiftBit(part) - 1)));
            const uint32_t groups = Load32(Load32(scenario + 64) + Load32(set + 4) * 44 + 24) + before * 84;
            if (uint32_t(Byte(Load32(groups + 28) + i)) != group)
                continue;
            const uint32_t word = out + part * 32 + (i >> 5) * 4;
            Store32(word, Load32(word) | ShiftBit(i & 31));
        }
    }
    return out;
})
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);

namespace
{
    constexpr uint32_t kSmallest = 0x82000CF8;  // 0.0025: closer than that (squared) is the same place

    // How to start an effect: 112 bytes {bits, +4 effect, +8 object, +12 color, +24 (byte), .., +32 (16 bits), +34 (16 bits), +36,
    // +40 places, +44 how many, .., +60 marker, .., +76 and +80 how strong, +84, +88}
    constexpr uint32_t kHasStrength = 1, kStops = 4;
    void FillPlaces(uint32_t start, uint32_t places, uint32_t count)
    {
        Store32(start + 40, places);
        Store32(start + 44, count);
    }
    // A third place for an effect at an object: one without a point, that is known by its name only
    void FillThirdPlace(uint32_t places)
    {
        constexpr uint32_t kRootMarker = 181, kUp = kZeroVector + 84, kPlaceBytes = 28;
        const uint32_t third = places + 2 * kPlaceBytes;
        Store32(third + 24, kRootMarker);
        Copy(third, kZeroVector, 12);
        Copy(third + 12, kUp, 12);
    }
}

// Collects the soft ceilings near a place: invisible surfaces that hold back who flies too high. Each triangle becomes a flat piece with
// bars along its edges and balls at its corners.
//   In:  r3 where to put them; r4 the place; f1 how far around; f2 and f3 one more size, up and around
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82226E80, soft_ceilings_collect_near, {
    constexpr uint32_t kNoOwnMemory = 0x80000000, kInside = 0x2000, kListKind = 21, kIsOff = 4;
    const uint32_t who = ctx.r3.u32, point = ctx.r4.u32;
    const double radius = ctx.f1.f64, second = ctx.f2.f64, third = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 33056 - 80);
    const uint32_t sphere = frame.Address(0), found = frame.Address(32);  // {point, radius} and a list {address, how many, room}
    Copy(sphere, point, 12);
    StoreFloat(sphere + 12, Real(kZero));
    // Go through all parts of the level that are loaded
    const auto Loaded = [] { return Load32(kActiveParts); };
    for (uint32_t part = LowestBit(Loaded()); part != kNone; part = LowestBit(BitsAfter(Loaded(), part)))
    {
        // Does this part have soft ceilings?
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 28);
        if (tag == kNone)
            continue;
        const uint32_t ceilings = TagData(tag);  // {.., +4 is there a tree?, +8 tree for searching, +12, +20 ceilings (20 bytes each)}
        if (ceilings == 0 || Load32(ceilings + 4) == 0)
            continue;

        // Which triangles are near? The list has room on the stack, and gets its own memory if that isn't enough
        const uint32_t tree = Load32(ceilings + 8);
        Store32(found + 4, 0);
        Store32(found + 8, kNoOwnMemory | kInside);
        StoreFloat(sphere + 12, radius);
        Store32(found, found + 12);
        Call(ctx, base, sub_82677858, tree, sphere, found);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(found + 4)); ++i)
        {
            // A number for both: which ceiling (upper half) and which of its triangles (lower half)
            const uint32_t both = Load32(Load32(found) + i * 4), ceiling = Load32(ceilings + 20) + (both >> 16) * 20;
            // Only the ordinary kind
            if (Load16(ceiling + 4) != 0)
                continue;
            const uint32_t triangle = Load32(ceiling + 12) + (both & 0xFFFF) * 68;
            ctx.f1.f64 = radius;
            if (!True(Call(ctx, base, plane_with_ball_is_near, ceilings, triangle, point, 0u, frame.Address(16))))
                continue;
            // The level's settings: a script may have switched it off
            const uint32_t settings = Call(ctx, base, scenario_soft_ceiling_get_enabled, Load32(ceiling));
            if (settings == 0 || (Load16(settings) & kIsOff) != 0)
                continue;
            ctx.f2.f64 = second;
            ctx.f3.f64 = third;
            // It is near: add it
            Call(ctx, base, soft_ceiling_add_triangle, who, part, triangle);
        }
        // Give the list's memory back if it had to get its own
        const uint32_t room = Load32(found + 8);
        if ((room & kNoOwnMemory) == 0)
        {
            const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
            Call(ctx, base, havok_memory_free, memory, Load32(found), room * 4, kListKind);
        }
    }
    return ctx.r3.u32;
})

// Does the point that belongs to one side of a solid shape lie on the edge of another side? Then both push the same way.
//   In:  r3 shape {.., +32 the sides, 32 bytes each: {triangle {.., +32 three corners}, .., +12 a point on it}}; r4 the side whose point
//        counts; r5 the side whose edges count
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822270D0, shape_side_point_is_on_edge, {
    const uint32_t shape = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    // The same side
    if (first == second)
        return 1u;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224 - 80);
    const uint32_t entry = shape + 32 + second * 32, corners = Load32(entry) + 32, middleAt = shape + 32 + first * 32 + 12;
    const double x = Real(middleAt), y = Real(middleAt + 4), z = Real(middleAt + 8);
    const auto IsNear = [](double squared) { return squared < Real(kSmallest); };
    // Go around the three edges of the other side
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t corner = corners + i * 12, next = corners + (i + 1) % 3 * 12;
        const double cornerX = Real(corner), cornerY = Real(corner + 4), cornerZ = Real(corner + 8);
        const double fromZ = Single(cornerZ - z), fromX = Single(cornerX - x), fromY = Single(cornerY - y);
        // Is the point at this edge's beginning?
        if (IsNear(Single(fromY * fromY + Single(fromX * fromX + Single(fromZ * fromZ)))))
            return 1u;
        const double nextX = Real(next), nextY = Real(next + 4), nextZ = Real(next + 8);
        const double toX = Single(nextX - x), toZ = Single(nextZ - z), toY = Single(nextY - y);
        // Or at its end?
        if (IsNear(Single(toY * toY + Single(toZ * toZ + Single(toX * toX)))))
            return 1u;
        // Or at the same place as the other side's own point?
        const double otherY = Single(Real(entry + 16) - y), otherZ = Single(Real(entry + 20) - z), otherX = Single(Real(entry + 12) - x);
        if (IsNear(Single(otherX * otherX + Single(otherZ * otherZ + Single(otherY * otherY)))))
            return 1u;

        // How far is it from the edge? Go along the edge to the nearest place
        const uint32_t edge = frame.Address(0);
        StoreFloat(edge, Single(nextX - cornerX));
        StoreFloat(edge + 4, Single(nextY - cornerY));
        StoreFloat(edge + 8, Single(nextZ - cornerZ));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, edge);
        const double length = ctx.f1.f64;
        if (length == Real(kZero))
            continue;
        const double alongY = Single(y - cornerY), alongZ = Single(z - cornerZ), alongX = Single(x - cornerX);
        const double edgeX = Real(edge), edgeY = Real(edge + 4), edgeZ = Real(edge + 8);
        const double along = Single(alongX * edgeX + Single(alongZ * edgeZ + Single(alongY * edgeY)));
        // The nearest place isn't on the edge, but before or behind it
        if (along < Real(kZero) || along > length)
            continue;
        // What is left when the way along the edge is taken away is the distance
        const double restY = Single(alongY - Single(edgeY * along)), restZ = Single(alongZ - Single(edgeZ * along));
        const double restX = Single(alongX - Single(edgeX * along));
        if (IsNear(Single(restX * restX + Single(restZ * restZ + Single(restY * restY)))))
            return 1u;
    }
    return 0u;
})

// Collects the breakable surfaces (panes of glass) that hang together with one: it goes from surface to surface over their edges. Also
// gives the box around all of them and how large they are together.
//   In:  r3 where to put them {how many, (16 bits each) the surfaces, 512 at most}; r4 where to put the box {smallest x, largest x, ..};
//        r5 the surface; r6 which set of breakable surfaces; r7 a bit for each that isn't broken; r8 where to put the size; r10 shape;
//        f1 how much larger to make each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82229E70, breakable_surfaces_collect_connected, {
    constexpr uint32_t kEmptyBox = 0x827C5D34, kMostCollected = 512, kMostSeen = 4096, kHomes = 1024;
    // The surfaces that were seen already: a table {first of each home, entries {surface, (16 bits) the same, (16 bits) next}, count, mask}
    constexpr uint32_t kEntries = kHomes * 2, kCount = 34816, kMask = 34818;
    const uint32_t out = ctx.r3.u32, box = ctx.r4.u32, start = ctx.r5.u32, set = ctx.r6.u32, whole = ctx.r7.u32, sizeAt = ctx.r8.u32;
    const uint32_t shape = ctx.r10.u32;
    const double larger = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 43280 - 80);
    const uint32_t materialAt = frame.Address(0), waiting = frame.Address(16), seen = frame.Address(8208);
    const auto Size = [&](uint32_t surface) {
        ctx.f1.f64 = larger;
        Call(ctx, base, surface_get_area, shape, surface);
        return ctx.f1.f64;
    };
    const auto Collect = [&](uint32_t surface) {
        const uint32_t count = Load32(out);
        Store32(out, count + 1);
        Store16(out + (count + 2) * 2, surface);
    };

    // The first one
    // The table is empty at first, and so is the box (its smallest corner is the largest number)
    Store16(seen + kMask, kHomes - 1);
    Store32(materialAt, uint32_t(Short(Surface(shape, start) + 4)));
    Call(ctx, base, memory_fill, seen, kNone, kEntries);
    Store16(seen + kCount, 0);
    StoreFloat(sizeAt, Size(start));
    Copy(box, kEmptyBox, 24);
    Collect(start);
    Store16(waiting, start);
    Call(ctx, base, number_map_add, seen, start, 0u, uint32_t(int32_t(int16_t(start))), start);

    // Go from surface to surface; those that are found on the way are put at the end of the row
    uint32_t found = 1;
    for (uint32_t next = 0; int32_t(next) < int32_t(found); ++next)
    {
        const uint32_t surface = uint32_t(Short(waiting + next * 2)), entry = Surface(shape, surface);
        // Once around this surface, edge by edge
        uint32_t edge = Load16(entry + 2);
        do
        {
            const uint32_t edgeAt = Edge(shape, edge), right = IsRight(edgeAt, surface), mask = uint32_t(Short(seen + kMask));
            const uint32_t point = EdgePoint(shape, edgeAt, right);
            const uint32_t other = uint32_t(Short(edgeAt + (right != 0 ? 8 : 10)));  // the surface on the other side

            // Was that one seen already?
            bool isKnown = false;
            uint32_t i = uint32_t(Short(seen + (other & mask) * 2));
            while (i != kNone && !isKnown)
            {
                isKnown = Load16(seen + kEntries + i * 8 + 4) == (other & 0xFFFF);
                i = uint32_t(Short(seen + kEntries + i * 8 + 6));
            }
            const uint32_t otherEntry = Surface(shape, other);
            if (!isKnown && other != kNone && uint32_t(Short(otherEntry + 8)) == set
                && uint32_t(Short(otherEntry + 4)) == Load32(materialAt))
            {
                // It belongs to the same set and is made of the same material. If it is whole, it breaks, too
                const uint32_t bit = uint32_t(Short(otherEntry + 6));
                if ((Load32(whole + uint32_t(int32_t(bit) >> 5) * 4) & ShiftBit(bit & 31)) != 0 && Load32(out) != kMostCollected)
                {
                    Collect(other);
                    StoreFloat(sizeAt, Single(Size(other) + Real(sizeAt)));
                }
                // Note that it was seen, and look at its neighbors later
                if (int32_t(found) < int32_t(kMostSeen))
                {
                    if (const int32_t count = Short(seen + kCount); count < int32_t(kMostSeen))
                    {
                        const uint32_t home = seen + uint32_t(int32_t(int16_t(mask & other))) * 2, first = Load16(home);
                        const uint32_t added = seen + kEntries + uint32_t(count) * 8;
                        ctx.r3.u64 = uint32_t(count + 1);
                        Store16(seen + kCount, uint32_t(count + 1));
                        Store16(home, uint32_t(count));
                        Store16(added + 4, other);
                        Store32(added, other);
                        Store16(added + 6, first);
                    }
                    Store16(waiting + found * 2, other);
                    ++found;
                }
            }

            // Make the box larger
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                const uint32_t least = box + axis * 8;
                if (Real(least) > Real(point + axis * 4))
                    StoreFloat(least, Real(point + axis * 4));
                if (Real(least + 4) < Real(point + axis * 4))
                    StoreFloat(least + 4, Real(point + axis * 4));
            }
            edge = NextEdge(edgeAt, right);
        } while (edge != Load16(entry + 2));
    }
    return ctx.r3.u32;
})

// Breaks a breakable surface of the level, such as a pane of glass, and has its pieces fly.
//   In:  r3 part of the level; r4 thing in it (instance), or NONE; r5 which set of breakable surfaces; r6 which one in the set; r7 surface;
//        r8 point where it was hit; r9 passed on; r10 which way the pieces fly, or 0 = away from the surface
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222CD88, breakable_surface_break, {
    constexpr uint32_t kSetBytes = 56, kIsTurned = 0x8000, kUp = kZeroVector + 84;
    const uint32_t part = ctx.r3.u32, instance = ctx.r4.u32, set = ctx.r5.u32, which = ctx.r6.u32, surface = ctx.r7.u32;
    const uint32_t point = ctx.r8.u32, kind = ctx.r9.u32;
    uint32_t direction = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176 - 80);
    if (!True(Call(ctx, base, breakable_surface_is_whole, part, instance, set, which)))
        return ctx.r3.u32;  // broken already
    // What is known about this set of surfaces at this place
    uint32_t state = Call(ctx, base, breakable_surface_set_get, part, instance);
    if (state != 0)
        state += set * kSetBytes;
    if (direction == 0)
    {
        // The direction of the surface, on that side where the point is. The plane is {direction, how far}
        const uint32_t own = frame.Address(0), shape = Call(ctx, base, structure_bsp_get_instance_geometry, part, instance, own);
        const uint32_t plane = Load16(Surface(shape, surface)), at = Load32(shape + 16) + (plane & 0x7FFF) * 16;
        const bool isTurned = (plane & kIsTurned) != 0;
        if (!isTurned)
            Copy(own, at, 16);
        // Some surfaces use their plane from behind: then all four numbers have the other sign
        const auto Part = [&](uint32_t i) { return isTurned ? -Real(at + i * 4) : Real(own + i * 4); };
        const double x = Part(0), y = Part(1), z = Part(2), distance = Part(3);
        // On which side is the point? Exactly on the surface: the pieces fly up
        const double along = Single(Real(point) * x + Single(Real(point + 8) * z + Single(Real(point + 4) * y)));
        const double side = Single(along - distance);
        if (side == Real(kZero))
            direction = kUp;
        else
        {
            const double turn = side < Real(kZero) ? 1.0 : -1.0;
            StoreFloat(own, Single(x * turn));
            StoreFloat(own + 4, Single(turn * y));
            StoreFloat(own + 8, Single(z * turn));
            direction = own;
        }
    }
    // Now it is broken. The pieces themselves are made later, all together
    Call(ctx, base, breakable_surface_mark_broken, part, instance, set, which);
    Call(ctx, base, breakable_surface_add_to_break, point, direction, kind, part, instance, set, which, surface);
    Store8(state + 4, 1);
    return ctx.r3.u32;
})

// Does a ray hit an ordinary wall or floor?
//   In:  r3 ray {bits (64) what it can hit, +8 from, +20 way, +36 a thing that it doesn't hit, +40 and +44 what flies there, or -1}; r4
//        where to put what was hit
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222D5C8, ray_hits_plain_surface, {
    constexpr uint32_t kUseful = 0x82A31758, kHitsObjects = 8;  // bits (64) of those things that count here
    const uint32_t ray = ctx.r3.u32, hit = ctx.r4.u32, projectile = Load32(ray + 44);
    // Does the ray look for anything that can be such a surface?
    if (((Load32(kUseful) & Load32(ray)) | (Load32(kUseful + 4) & Load32(ray + 4))) == 0)
        return 0u;
    GuestFrame frame(ctx, base, 128 - 80);
    uint32_t isHit = 0;
    // A shot has a way of its own that also looks at objects
    if (projectile == kNone)
        isHit = Call(ctx, base, collision_test_vector, Whole{Load64(ray)}, 0u, ray + 8, ray + 20, Load32(ray + 36), kNone, kNone, hit);
    else if ((Load32(ray) & kHitsObjects) != 0)
        isHit = Call(ctx, base, projectile_test_way, Load32(ray + 40), projectile, Load32(ray), ray + 8, ray + 20, hit);
    // It was hit: is it a plain one?
    return True(isHit) ? Call(ctx, base, collision_result_surface_is_plain, hit) : isHit;
})
// Notes which rooms (clusters) of the level can be seen from now on, and which can't any more: makes or deletes the marks on their walls,
// or leaves that for later.
//   In:  r3 a bit for each room that could be seen until now (32 bytes for each part of the level); r4 the same for now; r5 (byte) only if
//        1; otherwise does nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222ECD8, clusters_seen_changed, {
    constexpr uint32_t kBitsBytes = 32;
    enum : uint32_t { kMake, kDelete };
    const uint32_t before = ctx.r3.u32, now = ctx.r4.u32;
    // Only for the first player at this console
    if ((ctx.r5.u32 & 0xFF) != 1)
        return ctx.r3.u32;
    // No level, or marks can't be made just now
    if ((TlsSlot(ctx, tls::kDecalState) != 0 ? 1u : 0u) == Load8(kDecalsAreFrozen) || Load32(kScenario) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 224 - 80);
    const uint32_t loaded = Load32(kActiveParts), message = frame.Address(8), parts = Load32(kScenario) + 20;
    // First all that are gone, then the new ones
    for (const uint32_t what : {kDelete, kMake})
        for (uint32_t part = 0; int32_t(part) < int32_t(Load32(parts)); ++part)
        {
            // This part of the level isn't loaded
            if ((ShiftBit(part) & loaded) == 0)
                continue;
            const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12));
            for (int32_t cluster = 0; cluster < int32_t(Load32(structure + 180)); cluster = int16_t(cluster + 1))
            {
                const bool wasSeen = HasBit(before + part * kBitsBytes, uint32_t(cluster));
                const bool isSeen = HasBit(now + part * kBitsBytes, uint32_t(cluster));
                // Nothing has changed for this room, or it is the other round's turn
                if (what == kDelete ? !wasSeen || isSeen : wasSeen || !isSeen)
                    continue;
                // {what to do, the room {part, cluster}}
                Store8(frame.Address(0), part);
                Store8(frame.Address(1), uint32_t(cluster));
                Store32(message, what);
                Store16(message + 4, Load16(frame.Address(0)));
                // Without the table of marks, only write it down for later
                if (TlsSlot(ctx, tls::kDecalState) == 0)
                    Call(ctx, base, seen_rooms_add, TlsSlot(ctx, tls::kDecalMessages), message);
                else if (what == kDelete)
                    Call(ctx, base, cluster_decals_delete, message + 4);
                else
                    Call(ctx, base, cluster_make_decals, message + 4);
            }
        }
    return ctx.r3.u32;
})

// Cuts the surfaces of the level that a mark is laid on into pieces: finds the corners of each surface, where they are in the mark's
// picture, and which edges cross it, so that the mark goes on on the surface behind the edge.
//   In:  r3 mark's piece {.., +4 which layer, +8 the mark, .., +44 how wide, +48 how high}; r4 where to put the corners (36 bytes each {the
//        point, +4 and +8 place in the picture, +12 the surface's direction, +24 another one}), +0x9000 lists of corners (16 bits each, -1
//        at the end), +0x9800 how many corners, +0x9804 how long the lists are; r5 surfaces {object, +4 (byte), +8 how many, +16: 124
//        bytes each}
//   Out: r3 = 0 if there is no room left, else 1
// (name unconfirmed)
H3_REPLACE_INT(82231038, mark_cut_surfaces, {
    constexpr uint32_t kCorners = 0x9800, kLists = 0x9000, kMost = 1024, kCornerBytes = 36, kSurfaceBytes = 124;
    constexpr uint32_t kToRadians = 0x82024FD4, kTwo = 0x820242D8;
    enum : uint32_t { kStaysOnSurface = 8, kOnlyPlain = 0x10, kOnlySame = 0x20 };
    const uint32_t piece = ctx.r3.u32, out = ctx.r4.u32, surfaces = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528 - 80);
    const auto Mark = [&] { return TlsElement(ctx, tls::kDecalSystems, Load32(piece + 8), 80); };
    const uint32_t definition = TagData(Load32(Mark() + 4)), layer = Load32(definition + 24) + Load32(piece + 4) * 116;
    Store32(frame.Address(4), definition);
    // Such a mark stays on the one surface
    if ((Load32(definition) & kStaysOnSurface) != 0)
        return 1u;
    const uint32_t counter = frame.Address(0);  // of the surfaces
    for (Store32(counter, 0); int32_t(Load32(counter)) < int32_t(Load32(surfaces + 8)); Store32(counter, Load32(counter) + 1))
    {
        // Each surface that the mark lies on; new ones may be added at the end on the way
        const uint32_t entry = surfaces + 16 + Load32(counter) * kSurfaceBytes, matrix = entry + 48;
        const uint32_t first = Load32(out + kCorners);

        // About a surface: {.., +4 shape, .., +16 its number, +20 the surface, .., +40 the edge where we are, or -1}
        const auto EdgeOf = [&](uint32_t about) {
            const uint32_t edge = Load32(about + 40), shape = Load32(about + 4);
            return edge == kNone ? 0 : Load32(shape + kEdges) + edge * 12;
        };
        const auto GoOn = [&](uint32_t about) {
            const uint32_t edge = Load32(Load32(about + 4) + kEdges) + Load32(about + 40) * 12;
            const uint32_t next = NextEdge(edge, IsRight(edge, Load32(about + 16)));
            Store32(about + 40, next == Load16(Load32(about + 20) + 2) ? kNone : next);
        };
        const auto CornerOf = [&](uint32_t about, uint32_t edge) {
            return EdgePoint(Load32(about + 4), edge, IsRight(edge, Load32(about + 16)));
        };

        // All corners of this surface
        // Go around the surface, from corner to corner
        const uint32_t about = frame.Address(80);
        Call(ctx, base, surface_reference_build, about, Load32(entry), Load32(surfaces), Load32(entry + 8));
        for (uint32_t edge = EdgeOf(about); edge != 0; edge = EdgeOf(about))
        {
            const uint32_t point = CornerOf(about, edge);
            if (point == 0)
                break;
            const uint32_t count = Load32(out + kCorners);
            if (count >= kMost)
                return 0u;
            const uint32_t corner = out + count * kCornerBytes, inPicture = frame.Address(8);
            Store32(out + kCorners, count + 1);
            Store32(corner, point);
            for (uint32_t i = 0; i < 12; i += 4)
            {
                StoreFloat(corner + 12 + i, Real(entry + 12 + i));
                StoreFloat(corner + 24 + i, Real(matrix + 28 + i));
            }
            // From the middle of the mark, to 0 to 1
            Call(ctx, base, matrix4x3_inverse_transform_point, matrix, Load32(corner), inPicture);
            for (uint32_t i = 0; i < 2; ++i)
            {
                const double size = Single(Real(piece + 44 + i * 4) * Real(kTwo));
                StoreFloat(corner + 4 + i * 4, Single(Single(Real(inPicture + 4 + i * 4) / size) + Real(kHalf)));
            }
            GoOn(about);
        }

        // Their order for drawing: from the first one to both sides in turn, so that a strip of triangles fills the surface
        const uint32_t count = Load32(out + kCorners) - first, length = Load32(out + kCorners + 4);
        // No room for this list and its end
        if (length + count + 1 >= kMost)
            return 0u;
        uint32_t to = out + kLists + length * 2;
        Store16(to, first);
        to += 2;
        for (uint32_t i = 1; int32_t(i) < int32_t(count); ++i, to += 2)
        {
            const uint32_t steps = uint32_t(int32_t(i + 1) >> 1);
            Store16(to, ((i & 1) != 0 ? steps : count - uint32_t(int32_t(i) >> 1)) + first);
        }
        Store16(to, 0xFFFF);
        Store32(out + kCorners + 4, uint32_t(int32_t(to - out - 0x10000 + 28674) >> 1));

        // Edges that the mark goes over: there it goes on on the next surface
        const uint32_t again = frame.Address(32);
        Call(ctx, base, surface_reference_build, again, Load32(entry), Load32(surfaces), Load32(entry + 8));
        uint32_t corner = first;
        while (const uint32_t edge = EdgeOf(again))
        {
            if (CornerOf(again, edge) == 0)
                break;
            // The edge's two corners as they were written above; behind the last one comes the first
            const uint32_t from = frame.Address(176), end = frame.Address(128), next = frame.Address(224);
            Copy(from, out + corner * kCornerBytes, kCornerBytes);
            ++corner;
            Copy(end, out + (corner < Load32(out + kCorners) ? corner : first) * kCornerBytes, kCornerBytes);
            // Does the picture reach this edge?
            if (True(Call(ctx, base, segment_is_near_center, from + 4, end + 4)))
            {
                // Then one surface isn't enough for the mark
                Store8(surfaces + 4, 0);
                const uint32_t bits = Load32(Load32(frame.Address(4)));
                const uint32_t onlyPlain = (bits & kOnlyPlain) != 0 ? 1 : 0, onlySame = (bits & kOnlySame) != 0 ? 1 : 0;
                if (True(Call(ctx, base, mark_cross_edge, again, Load32(from), Load32(end), next, onlyPlain, onlySame))
                    && True(Call(ctx, base, keyed_table_append, surfaces, Load32(counter), next)))
                {
                    // A new surface was added. It only counts if it isn't bent too much
                    const uint32_t added = surfaces + Load32(surfaces + 8) * kSurfaceBytes - 60, markBits = Load32(Mark() + 12);
                    ctx.f1.f64 = Single(Real(layer + 100) * Real(kToRadians));
                    ctx.f2.f64 = Single(Real(layer + 96) * Real(kToRadians));
                    Call(ctx, base, cone_initialize, added, matrix, 0u, 0u, (markBits >> 2 ^ markBits >> 1) & 1);
                    if (!True(Call(ctx, base, mark_bend_around_edge, added, next)))
                        Store32(surfaces + 8, Load32(surfaces + 8) - 1);
                }
            }
            GoOn(again);
        }
    }
    return 1u;
})

// Starts an effect at the middle of an object.
//   In:  r3 effect; r4 color, or 0; r5 (byte) passed on; r6 object; f1 and f2 how strong; on the stack: 1 = it stops with the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82233E08, effect_start_at_object, {
    const uint32_t effect = ctx.r3.u32, color = ctx.r4.u32, passedOn = ctx.r5.u32, object = ctx.r6.u32, stops = Load32(ctx.r1.u32 + 84);
    const double strong = ctx.f1.f64, second = ctx.f2.f64;
    GuestFrame frame(ctx, base, 368 - 80);
    const uint32_t start = frame.Address(16), place = frame.Address(0), places = frame.Address(128);
    Store32(start, 0);
    Call(ctx, base, effect_new_data_initialize, start);
    // Fill in what is known: which effect, on what, how strong, and whether it ends with the object
    const uint32_t bits = Load32(start) & ~kStops;
    Store32(start + 4, effect);
    Store32(start + 8, object);
    StoreFloat(start + 76, strong);
    StoreFloat(start + 80, second);
    Store32(start + 84, 0);
    Store32(start + 88, 0);
    Store32(start, bits | kHasStrength | (stops == 1 ? kStops : 0));
    // Where: the object's middle, and three directions from there
    Call(ctx, base, object_get_origin, object, place);
    Call(ctx, base, vector_pair_set_with_axes, place, places);
    FillPlaces(start, places, 3);
    FillThirdPlace(places);
    // With an own color
    if (color != 0)
        Copy(start + 12, color, 12);
    Store8(start + 24, passedOn);
    return Call(ctx, base, effect_make, start);
})

// The same for an effect that always stops with its object and has no color.
//   In:  r3 effect; r5 object; f1 and f2 how strong; on the stack: (16 bits) passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82233F30, effect_start_on_object_until_it_goes, {
    const uint32_t effect = ctx.r3.u32, object = ctx.r5.u32, passedOn = Load32(ctx.r1.u32 + 84);
    const double strong = ctx.f1.f64, second = ctx.f2.f64;
    GuestFrame frame(ctx, base, 352 - 80);
    const uint32_t start = frame.Address(16), place = frame.Address(0), places = frame.Address(128);
    Store32(start, 0);
    Call(ctx, base, effect_new_data_initialize, start);
    // Fill in what is known: which effect, on what and how strong
    StoreFloat(start + 76, strong);
    StoreFloat(start + 80, second);
    Store32(start + 4, effect);
    Store32(start + 8, object);
    Store32(start + 84, 0);
    Store32(start + 88, 0);
    // It ends with the object
    Store32(start, Load32(start) | kStops | kHasStrength);
    // Where: the object's middle, and three directions from there
    Call(ctx, base, object_get_origin, object, place);
    Call(ctx, base, vector_pair_set_with_axes, place, places);
    FillThirdPlace(places);
    FillPlaces(start, places, 3);
    Store16(start + 34, passedOn);
    return Call(ctx, base, effect_make, start);
})

// The same at a marker of an object, such as the end of a weapon.
//   In:  r3 effect; r4 color, or 0; r5 (byte) passed on; r6 object; r7 (16 bits) passed on; r8 the marker's name; f1 and f2 how strong; on
//        the stack: a number that is passed on, and 1 = it stops with the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82234020, effect_start_at_marker, {
    const uint32_t effect = ctx.r3.u32, color = ctx.r4.u32, first = ctx.r5.u32, object = ctx.r6.u32, second = ctx.r7.u32, marker = ctx.r8.u32;
    const uint32_t number = Load32(ctx.r1.u32 + 100), stops = Load32(ctx.r1.u32 + 108);
    const double strong = ctx.f1.f64, alsoStrong = ctx.f2.f64;
    GuestFrame frame(ctx, base, 448 - 80);
    const uint32_t start = frame.Address(0), places = frame.Address(112), found = frame.Address(176);
    Store32(start, 0);
    Call(ctx, base, effect_new_data_initialize, start);
    // Fill in what is known: whether it ends with the object, which effect, how strong, on what
    Store32(start, (Load32(start) & ~kStops) | kHasStrength | (stops == 1 ? kStops : 0));
    Store32(start + 4, effect);
    Store32(start + 36, number);
    // With an own color
    if (color != 0)
        Copy(start + 12, color, 12);
    StoreFloat(start + 76, strong);
    StoreFloat(start + 80, alsoStrong);
    Store8(start + 24, first);
    Store32(start + 8, object);
    Store16(start + 32, second);
    Store32(start + 60, marker);
    Store32(start + 84, 0);
    Store32(start + 88, 0);
    // Where is the marker just now?
    Call(ctx, base, object_markers_get, object, marker, found, 1u, 0u);
    Call(ctx, base, vector_pair_set_with_axes, found + 96, places);
    FillPlaces(start, places, 2);
    return Call(ctx, base, effect_make, start);
})
