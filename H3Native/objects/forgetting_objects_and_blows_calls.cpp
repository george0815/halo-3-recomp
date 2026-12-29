// What else has to know about a change of an object: its motor state, players, weapons in hand, other objects; and how hard things hit each other.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821D9C98, player_end_life);
H3_GAME_FUNCTION(82255000, group_get_bounds);
H3_GAME_FUNCTION(82277A28, engine_forget_goal_object);
H3_GAME_FUNCTION(8229E140, visible_objects_list_update);
H3_GAME_FUNCTION(8232F590, object_stick_to_partner);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8236D508, unit_state_change);  // motor_set_state
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(82476F50, first_person_set_weapon);
PPC_EXTERN_FUNC(sub_82611AE0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // What a unit is doing is called the state of its motor (see types/motor_names.h). Each state has functions, at these places in its description
    enum : uint32_t { kChooseNext = 20, kForget = 24, kUpdate = 44, kMoveMatrices = 52 };
    // Where the state's number is in an object's data; and the description of a state, or 0
    uint32_t StateAt(const PPCContext& ctx, uint32_t object)
    {
        const uint32_t data = Data(ctx, object);
        return data + uint32_t(Short(data + 358));
    }
    uint32_t StateInfo(uint32_t state)
    {
        return state == kNone ? 0 : Load32(kMotorStates + state * 4);
    }
    // Calls one of these functions for a unit, if its state has it. The object is the first argument, others are passed on as they came
    uint32_t CallState(PPCContext& ctx, uint8_t* base, uint32_t function)
    {
        const uint32_t object = ctx.r3.u32, info = StateInfo(Load32(StateAt(ctx, object)));
        if (info == 0 || Load32(info + function) == 0)
            return object;
        return CallIndirect(ctx, base, Load32(info + function), object);
    }
    // The type of an object, as a bit
    uint32_t TypeBit(const PPCContext& ctx, uint32_t object) { return 1u << (Byte(Data(ctx, object) + 154) & 31); }

    // Four numbers at once, as the console's vector unit works with them: numbers that are almost 0 count as 0
    struct Four { float n[4]; };
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
    float Times(float a, float b) { const float product = Flushed(a) * Flushed(b); return Flushed(product); }
    float Plus(float a, float b) { const float sum = Flushed(a) + Flushed(b); return Flushed(sum); }
    float Number(uint32_t at) { return float(Real(at)); }
    Four LoadFour(uint32_t at) { return {Number(at), Number(at + 4), Number(at + 8), Number(at + 12)}; }
    void StoreFour(uint32_t at, const Four& v)
    {
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(at + i * 4, v.n[i]);
    }
    template <typename Rule>
    Four Each(const Four& a, const Four& b, Rule rule)
    {
        return {rule(a.n[0], b.n[0]), rule(a.n[1], b.n[1]), rule(a.n[2], b.n[2]), rule(a.n[3], b.n[3])};
    }
    Four operator*(const Four& a, const Four& b) { return Each(a, b, Times); }
    Four operator-(const Four& a, const Four& b) { return Each(a, b, [](float x, float y) { return Plus(x, -y); }); }
    Four operator*(const Four& a, double by) { const float b = float(by); return a * Four{b, b, b, b}; }
    double Dot3(const Four& a, const Four& b)
    {
        // The order matters for the last digit: x is added at the end
        const float yz = Plus(Times(a.n[1], b.n[1]), Times(a.n[2], b.n[2]));
        return Plus(Times(a.n[0], b.n[0]), yz);
    }
    Four Next(const Four& v) { return {v.n[1], v.n[2], v.n[0], v.n[3]}; }      // y, z, x
    Four Previous(const Four& v) { return {v.n[2], v.n[0], v.n[1], v.n[3]}; }  // z, x, y
}

// Gives a unit's motor state the chance to change the matrices of its bones.
//   In:  r3 the unit; the others are for the state's function
//   Out: r3 is what that leaves
// (name unconfirmed)
H3_REPLACE_INT(82107F70, motor_move_matrices, {
    return CallState(ctx, base, kMoveMatrices);
})

// Asks a unit's motor state whether another state follows (such as from standing to falling), and changes to that.
//   In:  r3 the unit; the others are for the state's function
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82107FD0, motor_update_state, {
    const uint32_t unit = ctx.r3.u32, stateAt = StateAt(ctx, unit), info = StateInfo(Load32(stateAt));
    GuestFrame frame(ctx, base, 96);
    // Without a state there is nothing to ask
    if (info == 0)
        return ctx.r3.u32;
    const uint32_t wish = frame.Address(0);  // {(byte) the new state gets a task at once, +1 (byte) .., ..}
    Store8(wish, 0);
    Store8(wish + 1, 0);
    const uint32_t next = CallIndirect(ctx, base, Load32(info + kChooseNext), unit, wish);
    if (next == kNone)
        return next;
    Call(ctx, base, unit_state_change, stateAt, unit, next);
    if (Load8(wish) != 0)
        Call(ctx, base, motor_submit_task, unit, wish);
    return ctx.r3.u32;
})

