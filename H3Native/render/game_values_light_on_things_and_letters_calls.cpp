// Values of the game that shaders ask for, the light that falls on a thing, letters on the screen, and the numbers that effects of the game
// hand to their shaders.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82131C80, game_globals_get_color);
H3_GAME_FUNCTION(82152D40, texture_camera_get);
H3_GAME_FUNCTION(8215B500, light_approach);
H3_GAME_FUNCTION(8215C608, cluster_point_update_when_done);
H3_GAME_FUNCTION(8215CA08, object_sample_light);
H3_GAME_FUNCTION(821761E8, light_find_main_direction);
H3_GAME_FUNCTION(82190190, vertices_scale);
H3_GAME_FUNCTION(8244F448, vector3d_approach);
H3_GAME_FUNCTION(82454F20, resource_table_get);
H3_GAME_FUNCTION(82459950, device_draw_depth_triangles);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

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

    // Keeps a value within 0 and 1
    double WithinOne(double value)
    {
        const double zero = LoadFloat(kZero), one = LoadFloat(kOne);
        return value > zero ? (value < one ? value : one) : zero;
    }
    // How long a vector is. The original adds the parts in one of these two orders
    double LengthXZY(double x, double y, double z) { return Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z))))); }
    double LengthYXZ(uint32_t at)
    {
        const double x = LoadFloat(at), y = LoadFloat(at + 4), z = LoadFloat(at + 8);
        return Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    }

    // Finds numbers by their names in a list {+0 how many, +4 the list: {name, value}}, for an effect with two of them
    //   to: {+0 the list, +12 (byte) one is needed, +16 {name and value, +8 (byte) it is needed}}
    void FindNumbers(uint32_t to, uint32_t list, uint32_t names, uint32_t areNeeded)
    {
        Store32(to, list);
        for (uint32_t i = 0; i < 2; ++i)
        {
            const uint32_t entry = to + 16 + i * 12, wanted = Load32(names + i * 4);
            const int32_t count = int32_t(Load32(Load32(to)));
            for (int32_t j = 0; j < count; ++j)
            {
                const uint32_t found = Load32(Load32(to) + 4) + uint32_t(j) * 8;
                if (Load32(found) != wanted)
                    continue;
                Copy(entry, found, 8);
                break;
            }
            const uint32_t isNeeded = Load8(areNeeded + i);
            Store8(entry + 8, uint8_t(isNeeded));
            Store8(to + 12, Load8(to + 12) != 0 || isNeeded != 0 ? 1 : 0);
        }
    }
}

