// Medium-sized functions from many places: what a model looks like, who hurt whom, which rooms can be seen, how things touch
// surfaces, sounds that play again and again, and which registers a shader uses.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209C078);  // structure_cluster_get_portal_neighbors
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_8209F098);  // ray_intersects_sphere
PPC_EXTERN_FUNC(sub_820AAE70);  // datum_new
PPC_EXTERN_FUNC(sub_820D93F8);  // vector3d_normalize_with_fallback
PPC_EXTERN_FUNC(sub_820E20F8);  // animation_movement_open
PPC_EXTERN_FUNC(sub_820F8B88);  // sound_get_maximum_distance
PPC_EXTERN_FUNC(sub_820F8C08);  // sound_get_dont_play_distance
PPC_EXTERN_FUNC(sub_820F8C88);  // sound_find_nearest_listener
PPC_EXTERN_FUNC(sub_820FA068);
PPC_EXTERN_FUNC(sub_820FA4F8);  // sound_permutation_pick_random
PPC_EXTERN_FUNC(sub_820FA7E8);  // sound_channel_start
PPC_EXTERN_FUNC(sub_820FA928);  // cached_tag_resource_request
PPC_EXTERN_FUNC(sub_82129A18);  // sound_is_xma
PPC_EXTERN_FUNC(sub_821ECF88);  // matrix3x3_transform_vector_transposed
PPC_EXTERN_FUNC(sub_821F9590);  // sound_record_value_get
PPC_EXTERN_FUNC(sub_821F9618);  // sound_permutation_played
PPC_EXTERN_FUNC(sub_821F96C8);  // sound_permutation_get_nondeterministic_value
PPC_EXTERN_FUNC(sub_82229758);  // sphere_touches_polygon
PPC_EXTERN_FUNC(sub_822638D0);  // weighted_entries_add
PPC_EXTERN_FUNC(sub_82263AF8);  // weighted_index_pick
PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation
PPC_EXTERN_FUNC(sub_8258E090);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kGlobalLevel = 0x827CFF08;     // the address of the level's own data
    constexpr uint32_t kPlayedSounds = 0x827D1F0C;    // the address of the table of all sounds that are played (192 bytes each)
    constexpr uint32_t kSoundState = 0x827D1F10;      // the address of the sound system's state
    constexpr uint32_t kSoundCache = 0x827E3640;      // the address of what the game knows about all sounds
    constexpr uint32_t kSoundSources = 0x827E3650;    // the address of the table of everything that makes sounds (292 bytes each)

    // Moves a corner's three numbers from the game's memory
    struct Vector
    {
        double x, y, z;
    };
    Vector LoadVector(uint32_t address) { return {Real(address), Real(address + 4), Real(address + 8)}; }
    void StoreVector(uint32_t address, const Vector& v)
    {
        StoreFloat(address, v.x);
        StoreFloat(address + 4, v.y);
        StoreFloat(address + 8, v.z);
    }
    Vector Negated(const Vector& v) { return {-v.x, -v.y, -v.z}; }

    // Is a handle still good, and if so, where is its entry? The upper half of a handle is a number that changes whenever
    // the place in the table is used again
    uint32_t TableEntry(uint32_t table, uint32_t handle)
    {
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 36) * (handle & 0xFFFF) + Load32(table + 68);
        const int32_t check = Short(entry);
        return check != 0 && check == int32_t(handle) >> 16 ? entry : 0;
    }

    // Adds something to one of a collision's three lists, unless it is there already or the list is full.
    //   list {+0 how many (at most 256), +4 the things, +1028 a value for each}
    //   Gives what the original leaves in r3 when it searches: 0 = the list was empty, so nothing
    uint32_t AddOnce(uint32_t list, uint32_t thing, uint32_t value)
    {
        const int32_t count = int32_t(Load32(list));
        for (int32_t i = 0; i < count; ++i)
            if (Load32(list + 4 + uint32_t(i) * 4) == thing)
                return thing;
        if (count < 256)
        {
            Store32(list + 4 + uint32_t(count) * 4, thing);
            Store32(list + 1028 + Load32(list) * 4, value);
            Store32(list, Load32(list) + 1);
        }
        return uint32_t(count);
    }

    // Notes in a set that a register is used. The set has one bit for each group of four registers, and behind that one bit for
    // each register
    void MarkRegister(uint32_t set, uint32_t number)
    {
        h3::GuestRef<uint64_t>(set) = ppc::Load64(set) | ppc::Sld(1, number / 4);
        const uint32_t word = set + 8 + number / 64 * 8;
        h3::GuestRef<uint64_t>(word) = ppc::Load64(word) | ppc::Sld(1, number % 64);
    }
}

