// What characters say: which line fits, who says it, and what the others do then; small creatures in swarms; and choosing a behavior from a list.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/speech_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AD658, ai_globals_get_global_dialogue);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B6C10, behavior_test_child);
H3_GAME_FUNCTION(820CB800, squad_get_task_state_word);
H3_GAME_FUNCTION(820D2FF0, ai_dialogue_purge_finished_vocalizations);
H3_GAME_FUNCTION(820D3CE0, object_set_flag_364);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(823523F8, unit_speech_can_start);
H3_GAME_FUNCTION(82352658, unit_play_described_animation);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518F20, actor_get_swarm_properties);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(8251EA28, vocalization_object_condition_holds);
H3_GAME_FUNCTION(8251F3A0, object_scale_if_definition_matches);
H3_GAME_FUNCTION(8251F560, vocalization_place_condition_holds);
H3_GAME_FUNCTION(82520130, speech_find_rules);
H3_GAME_FUNCTION(82520248, speech_choose_answer);
H3_GAME_FUNCTION(825205D0, speech_say_and_start_timer);
H3_GAME_FUNCTION(82520D98, speech_ended);
H3_GAME_FUNCTION(82521138, actor_show_feeling);
H3_GAME_FUNCTION(82521488, speech_choose_line);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(825227A0, speech_choose_nearby);
H3_GAME_FUNCTION(82522940, speech_choose_rider);
H3_GAME_FUNCTION(82522B20, speech_find_partner);
H3_GAME_FUNCTION(82522DC8, speech_choose_from_group);
H3_GAME_FUNCTION(82522F08, speech_choose_from_task);
H3_GAME_FUNCTION(825230C8, weighted_entry_pick);
H3_GAME_FUNCTION(82523DD8, speech_may_begin);
H3_GAME_FUNCTION(82524288, group_note_awake);
H3_GAME_FUNCTION(82524810, swarm_new_creature);
H3_GAME_FUNCTION(82524E58, swarm_delete);
H3_GAME_FUNCTION(82525030, swarm_remove_creature);
H3_GAME_FUNCTION(825271E8, unit_is_not_being_taken_over);
H3_GAME_FUNCTION(82527898, swarm_spawner_send_creature);
H3_GAME_FUNCTION(82527B10, swarm_spawner_make_first);
H3_GAME_FUNCTION(82527D58, swarm_source_make_place);
H3_GAME_FUNCTION(825289D8, path_edge_find_in_other_part);
H3_GAME_FUNCTION(825502D8, body_stand_up_again);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(82555120, clump_add_actor);
H3_GAME_FUNCTION(82557798, ai_forget_object);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kSpokenSize = 92, kSwarmSize = 52;
    constexpr uint32_t kLineSize = 92, kFound = 100;           // a line in the tag for what everybody says; a possible one
    constexpr uint32_t kUnits = 0x1003;                        // characters, vehicles and giants
    constexpr uint32_t kOneAndHalf = 0x82026484, kTwo = 0x820242D8;

    uint32_t Extended(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }
    bool ActorsAreOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }
    bool IsUnit(uint32_t data) { return (ShiftBit(uint32_t(Byte(data + 154))) & kUnits) != 0; }

    // The tag for what everybody says, or 0
    uint32_t GlobalDialogue()
    {
        const uint32_t globals = Load32(kGameGlobalsTag);
        if (globals == 0 || int32_t(Load32(globals + 200)) <= 0)
            return 0;
        const uint32_t tag = Load32(Load32(globals + 204) + 120);
        return tag != kNone ? TagData(tag) : 0;
    }

    double Rate(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    // Game steps from seconds, rounded
    uint32_t Steps(const PPCContext& ctx, double seconds) { return uint32_t(ppc::Fctiwz(Single(Rate(ctx) * seconds + LoadFloat(kHalf)))); }

    // The actor looks at who speaks, or at whom it speaks to, unless something more important is on its mind
    void LookAt(const PPCContext& ctx, uint32_t actor, uint32_t object, double seconds)
    {
        constexpr uint32_t kObject = 7;
        if (Short(actor + 2192) > 1)
            return;
        Store16(actor + 2194, Steps(ctx, seconds));
        Store32(actor + 2196, kObject);
        Store32(actor + 2200, object);
        Store16(actor + 2192, 1);
    }

    // The memory of a creature that belongs to a swarm, or 0
    uint32_t SwarmMemory(uint32_t creature)
    {
        return Load32(creature + 368) == 0 ? creature + uint32_t(Short(creature + 374)) : 0;
    }

    uint32_t BeginAction(uint32_t action, uint32_t what)
    {
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(action + i, 0);
        Store32(action, what);
        return action;
    }
}

// Moves a point to a random place near it, but not through a wall.
//   In:  r3 the point, f1 how far
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251C6D0, point_move_randomly, {
    constexpr uint32_t kWholeCircle = 0x820249C8, kHalfCircle = 0x82024F00;
    constexpr uint32_t kFromWall = 0x82022DBC;  // 0.1: .1
    const uint32_t point = ctx.r3.u32;
    const double far = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t to = frame.Address(0), from = frame.Address(16), hit = frame.Address(32);
    // Look from above, so that small things on the ground are not in the way
    StoreFloat(from, LoadFloat(point));
    StoreFloat(from + 8, Single(LoadFloat(point + 8) + LoadFloat(kOneAndHalf)));
    StoreFloat(from + 4, LoadFloat(point + 4));
    const double turn = NextRandomUnit(TlsSlot(ctx, kRandomSeed));
    ctx.f1.f64 = Single(turn * LoadFloat(kWholeCircle) - LoadFloat(kHalfCircle));
    Call(ctx, base, vector_from_angle, to);
    const double direction[] = { LoadFloat(to), LoadFloat(to + 4), LoadFloat(to + 8) };
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(to + i * 4, Single(direction[i] * far + LoadFloat(from + i * 4)));
    Store16(hit + 32, kNone);
    if (True(Call(ctx, base, collision_test_between, Whole{ Load64(kLineTestWaySimple) }, point, from, kNone, kNone, hit)))
        Copy(from, point, 12);
    if (True(Call(ctx, base, collision_test_between, Whole{ Load64(kLineTestWay) }, from, to, kNone, kNone, hit)))
    {
        // A wall: stop a little before it
        double free = Single(LoadFloat(hit + 4) * far - LoadFloat(kFromWall));
        if (free < LoadFloat(kZero))
            free = LoadFloat(kZero);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(to + i * 4, Single(direction[i] * free + LoadFloat(from + i * 4)));
    }
    Copy(point, to, 12);
    return ctx.r3.u32;
})