// Finds a value that a shader wants to know from the game: a color, a direction of the camera, the size of the screen, or the time.
//   In:  r3 which value (15 to 48), r4 where to put it (4 floats)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244E008, game_value_for_shader, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kFirstColor = 15, kFirstTeam = 19, kSide = 39, kDown = 40, kBack = 41, kMark = 42, kPicture = 43, kFog = 47, kClock = 48 };
    constexpr uint32_t kPerByte = 0x82039294, kPlainA = 0x82730E6C, kPlainB = 0x82730E7C, kFogColor = 0x82825D90;
    constexpr uint32_t kMarkColor = 0x8319A4A0, kLastTick = 0x831DB070, kLastValue = 0x831DB06C;
    constexpr uint32_t kSpeed = 0x82022514, kTwo = 0x820242D8;
    const uint32_t which = ctx.r3.u32, to = ctx.r4.u32;
    const float zero = LoadFloat(kZero), one = LoadFloat(kOne);
    GuestFrame frame(ctx, base, 496);
    const auto Put = [&](double x, double y, double z, double w) {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
        StoreFloat(to + 12, w);
    };

    // Colors that never change
    if (which >= kFirstColor && which < kFirstTeam)
    {
        const uint32_t color = Load32(kShaderObjectColor + (which - kFirstColor) * 4);
        const auto Part = [&](uint32_t shift) { return Single(double(color >> shift & 0xFF) * LoadFloat(kPerByte)); };
        Put(Part(16), Part(8), Part(0), one);
        return which;
    }
    if (which >= kFirstTeam && which < kFirstTeam + 3)
    {
        // The color of a team, and in the 4th number if it is used: from the menu, or from the script
        constexpr uint32_t kIsMenu = 3;
        const uint32_t team = which - kFirstTeam, color = frame.Address(0), numberAt = frame.Address(24);
        uint32_t number;
        double isUsed;
        if (Load32(TlsSlot(ctx, kGame) + 16) == kIsMenu)
        {
            constexpr uint32_t kNumberAt[] = { 5, 3, 4 };
            number = uint32_t(int32_t(int8_t(Load8(kPlayerColorsForDraw + kNumberAt[team]))));
            isUsed = (Load8(kPlayerColorsForDraw + 2) & (1u << team)) != 0 ? one : zero;
        }
        else
        {
            constexpr uint32_t kNumbers[] = { 636, 634, 635 }, kSwitches[] = { 631, 632, 633 };
            CallIndirect(ctx, base, Load32(kShaderAskFunction), Load32(kShaderObjectNow), kNumbers[team], kNone);
            Store32(numberAt, ToWhole(ctx.f1.f64));
            CallIndirect(ctx, base, Load32(kShaderAskFunction), Load32(kShaderObjectNow), kSwitches[team], kNone);
            isUsed = ctx.f1.f64;
            // (the shaders ask for the number and for whether it is used)
            number = Load32(numberAt);
        }
        const uint32_t found = Call(ctx, base, game_globals_get_color, color, number);
        Copy(to, found, 12);
        StoreFloat(to + 12, isUsed);
        return found;
    }
    switch (which)
    {
    case 27: case 29: case 31: case 33:
        Copy(to, kPlainA, 16);
        return which;
    case 28: case 30: case 32: case 34:
        Copy(to, kPlainB, 12);
        StoreFloat(to + 12, one);
        return which;
    case kSide: case kDown: case kBack:
    {
        // A direction of the camera. Without a camera it is one of the world's
        const uint32_t camera = frame.Address(32), forward = camera + 12, up = camera + 24;
        Put(which == kSide ? one : zero, which == kBack ? one : zero, which == kDown ? one : zero, zero);
        // Is there a camera?
        const uint32_t hasOne = Call(ctx, base, texture_camera_get, 1u, camera);
        if (!True(hasOne))
            return hasOne;
        const auto Get = [](uint32_t vector, uint32_t i) { return double(LoadFloat(vector + i * 4)); };
        const auto Cross = [&](uint32_t i, uint32_t j) { return Single(Get(up, j) * Get(forward, i) - Single(Get(forward, j) * Get(up, i))); };
        if (which == kSide)
            Put(Cross(1, 2), Cross(2, 0), Cross(0, 1), zero);
        else
        {
            const uint32_t from = which == kDown ? up : forward;
            Put(-Get(from, 0), -Get(from, 1), -Get(from, 2), zero);
        }
        return hasOne;
    }
    case kMark:
        Put(one, one, one, zero);
        // The color of a mark in the room that is drawn now; white if there is none
        if (Load8(kShaderRoomNow) != 0xFF)
        {
            Copy(to, kMarkColor + 4, 12);
            StoreFloat(to + 12, LoadFloat(kMarkColor));
        }
        return which;
    case kPicture:
    {
        // One pixel's part of the screen, and how far away the picture would have to be
        const double wide = ToReal(Load32(kScreenWidth)), tall = ToReal(Load32(kScreenWidth + 4));
        const uint32_t camera = Load32(kViewNow);
        StoreFloat(to, Single(one / wide));
        StoreFloat(to + 4, Single(one / tall));
        ctx.f1.f64 = Single(LoadFloat(camera + 44) * LoadFloat(kHalf));
        Call(ctx, base, game_tan);
        StoreFloat(to + 12, zero);
        StoreFloat(to + 8, Single(tall / Single(Single(ctx.f1.f64) * LoadFloat(kTwo))));
        return ctx.r3.u32;  // whatever the last function left
    }
    // The color of the fog
    case kFog:
        Copy(to, kFogColor, 16);
        return which;
    case kClock:
    {
        // Runs from 0 to 1 again and again. It is worked out once in each tick
        const uint32_t time = TlsSlot(ctx, kGameTime);
        if (const uint32_t tick = Load32(time + 12); Load32(kLastTick) != tick)
        {
            Store32(kLastTick, tick);
            const double seconds = Single(LoadFloat(time + 8) * ToReal(tick)), turns = Single(seconds * LoadFloat(kSpeed));
            ctx.f1.f64 = turns;
            Call(ctx, base, game_floor);
            StoreFloat(kLastValue, Single(turns - Single(ctx.f1.f64)));
        }
        StoreFloat(to, LoadFloat(kLastValue));
        return ctx.r3.u32;
    }
    // Any other number: white
    default:
        Put(one, one, one, one);
        return which;
    }
})

