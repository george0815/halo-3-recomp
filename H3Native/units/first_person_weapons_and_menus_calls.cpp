// What a player holds in first person: whose weapon it is, its places with names, and which movement follows after another. Also the menus over
// a player's picture, and whether the game's own display is shown.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"

#include <atomic>
#include <cstdint>
#include <initializer_list>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8209CFF8, render_model_find_marker_group);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(8218EBA8, menu_hides_display);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(822FBA78, animation_channel_get_frames_remaining);
H3_GAME_FUNCTION(8237E5B0, unit_weapon_in_hand_is_overheated);
H3_GAME_FUNCTION(823F8AC0, session_parameters_ready);
H3_GAME_FUNCTION(82459D70, frame_lines_draw);
H3_GAME_FUNCTION(824733B8, first_person_find_player);
H3_GAME_FUNCTION(82473B48, first_person_weapon_find);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(82474C00, hud_part_stop_sound);
H3_GAME_FUNCTION(82474C60, first_person_begin_blending);  // begins to change over from the movement before
H3_GAME_FUNCTION(82474D58, first_person_event);
H3_GAME_FUNCTION(8247F168, view_draw_menus);
H3_GAME_FUNCTION(825777B8, model_markers_get);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    // What each of the four players at this console holds {.., +48 two hands, 4540 bytes each: see below}
    constexpr uint32_t kPlayerSize = 9264, kHandSize = 4540, kFirstHand = 48;
    // A hand: {+0 bits, +12 the object, +20 the model of the arms, +24 .., +28 the weapon's model, +188 the movement, +350 .., +352
    // and +356 which form of the models, +360 and +616 numbers of bones, +1140 where the bones are}
    enum : uint32_t { kHasArms = 4, kHasWeapon = 8 };

    // Movements that aren't in types/string_names.h yet: the game's own names for these numbers
    namespace moves
    {
        enum : uint32_t
        {
            kFire1 = 6, kFire2 = 7, kMelee = names::kMelee, kIdle = names::kIdle, kThrowGrenade = names::kThrowGrenade,
                kThrowEquipment = names::kThrowEquipment, kReady = names::kReady, kPutAway = names::kPutAway, kLightOff = names::kLightOff,
            kLightOn = names::kLightOn, kReloadEmpty = names::kReloadEmpty, kReloadFull = names::kReloadFull, kOverheated = names::kOverheated,
                kOvercharged = names::kOvercharged, kMisfire1 = names::kMisfire1, kMisfire2 = names::kMisfire2,
            kThrowOverheated = names::kThrowOverheated, kOverheating = names::kOverheating, kReadyOverheated = names::kReadyOverheated,
                kOverheatedExit = 117, kMelee1 = 119, kMelee1ToIdle = 120,
            kMelee2 = 121, kMelee2ToIdle = 122, kMelee3 = 123, kReloadEnter = names::kReloadEnter,
                kReloadContinueEmpty = names::kReloadContinueEmpty, kReloadContinueFull = names::kReloadContinueFull,
            kReloadExit = names::kReloadExit, kMeleeLunge = names::kMeleeLunge, kMeleeLungeAirborne = names::kMeleeLungeAirborne,
                kMeleeLungeUnaimed = names::kMeleeLungeUnaimed, kMeleeLungeUnaimedAirborne = names::kMeleeLungeUnaimedAirborne,
            kMeleeDash = names::kMeleeDash, kMeleeDashAirborne = names::kMeleeDashAirborne, kMeleeStrike1 = names::kMeleeStrike1,
                kMeleeStrike2 = names::kMeleeStrike2, kMeleeStrike3 = names::kMeleeStrike3, kMeleeStrike4 = names::kMeleeStrike4
        };
    }
}

