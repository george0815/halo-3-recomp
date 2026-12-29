// What the players do with their controllers, where their cameras are, and how weapons in the hands move. A hook of ours is around each
// of these functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A02A0, unit_find_weapon_that_must_be_readied);
H3_GAME_FUNCTION(820A0328, unit_can_zoom);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A58, player_find_possible_action);
H3_GAME_FUNCTION(820A1A18, unit_next_grenade_kind);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E68E8, unit_turn_aim_with_animation);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(8211A2E8, interpolator_start);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8211A510, atan_double);
H3_GAME_FUNCTION(82122710, point_get_depth_in_water);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8212BEC8, matrix3x3_from_axis_angle);
H3_GAME_FUNCTION(8212BF98, camera_apply_shaking);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(822043F0, frustum_corner_distance);
H3_GAME_FUNCTION(82204C40, observer_avoid_walls);
H3_GAME_FUNCTION(82204F30, camera_keep_out_of_water_surface);
H3_GAME_FUNCTION(82205490, point_keep_distance);
H3_GAME_FUNCTION(82205618, player_line_distance);
H3_GAME_FUNCTION(822058B8, camera_get_collision_bits);
H3_GAME_FUNCTION(82211E28, game_counts);
H3_GAME_FUNCTION(82211EA8, player_control_from_buttons);
H3_GAME_FUNCTION(82214700, player_controller_is_taken);
H3_GAME_FUNCTION(82215568, player_turn_view);
H3_GAME_FUNCTION(82324A88, unit_get_next_zoom_level);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(8250CCC8, object_marker_point_get);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // one director for each user, 352 bytes each: its first word is the list of its functions. And from +1412 on 12 bytes for each user:
    // how the view is chosen, 0 = out of the eyes
    // {+0 how many seconds a round takes, then for each user 968 bytes: .., +272 the place, +284 the room, .., +312 forward, +324 up,
    // .., +336 and +376 how wide the view is}

    // Places in the game's memory
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1, with 64 bits
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0, with 64 bits
    constexpr uint32_t kLowest = 0x82022024;  // -the largest number: -the largest number: -the largest number: the smallest number that there is
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.283185
    constexpr uint32_t kHalfTurn = 0x82024F00;  // 3.141593
    constexpr uint32_t kUsualTurnRate = 0x82029BC4;  // 130 degrees in a second
    constexpr uint32_t kWorldBegin = 0x82035D8C;  // -50000: nothing is farther away
    constexpr uint32_t kWorldEnd = 0x82035D90;  // 50000
    constexpr uint32_t kNoMovement = 0x8203AAC8;  // a movement that changes nothing, 52 bytes
    constexpr uint32_t kForward = 0x8203AACC;  // the usual direction forward: 1, 0, 0
    constexpr uint32_t kUp = 0x8203AAE4;  // the usual direction up: 0, 0, 1
    constexpr uint32_t kBeside = 0x8203DD40;  // 0.174: how far beside the camera another place is tried, as a part of the distance
    constexpr uint32_t kALittle = 0x82042914;  // 0.03
    constexpr uint32_t kFullTurnPrecise = 0x820587C0;  // the same with 64 bits
    constexpr uint32_t kTurnAndHalf = 0x82058C30;  // 9.424778
    constexpr uint32_t kUsualAngle = 0x82761454;  // how wide the view usually is, an angle
    constexpr uint32_t kGameGlobalsTag = 0x827CF604;  // the tag with settings of the game
    constexpr uint32_t kUsers = 0x831401E8;  // the users of this console, 2512 bytes each
    constexpr uint32_t kUserSettings = 0x831401F0;  // .. and their settings

    // What a player wants to do now, 76 bytes (see player_control_from_buttons)
    enum Wants : uint32_t
    {
        kForwardWanted = 0, kSideWanted = 4, kTrigger = 8, kTriggerLeft = 12, kTurnSide = 16, kTurnUp = 20, kBits = 24, kMoreBits = 28,
        kLastBits = 32,  // 2 bytes
        kTarget = 40,    // what is aimed at, 36 bytes: its first three words are -1 for nothing
        kWantsSize = 76, kTargetSize = 36
    };
    // Some of those bits
    enum : uint32_t { kCrouches = 1, kLowersWeapon = 0x4000 };                                                   // kBits
    // kMoreBits
    enum : uint32_t { kOtherWeapon = 1, kOtherGrenades = 2, kZoomPressed = 4, kZoomHeld = 8, kSecretOne = 0x100, kSecretTwo = 0x200 };
    enum : uint32_t { kSkipsScene = 0x1000, kClosesCover = 0x2000 };                                            // kLastBits

    // How a user controls the character, 236 bytes for each
    enum Control : uint32_t
    {
        kUnit = 16, kBitsNow = 20, kLastBitsNow = 24, kLookAngles = 28, kMovesNow = 36, kTriggersNow = 44,
        kWeaponsMark = 52,              // (2 bytes) another number here than in the character: the game itself has changed the weapon
        kWeapon = 54, kWeaponLeft = 55,  // (bytes) which weapons are wanted, 0 to 3, or -1
        kGrenades = 56,                 // (2 bytes) which kind
        kZoomLevel = 58,                // (2 bytes) -1 for not at all
        kPossibleAction = 60, kTargetNow = 72,
        kEditBits = 120,                // (2 bytes)
        kLevelsView = 124,              // (byte) 1: the view goes back to the middle by itself
        kLevelTime = 128,               // for how long the player has walked without looking up or down
        kIsNearTarget = 188, kZoomIsHeld = 212, kZoomBefore = 214, kZoomTicks = 216, kHidesWeapon = 221, kControlSize = 236
    };
    // Of a character: +602 and +603 (bytes) which weapon each hand holds, or -1, +604 and +606 (2 bytes each) see kWeaponsMark, +651
    // (byte) which grenades, +652 (bytes) how many of each kind
    enum : uint32_t { kInRightHand = 602, kInLeftHand = 603, kMark = 604, kWeaponsOfMark = 606, kGrenadeKind = 651, kGrenadeCounts = 652 };

    double AtLeastNothing(double number) { return number > 0 ? number : 0; }
    bool HoldsTwoWeapons(uint32_t data) { return Load8(data + kInRightHand) != 255 && Load8(data + kInLeftHand) != 255; }

    // Scripts can take the controls away and give them back slowly: how much still counts, 0 to 1
    void FadeControls(PPCContext& ctx, uint32_t wants)
    {
        constexpr uint32_t kIsFading = 1392, kShare = 1396, kShareAfter = 1400, kSecondsLeft = 1404;
        const uint32_t controls = TlsSlot(ctx, tls::kPlayerControlGlobals);
        if (Load8(controls + kIsFading) == 0)
            return;
        const double small = Real(kAlmostNothing), tick = Real(TlsSlot(ctx, kGameTime) + 8);
        if (tick > small)
        {
            const double left = Real(controls + kSecondsLeft);
            if (left > tick)
            {
                const double now = Real(controls + kShare);
                StoreFloat(controls + kShare, Single(Single(Real(controls + kShareAfter) - now) * Single(tick / left) + now));
                StoreFloat(controls + kSecondsLeft, Single(Real(controls + kSecondsLeft) - tick));
            }
            else
            {
                StoreFloat(controls + kShare, Real(controls + kShareAfter));
                StoreFloat(controls + kSecondsLeft, 0);
            }
        }
        // Everything counts again: that is the end of it
        if (std::fabs(Single(Real(controls + kShare) - 1)) < small && std::fabs(Single(Real(controls + kShareAfter) - 1)) < small)
            Store8(controls + kIsFading, 0);
        const double above = AtLeastNothing(Real(controls + kShare)), share = above < 1 ? above : 1;
        for (const uint32_t at : { kForwardWanted, kSideWanted, kTurnSide, kTurnUp })
            StoreFloat(wants + at, Single(share * Real(wants + at)));
        StoreFloat(controls + kShare, share);
        if (share < small)
        {
            StoreFloat(wants + kTrigger, 0);
            StoreFloat(wants + kTriggerLeft, 0);
            Store32(wants + kBits, 0);
            Store32(wants + kMoreBits, 0);
            Store16(wants + kLastBits, Load16(wants + kLastBits) & (kSkipsScene | kClosesCover));
        }
    }

    // A menu has the controller: the character does nothing, but goes on to crouch
    void WantNothing(uint32_t wants)
    {
        const uint32_t bits = Load32(wants + kBits), lastBits = Load16(wants + kLastBits);
        for (uint32_t at = 0; at < kWantsSize; at += 4)
            Store32(wants + at, 0);
        for (uint32_t at = 0; at < 12; at += 4)
            Store32(wants + kTarget + at, kNone);
        Store32(wants + kBits, bits & kCrouches);
        Store16(wants + kLastBits, lastBits & (kSkipsScene | kClosesCover));
    }

    // Which weapon and which grenades are wanted
    void ChooseWeapons(PPCContext& ctx, uint8_t* base, uint32_t control, uint32_t unit, uint32_t moreBits)
    {
        const uint32_t data = Data(ctx, unit);
        if (Load16(control + kWeaponsMark) != Load16(data + kMark))
        {
            Store16(control + kWeaponsMark, Load16(data + kMark));
            Store16(control + kWeapon, Load16(data + kWeaponsOfMark));  // for both hands
        }
        Store16(control + kEditBits, moreBits >> 6 & 3);

        // The button for the other weapon does something else while there is one in each hand
        const uint32_t changes = Load8(data + kInLeftHand) != 255 ? 0 : moreBits & kOtherWeapon;
        uint32_t weapon = Load8(control + kWeapon);
        if (weapon == 255)
            weapon = Load8(data + kInRightHand);
        if (changes != 0 || weapon == 255)
            Store8(control + kWeapon, Call(ctx, base, unit_choose_next_weapon, unit, kNone, Signed8(weapon), changes));
        // Some must be held in the hand, such as a flag
        const uint32_t must = Call(ctx, base, unit_find_weapon_that_must_be_readied, Load32(control + kUnit));
        if (int16_t(must) != -1 && Signed8(Load8(data + kInRightHand)) != Signed16(must))
        {
            Store8(control + kWeapon, must);
            Store8(control + kWeaponLeft, kNone);
        }
        if (Load8(control + kWeapon) == Load8(control + kWeaponLeft) && Load8(control + kWeapon) != 255)
            Store8(control + kWeaponLeft, kNone);

        // The grenades: another kind if that is wanted, or if there are none left of this one
        const auto HasNone = [&] {
            const uint32_t kind = Load16(control + kGrenades);
            return kind == 0xFFFF || Load8(Data(ctx, unit) + Signed16(kind) + kGrenadeCounts) == 0;
        };
        if (HasNone())
            Store16(control + kGrenades, Signed8(Load8(data + kGrenadeKind)));
        if ((moreBits & kOtherGrenades) != 0 ? !HoldsTwoWeapons(data) : HasNone())
            Store16(control + kGrenades, Call(ctx, base, unit_next_grenade_kind, unit, uint32_t(Load16(control + kGrenades)), 1u));
    }

    // The scope. Pressed for a short time it stays; held for longer it is only used as long as the button is held
    void UpdateZoom(PPCContext& ctx, uint8_t* base, uint32_t control, uint32_t user, uint32_t moreBits)
    {
        constexpr int32_t kLongPress = 15, kMostTicks = 127;
        const uint32_t unit = Load32(control + kUnit), scene = TlsSlot(ctx, tls::kCinematics);
        const bool isFilmScene = scene != 0 && Load8(scene + 5) != 0;
        const bool isOutOfEyes = Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412) == 0;
        if (isFilmScene || !isOutOfEyes || unit == kNone || !True(Call(ctx, base, unit_can_zoom, unit)))
        {
            Store16(control + kZoomLevel, kNone);
            Store8(control + kZoomIsHeld, 0);
            return;
        }
        if ((moreBits & kZoomPressed) != 0)
        {
            const uint32_t before = Load16(control + kZoomLevel), unitNow = Load32(control + kUnit);
            Store16(control + kZoomBefore, before);
            const uint32_t level = Call(ctx, base, unit_get_next_zoom_level, unitNow, before);
            Store16(control + kZoomLevel, level);
            if (int16_t(level) != -1)
            {
                Store8(control + kZoomIsHeld, 1);
                Store16(control + kZoomTicks, 0);
            }
            return;
        }
        const uint32_t wasHeld = Load8(control + kZoomIsHeld);
        if ((moreBits & kZoomHeld) == 0)
        {
            if (wasHeld != 0 && Short(control + kZoomTicks) > kLongPress)
                Store16(control + kZoomLevel, Load16(control + kZoomBefore));
            Store8(control + kZoomIsHeld, 0);
        }
        else if (wasHeld != 0 && Short(control + kZoomTicks) < kMostTicks)
            Store16(control + kZoomTicks, Load16(control + kZoomTicks) + 1);
    }

    // The player turns the view, unless the camera has a will of its own
    void TurnView(PPCContext& ctx, uint8_t* base, uint32_t user, uint32_t wants, double seconds)
    {
        constexpr uint32_t kMovesByItself = 16;  // in the director's list of functions
        const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * 352;
        if (True(CallMethod(ctx, base, director, kMovesByItself)))
            return;
        ctx.f1.f64 = Real(wants + kTurnSide);
        ctx.f2.f64 = Real(wants + kTurnUp);
        ctx.f3.f64 = seconds;
        Call(ctx, base, player_turn_view, user);
    }

    // Does this user want the view to go back to the middle while walking? That is one of the settings
    bool WantsLevelView(PPCContext& ctx, uint8_t* base, uint32_t controller)
    {
        constexpr uint32_t kUserSize = 2512, kIsGuest = 4, kLevels = 4;
        if (controller == kNone)
            return false;
        const uint32_t user = kUsers + controller * kUserSize;
        const bool isThere = True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & kIsGuest) != 0;
        return isThere && (Load32(kUserSettings + controller * kUserSize) & kLevels) != 0;
    }
}

