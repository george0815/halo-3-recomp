// Scripts, players, users and effects: more callers
// (docs/ROADMAP.md 6.4; addresses 8208-821D). Plain H3_REPLACE_INT (replace.h)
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

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_82089910);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8208B0E8);
PPC_EXTERN_FUNC(sub_820905C8);
PPC_EXTERN_FUNC(sub_820980E8);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_8209CB80);
PPC_EXTERN_FUNC(sub_8209FCB8);
PPC_EXTERN_FUNC(sub_8209FF18);
PPC_EXTERN_FUNC(sub_820AAF90);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820AC748);
PPC_EXTERN_FUNC(sub_820B3C10);
PPC_EXTERN_FUNC(sub_820BAE18);
PPC_EXTERN_FUNC(sub_820D55C8);
PPC_EXTERN_FUNC(sub_820D5B10);
PPC_EXTERN_FUNC(sub_820D5BC8);
PPC_EXTERN_FUNC(sub_820D5C20);
PPC_EXTERN_FUNC(sub_820F1820);
PPC_EXTERN_FUNC(sub_8210FF20);
PPC_EXTERN_FUNC(sub_821963B0);
PPC_EXTERN_FUNC(sub_821FD070);
PPC_EXTERN_FUNC(sub_822071F0);
PPC_EXTERN_FUNC(sub_8224D840);
PPC_EXTERN_FUNC(sub_8226D188);
PPC_EXTERN_FUNC(sub_82276F88);
PPC_EXTERN_FUNC(sub_82285E70);
PPC_EXTERN_FUNC(sub_823348F0);
PPC_EXTERN_FUNC(sub_823A0038);
PPC_EXTERN_FUNC(sub_823AF800);
PPC_EXTERN_FUNC(sub_824735A0);
PPC_EXTERN_FUNC(sub_8247BB78);
PPC_EXTERN_FUNC(sub_824878C8);
PPC_EXTERN_FUNC(sub_82527FE8);
PPC_EXTERN_FUNC(sub_825281E0);
PPC_EXTERN_FUNC(sub_82569990);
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

    // An element of the data array at Load32(global), `size` bytes each.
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
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    // A definition of the tag `datum`, at its instance's +4.
    uint32_t Tag(uint32_t datum) { return Load32(objects::RawTagAddress(datum) + 4); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The game's random number (TLS 700) on, and its upper half.
    uint32_t Random16(const PPCContext& ctx)
    {
        uint32_t seed = objects::TlsSlot(ctx, 700), next = Load32(seed) * 0x19660D + 0x3C6EF35F;
        Store32(seed, next);
        return next >> 16;
    }

    // The first argument (a node of 0x827EA8E0) of the expression a script thread is at.
    uint32_t ThreadArgument(uint32_t thread)
    {
        uint32_t nodes = Load32(0x827EA8E0), top = thread + uint32_t(Short(thread + 16));  // lis -32129 - 22304
        return Load32(Element(nodes, Load32(Element(nodes, Load32(top + 36), 24) + 16), 24) + 8);
    }
}

// users_update(r3) -> r3: the four users (0x831401E8: 2512 bytes) by sub_82089910, and while the game runs the
// controllers' (+10048) numbers, in order for those signed in.
H3_REPLACE_INT(82089640, users_update, {
    constexpr uint32_t kUsers = 0x831401E8;  // lis -31980 + 488
    uint32_t value = ctx.r3.u32, game = objects::TlsSlot(ctx, 128), result = value;
    bool runs = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    Call(ctx, base, sub_8247BB78, value);
    for (uint32_t i = 0; i < 4; ++i)
    {
        result = Call(ctx, base, sub_82089910, kUsers + i * 2512, value);
        Store32(kUsers + 10048 + i * 4, 4);
    }
    uint32_t count = 0;
    for (uint32_t i = 0; runs && i < 4; ++i)
    {
        uint32_t index = result = Call(ctx, base, sub_8208B0E8, i);
        if (index == kNone)
            continue;
        uint32_t user = kUsers + index * 2512;
        result = Call(ctx, base, sub_8208A4C8, user);
        Store32(kUsers + 10048 + index * 4, True(result) || (Load16(user) & 4) != 0 ? count++ : 4u);
    }
    Store8(kUsers + 10064, 0);
    return result;
})

