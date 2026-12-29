// The values that all consoles of a session share: numbers, switches, the mode, the countdown. The host sets them and sends them to the
// others; the others can only send a wish. Every type of value has the same functions, in a list that the value begins with.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(82412D08, shared_screen_set_all);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // A shared value: {its functions, .., +24 which of the 16 consoles have it (a byte each), +40 bits: 1 it is set, 2 it was asked for, +44 the
    // value
    // itself, and behind it the wish for another one}

    // The end of each change: the value is set, no other console has it yet, and its first function tells the session that there is something to send
    void ShareAgain(PPCContext& ctx, uint8_t* base, uint32_t shared)
    {
        constexpr uint32_t kIsSet = 1, kMostConsoles = 16;
        Store32(shared + 40, Load32(shared + 40) | kIsSet);
        SetToZero(shared + 24, kMostConsoles);
        CallMethod(ctx, base, shared, 0);
    }

    // Sets a value that lies at `at` and is so many bytes long, if it isn't the same already
    uint32_t SetValue(PPCContext& ctx, uint8_t* base, uint32_t at, uint32_t bytes)
    {
        const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32, value = shared + at;
        bool isNew = (Load32(shared + 40) & 1) == 0;
        for (uint32_t i = 0; i < bytes && !isNew; ++i)
            isNew = Load8(value + i) != Load8(newValue + i);
        if (isNew)
        {
            CopyBytes(value, newValue, bytes);
            ShareAgain(ctx, base, shared);
        }
        return 1;
    }
}

// Copies a number out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC530, shared_number_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 44));
    return ctx.r3.u32;
})

// Takes over a number as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCEB8, shared_number_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store32(shared + 44, Load32(newValue));
    return 1;
})

// Copies the wish for a number (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC540, shared_number_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 48));
    return ctx.r3.u32;
})

// Sets a number. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC478, shared_number_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 4);
})

// Empties a number and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC558, shared_number_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 44, 0);
    Store32(shared + 48, 0);
    return ctx.r3.u32;
})

// Empties the wish for a number.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC520, shared_number_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 48, 0);
    return ctx.r3.u32;
})

// Sets the number of the menu screen. The host does this when somebody has asked for a change; if it is new, all other consoles must get
// it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(82412DC0, shared_screen_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    return Call(ctx, base, shared_screen_set_all, shared, Load32(newValue));
})

// Copies yes or no out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC690, shared_switch_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store8(copy, Load8(shared + 44));
    return ctx.r3.u32;
})

// Takes over yes or no as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC6B0, shared_switch_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store8(shared + 44, Load8(newValue));
    return 1;
})

// Copies the wish for yes or no (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC6A0, shared_switch_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store8(copy, Load8(shared + 45));
    return ctx.r3.u32;
})

// Sets yes or no. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC6C8, shared_switch_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 1);
})

// Empties yes or no and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC670, shared_switch_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store8(shared + 44, 0);
    Store8(shared + 45, 0);
    return ctx.r3.u32;
})

// Empties the wish for yes or no.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC680, shared_switch_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store8(shared + 45, 0);
    return ctx.r3.u32;
})

// Copies a small number out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC588, shared_small_number_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store16(copy, Load16(shared + 44));
    return ctx.r3.u32;
})

// Tells how many bytes the copy of a small number needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FC598, shared_small_number_get_size, {
    return 2;
})

// Takes over a small number as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC5A0, shared_small_number_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store16(shared + 44, Load16(newValue));
    return 1;
})

// Copies the wish for a small number (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC5B8, shared_small_number_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store16(copy, Load16(shared + 46));
    return ctx.r3.u32;
})

// Sets a small number. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC5C8, shared_small_number_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 2);
})

// Empties a small number and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC568, shared_small_number_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store16(shared + 44, 0);
    Store16(shared + 46, 0);
    return ctx.r3.u32;
})

// Empties the wish for a small number.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC578, shared_small_number_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store16(shared + 46, 0);
    return ctx.r3.u32;
})

// Copies two bytes: whether the consoles have run apart, and why out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCDB8, shared_out_of_sync_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store8(copy, Load8(shared + 44));
    Store8(copy + 1, Load8(shared + 45));
    return ctx.r3.u32;
})

// Takes over two bytes: whether the consoles have run apart, and why as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCDD0, shared_out_of_sync_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store8(shared + 44, Load8(newValue));
    Store8(shared + 45, Load8(newValue + 1));
    return 1;
})

// Copies the wish for two bytes: whether the consoles have run apart, and why (what this console would like the host to set), to be sent
// to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCDF0, shared_out_of_sync_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store8(copy, Load8(shared + 46));
    Store8(copy + 1, Load8(shared + 47));
    return ctx.r3.u32;
})