// Changes the camera of a user by everything that moves it besides the player: the animation of the weapon in the hands, and whatever
// shakes it. Our hook (sound_slot_log.cpp) can write down the place before and after that.
//   In:  r3 user: which user, or kNone
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82202A50, observer_add_shaking, {
    const uint32_t user = ctx.r3.u32;
    constexpr uint32_t kViewsWithShaking = 3;  // the first three ways to see the game
    GuestFrame frame(ctx, base, 224);
    const uint32_t movement = frame.Address(96), own = frame.Address(32), forward = frame.Address(0), up = frame.Address(16);
    Call(ctx, base, memory_copy, movement, kNoMovement, 52u);
    if (user != kNone)
    {
        const uint32_t view = TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412, hands = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * 9264;
        // Out of the eyes: some animations of the hands move the camera, too
        constexpr uint32_t kMovesCamera = 0x10;
        if (Load32(view) == 0 && Load32(hands + 4516) != kNone && (Load32(hands + 48) & kMovesCamera) != 0)
            Call(ctx, base, matrix4x3_multiply, movement, hands + 4520, movement);
        if (!True(Call(ctx, base, game_time_paused)) && Load32(view) < kViewsWithShaking)
            Call(ctx, base, camera_apply_shaking, user, movement);
    }

    // The camera's own place and direction, and the movement after it
    const uint32_t camera = TlsSlot(ctx, tls::kObservers) + user * 968;
    Copy(forward, camera + 312, 12);
    Copy(up, camera + 324, 12);
    Call(ctx, base, matrix4x3_from_forward_and_up, own, forward, up);
    Copy(own + 40, camera + 272, 12);
    Call(ctx, base, matrix4x3_multiply, own, movement, own);
    Copy(forward, own + 4, 12);
    Copy(up, own + 28, 12);
    // Small mistakes add up. If the two directions aren't right any more: correct their length, or look straight ahead if that doesn't help
    if (!True(Call(ctx, base, vectors_are_perpendicular_units, forward, up)))
    {
        Call(ctx, base, vector3d_normalize_with_fallback, forward, kForward);
        Call(ctx, base, vector3d_normalize_with_fallback, up, kForward);
        if (!True(Call(ctx, base, vectors_are_perpendicular_units, forward, up)))
        {
            Copy(forward, kForward, 12);
            Copy(up, kUp, 12);
        }
    }
    Copy(camera + 312, forward, 12);
    Copy(camera + 272, own + 40, 12);
    Copy(camera + 324, up, 12);
    return ctx.r3.u32;
})

