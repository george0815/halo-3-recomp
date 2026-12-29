// Medium-sized functions from many places: cutting shapes, moving faces, who is in a fight, playing a sound, fitting a shader to
// a model, and what a player does with the controller.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace motor_states = h3::native::motor_states;

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820C3C40, prop_has_vehicle);
H3_GAME_FUNCTION(820F0868, animation_fixed_to_real);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8E38, sound_get_distance);
H3_GAME_FUNCTION(820F9390, sound_get_gain);
H3_GAME_FUNCTION(820FA068, sound_choose_pitch_range);
H3_GAME_FUNCTION(820FA280, sound_choose_permutation);
H3_GAME_FUNCTION(820FA7E8, sound_channel_start);
H3_GAME_FUNCTION(820FA928, cached_tag_resource_request);
H3_GAME_FUNCTION(821F7A30, counted_sound_use_add);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::LookAt;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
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
    using objects::TruncateToInt32;

    constexpr uint32_t kSeenSeconds = 0x82024264;  // 5.0: for how many seconds a player still counts as seen; and more reach for a weapon

    // Keeps a number between two others; one that isn't a number (NaN) becomes the smaller one
    double Clamp(double value, double least, double most)
    {
        if (!(value > least))
            return least;
        return value < most ? value : most;
    }

    // Goes from an object to what it sits in or hangs on, until there is nothing more
    uint32_t RootObject(const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            root = object;
        return root;
    }

    // An instruction that reads one number of a corner (position, color, ...) from memory: three words
    //   +0  bits 20-26 which stream (a list of corners), bits 27-29 how many words to read at once, minus 1
    //   +4  bits 0-11 where each of the four parts goes, bits 16-21 format, bit 30: goes on with what was read before
    //   +8  bits 0-7 how long a corner is, bits 8-30 where in the corner, in words
    uint32_t StreamOf(uint32_t instruction) { return Load32(instruction) & 0x07F00000; }
    // A key to sort by: the stream's number / 3 above, and the rest below
    int32_t StreamKey(uint32_t instruction)
    {
        const uint32_t word = Load32(instruction);
        return int32_t((word >> 18 & 0x7C) | (word >> 25 & 3));
    }
    int32_t OffsetOf(uint32_t instruction) { return int32_t(Load32(instruction + 8) << 1) >> 9; }
    int32_t WordsOf(uint32_t instruction) { return Load8(0x820058F8 + (Load16(instruction + 4) & 0x3F)); }
}

// Cuts off the part of a flat shape that lies behind a plane.
//   In:  r3 the plane {x, y, z, distance}; r6 how many corners; r7 the corners {x, y, z}; r9 where to put the new corners, 128 at
//        most
//   Out: r3 how many corners are left
// (name unconfirmed)
H3_REPLACE_INT(82155718, polygon_clip_to_plane, {
    const uint32_t plane = ctx.r3.u32, corners = ctx.r7.u32, out = ctx.r9.u32;
    const int32_t count = int32_t(ctx.r6.u32);
    constexpr int32_t kMost = 128;
    if (count <= 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // How far is a corner in front of the plane? The original adds the three products in different orders, which changes the
    // last digit: `first` is the one that it begins with, then `second`
    auto distance = [&](uint32_t corner, uint32_t first, uint32_t second) {
        const uint32_t third = 3 - first - second;
        auto product = [&](uint32_t axis) { return Real(plane + axis * 4) * Real(corner + axis * 4); };
        double sum = Single(product(first));
        sum = Single(product(second) + sum);
        sum = Single(product(third) + sum);
        return Single(Single(sum - Real(plane + 12)) - Real(0x82000934));
    };
    const double zero = Real(kZero);
    int32_t written = 0;
    // Go along the edges, beginning with the one from the last corner to the first
    uint32_t before = corners + uint32_t(count - 1) * 12;
    double beforeDistance = distance(before, 2, 1);
    bool beforeInside = !(beforeDistance < zero);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t corner = corners + uint32_t(i) * 12;
        double now;
        if (i >= count - count % 4)
            now = distance(corner, 2, 0);
        else if (i % 4 == 1)
            now = distance(corner, 1, 2);
        else
            now = distance(corner, 0, 1);
        const bool inside = !(now < zero);
        if (inside != beforeInside)
        {
            // The edge goes through the plane: a new corner where it does
            if (written >= kMost)
                return uint32_t(written);
            const double part = Single(beforeDistance / Single(beforeDistance - now));
            for (uint32_t axis = 0; axis < 12; axis += 4)
            {
                const double from = Real(before + axis);
                StoreFloat(out + uint32_t(written) * 12 + axis, Single(Single(Real(corner + axis) - from) * part + from));
            }
            ++written;
        }
        // Corners in front of the plane stay
        if (inside)
        {
            if (written >= kMost)
                return uint32_t(written);
            Copy(out + uint32_t(written) * 12, corner, 12);
            ++written;
        }
        before = corner;
        beforeDistance = now;
        beforeInside = inside;
    }
    return uint32_t(written);
})

