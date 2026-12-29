// Friend or foe under a player's sight, which places the creatures may use, choosing the animations by which vehicles and big creatures aim and lean,
// effects of steps, objects that are stuck, and the network's work for a group of players in each tick.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CD8D0, zone_pair_differs);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);  // emitter_find_type
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F67E8, any_user_is_within);
H3_GAME_FUNCTION(821213A0, object_play_overlay);
H3_GAME_FUNCTION(821214B0, animation_search_modes);
H3_GAME_FUNCTION(821215C8, object_animation_find_current);
H3_GAME_FUNCTION(82121648, animation_channel_start);
H3_GAME_FUNCTION(82121790, object_play_aiming);
H3_GAME_FUNCTION(82121910, aim_channel_open);
H3_GAME_FUNCTION(82122138, biped_start_constant_overlay);  // biped_update_posture_animation
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(82126490, network_session_busy);
H3_GAME_FUNCTION(8228E838, object_animation_find_entry);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823BF610, simulation_players_are_ready);
H3_GAME_FUNCTION(823C96C8, session_set_places);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA598, session_console_is_awaited);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CBBB0, user_storage_flush);
H3_GAME_FUNCTION(823CBFD8, session_update_skill);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CDB80, session_update_joining);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF5E8, session_begin_handing_over);
H3_GAME_FUNCTION(823D04A0, session_let_console_go);
H3_GAME_FUNCTION(823D06F8, session_change_of_host_step);
H3_GAME_FUNCTION(823D0AF0, session_send_join_abort);
H3_GAME_FUNCTION(823D0BC0, session_ask_to_leave);
H3_GAME_FUNCTION(823D0E90, session_send_parameters);
H3_GAME_FUNCTION(823D1278, session_ask_for_update);
H3_GAME_FUNCTION(823D1400, session_host_is_lost);
H3_GAME_FUNCTION(823D1660, session_parameters_get_player_limit);
H3_GAME_FUNCTION(823F79C8, session_membership_send);
H3_GAME_FUNCTION(82425060, session_update_creating);
H3_GAME_FUNCTION(82425188, session_update_while_joining);
H3_GAME_FUNCTION(82425390, session_update_handoff);
H3_GAME_FUNCTION(82425828, session_change_host_update);
H3_GAME_FUNCTION(82425B40, session_update_election);
H3_GAME_FUNCTION(82425F90, network_session_open_channels);
H3_GAME_FUNCTION(824260C8, session_choose_quality);
H3_GAME_FUNCTION(8244AD78, water_ripple_add);
H3_GAME_FUNCTION(82562630, area_find_value);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace names = h3::native::names;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    constexpr uint32_t kKindSize = 300;

    // Is an animation played in this channel {graph, .., +10 animation, .., +17 (bool) used, ..}?
    bool ChannelPlays(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }

    // "Current" and -1 stand for what the object does now
    uint32_t OrCurrent(uint32_t name, uint32_t presentAt) { return name == names::kCurrent || name == kNone ? Load32(presentAt) : name; }

    // Finds an animation by its name; if there is none for this way of standing and this weapon, one that is made for other ones is taken.
    // Writes the beginning of an order to play it: {graph, +4 name, +8 animation, .., +14 (byte) 1 a replacement, 2 the right one}
    void FindAnimation(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t animations, uint32_t stance, uint32_t weapon, uint32_t name,
                       uint32_t order)
    {
        const uint32_t found = frame.Address(16);
        Store32(frame.Address(4), 0);
        Call(ctx, base, animation_search_modes, found, TagData(Load32(animations + 124)), Load32(animations + 132), stance, weapon, name);
        const bool isRight = Short(found + 2) >= 0;
        const uint32_t animation = isRight ? Load32(found)
            : Load32(Call(ctx, base, object_animation_find_current, found, animations, stance, weapon, name));
        Store32(order + 8, animation);
        Store32(order + 4, name);
        Store8(order + 14, isRight ? 2 : 1);
    }

    // The time of the network. It can be made to stand still
    uint32_t NetworkTime(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? (ctx.r3.u64 = Load32(kClockIsHeld + 4), ctx.r3.u32) : Call(ctx, base, system_milliseconds);
    }
}

