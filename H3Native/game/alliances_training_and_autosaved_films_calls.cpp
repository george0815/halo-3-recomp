// Functions for which sides are friends, for the hints of the training, for the strength of gravity, and for films that the game saves
// by itself.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208FCD0, string_begins_with);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(82119CD8, game_state_read_at_56);
H3_GAME_FUNCTION(82119D60, game_state_read_at_60);
H3_GAME_FUNCTION(8219F6E8, game_state_write_at_56);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E81D0, stored_file_get_ending);
H3_GAME_FUNCTION(821F7410, user_next_active_get);
H3_GAME_FUNCTION(822239F0, game_allegiance_set_pair);
H3_GAME_FUNCTION(82223BA0, game_allegiance_take_state);
H3_GAME_FUNCTION(822240A0, training_tips_update_and_save);
H3_GAME_FUNCTION(822260D0, player_training_take_state);
H3_GAME_FUNCTION(82226228, physics_constants_reset);
H3_GAME_FUNCTION(82226300, physics_constants_take_state);
H3_GAME_FUNCTION(822264B0, kill_trigger_volumes_take_state);
H3_GAME_FUNCTION(82228060, soft_surfaces_take_state);
H3_GAME_FUNCTION(82228998, autosaved_map_write_if_changed);
H3_GAME_FUNCTION(82228C40, stored_file_make_begin);
H3_GAME_FUNCTION(82228CC0, autosaved_rules_store);
H3_GAME_FUNCTION(822290F8, autosaved_files_make_room);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(823AD410, file_write_content_block);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(824F96C8, actors_note_alliance_change);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::game::state_pieces;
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
    // which sides are friends: {how many agreements, 20 bytes each, +324 and +356 tables with a bit for each pair}

    // Places in the game's memory
    constexpr uint32_t kAutosaveFolder = 0x8203E674;  // the folder for films that the game saves by itself
    constexpr uint32_t kBootsAllowed = 0x82809AC4;  // from this number on nobody can be thrown out for a while
}

// Takes the list of pictures out of those who get memory.
// (name unconfirmed)
H3_REPLACE_INT(82222DA0, picture_list_dispose, {
    Store32(kPictureStoreUser, 0);
    return ctx.r3.u32;
})

// Prepares the place for notes about the network.
//   Out: r3 = the address of it
// (name unconfirmed)
H3_REPLACE_INT(82222DB8, network_notes_begin, {
    constexpr uint32_t kPlace = 0x82A18D20;
    GuestFrame frame(ctx, base, 16);
    Store8(kPlace, 1);
    Call(ctx, base, memory_fill, kViewNotes, 0u, 0x30E80u);
    Store32(kViewNotesPlace, kViewNotes);
    return kViewNotes;
})

// Forgets everything about killing friends ("betrayals") and about throwing players out ("booting") when a new game begins to count.
// (name unconfirmed)
H3_REPLACE_INT(82222F78, betrayal_clear_all, {
    Store32(kLastBetrayal, 0);
    Store32(kLastBooting, 0);
    // When the two counts of online_activity_countdowns_update were looked at last
    Store32(kBetrayalCountdown, 0);
    Store32(kBootQuestionTime, 0);
    // One byte for each of the four users
    Store32(kBootIsAsked, 0);
    return ctx.r3.u32;
})

// Forgets the question whether to throw a player out, for all four users.
// (name unconfirmed)
H3_REPLACE_INT(82222FA0, betrayal_clear_question, {
    constexpr uint32_t kBootIsAskedOfSecond = 0x827E86DD, kBootIsAskedOfThird = 0x827E86DE, kBootIsAskedOfFourth = 0x827E86DF;
    Store32(kBootQuestionTime, 0);
    Store8(kBootIsAsked, 0);
    Store8(kBootIsAskedOfSecond, 0);
    Store8(kBootIsAskedOfThird, 0);
    Store8(kBootIsAskedOfFourth, 0);
    return ctx.r3.u32;
})

