// Markers: named places on a model, like "head" or "primary trigger" (the muzzle), and where they are in the world.
//
// A model consists of nodes (bones). Each marker hangs on one of them, so it moves with the animation. Where something is
// and how it is turned is kept in a matrix of 52 bytes: size, forward, left, up, position. Multiplying two of them gives
// "this place, as seen from that one".
//
// Some of these functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures.
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8209CFF8);  // render_model_find_marker_group: a model's marker group by name
PPC_EXTERN_FUNC(sub_8209D068);  // matrix4x3_from_point_and_quaternion
PPC_EXTERN_FUNC(sub_8209D1A0);  // matrix4x3_multiply
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_820E0E18);  // zone_contains_object: whether an object is in a zone
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_82263870);  // model_find_node: a model's node by name
PPC_EXTERN_FUNC(sub_822FAF30);  // animation_state_velocity_get
PPC_EXTERN_FUNC(sub_8234B628);  // weapon_get_barrel_marker_name: a weapon slot's marker name
PPC_EXTERN_FUNC(sub_8234BA40);  // object_get_model_source: the object a weapon's markers are on
PPC_EXTERN_FUNC(sub_8231ADE0);  // object_get_extension_owner: the object whose markers count

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kMatrixBytes = 52;  // scale, forward, left, up, position
    constexpr uint32_t kMarkerBytes = 112;  // u16 node, +4 local, +56 world matrix, +108 radius
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    uint32_t Short(const StoreOverlay& memory, uint32_t address) { return uint32_t(int32_t(int16_t(memory.Load16(address)))); }
    void CopyIn(const StoreOverlay& memory, uint32_t buffer, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            h3::GuestRef<uint32_t>(buffer + i) = memory.Load32(from + i);
    }
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
    // to = a x b (any of them may be the same), all seen through memory.
    void Multiply(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t a, uint32_t b, uint32_t to)
    {
        // Room for both and the result, 64 bytes each
        GuestFrame buffer(ctx, base, 192);
        CopyIn(memory, buffer.Address(0), a, kMatrixBytes);
        CopyIn(memory, buffer.Address(64), b, kMatrixBytes);
        Call(ctx, base, sub_8209D1A0, buffer.Address(0), buffer.Address(64), buffer.Address(128));
        CopyOut(memory, to, buffer.Address(128), kMatrixBytes);
    }
    // A matrix's left axis (+16) turned round, for a mirrored object.
    void Mirror(StoreOverlay& memory, uint32_t matrix)
    {
        for (uint32_t i = 16; i < 28; i += 4)
            memory.Store32(matrix + i, SingleBits(-double(memory.LoadFloat(matrix + i))));
    }
    // A matrix from a forward (+0) and up (+12) pair, with a position.
    void FromAxes(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t forward, uint32_t up, uint32_t position)
    {
        GuestFrame buffer(ctx, base, 64);
        CopyIn(memory, buffer.Address(0), to, kMatrixBytes);
        // Left is worked out from the other two
        Call(ctx, base, sub_820F07D0, buffer.Address(0), forward, up);
        CopyOut(memory, to, buffer.Address(0), kMatrixBytes);
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + 40 + i, memory.Load32(position + i));
    }

    struct MarkerQuery
    {
        uint32_t model, group;       // render model tag, marker group or NONE
        uint32_t regions, nodeMap;   // optional: permutation by region (bytes), node numbers (words)
        uint32_t nodes;              // optional: the object's node matrices (else the model's own)
        bool mirrored;
        uint32_t out;
        int32_t most;
    };

    // Finds the markers with a name on a model: places where something can be attached
    uint32_t MarkersGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, const MarkerQuery& q)
    {
        int32_t found = 0;
        if (q.group == kNone)
            return 0;
        // A group is all markers with the same name, 36 bytes each
        uint32_t model = RawTagAddress(q.model), group = memory.Load32(model + 64) + q.group * 16;
        for (int32_t i = 0; i < int32_t(memory.Load32(group + 4)); i++)
        {
            uint32_t marker = memory.Load32(group + 8) + uint32_t(i) * 36;
            // A marker can belong to one look of a part only: skip it when the object looks different now
            int32_t region = int8_t(memory.Load8(marker));
            if (q.regions != 0 && region != -1 && memory.Load8(q.regions + uint32_t(region)) != memory.Load8(marker + 1))
                continue;
            if (found >= q.most)
                break;
            // Its node; the numbers can be different for this object
            uint32_t out = q.out + uint32_t(found++) * kMarkerBytes, node = memory.Load8(marker + 2);
            if (q.nodeMap != 0)
                node = memory.Load32(q.nodeMap + node * 4);
            memory.Store16(out, uint16_t(node));
            GuestFrame buffer(ctx, base, 64);
            uint32_t matrix = buffer.Address(0);
            CopyIn(memory, matrix, out + 4, kMatrixBytes);
            // Where it is, seen from its node
            Call(ctx, base, sub_8209D068, matrix, marker + 4, marker + 16);
            CopyOut(memory, out + 4, matrix, kMatrixBytes);
            // And where in the world: with the node's own matrix
            if (q.nodes != 0)
                Multiply(memory, ctx, base, q.nodes + Short(memory, out) * kMatrixBytes, out + 4, out + 56);
            else
            {
                // Without an object: with the node as the model has it at rest
                uint32_t entry = memory.Load32(model + 52) + node * 96;
                GuestFrame product(ctx, base, 192);
                Call(ctx, base, sub_8209D068, product.Address(0), entry + 12, entry + 24);
                CopyIn(memory, product.Address(64), out + 4, kMatrixBytes);
                Call(ctx, base, sub_8209D1A0, product.Address(0), product.Address(64), product.Address(128));
                CopyOut(memory, out + 56, product.Address(128), kMatrixBytes);
            }
            memory.Store32(out + 108, FloatRegisterBits(memory.Load32(marker + 32)));
            // A mirrored object (a left hand made from a right one): left and right change places
            if (q.mirrored)
                Mirror(memory, out + 56);
        }
        return uint32_t(found);
    }

    // Finds the markers with a name on an object
    uint32_t ObjectMarkersGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t name, uint32_t out,
        int32_t most, bool own)
    {
        // A weapon can use the markers of the one who carries it
        uint32_t found = 0, source = own ? object : Call(ctx, base, sub_8231ADE0, object, name, out, uint32_t(most));
        uint32_t model = kNone, data = 0;
        if (source != kNone)
        {
            data = ObjectData(memory, ctx, source);
            model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
        }
        if (model != kNone)
        {
            uint32_t render = memory.Load32(RawTagAddress(model) + 12), flags = memory.Load32(data + 4);
            // Behind its nodes the object keeps how each part of it looks now
            int32_t regionBytes = int16_t(memory.Load16(data + 318)) - ((flags & 0x800) != 0 ? 16 : 0);
            // Look for the marker in the model with this name, for the parts as they look now
            MarkerQuery query{};
            query.model = render;
            query.group = Call(ctx, base, sub_8209CFF8, render, name);
            query.regions = data + Short(memory, data + 320) + uint32_t(regionBytes / 10) * 8;
            query.nodes = data + Short(memory, data + 316);
            query.mirrored = (flags & 0x400) != 0;
            query.out = out;
            query.most = most;
            found = uint32_t(int32_t(int16_t(uint16_t(MarkersGet(memory, ctx, base, query)))));
        }
        // There is such a marker
        if (found != 0)
            return found;
        uint32_t zero = memory.Load32(kRealZero), one = memory.Load32(kRealOne), own1 = ObjectData(memory, ctx, object);
        // There is none: give the object's root instead, with a matrix that doesn't move or turn anything
        memory.Store16(out, 0);
        for (uint32_t i = 0; i < kMatrixBytes; i += 4)
            memory.Store32(out + 4 + i, i == 0 || i == 4 || i == 20 || i == 36 ? one : zero);
        // The root is the first node
        uint32_t node = own1 + Short(memory, own1 + 316);
        for (uint32_t i = 0; i < kMatrixBytes; i += 4)
            memory.Store32(out + 56 + i, memory.Load32(node + i));
        memory.Store32(out + 108, zero);
        // Seen in a mirror: turn it round
        if ((memory.Load32(own1 + 4) & 0x400) != 0)
            Mirror(memory, out + 56);
        // Without a name that was what the caller wanted, so it counts as one
        return name == 0 ? 1 : 0;
    }

    // Three words.
    void CopyPoint(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // The outermost object it is attached to (+16), itself for none.
    uint32_t ObjectRoot(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = object;
        // Go up from parent to parent
        for (uint32_t steps = 0; object != kNone && steps < 256; steps++)
        {
            root = object;
            object = memory.Load32(ObjectData(memory, ctx, object) + 16);
        }
        return root;
    }
    // Calls a function that stores a point, and gives the point
    uint32_t PointCall(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, PPCFunc* function, uint32_t object, uint32_t to)
    {
        GuestFrame buffer(ctx, base, 16);
        // It writes to the buffer; copy it from there
        CopyIn(memory, buffer.Address(0), to, 12);
        uint32_t result = Call(ctx, base, function, object, buffer.Address(0), 0u);
        CopyOut(memory, to, buffer.Address(0), 12);
        return result;
    }
    // The markers of the names whose flag is wanted, at most 32 in all.
    template <size_t Count>
    uint32_t MarkerSetsGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, const uint32_t (&sets)[Count][2])
    {
        uint32_t object = ctx.r3.u32, out = ctx.r4.u32, wanted = ctx.r6.u32;
        int32_t found = 0;
        PushFrame(memory, ctx, 28, 128);
        // Each one that is wanted; 32 in all at most
        for (const auto& set : sets)
            if (found < 32 && (wanted & set[0]) != 0)
                found += int32_t(ObjectMarkersGet(memory, ctx, base, object, set[1], out + uint32_t(found) * kMarkerBytes,
                    32 - found, false));
        return uint32_t(found);
    }
    // Where a marker of an object is. What the original leaves on the stack isn't noted here: it uses the same
    // place again for other calls
    uint32_t MarkerPoint(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t name, uint32_t scratch,
        uint32_t to)
    {
        // Only the position is wanted, so these stores are thrown away
        h3::native::GuestStores unused;
        StoreOverlay marker(unused);
        uint32_t found = ObjectMarkersGet(marker, ctx, base, object, name, scratch, 1, false);
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, marker.Load32(scratch + 96 + i));
        return found;
    }
    // Which types of objects have their middle at a certain marker: a bit for each type
    constexpr uint32_t kMarkerKinds = 4099;

    // Where a marker with a name is
    uint32_t MarkerPosition(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t name)
    {
        uint32_t object = ctx.r3.u32, out = ctx.r4.u32, marker = PushFrame(memory, ctx, 31, 208) + 80;
        uint32_t found = ObjectMarkersGet(memory, ctx, base, object, name, marker, 1, false);
        for (uint32_t i = 0; i < 12; i += 4)
            // The position is the last part of its matrix
            memory.Store32(out + i, memory.Load32(marker + 96 + i));
        return found;
    }
}

