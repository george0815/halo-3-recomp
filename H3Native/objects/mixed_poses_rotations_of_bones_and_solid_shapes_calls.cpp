// Animations: the rotations of bones from packed data, and mixing poses. Physics: the shapes of levels and of meshes, the bodies of
// objects, and the world in which they are.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "comes_from.h"
#include "game/game_state_layout.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(821BC558, physics_world_clear);
H3_GAME_FUNCTION(82250980, physics_body_set_note_1);
H3_GAME_FUNCTION(82256C90, body_make_shape);
H3_GAME_FUNCTION(82257AD0, object_impact_kind_get);
H3_GAME_FUNCTION(822583E8, body_make);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225EF50, track_last_marked_key);
H3_GAME_FUNCTION(8225FF40, collision_vertex_touches_solid);
H3_GAME_FUNCTION(82262880, touch_table_create);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260C180, havok_array_reserve);
PPC_EXTERN_FUNC(sub_82612760);
PPC_EXTERN_FUNC(sub_826205E0);  // hkMoppBvTreeShape__vf8
PPC_EXTERN_FUNC(sub_82620810);  // hkMoppBvTreeShape__vf7
PPC_EXTERN_FUNC(sub_82620C88);
PPC_EXTERN_FUNC(sub_82621A60);
PPC_EXTERN_FUNC(sub_82625228);
PPC_EXTERN_FUNC(sub_826253A0);
PPC_EXTERN_FUNC(sub_8263C738);
PPC_EXTERN_FUNC(sub_8263C890);
PPC_EXTERN_FUNC(sub_8263D020);
PPC_EXTERN_FUNC(sub_8263E5A8);
PPC_EXTERN_FUNC(sub_82642058);
PPC_EXTERN_FUNC(sub_82643ED8);
PPC_EXTERN_FUNC(sub_826491D0);
PPC_EXTERN_FUNC(sub_8264F888);
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::FourMode;
    using h3::native::LoadFourUpToEdge;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::AllBits;
    using h3::native::AllOf;
    using h3::native::AllW;
    using h3::native::Arrange;
    using h3::native::Choose;
    using h3::native::Dot3;
    using h3::native::Dot4;
    using h3::native::FirstHalves;
    using h3::native::Four;
    using h3::native::FourZeros;
    using h3::native::FromRegister;
    using h3::native::FromWholes;
    using h3::native::IsGreaterOrEqual;
    using h3::native::LoadFour;
    using h3::native::MakeFour;
    using h3::native::OneOverRoot;
    using h3::native::SecondHalves;
    using h3::native::StoreFour;
    using h3::native::UnpackShortsAtThree;
    using h3::native::UnpackTwoShortsAtThree;
    using h3::native::With;
    using objects::LoadFloat;

    // Where the addresses of some of the game's tables are in the thread's list

    // ---- rotations of bones ----

    constexpr uint32_t kShortScale = 0x8202A8E0, kShortBase = 0x8202A8F0;  // 128.004 and -384.012: they make -1 to 1 of a packed number

    // A packed rotation: four whole numbers of 16 bits. (The original's way to load them; it matters only at addresses that 4 doesn't divide)
    Four Rotation(uint32_t at)
    {
        const Four packed = MakeFour(0, 0, LoadFourUpToEdge(at)[0], LoadFourUpToEdge(at + 4)[0]);
        return UnpackShortsAtThree(packed) * LoadFour(kShortScale) + LoadFour(kShortBase);
    }
    Four WithLengthOne(Four rotation) { return rotation * OneOverRoot(Dot4(rotation, rotation)); }

    // The pictures of one bone. The data: {.., +20 where the numbers of the pictures begin, .., +32 where the rotations begin, ..,
    // +48 for each bone how many pictures it has (12 bits) and which is its first}
    struct Keys
    {
        uint32_t times, rotations, count, timeSize;

        uint32_t Time(uint32_t which) const { return timeSize == 1 ? Load8(times + which) : Load16(times + which * 2); }
        Four RotationOf(uint32_t which) const { return Rotation(rotations + which * 8); }
    };
    Keys KeysOf(uint32_t packed, uint32_t bone, uint32_t timeSize)
    {
        const uint32_t about = Load32(packed + 48 + bone * 4), first = about >> 12;
        return {packed + Load32(packed + 20) + first * timeSize, packed + Load32(packed + 32) + first * 8, about & 0xFFF, timeSize};
    }
    // Finds the last key that isn't after a picture: looks in the middle of what is left again and again
    uint32_t FindKey(const Keys& keys, uint32_t picture, uint32_t& lastRead)
    {
        uint32_t low = 0, high = keys.count;
        while (int32_t(high) > int32_t(low + 1))
        {
            const uint32_t middle = (low + high) >> 1;
            lastRead = keys.Time(middle);
            (lastRead <= picture ? low : high) = middle;
        }
        return low;
    }
    float Number(uint32_t whole) { return float(int32_t(whole)); }
    // Between two keys: the nearer one counts more
    Four Mix(const Keys& keys, uint32_t key, float sinceKey, float untilNext)
    {
        return WithLengthOne(keys.RotationOf(key + 1) * AllOf(sinceKey) + keys.RotationOf(key) * AllOf(untilNext));
    }

    void GetRotation(PPCContext& ctx, uint32_t timeSize)
    {
        const uint32_t picture = ctx.r5.u32, to = ctx.r9.u32;
        const Keys keys = KeysOf(ctx.r3.u32, ctx.r4.u32, timeSize);
        uint32_t lastRead = 0;
        const uint32_t key = FindKey(keys, picture, lastRead), time = keys.Time(key);
        const FourMode fourMode(ctx);
        if (picture == time)
            StoreFour(to, WithLengthOne(keys.RotationOf(key)));
        else
            StoreFour(to, Mix(keys, key, Number(picture - time), Number(keys.Time(key + 1) - picture)));
    }
    uint32_t GetRotationBetween(PPCContext& ctx, uint32_t timeSize)
    {
        const uint32_t packed = ctx.r3.u32, picture = ctx.r5.u32, to = ctx.r9.u32;
        const double part = ctx.f1.f64;
        const Keys keys = KeysOf(packed, ctx.r4.u32, timeSize);
        uint32_t lastRead = packed;
        const uint32_t key = FindKey(keys, picture, lastRead);
        if (int32_t(key + 1) >= int32_t(keys.count))
        {
            // The last key stays until the end
            const FourMode fourMode(ctx);
            StoreFour(to, WithLengthOne(keys.RotationOf(key)));
            return lastRead;
        }
        const double now = Single(double(Number(picture)) + part);
        const float sinceKey = float(Single(now - double(Number(keys.Time(key))))),
            untilNext = float(Single(double(Number(keys.Time(key + 1))) - now));
        const FourMode fourMode(ctx);
        StoreFour(to, Mix(keys, key, sinceKey, untilNext));
        return lastRead;
    }

    // ---- poses ----

    // Which bones are moved: eight words of 32 bits for the rotations, eight for the positions and eight for the sizes. A bone: {+0 rotation, +16
    // position, +28 size}
    enum { kPositions = 32, kSizes = 64, kBoneSize = 32, kPositionAt = 16, kSizeAt = 28 };

    template <typename Use>
    void ForEachMarked(uint32_t marks, Use use)
    {
        for (uint32_t word = 0; word < 8; ++word)
        {
            uint32_t bone = word * 32;
            for (uint32_t bits = Load32(marks + word * 4); bits != 0; bits >>= 1, ++bone)
                if ((bits & 1) != 0)
                    use(bone);
        }
    }
    bool IsMarked(uint32_t marks, uint32_t bone) { return ((Load32(marks + (bone >> 5) * 4) >> (bone & 31)) & 1) != 0; }
    // Which bone of the pose a bone of an animation is
    uint32_t PoseBone(uint32_t map, uint32_t bone) { return SignedShort(Load32(map + 20) + bone * 2); }

    // One rotation after the other
    Four Multiply(Four a, Four b)
    {
        const Four signs = MakeFour(1, 1, 1, -1);
        const Four same = (Arrange<"xyzx">(a) * signs) * Arrange<"wwwx">(b) + AllW(a) * b;
        return ((Arrange<"yzxy">(a) * signs) * Arrange<"zxyy">(b) + same) - Arrange<"zxyz">(a) * Arrange<"yzxz">(b);
    }

    // ---- shapes ----

    constexpr uint32_t kSurfaceKey = 0x20000000, kThingKey = 0x40000000, kWholeSurface = 5;

    // The tag with the solid things of a part of the level
    uint32_t PartOfLevel(uint32_t part) { return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)); }
    // Its surfaces are either in the tag or in a file that is loaded when it is needed
    uint32_t Surfaces(PPCContext& ctx, uint8_t* base, uint32_t definition)
    {
        const uint32_t about = Load32(definition + 900) != 0 ? Call(ctx, base, tag_resource_data_get, definition + 892)
            : Load32(definition + 884);
        return Load32(about + 4);
    }
    // A surface that touches something solid has five parts (0 to 4), any other one only the part 5
    uint32_t FirstPart(PPCContext& ctx, uint8_t* base, uint32_t surfaces, uint32_t surface)
    {
        const uint32_t part = True(Call(ctx, base, collision_vertex_touches_solid, surfaces, surface)) ? 0 : kWholeSurface;
        return part << 16 | kSurfaceKey | surface;
    }
    // The built-in things of a part of the level {.., +52 (2 bytes) its kind, +54 (2 bytes) bits, .., +96 its shape, ..},
    // and their kinds {.., +80 how many surfaces, .., +128 .., ..}
    struct Things
    {
        uint32_t count, list, kinds;

        uint32_t At(uint32_t which) const { return list + which * 120; }
        uint32_t KindOf(uint32_t which) const { return kinds + SignedShort(At(which) + 52) * 184; }
    };
    Things ThingsOf(const PPCContext& ctx, uint32_t definition, uint32_t part)
    {
        return {Load32(definition + 432), Load32(definition + 436), Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + part * 12)};
    }
    // The next built-in thing that is solid
    uint32_t NextThing(const PPCContext& ctx, uint32_t definition, uint32_t part, uint32_t first)
    {
        const Things things = ThingsOf(ctx, definition, part);
        for (uint32_t i = first; int32_t(i) < int32_t(things.count); ++i)
        {
            const uint32_t kind = things.KindOf(i), thing = things.At(i);
            if (Load32(kind + 80) != 0 && Load32(kind + 128) != 0 && Load32(thing + 96) != 0 && (Load16(thing + 54) & 2) == 0)
                return i | kThingKey;
        }
        return kNone;
    }

    // ---- objects of the physics library ----

    // Memory for an object of the library {.., +4 (2 bytes) its size, +6 (2 bytes) how many use it, ..}
    uint32_t NewShared(PPCContext& ctx, uint8_t* base, uint32_t size, uint32_t kind)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        const uint32_t object = Call(ctx, base, havok_memory_allocate, memory, size, kind);
        Store16(object + 4, size);
        return object;
    }
    // One less uses it; the last one deletes it, unless it lies in memory that is given back as a whole
    void Release(PPCContext& ctx, uint8_t* base, uint32_t object)
    {
        if (Load16(object + 4) == 0)
            return;
        const uint32_t left = Load16(object + 6) - 1u;
        Store16(object + 6, left);
        if (uint16_t(left) != 0)
            return;
        if (True(Call(ctx, base, memory_region_contains, object)))
            Store16(object + 6, 1);
        else
            CallMethod(ctx, base, object, 0, 1u);
    }
    // Room for more entries in one of the library's lists {the memory, how many, how many it has room for (30 bits)}
    void MakeRoom(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t least, uint32_t size)
    {
        if (const uint32_t room = Load32(list + 8) & 0x3FFFFFFF; room < least)
            Call(ctx, base, havok_array_reserve, list, std::max(room * 2, least), size);
    }
    void StoreNoPlace(uint32_t place)
    {
        for (uint32_t i = 0; i < 48; i += 16)
            StoreFour(place + i, FourZeros());
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(place + i * 20, 1);
        StoreFour(place + 48, FourZeros());
    }
}