// Counts one more friend that a player of this console has killed ("betrayal"). After too many of them the others learn that this player
// betrays; the count goes down again with time (online_activity_countdowns_update).
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82222FC8, player_note_betrayal, {
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // In a film nobody does anything wrong any more
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // Which controller of this console has the player? NONE: somebody at another console plays them
    const uint32_t controller = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 52 + (player & 0xFFFF) * 4);
    const uint32_t betrayals = Call(ctx, base, game_state_read_at_56) + 1;
    Store32(kLastBetrayal, Call(ctx, base, system_milliseconds));
    // Too many: the mark is part of what all consoles know about a user (the "looks"), so send it to them
    if (!(ToReal(betrayals) < Real(kBetrayalsUntilBoot)) && controller != kNone)
    {
        Store8(kUserMark + controller * 28, 1);
        Call(ctx, base, user_send_looks, controller);
    }
    return Call(ctx, base, game_state_write_at_56, betrayals);
})

// Tells whether somebody may be thrown out now: the rules must allow it, this console must not have thrown out too many already, and the
// question must not have been closed a moment ago.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82223098, player_may_be_booted, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback))
    {
        uint32_t isAllowed = 1;
        // What kind of game is it? 1 is the campaign, 2 a multiplayer game
        if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
        {
            const uint32_t rules = RulesOfMatch(ctx);
            isAllowed = (uint32_t(Load16(rules + 300)) >> 1) & 1;
        }
        if (True(isAllowed))
        {
            // How many were thrown out from here lately
            const uint32_t boots = Call(ctx, base, game_state_read_at_60);
            // The time stands there for 10 seconds after somebody closed the question without throwing anybody out
            if (int32_t(boots) <= int32_t(Load32(kBootsAllowed)) && int32_t(Load32(kBootQuestionTime)) <= 0)
                return 1;
        }
    }
    return 0;
})

// Takes a piece of the game state for which sides are friends.
//   Out: r3 = where it is
H3_REPLACE_INT(82223168, game_allegiance_initialize, {
    constexpr uint32_t kName = 0x820012E8, kTaken = 0x82783018;
    GuestFrame frame(ctx, base, 16);
    const uint32_t allegiance = Call(ctx, base, game_allegiance_take_state, kTaken, kName, 0u, 388u);
    Store32(tls::kAllegiances + Load32(ctx.r13.u32), allegiance);
    // No agreements yet
    Call(ctx, base, memory_fill, allegiance, 0u, 388u);
    return allegiance;
})

// Forgets all agreements; at first each of the 16 sides is only its own friend.
//   Out: r3 = where the state is
H3_REPLACE_INT(822231C0, game_allegiance_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kSides = 16, kBytes = 388;
    // The marks for friends (+356): a row of 16 bits for each side
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kAllegiances), 0u, kBytes);
    for (uint32_t side = 0; side < kSides; ++side)
    {
        const uint32_t bit = side * kSides + side, word = TlsSlot(ctx, tls::kAllegiances) + 356 + bit / 32 * 4;
        Store32(word, ShiftBit(bit % 32) | Load32(word));
    }
    return TlsSlot(ctx, tls::kAllegiances);
})

