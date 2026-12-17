// Scripts, contacts, sound channels and the network: callers
// (docs/ROADMAP.md 6.4; addresses 8208-821A). Plain H3_REPLACE_INT (replace.h)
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

PPC_EXTERN_FUNC(sub_82080608);
PPC_EXTERN_FUNC(sub_82080618);
PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_8208B0E8);
PPC_EXTERN_FUNC(sub_8208B370);
PPC_EXTERN_FUNC(sub_8208B418);
PPC_EXTERN_FUNC(sub_8208C9A8);
PPC_EXTERN_FUNC(sub_8209A080);
PPC_EXTERN_FUNC(sub_820A9548);
PPC_EXTERN_FUNC(sub_820AAE70);
PPC_EXTERN_FUNC(sub_820AB278);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820AF9F0);
PPC_EXTERN_FUNC(sub_820B4630);
PPC_EXTERN_FUNC(sub_820B56D0);
PPC_EXTERN_FUNC(sub_820B57F0);
PPC_EXTERN_FUNC(sub_820B6938);
PPC_EXTERN_FUNC(sub_820B7B98);
PPC_EXTERN_FUNC(sub_820C3870);
PPC_EXTERN_FUNC(sub_820D10F0);
PPC_EXTERN_FUNC(sub_820D4560);
PPC_EXTERN_FUNC(sub_820D45D0);
PPC_EXTERN_FUNC(sub_820D4C50);
PPC_EXTERN_FUNC(sub_820D4E10);
PPC_EXTERN_FUNC(sub_820D4F60);
PPC_EXTERN_FUNC(sub_820D5040);
PPC_EXTERN_FUNC(sub_820D5140);
PPC_EXTERN_FUNC(sub_820D5218);
PPC_EXTERN_FUNC(sub_820D63F8);
PPC_EXTERN_FUNC(sub_820D7A80);
PPC_EXTERN_FUNC(sub_820D7D58);
PPC_EXTERN_FUNC(sub_820D8058);
PPC_EXTERN_FUNC(sub_820F58A8);
PPC_EXTERN_FUNC(sub_820FE330);
PPC_EXTERN_FUNC(sub_82101748);
PPC_EXTERN_FUNC(sub_821018A0);
PPC_EXTERN_FUNC(sub_82104E40);
PPC_EXTERN_FUNC(sub_82104E90);
PPC_EXTERN_FUNC(sub_82104F30);
PPC_EXTERN_FUNC(sub_8210F7E8);
PPC_EXTERN_FUNC(sub_8210FB00);
PPC_EXTERN_FUNC(sub_82119CD8);
PPC_EXTERN_FUNC(sub_82119D60);
PPC_EXTERN_FUNC(sub_82122F80);
PPC_EXTERN_FUNC(sub_821238A8);
PPC_EXTERN_FUNC(sub_82126978);
PPC_EXTERN_FUNC(sub_82126AC8);
PPC_EXTERN_FUNC(sub_82131060);
PPC_EXTERN_FUNC(sub_821364B0);
PPC_EXTERN_FUNC(sub_82137AA8);
PPC_EXTERN_FUNC(sub_8219F6E8);
PPC_EXTERN_FUNC(sub_8219F780);
PPC_EXTERN_FUNC(sub_821EC740);
PPC_EXTERN_FUNC(sub_8221A048);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_82286E08);
PPC_EXTERN_FUNC(sub_822FA1E0);
PPC_EXTERN_FUNC(sub_82353AC8);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_823EE8A8);
PPC_EXTERN_FUNC(sub_824095C0);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_8246FC30);
PPC_EXTERN_FUNC(sub_82489AF0);
PPC_EXTERN_FUNC(sub_8251B100);
PPC_EXTERN_FUNC(sub_8251B1D8);
PPC_EXTERN_FUNC(sub_8252A618);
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

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    void Copy8(uint32_t to, uint32_t from)
    {
        uint32_t high = Load32(from), low = Load32(from + 4);
        Store32(to, high);
        Store32(to + 4, low);
    }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        return Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, clock);  // lis -32116 + 17532
    }

    void ClearBit(uint32_t words, int32_t bit)
    {
        uint32_t word = words + uint32_t(bit >> 5) * 4;
        Store32(word, Load32(word) & ~(1u << (bit & 31)));
    }

    // The game object a physics body (kind 1: u8 +24) stands for, by its s8 +16, or 0.
    uint32_t OwnerOf(uint32_t body)
    {
        return Load8(body + 24) == 1 ? body + uint32_t(int32_t(int8_t(Load8(body + 16)))) : 0;
    }

    // Whether a game runs (TLS 128).
    bool GameRuns(uint32_t game)
    {
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }
}