// Lets a unit's motor state do its work for this tick.
//   In:  r3 the unit; the others are for the state's function
//   Out: r3 is what that leaves
// (name unconfirmed)
H3_REPLACE_INT(821085C8, motor_update_in_state, {
    return CallState(ctx, base, kUpdate);
})

// How hard does an object hit another one, or the level? Takes the middle of all places where they touch, and calculates by how much the blow
// changes the object's speed.
//   In:  r3 the object's bodies {.., +8 object, .., +32 their parts, 72 bytes each {the contacts, .., +40 speed, .., +64 the library's body}}; r4
//        which part; r5 the other object, or -1 for the level; r6 which part of that; r7, r8 and r9 where to put the results
//   Out: r3 = 1 if they touch, else 0; r7 the change of speed; r8 the middle of the places; r9 the direction there
// (name unconfirmed)
H3_REPLACE_INT(82109290, objects_get_blow, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kUp = 0x8203AAE4, kSmallest = 0x82033B94;  // 0.00001
    constexpr uint32_t kBodySize = 144, kPartSize = 72, kContactSize = 68, kGetTurning = 36;
    enum : uint32_t { kMovedByGame = 6, kFixed = 7 };
    const uint32_t own = ctx.r3.u32, ownPart = ctx.r4.u32, other = ctx.r5.u32, otherPart = ctx.r6.u32;
    const uint32_t resultAt = ctx.r7.u32, placeAt = ctx.r8.u32, directionAt = ctx.r9.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t bodies = Load32(kPhysicsBodies);
    uint32_t others = 0;
    if (other != kNone)
        if (const uint32_t data = Data(ctx, other); data != 0 && Load32(data + 160) != kNone)
            others = Element(bodies, Load32(data + 160), kBodySize);

    // Goes through everything that the object touches {.., +20 the other object, +24 place, +36 direction, ..}
    const uint32_t contacts = frame.Address(0);  // {(byte) 0: not all, +4 object, +8 (16 bits) part, +10 (16 bits) which contact}
    Store16(contacts + 8, 0);
    Store8(contacts, 0);
    Store16(contacts + 10, kNone);
    Copy(placeAt, kZeroVector, 12);
    Copy(directionAt, kZeroVector, 12);
    Store32(contacts + 4, Load32(own + 8));
    int32_t count = 0;
    const auto HasNext = [&] {
        Call(ctx, base, object_contact_iterator_next, contacts);
        return True(Call(ctx, base, object_contact_iterator_is_valid, contacts));
    };
    while (HasNext())
    {
        const uint32_t parts = Load32(Element(bodies, Load32(Data(ctx, Load32(contacts + 4)) + 160), kBodySize) + 32);
        const uint32_t list = Load32(parts + uint32_t(Short(contacts + 8)) * kPartSize);
        const uint32_t contact = list + uint32_t(Short(contacts + 10)) * kContactSize;
        if (Load32(contact + 20) != other)
            continue;
        ++count;
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(placeAt + axis, Single(Real(contact + 24 + axis) + Real(placeAt + axis)));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(directionAt + axis, Single(Real(directionAt + axis) + Real(contact + 36 + axis)));
    }
    // They don't touch
    if (count == 0)
        return 0;
    const double share = Single(Real(kOne) / double(float(count)));
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(placeAt + axis, Single(Real(placeAt + axis) * share));
    Call(ctx, base, vector3d_normalize_with_fallback, directionAt, kUp);

    // How fast do the two move towards each other at that place? For that, both their speed and their turning count
    const auto Three = [](uint32_t at) { return Four{Number(at), Number(at + 4), Number(at + 8), 0}; };
    const Four place = Three(placeAt), direction = Three(directionAt), none = {0, 0, 0, 0};
    const uint32_t ownPartAt = Load32(own + 32) + ownPart * kPartSize, body = Load32(ownPartAt + 64);
    const uint32_t otherPartAt = others != 0 ? Load32(others + 32) + otherPart * kPartSize : 0;
    const uint32_t otherBody = others != 0 ? Load32(otherPartAt + 64) : Load32(Load32(kHavokWorld) + 36);
    const auto Cross = [](const Four& a, const Four& b) { return Next(a) * Previous(b) - Previous(a) * Next(b); };
    const auto Speed = [&](const Four& speed, uint32_t of, const Four& fromMiddle) {
        const Four turning = Cross(LoadFour(of + 400), fromMiddle);
        return Each(speed, turning, Plus);
    };
    const Four ownArm = place - LoadFour(body + 256), otherArm = place - LoadFour(otherBody + 256);  // from the middle of each to the place
    const Four ownSpeed = Speed(Three(ownPartAt + 40), body, ownArm);
    const Four otherSpeed = Speed(others != 0 ? Three(otherPartAt + 40) : none, otherBody, otherArm);
    const double bounce = Real(kZero);  // the original can calculate with things that bounce back, but doesn't
    const double wanted = -Single(Single(Single(std::sqrt(bounce)) + Real(kOne)) * Dot3(direction, ownSpeed - otherSpeed));

    // How easily each of them is moved there: by its weight, and by how easily it turns
    const auto Turns = [&](uint32_t of, const Four& arm, uint32_t matrix, uint32_t arrow, uint32_t out) {
        CallMethod(ctx, base, of + 160, kGetTurning, matrix);
        StoreFour(arrow, Cross(arm, direction));
        Call(ctx, base, sub_82611AE0, out, matrix, arrow);
        const Four turned = Cross(LoadFour(out), arm);
        StoreFour(out, turned);
        return turned;
    };
    double easily = Real(kZero);
    Four turns = none;
    if (Load8(body + 168) != kFixed)
    {
        turns = Turns(body, ownArm, frame.Address(80), frame.Address(48), frame.Address(16));
        easily = Real(body + 380);
    }
    if (const uint32_t moves = Load8(otherBody + 168); moves != kFixed && moves != kMovedByGame)
    {
        const Four otherTurns = Turns(otherBody, otherArm, frame.Address(128), frame.Address(64), frame.Address(32));
        if (const double light = Real(otherBody + 380); light != Real(kZero))
            easily = Single(Single(light + Dot3(direction, Each(turns, otherTurns, Plus))) + easily);
    }
    const double blow = std::fabs(easily) < Real(kSmallest) ? Real(kZero) : Single(wanted / easily);
    StoreFloat(resultAt, Single((blow < Real(kZero) ? -blow : blow) * Real(body + 380)));
    return 1;
})

