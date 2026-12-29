// Six functions that don't belong together: a script that waits until something is true, which rooms of the level can be seen through open
// doors, one step of all animations of an object, moving an object out of a wall, making scenery, and playing a script's own animation on
// a character.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820B0858, definition_bit_pairs_fill);
H3_GAME_FUNCTION(820C15D0, object_action_is_special);
H3_GAME_FUNCTION(820D59D8, cluster_bits_copy_from_level);
H3_GAME_FUNCTION(820D5A40, bit_word_iterator_next);
H3_GAME_FUNCTION(820D5B10, bit_vector_4096_or);
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820D6F50, mixing_board_update);  // hud_part_animate
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);  // object_set_function_slot
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820ECF88, motor_slot_end);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82122138, biped_start_constant_overlay);  // biped_update_posture_animation
H3_GAME_FUNCTION(82122A88, motor_slot_key_moment);
H3_GAME_FUNCTION(821BBE88, object_put_into_physics);
H3_GAME_FUNCTION(821BBF08, object_take_out_of_physics);  // biped_check_leap_end
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(82255318, shape_test_way);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(8228EE88, animation_start_custom);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FC740, animation_graph_find_keyed_entry);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(823610A0, scenery_animation_idle);
H3_GAME_FUNCTION(82361850, biped_reset_motor);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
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

    constexpr uint32_t kUnitTypes = 0x1003;     // the kinds of objects that can be controlled, one bit each
    constexpr uint32_t kAnimations = 336, kMotor = 354;  // in an object: where these parts of it begin

    // The object's entry in the list of all objects {.., +2 bits, +3 type, .., +12 address of its data}
    uint32_t Entry(const PPCContext& ctx, uint32_t object) { return ObjectEntry(ctx, object); }
    bool IsUnit(const PPCContext& ctx, uint32_t object) { return (ShiftBit(Load8(Entry(ctx, object) + 3)) & kUnitTypes) != 0; }
}