// recorded_animation_apply(r3 {.., +32 cutscene flag}, r4 unit) -> bool: a unit under its control (u16 +1096 flag 0x80): its moves
// (sub_820D7A80, sub_820D7D58) but in the game mode 4, then its flags 0x100 and 0x200 to +392's 0x40000 and 0x80000.
H3_REPLACE_INT(820D7948, recorded_animation_apply, {
    uint32_t animation = ctx.r3.u32, unit = ctx.r4.u32, data = Data(ctx, unit);
    if ((Load16(data + 1096) & 0x80) == 0)
        return 0;
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != 4)
    {
        int32_t place = int32_t(Load32(animation + 32));
        if (place != -1 && (place < 0 || place >= int32_t(Load32(Load32(0x827CFF08) + 608))))  // lis -32131 - 248
        {
            Store32(animation + 32, kNone);
            Store16(data + 1096, Load16(data + 1096) & 0xFF7F);
            return 0;
        }
        Call(ctx, base, sub_820D7A80, animation, unit);
        Call(ctx, base, sub_820D7D58, animation, unit);
    }
    uint32_t flags = Load16(data + 1096), control = Load32(data + 392) & ~0xC0000u;
    Store32(data + 392, control | ((flags & 0x100) != 0 ? 0x40000 : 0) | ((flags & 0x200) != 0 ? 0x80000 : 0));
    Call(ctx, base, sub_820D8058, unit, data + 1896, data + 1896);
    return 1;
})

// actor_update_player_in_path(r3 actor, r4 {.., +80 vector, +108, u8 +116}) -> r3: +1416 the distance to the nearest player's unit (+40) that is
// no further than sub_820D10F0 allows, or 0.
H3_REPLACE_INT(820D0FB8, actor_update_player_in_path, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOne = 0x820221FC;  // lis -32254 + 8700
    uint32_t handle = ctx.r3.u32, path = ctx.r4.u32, actor = Actor(ctx, handle);
    StoreFloat(actor + 1416, Real(kOne + 800));
    if (Load8(path + 116) == 0 || Load32(actor + 20) == kNone)
        return handle;
    double farthest = Real(kOne - 2920), nearest = farthest, one = Real(kOne);
    uint32_t argument = Load32(path + 108);
    GuestFrame frame(ctx, base, 96);
    uint32_t place = frame.Address(0), iterator = frame.Address(20);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    for (uint32_t player = Call(ctx, base, sub_82084740, iterator); player != 0; player = Call(ctx, base, sub_82084740, iterator))
    {
        uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        Call(ctx, base, sub_8209A080, unit, place);
        double x = Single(Real(place) - Real(actor + 856)), z = Single(Real(place + 8) - Real(actor + 864)), y = Single(Real(place + 4) - Real(actor + 860));
        double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        Call(ctx, base, sub_820D10F0, path, path + 80, argument, unit);
        if (ctx.f1.f64 > Single(distance - one) && nearest > distance)
            nearest = distance;
    }
    if (!(nearest == farthest))
        StoreFloat(actor + 1416, nearest);
    return 0;
})

// game_globals_get_damage_scale(r3, r4 keys, r5, r6 second keys) -> real: the product of those found (sub_820F58A8 with 0x82337698) in the globals'
// table (+216: 12 bytes, the second with the campaign option 0x80): 16 bytes by the key, 8 by the second.
H3_REPLACE_FLOAT(820F5770, game_globals_get_damage_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCompare = 0x82337698;  // lis -32205 + 30360
    const uint32_t keys[] = {ctx.r3.u32, ctx.r4.u32}, secondKeys[] = {ctx.r5.u32, ctx.r6.u32};
    double scale = Real(0x820221FC);  // lis -32254 + 8700
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), options = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    uint32_t table = Load32(Load32(0x827CF604) + 216) + ((options & 0x80) != 0 ? 12 : 0);  // lis -32131 - 2556
    GuestFrame frame(ctx, base, 96);
    for (uint32_t key : keys)
    {
        Store32(frame.Address(0), key);
        uint32_t index = Call(ctx, base, sub_820F58A8, frame.Address(0), Load32(table + 4), Load32(table), 16u, kCompare, 0u);
        if (index == kNone)
            continue;
        uint32_t entry = Load32(table + 4) + index * 16;
        for (uint32_t second : secondKeys)
        {
            Store32(frame.Address(4), second);
            index = Call(ctx, base, sub_820F58A8, frame.Address(4), Load32(entry + 8), Load32(entry + 4), 8u, kCompare, 0u);
            if (index != kNone)
                scale = Single(Real(Load32(entry + 8) + index * 8 + 4) * scale);
        }
    }
    return float(scale);
})

// network_update() -> r3: on (0x827FC4F8), with the clock held (0x828C447C): the three sessions (0x68378 bytes), the connections (sub_821238A8), in
// the game kind 7 sub_824095C0, sub_82126978 and sub_82126AC8.
H3_REPLACE_INT(82122E40, network_update, {
    constexpr uint32_t kNetwork = 0x827FC4F8, kHeld = 0x828C447C, kObjects = 0x828C4454;  // lis -32128 - 15112, lis -32116 + 17532, + 17492
    if (Load8(kNetwork) == 0)
        return ctx.r3.u32;
    Store8(kNetwork + 1, 1);
    Store8(kHeld, 1);
    Store32(kHeld + 4, Call(ctx, base, sub_82080608));
    for (uint32_t i = 0; i < 3; ++i)
        Call(ctx, base, sub_82122F80, Load32(kObjects + 12) + i * 0x68378);
    Call(ctx, base, sub_821238A8, Load32(kObjects + 8));
    constexpr uint32_t kSimulation = 0x82808560;  // lis -32127 - 31392
    if (Load8(kSimulation + 3) == 0)
    {
        uint32_t world = Load32(kSimulation + 20);
        if (Load32(world + 8) == 7 && True(Call(ctx, base, sub_82080618)))
            Call(ctx, base, sub_824095C0, Load32(world + 4) + 4248);
    }
    Call(ctx, base, sub_82126978, Load32(kObjects - 8));
    Call(ctx, base, sub_82126AC8, Load32(kObjects));
    Store8(kHeld, 0);
    uint32_t now = Call(ctx, base, sub_82080608);
    Store32(kHeld + 4, now);
    Store8(kNetwork + 1, 0);
    return now;
})