// Gives how a bone is turned that doesn't move in an animation.
//   In:  r3 packed: the packed data of the animation {.., +32 for each bone its rotation, 8 bytes}
//        r4 bone: the number of the bone
//        r9 to: gets the rotation: a quaternion, four numbers
H3_REPLACE_INT(82307B38, animation_codec_static_get_rotation, {
    const uint32_t packed = ctx.r3.u32, bone = ctx.r4.u32, to = ctx.r9.u32;
    const FourMode fourMode(ctx);
    StoreFour(to, WithLengthOne(Rotation(packed + 32 + bone * 8)));
    return packed;
})

// Gives how a bone is turned in one picture of an animation that has only some pictures of each bone (keys). The number of a picture has
// 16 bits.
//   In:  r3 packed: the packed data of the animation
//        r4 bone: the number of the bone
//        r5 picture: which picture
//        r9 to: gets the rotation: a quaternion, four numbers
H3_REPLACE_INT(82308C18, animation_codec_word_keyframe_get_rotation, {
    ppc::FlushModeOff flushModeOff(ctx);
    GetRotation(ctx, 2);
    return ctx.r3.u32;
})

// Gives how a bone is turned between two pictures of an animation that has only some pictures of each bone. The number of a picture has
// 16 bits.
//   In:  r3 packed: the packed data of the animation
//        r4 bone: the number of the bone
//        r5 picture: the picture before
//        f1 part: how far it is to the next one (0 to 1)
//        r9 to: gets the rotation: a quaternion, four numbers
//   Out: r3 = nothing of use
H3_REPLACE_INT(823087C0, animation_codec_word_keyframe_get_rotation_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return GetRotationBetween(ctx, 2);
})