// object_header_block_allocate(r3 object, r4 s16 block, r5 s16 bytes, r6 s16 alignment bits) -> bool: the object's memory (TLS 8; header
// +6 bytes, +8, +12) grown by it, cleared, and the block {s16 bytes, s16 offset}; or an empty one.
H3_REPLACE_INT(820E3120, object_header_block_allocate, {
    uint32_t object = ctx.r3.u32, offset = uint32_t(int32_t(int16_t(ctx.r4.u16))), bytes = ctx.r5.u32, header = Header(ctx, object);
    if (int16_t(bytes) == 0)
    {
        uint32_t block = Load32(header + 12) + offset;
        Store16(block + 2, 0xFFFF);
        Store16(block, 0);
        return 1;
    }
    uint32_t mask = objects::ShiftBit(uint32_t(int32_t(int16_t(ctx.r6.u16)))) - 1, more = uint32_t(int32_t(int16_t(bytes))) + mask;
    uint32_t place = Call(ctx, base, sub_82285E70, objects::TlsSlot(ctx, 8), Load32(header + 8), uint32_t(Short(header + 6)) + more, 0u, 0u, 1u);
    Store32(header + 8, place);
    if (place == 0)
    {
        uint32_t block = Data(ctx, object) + offset;
        Store16(block + 2, 0xFFFF);
        Store16(block, 0);
        return 0;
    }
    uint32_t before = uint32_t(Short(header + 6));
    Store32(header + 12, place + objects::TlsSlot(ctx, 8));
    Store16(header + 6, before + more);
    uint32_t block = Data(ctx, object) + offset;
    Store16(block, bytes);
    Store16(block + 2, (before + mask) & ~mask);
    Call(ctx, base, sub_8258E5C0, Load32(header + 12) + before, 0u, more);
    return 1;
})

// cinematic_sounds_update() -> r3: the cinematic's sounds (TLS 248: tag, +4 start, +8 frame, +12 end; definition +12: 20 bytes,
// +16) whose frame has come since the last tick; at the end sub_824878C8.
H3_REPLACE_INT(820A6F80, cinematic_sounds_update, {
    uint32_t result = ctx.r3.u32, state = objects::TlsSlot(ctx, 248);
    if (Load32(state) == kNone)
        return result;
    uint32_t definition = Tag(Load32(state)), before = Load32(state + 8), time = objects::TlsSlot(ctx, 188);
    int32_t passed;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        double seconds = Single(Single(double(int32_t(Load32(time + 12) - Load32(state + 4)))) * Real(time + 8));
        double frames = Single(seconds * Real(0x8202AF7C) + Real(0x82022DC0));  // lis -32253 - 20612, lis -32254 + 8700 + 3012
        uint32_t now = uint32_t(objects::TruncateToInt32(frames));
        passed = int32_t(now - before);
        Store32(state + 8, now);
    }
    int32_t count = passed > 0 ? int32_t(Load32(definition + 8)) : 0;
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = Load32(definition + 12) + uint32_t(i) * 20, sound = Load32(entry + 16);
        if (sound == kNone)
            continue;
        int32_t frame = int32_t(Load32(entry)), now = int32_t(Load32(objects::TlsSlot(ctx, 248) + 8));
        if (frame > now || frame <= now - passed)
            continue;
        ctx.f1.f64 = Real(0x820221FC);  // lis -32254 + 8700
        result = Call(ctx, base, sub_821FD070, sound);
    }
    state = objects::TlsSlot(ctx, 248);
    if (int32_t(Load32(state + 8)) >= int32_t(Load32(state + 12)) && Load32(state) != kNone)
        result = Call(ctx, base, sub_824878C8, result);
    return result;
})

