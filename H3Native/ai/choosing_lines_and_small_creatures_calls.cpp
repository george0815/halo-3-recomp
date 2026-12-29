// Functions for the AI: whether a character has something to say, and one step of a small creature of a swarm.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/speech_names.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_levels.h"
#include "types/motor_names.h"

#include <cstdint>
#include <iterator>
#include <utility>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820B66F8, actor_firing_point_flags_get);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(82352358, object_get_state_block_datum);
H3_GAME_FUNCTION(82518F20, actor_get_swarm_properties);
H3_GAME_FUNCTION(8251EA28, vocalization_object_condition_holds);
H3_GAME_FUNCTION(8251F560, vocalization_place_condition_holds);
H3_GAME_FUNCTION(82521288, actor_may_say);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(825233B0, unit_get_silence_part);
H3_GAME_FUNCTION(825251D8, target_get_position);
H3_GAME_FUNCTION(82525328, object_axes_from_ground_normal);
H3_GAME_FUNCTION(82526198, creature_begin_eating);
H3_GAME_FUNCTION(82526308, creature_direction_get);
H3_GAME_FUNCTION(825276A0, throw_find_speed);
H3_GAME_FUNCTION(825537B8, actor_find_prop_of);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace actions = h3::native::actions;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // The game's random numbers: a new one between 0 and 1
    double Random(const PPCContext& ctx)
    {
        const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        Store32(seedAt, seed);
        return Single(Single(double(seed >> 16)) * Real(kRandomToUnit));
    }
}