// Chooses for each part of a model which of its looks to show, such as which helmet, or a damaged arm.
//   In:  r3 model tag; r4 which variant, or -1; r5 where to put the look of each part (a byte each); r6 where to put what else is
//        known (8 bytes for each part); r7 parts to leave out, one bit each; r8 looks that are wanted {part's name, look's name};
//        r9 how many
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822631C8, model_choose_part_looks, {
    const uint32_t modelTag = ctx.r3.u32, variant = ctx.r4.u32, looks = ctx.r5.u32, details = ctx.r6.u32, leftOut = ctx.r7.u32;
    const uint32_t wanted = ctx.r8.u32, model = TagData(modelTag);
    const int32_t wantedCount = int32_t(ctx.r9.u32);
    uint32_t result = modelTag;
    // Nothing chosen yet
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(model + 160)); ++i)
    {
        Store8(looks + i, 0xFF);
        Store8(details + i * 8, 0xFF);
        Store8(details + i * 8 + 1, 0);
        Store8(details + i * 8 + 2, 0);
        Store32(details + i * 8 + 4, kNone);
    }
    // The looks to choose from: 28 bytes each {+0 which one, +4, +8, +12, +16, +20, +24 how likely}
    GuestFrame frame(ctx, base, 1056);
    const uint32_t countAt = frame.Address(0), choices = frame.Address(16);
    auto addChoice = [&](uint32_t number, uint32_t look) {
        const uint32_t choice = choices + number * 28;
        Store32(choice, look);
        Store32(choice + 4, kNone);
        Store32(choice + 8, 0);
        Store32(choice + 12, 0);
        Store32(choice + 16, kNone);
        Store32(choice + 20, 0);
        StoreFloat(choice + 24, Real(kOne));
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(model + 160)); ++i)
    {
        // A part: +0 name, +8 how many looks, +12 the looks {name, bits}
        const uint32_t part = Load32(model + 164) + i * 20;
        int32_t count = 0;
        Store32(countAt, 0);
        // Does the variant say something about it?
        if (variant != kNone && modelTag != kNone)
        {
            const uint32_t entry = Load32(model + 104) + variant * 56;
            const int32_t listed = Byte(Load32(TagData(modelTag) + 104) + variant * 56 + i + 4);
            if (listed != -1)
            {
                ctx.r10.u64 = choices;  // the 8th value
                // Yes: put the looks that it allows on the list, with how likely each one is
                result = Call(ctx, base, sub_822638D0, Load32(entry + 24) + uint32_t(listed) * 24, kNone, 0u, 0u, 1u, countAt, 32u);
                count = int32_t(Load32(countAt));
            }
        }
        if (count == 0)
        {
            // No: every look will do, but those that are never chosen by chance (bit 0); and if there is none, the first one
            const int32_t available = int32_t(Load32(part + 8));
            for (int32_t look = 0; look < available; ++look)
                if ((Load8(Load32(part + 12) + uint32_t(look) * 8 + 4) & 1) == 0)
                    addChoice(uint32_t(count++), uint32_t(look));
            if (count == 0 && available > 0)
            {
                addChoice(0, 0);
                count = 1;
            }
        }
        if ((ShiftBit(i) & leftOut) != 0)
            continue;
        // Is a certain look wanted for this part?
        uint32_t chosen = kNone;
        for (int32_t j = 0; j < wantedCount; ++j)
        {
            const uint32_t wish = wanted + uint32_t(j) * 8;
            if (Load32(part) != Load32(wish))
                continue;
            uint32_t k = 0;
            for (; int32_t(k) < count; ++k)
            {
                const uint32_t look = Load32(choices + k * 28);
                if (look != kNone && Load32(Load32(part + 12) + look * 8) == Load32(wish + 4))
                {
                    chosen = k;
                    break;
                }
            }
            result = k;
            break;
        }
        // No, or there is no such look: one by chance
        if (chosen == kNone)
            chosen = result = Call(ctx, base, sub_82263AF8, uint32_t(count), choices);
        if (chosen == kNone)
            continue;
        const uint32_t choice = choices + chosen * 28;
        Store8(looks + i, Load32(choice));
        Store8(details + i * 8, Load32(choice + 4));
        Store8(details + i * 8 + 2, Load32(choice + 12));
        Store8(details + i * 8 + 1, Load32(choice + 8));
    }
    return result;
})

// Adds up how far an animation moves its object in one direction: over all its frames, and up to a marked one.
//   In:  r3 the tag's content; r4 which animation; r5 which number of each frame (0 = forward, 1 = to the side, ..); r6 where to
//        put the way up to the marked frame, or 0; r7 where to put the whole way, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822FC010, animation_sum_movement, {
    const uint32_t tag = ctx.r3.u32, index = ctx.r4.u32, markedOut = ctx.r6.u32, wholeOut = ctx.r7.u32;
    const int32_t number = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    double whole = Real(kZero), marked = whole;
    const uint32_t animation = Call(ctx, base, sub_822FC408, tag, index);
    // Where is the animation's data? {+0 the data, +4 the sizes of its pieces}
    GuestFrame frame(ctx, base, 96);
    const uint32_t found = frame.Address(0);
    Store32(found, 0);
    Store32(found + 4, 0);
    Store8(found + 8, 0);
    Store8(found + 9, 0);
    uint32_t result = Call(ctx, base, sub_820E20F8, tag, index, found);
    const uint32_t sizes = True(result) ? Load32(found + 4) : 0;
    if (True(result) && Load16(sizes + 2) != 0)
    {
        // The movement lies behind all the other pieces
        const uint32_t movement = uint32_t(Short(sizes + 6) + Byte(sizes + 1) + Byte(sizes)) + Load32(sizes + 12) + Load32(found);
        // The first event of kind 0 marks a frame
        int32_t mark = -1;
        for (int32_t i = 0; i < int32_t(Load32(animation + 44)); ++i)
            if (const uint32_t event = Load32(animation + 48) + uint32_t(i) * 4; Load16(event) == 0)
            {
                mark = Short(event + 2);
                break;
            }
        // Each frame has two, three or four numbers
        const int32_t kind = Byte(animation + 19);
        const uint32_t step = kind == 1 ? 8 : kind == 2 ? 12 : 16;
        if (kind == 2)
            result = uint32_t(number);
        if (kind == 3 || ((kind == 1 || kind == 2) && number < 2))
            for (int32_t i = 0; i < Short(animation + 16); ++i)
            {
                whole = Single(Real(movement + uint32_t(number) * 4 + uint32_t(i) * step) + whole);
                if (i == mark)
                    marked = whole;
            }
    }
    // Give back what was asked for
    if (wholeOut != 0)
        StoreFloat(wholeOut, whole);
    if (markedOut != 0)
        StoreFloat(markedOut, marked);
    return result;
})