// Finds all markers of a group on a model, and works out where each one is.
//   In:  r3 model; r4 group; r5 how the parts look, or 0; r7 other node numbers, or 0; r9 the object's nodes, or 0;
//        r10 1 mirrored; on the stack: where to put them (112 bytes each), how many at most
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(825777B8, model_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    MarkerQuery query{ ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r7.u32, ctx.r9.u32, (ctx.r10.u32 & 0xFF) != 0,
        memory.Load32(sp + 84), int32_t(memory.Load32(sp + 92)) };
    PushFrame(memory, ctx, 19, 256);
    // Recordings don't hold stack arguments, replays find old words there.
    // Can't be right: let the original function handle it
    if ((query.out & 3) != 0 || query.out < 0x40000000 || query.out >= 0xE0000000)
        return std::nullopt;
    return MarkersGet(memory, ctx, base, query);
})

// Finds an object's markers with a certain name, and where they are. Without one it gives the object's root.
//   In:  r3 object; r4 name; r5 where to put them (112 bytes each); r6 how many at most; r7 1 for its own ones only
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(820FCF30, object_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    Store64(memory, ctx.r1.u32 - 72, ctx.f31.u64);
    PushFrame(memory, ctx, 25, 176);
    return ObjectMarkersGet(memory, ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, int16_t(uint16_t(ctx.r6.u32)),
        (ctx.r7.u32 & 0xFF) != 0);
})