// The script command sleep_until: lets a script's thread wait until something is true. That is looked up again every so many ticks.
//   In:  r4 the thread {.., +8 when it goes on, .., +16 where its stack ends}; r5 1 in the first call
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D4648, script_sleep_until_evaluate, {
    constexpr uint32_t kThreadSize = 1316, kNodeSize = 24;
    constexpr uint32_t kThirtieth = 0x8202AED4;  // 0.033333335: scripts count in thirtieths of a second
    constexpr uint32_t kUsualPeriod = 30;
    constexpr uint32_t kTrue = 0x01000000;         // a script's value: the first of its four bytes counts
    const uint32_t thread = ctx.r4.u32, isFirstCall = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize);
    // Its values stay on the script's stack from call to call: is it true, how often to look, the most it waits, since when, how far this
    // is
    const uint32_t periodPlace = frame.Address(0), mostPlace = frame.Address(4), isTruePlace = frame.Address(8);
    const uint32_t isTrueAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, isTruePlace);
    const uint32_t periodAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, periodPlace);
    const uint32_t mostAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, mostPlace);
    const uint32_t startAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, 0u);
    const uint32_t phaseAt = Call(ctx, base, script_thread_stack_allocate, thread, 2u, 1u, 0u);
    if (isTrueAt == 0 || periodAt == 0 || mostAt == 0 || startAt == 0 || phaseAt == 0)
        return phaseAt;  // no room

    // The parts of a script {.., +8 the next one, .., +16 the first one inside}
    const uint32_t nodes = Load32(Load32(kScriptNodes) + 68);
    const auto Node = [&](uint32_t which) { return nodes + (which & 0xFFFF) * kNodeSize; };
    const auto Condition = [&] {
        const uint32_t command = Load32(data + uint32_t(Short(data + 16)) + 36);
        return Load32(Node(Load32(Node(command) + 16)) + 8);  // after the command's name
    };
    // Works out one of the values. It goes to its place on the stack, now or later
    const auto Evaluate = [&](uint32_t node, uint32_t place) {
        return Call(ctx, base, script_thread_evaluate, thread, node, 1u << 16 | Load16(place), 0u);
    };
    const uint32_t period = Load32(Node(Condition()) + 8);
    if (True(isFirstCall))
    {
        Store8(isTrueAt, 0);
        Store32(startAt, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store16(phaseAt, 0);
        Store16(periodAt, kUsualPeriod);
        Store32(mostAt, kNone);
        if (period != kNone)
            return Evaluate(period, periodPlace);
    }
    if (Load16(phaseAt) == 0)
    {
        Store16(phaseAt, 1);
        if (period != kNone)
            if (const uint32_t most = Load32(Node(period) + 8); most != kNone)
                return Evaluate(most, mostPlace);
    }
    if (Load16(phaseAt) != 1)
        return phaseAt;

    const uint32_t time = TlsSlot(ctx, kGameTime);
    // Turns thirtieths of a second into ticks
    const auto ToTicks = [&](int32_t thirtieths) {
        const double seconds = Single(Single(double(thirtieths)) * Real(kThirtieth));
        return objects::TruncateToInt32(Single(Single(double(Short(time + 4))) * seconds + Real(kHalf)));
    };
    int32_t most = -1;
    if (Load32(mostAt) != kNone)
        most = ToTicks(int32_t(Load32(mostAt)));
    if (Load8(isTrueAt) != 0)
        return Call(ctx, base, hs_thread_return, thread, kTrue);
    if (most != -1 && int32_t(Load32(time + 12)) >= int32_t(Load32(startAt) + uint32_t(most)))
        return Call(ctx, base, hs_thread_return, thread, 0u);  // it has waited long enough
    const uint32_t result = Evaluate(Condition(), isTruePlace);
    // When to look again: at least one tick later, and not after the end
    int32_t ticks = ToTicks(Short(periodAt));
    if (ticks < 1)
        ticks = 1;
    const uint32_t next = Load32(time + 12) + uint32_t(ticks);
    Store32(data + 8, next);
    if (most != -1)
        if (const uint32_t end = Load32(startAt) + uint32_t(most); int32_t(end) <= int32_t(next))
            Store32(data + 8, end);
    return result;
})