// Moves the face of a character on by one tick: it blinks now and then, and its nine expressions (for the sounds of speech) each go to the
// strength that is wanted, then fade.
//   In:  r3 the face's state: +28 nine expressions {time left, strength now, strength after it}, +76 and +80 two more strengths, +84
//        time until the next blink, +88 how far the eyes are closed, +91 bits
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820E5028, face_animation_update, {
    const uint32_t state = ctx.r3.u32, clock = TlsSlot(ctx, kGameTime), wait = state + 84;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), perSecond = Real(0x820332B0);
    // Times are kept as whole numbers of 16 bits, 256 for each second
    auto cutOff = [](double value) { return uint32_t(TruncateToInt32(value)) & 0xFFFF; };
    // A number that the original works out only once
    if ((Load32(kTimeScaleGuard) & 1) == 0)
    {
        StoreFloat(kTimeScale, perSecond);
        Store32(kTimeScaleGuard, Load32(kTimeScaleGuard) | 1);
    }
    // The time until the next blink runs down
    Store16(wait, Load16(wait) - cutOff(Single(Real(kTimeScale) * Real(clock + 8))));

    constexpr uint32_t kUsualWait = 0x8279D7E4;
    const int32_t left = Short(wait), usual = Short(kUsualWait);
    if (left < 0)
    {
        // Over: the next blink comes in 8 to 16 times as long as a blink takes (a third of a second), by chance
        const int32_t least = int16_t(usual * 8), most = int16_t(usual * 16);
        const uint32_t chance = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16;
        Store16(wait, (uint32_t(most - least) * chance >> 16) + uint32_t(least));
        Store16(state + 88, 0);
    }
    else if (left < usual)
    {
        // The last part: the eyes close and open. How far they are closed is read from a list of ten steps
        Call(ctx, base, animation_fixed_to_real, wait);
        const double seconds = ctx.f1.f64;
        Call(ctx, base, animation_fixed_to_real, kUsualWait);
        const int32_t step = TruncateToInt32(Single(Single(seconds / ctx.f1.f64) * Real(0x82022850)));
        const uint32_t entry = step <= 0 ? 0 : step >= 9 ? 9 : uint32_t(step);
        Store16(state + 88, cutOff(Single(Real(0x8273E648 + entry * 4) * perSecond)));
    }

    // The nine expressions
    const double tick = Real(clock + 8);
    const int32_t tickTime = int16_t(cutOff(Single(tick * perSecond)));
    bool isMoving = false;
    for (uint32_t i = 0; i < 9; ++i)
    {
        const uint32_t time = state + 28 + i * 4, now = time + 2, after = time + 3;
        const int32_t rest = Short(time);
        if (rest > tickTime)
        {
            // Come closer to the strength after it
            const double part =
                ClampToUnit(Single(tick / Single(Single(double(rest)) * Real(0x82000A7C))));
            const double scale = Real(0x82000D68), from = Single(Single(double(Byte(now))) * scale);
            const double to = Single(Single(Single(double(Byte(after))) * scale - from) * part + from);
            const double most = Real(0x82000A40);
            Store8(now, uint32_t(TruncateToInt32(Clamp(Single(to * most), Real(0x82000A88), most))));
            Store16(time, uint32_t(rest - tickTime));
        }
        else if (rest != 0)
        {
            const uint32_t reached = Load8(after);
            Store16(time, 0);
            Store8(now, reached);
        }
        else if (tickTime > 0 && (Load8(state + 91) & 8) == 0)
        {
            // Nothing keeps it on: fade out within ten seconds
            Store8(after, 0);
            Store16(time, 2560);
        }
        if (Byte(now) > 0)
            isMoving = true;
    }
    // Bit 1: something in the face moves, so it has to be drawn that way
    const uint32_t bits = isMoving ? Load8(state + 91) | 2 : Load8(state + 91) & ~2u;
    Store8(state + 91, bits);

    // The first of the two other strengths. Bit 2: it grows; else it fades, slower with bit 3
    const double grow = Real(0x82022518), fade = Real(0x82022510);
    if ((bits & 4) != 0)
    {
        const double first = ClampToUnit(Real(state + 76));
        StoreFloat(state + 76, ClampToUnit(Single(Single(Single(one - first) * grow) + first)));
    }
    else
    {
        const double first = ClampToUnit(Single(Real(state + 76) * ((bits & 8) != 0 ? Real(0x82028BEC) : fade)));
        StoreFloat(state + 76, first);
        if (first < Real(kAlmostNothing))
        {
            StoreFloat(state + 72, zero);
            Store32(state + 64, kNone);
            Store32(state + 68, kNone);
        }
    }
    // The second one never goes out completely
    const double least = Real(0x82022DBC);
    double second = Real(state + 80), change;
    if ((bits & 8) != 0)
    {
        second = Clamp(second, least, one);
        change = Single(Single(one - second) * grow);
    }
    else
    {
        if (!(second > Real(kAlmostNothing)))
            second = Real(kAlmostNothing);
        change = Single(second * fade);
    }
    StoreFloat(state + 80, Clamp(Single(change + second), least, one));
    return 0;
})