// Puts the camera of a user to its place: so far behind the point that it looks at. It stays inside of the world, and never exactly at
// the surface of water. Our hook (sound_slot_log.cpp) can write down where that is.
//   In:  r3 user: which user
//        r4 target: the point that it looks at
//        r6 direction: the direction in which it looks
//        f1 distance: how far away it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82204940, observer_set_place, {
    const uint32_t user = ctx.r3.u32, target = ctx.r4.u32, direction = ctx.r6.u32;
    const double distance = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t camera = TlsSlot(ctx, tls::kObservers) + user * 968, place = camera + 272;
    for (uint32_t at = 0; at < 12; at += 4)
    {
        // Back from the target, against the direction in which the camera looks, but not out of the world
        const double number = -Single(Real(direction + at) * distance - Real(target + at));
        const double above = number > Real(kWorldBegin) ? number : Real(kWorldBegin);
        StoreFloat(place + at, above < Real(kWorldEnd) ? above : Real(kWorldEnd));
    }
    // In which room of the level is it? The old one stays if it is outside
    const uint32_t room = frame.Address(0);
    Call(ctx, base, cluster_reference_from_point, room, place);
    if (Load8(room) != 255)
        Store32(camera + 284, Load32(room));
    // How near is the edge of the picture? The original asks that, but doesn't use the answer
    ctx.f1.f64 = Real(camera + 336);
    ctx.f2.f64 = Real(camera + 376);
    Call(ctx, base, frustum_corner_distance);

    // In water: how deep? At the surface half of the picture would be under water, so keep 3 cm away from it
    const uint32_t point = frame.Address(8), x = Load32(place), y = Load32(place + 4);
    Store32(point, x);
    Store32(point + 4, y);
    const double height = Single(Real(place + 8) - Real(kALittle));
    StoreFloat(point + 8, height);
    const uint32_t result = Call(ctx, base, point_get_depth_in_water, point);
    const double depth = ctx.f1.f64;
    if (depth == Real(kLowest))
        return result;
    // Too near to the surface: up if the camera is above it, else down
    const double little = Real(kALittle), surface = Single(depth + height), below = Single(surface - little);
    double change = 0;
    if (height > surface)
        change = Single(Single(surface + little) - height);
    else if (height > below)
        change = Single(below - height);
    // Only the height changes
    StoreFloat(point + 8, Single(change + height));
    Store32(place, x);
    Store32(place + 4, y);
    Store32(place + 8, Load32(point + 8));
    return result;
})

