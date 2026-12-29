// Curves that begin and end softly, colors that change, hints for the player, and memory for objects: what is thrown away first when it gets short.
// Also which part of a body a joint holds, sounds of two objects that rub, and how far the nearest player is away.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820EDE70, stopwatch_start);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(82115610, object_touch_find_effects);
H3_GAME_FUNCTION(82115848, kind_get_factor);
H3_GAME_FUNCTION(82118DD8, hud_set_user_text);
H3_GAME_FUNCTION(82134408, output_user_get_prompt);
H3_GAME_FUNCTION(82219F60, stopwatch_take);
H3_GAME_FUNCTION(82224338, user_both_bits_set);
H3_GAME_FUNCTION(822243B8, user_hint_is_useful);
H3_GAME_FUNCTION(82225308, user_hint_was_followed);
H3_GAME_FUNCTION(82225D50, hint_note_followed);
H3_GAME_FUNCTION(82247E50, property_lists_get_pair);
H3_GAME_FUNCTION(8231B998, object_detach);
H3_GAME_FUNCTION(82320800, object_memory_compact);
H3_GAME_FUNCTION(82363190, recycling_groups_make);
H3_GAME_FUNCTION(823638B8, recycling_groups_collect_sorted);  // places_collect_sorted
H3_GAME_FUNCTION(82363A60, objects_memory_get_pressure_flags);
H3_GAME_FUNCTION(82363B90, object_budget_flags_get);
H3_GAME_FUNCTION(82363E90, garbage_remove_one);
H3_GAME_FUNCTION(82364208, recycling_areas_update);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    constexpr uint32_t kUserSize = 532;  // what the game shows to each player at this console

    // Gives the first player's place at this console, beginning from any, that somebody plays on; or -1
    uint32_t FirstUser(PPCContext& ctx)
    {
        for (uint32_t i = 0; i < 4; ++i)
            if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + i * 4) != kNone)
                return i;
        return kNone;
    }

    // Colors are four bytes {how solid, red, green, blue}. Mixes two of them, 0 the first one .. 1 the second one
    uint32_t MixColors(uint32_t first, uint32_t second, double part)
    {
        const double rest = Single(Real(kOne) - part);
        uint32_t mixed = 0;
        for (int32_t shift = 24; shift >= 0; shift -= 8)
        {
            const double a = double(first >> shift & 0xFF), b = double(second >> shift & 0xFF);
            const double value = Single(a * rest + Single(b * part));
            mixed = mixed << 8 | (uint32_t(objects::TruncateToInt32(Single(value + Real(kHalf)))) & 0xFF);
        }
        return mixed;
    }
}

// Tells how far something has come that moves from one place to another in a given time, in one of four ways: begin and end softly, or only end
// softly.
//   In:  r3 {seconds so far, +4 seconds in all, +8 way, 1 to 4}
//   Out: f1 = 0 (at the beginning) to 1 (at the end)
// (name unconfirmed)
H3_REPLACE_FLOAT(8210FB00, eased_movement_get_part, {
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kSix = 0x820397E4, kTen = 0x82022850, kFifteen = 0x82022BBC;
    enum : uint32_t { kSoft = 1, kVerySoft = 2, kSoftEnd = 3, kVerySoftEnd = 4 };
    const uint32_t movement = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), all = Real(movement + 4);
    // No time at all: still at the beginning
    if (all == zero)
        return zero;
    // How much of the time is over
    // How much of the time is over; then bent into a curve
    double part = all > Real(kAlmostNothing) ? Single(Real(movement) / all) : zero;
    switch (Load16(movement + 8))
    {
    case kSoft:
    {
        const double square = Single(part * part), cube = Single(square * part);
        part = Single(square * Real(kThree) - Single(cube * Real(kTwo)));
        break;
    }
    case kVerySoft:
    {
        const double cube = Single(Single(part * part) * part), fourth = Single(cube * part), fifth = Single(fourth * part);
        part = Single(cube * Real(kTen) + Single(fifth * Real(kSix) - Single(fourth * Real(kFifteen))));
        break;
    }
    case kSoftEnd:
    {
        const double rest = Single(part - one);
        part = Single(-(rest * rest - one));
        break;
    }
    case kVerySoftEnd:
    {
        const double rest = Single(one - part);
        part = Single(-(Single(rest * rest) * rest - one));
        break;
    }
    default:
        break;
    }
    if (!(part > zero))
        return zero;
    return part < one ? part : one;
})

