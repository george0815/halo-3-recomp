// Bodies for the physics library that are made out of the walls of a model, free places for things, balls that touch triangles, pieces of glass
// that hang together, and the lists for the quick search for objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(8219E158, box_grow_by_box);
H3_GAME_FUNCTION(821C1520, physics_holder_end);
H3_GAME_FUNCTION(82250FD0, contacts_add);
H3_GAME_FUNCTION(822565D0, object_make_bodies);
H3_GAME_FUNCTION(822583E8, body_make);
H3_GAME_FUNCTION(8225DAC0, shapes_get_distance);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225F460, mesh_shape_construct);
H3_GAME_FUNCTION(82332EC0, object_broadphase_note_all_objects);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
H3_GAME_FUNCTION(8260C180, havok_array_reserve);
H3_GAME_FUNCTION(82620A10, havok_mopp_shape_construct);
PPC_EXTERN_FUNC(sub_8260A6D8);
PPC_EXTERN_FUNC(sub_82611A10);
PPC_EXTERN_FUNC(sub_82620C88);
H3_GAME_FUNCTION(82623088, havok_sphere_new);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);
H3_GAME_FUNCTION(8263D638, havok_world_remove_phantom);
H3_GAME_FUNCTION(8263E6F0, havok_world_add_phantom);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);
H3_GAME_FUNCTION(8264B350, havok_shape_phantom_set_transform);
PPC_EXTERN_FUNC(sub_82680808);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::AllOf;
    using h3::native::Call;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::FourZeros;
    using h3::native::GuestFrame;
    using h3::native::LoadFour;
    using h3::native::StoreFour;
    using h3::native::vars::kBroadphasePointer;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kPhysicsMemory = 0x827CE55C;   // which of a thread's values is its memory for the physics library
    constexpr uint32_t kStructurePieces = 0x827CF64C; // for each thread and part of the level: the kinds of its built-in things, 184 bytes each
    constexpr uint32_t kScenario = 0x827CFF08;        // the tag that everything else is reached from
    constexpr uint32_t kLoadedParts = 0x828A1ECC;     // which parts of the level are loaded, one bit for each
    constexpr uint32_t kWorld = 0x828A1F04;           // the world of the physics library
    constexpr uint32_t kSkin = 0x8275DD20;            // how far shapes are kept from each other
    constexpr uint32_t kMatrixBytes = 52;             // {scale, forward, left, up, position}

    // What the memory of the physics library is used for
    enum MemoryUse : uint32_t { kForLists = 21, kForShapes = 37, kForStandIns = 47 };

    uint32_t PhysicsMemory(PPCContext& ctx, uint8_t* base) { return Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemory)); }

    // Memory for an object of the library {its functions, +4 (2 bytes) its size, +6 (2 bytes) how many use it, ..}
    uint32_t NewShared(PPCContext& ctx, uint8_t* base, uint32_t size, uint32_t use)
    {
        const uint32_t object = Call(ctx, base, havok_memory_allocate, PhysicsMemory(ctx, base), size, use);
        Store16(object + 4, size);
        return object;
    }
    // One less uses an object of the library. The last one deletes it, unless it lies in the level's file. What has no size isn't counted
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

    // ---- lists of the physics library: {where the entries are, +4 how many, +8 for how many there is room} ----

    constexpr uint32_t kIsNotOwned = 0x80000000;  // a bit of the room: the memory isn't the list's own, so the list doesn't free it

    // Frees the memory of a list, if it is its own
    void FreeList(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t entrySize)
    {
        const uint32_t room = Load32(list + 8);
        if ((room & kIsNotOwned) != 0)
            return;
        const uint32_t memory = PhysicsMemory(ctx, base);
        Call(ctx, base, havok_memory_free, memory, Load32(list), (room & 0x3FFFFFFF) * entrySize, uint32_t(kForLists));
    }
    // From now on the entries of a list lie in another place, where there is room for so many
    void MoveList(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t home, uint32_t entrySize, uint32_t room)
    {
        const uint32_t count = Load32(list + 4);
        Call(ctx, base, memory_copy, home, Load32(list), count * entrySize);
        FreeList(ctx, base, list, entrySize);
        Store32(list, home);
        Store32(list + 4, count);
        Store32(list + 8, kIsNotOwned | room);
    }
}