// Finds out how far a camera can be behind what it looks at. If a wall is in the way, it also looks past the edge of that wall to both
// sides, above and below: near an edge the camera should come nearer slowly, not all at once. Our hook (sound_slot_log.cpp) can write
// down the numbers. in r1+84 distanceAt how far away it wants to be; gets how far away it is
//   In:  r3 user: which user
//        r4 target: the point that it looks at
//        r5 direction: the direction in which it looks
//        r6 up: its direction up
//        r7 givesWay: a place that is moved away from walls as well, or 0
//        r9 ignored: an object that isn't in the way, or kNone
//        r10 ignoredToo: another one, or kNone
//        f1 room: how much room it needs
//        f3 seconds: how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82205078, observer_find_distance, {
    const uint32_t user = ctx.r3.u32, target = ctx.r4.u32, direction = ctx.r5.u32, up = ctx.r6.u32, givesWay = ctx.r7.u32, ignored = ctx.r9.u32;
    const uint32_t ignoredToo = ctx.r10.u32;
    const double room = ctx.f1.f64;
    const double seconds = ctx.f3.f64;
    constexpr uint32_t kHowFar = 4, kMaterial = 32;  // in the answer of a search (see collision_test_vector)
    const uint32_t distanceAt = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 544);
    const uint32_t shareAt = frame.Address(4), wayAndSides = frame.Address(32), cameraAt = frame.Address(16);
    StoreFloat(shareAt, 1);
    ctx.f1.f64 = Real(distanceAt);
    ctx.f2.f64 = room;
    Call(ctx, base, camera_keep_out_of_water_surface, target, direction, 0u);
    ctx.f2.f64 = seconds;
    Call(ctx, base, observer_avoid_walls, user, target, direction, 0u, distanceAt, wayAndSides, cameraAt);
    Call(ctx, base, player_line_distance, user, target, cameraAt, ignored, ignoredToo, shareAt);
    // How much of the way to the camera is free, 0 to 1
    const double free = Real(shareAt);

    // Two directions in which to look past an edge: up, and to the side (up and direction are at right angles to both)
    const double beside = Single(Real(distanceAt) * Real(kBeside));
    const double dx = Real(direction), dy = Real(direction + 4), dz = Real(direction + 8), ux = Real(up), uy = Real(up + 4),
        uz = Real(up + 8);
    const uint32_t sides = wayAndSides;
    StoreFloat(sides, Single(ux * beside));
    StoreFloat(sides + 4, Single(uy * beside));
    StoreFloat(sides + 8, Single(uz * beside));
    StoreFloat(sides + 12, Single(Single(uy * dz - Single(uz * dy)) * beside));
    StoreFloat(sides + 16, Single(Single(dx * uz - Single(ux * dz)) * beside));
    StoreFloat(sides + 20, Single(Single(ux * dy - Single(dx * uy)) * beside));
    const double cx = Real(cameraAt), cy = Real(cameraAt + 4), cz = Real(cameraAt + 8);

    // Looks from the target to a place beside the camera. Gives how much of that way is free, or nothing if all of it is
    const auto LookBeside = [&](uint32_t side, double howFar, uint32_t line, uint32_t answer) -> std::optional<double> {
        Store16(answer + kMaterial, kNone);
        const double x = Single(Real(side) * howFar + cx), y = Single(Real(side + 4) * howFar + cy),
            z = Single(Real(side + 8) * howFar + cz);
        Call(ctx, base, camera_get_collision_bits, user);
        const h3::native::Whole walls{ ctx.r3.u64 };  // what counts as a wall, 64 bits
        StoreFloat(line, Single(x - Real(target)));
        StoreFloat(line + 4, Single(y - Real(target + 4)));
        StoreFloat(line + 8, Single(z - Real(target + 8)));
        if (!True(Call(ctx, base, collision_test_vector, walls, 0u, target, line, ignored, ignoredToo, kNone, answer)))
            return std::nullopt;
        return Real(answer + kHowFar);
    };

    // In which of the four directions is the nearest wall?
    double nearest = free, howFarBeside = 1;
    uint32_t nearestSide = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t side = sides + (i & 1) * 12;
        const double howFar = (i & 2) != 0 ? 1 : -1;
        const auto found = LookBeside(side, howFar, frame.Address(56), frame.Address(96));
        if (found && *found < nearest)
        {
            nearest = *found;
            howFarBeside = howFar;
            nearestSide = side;
        }
    }

    double share = free;
    if (nearestSide != 0)
    {
        // Where is the edge of that wall? Halve the part in which it must be, ten times
        double wallFrom = howFarBeside, noWallTo = 0, atWall = nearest, atNoWall = free;
        for (int i = 0; i < 10; i++)
        {
            const double middle = Single(Single(wallFrom + noWallTo) * Real(kHalf));
            const auto found = LookBeside(nearestSide, middle, frame.Address(72), frame.Address(192));
            if (found && std::fabs(Single(*found - atWall)) < Real(kTenth))
            {
                wallFrom = middle;
                atWall = *found;
            }
            else
            {
                noWallTo = middle;
                atNoWall = found ? *found : 1;
            }
        }
        // The nearer the edge, the nearer the camera: a mixture of both distances. (Why the sign changes only here is not known: for the
        // directions with a minus the number can stay below 0)
        const double edge = atNoWall < atWall ? noWallTo : wallFrom;
        const bool changesSign = atNoWall < atWall ? noWallTo == 0 : wallFrom < 0;
        const double away = changesSign ? -edge : edge;
        share = Single(Single(1 - away) * nearest + Single(away * Real(shareAt)));
    }
    const double distance = Single(Real(distanceAt) * share);
    StoreFloat(distanceAt, distance);
    if (givesWay != 0)
    {
        ctx.f1.f64 = distance;
        ctx.f2.f64 = room;
        Call(ctx, base, point_keep_distance, target, direction, givesWay);
    }
    return ctx.r3.u32;
})

