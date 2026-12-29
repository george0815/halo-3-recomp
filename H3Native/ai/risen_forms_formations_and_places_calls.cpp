// Functions for the AI: which voice a character gets, how squads begin, who is nearest to a task, formations, places where characters can
// appear, birds that fly up, and orders. The last three tell about the lists for matchmaking and give memory of the network back.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AACA8, game_get_difficulty);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C4F50, actor_squad_area_contains_firing_position);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(824FD400, scenario_group_reference_is_valid);
H3_GAME_FUNCTION(82502F20, actor_set_active_camouflage);
H3_GAME_FUNCTION(82505078, actor_choice_update);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250F640, task_get_distance_to_squad);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(82535570, formation_get_place);
H3_GAME_FUNCTION(82535808, joint_get_member_behavior);
H3_GAME_FUNCTION(825358B8, formation_choose_place);
H3_GAME_FUNCTION(8254AC70, scenario_vehicle_get_object);
H3_GAME_FUNCTION(8254AD28, vehicle_is_ready_for_ai);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    namespace behaviors = h3::native::behaviors;
    using namespace h3::native::objects::call_helpers;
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

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kTeamsOfPlayers = 276;  // among other things: which teams have players

    // Places in the game's memory
    constexpr uint32_t kRandomPart = 0x82000B34;  // 1/65535, which makes a part of a random number
    constexpr uint32_t kFacingBase = 0x82000C88;  // 1.0
    constexpr uint32_t kMiddle = 0x82000CE0;  // 0.5: odd places go to one side, even ones to the other
    constexpr uint32_t kSmallestRadius = 0x82022518;  // 0.3
    constexpr uint32_t kSideStep = 0x820265BC;  // 0.9: how far a row is to the side
    constexpr uint32_t kLineStep = 0x820271B8;  // 0.45: how far the places in a line are apart
    constexpr uint32_t kSmallestShare = 0x820334A8;  // 0.01: a voice with a smaller weight is counted as it is
    constexpr uint32_t kNearEnough = 0x8203385C;  // 0.2: this near counts as arrived, as a square
    constexpr uint32_t kSearchRadius = 0x82033B90;  // 50: how far away a leader looks for a place
    constexpr uint32_t kLowHealth = 0x82033BC0;  // 0.25: below this a player is in danger
    constexpr uint32_t kForward = 0x8203AACC;  // a direction for the case that there is none, 2 numbers
    constexpr uint32_t kUp = 0x8203AAE4;  // the direction up
    constexpr uint32_t kBackStep = 0x820586B8;  // -0.225: how far a row is behind the one before
    constexpr uint32_t kFacingLimit = 0x82058C18;  // 0.05: so much may the direction in which somebody looks differ (1 - cosine)
    constexpr uint32_t kNoPosition = 0x8272D274;  // the number that means "no firing position"
    constexpr uint32_t kListsAreReady = 0x8315FC68;  // 1 when the list of the matches is there
    constexpr uint32_t kListsHaveFailed = 0x8315FC69;  // 1 when it could not be fetched
    constexpr uint32_t kListRequest = 0x831602D8;  // the job that fetches it
    constexpr uint32_t kFilesAreReady = 0x8316A98C;  // 1 when the list of the game's own files is there
    constexpr uint32_t kFilesHaveFailed = 0x8316A98D;  // 1 when it could not be fetched
    constexpr uint32_t kFileRequest = 0x8316AFFC;  // the job that fetches it

    // A point that a level's makers have placed for scripts, by its name: which set, and which point of it (2 bytes each).
    // {.., +32 the place, 16 bytes, +48 its sector of the ground, ..}
    uint32_t ScriptPoint(uint32_t name)
    {
        const uint32_t sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
        return Load32(sets + (name >> 16) * 52 + 36) + (name & 0xFFFF) * 60;
    }

    // How far is a file that is fetched from the server? isReady, hasFailed: where two bytes say so; request: the job that fetches it.
    // 0 not begun, 1 on its way, 2 it is there, 3 it failed
    uint32_t StateOfFile(PPCContext& ctx, uint8_t* base, uint32_t isReady, uint32_t hasFailed, uint32_t request)
    {
        GuestFrame frame(ctx, base, 16);
        if (Load8(hasFailed) != 0)
            return 3;
        if (Load8(isReady) != 0)
            return 2;
        return Call(ctx, base, level_of_eight_to_five, Load32(request)) == 1 ? 1 : 0;
    }
}