// Of all lines that fit to what has happened, chooses one by chance, and asks whether it may be said now.
//   In:  r3 lines: the possible lines, 100 bytes each
//        r4 count: how many (2 bytes)
//   Out: r3 = which one, or -1 (2 bytes)
// (name unconfirmed)
H3_REPLACE_INT(8251E7D0, speech_pick_line, {
    const uint32_t lines = ctx.r3.u32, count = ctx.r4.u32, dialogue = GlobalDialogue();
    GuestFrame frame(ctx, base, 32);
    if (dialogue == 0 || int16_t(count) <= 0)
        return kNone;
    // Lines with a greater weight are chosen more often
    const uint32_t chosen = Call(ctx, base, weighted_entry_pick, lines, count);
    if (int16_t(chosen) == -1)
        return kNone;
    // The same line may not be repeated too soon
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    return True(Call(ctx, base, speech_say_and_start_timer, dialogue, now, lines + Extended(chosen) * kFound, 0u)) ? chosen : kNone;
})

// Does a rule of the tag for all speech fit to what has happened? Then finds who could say its line, and adds the line to the possible
// ones. Rules that ask for more count more, so that special lines come before general ones.
//   In:  r3 dialogue: the tag for what everybody says
//        r4 event: what has happened: {.., +8 the kind of damage, .., +40 whom it is about ("subject"), .., +48 the subject's actor, ..,
//                  +54 what kind of character the subject is, +56 who caused it, .., +68 the unit of the cause, .., +74 what kind of
//                  character the cause is, +76 whether both are enemies, ..}
//        r5 the rule: {.., +2 the line, .., +8 who says it, +10 to whom, +12 whether both must be enemies, .., +16 to +20 what is
//                 asked of the cause, .., +40 how both stand to each other, +42 the kind of damage, +44 to +48 what is asked of the subject}
//        r6 list: the possible lines, or 0 if only the answer is wanted
//        r8 countAt: how many are in the list (2 bytes)
//   Out: r3 = 1 if the rule fits
// (name unconfirmed)
H3_REPLACE_INT(8251F900, speech_try_rule, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLess = 0x82022510, kMuchLess = 0x82022514;  // .8 and .6: rules that ask for more come first
    const uint32_t dialogue = ctx.r3.u32, event = ctx.r4.u32, rule = ctx.r5.u32, list = ctx.r6.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t lineAt = frame.Address(16), chanceAt = frame.Address(20), importanceAt = frame.Address(24), weightAt = frame.Address(28);
    const uint32_t soundAt = frame.Address(32);
    const double zero = LoadFloat(kZero);
    double weight = LoadFloat(kOne), lineWeight = zero;
    // What the search for a speaker will fill in: the line, how likely, how important who says it is, and the sound
    Store16(lineAt, kNone);
    StoreFloat(weightAt, weight);
    StoreFloat(chanceAt, zero);
    StoreFloat(importanceAt, zero);
    Store32(soundAt, kNone);
    const auto Line = [&](int32_t index) { return Load32(dialogue + 20) + uint32_t(index) * kLineSize; };
    const auto IsLine = [&](int32_t index) { return index >= 0 && index < int32_t(Load32(dialogue + 16)); };

    uint32_t fits = 0, line = 0;
    // Each question makes the rule count less if it was left open
    if (const int32_t index = Short(rule + 2); IsLine(index))
    {
        fits = 1;
        line = Line(index);
        lineWeight = LoadFloat(line + 48);
        const auto Weaken = [&](uint32_t by) {
            weight = Single(weight * LoadFloat(by));
            StoreFloat(weightAt, weight);
        };
        // The rule asks for a value, or says nothing about it: then it is worth less if there is one
        const auto IsAsked = [&](int32_t asked, int32_t is) {
            if (asked != 0)
                return asked == is ? 1u : 0u;
            if (is != 0 && is != -1)
                Weaken(kLess);
            return 1u;
        };
        // The same for kinds of characters. In the rule 0 means "anybody", so the kinds begin with 1 there
        const auto IsAskedLessOne = [&](int32_t asked, int32_t is) {
            if (is == -1 || asked != -1)
                return is == asked ? 1u : 0u;
            Weaken(kMuchLess);
            return 1u;
        };
        fits = IsAsked(Short(rule + 12), Short(event + 76));
        if (True(fits))
            fits = IsAsked(Short(rule + 42), Short(event + 8));
        if (True(fits))
            fits = IsAskedLessOne(int16_t(Load16(rule + 44) - 1), Short(event + 54));
        if (True(fits))
            fits = IsAskedLessOne(int16_t(Load16(rule + 16) - 1), Short(event + 74));
        // Conditions about both who are part of it
        for (const auto& [condition, who] : { std::pair{ 18u, 56u }, { 46u, 40u } })
            if (True(fits))
            {
                fits = Call(ctx, base, vocalization_object_condition_holds, Load16(rule + condition), Load32(event + who), weightAt);
                weight = LoadFloat(weightAt);
            }
        for (const auto& [definition, who] : { std::pair{ 20u, 56u }, { 48u, 40u } })
            if (True(fits) && Load32(rule + definition) != 0)
            {
                fits = Call(ctx, base, object_scale_if_definition_matches, Load32(event + who), Load32(rule + definition), weightAt);
                weight = LoadFloat(weightAt);
            }
        // How do both stand to each other: near, far, behind? A rule that asks for it counts more
        if (const uint32_t place = Load16(rule + 40); True(fits) && place != 0)
        {
            fits = 0;
            if (Load32(event + 40) != kNone && Load32(event + 56) != kNone)
                fits = Call(ctx, base, vocalization_place_condition_holds, Load32(event + 40), Load32(event + 56), place);
            if (True(fits))
                weight = Single(weight * LoadFloat(kOneAndHalf));
        }
    }
    // The line itself has a weight, too
    weight = Single(weight * lineWeight);
    if (!True(fits) || list == 0 || line == 0 || !(weight > zero))
        return fits;

    // Who says it
    uint32_t speaker = kNone;
    const auto Ask = [&](uint32_t who) {
        speaker = who;
        const uint32_t found = Call(ctx, base, speech_choose_line, dialogue, event, rule, who, soundAt, chanceAt);
        const bool may = LoadFloat(chanceAt) > zero;
        Store16(lineAt, found);
        if (!may)
            return;
        Call(ctx, base, unit_get_importance, who);
        StoreFloat(importanceAt, ctx.f1.f64);
    };
    const auto AskNearby = [&](uint32_t first, uint32_t second, uint32_t third) {
        // The ninth and the tenth argument are on the stack
        Store32(frame.Address(4), chanceAt);
        Store32(frame.Address(12), importanceAt);
        speaker = Call(ctx, base, speech_choose_nearby, dialogue, event, rule, first, 0u, third, soundAt, lineAt);
    };
    // Subject, cause, somebody nearby, somebody in the same vehicle, and so on
    switch (Short(rule + 8))
    {
    case 0:
        if (Load32(event + 40) != kNone)
            Ask(Load32(event + 40));
        break;
    case 1:
        if (Load32(event + 68) != kNone)
            Ask(Load32(event + 68));
        break;
    case 2: AskNearby(1, 0, 0); break;  // a friend nearby
    case 4: AskNearby(0, 0, 0); break;  // an enemy nearby
    case 5:
        if (Load32(event + 40) != kNone)
            speaker = Call(ctx, base, speech_choose_rider, dialogue, event, rule, 0u, soundAt, lineAt, chanceAt, importanceAt);
        break;
    case 6:
        if (Load32(event + 40) != kNone)
            speaker = Call(ctx, base, speech_find_partner, dialogue, event, rule, 0u, soundAt, lineAt, chanceAt, importanceAt);
        break;
    case 7: speaker = Call(ctx, base, speech_choose_from_task, dialogue, event, rule, soundAt, lineAt, chanceAt, importanceAt); break;
    case 8:
        // The leader of the squad, unless it is the actor itself
        if (const uint32_t actor = Load32(event + 48); actor != 0 && Load32(actor + 48) != kNone)
            if (const uint32_t leader = Call(ctx, base, squad_get_task_state_word, Extended(Load32(actor + 48))); leader != kNone)
                if (const uint32_t data = Actor(ctx, leader); Load32(data + 20) != kNone && data != actor)
                    Ask(Load32(data + 20));
        break;
    case 9: speaker = Call(ctx, base, speech_find_partner, dialogue, event, rule, 1u, soundAt, lineAt, chanceAt, importanceAt); break;
    case 10: speaker = Call(ctx, base, speech_choose_from_group, dialogue, event, rule, soundAt, lineAt, chanceAt, importanceAt); break;
    case 11: AskNearby(1, 0, 1); break;  // a friend of the same rank
    case 12: StoreFloat(importanceAt, zero); break;
    default: break;
    }
    // Important characters are heard more often
    weight = Single(Single(LoadFloat(importanceAt) * LoadFloat(chanceAt)) * weight);

    if (speaker != kNone && weight > zero)
    {
        // To whom
        uint32_t listener = kNone;
        const uint32_t speakerData = Data(ctx, speaker);
        switch (Short(rule + 10))
        {
        case 0: listener = Load32(event + 40); break;
        case 1: listener = Load32(event + 56); break;
        case 3:
            if (const uint32_t actor = Load32(speakerData + 364); actor != kNone)
                if (const uint32_t prop = Load32(Actor(ctx, actor) + 1196); prop != kNone)
                    listener = Load32(TlsElement(ctx, kProps, prop, 60) + 16);
            break;
        default: break;
        }
        // Add it: {the line, .., +4 who says it, +8 to whom, +12 the sound, +16 its weight, +20 what has happened, 80 bytes}
        const uint32_t entry = list + uint32_t(Short(countAt)) * kFound;
        Call(ctx, base, memory_copy, entry + 20, event, 80u);
        StoreFloat(entry + 16, weight);
        Store32(entry + 4, speaker);
        Store32(entry + 8, listener);
        Store16(entry, Load16(lineAt));
        Store32(entry + 12, Load32(soundAt));
        Store16(countAt, Load16(countAt) + 1);
    }

    // The line may belong to a more general one, which has rules of its own. (The original would never end with a wrong number here)
    int32_t general = Short(rule + 2);
    for (int32_t next = general; IsLine(next);)
    {
        general = next;
        next = Short(Line(next) + 4);
    }
    if (general == -1)
        return fits;
    // Such a rule can also stand for another kind of event: look for rules for that one
    if (const int32_t other = Short(Line(general) + 22); other >= 0 && other < 112)
    {
        const uint32_t copy = frame.Address(48);
        Call(ctx, base, memory_copy, copy, event, 80u);
        Store16(copy, uint32_t(other));
        Call(ctx, base, speech_find_rules, dialogue, copy, list, uint32_t(kFound), countAt);
    }
    return fits;
})