// Tells what an object is to a player: themselves, a friend or an enemy. The sight gets blue, green or red by it.
//   In:  r3 what the player sees {.., +3248 their place at this console, ..}; r4 object
//   Out: r3 = 0 nothing, 1 the player themselves, 2 friend, 3 enemy, 4 a vehicle in which nobody sits
// (name unconfirmed)
H3_REPLACE_INT(821189A8, user_get_relation_to_object, {
    enum : uint32_t { kNothing = 0, kThemselves = 1, kFriend = 2, kEnemy = 3, kEmptyVehicle = 4 };
    constexpr uint32_t kCreatures = 0x1003, kVehicle = 0x2, kMachines = 0x800, kAlwaysEnemy = 0x8, kPlayerSize = 880, kMultiplayer = 2;
    const uint32_t user = Load32(ctx.r3.u32 + 3248), object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Without a player or an object there is no relation
    if (user == kNone)
        return kNothing;
    const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4);
    if (player == kNone || object == kNone)
        return kNothing;
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, kPlayerSize), team = Load32(playerData + 312);
    if (object == Load32(playerData + 40))
        return kThemselves;
    const auto IsEnemy = [&](uint32_t otherTeam) { return True(Call(ctx, base, teams_are_enemies, otherTeam, team)); };
    const auto FriendOrEnemy = [&](uint32_t otherTeam) -> uint32_t { return IsEnemy(otherTeam) ? kEnemy : kFriend; };
    const uint32_t data = Data(ctx, object), kind = ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154)))));
    if ((kind & kCreatures) != 0)
    {
        // Characters have a team of their own
        if ((kind & kVehicle) == 0)
            return FriendOrEnemy(Load32(data + 376));
        if (Load32(data + 364) != kNone && IsEnemy(Load32(data + 376)))
            return kEnemy;
        // Who drives it, or who shoots from it?
        const uint32_t driver = Load32(data + 668), rider = driver != kNone ? driver : Load32(data + 664);
        return rider == kNone ? kEmptyVehicle : FriendOrEnemy(Load32(Data(ctx, rider) + 376));
    }
    if ((kind & kMachines) != 0)
        return Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer ? kNothing : FriendOrEnemy(uint32_t(int32_t(Short(data + 366))));
    return (kind & kAlwaysEnemy) != 0 ? kEnemy : kNothing;
})

// Tells whether a creature may take a firing position. Some positions are only for creatures that can climb or fly there, some belong to zones, and
// if another one has taken it already, it must not be near to it.
//   In:  r3 creature's handle; r4 its data; r5 position; r6 what the creature can do, or 0 if this doesn't matter
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(8211C130, actor_may_use_position, {
    constexpr uint32_t kTwo = 0x820242D8, kPlace = 856, kNeedsAbility = 0x60, kInTheAir = 5;  // .., .., .., a bit
    const uint32_t actor = ctx.r3.u32, data = ctx.r4.u32, position = ctx.r5.u32, abilities = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t positionData = Call(ctx, base, firing_position_get, position);
    if (positionData == 0 || Load16(positionData + 22) == 0xFFFF)
        return 0;
    if (abilities == 0)
        return 1;
    const uint32_t bits = Load16(positionData + 16);
    bool mayUse = false;
    const bool isFree = Load16(positionData + 24) == 0xFFFF && Load16(positionData + 26) == 0xFFFF;
    if (Load8(abilities + 88) != 0 || Load8(abilities + 89) != 0 || (!isFree && (bits & kNeedsAbility) != 0))
    {
        const bool isInTheAir = (bits >> kInTheAir & 1) != 0;
        if (Load8(abilities + 91) != 0)
            mayUse = isInTheAir;  // only there
        else
            mayUse = Load8(abilities + 92) != 0 || !isInTheAir;  // everywhere, or only on the ground
    }
    if (mayUse && Load8(data + 917) != 0)
        mayUse = !True(Call(ctx, base, zone_pair_differs, uint32_t(Load16(data + 932)), uint32_t(Load16(positionData + 12))));
    if (!mayUse)
        return 0;

    const uint32_t owner = Call(ctx, base, area_find_value, position);
    if (owner == actor || owner == kNone)
        return 1;
    const uint32_t ownerData = Actor(ctx, owner);
    if (Load16(ownerData + 32) != Load16(data + 32))
        return 0;
    const uint32_t placeAt = frame.Address(0);
    Call(ctx, base, ai_point_get_world_position, positionData, placeAt);
    const Vector place = ReadVector(placeAt), theirs = ReadVector(ownerData + kPlace), mine = ReadVector(data + kPlace);
    const double theirX = Single(place.x - theirs.x), theirY = Single(place.y - theirs.y), theirZ = Single(place.z - theirs.z);
    const double x = Single(place.x - mine.x), y = Single(place.y - mine.y), z = Single(place.z - mine.z);
    const double theirWay = Single(std::sqrt(Single(theirY * theirY + Single(theirZ * theirZ + Single(theirX * theirX)))));
    if (theirWay < Real(kOne))
        return 0;
    const double way = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
    return theirWay < Single(way * Real(kTwo)) ? 0 : 1;  // it is taken away from them only if they are far from it
})