// Tells whether a session has received all the settings that this kind of game needs.
//   In:  r3 the session {.., +244 bit 0: the kind is known, +248 the kind, 0 to 4}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246CF88, session_kind_is_ready, {
    // Which settings are needed, one bit for each
    constexpr uint64_t kNeeded[5] = { 0x7FF80, 0x2FFFFull << 26, 0x182780, 0x182780, 0x600080 };
    const uint32_t session = ctx.r3.u32;
    const uint32_t kind = Load32((Load32(session + 244) & 1) != 0 ? session + 248 : 0);
    return kind <= 4 ? Call(ctx, base, session_parameters_ready, session, Whole{ kNeeded[kind] }) : 0;
})

// Draws the menus over one player's picture. For testing, it can also draw four frames that show which part of a television's picture can
// surely be seen.
//   In:  r4 passed on, r5 which user (4: the whole screen), r6 the area, r7 what is drawn into, r8 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246EEC8, view_draw_menus_and_frames, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWholeScreen = 4, kPoints = 5;
    // How far each frame is from the edge, and its color: red, orange, yellow, green
    struct Edge { uint32_t part, color; };
    constexpr Edge kEdges[4] = { { kZero, 0xFFFF0000 }, { 0x82022838, 0xFFFF7F00 }, { 0x8200217C, 0xFFFFFF00 }, { 0x82022DBC, 0xFF00FF00 } };
    const uint32_t context = ctx.r4.u32, user = ctx.r5.u32, area = ctx.r6.u32, target = ctx.r7.u32, last = ctx.r8.u32;
    GuestFrame frame(ctx, base, 176);
    Call(ctx, base, device_set_high_precision_blend_all);
    Call(ctx, base, render_target_choose, 0u, target);
    Call(ctx, base, render_target_choose, 1u, 0u);
    if (user <= kWholeScreen)
        Call(ctx, base, view_draw_menus, kMenus, user, context, area, last);
    if (user != kWholeScreen)
        return ctx.r3.u32;
    const uint32_t shows = Load32(kMenuState);
    std::atomic_thread_fence(std::memory_order_acquire);  // another thread writes it
    if ((shows & 1) == 0)
        return ctx.r3.u32;

    const uint32_t corners = frame.Address(32);  // {x, y} 2 bytes each, the first one again at the end
    const double width = Single(double(int16_t(Load32(kScreenWidth)))), height = Single(double(int16_t(Load32(kScreenWidth + 4))));
    const double one = LoadFloat(kOne);
    for (const Edge& edge : kEdges)
    {
        const double part = LoadFloat(edge.part), rest = Single(one - part);
        const uint32_t left = ToWhole(Single(part * width)), top = ToWhole(Single(part * height));
        const uint32_t right = ToWhole(Single(rest * width - one)), bottom = ToWhole(Single(rest * height - one));
        const uint32_t points[kPoints][2] = { { left, top }, { left, bottom }, { right, bottom }, { right, top }, { left, top } };
        for (uint32_t i = 0; i < kPoints; ++i)
        {
            Store16(corners + i * 4, points[i][0]);
            Store16(corners + i * 4 + 2, points[i][1]);
        }
        Call(ctx, base, frame_lines_draw, corners, kPoints, edge.color);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Is the game's own display (ammunition, shields, radar) shown for a player? No menu and no fade to a color may hide it.
//   In:  r3 which controller, or NONE
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(824721F0, player_display_is_shown, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDisplaySize = 352, kEverybody = 255;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (controller == kNone)
        return 0;
    const uint32_t display = TlsSlot(ctx, tls::kDirectors) + controller * kDisplaySize;
    // The camera of the player decides, and then the menus
    if (!True(CallMethod(ctx, base, display, 12)))
        return 0;
    if (True(Call(ctx, base, menu_hides_display, Call(ctx, base, signed_in_user_find, controller)))
        || True(Call(ctx, base, menu_hides_display, kEverybody))) return 0;
    // {+0 how far the picture has gone to a color, +4 it hides the display, too, +5 it goes on now}
    const uint32_t fade = TlsSlot(ctx, tls::kCinematics);
    if (fade == 0 || Load8(fade + 5) == 0)
        return 1;
    return Load8(fade + 4) != 0 && LoadFloat(fade) > LoadFloat(kZero) ? 0 : 1;
})

