// Collision, local users, films and AI starts: callers
// (docs/ROADMAP.md 6.4; addresses 8208-821E). Plain H3_REPLACE_INT (replace.h)
// that store directly, in the original's order
// (missed_stores.h). Names are guesses ("name unconfirmed").
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_820803E0);
PPC_EXTERN_FUNC(sub_82080608);
PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_8208A2C8);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8208A588);
PPC_EXTERN_FUNC(sub_8208AF98);
PPC_EXTERN_FUNC(sub_8208B050);
PPC_EXTERN_FUNC(sub_8208D1F0);
PPC_EXTERN_FUNC(sub_820932E8);
PPC_EXTERN_FUNC(sub_8209CB80);
PPC_EXTERN_FUNC(sub_8209E680);
PPC_EXTERN_FUNC(sub_820A0538);
PPC_EXTERN_FUNC(sub_820AADA8);
PPC_EXTERN_FUNC(sub_820AAF90);
PPC_EXTERN_FUNC(sub_820AB278);
PPC_EXTERN_FUNC(sub_820ABB28);
PPC_EXTERN_FUNC(sub_820B0B70);
PPC_EXTERN_FUNC(sub_820B0D20);
PPC_EXTERN_FUNC(sub_820B36B8);
PPC_EXTERN_FUNC(sub_820C9C20);
PPC_EXTERN_FUNC(sub_820E61D0);
PPC_EXTERN_FUNC(sub_821159A0);
PPC_EXTERN_FUNC(sub_82122200);
PPC_EXTERN_FUNC(sub_82139160);
PPC_EXTERN_FUNC(sub_821391D0);
PPC_EXTERN_FUNC(sub_821A1F78);
PPC_EXTERN_FUNC(sub_821AB328);
PPC_EXTERN_FUNC(sub_821AB5C0);
PPC_EXTERN_FUNC(sub_821AB630);
PPC_EXTERN_FUNC(sub_821AC1A8);
PPC_EXTERN_FUNC(sub_821B1B68);
PPC_EXTERN_FUNC(sub_821B1C80);
PPC_EXTERN_FUNC(sub_821BBDA0);
PPC_EXTERN_FUNC(sub_821E2A68);
PPC_EXTERN_FUNC(sub_821EE360);
PPC_EXTERN_FUNC(sub_82249278);
PPC_EXTERN_FUNC(sub_8233E620);
PPC_EXTERN_FUNC(sub_8235BCD0);
PPC_EXTERN_FUNC(sub_823ADA60);
PPC_EXTERN_FUNC(sub_823FE230);
PPC_EXTERN_FUNC(sub_8250D248);
PPC_EXTERN_FUNC(sub_8250D890);
PPC_EXTERN_FUNC(sub_825510C0);
PPC_EXTERN_FUNC(sub_82551310);
PPC_EXTERN_FUNC(sub_8258E5C0);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at `array`, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    void Copy8(uint32_t to, uint32_t from)
    {
        uint32_t high = Load32(from), low = Load32(from + 4);
        Store32(to, high);
        Store32(to + 4, low);
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The network session the manager (0x82F11308) has, in any state but 0, or 0.
    uint32_t LiveSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }
}

// texture_set_check(r3 set {.., u8 +40 count, +168 textures}, r4, r5 result) -> r3: sub_821391D0 with the
// result 0x80040002 for a texture that isn't there, 0x80040003 for one with the flag 0x80000 (taken off).
H3_REPLACE_INT(821390B8, texture_set_check, {
    uint32_t set = ctx.r3.u32, argument = ctx.r4.u32, status = ctx.r5.u32;
    if (Load8(set + 40) != 0)
    {
        uint32_t i = 0;
        do
        {
            if (Call(ctx, base, sub_82139160, Load32(set + 168), i) != 0)
                status = 0x80040002;
            uint32_t flags = Load32(set + 168) + 4;
            if ((Load32(flags) & 0x80000) != 0)
            {
                status = 0x80040003;
                Store32(flags, Load32(flags) & ~0x80000u);
            }
            i = (i + 1) & 0xFF;
        } while (i < Load8(set + 40));
    }
    return Call(ctx, base, sub_821391D0, set, argument, status);
})

// network_session_get_mode() -> r3: the session's (+20480, while the flag 1 of +20476 is on), or -1.
H3_REPLACE_INT(8208DC48, network_session_get_mode, {
    uint32_t session = EstablishedSession();
    if (session == 0 || (Load32(session + 20476) & 1) == 0)
        return kNone;
    return Load32(session + 20480);
})

