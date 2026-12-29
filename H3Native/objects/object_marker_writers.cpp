// Markers: named places on a model, like "head" or "primary trigger" (the muzzle), and where they are in the world.
//
// A model consists of nodes (bones). Each marker hangs on one of them, so it moves with the animation. Where something is
// and how it is turned is kept in a matrix of 52 bytes: size, forward, left, up, position. Multiplying two of them gives
// "this place, as seen from that one".
//
// Which names exist, and on which node they are, is part of the model's definition (its "tag").
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CFF8, render_model_find_marker_group);
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820E0E18, zone_contains_object);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82263870, model_find_node);
H3_GAME_FUNCTION(822FAF30, animation_state_velocity_get);
H3_GAME_FUNCTION(8231ADE0, object_get_extension_owner);
H3_GAME_FUNCTION(8234B628, weapon_get_barrel_marker_name);
H3_GAME_FUNCTION(8234BA40, object_get_model_source);
H3_GAME_FUNCTION(825777B8, model_markers_get);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kMatrixBytes = 52;  // {size, forward, left, up, place}
    // A marker that was found: {+0 node (2 bytes), +4 matrix seen from the node, +56 matrix in the world, +108 radius}
    constexpr uint32_t kMarkerBytes = 112;
    constexpr uint32_t kMarkerPlace = 96;  // where in it the place in the world is
    constexpr uint32_t kIsMirrored = 0x400, kHasMoreBehindLooks = 0x800;  // flags of an object (+4)
    constexpr uint32_t kUnitTypes = 0x1003;  // the types of objects that are units (bipeds, vehicles, giants): a bit for each type
    constexpr uint32_t kCreature = 11;  // type of a creature

    // Turns the left axis (+16) of a matrix round, for an object that is seen in a mirror (a left hand made from a right one)
    void Mirror(uint32_t matrix)
    {
        for (uint32_t i = 16; i < 28; i += 4)
            StoreFloat(matrix + i, -Real(matrix + i));
    }

    // How each part of an object looks now: 8 bytes for each part. They are counted in tenths of the room behind its nodes; some objects have 16
    // bytes more there
    uint32_t LooksOf(uint32_t data)
    {
        const int32_t room = int32_t(SignedShort(data + 318)) - ((Load32(data + 4) & kHasMoreBehindLooks) != 0 ? 16 : 0);
        return data + SignedShort(data + 320) + uint32_t(room / 10) * 8;
    }

    // The matrix of one of an object's nodes, in the world
    uint32_t NodeMatrix(uint32_t data, uint32_t node)
    {
        return data + SignedShort(data + 316) + node * kMatrixBytes;
    }

    // The outermost object that carries an object, or itself
    uint32_t OutermostObject(const PPCContext& ctx, uint32_t object)
    {
        uint32_t outermost = object;
        while (object != kNone)
        {
            outermost = object;
            object = Load32(Data(ctx, object) + 16);
        }
        return outermost;
    }

    // The next one in a table after the given one, or NONE
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        if (index == kNone)
            return kNone;
        return Load16(Load32(table + 68) + Load32(table + 36) * index) << 16 | index;
    }

    // Gives the place of an object's marker with a name: "head", for example. Gives how many markers there are with it
    uint32_t GetMarkerPlace(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t name, uint32_t marker, uint32_t out)
    {
        const uint32_t found = Call(ctx, base, object_markers_get, object, name, marker, 1, 0);
        Copy(out, marker + kMarkerPlace, 12);
        return found;
    }

    // Finds all markers of an object with several names, 32 in all at most. Each name has a flag; only those are looked for whose flag is wanted
    struct NamedMarker
    {
        uint32_t flag, name;
    };
    uint32_t GetWantedMarkers(PPCContext& ctx, uint8_t* base, std::initializer_list<NamedMarker> names)
    {
        constexpr int32_t kMost = 32;
        const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, wanted = ctx.r6.u32;
        uint32_t found = 0;
        for (const NamedMarker& marker : names)
        {
            const uint32_t before = Signed16(found);
            if (int32_t(before) >= kMost)
                break;
            if ((wanted & marker.flag) == 0)
                continue;
            // Behind those that were found before
            const uint32_t more = Call(ctx, base, object_markers_get, object, marker.name, out + before * kMarkerBytes, uint32_t(kMost) - before, 0);
            found = &marker == names.begin() ? more : Signed16(before + more);
        }
        return found;
    }
}

