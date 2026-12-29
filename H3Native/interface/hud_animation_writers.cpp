// Animations of the menus and the display, and two lists.
//
// An animation here is a list of "keys": at this time, that value. In between it goes from one to the next, either evenly
// or softly (slow, faster, slow again).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(821ED990, file_task_is_before);
H3_GAME_FUNCTION(824E42A0, hud_animation_key_evaluate);
H3_GAME_FUNCTION(824E44B8, hud_animation_vector_key_evaluate);
H3_GAME_FUNCTION(8254C4E0, squad_group_activity_update);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kHalfTurn = 0x82024F00;  // pi, half a turn

    // The value of an animation at a time. It has values for some times ("keys": time, then the numbers), and between two of them it takes a
    // part of each.
    //   work: 16 bytes on the stack, where the original keeps two numbers; we leave them there, too
    //   components: how many numbers a value has; isSoft: slow at first, then faster, and slow again at the end
    // False: the time is before the first key, or not before the last one
    bool KeysEvaluate(PPCContext& ctx, uint8_t* base, uint32_t work, uint32_t keys, uint32_t time, bool isSoft, uint32_t components, uint32_t out)
    {
        const uint32_t keyBytes = 4 + components * 4, count = Load32(keys);
        // Find the first key that isn't before this time
        uint32_t i = 0;
        while (int32_t(i) < int32_t(count) && Load32(Load32(keys + 4) + i * keyBytes) < time)
            i++;
        if (i == 0 || i == count)
            return false;
        const uint32_t next = Load32(keys + 4) + i * keyBytes, last = next - keyBytes, span = Load32(next) - Load32(last);
        // The keys are next to each other: there is nothing in between
        if (int32_t(span) <= 1)
        {
            Copy(out, next + 4, components * 4);
            return true;
        }
        // How much of the time between the two has passed? 0 to 1
        const uint32_t passed = time - Load32(last);
        Store64(work, span);
        Store64(work + 8, passed);
        double part = Single(Single(double(passed)) / Single(double(span)));
        if (isSoft)
        {
            // The cosine goes from 1 to -1 in half a turn. Make that 0 to 1
            ctx.f1.f64 = Single(part * Real(kHalfTurn));
            Call(ctx, base, math_cosine);
            part = Single(1.0 - Single(Single(Single(ctx.f1.f64) + Real(kOne)) * Real(kHalf)));
        }
        // That part of the way from one value to the other
        for (uint32_t at = 4; at < keyBytes; at += 4)
        {
            const double from = Real(last + at);
            StoreFloat(out + at - 4, Single(Single(Real(next + at) - from) * part + from));
        }
        return true;
    }
}

// Gives the value of an animation of two numbers (a place on the screen, for example) at a time.
//   In:  r3 keys {how many, address: {time, x, y}}; r4 time; r5 1 softly; r6 where to put x and y
//   Out: r3 = 1, or 0 before the first and after the last key
// (name unconfirmed)
H3_REPLACE_INT(824E42A0, hud_animation_key_evaluate, {
    const uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, isSoft = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    return KeysEvaluate(ctx, base, frame.Address(0), keys, time, True(isSoft), 2, out);
})

// Gives the value of an animation of three numbers at a time.
//   In:  r3 keys {how many, address: {time, x, y, z}}; r4 time; r5 1 softly; r6 where to put x, y and z
//   Out: r3 = 1, or 0 before the first and after the last key
// (name unconfirmed)
H3_REPLACE_INT(824E44B8, hud_animation_vector_key_evaluate, {
    const uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, isSoft = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    return KeysEvaluate(ctx, base, frame.Address(0), keys, time, True(isSoft), 3, out);
})

// Gives where an element of the menu is at a time: its usual place, and what its animation adds.
//   In:  r3 animation {+0 flags: 1 softly, +4 a vector, +16 place, +24 it has keys, +28 those, +36 a vector}; r4 time; r5 where to put x and
//          y; r6 and r7 where to put the two vectors, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824E43E8, hud_animation_position_get, {
    const uint32_t animation = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r5.u32, firstOut = ctx.r6.u32, secondOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // The usual one, and what the keys say for this time
    Copy(out, animation + 16, 8);
    if (Load32(animation + 24) != 0)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t added = frame.Address(0);
        if (True(Call(ctx, base, hud_animation_key_evaluate, Load32(animation + 28), time, Load32(animation) & 1, added)))
            for (uint32_t i = 0; i < 8; i += 4)
                StoreFloat(out + i, Single(Real(out + i) + Real(added + i)));
    }
    // Two vectors that don't change, if somebody wants them
    if (firstOut != 0)
        Copy(firstOut, animation + 4, 12);
    if (secondOut != 0)
        Copy(secondOut, animation + 36, 12);
    return ctx.r3.u32;
})

