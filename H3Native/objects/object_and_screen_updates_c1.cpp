// Object trees and lists, queries of the screen, sessions and players.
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

PPC_EXTERN_FUNC(sub_8208A9D8);
PPC_EXTERN_FUNC(sub_820950F8);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_820C9B58);
PPC_EXTERN_FUNC(sub_820FE330);
PPC_EXTERN_FUNC(sub_82105E70);
PPC_EXTERN_FUNC(sub_821B9F00);
PPC_EXTERN_FUNC(sub_82288C88);
PPC_EXTERN_FUNC(sub_822FA260);
PPC_EXTERN_FUNC(sub_8233D7F8);
PPC_EXTERN_FUNC(sub_823A1660);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_8246DDD8);
PPC_EXTERN_FUNC(sub_82526D28);
PPC_EXTERN_FUNC(sub_8258E090);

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
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;
    constexpr uint32_t kOne = 0x820221FC;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (handle & 0xFFFF) * size;
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// any_controller_present() -> whether one of the four has capabilities
// (sub_820950F8, flags 4) while sub_8208A9D8 allows it.
H3_REPLACE_INT(82096B40, any_controller_present, {
    GuestFrame buffer(ctx, base, 80);
    for (uint32_t i = 0; i < 4; i++)
        if (Truth(Call(ctx, base, sub_8208A9D8)) && Call(ctx, base, sub_820950F8, i, 4u, buffer.Address(0)) == 0)
            return 1;
    return 0;
})

// point_ground_height(r3 point, r5) -> f1: what sub_821B9F00 finds, or the
// least float.
H3_REPLACE_FLOAT(82122710, point_ground_height, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 80);
    uint32_t point = ctx.r3.u32;
    ctx.f1.f64 = Real(kZero);
    Store16(buffer.Address(60), 0xFFFF);
    if (Truth(Call(ctx, base, sub_821B9F00, 1u, point, ctx.r5.u32, buffer.Address(0))))
        return objects::LoadFloat(buffer.Address(0));
    return objects::LoadFloat(0x82022024);  // lis -32254 + 8228
})

// session_is_inactive() -> whether there is one (sub_8246DDD8) that
// sub_823A1660 says no to.
H3_REPLACE_INT(8208C7E8, session_is_inactive, {
    GuestFrame buffer(ctx, base, 16);
    Store32(buffer.Address(0), 0);
    if (!Truth(Call(ctx, base, sub_8246DDD8, buffer.Address(0))))
        return 0;
    uint32_t session = Load32(buffer.Address(0));
    return session != 0 && !Truth(Call(ctx, base, sub_823A1660, session)) ? 1 : 0;
})

// sound_channel_apply(r3 s16 channel (36 bytes), r4 parameters) -> r3: to
// its voice (s16 +12, 32 bytes).
H3_REPLACE_INT(8213E2D8, sound_channel_apply, {
    uint32_t parameters = ctx.r4.u32;
    int32_t voice = Short(Load32(0x827D1F08) + uint32_t(int32_t(int16_t(ctx.r3.u16))) * 36 + 12);
    Call(ctx, base, sub_822FA260, 0x829DFD80 + uint32_t(voice) * 32, Load32(parameters + 92), parameters);
    return Call(ctx, base, sub_82288C88, 0x827E3838u, voice, parameters, parameters + 120, 0u);
})

// player_mapping_get_appearance(r3 output user) -> its 968 bytes' (TLS 716)
// +272 with a player, scenario and u8 +284 set, or 0.
H3_REPLACE_INT(82088CD0, player_mapping_get_appearance, {
    uint32_t user = ctx.r3.u32;
    if (user == kNone || Load32(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) == kNone ||
        Load32(0x828A1ECC) == 0)
        return 0;
    uint32_t data = objects::TlsSlot(ctx, 716) + user * 968 + 4;
    return Load8(data + 280) != 255 ? data + 268 : 0;
})

// material_flags_get_stages(r3 flags) -> its bits 11 to 16.
H3_REPLACE_INT(8209E200, material_flags_get_stages, { return (ctx.r3.u32 >> 11) & 0x3F; })