// A new part of the level is loaded: makes the quick search for objects anew, for the whole space that all loaded parts take. The physics library
// makes its own lists for that; they are moved into the game's state, so that they are part of a saved game.
//   In:  r3 newParts: the parts of the level that are loaded in addition, one bit for each
//   Out: r3 = a leftover
H3_REPLACE_INT(82332940, object_broadphase_initialize_for_new_structure_bsp, {
    constexpr uint32_t kEmptyBox = 0x827C5D34;  // a box with nothing in it
    constexpr uint32_t kFar = 0x82058810;       // 64
    constexpr uint32_t kMostParts = 16, kPartSize = 108, kBoxOfPart = 60;
    // The search itself, 0x321D0 bytes. First what the library knows: its functions, .., the nodes, the ends of all boxes on each axis,
    // how many markers there are and which. Behind that the room for all these lists, and what the game notes about each object
    constexpr uint32_t kNodes = 112, kEnds = 124, kMarkerCount = 160, kMarkers = 168, kNodeRoom = 176, kEndRoom = 0x80B0;
    constexpr uint32_t kObjectNotes = 0x140B0, kObjectNotesAt = 0x220B0, kMarkerRoom = 0x220B4, kMarkerListRoom = 0x221B4;
    constexpr uint32_t kWholeBox = 0x321B4, kIsMade = 0x321CC, kSearchSize = 0x321D0;
    constexpr uint32_t kMostObjects = 2048, kNoteSize = 28, kNodeSize = 16, kMostEnds = 4096, kEndSize = 4, kMarkerSize = 16;
    const uint32_t newParts = ctx.r3.u32, search = TlsSlot(ctx, tls::kObjectBroadphase), box = search + kWholeBox;
    GuestFrame frame(ctx, base, 208);
    Call(ctx, base, memory_fill, search, 0u, kSearchSize);

    // The box around all parts of the level {the lowest and the highest x, the same for y and z}
    const uint32_t parts = Load32(kLoadedParts) | newParts;
    Copy(box, kEmptyBox, 24);
    for (uint32_t i = 0; i < kMostParts; ++i)
        if ((ShiftBit(i) & parts) != 0)
            Call(ctx, base, box_grow_by_box, box, TagData(Load32(Load32(Load32(kScenario) + 24) + i * kPartSize + 12)) + kBoxOfPart);

    // A bit more on all sides
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t low = frame.Address(0), more = frame.Address(16), high = frame.Address(32);
    const uint32_t lowest = frame.Address(48), highest = frame.Address(64);
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        StoreFloat(low + axis * 4, Real(box + axis * 8));
        StoreFloat(high + axis * 4, Real(box + axis * 8 + 4));
        StoreFloat(more + axis * 4, Real(kFar));
    }
    for (const uint32_t numbers : { low, more, high })
        StoreFloat(numbers + 12, Real(kZero));
    {
        FourMode fourMode(ctx);
        StoreFour(lowest, LoadFour(low) - LoadFour(more));
        StoreFour(highest, LoadFour(high) + LoadFour(more));
    }

    // The library sets up its part
    Store8(search + kIsMade, 1);
    if (search != 0)
        Call(ctx, base, sub_82680808, search, lowest, highest, 16u);
    Store32(kBroadphasePointer, Load32(search));  // a saved game can't keep the address of the functions

    // Nothing is known about any object yet
    const uint32_t notes = search + kObjectNotes;
    for (uint32_t i = 0; i < kMostObjects; ++i)
    {
        SetToZero(notes + i * kNoteSize, 24);
        Store32(notes + i * kNoteSize + 24, kNone);
    }
    Store32(search + kObjectNotesAt, notes);

    // Its lists go into the game's state
    MoveList(ctx, base, search + kNodes, search + kNodeRoom, kNodeSize, kMostObjects);
    for (uint32_t axis = 0; axis < 3; ++axis)
        MoveList(ctx, base, search + kEnds + axis * 12, search + kEndRoom + axis * kMostEnds * kEndSize, kEndSize, kMostEnds);
    Call(ctx, base, memory_copy, search + kMarkerRoom, Load32(search + kMarkers), Load32(search + kMarkerCount) * kMarkerSize);
    const uint32_t oldMarkers = Load32(search + kMarkers);
    Call(ctx, base, sub_8260A6D8, PhysicsMemory(ctx, base), oldMarkers);
    Store32(search + kMarkers, search + kMarkerRoom);
    // Each marker has a list, too {.., +4 the list}, which is still empty
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(search + kMarkerCount)); ++i)
    {
        const uint32_t list = Load32(search + kMarkers) + i * kMarkerSize + 4;
        FreeList(ctx, base, list, 2);
        Store32(list, search + kMarkerListRoom + i * kMostObjects * 2);
        Store32(list + 4, 0);
        Store32(list + 8, kIsNotOwned | kMostObjects);
    }
    return Call(ctx, base, object_broadphase_note_all_objects);
})