// Finds out which rooms (clusters) of the level can be seen from one of them. What can be seen when all doors are open was worked out when
// the level was made. If the room has doors, this begins with what is seen through none of them, and adds what is behind the open ones,
// until nothing changes.
//   In:  r3 the room {which BSP, s8; which room, u8}; r4 where to put it: 16 times 256 bits, for each room of each BSP one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D55C8, cluster_get_visible_through_doors, {
    constexpr uint32_t kSetSize = 512, kDoorsSize = 1024, kRoomSize = 220, kBspSize = 108, kDoorSize = 40;
    constexpr uint32_t kHasDoors = 2, kIsDoor = 4;
    const uint32_t room = ctx.r3.u32, seen = ctx.r4.u32;
    GuestFrame frame(ctx, base, 3504);
    const uint32_t bit = frame.Address(4), cursor = frame.Address(8), rows = frame.Address(32), otherRows = frame.Address(160),
                   behind = frame.Address(288), found = frame.Address(800), most = frame.Address(1312), behindOther = frame.Address(1824),
                   doorsDone = frame.Address(2336);
    Call(ctx, base, memory_fill, seen, 0u, kSetSize);
    const int32_t bsp = int8_t(room >> 8);
    // No room, nothing is seen
    if (bsp == -1)
        return ctx.r3.u32;
    const uint32_t part = Load32(kZoneSet), visibility = Load32(kScenarioTagNumber);
    // Fetches one row of these data. set: 0 what can be seen through all doors, 1 without any
    const auto GetRows = [&](uint32_t from, uint32_t set, uint32_t to) { Call(ctx, base, definition_bit_pairs_fill, visibility, to, part,
        from, set); };
    const auto Unpack = [&](uint32_t to, uint32_t from) { Call(ctx, base, cluster_bits_copy_from_level, to, from); };
    const auto CopySet = [&](uint32_t to, uint32_t from) { Call(ctx, base, memory_copy, to, from, kSetSize); };
    const auto Join = [&](uint32_t one, uint32_t other, uint32_t to) { Call(ctx, base, bit_vector_4096_or, one, other, to); };
    GetRows(room, 0, rows);
    Unpack(most, rows);
    const uint32_t scenario = Load32(kScenario);
    const auto Bsp = [&](int32_t which) { return TagData(Load32(Load32(scenario + 24) + uint32_t(which) * kBspSize + 12)); };
    if ((Load16(Load32(Bsp(bsp) + 184) + (room & 0xFF) * kRoomSize + 46) & kHasDoors) == 0)
    {
        CopySet(seen, most);
        return ctx.r3.u32;
    }
    GetRows(room, 1, rows);
    Unpack(seen, rows);
    CopySet(found, seen);
    Call(ctx, base, memory_fill, doorsDone, 0u, kDoorsSize);

    // The next BSP that is loaded, from this one on, or -1
    const uint32_t active = Load32(kActiveParts);
    const auto NextBsp = [&](int32_t first) {
        const uint32_t rest = first < 32 ? active & ~((1u << first) - 1) : 0;
        return rest != 0 ? std::countr_zero(rest) : -1;
    };
    for (bool isChanged = true; isChanged;)
    {
        isChanged = false;
        for (int32_t i = NextBsp(0); i != -1; i = NextBsp(i + 1))
        {
            // Goes over all rooms of this BSP that are seen already {how many words, which word, what is left of it, address}
            const uint32_t words = seen + uint32_t(i) * 32;
            Store16(cursor + 2, 0);
            Store32(cursor + 8, words);
            Store32(cursor + 4, Load32(words));
            const uint32_t definition = Bsp(i);
            Store16(cursor, uint32_t(int32_t(Load32(definition + 180) + 31) >> 5));
            while (True(Call(ctx, base, bit_word_iterator_next, cursor, bit)))
            {
                const uint32_t seenRoom = Load32(definition + 184) + Load32(bit) * kRoomSize;
                const int32_t count = int32_t(Load32(seenRoom + 60));
                const uint32_t list = count > 0 ? Load32(seenRoom + 64) : 0;
                for (int32_t k = 0; k < count; ++k)
                {
                    // Each passage from this room to another one only once
                    const int32_t passage = Short(list + uint32_t(k) * 2);
                    const uint32_t mask = 1u << (passage & 31);
                    const uint32_t doneAt = doorsDone + (uint32_t(i) * 16 + uint32_t(passage >> 5)) * 4;
                    if ((Load32(doneAt) & mask) != 0)
                        continue;
                    const uint32_t data = Load32(definition + 112) + uint32_t(passage) * kDoorSize;  // {the rooms on both sides, .., +24 bits}
                    const auto IsOpen = [&] {
                        // The original packs both numbers into 16 bits first: 6 for the BSP and 10 for the passage, both with a sign
                        const int32_t packed = int16_t(uint32_t(i) << 10 | (uint32_t(passage) & 0x3FF));
                        const int32_t which = int32_t(uint32_t(packed) << 22) >> 22, inBsp = packed >> 10;
                        const uint32_t word = TlsSlot(ctx, tls::kActivePortals) + uint32_t(inBsp * 16 + (which >> 5)) * 4;
                        return (Load32(word) & 1u << (which & 31)) != 0;
                    };
                    if ((Load32(data + 24) & kIsDoor) != 0 && IsOpen())
                    {
                        // Adds what both rooms at this door can see, but only what can be seen from the first room at best
                        const uint32_t one = uint32_t(i & 0xFF) << 8 | (Load16(data) & 0xFF),
                                       two = uint32_t(i & 0xFF) << 8 | (Load16(data + 2) & 0xFF);
                        GetRows(one, 1, rows);
                        GetRows(two, 1, otherRows);
                        Unpack(behind, rows);
                        Unpack(behindOther, otherRows);
                        Join(behind, behindOther, behind);
                        for (uint32_t at = 0; at < kSetSize; at += 4)
                            Store32(behind + at, Load32(behind + at) & Load32(most + at));
                        Join(behind, found, found);
                    }
                    Store32(doneAt, Load32(doneAt) | mask);
                }
            }
        }
        for (uint32_t at = 0; at < kSetSize && !isChanged; ++at)
            isChanged = Load8(found + at) != Load8(seen + at);
        if (isChanged)
            CopySet(seen, found);
    }
    return ctx.r3.u32;
})