// Gives how a bone is turned in one picture of an animation that has only some pictures of each bone. The number of a picture has 8
// bits.
//   In:  r3 packed: the packed data of the animation
//        r4 bone: the number of the bone
//        r5 picture: which picture
//        r9 to: gets the rotation: a quaternion, four numbers
H3_REPLACE_INT(82308398, animation_codec_byte_keyframe_get_rotation, {
    ppc::FlushModeOff flushModeOff(ctx);
    GetRotation(ctx, 1);
    return ctx.r3.u32;
})

// Gives how a bone is turned between two pictures of an animation that has only some pictures of each bone. The number of a picture has
// 8 bits.
//   In:  r3 packed: the packed data of the animation
//        r4 bone: the number of the bone
//        r5 picture: the picture before
//        f1 part: how far it is to the next one (0 to 1)
//        r9 to: gets the rotation: a quaternion, four numbers
//   Out: r3 = nothing of use
H3_REPLACE_INT(82307F68, animation_codec_byte_keyframe_get_rotation_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return GetRotationBetween(ctx, 1);
})

// Copies the bones that an animation moves into a pose.
//   In:  r7 moved: which bones it moves: 256 bits for the rotations, 256 for the positions, 256 for the sizes
//        r8 bones: the bones of the animation, 32 bytes each {+0 rotation, +16 position, +28 size}
//        r10 pose: the bones of the pose
//   Out: r3 = nothing of use
H3_REPLACE_INT(82303868, pose_replace_bones, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t moved = ctx.r7.u32, bones = ctx.r8.u32, pose = ctx.r10.u32;
    uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // The rotations: four numbers at once
    ForEachMarked(moved, [&](uint32_t bone) { StoreFour(pose + bone * kBoneSize, LoadFour(bones + bone * kBoneSize)); });
    // The positions, and after them the sizes
    ForEachMarked(moved + kPositions, [&](uint32_t bone) {
        const uint32_t at = bone * kBoneSize + kPositionAt;
        leftover = Call(ctx, base, memory_copy_fast, pose + at, bones + at, 12u);
    });
    ForEachMarked(moved + kSizes, [&](uint32_t bone) {
        const uint32_t at = bone * kBoneSize + kSizeAt;
        StoreFloat(pose + at, Real(bones + at));
        leftover = bone & ~31u;
    });
    return leftover;
})

// Moves the bones of a pose some way towards those of an animation.
//   In:  r4 map: {.., +20 a list: which bone of the pose belongs to each bone of the animation (2 bytes, -1 none)}
//        r7 moved: which bones it moves: 256 bits for the rotations, 256 for the positions, 256 for the sizes
//        r8 bones: the bones of the animation, 32 bytes each {+0 rotation, +16 position, +28 size}
//        f1 share: how far: 0 not at all, 1 the whole way
//        r10 pose: the bones of the pose
//   Out: r3 = nothing of use
H3_REPLACE_INT(823058E0, pose_blend_bones, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t map = ctx.r4.u32, moved = ctx.r7.u32, bones = ctx.r8.u32, pose = ctx.r10.u32;
    const double share = ctx.f1.f64;
    const auto Blend = [&](uint32_t to, uint32_t from) {
        const double before = Real(to);
        StoreFloat(to, Single(Single(Real(from) - before) * share + before));
    };

    // The rotations: the short way round. A quaternion and its negative are the same rotation, so take the nearer one
    ForEachMarked(moved, [&](uint32_t bone) {
        const uint32_t poseBone = PoseBone(map, bone);
        if (poseBone == kNone)
            return;
        const FourMode fourMode(ctx);
        const uint32_t at = pose + poseBone * kBoneSize;
        const Four before = LoadFour(at), wanted = LoadFour(bones + bone * kBoneSize);
        const Four nearer = Choose(wanted ^ AllBits(0x80000000), wanted, IsGreaterOrEqual(Dot4(before, wanted), FourZeros()));
        StoreFour(at, WithLengthOne((nearer - before) * AllOf(float(share)) + before));
    });
    // The positions: x, y and z each go their share of the way
    ForEachMarked(moved + kPositions, [&](uint32_t bone) {
        if (const uint32_t poseBone = PoseBone(map, bone); poseBone != kNone)
            for (uint32_t i = 0; i < 12; i += 4)
                Blend(pose + poseBone * kBoneSize + kPositionAt + i, bones + bone * kBoneSize + kPositionAt + i);
    });
    // The sizes. (Here the original would never end if the pose didn't have the bone)
    uint32_t first = kNone, last = kNone;
    ForEachMarked(moved + kSizes, [&](uint32_t bone) {
        if (bone != last + 1 || bone % 32 == 0)
            first = bone;
        last = bone;
        if (const uint32_t poseBone = PoseBone(map, bone); poseBone != kNone)
            Blend(pose + poseBone * kBoneSize + kSizeAt, bones + bone * kBoneSize + kSizeAt);
    });
    // What stays in r3; nobody reads it
    if (last == kNone)
        return 0;
    const uint32_t row = last - first + 1, fours = row & ~3u;
    return row == fours ? row : (first + fours) * kBoneSize;
})