// Makes the bodies of an object that has no physics model, such as a rock or a wall that can break: each part of its collision model becomes a
// body that never moves by itself. An object with a physics model gets its bodies from that.
//   In:  r3 physics: the object's physics {.., +8 the object, +12 (byte), .., +14 (byte), .., +32 the list of its bodies, 72 bytes each}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82255E60, object_make_bodies_out_of_walls, {
    constexpr uint32_t kTreeFunctions = 0x8200139C;  // the functions of a shape with a tree for a quick search, which can have any size
    constexpr uint32_t kCollisionModel = 28, kPhysicsModel = 60;
    constexpr uint32_t kHasLongParts = 1 << 11, kBodySize = 72, kMovedByGame = 7;
    const uint32_t physics = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    Store32(frame.Address(76), Load32(ctx.r13.u32));
    const uint32_t data = Data(ctx, Load32(physics + 8));
    ppc::FlushModeOff flushModeOff(ctx);
    const double scale = Real(data + 144);
    StoreFloat(frame.Address(68), scale);
    const uint32_t tag = TagData(Load32(data)), modelTag = Load32(tag + 64);
    const bool hasOnlyWalls = modelTag != kNone && Load32(TagData(modelTag) + kPhysicsModel) == kNone
        && Load32(TagData(modelTag) + kCollisionModel) != kNone;
    if (!hasOnlyWalls)
    {
        const uint32_t made = Call(ctx, base, object_make_bodies, physics, 1u, 0u);
        Store8(physics + 14, made);
        return made;
    }

    // How each part of the model looks now: one byte for each, behind 8 bytes for each
    const uint32_t model = TagData(modelTag);
    const int32_t size = Short(data + 318) - ((Load32(data + 4) & kHasLongParts) != 0 ? 16 : 0), parts = size / 10;
    const uint32_t looks = data + uint32_t(Short(data + 320)) + uint32_t(parts) * 8;
    Store32(frame.Address(80), uint32_t(parts));
    Store32(frame.Address(72), looks);

    // The walls of a part {.., +4 how many surfaces, +8 those {(2 bytes) at which bone, ..}, .., +16 how many meshes, +20 those}, or 0
    const auto FindWalls = [&](int32_t part) -> uint32_t {
        const uint32_t about = Load32(model + 164) + uint32_t(part) * 20;  // {.., +4 (byte) which part of the walls, .., +12 its looks}
        const int32_t look = Byte(looks + uint32_t(part)), partOfWalls = look != -1 ? Byte(about + 4) : -1;
        if (partOfWalls == -1)
            return 0;
        const int32_t lookOfWalls = Byte(Load32(about + 12) + uint32_t(look) * 8 + 5);
        if (lookOfWalls == -1)
            return 0;
        const uint32_t partsOfWalls = Load32(TagData(Load32(model + kCollisionModel)) + 36);
        const uint32_t walls = Load32(partsOfWalls + uint32_t(partOfWalls) * 16 + 8) + uint32_t(lookOfWalls) * 40;
        return Load32(walls + 4) != 0 && Load32(walls + 16) != 0 ? walls : 0;
    };
    // The shape for a mesh. It is ready in the level's file, but only for the usual size. For another size it has to be made
    const auto MakeShape = [&](uint32_t mesh) {
        if (scale == Real(kOne))
        {
            const uint32_t shape = mesh + 80;
            if (Load16(shape + 4) != 0)
                Store16(shape + 6, Load16(shape + 6) + 1);
            return shape;
        }
        const uint32_t middle = frame.Address(144), extent = frame.Address(160);
        {
            FourMode fourMode(ctx);
            StoreFour(middle, LoadFour(mesh + 32) * AllOf(float(scale)));
            StoreFour(extent, LoadFour(mesh + 48) * AllOf(float(scale)));
        }
        const uint32_t memory = NewShared(ctx, base, 80, kForShapes);
        Store32(frame.Address(12), extent);
        Store32(frame.Address(4), middle);
        ctx.f1.f64 = scale;
        const uint32_t triangles = Call(ctx, base, mesh_shape_construct, memory, 1u, Load32(mesh + 68), kNone, kNone, Load32(tag + 64));
        // Around it the tree for the quick search, which is the same for each size
        const uint32_t tree = NewShared(ctx, base, 32, kForShapes);
        Call(ctx, base, havok_mopp_shape_construct, tree, triangles, Load32(mesh + 104));
        StoreFloat(tree + 28, scale);
        Store32(tree, kTreeFunctions);
        Release(ctx, base, triangles);
        return tree;
    };

    const uint32_t bodies = frame.Address(352);
    uint32_t count = 0;
    for (int32_t part = 0; part < parts; ++part)
    {
        const uint32_t walls = FindWalls(part);
        if (walls == 0)
            continue;
        const uint32_t surfaces = Load32(walls + 8), mesh = Load32(walls + 20), nothing = frame.Address(112);
        SetToZero(nothing, 16);
        const uint32_t shape = MakeShape(mesh);
        // It can't be turned by a push
        for (uint32_t row = 0; row < 48; row += 16)
            StoreFour(frame.Address(176 + row), LoadFour(nothing));

        // Where it is: at a bone, or where the object is
        uint32_t place = frame.Address(288);
        if (const int32_t bone = Short(surfaces); bone == -1)
            Call(ctx, base, object_get_world_matrix, Load32(physics + 8), place);
        else
        {
            const uint32_t dataNow = Data(ctx, Load32(physics + 8));
            place = dataNow + uint32_t(Short(dataNow + 316) + bone * int32_t(kMatrixBytes));
        }
        Call(ctx, base, placed_thing_get_transform, frame.Address(224), place);

        // More arguments than there are registers for: how it moves, its place, what it meets, two bytes
        const uint32_t middleOfWeight = frame.Address(128);
        SetToZero(frame.Address(96), 16);
        Store32(frame.Address(20), frame.Address(224));
        Store8(frame.Address(47), 0);
        Store8(frame.Address(39), 1);
        Store32(frame.Address(12), kMovedByGame);
        Store32(frame.Address(28), 1);
        StoreFour(middleOfWeight, LoadFour(frame.Address(96)));
        ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = Real(kOne);
        ctx.f5.f64 = ctx.f6.f64 = Real(kZero);
        const uint32_t body = Call(ctx, base, body_make, physics, shape, 0u, 1u, middleOfWeight, 0u, 0u, frame.Address(176));
        Store32(bodies + count * 4, body);
        ++count;
        Release(ctx, base, shape);
    }
    if (count == 0)
        return ctx.r3.u32;

    // Add them all to the object's physics
    Store8(frame.Address(64), 0xFF);  // no kind
    if (int32_t(Load32(physics + 40) & 0x3FFFFFFF) < int32_t(count))
        Call(ctx, base, havok_array_reserve, physics + 32, count, kBodySize);
    for (uint32_t i = 0; i < count; ++i)
        Call(ctx, base, contacts_add, physics, Load32(bodies + i * 4), frame.Address(64), 1u, 1u, 1u, 0u);
    Store8(physics + 12, 0);
    return ctx.r3.u32;
})

