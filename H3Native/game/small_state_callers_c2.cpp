// Short functions of many subsystems: devices, sessions, widgets, effects (docs/ROADMAP.md 6.4).
// They store directly, in the original's order (missed_stores.h). Names
// are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_82085690);
PPC_EXTERN_FUNC(sub_82089550);
PPC_EXTERN_FUNC(sub_8208B7E8);
PPC_EXTERN_FUNC(sub_8208DC48);
PPC_EXTERN_FUNC(sub_8209CA90);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820DB468);
PPC_EXTERN_FUNC(sub_820ED798);
PPC_EXTERN_FUNC(sub_82117F70);
PPC_EXTERN_FUNC(sub_82145C50);
PPC_EXTERN_FUNC(sub_82145FA0);
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82152328);
PPC_EXTERN_FUNC(sub_82162958);
PPC_EXTERN_FUNC(sub_821638F8);
PPC_EXTERN_FUNC(sub_8217A188);
PPC_EXTERN_FUNC(sub_821950C8);
PPC_EXTERN_FUNC(sub_8219A540);
PPC_EXTERN_FUNC(sub_821BFA40);
PPC_EXTERN_FUNC(sub_821EE360);
PPC_EXTERN_FUNC(sub_821F5CA8);
PPC_EXTERN_FUNC(sub_82238D10);
PPC_EXTERN_FUNC(sub_82239048);
PPC_EXTERN_FUNC(sub_82239350);
PPC_EXTERN_FUNC(sub_8223CB78);
PPC_EXTERN_FUNC(sub_8224E1F8);
PPC_EXTERN_FUNC(sub_82282418);
PPC_EXTERN_FUNC(sub_8228E0E0);
PPC_EXTERN_FUNC(sub_822B6638);
PPC_EXTERN_FUNC(sub_822B6700);
PPC_EXTERN_FUNC(sub_8233E620);
PPC_EXTERN_FUNC(sub_823577D8);
PPC_EXTERN_FUNC(sub_823B2F20);
PPC_EXTERN_FUNC(sub_823B5178);
PPC_EXTERN_FUNC(sub_823D1660);
PPC_EXTERN_FUNC(sub_824639D8);
PPC_EXTERN_FUNC(sub_82463A38);
PPC_EXTERN_FUNC(sub_8246CBE0);
PPC_EXTERN_FUNC(sub_8246DD68);
PPC_EXTERN_FUNC(sub_82482A48);
PPC_EXTERN_FUNC(sub_824865F8);
PPC_EXTERN_FUNC(sub_8248B648);
PPC_EXTERN_FUNC(sub_8258E090);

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
    using ppc::Load64;
    using objects::TlsSlot;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;   // 1.0

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Byte(uint32_t value) { return value & 0xFF; }
    // An element of a data array, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size) { return Load32(array + 68) + (handle & 0xFFFF) * size; }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Element(TlsSlot(ctx, tls::kObjects), object, 16) + 12); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    constexpr uint32_t kDevices = 0x82809E78;   // 36-byte entries from +180, 20-byte ones from +740
    constexpr uint32_t kSession = 0x82F11308;
    constexpr uint32_t kSessionState = 0x679F8;  // in the session that +88 points to
    constexpr uint32_t kRenderDevice = 0x828C4694;

    // The address of a datum in the data array, or 0 for one that is gone.
    uint32_t TryElement(uint32_t array, uint32_t handle)
    {
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
            return 0;
        uint32_t element = Load32(array + 68) + Load32(array + 36) * (handle & 0xFFFF);
        int32_t salt = Short(element);
        return salt != 0 && salt == int32_t(handle) >> 16 ? element : 0;
    }

    // The flags (u16 +18 of the entry) of a device that is there (bit 0 of +12).
    uint32_t DeviceFlags(uint32_t index)
    {
        uint32_t entry = kDevices + index * 36;
        return (Load8(entry + 192) & 1) != 0 ? Load16(entry + 198) : 0;
    }
}