// players_update_activity() -> r3: each player's (TLS 96: +4 flag 1, +20 id) flag for being here, by the session
// (sub_823A0038); a change as an event (sub_823AF800), or at once (sub_82276F88).
H3_REPLACE_INT(821D9960, players_update_activity, {
    if (Load8(objects::TlsSlot(ctx, 128) + 20) == 4)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(20), event = frame.Address(0), player;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 96));
    while ((player = Call(ctx, base, sub_82084740, iterator)) != 0)
    {
        uint32_t flags = Load32(player + 4), now = flags & 1;
        bool tell = false;
        if ((flags & 2) != 0)
            continue;
        if (!True(Call(ctx, base, sub_820905C8)))
            now = 1;
        else if (!True(Call(ctx, base, sub_820807A0)))
        {
            now = Call(ctx, base, sub_823A0038, player + 20) & 0xFF;
            tell = true;
        }
        if ((flags & 1) == now)
            continue;
        if (tell)
        {
            Store32(event + 4, 0);
            Store8(event, now);
            Call(ctx, base, sub_823AF800, 0u, Load32(iterator + 4), event);
            continue;
        }
        Store32(player + 4, now != 0 ? flags | 1 : flags & ~1u);
        if (now != 0)
            Call(ctx, base, sub_82276F88, Load32(iterator + 4));
    }
    return 0;
})

// simulation_world_get_actor_bits(r3 world {.., +148 actors 160 bytes}) -> r3: the bits of its sixteen actors there are, and all its views
// in the state 3 (5 for those of the kind 2) have (+128).
H3_REPLACE_INT(82097FA8, simulation_world_get_actor_bits, {
    uint32_t world = ctx.r3.u32, bits = 0;
    for (uint32_t i = 0; i < 16; ++i)
    {
        if (Load32(world + 148 + i * 160) != kNone)
            bits |= 1u << i;
    }
    GuestFrame frame(ctx, base, 48);
    uint32_t found = frame.Address(0), iterator = frame.Address(8);
    Store32(iterator, 20);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, sub_820980E8, world, iterator, found)))
    {
        uint32_t view = Load32(found);
        if (int32_t(Load32(view + 48)) >= (Load32(view + 4) == 2 ? 5 : 3))
            bits &= Load32(view + 128);
    }
    return bits;
})

// points_group_by_distance(r3 {s16 groups, s16 count, .. 20 bytes: s16 +14 group}, f1 distance) -> r3: the points in groups: those
// sub_82569990 has for the first without one.
H3_REPLACE_INT(820D0840, points_group_by_distance, {
    uint32_t points = ctx.r3.u32, hidden = ctx.r4.u32, result = points;
    const double distance = ctx.f1.f64;
    int32_t count = Short(points + 2);
    Store16(points, 0);
    for (int32_t i = 0; i < count; ++i)
        Store16(points + 14 + uint32_t(i) * 20, 0xFFFF);
    GuestFrame frame(ctx, base, 80);
    uint32_t bits = frame.Address(0);
    for (int32_t i = 0; i < Short(points + 2); ++i)
    {
        if (Load16(points + 14 + uint32_t(i) * 20) != 0xFFFF)
            continue;
        uint32_t group = Load16(points);
        Store16(points, group + 1);
        ctx.f1.f64 = distance;
        result = Call(ctx, base, sub_82569990, points, hidden, uint32_t(i), bits);
        for (int32_t j = 0; j < Short(points + 2); ++j)
        {
            if ((Load32(bits + uint32_t(j >> 5) * 4) & (1u << (j & 31))) != 0)
                Store16(points + 14 + uint32_t(j) * 20, group);
        }
    }
    return result;
})

// object_get_relative_velocities(r3 object, r4 linear, r5 angular, r6 out, r7 out, each or 0) -> bool: its velocities less what moves it
// (sub_8209FF18 at its center), and that: both parts.
H3_REPLACE_INT(82129C18, object_get_relative_velocities, {
    uint32_t object = ctx.r3.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    const uint32_t velocities[] = {ctx.r4.u32, ctx.r5.u32};
    GuestFrame frame(ctx, base, 96);
    uint32_t b = frame.Address(0), a = frame.Address(16), center = frame.Address(32);
    Copy(a, 0x8203AA90, 12);  // lis -32252 - 21872
    Copy(b, 0x8203AA90, 12);
    Call(ctx, base, sub_8209CB80, object, velocities[0], velocities[1]);
    Call(ctx, base, sub_8209FCB8, object, center);
    uint32_t result = Call(ctx, base, sub_8209FF18, object, center, a, b, 1u, 0u);
    if (True(result))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t velocity : velocities)
        {
            for (uint32_t i = 0; velocity != 0 && i < 12; i += 4)
                StoreFloat(velocity + i, Single(Real(velocity + i) - Real(b + i)));
        }
    }
    if (first != 0)
        Copy(first, a, 12);
    if (second != 0)
        Copy(second, b, 12);
    return result;
})