// Looks for a place where a body isn't inside of something else: the given one, or a bit further in a direction. For this a stand-in with the same
// shape is put into the world of the physics library, and is taken out again at the end.
//   In:  r3 body: the body {.., +8 its object, .., +32 {.., +64 the library's body {.., +16 its shape}}}
//        r6 place: the first place to try, a matrix
//        r7 way: how far it may be moved, three numbers. It tries 0, 1 and 2 thirds of that
//        r9 thirdsAt: gets how many thirds it had to be moved
//        r10 found: gets the place, a matrix
//        r4, r5 and r8 aren't used
//   Out: r3 = 1 if there is such a place
// (name unconfirmed)
H3_REPLACE_INT(82255820, body_find_free_place, {
    constexpr uint32_t kNoteHit = 0x82040450;     // the functions of something that only notes that there was a hit
    constexpr uint32_t kThird = 0x820008D8, kWhatBlocks = 0x82F03BAC;
    constexpr uint32_t kStandInSize = 320, kCollectHits = 56;
    constexpr int32_t kTests = 3;
    const uint32_t body = ctx.r3.u32, place = ctx.r6.u32, way = ctx.r7.u32, thirdsAt = ctx.r9.u32, found = ctx.r10.u32;
    GuestFrame frame(ctx, base, 368);
    const uint32_t hits = frame.Address(0), step = frame.Address(16), tried = frame.Address(96);
    // The stand-in has the same shape, and doesn't hit the object itself
    const uint32_t original = Load32(Load32(body + 32) + 64);
    Call(ctx, base, placed_thing_get_transform, frame.Address(160), place);
    const uint32_t memory = NewShared(ctx, base, kStandInSize, kForStandIns);
    const uint32_t ignored = 2 | (Load32(body + 8) + 1) << 16;
    const uint32_t standIn = Call(ctx, base, havok_shape_phantom_new, memory, Load32(original + 16), frame.Address(160), ignored);

    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(step + axis, Real(way + axis));
    StoreFloat(step + 12, zero);
    Call(ctx, base, havok_world_add_phantom, Load32(kWorld), standIn);
    // The place as the library wants it: four rows of four numbers. The rows are made here first
    constexpr uint32_t kRowAt[] = {64, 32, 80, 48};
    for (const uint32_t row : kRowAt)
        StoreFloat(frame.Address(row + 12), zero);
    Store32(hits, kNoteHit);
    const Four whole = LoadFour(step);

    uint32_t isFound = 0;
    for (int32_t thirds = 0; thirds < kTests; ++thirds)
    {
        for (uint32_t row = 0; row < 4; ++row)
        {
            for (uint32_t axis = 0; axis < 3; ++axis)
                StoreFloat(frame.Address(kRowAt[row] + axis * 4), Real(place + 4 + row * 12 + axis * 4));
            StoreFour(tried + row * 16, LoadFour(frame.Address(kRowAt[row])));
        }
        if (thirds > 0)
        {
            // Move it a bit further
            Store64(step, uint64_t(int64_t(thirds)));
            const double part = Single(Single(double(thirds)) * Real(kThird));
            StoreFloat(frame.Address(8), part);
            FourMode fourMode(ctx);
            StoreFour(tried + 48, whole * AllOf(float(part)) + LoadFour(tried + 48));
        }
        // Does it touch anything there? And isn't it behind a wall?
        Store8(hits + 4, 0);
        Call(ctx, base, havok_shape_phantom_set_transform, standIn, tried);
        CallMethod(ctx, base, standIn, kCollectHits, hits);
        if (Load8(hits + 4) != 0)
            continue;
        const h3::native::Whole what{ Load64(kWhatBlocks) };
        if (True(Call(ctx, base, place_is_blocked, what, tried + 48, Load32(body + 8), kNone, 0u)))
            continue;

        // A free place
        StoreFloat(found, Real(kOne));
        Store32(thirdsAt, uint32_t(thirds));
        for (uint32_t row = 0; row < 4; ++row)
            for (uint32_t axis = 0; axis < 3; ++axis)
                StoreFloat(found + 4 + row * 12 + axis * 4, Real(tried + row * 16 + axis * 4));
        isFound = 1;
        break;
    }
    Call(ctx, base, havok_world_remove_phantom, Load32(kWorld), standIn);
    Call(ctx, base, havok_reference_remove, standIn);
    return isFound;
})