// Puts together how an object takes part in a multiplayer game (which kinds of games it is there for, whose it is, when it comes back, how
// large the zone around it is): the values of its tag, changed by what the map says for this one object. Values that make no sense become 0.
//   In:  r3 where to put it; r5 the tag's values (multiplayer_object_block); r6 the map's (scenario_multiplayer_object_struct), or 0
//   Out: r3 the first one
// (name unconfirmed)
H3_REPLACE_INT(82351830, multiplayer_object_properties_build, {
    const uint32_t out = ctx.r3.u32, usual = ctx.r5.u32, changes = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // First the tag's: bits, type, shape of the zone, which way a teleporter lets through
    Store16(out, Load16(usual + 4));
    Store8(out + 2, Load8(usual + 2));
    Store8(out + 3, Load8(usual + 6));
    // Things that only a map can say begin with a value that means "nothing special"
    Store8(out + 4, 0);
    Store8(out + 5, 0);
    Store8(out + 6, Load8(usual + 3));
    Store8(out + 7, 0);
    const uint32_t modes = Load16(usual);  // one bit for each kind of game (Slayer, Oddball, ..); none = all ten
    Store16(out + 8, (modes & 0x3FF) == 0 ? 0x3FF : modes);
    Store8(out + 13, 0);
    // Team 8 = nobody's. No order of appearing, and no limits for how many
    Store16(out + 10, 8);
    Store8(out + 12, 0xFF);
    Store8(out + 14, 0xFF);
    Store8(out + 15, Load8(usual + 7));
    // Seconds until it comes back, and until it goes away when nobody uses it
    Store16(out + 16, Load16(usual + 8));
    Store16(out + 18, Load16(usual + 10));
    // The zone's width, length, height upwards and downwards, and how much players like to appear near it
    for (uint32_t i = 0; i < 20; i += 4)
        StoreFloat(out + 20 + i, Real(usual + 12 + i));
    StoreFloat(out + 40, Real(kZero));
    // How much they like it when a flag is away or at home, two places in its model, and what appears there
    StoreFloat(out + 44, Real(usual + 32));
    StoreFloat(out + 48, Real(usual + 36));
    Store32(out + 52, Load32(usual + 40));
    Store32(out + 56, Load32(usual + 44));
    Store32(out + 60, Load32(usual + 60));
    Store32(out + 64, Load32(usual + 64));
    if (changes != 0)
    {
        // Two bits about how it appears are always taken over
        const uint32_t bits = Load8(changes + 11);
        Store16(out, (bits & 1) != 0 ? Load16(out) | 0x40 : Load16(out) & ~0x40u);
        Store16(out, (bits & 2) != 0 ? Load16(out) | 0x80 : Load16(out) & ~0x80u);
        // The shape of the zone around it: 1 to 3, or the usual one
        const int32_t shape = Byte(changes + 17);
        if (shape > 0 && shape < 4)
            Store8(out + 3, uint32_t(shape));
        // Whose color it gets, which teleporters belong together, and whether it is only there on symmetric maps
        Store8(out + 4, Load8(changes + 16));
        Store8(out + 5, Load8(changes + 18));
        Store8(out + 7, Load32(changes));
        const uint32_t itsModes = Load16(changes + 4);
        if (itsModes != 0 && itsModes < 0x400)
            Store16(out + 8, itsModes);
        // Whose it is, in which order it appears, and at least and at most how many there are
        Store16(out + 10, Load16(changes + 6));
        Store8(out + 12, Load8(changes + 8));
        Store8(out + 13, Load8(changes + 9));
        Store8(out + 14, Load8(changes + 10));
        // Numbers count only when they are set
        if (Short(changes + 12) > 0)
            Store16(out + 16, Load16(changes + 12));
        if (Load16(changes + 14) != 0)
            Store16(out + 18, Load16(changes + 14));
        for (uint32_t i = 0; i < 16; i += 4)
            if (const double value = Real(changes + 32 + i); std::fabs(value) > Real(0x8203AA78))
                StoreFloat(out + 20 + i, value);
        // How much players like to appear there
        if (const double value = Real(changes + 48); std::fabs(value) > Real(kAlmostNothing))
            StoreFloat(out + 36, value);
    }
    // Two shaders to draw the zone with (one that can be seen through, one solid), and other ones for each shape if the tag has them
    Store32(out + 68, Load32(usual + 80));
    Store32(out + 72, Load32(usual + 96));
    const int32_t shape = Byte(out + 3);
    if (shape >= 1 && shape <= 3)
        for (uint32_t i = 0; i < 2; ++i)
            if (const uint32_t picture = Load32(usual + 80 + uint32_t(shape) * 32 + i * 16); picture != kNone)
                Store32(out + 68 + i * 4, picture);

    // What makes no sense becomes 0
    auto limit8 = [&](uint32_t at, uint32_t count) {
        if (Load8(out + at) >= count)
            Store8(out + at, 0);
    };
    if (Load16(out) >= 0x1000)
        Store16(out, 0);
    limit8(2, 24);
    limit8(3, 4);
    limit8(4, 3);
    limit8(5, 26);
    limit8(6, 32);
    limit8(7, 3);
    if (Load16(out + 8) >= 0x400)
        Store16(out + 8, 0);
    if (Load16(out + 10) >= 9)
        Store16(out + 10, 0);
    limit8(15, 2);
    return out;
})

// Notes who hurt an object and how much: so that the game knows later who gets the points, and when a character turned against
// its friends. An object remembers four attackers.
//   In:  r3 object; f1 how much; r5 kind of damage; r6 whether friends count; r7 the player who did it, or -1; r8 who was hurt;
//        r9 the attacker, or -1; r10 passed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823269B8, object_remember_attacker, {
    const uint32_t kind = ctx.r5.u32, friendsCount = ctx.r6.u32, player = ctx.r7.u32, hurt = ctx.r8.u32, attacker = ctx.r9.u32;
    const uint32_t passed = ctx.r10.u32, data = Data(ctx, ctx.r3.u32), clock = TlsSlot(ctx, kGameTime);
    const uint32_t now = Load32(clock + 12);
    const double damage = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // An attacker's entry: +0 when, +4 how much, +8 who, +12 which player; and one more byte for each at +988
    auto entry = [&](uint32_t i) { return data + 924 + i * 16; };
    // Is it known already? Then add it
    bool known = false;
    for (uint32_t i = 0; i < 4; ++i)
        if ((player != kNone && Load32(entry(i) + 12) == player) || (attacker != kNone && Load32(entry(i) + 8) == attacker))
        {
            const double sum = Single(damage + Real(entry(i) + 4));
            Store32(entry(i), now);
            StoreFloat(entry(i) + 4, sum);
            known = true;
            Store8(data + 988 + i, passed);
        }
    if (!known)
    {
        // An empty place, or else the oldest one; but never the one who did the most
        uint32_t place = kNone;
        for (uint32_t i = 0; i < 4 && place == kNone; ++i)
            if (Load32(entry(i)) == kNone)
                place = i;
        if (place == kNone)
        {
            uint32_t most = 0;
            for (uint32_t i = 1; i < 4; ++i)
                if (Real(entry(i) + 4) > Real(entry(most) + 4))
                    most = i;
            for (uint32_t i = 0; i < 4; ++i)
                if (i != most && (place == kNone || Load32(entry(i)) < Load32(entry(place))))
                    place = i;
        }
        Store32(entry(place) + 8, attacker);
        StoreFloat(entry(place) + 4, damage);
        Store32(entry(place) + 12, player);
        Store32(entry(place), now);
        Store8(data + 988 + place, passed);
    }

    // Did somebody hurt a friend?
    uint32_t result = data + 928;
    if ((friendsCount & 0xFF) == 0 || hurt == kNone)
        return result;
    result = Call(ctx, base, sub_8209C9F8, Load32(data + 376), hurt);
    if (!True(result))
        return result;
    // Who was it? The player's character, or the attacker if that is one
    const uint32_t objects = TlsSlot(ctx, h3::native::game::tls::kObjects);
    uint32_t unit = attacker, unitData = 0;
    if (const uint32_t entry = TableEntry(TlsSlot(ctx, kPlayers), player); entry != 0 && Load32(entry + 40) != kNone)
    {
        unit = Load32(entry + 40);
        unitData = Data(ctx, unit);
    }
    if (unitData == 0)
    {
        unit = attacker;
        if (const uint32_t entry = TableEntry(objects, attacker); entry != 0 && (ShiftBit(Load8(entry + 3)) & 0x1003) != 0)
            unitData = Load32(entry + 12);
    }
    if (unitData == 0)
        return result;
    // In a vehicle, its driver or its gunner (kind 9) is meant
    if (const uint32_t rider = Load32(unitData + (int16_t(kind) == 9 ? 664 : 668)); rider != kNone)
    {
        unit = rider;
        unitData = Data(ctx, rider);
    }
    if ((Load32(unitData + 276) >> 2 & 1) != 0)
        return result;
    // Count how often within a short time (+918 how often, +920 the last time)
    const uint32_t last = Load32(unitData + 920);
    bool longAgo = true;
    if (last != kNone)
    {
        const double seconds = Single(Single(double(int32_t(Load32(clock + 12) - last))) * Real(clock + 8));
        longAgo = seconds > Real(0x8202A1A4);
    }
    if (longAgo)
        Store16(unitData + 918, 0);
    Store32(unitData + 920, Load32(clock + 12));
    const uint32_t often = (Load16(unitData + 918) + 1) & 0xFFFF;
    Store16(unitData + 918, often);
    // Too often: begin again. A player may do it more often
    if (Load8(TlsSlot(ctx, 112) + 1) != 0)
        if (int16_t(often) >= (Load32(Data(ctx, unit) + 380) != kNone ? 5 : 3))
            Store16(unitData + 918, 0);
    return result;
})