// Moves all animations of an object on by one tick, and does what follows when one has reached a certain picture or its end.
//   In:  r3 object {.., +308 +310 +312 its joints, .., +336 its animations, .., +354 its motor: what it does, four slots of 28 bytes}
//   Out: r3 (bool) something changed that others should know
// (name unconfirmed)
H3_REPLACE_INT(820D65F0, object_update_animations, {
    constexpr uint32_t kCallback = 0x820EBB20;       // a function of the game that is called when an animation gives a sign
    constexpr uint32_t kIsStopped = 1;               // bit at +128 of the animations
    constexpr uint32_t kNeedsNew = 2;                // bit at +50 of a channel: its animation is over
    constexpr uint32_t kSlotSize = 28;
    constexpr uint32_t kAnimationTime = 0x8202AEE0, kExtraAnimationTime = 0x82058684;  // how long the change to the next one takes, in seconds
    constexpr uint32_t kBoardSize = 300, kChannelPlace = 0x8273DDF8;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), animations = data + uint32_t(Short(data + kAnimations));
    GuestFrame frame(ctx, base, 96);
    uint32_t isChanged = 0;
    const auto IsStopped = [&] { return (Load16(animations + 128) & kIsStopped) != 0; };
    if (Load32(animations + 124) != kNone && !IsStopped())
    {
        const uint32_t joints = data + uint32_t(Short(data + 308)), turns = data + uint32_t(Short(data + 312));
        const uint32_t count = uint32_t(int32_t(Short(data + 310))) >> 5;  // 32 bytes for each joint
        const uint32_t steps = Call(ctx, base, animations_step, animations, kCallback, object, count, joints, turns);
        const uint32_t board = Call(ctx, base, mixing_board_update, animations, kCallback, object);
        isChanged = (steps & 0xFF) | (board & 0xFF);
    }

    const auto Motor = [&](uint32_t which) {
        const uint32_t now = Data(ctx, object);
        return now + uint32_t(Short(now + kMotor)) + which * kSlotSize;
    };
    // A channel plays one animation {which, +4 its number, .., +10 how far, .., +17 in use, .., +44 signs that were passed, +50 bits}
    const auto IsPlaying = [](uint32_t channel) {
        return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000;
    };
    // A motor's slot {task, or none, .., +8 state, or none, .., +26 in use}
    const auto IsBusy = [](uint32_t slot) {
        return slot != 0 && Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0;
    };
    const auto TellSigns = [&](uint32_t slot, uint32_t channel) {
        if (const uint32_t signs = IsBusy(slot) ? Load16(channel + 44) : 0; signs != 0)
            Call(ctx, base, motor_slot_key_moment, object, slot, signs);
    };
    const auto TellEnd = [&](uint32_t slot, uint32_t channel) {
        if (IsBusy(slot))
            Call(ctx, base, motor_slot_end, object, slot, channel);
    };
    const auto NeedsNew = [](uint32_t channel) { return (Load8(channel + 50) & kNeedsNew) != 0; };
    const auto NoteWhenHolding = [&](uint32_t channel) {
        if (True(Call(ctx, base, animation_state_holds, channel)))
            isChanged = 1;
    };

    // Slot 0, the whole body
    {
        const uint32_t slot = Motor(0), channel = Call(ctx, base, object_get_animation_channel, object, 0u);
        if (IsPlaying(channel))
        {
            TellSigns(slot, channel);
            if (NeedsNew(channel))
                TellEnd(slot, channel);
            NoteWhenHolding(channel);
        }
    }
    // Slot 1: when that is over, the channel is emptied, and the animation that is always there comes back
    if (!IsStopped())
    {
        const uint32_t slot = Motor(1), channel = Call(ctx, base, object_get_animation_channel, object, 1u);
        if (channel != 0 && IsPlaying(channel))
        {
            if (NeedsNew(channel))
            {
                TellEnd(slot, channel);
                Call(ctx, base, animation_state_initialize, channel);
                if (IsUnit(ctx, object))
                {
                    constexpr uint32_t kHasConstantOverlay = 0x200;
                    const uint32_t flags = data + uint32_t(Short(data + 1018));
                    Store16(flags, Load16(flags) & ~kHasConstantOverlay);
                    Call(ctx, base, biped_start_constant_overlay, object);
                }
            }
            if (IsPlaying(channel))
                NoteWhenHolding(channel);
        }
    }
    // Slots 2 and 3: when nobody has started another animation, the channel is emptied, and the body changes smoothly to what is below it
    const auto UpdateUpper = [&](uint32_t which, uint32_t channel, uint32_t slot, uint32_t timeForChange) {
        if (channel == 0 || !IsPlaying(channel))
            return;
        const uint32_t numberBefore = Load32(channel + 4);
        TellSigns(slot, channel);
        if (NeedsNew(channel))
        {
            TellEnd(slot, channel);
            if (Load32(channel + 4) == numberBefore && !True(Call(ctx, base, object_action_is_special, object, which)))
            {
                constexpr uint32_t kVehicle = 1;
                Call(ctx, base, animation_state_initialize, channel);
                if (Load8(data + 154) != kVehicle)
                {
                    ctx.f1.f64 = Real(timeForChange);
                    Call(ctx, base, object_update_node_functions, object);
                }
            }
        }
        if (IsPlaying(channel))
            NoteWhenHolding(channel);
    };
    if (!IsStopped())
    {
        const uint32_t slot = Motor(2);
        UpdateUpper(2, Call(ctx, base, object_get_animation_channel, object, 2u), slot, kAnimationTime);
    }
    if (IsStopped())
        return isChanged;
    // Slot 3 is only there for objects whose mixing board has more than one row for such animations
    const uint32_t board = Load32(Load32(kObjectTypes + Load8(Entry(ctx, object) + 3) * 4) + 20);
    const int32_t rows = board != kNone ? int16_t(Load32(kMixingBoards + 32 + board * kBoardSize)) : 0;
    if (rows <= 1)
        return isChanged;
    // The functions that were called can have moved the object's data, so its place is asked for again
    const uint32_t now = Data(ctx, object), nowAnimations = now + uint32_t(Short(now + kAnimations));
    const uint32_t ownBoard = Load32(nowAnimations + 116), entry = ownBoard <= 2 ? kMixingBoards + ownBoard * kBoardSize : 0;
    const uint32_t channel = nowAnimations + Load32(entry + 28) + Load32(kChannelPlace) + 176;
    UpdateUpper(3, channel, Motor(3), kExtraAnimationTime);
    return isChanged;
})

