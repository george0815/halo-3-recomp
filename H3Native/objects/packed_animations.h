// What all functions that read packed animations share: which bones (nodes) of a model an animation moves, where their numbers are, and how
// a packed turn becomes a real one. types/animation_codecs.md lists the ways of packing.
//
// An animation has, for each node that it moves, a turn, a place or a size, or some of them. Which ones is noted in three lists of 256 bits,
// one after another: a bit for each node. A pose has 32 bytes for each node: {turn, +16 place, +28 size}.

#pragma once

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "objects/object_reads.h"

#include <algorithm>
#include <bit>
#include <cstdint>

PPC_EXTERN_FUNC(sub_820800C8);  // large_memset
PPC_EXTERN_FUNC(sub_820817B0);  // memory_copy_fast
PPC_EXTERN_FUNC(sub_821B6FA8);  // bit_count
PPC_EXTERN_FUNC(sub_82307A60);  // node_mask_is_empty
PPC_EXTERN_FUNC(sub_82307AE8);  // node_masks_and

namespace h3::native::packed_animations
{
    using objects::call_helpers::True;

    constexpr uint32_t kPoseSize = 32, kPlaceInPose = 16, kSizeInPose = 28;  // {turn, +16 place, +28 size} for each node
    constexpr uint32_t kMaskSize = 32, kMaskWords = 8;                       // a list with one bit for each node
    constexpr uint32_t kTurnSteps = 0x8202A8E0;  // how large one step of a packed turn is, and +16 what to add: four numbers each

    // ---- turns ----

    // A turn (a quaternion: four numbers whose squares add up to 1) is packed as four whole numbers of 16 bits. The console makes
    // 3 + (tiny steps) of a whole number, and the constants bring that to -1..1. (How the numbers are loaded only matters at addresses that
    // can't be divided by 4)
    inline Four LoadTurn(uint32_t packed)
    {
        const Four pairs = MakeFour(0, 0, LoadFourUpToEdge(packed)[0], LoadFourUpToEdge(packed + 4)[0]);
        return UnpackShortsAtThree(pairs) * LoadFour(kTurnSteps) + LoadFour(kTurnSteps + 16);
    }
    // Packing and mixing make a turn a bit longer or shorter than 1, which is put right here
    inline void StoreTurn(uint32_t to, Four turn) { StoreFour(to, turn * OneOverRoot(Dot4(turn, turn))); }

    // ---- which nodes ----

    inline bool HasAnyBit(uint32_t mask)
    {
        for (uint32_t i = 0; i < kMaskSize; i += 4)
            if (objects::Load32(mask + i) != 0)
                return true;
        return false;
    }

    // Goes through all nodes whose bit is on
    template <typename Use>
    void ForEachNode(uint32_t mask, Use use)
    {
        for (uint32_t node = 0; node < kMaskWords * 32; ++node)
            if ((objects::Load32(mask + (node >> 5) * 4) >> (node & 31) & 1) != 0)
                use(node);
    }

    // Goes through the nodes that an animation moves, in order. Only those have numbers stored in it, one after another
    //   has, wanted: a bit for each node; words: how many words of 32 bits to go through
    //   read(node, which of the stored ones)
    //   asksForCount: count the bits of a word with the game's own function, as the original does for turns and places
    // Gives what the original leaves in r3
    template <typename Read>
    uint32_t ForEachStoredNode(PPCContext& ctx, uint8_t* base, uint32_t has, uint32_t wanted, uint32_t words, bool asksForCount, Read read)
    {
        uint32_t stored = 0, result = 0;
        for (uint32_t word = 0; word < words; ++word)
        {
            const uint32_t hasBits = objects::Load32(has + word * 4), wantedBits = objects::Load32(wanted + word * 4);
            result = 0;
            if (asksForCount && hasBits != 0 && wantedBits == 0)
            {
                // None of these 32 is wanted: only count how many are stored
                result = Call(ctx, base, sub_821B6FA8, hasBits);
                stored += result;
                continue;
            }
            for (uint32_t bit = 0; bit < 32; ++bit)
            {
                if ((hasBits >> bit & 1) == 0)
                    continue;
                if ((wantedBits >> bit & 1) != 0)
                    read(word * 32 + bit, stored);
                ++stored;
            }
        }
        return result;
    }

    // ---- whole poses ----

    // Where the numbers of an animation are: for each kind the place of the first node in this picture, and how many bytes further the next
    // node's are
    struct StoredPose
    {
        uint32_t turns, turnStep, places, placeStep, sizes, sizeStep;
    };
    // For animations that aren't packed in keys: {.., +12 and +16 where the places and sizes begin, +20, +24 and +28 how many bytes each node
    // takes of the turns, places and sizes, +32 the turns}
    inline StoredPose PoseOfPicture(uint32_t data, uint32_t picture, uint32_t turnSize)
    {
        using objects::Load32;
        return {data + 32 + picture * turnSize, Load32(data + 20), data + Load32(data + 12) + picture * 12, Load32(data + 24),
            data + Load32(data + 16) + picture * 4, Load32(data + 28)};
    }