// session_tracker_update() -> r3: on (0x8280A390: u8 +12), every 2 seconds its search (sub_823EE8A8); the found ones (5120 bytes each) not heard of
// for 4 seconds are emptied (u8 +13: changed).
H3_REPLACE_INT(820905F8, session_tracker_update, {
    constexpr uint32_t kTracker = 0x8280A390;  // lis -32127 - 23664
    if (Load8(kTracker + 12) == 0)
        return ctx.r3.u32;
    uint32_t last = Load32(kTracker + 16), result = ClockNow(ctx, base, sub_82080608);
    if (int32_t(result - last) > 2000)
    {
        GuestFrame frame(ctx, base, 96);
        uint32_t message = frame.Address(0), address = frame.Address(16);
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(message + i, 0);
        Store16(address + 18, 4);
        Store16(message, 7);
        Store32(address, kNone);
        Store16(address + 16, 1001);
        Copy8(message + 8, kTracker + 24);
        Call(ctx, base, sub_823EE8A8, Load32(kTracker + 8), address, 2u, 16u, message);
        result = ClockNow(ctx, base, sub_82080608);
        Store32(kTracker + 16, result);
    }
    for (int32_t i = 0; i < int32_t(Load32(kTracker + 32)); ++i)
    {
        uint32_t found = Load32(kTracker + 36) + uint32_t(i) * 5120;
        if (Load8(found) == 0)
            continue;
        uint32_t heard = Load32(found + 4);
        result = ClockNow(ctx, base, sub_82080608);
        if (int32_t(result - heard) <= 4000)
            continue;
        result = Call(ctx, base, sub_8258E5C0, found, 0u, 5120u);
        Store8(kTracker + 13, 1);
    }
    return result;
})

// hs_evaluate_equality(r3 s16 function, r4 thread, r5) -> r3: the two arguments of the script's expression (sub_8224DAC0: 4 bytes each, as long as its
// type says: 0x820341C8) are the same, or for the function 14 not: its result (sub_820AB8A0).
H3_REPLACE_INT(820AB760, hs_evaluate_equality, {
    uint32_t function = ctx.r3.u32, thread = ctx.r4.u32, argument = ctx.r5.u32, element = TlsElement(ctx, 108, thread, 1316);
    uint32_t nodes = Load32(Load32(0x827EA8E0) + 68);  // lis -32129 - 22304
    auto node = [&](uint32_t handle) { return nodes + (handle & 0xFFFF) * 24; };
    uint32_t call = node(Load32(element + uint32_t(Short(element + 16)) + 36));
    uint32_t type = Load16(node(Load32(node(Load32(call + 16)) + 8)) + 4);
    GuestFrame frame(ctx, base, 48);
    uint32_t value = frame.Address(0);
    Store16(value + 2, type);
    Store16(value, type);
    uint32_t arguments = Call(ctx, base, sub_8224DAC0, thread, 2u, value, argument);
    if (arguments == 0)
        return 0;
    int32_t size = Short(0x820341C8 + uint32_t(int32_t(int16_t(type))) * 2);  // lis -32253 + 16840
    Store32(value, 0);
    bool same = true;
    for (int32_t i = 0; i != size && same; ++i)
        same = Load8(arguments + uint32_t(i)) == Load8(arguments + 4 + uint32_t(i));
    Store8(value, (int16_t(function) == 14 ? !same : same) ? 1 : 0);
    return Call(ctx, base, sub_820AB8A0, thread, Load32(value));
})

// online_activity_countdowns_update() -> r3: but in playback (sub_820807A0): the first counter (sub_82119CD8) one less (sub_8219F6E8) every 0x82809AB8
// milliseconds, under 0x82809AC0 the four users' notices off; the second (sub_82119D60, sub_8219F780) the same.
H3_REPLACE_INT(82119B98, online_activity_countdowns_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = Call(ctx, base, sub_820807A0);
    if (True(result))
        return result;
    constexpr uint32_t kTimes = 0x827E86CC, kSettings = 0x828087A8 + 4880;  // lis -32129 - 31028, lis -32127 - 30808
    uint32_t now = Call(ctx, base, sub_82080608);
    int32_t first = int32_t(Call(ctx, base, sub_82119CD8)), second = int32_t(Call(ctx, base, sub_82119D60));
    result = uint32_t(second);
    uint32_t elapsed = now - Load32(kTimes);
    if (first > 0 && int32_t(elapsed) >= 0 && elapsed > Load32(kSettings))
    {
        Store32(kTimes, now);
        --first;
        result = Call(ctx, base, sub_8219F6E8, uint32_t(first));
        if (Single(double(first)) < Real(kSettings + 8))
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                Store8(0x828974D0 + i * 28 + 7, 0);  // lis -32119 + 29904
                result = Call(ctx, base, sub_8246FC30, i);
            }
        }
    }
    if (second > 0 && now - Load32(kTimes + 4) > Load32(kSettings + 4))
    {
        Store32(kTimes + 4, now);
        result = Call(ctx, base, sub_8219F780, uint32_t(second - 1));
    }
    int32_t started = int32_t(Load32(kTimes + 12));
    if (started > 0 && int32_t(now - uint32_t(started)) >= 10000)
        Store32(kTimes + 12, 0);
    Store32(kTimes + 8, now);
    return result;
})