// Plays an animation over the others in a channel of its own, for example leaning because of the speed.
//   In:  r3 the object's animations; r4 channel; r5 way of standing and r6 weapon, or "current"; r7 name; r8 bits: how it is played
//   Out: r3 (bool) it plays; 0 if there are no animations
// (name unconfirmed)
H3_REPLACE_INT(821213A0, object_play_overlay, {
    const uint32_t animations = ctx.r3.u32, channel = ctx.r4.u32, stance = OrCurrent(ctx.r5.u32, animations + 136);
    const uint32_t weapon = OrCurrent(ctx.r6.u32, animations + 140), name = ctx.r7.u32, bits = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    if (Load32(animations + 124) == kNone)
        return 0;
    // What to play: 0 is the beginning
    const uint32_t order = frame.Address(32);
    FindAnimation(ctx, base, frame, animations, stance, weapon, name, order);
    Store16(order + 12, bits);
    Store32(order, Load32(animations + 124));
    StoreFloat(order + 16, Real(kZero));
    return Call(ctx, base, animation_channel_start, animations, channel, order);
})

// Plays an animation by which an object aims: one that has poses for all directions. The present direction is kept.
//   In:  r3 the object's animations; r4 channel {.., +20 direction, ..}; r5 way of standing and r6 weapon, or "current"; r7 name
//   Out: r3 (bool) it plays
// (name unconfirmed)
H3_REPLACE_INT(82121790, object_play_aiming, {
    const uint32_t animations = ctx.r3.u32, channel = ctx.r4.u32, stance = OrCurrent(ctx.r5.u32, animations + 136);
    const uint32_t weapon = OrCurrent(ctx.r6.u32, animations + 140), name = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    if (Load32(animations + 124) == kNone)
        return 0;
    const uint32_t order = frame.Address(32);
    FindAnimation(ctx, base, frame, animations, stance, weapon, name, order);
    // Keep the present direction, or begin straight ahead
    Store8(order + 24, 1);
    if (ChannelPlays(channel))
        Store64(order + 16, Load64(channel + 20));
    else
    {
        StoreFloat(order + 20, Real(kZero));
        StoreFloat(order + 16, Real(kZero));
    }
    // (Bits 0: nothing special about how it is played)
    const uint32_t graph = Load32(animations + 124);
    Store16(order + 12, 0);
    Store32(order, graph);
    return graph != kNone && True(Call(ctx, base, aim_channel_open, channel, order)) ? 1 : 0;
})