// Makes the bones of a pose from an animation and from what another one adds to it.
//   In:  r4 map: {.., +20 a list: which bone of the pose belongs to each bone of the animation (2 bytes, -1 none)}
//        r5 changed: which bones the other one changes: 256 bits for the rotations, 256 for the positions, 256 for the sizes
//        r6 changes: the bones of the other one, 32 bytes each {+0 rotation, +16 position, +28 size}
//        r7 moved: which bones the animation moves, like changed
//        r8 bones: the bones of the animation
//        r10 pose: the bones of the pose
//   Out: r3 = nothing of use
H3_REPLACE_INT(82307200, pose_add_bones, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t map = ctx.r4.u32, changed = ctx.r5.u32, changes = ctx.r6.u32, moved = ctx.r7.u32, bones = ctx.r8.u32, pose = ctx.r10.u32;
    uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);

    // The rotations: first that of the animation, then what the other one turns in addition
    ForEachMarked(moved, [&](uint32_t bone) {
        leftover = bone & ~31u;
        const uint32_t poseBone = PoseBone(map, bone);
        if (poseBone == kNone)
            return;
        const FourMode fourMode(ctx);
        const Four rotation = LoadFour(bones + bone * kBoneSize);
        const bool isChanged = IsMarked(changed, bone);
        StoreFour(pose + poseBone * kBoneSize, isChanged ? Multiply(LoadFour(changes + bone * kBoneSize), rotation) : rotation);
    });
    // The positions: the sum of both
    ForEachMarked(moved + kPositions, [&](uint32_t bone) {
        const uint32_t poseBone = PoseBone(map, bone), from = bone * kBoneSize + kPositionAt;
        if (poseBone == kNone)
            return;
        const uint32_t to = pose + poseBone * kBoneSize + kPositionAt;
        if (!IsMarked(changed + kPositions, bone))
        {
            leftover = Call(ctx, base, memory_copy_fast, to, bones + from, 12u);
            return;
        }
        const double x = Single(Real(changes + from) + Real(bones + from)), y = Single(Real(bones + from + 4) + Real(changes + from + 4)),
                     z = Single(Real(changes + from + 8) + Real(bones + from + 8));
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
    });
    // The sizes. (Here the original would never end if the pose didn't have the bone)
    ForEachMarked(moved + kSizes, [&](uint32_t bone) {
        leftover = 0;
        const uint32_t poseBone = PoseBone(map, bone), from = bone * kBoneSize + kSizeAt;
        if (poseBone == kNone)
            return;
        // The sizes are added, too
        const double size = Real(bones + from);
        StoreFloat(pose + poseBone * kBoneSize + kSizeAt, IsMarked(changed + kSizes, bone) ? Single(Real(changes + from) * size) : size);
    });
    return leftover;
})

// Makes the matrix that turns the world to the camera, from where the camera is and where it looks. The three vectors come in the
// registers for four numbers: v1 the place, v2 the direction, v3 what is up.
//   In:  r3 matrix: gets the matrix: four rows of four numbers
H3_REPLACE_INT(82454B58, matrix_look_along, {
    const uint32_t matrix = ctx.r3.u32;
    const Four place = FromRegister(ctx.v1), direction = FromRegister(ctx.v2), up = FromRegister(ctx.v3);
    const FourMode fourMode(ctx);
    // One over the length, and then a step that makes it more exact
    const auto Unit = [](Four vector) {
        const Four half = AllOf(0.5f), squared = Dot3(vector, vector), root = OneOverRoot(squared);
        const Four exactRoot = root * -((squared * half) * (root * root) - half) + root;
        return vector * exactRoot;
    };
    // The direction at right angles to two others
    const auto Across = [](Four a, Four b) {
        return -(Arrange<"zxyw">(a) * Arrange<"yzxw">(b) - Arrange<"yzxw">(a) * Arrange<"zxyw">(b));
    };
    const Four ahead = Unit(direction), right = Unit(Across(up, ahead));
    const Four realUp = -(Arrange<"zxyw">(ahead) * Arrange<"yzxw">(right) - Arrange<"yzxw">(ahead) * Arrange<"zxyw">(right));

    // The three axes, each with how far the camera is along it. They become the columns of the matrix
    const Four back = place ^ AllBits(0x80000000);
    const auto WithDistance = [&](Four axis) { return With<"xyz">(Dot3(axis, back), axis); };
    const Four x = WithDistance(right), y = WithDistance(realUp), z = WithDistance(ahead), w = MakeFour(0, 0, 0, 1);
    const Four xz = FirstHalves(x, z), yw = FirstHalves(y, w), xzEnd = SecondHalves(x, z), ywEnd = SecondHalves(y, w);
    StoreFour(matrix, FirstHalves(xz, yw));
    StoreFour(matrix + 16, SecondHalves(xz, yw));
    StoreFour(matrix + 32, FirstHalves(xzEnd, ywEnd));
    StoreFour(matrix + 48, SecondHalves(xzEnd, ywEnd));
    return matrix;
})