// Someone begins to speak: they look at whom they speak to and make a gesture, both stand still if the line wants that, and the others of
// the group remember what was said, so that they can answer.
//   In:  r3 object: who speaks
//        r4 speech: what: {the line, or -1 (2 bytes), .., +4 and +5 (bytes) the feeling, .., +8 the spoken line, .., +24 to whom, or -1}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82520748, speech_begun, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kGestures = 0x82022F04, kGestureCount = 12, kMostImportant = 5, kSquadHears = 1 << 4;
    constexpr uint32_t kSome = 0x82022DB8, kLeast = 0x82022DBC;  // .4 and .1
    constexpr uint32_t kBusy[] = { 102, 106, 27, 28 };           // behaviors in which it makes no gestures
    const uint32_t object = ctx.r3.u32, speech = ctx.r4.u32, listenerAt = speech + 24;
    GuestFrame frame(ctx, base, 144);
    // Who takes part?
    const uint32_t data = Data(ctx, object);
    const uint32_t listener = Load32(listenerAt) != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, Load32(listenerAt), kNone)
        : 0;
    const uint32_t spoken = Load32(speech + 8) != kNone ? TlsElement(ctx, tls::kSpokenLines, Load32(speech + 8), kSpokenSize) : 0;
    const uint32_t actor = Load32(data + 364) != kNone ? Actor(ctx, Load32(data + 364)) : 0;
    // Look at the listener as long as the line lasts
    if (listener != 0 && actor != 0 && Load32(listenerAt) != object)
        LookAt(ctx, actor, Load32(listenerAt),
               spoken != 0 ? Single(LoadFloat(TlsSlot(ctx, kGameTime) + 8) * Single(double(Short(spoken + 28)))) : LoadFloat(kOneAndHalf));

    if (const int32_t index = Short(speech); index != -1)
        if (const uint32_t dialogue = Call(ctx, base, ai_globals_get_global_dialogue); dialogue != 0)
        {
            // What the tag says about this line
            const uint32_t line = Load32(dialogue + 20) + uint32_t(index) * kLineSize;
            const double zero = LoadFloat(kZero);
            // Both stand still for a time, if the tag says so
            const auto StandStill = [&](uint32_t which, double seconds) {
                const uint32_t who = Actor(ctx, which);
                const int32_t time = int16_t(Steps(ctx, seconds));
                if (Short(who + 2102) < time)
                    Store16(who + 2102, uint32_t(time));
            };
            if (actor != 0 && LoadFloat(line + 52) > zero)
                StandStill(Load32(data + 364), LoadFloat(line + 52));
            if (LoadFloat(line + 56) > zero && listener != 0 && IsUnit(listener) && Load32(listener + 364) != kNone)
                StandStill(Load32(listener + 364), LoadFloat(line + 56));

            // A gesture, if the body has nothing else to do
            if (actor != 0 && !True(Call(ctx, base, unit_has_active_stimulus, object)))
                if (const int32_t gesture = Short(line + 20); gesture >= 0 && gesture < int32_t(kGestureCount))
                {
                    const uint32_t handle = Load32(data + 364);
                    bool isFree = true;
                    for (uint32_t behavior : kBusy)
                        if (isFree && int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behavior)) != -1)
                            isFree = false;
                    // Some gestures, such as pointing, need somebody to look at
                    const bool isToListener = gesture == 1 || (gesture >= 3 && gesture <= 7) || gesture == 9;
                    if (isFree && isToListener && listener != 0)
                    {
                        LookAt(ctx, actor, Load32(listenerAt), LoadFloat(kTwo));
                        const uint32_t look = actor + 1672;
                        const uint32_t how = Load32(kGestures + uint32_t(Short(line + 20)) * 4);
                        Store32(look, kMostImportant);
                        Store8(look + 4, 0);
                        Copy(look + 28, actor + 2196, 20);
                        Store32(look + 8, how);
                    }
                    else if (isFree && gesture != 0)
                        Call(ctx, base, actor_make_gesture, handle, Load32(kGestures + uint32_t(gesture) * 4), 0u, 0u);
                }
            // Show a feeling in the face
            if (spoken != 0 && actor != 0 && Short(line + 60) > 0)
                Call(ctx, base, actor_show_feeling, Load32(data + 364), Load16(line + 60),
                     Extended(Load16(TlsSlot(ctx, kGameTime) + 4) + Load16(spoken + 28)));
        }

    // The others of the squad have heard it: they may answer after a short time
    if (actor == 0 || Load16(speech) == 0xFFFF || Load32(speech + 8) == kNone)
        return ctx.r3.u32;
    const uint32_t squad = Load32(actor + 108);
    if (squad == kNone)
        return ctx.r3.u32;
    // Not all kinds of characters listen to each other
    const uint32_t flags = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
    if (flags == 0 || (Load32(flags) & kSquadHears) == 0)
        return flags;
    uint32_t left = flags;
    // Each one gets another short time, 0.1 to 0.5 seconds, so that they don't answer all at once
    for (uint32_t next = Load32(TlsElement(ctx, kActorSquads, squad, 264) + 32); next != kNone;)
    {
        const uint32_t other = Actor(ctx, next);
        next = Load32(other + 112);
        if (other == actor)
            continue;
        Store16(other + 1142, Load16(speech));
        Store8(other + 1146, Load8(speech + 4));
        Store8(other + 1147, Load8(speech + 5));
        const double seconds = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * LoadFloat(kSome) + LoadFloat(kLeast));
        Store16(other + 1144, ToWhole(Single(seconds * Rate(ctx) + LoadFloat(kHalf))));
        left = Load32(TlsSlot(ctx, kRandomSeed)) >> 16;  // the random number stays in r3
    }
    return left;
})