// Chooses which voice a character gets. The tag of the character lists the voices that fit, either for each of its looks (variants) or for
// all. The voice is taken that is rarest among the characters now, measured by its weight; among equals chance decides.
//   In:  r3 character: the tag of the character, or -1
//        r4 unit: its body
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FEBD0, unit_choose_voice, {
    constexpr uint32_t kParent = 16, kVariants = 84, kVariantSize = 20, kVoices = 96, kVoiceSize = 24;  // in the character's tag
    constexpr uint32_t kDialogue = 12, kName = 16, kWeight = 20;                  // of a voice in the list
    // of the unit: which variant, and where its voice {tag, name, ..} is
    constexpr uint32_t kLook = 186, kSpeech = 1022;
    constexpr uint32_t kBody = 20, kKind = 4;                                     // of an actor
    constexpr uint32_t kMostVoices = 64;
    const uint32_t character = ctx.r3.u32, unit = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t search = frame.Address(0), counts = frame.Address(48), rarest = frame.Address(112);  // the last two: one byte for each voice
    // Gives the character's tag if it has this list, or else that of its parent, and so on; 0 if none of them has it
    const auto FindOwner = [&](uint32_t list) {
        for (uint32_t tag = character; tag != kNone; tag = Load32(TagData(tag) + kParent))
            if (int32_t(Load32(TagData(tag) + list)) > 0)
                return TagData(tag);
        return 0u;
    };
    // The voices for all looks: {how many, where they are}
    uint32_t voices = 0;
    if (const uint32_t owner = FindOwner(kVoices); owner != 0)
        if (const uint32_t list = Load32(owner + kVoices + 4); list != 0 && int32_t(Load32(list)) > 0)
            voices = list;
    // But if there are some for the look of this body, those count
    if (const uint32_t owner = FindOwner(kVariants); owner != 0)
    {
        const int32_t count = int32_t(Load32(owner + kVariants)), look = Byte(Data(ctx, unit) + kLook);
        for (int32_t i = 0; i < count; i = int16_t(i + 1))
            if (const uint32_t variant = Load32(owner + kVariants + 4) + uint32_t(i) * kVariantSize;
                Short(variant + 4) == look && int32_t(Load32(variant + 8)) > 0)
            {
                voices = variant + 8;
                break;
            }
    }
    if (voices == 0 || int32_t(Load32(voices)) <= 0)
        return character;
    const auto VoiceOf = [&](uint32_t body) { return Data(ctx, body) + SignedShort(Data(ctx, body) + kSpeech); };
    const auto Entry = [&](int32_t i) { return Load32(voices + 4) + uint32_t(i) * kVoiceSize; };
    const auto Take = [&](uint32_t entry) {
        const uint32_t dialogue = Load32(entry + kDialogue), name = Load32(entry + kName);
        if (dialogue == kNone)
            return;
        Store32(VoiceOf(unit), dialogue);
        Store32(VoiceOf(unit) + 4, name);
    };
    // Only one: there is nothing to choose
    if (Load32(voices) == 1)
    {
        Take(Entry(0));
        return character;
    }
    // How many characters of this kind have each voice now?
    const uint32_t general = Call(ctx, base, character_get_general_properties, character);
    const int32_t kind = general != 0 ? Short(general + 4) : -1;
    SetToZero(counts, kMostVoices);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        // The AI is switched on: begin to go through its characters
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store8(search + 16, 0);
        Store32(search + 4, TlsSlot(ctx, kActors));
    }
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, search))
    {
        const uint32_t body = Load32(actor + kBody);
        if (body == kNone || Short(actor + kKind) != kind || Load32(VoiceOf(body)) == kNone)
            continue;
        const uint32_t name = Load32(VoiceOf(body) + 4);
        for (int32_t i = 0; i < int32_t(Load32(voices)); i = int16_t(i + 1))
            if (Load32(Entry(i) + kName) == name)
            {
                Store8(counts + uint32_t(i), Load8(counts + uint32_t(i)) + 1);
                break;
            }
    }
    // A voice with a greater weight may be there more often. (The original converts the numbers on its stack)
    const int32_t howMany = int32_t(Load32(voices));
    for (int32_t i = 0; i < howMany; i = int16_t(i + 1))
    {
        const double weight = Real(Entry(i) + kWeight);
        if (!(weight > Real(kSmallestShare)))
            continue;
        const int32_t count = Byte(counts + uint32_t(i));
        const uint32_t weighed = ToWhole(Single(double(count) / weight));
        Store64(frame.Address(24), uint64_t(int64_t(count)));
        Store64(frame.Address(32), uint64_t(int64_t(int32_t(weighed))));
        Store8(counts + uint32_t(i), weighed);
    }
    // Find the smallest number, and all voices that have it
    int32_t smallest = 0x7FFF;
    uint32_t equals = 0;
    for (int32_t i = 0; i < howMany; i = int16_t(i + 1))
    {
        if (Load32(Entry(i) + kName) == 0 || Load32(Entry(i) + kDialogue) == kNone)
            continue;
        const int32_t count = Byte(counts + uint32_t(i));
        if (count > smallest)
            continue;
        if (count < smallest)
            equals = 0;
        smallest = count;
        Store8(rarest + equals++, uint32_t(i));
    }
    // Take one of them by chance
    if (equals != 0)
        Take(Entry(Byte(rarest + NextRandomBelow(TlsSlot(ctx, tls::kRandomState), int32_t(equals)))));
    return uint32_t(howMany);
})

