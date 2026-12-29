// Several functions, some of which choose something at random: where a character appears, or how an object looks.
//
// Random numbers are made from the last one by a multiplication and an addition; the upper half is used. So the same
// beginning gives the same game, which is how films work.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(8209C4F0, hashed_lookup_first);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(82131C80, game_globals_get_color);
H3_GAME_FUNCTION(8220E208, object_tree_gather);
H3_GAME_FUNCTION(82302FC0, bits_set_first);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    // Is this bit set in a row of bits?
    bool IsBitSet(uint32_t row, uint32_t bit)
    {
        return (Load32(row + bit / 32 * 4) & objects::ShiftBit(bit % 32)) != 0;
    }

    // The next of the game's random numbers, from 0 to 65535: each is worked out from the one before
    uint32_t NextRandomNumber(const PPCContext& ctx)
    {
        const uint32_t seed = TlsSlot(ctx, tls::kRandomState), next = Load32(seed) * 1664525u + 1013904223u;
        Store32(seed, next);
        return next >> 16;
    }
}

// Picks the place where the next character of a squad appears. The places with the highest seat number come first; among several with the same
// number it is chance. When all places had their turn, they begin anew.
//   In:  r3 which squad of the level (2 bytes); r4 which group of its places; r5 one bit for each place that hasn't had its turn yet; r6 one
//          bit for each place that can't be used
//   Out: r3 = which place, or NONE. Its bit in r5 is off now
// (name unconfirmed)
H3_REPLACE_INT(8254D410, squad_starting_place_pick, {
    const uint32_t squad = ctx.r3.u32, group = ctx.r4.u32, left = ctx.r5.u32, closed = ctx.r6.u32;
    constexpr uint32_t kSquadBytes = 64, kGroupBytes = 96, kPlaceBytes = 136, kComesFirst = 4;
    GuestFrame frame(ctx, base, 80);
    // {.., +84 how many places, +88 the places {.., +36 bits, +50 (2 bytes) seat}}
    const uint32_t squadAt = Load32(Load32(kScenario) + 912) + (squad & 0xFFFF) * kSquadBytes;
    const uint32_t places = Load32(squadAt + 52) + Signed16(group) * kGroupBytes, count = Load32(places + 84);
    const auto Rank = [&](uint32_t i) {
        const uint32_t place = Load32(places + 88) + i * kPlaceBytes;
        return int32_t(int16_t(Short(place + 50) + ((Load32(place + 36) & kComesFirst) != 0 ? 100 : 0)));
    };
    uint32_t closedCount, leftCount, equals;
    int32_t best;
    for (;;)
    {
        // The highest rank, and how many places have it
        closedCount = leftCount = equals = 0;
        best = -1;
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            if (IsBitSet(closed, i))
            {
                ++closedCount;
                continue;
            }
            if (!IsBitSet(left, i))
                continue;
            ++leftCount;
            const int32_t rank = Rank(i);
            if (rank > best)
                equals = 0;
            if (rank >= best)
            {
                best = rank;
                ++equals;
            }
        }
        // No place can be used at all
        if (closedCount == count)
            return kNone;
        if (leftCount != 0 || int32_t(count) <= 0)
            break;
        // All had their turn: begin anew
        Call(ctx, base, bits_set_first, left, count);
    }
    if (equals == 0)
        return kNone;
    // One of the equal ones by chance
    uint32_t skip = equals > 1 ? NextRandomNumber(ctx) * equals >> 16 : 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        if (!IsBitSet(left, i) || IsBitSet(closed, i) || Rank(i) != best || skip-- != 0)
            continue;
        const uint32_t word = left + i / 32 * 4;
        Store32(word, Load32(word) & ~objects::ShiftBit(i % 32));
        return i;
    }
    return kNone;
})