// Someone has finished speaking: another one may answer, whoever should know of it is told, and the listener looks at the speaker.
//   In:  r3 object: who spoke
//        r4: the line, or -1 (2 bytes)
//        r5 spoken: the spoken line, or -1
//        r6 about: {.., +4 to whom, +8 what the others are told, 24 bytes, or 0}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82520D98, speech_ended, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kAboutObject = 3;
    const uint32_t object = ctx.r3.u32, spoken = ctx.r5.u32, about = ctx.r6.u32, data = Data(ctx, object), dialogue = GlobalDialogue();
    const int32_t index = ctx.r4.s16;
    GuestFrame frame(ctx, base, 176);
    const uint32_t content = frame.Address(16), message = frame.Address(48);
    for (uint32_t i = 4; i < 24; i += 4)
        Store32(content + i, 0);
    // What the tag says about this line
    const uint32_t line = index != -1 && dialogue != 0 ? Load32(dialogue + 20) + uint32_t(index) * kLineSize : 0;
    const auto Spoken = [&] { return TlsElement(ctx, tls::kSpokenLines, spoken, kSpokenSize); };
    // Note that it is over, and look for an answer to it
    if (spoken != kNone)
    {
        Store8(Spoken() + 73, 1);
        Call(ctx, base, speech_choose_answer, object, Load32(Spoken() + 44), spoken);
    }

    // What the others are told: what was given, or that the speaker or the listener is to be watched
    uint32_t toWhom = 1;
    Store32(content, 0);
    if (Load32(about + 8) == 0)
    {
        // The tag says who becomes known by this line: the speaker,
        if (line != 0 && Short(line + 16) == 1)
        {
            Store32(content + 8, object);
            toWhom = 2;
            Store32(content, kAboutObject);
        }
        // or the one to whom it was said
        else if (line != 0 && Short(line + 16) == 2 && Load32(about + 4) != kNone)
        {
            if (const uint32_t listener = Call(ctx, base, object_try_and_get_and_verify_type, Load32(about + 4), kNone); listener != 0)
            {
                // Not about a friend
                const bool isFriend = IsUnit(listener) && Load32(listener + 364) != kNone
                    && !True(Call(ctx, base, teams_are_enemies, Load32(data + 376), Load32(listener + 376)));
                if (!isFriend)
                {
                    Store32(content + 8, Load32(about + 4));
                    Store32(content, kAboutObject);
                }
            }
        }
    }
    else
        Copy(content, about + 8, 24);
    // Tell those nearby
    if (Load32(content) != 0)
    {
        Store16(message, 0);
        Store16(message + 2, 1);
        Copy(message + 4, content, 24);
        Call(ctx, base, object_tell_groups_nearby, Load32(data + 364), object, toWhom, 1u, message);
    }

    // Is there a listener with an actor?
    const uint32_t listenerHandle = Load32(about + 4);
    if (listenerHandle == kNone || listenerHandle == object)
        return listenerHandle;
    const uint32_t listener = Call(ctx, base, object_try_and_get_and_verify_type, listenerHandle, kNone);
    if (listener == 0 || !IsUnit(listener) || Load32(listener + 364) == kNone)
        return listener;
    const uint32_t spokenData = spoken != kNone ? Spoken() : 0;
    // Look at the speaker for as long as the line has lasted, and a second more
    double seconds = LoadFloat(kOneAndHalf);
    if (spokenData != 0)
        seconds = Single(LoadFloat(TlsSlot(ctx, kGameTime) + 8) * Single(double(Short(spokenData + 28))) + LoadFloat(kOne));
    LookAt(ctx, Actor(ctx, Load32(listener + 364)), object, seconds);
    if (line != 0 && spokenData != 0 && Short(line + 62) > 0)
    {
        Call(ctx, base, actor_show_feeling, Load32(listener + 364), Load16(line + 62),
             Extended(Load16(TlsSlot(ctx, kGameTime) + 4) + Load16(spokenData + 28)));
    }
    return ctx.r3.u32;
})