// Makes the shape of a mesh for the physics library, and the box around it.
//   In:  r3 shape: the memory for it
//        f1 scale: how much larger the shape is than the mesh; 0 is the same as 1
//        r5 mesh: the mesh {.., +84 how many points, +88 the points, 16 bytes each, ..}
//        r8 owner: what it belongs to. More on the stack: the middle of the box and its size, if they are known
//   Out: r3 = the shape
H3_REPLACE_INT(8225F460, mesh_shape_construct, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x820405E4, kPieceFunctions = 0x82040604;
    constexpr uint32_t kNoBox = 0x827C5D34;  // from the largest number to the smallest, for x, y and z: any point makes it larger
    const uint32_t shape = ctx.r3.u32, mesh = ctx.r5.u32, owner = ctx.r8.u32;
    const uint32_t knownMiddle = Load32(ctx.r1.u32 + 84), knownSize = Load32(ctx.r1.u32 + 92);
    const double scale = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    // What every shape has. A mesh is a shape that is made of many pieces
    Call(ctx, base, sub_82625228, shape, 2u);
    StoreFloat(shape + 76, scale);
    Store32(shape + 64, owner);
    Store32(shape + 68, mesh);
    Store8(shape + 72, kNone);
    Store32(shape, kFunctions);
    Store32(shape + 16, kPieceFunctions);
    Store8(shape + 73, 1);
    Store16(shape + 74, kNone);
    // The caller may know the box already
    if (knownMiddle != 0)
    {
        StoreFour(shape + 32, LoadFour(knownMiddle));
        StoreFour(shape + 48, LoadFour(knownSize));
        return shape;
    }
    // The smallest box with all points in it
    const uint32_t box = frame.Address(16);
    Copy(box, kNoBox, 24);
    if (const int32_t count = int32_t(Load32(mesh + 84)); count > 0)
    {
        const uint32_t points = Load32(mesh + 88), all = Load32(Load32(shape + 68) + 84);
        for (uint32_t i = 0; i < all; ++i)
            Call(ctx, base, real_rectangle3d_enclose_point, box, points + i * 16);
    }
    // Its middle and half its size, as large as the shape will be
    const double larger = scale == Real(kZero) ? Real(kOne) : scale, half = Real(kHalf);
    float middle[3], size[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double low = Real(box + i * 8), high = Real(box + i * 8 + 4);
        middle[i] = float(Single(Single(Single(high + low) * larger) * half));
        size[i] = float(Single(Single(Single(high - low) * larger) * half));
    }
    StoreFour(shape + 48, MakeFour(size[0], size[1], size[2], 0));
    StoreFour(shape + 32, MakeFour(middle[0], middle[1], middle[2], 0));
    return shape;
})

// Makes the shape of a part of the level for the physics library, and the box around it.
//   In:  r3 shape: the memory for it
//        r4 part: which part of the level
//   Out: r3 = the shape
H3_REPLACE_INT(8225FCE8, level_shape_construct, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x82001334, kPieceFunctions = 0x82001164;
    const uint32_t shape = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // What every shape has
    Call(ctx, base, sub_82625228, shape, 2u);
    Store32(shape + 64, part);
    Store32(shape, kFunctions);
    Store32(shape + 8, 123456789);
    Store32(shape + 16, kPieceFunctions);
    Store32(shape + 68, kNone);
    Store8(shape + 20, 0);
    // The middle of the box around this part of the level, and half its size
    const uint32_t definition = PartOfLevel(Load32(shape + 64));
    const auto Corner = [&](uint32_t at) { return MakeFour(LoadFloat(at), LoadFloat(at + 4), LoadFloat(at + 8), 0); };
    const Four low = Corner(definition + 664), high = Corner(definition + 676), half = AllOf(LoadFloat(kHalf));
    const FourMode fourMode(ctx);
    StoreFour(shape + 32, (low + high) * half);
    StoreFour(shape + 48, (high - low) * half);
    return shape;
})

// Gives the first piece of the shape of a level. A piece has a number: 0x20000000 and which surface, and from bit 16 on which part of
// it, or 0x40000000 and which built-in thing.
//   In:  r3 container: {.., +48 which part of the level}: 16 bytes behind the beginning of the shape
//   Out: r3 = the number of the piece; kNone: the level has none
H3_REPLACE_INT(8225FFD0, level_shape_get_first_key, {
    const uint32_t part = Load32(ctx.r3.u32 + 48), definition = PartOfLevel(part);
    GuestFrame frame(ctx, base, 16);
    // Does it have surfaces of its own?
    const uint32_t count = Call(ctx, base, track_last_marked_key, Surfaces(ctx, base, definition));
    if (int32_t(count) > 0)
        return FirstPart(ctx, base, Surfaces(ctx, base, definition), 0);
    // It has no surfaces of its own: the first built-in thing that has some
    if (int32_t(Load32(definition + 432)) <= 0)
        return kNone;
    const Things things = ThingsOf(ctx, definition, part);
    for (uint32_t i = 0; i < things.count; ++i)
    {
        if (int32_t(Load32(things.KindOf(i) + 80)) > 0)
            return i | kThingKey;
    }
    return kNone;
})