// Does a ball touch a triangle? And where is the triangle, seen from the ball?
//   In:  r3 middle: the middle of the ball, three numbers
//        r5, r6 and r7: the three corners of the triangle
//        r8 wayAt: gets the direction to the triangle, three numbers
//        r9 distanceAt: gets how far that is
//        f1 radius: how large the ball is
//   Out: r3 = (byte) 1 if it touches
// (name unconfirmed)
H3_REPLACE_INT(8225D8F8, ball_touches_triangle, {
    constexpr uint32_t kTriangleFunctions = 0x82015624, kShapeFunctions = 0x82014854;
    constexpr uint32_t kTriangle = 5;  // the kind of a shape
    const uint32_t middle = ctx.r3.u32, corners[] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 }, wayAt = ctx.r8.u32, distanceAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t ball = frame.Address(16), triangle = frame.Address(80), place = frame.Address(176), movedBall = frame.Address(240);
    const double zero = Real(kZero), one = Real(kOne);
    const auto StorePoint = [&](uint32_t to, uint32_t from) {
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(to + axis, Real(from + axis));
        StoreFloat(to + 12, zero);
    };

    // The ball's place: not turned, only moved
    StorePoint(ball, middle);
    StoreFour(place + 48, LoadFour(ball));
    for (uint32_t row = 0; row < 3; ++row)
    {
        StoreFour(place + row * 16, FourZeros());
        StoreFloat(place + row * 20, one);
    }
    // The corners as the library wants them: four numbers each
    constexpr uint32_t kCornerAt[] = {48, 64, 0};
    for (uint32_t i = 0; i < 3; ++i)
        StorePoint(frame.Address(kCornerAt[i]), corners[i]);
    Call(ctx, base, havok_sphere_new, ball);  // f1 is still the radius
    Call(ctx, base, sub_82620C88, movedBall, ball, place);

    // The triangle is made here by hand {its functions, .., +6 (2 bytes) how many use it, +8 a note, +12 its kind, +16 its skin, ..,
    // +32 the corners}
    const double skin = Real(kSkin);
    StoreFloat(triangle + 16, skin);
    Store16(triangle + 6, 1);
    Store32(triangle, kTriangleFunctions);
    Store32(triangle + 12, kTriangle);
    Store32(triangle + 8, 0);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFour(triangle + 32 + i * 16, LoadFour(frame.Address(kCornerAt[i])));
    StoreFour(triangle + 80, FourZeros());
    Store16(triangle + 20, 0);
    Store8(triangle + 23, 0);
    Store8(triangle + 22, 6);
    ctx.f1.f64 = skin;
    const uint32_t touches = Call(ctx, base, shapes_get_distance, movedBall, triangle, 0u, wayAt, distanceAt);

    // Neither of the two is needed any more
    Store32(triangle, kShapeFunctions);
    Call(ctx, base, physics_holder_end, movedBall + 20);
    return touches;
})