// Finds all clusters (rooms) of the level that can be seen or reached from a point, through the openings between them.
//   In:  r3 the cluster to begin at: part of the level in the upper byte, 255 there = none; r4 the point; r6 how many fit into
//        the list; r7 the list; r8 where to put how many there are, or 0
//   Out: r3 how many are in the list
// (name unconfirmed)
H3_REPLACE_INT(820A1150, clusters_find_connected, {
    const uint32_t start = ctx.r3.u32, point = ctx.r4.u32, list = ctx.r7.u32, countOut = ctx.r8.u32;
    const int32_t space = int32_t(ctx.r6.u32);
    int32_t count = 0;
    ppc::FlushModeOff flushModeOff(ctx);
    if ((start >> 8 & 0xFF) != 0xFF)  // the high byte tells which part of the level; 0xFF = none
    {
        // +16 how many a cluster is connected with and +20 those; +96 how many still to look at and +100 those
        GuestFrame frame(ctx, base, 8448);
        const uint32_t near = frame.Address(16), waiting = frame.Address(96);
        const uint32_t table = Load32(0x8274B794);
        // The ones that belong together with the first cluster, itself included
        Store32(near, 0);
        Call(ctx, base, sub_8209C078, table, start, 1u, near);
        const int32_t first = int32_t(Load32(near));
        if (ctx.f1.f64 > Real(kZero))
        {
            // Each thread has a page of marks, one number for each cluster: when it is the page's own number, the cluster was found
            // in this search already. So a new search only needs a new number, and doesn't have to clear the page
            const uint32_t thread = TlsSlot(ctx, 116), marks = 0x82A18D30 + (thread - 1) * 50196;
            Store32(marks + 4, Load32(marks + 4) + 1);
            Store8(marks + 1, 1);
            auto mark = [&](uint32_t cluster) {
                return marks + (uint32_t(int32_t(int8_t(cluster >> 8)) * 256) + (cluster & 0xFF) + 2) * 4;
            };
            uint32_t left = 0;
            auto add = [&](uint32_t cluster) {
                Store32(mark(cluster), Load32(marks + 4));
                Store16(waiting + 4 + left * 2, cluster);
                ++left;
            };
            // Begin with those
            for (int32_t i = 0; i < first; ++i)
                add(Load16(near + 4 + uint32_t(i) * 2));
            int32_t loadedPart = -1;
            uint32_t tag = 0, planes = 0;
            while (left != 0)
            {
                // Take the last one
                --left;
                const uint32_t cluster = Load16(waiting + 4 + left * 2);
                const int32_t part = int8_t(cluster >> 8);
                if (part != loadedPart)
                {
                    // Where are the planes of this part of the level? In the tag, or in memory that is loaded when it is needed
                    loadedPart = part;
                    tag = TagData(Load32(Load32(Load32(kGlobalLevel) + 24) + uint32_t(part) * 108 + 12));
                    if (Load32(tag + 900) != 0)
                    {
                        const uint32_t pool = Load32(0x8274B8A0) + 0x2AD00;
                        const uint32_t threads = Load32((pool != 0 ? pool + 800 : 0) + 84);
                        planes = Load32(Load32(Load32(Load32(threads + thread * 4) + 12) + ((Load32(tag + 892) << 2) & 0x3FFFC)) + 4);
                    }
                    else
                        planes = Load32(Load32(tag + 884) + 4);
                }
                const uint32_t number = cluster & 0xFF, data = Load32(tag + 184) + number * 220;
                // Without room it isn't in the list any more, but it still counts: the caller sees that there were too many
                if (count < space)
                    Store16(list + uint32_t(count) * 2, cluster);
                ++count;
                // Those that it is connected with in another part of the level
                if (int32_t(Load32(data + 160)) > 0)
                {
                    Store32(near, 0);
                    if (True(Call(ctx, base, sub_8209C078, table, cluster, 0u, near)))
                        for (int32_t i = 0, all = int32_t(Load32(near)); i < all; ++i)
                            if (const uint32_t other = Load16(near + 4 + uint32_t(i) * 2); Load32(mark(other)) != Load32(marks + 4))
                                add(other);
                }
                // Those behind its openings, if the point lies on the right side of the opening
                for (uint32_t i = 0; int32_t(i) < int32_t(Load32(data + 60)); ++i)
                {
                    const uint32_t opening = Load32(tag + 112) + uint32_t(Short(Load32(data + 64) + i * 2)) * 40;
                    const uint32_t behind = Short(opening) == int32_t(number) ? Load16(opening + 2) : Load16(opening);
                    const uint32_t other = (cluster & 0xFF00) | (behind & 0xFF);
                    if (Load32(mark(other)) != Load32(marks + 4) && True(Call(ctx, base, sub_82229758, opening, planes, point)))
                        add(other);
                }
            }
            Store8(marks + 1, 0);
        }
        else
            // The level has a ready list
            for (; count < first && count < space; ++count)
            {
                Store8(list + uint32_t(count) * 2, Load8(near + 4 + uint32_t(count) * 2));
                Store8(list + uint32_t(count) * 2 + 1, Load8(near + 5 + uint32_t(count) * 2));
            }
    }
    if (countOut != 0)
        Store32(countOut, uint32_t(count));
    return uint32_t(count > space ? space : count);
})

