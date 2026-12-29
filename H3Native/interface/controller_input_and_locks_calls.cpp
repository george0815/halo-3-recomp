// Controllers: what the buttons and sticks of each player do, as the game wants to know it. Also taking and giving back the game's locks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82081638, lock_take_and_wait);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82081770, mutant_release);
H3_GAME_FUNCTION(82101DB0, set_last_error_from_status);
H3_GAME_FUNCTION(8258A4F0, base_format_timeout);
PPC_EXTERN_FUNC(__imp__NtReleaseMutant);
PPC_EXTERN_FUNC(__imp__NtWaitForSingleObjectEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace vars = h3::native::vars;  // this file has its own kLocks, so the names that it needs are taken one by one
    using vars::kButtonSettings, vars::kButtons, vars::kControllerWasThere, vars::kFileTasksFirst, vars::kInputButtons, vars::kInputIsReplaced,
        vars::kInputIsThere, vars::kInputReplacement;
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // The game's locks: {thread that has it, +4 how often it was taken, +8 what the system waits for}
    constexpr uint32_t kLocks = 0x8294A320, kLockSize = 12;

    double ToReal(int32_t value) { return double(float(value)); }

    // Between -1 and 1
    double Clamp(double value)
    {
        const double least = Real(0x82032938), most = Real(kOne);
        if (!(value > least))
            return least;
        return value < most ? value : most;
    }

    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return ctx.f1.f64;
    }

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return ctx.f1.f64;
    }

    // A stick of the controller: the direction it is pushed, and how far to the right and up, -1 to 1 each
    struct Stick
    {
        double angle, x, y;
    };

    // Reads a stick {(short) right, (short) up}. It can only be moved in a circle; its corners are stretched, so that both can be 1 at once
    Stick ReadStick(PPCContext& ctx, uint8_t* base, uint32_t from)
    {
        constexpr uint32_t kLongest = 0x8203E1CC;  // 1 / 32767
        const double right = ToReal(Short(from)), up = ToReal(Short(from + 2));
        ctx.f1.f64 = up;
        ctx.f2.f64 = right;
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64);
        const double sine = std::fabs(Single(Sine(ctx, base, angle))), cosine = std::fabs(Single(Cosine(ctx, base, angle)));
        const double longer = sine > cosine ? Sine(ctx, base, angle) : Cosine(ctx, base, angle);
        const double stretch = Single(Real(kOne) / std::fabs(Single(longer))), share = Real(kLongest);
        return Stick{angle, Clamp(Single(Single(right * stretch) * share)), Clamp(Single(Single(up * stretch) * share))};
    }

    // For some layouts of the controls a stick mostly does one thing at a time: only near to a diagonal both directions count, the smaller one the
    // less the further it is from there
    void PreferOneDirection(Stick& stick, double nearDiagonal)
    {
        constexpr uint32_t kDiagonals = 0x8203E1D0, kFalls = 0x82000B08, kEighth = 0x82029244, kThreeEighths = 0x82000B04;
        const double zero = Real(kZero), one = Real(kOne);
        const uint32_t quarter = (stick.x < zero ? 1u : 0u) | (stick.y < zero ? 2u : 0u);
        const double away = std::fabs(Single(stick.angle - Real(kDiagonals + quarter * 4)));
        const double length = Single(std::sqrt(Single(stick.y * stick.y + Single(stick.x * stick.x))));
        const auto Sign = [&](double value) { return value < zero ? -1.0 : 1.0; };
        if (away < nearDiagonal)
        {
            const double smaller = Single(-(away * Real(kFalls) - one)), turned = std::fabs(stick.angle);
            const bool isMoreSideways = turned < Real(kEighth) || turned > Real(kThreeEighths);
            const double x = Sign(stick.x), y = Sign(stick.y);
            stick.x = Single((isMoreSideways ? x : Single(smaller * x)) * length);
            stick.y = Single((isMoreSideways ? Single(smaller * y) : y) * length);
        }
        else if (std::fabs(stick.x) > std::fabs(stick.y))
        {
            stick.x = Single(Sign(stick.x) * length);
            stick.y = zero;
        }
        else
        {
            stick.y = Single(Sign(stick.y) * length);
            stick.x = zero;
        }
        stick.x = Clamp(stick.x);
        stick.y = Clamp(stick.y);
    }
}