// network_get_game_mode() -> r3: 0x8280A6C0's when set or without a session; else the session's: its host's own (+0x60910: +140), or 1 when the group's
// (+0x60A10) says so.
H3_REPLACE_INT(8208D9C8, network_get_game_mode, {
    uint32_t mode = Load32(0x8280A6C0);  // lis -32127 - 22856 + 8
    if (Load8(0x82F11308) == 0)          // lis -32015 + 4872
        return mode;
    uint32_t session = Load32(0x82F11308 + 88);
    if (session == 0 || Load32(session + 0x679F8) == 0 || mode != 0)
        return mode;
    if (EstablishedSession() == 0)
        return 0;
    uint32_t own = session + 20232 + 0x60910, group = session + 20232 + 0x60A10;
    bool host = Load32(session + 40) != kNone && Load32(session + 19092) == Load32(session + 44);
    if (host && (Load32(own + 40) & 1) != 0)
        return Load32(own + 48 + 92);
    if ((Load32(group + 40) & 1) == 0 || Load32(group + 48 + 8) != 0)
        return 0;
    return Load32(group + 48 + 92) == 1 ? 1u : 0u;
})

// event_manager_get_input(r3 manager, r4 controller or 255, r5 out user or 0) -> event: in the menus (game mode 3) the shared queue's (4); else its first, if
// the controller may have it (sub_82489AF0), or a user's own (0 to 3; sub_8208B370).
H3_REPLACE_INT(8208C860, event_manager_get_input, {
    uint32_t manager = ctx.r3.u32, controller = ctx.r4.u32, out = ctx.r5.u32;
    if (out != 0)
        Store32(out, 4);
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (GameRuns(game) && Load32(game + 16) == 3)
        return Call(ctx, base, sub_8208C9A8, manager, controller, 4u);
    uint32_t event = Call(ctx, base, sub_8208C9A8, manager, 255u, 4u), user = 0;
    if (event != 0)
        return True(Call(ctx, base, sub_82489AF0, event, controller)) ? event : 0u;
    if (controller != 255)
    {
        user = Call(ctx, base, sub_8208B370, controller);
        event = Call(ctx, base, sub_8208C9A8, manager, controller, user);
    }
    else
    {
        for (user = 0; user < 4; ++user)
        {
            event = Call(ctx, base, sub_8208C9A8, manager, 255u, user);
            if (event != 0)
                break;
        }
        if (event == 0)
            return 0;
    }
    if (out != 0)
        Store32(out, user);
    return event;
})

// sound_find_channel_to_steal(r3 sound, r4 channels {u16 each}, r5 s16 count) -> channel or -1: the last whose sound (0x827D1F0C, 192 bytes) is older (+148)
// than its class allows and the oldest yet, of a lower priority (s8 +168), or without +16 when this has it.
H3_REPLACE_INT(8213B968, sound_find_channel_to_steal, {
    uint32_t list = ctx.r4.u32, sounds = Load32(0x827D1F0C), own = Element(sounds, ctx.r3.u32, 192), found = kNone;  // lis -32131 + 7948
    int32_t count = int16_t(ctx.r5.u32), oldest = 0;
    if (count <= 0)
        return kNone;
    uint32_t soundClass = uint32_t(int32_t(int8_t(Load8(objects::RawTagAddress(Load32(own + 12)) + 2)))) * 152;
    uint32_t time = Load32(Load32(0x827D1F10) + 168), globals = Load32(0x827CF604), channels = Load32(0x827D1F08);
    uint32_t classes = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        uint32_t index = Load16(list + uint32_t(i) * 2);
        uint32_t other = Element(sounds, Load32(channels + uint32_t(int32_t(int16_t(index))) * 36), 192);
        int32_t age = int32_t(time - Load32(other + 148));
        int32_t limit = int32_t(Load32(Load32(objects::RawTagAddress(Load32(classes + 12)) + 4) + soundClass + 4));
        if ((age >= limit && age > oldest) || int8_t(Load8(own + 168)) > int8_t(Load8(other + 168)) ||
            (Load32(other + 16) == kNone && Load32(own + 16) != kNone))
        {
            found = index;
            oldest = age;
        }
    }
    return found;
})