// Finishes the camera of a view: how high the view is, how much larger things look, and how the camera has to be turned so that what one
// aims at is behind the crosshair, which isn't in the middle of the screen. Our hook (crosshair.cpp) can put the crosshair into the
// middle: it changes +96 before that.
//   In:  r3 camera: {.., +40 forward, +52 up, +64 how wide the view is (an angle), .., +88 how wide the picture is, for a height of 1,
//          .., +96 how far above the middle the crosshair is, -1 to 1, +100 gets how far the turn is, on a wall at a distance of 1, +104
//          gets how high the view is (an angle), +108 gets how much wider than usual the view is}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82205690, camera_aim_through_crosshair, {
    const uint32_t camera = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t forward = camera + 40, up = camera + 52, before = frame.Address(0), axis = frame.Address(16), turn = frame.Address(32);
    // From the width of the view (an angle) to its height: half of it as a length, by the form of the picture, and back
    ctx.f1.f64 = Single(Real(camera + 64) * Real(kHalf));
    Call(ctx, base, game_tan);
    ctx.f1.f64 = Single(Single(ctx.f1.f64) / Real(camera + 88));
    ctx.f2.f64 = std::bit_cast<double>(Load64(kDoubleOne));
    Call(ctx, base, game_atan2);
    const double halfHeight = Single(ctx.f1.f64);
    StoreFloat(camera + 108, Single(Real(camera + 64) / Real(kUsualAngle)));
    const double height = Single(halfHeight * Real(kTwo));
    StoreFloat(camera + 104, height);
    // How far is it from the middle to the upper edge, on a wall at a distance of 1? A part of that is the crosshair above the middle
    ctx.f1.f64 = Single(height * Real(kHalf));
    Call(ctx, base, game_tan);
    const double edge = Single(ctx.f1.f64);
    // The crosshair is never to the side, but the original calculates that angle, too
    ctx.f1.f64 = std::bit_cast<double>(Load64(kDoubleZero));
    Call(ctx, base, atan_double);
    const double toSide = Single(ctx.f1.f64);
    ctx.f1.f64 = Single(Real(camera + 96) * edge);
    Call(ctx, base, atan_double);
    const double toTop = Single(ctx.f1.f64);

    // Turns the camera around an axis
    Copy(before, forward, 12);
    const auto Turn = [&](double angle, uint32_t around) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = ctx.f1.f64;
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = Single(cosine);
        Call(ctx, base, matrix3x3_from_axis_angle, turn, around);
        Call(ctx, base, matrix3x3_transform_vector, turn, forward, forward);
        return Call(ctx, base, matrix3x3_transform_vector, turn, up, up);
    };
    Turn(toSide, kUp);
    // To the top and bottom: around the axis from the left to the right, at right angles to both others
    const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8), ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
    StoreFloat(axis, Single(uz * fy - Single(uy * fz)));
    StoreFloat(axis + 4, Single(ux * fz - Single(fx * uz)));
    StoreFloat(axis + 8, Single(fx * uy - Single(ux * fy)));
    const uint32_t result = Turn(toTop, axis);

    // How far are the old and the new direction apart, on a wall at a distance of 1?
    const double bx = Real(before), by = Real(before + 4), bz = Real(before + 8), nx = Real(forward), ny = Real(forward + 4),
        nz = Real(forward + 8);
    const double alike = Single(nx * bx + Single(ny * by + Single(nz * bz)));
    const double longer = Single(1 / (alike > Real(kAlmostNothing) ? alike : Real(kAlmostNothing)));
    const double x = Single(Single(longer * bx) - nx), y = Single(Single(by * longer) - ny), z = Single(Single(bz * longer) - nz);
    StoreFloat(camera + 100, Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))));
    return result;
})