// Chooses for a vehicle or a big creature the animations that are played over its movement: aiming, looking around, and leaning forward or to the
// side when its speed changes. While it moves fast it aims with other poses than when it stands.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82121AF8, vehicle_mixing_board_choose_animations, {
    // The game's own names
    enum : uint32_t
    {
        kAimStillUp = names::kAimStillUp,
        kAimMoveUp = names::kAimMoveUp,
        kAimStillDown = names::kAimStillDown,
        kAimMoveDown = names::kAimMoveDown,
        kAccFrontBack = 81,
        kLook = names::kLook,
        kLookWeaponDown = names::kLookWeaponDown,
        kAirborneOverlay = names::kAirborneOverlay
    };
    constexpr uint32_t kAimSize = 0x8273DE00, kOverlaySize = 0x8273DDFC;             // how long a channel is
    constexpr uint32_t kCanLook = 0x100, kCanAim = 0x40, kLeans = 0x2, kHow = 0x8040;  // bits of the object; bits of the overlays
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bitsAt = data + uint32_t(Short(data + 1018));
    const uint32_t offset = uint32_t(Short(data + 336)), animations = data + offset;
    GuestFrame frame(ctx, base, 112);
    Store16(bitsAt, Load16(bitsAt) & ~(kCanLook | kCanAim));
    if (animations == 0)
        return ctx.r3.u32;
    const uint32_t stance = Load32(animations + 136), weapon = Load32(animations + 140);

    // Which poses belong to the present movement? The numbers are names of animations again
    uint32_t aimUp = kNone, aimDown = kNone;
    const auto Is = [action = Load32(animations + 144)](uint32_t first, uint32_t last) { return action >= first && action <= last; };
    if (Is(12, 12) || Is(15, 16) || Is(32, 33) || Is(92, 97) || Is(712, 712) || (Is(84, 85) && Load32(data + 16) == kNone))
    {
        // It stands: idle, turn_left and _right, land_soft and _hard, flying_front to closing, leap_land, enter, exit
        aimUp = kAimStillUp;
        aimDown = kAimStillDown;
    }
    else if (Is(21, 28) || Is(31, 31) || Is(54, 55) || Is(63, 66) || Is(835, 836) || Is(988, 988))
    {
        // It moves: move_.., slide_.., airborne, evade_left and _right, stunned_.., turn_left_45 and _right_45, airborne_arc
        aimUp = kAimMoveUp;
        aimDown = kAimMoveDown;
    }
    else if (Is(869, 870))
        aimUp = kAirborneOverlay;  // airborne_open, airborne_closed

    // Four channels for aiming. Where they are depends on the kind of object
    const auto KindData = [&](uint32_t at) {
        const uint32_t kind = Load32(animations + 116);
        return Load32((kind > 2 ? 0 : kMixingBoards + kind * kKindSize) + at);
    };
    const auto PlayAiming = [&](uint32_t which, uint32_t name) {
        const uint32_t channel = animations + 176 + KindData(44) + which * Load32(kAimSize);
        Call(ctx, base, object_play_aiming, animations, channel, stance, weapon, name);
        return channel;
    };
    const auto Has = [&](uint32_t name) { return Call(ctx, base, object_animation_find_entry, animations, stance, weapon, name) != 0; };
    const uint32_t up = PlayAiming(0, aimUp), down = PlayAiming(1, aimDown);
    const uint32_t look = PlayAiming(2, kLook), lookDown = PlayAiming(3, kLookWeaponDown);
    if (ChannelPlays(look) || ChannelPlays(lookDown) || Has(kLook) || Has(kLookWeaponDown))
        Store16(bitsAt, Load16(bitsAt) | kCanLook);
    if (ChannelPlays(up) || ChannelPlays(down) || Has(kAimStillUp) || Has(kAimStillDown))
        Store16(bitsAt, Load16(bitsAt) | kCanAim);

    // Leaning: front and back, left and right, up and down
    bool leans = false;
    for (uint32_t which = 0; which < 3; ++which)
    {
        const uint32_t channel = animations + 176 + KindData(36) + which * Load32(kOverlaySize);
        Call(ctx, base, object_play_overlay, animations, channel, names::kCurrent, names::kCurrent, kAccFrontBack + which, kHow);
        leans |= ChannelPlays(channel);
    }
    Store16(bitsAt, leans ? Load16(bitsAt) | kLeans : Load16(bitsAt) & ~kLeans);
    return Call(ctx, base, biped_start_constant_overlay, object);
})