// Makes two sides friends. If there is an agreement between them already, it is written anew.
//   In:  r3 oneSide
//        r4 oneMayBreak: (bool) it ends when that side is hurt
//        r5 otherSide
//        r6 otherMayBreak: (bool) it ends when the other side is hurt
//        r7 threshold: how much harm it takes
//        r8 decay: how fast harm is forgotten
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822233A0, game_allegiance_add, {
    const uint32_t oneSide = ctx.r3.u32, oneMayBreak = ctx.r4.u32, otherSide = ctx.r5.u32, otherMayBreak = ctx.r6.u32, threshold = ctx.r7.u32;
    const uint32_t decay = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr int32_t kMost = 16;
    // Only the leading console makes agreements; the others get them from there
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return oneSide;
    // The list {how many, .., +4 the agreements: {the two sides, +4 threshold, +6 decay, +8 may break (two bytes), +10 broken, +11 changed,
    // +12 harm}}
    const uint32_t list = TlsSlot(ctx, tls::kAllegiances);
    const auto Agreement = [&](uint32_t which) { return list + 4 + which * 20; };
    // Is there an agreement of these two already? It doesn't matter which side stands first
    const auto IsBetween = [&](uint32_t which, uint32_t one, uint32_t other)
    {
        return SignedShort(Agreement(which)) == one && SignedShort(Agreement(which) + 2) == other;
    };
    const int32_t count = Short(list);
    uint32_t index = 0;
    while (int32_t(index) < count && !IsBetween(index, oneSide, otherSide) && !IsBetween(index, otherSide, oneSide))
        ++index;
    // A new one, if there is room for it
    if (int32_t(index) >= count && count < kMost)
    {
        index = uint32_t(count);
        Store16(list, index + 1);
    }
    if (int32_t(index) >= Short(list))
        return oneSide;
    const uint32_t agreement = Agreement(index);
    Store16(agreement, oneSide);
    Store16(agreement + 2, otherSide);
    Store16(agreement + 4, threshold);
    Store16(agreement + 6, decay);
    Store8(agreement + 8, oneMayBreak);
    Store8(agreement + 9, otherMayBreak);
    Store32(agreement + 12, 0);
    // "Broken", so that the next function sees a change and writes the tables
    Store8(agreement + 10, 1);
    const uint32_t last = Call(ctx, base, game_allegiance_set_pair, agreement, 0u, 0u, 0u);
    Store8(agreement + 11, 0);
    return last;
})

// Ends the agreement between two sides.
//   In:  r3 side1: the one side
//        r4 side2: the other side
//   Out: r3 = 1 if there was one
H3_REPLACE_INT(822234F0, ai_allegiance_remove, {
    const uint32_t side1 = ctx.r3.u32, side2 = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kAgreementBytes = 20;
    // Only the leading console ends agreements
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    const uint32_t list = TlsSlot(ctx, tls::kAllegiances);
    for (int32_t i = 0; i < Short(list); ++i)
    {
        // It doesn't matter which side stands first
        const uint32_t agreement = list + 4 + uint32_t(i) * kAgreementBytes, first = SignedShort(agreement), second = SignedShort(agreement + 2);
        if (!(first == side1 && second == side2) && !(first == side2 && second == side1))
            continue;
        // They aren't friends any more, and the agreement is gone: the last one takes its place
        Call(ctx, base, game_allegiance_set_pair, agreement, 1u, 1u, 0u);
        const int32_t last = Short(list) - 1;
        Store16(list, uint32_t(last));
        if (last > i)
            Copy(agreement, list + 4 + uint32_t(last) * kAgreementBytes, kAgreementBytes);
        return 1;
    }
    return 0;
})

// Notes for a pair of sides whether they are friends, in both directions, and tells the artificial intelligence.
//   In:  r3 the agreement: {side 1, +2 side 2, .., +10 it is broken, +11 it has changed}
//        r4 isBroken: 1 if they fight each other now
//        r5 isRemoved: 1 if the agreement ends
//        r6 tellsFriends: 1 if the friends of the player change sides as well
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822239F0, game_allegiance_set_pair, {
    const uint32_t agreement = ctx.r3.u32, isBroken = ctx.r4.u32, isRemoved = ctx.r5.u32, tellsFriends = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Nothing to do if it is as it was
    if (!True(isRemoved) && Load8(agreement + 10) == uint8_t(isBroken))
        return agreement;
    Store8(agreement + 10, isBroken);

    // The tables have room for 16 sides: a row for each, with one bit for each other side
    constexpr int32_t kMostSides = 16;
    const auto Mark = [&](uint32_t table, uint32_t rowAt, uint32_t columnAt, bool isSet)
    {
        const uint32_t pair = (SignedShort(rowAt) << 4) + SignedShort(columnAt);
        const uint32_t word = table + (uint32_t(int32_t(pair) >> 5) << 2), bit = ShiftBit(pair & 31);
        Store32(word, isSet ? Load32(word) | bit : Load32(word) & ~bit);
    };
    const uint32_t oneSide = agreement, otherSide = agreement + 2;
    if (Short(oneSide) < kMostSides && Short(otherSide) < kMostSides)
    {
        // Each pair stands in a table twice, as (first, second) and as (second, first)
        const auto MarkPair = [&](uint32_t table, bool isSet)
        {
            Mark(table, oneSide, otherSide, isSet);
            Mark(table, otherSide, oneSide, isSet);
        };
        // The first table says that there is an agreement, the second that the two are friends now. An agreement can be there and broken
        MarkPair(TlsSlot(ctx, tls::kAllegiances) + 324, !True(isRemoved));
        MarkPair(TlsSlot(ctx, tls::kAllegiances) + 356, !True(isBroken));
    }

    // Tell the characters of both sides
    Store8(agreement + 11, 1);
    return Call(ctx, base, actors_note_alliance_change, SignedShort(oneSide), SignedShort(otherSide), isBroken, isRemoved, tellsFriends);
})