// text_can_break_between(r3 character before, r4 character after) -> bool: after one of the 12 at
// 0x8203B548, or with an East Asian one (sub_821AB5C0), unless one of the two forbids it.
H3_REPLACE_INT(821AB390, text_can_break_between, {
    uint32_t before = ctx.r3.u32, after = ctx.r4.u32;
    if (before == 0)
        return 0;
    bool notBefore = True(Call(ctx, base, sub_821AB630, after));
    bool notAfter = True(Call(ctx, base, sub_821AC1A8, before));
    if (!True(Call(ctx, base, sub_821AB328, before, 0x8203B548u, 12u)) &&  // lis -32252 - 19128
        !True(Call(ctx, base, sub_821AB5C0, before)) && !True(Call(ctx, base, sub_821AB5C0, after)))
        return 0;
    return !notBefore && !notAfter ? 1u : 0u;
})

// network_session_get_address(r3, r4 out {8 bytes}) -> bool: sub_823FE230's for the session (+0x682F0).
H3_REPLACE_INT(820946B8, network_session_get_address, {
    uint32_t out = ctx.r4.u32, session = LiveSession();
    if (session == 0 || Load32(session + 24) == 0)
        return 0;
    GuestFrame frame(ctx, base, 80);
    uint32_t result = Call(ctx, base, sub_823FE230, Load32(session + 0x682F0), 1u, frame.Address(0), 0u);
    if (True(result))
        Copy8(out, frame.Address(0));
    return result;
})

// widget_find_child(r3 {.., +16 handle: TLS 492}, r4, r5) -> handle: the first of its list (+4; TLS 260,
// 180 bytes) that sub_82249278 takes, or -1.
H3_REPLACE_INT(82107118, widget_find_child, {
    uint32_t owner = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    int32_t count = int32_t(Call(ctx, base, sub_821159A0, owner));
    if (count <= 0)
        return kNone;
    uint32_t list = TlsElement(ctx, 492, Load32(owner + 16), 136) + 4, elements = Load32(objects::TlsSlot(ctx, 260) + 68);
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t handle = Load32(list + uint32_t(i) * 4);
        if (True(Call(ctx, base, sub_82249278, elements + (handle & 0xFFFF) * 180, a, b)))
            return handle;
    }
    return kNone;
})

// screen_load_groups(r3 screen) -> r3: sub_821B1C80 for each of its groups (264 bytes: u16 +258 flag 2)
// that has no slot yet (the fourth's at +80).
H3_REPLACE_INT(821B21E0, screen_load_groups, {
    uint32_t screen = ctx.r3.u32, groups = Call(ctx, base, sub_821B1B68, screen), result = groups;
    for (int32_t i = 0; i < int32_t(Load32(groups)); ++i)
    {
        if ((Load16(Load32(groups + 4) + uint32_t(i) * 264 + 258) & 2) == 0)
            continue;
        uint32_t slot = i + 1 == 4 ? Load32(screen + 80) : Load32(screen + (uint32_t(i) + 1 + 44079) * 4);
        if (slot == kNone)
            result = Call(ctx, base, sub_821B1C80, screen, uint32_t(i));
    }
    return result;
})

// saved_film_read_block_header(r3 out {type, size}) -> bool: the next word of the film (0x8295E400):
// the type (0 or 1) in its two high bits, the size, not 0, in the others.
H3_REPLACE_INT(821E1010, saved_film_read_block_header, {
    uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t got = frame.Address(0), word = frame.Address(4);
    Store32(word, 0);
    Store32(got, 0);
    Call(ctx, base, sub_821EE360, 0x8295E400u, word, 4u, got);  // lis -32107 - 7248 + 0x10000 + 80
    if (Load32(got) != 4)
        return 0;
    uint32_t value = Load32(word), type = value >> 30, size = value & 0x3FFFFFFF;
    if (type > 1 || size == 0)
        return 0;
    Store32(out, type);
    Store32(out + 4, size);
    return 1;
})

// local_user_is_online(r3 user {.., s16 +2 controller}; 2512 bytes at 0x831401E8) -> bool: signed in
// (sub_8208A4C8, sub_8208B050), and its sign-in state is 2.
H3_REPLACE_INT(8208AF98, local_user_is_online, {
    uint32_t user = ctx.r3.u32;
    int32_t controller = Short(user + 2);
    if (controller < 0 || controller >= 4)
        return 0;
    bool ready = True(Call(ctx, base, sub_8208A4C8, user)) && True(Call(ctx, base, sub_8208B050, user));
    uint32_t state = Call(ctx, base, sub_8208A588, uint32_t(int32_t(user - 0x831401E8) / 2512));  // lis -31980 + 488
    return state == 2 && ready ? 1u : 0u;
})

