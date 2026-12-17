// Object physics connections, players, squads, controllers and small helpers.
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

PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_82088DF8);
PPC_EXTERN_FUNC(sub_82088EF8);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8208A588);
PPC_EXTERN_FUNC(sub_8208AA70);
PPC_EXTERN_FUNC(sub_8208B288);
PPC_EXTERN_FUNC(sub_8208E2A8);
PPC_EXTERN_FUNC(sub_8208FCD0);
PPC_EXTERN_FUNC(sub_8208FD80);
PPC_EXTERN_FUNC(sub_820E61D0);
PPC_EXTERN_FUNC(sub_82112470);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_82189498);
PPC_EXTERN_FUNC(sub_821AAF98);
PPC_EXTERN_FUNC(sub_821BB730);
PPC_EXTERN_FUNC(sub_821BB950);
PPC_EXTERN_FUNC(sub_82278020);
PPC_EXTERN_FUNC(sub_8248BFA0);
PPC_EXTERN_FUNC(sub_8254CA40);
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
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;
    constexpr uint32_t kOne = 0x820221FC;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// players_count_active() -> the players with flag 1 and not 2 (+4).
H3_REPLACE_INT(82098870, players_count_active, {
    GuestFrame buffer(ctx, base, 32);
    uint32_t iterator = buffer.Address(4), count = 0;
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    Store32(iterator + 4, kNone);
    Store32(iterator + 8, kNone);
    while (uint32_t player = Call(ctx, base, sub_82084740, iterator))
        if ((Load32(player + 4) & 3) == 1)
            count++;
    return count;
})

// render_object_list_constructor(r3) -> r3: 1792 bytes of entries (+292)
// and the fields around them.
H3_REPLACE_INT(82192118, render_object_list_constructor, {
    uint32_t list = ctx.r3.u32;
    Call(ctx, base, sub_82189498, list);
    Store32(list, 0x8204AE74);  // lis -32251 - 20876: its functions
    for (uint32_t offset : { 256u, 260u, 264u, 268u, 284u, 288u, 2084u })
        Store32(list + offset, 0);
    Store8(list + 276, 0);
    Store32(list + 272, Load32(kOne));
    Store32(list + 280, kNone);
    Call(ctx, base, sub_8258E5C0, list + 292, 0u, 1792u);
    return list;
})

// controller_input_allowed() -> whether a user is signed in (state 2, or the
// override), with sub_8208AA70 and the global that enables it.
H3_REPLACE_INT(8208A9D8, controller_input_allowed, {
    bool online = Call(ctx, base, sub_8208AA70) != 0, signedIn = Load8(0x83142A68 + 204) != 0;
    for (uint32_t i = 0; !signedIn && i < 4; i++)
        signedIn = Call(ctx, base, sub_8208A588, i) == 2;
    return online && signedIn && Load8(0x828086B6) != 0 ? 1 : 0;
})

// path_make_short(r3 path, r4 out) -> r3: 80 characters, without what
// follows the prefix when it has it.
H3_REPLACE_INT(8208FC38, path_make_short, {
    uint32_t path = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame buffer(ctx, base, 544);
    uint32_t text = buffer.Address(0), copy = buffer.Address(256);
    Call(ctx, base, sub_82082070, text, path, 256u);
    Store8(text + 255, 0);
    if (Truth(Call(ctx, base, sub_8208FCD0, text, 0x82000E0Cu)))
    {
        Call(ctx, base, sub_82082070, copy, path, 256u);
        Store8(copy + 255, 0);
        uint32_t length = Call(ctx, base, sub_821AAF98, text);
        Call(ctx, base, sub_8208FD80, copy, 8u, length - 8, text);
    }
    uint32_t result = Call(ctx, base, sub_82082070, out, text, 80u);
    Store8(out + 79, 0);
    return result;
})

// teams_are_enemies(r3 team, r4 team) -> whether: the game engine's
// (sub_82278020) in multiplayer, the alliance bits (TLS 276) in campaign.
H3_REPLACE_INT(8209C9F8, teams_are_enemies, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    uint32_t mode = Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16);
    if (mode == 2)
        return Call(ctx, base, sub_82278020, a, b);
    if (a == b)
        return 0;
    if (mode != 1 || a > 15 || b > 15)
        return 1;
    uint32_t bit = a * 16 + b;
    return (Load32(objects::TlsSlot(ctx, 276) + (bit / 32 + 89) * 4) >> (bit % 32) & 1) ^ 1;
})

// squads_update_spawning() -> r3: sub_8254CA40 of every squad with flag
// 0x100 (u16 +2), while the AI is on.
H3_REPLACE_INT(820A9A98, squads_update_spawning, {
    uint32_t result = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return result;
    GuestFrame buffer(ctx, base, 64);
    uint32_t iterator = buffer.Address(4);
    Store32(iterator, objects::TlsSlot(ctx, tls::kSquads));
    Store32(iterator + 4, kNone);
    Store32(iterator + 8, kNone);
    while (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        uint32_t squad = Call(ctx, base, sub_82084740, iterator);
        result = Load32(iterator + 4) & 0xFFFF;
        if (squad == 0)
            break;
        if ((Load16(squad + 2) & 0x100) != 0)
            result = Call(ctx, base, sub_8254CA40, result);
    }
    return result;
})