// Takes a piece of the game state for which sides are friends.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82223BA0, game_allegiance_take_state, {
    constexpr uint32_t kGameStateSetGameAllegianceGlobals = 0x82223158;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kAllegiances, kGameStateSetGameAllegianceGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82223C40, game_allegiance_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_allegiance_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82223C58, game_allegiance_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kAllegiances + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Notes how often something has failed, 0 to 3. The two bits of this number stand in two rows of 64 bits each: the low bit in the first,
// the high bit in the second.
//   In:  r3 the rows; the second begins at +8
//        r4 index: which thing
//        r5 count: how often
// (name unconfirmed)
H3_REPLACE_INT(82223D60, failure_count_set, {
    const uint32_t rows = ctx.r3.u32, index = ctx.r4.u32, count = ctx.r5.u32;
    // Which 4 bytes of the row; the lowest 5 bits of the index say which bit in them
    const uint32_t place = rows + (uint32_t(int32_t(index) >> 5) << 2), bit = ShiftBit(index & 0x1F);
    const auto NoteBit = [&](uint32_t at, uint32_t isSet) { Store32(at, isSet != 0 ? Load32(at) | bit : Load32(at) & ~bit); };
    NoteBit(place, count & 1);
    NoteBit(place + 8, count >> 1 & 1);
    return ctx.r3.u32;
})

// Takes a piece of the game state for the hints of the training.
//   Out: r3 = where it is
H3_REPLACE_INT(82223DC8, player_training_initialize, {
    constexpr uint32_t kSecondName = 0x8203B204, kName = 0x8203E608, kTaken = 0x82783024;
    GuestFrame frame(ctx, base, 16);
    const uint32_t training = Call(ctx, base, player_training_take_state, kTaken, kName, kSecondName, 2136u);
    Store32(tls::kPlayerTraining + Load32(ctx.r13.u32), training);
    return training;
})

// Forgets all hints when a level begins.
//   Out: r3 = where the state is
H3_REPLACE_INT(82223E18, player_training_initialize_for_new_map, {
    constexpr uint32_t kSize = 2136, kUsers = 4, kUserSize = 532, kHintNow = 148;
    GuestFrame frame(ctx, base, 16);
    const auto Training = [&] { return TlsSlot(ctx, tls::kPlayerTraining); };
    Call(ctx, base, memory_fill, Training(), 0u, kSize);
    Store8(Training() + 2133, 1);
    // No user sees a hint
    for (uint32_t user = 0; user < kUsers; ++user)
        Store32(Training() + kHintNow + user * kUserSize, kNone);
    Store32(Training() + 2128, 0);
    Store8(Training() + 2132, 0);
    return Training();
})

// Takes the hints away when a level ends.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82223E88, player_training_dispose_from_old_map, {
    return Call(ctx, base, training_tips_update_and_save, 1u);
})

// Shows all users of this console how to do something, such as jumping.
//   In:  r3 kind: what to show: 0 the flashlight, 1 crouching, 2 sneaking up, 4 jumping
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822242A0, player_training_activate, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kUsers = 4, kTrainingBytes = 532;
    // Which is the first of the four users who has a player? If nobody plays at this console, there is nothing to show
    const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 4;
    uint32_t user = 0;
    while (user < kUsers && Load32(players + user * 4) == kNone)
        ++user;
    if (user == kUsers)
        return kNone;
    // Ask for it in the memory of each user who plays: the display shows a hint for each of these bits
    for (; user != kNone; user = Call(ctx, base, user_next_active_get, user))
    {
        const uint32_t training = TlsSlot(ctx, tls::kPlayerTraining) + user * kTrainingBytes;
        Store8(training + 476, Load8(training + 476) | ShiftBit(kind));
    }
    return user;
})