// Keeps the light that falls on a thing up to date. It is looked up in the map from time to time, more often when the thing is near or
// moves, and the shown light follows it slowly.
//   In:  r3 the thing's light {2 bytes its number}, r4 the thing, f1 how far away it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244EC60, object_light_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLightSize = 1228, kLeastDownwards = 0x8273A1C0;
    constexpr uint32_t kHasOwnLight = 4, kIsStill = 1u << 21, kKindsWithOwn = 0x40;
    constexpr uint32_t kUsualStep = 0x8203385C, kLeastStep = 0x82022838, kStandsStill = 0x8202490C, kTenth = 0x82022DBC;   // 0.2, 0.05
    constexpr uint32_t kLeastSpeed = 0x8202B10C, kPerSpeed = 0x82000B80, kLeastChange = 0x82000B98, kHundredth = 0x820334A8;  // 0.15; 0.08
    constexpr uint32_t kDownwards = 0x8203AB18, kGameSpeed = kFilm + 0x101FC, kWanted = 44, kShown = 584, kPlace = 20, kDirection = 32;
    const uint32_t thing = ctx.r4.u32, light = Load32(TlsSlot(ctx, tls::kObjectRenderStates) + 68) + (ctx.r3.u32 & 0xFFFF) * kLightSize;
    const uint32_t entry = Load32(TlsSlot(ctx, tls::kObjects) + 68) + (thing & 0xFFFF) * 16, object = Load32(entry + 12);
    const uint32_t isFar = light + 1100, downwards = light + 592;
    const double distance = ctx.f1.f64, one = LoadFloat(kOne), size = LoadFloat(object + 44);
    uint32_t now = Load32(kPictureNumber);
    int32_t age = int32_t(now - Load32(light + 12));
    GuestFrame frame(ctx, base, 208);
    const uint32_t strength = frame.Address(0), direction = frame.Address(8), velocity = frame.Address(24);

    const auto Finish = [&] {
        // The light always comes from above, at least a little
        const double left = -std::fabs(LoadFloat(downwards)), most = LoadFloat(kLeastDownwards);
        Store32(light + 16, now);
        StoreFloat(downwards, left);
        if (left > most)
            StoreFloat(downwards, most);
        return ctx.r3.u32;  // whatever the last function left
    };
    const auto GetNearer = [&](double much) {
        const double value = Single(LoadFloat(isFar + 12) + much);
        StoreFloat(isFar + 12, value);
        if (value > one)
            StoreFloat(isFar + 12, one);
    };

    if ((ShiftBit(Load8(entry + 3)) & kKindsWithOwn) != 0 && (Load32(object + 352) & kHasOwnLight) != 0)
    {
        // Its model brings its own light: three sets of 9 numbers, for red, green and blue
        const uint32_t own = TagData(Load32(TagData(Load32(TagData(Load32(object)) + 64)) + 12)), shown = light + kShown;
        Copy(shown + 24, own + 244, 36);
        Copy(shown + 168, own + 308, 36);
        Copy(shown + 312, own + 372, 36);
        Call(ctx, base, light_find_main_direction, own + 244, own + 308, own + 372, direction, velocity, strength);
        StoreFloat(shown + 504, LoadFloat(strength));
        Copy(shown, direction, 12);
        Copy(shown + 480, direction, 12);
        Copy(shown + 492, velocity, 12);
        Store8(light + 3, 1);
        Store8(light + 4, 1);
        return Finish();
    }
    if (age == 0)
        return Finish();

    const uint32_t lastShown = Load32(light + 16), place = object + 32;
    const int32_t sinceShown = int32_t(now - lastShown);
    const uint32_t isNew = Load8(light + 3) == 0 || Load8(light + 2) == 0 ? 1 : 0;
    age = age < 0 ? 1 : age;
    const auto Moved = [&](uint32_t i) { return Single(LoadFloat(place + i * 4) - LoadFloat(light + kPlace + i * 4)); };
    const double moved = LengthXZY(Moved(0), Moved(1), Moved(2));
    const bool wasHidden = lastShown == kNone || sinceShown > 1;
    bool looksUp = false, hasMoved = false, atOnce = false;
    if (isNew == 0)
    {
        // The longer ago, the smaller the way after which the light is looked up again
        const double usual = LoadFloat(kUsualStep), least = LoadFloat(kLeastStep), frames = Single(double(age));
        const double step = Single(usual / (frames > one ? frames : one)), scaled = Single((step > least ? step : least) * size);
        if (moved > (scaled < least ? least : scaled) && age > 2)
            looksUp = hasMoved = true;
        if (!wasHidden)
        {
            Call(ctx, base, object_get_velocities, thing, velocity, 0u);
            if ((Load32(object + 4) & kIsStill) == 0 && LengthYXZ(velocity) < LoadFloat(kStandsStill))
            {
                atOnce = true;
                looksUp = hasMoved = false;
                Store8(light + 4, 1);
            }
        }
    }
    else
        looksUp = hasMoved = atOnce = true;
    if (isNew == 0 && looksUp && Load32(light + 12) != kNone && sinceShown < 2)
    {
        // Things far away have to wait only a short time, as they are cheap
        constexpr uint32_t kDistances[] = { 0x82000958, 0x82000B88, 0x82022BA4, 0x82033B90, 0x82022850 };  // 400, 200, 100, 50, 10
        constexpr int32_t kWaits[] = { 2, 5, 8, 15, 45, 60 };
        uint32_t i = 0;
        while (i < 5 && !(distance > LoadFloat(kDistances[i])))
            ++i;
        looksUp = age > kWaits[i];
    }
    if (hasMoved && wasHidden)
        atOnce = true;

    if (looksUp)
    {
        const uint32_t wanted = light + kWanted, to = light + kDirection;
        ctx.f1.f64 = LoadFloat(kTenth);
        Call(ctx, base, cluster_point_update_when_done, isFar, place);
        const uint32_t hasShown = Load8(light + 3);
        Store32(light + 12, now);
        if (True(Call(ctx, base, object_sample_light, thing, isNew, wanted, hasShown)))
        {
            Store8(light + 2, 1);
            Copy(light + kPlace, place, 12);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(to + i, -LoadFloat(wanted + 468 + i));
            if (LengthYXZ(to) < LoadFloat(kHundredth))
                Copy(to, kDownwards, 12);
            // Give the direction a length of 1
            Call(ctx, base, vector3d_normalize, to);
            const uint32_t isSmooth = Load8(light + 540);
            Store8(light + 4, 0);
            if (isSmooth == 0)
                atOnce = true;
        }
        now = Load32(kPictureNumber);
    }
    if ((!hasMoved || Load8(light + 2) == 0) && Load8(light + 4) != 0)
    {
        // The shown light is the wanted one already
        GetNearer(one);
        return Finish();
    }
    if (Load8(light + 3) == 0 || atOnce)
    {
        Copy(light + kShown, light + kDirection, 12);
        Call(ctx, base, memory_copy, light + kShown + 12, light + kWanted, 504u);
        Store32(light + 1116, Load32(light + 564));
        Store8(light + 4, 1);
        Store8(light + 3, 1);
        return Finish();
    }
    // Goes a part of the way to the wanted light: more if the thing is fast or small
    Call(ctx, base, object_get_velocities, thing, velocity, 0u);
    const double speed = WithinOne(Single(Single(LengthYXZ(velocity) - LoadFloat(kLeastSpeed)) * LoadFloat(kPerSpeed)));
    const double part = Single(WithinOne(Single(speed / (size > LoadFloat(kStandsStill) ? size : one))) * LoadFloat(kUsualStep));
    const double seconds = True(Call(ctx, base, game_in_progress)) ? double(LoadFloat(TlsSlot(ctx, kGameTime) + 16)) : one;
    const double fast = True(Call(ctx, base, game_is_playback)) ? double(LoadFloat(kGameSpeed)) : one;
    const double all = Single(Single(fast * seconds) * part), leastChange = LoadFloat(kLeastChange), much = all > leastChange ? all : leastChange;
    ctx.f1.f64 = all > leastChange ? WithinOne(all) : leastChange;
    Store8(light + 4, uint8_t(Call(ctx, base, light_approach, light + kShown + 12, light + kWanted)));
    const double nearer = Single(much * LoadFloat(kHalf) + LoadFloat(isFar + 12));
    StoreFloat(isFar + 12, nearer);
    if (nearer > one)
        StoreFloat(isFar + 12, one);
    ctx.f1.f64 = Single(much * LoadFloat(kTenth));
    Call(ctx, base, vector3d_approach, light + kShown, light + kDirection);
    now = Load32(kPictureNumber);
    Store8(light + 3, 1);
    return Finish();
})