// Begins to say the lines whose time has come. There are two lists of them: one for the players' friends, one for everybody else.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82524070, speech_start_waiting, {
    constexpr uint32_t kGroupSize = 2012;
    const uint32_t dialogue = GlobalDialogue(), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    GuestFrame frame(ctx, base, 176);
    const uint32_t isLateAt = frame.Address(0), speech = frame.Address(16);
    for (uint32_t i = 0; i < 2; ++i)
    {
        // The list is ordered by time, so it can stop at the first line that isn't due
        const uint32_t group = TlsSlot(ctx, tls::kSpeechTimers) + i * kGroupSize;
        for (uint32_t handle = Load32(group + 2000); handle != kNone;)
        {
            // {+2 the line, +4 who, +20 when, +24 to +34 the sound, +40 about whom, +72 (byte) begun, +80 (byte) done, +88 the next one}
            const uint32_t spoken = TlsElement(ctx, tls::kSpokenLines, handle, kSpokenSize);
            const bool isDone = Load8(spoken + 80) != 0;
            if (!isDone && int32_t(Load32(spoken + 20)) >= int32_t(now))
                break;
            if (!isDone && Load8(spoken + 72) == 0)
            {
                Store8(isLateAt, 0);
                const uint32_t line = Load32(dialogue + 20) + uint32_t(Short(spoken + 2)) * kLineSize;
                if (True(Call(ctx, base, speech_may_begin, dialogue, handle, isLateAt)))
                {
                    // The speaker is free: describe the speech and begin
                    if (True(Call(ctx, base, unit_speech_can_start, Load32(spoken + 4), Load16(spoken + 34), kNone, 0u, 0u)))
                    {
                        for (uint32_t j = 0; j < 52; j += 4)
                            Store32(speech + j, 0);
                        Store32(speech + 8, handle);
                        Store16(speech, Load16(spoken + 2));
                        Store8(speech + 2, Load16(line + 6));
                        Store32(speech + 12, Load32(spoken + 8));
                        Store16(speech + 16, Load16(spoken + 24));
                        Store16(speech + 18, Load16(spoken + 26));
                        Copy(speech + 20, spoken + 40, 32);
                        Store16(speech + 4, Load16(spoken + 32));
                        Call(ctx, base, unit_play_described_animation, Load32(spoken + 4), speech);
                        Store8(spoken + 72, 1);
                    }
                }
                else
                {
                    // It can no longer be said
                    if (Load8(isLateAt) != 0 && ActorsAreOn(ctx))
                        Call(ctx, base, speech_ended, Load32(spoken + 4), kNone, kNone, spoken + 40);
                    Call(ctx, base, group_note_awake, group, handle);
                }
            }
            handle = Load32(spoken + 88);
        }
        // Throw out all that is over
        Call(ctx, base, ai_dialogue_purge_finished_vocalizations, group);
    }
    return ctx.r3.u32;
})