// Prepares an actor that has just appeared or got a new task: it gives up a place outside of its squad's area, forgets whom it talked
// to, and will soon look at everything it knows.
//   In:  r3 actorHandle: the actor
//        r4 waits: (1 byte) 1 if it waits at first
//        r5 isHidden: (1 byte) 1 if it is invisible
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82504EE8, actor_begin_at_place, {
    const uint32_t actorHandle = ctx.r3.u32, waits = ctx.r4.u32, isHidden = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t actorData = Actor(ctx, actorHandle);
    const uint32_t position = Load32(actorData + 1488);
    // Its firing position must be one of the squad's
    if (position == Load32(kNoPosition))
        Store8(actorData + 822, 0);
    else
    {
        const uint32_t isInArea = Call(ctx, base, actor_squad_area_contains_firing_position, actorHandle, position, 0u);
        if (!True(isInArea))
        {
            Call(ctx, base, actor_take_firing_position, actorHandle, Load32(kNoPosition));
            Store8(actorData + 822, 0);
        }
    }
    // Somebody who fights already doesn't wait
    if (!True(waits) || Short(actorData + 770) <= 4)
        Store8(actorData + 832, waits);
    Call(ctx, base, actor_set_active_camouflage, actorHandle, isHidden);
    if (Load32(actorData + 1452) != kNone)
        Call(ctx, base, actor_set_conversation_target, actorHandle, kNone);
    const uint32_t since = Load32(actorData + 72);
    // What it did more than half a second ago is over
    if (since != kNone)
    {
        const double half = Real(kHalf);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(0), ToWhole(Single(ToReal(ticksPerSecond) * half + half)));
        if (int32_t(now - since) > int32_t(Load32(frame.Address(0))))
        {
            const uint32_t actorData2 = Actor(ctx, actorHandle);
            Store16(actorData2 + 1352, kNone);
            Store16(actorData2 + 1354, kNone);
            Store16(actorData2 + 1356, kNone);
        }
    }
    // Go through all that it knows, and set times at which it looks there
    uint32_t known = Load32(Actor(ctx, actorHandle) + 100);
    uint32_t handedOn = 0;
    while (true)
    {
        if (known == kNone)
        {
            handedOn = actorHandle;
            break;
        }
        const uint32_t nextKnown = Load32(TlsElement(ctx, kProps, known, 60) + 36);
        Call(ctx, base, actor_prop_set_next_look, actorHandle, known, 0u, 1u);
        known = nextKnown;
    }
    return Call(ctx, base, actor_choice_update, handedOn);
})

// How many characters have a shorter way to a task than somebody else? Counts the members of all squads that got this task and are nearer.
// Each distance is worked out only once and then kept, because that takes long.
//   In:  f1 limit: the distance of the other one
//        r3 objective: the objective to which the task belongs (2 bytes)
//        r4 task: the task (2 bytes)
//        r5 wanted
//        r7 squads: the squads that are planned: {the squad, its task (2 bytes each), ..}, 16 bytes each
//        r8 squadCount: how many (2 bytes)
//        r9 counts
//        r10 distances: the distances that are kept: 100 for each squad, one for each task
//        on the stack knownBits: one bit for each of them: it is known
//   Out: r3 = how many characters
// (name unconfirmed)
H3_REPLACE_INT(8250F900, task_count_nearer_members, {
    constexpr uint32_t kPlanSize = 16, kTasks = 100, kSquadSize = 176, kMembers = 20;
    const uint32_t knownBits = Load32(ctx.r1.u32 + 84);
    const double limit = ctx.f1.f64;
    const uint32_t counts = ctx.r9.u32, distances = ctx.r10.u32;
    const int32_t squadCount = ctx.r8.s16;
    const uint32_t wanted = ctx.r5.u32, squads = ctx.r7.u32;
    const int32_t task = ctx.r4.s16;
    const uint32_t objective = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    // Gives the distance of a squad to its task, and works it out only if it isn't known yet
    const auto Distance = [&](uint32_t squad, uint32_t itsTask) {
        const uint32_t which = (squad * kTasks + itsTask) & 0xFFFF, word = knownBits + (which >> 5) * 4, bit = ShiftBit(which & 31);
        if ((Load32(word) & bit) == 0)
        {
            Call(ctx, base, task_get_distance_to_squad, objective, itsTask, squad, wanted, counts, distances, knownBits);
            StoreFloat(distances + which * 4, ctx.f1.f64);
            Store32(word, Load32(word) | bit);
            return ctx.f1.f64;
        }
        return double(Real(distances + which * 4));
    };
    // Go through all squads of the plan
    uint32_t members = 0;
    for (int32_t i = 0; i < squadCount; i = int16_t(i + 1))
    {
        const uint32_t plan = squads + uint32_t(i) * kPlanSize, squad = Load16(plan);
        // Of a squad that is nearer all members count
        if (Short(plan + 2) == task && Distance(squad, Load16(plan + 2)) < limit)
            members = Signed16(members + Load16(TlsElement(ctx, tls::kSquads, Load16(plan), kSquadSize) + kMembers));
    }
    return members;
})