// How fast can somebody turn who shoots with this weapon? Heavy weapons make that slower, more and more while they fire. Our hook
// (mouse_look.cpp) notes the slowest one, so that the mouse is slower, too.
//   In:  r3 weapon: the object
//   Out: f1 = degrees in a second, 130 if the weapon doesn't say anything
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_DOUBLE(82098B50, weapon_get_turn_rate, {
    const uint32_t weapon = ctx.r3.u32;
    // For each barrel, in the object: +437 (byte) 1 while it fires, +464 how far it has got, 0 to 1. In the tag: +72 at first, +76 in the
    // end, +80 how that changes: 1 evenly
    constexpr uint32_t kStateSize = 52, kBarrelSize = 308;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data));
    // The last barrel that fires counts, or the first one if none does
    uint32_t barrel = Load32(definition + 1116) - 1;
    while (int32_t(barrel) >= 0 && Load8(data + 437 + barrel * kStateSize) != 1)
        barrel--;
    if (barrel == kNone)
        barrel = 0;
    const double usual = Real(kUsualTurnRate);
    if (int32_t(Load32(definition + 1116)) <= int32_t(barrel))
        return usual;
    const uint32_t values = Load32(definition + 1120) + barrel * kBarrelSize;
    const double power = Real(values + 80);
    ctx.f1.f64 = Real(data + 464 + barrel * kStateSize);
    ctx.f2.f64 = power == 0 ? 1 : power;
    Call(ctx, base, game_pow);
    const double share = Single(ctx.f1.f64), first = Real(values + 72), last = Real(values + 76);
    const double from = first == 0 ? usual : first, to = last == 0 ? usual : last;
    return Single(Single(to - from) * share + from);
})