// game_playback_is_active() -> bool: in a running game (TLS 128), by sub_820807A0, a film played
// (sub_821E2A68) or the film's flag (0x8295E5A0).
H3_REPLACE_INT(82084C68, game_playback_is_active, {
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return 0;
    if (!True(Call(ctx, base, sub_820807A0)))
        return 0;
    bool playing = True(Call(ctx, base, sub_821E2A68));
    return Load8(0x8295E5A0) != 0 || playing ? 1u : 0u;  // lis -32107 - 7248 + 0x101F0
})

// local_user_ids_update(r3 {kind, +4 four ids of 8 bytes}) -> bool changed: each local user's
// (sub_8208A2C8), of the kind 1 only those online (0 for the others).
H3_REPLACE_INT(820968C8, local_user_ids_update, {
    uint32_t ids = ctx.r3.u32, changed = 0;
    GuestFrame frame(ctx, base, 64);
    uint32_t id = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t user = 0x831401E8 + i * 2512, known = ids + 4 + i * 8;  // lis -31980 + 488
        Store32(id, 0);
        Store32(id + 4, 0);
        if (Load32(ids) != 1 || True(Call(ctx, base, sub_8208AF98, user)))
            Call(ctx, base, sub_8208A2C8, user, id);
        if (Load32(id) != Load32(known) || Load32(id + 4) != Load32(known + 4))
        {
            changed = 1;
            Copy8(known, id);
        }
    }
    return changed;
})

// collision_test_instance(r3 test {.., +4 fraction, +8 flags, .., +24 bsp, u8 +28 hit, +32 result}, r4 {.., +4
// instance}) -> r3: a hit (sub_820B0B70, sub_820B0D20) makes the fraction the result's lesser one, or 0 for the flag 1.
H3_REPLACE_INT(820B0AB0, collision_test_instance, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t test = ctx.r3.u32, instance = Load32(ctx.r4.u32 + 4);
    uint32_t result = Call(ctx, base, sub_820B0B70, Load32(Load32(test + 24)), instance);
    if (!True(result))
        return result;
    result = Call(ctx, base, sub_820B0D20, Load32(test + 24), instance, Load32(test + 8), Load32(test + 12), Load32(test + 16),
        Load32(test + 20), Load32(test + 32));
    if (!True(result))
        return result;
    double fraction;
    if ((Load16(test + 8) & 1) != 0)
        fraction = Real(0x8202251C);  // lis -32254 + 9500
    else
    {
        fraction = Real(test + 4);
        double found = Real(Load32(test + 32) + 4);
        if (fraction > found)
            fraction = found;
    }
    StoreFloat(test + 4, fraction);
    Store8(test + 28, 1);
    return result;
})

// biped_check_leap_end(r3 object) -> r3: a biped without a parent in the mode 1 (sub_820E61D0) and state 3
// (u8 +1218): sub_8233E620 with the action 8, and sub_821BBDA0 if it has the object +160.
H3_REPLACE_INT(821BBF08, biped_check_leap_end, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), result = object;
    if (Load32(data + 16) != kNone)
        return result;
    if ((objects::ShiftBit(Load8(header + 3)) & 1) != 0)
    {
        result = Call(ctx, base, sub_820E61D0, object);
        if (int16_t(result) == 1 && Load8(data + 1218) == 3)
        {
            GuestFrame frame(ctx, base, 96);
            uint32_t action = frame.Address(0);
            Store32(action + 12, 1);
            Store8(action, 1);
            Store32(action + 8, kNone);
            Store8(action + 1, 0);
            Store8(action + 16, 0);
            Store32(action + 4, kNone);
            result = Call(ctx, base, sub_8233E620, object, action);
        }
    }
    if (Load32(data + 160) != kNone)
        result = Call(ctx, base, sub_821BBDA0, object, 1u);
    return result;
})

// input_update() -> r3: the four controllers (0x827D1DA0: u8 +18 connected, +22 60 bytes each) for the
// milliseconds since the last time (0 to 100), then sub_821A1F78.
H3_REPLACE_INT(82080320, input_update, {
    constexpr uint32_t kInput = 0x827D1DA0;  // lis -32131 + 7584
    if (Load8(kInput) == 0)
        return ctx.r3.u32;
    uint32_t now = Call(ctx, base, sub_82080608);
    int32_t elapsed = int32_t(now - Load32(kInput + 4));
    elapsed = elapsed <= 0 ? 0 : elapsed >= 100 ? 100 : elapsed;
    Store8(kInput + 1, 0);
    Store32(kInput + 4, now);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t connected = Call(ctx, base, sub_820803E0, i, uint32_t(elapsed), kInput + 22 + i * 60, 0u);
        Store8(kInput + 18 + i, True(connected) ? 1 : 0);
    }
    return Call(ctx, base, sub_821A1F78);
})

