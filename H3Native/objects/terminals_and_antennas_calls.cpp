// The terminals: the hidden screens in the campaign that tell a story. And antennas, which are drawn as a row of small pictures along a
// curve that swings like a spring.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/menu_names.h"

#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(823648E0, terminal_begin_reading);
H3_GAME_FUNCTION(82364BC8, terminal_end_reading);
H3_GAME_FUNCTION(82365E38, terminal_is_unread);
H3_GAME_FUNCTION(82365EA8, screen_float_begin_drift);
H3_GAME_FUNCTION(82366018, screen_float_begin_return);
H3_GAME_FUNCTION(82366250, terminal_get_switch);
H3_GAME_FUNCTION(82366298, terminal_note_read);
H3_GAME_FUNCTION(82367C28, physics_body_get_spring_vectors);
H3_GAME_FUNCTION(82367D40, sprite_scale_get);
H3_GAME_FUNCTION(82367E58, antenna_draw);
H3_GAME_FUNCTION(824679B8, sprite_draw_in_world);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82495F20, terminal_get_number_real);
H3_GAME_FUNCTION(82496C30, terminal_screen_set_mode);
H3_GAME_FUNCTION(82497108, terminal_show_page);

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
    constexpr uint32_t kTerminalScreen = menu::kTerminalScreen;     // the name of the terminals' screen
    constexpr uint32_t kSeenTerminals = 212;  // which terminals have been read: a bit for each
    constexpr double kPi = 3.1415927410125732;

    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }

    // How many ticks some seconds are, rounded
    int32_t Ticks(uint32_t clock, double seconds) { return ppc::Fctiwz(Single(double(Short(clock + 4)) * seconds + 0.5)); }

    double Fraction(double part, double whole) { return Single(part / whole); }

    // The cover of a terminal begins to open or close, if it doesn't do so yet
    //   data: the terminal {.., +600 1: open, +602 for how many ticks, +604 of how many}
    void MoveCover(uint32_t data, uint32_t open, uint32_t ticks)
    {
        if (Load8(data + 600) == open)
            return;
        Store8(data + 600, open);
        Store16(data + 604, ticks);
        Store16(data + 602, 0);
    }

    // 0 to 1; a number that isn't one becomes 0
    double Clamped(double value) { return !(value > 0.0) ? 0.0 : !(value < 1.0) ? 1.0 : value; }

    // The part of a number behind the point. The pattern on the screen moves by it, and begins again at 1
    double Behind(PPCContext& ctx, uint8_t* base, double value)
    {
        ctx.f1.f64 = value;
        ctx.f2.f64 = 1.0;
        Call(ctx, base, game_fmod);
        const double rest = Single(ctx.f1.f64);
        return rest < 0.0 ? Single(rest + 1.0) : rest;
    }

    // Shows the text and buttons of a terminal on its screen
    void ShowTerminalText(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        // parts of the screen
        constexpr uint32_t kWaiting = menu::kMain, kText = menu::kStartIcon, kTitle = menu::kTerminalsImages;
        constexpr uint32_t kPictures = 0x820247E4, kLines = 0x820247F0, kOther = 0x82024714;            // names of more parts
        constexpr uint32_t kTitles = 0x8272FDF8;                                                        // eight texts
        constexpr uint32_t kStateShown = 3, kTextSize = 56, kLevels = 4;
        // The text depends on how hard the game is set
        const uint32_t game = TlsSlot(ctx, kGame), definition = Definition(Data(ctx, Load32(screen + 6792)));
        const int32_t level = Load32(game + 16) == 1 ? Short(game + 332) : 1;
        const uint32_t text = level >= 0 && level < int32_t(kLevels) ? definition + 496 + uint32_t(level) * kTextSize : 0;
        Store32(screen + 6800, kStateShown);
        Store16(screen + 6796, 0);
        Store16(screen + 6804, 0);
        Call(ctx, base, terminal_show_page, screen, 0u);
        Store16(screen + 6810, uint32_t(Ticks(TlsSlot(ctx, kGameTime), 1.0)));

        const auto Find = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, screen, kind, name); };
        const auto Show = [&](uint32_t part, bool shown) { Call(ctx, base, widget_set_visible, part, shown ? 1u : 0u); };
        Show(Find(0, kWaiting), false);
        const uint32_t words = Find(1, kText);
        const uint32_t shown = text != 0 ? Load16(text + 34) : 0;  // a bit for each part that this text uses
        if (words != 0)
            Show(words, true);
        for (uint32_t i = 0; i < 3; ++i)
            if (const uint32_t part = Find(3, Load32(kPictures + i * 4)); part != 0)
                Show(part, (shown >> i & 1) != 0);
        for (uint32_t i = 0; i < 10; ++i)
            if (const uint32_t part = Find(1, Load32(kLines + i * 4)); part != 0)
                Show(part, (shown & 0x3F8 & 1u << i) != 0);
        for (uint32_t i = 0; i < 5; ++i)
            if (const uint32_t part = Find(3, Load32(kOther + i * 4)); part != 0)
                Show(part, false);
        if (text == 0)
            return;
        const uint32_t title = Find(1, kTitle);
        if (title == 0)
            return;
        const uint32_t which = Load16(text + 38);
        if (which == 0xFFFF)
            Show(title, false);
        else if (which < 8)
        {
            Call(ctx, base, csstrncpy, title + 596, Load32(kTitles + which * 4), 256u);
            Store8(title + 588, 0);
            Store32(title + 592, 0);
            Show(title, true);
        }
    }

    // One tick of what a terminal shows
    //   mode: what it does now; gives what it does next
    enum TerminalMode : uint32_t { kOff = 0, kPattern = 1, kOpening = 2, kReading = 3, kClosing = 4, kReadAgain = 5 };
    uint32_t UpdateTerminalMode(PPCContext& ctx, uint8_t* base, uint32_t terminal, uint32_t screen, uint32_t mode)
    {
        constexpr uint32_t kDim = 0x8273C0B0, kDimLeast = 0x8203CD2C;  // how bright the screen is while the cover is closed: 0.666
        constexpr uint32_t kScreenPart = 0x82035F08, kTold = 8;
        const uint32_t data = Data(ctx, terminal), definition = Definition(data), clock = TlsSlot(ctx, kGameTime);
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        const auto Random = [&] { return double(NextRandom(seed) >> 16); };
        const auto IsClosed = [&] { return True(Call(ctx, base, terminal_get_switch, terminal)); };
        // A new way for the pattern on the screen to move: at some speed, for some seconds
        const auto NewWay = [&](double seconds, double speed, double pause) {
            ctx.f1.f64 = seconds;
            ctx.f2.f64 = speed;
            ctx.f3.f64 = pause;
            Call(ctx, base, screen_float_begin_drift, terminal);
        };
        const auto StopPattern = [&](double seconds) {
            ctx.f1.f64 = seconds;
            Call(ctx, base, screen_float_begin_return, terminal);
        };
        const double toUnit = Real(kRandomToUnit);
        const bool moves = Load8(data + 616) != 0, arrived = Load8(data + 617) != 0, stops = Load8(data + 640) != 0;
        const auto SetDim = [&] { StoreFloat(data + 576, Single(Real(data + 596) * Real(kDim) + Real(kDimLeast))); };
        switch (mode)
        {
        case kOff:
            MoveCover(Data(ctx, terminal), 0, uint32_t(Ticks(clock, 1.0)));
            break;
        case kPattern:
            if (Short(data + 560) < Ticks(clock, 4.0))
            {
                if (!moves || arrived)
                {
                    const double seconds = Single(Random() * toUnit + 2.5);
                    NewWay(seconds, Single(Single(Random() * toUnit) * Real(0x82022DB8) + Real(0x82022DBC)), 0.0);  // 0.1 to 0.5
                }
            }
            else if (arrived)
            {
                if (!stops)
                    StopPattern(Single(Random() * toUnit + 2.5));
                else  // now the terminal can be read. Was it read before?
                {
                    const uint32_t seen = uint32_t(int32_t(Short(TlsSlot(ctx, tls::kPlayersGlobals) + kSeenTerminals)));
                    return (ShiftBit(uint32_t(Short(definition + 408) - 1)) & seen) != 0 ? kReadAgain : kOpening;
                }
            }
            break;
        case kOpening:
            MoveCover(Data(ctx, terminal), 1, uint32_t(Ticks(clock, 1.5)));
            Store8(data + 616, 0);
            if (IsClosed() && screen != 0)
                Call(ctx, base, terminal_screen_set_mode, screen, 1u);
            // After 20 seconds the reader is told that there is more
            if ((Load16(data + 552) & kTold) == 0 && Short(data + 560) > Ticks(clock, 20.0))
            {
                const uint32_t sound = Load32(definition + 492), place = Load32(kScreenPart);
                if (sound != kNone)
                {
                    ctx.f1.f64 = 1.0;
                    Call(ctx, base, scripted_sound_play, sound, terminal, 0u, place, place, kNone, 0u);
                }
                mode = kReading;
            }
            StoreFloat(data + 572, 0.0);
            SetDim();
            break;
        case kReading:
        {
            double seconds = 10.0;
            if (screen != 0)
            {
                Call(ctx, base, terminal_screen_set_mode, screen, 2u);
                Call(ctx, base, terminal_get_number_real, screen);
                seconds = Single(ctx.f1.f64 + 4.0);
            }
            StoreFloat(data + 572, 1.0);
            StoreFloat(data + 576, Real(kDim));
            const bool unread = True(Call(ctx, base, terminal_is_unread, terminal));
            const int32_t shownFor = Short(data + 560);
            const double ticks = double(Short(clock + 4));
            if (unread)
                return shownFor > ppc::Fctiwz(Single(ticks * seconds + 0.5)) ? kClosing : mode;
            if (shownFor > ppc::Fctiwz(Single(Single(ticks * seconds) * 0.5 + 0.5)))
            {
                Store16(data + 552, uint32_t(Load16(data + 552)) | kTold);
                return kOpening;
            }
            break;
        }
        case kClosing:
        {
            if (screen != 0)
                Call(ctx, base, terminal_screen_set_mode, screen, 0u);
            MoveCover(Data(ctx, terminal), 0, uint32_t(Ticks(clock, 1.0)));
            if (!IsClosed())
            {
                if (Load8(data + 616) == 0)
                    NewWay(5.0, 6.0, 4.0);
                else if (Load8(data + 617) != 0)
                {
                    if (Load8(data + 640) == 0)
                        StopPattern(5.0);
                    else
                    {
                        Call(ctx, base, terminal_note_read, terminal);  // note that it has been read
                        mode = kReadAgain;
                    }
                }
            }
            // It gets darker while the cover closes
            const double light = Real(data + 596);
            StoreFloat(data + 572, light);
            StoreFloat(data + 576, Single(Single(Single(1.0 - light) + 1.0) * Real(kDim)));
            break;
        }
        case kReadAgain:
            MoveCover(Data(ctx, terminal), 1, uint32_t(Ticks(clock, 1.5)));
            Store8(data + 616, 0);
            if (IsClosed())
            {
                if (screen != 0 && Load32(screen + 6800) != 3)
                    ShowTerminalText(ctx, base, screen);
                Store8(data + 668, 1);
            }
            SetDim();
            break;
        }
        return mode;
    }

    // Moves the pattern on the screen of a terminal by one tick
    //   data: the terminal {.., +580 speed (two numbers), +588 place, .., +616 moves it, +617 has it arrived, +618 for how many ticks, +620
    //         of how many, +622 ticks to wait at the end, +624 speed at the end, +632 speed at the beginning, +640 stops it at a place,
    //        +644  place at the beginning, +652 and +660 numbers for the curve to that place}
    void MovePattern(const PPCContext& ctx, uint32_t data)
    {
        const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
        const int32_t before = Short(data + 618), ticks = Short(data + 620);
        const auto At = [&](uint32_t at, uint32_t i) { return Real(data + at + i * 4); };
        if (before < ticks)
        {
            const int32_t now = int16_t(before + 1);
            Store16(data + 618, uint32_t(now));
            if (Load8(data + 640) != 0)
            {
                // Along a curve: place = begin + speed * t + a * t^2 + b * t^3, and the speed that belongs to it
                const double t = Single(tick * double(now)), t2 = Single(t * t), t3 = Single(t2 * t);
                for (uint32_t i = 0; i < 2; ++i)
                {
                    const double a = At(652, i), b = At(660, i), begin = At(632, i);
                    const double way = Single(a * t2 + Single(b * t3 + Single(begin * t)));
                    const double faster = Single(Single(b * t2) * 3.0 + Single(Single(a * t) * 2.0));
                    StoreFloat(data + 580 + i * 4, Single(faster + begin));
                    StoreFloat(data + 588 + i * 4, Single(way + At(644, i)));
                }
            }
            else
            {
                const double share = Fraction(double(now), double(ticks));
                for (uint32_t i = 0; i < 2; ++i)
                    StoreFloat(data + 580 + i * 4, Single(Single(At(624, i) - At(632, i)) * share + At(632, i)));
            }
        }
        else
        {
            Copy(data + 580, data + 624, 8);
            if (Short(data + 622) > 0)
                Store16(data + 622, uint32_t(Load16(data + 622)) - 1);
            if (Short(data + 622) <= 0)
                Store8(data + 617, 1);
        }
        for (uint32_t i = 0; i < 2; ++i)
            StoreFloat(data + 588 + i * 4, Single(At(580, i) * tick + At(588, i)));
    }
}