// Finds the player at this console who holds something in first person.
//   In:  r3 the object
//   Out: r3 = which player, 0 to 3, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824733B8, first_person_find_player, {
    const uint32_t object = ctx.r3.u32, all = TlsSlot(ctx, tls::kFirstPersonWeapons);
    // Should several players hold it, the last one counts
    uint32_t found = kNone;
    for (uint32_t player = 0; player < 4; ++player)
        for (uint32_t hand = 0; hand < 2; ++hand)
            if (Load32(all + player * kPlayerSize + hand * kHandSize + kFirstHand + 12) == object)
                found = player;
    return found;
})

// Finds the places with a certain name on what a player holds in first person, first on the arms and then on the weapon.
//   In:  r3 the weapon, r4 the name, r5 where to put them (112 bytes each, +56 where it is), r6 (2 bytes) how many at most
//   Out: r3 = how many there are
// (name unconfirmed)
H3_REPLACE_INT(82473418, first_person_get_markers, {
    constexpr uint32_t kWeapons = 4, kMarkerSize = 112, kPlace = 56, kMostBones = 64, kView = 9200;
    const uint32_t weapon = ctx.r3.u32, name = ctx.r4.u32, to = ctx.r5.u32, most = uint32_t(int32_t(int16_t(ctx.r6.u32)));
    GuestFrame frame(ctx, base, 80);
    // Is it a weapon, and does some player hold it in first person?
    if (Call(ctx, base, object_try_and_get_and_verify_type, weapon, kWeapons) == 0)
        return 0;
    const uint32_t player = Call(ctx, base, first_person_find_player, weapon);
    if (player == kNone)
        return 0;
    const uint32_t which = Call(ctx, base, first_person_weapon_find, player, weapon);
    if (which == kNone)
        return 0;
    const uint32_t held = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kPlayerSize, hand = held + which * kHandSize + kFirstHand;

    // Looks on one model, whose bones have other numbers there
    const auto Find = [&](uint32_t model, uint32_t form, uint32_t numbers) {
        const uint32_t group = Call(ctx, base, render_model_find_marker_group, model, name);
        Store32(frame.Address(4), to);
        Store32(frame.Address(12), most);
        return int32_t(int16_t(Call(ctx, base, model_markers_get, model, group, 0u, ctx.r6.u32, numbers, kMostBones, hand + 1140, 0u)));
    };
    int32_t count = 0;
    if (name != names::kFlashlight && (Load32(hand) & kHasArms) != 0 && Load32(hand + 20) != kNone && Load32(hand + 24) != kNone)
        count = Find(Load32(hand + 20), Load32(hand + 352), hand + 360);
    if (count == 0 && (Load32(hand) & kHasWeapon) != 0 && Load32(hand + 28) != kNone)
        count = Find(Load32(hand + 28), Load32(hand + 356), hand + 616);

    // From the player's view into the world
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = to + uint32_t(i) * kMarkerSize + kPlace;
        Call(ctx, base, matrix4x3_multiply, held + kView, place, place);
    }
    return uint32_t(count);
})

// An animation of the first hand has reached a point where something happens (see first_person_event). The animation system calls this.
//   In:  r3 what happens, r4 which player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82473750, first_person_event_callback, { return Call(ctx, base, first_person_event, ctx.r4.u32, ctx.r3.u32, 0u); })