// How well would it fit if a unit said something now? Not so well while it is speaking, or if it will say something within a second.
//   In:  r3 the unit
//   Out: f1 = 0.5 then, otherwise 1
H3_REPLACE_DOUBLE(825233B0, unit_get_silence_part, {
    constexpr uint32_t kSpeech = 1022, kTeam = 376;                       // of the unit: where its voice is, and its team
    constexpr uint32_t kIsSpeaking = 14, kHowLong = 80;                   // of its voice
    constexpr uint32_t kFirstLine = 2000;                                 // of its side: the lines that wait
    constexpr uint32_t kWho = 4, kWhen = 20, kNext = 88, kLineSize = 92;  // of a line
    constexpr uint32_t kVoicesTag = 120;                                  // in the game's list of AI settings
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Without voices in this level it doesn't matter
    const uint32_t globals = Load32(kGameGlobalsTag);
    const double half = Real(kHalf), one = Real(kOne);
    if (globals == 0 || int32_t(Load32(globals + 200)) <= 0)
        return one;
    if (const uint32_t voices = Load32(Load32(globals + 204) + kVoicesTag); voices == kNone || TagData(voices) == 0)
        return one;
    const uint32_t data = Data(ctx, unit), voice = data + SignedShort(data + kSpeech);
    const uint32_t side = Call(ctx, base, vocalization_timers_get_for_team, Signed16(Load32(data + kTeam)));
    // Is it still speaking? (The original turns the times into real numbers and back)
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12), nowRounded = ToWhole(Single(ToReal(now) + half));
    if (Byte(voice + kIsSpeaking) > 0 && int32_t(SignedShort(voice + kHowLong) + now) > int32_t(nowRounded))
        return half;
    // The lines that wait are in the order of their times. Is one of the next second its own?
    const uint32_t second = Signed16(ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) + half)));
    for (uint32_t line = Load32(side + kFirstLine); line != kNone;)
    {
        const uint32_t lineData = TlsElement(ctx, tls::kSpokenLines, line, kLineSize);
        if (int32_t(Load32(lineData + kWhen)) > int32_t(second + nowRounded))
            return one;
        if (Load32(lineData + kWho) == unit)
            return half;
        line = Load32(lineData + kNext);
    }
    return one;
})

// Works out where a place in a formation is. In a line all stand one before the other. In a wedge there are two in each row, one to the left
// and one to the right, and each row stands farther back and farther to the side.
//   In:  r4 kind: which formation: 0 a line, 5 a wedge; the others have no places of their own (2 bytes)
//        r5 number: which place (2 bytes)
//        r6 center: where the formation is (x and y, as all of the following)
//        r7 forward: its direction
//        r8 side: the direction to its side
//        r9 placeAt: where to put the place
//   Out: r3 = 1
H3_REPLACE_INT(82535570, formation_get_place, {
    const uint32_t center = ctx.r6.u32, forward = ctx.r7.u32, side = ctx.r8.u32, placeAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kLine = 0, kWedge = 5;
    const int32_t number = ctx.r5.s16;
    const int32_t formation = ctx.r4.s16;
    // Puts the place so far along a direction from another place
    const auto Go = [&](uint32_t from, uint32_t direction, double distance) {
        const double x = Real(direction) * distance + Real(from), y = Real(direction + 4) * distance + Real(from + 4);
        StoreFloat(placeAt, Single(x));
        StoreFloat(placeAt + 4, Single(y));
    };
    if (formation == kLine)
        Go(center, forward, Single(Single(double(number)) * Real(kLineStep)));
    if (formation == kWedge)
    {
        // The first two places are in row 0 and 1. Odd numbers stand at one side, even ones at the other
        const double row = Single(double((number + 1) / 2)), whichSide = double(number % 2) - std::bit_cast<double>(Load64(kMiddle));
        Go(center, forward, Single(row * Real(kBackStep)));
        Go(placeAt, side, Single(whichSide * Single(row * Real(kSideStep))));
    }
    return 1;
})