// Which triangles of the level are near a ball? The library has already listed the triangles, and the pieces that are used several times in the
// level. This function puts the triangles of a piece that are near the ball in place of the piece itself.
//   In:  r3 shape: the shape of the level
//        r4 ball: its middle and, as the fourth number, its radius
//        r5 keys: the list {where, how many, ..}; each entry says in its upper three bits what the others stand for
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8225F908, havok_level_shape_add_pieces_near_ball, {
    constexpr uint32_t kWhat = 0xE0000000, kPiece = 0x40000000, kTriangleOfPiece = 0x60000000;
    constexpr uint32_t kPartSize = 108, kPieceSize = 120, kKindSize = 184, kFindNearBall = 32;
    constexpr int32_t kMostTriangles = 8192;  // the number of the triangle and that of the piece have to fit into one entry
    const uint32_t shape = ctx.r3.u32, ball = ctx.r4.u32, keys = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t middle = frame.Address(0), movedBall = frame.Address(16), transform = frame.Address(32);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(keys + 4));)
    {
        const uint32_t key = Load32(Load32(keys) + i * 4), pieceNumber = key & 0xFFFF;
        if (key == kNone || (key & kWhat) != kPiece)
        {
            ++i;
            continue;
        }
        // The piece {a matrix, (2 bytes) its kind, .., +100 its shape, ..}
        const uint32_t part = Load32(Load32(shape + 28) + 64);
        const uint32_t partOfLevel = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 12));
        const uint32_t piece = Load32(partOfLevel + 436) + pieceNumber * kPieceSize;
        const uint32_t kinds = Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + part * 12);
        if (int32_t(Load32(kinds + uint32_t(Short(piece + 52)) * kKindSize + 80)) > kMostTriangles)
        {
            ++i;
            continue;
        }
        // Where is the ball, seen from the piece?
        const uint32_t pieceShape = Load32(piece + 100) + 80;
        StoreFour(middle, LoadFour(ball));
        Call(ctx, base, placed_thing_get_transform, transform, piece);
        Call(ctx, base, sub_82611A10, middle, transform, middle);
        // The last entry takes the place of this one, so the loop looks at the same place again
        const uint32_t before = Load32(keys + 4) - 1, list = Load32(keys);
        Store32(keys + 4, before);
        Store32(list + i * 4, Load32(list + before * 4));
        // Now the piece adds its triangles
        const double radius = Real(ball + 12);
        StoreFour(movedBall, LoadFour(middle));
        StoreFloat(movedBall + 12, radius);
        CallMethod(ctx, base, pieceShape, kFindNearBall, movedBall, keys);
        // Note for each of them to which piece it belongs
        for (uint32_t added = before; int32_t(added) < int32_t(Load32(keys + 4)); ++added)
        {
            const uint32_t entry = Load32(keys) + added * 4;
            Store32(entry, Load32(entry) << 16 | kTriangleOfPiece | pieceNumber);
        }
    }
    return ctx.r3.u32;
})

