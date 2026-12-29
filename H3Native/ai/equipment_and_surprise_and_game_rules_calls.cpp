// When AI characters use their equipment and when they are surprised, and the multiplayer game's part of a step.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_matches.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A7888, players_flag_12_clear);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C4968, actor_stimulus_recent);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82207BF0, garbage_collect_multiplayer);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82208F08, team_give_second_of_time);
H3_GAME_FUNCTION(82209148, game_engine_update_player);
H3_GAME_FUNCTION(822094C8, round_clock_update);
H3_GAME_FUNCTION(8220A588, players_update_emblems);
H3_GAME_FUNCTION(8220AA68, round_check_end);
H3_GAME_FUNCTION(8220C8A8, game_engine_count_heard_players);
H3_GAME_FUNCTION(82274278, clean_up_lists_update);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(8227BA08, multiplayer_objects_randomize_timer);
H3_GAME_FUNCTION(8228DD08, announcer_update);
H3_GAME_FUNCTION(8229C4C8, teleporters_step);  // player_notes_step
H3_GAME_FUNCTION(8229E4A8, leaders_get);
H3_GAME_FUNCTION(8229F300, match_tell_lead_changes);
H3_GAME_FUNCTION(822A0068, game_events_tell_due);  // notes_remove_old
H3_GAME_FUNCTION(8235A5E8, equipment_use);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(82549AC0, actor_spend_equipment);
H3_GAME_FUNCTION(82549BD0, actor_use_equipment);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kActorSize = 2700, kPropSize = 60;
}

// Does something happen now for which an AI character uses its equipment (a bubble shield, a flare, ..)? If so, it uses it at once.
//   In:  r3 the character {.., +20 its body, .., +46 (short) for which occasions it may, one bit each, .., +92 its kind, +96 which list of them, ..};
//        r5 {(short) the occasion}, or 0
//   Out: r3 = -1: no other behavior follows
// (name from the game's own list of behaviors: "equipment")
H3_REPLACE_INT(820C2D80, behavior_equipment_wants, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kListSize = 36, kEntrySize = 12;
    constexpr uint32_t kPresearch = 46, kInvestigate = 58, kSelfPreservation = 66;  // behaviors
    const uint32_t actor = ctx.r3.u32, occasionAt = ctx.r5.u32, data = TlsElement(ctx, kActors, actor, kActorSize);
    if (occasionAt == 0 || Load8(data + 832) != 0)
        return kNone;
    const uint32_t unit = Load32(data + 20), which = Load32(data + 96);
    // Has it any equipment with it?
    if (unit == kNone || which == kNone)
        return kNone;
    const uint32_t unitData = Data(ctx, unit), equipment = Load32(unitData + 640);
    if (equipment == kNone)
        return kNone;

    // The lists of the character's kind, or of the more general kind that it is made from
    uint32_t lists = 0;
    for (uint32_t kind = Load32(data + 92); kind != kNone; kind = Load32(TagData(kind) + 16))
        if (int32_t(Load32(TagData(kind) + 432)) > 0)
        {
            lists = TagData(kind) + 432;
            break;
        }
    const uint32_t list = Load32(lists + 4) + which * kListSize;
    // Is there an entry for this occasion, and may it use that just now?
    const int32_t count = int32_t(Load32(list + 24)), occasion = Short(occasionAt);
    uint32_t entry = 0;  // {(short) the occasion, +2 (short) how it is used, ..}
    for (int32_t i = 0; i < count && entry == 0; ++i)
    {
        const uint32_t candidate = Load32(list + 28) + uint32_t(i) * kEntrySize;
        const int32_t when = Short(candidate);
        if (when == occasion && (uint32_t(int32_t(Short(data + 46))) & (1u << (when & 31))) != 0)
            entry = candidate;
    }
    if (entry == 0)
        return kNone;

    const auto Depth = [&](uint32_t behavior) { return int32_t(int16_t(Call(ctx, base, actor_find_behavior_depth, actor, behavior))); };
    // Does the target hold something heavy, or ride in something?
    const auto TargetIsDangerous = [&] {
        constexpr uint32_t kUnits = 0x1003;
        const uint32_t prop = Load32(data + 1196);
        if (prop == kNone)
            return false;
        const uint32_t target = Load32(TlsElement(ctx, kProps, prop, kPropSize) + 16),
            state = Call(ctx, base, prop_reference_get_state, prop);
        uint32_t weapon = kNone;
        if ((1u << (Load8(ObjectEntry(ctx, target) + 3) & 31) & kUnits) != 0)
        {
            const uint32_t targetData = Data(ctx, target);
            if (const int32_t hand = int8_t(Load8(targetData + 602)); hand != -1)
                weapon = Load32(targetData + (uint32_t(hand) + 152) * 4);
        }
        if (Load32(state + 68) != kNone)
            return true;
        return weapon != kNone && (Load32(TagData(Load32(Data(ctx, weapon))) + 428) >> 13 & 1) != 0;
    };
    // Does it save itself, but not only because of something that is better answered in another way?
    const auto SavesItself = [&] {
        const int32_t depth = Depth(kSelfPreservation);
        if (depth == -1)
            return true;
        const uint32_t state = depth >= 0 && depth < 8 ? data + uint32_t(Short(data + 628 + uint32_t(depth) * 2)) + 116 : 0;
        if (Load8(state + 12) != 4 || Load8(state + 13) != 8)
            return true;
        const int32_t reason = Short(state + 16);  // 22 broken_scatter_impulse, 75 proximity_self_preservation to 78 scary_target_cover
        return reason == 22 || (reason > 74 && reason <= 78);
    };
    // Is it really so? (2 and 3 are how much of its shield and of its health is left)
    const auto IsNow = [&] {
        switch (occasion)
        {
        case 1:
            return SavesItself();
        case 2:
            return !(Real(data + 1008) > Real(kHalf));
        case 3:
            return !(Real(data + 1004) > Real(kHalf));
        case 4:
            return Depth(kPresearch) != -1;
        case 5:
            return Load8(data + 834) != 0;
        case 6:
            return Depth(kInvestigate) != -1;
        case 7:
            return TargetIsDangerous();
        default:
            return true;
        }
    };
    if (!IsNow())
        return kNone;
    // How it uses it: throws it away, uses it in two ways, or lets it work right where it stands
    switch (Load16(entry + 2))
    {
    case 0:
        Call(ctx, base, actor_spend_equipment, actor);
        break;
    case 1:
        Call(ctx, base, actor_use_equipment, actor, 0u);
        break;
    case 2:
        Call(ctx, base, actor_use_equipment, actor, 1u);
        break;
    case 3:
        if (const uint32_t own = Load32(unitData + 640); own != kNone)
            Call(ctx, base, equipment_use, own, unit);
        break;
    default:
        break;
    }
    return kNone;
})