// Which movement in first person belongs to something that a player does with a weapon.
//   In:  r3 (2 bytes) what the player does
//   Out: r3 = the name of the movement, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82473BA0, first_person_action_get_animation, {
    // Several things have the same movement; for some there is none
    constexpr uint32_t kMovements[44] = {
        moves::kIdle, moves::kFire1, moves::kFire2, moves::kMisfire1, moves::kMisfire2, moves::kLightOn, moves::kLightOff, moves::kReloadEmpty,
        moves::kReloadFull, moves::kReloadEnter, moves::kReloadContinueEmpty, moves::kReloadContinueFull, moves::kReloadExit,
        moves::kOvercharged, moves::kOverheating, moves::kOverheatedExit, kNone, moves::kMelee, moves::kPutAway, moves::kPutAway,
        moves::kReady, moves::kReady, moves::kReadyOverheated, moves::kReadyOverheated, kNone, kNone, moves::kThrowGrenade,
        moves::kThrowOverheated, moves::kThrowEquipment, moves::kMelee1, moves::kMelee1ToIdle, moves::kMelee2, moves::kMelee2ToIdle,
        moves::kMelee3, moves::kMeleeStrike1, moves::kMeleeStrike2, moves::kMeleeStrike3, moves::kMeleeStrike4, moves::kMeleeDash,
        moves::kMeleeLunge, moves::kMeleeDashAirborne, moves::kMeleeLungeAirborne, moves::kMeleeLungeUnaimed, moves::kMeleeLungeUnaimedAirborne
    };
    // An unknown number has no movement
    const uint32_t action = uint32_t(int32_t(int16_t(ctx.r3.u32)));
    return action < 44 ? kMovements[action] : kNone;
})

