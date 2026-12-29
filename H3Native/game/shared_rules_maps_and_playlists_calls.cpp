// The values that all consoles of a session share: the players at the start, the rules and maps, the playlists. The host sets them and
// sends them to the others; the others can only send a wish. Every type of value has the same functions, in a list that the value begins
// with.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82414DB8, shared_rematch_set_all);
H3_GAME_FUNCTION(82414F60, shared_rematch_wish_is_valid);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace shared_values = h3::native::shared_values;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
}

// Takes over which map is played (256 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC270, shared_map_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 256u);
    return 1;
})

// Copies the wish for which map is played (256 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC2A0, shared_map_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 300, 256u);
})

// Sets which map is played (256 bytes). The host does this when somebody has asked for a change; if it is new, all other consoles must
// get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC2C0, shared_map_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 256);
})

// Empties which map is played (256 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC200, shared_map_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 256u);
    const uint32_t place = shared + 300;
    Call(ctx, base, memory_fill, place, 0u, 256u);
    return place;
})

// Empties the wish for which map is played (256 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC248, shared_map_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 300;
    Call(ctx, base, memory_fill, place, 0u, 256u);
    return place;
})

// Copies who is there at the start of a game (4848 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F92B0, shared_participants_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 48, 4848u);
})

// Tells how many bytes the copy of who is there at the start of a game (4848 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823F9310, shared_participants_get_size, {
    return 4848;
})

// Takes over who is there at the start of a game (4848 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F92C8, shared_participants_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 48, newValue, 4848u);
    return 1;
})

// Copies the wish for who is there at the start of a game (4848 bytes) (what this console would like the host to set), to be sent to the
// host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F92F8, shared_participants_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 4896, 4848u);
})

// Sets who is there at the start of a game (4848 bytes). The host does this when somebody has asked for a change; if it is new, all
// other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F9318, shared_participants_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 48, newValue, 4848);
})

// Empties who is there at the start of a game (4848 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F9258, shared_participants_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 48, 0u, 4848u);
    const uint32_t place = shared + 4896;
    Call(ctx, base, memory_fill, place, 0u, 4848u);
    return place;
})

// Empties the wish for who is there at the start of a game (4848 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F92A0, shared_participants_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 4896;
    Call(ctx, base, memory_fill, place, 0u, 4848u);
    return place;
})

// Copies the list of the playlists (1700 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FACE0, shared_playlists_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 1700u);
})

// Tells how many bytes the copy of the list of the playlists (1700 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FAD40, shared_playlists_get_size, {
    return 1700;
})

// Takes over the list of the playlists (1700 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FACF8, shared_playlists_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 1700u);
    return 1;
})

// Copies the wish for the list of the playlists (1700 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAD28, shared_playlists_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 1744, 1700u);
})

// Sets the list of the playlists (1700 bytes). The host does this when somebody has asked for a change; if it is new, all other consoles
// must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FAD48, shared_playlists_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 1700);
})

// Empties the list of the playlists (1700 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAC88, shared_playlists_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 1700u);
    const uint32_t place = shared + 1744;
    Call(ctx, base, memory_fill, place, 0u, 1700u);
    return place;
})

// Empties the wish for the list of the playlists (1700 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FACD0, shared_playlists_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 1744;
    Call(ctx, base, memory_fill, place, 0u, 1700u);
    return place;
})

// Copies the chosen playlist (76 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAE58, shared_playlist_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 76u);
})

// Tells how many bytes the copy of the chosen playlist (76 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FAEB8, shared_playlist_get_size, {
    return 76;
})

// Takes over the chosen playlist (76 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FAE70, shared_playlist_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 76u);
    return 1;
})

// Copies the wish for the chosen playlist (76 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAEA0, shared_playlist_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 120, 76u);
})

// Sets the chosen playlist (76 bytes). The host does this when somebody has asked for a change; if it is new, all other consoles must
// get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FAEC0, shared_playlist_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 76);
})

// Empties the chosen playlist (76 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAE00, shared_playlist_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 76u);
    const uint32_t place = shared + 120;
    Call(ctx, base, memory_fill, place, 0u, 76u);
    return place;
})

// Empties the wish for the chosen playlist (76 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAE48, shared_playlist_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 120;
    Call(ctx, base, memory_fill, place, 0u, 76u);
    return place;
})

// Copies what is needed to play against the same people again (1156 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAFD0, shared_rematch_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 1156u);
})

// Tells how many bytes the copy of what is needed to play against the same people again (1156 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FB030, shared_rematch_get_size, {
    return 1156;
})

// Takes over what is needed to play against the same people again (1156 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FAFE8, shared_rematch_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 1156u);
    return 1;
})

// Copies the wish for what is needed to play against the same people again (1156 bytes) (what this console would like the host to set),
// to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FB018, shared_rematch_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 1200, 1156u);
})