// Finds the players who are in a fight now: an AI character that sees one of them is near, or aims at that one.
//   In:  r3 whether only characters count that see the player as their target; r4 whether to look for all of them; r5 where to put
//        one bit for each player, if so
//   Out: r3 the character that was found (the last one if all are looked for), or -1
// (name unconfirmed)
H3_REPLACE_INT(824FA568, players_find_in_combat, {
    const bool strict = (ctx.r3.u32 & 0xFF) != 0, all = (ctx.r4.u32 & 0xFF) != 0;
    const uint32_t playersOut = ctx.r5.u32, clock = TlsSlot(ctx, kGameTime), now = Load32(clock + 12);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t found = kNone;
    if (all)
        Store32(playersOut, 0);
    // Bit 4 of a character's model: it is one of the small ones that don't count
    auto isSmall = [&](uint32_t data) {
        const uint32_t model = Load32(TagData(Load32(data)) + 64);
        return model != kNone && (Load32(TagData(model) + 232) & 0x10) != 0;
    };
    GuestFrame frame(ctx, base, 240);  // +0 the walk through a group, +24 a position, +52 the walk through everything known
    const uint32_t members = frame.Address(8), position = frame.Address(24), search = frame.Address(52);
    // Go through everything that any AI character knows about
    BeginTableSearch(search, TlsSlot(ctx, kProps));
    while (const uint32_t known = Call(ctx, base, data_iterator_next, search))
    {
        // Something that a character knows: +8 the character, +12 the target, +16 the object, +20 since when, +28 how well it is
        // seen, +52 how far away. Is it a player?
        const uint32_t target = TlsElement(ctx, kTargets, Load32(known + 12), 196);
        if (Load8(target + 45) == 0 || Load8(target + 43) == 0)
            continue;
        const uint32_t object = Load32(target + 8), data = Data(ctx, object), player = Load32(data + 380);
        if (player == kNone)
            continue;
        const uint32_t character = Load32(known + 8), actor = Actor(ctx, character), far = known + 52;
        // Leave out characters that are switched off, and small ones
        bool leaveOut = false;
        if (Load8(actor + 9) == 0)
            leaveOut = true;
        else if (Load32(actor + 20) != kNone)
            leaveOut = isSmall(Data(ctx, Load32(actor + 20))) && Real(far) > Real(0x82022C0C);
        else if (Load32(actor + 24) != kNone && !(Real(data + 252) < Real(0x82028BEC)))
        {
            // A swarm: when all of them are small
            Store32(members + 4, kNone);
            Store32(members, Load32(TlsElement(ctx, tls::kSwarms, Load32(actor + 24), 52) + 24));
            leaveOut = true;
            while (const uint32_t member = Call(ctx, base, creature_second_list_iterator_next, members))
                if (!isSmall(member))
                {
                    leaveOut = false;
                    break;
                }
        }
        const uint32_t handle = Load32(search + 4), aimsAt = Load32(actor + 1196);
        const double usual = Real(0x82022BBC);
        if (strict && Real(far) > usual && (Load16(actor + 2314) == 0 || aimsAt != handle))
            leaveOut = true;
        if (leaveOut)
            continue;
        // How far away is it really? Very close is always a fight
        Call(ctx, base, object_get_origin, Load32(known + 16), position);
        const double x = Single(Real(position) - Real(actor + 856)), y = Single(Real(position + 4) - Real(actor + 860));
        const double z = Single(Real(position + 8) - Real(actor + 864));
        const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        bool fights = distance < Real(0x8202A1A4);
        if (!fights)
        {
            // Else it must aim at the player, or at what the player sits in
            bool aims = aimsAt == handle;
            if (aimsAt != kNone && !aims)
            {
                const uint32_t other = Load32(TlsElement(ctx, kProps, aimsAt, 60) + 16);
                aims = other != kNone && RootObject(ctx, other) == RootObject(ctx, object);
            }
            if (aimsAt == kNone || !aims)
                continue;
            // As far as its weapon reaches
            const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, character);
            double reach = True(Call(ctx, base, record_object_is_creature, actor)) ? Real(0x82035AD0) : usual;
            // A weapon can have a reach of its own, which only ever makes it less
            if (weapon != kNone)
            {
                const uint32_t use = Call(ctx, base, character_get_weapon_properties, Load32(actor + 92), Load32(Data(ctx, weapon)));
                if (use != 0 &&
                    ((Load32(use) & 4) != 0 || True(Call(ctx, base, record_object_is_creature, actor)) || Load8(actor + 901) != 0))
                {
                    const double its = Single(Real(use + 20) + Real(kSeenSeconds));
                    if (!(reach > its))
                        reach = its;
                }
            }
            const int32_t seen = Byte(known + 28);
            fights = seen >= 1 && seen <= 2 && distance < reach;
            if (!fights)
            {
                // It doesn't see the player now, but did a short while ago
                if (seen < 3 || Load32(known + 20) == kNone)
                    continue;
                const uint32_t tracking = TlsElement(ctx, kTrackings, Load32(known + 20), 256);
                if (tracking == 0)
                    continue;
                const double near = Real(True(Call(ctx, base, record_object_is_creature, actor)) ? 0x82033B90 : 0x8202B100);
                if (!(distance < near))
                    continue;
                const double ticks = Single(double(Short(clock + 4)));
                const int32_t longest = TruncateToInt32(Single(ticks * Real(kSeenSeconds) + Real(kHalf)));
                fights = int32_t(now - Load32(tracking + 132)) < longest;
            }
        }
        if (!fights)
            continue;
        // One is enough, or note this player and go on
        if (!all)
            return character;
        found = character;
        Store32(playersOut, Load32(playersOut) | ShiftBit(player & 0xFFFF));
    }
    return found;
})