// Draws the letters of a text: each one is a rectangle with its part of the picture that has all letters.
//   In:  r3 the text {+60 and +64 how large, +256 and +260 the point it turns around, +268 and +272 sine and cosine, +280 the font, +292
//        the letters, 28 bytes each, +2084 how many}, r4 the table of letters, r5 the color, r6 {x, y} how far it is moved
//   Out: r3 = 0 if a letter was missing
// (name unconfirmed)
H3_REPLACE_INT(82455A58, text_letters_draw, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCornerSize = 20, kLetterSize = 28;
    constexpr uint32_t kTwo = 0x820242D8, kMinusTwo = 0x82000ABC, kOrder[] = { 0, 1, 3, 1, 2, 3 };
    const uint32_t text = ctx.r3.u32, table = ctx.r4.u32, color = ctx.r5.u32, move = ctx.r6.u32;
    if ((color & 0xFF000000) == 0)
        return 1;  // nobody would see it
    GuestFrame frame(ctx, base, 8032);
    const uint32_t numberAt = frame.Address(0), corners = frame.Address(16), scaleAt = frame.Address(96), list = frame.Address(128);
    const uint32_t font = Load32(text + 280);
    const double size = Single(LoadFloat(text + 64) * LoadFloat(text + 60)), sine = LoadFloat(text + 268), cosine = LoadFloat(text + 272);
    // How much the picture is stretched on this screen
    Call(ctx, base, screen_update_aspect_scale);
    Store64(scaleAt, Load64(kPictureScale));

    // The window on the screen {top, left, bottom, right}
    const uint32_t camera = Load32(kViewNow);
    int32_t top = 0, left = 0, bottom, right;
    if (camera == 0)
    {
        bottom = int16_t(Load32(kScreenWidth + 4));
        right = int16_t(Load32(kScreenWidth));
    }
    else
    {
        top = Short(camera + 52);
        left = Short(camera + 54);
        bottom = Short(camera + 56);
        right = Short(camera + 58);
    }
    const double one = LoadFloat(kOne), two = LoadFloat(kTwo), half = LoadFloat(kHalf), zero = LoadFloat(kZero);
    const double perWidth = Single(one / Single(double(right - left))), perHeight = Single(one / Single(double(bottom - top)));
    uint32_t triangles = 0;
    for (int32_t i = 0; i < int32_t(Load32(text + 2084)); ++i)
    {
        const uint32_t letter = text + 296 + uint32_t(i) * kLetterSize;  // {-4 which, +0 x, y, +8 u, v, +16 width, height}
        // Is the letter's picture there? If one is missing, nothing is drawn this time
        if (!True(Call(ctx, base, resource_table_get, table, font, Load32(letter - 4), 1u, 0u, numberAt)))
            return 0;
        const uint32_t entry = kLetters + Load32(numberAt) * 20;
        const double width = LoadFloat(letter + 16), height = LoadFloat(letter + 20);
        // Its rectangle on the screen, and the one in the picture with all letters
        const double x0 = Single(LoadFloat(move) * size + LoadFloat(letter)), y0 = Single(LoadFloat(move + 4) * size + LoadFloat(letter + 4));
        const double x1 = Single(width * size + x0), y1 = Single(height * size + y0);
        const double u0 = Single(Single(double(Short(entry + 16))) + LoadFloat(letter + 8));
        const double v0 = Single(Single(double(Short(entry + 18))) + LoadFloat(letter + 12));
        const double u1 = Single(u0 + width), v1 = Single(v0 + height), perU = LoadFloat(kLetterPixel), perV = LoadFloat(kLetterPixel + 4);
        double x[4] = { x0, x1, x1, x0 };
        double y[4] = { y0, y0, y1, y1 };
        const double u[4] = { u0, u1, u1, u0 };
        const double v[4] = { v0, v0, v1, v1 };
        // Turn the four corners around a point
        if (sine != zero)
        {
            const double aroundX = LoadFloat(text + 256), aroundY = LoadFloat(text + 260);
            for (uint32_t j = 0; j < 4; ++j)
            {
                const double dx = Single(x[j] - aroundX), dy = Single(y[j] - aroundY);
                y[j] = Single(aroundY + Single(dy * cosine + Single(dx * sine)));
                x[j] = Single(aroundX + Single(dx * cosine - Single(dy * sine)));
            }
        }
        for (uint32_t j = 0; j < 4; ++j)
        {
            const uint32_t corner = corners + j * kCornerSize;
            StoreFloat(corner, x[j]);
            StoreFloat(corner + 4, y[j]);
            StoreFloat(corner + 8, Single(u[j] * perU));
            StoreFloat(corner + 12, Single(v[j] * perV));
            // A corner: {x, y, where in the picture of letters (0 to 1), color}
            Store32(corner + 16, color);
        }
        Call(ctx, base, vertices_scale, corners, 4u, scaleAt);

        // From pixels to the graphics chip's own places, from -1 to 1 and upwards
        const double moveX = Single(Single(Single(double(left)) * perWidth) * LoadFloat(kMinusTwo));
        const double moveY = Single(Single(Single(double(top)) * perHeight) * two);
        const double scaleX = Single(perWidth * two), scaleY = Single(perHeight * two);
        for (uint32_t j = 0; j < 4; ++j)
        {
            const uint32_t corner = corners + j * kCornerSize;
            const double px = Single(Single(Real(corner) * Real(kPictureZoomX) + Real(kPictureMoveX)) - half);
            const double py = Single(Single(Real(kPictureZoomX + 4) * Real(corner + 4) + Real(kPictureMoveX + 4)) - half);
            StoreFloat(corner, Single(Single(px * scaleX - one) + moveX));
            StoreFloat(corner + 4, Single(moveY - Single(py * scaleY - one)));
        }
        // Two triangles
        for (uint32_t j = 0; j < 6; ++j)
            Copy(list + (uint32_t(i) * 6 + j) * kCornerSize, corners + kOrder[j] * kCornerSize, kCornerSize);
        triangles += 2;
    }
    if (triangles != 0)
        Call(ctx, base, device_draw_depth_triangles, list, triangles);
    return 1;
})

// Finds the two numbers that the shader of a trail needs in the list of its material.
//   In:  r3 where to put them (see FindNumbers), r4 the list
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82462568, trail_shader_find_numbers, {
    FindNumbers(ctx.r3.u32, ctx.r4.u32, 0x82024C94, 0x82024C78);
    return ctx.r3.u32;
})

// The same for a beam of light that seems to have a volume.
//   In:  r3 where to put them (see FindNumbers), r4 the list
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82464008, light_volume_shader_find_numbers, {
    FindNumbers(ctx.r3.u32, ctx.r4.u32, 0x82024BF8, 0x82024BD8);
    return ctx.r3.u32;
})
