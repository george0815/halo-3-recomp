// Very small functions: constants, single fields, and comparisons for sorting and searching (docs/ROADMAP.md 6.3 and
// 6.4).
//
// They are used all over the game, often through tables of functions, so it isn't always known what for. The
// answer is in r3 unless the comment says otherwise. A few leave a number on the stack, as the original does.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"

#include <cstdint>
#include <cstring>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
}

// Tells whether this console only takes part in a network game, and another one decides. (The game's globals have the kind of
// game at +20: 1 is a game on this console alone; 2 and 3 are a campaign together, on a console that takes part and on the one
// that decides; 4 and 5 are the same for a multiplayer game.)
// (name unconfirmed)
H3_REPLACE_INT(820A7860, game_is_network_client, { return Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient ? 1u : 0u; })

// Whether an actor goes on leaving its cover: until it has found nothing.
//   In:  r4 the behavior's state {+36 nothing found}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "uncover")
H3_REPLACE_INT(820D2C50, behavior_uncover_check, { return Load8(ctx.r4.u32 + 36) != 0 ? kNone : uint32_t(-2); })

// Makes a 64-bit number of a 32-bit one, keeping its sign.
//   In:  r4 the number
// (name unconfirmed)
H3_REPLACE_INT64(82101958, int_to_long, { return uint64_t(int64_t(ctx.r4.s32)); })

// Tells whether the byte at +4 of a record is 0.
// (name unconfirmed)
H3_REPLACE_INT(821037B8, byte_4_is_zero, { return Load8(ctx.r3.u32 + 4) == 0 ? 1u : 0u; })

// Tells whether a queue has no room for one more.
//   In:  r3 queue {+12 its limit, +20 how many are in it}
// (name unconfirmed)
H3_REPLACE_INT(82107328, queue_is_full, {
    // Would one more reach the limit?
    return int32_t(Load32(ctx.r3.u32 + 20) + 1) >= int32_t(Load32(ctx.r3.u32 + 12)) ? 1u : 0u;
})

// Tells whether two numbers (r3 and r4) are the same.
// (name unconfirmed)
H3_REPLACE_INT(8211C3D0, words_equal, { return ctx.r3.u32 == ctx.r4.u32 ? 1u : 0u; })

// Always answers 48: the size of something, asked through a table of functions.
// (name unconfirmed)
H3_REPLACE_INT(821C1248, element_size_48, { return 48u; })

// Always answers NONE.
// (name unconfirmed)
H3_REPLACE_INT(821C1258, none_get, { return kNone; })

// Always answers -2, one of the results an AI behavior can give.
// (name unconfirmed)
H3_REPLACE_INT(82572E60, behavior_result_done, { return uint32_t(-2); })

// Gives the name of the text at the top of the theater's lobby.
// (name unconfirmed)
H3_REPLACE_INT(824C6BC8, theater_lobby_get_header_name, { return menu::kHeaderTheater; })

// Gives the name of the text for starting a film in the theater's lobby.
// (name unconfirmed)
H3_REPLACE_INT(824C6BE8, theater_lobby_get_start_name, { return menu::kStartTheater; })

// Gives the name of the list of options in the theater's lobby: one for the leader of the party (r4, a byte, isn't 0), one for
// the others.
// (name unconfirmed)
H3_REPLACE_INT(824C6BA8, theater_lobby_get_options_name, {
    return (ctx.r4.u32 & 0xFF) != 0 ? menu::kOptionsLeaderTheater : menu::kOptionsMemberTheater;
})

// Gives how many bytes a table takes: 4 for each entry.
//   In:  r3 address of the number of entries (16 bits)
// (name unconfirmed)
H3_REPLACE_INT(821F19C8, short_table_bytes, { return uint32_t(Load16(ctx.r3.u32)) * 4; })

// Tells whether two entries of a table have the same first word.
//   In:  r3 and r4 the entries
// (name unconfirmed)
H3_REPLACE_INT(821F19D8, entry_words_equal, { return Load32(ctx.r3.u32) == Load32(ctx.r4.u32) ? 1u : 0u; })

// Compares a key with a table entry's, for searching in a sorted table.
//   In:  r3 the key; r4 the entry
//   Out: r3 = -1 when the key is lower, 0 when it is the same, 1 when it is higher
// (name unconfirmed)
H3_REPLACE_INT(821F2678, key_compare, {
    // Compared as numbers without a sign
    const uint32_t key = ctx.r3.u32, entry = Load32(ctx.r4.u32);
    return key < entry ? kNone : key == entry ? 0u : 1u;
})

// Compares two entries by their first word, for sorting from low to high.
//   In:  r3 and r4 the entries
//   Out: r3 = the difference: negative, 0 or positive
// (name unconfirmed)
H3_REPLACE_INT(82337698, entry_words_compare, { return Load32(ctx.r3.u32) - Load32(ctx.r4.u32); })

// Compares two entries by their first number (a float), for sorting from high to low.
//   In:  r3 and r4 the entries
//   Out: r3 = 1 when the first is higher, else -1
// (name unconfirmed)
H3_REPLACE_INT(82336BA0, entry_reals_compare_descending, { return Real(ctx.r3.u32) > Real(ctx.r4.u32) ? 1u : kNone; })

// Compares two entries by the number (a float) at +4.
//   In:  r3 and r4 the entries
//   Out: r3 = 1 when the first is lower, else -1
// (name unconfirmed)
H3_REPLACE_INT(82562860, entry_reals_compare, { return Real(ctx.r3.u32 + 4) < Real(ctx.r4.u32 + 4) ? 1u : kNone; })