// object_involves_player(r3 object) -> bool: a player (+380) is it, rides on it (+12, next +8: each the same way), or it is on one
// of one's (+16); or it is a weapon or such with its flag 2 (u8 +352).
H3_REPLACE_INT(820F1820, object_involves_player, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    uint32_t unit = Call(ctx, base, sub_820AC748, object, 4099u);
    if (unit != 0 && Load32(unit + 380) != kNone)
        return 1;
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        uint32_t element = Data(ctx, child);
        if (True(Call(ctx, base, sub_820F1820, child)))
            return 1;
        child = Load32(element + 8);
    }
    for (uint32_t parent = Load32(data + 16); parent != kNone;)
    {
        uint32_t element = Data(ctx, parent);
        unit = Call(ctx, base, sub_820AC748, parent, 4099u);
        if (unit != 0 && Load32(unit + 380) != kNone)
            return 1;
        parent = Load32(element + 16);
    }
    uint32_t type = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154))));
    return (type & 12) != 0 && (Load8(data + 352) & 2) != 0 ? 1u : 0u;
})

// hs_evaluate_begin(r4 thread, r5 first) -> r3: a script's "begin": its expressions (0x827EA8E0) one after the other
// (sub_820AAF90), and the last one's value returned (sub_820AB8A0).
H3_REPLACE_INT(820AB580, hs_evaluate_begin, {
    uint32_t handle = ctx.r4.u32, first = ctx.r5.u32, thread = TlsElement(ctx, 108, handle, 1316);
    GuestFrame frame(ctx, base, 48);
    uint32_t place = frame.Address(0), reference = frame.Address(4);
    uint32_t next = Call(ctx, base, sub_8224D840, handle, 4u, 2u, 0u), value = Call(ctx, base, sub_8224D840, handle, 4u, 2u, place);
    if (next == 0 || value == 0)
        return value;
    if (True(first))
    {
        Store32(next, ThreadArgument(thread));
        Store32(value, 0);
    }
    uint32_t expression = Load32(next);
    if (expression == kNone)
        return Call(ctx, base, sub_820AB8A0, handle, Load32(value));
    Store32(reference, 0);
    Store16(reference, 1);
    Store16(reference + 2, Load16(place));
    uint32_t result = Call(ctx, base, sub_820AAF90, handle, expression, Load32(reference), 0u);
    Store32(next, Load32(Element(Load32(0x827EA8E0), Load32(next), 24) + 8));  // lis -32129 - 22304
    return result;
})

// player_get_game_choice(r3 player, r4 out, r5 out, each or 0) -> bool: whether the round (TLS 100 + 0x13D4C: 1 .. 10) is this player's
// to choose in (sub_8226D188), in the game's kind 2 with the variant 5.
H3_REPLACE_INT(820A08C0, player_get_game_choice, {
    uint32_t player = ctx.r3.u32, out = ctx.r4.u32, second = ctx.r5.u32;
    if (player == kNone)
        return 0;
    uint32_t engine = objects::TlsSlot(ctx, 100), index = Load32(engine + 0x13D4C), options = objects::TlsSlot(ctx, 128) + 16;
    if (int32_t(index) < 1 || int32_t(index) > 10 || Load32(0x827C5F00 + index * 4) == 0)  // lis -32132 + 24320
        return 0;
    if (Load32(options) != 2 || True(Call(ctx, base, sub_822071F0, player)))
        return 0;
    if (Load32(options) != 2 || int16_t(Load32(options + 552)) != 5)
        return 0;
    uint32_t result = Call(ctx, base, sub_8226D188, player);
    if (True(result) && out != 0)
    {
        uint32_t choice = Load32(engine + ((player & 0xFFFF) + 14438) * 4);
        Store32(out, choice != kNone ? Load32(engine + choice * 84 + 428) : kNone);
    }
    if (second != 0 && Load32(objects::TlsSlot(ctx, 216) + ((player & 0xFFFF) + 29) * 4) != kNone)
        Store32(second, Load32(engine + ((player & 0xFFFF) + 14614) * 4));
    return result;
})