// Looks whether an object lies so in another one that it should be fixed to it (sub_8232F590). Nothing special happens before.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210DF30, object_fix_to_what_it_touches, {
    return Call(ctx, base, object_stick_to_partner, ctx.r3.u32, 0u);
})

// The same for objects for which it is switched on.
//   In:  r3 the object {.., +172 flags: bit 20 may be fixed to others}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210EDE8, object_fix_to_what_it_touches_if_allowed, {
    const uint32_t object = ctx.r3.u32;
    if ((Load32(Data(ctx, object) + 172) >> 20 & 1) == 0)
        return object;
    return Call(ctx, base, object_stick_to_partner, object, 0u);
})

// Gives a ball that contains all bodies of an object, if it has more than one.
//   In:  r3 its bodies {.., +8 the object, .., +36 how many}; r4 where to put the ball's middle; r5 where to put its radius; r6 passed on
//   Out: r3 = 1 if it was calculated; 0 if not needed
// (name unconfirmed)
H3_REPLACE_INT(8210F668, object_bodies_get_ball, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kUsesOwnBall = 2, kLittleMore = 0x8203AA78;  // 0.001
    const uint32_t bodies = ctx.r3.u32, middleAt = ctx.r4.u32, radiusAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    if ((Load32(TagData(Load32(Data(ctx, Load32(bodies + 8)))) + 28) & kUsesOwnBall) != 0 || int32_t(Load32(bodies + 36)) <= 1)
        return 0;
    const uint32_t box = frame.Address(48);  // for each direction the lowest and the highest number
    if (!True(Call(ctx, base, group_get_bounds, bodies, box, radiusAt, ctx.r6.u32)))
        return 0;
    const Four lowest = {Number(box), Number(box + 8), Number(box + 16), 0}, highest = {Number(box + 4), Number(box + 12), Number(box + 20), 0};
    const Four middle = Each(lowest, highest, Plus) * Real(kHalf), toCorner = (highest - lowest) * Real(kHalf);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(middleAt + i * 4, middle.n[i]);
    StoreFloat(radiusAt, Single(Single(std::sqrt(Dot3(toCorner, toCorner))) + Real(kLittleMore)));
    return 1;
})