// Sets two bytes: whether the consoles have run apart, and why. The host does this when somebody has asked for a change; if it is new,
// all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCE08, shared_out_of_sync_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 2);
})

// Copies a number of 8 bytes out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC398, shared_long_number_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store64(copy, Load64(shared + 48));
    return ctx.r3.u32;
})

// Tells how many bytes the copy of a number of 8 bytes needs.
//   Out: r3 = the size
H3_REPLACE_INT(8242E650, shared_long_number_get_size, {
    return 8;
})

// Takes over a number of 8 bytes as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC3A8, shared_long_number_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store64(shared + 48, Load64(newValue));
    return 1;
})

// Copies the wish for a number of 8 bytes (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC3C0, shared_long_number_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store64(copy, Load64(shared + 56));
    return ctx.r3.u32;
})

// Sets a number of 8 bytes. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC3D0, shared_long_number_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 48, 8);
})

// Empties a number of 8 bytes and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC378, shared_long_number_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store64(shared + 48, 0);
    Store64(shared + 56, 0);
    return ctx.r3.u32;
})

// Empties the wish for a number of 8 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC388, shared_long_number_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store64(shared + 56, 0);
    return ctx.r3.u32;
})

// Copies two numbers out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC020, shared_two_numbers_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 44));
    Store32(copy + 4, Load32(shared + 48));
    return ctx.r3.u32;
})

// Takes over two numbers as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC060, shared_two_numbers_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store32(shared + 44, Load32(newValue));
    Store32(shared + 48, Load32(newValue + 4));
    return 1;
})

// Copies the wish for two numbers (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC038, shared_two_numbers_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 52));
    Store32(copy + 4, Load32(shared + 56));
    return ctx.r3.u32;
})

// Sets two numbers. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCED0, shared_two_numbers_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 8);
})

// Empties two numbers and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC008, shared_two_numbers_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 44, 0);
    Store32(shared + 48, 0);
    Store32(shared + 52, 0);
    Store32(shared + 56, 0);
    return ctx.r3.u32;
})

// Empties the wish for two numbers.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC050, shared_two_numbers_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 52, 0);
    Store32(shared + 56, 0);
    return ctx.r3.u32;
})

// Copies three numbers out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FB058, shared_three_numbers_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 44));
    Store32(copy + 4, Load32(shared + 48));
    Store32(copy + 8, Load32(shared + 52));
    return ctx.r3.u32;
})

// Tells how many bytes the copy of three numbers needs.
//   Out: r3 = the size
H3_REPLACE_INT(8242E628, shared_three_numbers_get_size, {
    return 12;
})

// Takes over three numbers as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F9098, shared_three_numbers_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    Store32(shared + 44, Load32(newValue));
    Store32(shared + 48, Load32(newValue + 4));
    Store32(shared + 52, Load32(newValue + 8));
    return 1;
})

// Copies the wish for three numbers (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FB078, shared_three_numbers_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 56));
    Store32(copy + 4, Load32(shared + 60));
    Store32(copy + 8, Load32(shared + 64));
    return ctx.r3.u32;
})

// Sets three numbers. The host does this when somebody has asked for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F90C0, shared_three_numbers_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 12);
})

// Empties three numbers and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FB038, shared_three_numbers_clear, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 44, 0);
    Store32(shared + 48, 0);
    Store32(shared + 52, 0);
    // The wish
    Store32(shared + 56, 0);
    Store32(shared + 60, 0);
    Store32(shared + 64, 0);
    return ctx.r3.u32;
})

// Empties the wish for three numbers.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F9080, shared_three_numbers_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 56, 0);
    Store32(shared + 60, 0);
    Store32(shared + 64, 0);
    return ctx.r3.u32;
})

// Takes over what the session does at the moment, and since when as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823ED798, shared_mode_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t clockIsHeld = Load8(kClockIsHeld);
    // What it does, and since when: the time is that of this console, not of the host
    Store32(shared + 44, Load32(newValue));
    Store32(shared + 48, Load32(newValue + 4));
    Store32(shared + 52, Load32(newValue + 8));
    // A held clock is used instead (for films and tests)
    if (clockIsHeld != 0)
    {
        Store32(shared + 52, Load32(kHeldTime));
        return 1;
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(shared + 52, now);
    return 1;
})

// Sets what the session does at the moment, and since when. The host does this when somebody has asked for a change; if it is new, all
// other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823ED808, shared_mode_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    return Call(ctx, base, session_parameter_set_number, shared, Load32(newValue + 4));
})

// Copies who may join (four numbers) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC0C0, shared_privacy_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 44));
    Store32(copy + 4, Load32(shared + 48));
    Store32(copy + 8, Load32(shared + 52));
    Store32(copy + 12, Load32(shared + 56));
    return ctx.r3.u32;
})