// The multiplayer game's part of each step: its clock, its voices, what lies around, the teams' and players' points, what the kind of game (Slayer,
// Capture the Flag, ..) does itself, and whether the round is over.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (ElDorito: game_engine_update)
H3_REPLACE_INT(820C4020, game_engine_update, {
    constexpr uint32_t kUpdate = 100;  // slot; one of them
    constexpr uint32_t kScores = 0x10538, kOrder = 0xE110, kLastTold = 0x10434, kStepsBetween = 0xF9A2;
    constexpr uint32_t kOrderSize = 124, kTeams = 8, kPlayersInAll = 16, kPoints = 0x100, kNobody = 13;
    constexpr uint32_t kOrderMayHaveChanged = 1, kCountsPlayers = 8;
    const auto Engine = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    if (EngineOfMatch(ctx) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t search = frame.Address(0), order = frame.Address(16);
    const auto Decides = [&] { return Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient; };
    const auto RoundRuns = [&] { return True(Call(ctx, base, engine_round_counts)); };

    // Clock, voices, and what lies around
    Call(ctx, base, round_clock_update);
    Call(ctx, base, announcer_update);
    Call(ctx, base, garbage_collect_multiplayer);
    Call(ctx, base, clean_up_lists_update, Engine() + kScores);
    Call(ctx, base, game_engine_count_heard_players);
    Call(ctx, base, teleporters_step);
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    while (True(Call(ctx, base, players_iterator_next_active, search)))
        Call(ctx, base, game_engine_update_player, Load32(search + 8));
    Call(ctx, base, multiplayer_objects_randomize_timer);
    // Points for time, and what the kind of game does itself
    if (True(Call(ctx, base, engine_has_teams)))
        for (uint32_t team = 0; team < kTeams; ++team)
            if (True(Call(ctx, base, team_is_active, team)))
                Call(ctx, base, team_give_second_of_time, team);
    const uint32_t functions = EngineOfMatch(ctx);
    CallMethod(ctx, base, functions, kUpdate);

    if (Decides() && RoundRuns() && (Load32(Engine()) & kOrderMayHaveChanged) != 0)
    {
        // The order of the players and teams: tell what has changed at the top, and keep it for the next time
        Call(ctx, base, leaders_get, order, 0u);
        Call(ctx, base, match_tell_lead_changes, Engine() + kOrder, order);
        const uint32_t engine = Engine();
        Call(ctx, base, memory_copy, engine + kOrder, order, kOrderSize);
        Store32(engine, Load32(engine) & ~kOrderMayHaveChanged);
    }
    Call(ctx, base, players_update_emblems);
    if (Decides())
    {
        // Every three seconds tell the others all points again, in case something was lost
        const uint32_t time = TlsSlot(ctx, kGameTime);
        if (int32_t(Load32(time + 12)) >= int32_t(uint32_t(int32_t(Short(time + 4)) * 3) + Load32(Engine() + kLastTold)))
        {
            for (uint32_t player = 0; player < kPlayersInAll; ++player)
                Call(ctx, base, player_rules_changed, player, kPoints);
            Store32(Engine() + kLastTold, Load32(TlsSlot(ctx, kGameTime) + 12));
        }
    }
    Call(ctx, base, players_flag_12_clear);
    // Is the round over?
    Call(ctx, base, round_check_end);
    if (True(Call(ctx, base, game_engine_is_running)) && (Load32(Engine()) & kCountsPlayers) != 0 && Decides())
    {
        // Players or teams, one bit each: is one of those missing that the game needs?
        const uint32_t engine = Engine(), first = Load16(engine + 10), second = Load16(engine + 14);
        if ((first & ~uint32_t(Load16(engine + 6))) != 0 || (second & ~first) != 0 || (Load16(engine + 12) & ~second) != 0)
            Call(ctx, base, round_end, kNone, 1u, kNobody);
    }
    const bool roundRuns = RoundRuns();
    // How many steps it has been over, and what the players shall be told now
    Store16(Engine() + kStepsBetween, roundRuns ? 0 : Load16(Engine() + kStepsBetween) + 1);
    Call(ctx, base, game_events_tell_due);
    return ctx.r3.u32;
})

// Is an AI character surprised? Somebody appears near it whom it has not expected there, while it is calm; or something else has just startled it.
//   In:  r3 the character {.., +656 what has happened to it lately, 16 bytes each, .., +770 (short) how much it fights, .., +832 (bool) not now, ..,
//        +1196 its target}
//   Out: r3 (short) how strongly, 0 not at all
// (name from the game's own list of behaviors: "surprise")
H3_REPLACE_INT(820C4650, behavior_surprise_wants, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kStimulusSize = 204, kTrackingSize = 256, kStartled = 29, kStrongly = 3;
    constexpr uint32_t kNearest = 0x8202A254, kFurthest = 0x82022BBC, kSeenFor = 0x820008CC;  // 1.6, 15 and 0.31
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize), target = Load32(data + 1196);
    const auto PropData = [&](uint32_t prop) { return TlsElement(ctx, kProps, prop, kPropSize); };
    if (Load8(data + 832) != 0)
        return 0;
    const uint32_t targetProp = target != kNone ? PropData(target) : 0;
    GuestFrame frame(ctx, base, 112);

    uint32_t strength = 0, prop = 0;
    // Something has startled it: who was that, and does it know them?
    if (True(Call(ctx, base, actor_stimulus_recent, actor, kStartled)))
    {
        const uint32_t search = frame.Address(0);  // {who, +4 (short) which, +6 (short) what kind, +8 (bool) also of its group}
        Store32(search, actor);
        Store16(search + 6, kStartled);
        Store16(search + 4, 0xFFFF);
        Store8(search + 8, 0);
        while (const uint32_t note = Call(ctx, base, actor_slot_iterator_next, search))
        {
            const uint32_t noteAt = data + uint32_t(int32_t(Short(search + 4))) * 16;
            const uint32_t stimulus = TlsElement(ctx, tls::kJointStates, Load32(noteAt + 41 * 16), kStimulusSize), who = Load32(stimulus + 144);
            if (targetProp != 0 && who == Load32(targetProp + 16))
                prop = targetProp;
            else if (Short(data + 770) < 4)
                if (const uint32_t known = Call(ctx, base, actor_find_prop_of_object, actor, who, 0u, 0u); known != kNone)
                    prop = PropData(known);
            if (prop != 0)
            {
                const uint32_t which = uint32_t(int32_t(Short(data + uint32_t(int32_t(Short(search + 4))) * 16 + 650)));
                strength = Load16(stimulus + which * 12 + 10);
                break;
            }
            if (Load32(note + 4) == 1)
                Call(ctx, base, reservation_leave, note);
        }
    }
    else if (Load32(data + 108) != kNone && targetProp != 0)
    {
        prop = targetProp;
        if (int8_t(Load8(prop + 30)) >> 4 >= 2)  // it notices it well
            strength = kStrongly;
    }
    if (int16_t(strength) <= 0)
        return 0;

    // Only by something slow that is not too near, not too far, and was hardly seen before
    const uint32_t place = Call(ctx, base, prop_reference_position, prop), tracking = Load32(prop + 20), velocity = frame.Address(16);
    Call(ctx, base, object_get_velocities, Load32(prop + 16), velocity, 0u);
    if (tracking == kNone)
        return 0;
    const uint32_t sight = TlsElement(ctx, kTrackings, tracking, kTrackingSize) + 116;
    const double distance = Real(prop + 52), x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
    const double speed = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
    if (!(distance > Real(kNearest)) || !(speed < Real(kOne)) || !(Real(sight + 64) < Real(kSeenFor)))
        return 0;
    if (Short(data + 1178) >= 9 || distance > Real(kFurthest) || Load8(place + 105) != 0)
        return 0;
    return True(Call(ctx, base, prop_is_attached, Load32(data + 1196))) ? 0 : strength;
})