// One tick of a terminal in the campaign: whether somebody reads it, its cover, the pattern on it, its light, and its screen.
//   In:  r3 terminal
//   Out: r3 = 1: it must not be put to rest
// (name unconfirmed)
H3_REPLACE_INT(82364D08, terminal_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Whether somebody reads it: nobody, the camera goes to it, the screen is open
    constexpr uint32_t kNobody = 0, kBegins = 1, kReads = 2;
    constexpr uint32_t kScreenFunctions = 0x820437DC;
    const uint32_t terminal = ctx.r3.u32, data = Data(ctx, terminal);
    GuestFrame frame(ctx, base, 368);
    const uint32_t clock = TlsSlot(ctx, kGameTime);
    const auto SetUse = [&](uint32_t use) {
        Store16(data + 554, use);
        Store16(data + 556, 0);
    };

    const uint32_t use = Load16(data + 554);
    bool changed = false;
    if (use == kNobody && (Load16(data + 552) & 1) != 0)
    {
        Call(ctx, base, terminal_begin_reading, terminal);  // somebody wants to read it
        changed = true;
        SetUse(kBegins);
    }
    else if (use == kBegins && Short(data + 556) > Ticks(clock, 4.0))
    {
        // Open the screen
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 64u);
        if (memory != 0)
        {
            const uint32_t screen = Call(ctx, base, screen_request_construct, memory, kTerminalScreen, 255u, 4u, menu::kTopMost);
            Store32(screen + 60, terminal);
            Store32(screen, kScreenFunctions);
            Call(ctx, base, menu_message_post, screen);
        }
        const uint32_t input = TlsSlot(ctx, tls::kPlayerControlGlobals);
        Store32(input, Load32(input) & ~0x04000000u);
        changed = true;
        SetUse(kReads);
    }
    else if (use == kReads && Short(data + 556) > 5 && (Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic)) >> 26 & 1) != 0)
    {
        Call(ctx, base, terminal_end_reading, terminal);  // the reader goes away
        changed = true;
        SetUse(kNobody);
    }
    if (!changed && Short(data + 556) < 0x7FFF)
        Store16(data + 556, uint32_t(Load16(data + 556)) + 1);

    // How bright the terminal is
    constexpr uint32_t kDim = 0x8273C0B0, kDimLeast = 0x8203CD2C;
    const int32_t usedFor = Short(data + 556);
    switch (Load16(data + 554))
    {
    case 0:
    {
        double bright = 0.0;
        if (Real(data + 568) > 0.0)
        {
            const int32_t ticks = int16_t(Ticks(clock, 2.0));
            if (usedFor <= ticks)
                bright = Single(1.0 - Fraction(double(usedFor), double(ticks)));
        }
        StoreFloat(data + 568, bright);
        StoreFloat(data + 576, 0.0);
        break;
    }
    case 1:
    {
        const double bright = Fraction(double(usedFor), double(Ticks(clock, 4.0)));
        StoreFloat(data + 568, bright);
        StoreFloat(data + 576, Single(Single(1.0 - bright) * Real(kDim) + Real(kDimLeast)));
        break;
    }
    case 2:
        StoreFloat(data + 568, 1.0);
        break;
    }

    // What it shows. When that changes, the new thing begins in the same tick
    const uint32_t screen = Call(ctx, base, slot_list_find_last, kMenus, 4u, kTerminalScreen);
    for (;;)
    {
        const uint32_t mode = Load16(data + 558), next = UpdateTerminalMode(ctx, base, terminal, screen, mode);
        if (next == mode)
            break;
        Store16(Data(ctx, terminal) + 558, next);
        Store16(Data(ctx, terminal) + 560, 0);
    }
    if (Short(data + 560) < 0x7FFF)
        Store16(data + 560, uint32_t(Load16(data + 560)) + 1);

    // The pattern moves while the terminal is used
    if (Load16(data + 554) == kBegins || Load16(data + 554) == kReads)
    {
        MovePattern(ctx, data);
        const double x = Behind(ctx, base, Real(data + 588)), y = Behind(ctx, base, Real(data + 592));
        StoreFloat(data + 588, Clamped(x));
        StoreFloat(data + 592, Clamped(y));
    }
    else
        Copy(data + 580, kZeroVector, 8);

    // The cover: how far it is open, and how large and bright the light behind it is
    double open;
    const bool opens = Load8(data + 600) != 0;
    if (Short(data + 602) < Short(data + 604))
    {
        const int32_t now = int16_t(Load16(data + 602) + 1);
        Store16(data + 602, uint32_t(now));
        open = Fraction(double(now), double(Short(data + 604)));
        if (!opens)
            open = Single(1.0 - open);
    }
    else
        open = opens ? 1.0 : 0.0;
    ctx.f1.f64 = Single(open * kPi);
    Call(ctx, base, math_cosine);  // cos
    const double cosine = Single(ctx.f1.f64);
    StoreFloat(data + 612, Single(1.0 - open * 0.25));
    StoreFloat(data + 608, open);
    StoreFloat(data + 596, Single(Single(1.0 - cosine) * 0.5));
    StoreFloat(data + 568, Clamped(Real(data + 568)));
    return 1;
})