// Removes a swarm of small creatures, with all of them.
//   In:  r3 the swarm
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82524E58, swarm_delete, {
    constexpr uint32_t kDangerCount = 5, kDangerSize = 120;
    const uint32_t swarm = ctx.r3.u32, data = TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize);
    GuestFrame frame(ctx, base, 48);
    // First all its creatures. Each time the next one becomes the first
    if (Short(data + 20) > 0)
        for (uint32_t creature = Load32(data + 24); creature != kNone; creature = Load32(data + 24))
            Call(ctx, base, swarm_remove_creature, swarm, creature, 1u, 0u);
    // The actor that steers it must forget it
    if (const uint32_t actor = Load32(data + 4); actor != kNone)
        if (const uint32_t actorData = Actor(ctx, actor); Load32(actorData + 24) == swarm)
            Store32(actorData + 24, kNone);
    // And so must the places in the level from which swarms come
    if (Load8(data + 49) != 0)
        for (uint32_t i = 0; i < kDangerCount; ++i)
            if (const uint32_t entry = TlsSlot(ctx, tls::kSwarmSpawners) + i * kDangerSize; Load32(entry) == swarm)
                Store32(entry, kNone);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kSwarms), swarm);
})

// Takes a creature out of its swarm.
//   In:  r3 the swarm
//        r4 the creature
//        r5 removes: 1 = remove it from the world as well (byte)
//        r6 removesSwarm: 1 = remove the swarm too if this was the last one (byte)
//   Out: r3 = 1 if it was in the swarm
// (name unconfirmed)
H3_REPLACE_INT(82525030, swarm_remove_creature, {
    constexpr uint32_t kIsCounted = 1 << 9;
    const uint32_t swarm = ctx.r3.u32, creature = ctx.r4.u32, removes = ctx.r5.u32, removesSwarm = ctx.r6.u32;
    const uint32_t data = TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize);
    GuestFrame frame(ctx, base, 80);
    // Each creature names the next one. {+4 its actor, +8 its swarm, +12 the next one}
    uint32_t link = data + 24;
    while (Load32(link) != creature)
    {
        if (Load32(link) == kNone)
            return 0;
        const uint32_t memory = SwarmMemory(Data(ctx, Load32(link)));
        if (memory == 0)
            return 0;
        link = memory + 12;
    }
    // Take it out of the chain: the one before it now leads to the one after it
    if (creature == kNone || SwarmMemory(Data(ctx, creature)) == 0)
        return 0;
    Store32(link, Load32(SwarmMemory(Data(ctx, creature)) + 12));
    Call(ctx, base, object_set_flag_364, creature, 0u);

    const uint32_t creatureData = Data(ctx, creature), memory = SwarmMemory(creatureData);
    // The actors must not think of it any more
    if (True(removes))
    {
        Call(ctx, base, ai_forget_object, creature);
        Call(ctx, base, object_delete, creature);
    }
    if (memory != 0)
    {
        Store32(memory + 8, kNone);
        Store32(memory + 4, kNone);
        Store32(memory + 12, kNone);
    }
    // One less in the swarm, and in all swarms together
    Store16(data + 20, Load16(data + 20) - 1u);
    if ((Load16(creatureData + 364) & kIsCounted) != 0)
        Store16(TlsSlot(ctx, tls::kSpawnerGlobals), Load16(TlsSlot(ctx, tls::kSpawnerGlobals)) - 1u);
    // That was the last one: the actor and the swarm go, too
    if (Load16(data + 20) != 0 || !True(removesSwarm))
        return 1;
    if (Load32(data + 4) != kNone)
        Call(ctx, base, actor_delete, Load32(data + 4), 0u);
    Call(ctx, base, swarm_delete, swarm);
    return 1;
})

// Finds the creature of a swarm that is nearest to a point. The one that was chosen before is preferred, so that the choice doesn't jump
// between two of them; a busy one is taken only if it is much nearer.
//   In:  r3: the swarm
//        r4 point: {.., +12 the point}
//        r5 before: the one that was chosen before
//   Out: r3 = the creature, or -1
// (name unconfirmed)
H3_REPLACE_INT(82526E48, swarm_find_nearest_creature, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPreferred = 0x820009D8, kBusy = 0x82000A10;  // .36 and 2.25: the squares of .6 and 1.5
    const uint32_t point = ctx.r4.u32, before = ctx.r5.u32;
    uint32_t nearest = kNone, creature = Load32(TlsElement(ctx, tls::kSwarms, ctx.r3.u32, kSwarmSize) + 24);
    double least = LoadFloat(kLargest);
    // Go through all creatures of the swarm
    while (creature != kNone)
    {
        const uint32_t handle = creature, memory = SwarmMemory(Data(ctx, handle));
        creature = memory != 0 ? Load32(memory + 12) : kNone;
        const double x = Single(LoadFloat(point + 12) - LoadFloat(memory + 20)), y = Single(LoadFloat(point + 16) - LoadFloat(memory + 24));
        const double z = Single(LoadFloat(point + 20) - LoadFloat(memory + 28));
        double distance = Single(y * y + Single(x * x + Single(z * z)));
        // The bit says that the creature is busy
        if ((Load16(memory) & 1) == 0)
        {
            if (handle == before)
                distance = Single(distance * LoadFloat(kPreferred));
        }
        else
            distance = Single(distance * LoadFloat(kBusy));
        if (distance < least)
        {
            least = distance;
            nearest = handle;
        }
    }
    return nearest;
})