// Lets an animation run faster or slower. Our hook (first_person_weapons.cpp) corrects the speed at one place for 60 ticks in a second.
//   In:  r3 channel: {the graph with the animations, or -1, .., +10 (2 bytes) which animation, or -1, .., +17 (byte) 1 while it is used,
//          .., +20 the speed}
//        f1 speed: 1 is the usual one; at least 0.0001
//   Out: r3 = r3 as it came
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8228EF98, animation_channel_set_speed, {
    const uint32_t channel = ctx.r3.u32;
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return ctx.r3.u32;
    StoreFloat(channel + 20, speed > Real(kAlmostNothing) ? speed : Real(kAlmostNothing));
    return ctx.r3.u32;
})

// Remembers how a weapon in the player's hands is held now, so that the next animation can begin from there smoothly. If that already
// goes on, and longer than this, nothing changes. Our hook (first_person_weapons.cpp) leaves this out when a weapon that comes up in
// this moment has no pose yet.
//   In:  r3 user: which user
//        r4 hand: 0 the right one, 1 the left one
//        f1 seconds: how long it takes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82474C60, first_person_begin_blending, {
    const uint32_t user = ctx.r3.u32, hand = ctx.r4.u32;
    const double seconds = ctx.f1.f64;
    // A hand {.., +92 its animations, .., +196 the way from one pose to the other: how far, +4 how long, +10 (2 bytes) bit 0 it goes back,
    // .., +1180 how many bones, .., 4540 bytes}. The bones: 32 bytes each, 64 of them for now and the same for before
    constexpr uint32_t kIsShown = 2, kHandSize = 4540, kBonesSize = 4096, kBefore = 2048, kBoneSize = 32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t hands = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * 9264;
    if ((Load32(hands) & kIsShown) == 0)
        return user;
    const uint32_t data = hands + hand * kHandSize, bones = TlsSlot(ctx, tls::kFirstPersonBones) + (user * 2 + hand) * kBonesSize,
        blend = data + 196;
    Call(ctx, base, memory_copy, bones + kBefore, bones, Load32(data + 1180) * kBoneSize);
    const uint32_t isAnimated = Call(ctx, base, animation_state_keyframes_enabled, data + 92);
    if (!True(isAnimated))
        return isAnimated;
    // How much of the present one is left?
    const double takes = Real(blend + 4);
    double left = 0;
    if (takes != 0)
        left = (Load16(blend + 10) & 1) != 0 ? Single(takes - Real(blend)) : Real(blend);
    if (seconds < left)
        return blend;
    ctx.f1.f64 = seconds;
    return Call(ctx, base, interpolator_start, blend, 1u);
})

// Gives where a point is that belongs to AI characters: a place in the level, or one that moves along with an object. Our hook
// (ai_combat.cpp) uses one of the calls to correct how long an AI character shoots at 60 ticks in a second.
//   In:  r3 point: {the place, +12 (2 bytes) to which moving thing it belongs, or -1}
//        r4 out: gets the place
//   Out: r3 = the same as r4
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820C51D0, ai_point_get_world_position, {
    const uint32_t point = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t system = Load16(point + 12);
    // A thing that moves along: ask it. If it doesn't exist any more, the place counts as one in the level
    if (system != 0xFFFF && True(Call(ctx, base, object_marker_point_get, system, point, out)))
        return out;
    Copy(out, point, 12);
    return out;
})