// Makes the effect and the sounds of something that touches a material: a foot, a wheel. It may also leave a trace on the ground.
//   In:  r3 the thing's own list (tag), or -1; r4 passed on; r5 what happens; r6 how strongly; r7 material; r8 (bool) use the material of the ground;
//        r9 place; r10 direction; f1 how loud; the ninth to 13th value: two are passed on, .., the ground {.., +12 direction} or 0, passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82122788, material_hit_make_effects, {
    constexpr uint32_t kCommonList = 0x827832DC, kForty = 0x8202A318, kTrace = 24;  // .., how near a player must be, .., ..
    const uint32_t ownList = ctx.r3.u32, player = ctx.r4.u32, what = ctx.r5.u32, strength = ctx.r6.u32, material = ctx.r7.u32;
    const uint32_t usesGround = ctx.r8.u32, place = ctx.r9.u32, direction = ctx.r10.u32, stack = ctx.r1.u32 + 84;
    const uint32_t first = Load32(stack), second = Load32(stack + 8), ground = Load32(stack + 24), last = Load32(stack + 32);
    const double loudness = ctx.f1.f64;
    GuestFrame frame(ctx, base, 112);
    const uint32_t results = frame.Address(16);  // seven tags; the last one is the trace
    Store32(frame.Address(4), results);
    Call(ctx, base, material_hit_find_effects, 0u, place, ownList, uint32_t(Load16(kCommonList)), material, usesGround, what, strength);
    if (const uint32_t trace = Load32(results + kTrace); trace != kNone && ground != 0)
    {
        ctx.f1.f64 = Real(kForty);
        if (True(Call(ctx, base, any_user_is_within, place)) && TlsSlot(ctx, tls::kSharedState) != 0)
            Call(ctx, base, water_ripple_add, trace, place, ground + 12, ground);
    }
    Call(ctx, base, effects_start_three_at_place, results, place, direction, first, second, last);
    ctx.f1.f64 = loudness;
    return Call(ctx, base, sound_play_three_at_point, results, place, direction, first, second, player);
})

// Tells a task of an object that the important moment of its animation has come: the shot, the throw, or that the new magazine is in.
//   In:  r3 object; r4 the slot in which it does the task {task, +4 action, +8 state, .., +26 (bool) used}, or 0; r5 which moment
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82122A88, motor_slot_key_moment, {
    constexpr uint32_t kActions = 0x8273CC38;  // for each action where its functions are
    const uint32_t object = ctx.r3.u32, slot = ctx.r4.u32, moment = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (slot == 0 || Load32(slot) == kNone || Load32(slot + 8) == kNone || Load8(slot + 26) == 0)
        return ctx.r3.u32;
    if (const uint32_t task = Call(ctx, base, motor_state_find_task, Load32(kMotorStates + Load32(slot + 8) * 4), Load32(slot)); task != 0)
        if (const uint32_t onMoment = Load32(task + 20); onMoment != 0)
            CallIndirect(ctx, base, onMoment, object, slot, 0u);
    if (const uint32_t action = Load32(slot + 4); action != kNone)
        if (const uint32_t onMoment = Load32(Load32(kActions + action * 4) + 8); onMoment != 0)
            CallIndirect(ctx, base, onMoment, object, action, moment);
    return ctx.r3.u32;
})