// Puts the looks that a part of an object can have on a list: the one that is asked for, or one by chance.
//   In:  r3 the parts {.., +8 how many, +12 the parts, 36 bytes each {.., +4 (byte) its own look, +8 weight, +12 how many looks, +16 the looks,
//          32 bytes each}}; r4 which part, or NONE for all; r5 (2 bytes) and r6 (byte) which look is wanted, 0 and 0 the part's own; r7 1 by chance;
//          r8 where the number of entries stands; r10 the list, 28 bytes for each entry
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822638D0, object_looks_list_add, {
    const uint32_t parts = ctx.r3.u32, only = ctx.r4.u32, state = ctx.r5.u32, isRandom = ctx.r7.u32, countAt = ctx.r8.u32, list = ctx.r10.u32;
    constexpr uint32_t kPartBytes = 36, kLookBytes = 32, kEntryBytes = 28, kMost = 32;
    uint32_t flags = ctx.r6.u32, count = Load32(countAt);
    for (;;)
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(parts + 8)); ++i)
        {
            if (only != kNone && only != i)
                continue;
            const uint32_t part = Load32(parts + 12) + i * kPartBytes, looks = Load32(part + 12);
            // {.., +4 (byte) look, +5 (byte) flags, +6 (2 bytes) state, .., +20, +24, +28 how likely it is}
            const auto LookAt = [&](uint32_t j) { return Load32(part + 16) + j * kLookBytes; };
            uint32_t look = 0;
            bool isUsed = true;
            if (True(isRandom) && int32_t(looks) > 0)
            {
                // All looks together have the probability 1. Add them up until they are more than a number from 0 to 1
                const uint32_t random = NextRandomNumber(ctx);
                Store64(ctx.r1.u32 - 144, random);  // the original converts it there
                const double goal = Single(ToReal(random) * Real(kRandomToUnit));
                double sum = Real(kZero);
                for (uint32_t j = 0; j < looks && look == 0; ++j)
                {
                    sum = Single(Real(LookAt(j) + 28) + sum);
                    if (sum > goal)
                        look = LookAt(j);
                }
            }
            else if (state != 0 || flags != 0)
            {
                for (uint32_t j = 0; int32_t(j) < int32_t(looks) && look == 0; ++j)
                    if (Load16(LookAt(j) + 6) == state && Load8(LookAt(j) + 5) == flags)
                        look = LookAt(j);
                isUsed = look != 0;
            }
            if (!isUsed || int32_t(count) >= int32_t(kMost))
                continue;
            // Without one of the looks: the part's own
            const uint32_t entry = list + count * kEntryBytes;
            Store32(entry, Signed8(Load8((look != 0 ? look : part) + 4)));
            Store32(entry + 4, i);
            Store32(entry + 8, look != 0 ? Load16(look + 6) : state);
            Store32(entry + 12, look != 0 ? Load8(look + 5) : flags & 0xFF);
            Store32(entry + 16, look != 0 ? Load32(look + 20) : kNone);
            Store32(entry + 20, look != 0 ? Load32(look + 24) : 0);
            StoreFloat(entry + 24, Real(part + 8));
            ++count;
        }
        // Nothing at all? Then once more without the flags
        if (count != 0 || flags == 0)
            break;
        flags = 0;
    }
    Store32(countAt, count);
    return parts;
})

// Finds the shape that something has hit: a part of the level itself, a piece of it that stands there several times, or a part of an object. And
// where that shape stands.
//   In:  r3 hit {+0 what was hit, .., +56 which piece, +60 object, .., +66 (2 bytes) which bone, +68 (bytes) region, look and shape, .., +72
//          which part of the level}; r4 where to put the shape's address; r5 where to put the address of its matrix, or 0 when it doesn't need one
//   Out: r3 = 1, or 0 without a shape
// (name unconfirmed)
H3_REPLACE_INT(820F3DB0, hit_get_physics_shape, {
    const uint32_t hit = ctx.r3.u32, shapeOut = ctx.r4.u32, matrixOut = ctx.r5.u32;
    enum
    {
        kLevel = 1,
        kPiece = 3,
        kObject = 4
    };
    constexpr uint32_t kThreadBytes = 256, kLevelPartBytes = 108, kPieceBytes = 120, kMatrixBytes = 52;
    GuestFrame frame(ctx, base, 64);
    uint32_t shape = 0, matrix = 0;
    const uint32_t kind = Load32(hit), levelPart = Load32(hit + 72);
    // Each thread has its own list of the shapes that are loaded
    const uint32_t loaded = kStructureTable + TlsSlot(ctx, tls::kThreadIndex) * kThreadBytes;
    if (kind == kLevel)
        shape = Load32(loaded + levelPart * 4);
    else if (kind == kPiece)
    {
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + levelPart * kLevelPartBytes + 12);
        // A piece: first its matrix, then (2 bytes) which shape it has, 184 bytes each
        matrix = Load32(TagData(tag) + 436) + Load32(hit + 56) * kPieceBytes;
        shape = Load32(loaded + 68 + levelPart * 12) + SignedShort(matrix + kMatrixBytes) * 184 + 20;
    }
    else if (kind == kObject && True(Call(ctx, base, object_get_collision_model_info, frame.Address(0), Load32(hit + 60))))
    {
        // {.., +8 the model for hits, .., +16 the matrices of all bones}
        const uint32_t which = Load32(hit + 68), regions = Load32(Load32(frame.Address(8)) + 36);
        matrix = Load32(frame.Address(16)) + SignedShort(hit + 66) * kMatrixBytes;
        // A region has 16 bytes, each of its looks 40 and each shape 100
        const uint32_t look = Load32(regions + (which >> 24) * 16 + 8) + (which >> 16 & 0xFF) * 40;
        shape = Load32(look + 8) + (which >> 8 & 0xFF) * 100 + 4;
    }
    Store32(matrixOut, matrix);
    Store32(shapeOut, shape);
    return shape != 0 ? 1 : 0;
})