// Gives where the marker "head" is on an object.
//   In:  r3 object; r4 where to put it
//   Out: r3 = how many there are
// (name unconfirmed)
H3_REPLACE_STORES(820ADEF0, object_get_head_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerPosition(memory, ctx, base, 157);
})

// Gives where the marker "body" is on an object: at what one aims to hit it.
//   In:  r3 object; r4 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820ADF48, object_get_aim_target_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return int32_t(MarkerPosition(memory, ctx, base, 177)) > 0 ? 1 : 0;
})

// Works out where an object is and how it is turned in the world, also when it is attached to another one.
//   In:  r3 object; r4 where to put the matrix
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(820C9180, object_get_world_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32), out = ctx.r4.u32, parent = memory.Load32(data + 16);
    PushFrame(memory, ctx, 31, 96);
    FromAxes(memory, ctx, base, out, data + 96, data + 108, data + 84);
    // It is attached: its place is seen from one of its parent's nodes
    if (parent != kNone)
    {
        uint32_t other = ObjectData(memory, ctx, parent), node = uint32_t(int32_t(int8_t(memory.Load8(data + 20))));
        Multiply(memory, ctx, base, other + Short(memory, other + 316) + node * kMatrixBytes, out, out);
    }
    return out;
})

// Works out where something is that scripts or the level attached to a named object, or to nothing.
//   In:  r3 record {+4 number of the object's name or 0xFFFF, +8 node, +12 forward, +24 up, +36 place}; r4 where to
//        put the matrix
//   Out: r3 = 1, or 0 when the object isn't there
// (name unconfirmed)
H3_REPLACE_STORES(820AC2E8, attachment_get_world_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, out = ctx.r4.u32, index = memory.Load16(record + 4), parent = 0;
    PushFrame(memory, ctx, 29, 112);
    if (index != 0xFFFF)
    {
        if (index >= 2048)
            return 0;
        // Which object has that name now?
        uint32_t object = memory.Load32(objects::TlsSlot(ctx, 560) + index * 4);
        if (object == kNone)
            return 0;
        uint32_t data = ObjectData(memory, ctx, object), model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
        uint32_t node = Call(ctx, base, sub_82263870, model, memory.Load32(record + 8));
        if (node == kNone)
            return 0;
        // And where is the node?
        parent = data + Short(memory, data + 316) + uint32_t(int32_t(int16_t(uint16_t(node)))) * kMatrixBytes;
    }
    FromAxes(memory, ctx, base, out, record + 12, record + 24, record + 36);
    if (parent != 0)
        Multiply(memory, ctx, base, parent, out, out);
    return 1;
})