// Takes an object off from the one that carries it. Its kind may have its own way to do so, such as a weapon that is dropped.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82110A98, objects_detach, {
    constexpr uint32_t kLayers = 172, kOnDetach = 112;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 32);
    if (Load32(data + 16) != kNone)
    {
        // An object's kind is described in layers, from the most general one on. The first one that has a function for it is asked
        uint32_t layer = Load32(kObjectTypes + uint32_t(int32_t(int8_t(Load8(data + 154)))) * 4) + kLayers;
        while (Load32(layer) != 0 && Load32(Load32(layer) + kOnDetach) == 0)
            layer += 4;
        if (Load32(layer) != 0)
            CallIndirect(ctx, base, Load32(Load32(layer) + kOnDetach), object);
    }
    if (Load32(data + 16) != kNone)
        Call(ctx, base, object_detach, object);
    return ctx.r3.u32;
})

// Throws objects away when their memory gets short: weapons that lie around, bodies, and others that nobody would miss. It looks through ten lists in
// the order of their importance, until enough is free.
//   In:  r3 0: only if memory is short; 1 and 2: always, and what (bodies, or all)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82112990, objects_collect_garbage, {
    constexpr uint32_t kListSize = 0x1400, kAtOnce = 512, kShortOf = 0xF, kShortOfMemory = 1;
    // {short of what, which list, function to begin, function to throw one away, what for} ..
    constexpr uint32_t kSteps = 0x8273CB3C, kStepSize = 24, kStepCount = 10;
    const uint32_t mode = ctx.r3.u32;
    GuestFrame frame(ctx, base, 10880);
    const uint32_t goesOn = frame.Address(0), shortOf = frame.Address(4), timer = frame.Address(16), removed = frame.Address(48);
    const uint32_t lists = frame.Address(560);
    Store8(lists, 0);
    Store32(lists + 4, 0);
    // Whatever the memory looks like
    if (mode != 0)
    {
        Call(ctx, base, recycling_groups_make, lists);
        Call(ctx, base, recycling_groups_collect_sorted, lists);
        const uint32_t which = mode == 1 ? 1 : mode == 2 ? 3 : 0;
        uint32_t count = 0;
        Store8(goesOn, 1);
        do
        {
            count += Call(ctx, base, garbage_remove_one, which, lists, kListSize, goesOn);
            Store8(goesOn, count != 0 ? Load8(goesOn) & 1u : 0u);
        } while (Load8(goesOn) != 0);
        // All is well
        return Call(ctx, base, recycling_areas_update, lists);
    }

    // Is anything short?
    Call(ctx, base, objects_memory_get_pressure_flags, shortOf);
    const uint32_t shortAtFirst = Load32(shortOf);
    if ((shortAtFirst & kShortOf) == 0)
        return Call(ctx, base, recycling_areas_update, lists);
    const auto JoinFreeMemory = [&] { Call(ctx, base, object_memory_compact); };
    if ((shortAtFirst & kShortOfMemory) != 0)
        JoinFreeMemory();
    // Perhaps that was enough already
    Call(ctx, base, object_budget_flags_get, shortOf, shortAtFirst);
    uint32_t shortNow = Load32(shortOf);
    uint32_t count = 0;
    for (uint32_t i = 0; i < kStepCount && (shortNow & kShortOf) != 0; ++i)
    {
        const uint32_t step = kSteps + i * kStepSize;
        // This step wouldn't help with what is short
        if ((shortNow & Load32(step)) == 0)
            continue;
        Call(ctx, base, stopwatch_start, timer);
        Call(ctx, base, stopwatch_take, timer);
        const uint32_t which = Load32(step + 4), list = which < 2 ? lists + which * kListSize : 0;
        if (const uint32_t begin = Load32(step + 8); begin != 0)
            CallIndirect(ctx, base, begin, Load32(step + 16), list, kListSize);

        // One after the other. After each sixteenth the free pieces of memory are pushed together
        bool isOpen = false;
        Store8(goesOn, (shortNow & Load32(step)) != 0 ? 1 : 0);
        while (Load8(goesOn) != 0)
        {
            const uint32_t thrown = CallIndirect(ctx, base, Load32(step + 12), Load32(step + 16), list, kListSize, goesOn, removed, kAtOnce);
            count += thrown;
            Store8(goesOn, thrown != 0 ? Load8(goesOn) & 1u : 0u);
            if (thrown != 0)
            {
                isOpen = true;
                if (int32_t(count) % 16 == 0 && (shortNow & kShortOfMemory) != 0)
                {
                    JoinFreeMemory();
                    isOpen = false;
                }
            }
            shortNow = Load32(Call(ctx, base, object_budget_flags_get, shortOf, shortAtFirst));
            Store8(goesOn, (shortNow & Load32(step)) != 0 ? Load8(goesOn) & 1u : 0u);
        }
        if (isOpen && (shortNow & kShortOfMemory) != 0)
            JoinFreeMemory();
        shortNow = Load32(Call(ctx, base, object_budget_flags_get, frame.Address(8), shortAtFirst));
    }
    return Call(ctx, base, recycling_areas_update, lists);
})

