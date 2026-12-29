// The cameras of the players at this console, what the motion tracker shows, and the parts of the display in the helmet: when they are shown and
// which numbers they show. Also looking for other sounds of the same kind.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(821189A8, user_get_relation_to_object);
H3_GAME_FUNCTION(8212F520, chud_part_is_shown);
H3_GAME_FUNCTION(822014C0, state_widget_create);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82293A08, director_change_camera);
H3_GAME_FUNCTION(82293AA0, three_state_widget_create);
H3_GAME_FUNCTION(82295130, game_director_construct);
H3_GAME_FUNCTION(82471350, hud_number_from_kind);
H3_GAME_FUNCTION(824A3998, definition_list_tag_get);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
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

    // What the display of a player shows: {their place at this console, .., +20 five weapons and grenades, 84 bytes each, .., from +1028 on what is
    // true now, as bits in many words}
    constexpr uint32_t kItems = 20, kItemSize = 84, kItemCount = 5;

    // Gives the data of one of these weapons, or 0
    uint32_t FindItem(uint32_t display, uint32_t weapon)
    {
        for (uint32_t i = 0; i < kItemCount; ++i)
            if (Load32(display + kItems + i * kItemSize) == weapon)
                return display + kItems + i * kItemSize + 8;
        return 0;
    }
}

// Changes the way in which a player's camera is controlled: by the game, by the mission, by a film ..
//   In:  r3 user: the player's place at this console
//        r4 way: 0 to 5; there is no 4
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212A4A0, camera_set_director, {
    constexpr uint32_t kDirectorSize = 352, kPresentWays = 1408;
    constexpr uint32_t kFunctions0 = 0x82001440, kFunctions1 = 0x82040B50, kFunctions3 = 0x82040E0C;  // tables of functions of three of the ways
    constexpr uint32_t kBehindPlayer = 3;                                                             // a kind of camera to begin with
    const uint32_t user = ctx.r3.u32, way = ctx.r4.u32, director = TlsSlot(ctx, tls::kDirectors) + user * kDirectorSize;
    GuestFrame frame(ctx, base, 48);
    const auto SetCamera = [&](uint32_t kind) {
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, director_set_camera, director, kind, 0u, 0u);
    };
    if (way == 4 || way > 5)
        return ctx.r3.u32;  // (the original's jump would lead out of the function)
    if (director != 0)
    {
        // Make the new one in the place of the old one. Three of them get their functions here
        switch (way)
        {
        case 0:
            Call(ctx, base, state_widget_create, director, user);
            Store32(director, kFunctions0);
            SetCamera(kBehindPlayer);
            break;
        case 1:
            Call(ctx, base, three_state_widget_create, director, user);
            Store32(director, kFunctions1);
            SetCamera(kBehindPlayer);
            Store8(director + 344, 0);
            break;
        case 2:
            Call(ctx, base, three_state_widget_create, director, user);
            break;
        case 3:
            Call(ctx, base, state_widget_create, director, user);
            Store32(director + 332, 0);
            Store32(director, kFunctions3);
            Store8(director + 337, 0);
            Call(ctx, base, director_change_camera, director);
            break;
        default:
            Call(ctx, base, game_director_construct, director, user);
            break;
        }
    }
    Store32(TlsSlot(ctx, tls::kDirectors) + user * 12 + kPresentWays, way);
    return ctx.r3.u32;
})

