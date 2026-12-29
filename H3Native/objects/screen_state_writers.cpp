// Several functions around what is seen on the screen: where a point is on it, colors, orders to the graphics chip; and
// some for the menus, for controllers and for network games.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82081358, math_sine);
H3_GAME_FUNCTION(82081428, math_cosine);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820E0E18, zone_contains_object);
H3_GAME_FUNCTION(82117F70, scenario_zone_set_fully_loaded);
H3_GAME_FUNCTION(82117FF8, zone_set_state_needs_switch);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(824825A8, menu_screen_get_behind);
H3_GAME_FUNCTION(82489A40, widget_get_controller);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
}

// Gives a direction between two others, as if one were turned towards the other.
//   In:  r3 and r4 directions, 1 long; r6 where to put it; f1 how far, 0 the first to 1 the second
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8219CCA8, vector3d_slerp, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r6.u32;
    const double part = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    const uint32_t axis = frame.Address(0);
    Call(ctx, base, vector3d_angle_between_any, first, second);
    // Begin with the nearer one: that is more exact. How far to turn from there?
    const bool isNearFirst = !(part > Real(kHalf));
    const uint32_t near = isNearFirst ? first : second, far = isNearFirst ? second : first;
    const double angle = Single(ctx.f1.f64 * (isNearFirst ? part : Single(Real(kOne) - part)));
    // The cross product gives the axis: at right angles to both
    WriteVector(axis, Cross(ReadVector(near), ReadVector(far)));
    Copy(out, near, 12);
    Call(ctx, base, vector3d_normalize, axis);
    // The axis has no length when both directions are the same: nothing to turn
    if (ctx.f1.f64 == Real(kZero))
        return ctx.r3.u32;
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, out, axis);
    return ctx.r3.u32;
})

// Sets the color for drawing.
//   In:  r3 {+44 the color}; r4 color {red, green, blue, how solid}, each 0 to 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82191810, render_set_color, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t style = ctx.r3.u32, color = ctx.r4.u32;
    const double zero = Real(kZero), one = Real(kOne);
    // The color goes over the stack
    const uint32_t copy = ctx.r1.u32 - 16;
    Copy(copy, color, 16);
    bool isInside = true;
    for (uint32_t i = 0; i < 16; i += 4)
        isInside = isInside && !(Real(copy + i) < zero) && !(Real(copy + i) > one);
    // If one of them is outside of 0 to 1: too small becomes 0, too large 1
    for (uint32_t i = 0; !isInside && i < 16; i += 4)
    {
        if (!(Real(copy + i) > zero))
            StoreFloat(copy + i, zero);
        else if (!(Real(copy + i) < one))
            StoreFloat(copy + i, one);
    }
    Copy(style + 44, copy, 16);
    return style;
})