// device_get_handle(r3 index) -> its +0 when bit 2 of +12 is on, or NONE.
H3_REPLACE_INT(823C0B90, device_get_handle, {
    uint32_t entry = kDevices + ctx.r3.u32 * 36;
    if (Load8(kDevices + 953) == 0 || (Load8(entry + 192) & 2) == 0)
        return kNone;
    return Load32(entry + 180);
})

// render_pass_set_tiling(r3 view) -> r3: by bit 7 of +10756.
H3_REPLACE_INT(82466828, render_pass_set_tiling, {
    uint32_t tiled = Load32(ctx.r3.u32 + 10756) >> 7 & 1;
    Call(ctx, base, sub_82162958, tiled);
    return Call(ctx, base, sub_821638F8, tiled != 0 ? 3u : 0u);
})

// effect_budget_take(r3 request) -> r3: one more (0x828C4038), up to the
// limit of its kind (u8 +17: 16 bytes each), then sub_8223CB78.
H3_REPLACE_INT(8223C4E0, effect_budget_take, {
    uint32_t request = ctx.r3.u32, taken = Load32(0x828C4038) + 1;
    uint32_t kinds = Load32(Load32(Load32(0x828C43A8) + 4) + 92);
    if (taken > Load32(kinds + Load8(request + 17) * 16 + 12))
        return request;
    Store32(0x828C4038, taken);
    return Call(ctx, base, sub_8223CB78, TlsSlot(ctx, 612), request);
})

// player_effect_stop_default(r3, r4 handle) -> r3.
H3_REPLACE_INT(822D52E0, player_effect_stop_default, {
    uint32_t handle = ctx.r4.u32, current = Load32(0x8274B79C);
    uint32_t wanted = Byte(Call(ctx, base, sub_82117F70, current)) != 0 ? current : kNone;
    return Call(ctx, base, sub_820AB8A0, handle, wanted);
})

// saved_film_get_active() -> the film globals when one is open, or 0.
H3_REPLACE_INT(824797A8, saved_film_get_active, {
    constexpr uint32_t kFilm = 0x82A33F80;
    return Load8(kFilm) != 0 && Load8(kFilm + 1) != 0 && Load8(kFilm + 1060) != 0 ? kFilm : 0;
})

// widget_play_sound(r3 widget, r4 which) -> whether it has one (+320).
H3_REPLACE_INT(82486998, widget_play_sound, {
    uint32_t sound = ctx.r3.u32 + 320, which = ctx.r4.u32;
    if (which == 0 || which == kNone || (sound = Load32(sound)) == kNone)
        return 0;
    Call(ctx, base, sub_821BFA40, sound, which, ctx.r5.u32);
    return 1;
})

// widget_play_sound2(r3 widget, r4 which) -> whether it has one (+300).
H3_REPLACE_INT(824E1868, widget_play_sound2, {
    uint32_t sound = ctx.r3.u32 + 300, which = ctx.r4.u32;
    if (which == 0 || which == kNone || (sound = Load32(sound)) == kNone)
        return 0;
    Call(ctx, base, sub_821BFA40, sound, which, ctx.r5.u32);
    return 1;
})

// biped_request_action_28(r3 biped) -> whether sub_8233E620 took it.
H3_REPLACE_INT(82382020, biped_request_action_28, {
    GuestFrame buffer(ctx, base, 80);
    uint32_t request = buffer.Address(0);
    Store8(request + 1, 0);
    Store32(request + 8, 50);
    Store32(request + 4, 28);
    Store8(request, 1);
    return Call(ctx, base, sub_8233E620, ctx.r3.u32, request) != 0 ? 1 : 0;
})

// device_flag_1(r3 index) -> bit 1 of its flags.
H3_REPLACE_INT(823C0968, device_flag_1, {
    return Load8(kDevices + 953) != 0 ? DeviceFlags(ctx.r3.u32) >> 1 & 1 : 0;
})