// Tells whether an object is shown on a player's motion tracker. Friends and enemies can be left out by the rules of a game with several
// players; things that were thrown are only shown after a time.
//   In:  r3 display: what the player sees: {.., +3240 bits: what is shown, .., +3256 how far}
//        r4 the object
//        r5 middle: the place in the middle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82133868, motion_tracker_shows_object, {
    constexpr uint32_t kProjectile = 0x8, kMultiplayer = 2;  // a kind of object; a kind of game
    enum : uint32_t { kNothing = 0, kFriend = 2, kEnemy = 3, kEmptyVehicle = 4, kLast = 7 };
    const uint32_t display = ctx.r3.u32, object = ctx.r4.u32, middle = ctx.r5.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const double farthest = Real(display + 3256), x = Single(Real(data + 32) - Real(middle)), y = Single(Real(data + 36) - Real(middle + 4));
    const auto IsShown = [&] {
        if (!(Single(y * y + Single(x * x)) < Single(farthest * farthest)))
            return false;
        if ((ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) & kProjectile) != 0)
        {
            const uint32_t tag = TagData(Load32(data)), since = Load32(data + 376), clock = TlsSlot(ctx, kGameTime);
            // How long after the throw is written in its tag
            if (Load32(tag + 500) == 0 || since == kNone || (Load32(data + 276) >> 2 & 1) != 0)
                return false;
            const double ticks = double(float(int32_t(Load32(clock + 12) - since)));
            return Single(ticks * Real(clock + 8)) > Real(Load32(tag + 504));
        }
        // Whose side is it on? The rules of a match say which sides are shown
        const uint32_t relation = Call(ctx, base, user_get_relation_to_object, display, object);
        if (relation == kNothing)
            return false;
        if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
            return true;
        const uint32_t shown = Load32(display + 3240);
        switch (relation)
        {
        case kFriend:
            return (shown & (1u << 0 | 1u << 2)) != 0;
        case kEnemy:
            return (shown & (1u << 1 | 1u << 3)) != 0;
        case kEmptyVehicle:
            return (shown & 1u << 4) != 0;
        default:
            return relation <= kLast;
        }
    };
    const bool isShown = IsShown();
    return isShown && (Load32(data + 4) & 1) == 0 ? 1 : 0;  // (that bit: the object can't be seen at all)
})

// Tells whether a part of the display is active now. Two descriptions, the part's and that of its group, name what has to be true, as
// bits: one of the bits of each word that isn't 0 must be set.
//   In:  r3 the display
//        r4 part: {.., +4 kind, +8 how many descriptions, +12 description, ..}
//        r5 group: its group, the same
//        r6 the weapon, or -1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82135920, hud_part_is_active, {
    constexpr uint32_t kNow = 1028;  // in the display: what is true now
    const uint32_t display = ctx.r3.u32, part = ctx.r4.u32, group = ctx.r5.u32, weapon = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const auto IsActive = [&] {
        const uint32_t item = weapon != kNone ? FindItem(display, weapon) : 0;
        if (weapon != kNone && item == 0)
            return false;
        bool isActive = true;
        // Is one of the wanted things true? (0: nothing is wanted)
        const auto Check = [&](uint32_t wantedAt, uint32_t nowAt) {
            if (const uint32_t wanted = Load16(wantedAt); wanted != 0)
                isActive = isActive && (Load16(nowAt) & wanted) != 0;
        };
        for (const uint32_t owner : {part, group})
        {
            const uint32_t description = Load32(owner + 8) != 0 ? Load32(owner + 12) : 0;
            if (description == 0)
                continue;
            for (uint32_t at = 0; at <= 22; at += 2)
                if (at != 16)
                    Check(description + at, display + kNow + at);
            if (item != 0)
                for (uint32_t at = 2; at <= 6; at += 2)
                    Check(description + 24 + at, item + at);
        }
        return isActive;
    };
    const bool isActive = IsActive();
    // The player can also have switched off some kinds of parts
    const uint32_t shownKinds = TlsSlot(ctx, tls::kChudGlobalData) + 324;
    const auto IsShown = [&](uint32_t which) { return True(Call(ctx, base, chud_part_is_shown, shownKinds, uint32_t(Load16(which + 4)))); };
    return IsShown(part) && IsShown(group) && isActive ? 1 : 0;
})

// Gives one of the pictures or other tags that a part of the display uses in a certain state.
//   In:  r3 part: {.., +32 how many lists, +36 list}
//        r4 state: 0 to 6
//        r5 the passed on
//   Out: r3 = tag, -1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82136268, hud_part_get_tag_of_state, {
    enum : uint32_t { kHidden = 0, kSecond = 2, kLast = 6 };
    const uint32_t part = ctx.r3.u32, state = ctx.r4.u32, passedOn = ctx.r5.u32;
    const uint32_t list = Load32(part + 32) != 0 ? Load32(part + 36) : 0;
    if (state > kLast)
        return 0;
    // A hidden part shows nothing
    if (state == kHidden)
        return kNone;
    if (list == 0)
        return state == kSecond ? kNone : 0;
    return Call(ctx, base, definition_list_tag_get, list, state - 1, passedOn);
})