// Lets an AI character choose between shooting at its target and going to where it can see it.
//   In:  r3 character; r4 this behavior's state: +12 what it waits for, +36 bits, +38, +40 and +42 counters, +44 what it does now
//        (0 wait, 1 stay, 2 go on), +48 direction
//   Out: r3 is what the last function left
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_INT(825310C8, behavior_cover_act, {
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle), bits = state + 36, action = state + 44;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t settings = Call(ctx, base, actor_get_cover_properties, handle);
    uint32_t result = settings;
    if (Load16(actor + 1828) == 2)
        Store8(actor + 1628, 1);
    // The switches from +1623 to +1663 tell the rest of the AI what this behavior wants in this tick
    Store8(actor + 1630, 1);
    bool looksAway = false;
    if (const uint32_t target = Load32(actor + 1196); target != kNone)
    {
        const uint32_t known = TlsElement(ctx, kProps, target, 60), clock = TlsSlot(ctx, kGameTime);
        const uint32_t trackingHandle = Load32(known + 20);
        const uint32_t tracking = trackingHandle == kNone ? 0 : TlsElement(ctx, kTrackings, trackingHandle, 256);
        Store8(actor + 1663, 1);
        // It sees the target well, or did within the last second: keep looking there
        if (tracking != 0)
        {
            bool recently = int8_t(Load8(known + 30)) >= 16;
            if (!recently)
            {
                const double seconds =
                    Single(ToReal(Load32(clock + 12) - Load32(tracking + 132)) * Real(clock + 8));
                recently = seconds < Real(kOne);
            }
            if (recently)
                Store8(actor + 1636, 1);
        }
        // Bit 8: it hasn't seen the target for a while
        const int32_t seen = Byte(known + 28);
        const bool sees = seen >= 1 && seen <= 2;
        const double half = Real(kHalf);
        const int32_t unseen = int32_t(Load32(actor + 1212));  // how many ticks
        // There it is again: wait and shoot
        if (sees && (Load16(bits) & 0x100) != 0)
        {
            Store16(state + 42, 0);
            Store16(action, 0);
        }
        const double ticks = Single(double(Short(clock + 4)));
        if (sees)
            Store16(bits, Load16(bits) & ~0x100u);
        else if (unseen > TruncateToInt32(Single(ticks * half + half)))
            Store16(bits, Load16(bits) | 0x100);

        // What to do?
        const uint32_t mode = Load16(actor + 1828);
        if (mode == 2 && (Load16(bits) & 0x10) != 0)
            Store16(action, 2);
        else if (Load8(actor + 1836) != 0 && mode == 1)
        {
            result = Call(ctx, base, actor_has_weapon_that_shoots, handle);
            if (!True(result))
                Store16(action, 1);
            else
            {
                const int32_t longest = TruncateToInt32(Single(ticks * Real(0x820242D8) + half));
                bool choose = false;
                result = Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), 1u);
                if (True(result))
                {
                    // An enemy of the players: go on when the target was away for long
                    if (unseen > longest)
                        choose = Load16(action) == 0;
                    else
                        Store16(action, 0);
                }
                else
                    choose = Load16(action) == 0 && Short(state + 42) > longest;
                if (choose)
                {
                    result = Call(ctx, base, actor_path_get_length, handle, kNone);
                    Store16(action, ctx.f1.f64 < Real(0x82022518) ? 2 : 1);
                }
            }
        }
        switch (Load16(action))
        {
        // Wait where it is, and count for how long
        case 0:
            Store16(state + 42, Load16(state + 42) + 1);
            LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
            break;
        // Stay in its place
        case 1:
            Store32(actor + 1516, 0);
            Store16(actor + 1512, 3);
            break;
        // Go on, toward the direction that it knows
        case 2:
            if ((Load16(bits) & 0x10) != 0)
            {
                // Bit 4: it knows a direction to go to
                LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, state + 48);
                const uint32_t data = Data(ctx, Load32(actor + 20));
                if (Load32(data + uint32_t(Short(data + 358))) == motor_states::kGround)
                {
                    // Does it look somewhere else than there? Only on the flat ground
                    GuestFrame frame(ctx, base, 144);
                    const uint32_t there = frame.Address(0), looks = frame.Address(16);
                    const double zero = Real(kZero);
                    Copy(there, state + 48, 8);
                    StoreFloat(there + 8, zero);
                    Copy(looks, data + 424, 8);
                    StoreFloat(looks + 8, zero);
                    result = Call(ctx, base, vector3d_normalize, looks);
                    if (ctx.f1.f64 > zero)
                    {
                        result = Call(ctx, base, vector3d_normalize, there);
                        if (ctx.f1.f64 > zero)
                        {
                            double same = Single(Real(looks + 4) * Real(there + 4));
                            same = Single(Real(there) * Real(looks) + same);
                            same = Single(Real(there + 8) * Real(looks + 8) + same);
                            looksAway = !(same > Real(0x8202215C));
                        }
                    }
                }
            }
            break;
        }
        if (Load8(actor + 825) != 0)
            Store8(actor + 1623, 1);
    }
    if (Load32(actor + 1196) == kNone)
    {
        // Bit 3: this behavior is over
        Store16(bits, Load16(bits) | 8);
        Store8(actor + 1627, 1);
        return result;
    }
    // A pause that runs down, but not while a certain extra animation plays
    if (const int32_t left = Short(state + 40); left > 0)
    {
        result = Call(ctx, base, unit_does_action, Load32(actor + 20), 24u);
        if (!True(result))
            Store16(state + 40, uint32_t(left - 1));
    }
    const uint32_t now = Load16(bits);
    // Bit 2: this behavior is only for a while. Is that over?
    if ((now & 4) != 0)
    {
        bool over = false;
        if ((now & 0x20) == 0)
        {
            if (!looksAway)
                Store16(state + 38, Load16(state + 38) - 1);
            if (Load8(state + 12) == 4 && Load8(state + 13) == 8 && Load16(state + 16) == 77)
            {
                result = Call(ctx, base, prop_has_vehicle, Load32(actor + 1196));
                over = !True(result);
            }
            else
                over = Load8(actor + 834) != 0 || (!(Real(actor + 1008) < Real(settings + 52)) && Short(state + 38) <= 0);
        }
        Store16(bits, over ? now | 8 : now & ~8u);
    }
    Store8(actor + 1627, 1);
    return result;
})