// Moves everything that hangs on a node: turn the upper arm, and forearm and hand have to follow.
//   In:  r3 model; r4 how to move it; r5 node; r7 the object's nodes
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(8210B140, model_nodes_transform_below, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t model = ctx.r3.u32, matrix = ctx.r4.u32, nodes = ctx.r7.u32, entries = memory.Load32(model + 52);
    // Begin with its first child
    int32_t node = int16_t(memory.Load16(entries + ctx.r5.u32 * 96 + 6)), depth = -1;
    uint32_t frame = PushFrame(memory, ctx, 27, 384);
    // Go through the tree: first down, then to the side, then back up
    for (uint32_t steps = 0; node != -1; steps++)
    {
        if (steps > 1024 || depth > 250)
            return std::nullopt;
        uint32_t own = nodes + uint32_t(node) * kMatrixBytes, entry = entries + uint32_t(node) * 96;
        Multiply(memory, ctx, base, matrix, own, own);
        int32_t below = int16_t(memory.Load16(entry + 8)), beside = int16_t(memory.Load16(entry + 6));
        if (below != -1)
        {
            // Remember the sibling for later
            if (beside != -1)
                memory.Store8(frame + 80 + uint32_t(++depth), uint8_t(beside));
            node = below;
        }
        // No child: go on beside it, or back to a sibling that waits
        else if (beside != -1)
            node = beside;
        else if (depth >= 0)
            node = memory.Load8(frame + 80 + uint32_t(depth--));
        else
            break;
    }
    return matrix;
})