// Gives the piece of the shape of a level that comes after another one. See level_shape_get_first_key.
//   In:  r3 container: {.., +48 which part of the level}: 16 bytes behind the beginning of the shape
//        r4 key: the number of the piece before
//   Out: r3 = the number of the next one; kNone: that was the last
H3_REPLACE_INT(82260138, level_shape_get_next_key, {
    constexpr uint32_t kLastPart = 4;
    const uint32_t part = Load32(ctx.r3.u32 + 48), key = ctx.r4.u32, definition = PartOfLevel(part);
    GuestFrame frame(ctx, base, 64);
    const uint32_t count = Call(ctx, base, track_last_marked_key, Surfaces(ctx, base, definition));
    const uint32_t kind = key >> 29, which = key & 0xFFFF;
    if (kind == kSurfaceKey >> 29)
    {
        // First the other parts of the same surface, then the next surface, and after the last one the built-in things
        const uint32_t surfaces = Surfaces(ctx, base, definition), piece = (key >> 16) & 0x1FFF;
        const bool hasParts = True(Call(ctx, base, collision_vertex_touches_solid, surfaces, which));
        if (hasParts && piece < kLastPart)
            return (piece + 1) << 16 | which | kSurfaceKey;
        if (int32_t(which) < int32_t(count - 1))
            return FirstPart(ctx, base, surfaces, which + 1);
        return NextThing(ctx, definition, part, 0);
    }
    // After a built-in thing comes the next one that is solid
    return kind == kThingKey >> 29 ? NextThing(ctx, definition, part, which + 1) : kNone;
})

// Finds the pieces of a shape near a ball. The shape can be larger than its data, so the ball is made smaller for that.
//   In:  r3 shape: {.., +28 how much larger}
//        r4 ball: the middle and the radius
//        r5 found: gets the pieces
//   Out: r3 = nothing of use
H3_REPLACE_INT(821C0FA0, scaled_tree_shape_find_near_ball, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t shape = ctx.r3.u32, ball = ctx.r4.u32, found = ctx.r5.u32;
    const double larger = Real(shape + 28);
    GuestFrame frame(ctx, base, 48);
    // 0 means that the shape is as large as its data
    if (larger == Real(kZero))
        return Call(ctx, base, sub_826205E0, shape, ball, found);
    // Divide the middle and the radius by the size of the shape
    const uint32_t smallBall = frame.Address(16);
    const float smaller = float(Single(Real(kOne) / larger));
    {
        const FourMode fourMode(ctx);
        StoreFour(smallBall, LoadFour(ball) * AllOf(smaller));
    }
    return Call(ctx, base, sub_826205E0, shape, smallBall, found);
})

// Finds where a line hits a shape. The shape can be larger than its data, so the line is made shorter for that.
//   In:  r3 hasHit: gets a byte: 1 if it hits
//        r4 shape: {.., +28 how much larger}
//        r5 line: {+0 from, +16 to, +32 and +36 which things count}
//        r6 whereHit: gets where, and what
//   Out: r3 = hasHit
H3_REPLACE_INT(821C10C8, scaled_tree_shape_cast_ray, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t hasHit = ctx.r3.u32, shape = ctx.r4.u32, whereHit = ctx.r6.u32;
    uint32_t line = ctx.r5.u32;
    const double larger = Real(shape + 28);
    GuestFrame frame(ctx, base, 80);
    // 0 means that the shape is as large as its data. Otherwise divide both ends of the line by its size
    if (larger != Real(kZero))
    {
        const uint32_t shortLine = frame.Address(16);
        const float smaller = float(Single(Real(kOne) / larger));
        Copy(shortLine + 32, line + 32, 8);
        const FourMode fourMode(ctx);
        for (uint32_t i = 0; i < 32; i += 16)
            StoreFour(shortLine + i, LoadFour(line + i) * AllOf(smaller));
        line = shortLine;
    }
    // Now ask the library
    Store8(hasHit, Load8(Call(ctx, base, sub_82620810, frame.Address(0), shape, line, whereHit)));
    return hasHit;
})

// Puts the shape of one part of a model into the list of shapes for a body. If the part belongs to another bone than the body, the shape
// is moved to its place.
//   In:  r3 bone: the bone of the body
//        r4 keepsTree: (bool) keep the tree with which its pieces are found faster
//        r5 part: the part {+0 (2 bytes) its bone, .., +24 (2 bytes) bits, .., +88 the shape}
//        r6 pose: {.., +52 the places of the bones}
//        r7 place: gets how the shape is turned and moved: four rows of four numbers
//        r8 shapes: the list
//        r9 count: how many there are; is changed
H3_REPLACE_INT(82257268, body_shape_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kList = 10, kMoved = 12, kMovedAndTurned = 13, kTree = 27, kTurned = 28 };  // kinds of shapes
    constexpr uint32_t kKeepsTree = 0x80;
    constexpr uint32_t kUnmoved = 0x8203AAC8;  // the place of something that is neither moved nor turned
    const uint32_t bone = ctx.r3.u32, part = ctx.r5.u32, pose = ctx.r6.u32, place = ctx.r7.u32, shapes = ctx.r8.u32, count = ctx.r9.u32;
    const bool keepsTree = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 256);
    uint32_t shape = Load32(part + 88);
    if (!keepsTree && Load32(shape + 12) == kTree && (Load16(part + 24) & kKeepsTree) == 0)
        shape = Load32(shape + 20);  // what is in the tree
    const uint32_t itsBone = SignedShort(part);
    if (itsBone == bone)
    {
        if (Load32(shape + 12) == kList)
        {
            // All shapes of a list {.., +24 the shapes, 16 bytes each, +28 how many}; each one is used once more now
            uint32_t next = Load32(count);
            if (int32_t(Load32(shape + 28)) > 0)
            {
                for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shape + 28)); ++i)
                {
                    const uint32_t one = Load32(Load32(shape + 24) + i * 16);
                    Store32(shapes + next * 4, one);
                    if (Load16(one + 4) != 0)
                        Store16(one + 6, Load16(one + 6) + 1u);
                    ++next;
                }
                Store32(count, next);
            }
            StoreNoPlace(place);
            return bone;
        }
        StoreNoPlace(place);
    }
    else
    {
        // Where the part is when it is seen from the bone of the body
        const uint32_t inverse = frame.Address(80), between = frame.Address(144), moved = frame.Address(0), movedPlace = frame.Address(48);
        const uint32_t places = Load32(pose + 52), bodyPlace = bone != kNone ? places + bone * 96 + 40 : kUnmoved;
        Call(ctx, base, matrix4x3_inverse, places + itsBone * 96 + 40, inverse);
        Call(ctx, base, matrix4x3_multiply, bodyPlace, inverse, between);
        Call(ctx, base, placed_thing_get_transform, place, between);
        Copy(moved, place, 64);

        // A shape that is moved already gets both movements in one
        const uint32_t kind = Load32(shape + 12);
        if (kind == kMoved)
        {
            {
                const FourMode fourMode(ctx);
                StoreFour(movedPlace, LoadFour(movedPlace) + LoadFour(shape + 32));
            }
            const uint32_t inside = Load32(shape + 24);
            shape = NewShared(ctx, base, 48, 37);
            Call(ctx, base, sub_82621A60, shape, inside, movedPlace);
        }
        else if (kind == kMovedAndTurned)
        {
            Call(ctx, base, sub_82612760, moved, shape + 32);
            const uint32_t inside = Load32(shape + 24);
            shape = NewShared(ctx, base, 96, 37);
            Call(ctx, base, sub_82620C88, shape, inside, moved);
        }
        else
        {
            uint32_t inside = shape;
            if (kind == kTurned)
            {
                Call(ctx, base, sub_82612760, moved, shape + 48);
                inside = Load32(shape + 20);
            }
            shape = Call(ctx, base, sub_826253A0, NewShared(ctx, base, 112, 37), inside, moved);
        }
    }
    const uint32_t next = Load32(count);
    Store32(count, next + 1);
    Store32(shapes + next * 4, shape);
    return itsBone == bone ? bone : shape;
})