// Something touches one, two or three surfaces at once. In which direction is it pushed, or can it slide?
//   In:  r4 the contact: +88 which level; r5 a turn to use for the directions, or 0; r7 in which direction it moves; r8 the
//        surfaces, a pair of numbers each; r9 how many; r10 where to put the direction
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8210D248, contact_get_slide_direction, {
    const uint32_t contact = ctx.r4.u32, turn = ctx.r5.u32, moves = ctx.r7.u32, pairs = ctx.r8.u32, out = ctx.r10.u32;
    const int32_t count = int32_t(ctx.r9.u32);
    const uint32_t level = Load32(Load32(0x828C425C) + 68) + (Load32(contact + 88) & 0xFFFF) * 144;
    ppc::FlushModeOff flushModeOff(ctx);
    // A surface: 68 bytes, +20 the object it belongs to, +36 the direction in which it faces
    auto surface = [&](int32_t i) {
        const uint32_t pair = pairs + uint32_t(i) * 4;
        return Load32(Load32(level + 32) + uint32_t(Short(pair)) * 72) + uint32_t(Short(pair + 2)) * 68;
    };
    GuestFrame frame(ctx, base, 160);
    const uint32_t sum = frame.Address(0), direction = frame.Address(32);
    // Which surface faces up the most? One that is steep enough doesn't count
    double most = Real(kZero);
    int32_t best = -1;
    const bool withoutBodies = count > 0 && (Load32(Load32(contact)) >> 7 & 1) != 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(surface(i) + 20);
        if (withoutBodies && object != kNone && (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1) != 0)
            continue;
        Copy(direction, surface(i) + 36, 12);
        if (turn != 0)
            Call(ctx, base, sub_821ECF88, turn, direction, direction);
        const double up = Real(direction + 8);
        if (most > up && up > Real(0x820008FC))
        {
            most = up;
            best = i;
        }
    }
    // Usually straight up
    constexpr uint32_t kUp = 0x8203AAE4;
    Copy(out, kUp, 12);
    if (count == 1)
        Copy(out, surface(0) + 36, 12);
    else if (count == 2)
    {
        // Two surfaces: along the edge between them, and away from the best one
        const Vector a = LoadVector(surface(0) + 36), b = LoadVector(surface(1) + 36);
        if (best != -1)
        {
            // The direction that stands on two others. The order says which product is rounded first
            const double ex = Single(b.z * a.y - Single(a.z * b.y)), ey = Single(a.z * b.x - Single(b.z * a.x));
            const double ez = Single(a.x * b.y - Single(b.x * a.y));
            const Vector v = LoadVector(surface(best) + 36);
            if (best == 0)
                StoreVector(out, {Single(v.z * ey - Single(v.y * ez)), Single(ez * v.x - Single(v.z * ex)),
                                     Single(v.y * ex - Single(ey * v.x))});
            else
                StoreVector(out, {Single(v.y * ez - Single(v.z * ey)), Single(v.z * ex - Single(ez * v.x)),
                                     Single(ey * v.x - Single(v.y * ex))});
        }
        else
        {
            // Between both, or the first one if the thing moves less against that
            StoreVector(sum, {Single(a.x + b.x), Single(a.y + b.y), Single(b.z + a.z)});
            Call(ctx, base, sub_8209B308, sum);
            const Vector d = LoadVector(moves), s = LoadVector(sum);
            const double alongFirst = Single(d.y * a.y + Single(d.z * a.z + Single(d.x * a.x)));
            const double alongSum = Single(d.x * s.x + Single(d.y * s.y + Single(d.z * s.z)));
            Copy(out, alongFirst < alongSum ? surface(0) + 36 : sum, 12);
        }
    }
    else if (count == 3 && best != -1)
    {
        // Three: up along the best one
        const Vector v = LoadVector(surface(best) + 36);
        const double down = -v.z;
        StoreVector(out, {Single(v.x * down), Single(v.y * down), Single(down * v.z + Real(kOne))});
    }
    return Call(ctx, base, sub_820D93F8, out, kUp);
})