// Tells other objects about something that happens to one: all objects of the types that are interested in its type.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82110B68, object_tell_interested_objects, {
    constexpr uint32_t kTell = 116;
    const uint32_t object = ctx.r3.u32;
    const auto TypeOf = [&](uint32_t handle) { return Load32(kObjectTypes + uint32_t(Byte(Data(ctx, handle) + 154)) * 4); };
    const uint32_t interested = Load32(TypeOf(object) + 240) & Load32(kTypesThatAreTold);
    // Nobody wants to know
    if (interested == 0)
        return object;
    GuestFrame frame(ctx, base, 112);
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, interested);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        // Each part of the type's code that has a function for it
        const uint32_t listener = Load32(search + 20);
        for (uint32_t part = TypeOf(listener) + 172; Load32(part) != 0; part += 4)
            if (const uint32_t function = Load32(Load32(part) + kTell); function != 0)
                CallIndirect(ctx, base, function, listener, object);
    }
    return ctx.r3.u32;
})

// Tells a unit's motor state that an object is gone, so that it forgets it.
//   In:  r3 the unit; the others are for the state's function
//   Out: r3 is what that leaves
// (name unconfirmed)
H3_REPLACE_INT(82110CA0, motor_forget_object, {
    return CallState(ctx, base, kForget);
})

// An object is gone: the players forget it. Who had it as their character has to wait for a new one.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82111498, players_forget_object, {
    constexpr uint32_t kCharacterTypes = 0x1003;  // bipeds, vehicles and creatures
    constexpr uint32_t kTargetSize = 36;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Only these can be somebody's character
    if ((TypeBit(ctx, object) & kCharacterTypes) != 0)
    {
        const uint32_t search = frame.Address(4);
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        while (const uint32_t player = Call(ctx, base, data_iterator_next, search))
        {
            constexpr uint32_t kCharacter = 40;
            if (Load32(player + kCharacter) == object)
                Call(ctx, base, player_end_life, Load32(search + 4));
            for (const uint32_t place : {656u, 44u, 48u})
                if (Load32(player + place) == object)
                    Store32(player + place, kNone);
        }
    }

    // What the weapon of each player at this console is helped to aim at {.., +4 the object, +8 .., ..}. It is noted in two places
    const auto Forget = [&](uint32_t target) {
        if (Load32(target + 4) != object)
            return;
        for (uint32_t i = 12; i < kTargetSize; i += 4)
            Store32(target + i, 0);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(target + i, kNone);
    };
    const uint32_t input = TlsSlot(ctx, tls::kPlayerControlGlobals);
    for (uint32_t user = 0; user < 4; ++user)
        Forget(input + 72 + user * 236);
    for (uint32_t user = 0; user < 4; ++user)
        Forget(input + 1016 + user * 108);
    return ctx.r3.u32;
})

// An object is gone: takes it out of the hands that players see in first person.
//   In:  r3 the object, a weapon or a character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82111620, first_person_forget_object, {
    constexpr uint32_t kUserSize = 9264, kHandSize = 4540;  // {.., +4 the character, .., +52 two hands {.., +8 the weapon, ..}}
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t view = frame.Address(0);
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t hands = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kUserSize;
        for (uint32_t which = 0; which < 2; ++which)
        {
            const uint32_t hand = hands + 52 + which * kHandSize;
            if (Load32(hand + 8) != object)
                continue;
            // The same as before, only without a weapon
            Copy(view, hand, 40);
            Store32(view + 8, kNone);
            Call(ctx, base, first_person_set_weapon, user, which, view, 1u);
        }
        if (Load32(hands + 4) == object)
            Call(ctx, base, first_person_set_body, user, kNone, 1u);
    }
    return ctx.r3.u32;
})

// An object is gone: tells the game mode, and brings the list of objects up to date for which something special is drawn.
//   In:  r3 the object; the others are passed on for some weapons
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821116E8, game_mode_forget_object, {
    constexpr uint32_t kWeaponType = 1 << 2, kObjectGone = 164;
    constexpr int32_t kLastMode = 10;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // A weapon that is a flag, a ball or a bomb (bit 6)
    if ((TypeBit(ctx, object) & kWeaponType) != 0 && (Load16(Data(ctx, object) + 372) >> 6 & 1) != 0)
        Call(ctx, base, engine_forget_goal_object, object);
    if (const int32_t which = int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228)); which >= 1 && which <= kLastMode)
        if (const uint32_t mode = Load32(kGameEngines + uint32_t(which) * 4); mode != 0)
            CallMethod(ctx, base, mode, kObjectGone, object);
    // (Why it is left out then isn't known)
    if (Load8(kStaysInMatch) != 0)
        return ctx.r3.u32;
    const uint32_t list = TlsSlot(ctx, tls::kGameEngineGlobals) + 81364, count = Load32(list + 3584);
    ctx.r3.u64 = list;
    for (uint32_t i = 0; i < count; ++i)
        if (Load32(list + i * 112 + 96) == object)
            return Call(ctx, base, visible_objects_list_update, list);
    return ctx.r3.u32;
})