// Makes a body of the physics library for some parts of an object's model.
//   In:  r3 bodies: the bodies of an object {.., +4 bits, +8 the object, ..}
//        r4 model: {.., +8 the place of the object, .., +72 its physics {.., +92 the parts, 176 bytes each}, .., +80 the places of the
//          bones, 52 bytes each}
//        r5 choice: is handed on
//        r6 materials: the kinds of collisions
//        r7 which: is handed on
//        r8 kinds: for each part how it moves (a byte): 6 only by the game, 7 not at all, ..
//        r9 whole: is handed on
//        r10 made: gets {+0 the body, +4 the numbers of its parts, .., +68 how many, +72 .. +74 bytes}
//   Out: r3 = (bool) it has worked
H3_REPLACE_INT(82256920, object_make_body, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kByGame = 6, kNotAtAll = 7 };  // how a body moves
    constexpr uint32_t kIsVehicle = 1, kHasNoWeight = 1, kIsQuiet = 2, kKeepsUpright = 0x40, kIsSpecial = 0x200;
    const uint32_t bodies = ctx.r3.u32, model = ctx.r4.u32, choice = ctx.r5.u32, materials = ctx.r6.u32, which = ctx.r7.u32, kinds = ctx.r8.u32,
                   whole = ctx.r9.u32, made = ctx.r10.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t specialAt = frame.Address(66), hasNoteAt = frame.Address(64), staysAt = frame.Address(65), noteAt = frame.Address(67);
    const uint32_t countAt = frame.Address(68), weightAt = frame.Address(72), middle = frame.Address(80), parts = frame.Address(144),
                   spread = frame.Address(208), place = frame.Address(256);
    // Join the shapes of the parts, and find their middle and how the weight is spread
    Store32(frame.Address(4), weightAt);
    Store32(frame.Address(12), middle);
    Store32(frame.Address(20), spread);
    Store32(frame.Address(28), staysAt);
    Store32(frame.Address(36), materials);
    Store32(frame.Address(44), noteAt);
    Store32(frame.Address(52), specialAt);
    Store32(frame.Address(60), hasNoteAt);
    Store32(countAt, 0);
    Store8(staysAt, 0);
    Store8(noteAt, 1);
    Store8(specialAt, 0);
    Store8(hasNoteAt, 0);
    const uint32_t shape = Call(ctx, base, body_make_shape, bodies, model, kinds, parts, countAt, whole, choice, which);
    if (shape == 0)
        return 0;

    // The first of its parts decides for the whole body how it moves and what it can hit
    const uint32_t firstPart = Signed8(Load8(parts)), physics = Load32(model + 72), part = Load32(physics + 92) + firstPart * 176;
    const uint32_t moves = Load8(staysAt) != 0 ? uint32_t(kNotAtAll) : Signed8(Load8(kinds + firstPart));
    const uint32_t impactKind = Call(ctx, base, object_impact_kind_get, bodies, model, Load32(materials), moves);
    const uint32_t keepsUpright = moves - 1 <= 4 ? uint32_t((Load16(part + 24) & kKeepsUpright) != 0) : 0;
    // Where it is: at the bone of that part, or where the object is
    const uint32_t bone = SignedShort(part);
    Call(ctx, base, placed_thing_get_transform, place, bone == kNone ? model + 8 : Load32(model + 80) + bone * 52);
    // What the library wants to know about the body
    const uint32_t bits = Load16(part + 24);
    const bool hasNoWeight = (bits & kHasNoWeight) != 0 || (ShiftBit(Load8(ObjectEntry(ctx, Load32(bodies + 8)) + 3)) & (1u << kIsVehicle)) != 0;
    const bool isMovedByGame = moves == kNotAtAll || moves == kByGame;

    const double scale = Real(Load32(model + 72) + 20), one = Real(kOne);
    Store8(frame.Address(39), hasNoWeight);
    Store32(frame.Address(28), impactKind);
    Store32(frame.Address(12), moves);
    Store32(frame.Address(20), place);
    Store8(frame.Address(47), uint32_t((bits & kIsQuiet) != 0));
    ctx.f1.f64 = scale == 0 || scale != scale ? one : scale;
    ctx.f2.f64 = one;
    ctx.f3.f64 = Real(kZero);
    ctx.f4.f64 = Real(weightAt);
    ctx.f5.f64 = Real(part + 36);
    ctx.f6.f64 = Real(part + 40);
    const uint32_t body = Call(ctx, base, body_make, bodies, shape, 0u, uint32_t(isMovedByGame), middle, 0u, 0u, spread);
    // The body holds its shape itself now. Write down which parts it is made of
    Release(ctx, base, shape);

    const uint32_t count = Load32(countAt);
    Store32(made, body);
    Call(ctx, base, memory_copy, made + 4, parts, count);
    Store32(made + 68, count);
    Store8(made + 73, keepsUpright);
    Store8(made + 72, Load8(noteAt));
    Store8(made + 74, Load8(hasNoteAt));
    if (keepsUpright != 0)
        if (const uint32_t bodyMoves = Load8(body + 168); bodyMoves != kNotAtAll && bodyMoves != kByGame)
        {
            // No force can turn it: one over its resistance to turning is 0 in all directions
            const uint32_t turns = frame.Address(96);
            for (uint32_t i = 0; i < 48; i += 16)
                StoreFour(turns + i, FourZeros());
            Call(ctx, base, sub_826491D0, body, turns);
        }
    if (Load8(specialAt) != 0)
        Store32(bodies + 4, Load32(bodies + 4) | kIsSpecial);
    return 1;
})