// Lets the graphics chip have a function called: when it comes to this place in its list of orders, it interrupts the processor.
//   In:  r3 device {+10900 a word that both share, +10943 flags: 8 a call is under way, +12708 bits for all orders}; r4 place in the list of
//          orders; r5 flags: 1 the chip doesn't finish everything first, 2 the call, 4 waiting for it, neither of them is both; upper byte which
//          threads of the processor, one bit each, 0 for thread 2; r6 the function; r7 a value for it
//   Out: r3 = place in the list now
// (name unconfirmed)
H3_REPLACE_INT(82192DC0, d3d_insert_callback, {
    const uint32_t device = ctx.r3.u32, start = ctx.r4.u32, flagsGiven = ctx.r5.u32, function = ctx.r6.u32, value = ctx.r7.u32;
    constexpr uint32_t kDoesNotFinish = 1, kCalls = 2, kWaits = 4, kIsUnderWay = 8, kThread2 = 4;
    // Places of the chip ("registers"), and orders. An order says in its first word how many words follow
    constexpr uint32_t kWaitUntil = 1480, kIsDrawn = 0x20000, kFirstWord = 1400, kFunction = 1404, kIsCalled = 1118, kTwoWords = 0x10000;
    constexpr uint32_t kWaitForWord = 0xC0043C00, kInterrupt = 0xC0005400, kIsEqual = 19, kHowOften = 256, kNothing = 0x0BADF00D;
    const uint32_t flags = (flagsGiven & (kCalls | kWaits)) != 0 ? flagsGiven : flagsGiven | kCalls | kWaits;
    uint32_t place = start;
    const auto Write = [&](std::initializer_list<uint32_t> words) {
        for (uint32_t word : words)
            Store32(place += 4, word);
    };
    // The word that both share
    const auto Shared = [&] { return ChipPlace(Load32(device + 10900)) | 2; };
    if ((flags & kCalls) != 0)
    {
        Store8(device + 10943, Load8(device + 10943) | kIsUnderWay);
        if ((flags & kDoesNotFinish) == 0)
            Write({kWaitUntil, kIsDrawn});
        Write({kTwoWords | kFunction, function, value});
        // The chip writes the bits of the threads to the shared word, waits until they have arrived there, and then interrupts these threads
        const uint32_t given = flags >> 24 & 0x3F, threads = given != 0 ? given : kThread2;
        Write({kFirstWord, threads});
        Write({Load32(device + 12708) | kWaitForWord, kIsEqual});
        Write({Shared(), threads, kNone, kHowOften});
        Write({Load32(device + 12708) | kInterrupt, threads, kIsCalled, threads});
    }
    if ((flags & kWaits) != 0)
    {
        Store8(device + 10943, Load8(device + 10943) & ~kIsUnderWay);
        // Wait until the shared word is 0: the function has been called. Then forget the function
        Write({kWaitForWord | 1, kIsEqual});
        Write({Shared(), 0, kNone, kHowOften, kFunction, kNothing});
    }
    return place;
})

// Works out where on the screen a point is seen.
//   In:  r3 camera {+84 its rectangle on the screen}; r4 projection: a matrix that makes far things small; r5 rectangle on the screen {top,
//          left, bottom, right}, or 0 for the camera's; r6 point as seen from the camera, which looks along -z; r7 where to put x and y
//   Out: r3 = 1 when it is on the screen, else 0
// (name unconfirmed)
H3_REPLACE_INT(8218B848, camera_project_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t camera = ctx.r3.u32, projection = ctx.r4.u32, rectangleGiven = ctx.r5.u32, point = ctx.r6.u32, out = ctx.r7.u32;
    const uint32_t rectangle = rectangleGiven != 0 ? rectangleGiven : camera + 84, stack = ctx.r1.u32 - 32;
    const double z = Real(point + 8), least = Real(kMinusOne), most = Real(kOne), half = Real(kHalf);
    StoreFloat(stack, z);
    // It is behind the camera, or not a number at all
    if (!std::isfinite(z) || !(z < Real(kZero)))
    {
        StoreFloat(out, Real(kZero));
        StoreFloat(out + 4, Real(kZero));
        return 0;
    }
    // The part of the screen, for example a half in split screen
    const int32_t top = SignedShort(rectangle), left = SignedShort(rectangle + 2);
    const int32_t height = int32_t(SignedShort(rectangle + 4)) - top, width = int32_t(SignedShort(rectangle + 6)) - left;
    // Dividing by how far away it is makes far things small. -1 to 1 is on the screen; for y, 1 is at the bottom
    const double over = Single(least / z);
    const double x = Single(Single(Real(projection + 120) * Real(point) + Single(Real(projection + 152) * z)) * over);
    const double y = -Single(Single(Real(projection + 140) * Real(point + 4) + Single(Real(projection + 156) * z)) * over);
    // Two of the numbers go over the stack
    Store64(stack, uint64_t(int64_t(width)));
    Store64(stack + 8, uint64_t(int64_t(top)));
    // Now in pixels
    StoreFloat(out, Single(Single(Single(x + most) * half) * double(width) + double(left)));
    StoreFloat(out + 4, Single(Single(Single(y + most) * half) * double(height) + double(top)));
    return !(x < least) && !(x > most) && !(y < least) && !(y > most);
})