// Collects all objects that are in a room of the level (a cluster), with what hangs on them. Each comes only once.
//   In:  r3 lists {+0 how many were found, +4 one bit for each object, +260 objects, +8456 definitions}; r4 where the cluster's number (2
//          bytes) is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220E030, cluster_objects_collect, {
    const uint32_t lists = ctx.r3.u32, cluster = ctx.r4.u32;
    constexpr uint32_t kIsWanted = 8;  // what this bit says about an object isn't known
    GuestFrame frame(ctx, base, 64);
    const uint32_t elementAt = frame.Address(0), nextAt = frame.Address(4);
    // First those that aren't solid, then the solid ones
    for (const uint32_t slot : {tls::kClusterNoncollideables, tls::kClusterCollideables})
    {
        const uint32_t table = Load32(ctx.r13.u32) + slot;
        uint32_t object = Call(ctx, base, hashed_lookup_first, table, nextAt, Load16(cluster), 20u, elementAt);
        if (object == kNone)
            continue;
        uint32_t element = Load32(elementAt), next = Load32(nextAt);
        while (object != kNone)
        {
            if ((Load8(element + 1) & kIsWanted) != 0)
            {
                if (!IsBitSet(lists + 4, object & 0xFFFF))
                    Call(ctx, base, object_tree_gather, lists, object);
                Store32(lists, Load32(lists) + 1);
            }
            // An entry of the table: {.., +4 object, +8 the next entry, +12 what is noted about it}
            const uint32_t array = Load32(table);
            if (next == kNone)
                break;
            const uint32_t entry = Element(array, next, Load32(array + 36));
            element = entry + 12;
            next = Load32(entry + 8);
            object = Load32(entry + 4);
        }
        if (slot == tls::kClusterNoncollideables)
            Store32(elementAt, element);  // the original keeps it there
    }
    return ctx.r3.u32;
})

// Hands a player's three armor colors to the graphics chip.
//   In:  r3 the player's look {.., +2 (byte) bits, +3 to +5 (bytes) which colors}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(823672A0, packet_colors_set, {
    const uint32_t look = ctx.r3.u32;
    constexpr uint32_t kColorSettings = 6896;  // of the chip: 16 bytes for each color
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    // Later parts of the drawing look for it there
    Copy(kPlayerColorsForDraw, look, 8);
    const uint32_t bits = Load8(look + 2);
    const struct
    {
        uint32_t which, place;
        bool isUsed;
    } colors[] = {{Load8(look + 5), frame.Address(64), (bits & 1) == 0}, {Load8(look + 3), frame.Address(32), (bits & 2) != 0},
        {Load8(look + 4), frame.Address(48), (bits & 4) != 0}};
    for (const auto& color : colors)
    {
        // Red, green and blue
        const uint32_t numbers = Call(ctx, base, game_globals_get_color, frame.Address(16), Signed8(color.which));
        for (uint32_t i = 0; i < 12; i += 4)
        {
            Store32(frame.Address(0) + i, Load32(numbers + i));
            StoreFloat(color.place + i, Real(numbers + i));
        }
        // The fourth number, usually how solid a color is, says here whether it is used at all
        StoreFloat(color.place + 12, Real(color.isUsed ? kOne : kZero));
    }
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        for (uint32_t j = 0; j < 16; j += 4)
            StoreFloat(device + kColorSettings + i * 16 + j, Real(colors[i].place + j));
        // Note that the chip has to get these settings again: one bit for each four
        Store64(device + 8, Load64(device + 8) | 1ull << (i == 0 ? 50 : 49));
    }
    return 1;
})