// Decides whether a character walks forwards, backwards or sideways, as seen from where it aims, and how its body should be turned for that.
//   In:  r3 the character; r4 the way it walks; r5 where it aims; r6 where its body points, for when the others have no direction; r7 whether
//        up and down count; r8 where to put how the body should be turned, or 0; r9 the result (0 forwards, 1 backwards, 2 and 3 sideways);
//        it is read too, so that small changes don't switch it to and fro
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8236D600, biped_choose_walk_side, {
    const uint32_t way = ctx.r4.u32, aims = ctx.r5.u32, spare = ctx.r6.u32, bodyTo = ctx.r8.u32, sideOut = ctx.r9.u32;
    const bool upCounts = (ctx.r7.u32 & 0xFF) != 0;
    const uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Two limits, worked out only once: the cosines of 40 and of 50 degrees
    constexpr uint32_t kDone = 0x831DB04C, kSideLimit = 0x831DB048, kFrontLimit = 0x831DB044;
    auto workOut = [&](uint32_t bit, uint32_t limit, uint32_t angle) {
        if ((Load32(kDone) & bit) == 0)
        {
            Store32(kDone, Load32(kDone) | bit);
            ctx.f1.f64 = ppc::LoadDouble(angle);
            result = Call(ctx, base, sub_82081428, result);
            StoreFloat(limit, Single(ctx.f1.f64));
        }
        return Real(limit);
    };
    const double sideLimit = workOut(1, kSideLimit, 0x82058928), frontLimit = workOut(2, kFrontLimit, 0x82058920);

    // Four directions one after the other: front, back, left, right
    GuestFrame frame(ctx, base, 176);
    const uint32_t front = frame.Address(0), back = frame.Address(12), left = frame.Address(24), right = frame.Address(36);
    const double zero = Real(kZero);
    bool walks = true;
    auto normalize = [&](uint32_t vector) {
        result = Call(ctx, base, sub_8209B308, vector);
        return ctx.f1.f64;
    };
    // Front is where it walks
    Copy(front, way, 12);
    if (!upCounts)
        StoreFloat(front + 8, zero);
    // No direction at all: it stands still
    if (normalize(front) == zero)
    {
        walks = false;
        Copy(front, spare, 12);
    }
    // Now left. If up and down don't count, it is front turned by a quarter
    const Vector up = LoadVector(data + 108);
    if (!upCounts)
        StoreVector(left, {-Real(front + 4), Real(front), zero});
    else if (Load32(data + 380) != kNone)
    {
        // A player stands upright, so "up" is simply {0, 0, 1}, which leaves only little of the products
        const Vector f = LoadVector(front);
        const double z0 = Single(f.z * zero), x0 = Single(f.x * zero);
        StoreVector(left, {Single(z0 - f.y), Single(f.x - z0), Single(f.y * zero - x0)});
        normalize(left);
    }
    else
    {
        // Left stands on up and front; and then front on both, so that all three are at right angles
        const Vector f = LoadVector(front);
        StoreVector(left, {Single(up.y * f.z - Single(up.z * f.y)), Single(up.z * f.x - Single(up.x * f.z)),
                              Single(up.x * f.y - Single(up.y * f.x))});
        normalize(left);
        const Vector l = LoadVector(left);
        StoreVector(front, {Single(up.z * l.y - Single(up.y * l.z)), Single(up.x * l.z - Single(up.z * l.x)),
                               Single(up.y * l.x - Single(up.x * l.y))});
        normalize(front);
    }

    if (!walks)
    {
        // It stands still: as if it walked forwards, with the body pointing where it aims
        Store16(sideOut, 0);
        if (bodyTo == 0)
            return result;
        Copy(bodyTo, aims, 12);
        if (upCounts)
            return result;
        StoreFloat(bodyTo + 8, zero);
        if (normalize(bodyTo) == zero)
            Copy(bodyTo, spare, 12);
        return result;
    }
    const int32_t before = Short(sideOut);
    const Vector f = LoadVector(front), l = LoadVector(left), p = LoadVector(aims);
    StoreVector(back, Negated(f));
    StoreVector(right, Negated(l));
    // How much of the way it aims goes along the walk, to the left of it, and up?
    double toFront, toLeft, toUp;
    if (upCounts)
    {
        toFront = Single(p.y * f.y + Single(p.x * f.x + Single(p.z * f.z)));
        toLeft = Single(p.y * l.y + Single(p.z * l.z + Single(p.x * l.x)));
        toUp = Single(p.x * up.x + Single(up.z * p.z + Single(up.y * p.y)));
    }
    else
    {
        toFront = Single(p.y * f.y + Single(p.x * f.x));
        toLeft = Single(p.y * l.y + Single(p.x * l.x));
        toUp = Single(Single(p.y + p.x) * zero + p.z);
    }
    // At 45 degrees it could be either. To change needs five degrees more than that, so that it doesn't switch all the time
    const bool wasFrontOrBack = before == 0 || before == 1;
    const double limit = wasFrontOrBack ? frontLimit : sideLimit;
    uint32_t side;
    // Neither along the walk nor up or down enough: sideways. Otherwise the sign tells front from back
    if (!(std::fabs(toFront) > limit) && !(std::fabs(toUp) > Real(0x820265BC)))
        side = toLeft < zero ? 3 : 2;
    else
        side = toFront < zero ? 1 : 0;
    Store16(sideOut, side);
    // The body points to that one of the four directions
    if (bodyTo != 0)
        Copy(bodyTo, front + side * 12, 12);
    return result;
})

// Does a ball touch a surface of the level's geometry? Adds the corners, the edges and the surface itself that it touches to three
// lists.
//   In:  r3 the test: +4 the geometry, +8 and +12 which parts are switched off, +16 the ball's middle, +20 its radius, +24 the
//        lists (corners at +4104, edges at +2052, surfaces at +0), +544 from which side to look at the surface, +548 the middle
//        seen from there; r4 the surface; r5 a value to keep with everything that is found
//   Out: r3 a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B2A88, sphere_test_surface, {
    const uint32_t test = ctx.r3.u32, surfaceIndex = ctx.r4.u32, value = ctx.r5.u32;
    const uint32_t geometry = Load32(test + 4), surface = Load32(geometry + 64) + surfaceIndex * 12;
    ppc::FlushModeOff flushModeOff(ctx);
    // Bit 3: it can break, like glass. Is it broken already?
    if ((Load8(surface + 10) & 8) != 0)
    {
        const int32_t group = Short(surface + 8);
        const uint32_t broken = Load32(test + 12);
        if (group >= 0 && group < Short(test + 8) && broken != 0)
        {
            const int32_t piece = Short(surface + 6);
            if ((Load32(broken + uint32_t(group * 14 + (piece >> 5) + 2) * 4) & ShiftBit(uint32_t(piece) & 31)) != 0)
                return test;
        }
    }
    // An edge: +0 its two corners, +4 the next edge of each of its two surfaces, +8 those surfaces. So the edges around a surface
    // are a ring
    const uint32_t edges = Load32(geometry + 76), corners = Load32(geometry + 88), lists = Load32(test + 24);
    const uint32_t middle = Load32(test + 16);
    auto edgeAt = [&](uint32_t edge) { return edges + edge * 12; };
    // On which side of the edge is our surface? 0 or 1
    auto sideOf = [&](uint32_t edge) { return uint32_t(Short(edgeAt(edge) + 10) == int32_t(surfaceIndex)); };
    auto corner = [&](uint32_t edge, uint32_t end) { return corners + Load16(edgeAt(edge) + end * 2) * 16; };
    auto next = [&](uint32_t edge) { return uint32_t(Load16(edgeAt(edge) + 4 + sideOf(edge) * 2)); };
    const double radius = Real(test + 20), radiusSquared = Single(radius * radius);
    const uint32_t first = Load16(surface + 2);
    bool found = false;
    // The corners inside the ball
    uint32_t edge = first;
    do
    {
        const uint32_t point = corner(edge, sideOf(edge));
        const double x = Single(Real(middle) - Real(point)), y = Single(Real(middle + 4) - Real(point + 4));
        const double z = Single(Real(middle + 8) - Real(point + 8));
        if (!(Single(y * y + Single(z * z + Single(x * x))) > radiusSquared))
        {
            AddOnce(lists + 4104, Load16(edgeAt(edge) + sideOf(edge) * 2), value);
            found = true;
        }
        edge = next(edge);
    } while (edge != first);
    // The edges that go through the ball
    uint32_t leftover = 0;
    GuestFrame frame(ctx, base, 112);
    const uint32_t along = frame.Address(0);
    do
    {
        const uint32_t from = corner(edge, sideOf(edge)), to = corner(edge, 1 - sideOf(edge));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(along + i, Single(Real(to + i) - Real(from + i)));
        ctx.f1.f64 = radius;
        leftover = Call(ctx, base, sub_8209F098, from, along, middle);
        if (True(leftover))
        {
            const bool empty = int32_t(Load32(lists + 2052)) <= 0;
            const uint32_t searched = AddOnce(lists + 2052, edge, value);
            if (!empty)
                leftover = searched;
            found = true;
        }
        edge = next(edge);
    } while (edge != first);
    if (!found)
    {
        // Neither: is the middle inside the surface? Leave out one direction, so that everything is flat, and see on which side
        // of each edge it is
        leftover = Load8(test + 546);
        const uint32_t view = 0x8203AB30 + (uint32_t(Short(test + 544)) * 2 + leftover) * 6;
        const uint32_t u = uint32_t(Short(view)) * 4, v = uint32_t(Short(view + 2)) * 4;
        const double mu = Real(test + 548), mv = Real(test + 552), zero = Real(kZero);
        do
        {
            const uint32_t from = corner(edge, sideOf(edge)), to = corner(edge, 1 - sideOf(edge));
            const double fv = Single(Real(from + v) - mv), tu = Single(Real(to + u) - mu);
            const double fu = Single(Real(from + u) - mu), tv = Single(Real(to + v) - mv);
            if (Single(tv * fu - Single(fv * tu)) < zero)
                return leftover;
            edge = next(edge);
        } while (edge != first);
    }
    // It touches the surface itself
    AddOnce(lists, surfaceIndex, value);
    return leftover;
})