// A small creature of the Flood sits on a dead body: the body stands up again with an actor of its own, and the creature is gone.
//   In:  r3 the creature
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82527060, creature_raise_body, {
    constexpr uint32_t kIsDead = 1 << 2;
    const uint32_t creature = ctx.r3.u32, data = Data(ctx, creature), memory = SwarmMemory(data);
    GuestFrame frame(ctx, base, 48);
    if (memory == 0)
        return creature;
    // It must sit on a character
    const uint32_t body = Load32(data + 16);
    if (body == kNone || Load8(ObjectEntry(ctx, body) + 3) != 0)
        return body;
    // Who steers the swarm? The new actor joins their squad
    const uint32_t actor = Load32(memory + 4) != kNone ? Actor(ctx, Load32(memory + 4)) : 0;
    const uint32_t squad = actor != 0 ? Extended(Load32(actor + 48)) : kNone;
    if ((Load32(Data(ctx, body) + 276) & kIsDead) == 0)
        return body;
    // Let the body stand up
    const uint32_t made = Call(ctx, base, body_stand_up_again, body, Load16(data + 366), Load16(memory + 84), squad);
    if (actor != 0)
    {
        // The new one is in the same group and has the same enemy
        if (Load32(actor + 108) != kNone && made != kNone)
        {
            Call(ctx, base, clump_add_actor, Load32(actor + 108), made);
            if (const uint32_t enemy = Load32(actor + 1196); enemy != kNone)
                Call(ctx, base, actor_learn_about_object, made, Load32(TlsElement(ctx, kProps, enemy, 60) + 16), kNone, kNone, 0u, kNone,
                     Load32(memory + 4), enemy);
        }
        if (Load8(actor + 12) != 0 && made != kNone)
            Store8(Actor(ctx, made) + 12, 1);
    }
    // Take the creature out of its swarm and out of the world
    if (Load32(memory + 8) != kNone)
        return Call(ctx, base, swarm_remove_creature, Load32(memory + 8), creature, 1u, 1u);
    return kNone;
})

// A small creature of the Flood jumps onto a unit and begins to take it over.
//   In:  r3 the creature, r4 the unit
//   Out: r3 = 1 if it could
// (name unconfirmed)
H3_REPLACE_INT(82527330, creature_attack_unit, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsTaken = 3, kTakes = 10, kLeastTime = 0x820242D4, kMostTime = 0x82024264;  // 3 and 5 seconds
    const uint32_t creature = ctx.r3.u32, unit = ctx.r4.u32, data = Data(ctx, creature);
    GuestFrame frame(ctx, base, 304);
    const uint32_t isUsualAt = frame.Address(0);
    Store8(isUsualAt, 0);
    if (!True(Call(ctx, base, unit_is_not_being_taken_over, unit, isUsualAt)) || Load8(isUsualAt) == 0)
        return 0;
    const uint32_t taken = BeginAction(frame.Address(96), kIsTaken);
    Store32(taken + 4, creature);
    if (!True(Call(ctx, base, object_submit_action, unit, taken)))
        return 0;

    // For how long: what its tag says, or 3 to 5 seconds
    double least = LoadFloat(kLeastTime), most = LoadFloat(kMostTime);
    if (Load32(data + 368) == 0)
        if (const uint32_t actor = Load32(SwarmMemory(data) + 4); actor != kNone)
        {
            const uint32_t properties = Call(ctx, base, actor_get_swarm_properties, actor);
            if (LoadFloat(properties + 20) > LoadFloat(kZero))
                least = LoadFloat(properties + 20);
            if (LoadFloat(properties + 24) > LoadFloat(kZero))
                most = LoadFloat(properties + 24);
        }
    const uint32_t takes = BeginAction(frame.Address(32), kTakes);
    const double seconds = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * Single(most - least) + least);
    Store32(takes + 4, unit);
    Store16(takes + 8, Steps(ctx, seconds));
    if (True(Call(ctx, base, object_submit_action, creature, takes)))
    {
        const uint32_t words = frame.Address(160);
        Call(ctx, base, speech_event_begin, words, speech::kInfectionFormOnMe, unit, creature, kNone, kNone, 0u);
        Call(ctx, base, ai_dialogue_say_fitting, words);
        return 1;
    }
    // It could not: the unit is free again
    if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, kIsTaken); slot != 0)
        Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    return 0;
})

// Lets one more creature come out of a place in the level from which a swarm comes.
//   In:  r3 which: which place (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82527FE8, swarm_source_spawn, {
    constexpr uint32_t kSourceSize = 120;
    const uint32_t which = ctx.r3.u32, source = TlsSlot(ctx, tls::kSwarmSpawners) + Extended(which) * kSourceSize;  // {the swarm, .., +12 the tag}
    GuestFrame frame(ctx, base, 160);
    // Without a swarm it begins a new one
    if (Load32(source) == kNone)
        return Call(ctx, base, swarm_spawner_make_first, which);
    const uint32_t place = frame.Address(0);
    if (!True(Call(ctx, base, swarm_source_make_place, place, which)))
        return ctx.r3.u32;
    const uint32_t tag = Load32(source + 12);
    // Make the creature, and send it on its way
    const uint32_t made = Call(ctx, base, swarm_new_creature, Load32(source), tag, Load32(TagData(tag) + 48), place, 0u, 1u);
    if (made == kNone)
        return made;
    return Call(ctx, base, swarm_spawner_send_creature, which, made);
})

