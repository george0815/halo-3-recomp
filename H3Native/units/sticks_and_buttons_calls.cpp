// What a player's sticks and buttons mean: turning the view, moving, shooting, crouching, looking through a scope, changing weapons.
//
// It calls other functions of the game and changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82098B50, weapon_get_turn_rate);  // weapon_get_turn_limit: how fast one can turn with it, at most
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(82099200, weapon_get_movement_penalty);
H3_GAME_FUNCTION(820992B8, curve_get_value_both_sides);
H3_GAME_FUNCTION(820993F0, player_get_look_direction);
H3_GAME_FUNCTION(82099800, player_find_aim_target);
H3_GAME_FUNCTION(82099EE0, object_get_lightmap_probe);
H3_GAME_FUNCTION(8209A030, weapon_is_melee_only);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(8212BA38, unit_get_zoom_magnification);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(82211CF8, latched_value_get_real);
H3_GAME_FUNCTION(82214700, player_controller_is_taken);
H3_GAME_FUNCTION(82216068, player_input_note_for_scripts);
H3_GAME_FUNCTION(82216868, player_control_is_driving_flying_vehicle);
H3_GAME_FUNCTION(8223F8C0, cinematic_level_may_be_skipped);
H3_GAME_FUNCTION(82361B98, biped_flinch_overlay_is_over);
H3_GAME_FUNCTION(8258E090, memory_copy);  // copies bytes
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    // Slots of the thread's own storage

    // The sticks and buttons of each of the four controllers, 256 bytes each: 16 buttons of 12 bytes
    //   {+0 how many milliseconds it has been held, +2 (byte) how many ticks, +3 bit 0: its press was used up, +4 how far it is
    //   pulled, 0 to 1, +8 (byte) the action it is asked for, +9 (byte) the only action it still works for, or -1 for all}
    constexpr uint32_t kSticks = 0x829E7570, kSticksSize = 256, kButtonSize = 12;
    // and then
    constexpr uint32_t kButtonOfAction = 192;               // (bytes) for each action which button does it. The player can choose that
    constexpr uint32_t kMoveForward = 228, kMoveSide = 232;  // the stick for moving, -1 to 1
    constexpr uint32_t kLookSide = 236, kLookUp = 240, kLookUpFlying = 244;  // the stick for looking. In the air up may mean down
    constexpr uint32_t kThirdStick = 248;                   // goes to the character as it is
    constexpr uint32_t kIsMovement = 252;                   // (byte) 1 = the look values are how far to turn, not where the stick is

    // The actions, as numbers. The bits that they switch on have the names that the game's scripts give them
    enum Action : uint32_t
    {
        kJump = 0, kChangeGrenades = 1, kChangeWeapon = 2, kUse = 3, kUseLeft = 4, kMelee = 5, kAction6 = 6, kThrowGrenade = 7,
        kFire = 8, kFireLeft = 9, kSeatAction10 = 10, kCrouch = 13, kZoom = 14, kAction15 = 15, kAction16 = 16, kLight = 17,
        kAccept = 18, kCancel = 19, kSecretUp = 20, kSecretDown = 21, kAction24 = 24, kAction25 = 25, kSkipCutscene = 27,
    };

    // The settings of the four users {.., +0 bits, .., +20 which trigger belongs to which hand}
    constexpr uint32_t kUserSettings = 0x831401F0, kUserSettingsSize = 2512, kTriggersAreSwapped = 20;
    constexpr uint32_t kTogglesCrouch = 8;  // bit: press once to crouch and once more to stand up
    // How fast the view of each controller turns {to the side, up}, degrees in a second
    constexpr uint32_t kTurnRates = 0x829E74A0, kTurnRatesSize = 52;

    constexpr uint32_t kGameGlobalsTag = 0x827CF604;
    constexpr uint32_t kDegree = 0x82024FD4, kTwo = 0x820242D8, kMinusOne = 0x82032938, kQuarter = 0x82033BC0;
    constexpr uint32_t kPi = 0x82024F00, kMinusPi = 0x82000C20, kHalfPi = 0x82000A90, kMinusHalfPi = 0x82000A18;

    // What a player wants to do now, 76 bytes
    enum Wants : uint32_t
    {
        kForward = 0, kSide = 4,          // move
        kTrigger = 8, kTriggerLeft = 12,  // how far they are pulled
        kTurnSide = 16, kTurnUp = 20,     // how far to turn the view, in radians
        kBits = 24, kMoreBits = 28, kLastBits = 32,  // the last ones are 2 bytes
        kThird = 36,
        kTarget = 40,  // what is aimed at {its player, +4 the object, +8 which part, .., 36 bytes}
    };
    constexpr uint32_t kWantsSize = 76, kTargetSize = 36;

    // How a user controls the character, 236 bytes for each {from +16 on: see below}
    enum Control : uint32_t
    {
        kUnit = 16,                      // the character
        kLookAngles = 28,                // where one looks
        kZoomLevel = 58,                 // (2 bytes) how far the scope zooms, -1 for not at all
        kTurnsWhatIsHeld = 108, kTurnsSide = 112, kTurnsUp = 116,  // Forge: the stick turns the thing that one holds
        kMoverPlace = 132, kMover = 184,  // where the thing was that one stands on, and which
        kIsNearTarget = 188,
        kPeggedSide = 192, kPeggedUp = 196,  // how long the stick has been pushed all the way, in seconds
        kIsCrouching = 208, kCrouchTicks = 210,
        kChangeWasPressed = 218, kChangeIsUsed = 219, kGrenadesWasPressed = 220,
    };
    constexpr uint32_t kControlSize = 236;

    // Keeps a number between two others. A number that isn't one (NaN) becomes the lower one, as in the original
    double Clamp(double value, double low, double high)
    {
        if (!(value > low))
            return low;
        return value < high ? value : high;
    }

    // Switches a bit on or off
    void SetBit(uint32_t at, uint32_t bit, bool on) { Store32(at, on ? Load32(at) | bit : Load32(at) & ~bit); }
    void SetBit16(uint32_t at, uint32_t bit, bool on) { Store16(at, on ? Load16(at) | bit : Load16(at) & ~bit); }

    // The outermost object that something is attached to: the vehicle in which somebody sits, or the thing itself
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        for (uint32_t parent; (parent = Load32(Data(ctx, object) + 16)) != kNone;)
            object = parent;
        return object;
    }

    // Is it a character with legs? (Object type 0)
    bool IsBiped(const PPCContext& ctx, uint32_t object) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1) != 0; }

    // The weapon in one of a character's two hands (0 or 1), or NONE
    //   data {.., +602 (bytes) which of the four weapons each hand holds, or -1, .., +608 the four weapons}
    uint32_t WeaponInHand(uint32_t data, uint32_t hand)
    {
        const int32_t which = Byte(data + 602 + hand);
        return which == -1 ? kNone : Load32(data + 608 + uint32_t(which) * 4);
    }
    // Does it hold two weapons?
    bool HasTwoWeapons(uint32_t data) { return Load8(data + 602) != 0xFF && Load8(data + 603) != 0xFF; }

    // The buttons of one controller, asked by action
    struct Buttons
    {
        uint32_t at;

        // The button that does this action. It notes what it is asked for
        uint32_t For(uint32_t action) const
        {
            const uint32_t which = at + kButtonOfAction + action;
            Store8(at + Load8(which) * kButtonSize + 8, action);
            return at + Load8(which) * kButtonSize;
        }
        // A button that has two meanings can be kept for one of them until it is let go
        static bool IsFree(uint32_t button) { return Byte(button + 9) == -1 || Byte(button + 9) == Byte(button + 8); }
        static bool Counts(uint32_t button) { return (Load8(button + 3) & 1) == 0 && IsFree(button); }

        // For how many ticks is it held? 1 = it has just been pressed, 0 = it isn't pressed, or another action has it
        uint32_t Ticks(uint32_t action) const
        {
            const uint32_t button = For(action);
            return Counts(button) ? Load8(button + 2) : 0;
        }
        bool IsHeld(uint32_t action) const { return Ticks(action) != 0; }
        // For how many milliseconds
        int32_t Milliseconds(uint32_t action) const
        {
            const uint32_t button = For(action);
            return Counts(button) ? int32_t(Load16(button)) : 0;
        }
        // How far it is pulled
        double Pull(uint32_t action) const
        {
            const uint32_t button = For(action);
            return Counts(button) ? Real(button + 4) : Real(kZero);
        }

        // Keeps the button for this action until it is let go
        static void Keep(uint32_t button)
        {
            if (IsFree(button))
                Store8(button + 9, Load8(button + 8));
        }
        // Lets it work for all actions again. The press that is going on is over
        static void LetGo(uint32_t button)
        {
            if (!IsFree(button) || Byte(button + 9) == -1)
                return;
            const uint32_t bits = Load8(button + 3);
            Store8(button + 9, 0xFF);
            Store8(button + 3, bits | 1);
        }
    };

    // How far to turn in a second {to the side, up}
    struct Turn
    {
        double side, up;
    };

    // How fast the view can turn at most, in radians in a second. It depends on the seat, on how fast the vehicle drives, and on the weapons
    //   rates: the player's own {to the side, up}, in degrees
    Turn GetTurnRates(PPCContext& ctx, uint8_t* base, uint32_t unit, double ownSide, double ownUp)
    {
        const double degree = Real(kDegree), zero = Real(kZero);
        Turn rates{ Single(ownSide * degree), Single(ownUp * degree) };
        if (unit == kNone)
            return rates;
        const uint32_t data = Data(ctx, unit), vehicle = Load32(data + 16);
        const int32_t seatIndex = vehicle != kNone ? Short(data + 582) : -1;
        if (seatIndex != -1)
        {
            // The seat, from the vehicle's tag {.., +72 and +76 how fast one turns to the side when it stands and when it drives fast, +80 and
            // +84 the same for up, .., +92 what counts as standing, +96 what as fast, +100 the form of the curve between}
            const uint32_t driven = Data(ctx, vehicle);
            const uint32_t seat = Load32(TagData(Load32(driven)) + 676) + uint32_t(seatIndex) * 228;
            const double slow = Real(seat + 92), range = Single(Real(seat + 96) - slow);
            double share = zero;
            if (range > zero)
            {
                const double x = Real(driven + 120), y = Real(driven + 124), z = Real(driven + 128);
                const double speed = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
                share = ClampToUnit(Single(Single(speed - slow) / range));
            }
            if (const double power = Real(seat + 100); power != zero)
            {
                ctx.f1.f64 = share;
                ctx.f2.f64 = power;
                Call(ctx, base, game_pow);
                share = Single(ctx.f1.f64);
            }
            // A seat without numbers of its own leaves the player's
            auto FromSeat = [&](uint32_t bounds, double own) {
                const double low = Real(bounds), high = Real(bounds + 4);
                return low > zero || high > zero ? Single(Single(Single(high - low) * share + low) * degree) : own;
            };
            rates = { FromSeat(seat + 72, rates.side), FromSeat(seat + 80, rates.up) };
        }
        // Heavy weapons turn more slowly: up at most as fast as they allow, to the side twice as fast
        double limit = rates.up;
        for (uint32_t hand = 0; hand < 2; ++hand)
            if (const uint32_t weapon = WeaponInHand(Data(ctx, unit), hand); weapon != kNone)
            {
                Call(ctx, base, weapon_get_turn_rate, weapon);
                if (const double mostHere = ctx.f1.f64; limit > mostHere)
                    limit = mostHere;
            }
        if (rates.up > limit)
            rates.up = limit;
        if (const double toSide = Single(limit * Real(kTwo)); rates.side > toSide)
            rates.side = toSide;
        return rates;
    }

    // What a stick says about turning.
    //   settings: how looking works, from the game's globals {.., +72 from where on a stick counts as pushed all the way, +76 how long it takes
    //             until the view turns faster then, +80 how much faster, for the side; +84 and +88 the same for up, .., +116 how many points the
    //             curve has, +120 the points}
    Turn GetStickTurn(PPCContext& ctx, uint8_t* base, uint32_t settings, uint32_t control, double side, double up, Turn rates, double seconds)
    {
        const double zero = Real(kZero), one = Real(kOne);
        // The stick moves in a circle: pushed all the way into a corner, neither direction reaches 1. Stretch that circle to a square
        constexpr uint32_t kSmall = 0x82022DBC;  // 0.1
        const double howUp = std::fabs(up), howSide = std::fabs(side), small = Real(kSmall);
        double stretch = one;
        if (howUp > small && howSide > small)
        {
            // The two are added in a different order, which can change the last digit
            if (howUp > howSide)
            {
                const double part = Single(howSide / howUp);
                stretch = Single(std::sqrt(Single(part * part + Single(one * one))));
            }
            else
            {
                const double part = Single(howUp / howSide);
                stretch = Single(std::sqrt(Single(one * one + Single(part * part))));
            }
        }
        const double low = Real(kMinusOne);
        const double stickSide = Clamp(Single(side * stretch), low, one), stickUp = Clamp(Single(stretch * up), low, one);
        // A curve makes small movements of the stick smaller, so that one can aim well
        const uint32_t count = Load32(settings + 116), points = Load32(settings + 120);
        auto OnCurve = [&](double stick) {
            ctx.f1.f64 = stick;
            Call(ctx, base, curve_get_value_both_sides, Signed16(count), points);
            return ctx.f1.f64;
        };
        const double partSide = OnCurve(stickSide), partUp = OnCurve(stickUp);
        // A stick that is pushed all the way for a while turns the view faster and faster
        auto Accelerate = [&](double stick, double part, double rate, uint32_t heldAt, uint32_t timeAt) {
            const double turn = Single(part * rate);
            if (std::fabs(stick) < Real(settings + 72))
            {
                StoreFloat(heldAt, zero);
                return turn;
            }
            const double held = Real(heldAt), share = ClampToUnit(Single(held / Real(settings + timeAt)));
            const double faster = Real(settings + timeAt + 4);
            StoreFloat(heldAt, Single(held + seconds));
            return Single(Single(Single(faster - one) * share + one) * turn);
        };
        Turn turn{};
        turn.side = Accelerate(stickSide, partSide, rates.side, control + kPeggedSide, 76);
        turn.up = Accelerate(stickUp, partUp, rates.up, control + kPeggedUp, 84);
        return turn;
    }

    // Nothing is aimed at
    void ClearTarget(uint32_t target)
    {
        for (uint32_t i = 0; i < kTargetSize; i += 4)
            Store32(target + i, 0);
        Store32(target + 4, kNone);
        Store32(target + 8, kNone);
        Store32(target, kNone);
    }

    // Somebody stands on a thing that turns, such as a lift or a large vehicle: their view turns along with it
    void TurnWithMover(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t control, uint32_t wants)
    {
        constexpr uint32_t kMoverSize = 304, kPlaceSize = 52;
        GuestFrame frame(ctx, base, 208);
        const uint32_t now = frame.Address(0), before = frame.Address(64), change = frame.Address(128);
        // Angles before and after
        const uint32_t second = frame.Address(180), first = frame.Address(188);
        const uint32_t forward = Data(ctx, unit) + 96, outermost = Outermost(ctx, unit);
        const uint32_t mover = Call(ctx, base, object_get_lightmap_probe, outermost);
        // Where is that thing now? {.., +160 its place, .., +265 whether that is known}
        bool isKnown = false;
        if (mover != kNone)
            if (const uint32_t index = Call(ctx, base, object_group_index_get, outermost); index != kNone)
                if (const uint32_t entry = TlsSlot(ctx, tls::kEarlyMovers) + index * kMoverSize; Load8(entry + 265) != 0)
                {
                    Call(ctx, base, memory_copy, now, entry + 160, kPlaceSize);
                    isKnown = true;
                }
        if (!isKnown)
        {
            Store32(control + kMover, kNone);
            return;
        }
        // The same thing as last time: what it did since then to a direction, it also does to the view
        if (mover == Load32(control + kMover))
        {
            Call(ctx, base, matrix4x3_inverse, control + kMoverPlace, before);
            Call(ctx, base, matrix4x3_multiply, now, before, change);
            Call(ctx, base, matrix4x3_transform_vector, change, forward, first);
            Call(ctx, base, vector3d_to_angles, second, first);
            Call(ctx, base, vector3d_to_angles, first, forward);
            const double upBefore = Real(first + 4), upNow = Real(second + 4), up = Real(wants + kTurnUp);
            StoreFloat(wants + kTurnSide, Single(Single(Real(second) - Real(first)) + Real(wants + kTurnSide)));
            StoreFloat(wants + kTurnUp, Single(Single(upNow - upBefore) + up));
        }
        Call(ctx, base, memory_copy, control + kMoverPlace, now, kPlaceSize);
        Store32(control + kMover, mover);
    }

    // Does a character play the animation 148? One can't crouch then. (name unconfirmed)
    //   data {.., +336 (2 bytes) where its animations are; there +128 (2 bytes) bits, 0x40: the name at +144 counts}
    bool IsPlaying148(uint32_t data)
    {
        const uint32_t animation = data + uint32_t(Short(data + 336));
        return (Load16(animation + 128) >> 6 & 1) != 0 && Load32(animation + 144) == 148;
    }
}