// Finds all markers of a group on a model, and works out where each one is.
//   In:  r3 model; r4 group, or NONE; r5 how the parts look, one byte each, or 0; r7 other node numbers, or 0; r9 the object's nodes, or 0;
//          r10 1 mirrored; on the stack: +84 where to put them (112 bytes each), +92 how many at most
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(825777B8, model_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t tag = ctx.r3.u32, groupNumber = ctx.r4.u32, looks = ctx.r5.u32, otherNodes = ctx.r7.u32, nodes = ctx.r9.u32,
                   isMirrored = ctx.r10.u32;
    const uint32_t out = Load32(ctx.r1.u32 + 84);
    const int32_t most = int32_t(Load32(ctx.r1.u32 + 92));
    GuestFrame frame(ctx, base, 176);
    if (groupNumber == kNone)
        return 0;
    // A group has all markers with the same name, 36 bytes each {part, look, node, +4 place, +16 turning, +32 radius}
    const uint32_t model = TagData(tag), group = Load32(model + 64) + groupNumber * 16;
    uint32_t found = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(group + 4)); i++)
    {
        // A marker can belong to one look of a part only: skip it when the object looks different now
        const uint32_t marker = Load32(group + 8) + i * 36, part = Signed8(Load8(marker));
        if (looks != 0 && part != kNone && Load8(looks + part) != Load8(marker + 1))
            continue;
        if (int32_t(found) >= most)
            break;
        // On which node it is; this object may have other numbers for them
        const uint32_t to = out + found++ * kMarkerBytes, own = to + 4, world = to + 56;
        uint32_t node = Load8(marker + 2);
        if (otherNodes != 0)
            node = Load32(otherNodes + node * 4);
        Store16(to, node);
        // Where it is, seen from its node
        Call(ctx, base, matrix4x3_from_point_and_quaternion, own, marker + 4, marker + 16);
        // And in the world: that needs the node's own matrix. Without an object it is the one that the model has at rest
        uint32_t nodeMatrix = nodes + SignedShort(to) * kMatrixBytes;
        if (nodes == 0)
        {
            const uint32_t atRest = Load32(model + 52) + node * 96;
            nodeMatrix = frame.Address(0);
            Call(ctx, base, matrix4x3_from_point_and_quaternion, nodeMatrix, atRest + 12, atRest + 24);
        }
        Call(ctx, base, matrix4x3_multiply, nodeMatrix, own, world);
        StoreFloat(to + 108, Real(marker + 32));
        if ((isMirrored & 0xFF) != 0)
            Mirror(world);
    }
    return found;
})