// Finds which parts of two objects something is about: a sound or an effect that hangs on both.
//   In:  r3 what {.., +4 how it is given, .., +44 object, .., +176 and +178 the names of two parts}; r4 the other object; r5 and r6 where to put the
//        part of each, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82113B00, object_pair_find_parts, {
    enum : uint32_t { kMainPart, kWhereTheyTouch, kByNames, kFirstPart };
    constexpr uint32_t kBodySize = 144, kPartSize = 72, kContactSize = 68;
    const uint32_t what = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32, otherOut = ctx.r6.u32;
    const uint32_t bodies = Load32(Load32(kPhysicsBodies) + 68), object = Load32(what + 44);
    const auto BodyOf = [&](uint32_t ofObject) { return bodies + (Load32(Data(ctx, ofObject) + 160) & 0xFFFF) * kBodySize; };
    const uint32_t body = BodyOf(object);
    GuestFrame frame(ctx, base, 64);
    ctx.r3.u64 = body;
    switch (Load32(what + 4))
    {
    case kMainPart:
    {
        // The main part of the first object, if there is one with that number
        const int32_t part = int8_t(Load8(body + 12));
        Store32(otherOut, kNone);
        Store32(out, part >= 0 && part < int32_t(Load32(body + 36)) ? uint32_t(part) : kNone);
        break;
    }
    case kWhereTheyTouch:
    {
        // Of all contacts between both the smallest numbers
        const uint32_t search = frame.Address(0);  // {.., +4 object, +8 part, +10 contact of this part}
        const auto Next = [&] {
            Call(ctx, base, object_contact_iterator_next, search);
            return True(Call(ctx, base, object_contact_iterator_is_valid, search));
        };
        const auto KeepSmaller = [](uint32_t at, int32_t part) {
            if (Load32(at) == kNone || part < int32_t(Load32(at)))
                Store32(at, uint32_t(part));
        };
        Store32(search + 4, Load32(body + 8));
        Store16(search + 10, 0xFFFF);
        Store32(out, kNone);
        Store32(otherOut, kNone);
        Store16(search + 8, 0);
        Store8(search, 1);
        while (Next())
        {
            const uint32_t list = Load32(Load32(BodyOf(Load32(search + 4)) + 32) + uint32_t(int32_t(Short(search + 8))) * kPartSize);
            const uint32_t contact = list + uint32_t(int32_t(Short(search + 10))) * kContactSize;
            if (Load32(contact + 4) != other)
                continue;
            // The parts of both that touch; the second object can also be the ground
            KeepSmaller(out, int8_t(Load8(contact + 65)));
            if (Load32(contact + 16) != kNone)
                KeepSmaller(otherOut, int8_t(Load8(contact + 66)));
        }
        break;
    }
    case kByNames:
    {
        // {.., +1 name, +2 the other name, ..} ..; the last one that fits
        uint32_t found = kNone;
        const uint32_t pairs = Load32(body + 116);
        for (int32_t i = 0; i < int32_t(Load32(body + 120)); ++i)
        {
            const uint32_t pair = pairs + uint32_t(i) * 12;
            if (int8_t(Load8(pair + 1)) == Short(what + 176) && int8_t(Load8(pair + 2)) == Short(what + 178))
                found = uint32_t(i);
        }
        Call(ctx, base, property_lists_get_pair, body, found, out, otherOut);
        break;
    }
    case kFirstPart:
        // Simply the first part of the first object
        Store32(out, 0);
        Store32(otherOut, kNone);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})