// Works out what a player wants to do, from the sticks and buttons: how far to turn the view (with the help for aiming), where to go, which
// triggers are pulled, and one bit for each other action.
//   In:  r3 user, or NONE; r4 which controller; f1 how many seconds have passed since the last time, f2 how much of what a target moved counts for
//        that time; r7 where to put the address of the controller's sticks and buttons; r8 where to put what the player wants, 76 bytes
//   Out: r3 is a leftover, which nobody uses
// H3Recomp/hooks/mouse_look.cpp adds the mouse's movement behind it.
H3_REPLACE_BEHIND_HOOK_INT(82211EA8, player_control_from_buttons, {
    const uint32_t user = ctx.r3.u32, controller = ctx.r4.u32, sticksOut = ctx.r7.u32, wants = ctx.r8.u32;
    const double seconds = ctx.f1.f64, ofTargetsMovement = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 264);  // how looking works (see GetStickTurn)
    const uint32_t player = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 1) * 4) : kNone;

    // Begin with nothing
    Call(ctx, base, memory_fill, wants, 0u, kWantsSize);
    ClearTarget(wants + kTarget);
    if (controller > 3)
        return wants;
    const uint32_t sticks = kSticks + controller * kSticksSize;
    Store32(sticksOut, sticks);
    const Buttons buttons{ sticks };
    const uint32_t ownSettings = kUserSettings + controller * kUserSettingsSize;
    const bool togglesCrouch = (Load32(ownSettings) & kTogglesCrouch) != 0;
    const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlSize;
    const double zero = Real(kZero), one = Real(kOne);

    // In Forge the stick can turn the thing that one holds
    const bool turnsWhatIsHeld = player != kNone && Load8(TlsElement(ctx, kPlayers, player, 880) + 764) != 0;
    Store8(control + kTurnsWhatIsHeld, turnsWhatIsHeld);
    if (turnsWhatIsHeld)
    {
        StoreFloat(control + kTurnsSide, Real(sticks + kLookSide));
        StoreFloat(control + kTurnsUp, Real(sticks + kLookUp));
    }
    SetBit(wants + kMoreBits, 0x40, buttons.IsHeld(kAction24));
    SetBit(wants + kMoreBits, 0x80, buttons.IsHeld(kAction25));

    const uint32_t ownRates = kTurnRates + controller * kTurnRatesSize;
    uint32_t unit = Load32(control + kUnit);
    const Turn rates = GetTurnRates(ctx, base, unit, Real(ownRates), Real(ownRates + 4));

    // Move. Some weapons make their owner slower
    StoreFloat(wants + kForward, Real(sticks + kMoveForward));
    StoreFloat(wants + kSide, Real(sticks + kMoveSide));
    unit = Load32(control + kUnit);  // (the original reads it again here)
    if (unit != kNone)
        if (const uint32_t weapon = WeaponInHand(Data(ctx, unit), 0); weapon != kNone)
            for (const uint32_t direction : { kForward, kSide })
            {
                Call(ctx, base, weapon_get_movement_penalty, weapon, direction == kForward ? 1u : 0u,
                    Short(control + kZoomLevel) != -1 ? 1u : 0u);
                const double slower = ctx.f1.f64;
                StoreFloat(wants + direction, Single(Single(one - slower) * Real(wants + direction)));
            }

    // Turn the view, unless a script forbids that (bit 0) or the game stands still
    if ((Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 12) & 1) == 0 && !True(Call(ctx, base, game_time_paused)))
    {
        const bool isFlying = True(Call(ctx, base, player_control_is_driving_flying_vehicle, user));
        const double side = Real(sticks + kLookSide), up = Real(sticks + (isFlying ? kLookUpFlying : kLookUp));
        Turn turn{};
        if (Load8(sticks + kIsMovement) != 0)
        {
            // These are movements already. Vehicles and weapons that turn slowly make them smaller: compare with the usual 120 and 60 degrees
            constexpr uint32_t kUsualSide = 0x82058B78, kUsualUp = 0x820009E4;  // 1 through these angles
            const double perSecond = seconds > zero ? Single(one / seconds) : zero;
            const double upNow = seconds > zero ? Single(perSecond * up) : zero, sideNow = seconds > zero ? Single(side * perSecond) : zero;
            turn.up = Single(Single(upNow * rates.up) * Real(kUsualUp));
            turn.side = Single(Single(sideNow * rates.side) * Real(kUsualSide));
        }
        else
            turn = GetStickTurn(ctx, base, settings, control, side, up, rates, seconds);

        unit = Load32(control + kUnit);  // (the original reads it again here)
        if (unit != kNone)
        {
            // Through a scope everything is larger, so turn less
            if (const uint32_t level = Load16(control + kZoomLevel); level != 0xFFFF)
            {
                Call(ctx, base, unit_get_zoom_magnification, unit, level);
                const double smaller = Single(one / ctx.f1.f64);
                turn = { Single(smaller * turn.side), Single(smaller * turn.up) };
            }
            // Some damage makes one slow for a while (unit +912, 0 to 1)
            const double most = Real(Load32(Load32(kGameGlobalsTag) + 348) + 56);
            const double less = -Single(Real(Data(ctx, unit) + 912) * most - one);
            turn = { Single(less * turn.side), Single(less * turn.up) };
        }

        // What is near the middle of the view? In games against others the place on the target is wanted, too
        constexpr uint32_t kIsMultiplayer = 2, kForStriking = 1, kWithPlace = 2;
        const uint32_t help = frame.Address(16);  // {how fast the target moves to the side, up, +8 how much to help}
        const uint32_t direction = frame.Address(32), target = wants + kTarget;
        const uint32_t how = Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer ? kWithPlace : 0;
        Call(ctx, base, player_get_look_direction, player, control + kLookAngles, direction);
        Call(ctx, base, player_find_aim_target, user, how, direction, uint32_t(Load16(control + kZoomLevel)), help, target);
        if (Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer && Load32(target + 4) == kNone)
        {
            // Nothing to shoot at: is there somebody to strike? That one doesn't slow the stick down
            const uint32_t helpToo = frame.Address(104), other = frame.Address(48);
            ClearTarget(target);
            Call(ctx, base, player_find_aim_target, user, how | kForStriking, direction, uint32_t(Load16(control + kZoomLevel)), helpToo,
                other);
            if (Load32(other + 4) != kNone)
                for (const uint32_t part : { 4u, 8u, 32u, 20u, 24u, 28u })
                    Store32(target + part, Load32(other + part));
        }

        // Near a target the stick turns more slowly, and the view follows the target a little. Only while the player does something
        const double strength = Real(help + 8);
        const bool isNear = strength > zero;
        Store8(control + kIsNearTarget, isNear);
        if (isNear && seconds > zero)
        {
            const double small = Real(kAlmostNothing);
            if (std::fabs(turn.side) > small || std::fabs(turn.up) > small || std::fabs(Real(wants + kForward)) > small ||
                std::fabs(Real(wants + kSide)) > small)
            {
                const double friction = ClampToUnit(Real(settings)), adhesion = ClampToUnit(Real(settings + 4));
                const double perSecond = Single(ofTargetsMovement / seconds);
                const double followSide = Clamp(Single(Real(help) * perSecond), Real(kMinusPi), Real(kPi));
                const double followUp = Clamp(Single(Real(help + 4) * perSecond), Real(kMinusHalfPi), Real(kHalfPi));
                const double follows = Single(adhesion * strength), slower = -Single(friction * strength - one);
                turn.up = Single(followUp * follows + Single(slower * turn.up));
                turn.side = Single(followSide * follows + Single(slower * turn.side));
            }
        }
        StoreFloat(wants + kTurnSide, Single(turn.side * seconds));
        StoreFloat(wants + kTurnUp, Single(turn.up * seconds));
        StoreFloat(wants + kThird, Real(sticks + kThirdStick));

        unit = Load32(control + kUnit);  // (the original reads it again here)
        if (unit != kNone && IsBiped(ctx, unit))
            TurnWithMover(ctx, base, unit, control, wants);
    }
    else
        for (const uint32_t none : { kTurnSide, kTurnUp, kThird })
            StoreFloat(wants + none, zero);

    // Crouch. Not while a menu has the controller
    const bool isTaken = True(Call(ctx, base, player_controller_is_taken, user, controller, 0u, 0u));
    unit = Load32(control + kUnit);  // (the original reads it again here)
    const uint32_t data = unit != kNone ? Data(ctx, unit) : 0;
    const bool isInAir = unit != kNone && IsBiped(ctx, unit) && True(Call(ctx, base, unit_state_ask_at_28, unit));
    // With some weapons one can't crouch (their tag's bits, +428)
    constexpr uint32_t kForbidsCrouching = 1u << 18;
    const uint32_t firstWeapon = unit != kNone ? WeaponInHand(data, 0) : kNone;
    const bool canCrouch = firstWeapon == kNone || (Load32(TagData(Load32(Data(ctx, firstWeapon))) + 428) & kForbidsCrouching) == 0;
    const uint32_t isCrouching = control + kIsCrouching;
    if (!isTaken && !canCrouch)
        Store8(isCrouching, 0);
    else if (!isTaken)
    {
        // Somebody who runs doesn't begin to crouch by accident
        auto MovesSlowly = [&] {
            const double forward = Real(wants + kForward), side = Real(wants + kSide);
            return Single(side * side + Single(forward * forward)) < Real(kQuarter);
        };
        const uint32_t ticks = buttons.Ticks(kCrouch);
        if (togglesCrouch && !isInAir)
        {
            // Each press changes it. But a button that was held for longer ends it when it is let go
            constexpr int32_t kLong = 15;
            if (ticks == 1 && Load8(isCrouching) != 0)
                Store8(isCrouching, 0);
            else if (ticks == 1 && MovesSlowly())
                Store8(isCrouching, 1);
            if (ticks == 0 && Short(control + kCrouchTicks) >= kLong)
                Store8(isCrouching, 0);
            Store16(control + kCrouchTicks, ticks != 0 ? Load16(control + kCrouchTicks) + 1u : 0u);
        }
        else
        {
            // As long as the button is held. In the air it means "down"
            if (ticks == 1 && (isInAir || MovesSlowly()))
                Store8(isCrouching, 1);
            if (ticks == 0)
                Store8(isCrouching, 0);
        }
    }
    SetBit(wants + kBits, 1, Load8(isCrouching) != 0);

    // The scope
    bool usesScope = buttons.Ticks(kZoom) == 1;
    if (usesScope && Load16(control + kZoomLevel) == 0xFFFF)
    {
        // Which weapon? In a seat with bit 3 it is the vehicle's
        uint32_t weapon = firstWeapon;
        if (unit != kNone)
            if (const uint32_t vehicle = Load32(data + 16); vehicle != kNone && Short(data + 582) != -1)
            {
                const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
                if ((Load32(seats + uint32_t(Short(data + 582)) * 228) >> 3 & 1) != 0)
                    weapon = WeaponInHand(Data(ctx, vehicle), 0);
            }
        // Not while a trigger is pulled (the first two buttons)
        constexpr uint32_t kPulled = 0x82000A40;  // 127
        for (uint32_t trigger = 0; trigger < 2 && usesScope; ++trigger)
        {
            Call(ctx, base, latched_value_get_real, sticks + trigger * kButtonSize);
            usesScope = !(ctx.f1.f64 > Real(kPulled));
        }
        // A weapon without a scope: then it is easy to press the stick by accident while one turns
        if (weapon != kNone && int16_t(Call(ctx, base, weapon_get_next_zoom_level, weapon, kNone)) == -1)
        {
            constexpr uint32_t kUsualLimit = 0x82022510;  // 0.8
            double limit = Real(settings + 132);
            if (limit == zero)
                limit = Real(kUsualLimit);
            const double side = Real(sticks + kLookSide), up = Real(sticks + kLookUp);
            if (Single(up * up + Single(side * side)) > Single(limit * limit))
                usesScope = false;
        }
    }
    SetBit(wants + kMoreBits, 4, usesScope);
    SetBit(wants + kMoreBits, 8, buttons.IsHeld(kZoom));

    // The triggers. With a weapon in each hand the player chooses which trigger belongs to which hand
    const bool hasTwoWeapons = unit != kNone && HasTwoWeapons(data);
    const bool isSwapped = hasTwoWeapons && Load32(ownSettings + kTriggersAreSwapped) == 1;
    const uint32_t trigger = isSwapped ? kFireLeft : kFire, triggerLeft = isSwapped ? kFire : kFireLeft;
    StoreFloat(wants + kTrigger, buttons.Pull(trigger));
    StoreFloat(wants + kTriggerLeft, buttons.Pull(triggerLeft));
    // With two weapons the left trigger only fires. Else it can do something else (Forge's flying helper always has only one)
    if (hasTwoWeapons && (player == kNone || !True(Call(ctx, base, player_is_forge_monitor, player, 0u, 0u))))
        buttons.Keep(buttons.For(kFireLeft));
    else
        buttons.LetGo(buttons.For(kFireLeft));

    // Not in a film
    if (!True(Call(ctx, base, game_is_playback)))
    {
        // Skip a cutscene. The button belongs to that while the cutscene runs
        if (const uint32_t button = buttons.For(kSkipCutscene); buttons.IsFree(button))
        {
            const bool isCutscene = TlsSlot(ctx, tls::kCinematics) != 0 && Load8(TlsSlot(ctx, tls::kCinematics) + 5) != 0;
            if (!isCutscene || !buttons.IsHeld(kSkipCutscene))
                buttons.LetGo(button);
            else if (True(Call(ctx, base, cinematic_level_may_be_skipped)))
            {
                SetBit16(wants + kLastBits, 0x1000, true);
                Store8(button + 9, Load8(button + 8));
            }
        }
        // Close what covers the screen
        if (Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) != 0 && buttons.IsHeld(kCancel))
        {
            const uint32_t button = buttons.For(kCancel);
            Store8(button + 3, Load8(button + 3) | 1u);  // this press is used up
            SetBit16(wants + kLastBits, 0x2000, true);
        }
    }

    // One bit for each action whose button is held
    const bool sits = unit != kNone && Load16(data + 582) != 0xFFFF && Load32(data + 16) != kNone;
    auto Note = [&](uint32_t action, uint32_t bits, uint32_t at = kBits) { SetBit(wants + at, bits, buttons.IsHeld(action)); };
    Note(trigger, 0x40000);
    Note(triggerLeft, 0x800000 | 0x80000);
    Note(kFireLeft, 0x800);
    SetBit(wants + kBits, 0x4000, sits && buttons.IsHeld(kFireLeft));
    SetBit(wants + kBits, 0x80000000, sits && buttons.IsHeld(kSeatAction10));
    Note(kThrowGrenade, 0x10000000);
    Note(kAction15, 0x80);
    Note(kAction16, 0x100);
    Note(kLight, 4 | 0x400000 | 0x8000000);
    Note(kJump, 2);
    Note(kAction6, 0x10);
    Note(kMelee, 0x20);
    Note(kFire, 0x40);
    Note(kAccept, 0x10, kMoreBits);
    Note(kCancel, 0x20, kMoreBits);

    // A secret: hold four buttons and one of two more, for a while
    if (buttons.IsHeld(kUse) && buttons.IsHeld(kUseLeft) && buttons.IsHeld(kCrouch) && buttons.IsHeld(kJump))
    {
        constexpr uint32_t kSecretTicks = 90;
        const uint32_t ticksUp = buttons.Ticks(kSecretUp), ticksDown = buttons.Ticks(kSecretDown);
        if (ticksUp == kSecretTicks)
            SetBit(wants + kMoreBits, 0x100, true);
        if (ticksDown == kSecretTicks)
            SetBit(wants + kMoreBits, 0x200, true);
    }

    // Other grenades: when the button is let go
    const bool isPressed = buttons.IsHeld(kChangeGrenades);
    SetBit(wants + kMoreBits, 2, !isPressed && Load8(control + kGrenadesWasPressed) != 0);
    Store8(control + kGrenadesWasPressed, isPressed);

    // What makes somebody stand up who has crouched with one press
    if (togglesCrouch && Load8(isCrouching) != 0)
    {
        const uint32_t bits = Load32(wants + kBits);
        if ((bits & 2) != 0)  // to jump
            Store8(isCrouching, 0);
        if (unit != kNone)
        {
            if (True(Call(ctx, base, biped_flinch_overlay_is_over, unit)) || IsPlaying148(data))
                Store8(isCrouching, 0);
            // To strike with a weapon that can't shoot
            if ((bits & 0x40) != 0 && firstWeapon != kNone && True(Call(ctx, base, weapon_is_melee_only, firstWeapon)))
                Store8(isCrouching, 0);
        }
    }

    // Three buttons mean something else when they are held for longer
    constexpr uint32_t kThousand = 0x820336F0;  // 1000.0
    const int32_t longTime = ppc::Fctiwz(Single(Real(settings + 128) * Real(kThousand)));
    auto NoteBoth = [&](uint32_t action, uint32_t bit) {
        SetBit16(wants + kLastBits, bit, buttons.IsHeld(action));
        SetBit16(wants + kLastBits, bit << 1, buttons.Milliseconds(action) >= longTime);
    };
    NoteBoth(kUse, 1);
    NoteBoth(kUseLeft, 0x10);
    NoteBoth(kChangeWeapon, 0x100);

    // The other weapon: when the button is let go, unless something else has used that press
    if (buttons.IsHeld(kChangeWeapon))
        Store8(control + kChangeWasPressed, 1);
    else
    {
        if (Load8(control + kChangeWasPressed) != 0 && Load8(control + kChangeIsUsed) == 0)
            SetBit(wants + kMoreBits, 1, true);
        Store8(control + kChangeWasPressed, 0);
        Store8(control + kChangeIsUsed, 0);
    }
    // Scripts can wait for an action, or forbid it
    Call(ctx, base, player_input_note_for_scripts, sticks, wants);
    return sticks;
})
