// Which weapon an enforcer uses against somebody, and what creatures do when their side and another one become enemies or friends.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/speech_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace speech = h3::native::speech;

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82223838, ai_allegiance_set_for_friends_of_player);
H3_GAME_FUNCTION(8251AF98, actor_give_up_seat);
H3_GAME_FUNCTION(8251DA98, place_is_free_of_friends);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82564098, actor_is_scary);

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
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::Choose;

    // ---- an enforcer's weapons ----

    // How this kind of character uses a weapon {.., +24 a distance, ..}, or 0. A weapon that was shot off has no marker any more
    uint32_t WeaponUse(PPCContext& ctx, uint8_t* base, uint32_t actor, uint32_t unit, uint32_t weapon, uint32_t marker, uint32_t room)
    {
        if (weapon == kNone || int16_t(Call(ctx, base, object_markers_get, unit, marker, room, 1u, 0u)) <= 0)
            return 0;
        return Call(ctx, base, character_get_weapon_properties, Load32(Actor(ctx, actor) + 92), Load32(Data(ctx, weapon)));
    }

    // ---- sides that become enemies or friends ----

    constexpr uint32_t kPropSize = 196, kKnownSize = 60, kSquadSize = 264;

    uint32_t Squad(const PPCContext& ctx, uint32_t squad) { return TlsElement(ctx, kActorSquads, squad, kSquadSize); }
}

// Chooses which weapons an enforcer uses against the one that it fights: the needlers, the rockets, or the beam from its eye. It depends on
// how far away that one is, on how dangerous they are, and on how many enemies stand around them. This only notes the choice; no behavior
// begins.
//   In:  r3 actor: the enforcer
//   Out: r3 = kNone, always
H3_REPLACE_INT(82570FD8, impulse_enforcer_weapon_control, {
    enum { kEye = 0, kRockets = 1, kNeedlers = 2 };
    constexpr uint32_t kSuppressingFire = 49, kWithout = 2;
    constexpr uint32_t kCountWithin = 0x82022C0C, kNobodyWithin = 0x820242D4, kHalfAsFarAgain = 0x82026484;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368 - 80);
    const uint32_t target = Load32(data + 1196);
    if (target == kNone || Load16(data + 2314) == kWithout)
        return kNone;
    const uint32_t known = TlsElement(ctx, kProps, target, kKnownSize), unit = Load32(data + 20), body = Data(ctx, unit);
    const uint32_t position = Call(ctx, base, prop_reference_position, known);  // {.., +4 the place, .., +68 the vehicle}
    const int32_t weaponNow = Byte(body + 602);
    bool isDangerous = Load32(position + 68) != kNone;
    if (!isDangerous)
        if (const uint32_t other = Load32(TlsElement(ctx, kTargets, Load32(known + 12), kPropSize) + 36); other != kNone)
            isDangerous = True(Call(ctx, base, actor_is_scary, other));
    // How far away they are. The height doesn't count
    const double x = Single(Real(position + 4) - Real(data + 856)), y = Single(Real(position + 8) - Real(data + 860));
    const double distance = Single(std::sqrt(Single(std::fma(y, y, Single(x * x)))));

    // Which weapons are there?
    const uint32_t room = frame.Address(16);
    const uint32_t eye = WeaponUse(ctx, base, actor, unit, Load32(body + 608), names::kEyeTrigger, room);
    const uint32_t unitNow = Load32(data + 20);
    const uint32_t needlers = WeaponUse(ctx, base, actor, unitNow, Load32(Data(ctx, unitNow) + 612), names::kNeedlerTrigger, room);
    const uint32_t unitThen = Load32(data + 20);
    const uint32_t rockets = WeaponUse(ctx, base, actor, unitThen, Load32(Data(ctx, unitThen) + 612), names::kRocketTrigger, room);
    const auto RocketRange = [&] { return Real(rockets + 24); };

    const auto Choose = [&]() -> uint32_t {
        if (eye != 0)
        {
            // Somebody dangerous who is too near for rockets. Once the eye is in use it stays so for a while longer
            if (isDangerous
                && (rockets == 0 || distance < RocketRange()
                    || (weaponNow == kEye && distance < Single(RocketRange() * Real(kHalfAsFarAgain)))))
                return kEye;
            // Without needlers it is the weapon for everybody near
            if (needlers == 0 && (rockets == 0 || Real(known + 52) < RocketRange()))
                return kEye;
        }
        if (rockets != 0)
        {
            if (!(distance < RocketRange())
                && (int16_t(Call(ctx, base, actor_find_behavior_depth, actor, kSuppressingFire)) != -1 || isDangerous))
                return kRockets;
            if (needlers == 0)
                return kRockets;
        }
        else
            return needlers != 0 ? uint32_t(kNeedlers) : kNone;
        // Both: rockets if many enemies stand together there, but none of them too near
        const uint32_t enemiesAt = frame.Address(0);
        Store16(enemiesAt, 0);
        ctx.f1.f64 = Real(kCountWithin);
        ctx.f2.f64 = Real(kNobodyWithin);
        const bool isFree = True(Call(ctx, base, place_is_free_of_friends, actor, 0u, 0u, position + 4, enemiesAt, 0u));
        return isFree && Short(enemiesAt) > 3 ? kRockets : kNeedlers;
    };
    if (const uint32_t weapon = Choose(); weapon != kNone)
    {
        Store8(body + 606, weapon);
        Store8(body + 607, 0xFF);
    }
    return kNone;
})