// Makes the world of the physics library, in which all bodies are, with the size, the accuracy and the rules of the game.
//   Out: r3 = nothing of use
H3_REPLACE_INT(821BB300, physics_world_create, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMargin = 0x82058810, kLowest = 0x82000B24, kHighest = 0x82024904;  // 64, -2000 and 2000
    constexpr uint32_t kShortestStep = 0x8275DD10, kSettings = 0x8275DD14, kStepTime = 0x8275DD28, kIsCareful = 0x8275DD2D, kRestSpeed = 0x8275DD3C;
    constexpr uint32_t kMessages = 0x827CE568;            // tells about mistakes in the use of the library
    constexpr uint32_t kSlowWarning = 0xAD000061;         // a message that isn't wanted
    constexpr uint32_t kListenerFunctions[] = { 0x82040638, 0x82040648, 0x82040650 };
    constexpr uint32_t kActionCount = 2048, kPairCount = 4096;
    GuestFrame frame(ctx, base, 320);
    const uint32_t touches = Call(ctx, base, touch_table_create);

    // How the world shall be {.., +16 gravity, .., +48 and +64 its corners, +80 how long a step takes at least (0.0328 s, about 1/30), ..,
    // +100 how long a step takes, .., +172 0.02 s, ..}
    const uint32_t about = frame.Address(64), flag = frame.Address(0);
    Call(ctx, base, sub_8263C890, about);
    {
        const float margin = LoadFloat(kMargin), low = LoadFloat(kLowest), high = LoadFloat(kHighest);
        const FourMode fourMode(ctx);
        const Four margins = MakeFour(margin, margin, margin, 0);
        StoreFour(about + 16, FourZeros());
        StoreFour(about + 48, MakeFour(low, low, low, 0) - margins);
        StoreFour(about + 64, MakeFour(high, high, high, 0) + margins);
    }
    Call(ctx, base, sub_8263C738, about, 7u);
    Store8(about + 181, 2);
    Store8(about + 112, 2);
    StoreFloat(about + 80, Real(kShortestStep));
    Store8(about + 167, 0);
    const uint32_t memorySlot = Load32(kPhysicsMemorySlot);
    Store8(about + 40, 3);
    StoreFloat(about + 92, Real(kRestSpeed));
    StoreFloat(about + 148, Real(kSettings));
    StoreFloat(about + 100, Real(TlsSlot(ctx, kGameTime) + 8));
    StoreFloat(about + 36, Real(kLargest));
    StoreFloat(about + 172, Real(kStepTime));
    Store8(about + 145, Load8(kIsCareful));
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, memorySlot);
    const uint32_t newWorld = Call(ctx, base, havok_memory_allocate, memory, 800u, 45u);
    Store16(newWorld + 4, 800);
    uint32_t made = 0;
    {
        // A hook of ours (hooks/havok_world.cpp) knows this call by its place and makes the times of a step fit to 60 ticks a second
        const h3::native::ComesFrom place(ctx, 0x821BB454);
        made = Call(ctx, base, sub_82642058, newWorld, about, 0x9E35u);
    }
    Store8(flag, 0);
    const uint32_t messages = Load32(kMessages);
    Store32(kHavokWorld, made);
    CallMethod(ctx, base, messages, 12, kSlowWarning, uint32_t(Load8(flag)));
    Call(ctx, base, sub_8263E5A8, Load32(kHavokWorld));

    // Somebody who is told when bodies touch
    const uint32_t listener = NewShared(ctx, base, 48, 12);
    Call(ctx, base, sub_8264F888, listener, Load32(kHavokWorld), 0u);
    Store32(listener, kListenerFunctions[0]);
    Store32(listener + 8, kListenerFunctions[1]);
    Store32(listener + 12, kListenerFunctions[2]);
    Call(ctx, base, sub_8263D020, Load32(kHavokWorld), listener);
    Release(ctx, base, listener);

    // Take the memory for its lists now, not while the game is played
    const uint32_t lists = Load32(Load32(kHavokWorld) + 84);
    MakeRoom(ctx, base, lists + 112, kActionCount, 16);
    for (uint32_t i = 0; i < 3; ++i)
        MakeRoom(ctx, base, lists + 124 + i * 12, kPairCount, 4);
    Call(ctx, base, physics_body_set_note_1, Load32(Load32(kHavokWorld) + 36), kNone);
    Store8(flag, 1);
    Call(ctx, base, sub_82643ED8, Load32(kHavokWorld), touches, uint32_t(Load8(flag)), 0u, 1u);
    Release(ctx, base, touches);
    return Call(ctx, base, physics_world_clear, Load32(Load32(kHavokWorld) + 112));
})