// Begins a movement of the weapon and hands that a player sees in first person, if the one that goes on now may be interrupted by it.
//   In:  r3 which player at this console; r4 which hand; r5 which movement; r6 (byte) 1 to stop the sound of the one before
//   Out: r3 = 1 when it has begun
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82474178, first_person_try_to_start_movement, {
    enum : uint32_t { kPlasmaPistol = 3, kSpartanLaser = 7 };          // kinds of weapons
    enum : uint32_t { kFiresOnce = 0x20000, kFiresToEnd = 0x40000000 };  // bits of the weapon's tag: what a shot's movement does
    constexpr uint32_t kIsPaused = 4;
    const uint32_t player = ctx.r3.u32, which = ctx.r4.u32, movement = ctx.r5.u32;
    const bool stopsSound = True(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // A hand {bits (1 = holds something), .., +12 the weapon, +16 the way it is held, .., +44 the animation (50 bytes and more), .., +148 how
    // it changes over from the movement before, .., +188 the movement now, .., +350 (16 bits) ticks until the next shot's movement, .., +4524
    // a sound, +4528 its movement, +4532 the movement that waits, +4536 (byte) whether that one stops the sound}
    const uint32_t held = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kPlayerSize, hand = held + which * kHandSize + kFirstHand;
    if (Load32(held + 4) == kNone)
        return 0;
    if ((Load32(held) & kIsPaused) != 0)
    {
        // Not now: keep it for later
        const uint32_t before = Load8(hand + 4536);
        Store32(hand + 4532, movement);
        Store8(hand + 4536, before | (stopsSound ? ctx.r6.u32 & 0xFF : 0));
        return 0;
    }
    if ((Load32(hand) & 1) == 0)
        return 0;
    const uint32_t animation = hand + 44, now = Load32(hand + 188), wayOfHolding = Load32(hand + 16);
    const uint32_t definition = TagData(Load32(Data(ctx, Load32(hand + 12))));
    const auto IsPlaying = [&] { return Load8(animation + 17) != 0 && Load32(animation) != kNone && Load16(animation + 10) < 0x8000; };
    const bool isFree = !IsPlaying() || (Load8(animation + 50) & 2) != 0 || True(Call(ctx, base, animation_state_needs_start, animation));

    // May it begin after what the hands do now?
    const auto IsOneOf = [](uint32_t what, std::initializer_list<uint32_t> list) {
        for (const uint32_t one : list)
            if (what == one)
                return true;
        return false;
    };
    switch (movement)
    {
    case moves::kFire1: case moves::kFire2:
        if (Short(hand + 350) > 0)
            return 0;
        break;
    case moves::kIdle:
        if (IsOneOf(now, {moves::kFire1, moves::kFire2, moves::kThrowGrenade, moves::kThrowOverheated}) && !isFree)
            return 0;
        break;
    case moves::kReady: case moves::kReadyOverheated:
        if (now == movement)
            return 0;
        break;
    case moves::kLightOff: case moves::kLightOn:
        if (now != moves::kIdle && now != names::kPosing)
            return 0;
        break;
    case moves::kOvercharged:
        if (Load16(definition + 1030) == kSpartanLaser && now == moves::kFire1)
            return 0;
        break;
    case moves::kOverheating:
        if (const int32_t kind = Short(definition + 1030); (kind == kPlasmaPistol || kind == kSpartanLaser) && now == moves::kFire2 && !isFree)
            return 0;
        break;
    case moves::kOverheatedExit:
        if (!IsOneOf(now, {moves::kIdle, names::kPosing, moves::kOvercharged, moves::kOverheated, moves::kOverheating, moves::kReadyOverheated}) &&
            !(isFree && now == moves::kThrowOverheated))
            return 0;
        break;
    case kNone:
        return 0;
    default: break;
    }

    // How long the hands take to change over from the movement before, in seconds
    constexpr uint32_t kUsual = 0x8202AEE0, kShort = 0x82058684;  // 0.267 and 0.133
    const auto IsReload = [&](uint32_t what) {
        return IsOneOf(what, {moves::kReloadEmpty, moves::kReloadFull, moves::kReloadEnter, moves::kReloadContinueEmpty,
            moves::kReloadContinueFull, moves::kReloadExit});
    };
    const double zero = Real(kZero);
    double seconds = Real(kUsual);
    bool startsOver = false;  // forgets the change that goes on now
    switch (movement)
    {
    case moves::kFire1:
        startsOver = IsReload(now);
        seconds = zero;
        break;
    case moves::kReady: case moves::kReadyOverheated:
        startsOver = true;
        seconds = zero;
        break;
    case moves::kFire2: case moves::kOverheated: case moves::kMisfire1: case moves::kMisfire2: case moves::kReloadExit:
        seconds = zero;
        break;
    case moves::kMelee: case moves::kMelee1:
    case moves::kMeleeStrike1: case moves::kMeleeStrike2: case moves::kMeleeStrike3: case moves::kMeleeStrike4:
        startsOver = true;
        seconds = Real(kShort);
        break;
    case moves::kReloadEmpty: case moves::kReloadFull: case moves::kReloadEnter:
        seconds = Real(kShort);
        break;
    case moves::kMelee2: case moves::kMelee3:
        startsOver = true;
        break;
    default: break;
    }
    if (startsOver)
    {
        StoreFloat(hand + 148, zero);
        Store16(hand + 158, 0);
        StoreFloat(hand + 152, zero);
    }
    if (seconds > zero)
    {
        ctx.f1.f64 = seconds;
        Call(ctx, base, first_person_begin_blending, player, which);
    }

    // How it is played
    enum : uint32_t { kPlays = 29, kRepeats = 2, kLeftOfTwo = 0x2000, kRightOfTwo = 0x1000 };
    uint32_t how = kPlays;
    if (IsOneOf(movement, {moves::kIdle, moves::kOverheated, moves::kOvercharged, moves::kOverheating, moves::kReloadContinueEmpty,
            moves::kReloadContinueFull}) ||
        ((movement == moves::kFire1 || movement == moves::kFire2) && (Load32(definition + 428) & kFiresOnce) != 0))
        how |= kRepeats;
    if (wayOfHolding == names::kDual)
        how |= which == 0 ? kRightOfTwo : kLeftOfTwo;
    // The sound of overheating goes on
    const bool stopsIt = stopsSound && !(Load32(hand + 4524) != kNone && Load32(hand + 4528) == moves::kOverheating);
    constexpr uint32_t kNoVariant = 146;
    if (!True(Call(ctx, base, animation_state_keyframes_enabled, animation)) ||
        !True(Call(ctx, base, animation_start_by_name, animation, names::kCurrent, wayOfHolding, 1u, movement, kNoVariant, how)))
        return 0;

    // When may the movement of the next shot begin?
    Store16(hand + 350, 0);
    if (animation != 0 && IsPlaying() && Load32(animation + 4) == movement && (movement == moves::kFire1 || movement == moves::kFire2))
    {
        const uint32_t bits = Load32(definition + 428);
        if ((bits & kFiresToEnd) != 0)
        {
            Call(ctx, base, animation_channel_get_frames_remaining, animation);
            Store16(hand + 350, uint32_t(h3::native::objects::TruncateToInt32(ctx.f1.f64)));
        }
        else if ((bits & kFiresOnce) != 0)
            Store16(hand + 350, 4);
    }
    if (stopsIt)
        Call(ctx, base, hud_part_stop_sound, player, which);
    return 1;
})