// Gives what one needs to aim at an object: head, middle, part of the level, and how fast it moves.
//   In:  r3 object; r4 where to put it {+0 head, +12 middle, +36 cluster, +40 speed}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820AFF38, object_aim_state_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 24, 272);
    // If it sits in a vehicle, the vehicle's speed counts
    uint32_t root = ObjectRoot(memory, ctx, object), data = ObjectData(memory, ctx, object);
    PointCall(memory, ctx, base, sub_8209A080, object, out + 12);
    uint32_t result = PointCall(memory, ctx, base, sub_8209CB80, root, out + 40);
    memory.Store32(out + 36, memory.Load32(ObjectData(memory, ctx, root) + 28));
    uint32_t kind = uint32_t(int32_t(int8_t(memory.Load8(data + 154))));
    // 4099 is the bits of all unit types: they have a head
    if ((objects::ShiftBit(kind) & kMarkerKinds) != 0)
    {
        result = MarkerPoint(memory, ctx, base, object, 157, frame - 128, out);
    }
    // A creature may have one; else its middle point
    else if (kind == 11)
    {
        result = ObjectMarkersGet(memory, ctx, base, object, 157, frame + 80, 1, false);
        CopyPoint(memory, out, int32_t(result) > 0 ? frame + 80 + 96 : data + 32);
    }
    else
        CopyPoint(memory, out, out + 12);
    return result;
})

// Gives from where and to where an object looks: head, middle, forward, speed and part of the level.
//   In:  r4 object; r5 where to put it {+0 head, +12 middle, +24 forward, +36 cluster, +40 speed}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820ADD38, object_look_state_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 28, 128), data = ObjectData(memory, ctx, object);
    // Its middle, and the direction that its body points to
    PointCall(memory, ctx, base, sub_8209A080, object, out + 12);
    CopyPoint(memory, out + 24, data + 96);
    // 4099 is the bits of all unit types: they have a head
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & kMarkerKinds) != 0)
    {
        // 157 is the name of the marker "head"
        MarkerPoint(memory, ctx, base, object, 157, frame - 128, out);
    }
    else
        CopyPoint(memory, out, out + 12);
    // How fast it moves, and in which area the outermost object is that carries it
    uint32_t result = PointCall(memory, ctx, base, sub_8209CB80, object, out + 40);
    memory.Store32(out + 36, memory.Load32(ObjectData(memory, ctx, ObjectRoot(memory, ctx, object)) + 28));
    return result;
})

// Gives where a weapon's muzzle is. With several barrels: the middle of all.
//   In:  r3 weapon; r4 which barrel of the definition; r5 where to put it
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_STORES(8234B6B0, weapon_slot_muzzle_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t weapon = ctx.r3.u32, slot = uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32)))), out = ctx.r5.u32;
    // Room for 64 markers of 112 bytes on the stack, as in the original
    uint32_t markers = PushFrame(memory, ctx, 29, 7296) + 96;
    // Whose model has the marker, and what is it called? Then find all with that name
    uint32_t object = Call(ctx, base, sub_8234BA40, weapon), name = Call(ctx, base, sub_8234B628, weapon, slot);
    int32_t count = int32_t(ObjectMarkersGet(memory, ctx, base, object, name, markers, 64, false));
    if (count <= 0)
        return 0;
    // The average: the sum of all, divided by how many
    double part = Single(double(memory.LoadFloat(kRealOne)) / Single(double(count)));
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        double sum = double(memory.LoadFloat(kRealZero));
        for (uint32_t i = 0; i < uint32_t(count); i++)
            sum = Single(double(memory.LoadFloat(markers + i * kMarkerBytes + 96 + axis)) + sum);
        memory.Store32(out + axis, SingleBits(Single(sum * part)));
    }
    return 1;
})