// Two sides have become enemies, or friends again: all creatures of both sides note it for those of the other side that they know.
// Nobody stays in a vehicle that they had reserved.
//   In:  r3 side: the first side
//        r4 other: the second side
//        r5 isBroken: (bool) 1: they are enemies now
//        r6 isSilent: (bool) 1: nobody says anything about it, and nobody is surprised
//        r7 tellsFriends: (bool) 1: the player's friends change with them
H3_REPLACE_INT(824F96C8, actors_note_alliance_change, {
    constexpr uint32_t kHasNews = 1 << 6;  // the globals of all creatures {.., +1 (byte) they are active}
    const uint32_t side = ctx.r3.u32, other = ctx.r4.u32, isBroken = ctx.r5.u32, isSilent = ctx.r6.u32, tellsFriends = ctx.r7.u32;
    GuestFrame frame(ctx, base, 304 - 80);
    const auto AreActive = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    if (!AreActive())
        return ctx.r3.u32;
    if (True(tellsFriends))
        Call(ctx, base, ai_allegiance_set_for_friends_of_player, side, other, isBroken, isSilent);
    const uint32_t search = frame.Address(4), situation = frame.Address(32);
    if (AreActive())
    {
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        Store32(search, TlsSlot(ctx, kActorSquads));
    }
    while (AreActive())
    {
        // {.., +18 (2 bytes) its side, .., +28 the first one that it knows, +32 its first creature, ..}
        const uint32_t squad = Call(ctx, base, data_iterator_next, search), handle = Load32(search + 4);
        if (squad == 0)
            break;
        const int32_t its = Short(squad + 18);
        const int32_t opposite = its == int32_t(side) ? int16_t(other) : its == int32_t(other) ? int16_t(side) : -1;
        if (opposite == -1)
            continue;
        // Nobody stays in a vehicle that they have got from the others
        for (uint32_t actor = Load32(Squad(ctx, handle) + 32); actor != kNone;)
        {
            const uint32_t data = Actor(ctx, actor), vehicle = Load32(data + 1360), next = Load32(data + 112);
            if (vehicle != kNone)
                Call(ctx, base, actor_give_up_seat, actor);
            actor = next;
        }
        // Whom do they know of the others? {.., +8 who, .., +28 the next one, +32 which creatures know them, .., +40 (2 bytes) their side,
        // .., +43 (byte) they are an enemy, +44 (byte) they were a friend until now, .., +48 (2 bytes) bits}
        for (uint32_t prop = Load32(Squad(ctx, handle) + 28); prop != kNone;)
        {
            const uint32_t data = TlsElement(ctx, kTargets, prop, kPropSize), next = Load32(data + 28), present = prop;
            prop = next;
            if (Short(data + 40) != opposite)
                continue;
            if (!True(isSilent))
                Store8(data + 44, 1);
            Store8(data + 43, isBroken);
            Store16(data + 48, Load16(data + 48) | kHasNews);
            if (!True(isBroken) && !True(isSilent))
            {
                Call(ctx, base, speech_event_begin, situation, speech::kForgivesPlayer, Load32(data + 8), kNone, kNone, kNone, 0u);
                Call(ctx, base, ai_dialogue_say_fitting, situation);
            }
            if (Load8(data + 43) == 0)
                continue;
            for (uint32_t entry = Load32(TlsElement(ctx, kTargets, present, kPropSize) + 32); entry != kNone;)
            {
                const uint32_t known = TlsElement(ctx, kProps, entry, kKnownSize), nextOne = Load32(known + 44);
                Call(ctx, base, actor_update_prop_importance, Load32(known + 8), entry);
                entry = nextOne;
            }
        }
    }
    return ctx.r3.u32;
})