// Takes a piece of the game state for the hints of the training.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822260D0, player_training_take_state, {
    constexpr uint32_t kGameStateSetPlayerTrainingGlobals = 0x82223D50;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayerTraining, kGameStateSetPlayerTrainingGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82226170, player_training_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, player_training_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82226188, player_training_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPlayerTraining + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the numbers of the physics, and fills in the usual ones.
//   Out: r3 = where it is
H3_REPLACE_INT(822261B8, physics_constants_initialize, {
    constexpr uint32_t kName = 0x82001E50, kTaken = 0x82783034;
    GuestFrame frame(ctx, base, 16);
    const uint32_t constants = Call(ctx, base, physics_constants_take_state, kTaken, kName, 0u, 32u);
    Store32(tls::kPhysicsConstants + Load32(ctx.r13.u32), constants);
    Call(ctx, base, physics_constants_reset);
    return constants;
})

// Forgets where the numbers of the physics are.
H3_REPLACE_INT(82226208, physics_constants_dispose, {
    Store32(tls::kPhysicsConstants + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Sets the numbers of the physics back for a new level.
//   In:  r3 given: isn't used; it is given back
H3_REPLACE_INT(82226220, physics_constants_initialize_for_new_map, {
    const uint32_t given = ctx.r3.u32;
    Call(ctx, base, physics_constants_reset);
    return given;
})

// Sets the numbers of the physics to the usual ones, such as gravity: {gravity, +4 a factor for it, +8 the factor for small particles,
// +12 a direction, +24 .., +28 the cosine of an angle}.
//   In:  r3 given: isn't used; it is given back
// (name unconfirmed)
H3_REPLACE_INT(82226228, physics_constants_reset, {
    constexpr uint32_t kGravity = 0x82035894, kParticleGravityFactor = 0x8203589C, kZeroY = 0x8203AA94, kZeroZ = 0x8203AA98,
        kSteepestAngle = 0x82783030;
    const uint32_t given = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double particleFactor = Real(kParticleGravityFactor);
    const double one = Real(kOne);
    const double angle = Real(kSteepestAngle);
    // 4.17 world units per second, each second
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants), Real(kGravity));
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 4, one);
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 8, particleFactor);
    // No direction: (0, 0, 0)
    Store32(TlsSlot(ctx, tls::kPhysicsConstants) + 24, 0);
    Store32(TlsSlot(ctx, tls::kPhysicsConstants) + 12, Load32(kZeroVector));
    Store32(TlsSlot(ctx, tls::kPhysicsConstants) + 16, Load32(kZeroY));
    Store32(TlsSlot(ctx, tls::kPhysicsConstants) + 20, Load32(kZeroZ));
    // 0.61, which is 35 degrees; its cosine is kept
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = ctx.f1.f64;
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 28, Single(cosine));
    return given;
})

// Takes a piece of the game state for the numbers of the physics.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82226300, physics_constants_take_state, {
    constexpr uint32_t kGameStateSetPhysicsConstants = 0x822261A8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPhysicsConstants, kGameStateSetPhysicsConstants);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822263A0, physics_constants_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, physics_constants_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822263B8, physics_constants_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPhysicsConstants + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the places that kill.
//   Out: r3 = where it is
H3_REPLACE_INT(822263E8, kill_trigger_volumes_initialize, {
    constexpr uint32_t kName = 0x8203E630, kTaken = 0x82783040;
    GuestFrame frame(ctx, base, 16);
    const uint32_t volumes = Call(ctx, base, kill_trigger_volumes_take_state, kTaken, kName, 0u, 48u);
    Store32(tls::kKillVolumes + Load32(ctx.r13.u32), volumes);
    // The byte behind the bits of all places
    Store8(volumes + 44, 0);
    return volumes;
})