// Collects what one needs to test whether something hits an object.
//   In:  r3 where to put it {object, physics body, its matrix, model, collision model, looks of the parts, nodes}; r4
//        object
//   Out: r3 = 1, or 0 when nothing can hit it
// (name unconfirmed)
H3_REPLACE_STORES(822DE920, object_collision_setup, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, data = ObjectData(memory, ctx, object);
    // From the object's definition to its model, and from there to the model for bumping into; both can be missing
    uint32_t model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
    PushFrame(memory, ctx, 25, 144);
    if (model == kNone)
        return 0;
    uint32_t definition = RawTagAddress(model), collision = memory.Load32(definition + 60);
    if (collision == kNone)
        return 0;
    int32_t regionBytes = int16_t(memory.Load16(data + 318)) - ((memory.Load32(data + 4) & 0x800) != 0 ? 16 : 0);
    // The object, its body in the physics, and a matrix that says where it is and how it is turned
    memory.Store32(out, object);
    memory.Store32(out + 4, memory.Load32(data + 160));
    FromAxes(memory, ctx, base, out + 8, data + 96, data + 108, data + 84);
    // It is attached: its place is seen from one of its parent's nodes
    if (uint32_t parent = memory.Load32(data + 16); parent != kNone)
    {
        uint32_t other = ObjectData(memory, ctx, parent), node = uint32_t(int32_t(int8_t(memory.Load8(data + 20))));
        Multiply(memory, ctx, base, other + Short(memory, other + 316) + node * kMatrixBytes, out + 8, out + 8);
    }
    // The tags, then where they are in memory
    memory.Store32(out + 60, model);
    memory.Store32(out + 64, collision);
    memory.Store32(out + 68, definition);
    memory.Store32(out + 72, RawTagAddress(collision));
    memory.Store32(out + 76, data + Short(memory, data + 320) + uint32_t(regionBytes / 10) * 8);
    memory.Store32(out + 80, data + Short(memory, data + 316));
    return 1;
})

// Gives at which point of an object to aim: some models have special targets, such as a tank's engine.
//   In:  r3 {object, +4 which target or -1}; r4 where to put it
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8233EC10, target_point_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t target = ctx.r3.u32, out = ctx.r4.u32, object = memory.Load32(target), data = ObjectData(memory, ctx, object);
    uint32_t frame = PushFrame(memory, ctx, 28, 352), markers = frame + 80;
    // First the usual point
    uint32_t result = int32_t(MarkerPoint(memory, ctx, base, object, 177, frame - 128, out)) > 0 ? 1 : 0;
    int32_t index = int32_t(Short(memory, target + 4));
    uint32_t model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
    // No special target
    if (index == -1 || model == kNone || int32_t(memory.Load32(RawTagAddress(model) + 148)) <= index)
        return result;
    uint32_t name = memory.Load32(memory.Load32(RawTagAddress(model) + 152) + uint32_t(index) * 32);
    result = ObjectMarkersGet(memory, ctx, base, object, name, markers, 2, false);
    // Two markers: the middle between them
    if (int32_t(result) > 1)
    {
        double half = double(memory.LoadFloat(0x82022DC0));  // 0.5
        for (uint32_t i = 0; i < 12; i += 4)
        {
            double sum = Single(double(memory.LoadFloat(markers + kMarkerBytes + 96 + i)) + double(memory.LoadFloat(markers + 96 + i)));
            memory.Store32(out + i, SingleBits(Single(sum * half)));
        }
    }
    else if (int32_t(result) > 0)
        CopyPoint(memory, out, markers + 96);
    return result;
})

// Gives where the heads of all players are.
//   In:  r3 where to put them, 16 at most
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(823637D8, player_head_positions_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, players = objects::TlsSlot(ctx, 96), marker = PushFrame(memory, ctx, 26, 256) + 80, count = 0;
    for (uint32_t player = cseries::DataNextHandle(players, kNone); player != kNone && count < 16;
         player = cseries::DataNextHandle(players, player))
    {
        uint32_t unit = memory.Load32(memory.Load32(players + 68) + (player & 0xFFFF) * 880 + 40);
        // Dead, or not in the game yet
        if (unit == kNone)
            continue;
        // 157 is the name of the marker "head". Take where that is
        ObjectMarkersGet(memory, ctx, base, unit, 157, marker, 1, false);
        CopyPoint(memory, out + count++ * 12, marker + 96);
    }
    return count;
})