// device_flag_2(r3 index) -> bit 2 of its flags.
H3_REPLACE_INT(823C09B8, device_flag_2, {
    return Load8(kDevices + 953) != 0 ? DeviceFlags(ctx.r3.u32) >> 2 & 1 : 0;
})

// session_get_player_limit() -> that of the session that is up, or 16.
H3_REPLACE_INT(823B0B28, session_get_player_limit, {
    if (Load8(kSession) == 0)
        return 16;
    uint32_t session = Load32(kSession + 88);
    return Load32(session + kSessionState) != 0 ? Call(ctx, base, sub_823D1660, session) : 16u;
})

// session_get_player_count() -> sub_8208B7E8's ninth output.
H3_REPLACE_INT(8246B890, session_get_player_count, {
    GuestFrame buffer(ctx, base, 32);
    uint32_t count = buffer.Address(16);
    Store32(buffer.Address(12), 0);  // the arguments on the stack
    Store32(buffer.Address(4), 0);
    Store32(count, 0);
    Call(ctx, base, sub_8208B7E8, 0u, 0u, 0u, 0u, 0u, 0u, 0u, count);
    return Load32(count);
})

// user_find_slot(r3 user, r4 value) -> which of its two entries (4540 bytes
// each) has the value, or NONE.
H3_REPLACE_INT(82473B48, user_find_slot, {
    if (ctx.r3.u32 == kNone)
        return kNone;
    uint32_t entry = TlsSlot(ctx, 728) + ctx.r3.u32 * 9264 + 60;
    for (uint32_t i = 0; i < 2; i++, entry += 4540)
        if (Load32(entry) == ctx.r4.u32)
            return i;
    return kNone;
})

// widget_find_child_28(r3 widget, r4 type) -> the one with that type (+8)
// in the list at +28.
H3_REPLACE_INT(8248C070, widget_find_child_28, {
    uint32_t type = ctx.r4.u32, child = Call(ctx, base, sub_82482A48, ctx.r3.u32 + 28);
    while (child != 0 && Load32(child + 8) != type)
        child = Call(ctx, base, sub_82482A48, child + 40);
    return child;
})

// widget_find_child_40(r3 widget, r4 type) -> the one with that type (+8)
// in the list at +40.
H3_REPLACE_INT(8248C120, widget_find_child_40, {
    uint32_t type = ctx.r4.u32, child = Call(ctx, base, sub_82482A48, ctx.r3.u32 + 40);
    while (child != 0 && Load32(child + 8) != type)
        child = Call(ctx, base, sub_82482A48, child + 40);
    return child;
})

// hs_global_get_value(r3 global) -> its value, after sub_8224E1F8 updated
// it: the engine's own (bit 15) come first, 1262 of them.
H3_REPLACE_INT(8224D2F0, hs_global_get_value, {
    uint32_t global = ctx.r3.u32;
    Call(ctx, base, sub_8224E1F8, global);
    uint32_t index = (global & 0x7FFF) + ((global & 0x8000) != 0 ? 0 : 1262);
    return Load32(Load32(TlsSlot(ctx, 456) + 68) + index * 8 + 4);
})

// session_get_map_if_ready() -> sub_823B2F20's in state 6, or NONE.
H3_REPLACE_INT(8246B7D8, session_get_map_if_ready, {
    return Call(ctx, base, sub_8246CBE0, 0u, 0u) == 6 ? Call(ctx, base, sub_823B2F20) : kNone;
})