// Finds how far along an edge of the walkable surfaces a point is, and tells what crosses the edge there.
//   In:  r3 the surfaces {+52 corners, +72, +76 edges, 20 bytes each, +140 what crosses them, 20 bytes each}, r4 the edge {two corners (2
//        bytes each), +4 (2 bytes) what crosses it}, r5 the point, or 0, r6 handed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82528C78, path_edge_cross_at, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCornerSize = 12, kEdgeSize = 20;
    const uint32_t surfaces = ctx.r3.u32, edge = ctx.r4.u32, point = ctx.r5.u32, last = ctx.r6.u32;
    const uint32_t crossing = Load32(surfaces + 140) + Load16(edge + 6) * kEdgeSize;  // {kind, +4 how long, +8, +12 the edges}
    GuestFrame frame(ctx, base, 96);
    const auto Corner = [&](uint32_t index) { return Load32(surfaces + 52) + index * kCornerSize; };
    const double zero = LoadFloat(kZero);
    double along = zero;
    if (point != 0 && int32_t(Load32(crossing + 8)) > 0 && LoadFloat(crossing + 4) > LoadFloat(kAlmostNothing))
    {
        const double length = LoadFloat(crossing + 4);
        const uint32_t first = Corner(Load16(edge + 2)), second = Corner(Load16(edge)), direction = frame.Address(0);
        const double x = LoadFloat(first), y = LoadFloat(first + 4), z = LoadFloat(first + 8);
        StoreFloat(direction, Single(LoadFloat(second) - x));
        StoreFloat(direction + 4, Single(LoadFloat(second + 4) - y));
        StoreFloat(direction + 8, Single(LoadFloat(second + 8) - z));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        const double edgeLength = ctx.f1.f64;
        if (const int32_t start = edgeLength > zero ? Short(Load32(crossing + 12)) : -1; start >= 0 && start < int32_t(Load32(surfaces + 72)))
        {
            // Measured from where the crossing begins; this edge is a part of it
            const uint32_t origin = Corner(Load16(Load32(surfaces + 76) + uint32_t(start) * kEdgeSize + 6));
            const double toZ = Single(z - LoadFloat(origin + 8)), toX = Single(x - LoadFloat(origin)), toY = Single(y - LoadFloat(origin + 4));
            const double before = Single(std::sqrt(Single(toY * toY + Single(toX * toX + Single(toZ * toZ)))));
            const double pointZ = Single(Single(LoadFloat(point + 8) - LoadFloat(origin + 8)) * LoadFloat(direction + 8));
            const double pointX = Single(Single(LoadFloat(point) - LoadFloat(origin)) * LoadFloat(direction) + pointZ);
            const double is = Single(Single(LoadFloat(point + 4) - LoadFloat(origin + 4)) * LoadFloat(direction + 4) + pointX);
            const double after = Single(before + edgeLength), larger = is > before ? is : before;
            along = Single((larger < after ? larger : after) / length);
        }
    }
    ctx.f1.f64 = along;
    return Call(ctx, base, path_edge_find_in_other_part, surfaces, Load16(crossing), 0u, last);
})

// Asks the behaviors in a list, one after the other, if they want to be next. The list begins with the most important one.
//   In:  r3 actor: who decides
//        r4 list: the behaviors
//        r5 from: the first one to ask (2 bytes)
//        r6 to: the end of those to ask (2 bytes)
//        r7 active: what the actor does now: {.., +2 its place in the list (2 bytes), ..}
//        r8 settings: where to put the settings of the chosen one
//        r9 activeKind: the behavior that is active, or -1 (2 bytes)
//        r10 howMuchAt: where to put how much it is wanted (2 bytes)
//        the ninth argument placeAt: where to put its place in the list (2 bytes)
//   Out: r3 = the behavior, or -1 (2 bytes)
// (name unconfirmed)
H3_REPLACE_INT(8252A618, behavior_choose_from_list, {
    constexpr int32_t kHowManyBehaviors = 197;
    const uint32_t actor = ctx.r3.u32, list = ctx.r4.u32, active = ctx.r7.u32, settings = ctx.r8.u32, howMuchAt = ctx.r10.u32;
    const uint32_t placeAt = Load32(ctx.r1.u32 + 84);
    const int32_t from = ctx.r5.s16, to = ctx.r6.s16, activeKind = ctx.r9.s16;
    GuestFrame frame(ctx, base, 128);
    const uint32_t wishAt = frame.Address(0), kindAt = frame.Address(2);
    uint32_t chosen = 0, chosenKind = kNone, most = 0, place = kNone;
    for (int32_t i = from; i < to; i = int16_t(i + 1))
    {
        const uint32_t behavior = Load32(list + uint32_t(i) * 4);  // {kind (2 bytes), +4 a function, +8 (byte) may interrupt, +24 settings}
        const int32_t kind = Short(behavior);
        if (activeKind == kind && kind >= 0 && kind < kHowManyBehaviors)
        {
            // The active one is reached: those after it are less important
            Store16(active + 2, uint32_t(i));
            break;
        }
        // Only some may interrupt another one
        if (activeKind != -1 && Load8(behavior + 8) == 0)
            continue;
        // How much does it want to? 1 = it could, more than 1 = at all events
        Call(ctx, base, behavior_test_child, actor, behavior, kindAt, wishAt, active, settings);
        if (Short(wishAt) <= int16_t(most))
            continue;
        chosenKind = Load16(kindAt);
        most = Load16(wishAt);
        place = uint32_t(i);
        chosen = behavior;
        if (int16_t(most) > 1)
            break;
    }
    // Give back the best, with its settings
    Store16(howMuchAt, most);
    Store16(placeAt, place);
    if (chosen != 0)
        if (const uint32_t function = Load32(chosen + 4); function != 0)
            CallIndirect(ctx, base, function, settings, chosen + 24);
    return chosenKind;
})