// Gives a record's handle (+12) if it has one (+3 isn't 0), else an index marked with bit 14.
//   In:  r3 record; r4 index
// (name unconfirmed)
H3_REPLACE_INT(821F9E48, handle_or_flagged_index, {
    // 0x4000 is bit 14: it tells the caller that this is an index and not a handle
    return Load8(ctx.r3.u32 + 3) != 0 ? Load32(ctx.r3.u32 + 12) : ctx.r4.u32 | 0x4000;
})

// Gives how many regions (parts of a model that can be damaged or swapped) belong to one of its nodes (bones).
//   In:  r3 the table object_regions_by_node made, 68 bytes per node; r4 node, or NONE
// (name unconfirmed)
H3_REPLACE_INT(822503E8, node_region_count, {
    const uint32_t node = ctx.r4.u32;
    // Node n is entry n + 1. "No node" has an entry of its own at the end, at 17476 = 257 * 68
    return Load32(ctx.r3.u32 + (node == kNone ? 17476 : (node + 1) * 68));
})

// Gives the byte at +26 of a record, as a number from -128 to 127.
// (name unconfirmed)
H3_REPLACE_INT(8225F028, record_byte_26_get, { return uint32_t(int32_t(int8_t(Load8(ctx.r3.u32 + 26)))); })

// Gives the word at +6040 of a record.
// (name unconfirmed)
H3_REPLACE_INT(824E9020, record_word_6040_get, { return Load32(ctx.r3.u32 + 6040); })

// Gives the 16-bit number at +4 of its fourth argument (r6).
// (name unconfirmed)
H3_REPLACE_INT(824FD378, fourth_argument_short_4_get, { return uint32_t(Load16(ctx.r6.u32 + 4)); })

// Gives the address of the part of a record that starts at +212.
// (name unconfirmed)
H3_REPLACE_INT(824E6578, record_part_212, { return ctx.r3.u32 + 212; })

// Gives the address of the part of a record that starts at +200.
// (name unconfirmed)
H3_REPLACE_INT(824E8138, record_part_200, { return ctx.r3.u32 + 200; })

// Tells whether the number (a float) at +16 of a record (r4) is above 0.
// (name unconfirmed)
H3_REPLACE_INT(82557BD0, record_real_16_is_positive, { return Real(ctx.r4.u32 + 16) > Real(kZero) ? 1u : 0u; })

// Tells whether the number (a float) at +24 of a record (r4) is above 0.
// (name unconfirmed)
H3_REPLACE_INT(82557C38, record_real_24_is_positive, { return Real(ctx.r4.u32 + 24) > Real(kZero) ? 1u : 0u; })

// Answers 2 when the 16-bit number at +2 of a record (r6) is above 0, else 0.
// (name unconfirmed)
H3_REPLACE_INT(82565068, count_2_mode, { return int16_t(Load16(ctx.r6.u32 + 2)) > 0 ? 2u : 0u; })

// Gives how large a number is, as a power of two.
//   In:  f1 the number
//   Out: r3 = its exponent, counted the way the C function frexp does (1.0 gives 1)
// (name unconfirmed)
H3_REPLACE_INT(820C44D0, double_exponent_get, {
    // Look at the number's raw 64 bits
    uint64_t bits;
    double value = ctx.f1.f64;
    std::memcpy(&bits, &value, sizeof(bits));
    // The original puts the number on the stack to do that
    Store64(ctx.r1.u32 + 16, bits);
    // Bits 52 to 62 are the exponent (0x7FF keeps 11 bits). It is stored with 1023 added, so 0 can stand for the
    // smallest; taking off 1022 gives frexp's way of counting
    return uint32_t(int32_t(int16_t(uint16_t((bits >> 52 & 0x7FF) - 1022))));
})

// Turns the type in a handle (its second byte) into the place of that type in a table of words.
//   In:  r3 handle
//   Out: r3 = 4 times the type
// (name unconfirmed)
H3_REPLACE_INT(8211C3C0, handle_type_offset, {
    // The original leaves the handle on the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    // >> 16 and & 0xFF keep the second byte from the top. Times 4 because each word is 4 bytes
    return (ctx.r3.u32 >> 16 & 0xFF) * 4;
})

// Gives the upper half of a number, with its sign.
//   In:  r3 the number
// (name unconfirmed)
H3_REPLACE_INT(8224DF70, high_short_get, {
    // The original leaves the number on the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    // Moving down 16 bits as a signed number keeps the sign
    return uint32_t(ctx.r3.s32 >> 16);
})

// Moves a 16-bit number to the upper half.
//   In:  r3 the number
// (name unconfirmed)
H3_REPLACE_INT(8224DF80, high_short_make, {
    // The original leaves the result on the stack
    Store32(ctx.r1.u32 - 16, ctx.r3.u32 << 16);
    return ctx.r3.u32 << 16;
})

// Turns a whole number into a float, and gives the float's raw bits.
//   In:  r3 the number
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_INT(8224DED8, int_to_real_bits, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Turn it into a float (Single rounds, because a float can't hold every large number), then take the raw bits
    const uint32_t bits = SingleBits(Single(double(ctx.r3.s32)));
    // The original leaves both on the stack
    Store32(ctx.r1.u32 - 12, ctx.r3.u32);
    Store32(ctx.r1.u32 - 16, bits);
    return bits;
})