// Turns what the four controllers report into what the game works with: how long each button is pressed, how far the triggers are pulled, and what
// the sticks mean with the layout that the player chose (walking and looking, turned around if wanted).
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820808C8, controllers_update_input, {
    constexpr uint32_t kStateSize = 60;
    constexpr uint32_t kSettingsSize = 52, kInputSize = 256;
    constexpr uint32_t kControllers = 4, kButtons = 16, kTriggers = 2, kButtonSize = 12, kIsNoted = 0x1;
    constexpr uint32_t kByteShare = 0x82039294, kNearLeft = 0x82000B0C, kNearRight = 0x82001470, kMinusOne = 0x82032938;
    // Places in the result: what the sticks mean
    constexpr uint32_t kSticks = 220, kWalk = 228, kStep = 232, kTurn = 236, kLookUp = 240, kFlyUp = 244, kLookUpAsPushed = 248, kSwitch = 252;
    enum : int32_t { kUsual = 0, kSticksSwapped = 1, kOneDirection = 2, kOneDirectionSwapped = 3 };  // layouts of the sticks
    GuestFrame frame(ctx, base, 384);
    ppc::FlushModeOff flushModeOff(ctx);

    for (uint32_t controller = 0; controller < kControllers; ++controller)
    {
        // {.., +4 how long each button is pressed (bytes), +20 the same (shorts), +52 left stick, +56 right stick}; the first two bytes: triggers
        uint32_t state = 0;
        if (Load8(kInputIsThere + controller) != 0)
            state = Load8(kInputIsReplaced) != 0 ? kInputReplacement : kInputButtons + controller * kStateSize;
        const uint32_t settings = kButtonSettings + controller * kSettingsSize, input = vars::kButtons + controller * kInputSize;
        for (uint32_t i = 0; i < 28; ++i)
            Store8(input + 192 + i, Load8(settings + 8 + i));

        if (state == 0)
        {
            // Pulled out: nothing is pressed any more
            if (Load8(kControllerWasThere + controller) != 0)
            {
                for (uint32_t i = 0; i < kButtons; ++i)
                {
                    const uint32_t button = input + i * kButtonSize;
                    StoreFloat(button + 4, Real(kZero));
                    Store16(button, 0);
                    Store8(button + 2, 0);
                    Store8(button + 3, Load8(button + 3) & ~kIsNoted);
                }
                for (uint32_t i = 0; i < 8; i += 2)
                    Store16(input + kSticks + i, 0);
                for (uint32_t place = kWalk; place <= kLookUpAsPushed; place += 4)
                    StoreFloat(input + place, Real(kZero));
            }
            Store8(kControllerWasThere + controller, 0);
            continue;
        }

        Store8(input + kSwitch, 0);
        Copy(input + kSticks, state + 52, 8);
        Stick left = ReadStick(ctx, base, state + 52), right = ReadStick(ctx, base, state + 56);

        for (uint32_t i = 0; i < kButtons; ++i)
        {
            // {(short) how long, +2 (byte) the same, +3 (byte) bits, +4 how far it is pressed, 0 to 1}
            const uint32_t button = input + i * kButtonSize, pressed = Load8(state + 4 + i);
            const uint32_t howFar = i < kTriggers ? Load8(state + i) : (pressed != 0 ? 255 : 0);
            Store8(button + 2, pressed);
            Store16(button, Load16(state + 20 + i * 2));
            StoreFloat(button + 4, Single(ToReal(int32_t(howFar)) * Real(kByteShare)));
            if (pressed == 0 && (Load8(button + 3) & kIsNoted) != 0)
                Store8(button + 3, Load8(button + 3) & ~kIsNoted);
        }

        const int32_t layout = Short(settings + 36);
        if (layout == kOneDirection || layout == kOneDirectionSwapped)
        {
            PreferOneDirection(left, Real(kNearLeft));
            PreferOneDirection(right, Real(kNearRight));
        }

        // One stick walks, the other looks around; or each does a half of both
        const bool stepsWithRight = layout == kSticksSwapped || layout == kOneDirection;
        const bool looksWithLeft = layout == kSticksSwapped || layout == kOneDirectionSwapped;
        StoreFloat(input + kStep, -(stepsWithRight ? right : left).x);
        StoreFloat(input + kTurn, -(stepsWithRight ? left : right).x);
        StoreFloat(input + kWalk, (looksWithLeft ? right : left).y);
        StoreFloat(input + kLookUpAsPushed, (looksWithLeft ? left : right).y);
        StoreFloat(input + kLookUp, (looksWithLeft ? left : right).y);

        // Up and down turned around: always, or only for flying
        const double minusOne = Real(kMinusOne);
        const bool isTurned = Load8(settings + 38) != 0;
        double lookUp = Single((isTurned ? minusOne : Real(kOne)) * Real(input + kLookUp));
        StoreFloat(input + kLookUp, lookUp);
        if (!isTurned && Load8(settings + 39) != 0)
            lookUp = Single(lookUp * minusOne);
        StoreFloat(input + kFlyUp, lookUp);
        if (Load8(kControllerWasThere + controller) == 0)
            Store8(kControllerWasThere + controller, 1);
    }
    return ctx.r3.u32;
})