// Finds out whether a player is in a place where another part of the level has to be loaded.
//   In:  r3 the player's unit, or NONE; r4 where to put the place where loading begins; r5 where to put the place where the old part is thrown
//          out (both are numbers of the level's list, or NONE)
//   Out: r3 = 1 when there is one of them, else 0
// (name unconfirmed)
H3_REPLACE_INT(821DC448, scenario_find_zone_switch, {
    const uint32_t unit = ctx.r3.u32, beginsAt = ctx.r4.u32, endsAt = ctx.r5.u32;
    constexpr int32_t kMostPlaces = 350;
    constexpr uint32_t kPlaceBytes = 8;
    if (unit == kNone)
        return 0;
    GuestFrame frame(ctx, base, 144);
    // What is loaded now
    const uint32_t level = Load32(kScenario), current = Load32(kZoneSet), loaded = frame.Address(0);
    Store32(loaded, 1);
    Store32(loaded + 4, current);
    Store32(loaded + 8, Load32(kActiveZonesExtra));
    Store32(loaded + 12, Load32(kActiveParts));
    Store32(loaded + 16, Load32(kActiveZones));
    Store32(loaded + 20, Load32(kActiveCinematics));
    Store32(loaded + 24, Load32(kActiveCinematicsExtra));
    const auto IsInside = [&](uint32_t volume) { return True(Call(ctx, base, zone_contains_object, volume, unit)); };
    uint32_t begins = kNone, ends = kNone;
    for (int32_t i = 0; i < int32_t(Load32(level + 632)) && i < kMostPlaces; i++)
    {
        // Scripts can turn each place off: one bit for each (32 in a word)
        if ((Load32(TlsSlot(ctx, tls::kPlayersGlobals) + 164 + uint32_t(i) / 32 * 4) >> (i % 32) & 1) != 0)
            continue;
        // {+2 which set is to be loaded, +4 where that is (a trigger volume), +6 which set must be there from now on}
        const uint32_t place = Load32(level + 636) + uint32_t(i) * kPlaceBytes, volume = SignedShort(place + 4), wanted = SignedShort(place + 6);
        if (volume == kNone)
            continue;
        // Is that one loaded already? If not, and the unit is there: the old part has to go
        if (wanted != kNone && !(wanted == current && True(Call(ctx, base, scenario_zone_set_fully_loaded, wanted))) && IsInside(volume))
        {
            ends = uint32_t(i);
            continue;
        }
        // May loading begin here?
        const uint32_t next = SignedShort(place + 2);
        if (next != kNone && True(Call(ctx, base, zone_set_state_needs_switch, loaded, next)) && IsInside(SignedShort(place + 4)))
            begins = uint32_t(i);
    }
    if (ends == kNone && begins == kNone)
        return 0;
    Store32(beginsAt, begins);
    Store32(endsAt, ends);
    return 1;
})