// Finds an object's markers with a certain name, and where they are. Without one it gives the object's root.
//   In:  r3 object; r4 name; r5 where to put them (112 bytes each); r6 how many at most; r7 1 for its own only, else the one who carries it
//          may have them
//   Out: r3 = how many; when there is none: 1 if no name was given, else 0
// (name unconfirmed)
H3_REPLACE_INT(820FCF30, object_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, out = ctx.r5.u32, most = ctx.r6.u32, isOwnOnly = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    // A weapon can use the markers of the one who carries it
    const uint32_t source = (isOwnOnly & 0xFF) != 0 ? object : Call(ctx, base, object_get_extension_owner, object);
    uint32_t found = 0;
    if (source != kNone)
    {
        const uint32_t data = Data(ctx, source), modelTag = Load32(TagData(Load32(data)) + 64);
        if (modelTag != kNone)
        {
            // Look for the name in the model, for the parts as they look now. The last two values go over the stack
            const uint32_t drawn = Load32(TagData(modelTag) + 12), nodes = uint32_t(Load16(data + 316));
            const uint32_t howManyNodes = SignedShort(data + 314) / kMatrixBytes, isMirrored = (Load32(data + 4) & kIsMirrored) != 0 ? 1 : 0;
            const uint32_t group = Call(ctx, base, render_model_find_marker_group, drawn, name);
            Store32(frame.Address(4), out);
            Store32(frame.Address(12), Signed16(most));
            found =
                Signed16(Call(ctx, base, model_markers_get, drawn, group, LooksOf(data), kNone, 0, howManyNodes, data + Signed16(nodes), isMirrored));
        }
    }
    if (found != 0)
        return found;
    // There is none. Give the object's root instead, which is its first node, with a matrix that doesn't move or turn anything
    const uint32_t data = Data(ctx, object);
    const double zero = Real(kZero), one = Real(kOne);
    Store16(out, 0);
    for (uint32_t i = 0; i < kMatrixBytes; i += 4)
        StoreFloat(out + 4 + i, i == 0 || i == 4 || i == 20 || i == 36 ? one : zero);
    Call(ctx, base, memory_copy, out + 56, NodeMatrix(Data(ctx, object), 0), kMatrixBytes);
    StoreFloat(out + 108, zero);
    if ((Load32(data + 4) & kIsMirrored) != 0)
        Mirror(out + 56);
    // Without a name that was what the caller wanted, so it counts as one
    return name == 0 ? 1 : 0;
})

// Gives where the marker "head" is on an object.
//   In:  r3 object; r4 where to put it
//   Out: r3 = how many there are
// (name unconfirmed)
H3_REPLACE_INT(820ADEF0, object_get_head_position, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    return GetMarkerPlace(ctx, base, object, names::kHead, frame.Address(0), out);
})

// Gives where the marker "body" is on an object: at what one aims to hit it.
//   In:  r3 object; r4 where to put it
//   Out: r3 = 1 when it has one, else 0
// (name unconfirmed)
H3_REPLACE_INT(820ADF48, object_get_aim_target_position, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    return int32_t(Signed16(GetMarkerPlace(ctx, base, object, names::kBody, frame.Address(0), out))) > 0 ? 1 : 0;
})

// Works out where an object is and how it is turned in the world, also when it is attached to another one.
//   In:  r3 object {+16 what carries it, +20 on which node, +84 place, +96 forward, +108 up}; r4 where to put the matrix
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(820C9180, object_get_world_matrix, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, matrix4x3_from_forward_and_up, out, data + 96, data + 108);
    Copy(out + 40, data + 84, 12);
    // It is attached: its place is seen from one of the nodes of what carries it
    const uint32_t carrier = Load32(data + 16);
    if (carrier != kNone)
        Call(ctx, base, matrix4x3_multiply, NodeMatrix(Data(ctx, carrier), Signed8(Load8(data + 20))), out, out);
    return out;
})

// Works out where something is that scripts or the level attached to a named object, or to nothing.
//   In:  r3 record {+4 number of the object's name or 0xFFFF, +8 node's name, +12 forward, +24 up, +36 place}; r4 where to put the matrix
//   Out: r3 = 1, or 0 when that object isn't there
// (name unconfirmed)
H3_REPLACE_INT(820AC2E8, attachment_get_world_matrix, {
    const uint32_t record = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kNames = 2048, kNoName = 0xFFFF;  // so many objects can have a name
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = Load16(record + 4);
    uint32_t object = kNone, node = 0;
    if (number != kNoName)
    {
        // Which object has that name now, and which of its nodes is meant?
        if (number >= kNames)
            return 0;
        object = Load32(TlsSlot(ctx, tls::kNamedObjects) + number * 4);
        if (object == kNone)
            return 0;
        node = Call(ctx, base, model_find_node, Load32(TagData(Load32(Data(ctx, object))) + 64), Load32(record + 8));
        if (node == kNone)
            return 0;
    }
    // The matrix of the thing itself, seen from the node or from the world
    Call(ctx, base, matrix4x3_from_forward_and_up, out, record + 12, record + 24);
    Copy(out + 40, record + 36, 12);
    if (number != kNoName)
        Call(ctx, base, matrix4x3_multiply, NodeMatrix(Data(ctx, object), Signed16(node)), out, out);
    return 1;
})