// Moves an object to a place where it isn't inside of something else: from a place inside toward the wanted one, as far as it can go.
//   In:  r3 object; r4 the one that puts it there, or none; r5 the place where to begin, or 0; r6 the wanted place, or 0 for where it is;
//        r7 where to put the place, or 0; r10 (byte) passed on; f1 and f2 passed on: f2 grows with each try
//   Out: r3 = 1 when it was moved
// (name unconfirmed)
H3_REPLACE_INT(820D9970, object_place_outside_of_walls, {
    constexpr uint32_t kBodySize = 144;
    constexpr uint32_t kTwo = 0x820242D8;
    constexpr int32_t kTries = 3;
    const uint32_t object = ctx.r3.u32, owner = ctx.r4.u32, startAt = ctx.r5.u32, out = ctx.r7.u32, passedOn = ctx.r10.u32;
    uint32_t wanted = ctx.r6.u32;
    const double first = ctx.f1.f64;
    double second = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t direction = frame.Address(32), place = frame.Address(40), middle = frame.Address(56), offset = frame.Address(72),
                   ownerMiddle = frame.Address(88);
    const uint32_t entry = Entry(ctx, object), data = Load32(entry + 12);
    if (Load8(kPhysicsIsOn) == 0)
    {
        // Without physics it is just put there
        if (wanted == 0)
            return 0;
        Call(ctx, base, object_move_and_tell, object, wanted, 0u, 0u, 0u, 0u);
        if (out != 0)
            Copy(out, wanted, 12);
        return 0;
    }
    if (Load32(data + 16) != kNone)
        return 0;  // something carries it
    // For this it must have a body in the physics
    const bool isMade = Load32(data + 160) == kNone;
    if (isMade)
        Call(ctx, base, object_put_into_physics, object);

    const auto Place = [&] {
        const uint32_t physics = Load32(data + 160);
        if (physics == kNone)
            return false;
        const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (physics & 0xFFFF) * kBodySize;
        const int32_t shape = Byte(body + 12);
        if (shape < 0 || shape >= int32_t(Load32(body + 36)))
            return false;
        Call(ctx, base, object_get_origin, object, place);
        Call(ctx, base, object_get_center_of_mass, object, middle);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(offset + i, Single(Real(middle + i) - Real(place + i)));
        if (wanted == 0)
            wanted = place;
        Copy(middle, wanted, 12);
        uint32_t from = startAt;
        if (from == 0 && Load32(data + 380) != kNone && owner != kNone)
        {
            // From the middle of a character who isn't in a vehicle
            uint32_t outer = owner;
            for (uint32_t i = owner; i != kNone; i = Load32(Data(ctx, i) + 16))
                outer = i;
            constexpr uint32_t kHasMiddle = 0x80;
            if (owner == outer && (Load32(Data(ctx, owner) + 172) & kHasMiddle) != 0 && IsUnit(ctx, owner))
                from = Call(ctx, base, object_get_center_of_mass, owner, ownerMiddle);
        }
        for (int32_t i = 0; i < kTries; ++i)
        {
            const uint32_t against = Load8(entry + 3) != 0 ? 15 : 11;  // which kinds of things are in the way
            Store32(frame.Address(28), owner);                        // the values after the eighth go on the stack
            Store32(frame.Address(20), from);
            Store8(frame.Address(15), passedOn);
            ctx.f1.f64 = first;
            ctx.f2.f64 = second;
            if (True(Call(ctx, base, shape_test_way, body, uint32_t(shape), against, middle, offset, place, direction)))
            {
                if (out != 0)
                    Copy(out, place, 12);
                return true;
            }
            second = Single(second * Real(kTwo));
        }
        return false;
    };
    const bool isPlaced = Place();
    if (isPlaced)
    {
        Call(ctx, base, object_move_and_tell, object, place, 0u, 0u, direction, 0u);
        Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    }
    // It was in the physics only for this
    if (isMade && (Load8(entry + 2) & 1) == 0)
        Call(ctx, base, object_take_out_of_physics, object);
    return isPlaced ? 1 : 0;
})