// Gives a number to a part of the display that shows it: how full the shield is, how many shots are left, how hot a weapon is, points.
//   In:  r3 the display
//        r4 which: which number, 0 to 52
//        r5 the weapon, or -1
//        r6: which part of several, from 6 on
//        f1 own: the number that the part has by itself
//   Out: f1 = the number; 1 if there is none
// (name unconfirmed)
H3_REPLACE_FLOAT(821364B0, hud_get_number, {
    constexpr uint32_t kPerByte = 0x820586C0, kFullByte = 0x82000A2C, kTwo = 0x820242D8, kThree = 0x820242D4, kMinusOne = 0x82032938;
    constexpr uint32_t kPerTurn = 0x82000B20, kQuarterTurn = 0x82000A90, kPerHalfTurn = 0x820008D4;  // 1 / 2pi, pi / 2, 1 / pi
    constexpr uint32_t kUserDisplaySize = 0x2880, kViewSize = 108;
    const uint32_t display = ctx.r3.u32, which = ctx.r4.u32, weapon = ctx.r5.u32, part = ctx.r6.u32 - 6, user = Load32(display);
    const double own = ctx.f1.f64;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t item = weapon != kNone ? FindItem(display, weapon) : 0;
    const auto OfItem = [&](uint32_t at) { return item != 0 ? Real(item + at) : one; };
    const auto Fraction = [&](uint32_t at) { return Real(display + at); };
    const auto Whole = [](uint32_t value) { return double(float(int32_t(value))); };
    const auto OfUser = [&](uint32_t at) { return Real(TlsSlot(ctx, tls::kChudUserData) + user * kUserDisplaySize + at); };
    // Shields and health can be more than full. Then several bars show them, and each of them only its own part, 0 to 255
    const auto Bar = [&](double value) {
        if (!(value > zero))
            value = zero;
        else if (!(value < one))
            value = one;
        return Single(value * Real(kFullByte));
    };
    constexpr uint32_t kShield = 1076, kHealth = 0x2848;
    const auto Seconds = [&](uint32_t at) { return Whole(Call(ctx, base, hud_number_from_kind, Load32(display + at))); };

    switch (which)
    {
    case 0:
        return zero;
    // The time, for parts that blink or turn
    case 2:
        return Single(double(float(Load32(TlsSlot(ctx, kGameTime) + 12) & 0xFF)) * ppc::LoadDouble(kPerByte));
    case 3:
        return Whole(uint32_t(int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) % 100));
    case 4:
        return Bar(Fraction(kShield));
    case 20:
        return Bar(Single(Fraction(kShield) - one));
    case 22:
        return Bar(Single(Fraction(kShield) - Real(kTwo)));
    case 24:
        return Bar(Single(Fraction(kShield) - Real(kThree)));
    case 5:
        return Bar(OfUser(kHealth));
    case 21:
        return Bar(Single(OfUser(kHealth) - one));
    case 23:
        return Bar(Single(OfUser(kHealth) - Real(kTwo)));
    case 25:
        return Bar(Single(OfUser(kHealth) - Real(kThree)));

    // Numbers of the weapon or the grenades
    case 6:
        return OfItem(36);
    case 7:
        return OfItem(44);
    case 8:
        return item != 0 ? Single(Real(item + 12) * Real(kFullByte)) : one;
    case 9:
        return OfItem(20);
    case 14:
        return OfItem(32);
    case 19:
        return OfItem(60);

    // A number that the part has by itself
    case 10:
        return own;
    case 11:
        return (Load32(display + 1136) & 1) != 0 ? Real(kMinusOne) : Fraction(1064);
    // Which grenades are chosen, and how many of each kind there are
    case 12:
        return part <= 3 && part != Load32(display + 1080) ? zero : one;  // is it the chosen one of four?
    case 13:
        return part <= 3 ? Whole(Load32(display + (part + 271) * 4)) : one;

    // Where the player looks, as a part of a turn
    case 26:
        return Single(Real(TlsSlot(ctx, tls::kPlayerControlGlobals) + (user + 9) * kViewSize) * Real(kPerTurn));
    case 27:
        return Single(Single(Real(TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kViewSize + 976) + Real(kQuarterTurn)) * Real(kPerHalfTurn));
    case 28:
        return OfUser(0x2854);
    case 29:
        return OfUser(0x2858);

    // Whole numbers: points, places, how many are left ..
    case 15:
        return Whole(Load32(display + 1276));
    case 16:
        return Whole(Load32(display + 1288));
    case 17:
        return Whole(Load32(display + 1300));
    case 40:
        return Whole(Load32(display + 1672));
    case 41:
        return Whole(Load32(display + 1600));
    case 42:
        return Whole(Load32(display + 1604));
    case 43:
        return Whole(Load32(display + 1608));
    case 44:
        return Whole(Load32(display + 1612));
    case 48:
        return Whole(Load32(display + 1756));
    case 52:
        return Whole(Load32(display + 1680));
    // Times that run down
    case 49:
        return Seconds(1760);
    case 50:
        return Seconds(1764);
    case 51:
        return Seconds(1768);

    // Fractions that are ready to be shown
    case 18:
        return Fraction(1372);
    case 30:
        return Fraction(1584);
    case 31:
        return Single(Fraction(1588) - Fraction(1592));
    case 32:
        return Fraction(1688);
    case 33:
        return Fraction(1692);
    case 35:
        return Fraction(1700);
    case 36:
        return Fraction(1704);
    case 37:
        return Fraction(1708);
    case 39:
        return Fraction(1660);
    case 45:
        return Fraction(1668);
    case 46:
        return Fraction(1664);
    case 47:
        return Fraction(1128);
    default:
        return one;
    }
})