// Works out what a player wants to do in this tick, and what follows from that: which weapon and which grenades, the scope, where one
// looks, and what could be done at this place. The character does it later. Our hook (mouse_look.cpp) switches off that the view goes
// back to the middle by itself, which makes no sense with a mouse.
//   In:  r3 the player
//        r4 user: which user at this console
//        r5 the controller, or kNone
//        f1 seconds: how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(822147B0, player_control_update, {
    const uint32_t player = ctx.r3.u32, user = ctx.r4.u32, controller = ctx.r5.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t sticksAt = frame.Address(0), wants = frame.Address(16);
    const uint32_t lookSettings = Load32(Load32(kGameGlobalsTag) + 264);
    Store32(sticksAt, 0);
    // What do the buttons and sticks say? Nothing counts while something else has the controller
    Call(ctx, base, player_control_from_buttons, user, controller, 0u, 0u, sticksAt, wants);
    if (True(Call(ctx, base, player_controller_is_taken, user, controller, 0u, wants)))
        WantNothing(wants);
    else
        FadeControls(ctx, wants);
    uint32_t bits = Load32(wants + kBits);
    const uint32_t moreBits = Load32(wants + kMoreBits), control = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlSize,
        unit = Load32(control + kUnit);

    if (unit == kNone)
        TurnView(ctx, base, user, wants, seconds);
    else
    {
        ChooseWeapons(ctx, base, control, unit, moreBits);
        UpdateZoom(ctx, base, control, user, moreBits);
        TurnView(ctx, base, user, wants, seconds);

        // Somebody who walks for a while without looking up or down looks straight ahead again, by itself. Not in a vehicle
        if (Load32(Data(ctx, unit) + 16) != kNone)
            Store8(control + kLevelsView, 0);
        else if (WantsLevelView(ctx, base, controller) && std::fabs(Real(control + kMovesNow)) > Real(kHalf)
            && Real(wants + kTurnUp) < Real(kAlmostNothing) && Load8(control + kIsNearTarget) == 0)
        {
            const double ticks = ToReal(SignedShort(lookSettings + 110));
            const double longEnough = Single(Real(TlsSlot(ctx, kGameTime) + 8) * ticks);
            const double time = AtLeastNothing(Single(Real(control + kLevelTime) + seconds)),
                timeNow = time < longEnough ? time : longEnough;
            StoreFloat(control + kLevelTime, timeNow);
            Store8(control + kLevelsView, timeNow != longEnough ? 0 : 1);
        }
        else
        {
            StoreFloat(control + kLevelTime, 0);
            Store8(control + kLevelsView, 0);
        }

        // Two secrets, for whoever holds the right buttons for some seconds: hide the weapon, and show where the camera is
        if (True(Call(ctx, base, game_counts)))
        {
            constexpr uint32_t kSound = 5, kShowsPlace = 1416;
            if ((moreBits & kSecretOne) != 0)
            {
                Store8(control + kHidesWeapon, Load8(control + kHidesWeapon) == 0 ? 1 : 0);
                Call(ctx, base, menu_play_sound, kSound, kNone);
            }
            if ((moreBits & kSecretTwo) != 0)
            {
                const uint32_t shows = TlsSlot(ctx, tls::kPlayerControlGlobals) + kShowsPlace;
                Store8(shows, Load8(shows) == 0 ? 1 : 0);
                Store8(shows + 1, 0);
                Store8(shows + 2, Load8(shows));
                Call(ctx, base, menu_play_sound, kSound, kNone);
            }
            // Whoever strikes, shoots or throws a grenade needs the weapon again
            constexpr uint32_t kNeedsWeapon = 0x20 | 0x40 | 0x200 | 0x40000 | 0x80000 | 0x800000 | 0x1000000 | 0x10000000;
            if ((bits & kNeedsWeapon) != 0)
                Store8(control + kHidesWeapon, 0);
            if (Load8(control + kHidesWeapon) != 0)
                bits |= kLowersWeapon;
        }
    }

    // What is there to do at this place?
    if (!True(Call(ctx, base, player_is_forge_monitor, player, 0u, 0u)))
        Call(ctx, base, player_find_possible_action, player, control + kPossibleAction);
    // Keep what is wanted: the character does it later
    Copy(control + kTargetNow, wants + kTarget, kTargetSize);
    Copy(control + kTriggersNow, wants + kTrigger, 8);
    Store32(control + kBitsNow, bits);
    Copy(control + kMovesNow, wants + kForwardWanted, 8);
    Store16(control + kLastBitsNow, Load16(wants + kLastBits));

    // An animation has turned the character: go on looking where it aims now
    constexpr uint32_t kAimFollows = 1096;
    const uint32_t unitNow = Load32(control + kUnit);
    if (unitNow == kNone || (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unitNow) + 3))) & 1) == 0)
        return unitNow;
    const uint32_t data = Data(ctx, unitNow), aim = frame.Address(0), angles = control + kLookAngles;
    if ((Load16(data + kAimFollows) & 1) == 0)
        return unitNow;
    Copy(aim, data + 424, 12);
    Call(ctx, base, unit_turn_aim_with_animation, unitNow, aim);
    Call(ctx, base, vector3d_to_angles, angles, aim);
    // Around: 0 to a full turn. Up and down: half a turn less than nothing to half a turn
    const double fullTurn = std::bit_cast<double>(Load64(kFullTurnPrecise));
    ctx.f1.f64 = Single(Real(angles) + Real(kFullTurn));
    ctx.f2.f64 = fullTurn;
    Call(ctx, base, game_fmod);
    const double around = Single(ctx.f1.f64);
    ctx.f1.f64 = Single(Real(angles + 4) + Real(kTurnAndHalf));
    StoreFloat(angles, around);
    ctx.f2.f64 = fullTurn;
    Call(ctx, base, game_fmod);
    StoreFloat(angles + 4, Single(Single(ctx.f1.f64) - Real(kHalfTurn)));
    Store16(data + kAimFollows, Load16(data + kAimFollows) & ~1u);
    return ctx.r3.u32;
})