// What an actor does each moment until a formation is complete: everybody walks to their place. The leader watches, and when all have
// arrived and look in the right direction, the formation begins to move.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 (byte) it leads, .., +48 the number of its place}
//        r5 joint: the formation: {.., +4 the members, 12 bytes each: {actor, state (2 bytes)}, the first one leads, .., +128 (byte) 1 = it
//                  is ready, .., +144 (byte) it moves, +146 which formation, +148 from which point of a script, +152 to which}
//   Out: r3 = 1 if the actor goes on with this
H3_REPLACE_INT(82535B88, behavior_formation_gather, {
    constexpr uint32_t kMembers = 4, kMemberSize = 12, kMostMembers = 10, kTakesPart = 3;                    // of the formation
    constexpr uint32_t kIsReady = 128, kMoves = 144, kFormation = 146, kBeginning = 148, kGoal = 152;
    constexpr uint32_t kLeads = 44, kNumber = 48;                                                             // of the state
    constexpr uint32_t kMayGo = 60, kHead = 856, kFeet = 920, kLooksTo = 940, kPosition = 1488, kArrival = 1828;  // of an actor
    constexpr uint32_t kPointPlace = 32, kPointSector = 48;
    constexpr uint32_t kWishSize = 104, kSearchSize = 5924;
    const uint32_t joint = ctx.r5.u32, state = ctx.r4.u32, actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6384);
    const uint32_t forward = frame.Address(8), place = frame.Address(16), center = frame.Address(32), side = frame.Address(48);
    const uint32_t from = frame.Address(64), wish = frame.Address(80), hit = frame.Address(192);
    const uint32_t leader = Load32(joint + kMembers), actor = Actor(ctx, actorHandle);
    if (leader == kNone)
        return 0;
    if (Load8(joint + kIsReady) != 1)
        return 1;
    // Sends the actor to a place on the ground
    const auto GoTo = [&](uint32_t where, uint32_t sector) {
        Call(ctx, base, memory_fill, wish + 56, 0u, 48u);
        SetToZero(wish, kWishSize);
        Call(ctx, base, path_point_record_initialize, wish, where, sector);
        return Call(ctx, base, actor_set_destination, actorHandle, wish, 0u);
    };
    if (Load8(joint + kMoves) != 0)
    {
        // The formation moves. The leader walks to the point that a script names; the others follow by themselves
        if (Load8(state + kLeads) == 0 || Load8(actor + kMayGo) == 0)
            return 1;
        if (const uint32_t goal = Load32(joint + kGoal); True(Call(ctx, base, cs_point_reference_valid, goal)))
            return True(GoTo(ScriptPoint(goal) + kPointPlace, ScriptPoint(goal) + kPointSector)) ? 1 : 0;
        // Without such a point the leader looks for a place to fight, up to 50 away. The place from before doesn't count
        if (const uint32_t old = Load32(actor + kPosition); old != Load32(kNoPosition) && Load16(actor + kArrival) == 2)
            Call(ctx, base, actor_recent_value_add, actorHandle, old, 0u);
        const uint32_t foundAt = frame.Address(0), memoryAt = frame.Address(8), scoreAt = frame.Address(16), search = frame.Address(288);
        Call(ctx, base, memory_fill, search, 0u, kSearchSize);
        Store16(search, 4);
        Store8(search + 21, 1);
        StoreFloat(search + 28, Real(kSearchRadius));
        Store8(search + 96, 1);
        const uint32_t memory = Call(ctx, base, shared_buffer_take);
        Store32(memoryAt, memory);
        uint32_t position = Call(ctx, base, actor_choose_position, actorHandle, search, 0u, scoreAt, memory, foundAt);
        // Take it, with the way that was found
        if (position != Load32(kNoPosition))
            position = Call(ctx, base, actor_set_firing_position, actorHandle, position, 0u, Load32(scoreAt), Load8(foundAt) != 0 ? memory : 0u, 1u);
        const bool hasPosition = position != Load32(kNoPosition);
        Call(ctx, base, shared_buffer_release, memoryAt);
        return hasPosition ? 1 : 0;
    }
    // It has not begun. Where is it, and in which direction will it go?
    const uint32_t beginning = Load32(joint + kBeginning), goal = Load32(joint + kGoal);
    const bool hasPoints = beginning != kNone && True(Call(ctx, base, cs_point_reference_valid, beginning))
        && True(Call(ctx, base, cs_point_reference_valid, goal));
    if (hasPoints)
    {
        // From one point of a script to the other one
        const uint32_t point = ScriptPoint(beginning);
        Call(ctx, base, marker_points_vector, point + kPointPlace, ScriptPoint(goal) + kPointPlace, center);
        StoreFloat(forward, Real(center));
        StoreFloat(forward + 4, Real(center + 4));
        Copy(from, point + kPointPlace, 16);
        Store32(place, Load32(point + kPointSector));
    }
    else
    {
        // Without points: where the leader stands, and where it looks
        Call(ctx, base, actor_update_own_location, leader);
        const uint32_t data = Actor(ctx, leader);
        StoreFloat(forward, Real(data + kLooksTo));
        StoreFloat(forward + 4, Real(data + kLooksTo + 4));
        Copy(from, data + kFeet, 16);
        Store32(place, kNone);
    }
    // The direction gets a length of 1. If it had none, any direction will do
    Call(ctx, base, vector2d_normalize, forward);
    if (ctx.f1.f64 == Real(kZero))
        Store64(forward, Load64(kForward));
    Call(ctx, base, ai_point_get_world_position, from, center);
    const double x = Real(forward), y = Real(forward + 4);
    StoreFloat(side, -y);
    StoreFloat(side + 4, x);
    // Is somebody at a place, and do they look in the direction of the formation?
    const auto Stands = [&](uint32_t who, uint32_t where) {
        const double awayX = Single(Real(who + kHead) - Real(where)), awayY = Single(Real(who + kHead + 4) - Real(where + 4));
        if (Single(awayY * awayY + Single(awayX * awayX)) > Real(kNearEnough))
            return false;
        const double same = Single(Real(who + kLooksTo + 4) * y + Single(Real(who + kLooksTo) * x));
        return !(std::bit_cast<double>(Load64(kFacingBase)) - same > std::bit_cast<double>(Load64(kFacingLimit)));
    };
    if (Load8(state + kLeads) != 0)
    {
        // The leader: first to the beginning
        bool isComplete = !hasPoints || Stands(Actor(ctx, leader), center);
        const bool cantGo = !isComplete && Load8(actor + kMayGo) != 0 && !True(GoTo(from, place));
        // Then wait until everybody else has a place and stands there
        for (uint32_t i = 0; i < kMostMembers && isComplete; ++i)
        {
            const uint32_t member = joint + kMembers + i * kMemberSize, who = Load32(member);
            if (Load16(member + 4) != kTakesPart || who == actorHandle)
                continue;
            const uint32_t theirState = Call(ctx, base, joint_get_member_behavior, joint, i), number = theirState != 0
                ? Load16(theirState + kNumber) : kNone;
            if (int16_t(number) == -1)
                isComplete = false;
            else if (True(Call(ctx, base, formation_get_place, actorHandle, Load16(joint + kFormation), number, center, forward, side, place)))
                isComplete = Stands(Actor(ctx, who), place);
        }
        // All are there: the formation begins to move
        Store8(joint + kMoves, isComplete ? 1 : 0);
        return cantGo ? 0 : 1;
    }
    // The others: choose a place, or take the one from before
    if (Load8(actor + kMayGo) == 0)
        return 1;
    const uint32_t number = Load16(state + kNumber);
    const bool hasPlace = number == 0xFFFF
        ? int16_t(Call(ctx, base, formation_choose_place, actorHandle, state, joint, center, forward, side, place)) != -1
        : True(Call(ctx, base, formation_get_place, actorHandle, Load16(joint + kFormation), number, center, forward, side, place));
    if (!hasPlace)
        return 0;
    // Find the ground there, from the height of the actor's head, and walk to it
    StoreFloat(place + 8, Real(actor + kHead + 8));
    Store16(hit + 32, kNone);
    ctx.f1.f64 = Real(kHalf);
    Store32(place, Call(ctx, base, ground_find_along, place, kUp, from, hit));
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, place)))
        return 0;
    return GoTo(from, place);
})