// A movement in first person has come to its end: begins the one that follows, usually standing still.
//   In:  r3 which player, r4 which hand
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82473DA8, first_person_animation_ended, {
    enum : uint32_t { kPlasmaPistol = 3, kSpartanLaser = 7 };  // kinds of weapons
    const uint32_t player = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t held = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kPlayerSize, hand = held + which * kHandSize + kFirstHand;
    const uint32_t weapon = Data(ctx, Load32(hand + 12)), definition = TagData(Load32(weapon)), ended = Load32(hand + 188);
    // The weapon's first trigger is held, or about to be let go
    const auto IsCharging = [&] { const uint32_t state = Load8(weapon + 540); return state == 1 || state == 2; };
    const auto IsOverheated = [&] { return True(Call(ctx, base, unit_weapon_in_hand_is_overheated, Load32(held + 4), which)); };

    uint32_t next = moves::kIdle;
    bool mayCharge = true;
    // What follows depends on what has ended. While the trigger is held, a plasma weapon goes on charging
    switch (ended)
    {
    case moves::kFire1: case moves::kFire2:
        if (Short(hand + 350) > 0)
            return player;  // it shoots again
        if (const int32_t kind = Short(definition + 1030); (kind == kPlasmaPistol || kind == kSpartanLaser) && ended == moves::kFire2)
        {
            next = moves::kOverheated;
            mayCharge = false;
        }
        break;
    case moves::kThrowOverheated: case moves::kOverheating: case moves::kReadyOverheated:
        next = IsOverheated() ? moves::kOverheated : moves::kOverheatedExit;
        mayCharge = false;
        break;
    case moves::kOverheated:
        if (const uint32_t isOverheated = Call(ctx, base, unit_weapon_in_hand_is_overheated, Load32(held + 4), which); True(isOverheated))
            return isOverheated;
        next = moves::kOverheatedExit;
        mayCharge = false;
        break;
    case moves::kOvercharged:
        if (IsCharging())
            return player;
        break;
    case moves::kMelee1:
        next = moves::kMelee1ToIdle;
        mayCharge = false;
        break;
    case moves::kMelee2:
        next = moves::kMelee2ToIdle;
        mayCharge = false;
        break;
    case moves::kReloadEnter: case moves::kReloadContinueEmpty: case moves::kReloadContinueFull:
    case moves::kPutAway:
        if (ended == moves::kPutAway || (Load16(hand + 172) & 1) == 0)
        {
            // Stay as it is at the end of the movement
            Store16(hand + 172, Load16(hand + 172) | 1);
            return player;
        }
        next = moves::kReloadExit;
        mayCharge = false;
        break;
    case moves::kMeleeDash:
        next = moves::kMeleeLunge;
        mayCharge = false;
        break;
    case moves::kMeleeDashAirborne:
        next = moves::kMeleeLungeAirborne;
        mayCharge = false;
        break;
    default: break;
    }
    if (mayCharge && IsCharging())
        next = moves::kOvercharged;
    // Begin it
    return Call(ctx, base, first_person_try_to_start_movement, player, which, next, 0u);
})
