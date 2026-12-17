// Object matrices and clusters, text and caches.
// Plain H3_REPLACE_INT / _FLOAT (replace.h) that store directly, in the
// original's order; the replay compares every byte (missed_stores.h). Names
// are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820817B0);
PPC_EXTERN_FUNC(sub_82082308);
PPC_EXTERN_FUNC(sub_8208B370);
PPC_EXTERN_FUNC(sub_820948E8);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820AC748);
PPC_EXTERN_FUNC(sub_820E3730);
PPC_EXTERN_FUNC(sub_820E3C40);
PPC_EXTERN_FUNC(sub_820F5268);
PPC_EXTERN_FUNC(sub_820FC8C8);
PPC_EXTERN_FUNC(sub_820FC958);
PPC_EXTERN_FUNC(sub_8210AE98);
PPC_EXTERN_FUNC(sub_8212F300);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_821929C8);
PPC_EXTERN_FUNC(sub_82193660);
PPC_EXTERN_FUNC(sub_821B9F00);
PPC_EXTERN_FUNC(sub_821BF918);
PPC_EXTERN_FUNC(sub_821D74D8);
PPC_EXTERN_FUNC(sub_8225E100);
PPC_EXTERN_FUNC(sub_824932C8);
PPC_EXTERN_FUNC(sub_8258E5C0);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load8;
    using objects::Load16;
    using objects::Load32;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;
    constexpr uint32_t kOne = 0x820221FC;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (handle & 0xFFFF) * size;
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// palette_copy_padded(r3 palette {s32 +48 count, +452 entries of 32 bytes},
// r4 count, r5 out) -> r3: the rest filled with the default entry.
H3_REPLACE_INT(82107D58, palette_copy_padded, {
    uint32_t palette = ctx.r3.u32, out = ctx.r5.u32;
    int32_t wanted = ctx.r4.s32, count = int32_t(Load32(palette + 48));
    uint32_t result = Call(ctx, base, sub_820817B0, out, Load32(palette + 452), uint32_t(wanted > count ? count : wanted) * 32);
    for (int32_t i = int32_t(Load32(palette + 48)); i < wanted; i++)
        result = Call(ctx, base, sub_820817B0, out + uint32_t(i) * 32, 0x8203AAA8u, 32u);
    return result;
})

// player_may_respawn(r3 player) -> whether its timer (+720) has run out, in
// a game engine (sub_820F5268); else 1.
H3_REPLACE_INT(8212F628, player_may_respawn, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t player = ctx.r3.u32;
    if (!Truth(Call(ctx, base, sub_820F5268)) || player == kNone)
        return 1;
    Call(ctx, base, sub_821D74D8, TlsElement(ctx, tls::kPlayers, player, 880) + 720);
    return ctx.f1.f64 > Real(kZero) ? 1 : 0;
})

// device_write_fence(r3 device, r4 address, r5 value) -> r3: the address as
// a physical one into the command buffer (+48, limit +56), then the value.
H3_REPLACE_INT(821935E0, device_write_fence, {
    uint32_t device = ctx.r3.u32, address = ctx.r4.u32, value = ctx.r5.u32;
    if ((Load32(device + 22280) & 4) != 0)
        return Call(ctx, base, sub_821929C8, device, address, value);
    uint32_t out = Load32(device + 48);
    if (out > Load32(device + 56))
        out = Call(ctx, base, sub_82147618, device);
    Store32(out + 4, 6212);
    Store32(out + 8, (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF));
    Store32(device + 48, out + 8);
    return Call(ctx, base, sub_82193660, device, value);
})

// point_get_cluster_reference(r3 out, r4 s16 default, r5 point) -> out:
// the default, or sub_8225E100's when sub_821B9F00 finds ground.
H3_REPLACE_INT(820F4290, point_get_cluster_reference, {
    uint32_t out = ctx.r3.u32, fallback = ctx.r4.u32, point = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 112);
    ctx.f1.f64 = Real(kZero);
    Store16(out, fallback);
    Store16(buffer.Address(76), 0xFFFF);
    bool found = Truth(Call(ctx, base, sub_821B9F00, 0u, point, point, buffer.Address(16)));
    if (found)
        Store16(out, Load16(Call(ctx, base, sub_8225E100, buffer.Address(0), fallback, Load16(buffer.Address(76)))));
    return out;
})

// matrix_from_point_and_axes(r3 matrix, r4 point, r5 forward, r6 up) -> r3:
// scale 1.0, sub_8210AE98's rows, the point.
H3_REPLACE_INT(8210AE10, matrix_from_point_and_axes, {
    uint32_t matrix = ctx.r3.u32, point = ctx.r4.u32;
    Store32(matrix, Load32(kOne));
    for (uint32_t i = 40; i < 52; i += 4)
        Store32(matrix + i, Load32(kZero));
    uint32_t result = Call(ctx, base, sub_8210AE98, ctx.r5.u32, ctx.r6.u32, matrix + 4, matrix + 16, matrix + 28);
    CopyVector(matrix + 40, point);
    return result;
})

// object_multiply_by_parent_node(r3 object, r4 matrix) -> r3: by the first
// node (s16 +316) of the object at its +364.
H3_REPLACE_INT(8210ED60, object_multiply_by_parent_node, {
    uint32_t matrix = ctx.r4.u32, parent = Load32(Data(ctx, ctx.r3.u32) + 364);
    if (parent == kNone)
        return ctx.r3.u32;
    if (Call(ctx, base, sub_820AC748, parent, kNone) == 0)
        return 0;
    uint32_t data = Data(ctx, parent);
    return Call(ctx, base, sub_8209D1A0, data + uint32_t(Short(data + 316)), matrix, matrix);
})