// For an actor that sits in a vehicle with players: if one of them is badly hurt, the actor wants to bring the vehicle into cover. In the
// campaign only the players' friends do this.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state, which gets the reason: {.., +12, +13 (1 byte each), .., +16 (2 bytes)}
//   Out: r3 = the behavior "self preservation", or -1
// (name unconfirmed)
H3_REPLACE_INT(8253C8B0, impulse_player_endagered_cover, {
    constexpr uint32_t kPlayerTeam = 1, kTeamCount = 16, kFriends = 356;                // the table of friends: one bit for each pair of teams
    constexpr uint32_t kTeam = 32, kVehicle = 904;                                      // of the actor
    constexpr uint32_t kPlayer = 380, kBodyTeam = 376, kHealth = 252;                   // of a passenger
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, actorHandle), search = frame.Address(0);  // {.., +16 the passenger}
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        // The campaign: is it one of the players' own team, or of a team that is allied with them?
        const uint32_t team = SignedShort(actor + kTeam), bit = team * kTeamCount + kPlayerTeam;
        if (team != kPlayerTeam && (team >= kTeamCount
            || (Load32(TlsSlot(ctx, kTeamsOfPlayers) + kFriends + (bit >> 5) * 4) & ShiftBit(bit & 31)) == 0))
            return kNone;
    }
    // Go through everybody in the vehicle. Is there a player who is no enemy, and has less than a quarter of the health?
    Call(ctx, base, vehicle_passenger_iterator_new, search, Load32(actor + kVehicle));
    while (True(Call(ctx, base, object_passenger_iterator_next, search)))
    {
        const uint32_t passenger = Data(ctx, Load32(search + 16));
        if (Load32(passenger + kPlayer) == kNone)
            continue;
        if (True(Call(ctx, base, teams_are_enemies, SignedShort(actor + kTeam), Load32(passenger + kBodyTeam))))
            continue;
        if (!(Real(passenger + kHealth) < Real(kLowHealth)))
            continue;
        // Yes. The numbers for the reason; what they mean isn't known
        Store8(state + 12, 4);
        Store8(state + 13, 8);
        Store16(state + 16, 114);
        return behaviors::kSelfPreservation;
    }
    return kNone;
})