// Tells who is in a network game: consoles and players. Those who aren't really connected don't count.
//   In:  r3 session; the others say where to put each value, or 0: r5 which console leads; r7 the number of the state; r8 how many consoles;
//          r9 which ones, one bit each; r10 their records; on the stack (84) how many players, (92) which ones, (100) their records
//   Out: r3 = 1, or 0 when there is no such session now
// (name unconfirmed)
H3_REPLACE_INT(823B3608, session_get_membership, {
    const uint32_t session = ctx.r3.u32, leaderAt = ctx.r5.u32, numberAt = ctx.r7.u32, consoleCountAt = ctx.r8.u32, whichConsolesAt = ctx.r9.u32,
                   consolesAt = ctx.r10.u32;
    constexpr uint32_t kState = 0x679F8, kConsoleBytes = 280;
    const uint32_t playerCountAt = Load32(ctx.r1.u32 + 84), whichPlayersAt = Load32(ctx.r1.u32 + 92), playersAt = Load32(ctx.r1.u32 + 100);
    GuestFrame frame(ctx, base, 80);
    // Is it connected (states 4 to 9)?
    if (Load32(session + kState) < 4 || Load32(session + kState) >= 10)
        return 0;
    const auto Put = [](uint32_t to, uint32_t value) {
        if (to != 0)
            Store32(to, value);
    };
    const uint32_t members = session + 32;
    Put(leaderAt, Load32(members + 19060));
    Put(numberAt, Load32(members + 12));
    Put(consolesAt, members + 40);
    Put(playersAt, members + 4528);
    // Nobody wants to know the rest
    if (consoleCountAt == 0 && whichConsolesAt == 0 && playerCountAt == 0 && whichPlayersAt == 0)
        return 1;
    // Begin with all, and take away who doesn't count
    uint32_t consoles = Load32(members + 32), whichConsoles = Load32(members + 36), players = Load32(members + 4520),
             whichPlayers = Load32(members + 4524);
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
    {
        // The states 1 and 8 are the connected ones. The leader always counts
        const uint32_t console = members + i * kConsoleBytes, state = Load32(console + 76);
        if (state == 8 || state == 1 || i == Load32(members + 19060))
            continue;
        consoles--;
        whichConsoles &= ~ShiftBit(i);
        // Its players, too: four at most
        for (uint32_t k = 0; k < 4; k++)
            if (const uint32_t player = Load32(console + 300 + k * 4); player != kNone)
            {
                players--;
                whichPlayers &= ~ShiftBit(player);
            }
    }
    Put(consoleCountAt, consoles);
    Put(whichConsolesAt, whichConsoles);
    Put(playerCountAt, players);
    Put(whichPlayersAt, whichPlayers);
    return 1;
})

// Tells which of the four users of this console are signed in and can play.
//   In:  r3 where to put it, one bit each
//   Out: r3 = 1 when there is any, else 0
// (name unconfirmed)
H3_REPLACE_INT(820928B0, controllers_get_active_mask, {
    const uint32_t out = ctx.r3.u32;
    // What is known about each user's controller {+8 which one, +630 a state, +664 something that goes with it, or NONE}, and about the controllers
    constexpr uint32_t kKnown = kStoredFilesAreReady, kKnownBytes = 672, kControllers = kStoredFilesAreReady + 2696, kControllerBytes = 40;
    constexpr uint32_t kUserBytes = 2512, kIsHere = 4, kNeverUsed = 0xCACACACA;  // memory that was never used is filled with 0xCA
    GuestFrame frame(ctx, base, 64);
    Store32(out, 0);
    for (uint32_t i = 0; i < 4; i++)
    {
        // Not signed in
        const uint32_t user = kConsoleUsers + i * kUserBytes, known = kKnown + i * kKnownBytes;
        if (!True(Call(ctx, base, user_is_signed_in, user)) && (Load16(user) & kIsHere) == 0)
            continue;
        // They have no controller
        const uint32_t controller = Load32(known + 8);
        if (controller > 3 || Load32(kControllers + controller * kControllerBytes + 4) == kNeverUsed)
            continue;
        // (What the states 1 to 3 mean isn't known)
        const int32_t state = SignedShort(known + 630);
        if ((state >= 1 && state <= 3) || Load32(known + 664) != kNone)
            Store32(out, Load32(out) | 1u << i);
    }
    return Load32(out) != 0;
})

