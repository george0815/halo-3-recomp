// Markers of an object's model and the matrices of what is attached to it
// (docs/ROADMAP.md 6.4 simulation; addresses 820A, 820C, 820F, 8210, 8257),
// decompiled as H3_REPLACE_STORES (replace.h). The matrix math is called
// (guest_call.h) on copies in a GuestFrame: 8209D1A0 is VMX code, which
// leaves flush mode on (KeepFloatMode puts it back). Frames are recorded
// (cseries/call_frame.h). Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209CFF8);  // a model's marker group by name
PPC_EXTERN_FUNC(sub_8209D068);  // matrix4x3_from_quaternion_and_point
PPC_EXTERN_FUNC(sub_8209D1A0);  // matrix4x3_multiply
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_820E0E18);  // whether an object is in a zone
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_82263870);  // a model's node by name
PPC_EXTERN_FUNC(sub_822FAF30);  // animation_state_velocity_get
PPC_EXTERN_FUNC(sub_8234B628);  // a weapon slot's marker name
PPC_EXTERN_FUNC(sub_8234BA40);  // the object a weapon's markers are on
PPC_EXTERN_FUNC(sub_8231ADE0);  // the object whose markers count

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
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;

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

    // 825777B8 without its frame.
    uint32_t MarkersGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, const MarkerQuery& q)
    {
        int32_t found = 0;
        if (q.group == kNone)
            return 0;
        uint32_t model = RawTagAddress(q.model), group = memory.Load32(model + 64) + q.group * 16;
        for (int32_t i = 0; i < int32_t(memory.Load32(group + 4)); i++)
        {
            uint32_t marker = memory.Load32(group + 8) + uint32_t(i) * 36;
            int32_t region = int8_t(memory.Load8(marker));
            if (q.regions != 0 && region != -1 && memory.Load8(q.regions + uint32_t(region)) != memory.Load8(marker + 1))
                continue;
            if (found >= q.most)
                break;
            uint32_t out = q.out + uint32_t(found++) * kMarkerBytes, node = memory.Load8(marker + 2);
            if (q.nodeMap != 0)
                node = memory.Load32(q.nodeMap + node * 4);
            memory.Store16(out, uint16_t(node));
            GuestFrame buffer(ctx, base, 64);
            uint32_t matrix = buffer.Address(0);
            CopyIn(memory, matrix, out + 4, kMatrixBytes);
            Call(ctx, base, sub_8209D068, matrix, marker + 4, marker + 16);
            CopyOut(memory, out + 4, matrix, kMatrixBytes);
            if (q.nodes != 0)
                Multiply(memory, ctx, base, q.nodes + Short(memory, out) * kMatrixBytes, out + 4, out + 56);
            else
            {
                uint32_t entry = memory.Load32(model + 52) + node * 96;
                GuestFrame product(ctx, base, 192);
                Call(ctx, base, sub_8209D068, product.Address(0), entry + 12, entry + 24);
                CopyIn(memory, product.Address(64), out + 4, kMatrixBytes);
                Call(ctx, base, sub_8209D1A0, product.Address(0), product.Address(64), product.Address(128));
                CopyOut(memory, out + 56, product.Address(128), kMatrixBytes);
            }
            memory.Store32(out + 108, FloatRegisterBits(memory.Load32(marker + 32)));
            if (q.mirrored)
                Mirror(memory, out + 56);
        }
        return uint32_t(found);
    }

    // 820FCF30 without its frame.
    uint32_t ObjectMarkersGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t name, uint32_t out,
        int32_t most, bool own)
    {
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
            int32_t regionBytes = int16_t(memory.Load16(data + 318)) - ((flags & 0x800) != 0 ? 16 : 0);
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
        if (found != 0)
            return found;
        uint32_t zero = memory.Load32(kRealZero), one = memory.Load32(kRealOne), own1 = ObjectData(memory, ctx, object);
        memory.Store16(out, 0);
        for (uint32_t i = 0; i < kMatrixBytes; i += 4)
            memory.Store32(out + 4 + i, i == 0 || i == 4 || i == 20 || i == 36 ? one : zero);
        uint32_t node = own1 + Short(memory, own1 + 316);
        for (uint32_t i = 0; i < kMatrixBytes; i += 4)
            memory.Store32(out + 56 + i, memory.Load32(node + i));
        memory.Store32(out + 108, zero);
        if ((memory.Load32(own1 + 4) & 0x400) != 0)
            Mirror(memory, out + 56);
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
        for (uint32_t steps = 0; object != kNone && steps < 256; steps++)
        {
            root = object;
            object = memory.Load32(ObjectData(memory, ctx, object) + 16);
        }
        return root;
    }
    // An output of 12 bytes by a callee that stores it at its r4.
    uint32_t PointCall(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, PPCFunc* function, uint32_t object, uint32_t to)
    {
        GuestFrame buffer(ctx, base, 16);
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
        for (const auto& set : sets)
            if (found < 32 && (wanted & set[0]) != 0)
                found += int32_t(ObjectMarkersGet(memory, ctx, base, object, set[1], out + uint32_t(found) * kMarkerBytes,
                    32 - found, false));
        return uint32_t(found);
    }
    // The position of an object's marker, its record kept off the recorded
    // stores (at scratch, stack the original uses again for other calls).
    uint32_t MarkerPoint(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t name, uint32_t scratch,
        uint32_t to)
    {
        h3::native::GuestStores unused;
        StoreOverlay marker(unused);
        uint32_t found = ObjectMarkersGet(marker, ctx, base, object, name, scratch, 1, false);
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, marker.Load32(scratch + 96 + i));
        return found;
    }
    // Objects whose position is their marker 157's (bits by s8 +154).
    constexpr uint32_t kMarkerKinds = 4099;

    // A named marker's position: 820FCF30 into a marker at frame + 80.
    uint32_t MarkerPosition(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t name)
    {
        uint32_t object = ctx.r3.u32, out = ctx.r4.u32, marker = PushFrame(memory, ctx, 31, 208) + 80;
        uint32_t found = ObjectMarkersGet(memory, ctx, base, object, name, marker, 1, false);
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(marker + 96 + i));
        return found;
    }
}