// actor_move_along_direction(r3 actor, r4 object, r5, r6 direction or 0, r7) -> r3: sub_820BAE18 with the way it goes: its path's (+1768,
// +2068), sub_821963B0's, the given or its facing (+940), flat.
H3_REPLACE_INT(820BACC8, actor_move_along_direction, {
    uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, a = ctx.r5.u32, given = ctx.r6.u32, b = ctx.r7.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t direction = frame.Address(0);
    if ((Load16(actor + 1726) & 2) != 0)
        Copy(direction, actor + 1768, 12);
    else if ((Load32(actor + 1720) & 2) != 0)
        Copy(direction, actor + 2068, 12);
    else if (Short(actor + 1512) < 3 || !True(Call(ctx, base, sub_821963B0, actor + 1516, handle, 1u, 0u, direction, 0u, 0u)))
        Copy(direction, given != 0 ? given : actor + 940, 12);
    const double none = Real(0x8202251C);  // lis -32254 + 8700 + 800
    StoreFloat(direction + 8, none);
    Call(ctx, base, sub_8209B308, direction);
    if (ctx.f1.f64 == none)
        Copy(direction, actor + 940, 12);
    ctx.f1.f64 = Real(0x820221FC);
    return Call(ctx, base, sub_820BAE18, handle, object, direction, 0u, a, b);
})

// effect_source_update_place(r3 sound source {.., +4 tag, +68 object, +76 marker, +80, +124 position, +136, +164 forward, +176}, r4 {position,
// forward, up}) -> bool: its place and the point before it, for a definition with the flag 4.
H3_REPLACE_INT(8210FDD0, effect_source_update_place, {
    uint32_t source = ctx.r3.u32, place = ctx.r4.u32, object = Load32(source + 68), result = 1;
    if ((object == kNone ? Load32(source + 80) : object) == kNone)
        return 1;
    uint32_t flags = Load32(Tag(Load32(source + 4)));
    if ((flags & 4) == 0)
        return 1;
    if ((flags & 0x80) != 0)
    {
        Copy(source + 124, place, 12);
        Copy(source + 164, place + 12, 12);
        Copy(source + 176, place + 24, 12);
    }
    else if (object != kNone)
    {
        uint32_t marker = Call(ctx, base, sub_8210FF20, object, uint32_t(Load16(source + 76)), source + 124, source + 164, source + 176);
        if (!True(Call(ctx, base, sub_824735A0, object, marker, source + 124, source + 164, source + 176)))
            result = 0;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(source + 136 + i, Single(Real(source + 124 + i) + Real(source + 164 + i)));
    Call(ctx, base, sub_823348F0, source + 164, source + 176);
    return result;
})

// ambient_effects_update() -> r3: the five repeating effects (TLS 444: 120 bytes, s16 +4 left, s16 +6 ticks, flag 1 of +8, +112 and
// +116 seconds): each time one is due sub_82527FE8, and after the last sub_825281E0.
H3_REPLACE_INT(820AD6A0, ambient_effects_update, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t i = 0; i < 5; ++i)
    {
        uint32_t effect = objects::TlsSlot(ctx, 444) + i * 120;
        if ((Load16(effect + 8) & 1) == 0 || Short(effect + 4) <= 0)
            continue;
        Store16(effect + 6, Load16(effect + 6) - 1);
        if (Short(effect + 6) > 0)
            continue;
        result = Call(ctx, base, sub_82527FE8, i);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            double least = Real(effect + 112), range = Single(Real(effect + 116) - least);
            double random = Single(double(Random16(ctx)) * Real(0x82000B34));  // lis -32256 + 2868
            double seconds = Single(random * range + least), ticks = double(Short(objects::TlsSlot(ctx, 188) + 4));
            Store16(effect + 6, uint32_t(objects::TruncateToInt32(Single(seconds * ticks + Real(0x82022DC0)))));  // lis -32254 + 11712
        }
        Store16(effect + 4, Load16(effect + 4) - 1);
        if (Short(effect + 4) <= 0)
            result = Call(ctx, base, sub_825281E0, i);
    }
    return result;
})