// Marks all surfaces of a pane of glass that hang together with one of them: goes from a surface over its edges to those beside it, as long as they
// belong to the same pane and to a piece that is still there.
//   In:  r3 state: what is broken of the pane {.., +8 one bit for each piece that is there}
//        r4 pane: which pane
//        r5 surface: where to begin
//        r6 shape: the glass {.., +64 the surfaces, .., +76 the edges}
//        r7 done: one bit for each surface; is changed
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8222A6B0, glass_mark_surfaces_that_hang_together, {
    // Surfaces {.., +2 (2 bytes) the first edge, .., +6 (2 bytes) which piece, +8 (2 bytes) which pane, ..}. Edges are six numbers of 2 bytes:
    // {the two corners, the next edge of the surface on the left and of the one on the right, the surface on the left, the one on the right}
    constexpr uint32_t kSurfaceSize = 12, kEdgeSize = 12;
    // The way to the surface where it is now, one step for each {(2 bytes) the surface, +2 (2 bytes) the one beside it, +4 (2 bytes) the edge,
    // +6 (byte) 1 for the first step, +7 (byte) 1 if the surface is on the right of the edge, +8 the edge's address, +12 the surface's, +16 the
    // address of the one beside it}
    constexpr uint32_t kStepSize = 20;
    const uint32_t state = ctx.r3.u32, surface = ctx.r5.u32, shape = ctx.r6.u32, done = ctx.r7.u32;
    const int32_t pane = int32_t(ctx.r4.u32);
    GuestFrame frame(ctx, base, 20560);
    const uint32_t countAt = frame.Address(0);  // how many steps
    const auto SurfaceAt = [&](int32_t which) { return Load32(shape + 64) + uint32_t(which) * kSurfaceSize; };
    const auto HasBit = [](uint32_t bits, int32_t which) { return (ShiftBit(which & 31) & Load32(bits + uint32_t(which >> 5) * 4)) != 0; };

    uint32_t step = frame.Address(4);
    Store16(step, surface);
    Store8(step + 6, 1);
    Store32(countAt, 1);
    while (true)
    {
        // A new surface: mark it, and begin with its first edge
        const int32_t which = Short(step);
        Store32(step + 12, SurfaceAt(which));
        Store16(step + 4, Load16(Load32(step + 12) + 2));
        const uint32_t word = done + uint32_t(which >> 5) * 4;
        Store32(word, ShiftBit(which & 31) | Load32(word));
        const uint32_t edges = Load32(shape + 76);
        // Look over each edge, until there is a surface to go to
        while (true)
        {
            const uint32_t edge = edges + Load16(step + 4) * kEdgeSize;
            Store32(step + 8, edge);
            const bool isRight = Short(step) == Short(edge + 10);
            Store8(step + 7, isRight);
            Store16(step + 2, Load16(edge + (isRight ? 8 : 10)));
            if (const int32_t beside = Short(step + 2); !HasBit(done, beside))
            {
                const uint32_t address = SurfaceAt(beside);
                Store32(step + 16, address);
                if (Short(address + 8) == pane && HasBit(state + 8, Short(address + 6)))
                    break;
            }
            // On to the next edge. Once around: back to the surface before, and to its next edge
            const auto NextEdge = [&] { Store16(step + 4, Load16(Load32(step + 8) + (Load8(step + 7) + 2) * 2)); };
            const auto IsAround = [&] { return Load16(step + 4) == Load16(Load32(step + 12) + 2); };
            NextEdge();
            while (IsAround())
            {
                if (Load8(step + 6) != 0)
                    return ctx.r3.u32;  // back at the beginning: that's all
                Store32(countAt, Load32(countAt) - 1);
                step -= kStepSize;
                NextEdge();
            }
        }
        // One step further
        Store32(countAt, Load32(countAt) + 1);
        Store16(step + kStepSize, Load16(step + 2));
        Store8(step + kStepSize + 6, 0);
        step += kStepSize;
    }
})