// object_get_total_velocity(r3 object, r4 out {3 reals}) -> r3: its velocity, and for a biped, vehicle or giant
// what sub_8235BCD0 adds to it.
H3_REPLACE_INT(820FE0B0, object_get_total_velocity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, type = Load8(Header(ctx, object) + 3);
    uint32_t result = Call(ctx, base, sub_8209CB80, object, out, 0u);
    if ((objects::ShiftBit(type) & 0x1003) == 0)
        return result;
    if (object != kNone)
    {
        result = Call(ctx, base, sub_820A0538, object, 1u);
        if (!True(result))
            return result;
    }
    GuestFrame frame(ctx, base, 48);
    uint32_t added = frame.Address(0);
    result = Call(ctx, base, sub_8235BCD0, object, added);
    if (!True(result))
        return result;
    double x = Single(Real(out) + Real(added)), y = Single(Real(out + 4) + Real(added + 4)), z = Single(Real(out + 8) + Real(added + 8));
    StoreFloat(out, x);
    StoreFloat(out + 4, y);
    StoreFloat(out + 8, z);
    return result;
})

// ai_zones_update() -> r3: sub_8250D248 for each of the scenario's zones (+1820), then sub_8250D890 for one after
// the other (s16 +18 of TLS 112: the next) till one does something.
H3_REPLACE_INT(820A9B38, ai_zones_update, {
    uint32_t scenario = Load32(0x827CFF08), result = ctx.r3.u32;  // lis -32131 - 248
    if (int32_t(Load32(scenario + 1820)) <= 0)
        return result;
    for (int32_t zone = 0; zone < int32_t(Load32(scenario + 1820)); zone = int16_t(zone + 1))
        Call(ctx, base, sub_8250D248, uint32_t(zone));
    result = 0;
    for (int32_t left = int16_t(Load32(scenario + 1820)); left > 0 && !True(result); left = int16_t(left - 1))
    {
        uint32_t next = objects::TlsSlot(ctx, tls::kAiGlobals) + 18;
        if (Short(next) < 0 || Short(next) >= int32_t(Load32(scenario + 1820)))
            Store16(next, 0);
        result = Call(ctx, base, sub_8250D890, uint32_t(Short(next)));
        next = objects::TlsSlot(ctx, tls::kAiGlobals) + 18;
        Store16(next, Load16(next) + 1);
    }
    return result;
})

// effect_new_on_surfaces(r3, r4 surface {s16, s16}, r5 surface, r6, r7, r8, r9, reals) -> r3: sub_820C9C20 with the
// two surfaces' flags (0x3F0 of their u16, 16 for the second's 0x1000).
H3_REPLACE_INT(820C9B58, effect_new_on_surfaces, {
    uint32_t a = ctx.r3.u32, surfaces[] = {ctx.r4.u32, ctx.r5.u32}, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32, e = ctx.r9.u32;
    uint32_t homes[] = {ctx.r1.u32 + 28, ctx.r1.u32 + 36}, flags = 0;  // its arguments' places on the stack
    Store32(homes[0], surfaces[0]);
    Store32(homes[1], surfaces[1]);
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (!True(Call(ctx, base, sub_820B36B8, homes[i])))
            break;
        uint32_t table = Call(ctx, base, sub_8209E680, uint32_t(Load16(homes[i])));
        uint32_t kind = Load16(Load32(table + 4) + uint32_t(Short(homes[i] + 2)) * 8);
        flags |= kind & 0x3F0;
        if (i == 1 && (kind & 0x1000) != 0)
            flags |= 16;
    }
    return Call(ctx, base, sub_820C9C20, a, surfaces[0], surfaces[1], b, c, flags, d, e);
})

// biped_update_posture_animation(r3 object) -> r3: sub_82122200 on its animation (s16 +336) with the weapon class's
// (+116: 300 bytes at 0x8279D458) name; the flag 0x200 (s16 +1018) off if it starts.
H3_REPLACE_INT(82122138, biped_update_posture_animation, {
    uint32_t data = Data(ctx, ctx.r3.u32), animation = data + uint32_t(Short(data + 336)), flags = data + uint32_t(Short(data + 1018));
    uint32_t kind = Load32(animation + 116), entry = kind <= 2 ? 0x8279D458 + kind * 300 : 0;  // lis -32134 - 11176
    uint32_t name = Load32(0x8273DDF8) * 2 + Load32(entry + 28) + animation + 176;             // lis -32140 - 8716 + 4
    uint32_t result = Call(ctx, base, sub_82122200, animation, name, 226u, 226u, 491u, 31u);
    if (True(result))
        Store16(flags, Load16(flags) & 0xFDFF);
    return result;
})