// Moves everything that hangs on a node: turn the upper arm, and forearm and hand have to follow.
//   In:  r3 model {+52 nodes: 96 bytes each, +6 its first child, +8 the next one beside it}; r4 how to move it; r5 node; r7 the object's nodes
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8210B140, model_nodes_transform_below, {
    const uint32_t model = ctx.r3.u32, matrix = ctx.r4.u32, first = ctx.r5.u32, nodes = ctx.r7.u32;
    GuestFrame frame(ctx, base, 304);
    // Begin with its first child. Those that hang on one with others beside it have to wait: remember them, one byte each
    uint32_t node = Signed16(Load16(Load32(model + 52) + first * 96 + 6)), waiting = 0;
    if (node == kNone)
        return matrix;
    const uint32_t later = frame.Address(0);
    while (node != kNone)
    {
        const uint32_t own = nodes + node * kMatrixBytes, entry = Load32(model + 52) + node * 96;
        Call(ctx, base, matrix4x3_multiply, matrix, own, own);
        // Go through the tree: first to the side, then down, then back to those that wait
        const uint32_t below = Signed16(Load16(entry + 6)), beside = Signed16(Load16(entry + 8));
        if (beside != kNone)
        {
            if (below != kNone)
                Store8(later + waiting++, below);
            node = beside;
        }
        else if (below != kNone)
            node = below;
        else if (waiting > 0)
            node = Load8(later + --waiting);
        else
            break;
    }
    return ctx.r3.u32;
})

// Gives what one needs to aim at an object: head, middle, part of the level, and how fast it moves.
//   In:  r3 object; r4 where to put it {+0 head, +12 middle, +36 cluster, +40 speed}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820AFF38, object_aim_state_get, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    // If it sits in a vehicle, the vehicle's speed counts
    const uint32_t data = Data(ctx, object), outermost = OutermostObject(ctx, object), carrier = Data(ctx, outermost);
    Call(ctx, base, object_get_origin, object, out + 12);
    Call(ctx, base, object_get_velocities, outermost, out + 40, 0);
    Store32(out + 36, Load32(carrier + 28));
    // Units have a head
    const uint32_t type = Signed8(Load8(data + 154));
    if ((ShiftBit(type) & kUnitTypes) != 0)
        return Call(ctx, base, object_get_head_position, object, out);
    // A creature may have one; else its middle, as the game has noted it
    if (type == kCreature)
    {
        const uint32_t marker = frame.Address(0), found = Call(ctx, base, object_markers_get, object, names::kHead, marker, 1, 0);
        Copy(out, int32_t(Signed16(found)) > 0 ? marker + kMarkerPlace : Data(ctx, object) + 32, 12);
        return ctx.r3.u32;
    }
    // Everything else: the middle
    Copy(out, out + 12, 12);
    return ctx.r3.u32;
})

// Gives from where and to where an object looks: head, middle, forward, speed and part of the level.
//   In:  r4 object; r5 where to put it {+0 head, +12 middle, +24 forward, +36 cluster, +40 speed}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820ADD38, object_look_state_get, {
    const uint32_t object = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Its middle, and the direction in which its body points
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, object_get_origin, object, out + 12);
    Copy(out + 24, data + 96, 12);
    // Units have a head. For everything else take the middle
    if ((ShiftBit(Signed8(Load8(data + 154))) & kUnitTypes) != 0)
        Call(ctx, base, object_get_head_position, object, out);
    else
        Copy(out, out + 12, 12);
    // How fast it moves, and in which part of the level the outermost object is that carries it
    Call(ctx, base, object_get_velocities, object, out + 40, 0);
    Store32(out + 36, Load32(Data(ctx, OutermostObject(ctx, object)) + 28));
    return ctx.r3.u32;
})