// shader_set_constants(r3 first, r4 count, r5 values) -> r3: with a dirty
// bit for each four of them.
H3_REPLACE_INT(8220ECA0, shader_set_constants, {
    uint32_t first = ctx.r3.u32, count = ctx.r4.u32, values = ctx.r5.u32, device = Load32(kRenderDevice);
    uint32_t group = first >> 2, extent = ((first + count - 1) >> 2) - group;
    GuestFrame buffer(ctx, base, 16);
    Store32(buffer.Address(0), device);
    uint64_t dirty = uint64_t(int64_t(0x8000000000000000ull) >> ((extent & 64) != 0 ? 63 : extent & 63));
    ctx.r7.u64 = (group & 64) != 0 ? 0 : dirty >> (group & 63);
    return Call(ctx, base, sub_8217A188, device, first, values, count);
})

// file_stream_read_all(r3 stream, r4 buffer, r5 size) -> whether it read
// that many bytes.
H3_REPLACE_INT(8227F118, file_stream_read_all, {
    uint32_t size = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 32);
    uint32_t read = buffer.Address(0);
    Store32(read, 0);
    Call(ctx, base, sub_821EE360, ctx.r3.u32 + 0x10010, ctx.r4.u32, size, read);
    return Load32(read) == size ? 1 : 0;
})

// weapon_animation_start(r3 tag data, r4 channel, r5 out) -> whether its
// animation (+124) started.
H3_REPLACE_INT(8228E698, weapon_animation_start, {
    uint32_t animation = Load32(ctx.r3.u32 + 124), out = ctx.r5.u32;
    if (animation == kNone)
        return 0;
    Store32(out, animation);
    return Byte(Call(ctx, base, sub_820ED798, ctx.r4.u32, out)) != 0 ? 1 : 0;
})

// session_parameters_ready(r3 session, r4 64-bit mask) -> whether each of
// the 47 in the mask has bit 0 of its +40.
H3_REPLACE_INT(823F8AC0, session_parameters_ready, {
    uint32_t parameter = ctx.r3.u32 + 0x62A28;
    uint64_t mask = ctx.r4.u64;
    for (uint32_t i = 0; i < 47; i++, parameter += 4)
        if ((mask >> i & 1) != 0 && (Load32(Load32(parameter) + 40) & 1) == 0)
            return 0;
    return 1;
})

// hud_meter_is_empty(r3 state) -> nothing left (s16 +40, +44, +46, +48),
// or +4 is 0.0.
H3_REPLACE_INT(8247B7D8, hud_meter_is_empty, {
    uint32_t state = ctx.r3.u32;
    bool empty = Short(state + 40) > 0 && Load16(state + 46) != 0 && Load16(state + 44) == 0 && Load16(state + 48) == 0;
    return empty || Real(state + 4) == Real(kZero) ? 1 : 0;
})

// interface_get_scale(r3 which) -> its two floats (+176, 8 bytes each) in
// the interface globals, or 1.0 twice.
H3_REPLACE_INT64(82488AB0, interface_get_scale, {
    uint32_t which = ctx.r3.u32, globals = Call(ctx, base, sub_82089550);
    if (globals != 0)
        return Load64((which + 22) * 8 + globals);
    uint64_t one = Load32(kOne);
    return one << 32 | one;
})

// widget_get_focused_item(r3 widget) -> sub_824865F8 of its list, or 0.
H3_REPLACE_INT(824E2A98, widget_get_focused_item, {
    uint32_t widget = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    Store32(buffer.Address(0), kNone);
    uint32_t list = Call(ctx, base, sub_8248B648, widget);
    return list != 0 ? Call(ctx, base, sub_824865F8, list, Load32(widget + 284), buffer.Address(0)) : 0u;
})

// session_get_leader_if_lobby() -> sub_823B5178's in states 2 to 4, or 0.
H3_REPLACE_INT(824F2BC8, session_get_leader_if_lobby, {
    for (uint32_t state = 2; state <= 4; state++)
        if (Call(ctx, base, sub_8208DC48) == state)
            return Call(ctx, base, sub_823B5178);
    return 0;
})