// Finds the starting places of a squad at which nobody can appear now: those for another difficulty, and those in a vehicle that isn't there,
// is destroyed or is taken.
//   In:  r3 the squad
//        r4 group: which of its cells (groups of places) (2 bytes)
//        r5 closedBits: one bit for each place, which becomes 1
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8254AE80, squad_find_closed_places, {
    constexpr uint32_t kSquads = 912, kSquadSize = 64, kCells = 52, kCellSize = 96, kPlaces = 84, kPlaceSize = 136;   // in the level
    constexpr uint32_t kVehicle = 68, kDevice = 72, kDevices = 212, kDeviceSize = 116, kDeviceName = 56, kUser = 364;
    constexpr uint32_t kNoneShort = 0xFFFF;
    const uint32_t squad = ctx.r3.u32, group = ctx.r4.u32, closedBits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t level = Load32(kScenario);
    const uint32_t cell = Load32(Load32(level + kSquads) + (squad & 0xFFFF) * kSquadSize + kCells) + Signed16(group) * kCellSize;
    uint32_t last = squad;
    const auto IsClosed = [&](uint32_t place) {
        // Is it for this difficulty? One bit for each; 0 = for all
        if (const int32_t difficulties = Short(place); difficulties > 0)
        {
            last = Call(ctx, base, game_get_difficulty);
            if ((ShiftBit(Signed16(last)) & uint32_t(difficulties)) == 0)
                return true;
        }
        const uint32_t vehicle = Load16(place + kVehicle);
        last = vehicle;
        if (vehicle != kNoneShort)
        {
            // It is in a vehicle: is that there, and free?
            last = Call(ctx, base, scenario_vehicle_get_object, vehicle);
            if (last == kNone)
                return true;
            last = Call(ctx, base, vehicle_is_ready_for_ai, last);
            return !True(last);
        }
        // Or at a device of the level: is that there, and does nobody use it?
        const int32_t device = Short(place + kDevice);
        if (device == -1)
            return false;
        if (device < 0 || device >= int32_t(Load32(level + kDevices)))
            return true;
        last = Call(ctx, base, object_find_by_placement, Load32(level + kDevices + 4) + uint32_t(device) * kDeviceSize + kDeviceName);
        return last == kNone || Load32(Data(ctx, last) + kUser) != kNone;
    };
    for (int32_t i = 0; i < int32_t(Load32(cell + kPlaces)); i = int16_t(i + 1))
        if (IsClosed(Load32(cell + kPlaces + 4) + uint32_t(i) * kPlaceSize))
        {
            const uint32_t word = closedBits + uint32_t(i >> 5) * 4;
            Store32(word, Load32(word) | ShiftBit(uint32_t(i) & 31));
        }
    return last;
})