// Gets a new piece of scenery ready: it is fixed in place and plays its usual animation.
//   In:  r3 object {.., +352 bits, +356, +360 and +364 none}; r4 how it was made {.., +24 bits}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820DC180, scenery_new, {
    const uint32_t object = ctx.r3.u32, creation = ctx.r4.u32, data = Data(ctx, object), definition = TagData(Load32(data));
    GuestFrame frame(ctx, base, 48);
    // Nothing is attached to it yet, and it doesn't move
    Store32(data + 360, kNone);
    Store32(data + 364, kNone);
    Store16(data + 356, 3);
    Call(ctx, base, object_set_fixed_in_physics, object, 1u);
    Call(ctx, base, scenery_animation_idle, object);
    // (What this bit of the creation means isn't known)
    Store32(data + 352, 0);
    Store32(data + 352, Load32(creation + 24) >> 4 & 4);
    if (const uint32_t model = Load32(definition + 64); model != kNone)
    {
        // Is its light worked out in advance? Because its kind says so, or its model has the data for it (probably)
        constexpr uint32_t kHasOwnLight = 8;
        if ((Load16(definition + 250) & 1) != 0 || Load32(TagData(model) + 60) != kNone)
            Store32(data + 352, Load32(data + 352) | kHasOwnLight);
    }
    return 1;
})