// Tells how many bytes the copy of who may join (four numbers) needs.
//   Out: r3 = the size
H3_REPLACE_INT(8242E748, shared_privacy_get_size, {
    return 16;
})

// Takes over who may join (four numbers) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC0E8, shared_privacy_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    // The value itself begins at +44 of the shared value
    Store32(shared + 44, Load32(newValue));
    Store32(shared + 48, Load32(newValue + 4));
    Store32(shared + 52, Load32(newValue + 8));
    Store32(shared + 56, Load32(newValue + 12));
    return 1;
})

// Copies the wish for who may join (four numbers) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC118, shared_privacy_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    Store32(copy, Load32(shared + 60));
    Store32(copy + 4, Load32(shared + 64));
    Store32(copy + 8, Load32(shared + 68));
    Store32(copy + 12, Load32(shared + 72));
    return ctx.r3.u32;
})

// Sets who may join (four numbers). The host does this when somebody has asked for a change; if it is new, all other consoles must get
// it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC140, shared_privacy_set, {
    GuestFrame frame(ctx, base, 16);
    return SetValue(ctx, base, 44, 16);
})

// Empties who may join (four numbers) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC080, shared_privacy_clear, {
    const uint32_t shared = ctx.r3.u32;
    // The value, and then the wish
    Store32(shared + 44, 0);
    Store32(shared + 48, 0);
    Store32(shared + 52, 0);
    Store32(shared + 56, 0);
    Store32(shared + 60, 0);
    Store32(shared + 64, 0);
    Store32(shared + 68, 0);
    Store32(shared + 72, 0);
    return ctx.r3.u32;
})

// Empties the wish for who may join (four numbers).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC0A8, shared_privacy_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 60, 0);
    Store32(shared + 64, 0);
    Store32(shared + 68, 0);
    Store32(shared + 72, 0);
    return ctx.r3.u32;
})

// Copies the countdown to the start (six numbers) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F91D8, shared_countdown_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 44, 24);
    return ctx.r3.u32;
})

// Tells how many bytes the copy of the countdown to the start (six numbers) needs.
//   Out: r3 = the size
H3_REPLACE_INT(8242E770, shared_countdown_get_size, {
    return 24;
})

// Takes over the countdown to the start (six numbers) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F9200, shared_countdown_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    // Copy it word by word
    Copy(shared + 44, newValue, 24);
    return 1;
})

// Copies the wish for the countdown to the start (six numbers) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F9230, shared_countdown_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 68, 24);
    return ctx.r3.u32;
})

// Sets the countdown to the start (six numbers). The host does this when somebody has asked for a change; if it is new, all other
// consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(824117B8, shared_countdown_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isRunning = Load32(newValue + 4);
    const uint32_t newNumber = Load32(newValue);
    const uint32_t isOn = Load8(newValue + 20);
    bool hasChanged = false;
    // The clock was set back: stop what is running
    if (Load32(shared + 48) != 0 && int32_t(Load32(shared + 52)) > int32_t(newNumber))
    {
        Store32(shared + 48, 0);
        Store32(shared + 52, kNone);
        Store32(shared + 56, 0);
        Store32(shared + 60, 0);
        hasChanged = true;
    }
    const bool mayRun = isRunning != 0 && isOn != 0 && Load8(shared + 64) != 0;
    // Has anything changed?
    if (Load8(shared + 64) != isOn || Load32(shared + 44) != newNumber || Load32(shared + 48) != isRunning)
    {
        Store8(shared + 64, isOn);
        Store32(shared + 44, newNumber);
        if (mayRun)
        {
            Store32(shared + 48, isRunning);
            Store32(shared + 52, newNumber);
            // Somebody holds it up: note who (8 bytes, the number of the player). Or nobody does
            if (isRunning == 1)
                CopyBytes(shared + 56, newValue + 12, 8);
            else
                SetToZero(shared + 56, 8);
        }
        else
        {
            // It doesn't run: no time, and nobody who holds it up
            Store32(shared + 48, 0);
            Store32(shared + 52, kNone);
            Store32(shared + 56, 0);
            Store32(shared + 60, 0);
        }
        hasChanged = true;
    }
    // Then all consoles must hear of it
    if (hasChanged)
        ShareAgain(ctx, base, shared);
    return 1;
})

// Empties the countdown to the start (six numbers) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F9178, shared_countdown_clear, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 44, 24);
    // Empty this part
    SetToZero(shared + 68, 24);
    return ctx.r3.u32;
})

// Empties the wish for the countdown to the start (six numbers).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F91B8, shared_countdown_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 68, 24);
    return ctx.r3.u32;
})

// Copies which map is played (256 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC258, shared_map_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 256u);
})