// Counts the entries of a list, while no other thread can change it, and notes the count (at 0x827D1D98).
//   In:  nothing; the list begins at 0x827D1D90, and each entry has the next one at +308
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820815A8, list_count_entries, {
    constexpr uint32_t kCount = 0x827D1D98, kNext = 308, kLock = 1;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, lock_take_and_wait, kLock);
    // Go from one entry to the next
    uint32_t count = 0;
    for (uint32_t entry = Load32(kFileTasksFirst); entry != 0; entry = Load32(entry + kNext))
        ++count;
    // Give the lock back, and only then note the count
    const uint32_t lock = kLocks + kLock * kLockSize;
    atomics::Add(base, lock + 4, -1);
    Call(ctx, base, mutant_release, Load32(lock + 8));
    Store32(kCount, count);
    return ctx.r3.u32;
})

// Takes one of the game's locks, and waits for it as long as needed.
//   In:  r3 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82081638, lock_take_and_wait, {
    constexpr uint32_t kForever = 0xFFFFFFFF, kLeftBehind = 128;  // the thread that had it has ended; slot: this thread's number
    const uint32_t lock = kLocks + ctx.r3.u32 * kLockSize;
    GuestFrame frame(ctx, base, 32);
    const uint32_t waitsFor = Load32(lock + 8);
    ctx.r3.u64 = waitsFor;
    if (waitsFor != 0)
        if (const uint32_t result = Call(ctx, base, wait_for_object, waitsFor, kForever, 0u); result != 0 && result != kLeftBehind)
            return result;
    atomics::Exchange(base, lock, TlsSlot(ctx, tls::kThreadIndex));
    atomics::Add(base, lock + 4, 1);
    return ctx.r3.u32;
})

// Waits for something of the system: another thread, a lock, or a signal.
//   In:  r3 what to wait for; r4 how many thousandths of a second, or -1: as long as needed; r5 (bool) the system may use this thread meanwhile
//   Out: r3 = 0 it is there, 258 not in time, -1 an error
// (name unconfirmed)
H3_REPLACE_INT(82081708, wait_for_object, {
    constexpr uint32_t kUserMode = 1, kWasUsed = 257;
    const uint32_t object = ctx.r3.u32, milliseconds = ctx.r4.u32, mayBeUsed = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t time = Call(ctx, base, base_format_timeout, frame.Address(0), milliseconds);
    for (;;)
    {
        const uint32_t result = Call(ctx, base, __imp__NtWaitForSingleObjectEx, object, kUserMode, mayBeUsed & 0xFF, time);
        if (int32_t(result) < 0)
        {
            Call(ctx, base, set_last_error_from_status, result);  // notes the error
            return kNone;
        }
        if (mayBeUsed == 0 || result != kWasUsed)
            return result;
    }
})

// Gives a lock of the system back.
//   In:  r3 lock
//   Out: r3 (bool) it worked
// (name unconfirmed)
H3_REPLACE_INT(82081770, mutant_release, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, __imp__NtReleaseMutant, ctx.r3.u32, 0u);
    if (int32_t(result) >= 0)
        return 1;
    Call(ctx, base, set_last_error_from_status, result);  // notes the error
    return 0;
})