// Starts to play one track of a source of sound: finds a free place, chooses which recording to play, and puts it behind the
// one that the track plays already.
//   In:  r3 the source; r4 the sound's tag; r5 a variant that is wanted, or -1; r6 which track; r7 at what point the source is (0
//        begin, 1 in the middle, 2 end); r8 the seed for random numbers
//   Out: r3 the new sound, or -1
// (name unconfirmed)
H3_REPLACE_INT(821F86F8, sound_source_play_track, {
    const uint32_t handle = ctx.r3.u32, tag = ctx.r4.u32, wantedVariant = ctx.r5.u32, trackIndex = ctx.r6.u32, stage = ctx.r7.u32;
    const uint32_t seed = ctx.r8.u32, track = uint32_t(int32_t(int16_t(trackIndex)));
    const uint32_t source = Element(Load32(kSoundSources), handle, 292), listenerData = source + 16;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t looping = TagData(Load32(source + 4)), trackData = Load32(looping + 44) + track * 144;
    // Only sounds that the console's own decoder can play
    if (!True(Call(ctx, base, sub_82129A18, tag)))
        return kNone;
    // Is a listener near enough? Bit 3: the source itself says how far it can be heard
    const uint32_t sound = TagData(tag);
    double farthest;
    if ((Load16(listenerData) >> 3 & 1) != 0)
        farthest = Real(listenerData + 64);
    else
    {
        Call(ctx, base, sub_820F8B88, tag);
        farthest = ctx.f1.f64;
    }
    ctx.f2.f64 = farthest;
    Call(ctx, base, sub_820F8C08, tag);
    ctx.f2.f64 = farthest;
    ctx.r6.u64 = 0;
    const uint32_t listener = Call(ctx, base, sub_820F8C88, listenerData);
    // Nobody hears it: don't begin
    if (listener == kNone)
        return kNone;
    // A free place, if there is one
    const uint32_t slot = Call(ctx, base, sub_820AAE70, Load32(kPlayedSounds));
    if (slot == kNone)
        return kNone;

    // Fill the new sound's place
    const uint32_t played = Element(Load32(kPlayedSounds), slot, 192), cache = Load32(kSoundCache);
    const uint32_t kind = Load32(cache + 16) + uint32_t(Short(sound + 12)) * 68, state = source + track * 36;
    Store16(played + 176, 0xFFFF);
    Store8(played + 169, listener);
    Store16(played + 4, 0);
    // A little higher or lower by chance. (Both limits are the same here, so nothing changes; but the seed goes on)
    const double pitch = Single(double(Short(kind + 36))), chance = NextRandomUnit(seed);
    StoreFloat(played + 152, Single(chance * Single(pitch - pitch) + pitch));
    // How loud its track is, whose sound it is, and the seed that it began with
    Store32(played + 156, Load32(trackData + 8));
    Store32(played + 16, handle);
    Store32(played + 160, Load32(seed));
    // Where it comes from: the same place as the source
    Call(ctx, base, sub_8258E090, played + 24, listenerData, 76u);
    Store8(played + 2, stage);
    Store16(played + 6, Load16(source + 2));
    Store32(played + 20, 0x820360F4);
    Store32(played + 188, 0);
    Store32(played + 184, 0);
    Store8(played + 170, 0xFF);
    Store32(played + 148, Load32(Load32(kSoundState) + 168));
    Store8(played + 171, 0xFF);
    Store32(played + 172, kNone);
    Store32(played + 8, Load32(source + 12));
    // What it has from its track: +0 a group of sounds that count as one, +4 which track, +5 bits, +8 and +12 more of the track's
    // state, +16 the sound before it and +20 the one behind it (itself = none)
    const uint32_t link = played + 100;
    Store8(link + 4, trackIndex);
    Store8(link + 5, 0);
    Store32(link + 8, Load32(state + 156));
    Store32(link + 16, slot);
    Store32(link + 20, slot);
    Store32(link + 12, Load32(state + 152));
    if (Load8(played + 2) == 2 && (Load16(sound) & 0x800) != 0)
        Store8(link + 5, 1);
    if ((ShiftBit(uint32_t(Byte(played + 2))) & 0x1E) != 0 && (Load32(looping) & 0x20) != 0)
    {
        // Count one more in the group. The lowest two bits are something else
        const uint32_t group = Load32(source + 96);
        const uint32_t entry = group == kNone ? Load32(0x828C29B8) : Element(Load32(0x827E364C), group, 28);
        if (Load32(entry + 4) != kNone)
            Store8(entry + 3, Load8(entry + 3) + 4);
        Store8(link + 6, 0xFF);
        Store32(link, Load32(source + 96));
    }
    else
        Store32(link, kNone);

    // Which variant? The one that is wanted, or one that fits to how high the sound is
    uint32_t chosen = wantedVariant;
    if (wantedVariant == kNone)
    {
        const uint32_t range = Load32(cache + 28) + uint32_t(Short(sound + 14)) * 20;
        const double low = Single(double(Short(range + 8))), high = Single(double(Short(range + 10)));
        const double at = Single(Single(high - low) * Real(state + 164) + low);
        ctx.f1.f64 = Single(at + Real(played + 152));
        ctx.r5.u64 = kNone;  // the 3rd place: the number before takes the 2nd
        chosen = Call(ctx, base, sub_820FA068, sound);
    }
    const uint32_t variant = uint32_t(int32_t(int16_t(chosen)));
    // And which recording of it, not the same as the last time
    GuestFrame frame(ctx, base, 176);
    const uint32_t memory = frame.Address(0);
    const uint32_t atEnd = int16_t(stage) == 2;
    Store32(memory, Call(ctx, base, sub_821F9590, sound, looping, source, track, variant, atEnd));
    const uint32_t last = Call(ctx, base, sub_821F96C8, sound, looping, variant);
    const uint32_t recording =
        Call(ctx, base, sub_820FA4F8, sound, variant, uint32_t(int32_t(int16_t(last))), memory, seed, 0u, 0u);
    // Note which one it was, prepare the place for it, and ask for its data
    Call(ctx, base, sub_821F9618, sound, looping, source, track, variant, recording, Load32(memory));
    Call(ctx, base, sub_820FA7E8, slot, tag, variant, recording, 0u);
    Call(ctx, base, sub_820FA928, played, 0u);

    // Put it into the ring of the track's sounds, behind the one that plays already
    const uint32_t before = Load32(Element(Load32(kSoundSources), handle, 292) + track * 36 + 148);
    if (before != kNone)
    {
        const uint32_t beforeLink = Element(Load32(kPlayedSounds), before, 192) + 100;
        const uint32_t myLink = Element(Load32(kPlayedSounds), slot, 192) + 100;
        Store32(myLink + 16, Load32(beforeLink + 16));
        Store32(myLink + 20, before);
        Store32(beforeLink + 16, slot);
        Store32(Element(Load32(kPlayedSounds), Load32(myLink + 16), 192) + 120, slot);
    }
    // One more that plays
    Store8(source + 93, Load8(source + 93) + 1);
    return slot;
})