// actor_can_board_vehicle(r3 actor, r4 vehicle, r5 check the seats, r6 check the way) -> bool: not a vehicle kept for others (+276 flag 4, sub_820B56D0),
// sub_8251B100 and sub_8251B1D8 willing, and the squad's point without the flag 4.
H3_REPLACE_INT(820B5580, actor_can_board_vehicle, {
    uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, seats = ctx.r5.u32, way = ctx.r6.u32, actor = Actor(ctx, handle);
    if (Load32(actor + 904) == vehicle)
        way = 0;
    if ((Load32(Data(ctx, vehicle) + 276) & 4) != 0 || True(Call(ctx, base, sub_820B56D0, vehicle, uint32_t(Short(actor + 32)))))
        return 0;
    if (True(way) && !True(Call(ctx, base, sub_8251B100, handle, vehicle)))
        return 0;
    if (True(seats) && Call(ctx, base, sub_820A9548, vehicle) == 5 && !True(Call(ctx, base, sub_8251B1D8, handle, vehicle, Load32(actor + 1196))))
        return 0;
    uint32_t squad = Load32(actor + 48);
    if (squad == kNone)
        return 1;
    uint32_t point = Call(ctx, base, sub_820B57F0, TlsElement(ctx, tls::kSquads, squad, 176));
    return point == 0 || (Load16(point + 2) & 4) == 0 ? 1u : 0u;
})

// data_array_new_in_range(r3 array, r4 first, r5 count, r6 clear) -> handle: the first free element of the range taken (the bits +72, counts +56 and +60),
// cleared with a new salt (+66) or as sub_821EC740 does it; or -1.
H3_REPLACE_INT(820F7848, data_array_new_in_range, {
    uint32_t array = ctx.r3.u32, clear = ctx.r6.u32;
    int32_t index = int32_t(ctx.r4.u32), end = int32_t(ctx.r4.u32 + ctx.r5.u32), used = int32_t(Load32(array + 56));
    auto word = [&](int32_t bit) { return Load32(array + 72) + uint32_t(bit >> 5) * 4; };
    while (index < (end < used ? end : used) && (Load32(word(index)) & (1u << (index & 31))) != 0)
        ++index;
    if (index >= end || index == -1)
        return kNone;
    uint32_t element = Load32(array + 68) + Load32(array + 36) * uint32_t(index);
    Store32(word(index), Load32(word(index)) | (1u << (index & 31)));
    Store32(array + 60, Load32(array + 60) + 1);
    if (int32_t(Load32(array + 56)) <= index)
        Store32(array + 56, uint32_t(index) + 1);
    if (True(clear))
    {
        Call(ctx, base, sub_8258E5C0, element, 0u, Load32(array + 36));
        if (Load16(array + 66) == 0xFFFF)
            Store16(array + 66, 0x8000);
        Store16(element, Load16(array + 66));
        Store16(array + 66, Load16(array + 66) + 1);
    }
    else
        Call(ctx, base, sub_821EC740, array, element);
    return uint32_t(Load16(element)) << 16 | uint32_t(index);
})

// interpolator_start(r3 {value, +4 time, s16 +10 falling}, r4 falling, f1 time) -> r3: one not running the same way in the same time starts, from where it was
// (sub_8210FB00); sub_820D63F8 ends it at once, or a time of 0.
H3_REPLACE_INT(8211A2E8, interpolator_start, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r3.u32, result = state;
    bool falling = True(ctx.r4.u32);
    double time = ctx.f1.f64, zero = Real(0x8202251C), least = Real(0x8202251C + 9200);  // lis -32254 + 9500
    if (time > least)
    {
        double old = Real(state + 4);
        bool running = !(old == zero);
        if (running && (ctx.r4.u32 & 0xFF) == uint32_t(Load16(state + 10) & 1) && ppc::Abs(Single(time - old)) < least)
            return result;
        double value = falling ? zero : time;
        if (running)
        {
            Call(ctx, base, sub_8210FB00, state);
            value = Single(ctx.f1.f64 * time);
        }
        StoreFloat(state, value);
        StoreFloat(state + 4, time);
        Store16(state + 10, falling ? 1 : 0);
        result = Call(ctx, base, sub_820D63F8, state);
        if (True(result))
            return result;
    }
    StoreFloat(state, zero);
    StoreFloat(state + 4, zero);
    Store16(state + 10, 0);
    return result;
})

// hs_thread_waits_for_command_scripts(r3 thread; TLS 108, 1316 bytes) -> bool: asleep on one (+8 -3), an actor of its +32 (sub_820D4F60, sub_820D5040) runs its
// command script (sub_820D5140), with a part of the flag 2 busy (sub_820B7B98).
H3_REPLACE_INT(820D4E10, hs_thread_waits_for_command_scripts, {
    uint32_t thread = ctx.r3.u32, element = TlsElement(ctx, 108, thread, 1316);
    if (Load32(element + 8) != 0xFFFFFFFD || Load32(element + 32) == 0)
        return 0;
    GuestFrame frame(ctx, base, 144);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, sub_820D4F60, Load32(element + 32), iterator);
    while (Call(ctx, base, sub_820D5040, iterator) != 0)
    {
        uint32_t script = Call(ctx, base, sub_820D5140, Load32(iterator), thread, 0u);
        if (script == kNone)
            continue;
        uint32_t parts = TlsElement(ctx, tls::kCommandScripts, script, 392), count = Load8(Actor(ctx, Load32(iterator)) + 7) != 0 ? 1 : 3;
        for (uint32_t i = 0; i < count; ++i)
        {
            if ((Load8(parts + i * 44 + 37) & 2) != 0 && True(Call(ctx, base, sub_820B7B98, Load32(iterator), script, 1u << i)))
                return 1;
        }
    }
    return 0;
})