// Starts to play a sound for one listener: finds a free place, works out how loud and how high it is, and chooses a recording.
//   In:  r3 sound tag; r4 listener; r5 what was asked for: +0 bits that say which of the others are set; r6 which line of a
//        dialogue, or -1
//   Out: r3 the new sound, or -1
// (name unconfirmed)
H3_REPLACE_INT(821A2FE0, sound_play_for_listener, {
    const uint32_t tag = ctx.r3.u32, listener = ctx.r4.u32, request = ctx.r5.u32, line = ctx.r6.u32, sound = TagData(tag);
    const uint32_t asked = Load32(request), source = request + 12, seed = h3::hooks::LocalRandomSeedAddress();
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSilence = 0x8203AA58;
    const uint32_t cache = Load32(kSoundTags), kind = Load32(cache + 16) + uint32_t(Short(sound + 12)) * 68;
    // How loud, in decibels? A little by chance, and what was asked for (bit 7)
    const double loudest = Real(kind + 32), least = Real(kind + 28), more = Real((asked & 0x80) != 0 ? request + 156 : kSilence - 4);
    const double chance = NextRandomUnit(seed);
    const double loudness = Single(more + Single(Single(chance * loudest + 0.0) + least));
    ctx.f1.f64 = Real(request + 16);
    const double own = double(std::bit_cast<float>(Call(ctx, base, sound_get_gain, sound, Load32(request + 20))));
    // Below -64 decibels nobody would hear it
    if (!(Single(own + loudness) > Real(kSilence)))
        return kNone;
    // Take a free entry of the table of all sounds that play
    const uint32_t slot = Call(ctx, base, datum_new, Load32(kPlayedSounds));
    if (slot == kNone)
        return kNone;
    const uint32_t played = Element(Load32(kPlayedSounds), slot, 192), its = played + 24;
    // Far away, it is heard later, since sound needs time: about 9 thousandths of a second for each world unit (340 m/s). Bit 11 switches
    // that off, and bit 9 of the tag too
    int32_t delay = 0;
    if ((asked & 0x800) == 0 && Load8(Load32(kSoundSystem) + listener * 80 + 182) != 0)
    {
        if ((Load16(sound) >> 9 & 1) != 0)
            delay = TruncateToInt32(Real(kZero));
        else
        {
            Call(ctx, base, sound_get_distance, listener, source);
            delay = TruncateToInt32(Single(Single(std::sqrt(ctx.f1.f64)) * Real(0x8274B830)));
        }
    }
    // Fill it in: which kind of request, for whom, how loud and how high
    Store8(played + 2, 0);
    Store16(played + 176, 0xFFFF);
    Store16(played + 6, Load32(request + 4));
    Store8(played + 169, listener);
    // How high: by chance too
    const double low = Single(double(Short(kind + 36))), high = Single(double(Short(kind + 38)));
    const double pitchChance = NextRandomUnit(seed);
    StoreFloat(played + 156, loudness);
    StoreFloat(played + 152, Single(Single(high - low) * pitchChance + low));
    Store32(played + 160, Load32(seed));
    Store16(played + 4, (asked & 2) != 0 ? Load32(request + 8) : 0);
    Store32(played + 16, (asked & 8) != 0 ? Load32(request + 88) : kNone);
    // Where it comes from
    Call(ctx, base, memory_copy, its, source, 76u);
    // What the tag says about it, and its class
    if ((Load16(sound) & 4) != 0)
        Store16(its, Load16(its) | 1);
    if ((Load16(Call(ctx, base, sound_class_get, uint32_t(Byte(sound + 2))) + 10) >> 2 & 1) != 0)
        Store16(its, Load16(its) | 0x80);
    Store8(played + 170, (asked & 0x40) != 0 ? Load16(request + 150) : 0xFF);
    Store8(played + 171, (asked & 0x200) != 0 ? Load8(request + 152) : 0xFF);
    Store32(played + 8, (asked & 0x100) != 0 ? Load32(request + 160) : kNone);
    if ((asked & 0x10) != 0)
    {
        // It belongs to a group of sounds that count as one: count one more. The lowest two bits are something else
        const uint32_t group = Call(ctx, base, counted_sound_use_add, Load32(request + 92));
        Store32(played + 172, group);
        if (group != kNone)
            if (const uint32_t entry = Element(Load32(kSoundImpulses), group, 28); Load32(entry + 4) != kNone)
                Store8(entry + 3, Load8(entry + 3) + 4);
    }
    else
        Store32(played + 172, kNone);
    Store8(played + 3, 0xFF);
    if ((asked & 0x20) != 0)
    {
        // Who asked for it: up to 48 bytes
        const uint32_t size = Load16(request + 148);
        Store32(played + 20, Load32(request + 96));
        Call(ctx, base, memory_copy, played + 100, request + 100, size > 48 ? 48u : size);
    }
    else
        Store32(played + 20, 0);

    // Which recording? Bit 10: a certain one; or the line of a dialogue in this language; or one that fits to how high it is
    uint32_t variant = 0, recording;
    if ((asked & 0x400) != 0)
    {
        recording = Load16(request + 166);
        variant = Load16(request + 164);
    }
    else
    {
        if (line != kNone)
        {
            const int32_t language = Byte(sound + 16);
            if (language != -1)
                if (const uint32_t lines = Load32(cache + 164) + uint32_t(language) * 36; lines != 0)
                    if (const uint32_t its = Load16(Load32(lines + 4) + line * 16); its != 0xFFFF)
                        variant = its;
        }
        else
        {
            const uint32_t range = Load32(cache + 28) + uint32_t(Short(sound + 14)) * 20;
            const double from = Single(double(Short(range + 8))), to = Single(double(Short(range + 10)));
            const double at = Single(Single(to - from) * Real(request + 16) + from);
            ctx.f1.f64 = Single(at + Real(played + 152));
            ctx.r5.u64 = kNone;  // the 3rd place: the number before takes the 2nd
            variant = Call(ctx, base, sound_choose_pitch_range, sound);
        }
        recording = Call(ctx, base, sound_choose_permutation, sound, variant);
    }
    // Get the channel ready
    Call(ctx, base, sound_channel_start, slot, tag, variant, recording, 0u);
    Store8(played + 168, line);
    Store32(played + 188, 0);
    Store32(played + 184, 0);
    // When does it begin? Bits 8 and 11: always at once
    const uint32_t now = Load32(Load32(kSoundSystem) + 168), itsBits = Load16(its);
    if (delay > 100 && (itsBits >> 8 & 1) == 0 && (itsBits >> 11 & 1) == 0)
    {
        Store32(played + 148, now + uint32_t(delay));
        Store16(played + 4, Load16(played + 4) | 1);
    }
    else
        Store32(played + 148, now);
    // Have its data loaded now, so that it is there in time
    Call(ctx, base, cached_tag_resource_request, played, 0u);
    return slot;
})