// Notes which registers of the graphics chip a pass of a shader uses, so that only those are saved and set.
//   In:  r4 state: +12 bits; r5 +44 the shader that is used now; r6 which pass; r7, r8 two sets of registers (for corners and for
//        pixels); r9 one bit for each picture that it reads
//   Out: r3 a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824574C0, shader_note_used_registers, {
    const uint32_t state = ctx.r4.u32, shader = Load32(ctx.r5.u32 + 44), pass = ctx.r6.u32, cornerSet = ctx.r7.u32;
    const uint32_t pixelSet = ctx.r8.u32, pictures = ctx.r9.u32, tag = TagData(Load32(shader + 12)), bitsAt = state + 12;
    constexpr uint32_t kUsesNumbers = 0x200000, kUsesPictures = 0x400000;
    // Lists are packed into 16 bits: how many in the upper 6, the first one in the lower 10
    auto each = [](uint32_t packedAt, auto step) {
        for (uint32_t i = 0; i < uint32_t(Load16(packedAt) >> 10); ++i)
            step((Load16(packedAt) & 0x3FF) + i);
    };
    // What the shader's tag says about the pass. A parameter: +0 register, +2 what it is, +3 bits
    const uint32_t passData = Load32(tag + 52) + (Load16(Load32(tag + 40) + pass * 2) & 0x3FF) * 28;
    const uint32_t parameters = Load32(tag + 64);
    auto kindOf = [&](uint32_t i) { return Load32(0x82025088 + Load8(parameters + i * 4 + 2) * 20); };
    auto useBits = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) | bits); };
    auto noteNumbers = [&](uint32_t packedAt, uint32_t set) {
        each(packedAt, [&](uint32_t i) {
            if (kindOf(i) > 1)
                return;
            useBits(kUsesNumbers);
            MarkRegister(set, Load16(parameters + i * 4));
        });
    };
    // Numbers that the two small programs of this pass (for corners and for pixels) read
    noteNumbers(passData + 20, cornerSet);
    noteNumbers(passData + 16, pixelSet);
    uint32_t leftover = Load16(passData + 16) >> 10;
    each(passData + 14, [&](uint32_t i) {
        if (kindOf(i) == 0)
            useBits(kUsesNumbers);
    });
    // The pictures: 24 bytes each, +20 whether there is one
    each(passData, [&](uint32_t i) {
        const uint32_t parameter = parameters + i * 4;
        uint32_t place = Load16(parameter) + ((Load8(parameter + 3) & 1) != 0 ? 20 : 0);
        leftover = place;
        if (Load8(Load32(shader + 20) + Load8(parameter + 2) * 24 + 20) == 0)
            return;
        leftover = ShiftBit(place);
        Store32(pictures, Load32(pictures) | leftover);
        if ((Load32(bitsAt) & 0x03800000) == 0)
        {
            useBits(kUsesPictures);
            Store32(0x8313CEBC, Load32(0x8313CEBC) + 1);  // counts how often that happens
        }
    });
    // What the material adds, if that is switched on
    if (Load8(0x828C46EB) != 0 && int32_t(pass) < int32_t(Load32(shader + 56)))
    {
        const uint32_t added = Load32(shader + 72) + (Load16(Load32(shader + 60) + pass * 2) & 0x3FF) * 6;
        const uint32_t registers = Load32(shader + 84);
        leftover = added;
        for (uint32_t which = 0; which < 2; ++which)
            each(added + (which == 0 ? 4 : 2), [&](uint32_t i) {
                useBits(kUsesNumbers);
                MarkRegister(which == 0 ? cornerSet : pixelSet, Load16(registers + i * 4));
            });
        each(added, [&](uint32_t i) {
            useBits(kUsesNumbers);
            Store32(pictures, Load32(pictures) | ShiftBit(Load16(registers + i * 4)));
        });
    }
    // Some registers are always used
    constexpr uint32_t kAlways = 0x830F5D70;
    h3::GuestRef<uint64_t>(cornerSet) = ppc::Load64(cornerSet) | ppc::Load64(kAlways + (pass == 1 ? 0x47040 : 0x47068));
    h3::GuestRef<uint64_t>(pixelSet) = ppc::Load64(pixelSet) | ppc::Load64(kAlways + 0x47090);
    return leftover;
})