// Forgets where the state of the places that kill is.
H3_REPLACE_INT(82226438, kill_trigger_volumes_dispose, {
    Store32(tls::kKillVolumes + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Switches all places that kill on for a new level.
//   Out: r3 = where the state is
H3_REPLACE_INT(82226450, kill_trigger_volumes_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kKillVolumes), 0u, 44u);
    Store8(TlsSlot(ctx, tls::kKillVolumes) + 44, 1);
    return TlsSlot(ctx, tls::kKillVolumes);
})

// Notes that the places that kill don't belong to a level any more.
H3_REPLACE_INT(82226498, kill_trigger_volumes_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kKillVolumes) + 44, 0);
    return ctx.r3.u32;
})

// Takes a piece of the game state for the places that kill.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822264B0, kill_trigger_volumes_take_state, {
    constexpr uint32_t kGameStateSetKillTriggerVolumeState = 0x822263D8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kKillVolumes, kGameStateSetKillTriggerVolumeState);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82226550, kill_trigger_volumes_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, kill_trigger_volumes_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82226568, kill_trigger_volumes_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kKillVolumes + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Makes the object for a sky of the level, if it is a piece of scenery and isn't there yet.
//   In:  r3 index: which sky
//   Out: r3 = the object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82226588, sky_make_object, {
    const uint32_t index = ctx.r3.u32;
    GuestFrame frame(ctx, base, 432);
    const uint32_t skies = Load32(Load32(kScenario) + 52);
    const uint32_t offset = index * 20;
    const uint32_t sky = skies + offset;
    // 20 bytes for each sky: {the kind of tag and the tag, +16 the number of its name, +18 where it is seen}. The kind must be "scen"
    if (Load32(sky) != 0x7363656E)
        return kNone;
    const uint32_t tag = Load32(sky + 12);
    // The description of the new object
    Store16(frame.Address(340), 0);
    Store8(frame.Address(347), 0);
    Call(ctx, base, object_description_begin, frame.Address(0), tag, kNone, 0u);
    Store16(frame.Address(8), kNone);
    // {+4 which place of the level it comes from, +10 the type of object (6 scenery), +11 from which list (4 the skies)}
    Store32(frame.Address(4), index);
    Store8(frame.Address(10), 6);
    Store8(frame.Address(11), 4);
    // A sky is made only once
    const uint32_t isThere = Call(ctx, base, object_find_by_placement, frame.Address(4));
    if (isThere != kNone)
        return kNone;
    Store32(frame.Address(24), Load32(frame.Address(24)) | 64);
    const uint32_t object = Call(ctx, base, object_new, frame.Address(0));
    if (object == kNone)
        return object;
    const uint32_t nameIndex = Load16(sky + 16);
    // It has no name: done
    if (nameIndex == 0xFFFF)
        return object;
    if (int16_t(nameIndex) >= 0 && int16_t(nameIndex) < int32_t(Load32(Load32(kScenario) + 176)))
        Store32((Signed16(nameIndex) << 2) + TlsSlot(ctx, tls::kNamedObjects), object);
    // Objects with a name can be found by scripts: the list knows the object, and the object knows its name
    Store16(Data(ctx, object) + 156, Load16(sky + 16));
    return object;
})

// Takes a piece of the game state for the soft ceilings.
//   Out: r3 = where it is
H3_REPLACE_INT(822268A8, soft_surfaces_initialize, {
    constexpr uint32_t kName = 0x8203E654, kTaken = 0x82783050;
    GuestFrame frame(ctx, base, 16);
    const uint32_t surfaces = Call(ctx, base, soft_surfaces_take_state, kTaken, kName, 0u, 16u);
    Store32(tls::kSoftSurfaces + Load32(ctx.r13.u32), surfaces);
    return surfaces;
})

// Notes that no soft ceiling is near any of the four users.
H3_REPLACE_INT(822268F0, soft_surfaces_initialize_for_new_map, {
    Store32(TlsSlot(ctx, tls::kSoftSurfaces), kNone);
    Store32(TlsSlot(ctx, tls::kSoftSurfaces) + 4, kNone);
    Store32(TlsSlot(ctx, tls::kSoftSurfaces) + 8, kNone);
    Store32(TlsSlot(ctx, tls::kSoftSurfaces) + 12, kNone);
    return ctx.r3.u32;
})