// Gives where a weapon's muzzle is. With several barrels: the middle of all.
//   In:  r3 weapon; r4 which barrel of the definition; r5 where to put it
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(8234B6B0, weapon_slot_muzzle_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kMost = 64;
    GuestFrame frame(ctx, base, 7216);
    // Whose model has the marker, and what is it called? Then find all with that name
    const uint32_t object = Call(ctx, base, object_get_model_source, weapon),
                   name = Call(ctx, base, weapon_get_barrel_marker_name, weapon, Signed16(barrel)), markers = frame.Address(16);
    const uint32_t count = Signed16(Call(ctx, base, object_markers_get, object, name, markers, kMost, 0));
    if (int32_t(count) <= 0)
        return 0;
    // The average: the sum of all, divided by how many
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(count))));
    const double part = Single(Real(kOne) / Single(double(int32_t(count))));
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        double sum = Real(kZeroVector + axis);
        for (uint32_t i = 0; i < count; i++)
            sum = Single(Real(markers + i * kMarkerBytes + kMarkerPlace + axis) + sum);
        StoreFloat(out + axis, Single(sum * part));
    }
    return 1;
})

// Collects what one needs to test whether something hits an object.
//   In:  r3 where to put it {object, +4 body in the physics, +8 its matrix, +60 model, +64 collision model, +68 and +72 where these two are,
//          +76 looks of the parts, +80 nodes}; r4 object
//   Out: r3 = 1, or 0 when it has nothing that can be hit
// (name unconfirmed)
H3_REPLACE_INT(822DE920, object_collision_setup, {
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // From the object's definition to its model, and from there to the model for bumping into; both can be missing
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    if (Load32(definition + 64) == kNone)
        return 0;
    const uint32_t model = TagData(Load32(definition + 64));
    if (Load32(model + 60) == kNone)
        return 0;
    const uint32_t collision = TagData(Load32(model + 60)), looks = LooksOf(data), nodes = NodeMatrix(data, 0);
    // The object, its body in the physics, and a matrix that says where it is and how it is turned
    Store32(out, object);
    Store32(out + 4, Load32(data + 160));
    Call(ctx, base, object_get_world_matrix, object, out + 8);
    // The tags, then where they are in memory
    Store32(out + 60, Load32(definition + 64));
    Store32(out + 64, Load32(model + 60));
    Store32(out + 68, model);
    Store32(out + 72, collision);
    Store32(out + 76, looks);
    Store32(out + 80, nodes);
    return 1;
})

// Gives at which point of an object to aim: some models have special targets, such as a tank's engine.
//   In:  r3 {object, +4 which target or -1}; r4 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8233EC10, target_point_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t target = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    // First the usual point
    const uint32_t object = Load32(target), data = Data(ctx, object);
    Call(ctx, base, object_get_aim_target_position, object, out);
    // No special target is wanted, or the model doesn't have it
    const uint32_t number = SignedShort(target + 4);
    if (number == kNone)
        return ctx.r3.u32;
    const uint32_t modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
        return ctx.r3.u32;
    const uint32_t model = TagData(modelTag);
    if (int32_t(Load32(model + 148)) <= int32_t(number))
        return ctx.r3.u32;
    // The target has a name (32 bytes for each target), and one or two markers with that name
    const uint32_t markers = frame.Address(0),
                   found = Signed16(Call(ctx, base, object_markers_get, object, Load32(Load32(model + 152) + number * 32), markers, 2, 0));
    const uint32_t place = markers + kMarkerPlace;
    if (int32_t(found) > 1)
    {
        // Two markers: the middle between them
        const double half = Real(kHalf);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + i, Single(Single(Real(place + kMarkerBytes + i) + Real(place + i)) * half));
    }
    else if (int32_t(found) > 0)
        Copy(out, place, 12);
    return ctx.r3.u32;
})

// Gives where the heads of all players are.
//   In:  r3 where to put them, 16 at most (12 bytes each)
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(823637D8, player_head_positions_get, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kMost = 16;
    GuestFrame frame(ctx, base, 176);
    uint32_t count = 0;
    for (uint32_t player = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kPlayers), kNone); player != kNone && count < kMost;
        player = NextHandle(ctx, base, TlsSlot(ctx, tls::kPlayers), player))
    {
        // A player without a body is dead, or not in the game yet
        const uint32_t unit = Load32(TlsElement(ctx, tls::kPlayers, player, 880) + 40);
        if (unit != kNone)
            GetMarkerPlace(ctx, base, unit, names::kHead, frame.Address(0), out + count++ * 12);
    }
    return count;
})