// Makes the effect of two objects that touch, for the one of both that has a sound for it.
//   In:  r3 which {.., +15 and +17 passed on, .., +44 object, +48 the other object or -1, .., +112 matrix}; r4 place; r5 and r6 a value of each
//        object r7 and r8 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821154F8, object_pair_make_effect, {
    const uint32_t pair = ctx.r3.u32, place = ctx.r4.u32, value = ctx.r5.u32, otherValue = ctx.r6.u32, more = ctx.r7.u32, last = ctx.r8.u32;
    const uint32_t object = Load32(pair + 44), other = Load32(pair + 48);
    GuestFrame frame(ctx, base, 48);
    const auto HasSound = [&](uint32_t which) { return Load32(TagData(Load32(Data(ctx, which))) + 140) != kNone; };
    // The other one makes it only if the first one can't
    const bool isOfOther = other != kNone && !HasSound(object) && HasSound(other);
    // These are written down, but nobody reads them
    Store32(frame.Address(4), more);
    Store32(frame.Address(12), last);
    return Call(ctx, base, object_touch_find_effects, isOfOther ? other : object, uint32_t(int32_t(int8_t(Load8(pair + 17)))), pair + 112,
                uint32_t(int32_t(int8_t(Load8(pair + 15)))), other != kNone ? 1u : 0u, place, isOfOther ? otherValue : value,
                isOfOther ? value : otherValue);
})

// Tells how far the nearest player's camera is away from a place. Effects far away are made simpler, or not at all.
//   In:  r3 place; r4 which scale is used
//   Out: f1 = the scaled distance times itself, at most 25,000,000
// (name unconfirmed)
H3_REPLACE_FLOAT(82115740, place_get_nearest_camera_distance, {
    constexpr uint32_t kFarthest = 0x82033BB0, kCameraSize = 968, kCameraPlace = 272;
    const Vector place = ReadVector(ctx.r3.u32);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // Without a player it counts as very far
    double nearest = Real(kFarthest);
    uint32_t user = FirstUser(ctx);
    if (user == kNone)
        return nearest;
    const uint32_t cameras = TlsSlot(ctx, tls::kObservers);
    Call(ctx, base, kind_get_factor);
    // How much farther things of this kind seem to be
    const double scale = ctx.f1.f64;
    while (user != kNone)
    {
        const Vector camera = ReadVector(cameras + user * kCameraSize + kCameraPlace);
        const double z = Single(Single(camera.z - place.z) * scale), x = Single(Single(camera.x - place.x) * scale);
        const double y = Single(scale * Single(camera.y - place.y));
        const double distance = Single(y * y + Single(x * x + Single(z * z)));
        if (!(distance > nearest))
            nearest = distance;
        user = Call(ctx, base, user_next_with_player, user);
    }
    return nearest;
})