// model_markers_get(r3 render model, r4 marker group, r5 optional
// permutations, r7 optional node numbers, r9 optional node matrices, r10
// bool mirrored, caller's +84 out markers, +92 most) -> how many: each
// marker (36 bytes) of the region's permutation: its node, its own matrix
// and that in the world, its radius. Saves r19-r31, a 256-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(825777B8, model_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    MarkerQuery query{ ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r7.u32, ctx.r9.u32, (ctx.r10.u32 & 0xFF) != 0,
        memory.Load32(sp + 84), int32_t(memory.Load32(sp + 92)) };
    PushFrame(memory, ctx, 19, 256);
    // Recordings don't hold stack arguments, replays find old words there.
    if ((query.out & 3) != 0 || query.out < 0x40000000 || query.out >= 0xE0000000)
        return std::nullopt;
    return MarkersGet(memory, ctx, base, query);
})

// object_markers_get(r3 object, r4 name, r5 out markers, r6 s16 most, r7
// bool only its own) -> how many: model_markers_get for the object's model;
// without any, one at its root (counted for the name 0). Saves r25-r31 and
// f31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(820FCF30, object_markers_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    Store64(memory, ctx.r1.u32 - 72, ctx.f31.u64);
    PushFrame(memory, ctx, 25, 176);
    return ObjectMarkersGet(memory, ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, int16_t(uint16_t(ctx.r6.u32)),
        (ctx.r7.u32 & 0xFF) != 0);
})

// object_marker_157_position(r3 object, r4 out) / object_marker_177_position
// -> how many / whether there is one: a named marker's position (the root's
// without it). LR, r31 and the 208-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820ADEF0, object_marker_157_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerPosition(memory, ctx, base, 157);
})
H3_REPLACE_STORES(820ADF48, object_marker_177_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return int32_t(MarkerPosition(memory, ctx, base, 177)) > 0 ? 1 : 0;
})