// players_get_visible_clusters(r3 out 512 bytes, r4 cameras) -> r3: what the players' clusters (TLS 96: +36), or their cameras'
// (TLS 716: 968 bytes, +284), see (sub_820D55C8), all together.
H3_REPLACE_INT(820D5478, players_get_visible_clusters, {
    uint32_t out = ctx.r3.u32, cameras = ctx.r4.u32, count = 0, player;
    GuestFrame frame(ctx, base, 608);
    uint32_t iterator = frame.Address(4), list = frame.Address(16), bits = frame.Address(48);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 96));
    while ((player = Call(ctx, base, sub_82084740, iterator)) != 0)
    {
        if (!True(cameras))
        {
            Store16(list + count++ * 2, Load16(player + 36));
            continue;
        }
        uint32_t handle = Load32(iterator + 4);
        for (uint32_t i = Call(ctx, base, sub_820D5BC8, handle); i != kNone; i = Call(ctx, base, sub_820D5C20, handle, i))
            Store16(list + count++ * 2, Load16(objects::TlsSlot(ctx, 716) + i * 968 + 284));
    }
    uint32_t result = Call(ctx, base, sub_8258E5C0, out, 0u, 512u);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t cluster = list + i * 2;
        if (Load8(cluster) == 255)
            continue;
        Call(ctx, base, sub_820D55C8, uint32_t(Load16(cluster)), bits);
        result = Call(ctx, base, sub_820D5B10, out, bits, out);
    }
    return result;
})

// hs_evaluate_object_cast(r3 s16 type, r4 thread, r5 first) -> r3: a script's object as another type: its expression evaluated
// (sub_820AAF90), then its value, or none for an object (s8 +154) not of the type (0x82034174).
H3_REPLACE_INT(82120138, hs_evaluate_object_cast, {
    uint32_t type = ctx.r3.u32, handle = ctx.r4.u32, first = ctx.r5.u32, thread = TlsElement(ctx, 108, handle, 1316);
    GuestFrame frame(ctx, base, 64);
    uint32_t place = frame.Address(0), reference = frame.Address(4);
    uint32_t value = Call(ctx, base, sub_8224D840, handle, 4u, 2u, place);
    if (value == 0)
        return 0;
    if (True(first))
    {
        Store32(reference, 0);
        Store16(reference, 1);
        Store16(reference + 2, Load16(place));
        return Call(ctx, base, sub_820AAF90, handle, ThreadArgument(thread), Load32(reference), 0u);
    }
    uint32_t object = Load32(value);
    if (object != kNone)
    {
        uint32_t types = uint32_t(Short(0x82034174 + uint32_t(int32_t(int16_t(type - 23))) * 2));  // lis -32253 + 16756
        if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(Data(ctx, object) + 154)))) & types) == 0)
            object = kNone;
    }
    return Call(ctx, base, sub_820AB8A0, handle, object);
})

// actor_prop_set_next_look(r3 actor, r4 prop reference, r5 wait, r6 update) -> r3: its tracking's (TLS 360: 256 bytes, +176) next time:
// none, or the time and a random part of seconds (for an s8 +28 over 0); then sub_820B3C10.
H3_REPLACE_INT(820C80F0, actor_prop_set_next_look, {
    uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, update = ctx.r6.u32, reference = TlsElement(ctx, 104, prop, 60);
    uint32_t handle = Load32(reference + 20);
    if (handle == kNone)
        return actor;
    uint32_t tracking = TlsElement(ctx, 360, handle, 256);
    if (tracking == 0 || tracking + 116 == 0)
        return actor;
    if (!True(ctx.r5.u32))
        Store32(tracking + 176, kNone);
    else if (objects::LoadS8(reference + 28) >= 1)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        uint32_t time = objects::TlsSlot(ctx, 188);
        double random = Single(double(Random16(ctx)) * Real(0x82000B34));  // lis -32256 + 2868
        double seconds = Single(random * Real(0x820242D8) + Real(0x82024264));  // lis -32254 + 11712 + 5400, + 5284
        double ticks = Single(seconds * double(Short(time + 4)) + Real(0x82022DC0));
        Store32(tracking + 176, uint32_t(objects::TruncateToInt32(ticks)) + Load32(time + 12));
    }
    return True(update) ? Call(ctx, base, sub_820B3C10, actor, prop, kNone) : actor;
})