// Notes the answer of a console whether its players want to play against the same people again. The host does this when somebody has asked
// for a change; if it is new, all other consoles must get it.
//   In:  r3 shared: the shared value {.., +44 the value itself, 1156 bytes: {which consoles, one bit each, +4 for each console 72 bytes {who it
//          is, .., +8 (byte) 1 = it has answered, +9 the answer, 60 bytes, ..}}}
//        r4 newValue: {which console, as a bit, .., the rest as above, but +8 is left out}
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(82414E88, shared_rematch_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    constexpr uint32_t kMostConsoles = 16, kConsoleBytes = 72, kValueBytes = 1156, kAnswerBytes = 60;
    GuestFrame frame(ctx, base, 1200);
    if (!True(Call(ctx, base, shared_rematch_wish_is_valid, newValue)))
        return 1;
    // Which console has answered?
    uint32_t console = 0;
    while (console < kMostConsoles && (Load32(newValue) & ShiftBit(console)) == 0)
        ++console;
    if (console == kMostConsoles)
        return 1;
    // Change a copy of what is known, and then set it as a whole. But only if there is still the same console as before
    const uint32_t value = frame.Address(0);
    Call(ctx, base, memory_copy, value, shared + 44, kValueBytes);
    const uint32_t known = value + 4 + console * kConsoleBytes, answer = newValue + 4 + console * kConsoleBytes;
    if ((Load32(value) & ShiftBit(console)) == 0 || Load32(known) != Load32(answer))
        return 1;
    Store8(known + 8, 1);
    Call(ctx, base, memory_copy, known + 9, answer + 9, kAnswerBytes);
    return Call(ctx, base, shared_rematch_set_all, shared, value);
})

// Empties what is needed to play against the same people again (1156 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAF78, shared_rematch_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 1156u);
    const uint32_t place = shared + 1200;
    Call(ctx, base, memory_fill, place, 0u, 1156u);
    return place;
})

// Empties the wish for what is needed to play against the same people again (1156 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAFC0, shared_rematch_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 1200;
    Call(ctx, base, memory_fill, place, 0u, 1156u);
    return place;
})

// Copies what a console needs to join another session (104 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FBEE8, shared_join_data_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 48, 104u);
})

// Tells how many bytes the copy of what a console needs to join another session (104 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FBF48, shared_join_data_get_size, {
    return 104;
})

// Takes over what a console needs to join another session (104 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FBF00, shared_join_data_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 48, newValue, 104u);
    return 1;
})

// Copies the wish for what a console needs to join another session (104 bytes) (what this console would like the host to set), to be
// sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FBF30, shared_join_data_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 152, 104u);
})

// Sets what a console needs to join another session (104 bytes). The host does this when somebody has asked for a change; if it is new,
// all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FBF50, shared_join_data_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 48, newValue, 104);
})

// Empties what a console needs to join another session (104 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBE90, shared_join_data_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 48, 0u, 104u);
    const uint32_t place = shared + 152;
    Call(ctx, base, memory_fill, place, 0u, 104u);
    return place;
})

// Empties the wish for what a console needs to join another session (104 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBED8, shared_join_data_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 152;
    Call(ctx, base, memory_fill, place, 0u, 104u);
    return place;
})

// Copies which film is shown (536 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC7C8, shared_saved_film_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 536u);
})

// Tells how many bytes the copy of which film is shown (536 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FC7E0, shared_saved_film_get_size, {
    return 536;
})

// Takes over which film is shown (536 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC7E8, shared_saved_film_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 536u);
    return 1;
})

// Copies the wish for which film is shown (536 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC818, shared_saved_film_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 580, 536u);
})

// Sets which film is shown (536 bytes). The host does this when somebody has asked for a change; if it is new, all other consoles must
// get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC830, shared_saved_film_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 536);
})

// Empties which film is shown (536 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC770, shared_saved_film_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 536u);
    const uint32_t place = shared + 580;
    Call(ctx, base, memory_fill, place, 0u, 536u);
    return place;
})

// Empties the wish for which film is shown (536 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC7B8, shared_saved_film_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 580;
    Call(ctx, base, memory_fill, place, 0u, 536u);
    return place;
})

// Copies the games to choose from (432 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC940, shared_game_list_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 432u);
})

// Tells how many bytes the copy of the games to choose from (432 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FC958, shared_game_list_get_size, {
    return 432;
})

// Takes over the games to choose from (432 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC960, shared_game_list_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 432u);
    return 1;
})

// Copies the wish for the games to choose from (432 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FC990, shared_game_list_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 476, 432u);
})

// Sets the games to choose from (432 bytes). The host does this when somebody has asked for a change; if it is new, all other consoles
// must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FC9A8, shared_game_list_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 432);
})

// Empties the games to choose from (432 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC8E8, shared_game_list_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 432u);
    const uint32_t place = shared + 476;
    Call(ctx, base, memory_fill, place, 0u, 432u);
    return place;
})

// Empties the wish for the games to choose from (432 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FC930, shared_game_list_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 476;
    Call(ctx, base, memory_fill, place, 0u, 432u);
    return place;
})

// Copies how far the search for other players is (32 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCAC0, shared_search_progress_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 44, 32);
    return ctx.r3.u32;
})

// Tells how many bytes the copy of how far the search for other players is (32 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(8242D280, shared_search_progress_get_size, {
    return 32;
})

// Takes over how far the search for other players is (32 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCAE8, shared_search_progress_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    // Copy it word by word
    Copy(shared + 44, newValue, 32);
    return 1;
})

// Copies the wish for how far the search for other players is (32 bytes) (what this console would like the host to set), to be sent to
// the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCB18, shared_search_progress_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 76, 32);
    return ctx.r3.u32;
})

// Sets how far the search for other players is (32 bytes). The host does this when somebody has asked for a change; if it is new, all
// other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCB40, shared_search_progress_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    constexpr uint32_t kValue = 44, kValueBytes = 32;
    GuestFrame frame(ctx, base, 16);
    if (!shared_values::IsNew(shared, kValue, newValue, kValueBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(shared + kValue, newValue, kValueBytes);
    shared_values::NoteNewValue(shared);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Empties how far the search for other players is (32 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCA60, shared_search_progress_clear, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 44, 32);
    // Empty this part
    SetToZero(shared + 76, 32);
    return ctx.r3.u32;
})

// Empties the wish for how far the search for other players is (32 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCAA0, shared_search_progress_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 76, 32);
    return ctx.r3.u32;
})