// object_get_world_matrix(r3 object, r4 out) -> out: from its forward, up
// and position (+96, +108, +84), in its parent's (+16) node's (s8 +20)
// space. LR, r31 and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820C9180, object_get_world_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32), out = ctx.r4.u32, parent = memory.Load32(data + 16);
    PushFrame(memory, ctx, 31, 96);
    FromAxes(memory, ctx, base, out, data + 96, data + 108, data + 84);
    if (parent != kNone)
    {
        uint32_t other = ObjectData(memory, ctx, parent), node = uint32_t(int32_t(int8_t(memory.Load8(data + 20))));
        Multiply(memory, ctx, base, other + Short(memory, other + 316) + node * kMatrixBytes, out, out);
    }
    return out;
})

// attachment_get_world_matrix(r3 attachment, r4 out) -> bool: the same for
// a record {u16 +4 object index or 0xFFFF, +8 node name, +12 forward, +24
// up, +36 position}; objects by TLS 560's table. Saves r29-r31, a 112-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(820AC2E8, attachment_get_world_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, out = ctx.r4.u32, index = memory.Load16(record + 4), parent = 0;
    PushFrame(memory, ctx, 29, 112);
    if (index != 0xFFFF)
    {
        if (index >= 2048)
            return 0;
        uint32_t object = memory.Load32(objects::TlsSlot(ctx, 560) + index * 4);
        if (object == kNone)
            return 0;
        uint32_t data = ObjectData(memory, ctx, object), model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
        uint32_t node = Call(ctx, base, sub_82263870, model, memory.Load32(record + 8));
        if (node == kNone)
            return 0;
        parent = data + Short(memory, data + 316) + uint32_t(int32_t(int16_t(uint16_t(node)))) * kMatrixBytes;
    }
    FromAxes(memory, ctx, base, out, record + 12, record + 24, record + 36);
    if (parent != 0)
        Multiply(memory, ctx, base, parent, out, out);
    return 1;
})

// model_nodes_transform_below(r3 model, r4 matrix, r5 node, r7 node
// matrices) -> matrix: every node below the one (96 bytes: s16 +6 sibling or
// first child, +8 the other) moved by the matrix. Saves r27-r31, a 384-byte
// frame with the stack of nodes to go back to (name unconfirmed).
H3_REPLACE_STORES(8210B140, model_nodes_transform_below, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t model = ctx.r3.u32, matrix = ctx.r4.u32, nodes = ctx.r7.u32, entries = memory.Load32(model + 52);
    int32_t node = int16_t(memory.Load16(entries + ctx.r5.u32 * 96 + 6)), depth = -1;
    uint32_t frame = PushFrame(memory, ctx, 27, 384);
    for (uint32_t steps = 0; node != -1; steps++)
    {
        if (steps > 1024 || depth > 250)
            return std::nullopt;
        uint32_t own = nodes + uint32_t(node) * kMatrixBytes, entry = entries + uint32_t(node) * 96;
        Multiply(memory, ctx, base, matrix, own, own);
        int32_t below = int16_t(memory.Load16(entry + 8)), beside = int16_t(memory.Load16(entry + 6));
        if (below != -1)
        {
            if (beside != -1)
                memory.Store8(frame + 80 + uint32_t(++depth), uint8_t(beside));
            node = below;
        }
        else if (beside != -1)
            node = beside;
        else if (depth >= 0)
            node = memory.Load8(frame + 80 + uint32_t(depth--));
        else
            break;
    }
    return matrix;
})

// object_aim_state_get(r3 object, r4 out) -> the r3 the last call leaves:
// its head (+0: marker 157 for units, that or +32 of a kind 11, else its
// origin), origin (+12), the root object's cluster (+36, from its +28) and
// velocity (+40). Saves r24-r31, a 272-byte frame (name unconfirmed).
H3_REPLACE_STORES(820AFF38, object_aim_state_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 24, 272);
    uint32_t root = ObjectRoot(memory, ctx, object), data = ObjectData(memory, ctx, object);
    PointCall(memory, ctx, base, sub_8209A080, object, out + 12);
    uint32_t result = PointCall(memory, ctx, base, sub_8209CB80, root, out + 40);
    memory.Store32(out + 36, memory.Load32(ObjectData(memory, ctx, root) + 28));
    uint32_t kind = uint32_t(int32_t(int8_t(memory.Load8(data + 154))));
    if ((objects::ShiftBit(kind) & kMarkerKinds) != 0)
    {
        result = MarkerPoint(memory, ctx, base, object, 157, frame - 128, out);
    }
    else if (kind == 11)
    {
        result = ObjectMarkersGet(memory, ctx, base, object, 157, frame + 80, 1, false);
        CopyPoint(memory, out, int32_t(result) > 0 ? frame + 80 + 96 : data + 32);
    }
    else
        CopyPoint(memory, out, out + 12);
    return result;
})