// chud_get_aspect_layout(r3 user) -> 0 to 7: by the players on the screen (sub_8208B418; one, two, more: of three the first alone, sub_8208B370) and the screen:
// not wide (+12), wide, or wider than 0x82058984 of its height squared.
H3_REPLACE_INT(82130F10, chud_get_aspect_layout, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t user = ctx.r3.u32;
    bool normal = Load32(Call(ctx, base, sub_824470D0, user) + 12) == 0;
    int32_t players = int32_t(Call(ctx, base, sub_8208B418));
    uint32_t place = Call(ctx, base, sub_8208B370, Call(ctx, base, sub_8208B0E8, user));
    uint32_t size = players <= 1 ? 0 : players < 3 || (players == 3 && place == 0) ? 1 : 2;
    static constexpr uint32_t kNormal[] = {3, 5, 7};
    if (normal)
        return kNormal[size];
    GuestFrame frame(ctx, base, 48);
    uint32_t bounds = frame.Address(0);
    Call(ctx, base, sub_82131060, bounds);
    double height = Single(double(Short(bounds + 4))), width = Single(double(Short(bounds + 6)));
    static constexpr uint32_t kNarrow[] = {2, 5, 6};
    static constexpr uint32_t kWide[] = {0, 1, 4};
    bool narrow = Single(width * width) < Single(Single(height * height) * Real(0x82058984));  // lis -32250 - 30332
    return narrow ? kNarrow[size] : kWide[size];
})

// block_heap_take(r3 heap {.., +72 first, +112 blocks: 24 bytes}, r4 handle or -1, r5 spare block, r6 place {block before, .., +8 address}, r7 size) -> block: those in
// the way freed (sub_82286E08), the spare one when there is no other, then a new one there (sub_82101748).
H3_REPLACE_INT(821015F0, block_heap_take, {
    uint32_t heap = ctx.r3.u32, handle = ctx.r4.u32, spare = ctx.r5.u32, place = ctx.r6.u32, size = ctx.r7.u32;
    uint32_t block = Load32(place) != kNone ? Load32(Element(Load32(heap + 112), Load32(place), 24) + 12) : Load32(heap + 72);
    while (block != kNone)
    {
        uint32_t element = Element(Load32(heap + 112), block, 24), address = Load32(element + 8), next = Load32(element + 12);
        if (address >= Load32(place + 8) + size || Load32(element + 4) + address <= Load32(place + 8))
            break;
        Call(ctx, base, sub_82286E08, heap, block, 1u);
        block = next;
    }
    uint32_t blocks = Load32(heap + 112);
    if (Load32(blocks + 60) == Load32(blocks + 32) && spare != kNone)
    {
        if (Load32(place) == spare)
            Store32(place, Load32(Element(blocks, spare, 24) + 16));
        Call(ctx, base, sub_82286E08, heap, spare, 1u);
    }
    blocks = Load32(heap + 112);
    uint32_t taken = handle == kNone ? Call(ctx, base, sub_820AAE70, blocks) : Call(ctx, base, sub_821018A0, blocks, handle);
    Call(ctx, base, sub_82101748, heap, place, size, taken);
    return taken;
})

// physics_contact_added_callback(r3, r4 event {two bodies, +8 one's object}) -> r3: the object's (sub_820FE330, sub_82104E40) component (0x828C425C: 144 bytes, flag 1)
// hears of it (sub_82104F30 on its body: 72 bytes) with the other's.
H3_REPLACE_INT(82104CE8, physics_contact_added_callback, {
    uint32_t event = ctx.r4.u32, owners[] = {OwnerOf(Load32(event)), OwnerOf(Load32(event + 4))};
    if (owners[0] == 0 || owners[1] == 0)
        return ctx.r3.u32;
    uint32_t components[] = {Call(ctx, base, sub_820FE330, owners[0]), Call(ctx, base, sub_820FE330, owners[1])};
    uint32_t bodies[] = {Call(ctx, base, sub_82104E40, owners[0]), Call(ctx, base, sub_82104E40, owners[1])};
    uint32_t own = Load32(event + 8) == owners[0] ? 0 : 1, other = 1 - own;
    uint32_t element = Element(Load32(0x828C425C), components[own], 144);  // lis -32116 + 16988
    if ((Load32(element + 4) & 1) == 0)
        return bodies[1];
    uint32_t material = Call(ctx, base, sub_82104E90, owners[other]);
    return Call(ctx, base, sub_82104F30, Load32(element + 32) + bodies[own] * 72, event, material, components[own], components[other], bodies[own],
        bodies[other]);
})