// Can somebody say something that fits to what has just happened, and how well does it fit? A rule belongs to a kind of event: it names a
// line, and many conditions for it. When the line can't be said, the more general one that it names is tried.
//   In:  r3 the list of all lines {.., +16 how many, +20 the lines, 92 bytes each}; r4 what has happened {(2 bytes) kind, +4 somebody's
//        speech that this answers, or NONE, .., +40 the subject, whom it is about, +44 and +48 its data as a unit and as an AI character, .., +56
//        the cause, who did it, +60 and +64 its data, +68 the cause if that is somebody who can speak}; r5 the rule, see speech_rules in
//        types/speech_names.h; r6 who could speak; r7 where to put the sound; r8 where to put how well it fits
//   Out: r3 = the line, or NONE; *r7; *r8
// (name unconfirmed)
H3_REPLACE_INT(82521488, speech_choose_line, {
    namespace rules = h3::native::speech_rules;
    constexpr uint32_t kIsUsual = 0x82022514, kIsFitting = 0x820224F4, kFitsWell = 0x82026484, kIsGeneral = 0x82022510;  // 0.6; 1.1; 1.5; 0.8
    constexpr uint32_t kFloodKinds = 0x00780E00;  // kinds of characters, one bit each: the forms of the flood
    constexpr uint32_t kLineSize = 92, kCampaign = 1, kPlayerTeam = 1, kAllFlags = 0x3FF00000;
    constexpr int32_t kReaction = 11;  // how important a line is: from here on, everybody says it as often
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t lines = ctx.r3.u32, event = ctx.r4.u32, rule = ctx.r5.u32, speaker = ctx.r6.u32, soundAt = ctx.r7.u32, fitsAt = ctx.r8.u32;
    const uint32_t data = Data(ctx, speaker), handle = Load32(data + 364), team = Load32(data + 376), vehicle = Load32(data + 16);
    const uint32_t ai = handle != kNone ? Actor(ctx, handle) : 0;
    const uint32_t subject = Load32(event + 40), subjectUnit = Load32(event + 44), cause = Load32(event + 56), causeUnit = Load32(event + 60);
    const uint32_t causeAsUnit = Load32(event + 68);
    GuestFrame frame(ctx, base, 208);
    const uint32_t sound = frame.Address(0);
    uint32_t line = Load16(rule + 2);
    double fits = Real(kOne);
    const auto Finish = [&](bool speaks) {
        StoreFloat(fitsAt, speaks ? fits : Real(kZero));
        Store32(soundAt, speaks ? Load32(sound) : kNone);
        return line;
    };
    const auto LineAt = [&](uint32_t which) { return Load32(lines + 20) + uint32_t(int32_t(int16_t(which))) * kLineSize; };
    if (int16_t(line) < 0 || int16_t(line) >= int32_t(Load32(lines + 16)))
    {
        line = kNone;
        return Finish(false);
    }
    uint32_t definition = LineAt(line);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    // When each line may be said again
    const uint32_t timers = Call(ctx, base, vocalization_timers_get_for_team, uint32_t(int32_t(int16_t(team))));

    // Who can't speak at all: those who are told to be quiet, are invisible or dead, or sit in certain seats
    bool may = ai == 0 || True(Call(ctx, base, actor_may_say, handle, event, definition));
    if ((Load32(data + 372) >> 3 & 1) != 0)
        may = false;
    if (Load8(data + 154) == 0 && Load8(data + 1170) != 0)
        may = false;
    if (const int32_t seat = Short(data + 582); vehicle != kNone && seat >= 0)
    {
        if (const uint32_t seats = TagOf(Load32(Data(ctx, vehicle))); seat < int32_t(Load32(seats + 672)))
        {
            if (const uint32_t bits = Load32(Load32(seats + 676) + uint32_t(seat) * 228); (bits & 1) != 0 || (bits >> 19 & 1) != 0)
                may = false;
        }
    }
    if (may && Load32(event + 4) != kNone)
    {
        // Two with the same voice don't answer each other
        const uint32_t dialogue = Load32(data + uint32_t(Short(data + 1022)));
        const uint32_t voice = dialogue != kNone ? Load32(TagOf(dialogue) + 32) : 0;
        if (voice == Load32(TlsElement(ctx, tls::kSpokenLines, Load32(event + 4), kLineSize) + 84))
            may = false;
    }
    if (!may)
        return Finish(false);

    // From here on each condition of the rule can still say no. Some of them also forget the line
    const uint32_t bits = Load16(rule + 14);
    const auto Refuse = [&] {
        may = false;
        line = kNone;
    };
    const bool isCampaign = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
    const auto IsAgainstPlayers = [&] { return True(Call(ctx, base, teams_are_enemies, team, kPlayerTeam)); };
    if (ai != 0)
    {
        const uint32_t flags = Call(ctx, base, actor_firing_point_flags_get, handle);
        if (((Load32(rule + 36) | kAllFlags) & flags) == flags)
        {
            if (const uint32_t script = Load32(ai + 2688); script != kNone)
                may = Load8(TlsElement(ctx, tls::kCommandScripts, script, 392) + 334) != 0;
        }
        else
            Refuse();
    }
    if (may && (bits & rules::kSpeakerIsInfantry) != 0 && vehicle != kNone)
        may = false;

    // Does it see those whom it is about, or did it a moment ago?
    const auto Knows = [&](uint32_t object) {
        const uint32_t known = object != kNone ? Call(ctx, base, actor_find_prop_of, handle, object) : kNone;
        const int32_t how = known != kNone ? int8_t(Load8(TlsElement(ctx, kProps, known, 60) + 28)) : 0;
        return how >= 1 && how <= 2;
    };
    if (may && ai != 0 && (bits & rules::kSubjectVisible) != 0 && speaker != subject && !Knows(subject))
        Refuse();
    if (may && ai != 0 && (bits & rules::kCauseVisible) != 0 && speaker != causeAsUnit && !Knows(cause))
        Refuse();
    if (may)
    {
        // On the players' side, or in a group: somebody is there who can hear it
        const uint32_t group = ai != 0 ? Load32(ai + 108) : kNone;
        const bool hasListeners =
            (isCampaign && !IsAgainstPlayers()) || (group != kNone && Short(TlsElement(ctx, kActorSquads, group, 264) + 16) > 1);
        if ((bits & rules::kFriendsPresent) == 0)
        {
            if (hasListeners)
                fits = Real(kIsUsual);
        }
        else if (!hasListeners)
            Refuse();
    }

    // Is it about the enemy that the speaker fights now?
    const auto IsOwnEnemy = [&](uint32_t object) {
        if (object == kNone || Load32(ai + 1196) == kNone)
            return false;
        const uint32_t target = Load32(TlsElement(ctx, kProps, Load32(ai + 1196), 60) + 12);
        return Load32(TlsElement(ctx, kTargets, target, 196) + 8) == object;
    };
    for (const auto& [bit, object] : { std::pair{ rules::kSubjectIsTarget, subject }, std::pair{ rules::kCauseIsTarget, causeAsUnit } })
    {
        if (!may || ai == 0 || (bits & bit) == 0)
            continue;
        if (IsOwnEnemy(object))
            fits = Single(fits * Real(kIsFitting));
        else
            Refuse();
    }
    const bool causeIsPlayer = causeUnit != 0 && Load32(causeUnit + 380) != kNone;
    if (may && (bits & rules::kCauseIsPlayerOrSpeakerIsAlly) != 0 && !causeIsPlayer && !(isCampaign && !IsAgainstPlayers()))
        may = false;
    if (may && (bits & rules::kCauseIsInfantry) != 0 && causeUnit != 0)
        may = Load32(causeUnit + 16) == kNone;
    if (may && (bits & rules::kSubjectIsInfantry) != 0 && subjectUnit != 0)
        may = Load32(subjectUnit + 16) == kNone;

    // What does the speaker do now?
    if (const int32_t doing = Short(rule + 28); may && ai != 0 && doing != 0)
    {
        const auto Does = [&](uint32_t behavior) { return int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behavior)) != -1; };
        // {.., +58 (2 bytes) bits: whom it has fought, +60 (2 bytes) 0 it is calm, 1 the fight is just over, 2 and 3 it fights}, or 0
        const uint32_t group = Load32(ai + 108) != kNone ? TlsElement(ctx, kActorSquads, Load32(ai + 108), 264) : 0;
        switch (doing)
        {
            case rules::kCombat: may = Does(behaviors::kCombat); break;
            case rules::kEngage: may = Does(behaviors::kEngage) && Load8(ai + 832) == 0; break;
            case rules::kSearch: may = Does(behaviors::kSearch) || Does(behaviors::kPresearch); break;
            case rules::kCover: may = Does(behaviors::kSelfPreservation); break;
            case rules::kRetreat: may = Does(behaviors::kRetreat) || Does(behaviors::kFlee); break;
            case rules::kFollow:
            {
                const uint32_t squad = Load32(ai + 48), task = squad != kNone ? Call(ctx, base, objective_task_get,
                    TlsElement(ctx, tls::kSquads, squad, 176)) : 0;
                may = task != 0 && Load16(task + 8) == 1;
                break;
            }
            case rules::kShoot:
                may = Does(behaviors::kEngage) && Load8(ai + 832) == 0 && (Short(ai + 2314) == 2 || Short(ai + 2314) == 3);
                break;
            case rules::kClumpIdle: may = group != 0 && Load16(group + 60) == 0; break;
            case rules::kClumpCombat: may = group != 0 && Short(group + 60) >= 2; break;
            case rules::kFoughtBrutes: may = group != 0 && (Load16(group + 58) & 1) != 0; break;
            case rules::kFoughtFlood: may = group != 0 && (Load16(group + 58) & 2) != 0; break;
            default: break;
        }
    }
    if (may && (bits & rules::kCauseIsPrimaryPlayerAlly) != 0)
    {
        // Said to a player of the campaign. Those who fight for the humans only know the Master Chief, Elites the Arbiter
        may = false;
        if (isCampaign && causeIsPlayer)
        {
            if (team == kPlayerTeam)
                may = true;
            else if (!IsAgainstPlayers())
            {
                const uint32_t body = Call(ctx, base, player_get_representation, Load32(causeUnit + 380)), side = Load32(data + 376);
                may = side == 2 ? body == 0 : (side == 3 || side == 7) && (body == 1 || body == 4);
            }
        }
    }

    // Is it in danger enough? The game's globals say how much danger each of 8 things is: a weapon that points to it, shots near it, shots at it,
    // somebody very close, damage to the shield, more of that, damage to the body, more of that {.., +200 how many, +204 {.., +12, +20, .. the
    // numbers}}
    if (const int32_t step = Short(rule + 30); may && step > 0)
    {
        constexpr uint32_t kStepAt[] = { 0, 12, 20, 28, 36, 44, 48, 52, 56 };
        const uint32_t globals = Load32(kGameGlobalsTag);
        const bool exists = globals != 0 && int32_t(Load32(globals + 200)) > 0 && step < int32_t(std::size(kStepAt));
        if (Real(ai + 1432) < (exists ? Real(Load32(globals + 204) + kStepAt[step]) : Real(kZero)))
            Refuse();
    }

    // The way it fights, by its style, and how much it is in a fight: some lines are only for calm moments
    if (ai == 0)
    {
        if (may && Load16(rule + 32) != 0)
            Refuse();
    }
    else
    {
        if (may)
        {
            const uint32_t style = Call(ctx, base, actor_get_style, handle);
            const int32_t own = style != 0 ? Short(style + 34) : 0, wanted = Short(rule + 32);
            if (wanted != own && wanted != 0)
                Refuse();
            else if (wanted != own)
                fits = Single(fits * Real(kIsUsual));
        }
        if (Short(ai + 770) > Short(definition + 18))
            Refuse();
    }

    // Where are the ones it is about?
    for (const auto& [condition, object] : { std::pair{ Load8(rule + 34), subject }, std::pair{ Load8(rule + 35), cause } })
    {
        if (!may || condition == 0)
            continue;
        may = object != kNone && True(Call(ctx, base, vocalization_place_condition_holds, speaker, object, uint32_t(condition)));
        if (may)
            fits = Single(fits * Real(kFitsWell));
    }
    if (may)
        may = True(Call(ctx, base, vocalization_object_condition_holds, Load16(rule + 24), speaker, 0u));
    if (!may)
        return Finish(false);

    // Not so well when it has just spoken. Players never speak by themselves
    Call(ctx, base, unit_get_silence_part, speaker);
    fits = Single(ctx.f1.f64 * fits);
    if (Load32(data + 380) != kNone)
    {
        line = kNone;
        return Finish(false);
    }

    // How often a line is left out isn't the same if it is about a player, about the flood or about others {.., +4 (2 bytes) the more general line,
    // +6 (2 bytes) how important, .., +64, +68 and +72 how often it is left out}
    const auto IsPlayer = [&](uint32_t unit) { return unit != 0 && Load32(unit + 380) != kNone; };
    const auto IsFlood = [&](uint32_t actor) {
        const uint32_t kind = actor != 0 ? uint32_t(int32_t(Short(actor + 4))) & 63 : 32;
        return kind < 32 && (1u << kind & kFloodKinds) != 0;
    };
    const uint32_t chanceAt = IsPlayer(subjectUnit) || IsPlayer(causeUnit) ? 64 : IsFlood(Load32(event + 48)) || IsFlood(Load32(event + 64))
        ? 68 : 72;
    double quietness = Real(kZero);  // how much less this kind of character talks
    if (ai != 0)
    {
        for (uint32_t character = Load32(ai + 92); character != kNone;)
        {
            const uint32_t values = TagOf(character);  // {.., +16 made from, .., +312 how many, +316 {how quiet, ..}}
            if (int32_t(Load32(values + 312)) > 0)
            {
                if (Load32(values + 316) != 0)
                    quietness = Real(Load32(values + 316));
                break;
            }
            character = Load32(values + 16);
        }
    }
    while (int16_t(line) != -1 && definition != 0)
    {
        double leftOut = Real(definition + chanceAt);
        if (Short(definition + 6) < kReaction && quietness > Real(kZero))
            leftOut = -Single(Single(Real(kOne) - leftOut) * Single(Real(kOne) - quietness) - Real(kOne));
        const bool isLeftOut = Random(ctx) < leftOut;
        Store32(sound, kNone);
        if (!isLeftOut && True(Call(ctx, base, object_get_state_block_datum, speaker, line, sound)) &&
            int32_t(Load32(timers + uint32_t(int32_t(int16_t(line))) * 4)) <= int32_t(now))
        {
            if (quietness > Real(kZero))
                fits = Single(Single(Real(kOne) - quietness) * fits);
            line = uint32_t(int32_t(int16_t(line)));
            return Finish(true);
        }
        line = Load16(definition + 4);
        fits = Single(fits * Real(kIsGeneral));
        definition = LineAt(line);
    }
    return Finish(false);
})