// object_look_state_get(r4 object, r5 out) -> the r3 the last call leaves:
// its head, origin, forward (+24), its own velocity (+40) and the root's
// cluster (+36). Saves r28-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(820ADD38, object_look_state_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 28, 128), data = ObjectData(memory, ctx, object);
    PointCall(memory, ctx, base, sub_8209A080, object, out + 12);
    CopyPoint(memory, out + 24, data + 96);
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & kMarkerKinds) != 0)
    {
        MarkerPoint(memory, ctx, base, object, 157, frame - 128, out);
    }
    else
        CopyPoint(memory, out, out + 12);
    uint32_t result = PointCall(memory, ctx, base, sub_8209CB80, object, out + 40);
    memory.Store32(out + 36, memory.Load32(ObjectData(memory, ctx, ObjectRoot(memory, ctx, object)) + 28));
    return result;
})

// weapon_slot_muzzle_get(r3 weapon, r4 s16 slot, r5 out) -> bool: the
// middle of up to 64 markers of the slot's name. Saves r29-r31, a
// 7296-byte frame (name unconfirmed).
H3_REPLACE_STORES(8234B6B0, weapon_slot_muzzle_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t weapon = ctx.r3.u32, slot = uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32)))), out = ctx.r5.u32;
    uint32_t markers = PushFrame(memory, ctx, 29, 7296) + 96;
    uint32_t object = Call(ctx, base, sub_8234BA40, weapon), name = Call(ctx, base, sub_8234B628, weapon, slot);
    int32_t count = int32_t(ObjectMarkersGet(memory, ctx, base, object, name, markers, 64, false));
    if (count <= 0)
        return 0;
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

// object_collision_setup(r3 out, r4 object) -> bool it has a collision
// model: {object, body (+160), world matrix, model tags, definitions,
// permutations, node matrices}. Saves r25-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(822DE920, object_collision_setup, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, data = ObjectData(memory, ctx, object);
    uint32_t model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
    PushFrame(memory, ctx, 25, 144);
    if (model == kNone)
        return 0;
    uint32_t definition = RawTagAddress(model), collision = memory.Load32(definition + 60);
    if (collision == kNone)
        return 0;
    int32_t regionBytes = int16_t(memory.Load16(data + 318)) - ((memory.Load32(data + 4) & 0x800) != 0 ? 16 : 0);
    memory.Store32(out, object);
    memory.Store32(out + 4, memory.Load32(data + 160));
    FromAxes(memory, ctx, base, out + 8, data + 96, data + 108, data + 84);
    if (uint32_t parent = memory.Load32(data + 16); parent != kNone)
    {
        uint32_t other = ObjectData(memory, ctx, parent), node = uint32_t(int32_t(int8_t(memory.Load8(data + 20))));
        Multiply(memory, ctx, base, other + Short(memory, other + 316) + node * kMatrixBytes, out + 8, out + 8);
    }
    memory.Store32(out + 60, model);
    memory.Store32(out + 64, collision);
    memory.Store32(out + 68, definition);
    memory.Store32(out + 72, RawTagAddress(collision));
    memory.Store32(out + 76, data + Short(memory, data + 320) + uint32_t(regionBytes / 10) * 8);
    memory.Store32(out + 80, data + Short(memory, data + 316));
    return 1;
})