    // What all functions that read a pose are asked for
    struct PoseRequest
    {
        uint32_t nodeCount;  // how many nodes the model has
        bool onlyFirst;      // only the first node may move and grow, all others only turn
        uint32_t has;        // for which nodes there are turns, places and sizes (three times 256 bits)
        uint32_t wanted;     // which nodes to read (256 bits)
        uint32_t done;       // gets what was read (like `has`)
        uint32_t pose;       // gets the pose
    };
    // r4, r9, r10 and the caller's part of the stack
    inline PoseRequest RequestOf(const PPCContext& ctx)
    {
        const uint32_t caller = ctx.r1.u32;
        return {ctx.r4.u32, True(ctx.r9.u32), ctx.r10.u32, objects::Load32(caller + 84), objects::Load32(caller + 92),
            objects::Load32(caller + 100)};
    }

    // Reads one pose. The ways of packing differ only in where the numbers are, and how they are read:
    //   readTurn, readPlace, readSize(where in the pose to put it, which of the stored ones)
    // Gives what the original leaves in r3, apart from the sizes: lastWithSizes gets the last word of bits in which there was one
    template <typename ReadTurn, typename ReadPlace, typename ReadSize>
    uint32_t ReadPose(PPCContext& ctx, uint8_t* base, const PoseRequest& request, uint32_t& lastWithSizes, ReadTurn readTurn, ReadPlace readPlace,
        ReadSize readSize)
    {
        using objects::Load32;
        const uint32_t has = request.has, wanted = request.wanted, done = request.done, pose = request.pose, nodeCount = request.nodeCount;
        // What will be read: all that there is and that is wanted
        Call(ctx, base, sub_820817B0, done, has, kMaskSize * 3);
        Call(ctx, base, sub_82307AE8, done, wanted);
        const uint32_t words = std::min(uint32_t(int32_t(nodeCount + 31) >> 5), kMaskWords);
        const uint32_t count = nodeCount != 0 ? words : 0;

        if (!True(Call(ctx, base, sub_82307A60, done)))
            ForEachStoredNode(ctx, base, has, wanted, count, true, [&](uint32_t node, uint32_t which) {
                readTurn(pose + node * kPoseSize, which);
            });

        const uint32_t donePlaces = done + kMaskSize, doneSizes = donePlaces + kMaskSize;
        if (request.onlyFirst)
        {
            if ((Load32(wanted) & 1) != 0)
            {
                if ((Load32(donePlaces) & 1) != 0)
                    readPlace(pose + kPlaceInPose, 0);
                if ((Load32(doneSizes) & 1) != 0)
                    readSize(pose + kSizeInPose, 0);
            }
            // Take all others out of the notes
            const auto KeepFirst = [&](uint32_t mask) {
                const uint32_t result = Call(ctx, base, sub_820800C8, mask + 4, 0u, kMaskSize - 4);
                objects::call_helpers::Store32(mask, Load32(mask) & 1);
                return result;
            };
            KeepFirst(donePlaces);
            return KeepFirst(doneSizes);
        }

        const uint32_t hasPlaces = has + kMaskSize, hasSizes = hasPlaces + kMaskSize;
        uint32_t result = Call(ctx, base, sub_82307A60, donePlaces);
        if (!True(result))
        {
            const uint32_t left = ForEachStoredNode(ctx, base, hasPlaces, wanted, count, true, [&](uint32_t node, uint32_t which) {
                readPlace(pose + node * kPoseSize + kPlaceInPose, which);
            });
            if (count != 0)
                result = left;
        }

        if (!HasAnyBit(doneSizes))
            return result;
        ForEachStoredNode(ctx, base, hasSizes, wanted, count, false, [&](uint32_t node, uint32_t which) {
            readSize(pose + node * kPoseSize + kSizeInPose, which);
        });
        for (uint32_t i = 0; i < count; ++i)
            if (Load32(hasSizes + i * 4) != 0 && Load32(wanted + i * 4) != 0)
                lastWithSizes = i;
        return result;
    }

    // ---- keys ----

    // Some animations only have a few pictures of each node, its "keys"; what is between them is calculated. A list has for each stored node how
    // many keys it has (12 bits) and which is its first one. The times are 1 or 2 bytes each
    struct Keys
    {
        uint32_t count, times, timeSize, values;

        uint32_t Time(uint32_t which) const { return timeSize == 1 ? objects::Load8(times + which) : objects::Load16(times + which * 2); }
    };
    // Finds the last key that isn't after a picture: looks in the middle of what is left again and again
    inline uint32_t FindKey(const Keys& keys, uint32_t picture)
    {
        uint32_t low = 0, high = keys.count;
        while (int32_t(high) > int32_t(low + 1))
        {
            const uint32_t middle = (low + high) >> 1;
            (keys.Time(middle) <= picture ? low : high) = middle;
        }
        return low;
    }

    // An animation with keys: {.., +12 and +16 the lists for the places and sizes, +20, +24 and +28 the times of the turns, places and sizes,
    // +32, +36 and +40 the numbers of them, .., +48 the list for the turns}. All are counted in bytes from its beginning
    struct KeyedAnimation
    {
        uint32_t data, timeSize;

        Keys Turns(uint32_t which) const { return Get(48, 20, 32, which, 8); }
        Keys Places(uint32_t which) const { return Get(objects::Load32(data + 12), 24, 36, which, 12); }
        Keys Sizes(uint32_t which) const { return Get(objects::Load32(data + 16), 28, 40, which, 4); }

    private:
        Keys Get(uint32_t list, uint32_t times, uint32_t values, uint32_t which, uint32_t valueSize) const
        {
            const uint32_t about = objects::Load32(data + list + which * 4), first = about >> 12;
            return {about & 0xFFF, data + objects::Load32(data + times) + first * timeSize, timeSize,
                data + objects::Load32(data + values) + first * valueSize};
        }
    };
}