// Gives one of the numbers by which a terminal's looks are driven, such as how bright its screen is.
//   In:  r3 terminal, r4 the number's name, r6 where to put it (0 to 1), r7 where to put 1 if it is more than 0 (a byte)
//   Out: r3 = 1, or 0 if a terminal has no such number
// (name unconfirmed)
H3_REPLACE_INT(82366430, terminal_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The names have numbers that follow each other
    enum : uint32_t { kError = 1002, kActivation, kLayer0X, kLayer0Y, kLayer1X, kLayer1Y, kHexes, kOverlay, kReadingMode, kFrameColor,
        kScrollSpeed };
    constexpr uint32_t kSharedX = 0x8319A468, kSharedY = 0x8319A46C;          // the same for all terminals
    constexpr uint32_t kFastest = 0x82000B5C;                                 // 1/6
    const uint32_t data = Data(ctx, ctx.r3.u32), name = ctx.r4.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32;
    double value = 0.0;
    switch (name)
    {
    case kError: value = Real(data + 572); break;
    case kActivation: value = Real(data + 568); break;
    case kLayer0X: value = Real(data + 588); break;
    case kLayer0Y: value = Real(data + 592); break;
    case kLayer1X: value = Real(kSharedX); break;
    case kLayer1Y: value = Real(kSharedY); break;
    case kHexes:
        value = Real(data + 568);
        if (value > Real(data + 612))
            value = Real(data + 612);
        break;
    case kOverlay: value = Real(data + 608); break;
    case kReadingMode: value = Real(data + 596); break;
    case kFrameColor: value = Real(data + 576); break;
    case kScrollSpeed:
    {
        // How fast the pattern moves
        const double x = Real(data + 580), y = Real(data + 584);
        value = Single(Single(std::sqrt(Single(x * x + Single(y * y)))) * Real(kFastest));
        break;
    }
    default: return 0;
    }
    value = Clamped(value);
    StoreFloat(valueAt, value);
    Store8(isOnAt, value > 0.0 ? 1u : 0u);
    return 1;
})

