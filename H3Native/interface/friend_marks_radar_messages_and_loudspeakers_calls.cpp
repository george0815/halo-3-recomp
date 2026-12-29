// Four functions for the picture and the sound of a player: the marks over friends, the points on the radar, the messages on the display,
// and how loud each loudspeaker plays a sound.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821189A8, user_get_relation_to_object);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82130F10, chud_get_aspect_layout);
H3_GAME_FUNCTION(821310E0, network_players_are_known);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821342C8, object_is_moving);
H3_GAME_FUNCTION(82134E68, output_user_find_state_flag_entry);
H3_GAME_FUNCTION(8213BE28, vector3d_subtract);
H3_GAME_FUNCTION(8213C7F8, cross_product3d);
H3_GAME_FUNCTION(8213C850, sound_share_between_speakers);
H3_GAME_FUNCTION(82189420, text_writer_create);  // sliding_widget_create
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);  // text_writer_load_letters
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(82491908, unit_is_elite_player);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
}

// Updates the marks over a player's friends: where each one is, whether they are alive, and what they do. In the campaign alone, the
// Arbiter gets one, too.
//   In:  r3 display: {.., +2324 the Arbiter, .., +2380 whether the Arbiter is marked}
//        r4 user: which user, or NONE
//        r5 chosen: a player who is marked in another way
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82132DE8, chud_update_friend_marks, {
    constexpr uint32_t kPlayerSize = 880, kSearchTimer = 0x8319A558, kAboveHead = 0x8200217C;
    constexpr uint32_t kUnits = 4099, kAnyObject = 0x86868686;
    enum : uint32_t { kHurt = 4, kShoots = 8, kTalks = 16, kIsChosen = 32 };  // bits of a mark; names unconfirmed
    const uint32_t display = ctx.r3.u32, user = ctx.r4.u32, chosen = ctx.r5.u32, friendAt = display + 2324;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t me = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4);

    // Looks for the Arbiter, but if there is none, only once in a second
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1 && !True(Call(ctx, base, game_has_several_coop_players)) && Load8(display + 2380) != 0)
    {
        if (const uint32_t unit = Load32(friendAt);
            unit != kNone && (Call(ctx, base, object_try_and_get_and_verify_type, unit, kUnits) == 0
                || !True(Call(ctx, base, unit_is_elite_player, unit))))
            Store32(friendAt, kNone);
        if (Load32(friendAt) == kNone)
        {
            if (const uint32_t left = Load32(kSearchTimer); left != 0)
                Store32(kSearchTimer, left - 1);
            else
            {
                const uint32_t cursor = frame.Address(16);
                Store32(cursor, 0);
                Store32(cursor + 4, 1);
                Store32(cursor + 8, 1);
                Store32(cursor + 12, 0);
                Store32(cursor + 16, 0);
                Store32(cursor + 20, kNone);
                Store32(cursor + 24, kAnyObject);
                while (True(Call(ctx, base, object_iterator_next, cursor)))
                {
                    if (const uint32_t unit = Load32(cursor + 20); True(Call(ctx, base, unit_is_elite_player, unit)))
                    {
                        Store32(friendAt, unit);
                        break;
                    }
                }
                Store32(kSearchTimer, uint32_t(int32_t(Short(TlsSlot(ctx, kGameTime) + 4))));
            }
        }
    }
    else
        Store32(friendAt, kNone);
    if (me == kNone)
        return ctx.r3.u32;

    // A mark {+0 for whom, +4 .., +8 and +12 set when they are dead, +16 bits, +20 how strong, +24 name (three letters), +32 place}
    const uint32_t mark = frame.Address(48), place = mark + 32, text = frame.Address(0), cursor = frame.Address(16);
    const double one = Real(kOne), aboveHead = Real(kAboveHead);
    const auto Begin = [&](uint32_t whose, uint32_t bits) {
        StoreFloat(mark + 20, one);
        Store32(mark, whose);
        Store32(mark + 4, 0);
        Store32(mark + 8, kNone);
        Store32(mark + 12, 0);
        Store32(mark + 16, bits);
        Store16(mark + 24, 0);
    };
    const auto SetPlace = [&](uint32_t object) {
        Call(ctx, base, object_get_head_position, object, place);
        StoreFloat(place + 8, Single(Real(place + 8) + aboveHead));
    };
    Store32(cursor + 12, kNone);
    Store32(cursor + 8, kNone);
    Store32(cursor + 4, TlsSlot(ctx, kPlayers));
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, me, kPlayerSize) + 312);
    uint32_t stateOffset = 336;
    for (; True(Call(ctx, base, players_iterator_next_active, cursor)); stateOffset += 24)
    {
        const uint32_t handle = Load32(cursor + 8), player = Load32(cursor);
        // Only friends get a mark
        if (handle == me || Load32(player + 312) != team)
            continue;
        // What is known about them: {+0 a place is known, +4 the place, +16 .., +20 what they do}
        const uint32_t state = TlsSlot(ctx, tls::kChudGlobalData) + stateOffset;
        Begin(handle, handle == chosen ? uint32_t(kIsChosen) : 0u);
        Store16(text, 0);
        // The service tag, which has at most three letters
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t letter = Load16(player + 134 + i * 2);
            Store16(text + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(text + 6, 0);
        Call(ctx, base, ustrncpy, mark + 24, text, 4u);
        bool isShown = false;
        if (const uint32_t unit = Load32(player + 40); unit != kNone)
        {
            SetPlace(unit);
            isShown = true;
            const auto Set = [&](uint32_t bit) { Store32(mark + 16, Load32(mark + 16) | bit); };
            // Who talks shows that, otherwise the mark shows what was heard of them last
            const int32_t does = int8_t(Load8(state + 20));
            if (True(Call(ctx, base, network_players_are_known)) && True(Call(ctx, base, voice_player_speaks, handle & 0xFFFF)))
                Set(kTalks);
            else
            {
                switch (does)
                {
                case 1:
                    Set(kHurt);
                    break;
                case 2:
                    Set(kTalks);
                    break;
                case 3:
                    Set(kShoots);
                    break;
                }
            }
        }
        else
        {
            // Dead: for three seconds the mark shows where the body lies
            constexpr int32_t kSeconds = 3;
            const uint32_t clock = TlsSlot(ctx, kGameTime);
            if (Load8(state) != 0 && Load16(state + 16) != 0)
            {
                Copy(place, state + 4, 12);
                isShown = true;
            }
            else if (const uint32_t body = Load32(player + 44);
                     body != kNone && int32_t(Load32(clock + 12) - Load32(Data(ctx, body) + 908)) < Short(clock + 4) * kSeconds)
            {
                SetPlace(body);
                isShown = true;
            }
            Store32(mark + 8, 1);
            Store32(mark + 12, 3);
        }
        if (isShown)
            Call(ctx, base, keyed_record_store, display, mark);
    }
    const uint32_t unit = Load32(friendAt);
    if (unit == kNone)
        return unit;
    Begin(unit, 0);
    // The original writes only the end of the text (the first letter) here. The other three letters are what an older call left on the
    // stack: half of a saved number, which is 0 there. They get into the state of the game with the mark, so they have to be the same
    Store16(mark + 26, 0);
    Store32(mark + 28, 0);
    SetPlace(unit);
    return Call(ctx, base, keyed_record_store, display, mark);
})