// Works out where on the screen a flat picture (a "sprite", such as a glow) is seen, and how large.
//   In:  r3 point; r5 size {width, height}; r6 where to put the place {x, y, depth, w}; r7 where to put the size
//   Out: r3 = 1, or 0 when it is behind the camera
// (name unconfirmed)
H3_REPLACE_INT(8245BCC0, sprite_project, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = ctx.r3.u32, size = ctx.r5.u32, place = ctx.r6.u32, sizeAt = ctx.r7.u32;
    constexpr uint32_t kDepthPart = 0x8273A244;  // how much of the depth is used
    GuestFrame frame(ctx, base, 48);
    // From the world to how the camera sees it
    const uint32_t camera = Load32(kViewNow) + 468, seen = frame.Address(0);
    Call(ctx, base, matrix4x3_transform_point, camera, point, seen);
    const double x = Real(seen), y = Real(seen + 4), z = Real(seen + 8);
    // One row of the matrix that makes far things small {+120 ..}
    const auto Row = [&](uint32_t row) {
        const uint32_t at = camera + 120 + row * 4;
        const double turned = Single(Real(at) * x + Single(Real(at + 32) * z + Single(Real(at + 16) * y)));
        return Single(turned + Real(at + 48));
    };
    const double depth = Row(2), w = Row(3);
    if (!(depth > Real(kZero)))
        return 0;
    // Dividing by w makes far things small. The second row is added up in another order, which rounds differently
    const double one = Real(kOne), over = Single(one / w), across = Row(0);
    const double turned = Single(Real(camera + 140) * y + Single(Real(camera + 156) * z + Single(Real(camera + 124) * x)));
    const double down = Single(turned + Real(camera + 172)), nearness = Single(over * depth), part = Real(kDepthPart);
    StoreFloat(place, Single(across * over));
    StoreFloat(place + 4, Single(down * over));
    StoreFloat(place + 8, Single((nearness < one ? nearness : one) * part));
    StoreFloat(place + 12, Single(Single(part / part) * w));
    // The size also gets smaller by w
    const double width = Single(Real(size) * over), height = Single(Real(size + 4) * over);
    StoreFloat(sizeAt, Single(width * Real(camera + 120)));
    StoreFloat(sizeAt + 4, Single(height * Real(camera + 140)));
    return 1;
})

// Tells whether a menu or a window of the console is over the game now.
//   In:  r3 where to put whose controller it is (255: nobody's), or 0
//   Out: r3 = 1 yes (also when no game is running), 2 no
// (name unconfirmed)
H3_REPLACE_INT(8208D1F0, overlapped_work_state_get, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kMainMenu = 3, kYes = 1, kNo = 2, kWindow = 4;
    GuestFrame frame(ctx, base, 64);
    if (out != 0)
        Store32(out, 255);
    // Is a game running that isn't the main menu?
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    const bool isPlaying = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0 && Load32(game + 16) != kMainMenu;
    // The screens of the fifth window, from the front to the back
    const int32_t count = Load32(kMenus + 224);
    uint32_t screen = count > 0 ? Load32(kMenus + 164 + Load32(kMenus + 224) * 4) : 0;
    for (; screen != 0; screen = Call(ctx, base, menu_screen_get_behind, kMenus, kWindow, screen))
    {
        // Boxes with messages don't count
        const uint32_t name = Load32(screen + 64);
        if (name >= menu::kGuiAlertNonblocking && name <= menu::kGuiAlertIngameSplit)
            continue;
        if (out != 0)
            Store32(out, Call(ctx, base, widget_get_controller, screen));
        return kYes;
    }
    return isPlaying ? kNo : kYes;
})

// Sets from where each of up to four players hears.
//   In:  r4 listeners (48 bytes each); r5 which players, one bit each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82139880, sound_set_listeners, {
    const uint32_t engine = ctx.r3.u32, listeners = ctx.r4.u32, which = ctx.r5.u32;
    constexpr uint32_t kGivenBytes = 48, kListenerBytes = 52, kNumbers = 12;
    Store32(kSoundEngine + 212, which);
    for (uint32_t i = 0; i < 4; i++)
    {
        if ((which >> i & 1) == 0)
            continue;
        // The sound engine wants the two halves of the record the other way round
        for (uint32_t number = 0; number < kNumbers; number++)
            StoreFloat(
                kSoundEngine + 4 + i * kListenerBytes + number * 4, Real(listeners + i * kGivenBytes + (number + kNumbers / 2) % kNumbers * 4));
    }
    return engine;
})