// Draws an antenna, unless it is hidden.
//   In:  r3 not used, r4 (2 bytes) number of the antenna
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823676A8, antenna_draw_if_visible, {
    const uint32_t antenna = TlsElement(ctx, tls::kAntennas, ctx.r4.u32, 100);
    if (Load8(antenna + 4) != 0)
        return antenna;
    return Call(ctx, base, antenna_draw, antenna, TagData(Load32(antenna + 8)));
})

// Draws an antenna: a curve from the place where it is fastened to its tip, as a row of small pictures between its points.
//   In:  r3 antenna, r4 its description {.., +16 the pictures, .., +64 how many points, +68 the points}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82367E58, antenna_draw, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPointSize = 64;  // a point: {.., +12 color, .., +16 .., +48 how far along the curve it is (0 to 1), ..}
    const uint32_t antenna = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 256);
    if (Load32(description + 64) == 0)
        return antenna;
    const uint32_t from = frame.Address(16), now = frame.Address(32), way = frame.Address(80);
    const uint32_t beginWayAt = frame.Address(64), endWayAt = frame.Address(48);
    uint32_t springVectors = Call(ctx, base, physics_body_get_spring_vectors, antenna, now, way, beginWayAt, endWayAt);
    Copy(from, now, 12);
    // The two ends of the curve, and which way it goes there
    double begin[3];
    double end[3];
    double beginWay[3];
    double endWay[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        begin[i] = Real(now + i * 4);
        end[i] = Real(way + i * 4);
        beginWay[i] = Real(beginWayAt + i * 4);
        endWay[i] = Real(endWayAt + i * 4);
    }
    for (int32_t i = 0; i < int32_t(Load32(description + 64)); i = int16_t(i + 1))
    {
        const uint32_t point = Load32(description + 68) + uint32_t(i) * kPointSize;
        // How much of each of the four counts here (a Hermite curve)
        const double t = Real(point + 48), t2 = Single(t * t), t3 = Single(t2 * t);
        const double ofEnd = Single(Single(Single(3.0 - t * 2.0) * t) * t);
        const double ofBegin = Single(Single(t3 * 2.0 - Single(t2 * 3.0)) + 1.0);
        const double ofBeginWay = Single(Single(t3 - t2 * 2.0) + t), ofEndWay = Single(t3 - t2);
        const auto Along = [&](uint32_t axis) {
            return Single(end[axis] * ofEnd +
                Single(begin[axis] * ofBegin + Single(endWay[axis] * ofEndWay + Single(beginWay[axis] * ofBeginWay))));
        };
        const double x = Along(0), y = Along(1);
        // The original adds up the third number in another order, which can change its last digit
        const double height = Single(beginWay[2] * ofBeginWay + Single(begin[2] * ofBegin));
        const double z = Single(endWay[2] * ofEndWay + Single(end[2] * ofEnd + height));
        StoreFloat(now, x);
        StoreFloat(now + 4, y);
        StoreFloat(now + 8, z);
        const double wayX = Single(x - Real(from)), wayY = Single(y - Real(from + 4)), wayZ = Single(z - Real(from + 8));
        StoreFloat(way, wayX);
        StoreFloat(way + 4, wayY);
        StoreFloat(way + 8, wayZ);

        // The picture from the last point to this one
        const double length = Single(std::sqrt(Single(wayX * wayX + Single(wayZ * wayZ + Single(wayY * wayY)))));
        ctx.f1.f64 = length;
        springVectors = Call(ctx, base, sprite_scale_get, description, uint32_t(i));
        const double size = ctx.f1.f64;
        if (size > 0.0)
        {
            Store32(frame.Address(4), 0);
            Store32(frame.Address(12), point + 16);
            ctx.f1.f64 = 0.0;
            ctx.f2.f64 = size;
            springVectors = Call(ctx, base, sprite_draw_in_world, Load32(description + 16), 1u, Load16(point + 12), 0u, from, way);
        }
        Copy(from, now, 12);
    }
    return springVectors;
})