// Lets a character play an animation that a script asks for, instead of what it does by itself.
//   In:  r3 unit; r5 the action to write down; r6 the tag of the animations; r7 the name of the animation; r8 (bool) passed on; r9 (bool)
//        0: a bit of the unit is set, 1: it is taken away
//   Out: r3 = the motor's slot, or 0 when it can't
// (name unconfirmed)
H3_REPLACE_INT(820DD3A8, unit_play_script_animation, {
    constexpr uint32_t kAllChannels = 15, kTaskScriptAnimation = 39, kIsStopped = 1;
    constexpr uint32_t kChangesSmoothly = 0x4001, kPassedOn = 2, kUnitBit = 0x400;
    const uint32_t unit = ctx.r3.u32, action = ctx.r5.u32, graph = ctx.r6.u32, name = ctx.r7.u32, passedOn = ctx.r8.u32, takesAway = ctx.r9.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t found = frame.Address(0);  // {which graph, number}
    const uint32_t data = Data(ctx, unit);
    if (Load16(data + kAnimations) == 0xFFFF || !IsUnit(ctx, unit))
        return 0;
    if (!True(Call(ctx, base, motor_action_may_begin, unit, action, kAllChannels)))
        return 0;  // something more important is going on
    const uint32_t graphData = TagData(graph);
    if (graphData == 0)
        return 0;
    Call(ctx, base, animation_graph_find_keyed_entry, found, graphData, name);
    if (Short(found + 2) < 0)
        return 0;  // there is no animation with this name

    const uint32_t animations = data + uint32_t(Short(data + kAnimations)), flags = data + uint32_t(Short(data + 1018));
    if (Load32(animations + 124) != graph
        && !True(Call(ctx, base, animations_choose_set, animations, graph, Load32(TagData(Load32(data)) + 64), 1u))) return 0;
    const auto Graph = [&] { return TagData(Load32(animations + 124)); };
    Call(ctx, base, animation_graph_find_keyed_entry, found, Graph(), name);
    Call(ctx, base, biped_reset_motor, unit);
    const uint32_t animation = Load32(found), how = kChangesSmoothly + (True(passedOn) ? kPassedOn : 0);
    bool isStarted = false;
    if (Load8(Call(ctx, base, animation_graph_get_animation, Graph(), animation) + 18) == 0)
        isStarted = True(Call(ctx, base, animation_start_custom, animations, animation, how));
    if (isStarted)
        Store16(flags, True(takesAway) ? Load16(flags) & ~kUnitBit : Load16(flags) | kUnitBit);
    Call(ctx, base, biped_start_constant_overlay, unit);
    if (!isStarted)
        return 0;
    const uint32_t slot = Call(ctx, base, motor_slot_begin, unit, 0u, 0u, kAllChannels, kTaskScriptAnimation, action);
    Store16(animations + 128, Load16(animations + 128) & ~kIsStopped);
    return slot;
})