// Works out a color from a function of the tags: it goes from one color to another one, over up to four, or from black to white.
//   In:  r3 function {how many bytes, .., +12 {kind, +1 bits, +2 how many colors, .., +4 the colors}}; f1 where between them, 0 to 1
//   Out: r3 = color {how solid, red, green, blue}; white if there is no function
// (name unconfirmed)
H3_REPLACE_INT(82116BF8, color_function_get_color, {
    constexpr uint32_t kConstant = 1, kChanges = 1, kFullByte = 0x82000A2C, kTwo = 0x820242D8, kThree = 0x820242D4;  // a kind; a bit; 255; ..
    enum : uint32_t { kGrey = 0, kOneColor = 1, kTwoColors = 2, kThreeColors = 3, kFourColors = 4 };
    const uint32_t function = ctx.r3.u32, content = Load32(function + 12);
    const double wanted = ctx.f1.f64;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    if (content == 0 || int32_t(Load32(function)) <= 0)
        return kNone;
    const uint32_t colorCount = Load8(content + 2);
    // Always the same color
    if (Load8(content) == kConstant && ((Load8(content + 1) & kChanges) == 0 || colorCount <= 1))
        return Load32(content + 4);
    const double zero = Real(kZero), one = Real(kOne);
    // Not below 0 or above 1
    const double x = !(wanted > zero) ? zero : wanted < one ? wanted : one;

    // With more than two colors: between which two, and where between them
    const auto Section = [&](double sections, int32_t& which) {
        const double scaled = Single(x * sections);
        ctx.f1.f64 = scaled;
        Call(ctx, base, game_floor);
        which = objects::TruncateToInt32(Single(Single(ctx.f1.f64) + Real(kHalf)));
        return Single(scaled - double(float(which)));
    };
    int32_t section = 0;
    switch (colorCount)
    {
    case kGrey:
        return 0xFF000000 | (uint32_t(objects::TruncateToInt32(Single(x * Real(kFullByte) + Real(kHalf)))) & 0xFF) * 0x010101;
    case kOneColor:
        return Load32(content + 4);
    case kTwoColors:
        return MixColors(Load32(content + 4), Load32(content + 16), x);
    case kThreeColors:
    {
        double part = Section(Real(kTwo), section);
        if (section >= 2)
            part = one;  // at the end of the last section
        if (section == 0)
            return MixColors(Load32(content + 4), Load32(content + 8), part);
        return MixColors(Load32(content + 8), Load32(content + 16), part);
    }
    case kFourColors:
    {
        double part = Section(Real(kThree), section);
        if (section >= 3)
        {
            section = 2;
            part = one;
        }
        const uint32_t colors = content + 4 + uint32_t(section) * 4;
        return MixColors(Load32(colors), Load32(colors + 4), part);
    }
    default:
        return kNone;
    }
})