// Works out where an object is on the radar, if it is seen there at all: it must be near enough, and move, shoot, or have been seen a
// moment ago.
//   In:  r3 radar: {objects, 12 bytes each: {handle, .., +8 for how long it is still seen}; +3240 bits, .., +3260 how far it reaches, +3264
//          size of the picture}
//        r4 index: which object, or NONE
//        r5 out: where to put the point: {x, +4 y, .., +12 whose side, +13 how large, +14 0}
//        r6 middle: the place of the player
//        r7 otherPlace: a place to use in place of the object's, or 0
//        f1 and f2: cosine and sine of the direction in which the player looks
//   Out: r3 = 1 if it is seen, or 0
// (name unconfirmed)
H3_REPLACE_INT(82133E80, chud_get_radar_point, {
    constexpr uint32_t kUnits = 4099, kIsHidden = 4;
    const uint32_t radar = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32, middle = ctx.r6.u32, otherPlace = ctx.r7.u32;
    const double cosine = ctx.f1.f64, sine = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t entry = index == kNone ? 0 : radar + index * 12;
    if (index != kNone && Load32(entry) == kNone)
        return 0;
    // How far away, seen from above
    double x = Real(kZeroVector), y = Real(kZeroVector + 4), z = Real(kZeroVector + 8);
    uint32_t data = 0;
    if (entry != 0)
    {
        data = Data(ctx, Load32(entry));
        x = Single(Real(data + 32) - Real(middle));
        y = Single(Real(data + 36) - Real(middle + 4));
        z = Real(kZero);
    }
    // A place without an object, or one that counts more than the object's
    if (otherPlace != 0)
    {
        x = Single(Real(otherPlace) - Real(middle));
        y = Single(Real(otherPlace + 4) - Real(middle + 4));
        z = Real(kZero);
    }
    const double reach = Real(radar + 3260);
    // Too far away, or hidden
    if (!(Single(z * z + Single(y * y + Single(x * x))) < Single(reach * reach)) || (data != 0 && (Load32(data + 276) & kIsHidden) != 0))
        return 0;

    if (data != 0)
    {
        // Some players see enemies or friends even when they stand still
        enum : uint32_t { kSeesFriends = 4, kSeesEnemies = 8 };  // bits of the radar; names unconfirmed
        const uint32_t object = Load32(entry);
        bool isSeen = false;
        if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
        {
            const uint32_t side = Call(ctx, base, user_get_relation_to_object, radar, object), bits = Load32(radar + 3240);
            isSeen = (side == 2 && (bits & kSeesFriends) != 0) || (side == 3 && (bits & kSeesEnemies) != 0);
        }
        if (!isSeen)
            isSeen = True(Call(ctx, base, object_is_moving, object));
        // Somebody who has just stopped doesn't disappear at once
        if (int32_t(Load32(entry + 8)) > 0)
            isSeen = true;
        if ((ShiftBit(Load8(data + 154)) & kUnits) != 0)
        {
            // Shoots, or does something special
            if (Load8(data + 580) != 0 || Load8(data + 581) != 0)
                isSeen = true;
            if (const uint32_t does = Load8(data + uint32_t(Short(data + 362)) + 6); does != 0 && does != 3)
                isSeen = true;
        }
        if (!isSeen)
            return 0;
    }

    // Turns it, so that the top is where the player looks
    StoreFloat(out, Single(Single(y * cosine - Single(x * sine)) * Real(radar + 3264)));
    StoreFloat(out + 4, Single(Single(x * cosine + Single(y * sine)) * Real(radar + 3264)));
    Store8(out + 12, index == kNone ? 3 : Call(ctx, base, user_get_relation_to_object, radar, Load32(entry)));
    // How large its point is stands in its tag
    uint32_t size = 0;
    if (index != kNone)
    {
        if (const uint32_t object = Load32(entry); object != kNone)
        {
            constexpr uint32_t kMachines = 0x800;
            const uint32_t now = Data(ctx, object), typeBit = ShiftBit(Load8(now + 154));
            if ((typeBit & kUnits) == 0)
            {
                if ((typeBit & kMachines) != 0)
                    size = Load16(TagData(Load32(now)) + 254);
            }
            else
                size = Load16(TagData(Load32(now)) + 600);
        }
    }
    Store8(out + 14, 0);
    Store8(out + 13, size);
    return 1;
})