// ai_team_get_globals(r3 s16 team) -> one of two blocks of 2012 bytes: the
// second for an enemy of team 1.
H3_REPLACE_INT(82523068, ai_team_get_globals, {
    int32_t team = int16_t(ctx.r3.u16);
    uint32_t index = team != 1 && Byte(Call(ctx, base, sub_8209CA90, team, 1u)) == 0 ? 1 : 0;
    return TlsSlot(ctx, 600) + index * 2012;
})

// projectile_owner_is_player(r3 projectile) -> sub_82282418 of +380.
H3_REPLACE_INT(822824A0, projectile_owner_is_player, {
    uint32_t owner = Load32(Data(ctx, ctx.r3.u32) + 380);
    return owner != kNone && Byte(Call(ctx, base, sub_82282418, owner)) != 0 ? 1 : 0;
})

// particle_system_free(r3 system) -> r3: its locations (+12) and the
// systems after it (+4) too.
H3_REPLACE_INT(822B6638, particle_system_free, {
    uint32_t system = ctx.r3.u32, element = Element(TlsSlot(ctx, 500), system, 44);
    if (uint32_t location = Load32(element + 12); location != kNone)
        Call(ctx, base, sub_822B6700, location);
    if (uint32_t next = Load32(element + 4); next != kNone)
        Call(ctx, base, sub_822B6638, next);
    return Call(ctx, base, sub_82085528, TlsSlot(ctx, 500), system);
})

// particle_location_free(r3 location) -> r3: its particles (+8) and the
// locations after it (+4) too.
H3_REPLACE_INT(822B6700, particle_location_free, {
    uint32_t location = ctx.r3.u32, element = Element(TlsSlot(ctx, 532), location, 52);
    if (uint32_t particles = Load32(element + 8); particles != kNone)
        Call(ctx, base, sub_824639D8, particles);
    if (uint32_t next = Load32(element + 4); next != kNone)
        Call(ctx, base, sub_822B6700, next);
    return Call(ctx, base, sub_82085528, TlsSlot(ctx, 532), location);
})

// unit_play_action_27(r3 unit, r4 action) -> 2 when it started, or 0.
H3_REPLACE_INT(823963D0, unit_play_action_27, {
    uint32_t action = ctx.r4.u32;
    GuestFrame buffer(ctx, base, 32);
    Store8(buffer.Address(7), Load8(action + 1));  // the ninth argument
    ctx.f1.f64 = Real(action + 20);
    return Call(ctx, base, sub_823577D8, ctx.r3.u32, 27u, Load32(action + 8), Load32(action + 12), 226u, Load32(action + 16), 0u) != 0 ? 2 : 0;
})

// network_get_local_address(r3 out 36 bytes or 0) -> whether it is known.
H3_REPLACE_INT(823A0E00, network_get_local_address, {
    constexpr uint32_t kAddress = 0x827FC368;
    if (ctx.r3.u32 != 0)
        Call(ctx, base, sub_8258E090, ctx.r3.u32, kAddress + 2, 36u);
    return Load8(kAddress + 1);
})

// session_is_running(r3 session) -> in one of the states 6 to 9.
H3_REPLACE_INT(823A1600, session_is_running, {
    uint32_t state = Load32(ctx.r3.u32 + kSessionState);
    return state >= 6 && state <= 9 ? 1 : 0;
})

// particle_emitter_try_get(r3 handle) -> its address, or 0.
H3_REPLACE_INT(8245F268, particle_emitter_try_get, { return TryElement(TlsSlot(ctx, 464), ctx.r3.u32);
})

// contrail_profile_try_get(r3 handle) -> its address, or 0.
H3_REPLACE_INT(82460FF8, contrail_profile_try_get, { return TryElement(TlsSlot(ctx, 544), ctx.r3.u32);
})