// Looks which channels play a sound of the same kind as a new one, and which of them belong to the same thing. With these the new sound
// may have to wait, or takes the place of an older one.
//   In:  r3 out: where to put the result, 2 bytes each: {how many, +2 channels .., +34 most of one kind, +36 (byte) one is as new as this
//          one, +38 how many of the same thing, +40 channels .., +72 most of one thing}
//        r4 the sound
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213B410, sound_find_similar_channels, {
    constexpr uint32_t kChannelSize = 36, kSoundSize = 192;
    constexpr uint32_t kClassSize = 152, kIsSameThing = 28;
    const uint32_t out = ctx.r3.u32, sound = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const auto SoundAt = [&](uint32_t handle) { return Element(Load32(kPlayedSounds), handle, kSoundSize); };
    const uint32_t data = SoundAt(sound), tag = TagData(Load32(data + 12)), globals = Load32(kGameGlobalsTag);
    Store8(out + 36, 0);
    Store16(out, 0);
    Store16(out + 38, 0);

    // How many are allowed at the same time is written at the class of the sound
    const uint32_t settings = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    const uint32_t classes = Load32(TagData(Load32(settings + 12)) + 4);
    const uint32_t soundClass = classes + uint32_t(int32_t(int8_t(Load8(tag + 2)))) * kClassSize;
    Store16(out + 34, Load16(soundClass));
    Store16(out + 72, Load16(soundClass + 2));

    for (int32_t i = 0; i < Short(Load32(kSoundSystem) + 656); i = int16_t(i + 1))
    {
        const uint32_t channel = Load32(kSoundChannels) + uint32_t(i) * kChannelSize, other = Load32(channel);
        // Go through all channels that play something else
        if (other == kNone || other == sound)
            continue;
        const uint32_t otherData = SoundAt(other), channelKind = Load8(channel + 8);
        ctx.r3.u64 = channelKind;
        if (Load8(Load32(Load32(kSoundTags) + 4) + uint32_t(int32_t(Short(tag + 4))) * 3 + 1) != channelKind)
            continue;
        // Only the same sound counts. Note its channel
        if (Load32(data + 12) != Load32(otherData + 12))
            continue;
        const uint32_t owner = Load32(data + 16), otherOwner = Load32(otherData + 16), kind = Load32(data + 20);
        ctx.r3.u64 = owner;
        Store16(out + (uint32_t(int32_t(Short(out))) + 1) * 2, uint32_t(i));
        Store16(out, Load16(out) + 1);
        // Do both sounds come from the same thing? If they have different owners, the owners' kind has a function that knows
        if (owner == kNone || otherOwner == kNone || kind != Load32(otherData + 20))
            continue;
        if (owner != otherOwner)
        {
            const uint32_t isSameThing = Load32(kind + kIsSameThing);
            if (isSameThing == 0 || !True(CallIndirect(ctx, base, isSameThing, owner, data + 100, otherOwner, otherData + 100)))
                continue;
        }
        const bool isAsNew = Load32(Load32(kSoundSystem) + 168) == Load32(otherData + 148);
        Store16(out + (uint32_t(int32_t(Short(out + 38))) + 20) * 2, uint32_t(i));
        Store16(out + 38, Load16(out + 38) + 1);
        if (isAsNew)
            Store8(out + 36, 1);
    }
    return ctx.r3.u32;
})