// Moves the lines of text on the display: a new one appears below, pushes the others up, and after a time each one fades away.
//   In:  r3 lines: five lines from +144 on, 232 bytes each: {the text, .., +192 it has a place, +193 it is in use, .., +200 since when,
//          +204 to which place it goes, +208 at which it is, +212 where it is drawn, +216 how strong, +220 how large, +224 how much it
//          glows}
//        r4 user: which user
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821349A8, chud_messages_update, {
    constexpr uint32_t kLineCount = 5, kLineSize = 232, kText = 192, kFunctionsOfHolder = 0x820010B0;
    constexpr uint32_t kMovesFor = 0x82033BC0, kGrowsFor = 0x8202B10C, kStaysFor = 0x82022BC4, kFadesFor = 0x82026484;  // seconds
    constexpr uint32_t kMost = 0x82022510, kLeast = 0x8203385C, kGone = 0x8202490C, kRootPower = 0x82000CE0;            // 0.8, 0.2, 0.0001, 1/2
    const uint32_t lines = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 576);
    const auto Line = [&](uint32_t i) { return lines + 336 + i * kLineSize; };
    const double one = Real(kOne), zero = Real(kZero), half = Real(kHalf);

    // A new line gets its place as soon as its text can be drawn
    const uint32_t writer = frame.Address(96), holder = frame.Address(16);
    uint32_t newest = kNone;
    for (uint32_t i = 0; i < kLineCount; ++i)
    {
        const uint32_t line = Line(i);
        if (Load8(line + 1) == 0 || Load8(line) != 0)
            continue;
        Call(ctx, base, text_writer_create, writer);
        Call(ctx, base, font_lock_holder_create, holder);
        if (True(Call(ctx, base, text_draw, writer, holder, line - kText, 6u)))
            newest = i;
        Store32(holder, kFunctionsOfHolder);
        Call(ctx, base, font_lock_release, holder + 4);
    }
    // The others move up by one, to make room for it
    if (newest != kNone)
    {
        for (uint32_t i = 0; i < kLineCount; ++i)
            if (const uint32_t line = Line(i); Load8(line + 1) != 0 && Load8(line) != 0)
                StoreFloat(line + 12, Single(Real(line + 12) + one));
        Store8(Line(newest), 1);
        Store32(Line(newest) + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
    }

    const auto Whole32 = [](uint32_t value) { return ToReal(value); };
    const auto TicksPerSecond = [&] { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); };
    // How far a line moves in one tick
    const double step = Single(one / Single(TicksPerSecond() * Real(kMovesFor)));
    const auto Places = [&] {
        const uint32_t layout = Call(ctx, base, chud_get_aspect_layout, user);
        return Load32(Call(ctx, base, output_user_find_state_flag_entry, user, layout) + 92);
    };
    const double end = Single(Whole32(Places() + 3) + one), last = Whole32(Places() + 2);
    const auto Root = [&](double value) {
        ctx.f1.f64 = value;
        ctx.f2.f64 = ppc::LoadDouble(kRootPower);
        Call(ctx, base, game_pow);
        return Single(ctx.f1.f64);
    };
    const auto Ticks = [](double value) { return objects::TruncateToInt32(value); };
    for (uint32_t i = 0; i < kLineCount; ++i)
    {
        const uint32_t line = Line(i);
        if (Load8(line + 1) == 0 || Load8(line) == 0)
            continue;
        // Goes up to its place
        if (const double at = Real(line + 16), to = Real(line + 12); at < to)
        {
            const double next = Single(at + step);
            StoreFloat(line + 16, next > to ? to : next);
            if (Real(line + 16) > end)
                StoreFloat(line + 16, end);
        }
        ctx.f1.f64 = Real(line + 16);
        Call(ctx, base, game_floor);
        const double whole = Single(ctx.f1.f64), part = Single(Real(line + 16) - whole);
        StoreFloat(line + 20, Single(Root(part) + whole));
        // The highest one fades while it goes up
        StoreFloat(line + 24, whole == last ? Single(one - part) : whole > last ? zero : one);

        // Appears within a moment, stays, and fades
        const double most = Real(kMost), least = Real(kLeast);
        const uint32_t age = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(line + 8);
        double grown = Single(Whole32(age) / Single(double(Ticks(Single(TicksPerSecond() * Real(kGrowsFor) + half)))));
        if (!(grown < one))
            grown = one;
        // How large: from 0.2 to 1
        StoreFloat(line + 28, Single(grown * most + least));
        const double strength = Single(Single(Root(grown) * most + least) * Real(line + 24));
        StoreFloat(line + 24, strength);
        const double perSecond = TicksPerSecond(), fadesFor = Single(perSecond * Real(kFadesFor));
        const int32_t stays = Ticks(Single(perSecond * Real(kStaysFor) + half));
        double faded = Single(Whole32(age - uint32_t(stays)) / fadesFor);
        // (Between 0 and 1)
        faded = faded > zero ? (faded < one ? faded : one) : zero;
        const double rest = Single(Single(one - faded) * strength);
        StoreFloat(line + 24, rest);
        // In its first half second it glows
        double glow = Single(Whole32(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(line + 8)) /
                             Single(double(Ticks(Single(TicksPerSecond() * half + half)))));
        if (!(glow < one))
            glow = one;
        StoreFloat(line + 32, Single(one - glow));
        // Nothing can be seen of it any more, so its line is free again
        if (rest < Real(kGone))
            Store8(line + 1, 0);
    }
    return ctx.r3.u32;
})