// Takes a piece of the game state for the soft ceilings.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82228060, soft_surfaces_take_state, {
    constexpr uint32_t kGameStateSetSoftSurfaceGlobals = 0x82226898;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kSoftSurfaces, kGameStateSetSoftSurfaceGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82228100, soft_surfaces_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, soft_surfaces_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82228118, soft_surfaces_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kSoftSurfaces + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Opens a file to write something into it; if it isn't there, its folder and the file are made first. Notes at +272 whether it worked.
//   In:  r3 the work; begins with the file
//        r4 the path
// (name unconfirmed)
H3_REPLACE_INT(82228138, stored_work_open_file, {
    const uint32_t work = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, file_reference_make, work, path, 0u);
    const uint32_t isThere = Call(ctx, base, file_exists, work);
    if (True(isThere))
    {
        // The original asks here once more whether the file is there; the answer is always yes
        const uint32_t isOpen = Call(ctx, base, file_open, work, 2u, frame.Address(0));
        if (True(isOpen))
        {
            Store8(work + 272, 1);
            return work;
        }
        Store8(work + 272, 0);
        return work;
    }
    // A new file: its folder first
    Call(ctx, base, folder_make_all, work);
    const uint32_t isMade = Call(ctx, base, file_create, work);
    if (True(isMade))
    {
        const uint32_t isOpenToo = Call(ctx, base, file_open, work, 2u, frame.Address(0));
        if (True(isOpenToo))
        {
            Store8(work + 272, 1);
            return work;
        }
    }
    Store8(work + 272, 0);
    return work;
})

// Tells whether one of two tasks of a work with stored files still runs.
//   In:  r3 the work
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822281D0, stored_work_is_running, {
    const uint32_t work = ctx.r3.u32;
    const uint32_t state1 = SignedShort(work + 622);
    if (!(state1 == 1 || state1 == 2 || state1 == 3))
    {
        const uint32_t state2 = SignedShort(work + 598);
        if (!(state2 == 1 || state2 == 2 || state2 == 3))
            return 0;
    }
    return 1;
})

// Makes the folder for films that the game saves by itself ("cache1:\\autosave").
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82228248, autosaved_films_initialize, {
    constexpr uint32_t kCopyIsBusy = 0x827E8928;
    GuestFrame frame(ctx, base, 288);
    const uint32_t folder = Call(ctx, base, file_reference_make, frame.Address(0), kAutosaveFolder, 1u);
    const uint32_t isMade = Call(ctx, base, folder_make_all, folder);
    // The byte in front of the names for the film that a player keeps (screen of the films); nothing is copied yet
    Store8(kCopyIsBusy, 0);
    return isMade;
})

// Makes room for the film of a new game: throws old files away, and in a multiplayer game writes the rules and the map next to it.
//   In:  r3 given: isn't used; it is given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82228288, autosaved_films_initialize_for_new_map, {
    const uint32_t given = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1472);
    constexpr uint32_t kMultiplayer = 2, kMainMenu = 3, kLeftOvers = 0x8203E68C;  // the last one: the text that says which files to look for
    // Does a game run at all? In the main menu, and a second time, nothing is done
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || (Load8(game) == 0 && Load8(game + 1) == 0) || Load32(game + 16) == kMainMenu || Load8(kLevelIsKept) != 0)
        return given;
    // Files that were left over from before
    const uint32_t folder = frame.Address(272), search = frame.Address(544), file = frame.Address(0);
    Call(ctx, base, file_reference_make, folder, kAutosaveFolder, 1u);
    Call(ctx, base, file_search_begin, search, 0u, folder, kLeftOvers);
    while (True(Call(ctx, base, file_search_next, search, file, 0u)))
        Call(ctx, base, file_delete, file);
    Call(ctx, base, file_search_end, search);
    // Room on the hard disk for a film. While a film plays, only if somebody watches it
    uint32_t last = 0;
    if (!True(Call(ctx, base, game_is_playback)) || True(last = Call(ctx, base, film_is_watched)))
        last = Call(ctx, base, autosaved_files_make_room, 2u);
    // A multiplayer game is written down from the beginning
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
        return last;
    last = Call(ctx, base, forge_is_running);
    if (True(last))
        return last;
    Call(ctx, base, autosaved_files_make_room, 0u);
    Call(ctx, base, autosaved_rules_store);
    Call(ctx, base, autosaved_files_make_room, 1u);
    return Call(ctx, base, autosaved_map_write_if_changed);
})