// actor_new_for_unit(r3 unit) -> actor's +20 (TLS 108, 1316 bytes), or -1: a new one of the kind 3
// (sub_820AADA8) with the unit in it.
H3_REPLACE_INT(820AACD8, actor_new_for_unit, {
    uint32_t unit = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, 336)) == 0 || unit == kNone)
        return kNone;
    uint32_t handle = Call(ctx, base, sub_820AADA8, 3u, kNone, 1u);
    if (handle == kNone)
        return kNone;
    uint32_t element = TlsElement(ctx, 108, handle, 1316);
    Call(ctx, base, sub_820AAF90, handle, unit, 0x00030000u, 0u);
    if ((Load8(element + 29) & 1) != 0)
        Call(ctx, base, sub_820AB278, handle);
    uint32_t result = Load32(element + 20);
    Call(ctx, base, sub_820ABB28, handle, 1u);
    return result;
})

// path_search_start(r3 search) -> bool: its tables empty, then sub_82551310 if it may (sub_825510C0); s16 +120 counts
// the failures, from 32 again to 0.
H3_REPLACE_INT(820CD758, path_search_start, {
    uint32_t search = ctx.r3.u32, result = 0;
    Store16(search + 178, 0);
    Store16(search + 0x220B4, 1);
    Call(ctx, base, sub_8258E5C0, search + 0x240BA, kNone, 16384u);
    double none = Real(0x82021694);  // lis -32254 + 5780
    StoreFloat(search + 152, none);
    Store16(search + 148, kNone);
    StoreFloat(search + 156, none);
    if (True(Call(ctx, base, sub_825510C0, search)))
        result = Call(ctx, base, sub_82551310, search);
    if (True(result))
        return result;
    if (Load16(search + 120) == 0)
    {
        Store16(search + 120, 32);
        return result;
    }
    int32_t failures = int16_t(Load16(search + 120) + 1);
    Store16(search + 120, uint32_t(failures));
    if (failures > 32)
        Store16(search + 120, 0);
    return result;
})

// notifications_drop_stale(r3 {32 of 1060 bytes: u8 used, u8 +2, +28 local user}) -> r3: those of a user who is gone, or
// of one who isn't the one sub_8208D1F0 names alone.
H3_REPLACE_INT(8208D360, notifications_drop_stale, {
    uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t count = Call(ctx, base, sub_8208D1F0, frame.Address(0)), only = Load32(frame.Address(0)), result = count;
    for (uint32_t entry = list; entry != list + 32 * 1060; entry += 1060)
    {
        uint32_t index = Load32(entry + 28);
        if (Load8(entry) == 0 || index == 255)
            continue;
        uint32_t user = 0x831401E8 + index * 2512;  // lis -31980 + 488
        result = Call(ctx, base, sub_8208A4C8, user);
        bool there = True(result) || (Load16(user) & 4) != 0;
        if (!there || (count == 1 && only != 255 && index != only && Load8(entry + 2) != 0))
            Store8(entry, 0);
    }
    return result;
})

// game_variant_get_packed(r3 session, r4 out or 0, r5 out size or 0) -> r3: sub_820932E8's kind; of the kind 2 the variant
// is packed ('gvar', sub_823ADA60) into +4504 (size +4508) when it is a new one (+4500).
H3_REPLACE_INT(82093218, game_variant_get_packed, {
    uint32_t session = ctx.r3.u32, out = ctx.r4.u32, outSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t data = frame.Address(0), size = frame.Address(4);
    Store32(size, 0);
    Store32(data, 0);
    uint32_t kind = Call(ctx, base, sub_820932E8, session, data, size);
    if (kind != 2 || Load32(data) == 0)
    {
        Store32(session + 4504, 0);
        Store32(session + 4508, 0);
    }
    else if (Load32(session + 4500) != Load32(session + 1676))
        Store32(session + 4504, Call(ctx, base, sub_823ADA60, Load32(data), Load32(size), 0x67766172u, 10u, 0u, session + 4508));
    if (out != 0)
        Store32(out, Load32(session + 4504));
    if (outSize != 0)
        Store32(outSize, Load32(session + 4504) != 0 ? Load32(session + 4508) : 0u);
    return kind;
})