// Gives how fast an animation moves a character ahead and turns it. Two can play at once: the second one goes
// first.
//   In:  r3 animations; r5 where to put the speed; r6 where to put the turning
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820E1CE8, animation_layers_velocity_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t layers = ctx.r3.u32, out = ctx.r5.u32, turn = ctx.r6.u32;
    // Does it play, and is there an animation?
    auto playing = [&](uint32_t state) {
        return memory.Load8(state + 17) != 0 && memory.Load32(state) != kNone && memory.Load16(state + 10) < 0x8000;
    };
    uint32_t state = playing(layers + 52) ? layers + 52 : playing(layers) ? layers : 0;
    // None: it doesn't move
    if (state == 0)
    {
        memory.Store32(turn, memory.Load32(kRealZero));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, 0);
        return layers;
    }
    // Set once sub_820E6368 has made its constant.
    // This is made on the first call. Let the original function do that
    if ((memory.Load32(0x827C88A4) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 32);
    uint32_t result = Call(ctx, base, sub_822FAF30, state, buffer.Address(0), buffer.Address(16));
    CopyOut(memory, out, buffer.Address(0), 12);
    memory.Store32(turn, objects::Load32(buffer.Address(16)));
    return result;
})

// Whether an object is in a trigger volume that kills. So that this isn't too much work, each object only looks at
// one volume in each tick.
//   In:  r3 object; r4 where to put whether it is still in a safe place, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820E0CC8, object_zone_turn_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, flag = ctx.r4.u32, scenario = memory.Load32(0x827CFF08), result = 0;
    // The object's number is added, so that not all look at the same time
    int32_t ticks = int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12) + (object & 0xFFFF));
    int32_t zones = int32_t(memory.Load32(scenario + 1164)), others = int32_t(memory.Load32(scenario + 1176));
    PushFrame(memory, ctx, 25, 144);
    auto inside = [&](uint32_t list, int32_t i) {
        uint32_t zone = Short(memory, memory.Load32(scenario + list) + uint32_t(i) * 2);
        return zone == kNone ? 0u : Call(ctx, base, sub_820E0E18, zone, object);
    };
    if (zones > 0)
    {
        int32_t turn = ticks % zones;
        // Scripts can turn volumes off: one bit for each. >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t word = memory.Load32(objects::TlsSlot(ctx, 556) + uint32_t((turn >> 5) * 4));
        if ((word >> (turn & 31) & 1) == 0)
            result = inside(1168, turn);
    }
    if (flag == 0)
        return result;
    // Now and then: is it in any of the safe ones?
    uint8_t value = 1;
    if (others > 0 && ticks % others == 0)
    {
        value = 0;
        for (int32_t i = 0; i < others && value == 0; i++)
            value = (inside(1180, i) & 0xFF) != 0 ? 1 : 0;
    }
    memory.Store8(flag, value);
    return result;
})

// Gives the places where AI characters can vault over an object: with a step, or from cover ("hint_vault_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(820D0668, object_get_vault_markers, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 1, names::kHintVaultStep }, { 2, names::kHintVaultCrouch } });
})

// Gives the places where AI characters can jump onto an object: a step, half their height, or their height ("hint_mount_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(820D06F0, object_get_mount_markers, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 0x20, names::kHintMountStep }, { 0x40, names::kHintMountCrouch }, { 0x80, names::kHintMountStand } });
})

// Gives the places where AI characters can pull themselves up on an object ("hint_hoist_...").
//   In:  r3 object; r4 where to put them; r6 which ones, one bit each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(820D07B8, object_get_hoist_markers, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 0x800, names::kHintHoistCrouch }, { 0x1000, names::kHintHoistStand } });
})