// actor_behavior_choose_child(r3 actor, r4 s16 level, r5) -> r3: the level's (s16 +628: 2 each, 0 to 7) child behavior: the one sub_820B6938 wants, or of its tables
// (0x8289CE70, 0x82897E70) by sub_8252A618.
H3_REPLACE_INT(820B67E0, actor_behavior_choose_child, {
    uint32_t handle = ctx.r3.u32, level = ctx.r4.u32, argument = ctx.r5.u32, actor = Actor(ctx, handle);
    int32_t index = int16_t(level);
    if (index < 0 || index >= 8)
        return kNone;
    uint32_t state = actor + uint32_t(Short(actor + 628 + uint32_t(index) * 2)) + 116;
    GuestFrame frame(ctx, base, 96);
    uint32_t choice = frame.Address(16);
    uint32_t wanted = Call(ctx, base, sub_820B6938, handle, level, argument, choice);
    if (int16_t(wanted) == -3)
        return kNone;
    uint32_t entry = 0x8289CE70 + uint32_t(Short(actor + 4) + Short(state) * 25) * 4;  // lis -32118 - 12688
    uint32_t children = 0x82897E70 + uint32_t(Short(entry)) * 4, known = Load16(choice);  // lis -32119 + 32368
    uint32_t count = known == 0xFFFF ? uint32_t(int32_t(int8_t(Load8(entry + 2)))) : Load16(state + 2);
    Store32(frame.Address(4), choice + 2);  // stack argument
    uint32_t result = Call(ctx, base, sub_8252A618, handle, children, 0u, count, state, argument, known, choice);
    int32_t chosen = Short(choice);
    if ((int16_t(wanted) == -1 && chosen > 0) || chosen > 1)
    {
        Store16(state + 2, Load16(choice + 2));
        return result;
    }
    return wanted;
})

// actor_should_flee_near_target(r3 actor) -> 27 or -1: its target (+1196; TLS 104) in sight and nearer (+52) than its character's (sub_820C3870: +60), unless its unit
// can't (sub_823559C8), or it did (+720) in the last seconds (sub_820B4630: +24, by the difficulty).
H3_REPLACE_INT(820D2028, actor_should_flee_near_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), target = Load32(actor + 1196);
    if (target == kNone || True(Call(ctx, base, sub_823559C8, Load32(actor + 20))))
        return kNone;
    uint32_t properties = Call(ctx, base, sub_820C3870, handle), delay = Call(ctx, base, sub_820B4630, handle);
    double wait = Real(0x8202251C);  // lis -32254 + 9500
    if (delay != 0)
    {
        uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
        Call(ctx, base, sub_8221A048, 21u, Load32(game + 16) == 1 ? uint32_t(Short(game + 332)) : 1u);
        wait = Single(ctx.f1.f64 * Real(delay + 24));
    }
    if (properties == 0)
        return kNone;
    uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, 60);
    if (int8_t(Load8(reference + 30)) < 0x20 || !(Real(reference + 52) < Real(properties + 60)))
        return kNone;
    if (Load32(Call(ctx, base, sub_820AF9F0, reference) + 68) != kNone)
        return kNone;
    uint32_t last = Load32(actor + 720);
    if (last == kNone)
        return 27;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    double passed = Single(Single(double(int32_t(Load32(time + 12) - last))) * Real(time + 8));
    return passed > wait ? 27u : kNone;
})

// unit_get_damage_owner(r3 object, r4 out {12 bytes: player, object, u8 team}) -> r3: a vehicle's driver's (sub_82353AC8: +16, u8 +28), the one of the object +664, itself
// (+376, +380) when it has a player or an actor (+364); or its +192; none for -1.
H3_REPLACE_INT(8210F7E8, unit_get_damage_owner, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, result = object;
    if (object == kNone)
    {
        Copy12(out, 0x82029720);  // lis -32253 - 26848
        return result;
    }
    uint32_t data = Data(ctx, object), type = objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154)))));
    if ((type & 0x1003) != 0)
    {
        if ((type & 2) != 0)
        {
            result = Call(ctx, base, sub_82353AC8, data + 1112, object);
            if (result != 0 && Load8(result + 28) != 0)
            {
                Copy12(out, result + 16);
                return result;
            }
        }
        uint32_t vehicle = Load32(data + 664);
        if (vehicle != kNone)
            return Call(ctx, base, sub_8210F7E8, vehicle, out);
        if (Load32(data + 364) != kNone || Load32(data + 380) != kNone)
        {
            uint32_t team = Load32(data + 376), player = Load32(data + 380);
            Store32(out + 8, 0);
            Store32(out + 4, object);
            Store8(out + 8, team);
            Store32(out, player);
            return result;
        }
    }
    Copy12(out, data + 192);
    return result;
})