// object_multiply_by_attached_node(r3 object, r4 matrix) -> r3: the same by
// the object at its state's (s16 +1018) +44.
H3_REPLACE_INT(82109A48, object_multiply_by_attached_node, {
    uint32_t matrix = ctx.r4.u32, data = Data(ctx, ctx.r3.u32), other = Load32(data + uint32_t(Short(data + 1018)) + 44);
    if (other == kNone)
        return ctx.r3.u32;
    if (Call(ctx, base, sub_820AC748, other, kNone) == 0)
        return 0;
    data = Data(ctx, other);
    return Call(ctx, base, sub_8209D1A0, data + uint32_t(Short(data + 316)), matrix, matrix);
})

// output_user_get_prompt(r3 user, r4, r5 out text) -> r3: from its string
// list (520 bytes, +360), expanded by sub_824932C8 (256 characters).
H3_REPLACE_INT(82134408, output_user_get_prompt, {
    uint32_t user = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32, globals = 0;
    Store16(out, 0);
    if (user > 3 || (globals = Load32(0x828C48DC)) == 0)
        return user;
    uint32_t index = Call(ctx, base, sub_8212F300, user);
    uint32_t entry = Load32(globals + 4) + index * 520;
    uint32_t strings = Load32(entry + 360);
    if (strings == kNone)
        return kNone;
    uint32_t result = Call(ctx, base, sub_821BF918, strings, which, out);
    return Truth(result) ? Call(ctx, base, sub_824932C8, user, out, 256u) : result;
})

// windows_find_by_user(r3 windows (32 of 1060 bytes), r4 user) -> the first
// in use (u8 +0) whose user (+28; 255 stands for 4) it is, or 0.
H3_REPLACE_INT(8208D7F8, windows_find_by_user, {
    uint32_t windows = ctx.r3.u32, user = ctx.r4.u32;
    for (uint32_t i = 0; i < 32; i++)
    {
        uint32_t window = windows + i * 1060;
        if (Load8(window) == 0)
            continue;
        uint32_t controller = Load32(window + 28);
        if ((controller == 255 ? 4u : Call(ctx, base, sub_8208B370, controller, user)) == user)
            return window;
    }
    return 0;
})

// storage_format_path(r3 out) -> r3: "/sto.." with the hex text
// (sub_820948E8) of the first key that is set, or the default one.
H3_REPLACE_INT(82094860, storage_format_path, {
    constexpr uint32_t kKeys = 0x8280A238;
    uint32_t out = ctx.r3.u32, key = 0x82001028, bytes = 16;
    if (Load8(kKeys) != 0 || Load8(kKeys + 64) != 0)
    {
        key = Load8(kKeys) != 0 ? kKeys : kKeys + 64;
        bytes = 64;
    }
    GuestFrame text(ctx, base, 272);
    Call(ctx, base, sub_820948E8, text.Address(0), 256u, key, bytes);
    return Call(ctx, base, sub_82082308, out, 0x82001014u, text.Address(0));
})

// thread_cache_reset() -> r3: the thread's (TLS 116, 50196 bytes) 1024
// entries to NONE, one more use.
H3_REPLACE_INT(8209E700, thread_cache_reset, {
    uint32_t cache = 0x82A18D30 + (objects::TlsSlot(ctx, tls::kThreadIndex) - 1) * 50196, entries = cache + 16400;
    Store8(cache + 16392, 1);
    Store32(cache + 16396, Load32(cache + 16396) + 1);
    uint32_t result = Call(ctx, base, sub_8258E5C0, entries, kNone, 1024u);
    Store16(entries + 33792, 0);
    return result;
})

// object_refresh_clusters(r3 object) -> r3: the collideable partition (TLS
// 12) at its cluster (+80) with its bounds, then sub_820FC8C8.
H3_REPLACE_INT(820FC838, object_refresh_clusters, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12);
    if ((Load8(header + 2) & 0x40) != 0 && (Load32(data + 4) & 0x200) != 0)
    {
        GuestFrame bounds(ctx, base, 64);
        Call(ctx, base, sub_820E3730, object, bounds.Address(0));
        Call(ctx, base, sub_820E3C40, object, bounds.Address(0));
        Call(ctx, base, sub_820FC958, Load32(ctx.r13.u32) + 12, object, Load32(data + 80), 20u, bounds.Address(0));
    }
    return Call(ctx, base, sub_820FC8C8, object);
})

// object_add_to_clusters(r3 object) -> r3: to the collideable partition (TLS
// 12, object flag 0x200) or the other (TLS 24), when it is connected.
H3_REPLACE_INT(820FC8C8, object_add_to_clusters, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), partition = 24;
    if ((Load8(header + 2) & 0x40) == 0)
        return object;
    GuestFrame bounds(ctx, base, 64);
    Call(ctx, base, sub_820E3730, object, bounds.Address(0));
    if ((Load32(data + 4) & 0x200) != 0)
    {
        Call(ctx, base, sub_820E3C40, object, bounds.Address(0));
        partition = 12;
    }
    return Call(ctx, base, sub_820FC958, Load32(ctx.r13.u32) + partition, object, Load32(data + 80), 20u, bounds.Address(0));
})