// actor_damage_or_copy(r3 actor, r4, r5 out) -> a swarm's (u8 +7, +24)
// sub_82526D28, or 1 with the actor's 52 bytes (+844) copied.
H3_REPLACE_INT(820D1C58, actor_damage_or_copy, {
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, 2700), out = ctx.r5.u32;
    if (Load8(data + 7) != 0 && Load32(data + 24) != kNone)
        return Call(ctx, base, sub_82526D28, Load32(data + 24), ctx.r4.u32, out);
    Call(ctx, base, sub_8258E090, out, data + 844, 52u);
    return 1;
})

// object_changes_flush() -> r3: sub_8233D7F8 of each change (TLS 344: 32
// bytes, object +28), then empties the list.
H3_REPLACE_INT(82102B88, object_changes_flush, {
    uint32_t result = ctx.r3.u32, changes = objects::TlsSlot(ctx, 344);
    for (int32_t i = 0; i < int32_t(Load32(changes)); i++)
    {
        uint32_t change = changes + uint32_t(i) * 32;
        if (Load32(change + 28) != kNone)
            result = Call(ctx, base, sub_8233D7F8, change + 4);
        changes = objects::TlsSlot(ctx, 344);
    }
    Store32(changes, 0);
    Store32(changes + 2052, 0);
    Store32(changes + 2056, 0);
    Store8(changes + 2060, 0);
    return result;
})

// constraint_notify_bodies(r3, r4 event {+8, +12 bodies, +16 one of them})
// -> r3: sub_82105E70 of the component (144 bytes) of the one it names.
H3_REPLACE_INT(82105DF0, constraint_notify_bodies, {
    uint32_t event = ctx.r4.u32, first = Load32(event + 8), second = Load32(event + 12);
    uint32_t component = Call(ctx, base, sub_820FE330, second), a = second, b = first;
    if (Load32(event + 16) == first)
    {
        component = Call(ctx, base, sub_820FE330, first);
        a = first;
        b = second;
    }
    return Call(ctx, base, sub_82105E70, Load32(Load32(0x828C425C) + 68) + (component & 0xFFFF) * 144, event, a, b);
})

// points_test_line(r3 from, r4, r5 to, r6, r7, r8) -> r3: sub_820C9B58 along
// the direction between them.
H3_REPLACE_INT(8211D918, points_test_line, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 64);
    uint32_t from = ctx.r3.u32, a = ctx.r4.u32, to = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32;
    uint32_t direction = buffer.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(to + i) - Real(from + i)));
    Call(ctx, base, sub_8209B308, direction);
    return Call(ctx, base, sub_820C9B58, from, a, b, direction, c, c, d);
})

// screen_get_rectangle(r3 out {s16 top, left, bottom, right}) -> r3: the
// display's size (sub_824470D0), 8 at least.
H3_REPLACE_INT(82131060, screen_get_rectangle, {
    uint32_t out = ctx.r3.u32;
    Store16(out, 0);
    Store16(out + 2, 0);
    uint32_t size = Call(ctx, base, sub_824470D0);
    int32_t width = int16_t(uint16_t(Load32(size))), height = int16_t(uint16_t(Load32(size + 4)));
    Store16(out + 6, uint32_t(width > 8 ? width : 8));
    Store16(out + 4, uint32_t(height > 8 ? height : 8));
    return size;
})

// real_to_byte_floor(f3 fraction) -> the greatest byte whose 0.0 to 1.0
// value isn't above it, or 0.
H3_REPLACE_INT(8219DFE8, real_to_byte_floor, {
    ppc::FlushModeOff flushModeOff(ctx);
    double fraction = ctx.f3.f64;
    uint32_t byte = uint8_t(ppc::Fctidz(Single(fraction * Real(0x82000A2C))));  // 255.0
    while (byte != 0 && fraction < (byte == 255 ? Real(kOne) : Single(double(byte) * Real(0x82039294))))  // 1 / 255
        byte--;
    return byte;
})