// hs_threads_update() -> r3: with scripts on (TLS 336), each thread (sub_820D4560, sub_820D45D0; TLS 108) no longer asleep on a command script (sub_820D4E10), and whose time (+8)
// has come, runs (sub_820AB278); a command script's with its actor and squad at 0x82897E18. Then sub_820D5218.
H3_REPLACE_INT(820D43F0, hs_threads_update, {
    if (Load8(objects::TlsSlot(ctx, 336)) == 0)
        return ctx.r3.u32;
    constexpr uint32_t kRunning = 0x82897E18;  // lis -32119 + 32280
    int32_t now = int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, sub_820D4560, iterator, 1u, 1u);
    for (uint32_t handle = Call(ctx, base, sub_820D45D0, iterator); handle != kNone; handle = Call(ctx, base, sub_820D45D0, iterator))
    {
        uint32_t thread = TlsElement(ctx, 108, handle, 1316);
        if (Load32(thread + 8) == 0xFFFFFFFD && !True(Call(ctx, base, sub_820D4E10, handle)))
            Store32(thread + 8, 0);
        if (Load8(thread + 28) == 4)
        {
            Store32(kRunning, 0);
            Store32(kRunning + 4, 0);
            uint32_t owner = Load32(thread + 32), actor = Call(ctx, base, sub_820D4C50, owner);
            if (actor != kNone)
            {
                Store32(kRunning, owner);
                uint32_t squad = Load32(Actor(ctx, actor) + 48);
                Store32(kRunning + 4, squad != kNone ? (squad & 0xFFFF) | 0x20000000 : 0u);
            }
        }
        int32_t wake = int32_t(Load32(thread + 8));
        if (wake >= 0 && wake <= now)
            Call(ctx, base, sub_820AB278, handle);
        Store32(kRunning, 0);
        Store32(kRunning + 4, 0);
    }
    return Call(ctx, base, sub_820D5218);
})

// sound_channel_reset(r3 s16 channel; 0x827D1F08, 36 bytes) -> r3: its two permutations (+32 by s16 +26, +28 by s16 +24) released (sub_82137AA8), its looping slot (s16 +12) and
// voice (+4) free, nothing playing.
H3_REPLACE_INT(821A76D8, sound_channel_reset, {
    uint32_t result = ctx.r3.u32, channel = Load32(0x827D1F08) + uint32_t(int32_t(int16_t(result))) * 36;  // lis -32131 + 7944
    Store32(channel, kNone);
    for (uint32_t i = 0; i < 2; ++i)
    {
        uint32_t sound = Load32(channel + 32 - i * 4);
        if (sound == 0)
            continue;
        uint32_t entry = uint32_t(Short(channel + 26 - i * 2)) + Load32(sound + 8);
        result = Call(ctx, base, sub_82137AA8, Load32(Load32(0x827E3640) + 152) + entry * 20);  // lis -32130 + 13888
        Store32(channel + 32 - i * 4, 0);
    }
    if (Short(channel + 12) != -1)
    {
        result = Call(ctx, base, sub_822FA1E0, 0x829DFD80 + uint32_t(Short(channel + 12)) * 32);  // lis -32098 - 680 + 40
        ClearBit(Load32(0x827D1F10) + 96, Short(channel + 12));
    }
    uint32_t voice = Load32(channel + 4);
    if (voice != kNone && int16_t(voice) != -1)
        ClearBit(Load32(0x827D1F10) + 124, int16_t(voice));
    Store8(channel + 10, 0);
    Store8(channel + 11, 0);
    Store16(channel + 12, kNone);
    Store16(channel + 14, kNone);
    Store32(channel + 4, kNone);
    Store8(channel + 9, 0);
    return result;
})

// chud_widget_scale_animation(r3, r4 user, r5 state {.., s8 +2 chud, s8 +3 collection, s8 +4 widget, s16 +6, s16 +8, +16 two reals}, r6) -> r3: the two reals by the widget's
// functions (+48; sub_821364B0); a widget of the flag 4 in the state 2 starts again.
H3_REPLACE_INT(82136338, chud_widget_scale_animation, {
    uint32_t result = ctx.r3.u32, user = ctx.r4.u32, state = ctx.r5.u32, input = ctx.r6.u32;
    uint32_t chud = objects::TlsSlot(ctx, tls::kChudUserData) + uint32_t(int8_t(Load8(state + 2)) + int32_t(user * 864)) * 12;
    uint32_t collection = Load32(objects::RawTagAddress(Load32(chud)) + 4) + uint32_t(int32_t(int8_t(Load8(state + 3)))) * 80;
    int32_t index = int8_t(Load8(state + 4)), bitmaps = int32_t(Load32(collection + 56));
    uint32_t widget = index < bitmaps ? Load32(collection + 60) + uint32_t(index) * 84 : Load32(collection + 72) + uint32_t(index - bitmaps) * 68;
    uint32_t functions = Load32(widget + 44) != 0 ? Load32(widget + 48) : 0, kind = kNone;
    if (Load32(widget + 20) != 0 && Load32(widget + 24) != 0)
    {
        kind = Load16(Load32(widget + 24));
        if (kind == 12 && Load32(collection + 20) != 0 && Load32(collection + 24) != 0)
            kind = Load16(Load32(collection + 24));
    }
    for (uint32_t i = 0; i < 2 && functions != 0; ++i)
    {
        ctx.f1.f64 = Real(state + 16 + i * 4);
        result = Call(ctx, base, sub_821364B0, input, uint32_t(Short(functions + 4 + i * 2)), Load32(chud + 8), kind);
        StoreFloat(state + 16 + i * 4, ctx.f1.f64);
    }
    if ((Load8(widget + 6) & 4) != 0 && Load16(state + 6) == 2)
        Store16(state + 8, 0);
    return result;
})