// particle_list_free(r3 list) -> r3: its particles (+8) first.
H3_REPLACE_INT(824639D8, particle_list_free, {
    uint32_t list = ctx.r3.u32;
    if (list == kNone)
        return list;
    uint32_t element = Element(TlsSlot(ctx, 484), list, 16);
    Call(ctx, base, sub_82463A38, Load32(element + 8), 1u);
    Store32(element + 8, kNone);
    Store16(element + 12, 0);
    return Call(ctx, base, sub_82085528, TlsSlot(ctx, 484), list);
})

// session_variant_is_type_1() -> whether there is one, of type 1 (+20).
H3_REPLACE_INT(8246DC18, session_variant_is_type_1, {
    GuestFrame buffer(ctx, base, 16);
    uint32_t variant = buffer.Address(0);
    Store32(variant, 0);
    return Byte(Call(ctx, base, sub_8246DD68, variant)) != 0 && Load32(Load32(variant) + 20) == 1 ? 1 : 0;
})

// scenario_path_get_campaign(r3 path) -> that of the current one (0x829DC200
// +12872) when both have the same name, or NONE.
H3_REPLACE_INT(821F4460, scenario_path_get_campaign, {
    constexpr uint32_t kCurrent = 0x829DC200;
    GuestFrame buffer(ctx, base, 544);
    uint32_t name = buffer.Address(256), current = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, sub_821F5CA8, ctx.r3.u32, name);
    Store8(current, 0);
    Call(ctx, base, sub_821F5CA8, kCurrent + 12357, current);
    return Call(ctx, base, sub_8219A540, name, current) == 0 ? Load32(kCurrent + 12872) : kNone;
})

// scenario_path_get_map(r3 path) -> that of the second one (+13132).
H3_REPLACE_INT(821F44C8, scenario_path_get_map, {
    constexpr uint32_t kCurrent = 0x829DC200;
    GuestFrame buffer(ctx, base, 544);
    uint32_t name = buffer.Address(256), current = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, sub_821F5CA8, ctx.r3.u32, name);
    Store8(current, 0);
    Call(ctx, base, sub_821F5CA8, kCurrent + 12876, current);
    return Call(ctx, base, sub_8219A540, name, current) == 0 ? Load32(kCurrent + 13132) : kNone;
})

// effect_update(r3 effect, f1 seconds) -> r3: the first of three steps
// that handles it.
H3_REPLACE_INT(82239528, effect_update, {
    uint32_t effect = ctx.r3.u32;
    double seconds = ctx.f1.f64;
    uint32_t result = Call(ctx, base, sub_82239048, effect);
    if (Byte(result) == 0)
        result = Call(ctx, base, sub_82239350, effect);
    if (Byte(result) != 0)
        return result;
    ctx.f1.f64 = seconds;
    return Call(ctx, base, sub_82238D10, effect);
})

// weapon_animation_state_initialize(r3 state) -> r3: two channels of 52
// bytes, then +104 to +114.
H3_REPLACE_INT(8228E078, weapon_animation_state_initialize, {
    uint32_t state = ctx.r3.u32;
    Call(ctx, base, sub_820DB468, state);
    Call(ctx, base, sub_820DB468, state + 52);
    StoreFloat(state + 104, Real(kZero));
    Store16(state + 112, 0);
    StoreFloat(state + 108, Real(kZero));
    Store16(state + 114, 0);
    Call(ctx, base, sub_8228E0E0, state, kNone, kNone);
    return state;
})

// simulation_request_is_done(r3 request, r4 u8 wait) -> whether it is
// (64-bit +40): without one, or after waiting, yes.
H3_REPLACE_INT(822AA9D8, simulation_request_is_done, {
    uint64_t request = Load64(ctx.r3.u32 + 40);
    if (uint32_t(request >> 32) == 0)
        return 1;
    bool wait = Byte(ctx.r4.u32) != 0;
    ctx.r3.u64 = request;
    if (wait)
    {
        sub_821950C8(ctx, base);
        return 1;
    }
    sub_82085690(ctx, base);
    return ctx.r3.u32 == 0 ? 1 : 0;
})