// One step of a small creature of a swarm (the flood's infection forms): decides what it does, where it goes, and whether it leaps.
//   In:  r3 the AI character that controls the swarm {.., +24 the swarm, .., +1664 what all do, +1665 to what, +1668 to whom}; r4 the
//        creature
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82525488, creature_step, {
    enum Does : int32_t { kFollowsSwarm = 0, kAttacks = 1, kAttacksToo = 2, kKeepsDistance = 3, kRides = 4, kInfects = 5, kAvoids = 6, kWanders = 7 };
    enum Target : uint32_t { kObject = 1, kKnown = 2 };
    constexpr uint32_t kFrontMarker = 592, kBackMarker = 593;  // string ids: "infection_front" and "infection_back"
    constexpr uint32_t kFullSpeed = 0x8203AACC, kBackwards = 0x8203AB00, kNoSpeed = 0x8203AA90;  // {1, 0, 0}; {-1, 0, 0}; {0, 0, 0}
    constexpr uint32_t kNine = 0x82024440, kStraight = 0x8202215C, kAhead = 0x82022B14, kThrowSpeed = 0x820265BC, kThrowFarthest = 0x82022DA8;
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kTen = 0x82022850, kThird = 0x820008D8, kClose = 0x820009B4;  // the last: 0.09
    constexpr uint32_t kTouches = 0x8203385C, kFacesAway = 0x82058C38, kUpright = 0x8202974C, kFacesIt = 0x82028BEC;  // 0.2; -0.99; 0.71; 0.99
    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kUnitsAndCreatures = 6147, kOnGround = 32, kIsHeld = 2;
    // A creature's own thoughts: bits (2 bytes; 1: it sits on somebody), where it is, what it does and for how many ticks (2 bytes each), ticks until
    // it can leap again (2 bytes), whom it goes to infect, from which side (2 bytes), whether it walks and leaps (bytes), the speed for the leap, how
    // fast it walks and turns, where it looks, up, and the speed that it wants: {1, 0, 0} is as fast as it can straight ahead
    constexpr uint32_t kSitsOnSomebody = 1, kPlace = 20, kDoesNow = 36, kDoesFor = 38, kLeapPause = 76, kInfectsWhom = 80, kSide = 84;
    constexpr uint32_t kWalks = 86, kLeaps = 87, kLeapSpeed = 88, kWalkSpeed = 104, kTurnSpeed = 116, kForwards = 128, kUp = 140, kSpeed = 152;
    // Its swarm: the middle, where it stays, and whether it does (byte)
    constexpr uint32_t kMiddle = 8, kStaysAt = 36, kStays = 48;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, creature = ctx.r4.u32, ai = Actor(ctx, actor), data = Data(ctx, creature);
    GuestFrame frame(ctx, base, 368);
    // {.., +4 how far it keeps away, .., +12 and +16 the nearest and farthest}
    const uint32_t values = Call(ctx, base, actor_get_swarm_properties, actor);
    const uint32_t own = data + uint32_t(Short(data + 374));
    if (Load32(data + 368) != 0 || own == 0 || values == 0)
        return values;
    const uint32_t swarm = TlsElement(ctx, tls::kSwarms, Load32(ai + 24), 52);
    const bool leaps = Load8(own + kLeaps) != 0;
    if (!leaps && (Load16(data + 364) & kOnGround) == 0 && Short(own + kLeapPause) > 0)
        Store16(own + kLeapPause, uint32_t(Short(own + kLeapPause) - 1));

    // What does it do, and to whom? Usually what the whole swarm does
    int32_t does = int8_t(Load8(ai + 1664));
    uint32_t targetKind = uint32_t(int32_t(int8_t(Load8(ai + 1665)))), target = Load32(ai + 1668);
    if ((Load16(own) & kSitsOnSomebody) != 0)
    {
        does = kRides;
        targetKind = kObject;
        target = Load32(data + 16);
    }
    else if (Load32(own + kInfectsWhom) != kNone)
    {
        does = kInfects;
        targetKind = kKnown;
        target = Load32(own + kInfectsWhom);
    }
    const uint32_t objectAt = frame.Address(32), place = frame.Address(0), aheadAt = frame.Address(16);
    const bool hasTarget = True(Call(ctx, base, target_get_position, targetKind, target, objectAt, place, aheadAt));
    const uint32_t object = Load32(objectAt);
    // Does the target get infected already, or change into a flood form? Then it can't defend itself
    const auto TargetDoes = [&](uint32_t action) { return True(Call(ctx, base, unit_does_action, object, action)); };
    bool isHelpless = false;
    if (hasTarget && object != kNone && (1u << (Load8(ObjectEntry(ctx, object) + 3) & 31) & kUnitsAndCreatures) != 0)
        isHelpless = TargetDoes(actions::kGetInfected) || TargetDoes(actions::kMorph) || TargetDoes(actions::kHostileMorph);

    // At first: it stands still and looks where its body does
    const uint32_t forwards = own + kForwards, speed = own + kSpeed;
    Copy(forwards, data + 96, 12);
    Copy(own + kUp, data + 108, 12);
    Copy(speed, kNoSpeed, 12);
    Store16(own + kDoesFor, does == Short(own + kDoesNow) ? Load16(own + kDoesFor) + 1 : 0);

    const double targetX = Real(place), targetY = Real(place + 4), targetZ = Real(place + 8);
    const uint32_t time = TlsSlot(ctx, kGameTime);  // {.., +4 (2 bytes) ticks per second, +8 seconds per tick, ..}
    const auto TicksPerSecond = [&] { return Single(double(Short(time + 4))); };
    const auto SecondsSoFar = [&] { return Single(Real(time + 8) * Single(double(Short(own + kDoesFor)))); };
    // Makes a direction 1 long; is there one?
    const auto Normalize = [&](uint32_t direction) {
        Call(ctx, base, vector3d_normalize, direction);
        return ctx.f1.f64 > Real(kZero);
    };
    // It runs in this direction
    const auto RunTo = [&](uint32_t direction) {
        Copy(forwards, direction, 12);
        Copy(speed, kFullSpeed, 12);
    };
    // Leaps to a place, if it can get there
    const auto Leap = [&](uint32_t to) {
        ctx.f1.f64 = Real(kThrowSpeed);
        ctx.f2.f64 = Real(kThrowFarthest);
        if (!True(Call(ctx, base, throw_find_speed, creature, 0u, 0u, to, own + kLeapSpeed)))
            return false;
        Store8(own + kLeaps, 1);
        return true;
    };

    // It goes to where the swarm stays, when it is more than 3 units away, until it is nearer than 1
    const auto FollowSwarm = [&] {
        if (Load8(swarm + kStays) == 0)
        {
            Store8(swarm + kStays, 1);
            Copy(swarm + kStaysAt, swarm + kMiddle, 12);
        }
        const double x = Single(Real(swarm + kStaysAt) - Real(own + kPlace)), y = Single(Real(swarm + kStaysAt + 4) - Real(own + kPlace + 4));
        const double z = Single(Real(swarm + kStaysAt + 8) - Real(own + kPlace + 8)), square = Single(y * y + Single(x * x + Single(z * z)));
        if (Load8(own + kWalks) == 0 && !(square > Real(kNine)))
            return;
        if (square < Real(kOne))
        {
            Store8(own + kWalks, 0);
            return;
        }
        StoreFloat(place, x);
        StoreFloat(place + 4, y);
        StoreFloat(place + 8, z);
        if (Normalize(place))
            RunTo(place);
        Store8(own + kWalks, 1);
    };

    // It turns to the target and keeps the distance that its values say, half of that from one who is helpless
    const auto KeepDistance = [&] {
        if (!hasTarget)
            return;
        StoreFloat(place, Single(targetX - Real(own + kPlace)));
        StoreFloat(place + 4, Single(targetY - Real(own + kPlace + 4)));
        StoreFloat(place + 8, Single(targetZ - Real(own + kPlace + 8)));
        if (!Normalize(place))
            return;
        const double distance = ctx.f1.f64, scale = isHelpless ? Real(kHalf) : Real(kOne);
        const double nearest = Single(Real(values + 12) * scale), farthest = Single(Real(values + 16) * scale);
        Copy(forwards, place, 12);
        // Forwards or backwards; what it still has of the other way goes at once
        if (distance > farthest)
        {
            Copy(speed, kFullSpeed, 12);
            for (const uint32_t at : { own + kWalkSpeed, own + kTurnSpeed })
                if (Real(at) < Real(kZero))
                    StoreFloat(at, Real(kZero));
        }
        else if (distance < nearest)
        {
            Copy(speed, kBackwards, 12);
            for (const uint32_t at : { own + kWalkSpeed, own + kTurnSpeed })
                if (Real(at) > Real(kZero))
                    StoreFloat(at, Real(kZero));
        }
    };

    // It runs at the target, and leaps when it looks straight at it
    const auto Attack = [&] {
        if (!hasTarget)
            return;
        if (isHelpless)
            return KeepDistance();
        const double x = Single(targetX - Real(own + kPlace)), y = Single(targetY - Real(own + kPlace + 4));
        StoreFloat(place + 4, y);
        StoreFloat(place, x);
        StoreFloat(place + 8, Single(targetZ - Real(own + kPlace + 8)));
        const double square = Single(x * x + Single(y * y));
        if (!Normalize(place) || leaps || (Load16(data + 364) & kOnGround) != 0)
            return;
        if (Short(own + kLeapPause) > 0)
            return KeepDistance();
        RunTo(place);
        // Between 1 and 3 seconds until the next leap
        const auto WaitAgain = [&] {
            const double seconds = Single(Random(ctx) * Real(kTwo) + Real(kOne));
            Store16(own + kLeapPause, ToWhole(Single(TicksPerSecond() * seconds + Real(kHalf))));
        };
        const double facing = Single(
            Real(data + 96) * Real(forwards) + Single(Real(forwards + 8) * Real(data + 104) + Single(Real(forwards + 4) * Real(data + 100))));
        if (facing > Real(kStraight))
        {
            // To where the target will be
            StoreFloat(place, Single(Single(Real(aheadAt) - targetX) * Real(kAhead) + targetX));
            StoreFloat(place + 4, Single(Single(Real(aheadAt + 4) - targetY) * Real(kAhead) + targetY));
            StoreFloat(place + 8, Single(Single(Real(aheadAt + 8) - targetZ) * Real(kAhead) + targetZ));
            if (Leap(place))
                WaitAgain();
        }
        else if (square < Real(kClose))
            WaitAgain();
    };

    // It sits on somebody. After a second, or when that one gets rid of it, it leaps off
    const auto Ride = [&] {
        if ((Load16(data + 364) & kIsHeld) != 0 || !hasTarget)
            return;
        if (!(SecondsSoFar() > Real(kOne)) && !TargetDoes(actions::kGetInfected) && !TargetDoes(actions::kHostileMorph)
            && !TargetDoes(actions::kMorph))
            return;
        Call(ctx, base, objects_detach, creature);
        Store8(data + 569, ToWhole(Single(TicksPerSecond() + Real(kHalf))));
        // To one unit away from the target
        const uint32_t from = objectAt, away = aheadAt;  // the same places on the stack
        Call(ctx, base, object_get_origin, creature, from);
        StoreFloat(away, Single(Real(from) - Real(place)));
        StoreFloat(away + 4, Single(Real(from + 4) - Real(place + 4)));
        StoreFloat(away + 8, Real(kZero));
        if (!Normalize(away))
            return;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(from + i) + Real(away + i)));
        Leap(place);
    };

    // It goes to a certain place of a body, and gets into it. After ten seconds it gives up; so it does when it can't get there: then this is false
    const auto GoAndInfect = [&] {
        const uint32_t marker = frame.Address(48), markerPlace = marker + 96, way = aheadAt;
        if (Short(own + kDoesFor) > ppc::Fctiwz(Single(TicksPerSecond() * Real(kTen) + Real(kHalf))))
            return false;
        const int32_t side = Short(own + kSide);
        if (side != 3 && side != 4)
            return false;
        if (int16_t(Call(ctx, base, object_markers_get, object, side == 4 ? kBackMarker : kFrontMarker, marker, 1u, 0u)) <= 0)
            return false;
        Call(ctx, base, object_get_origin, creature, place);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(markerPlace + i) - Real(place + i)));
        if (!Normalize(way))
            return true;
        const double distance = ctx.f1.f64;
        RunTo(way);
        if (distance < Real(kTouches))
            Call(ctx, base, creature_begin_eating, creature, object, marker, way);
        else if (Load8(data + 442) == 1 && (Load16(data + 364) & kOnGround) == 0)
        {
            // Is the ground under it (+548 is its direction) in the way?
            const double toGround = Single(Real(data + 556) * Real(way + 8) +
                                           Single(Real(data + 552) * Real(way + 4) + Single(Real(way) * Real(data + 548))));
            return !(toGround < Real(kFacesAway)) && !(Real(data + 556) > Real(kUpright) && toGround > Real(kFacesIt));
        }
        return true;
    };

    // It stays away from the target, and from the swarm's middle as well: less and less in the first 3 seconds
    const auto Avoid = [&] {
        if (!hasTarget)
            return;
        const uint32_t away = aheadAt;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(away + i, Single(Real(own + kPlace + i) - Real(place + i)));
        if (!Normalize(away))
            return;
        if (!(ctx.f1.f64 < Real(values + 4)))
        {
            // Far enough: it stands still and looks at the target
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(forwards + i, Single(Real(away + i) * Real(kMinusOne)));
            Copy(speed, kNoSpeed, 12);
            return;
        }
        RunTo(away);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(own + kPlace + i) - Real(swarm + kMiddle + i)));
        if (!Normalize(place))
            return;
        double seconds = SecondsSoFar();
        if (!(seconds > Real(kZero)))
            seconds = Real(kZero);
        else if (!(seconds < Real(kThree)))
            seconds = Real(kThree);
        const double part = Single(-Single(seconds * Real(kThird) - Real(kOne)) * Real(kTwo));  // 2 at first, 0 after 3 seconds
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(forwards + i, Single(Real(forwards + i) + Single(part * Real(place + i))));
        Call(ctx, base, vector3d_normalize, forwards);
        if (ctx.f1.f64 == Real(kZero))
            Copy(forwards, away, 12);
    };

    switch (does)
    {
        case kFollowsSwarm: FollowSwarm(); break;
        case kAttacks:
        case kAttacksToo: Attack(); break;
        case kKeepsDistance: KeepDistance(); break;
        case kRides: Ride(); break;
        case kInfects:
            if (hasTarget && !GoAndInfect())
                Store32(own + kInfectsWhom, kNone);
            break;
        case kAvoids: Avoid(); break;
        case kWanders: Call(ctx, base, creature_direction_get, actor, creature, forwards, speed); break;
        default: break;
    }
    Store16(own + kDoesNow, uint32_t(does));
    if (does != kFollowsSwarm)
        Store8(swarm + kStays, 0);
    return Call(ctx, base, object_axes_from_ground_normal, creature, own);
})