// Tells whether an object is stuck in the level: the middle of its body and a point a little above are both inside of something.
//   In:  r3 object
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(82122B60, object_is_stuck, {
    constexpr uint32_t kBodySize = 144, kPartSize = 72, kMovedByKeys = 7, kFixed = 6;
    constexpr uint32_t kIsActive = 0x1, kIsVisible = 0x40, kAbove = 0x8203385C;  // bits; 0.2
    constexpr uint64_t kWithWhat = uint64_t(0x14809) << 32;                      // bits: what counts as being in the way
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // The whole, if the object is a part of another one
    uint32_t whole = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        whole = next;
    const uint32_t entry = ObjectEntry(ctx, whole), data = Load32(entry + 12);
    if (Load8(entry + 4) == 0xFF || (Load8(entry + 2) & kIsActive) == 0 || (Load8(entry + 2) & kIsVisible) == 0)
        return 0;
    if ((Load32(data + 172) >> 7 & 1) == 0 || Load32(data + 160) == kNone)
        return 0;
    const uint32_t body = Element(Load32(kPhysicsBodies), Load32(data + 160), kBodySize);
    const int32_t part = int8_t(Load8(body + 12));
    if (part < 0 || part >= int32_t(Load32(body + 36)))
        return 0;
    if (const uint32_t moves = Load8(Load32(Load32(body + 32) + uint32_t(part) * kPartSize + 64) + 168); moves == kMovedByKeys || moves == kFixed)
        return 0;
    const uint32_t place = frame.Address(8);
    Store64(frame.Address(0), kWithWhat);
    Call(ctx, base, body_get_center, body, uint32_t(part), place);
    const auto IsBlocked = [&] { return True(Call(ctx, base, place_is_blocked, h3::native::Whole{kWithWhat}, place, whole, object, 0u)); };
    if (!IsBlocked())
        return 0;
    StoreFloat(place + 8, Single(Real(place + 8) + Real(kAbove)));
    return IsBlocked() ? 1 : 0;
})