// object_reconnect_physics(r3 object, r4 whole tree, r5 always) -> r3: when
// it is active (header flag 1) and its kind has physics.
H3_REPLACE_INT(821BBD00, object_reconnect_physics, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object);
    bool tree = Truth(ctx.r4.u32);
    if (!Truth(ctx.r5.u32) && (Load8(header + 2) & 1) == 0)
        return object;
    uint32_t result = Call(ctx, base, sub_82112470, object, Load32(Load32(header + 12)));
    if (!Truth(result))
        return result;
    return tree ? Call(ctx, base, sub_821BB950, object) : Call(ctx, base, sub_821BB730, object);
})

// signed_in_user_find(r3 controller) -> the index of the user (4 of 2512
// bytes, controller s16 +2) signed in there, or NONE.
H3_REPLACE_INT(8208B0E8, signed_in_user_find, {
    uint32_t controller = ctx.r3.u32;
    for (uint32_t i = 0; controller != kNone && i < 4; i++)
    {
        uint32_t user = 0x831401E8 + i * 2512;
        bool present = Truth(Call(ctx, base, sub_8208A4C8, user)) || (Load16(user) & 4) != 0;
        if (present && uint32_t(Short(user + 2)) == controller)
            return i;
    }
    return kNone;
})

// storage_is_idle() -> whether sub_8208E2A8 finds nothing, and not both
// bytes of its global are set.
H3_REPLACE_INT(8208E208, storage_is_idle, {
    constexpr uint32_t kFlags = 0x829E7980;
    GuestFrame buffer(ctx, base, 32);
    Store32(buffer.Address(0), 0);
    if (Call(ctx, base, sub_8208E2A8, buffer.Address(0)) != 0 || Load32(buffer.Address(0)) != 0)
        return 0;
    return Load8(kFlags + 1) != 0 && Load8(kFlags) != 0 ? 0 : 1;
})

// device_write_depth_state(r3 device, r4 format) -> r3: six words into the
// command buffer (+48, limit +56).
H3_REPLACE_INT(82193660, device_write_depth_state, {
    uint32_t device = ctx.r3.u32, out = Load32(device + 48), result = device;
    bool special = ctx.r4.u32 == 0x28280136;
    if (out > Load32(device + 56))
        out = result = Call(ctx, base, sub_82147618, device);
    for (uint32_t word : { 0xC0022100u, 6209u, uint32_t(-1793), special ? 0x100u : 0u, 6448u, special ? 3u : 0u })
        Store32(out += 4, word);
    Store32(device + 48, out);
    return result;
})

// thread_scratch_release(r3 state) -> r3: when it is 1, clears the thread's
// 256 bytes and gives its cache entry back.
H3_REPLACE_INT(82088D50, thread_scratch_release, {
    uint32_t state = ctx.r3.u32;
    if (Load32(state) != 1)
        return state;
    uint32_t result = Call(ctx, base, sub_8258E5C0, 0x827CF608 + objects::TlsSlot(ctx, tls::kThreadIndex) * 256, 0u, 256u);
    uint32_t globals = Load32(0x8274B898 + 8);
    if (Load32(globals + 40) != kNone)
    {
        uint32_t cache = globals + 0x30000 - 20448, entry = Call(ctx, base, sub_82088DF8, cache, 0u);
        result = Call(ctx, base, sub_82088EF8, Load32(cache + 100), entry);
    }
    Store32(state, 0);
    return result;
})

// object_can_be_reset(r3 object) -> whether a biped, vehicle or crate (types
// 0, 1, 12) isn't a biped with flag 4 (+276) that sub_820E61D0 refuses.
H3_REPLACE_INT(821BA488, object_can_be_reset, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), type = Load8(header + 3);
    if (type != 0 && type != 1 && type != 12)
        return 0;
    if (type == 0 && (Load32(Load32(header + 12) + 276) & 4) != 0)
        return uint16_t(Call(ctx, base, sub_820E61D0, object)) == 0 ? 1 : 0;
    return 1;
})

// controller_update_look_setting(r3 user 0 to 3, or 255) -> r3: its
// profile's (value 669, +112) or 0.0.
H3_REPLACE_INT(8208B1E0, controller_update_look_setting, {
    uint32_t user = ctx.r3.u32, value = Load32(kZero);
    if (user > 3 && user != 255)
        return user;
    uint32_t result = Call(ctx, base, sub_8208B288, user);
    if (result != 0)
        result = Call(ctx, base, sub_8248BFA0, result, 0u, 669u);
    if (result != 0)
        value = Load32(result + 112);
    Store32(0x828C4934 + (user == 255 ? 4 : user) * 4, value);
    return result;
})