// Gives a value of three numbers of an element of the menu at a time (its size, for example): the usual one, and what its animation adds.
//   In:  r3 animation {+0 flags: 1 softly, +4 a vector, +16 value, +28 it has keys, +32 those, +40 a vector}; r4 time; r5 where to put it; r6
//          and r7 where to put the two vectors, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824E4618, hud_animation_vector_get, {
    const uint32_t animation = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r5.u32, firstOut = ctx.r6.u32, secondOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // The usual one, and what the keys say for this time
    Copy(out, animation + 16, 12);
    if (Load32(animation + 28) != 0)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t added = frame.Address(0);
        if (True(Call(ctx, base, hud_animation_vector_key_evaluate, Load32(animation + 32), time, Load32(animation) & 1, added)))
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(out + i, Single(Real(out + i) + Real(added + i)));
    }
    // Two vectors that don't change, if somebody wants them
    if (firstOut != 0)
        Copy(firstOut, animation + 4, 12);
    if (secondOut != 0)
        Copy(secondOut, animation + 40, 12);
    return ctx.r3.u32;
})

// Notes for a group of squads, and for the groups in it, whether one of its squads has ever been there.
//   In:  r3 group {+4 first group in it, +8 first squad, +12 next group, +20 the note}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8254C4E0, squad_group_activity_update, {
    const uint32_t groupId = ctx.r3.u32;
    constexpr uint32_t kGroupBytes = 36, kSquadBytes = 176, kHasBeenThere = 0x80;
    GuestFrame frame(ctx, base, 64);
    const uint32_t group = TlsElement(ctx, tls::kSquadGroups, groupId, kGroupBytes);
    bool wasThere = false;
    // First the groups that are in this one: each calls this function for itself
    for (uint32_t child = Load32(group + 4); child != kNone;)
    {
        Call(ctx, base, squad_group_activity_update, child);
        const uint32_t entry = TlsElement(ctx, tls::kSquadGroups, child, kGroupBytes);
        wasThere |= Load8(entry + 20) != 0;
        child = Load32(entry + 12);
    }
    // Then its own squads {+2 flags, +120 the next one}
    for (uint32_t squadId = Load32(group + 8); squadId != kNone;)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, squadId, kSquadBytes);
        wasThere |= (Load16(squad + 2) & kHasBeenThere) != 0;
        squadId = SignedShort(squad + 120);
    }
    // Note it. It is never taken back
    if (wasThere && Load8(group + 20) == 0)
        Store8(group + 20, 1);
    return ctx.r3.u32;
})

// Puts a task for files into the list of those that wait. The more important ones come first.
//   In:  r3 task {+0 how important, +8 and +20 its order, +300 what to call when it is done, +308 next}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8219E920, priority_list_insert, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // The list is empty, or this task is more important than the first
    const uint32_t first = Load32(kFileTasksFirst);
    if (first == 0 || int32_t(Load32(task)) > int32_t(Load32(first)))
    {
        Store32(task + 308, first);
        Store32(kFileTasksFirst, task);
        return task;
    }
    // Here the function that compares two tasks remembers something {two words, a byte}
    const uint32_t memory = frame.Address(0);
    Store64(memory, 0);
    Store32(memory + 8, 0);
    // Go on until one comes that has to wait for this one
    uint32_t before = first;
    for (uint32_t next = Load32(before + 308); next != 0; next = Load32(before + 308))
    {
        if (True(
                Call(ctx, base, file_task_is_before, memory, Load32(task + 300), Load32(next + 300), Load32(task), Load32(next), task + 8, next + 8)))
        {
            Store32(task + 308, Load32(before + 308));
            Store32(before + 308, task);
            return ctx.r3.u32;
        }
        before = next;
    }
    // It is the last one
    Store32(before + 308, task);
    Store32(task + 308, 0);
    return ctx.r3.u32;
})