// Tells by the name of a file whether the game has saved it by itself, and whether it is of the wanted kind.
//   In:  r3 kind: 0 to 13 one kind, 14 any, 15 any kind of rules
//        r4 the file
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82228790, stored_file_name_is_of_kind, {
    const uint32_t kind = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1072);
    constexpr uint32_t kPlace = 0x8203E688, kKinds = 14, kAnyKind = 14, kAnyRules = 15, kFirstRules = 1, kLastRules = 9, kTextBytes = 256;
    // Take the name and the ending apart
    const uint32_t ending = frame.Address(0), name = frame.Address(256), nameRead = frame.Address(512), endingRead = frame.Address(768);
    Store8(name, 0);
    Store8(ending, 0);
    Call(ctx, base, file_reference_get_path, file, 4u, nameRead);
    Call(ctx, base, file_reference_get_path, file, 8u, endingRead);
    Call(ctx, base, csstrncpy, name, nameRead, kTextBytes);
    Store8(name + kTextBytes - 1, 0);
    Call(ctx, base, csstrncpy, ending, endingRead, kTextBytes);
    Store8(ending + kTextBytes - 1, 0);
    // Its name has to begin in the way that all such files do, and its ending must be that of the kind
    const uint32_t isAutosaved = Call(ctx, base, string_begins_with, name, kPlace);
    const auto HasEndingOf = [&](uint32_t first, uint32_t last)
    {
        for (uint32_t i = first; i <= last; ++i)
        {
            const uint32_t wanted = Call(ctx, base, stored_file_get_ending, i, 1u);
            if (Call(ctx, base, game_strncmp, ending, wanted, kTextBytes) == 0)
                return true;
        }
        return false;
    };
    // Two numbers above the kinds stand for "any of them" and "any rules"
    bool isKind = false;
    if (kind < kKinds)
        isKind = HasEndingOf(kind, kind);
    else if (kind == kAnyKind)
        isKind = HasEndingOf(0, kKinds - 1);
    else if (kind == kAnyRules)
        isKind = HasEndingOf(kFirstRules, kLastRules);
    return True(isAutosaved) && isKind ? 1 : 0;
})

// Fills in the frame of a file for a changed map: the head, the map itself, and the end.
//   In:  r3 file: the memory for it
// (name unconfirmed)
H3_REPLACE_INT(82228BA0, stored_map_file_make, {
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, stored_file_make_begin, file);
    Call(ctx, base, map_variant_construct, file + 328);
    // "mapv", its size and version
    Store32(file + 312, 0x6D617076);
    Store32(file + 316, 0xE0A0);
    Store16(file + 322, 1);
    Store16(file + 320, 12);
    Store16(file + 57824, 1);
    Store16(file + 57826, 1);
    // "_eof", the end
    Store32(file + 57816, 0x5F656F66);
    Store32(file + 57820, 17);
    Store32(file + 57828, 0);
    Store8(file + 57832, 0);
    return file;
})

// Fills in the beginning of a stored file: the mark "_blf", its size and version, and an empty description.
//   In:  r3 file: the memory for it
// (name unconfirmed)
H3_REPLACE_INT(82228C40, stored_file_make_begin, {
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Every block begins with {its name in 4 letters, +4 its size, +8 and +10 its version}
    Store32(file, 0x5F626C66);
    Store32(file + 4, 48);
    Store16(file + 8, 1);
    Store16(file + 10, 2);
    // Whoever reads this as (0xFE, 0xFF) sees that the bytes are the other way round
    Store16(file + 12, 0xFFFFFFFE);
    // Begin with everything 0
    Call(ctx, base, memory_fill, file + 14, 0u, 32u);
    Store8(file + 46, 0);
    Store8(file + 47, 0);
    Call(ctx, base, file_write_content_block, file + 48);
    return file;
})