// Works out how loud each loudspeaker plays a sound, from where the listener and the source are. A source can have several channels, which
// sit around it on a circle.
//   In:  r3 speakers: {.., +8 which one is for low tones, or NONE}
//        r4 listener: {the direction to the front, +12 up, +24 the place}
//        r5 source: {.., +4 direction to its first channel, +16 axis, +28 place, .., +52 and +56 size and angle of the inner circle, +60 how
//          many channels, +64 how far they are from the middle, +68 their angles}
//        r6 bits: 0x10000 nothing from the middle one
//        r7 out: the answer: {loudness for each loudspeaker and channel (in: that of the channel, in the first row), .., +8 how long a row
//          is, +12 how many loudspeakers}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213C338, sound_get_loudspeaker_volumes, {
    constexpr uint32_t kNothing = 0x82000AF8, kNear = 0x82000AB8, kWholeTurn = 0x82000AD4, kUnit = 0x82000AFC;
    constexpr uint32_t kQuarterTurn = 0x82000A90, kTwo = 0x82000A94, kHalfTurn = 0x82000B58;
    constexpr uint32_t kLeastInner = 0x82000FD0, kPerSize = 0x82001918, kMiddleIsSilent = 0x10000, kMiddle = 2;
    const uint32_t speakers = ctx.r3.u32, listener = ctx.r4.u32, source = ctx.r5.u32, bits = ctx.r6.u32, out = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t frontAt = frame.Address(16), rightAt = frame.Address(48), aboveAt = frame.Address(80), channelAt = frame.Address(32),
                   wayAt = frame.Address(64);
    Copy(frontAt, listener, 12);
    Call(ctx, base, cross_product3d, listener + 12, frontAt, rightAt);
    Call(ctx, base, cross_product3d, frontAt, rightAt, aboveAt);
    const double nothing = Real(kNothing), one = Real(kUnit), nearly = Real(kNear);
    Vector first = {nothing, nothing, nothing};
    if (Load32(source + 60) > 1)
    {
        const double radius = Real(source + 64);
        first = {Single(Real(source + 4) * radius), Single(Real(source + 8) * radius), Single(Real(source + 12) * radius)};
    }
    // (The original's own functions are used, so that the last digits are the same)
    const auto Sine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    const auto Loudness = [&](uint32_t speaker, uint32_t channel) { return Load32(out) + (Load32(out + 8) * speaker + channel) * 4; };
    // The loudspeakers for low tones, and perhaps the middle one, get nothing
    const auto IsSilent = [&](uint32_t speaker) {
        return speaker == Load32(speakers + 8) || (speaker == kMiddle && (bits & kMiddleIsSilent) != 0);
    };
    const auto SpeakerCount = [&] {
        uint32_t count = Load32(out + 12);
        if (Load32(speakers + 8) != kNone)
            --count;
        if ((bits & kMiddleIsSilent) != 0)
            --count;
        return Single(double(count));
    };

    for (uint32_t channel = 0; channel < Load32(source + 60); ++channel)
    {
        const bool hasSeveral = Load32(source + 60) > 1;
        const uint32_t angleAt = Load32(source + 68) + channel * 4;
        const bool isForLowTones = hasSeveral && Real(angleAt) == Real(kWholeTurn);
        if (hasSeveral && !isForLowTones)
        {
            // Turns the first direction around the axis
            ctx.f1.f64 = Real(angleAt);
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64), sine = Sine(Real(angleAt)), rest = Single(one - cosine);
            const Vector a = ReadVector(source + 16);
            const double xy = Single(Single(a.y * a.x) * rest), yz = Single(Single(a.y * a.z) * rest), xz = Single(Single(a.x * a.z) * rest);
            const double xs = Single(a.x * sine), ys = Single(a.y * sine), zs = Single(a.z * sine);
            const double xx = Single(Single(a.x * a.x) * rest + cosine), yy = Single(Single(a.y * a.y) * rest + cosine),
                         zz = Single(Single(a.z * a.z) * rest + cosine);
            const double x = Single(Single(ys + xz) * first.z + Single(xx * first.x + Single(Single(xy - zs) * first.y)));
            const double y = Single(Single(zs + xy) * first.x + Single(yy * first.y + Single(Single(yz - xs) * first.z)));
            const double z = Single(Single(xz - ys) * first.x + Single(zz * first.z + Single(Single(xs + yz) * first.y)));
            WriteVector(channelAt, {Single(x + Real(source + 28)), Single(y + Real(source + 32)), Single(z + Real(source + 36))});
        }
        else
            Copy(channelAt, source + 28, 12);
        if (isForLowTones)
            continue;

        // The way to it, seen by the listener: to the front, to the right, and up
        Call(ctx, base, vector3d_subtract, channelAt, listener + 24, wayAt);
        const Vector way = ReadVector(wayAt), front = ReadVector(frontAt), right = ReadVector(rightAt), above = ReadVector(aboveAt);
        const auto Along = [&](const Vector& v) { return Single(way.x * v.x + Single(way.z * v.z + Single(way.y * v.y))); };
        const double toRight = Along(right), toFront = Along(front), up = Along(above);
        const uint32_t loudnessAt = Load32(out) + channel * 4;
        const double loudness = Real(loudnessAt);
        StoreFloat(loudnessAt, nothing);
        const double distance = Single(std::sqrt(Single(toFront * toFront + Single(toRight * toRight))));
        if (!(distance > nearly))
        {
            // It is where the listener is: every loudspeaker plays it
            const double each = Single(loudness / SpeakerCount());
            for (uint32_t i = 0; i < Load32(out + 12); ++i)
                if (!IsSilent(i))
                    StoreFloat(Loudness(i, channel), each);
            continue;
        }
        ctx.f1.f64 = toRight;
        ctx.f2.f64 = toFront;
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64);
        // Shares the sound between the two loudspeakers that lie beside this direction
        const auto Play = [&](double howLoud, double from) {
            ctx.f1.f64 = howLoud;
            ctx.f2.f64 = from;
            Call(ctx, base, sound_share_between_speakers, speakers, 0u, 0u, bits, out, channel);
        };
        const double inner = Single(Sine(Real(source + 56)) * up + Real(source + 52));
        if (distance < inner)
        {
            // Within the inner circle it is heard from the other side, too
            const double size = Single(Sine(Real(source + 56)) * up + Real(source + 52));
            ctx.f1.f64 = Single(Single(Single(size - distance) * Real(kQuarterTurn)) / Single(size * Real(kTwo)));
            Call(ctx, base, game_tan);
            const double behind = Single(ctx.f1.f64), before = Single(loudness / Single(behind + one));
            Play(before, angle);
            Play(Single(before * behind), Single(angle + Real(kHalfTurn)));
        }
        else
            Play(loudness, angle);
        // Near the middle, a part of it comes from all of them
        double near = Single(Real(source + 52) * Real(kPerSize));
        if (const double least = Real(kLeastInner); near < least)
            near = least;
        // (Farther away: done)
        if (distance > near)
            continue;
        // At the middle only that counts, at the edge of this area only the direction
        const double share = Single(Single(distance - nearly) / near), each = Single(loudness / SpeakerCount());
        for (uint32_t i = 0; i < Load32(out + 12); ++i)
        {
            if (IsSilent(i))
                continue;
            const uint32_t at = Loudness(i, channel);
            StoreFloat(at, Single(Real(at) * share));
            StoreFloat(at, Single(Single(one - share) * each + Real(at)));
        }
    }
    return ctx.r3.u32;
})