// Gives how fast an animation moves a character ahead and turns it. Two can play at once: the second one goes first.
//   In:  r3 animations {+0 and +52 one each: +0 which, +10 its number, +17 whether it plays}; r5 where to put the speed; r6 where to put the
//          turning
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820E1CE8, animation_layers_velocity_get, {
    const uint32_t animations = ctx.r3.u32, speedAt = ctx.r5.u32, turningAt = ctx.r6.u32;
    constexpr uint32_t kSecond = 52, kNumbers = 0x8000;
    const auto Plays = [](uint32_t state) { return Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < kNumbers; };
    if (Plays(animations + kSecond))
        return Call(ctx, base, animation_state_velocity_get, animations + kSecond, speedAt, turningAt);
    if (Plays(animations))
        return Call(ctx, base, animation_state_velocity_get, animations, speedAt, turningAt);
    // None: it doesn't move
    Store32(turningAt, Load32(kZero));
    Copy(speedAt, kZeroVector, 12);
    return ctx.r3.u32;
})

// Whether an object is in a trigger volume that kills. So that this isn't too much work, each object only looks at one volume in each tick.
//   In:  r3 object; r4 where to put whether it is still in a safe place, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E0CC8, object_zone_turn_check, {
    const uint32_t object = ctx.r3.u32, isSafeAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t level = Load32(kScenario);
    // The object's number is added, so that not all look at the same time
    const auto Turn = [&](uint32_t count) { return int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) + (object & 0xFFFF)) % int32_t(count); };
    // Whether it is in a volume of one of the level's two lists {+1164 how many kill, +1168 which, +1176 how many are safe, +1180 which}
    const auto IsInside = [&](uint32_t list, uint32_t i) {
        const uint32_t volume = SignedShort(Load32(level + list) + i * 2);
        return volume == kNone ? 0u : Call(ctx, base, zone_contains_object, volume, object);
    };
    uint32_t isInKiller = 0;
    if (const uint32_t killers = Load32(level + 1164); int32_t(killers) > 0)
    {
        // Scripts can turn volumes off: one bit for each. >> 5 picks the word (32 bits in each), & 31 the bit
        const uint32_t turn = uint32_t(Turn(killers)), word = Load32(TlsSlot(ctx, tls::kKillVolumes) + uint32_t(int32_t(turn) >> 5) * 4);
        if ((word & ShiftBit(turn & 31)) == 0)
            isInKiller = IsInside(1168, turn);
    }
    if (isSafeAt == 0)
        return isInKiller;
    // Now and then: is it in any of the safe ones? In between it counts as safe
    Store8(isSafeAt, 1);
    if (int32_t(Load32(level + 1176)) <= 0 || Turn(Load32(level + 1176)) != 0)
        return isInKiller;
    Store8(isSafeAt, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + 1176)); i++)
        if ((IsInside(1180, i) & 0xFF) != 0)
        {
            Store8(isSafeAt, 1);
            break;
        }
    return isInKiller;
})

// Gives the places where AI characters can vault over an object: with a step, or from cover ("hint_vault_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(820D0668, object_get_vault_markers, {
    GuestFrame frame(ctx, base, 48);
    return GetWantedMarkers(ctx, base, {{1, names::kHintVaultStep}, {2, names::kHintVaultCrouch}});
})

// Gives the places where AI characters can jump onto an object: a step, half their height, or their height ("hint_mount_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(820D06F0, object_get_mount_markers, {
    GuestFrame frame(ctx, base, 48);
    return GetWantedMarkers(ctx, base, {{0x20, names::kHintMountStep}, {0x40, names::kHintMountCrouch}, {0x80, names::kHintMountStand}});
})

// Gives the places where AI characters can pull themselves up on an object ("hint_hoist_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(820D07B8, object_get_hoist_markers, {
    GuestFrame frame(ctx, base, 48);
    return GetWantedMarkers(ctx, base, {{0x800, names::kHintHoistCrouch}, {0x1000, names::kHintHoistStand}});
})