// Something frightens a flock, such as birds: all that sit somewhere will fly up, each after a random time of up to a second.
//   In:  r3 the flock
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8255E1B8, flock_unperch, {
    const uint32_t flock = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFlockSize = 76, kFirst = 8;
    constexpr uint32_t kMovedBy = 368, kByFlock = 1, kAnimalPart = 374;  // of a creature: who moves it, and where the data for animals is
    constexpr uint32_t kNext = 4, kSits = 11, kFliesUpIn = 18;           // in that data
    uint32_t last = flock;
    for (uint32_t creature = Load32(TlsElement(ctx, tls::kFlocks, flock, kFlockSize) + kFirst); creature != kNone;)
    {
        const uint32_t data = Data(ctx, creature), part = data + SignedShort(data + kAnimalPart);
        if (Load32(data + kMovedBy) != kByFlock)
            break;
        creature = Load32(part + kNext);
        // It flies, or knows already when it will
        if (Load8(part + kSits) == 0 || Load16(part + kFliesUpIn) != 0)
            continue;
        last = TlsSlot(ctx, kGameTime);
        const double second = ToReal(SignedShort(last + 4));
        Store16(part + kFliesUpIn, ToWhole(Single(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) * second + Real(kHalf))));
    }
    return last;
})

// Begins the order to go to a point that a script names. How near the actor must come is different each time, so that not all stand on one
// spot.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +4 how near is near enough at most, .., +36 the point: which set, which point of it, or -1 for the
//                  nearest one (2 bytes each)}
//        r6 orderState: its state: {.., +6 bits (2 bytes), +8 the point (16 bytes), +24 how near}
//   Out: r3 = 1 if there is such a point
H3_REPLACE_INT(82567718, order_go_to_point_begin, {
    constexpr uint32_t kPointSets = 1064, kSetSize = 52, kCount = 32, kPoints = 36, kPointSize = 60, kPlace = 32;  // in the level
    constexpr uint32_t kHasPoint = 1 << 9;
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32, orderState = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    if (!True(Call(ctx, base, scenario_group_reference_is_valid, Load32(order + 36))))
        return 0;
    const uint32_t name = Load32(order + 36), set = Load32(Load32(Load32(kScenario) + kPointSets) + 4) + (name >> 16) * kSetSize;
    int32_t which = int16_t(name);
    if (which == -1)
    {
        // Only the set is named: find the point that is nearest to the actor
        const uint32_t here = frame.Address(0);
        double least = Real(kLargest);
        Call(ctx, base, object_get_origin, unit, here);
        const uint32_t count = Load32(set + kCount), points = Load32(set + kPoints);
        for (int32_t i = 0; i < int32_t(count); i = int16_t(i + 1))
        {
            Call(ctx, base, ai_point_distance_squared_to_position, points + uint32_t(i) * kPointSize + kPlace, here);
            if (ctx.f1.f64 < least)
            {
                least = ctx.f1.f64;
                which = i;
            }
        }
    }
    if (which == -1)
        return 0;
    // Note the point ..
    Store16(orderState + 6, Load16(orderState + 6) | kHasPoint);
    Copy(orderState + 8, Load32(set + kPoints) + uint32_t(which) * kPointSize + kPlace, 16);
    // .. and how near: something between 0.3 and what the order says. (The random number also stays on the stack)
    const double least = Real(kSmallestRadius), range = Single(Real(order + 4) - least);
    const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
    Store64(frame.Address(0), random);
    StoreFloat(orderState + 24, Single(Single(Single(double(random)) * Real(kRandomPart)) * range + least));
    return 1;
})

// How far is the fetching of the lists of matches from the server?
//   In:  nothing
//   Out: r3 = 0 not begun, 1 on its way, 2 the lists are there, 3 it failed
H3_REPLACE_INT(8257AE00, match_lists_get_state, {
    GuestFrame frame(ctx, base, 16);
    return StateOfFile(ctx, base, kListsAreReady, kListsHaveFailed, kListRequest);
})

// How far is the fetching of the files with the rules and maps for matchmaking?
//   In:  nothing
//   Out: r3 = 0 not begun, 1 on its way, 2 they are there, 3 it failed
H3_REPLACE_INT(8257AE80, match_files_get_state, {
    GuestFrame frame(ctx, base, 16);
    return StateOfFile(ctx, base, kFilesAreReady, kFilesHaveFailed, kFileRequest);
})

// Gives a piece of memory back to where it came from, and counts it.
//   In:  r3 memory: {where the memory comes from, how many pieces are in use}
//        r4 the piece, or 0
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8257EB80, counted_memory_free, {
    const uint32_t memory = ctx.r3.u32;
    const uint64_t piece = ctx.r4.u64;
    GuestFrame frame(ctx, base, 32);
    // The first function of a source of memory gives a piece back
    const uint32_t last = CallMethod(ctx, base, Load32(memory), 0, h3::native::Whole{piece}, kNone);
    if (uint32_t(piece) != 0)
        Store32(memory + 4, Load32(memory + 4) - 1);
    return last;
})