// Changes a shader's instructions so that they read corners in the form in which a model has them. A shader is written without
// knowing that form, so this happens when both come together.
//   In:  r3 the shader: +896 where its lists are, one pair for each version, +68 its instructions for reading (416 bytes for each
//        version); r4 where to put them, 12 bytes each; r5 the form: +24 how many parts, +52 the parts (12 bytes each: +0 stream,
//        +2 place in the corner, +4 how it is stored, +9 what it is and +10 which of those); r6 how long a corner of each stream
//        is, a byte each; r7 which version
//   Out: r3 a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82176760, shader_patch_vertex_reads, {
    const uint32_t shader = ctx.r3.u32, code = ctx.r4.u32, form = ctx.r5.u32, lengths = ctx.r6.u32, version = ctx.r7.u32;
    const uint32_t lists = Load32(shader + (version + 112) * 8) + shader + 872;
    const uint32_t count = Load32(lists + 28), parts = Load32(form + 24);
    // This shader reads no corners
    if (count == 0)
        return shader;
    // One word for each instruction: bits 0-11 where it goes, bits 12-15 what it reads and 16-19 which of those, bits 20-21 a
    // group begins or ends here
    const uint32_t list = lists + (Load32(lists + 24) + 9) * 4, templates = shader + version * 416 + 68;
    GuestFrame frame(ctx, base, 512);
    const uint32_t made = frame.Address(16);
    auto entry = [&](uint32_t i) { return Load32(list + i * 4); };
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t from = templates + i * 12, to = made + i * 12;
        uint32_t first = Load32(from), second = Load32(from + 4), third = Load32(from + 8);
        // Find the part of the corner that it wants. There is none: four fixed numbers
        uint32_t part = 0;
        for (uint32_t k = 0; k < parts && part == 0; ++k)
        {
            const uint32_t at = form + 52 + k * 12;
            if (Load8(at + 9) == (entry(i) >> 12 & 15) && Load8(at + 10) == (entry(i) >> 16 & 15))
                part = at;
        }
        uint32_t stream = 0, offset = 0, format = 6, signs = 0;
        uint32_t source[4] = {4, 4, 4, 5};  // where x, y, z and w come from: 0-3 a number that was read, 4 = 0, 5 = 1
        if (part != 0)
        {
            const uint32_t stored = Load32(part + 4);
            stream = Load16(part);
            offset = Load16(part + 2);
            format = stored & 0x3F;
            signs = stored & 0x300;
            const uint32_t channels[4] = {stored >> 10 & 7, stored >> 13 & 7, stored >> 16 & 7, stored >> 19 & 7};
            for (uint32_t k = 0; k < 4; ++k)
                // Two bytes of each pair are the other way round
                source[k] = (stored & 0xC0) == 0x40 && channels[k] < 4 ? channels[k] ^ 1 : channels[k];
        }
        // The streams are counted from the end of a table of 96, three in each row
        const uint32_t place = 95 - stream;
        // Put the stream, the format, the place and the length into the instruction's three words
        first = (first & ~0x3FF00000u) | (place % 3) << 25 | (place / 3) << 20;
        second = (second & 0xBFC0CFFF) | format << 16 | signs << 4;
        third = (third & 0x80000000) | (offset << 6 & 0x7FFFFF00) | Load8(lengths + stream);
        Store32(to, first);
        Store32(to + 8, third);
        // Where does each of the four numbers come from now? 4 and 5 stay a fixed 0 and 1, 7 = it isn't needed
        for (uint32_t k = 0; k < 12; k += 3)
        {
            const uint32_t wanted = second >> k & 7;
            const uint32_t picked = wanted < 4 ? source[wanted] : uint32_t(Load16(0x820058E4 + wanted * 2)) >> 1;
            second = (second & ~(7u << k)) | picked << k;
        }
        Store32(to + 4, second);
    }

    // Within a group, instructions that read the same corner should follow each other: then the chip reads memory only once
    uint32_t at = 0;
    while (true)
    {
        while (at < count && (entry(at) & 0x300000) == 0)
            ++at;
        uint32_t end = at + 1;
        while (end < count && (entry(end) & 0x300000) == 0)
            ++end;
        if (at >= count || end >= count)
            break;
        const uint32_t group = made + at * 12, size = end - at + 1;
        at = end + 1;
        // Both bits at the end: the last one stays there, and its stream comes last
        const bool fixedEnd = (entry(end) & 0x300000) == 0x300000;
        const int32_t lastStream = fixedEnd ? StreamKey(made + end * 12) : -1;
        const uint32_t sorted = fixedEnd ? size - 1 : size;
        for (uint32_t i = 0; i + 1 < sorted; ++i)
            for (uint32_t j = i + 1; j < sorted; ++j)
            {
                const uint32_t a = group + i * 12, b = group + j * 12;
                const int32_t streamA = StreamKey(a), streamB = StreamKey(b);
                int32_t order = streamB - streamA;
                if (order == 0)
                {
                    // The same stream: by place, then the smaller one first
                    order = OffsetOf(a) - OffsetOf(b);
                    if (order == 0)
                        order = WordsOf(a) - WordsOf(b);
                }
                else if (lastStream == streamA)
                    order = 1;
                else if (lastStream == streamB)
                    order = -1;
                if (order <= 0)
                    continue;
                for (uint32_t k = 0; k < 12; k += 4)
                {
                    const uint32_t word = Load32(a + k);
                    Store32(a + k, Load32(b + k));
                    Store32(b + k, word);
                }
            }
        // One that lies within eight words of the first of its stream takes from what that one has read
        uint32_t leader = group;
        for (uint32_t i = 1; i < size; ++i)
        {
            const uint32_t next = group + i * 12;
            const uint32_t from = uint32_t(OffsetOf(leader)), to = uint32_t(OffsetOf(next));
            const uint32_t words = uint32_t(WordsOf(next)) - from + to;
            if (StreamOf(leader) != StreamOf(next) || from > to || words > 8)
            {
                leader = next;
                continue;
            }
            const uint32_t word = Load32(leader), reads = word >> 27 & 7, needs = words - 1;
            Store32(leader, (word & ~0x38000000u) | ((reads > needs ? reads : needs) & 7) << 27);
            Store32(next + 4, Load32(next + 4) | 0x40000000);
        }
    }

    // Put them into the shader
    uint32_t leftover = shader;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t to = code + (entry(i) & 0xFFF) * 12;
        leftover = to;
        if (to != made + i * 12)
            leftover = Call(ctx, base, memory_copy, to, made + i * 12, 12u);
    }
    return leftover;
})