// device_user_get_value(r3 user) -> +16 of its device (+0 of 20 bytes), or 0.
H3_REPLACE_INT(823C0F48, device_user_get_value, {
    uint32_t entry = kDevices + 740 + ctx.r3.u32 * 20;
    if (Load8(kDevices + 953) == 0 || (Load8(entry + 16) & 1) == 0)
        return 0;
    uint32_t device = Load32(entry);
    return device != kNone ? Load32(kDevices + 196 + device * 36) : 0;
})

// session_parameters_get_player_limit(r3 session) -> +116 (16 without
// one), at least +180's.
H3_REPLACE_INT(823D1660, session_parameters_get_player_limit, {
    uint32_t parameters = ctx.r3.u32 + 20232, limit = (Load32(parameters + 108) & 1) != 0 ? Load32(parameters + 116) : 16;
    if ((Load32(parameters + 168) & 1) == 0)
        return limit;
    uint32_t most = Load32(parameters + 180);
    return most != 0 && int32_t(limit) >= int32_t(most) ? most : limit;
})

// vertex_buffer_lock(r3 buffer {u8 +1 stride, u16 +2 count, +4 resource})
// -> its memory, or 0.
H3_REPLACE_INT(8245A200, vertex_buffer_lock, {
    uint32_t buffer = ctx.r3.u32, count = Load16(buffer + 2);
    if (Load32(kRenderDevice) == 0 || count == 0)
        return 0;
    uint32_t resource = Load32(buffer + 4);
    if (TlsSlot(ctx, 56) == 0)
        return Load32(resource + 24) & ~3u;
    return Call(ctx, base, sub_82145C50, resource, 0u, Load8(buffer + 1) * count, 0u);
})

// vertex_buffer_unlock(r3 buffer) -> whether it has anything.
H3_REPLACE_INT(8245A268, vertex_buffer_unlock, {
    uint32_t buffer = ctx.r3.u32;
    if (Load32(kRenderDevice) == 0 || Load16(buffer + 2) == 0)
        return 0;
    if (TlsSlot(ctx, 56) != 0)
        Call(ctx, base, sub_82145FA0, Load32(buffer + 4));
    return 1;
})

// render_view_apply_window(r3 view) -> r3: its viewport and scissor (64-bit
// +72), then its camera and projection.
H3_REPLACE_INT(8245DB10, render_view_apply_window, {
    constexpr uint32_t kWindow = 0x8281DA20;
    uint32_t view = ctx.r3.u32;
    uint64_t window = Load64(view + 72);
    GuestFrame buffer(ctx, base, 64);
    Store64(buffer.Address(8), window);
    Store64(buffer.Address(0), window);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kOne + 800);
    Call(ctx, base, sub_82151DF0, buffer.Address(0));
    Store64(kWindow + 8, window);
    Call(ctx, base, sub_82152178, buffer.Address(8));
    Store64(kWindow, window);
    return Call(ctx, base, sub_82152328, view + 4, view + 140);
})

// render_geometry_set_stream(r3 geometry, r4 part, r5 offset, r6) -> r3:
// sub_8214D8E0 with the part's 12 bytes (+4), the offset in its +6.
H3_REPLACE_INT(82460F78, render_geometry_set_stream, {
    uint32_t part = Load32(ctx.r3.u32 + 4) + ctx.r4.u32 * 12, offset = ctx.r5.u32 * 4, last = ctx.r6.u32;
    GuestFrame buffer(ctx, base, 32);
    uint32_t copy = buffer.Address(0);
    Store32(copy + 4, Load32(part + 4));
    Store8(copy + 6, offset);
    Store32(copy, Load32(part));
    Store32(copy + 8, Load32(part + 8));
    return Call(ctx, base, sub_8214D8E0, ctx.r3.u32, copy, last);
})