// Shows a player hints how to play: "press this button to reload". Each hint waits a while, stays until the player did it or for some time, and is
// then not shown again soon. Missions can also show their own texts. On the two hardest difficulties missions show nothing by themselves.
//   In:  r3 player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82118080, player_update_hints, {
    constexpr uint32_t kHintSize = 20;
    constexpr int32_t kHintCount = 35;
    constexpr uint32_t kPresent = 148, kTicksShown = 152, kWanted = 156;     // of a player; before them {state, +2 ticks left} for each hint, at +8
    constexpr uint32_t kIsOn = 2133, kHasText = 2132, kText = 2128;          // for all players
    constexpr uint32_t kShownSize = 0x2880, kShownAt = 3848, kTextLength = 256;
    enum : uint32_t { kOff = 0, kWaits = 1, kShows = 2, kStays = 3, kRests = 4 };
    const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((ctx.r3.u32 & 0xFFFF) + 29) * 4);
    GuestFrame frame(ctx, base, 1152);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t game = TlsSlot(ctx, kGame), difficulty = Load16(game + 332);
    const bool isHard = Load32(game + 16) == 1 && (difficulty == 3 || difficulty == 2);
    const auto HideText = [&] {
        if (user <= 3)
            Store8(TlsSlot(ctx, tls::kChudUserData) + user * kShownSize + kShownAt, 0);
        return ctx.r3.u32;
    };
    // Only players at this console see hints
    if (user == kNone)
        return HideText();
    const uint32_t users = TlsSlot(ctx, tls::kPlayerTraining), data = users + user * kUserSize;
    const auto StateAt = [&](int32_t hint) { return data + 8 + uint32_t(hint) * 4; };
    const auto SetState = [&](int32_t hint, uint32_t state, uint32_t ticks) {
        Store16(StateAt(hint), state);
        Store16(StateAt(hint) + 2, ticks);
    };
    // Counts down, and tells whether the time is over
    const auto IsOver = [&](int32_t hint) {
        const uint32_t ticks = StateAt(hint) + 2;
        Store16(ticks, Load16(ticks) - 1u);
        return Short(ticks) <= 0;
    };
    const auto SettingsOf = [&](int32_t hint) -> uint32_t {
        const uint32_t settings = Load32(kDisplaySettings);
        if (settings == 0 || hint < 0 || hint >= int32_t(Load32(settings + 48)))
            return 0;
        return Load32(settings + 52) + uint32_t(hint) * kHintSize;
    };
    const auto IsWanted = [&](int32_t hint) { return True(Call(ctx, base, user_hint_is_useful, user, uint32_t(hint))); };
    const auto DidIt = [&](int32_t hint) { return True(Call(ctx, base, user_hint_was_followed, user, uint32_t(hint))); };
    const auto NoteDone = [&](int32_t hint, uint32_t settings) {
        Call(ctx, base, hint_note_followed, uint32_t(hint), data, settings, StateAt(hint));
    };
    const auto Finish = [&](bool forgetsTime) {
        if (forgetsTime)
            Store32(data + kTicksShown, 0);
        Store32(data + kPresent, kNone);
    };

    if (Load8(users + kIsOn) != 0)
    {
        int32_t hint = int32_t(Load32(data + kPresent));
        const bool isShown = hint != -1 && Load16(StateAt(hint)) >= kShows && Load16(StateAt(hint)) <= kStays;

        // Eight counters of things that the player did not long ago
        for (const uint32_t counter : {477u, 478u, 480u, 481u, 482u, 483u, 484u, 485u})
        {
            const uint32_t ticks = Load8(data + counter);
            if (ticks == 0)
                continue;
            Store8(data + counter, ticks - 1);
            if (counter == 478 && ticks == 1)
                Store8(data + 479, 0);
        }

        // Which ones could be shown now?
        for (int32_t i = 0; i < kHintCount; ++i)
        {
            bool wants = false;
            switch (Load16(StateAt(i)))
            {
            case kOff:
                wants = IsWanted(i);
                break;
            case kWaits:
            case kShows:
                wants = true;
                break;
            case kRests:
                if (IsOver(i))
                    SetState(i, kOff, 0);
                break;
            default:
                break;
            }
            const uint32_t word = data + kWanted + uint32_t(i >> 5) * 4, bit = 1u << (i & 31);
            Store32(word, wants ? Load32(word) | bit : Load32(word) & ~bit);
        }
        if (!isShown)
        {
            // The first one, or the last one of those that are more important
            constexpr uint32_t kImportant = 0x1Fu << 5 | 1u << 14 | 0xFu << 19;
            bool hasOne = false;
            for (int32_t i = 0; i < kHintCount; ++i)
            {
                if ((Load32(data + kWanted + uint32_t(i >> 5) * 4) >> (i & 31) & 1) == 0)
                    continue;
                if (!hasOne || (ShiftBit(uint32_t(i)) & kImportant) != 0)
                    hint = i;
                hasOne = true;
            }
        }

        // One step on for the one that is chosen
        if (hint != -1)
        {
            const uint32_t settings = SettingsOf(hint), clock = TlsSlot(ctx, kGameTime);
            if (const int32_t present = int32_t(Load32(data + kPresent)); hint != present)
            {
                if (present != -1)
                    SetState(present, kOff, 0);
                Store32(data + kPresent, uint32_t(hint));
                Store32(data + kTicksShown, 0);
            }
            switch (Load16(StateAt(hint)))
            {
            case kOff:
            {
                const auto WaitingTicks = [&] {
                    return uint32_t(objects::TruncateToInt32(Single(double(float(Short(clock + 4))) * Real(settings + 12) + Real(kHalf))));
                };
                SetState(hint, kWaits, settings != 0 ? WaitingTicks() : 0);
                break;
            }
            case kWaits:
                if (DidIt(hint))
                {
                    NoteDone(hint, settings);
                    Finish(false);
                }
                else if (!IsWanted(hint))
                {
                    SetState(hint, kOff, 0);
                    Finish(false);
                }
                else if (IsOver(hint))
                    SetState(hint, kShows, 0);
                break;
            case kShows:
                Store32(data + kTicksShown, Load32(data + kTicksShown) + 1);
                if (DidIt(hint))
                {
                    NoteDone(hint, settings);
                    Finish(true);
                }
                else if (!IsWanted(hint))
                    SetState(hint, kStays, settings != 0 ? uint32_t(Load16(clock + 4)) * Load16(settings + 8) : 0);
                break;
            case kStays:
                Store32(data + kTicksShown, Load32(data + kTicksShown) + 1);
                if (DidIt(hint))
                {
                    NoteDone(hint, settings);
                    Finish(true);
                }
                else if (IsWanted(hint))
                    SetState(hint, kShows, 0);
                else if (IsOver(hint))
                {
                    SetState(hint, kOff, 0);
                    Finish(true);
                }
                break;
            case kRests:
                if (IsOver(hint))
                    SetState(hint, kOff, 0);
                break;
            default:
                break;
            }
        }

        // Some things also count as learned if the player does them without a hint
        for (const int32_t other : {9, 15, 17, 18, 19, 23, 30, 32})
            if (uint32_t(other) != Load32(data + kPresent) && !True(Call(ctx, base, user_both_bits_set, user, uint32_t(other)))
                && DidIt(other)) NoteDone(other, SettingsOf(other));
    }
    // Now what is seen of it
    if (isHard || Load8(users + kIsOn) == 0)
        return HideText();

    // Which text? One of the mission comes first
    const uint32_t shown = frame.Address(16), prompt = frame.Address(528);
    Store16(shown, 0);
    uint32_t text = 0;
    bool hasText = false;
    if (const uint32_t missionText = Load32(users + kText); Load8(users + kHasText) != 0 && missionText != 0 && missionText != kNone)
    {
        text = missionText;
        hasText = true;
    }
    else if (const int32_t present = int32_t(Load32(data + kPresent)); present != -1)
        if (const uint32_t state = Load16(StateAt(present)); state == kShows || state == kStays)
            if (const uint32_t settings = SettingsOf(present); settings != 0)
            {
                const uint32_t seconds = Load16(settings + 4);
                hasText = seconds == 0 || Short(TlsSlot(ctx, kGameTime) + 4) * int32_t(seconds) > int32_t(Load32(data + kTicksShown));
                text = hasText ? Load32(settings) : 0;
            }
    if (!hasText)
        return HideText();
    Store16(prompt, 0);
    // Names of buttons in the text become their pictures
    Call(ctx, base, output_user_get_prompt, user, text, prompt);
    for (uint32_t i = 0; i < kTextLength; ++i)
    {
        const uint32_t letter = Load16(prompt + i * 2);
        Store16(shown + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(shown + (kTextLength - 1) * 2, 0);
    Call(ctx, base, text_replace_special_characters, user, shown, kTextLength);
    if (Load16(shown) == 0)
        return HideText();
    return Call(ctx, base, hud_set_user_text, user, shown);
})