// Notes what a player pressed, for scripts that wait for that (such as the training at the beginning), and takes away what a script
// has switched off.
//   In:  r3 the buttons: +203 and +204 which ones are used for two actions, 12 bytes for each button; r4 what the player wants to do:
//        +0 move, +16 and +20 look, +24, +28 and +32 bits
//   Out: r3 the first one
// (name unconfirmed)
H3_REPLACE_INT(82216068, player_input_note_for_scripts, {
    const uint32_t buttons = ctx.r3.u32, wants = ctx.r4.u32, moreBits = wants + 28, lastBits = wants + 32;
    // +0 what was done, +4 what was used up, +8 what is switched off
    const uint32_t script = TlsSlot(ctx, tls::kPlayerControlGlobals), used = script + 4, off = script + 8;
    ppc::FlushModeOff flushModeOff(ctx);
    auto note = [&](bool done, uint32_t bit) {
        if (done)
            Store32(script, Load32(script) | bit);
    };
    // Note what the player does, one bit for each action
    note((Load16(lastBits) & 4) != 0, 1);
    note((Load32(wants + 24) & 2) != 0, 2);
    note((Load32(wants + 24) & 0x10000000) != 0, 0x20);
    note((Load32(wants + 24) & 4) != 0, 0x100000);
    note((Load32(wants + 24) & 0x20) != 0, 0x40);
    note((Load32(moreBits) & 0x10) != 0, 4);
    note((Load32(moreBits) & 0x20) != 0, 8);
    note((Load32(moreBits) & 4) != 0, 0x200);
    note((Load32(moreBits) & 1) != 0, 0x80);
    note((Load32(moreBits) & 2) != 0, 0x100);
    note((Load16(lastBits) & 0x1000) != 0, 0x2000000);
    note((Load16(lastBits) & 0x2000) != 0, 0x4000000);
    const double zero = Real(kZero);
    note(Real(wants + 8) > zero, 0x10);
    // Two buttons: +2 how long it is held, +3 bit 0: it was used up, +8 for what it is used now, +9 for what it may be used (-1 =
    // everything)
    auto isHeld = [&](uint32_t which, uint32_t action) {
        const uint32_t button = buttons + Load8(buttons + which) * 12;
        Store8(button + 8, action);
        if ((Load8(button + 3) & 1) != 0)
            return false;
        const int32_t only = Byte(button + 9);
        return (only == -1 || only == Byte(button + 8)) && Load8(button + 2) != 0;
    };
    // The two actions that can share a button with others
    note(isHeld(203, 11), 0x40000);
    note(isHeld(204, 12), 0x80000);
    // Each direction has two bits, for up and down or left and right
    auto noteBoth = [&](uint32_t at, uint32_t bit) {
        const double value = Real(wants + at);
        note(value > zero, bit);
        note(value < zero, bit << 1);
    };
    noteBoth(20, 0x400);
    noteBoth(16, 0x1000);
    noteBoth(0, 0x4000);
    noteBoth(4, 0x10000);
    noteBoth(36, 0x800000);

    // Three actions can be used up or switched off. Switched off only counts until the player lets go of the button
    auto takesAway = [&](uint32_t bit, bool pressed) {
        if ((Load32(used) & bit) != 0)
            return true;
        if ((Load32(off) & bit) == 0)
            return false;
        Store32(off, pressed ? Load32(off) | bit : Load32(off) & ~bit);
        return true;
    };
    // Take away what is switched off, as if it hadn't been pressed
    if (takesAway(1, (Load16(lastBits) >> 2 & 1) != 0))
        Store16(lastBits, (Load16(lastBits) & 0xFFF1) | 8);
    if (takesAway(4, (Load32(moreBits) >> 4 & 1) != 0))
        Store32(moreBits, Load32(moreBits) & ~0x10u);
    if (takesAway(8, (Load32(moreBits) >> 5 & 1) != 0))
        Store32(moreBits, Load32(moreBits) & ~0x20u);

    // The view may only go up, or only down
    const uint32_t up = wants + 20, side = wants + 16, done = Load32(script);
    if ((done >> 21 & 1) != 0)
        StoreFloat(up, std::fabs(Real(up)));
    else if ((done >> 22 & 1) != 0)
        StoreFloat(up, -std::fabs(Real(up)));
    // Or not at all in one direction
    auto limit = [&](uint32_t bit, uint32_t value, bool above) {
        if ((Load32(off) >> bit & 1) != 0 && Real(value) > zero == above)
            StoreFloat(value, zero);
    };
    limit(12, side, true);
    limit(13, side, false);
    limit(10, up, true);
    limit(11, up, false);
    return buttons;
})