// target_point_get(r3 {object, s16 +4 target}, r4 out) -> the r3 the last
// call leaves: the middle of the (one or two) markers of the model's target
// (32 bytes: name +0), else marker 177. Saves r28-r31, a 352-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(8233EC10, target_point_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t target = ctx.r3.u32, out = ctx.r4.u32, object = memory.Load32(target), data = ObjectData(memory, ctx, object);
    uint32_t frame = PushFrame(memory, ctx, 28, 352), markers = frame + 80;
    uint32_t result = int32_t(MarkerPoint(memory, ctx, base, object, 177, frame - 128, out)) > 0 ? 1 : 0;
    int32_t index = int32_t(Short(memory, target + 4));
    uint32_t model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64);
    if (index == -1 || model == kNone || int32_t(memory.Load32(RawTagAddress(model) + 148)) <= index)
        return result;
    uint32_t name = memory.Load32(memory.Load32(RawTagAddress(model) + 152) + uint32_t(index) * 32);
    result = ObjectMarkersGet(memory, ctx, base, object, name, markers, 2, false);
    if (int32_t(result) > 1)
    {
        double half = double(memory.LoadFloat(0x82022DC0));  // lis -32254 + 11712: 0.5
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

// player_head_positions_get(r3 out) -> how many (at most 16): marker 157 of
// each player's (TLS 96, 880 bytes) unit (+40). Saves r26-r31, a 256-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(823637D8, player_head_positions_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, players = objects::TlsSlot(ctx, 96), marker = PushFrame(memory, ctx, 26, 256) + 80, count = 0;
    for (uint32_t player = cseries::DataNextHandle(players, kNone); player != kNone && count < 16;
         player = cseries::DataNextHandle(players, player))
    {
        uint32_t unit = memory.Load32(memory.Load32(players + 68) + (player & 0xFFFF) * 880 + 40);
        if (unit == kNone)
            continue;
        ObjectMarkersGet(memory, ctx, base, unit, 157, marker, 1, false);
        CopyPoint(memory, out + count++ * 12, marker + 96);
    }
    return count;
})

// animation_layers_velocity_get(r3 layers, r5 out velocity, r6 out turn) ->
// the r3 that leaves: animation_state_velocity_get of the second layer
// (+52) when it plays, else the first's, else zeros (name unconfirmed).
H3_REPLACE_STORES(820E1CE8, animation_layers_velocity_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t layers = ctx.r3.u32, out = ctx.r5.u32, turn = ctx.r6.u32;
    auto playing = [&](uint32_t state) {
        return memory.Load8(state + 17) != 0 && memory.Load32(state) != kNone && memory.Load16(state + 10) < 0x8000;
    };
    uint32_t state = playing(layers + 52) ? layers + 52 : playing(layers) ? layers : 0;
    if (state == 0)
    {
        memory.Store32(turn, memory.Load32(kRealZero));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, 0);
        return layers;
    }
    // Set once sub_820E6368 has made its constant.
    if ((memory.Load32(0x827C88A4) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 32);
    uint32_t result = Call(ctx, base, sub_822FAF30, state, buffer.Address(0), buffer.Address(16));
    CopyOut(memory, out, buffer.Address(0), 12);
    memory.Store32(turn, objects::Load32(buffer.Address(16)));
    return result;
})

// object_zone_turn_check(r3 object, r4 optional out flag) -> whether it is
// in the zone whose turn it is (the scenario's s16 list +1164 / +1168 by
// game time + index, unless its bit in TLS 556 is set); the flag: once
// every +1176 ticks whether it is in any of those at +1180, else 1. Saves
// r25-r31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(820E0CC8, object_zone_turn_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, flag = ctx.r4.u32, scenario = memory.Load32(0x827CFF08), result = 0;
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
        uint32_t word = memory.Load32(objects::TlsSlot(ctx, 556) + uint32_t((turn >> 5) * 4));
        if ((word >> (turn & 31) & 1) == 0)
            result = inside(1168, turn);
    }
    if (flag == 0)
        return result;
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

// object_markers_get_sets_1 / _2 / _3(r3 object, r4 out markers, r6 s16
// sets) -> how many: marker names 451 (flag 1) and 452 (2); 453 (0x20), 454
// (0x40) and 455 (0x80); 456 (0x800) and 457 (0x1000). Saves r28-r31, a
// 128-byte frame (names unconfirmed).
H3_REPLACE_STORES(820D0668, object_markers_get_sets_1, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 1, 451 }, { 2, 452 } });
})
H3_REPLACE_STORES(820D06F0, object_markers_get_sets_2, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 0x20, 453 }, { 0x40, 454 }, { 0x80, 455 } });
})
H3_REPLACE_STORES(820D07B8, object_markers_get_sets_3, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    return MarkerSetsGet(memory, ctx, base, { { 0x800, 456 }, { 0x1000, 457 } });
})