// Does the network's work of one tick for a group of players that belong together (a session: a party, or those of one game). The group is in one of
// ten phases: this console begins, joins others, is a member, is the host, or ends. The host decides who else is in and who becomes host after them.
//   In:  r3 session {.., +8 connections, .., +20 kind, +24 how it is connected, .., +32 members, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82122F80, network_session_update, {
    // Parts of the session
    constexpr uint32_t kPhase = 0x679F8, kRequest = 0x67A00, kRequestTime = 0x67A04, kJoinTime = 0x67A6C;
    constexpr uint32_t kMayChangeHost = 0x68301, kHostChosenTime = 0x68304, kHostSearchTime = 0x68308, kHostsTried = 0x6830C, kFirstNews = 0x68310;
    constexpr uint32_t kMemberSize = 280, kConnectionSize = 0x10E8;
    // Settings: milliseconds, and switches
    constexpr uint32_t kDropsSilent = 0x828095F8;
    constexpr uint32_t kHostWaitInMenus = 0x828087D8, kHostWaitOther = 0x828087DC, kHostWaitOfMatch = 0x828087E0, kHostPause = 0x828087E4;
    enum : uint32_t { kNoSession = 0, kPhase1, kPhase2, kJoins, kAsks, kAsksAgain, kIsHost, kFails, kPhase8, kPhase9, kPhase10 };
    enum : uint32_t { kForMenus = 0, kForMatch = 1, kForOther = 2 };  // how a host is chosen
    const uint32_t session = ctx.r3.u32, phaseAt = session + kPhase, members = session + 32;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    // This session isn't in use
    if (Load32(phaseAt) == kNoSession)
        return ctx.r3.u32;
    const auto Do = [&](auto& function) { return Call(ctx, base, function, session); };
    const auto IsHost = [&] { return True(Do(session_is_host)); };
    const auto IsConnected = [&] { return Load32(phaseAt) >= kAsks && Load32(phaseAt) < kPhase10; };
    const auto IsEnding = [&] { return Load32(phaseAt) >= kFails && Load32(phaseAt) <= kPhase9; };
    const auto ConnectionIsOpen = [&](uint32_t connection) { return Load32(Load32(session + 8) + connection * kConnectionSize + 2728) == 1; };
    const auto IsInMenus = [&] { return True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == 3; };
    const auto ChooseHost = [&](uint32_t how, uint32_t isUrgent, uint32_t without) {
        // {member in the upper five bits, ..}, or -1 there
        const uint32_t choice = frame.Address(16);
        Store8(frame.Address(15), 1);
        Store32(frame.Address(4), isUrgent != 0 ? 0 : without);
        Call(ctx, base, session_choose_quality, choice, session, how, isUrgent, 0u, 0u, kNone, without);
        return uint32_t(int32_t(Load32(choice)) >> 27);
    };

    Call(ctx, base, user_storage_flush, members);
    if (Load32(members + 8) != kNone && Load32(members + 16) != kNone && Load32(members + 16) == Load32(members + 0x4A74))
        for (uint32_t member = Call(ctx, base, bit_vector16_first_set_4524, members); member != kNone; member = Call(ctx, base,
            bit_vector16_next_set_4524, members, member)) Call(ctx, base, session_update_skill, members, member);
    const uint32_t phase = Load32(phaseAt);
    if (phase >= kAsks && phase < kPhase10 && True(Call(ctx, base, session_peers_are_established, members))
        && Load32(session + kFirstNews) == 0) Store32(session + kFirstNews, 2);

    // What belongs to the phase
    const auto SendRequest = [&](uint32_t request) { Store32(session + kRequest,
        Call(ctx, base, session_change_of_host_step, session, request)); };
    switch (phase)
    {
    case kPhase1:
        Do(session_update_creating);
        break;
    case kPhase2:
        Do(session_update_while_joining);
        break;
    case kJoins:
    {
        const uint32_t since = Load32(session + kJoinTime);
        if (int32_t(NetworkTime(ctx, base) - since) > int32_t(Load32(kJoinWaitLimit)))
            Do(session_close);
        else
            Do(session_send_join_abort);
        break;
    }
    case kAsks:
        if (const uint32_t request = Load32(session + kRequest); request != 0)
            SendRequest(request);
        break;
    case kAsksAgain:
        if (const uint32_t request = Load32(session + kRequest); request != 0)
        {
            SendRequest(request);
            if (Load32(session + kRequest) == 0)
                Store32(session + kRequestTime, NetworkTime(ctx, base));
        }
        if (Load32(session + kRequest) == 0)
        {
            const uint32_t since = Load32(session + kRequestTime);
            if (int32_t(NetworkTime(ctx, base) - since) > int32_t(Load32(kRequestWaitLimit)))
                Do(session_close);
            else
                Do(session_ask_to_leave);
        }
        break;
    case kFails:
        Do(session_close);
        break;
    case kPhase8:
        Do(session_update_handoff);
        break;
    case kPhase9:
        Do(session_change_host_update);
        break;
    case kPhase10:
        Do(session_update_election);
        break;
    default:
        break;
    }
    // The host lets others in
    if (IsHost() && !IsEnding())
        Do(session_update_joining);

    if (IsHost())
    {
        if (!IsEnding())
        {
            for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone; member = Call(ctx, base,
                bit_vector16_next_set, members, member))
            {
                const uint32_t connection = Load32(session + (member + 1592) * 12);
                if (connection == kNone || !ConnectionIsOpen(connection))
                    continue;
                // One who says nothing any more for too long can lead to a new host
                const auto GivesHostAway = [&] {
                    const int32_t limit =
                        int32_t(Load32(members + Load32(members + 16) * kMemberSize + 240) + Load32(kQualityStepFirst));
                    if (Load32(kDropsSilent) == 0 || True(Call(ctx, base, session_console_is_awaited, members, member)))
                        return false;
                    const uint32_t memberData = session + member * kMemberSize;
                    if (Load32(memberData + 108) != 8 || limit < int32_t(Load32(memberData + 276)))
                        return false;
                    const uint32_t mode = (Load32(session + 0x4FFC) & 1) != 0 ? Load32(session + 0x5000) : kNone;
                    uint32_t how = kForOther;
                    if (Load32(session + 20) == 2)
                        how = kForMatch;
                    else if (IsInMenus())
                        how = kForMenus;
                    else if (mode == 0 || mode == 4)
                        return false;
                    const uint32_t newHost = ChooseHost(how, 0, ShiftBit(member));
                    if (newHost == kNone || newHost == Load32(session + 48))
                        return false;
                    Call(ctx, base, session_begin_handing_over, session, newHost, 0u, 0u);
                    return true;
                };
                if (!GivesHostAway())
                    Call(ctx, base, session_let_console_go, session, member);
            }
            if (IsConnected() && Load32(session + 20) == 1)
            {
                // How many places are free, and for whom: for all, or only for friends
                uint32_t limit = 0, forAll = 0, forFriends = 0, isClosed = 0;
                if ((Load32(session + 0x4F74) & 1) != 0)
                    if (limit = Do(session_parameters_get_player_limit); int32_t(limit) < 0)
                        limit = 0;
                if (const uint32_t privacy = session + 0x4FB4; (Load32(privacy - 4) & 1) != 0 && Load32(privacy + 4) == 0 && Load8(privacy + 12) == 0)
                {
                    const uint32_t who = Load32(privacy);
                    if (who == 2)
                        forAll = limit;
                    else if (who < 2)
                    {
                        forFriends = limit;
                        isClosed = who;
                    }
                }
                if (Load32(session + 52) != forAll || Load32(session + 56) != forFriends || Load8(session + 60) != isClosed)
                    Call(ctx, base, session_set_places, members, forAll, forFriends, isClosed);
            }
        }
    }
    else if (IsConnected() && ConnectionIsOpen(Load32(members + Load32(members + 16) * 12 + 0x4A80)))
        Do(session_host_is_lost);
    // What each member and the host has to send
    if (IsConnected() && !IsHost())
        Do(session_ask_for_update);
    Do(network_session_open_channels);
    if (IsHost())
        Do(session_send_parameters);
    Call(ctx, base, session_membership_send, session + 0x4F08);
    if (Load8(kSimulation) != 0)
        if (const uint32_t simulation = Load32(kSimulation + 20); simulation != 0 && Load32(simulation + 8) != 0)
            if (!True(Call(ctx, base, simulation_players_are_ready, simulation)))
                Store32(session + kHostSearchTime, NetworkTime(ctx, base));

    // The host looks for a better one from time to time, but not too often
    if (Load32(phaseAt) != kIsHost || Load8(session + kMayChangeHost) == 0 || Load32(session + 24) != 2
        || True(Call(ctx, base, network_session_busy))) return ctx.r3.u32;
    const uint32_t tried = Load32(session + kHostsTried);
    uint32_t wait = 0, how = 0;
    if (Load32(session + 20) == 2)
    {
        wait = Load32(kHostWaitOfMatch);
        how = kForMatch;
    }
    else if (IsInMenus())
    {
        wait = Load32(kHostWaitInMenus);
        how = kForMenus;
    }
    else
    {
        wait = Load32(kHostWaitOther);
        how = kForOther;
    }
    const auto IsLongerAgo = [&](uint32_t sinceAt, uint32_t limit) {
        const uint32_t since = Load32(session + sinceAt);
        return int32_t(NetworkTime(ctx, base) - since) > int32_t(limit);
    };
    if (wait == 0 || !IsLongerAgo(kHostChosenTime, Load32(kHostPause)) || !IsLongerAgo(kHostSearchTime, wait))
        return ctx.r3.u32;
    const uint32_t newHost = ChooseHost(how, 1, tried);
    if (newHost == kNone || newHost == Load32(session + 0x4A94))
    {
        Store32(session + kHostSearchTime, NetworkTime(ctx, base));
        return ctx.r3.u32;
    }
    // Somebody else would be better: hand over, and don't try them again soon
    Store32(session + kHostChosenTime, NetworkTime(ctx, base));
    Store32(session + kHostsTried, Load32(session + kHostsTried) | ShiftBit(newHost));
    return Call(ctx, base, session_begin_handing_over, session, newHost, 0u, 0u);
})
