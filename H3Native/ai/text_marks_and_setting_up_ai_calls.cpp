// Functions that read marks such as <br> in the menus' texts, and functions that set up and clear the computer players for the program,
// a map and a part of a map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/all_actors.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820A9C00, ai_objectives_initialize_for_new_map);
H3_GAME_FUNCTION(820ADB80, actor_has_free_unit);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C8A60, map_place_find_on_ground);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820D3430, ai_groups_leave_parts_of_level);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821F0AC0, ai_erase_list_sort);
H3_GAME_FUNCTION(82286F08, hash_table_clear);
H3_GAME_FUNCTION(82286FB0, hash_table_relocate);
H3_GAME_FUNCTION(82353AC8, vehicle_get_turret_physics_state);
H3_GAME_FUNCTION(823542A0, vehicle_auto_turret);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235DD08, object_add_velocity);
H3_GAME_FUNCTION(824F70F8, text_tag_get_alignment);
H3_GAME_FUNCTION(824F7BE0, ai_state_initialize);
H3_GAME_FUNCTION(824F80C0, ai_erase_all);
H3_GAME_FUNCTION(824FAB48, slot_112_state_allocate);
H3_GAME_FUNCTION(824FAC30, ai_player_states_initialize);
H3_GAME_FUNCTION(824FB770, slot_388_state_allocate);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(824FD620, actors_initialize);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(824FF238, actor_create);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82500AB8, actor_update_after_teleport);
H3_GAME_FUNCTION(82501C08, actor_forget_points);
H3_GAME_FUNCTION(82501E30, actor_forget_ways);
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);
H3_GAME_FUNCTION(82502798, actor_prepare_death);
H3_GAME_FUNCTION(82504EE8, actor_begin_at_place);
H3_GAME_FUNCTION(82505838, slot_524_state_allocate);
H3_GAME_FUNCTION(8250CB50, reference_frames_begin_new_part);
H3_GAME_FUNCTION(82512250, slot_732_state_allocate);
H3_GAME_FUNCTION(82515070, actor_leave_seat_for_player);
H3_GAME_FUNCTION(82523218, vocalization_timers_allocate);
H3_GAME_FUNCTION(825245B8, swarms_dispose_from_old_map);
H3_GAME_FUNCTION(82524810, swarm_new_creature);
H3_GAME_FUNCTION(82528368, swarm_spawners_allocate);
H3_GAME_FUNCTION(82528440, spawner_globals_allocate);
H3_GAME_FUNCTION(8252A348, behaviors_initialize);
H3_GAME_FUNCTION(8254A2F0, squads_initialize_for_new_map);
H3_GAME_FUNCTION(8254A6E8, actor_place_initialize);
H3_GAME_FUNCTION(8254CA40, squad_update_state);
H3_GAME_FUNCTION(8254D880, squad_let_sleep);
H3_GAME_FUNCTION(8254E810, squad_iterator_next_2);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(8255AC80, flock_directions_initialize);
H3_GAME_FUNCTION(8255AEC0, flocks_delete_animals);
H3_GAME_FUNCTION(8255B108, flock_new);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8257F628, page_tag_get_text);
H3_GAME_FUNCTION(8257F7D0, page_tag_get_number);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr
H3_GAME_FUNCTION(8258F740, game_wcsnicmp);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::game::state_pieces;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kSquads = 132;

    // Places in the game's memory
    constexpr uint32_t kNoName = 0x820009C0;  // an empty name
    constexpr uint32_t kUpwards = 0x82022DBC;  // 0.1: a small way up
    constexpr uint32_t kBehaviorChildren = 0x82023238;  // the children of each group, ten for each
    constexpr uint32_t kPartOfSecond = 0x820242D8;  // 2.0: what part of a second it is
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the second number of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;  // the third one
    constexpr uint32_t kLineBreaks = 0x82057078;  // two new lines
    constexpr uint32_t kSecondBreak = 0x8205707A;  // the second one
    constexpr uint32_t kBreaksEnd = 0x8205707C;  // the end of the text
    constexpr uint32_t kFaceWord = 0x820571D8;  // face
    constexpr uint32_t kColorWord = 0x820571F4;  // argb
    constexpr uint32_t kAlignWord = 0x82057210;  // align
    constexpr uint32_t kLeftWord = 0x8205721C;  // left
    constexpr uint32_t kCenterWord = 0x82057228;  // center
    constexpr uint32_t kRightWord = 0x82057238;  // right
    constexpr uint32_t kCompareByTime = 0x824F82C8;  // the function that compares two of the list
    constexpr uint32_t kAiCurrentSquad = 0x82897E1C;  // the squad that is being worked on

    using namespace h3::native::ai::all_actors;
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824F7600, do_nothing_7600, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824FA47C, do_nothing_a47c, {
    return ctx.r3.u32;
})

// Makes room for data in the state of the game, and puts its address into the thread's slot 112.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824FAB48, slot_112_state_allocate, {
    constexpr uint32_t kGameStateSetAiGlobals = 0x824F71C8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kAiGlobals, kGameStateSetAiGlobals);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(824FABE8, state_allocate_unnamed_fabe8, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, slot_112_state_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 112.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(824FAC00, slot_112_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kAiGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, value);
})

// Makes room for data in the state of the game, and puts its address into the thread's slot 388.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824FB770, slot_388_state_allocate, {
    constexpr uint32_t kGameStateSetAiPlayerStateGlobals = 0x824FAC20;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kAiPlayerStates, kGameStateSetAiPlayerStateGlobals);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(824FB810, state_allocate_unnamed_fb810, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, slot_388_state_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 388.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(824FB828, slot_388_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kAiPlayerStates + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Gives back the piece of the game's state in the thread's slot 148.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(824FD5D8, slot_148_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kCommandScripts + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(824FD740, do_nothing_d740, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825008B4, do_nothing_08b4, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82501730, do_nothing_1730, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 92.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82505818, slot_92_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kActors + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Makes room for data in the state of the game, and puts its address into the thread's slot 524.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82505838, slot_524_state_allocate, {
    constexpr uint32_t kGameStateSetAiReferenceFrame = 0x824FD610;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kReferenceFrames, kGameStateSetAiReferenceFrame);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(825058D8, state_allocate_unnamed_058d8, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, slot_524_state_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 524.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825058F0, slot_524_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kReferenceFrames + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Gives back the piece of the game's state in the thread's slot 576.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825059B8, slot_576_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kActorFiringPositions + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Reads a mark in a text that stands for a new part: two new lines, and how the text stands.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6A20, text_tag_parse_paragraph, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // The end of the tag.
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    if (end == 0)
        return 0;
    // It stands for two new lines, if they fit
    const uint32_t lineBreaks = Load16(kLineBreaks);
    const uint32_t secondBreak = Load16(kSecondBreak);
    const uint32_t breaksEnd = Load16(kBreaksEnd);
    Store16(frame.Address(0), lineBreaks);
    Store16(frame.Address(2), secondBreak);
    Store16(frame.Address(4), breaksEnd);
    if (int32_t(room) < 2)
        return 0;
    Store16(lettersAt, lineBreaks);
    Store16(lettersAt + 2, secondBreak);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 2);
    const uint32_t alignment = Call(ctx, base, text_tag_get_alignment, text, frame.Address(0));
    // Write the sign for this alignment into the text.
    if (!True(alignment) || int32_t(room) <= 2)
        return 1;
    const uint32_t howItStands = Load32(frame.Address(0));
    switch (howItStands)
    {
    case 0:
        // Letters from 0xE405 on aren't shown, but tell the drawing: to the left, to the right, in the middle
        Store16(lettersAt + 4, 0xFFFFE405);
        break;
    case 1:
        Store16(lettersAt + 4, 0xFFFFE406);
        break;
    case 2:
        Store16(lettersAt + 4, 0xFFFFE407);
        break;
    }
    // So there is one sign more
    Store32(countAt, Load32(countAt) + 1);
    return 1;
})

// Reads a mark in a text that ends a part: back to the usual place, and two new lines.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6B28, text_tag_parse_paragraph_end, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    // The mark goes up to its ">" (62)
    if (end == 0 || int32_t(room) < 3)
        return 0;
    // A sign that isn't shown: back to how the text stood before
    Store16(lettersAt, 0xFFFFE40A);
    Store16(lettersAt + 2, 10);
    Store16(lettersAt + 4, 10);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 3);
    return 1;
})

// Reads a mark in a text that begins a new line, and how that line stands.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6BD0, text_tag_parse_line, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // The mark goes up to its ">" (62)
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    if (end == 0 || int32_t(room) < 1)
        return 0;
    Store16(lettersAt, 10);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 1);
    // Does the mark say how the line stands?
    const uint32_t alignment = Call(ctx, base, text_tag_get_alignment, text, frame.Address(0));
    if (!True(alignment) || int32_t(room) <= 1)
        return 1;
    const uint32_t howItStands = Load32(frame.Address(0));
    switch (howItStands)
    {
    case 0:
        // Then a sign that isn't shown: to the left, to the right, in the middle
        Store16(lettersAt + 2, 0xFFFFE405);
        break;
    case 1:
        Store16(lettersAt + 2, 0xFFFFE406);
        break;
    case 2:
        Store16(lettersAt + 2, 0xFFFFE407);
        break;
    }
    Store32(countAt, Load32(countAt) + 1);
    return 1;
})

// Reads a mark in a text that ends a line with its own place.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6CA8, text_tag_parse_line_end, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    // The mark goes up to its ">" (62)
    if (end == 0 || int32_t(room) < 2)
        return 0;
    // A sign that isn't shown: back to how the text stood before
    Store16(lettersAt, 0xFFFFE40A);
    Store16(lettersAt + 2, 10);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 2);
    return 1;
})

// Reads a mark in a text that chooses one of the eleven kinds of letters, by its name.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6D48, text_tag_parse_font, {
    constexpr uint32_t kFont0Name = 0x820570AC, kFont1Name = 0x820570C0, kFont2Name = 0x820570D4, kFont3Name = 0x820570E0, kFont4Name = 0x820570F8,
        kFont5Name = 0x82057110, kFont6Name = 0x82057144, kFont7Name = 0x82057174, kFont8Name = 0x82057198, kFont9Name = 0x820571B0,
            kFont10Name = 0x820571C4;
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 336);
    // The end of the tag.
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    if (end == 0)
        return 0;
    // The names of the eleven kinds of letters, in the order of their numbers
    Store16(frame.Address(64), 0);
    Store32(frame.Address(40), kFont6Name);
    Store32(frame.Address(44), kFont7Name);
    Store32(frame.Address(48), kFont8Name);
    Store32(frame.Address(52), kFont9Name);
    Store32(frame.Address(56), kFont10Name);
    Store32(frame.Address(16), kFont0Name);
    Store32(frame.Address(20), kFont1Name);
    Store32(frame.Address(24), kFont2Name);
    Store32(frame.Address(28), kFont3Name);
    Store32(frame.Address(32), kFont4Name);
    Store32(frame.Address(36), kFont5Name);
    Call(ctx, base, memory_fill, frame.Address(66), 0u, 30u);
    const uint32_t hasFace = Call(ctx, base, page_tag_get_text, text, kFaceWord, frame.Address(96), 64u);
    uint32_t isKnown = 0;
    if (True(hasFace))
    {
        uint32_t nameAt = frame.Address(16);
        // Look for the font with that name.
        for (uint32_t font = 0; font < 11; ++font)
        {
            const uint32_t difference = Call(ctx, base, game_wcsnicmp, frame.Address(96), Load32(nameAt), 64u);
            if (difference == 0)
            {
                Store32(frame.Address(0), font);
                isKnown = 1;
                break;
            }
            nameAt = nameAt + 4;
        }
    }
    // Write the sign for this font into the text.
    if (!True(isKnown))
        return 0;
    // 0xE300: another kind of letters follows; then its number
    Store16(frame.Address(64), 0xFFFFE300);
    Store16(frame.Address(66), Load32(frame.Address(0)) | 0xA100);
    if (int32_t(room) < 2)
        return 0;
    const uint32_t fontSign = Load16(frame.Address(66));
    Store16(lettersAt, Load16(frame.Address(64)));
    Store16(lettersAt + 2, fontSign);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 2);
    return 1;
})

// Reads a mark in a text that goes back to the kind of letters from before.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6EF0, text_tag_parse_font_end, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    // The mark goes up to its ">" (62)
    if (end == 0 || int32_t(room) < 1)
        return 0;
    // A sign that isn't shown: the kind of letters from before
    Store16(lettersAt, 0xFFFFE408);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 1);
    return 1;
})

// Reads a mark in a text that chooses a color.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F6F68, text_tag_parse_color, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 128);
    // The mark goes up to its ">" (62)
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    if (end == 0)
        return 0;
    Store16(frame.Address(16), 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(18), 0u, 30u);
    const uint32_t hasColor = Call(ctx, base, page_tag_get_number, text, kColorWord, frame.Address(0));
    if (!True(hasColor))
        return 0;
    const uint32_t color = Load32(frame.Address(0));
    // 0xE301: another color follows; then how solid it is, red, green and blue
    Store16(frame.Address(16), 0xFFFFE301);
    Store16(frame.Address(18), (color >> 24) | 0xB100);
    Store16(frame.Address(24), uint32_t(uint8_t(color)) | 0xB100);
    Store16(frame.Address(20), uint32_t(uint8_t(color >> 16)) | 0xB100);
    Store16(frame.Address(22), uint32_t(uint8_t(color >> 8)) | 0xB100);
    if (int32_t(room) < 5)
        return 0;
    CopyBytes(lettersAt, frame.Address(16), 10);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 5);
    return 1;
})

// Reads a mark in a text that goes back to the color from before.
//   In:  r4 the text, from the mark on
//        r5 lengthAt: where to put how long the mark is
//        r6 lettersAt: where to put the letters that replace it
//        r7 room: how many letters fit
//        r8 countAt: where to put how many letters there are
//   Out: r3 = 1 if it was understood
// (name unconfirmed)
H3_REPLACE_INT(824F7080, text_tag_parse_color_end, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32, lettersAt = ctx.r6.u32, room = ctx.r7.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t end = Call(ctx, base, game_wcschr, text, 62u);
    // The mark goes up to its ">" (62)
    if (end == 0 || int32_t(room) < 1)
        return 0;
    // A sign that isn't shown: the color from before
    Store16(lettersAt, 0xFFFFE409);
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store32(countAt, 1);
    return 1;
})

// Reads from a mark in a text how the text shall stand.
//   In:  r3 the text, from the mark on
//        r4 alignmentAt: where to put it: 0 left, 1 right, 2 in the middle
//   Out: r3 = 1 if the mark says it
// (name unconfirmed)
H3_REPLACE_INT(824F70F8, text_tag_get_alignment, {
    const uint32_t text = ctx.r3.u32, alignmentAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // The word behind "align="
    const uint32_t hasAlignment = Call(ctx, base, page_tag_get_text, text, kAlignWord, frame.Address(0), 32u);
    if (!True(hasAlignment))
        return 0;
    // Small and capital letters count as the same
    const uint32_t difference = Call(ctx, base, game_wcsnicmp, frame.Address(0), kLeftWord, 32u);
    if (difference == 0)
    {
        Store32(alignmentAt, 0);
        return 1;
    }
    const uint32_t difference2 = Call(ctx, base, game_wcsnicmp, frame.Address(0), kCenterWord, 32u);
    if (difference2 == 0)
    {
        Store32(alignmentAt, 2);
        return 1;
    }
    const uint32_t difference3 = Call(ctx, base, game_wcsnicmp, frame.Address(0), kRightWord, 32u);
    if (difference3 == 0)
    {
        Store32(alignmentAt, 1);
        return 1;
    }
    // Another word: the mark doesn't count
    return 0;
})

// Sets up all tables for the computer players when the program starts: actors, squads, what they know, swarms, what they say, and so on.
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F71D8, ai_initialize, {
    constexpr uint32_t kSquadGroupName = 0x82001FE8, kAiName = 0x820572BC, kPlayerStatesName = 0x820572D0, kCommandScriptsName = 0x820572F0,
        kObjectivesName = 0x820574BC,
        kTaskRecordsName = 0x820574C8, kSpeechTimersName = 0x820574E8, kSpokenLineName = 0x820574FC, kSwarmName = 0x82057524,
            kSwarmSpawnersName = 0x8205752C,
        kSpawnerGlobalsName = 0x8205753C, kSquadName = 0x82058330, kTargetName = 0x82058348, kKnownName = 0x82058350, kTrackingName = 0x8205835C,
        kClumpName = 0x82058380, kJointStateName = 0x82058390, kFiringPointsName = 0x820583A4, kFlockName = 0x820583C4, kAiMemory = 0x827C36CC,
        kPlayerStatesMemory = 0x827C36D8, kCommandScriptsMemory = 0x827C36E4, kObjectivesMemory = 0x827C3750, kTaskRecordsMemory = 0x827C375C,
            kSpeechTimersMemory = 0x827C3768,
        kSpokenLineMemory = 0x827C3774, kSwarmMemory = 0x827C3780, kSwarmSpawnersMemory = 0x827C378C, kSpawnerGlobalsMemory = 0x827C3798,
            kSquadMemory = 0x827C53DC,
        kSquadGroupMemory = 0x827C53E8, kTargetMemory = 0x827C541C, kKnownMemory = 0x827C5428, kTrackingMemory = 0x827C5434,
            kClumpMemory = 0x827C5440, kJointStateMemory = 0x827C544C, kFiringPointsMemory = 0x827C5458, kFlockMemory = 0x827C5468;
    GuestFrame frame(ctx, base, 16);
    // The memory for the state of all of the AI.
    const uint32_t aiState = Call(ctx, base, slot_112_state_allocate, kAiMemory, kAiName, 0u, 1664u);
    Store32(Load32(ctx.r13.u32) + tls::kAiGlobals, aiState);
    // Begin with everything 0
    Call(ctx, base, memory_fill, aiState, 0u, 1664u);
    const uint32_t playerStates = Call(ctx, base, slot_388_state_allocate, kPlayerStatesMemory, kPlayerStatesName, 0u, 176u);
    Store32(Load32(ctx.r13.u32) + tls::kAiPlayerStates, playerStates);
    Call(ctx, base, ai_player_states_initialize);
    Call(ctx, base, actors_initialize);
    // Then one table after the other. data_make wants: the name, how many at most, how large each one is
    const uint32_t swarms = Call(ctx, base, data_make, kSwarmName, 32u, 52u, 0u, kSwarmMemory);
    Store32(Load32(ctx.r13.u32) + tls::kSwarms, swarms);
    const uint32_t swarmSpawners = Call(ctx, base, swarm_spawners_allocate, kSwarmSpawnersMemory, kSwarmSpawnersName, 0u, 600u);
    Store32(Load32(ctx.r13.u32) + tls::kSwarmSpawners, swarmSpawners);
    const uint32_t spawnerGlobals = Call(ctx, base, spawner_globals_allocate, kSpawnerGlobalsMemory, kSpawnerGlobalsName, 0u, 2u);
    Store32(Load32(ctx.r13.u32) + tls::kSpawnerGlobals, spawnerGlobals);
    // What the actors know: the target itself, what each actor knows about it, and where it was lost
    const uint32_t targets = Call(ctx, base, data_make, kTargetName, 256u, 196u, 0u, kTargetMemory);
    Store32(Load32(ctx.r13.u32) + tls::kProps, targets);
    const uint32_t knownOnes = Call(ctx, base, data_make, kKnownName, 1024u, 60u, 0u, kKnownMemory);
    Store32(Load32(ctx.r13.u32) + tls::kPropReferences, knownOnes);
    const uint32_t trackings = Call(ctx, base, data_make, kTrackingName, 100u, 256u, 0u, kTrackingMemory);
    Store32(Load32(ctx.r13.u32) + tls::kTrackings, trackings);
    // (For tests: which actors are watched)
    FillWords(kWatchedActors, kNone, 7);
    // Squads, groups of them, and what the designers want them to do
    const uint32_t squads = Call(ctx, base, data_make, kSquadName, 335u, 176u, 0u, kSquadMemory);
    Store32(Load32(ctx.r13.u32) + tls::kSquads, squads);
    const uint32_t squadGroups = Call(ctx, base, data_make, kSquadGroupName, 130u, 36u, 0u, kSquadGroupMemory);
    Store32(Load32(ctx.r13.u32) + tls::kSquadGroups, squadGroups);
    const uint32_t objectives = Call(ctx, base, data_make, kObjectivesName, 100u, 10u, 0u, kObjectivesMemory);
    Store32(Load32(ctx.r13.u32) + tls::kObjectives, objectives);
    const uint32_t taskRecords = Call(ctx, base, slot_732_state_allocate, kTaskRecordsMemory, kTaskRecordsName, 0u, 280000u);
    Store32(Load32(ctx.r13.u32) + tls::kTaskRecords, taskRecords);
    // Actors that stand together share what they know; several can do something together; places to shoot from on things that move
    const uint32_t clumps = Call(ctx, base, data_make, kClumpName, 20u, 264u, 0u, kClumpMemory);
    Store32(Load32(ctx.r13.u32) + tls::kClumps, clumps);
    const uint32_t jointStates = Call(ctx, base, data_make, kJointStateName, 20u, 204u, 0u, kJointStateMemory);
    Store32(Load32(ctx.r13.u32) + tls::kJointStates, jointStates);
    const uint32_t firingPoints = Call(ctx, base, data_make, kFiringPointsName, 15u, 1412u, 0u, kFiringPointsMemory);
    Store32(Load32(ctx.r13.u32) + tls::kDynamicFiringPoints, firingPoints);
    const uint32_t commandScripts = Call(ctx, base, data_make, kCommandScriptsName, 40u, 392u, 0u, kCommandScriptsMemory);
    Store32(Load32(ctx.r13.u32) + tls::kCommandScripts, commandScripts);
    // 35 kinds of behavior are made of up to 10 others. Count these
    for (uint32_t group = 0; group < 35; ++group)
    {
        const uint32_t offset = group << 1;
        Store16(kBehaviorChildCounts + offset, 0);
        for (uint32_t child = 0; child < 10; ++child)
        {
            if (Load32((child << 2) + group * 40 + kBehaviorChildren) == 0)
                break;
            Store16(kBehaviorChildCounts + offset, uint32_t(Load16(kBehaviorChildCounts + offset)) + 1);
        }
    }
    const uint32_t speechTimers = Call(ctx, base, vocalization_timers_allocate, kSpeechTimersMemory, kSpeechTimersName, 0u, 4024u);
    Store32(Load32(ctx.r13.u32) + tls::kSpeechTimers, speechTimers);
    const uint32_t spokenLines = Call(ctx, base, data_make, kSpokenLineName, 15u, 92u, 0u, kSpokenLineMemory);
    Store32(Load32(ctx.r13.u32) + tls::kSpokenLines, spokenLines);
    Call(ctx, base, flock_directions_initialize);
    Call(ctx, base, behaviors_initialize);
    const uint32_t flocks = Call(ctx, base, data_make, kFlockName, 10u, 76u, 0u, kFlockMemory);
    Store32(Load32(ctx.r13.u32) + tls::kFlocks, flocks);
    return flocks;
})

// Clears up what the computer players used when the program ends.
H3_REPLACE_INT(824F75D8, ai_dispose, {
    const uint32_t argument1 = ctx.r3.u32;
    if (TlsSlot(ctx, tls::kActorFiringPositions) == 0)
        return argument1;
    const uint32_t memory = Load32(TlsSlot(ctx, tls::kActorFiringPositions) + 52);
    return CallMethod(ctx, base, memory, 4, TlsSlot(ctx, tls::kActorFiringPositions));
})

// Empties all tables of the computer players for a new map.
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F7608, ai_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, ai_state_initialize);
    // +41 of a table: it can be used now
    Store8(TlsSlot(ctx, kActors) + 41, 1);
    // Empty all stores.
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kActors));
    // Begin with everything 0
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kReferenceFrames), 0u, 1200u);
    Call(ctx, base, hash_table_clear, TlsSlot(ctx, tls::kActorFiringPositions));
    Store8(TlsSlot(ctx, tls::kSwarms) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kSwarms));
    for (uint32_t spawner = 0; spawner < 5; ++spawner)
    {
        const uint32_t offset = spawner * 120;
        const uint32_t spawnerEntry = offset + TlsSlot(ctx, tls::kSwarmSpawners);
        Store16(spawnerEntry + 4, 0);
        // (Five things at most can let out swarms at the same time)
        Store32(spawnerEntry + 16, kNone);
    }
    Store16(TlsSlot(ctx, tls::kSpawnerGlobals), 0);
    Store8(TlsSlot(ctx, kTargets) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kTargets));
    Store8(TlsSlot(ctx, kProps) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kProps));
    Store8(TlsSlot(ctx, kTrackings) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kTrackings));
    Call(ctx, base, squads_initialize_for_new_map);
    Call(ctx, base, ai_objectives_initialize_for_new_map);
    Store8(TlsSlot(ctx, kActorSquads) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kActorSquads));
    Store8(TlsSlot(ctx, tls::kJointStates) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kJointStates));
    Store8(TlsSlot(ctx, tls::kDynamicFiringPoints) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kDynamicFiringPoints));
    Store8(TlsSlot(ctx, tls::kCommandScripts) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kCommandScripts));
    Store32(kScriptOwner, 0);
    Store32(kAiCurrentSquad, 0);
    // Nobody has said anything yet: two teams, 2012 bytes for each
    for (uint32_t speaker = 0; speaker < 2; ++speaker)
        Call(ctx, base, memory_fill, speaker * 2012 + TlsSlot(ctx, tls::kSpeechTimers), 0u, 2012u);
    Store8(TlsSlot(ctx, tls::kSpokenLines) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kSpokenLines));
    // The end of each part needs other values than 0
    for (uint32_t speaker2 = 0; speaker2 < 2; ++speaker2)
    {
        const uint32_t offset2 = speaker2 * 2012;
        const uint32_t timers = offset2 + TlsSlot(ctx, tls::kSpeechTimers);
        Store32(timers + 2000, kNone);
        Store16(timers + 2004, 0);
        Store32(timers + 2008, kNone);
    }
    Store8(TlsSlot(ctx, tls::kFlocks) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kFlocks));
    Store16(TlsSlot(ctx, tls::kAiGlobals) + 62, 0);
    Store16(TlsSlot(ctx, tls::kAiGlobals) + 60, 0);
    const uint32_t aiPart = TlsSlot(ctx, tls::kAiGlobals) + 64;
    Call(ctx, base, memory_fill, aiPart, 0u, 896u);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 1, 1);
    return aiPart;
})

// Closes the tables of the computer players when a map ends.
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F77D8, ai_dispose_from_old_map, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Was there a map at all?
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return argument1;
    // +41 of a table: it can't be used any more
    Store8(TlsSlot(ctx, tls::kSquads) + 41, 0);
    Store8(TlsSlot(ctx, tls::kSquadGroups) + 41, 0);
    Store8(TlsSlot(ctx, kActorSquads) + 41, 0);
    Store8(TlsSlot(ctx, tls::kJointStates) + 41, 0);
    Store8(TlsSlot(ctx, tls::kCommandScripts) + 41, 0);
    Store8(TlsSlot(ctx, tls::kDynamicFiringPoints) + 41, 0);
    Store8(TlsSlot(ctx, kTargets) + 41, 0);
    Store8(TlsSlot(ctx, kProps) + 41, 0);
    Store8(TlsSlot(ctx, kTrackings) + 41, 0);
    Store8(TlsSlot(ctx, kActors) + 41, 0);
    Call(ctx, base, swarms_dispose_from_old_map);
    Store8(TlsSlot(ctx, tls::kSpokenLines) + 41, 0);
    const uint32_t result = Call(ctx, base, flocks_delete_animals);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 1, 0);
    return result;
})

// Parts of the map have come: wakes the computer players in them, and makes the flocks of animals.
//   In:  r3 partBits: a bit for each part that has come
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F78A0, ai_initialize_for_new_structure_bsp, {
    const uint32_t partBits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return partBits;
    // Begin to go through all actors
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store8(frame.Address(16), 0);
    Store32(frame.Address(4), TlsSlot(ctx, kActors));
    const uint32_t firstActor = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
    if (firstActor != 0)
    {
        uint32_t actor = firstActor;
        // Actors that were moved to the new part of the level find out where they are.
        do
        {
            if (Load8(actor + 9) == 0 && Load8(actor + 880) == 255)
            {
                const uint32_t actorHandle = Load32(frame.Address(20));
                const uint32_t isReady = Call(ctx, base, actor_update_after_teleport, actorHandle);
                if (True(isReady))
                {
                    const uint32_t squad = Load32(actor + 48);
                    if (squad != kNone && (uint32_t(Load16(TlsElement(ctx, tls::kSquads, squad, 176) + 2)) & 0x80) != 0)
                        Call(ctx, base, actor_set_active, actorHandle, 1u);
                }
            }
            actor = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
        } while (actor != 0);
    }
    const uint32_t begun = Call(ctx, base, reference_frames_begin_new_part);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t partCount = Load32(scenario + 20);
    // The flocks of the new part.
    if (int32_t(partCount) > 0)
    {
        // (The original does nothing in this loop any more)
        uint32_t part = 0;
        do
        {
            part = Signed16(part + 1);
        } while (int32_t(part) < int32_t(partCount));
    }
    // {the name, .., +6 in which part of the level, .., +10 bits: 0 a script makes it}, 72 bytes for each flock
    if (int32_t(Load32(scenario + 1548)) <= 0)
        return begun;
    uint32_t answer = begun;
    for (uint32_t flock = 0; int32_t(flock) < int32_t(Load32(scenario + 1548)); ++flock)
    {
        const uint32_t flocks = Load32(scenario + 1552);
        const uint32_t offset = flock * 72;
        const uint32_t flockEntry = offset + flocks;
        const uint32_t flockPart = SignedShort(flockEntry + 6);
        if (int32_t(flockPart) >= 0 && int32_t(flockPart) < int32_t(Load32(scenario + 20)) && (ShiftBit(flockPart) & partBits) != 0
            && (uint32_t(Load16(flockEntry + 10)) & 1) == 0)
            answer = Call(ctx, base, flock_new, flock);
    }
    return answer;
})

// Parts of the map go: puts the computer players in them to sleep, and squads without any awake actor too.
//   In:  r3 partBits: a bit for each part that goes
//   Out: r3 = nothing of use
H3_REPLACE_INT(824F7A38, ai_dispose_from_old_structure_bsp, {
    const uint32_t partBits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t answer = partBits;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        Call(ctx, base, ai_groups_leave_parts_of_level, partBits);
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            // Begin to go through all actors
            Store32(frame.Address(28), kNone);
            Store32(frame.Address(24), kNone);
            Store8(frame.Address(32), 0);
            Store32(frame.Address(20), TlsSlot(ctx, kActors));
        }
        const uint32_t firstActor = Call(ctx, base, ai_iterator_next_marked, frame.Address(16));
        if (firstActor != 0)
        {
            uint32_t actor = firstActor;
            // Actors of the old part go to sleep.
            do
            {
                const uint32_t actorPart = Load8(actor + 880);
                if (Signed8(actorPart) != kNone && (ShiftBit(Signed8(actorPart)) & partBits) != 0)
                {
                    Call(ctx, base, actor_set_active, Load32(frame.Address(36)), 0u);
                    Store32(actor + 880, kNone);
                }
                actor = Call(ctx, base, ai_iterator_next_marked, frame.Address(16));
            } while (actor != 0);
        }
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            Store32(frame.Address(28), kNone);
            Store32(frame.Address(24), kNone);
            Store32(frame.Address(20), TlsSlot(ctx, tls::kSquads));
        }
        const uint32_t firstSquad = Call(ctx, base, squad_iterator_next_2, frame.Address(16));
        answer = firstSquad;
        if (firstSquad != 0)
        {
            // The same for squads.
            do
            {
                // Bit 7: the squad is awake
                if ((uint32_t(Load16(answer + 2)) & 0x80) != 0)
                {
                    const uint32_t squadHandle = Load32(frame.Address(32));
                    // Look for a member that is still awake
                    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
                    {
                        Store32(frame.Address(0), squadHandle);
                        Store32(frame.Address(4), kNone);
                        Store8(frame.Address(12), 1);
                        const uint32_t firstMember = squadHandle == kNone ? Load32(TlsSlot(ctx, tls::kAiGlobals) + 20) : Load32(TlsElement(ctx,
                            kSquads, squadHandle, 176) + 108);
                        Store32(frame.Address(8), firstMember);
                    }
                    const uint32_t awakeActor = Call(ctx, base, squad_actor_iterator_next, frame.Address(0));
                    if (awakeActor == 0)
                        Call(ctx, base, squad_let_sleep, squadHandle);
                }
                answer = Call(ctx, base, squad_iterator_next_2, frame.Address(16));
            } while (answer != 0);
        }
    }
    return answer;
})

// Sets the state of all computer players to its first values.
//   Out: r3 = the state
// (name unconfirmed)
H3_REPLACE_INT(824F7BE0, ai_state_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kAiGlobals), 0u, 1664u);
    // {it is switched on, +1 there is a map, +2 .., .., +20 actors without a squad, .., +32 they may talk, ..}
    Store8(TlsSlot(ctx, tls::kAiGlobals), 1);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 2, 1);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 20, kNone);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 960, 1);
    const double nothing = Real(kZero);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 32, 1);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 1004, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 1012, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 964, kNone);
    Store16(TlsSlot(ctx, tls::kAiGlobals) + 18, 0);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 36, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 40, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 44, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 48, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 52, kNone);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 56, kNone);
    // Eight places, 16 bytes each, for what isn't known
    for (uint32_t index = 0; index < 8; ++index)
    {
        const uint32_t offset = index << 4;
        const uint32_t entry = offset + TlsSlot(ctx, tls::kAiGlobals);
        Store32(entry + 1020, kNone);
        Store32(((index + 64) << 4) + TlsSlot(ctx, tls::kAiGlobals), kNone);
        StoreFloat(entry + 1032, nothing);
        Store16(entry + 1030, 0);
        Store16(entry + 1028, 0);
    }
    Store16(TlsSlot(ctx, tls::kAiGlobals) + 1148, kNone);
    return TlsSlot(ctx, tls::kAiGlobals);
})

// Deletes the actors of a squad, or all.
//   In:  r3 the squad, or -1 for all
//        r4 alsoUnits: 1 if their bodies shall go as well
H3_REPLACE_INT(824F80C0, ai_erase_all, {
    const uint32_t squad = ctx.r3.u32, alsoUnits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Without a map there are no actors
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return squad;
    // Only one squad
    if (squad != kNone)
    {
        Call(ctx, base, squad_actor_iterator_new, frame.Address(0), squad, 0u);
        const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, frame.Address(0));
        if (actor == 0)
            return 0;
        while (true)
        {
            Call(ctx, base, actor_delete_with_unit, Load32(frame.Address(4)), alsoUnits);
            const uint32_t actor2 = Call(ctx, base, squad_actor_iterator_next, frame.Address(0));
            if (actor2 == 0)
                break;
        }
        return ctx.r3.u32;
    }
    // All actors
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store8(frame.Address(16), 0);
    Store32(frame.Address(4), TlsSlot(ctx, kActors));
    const uint32_t actor3 = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
    if (actor3 == 0)
        return 0;
    while (true)
    {
        Call(ctx, base, actor_delete_with_unit, Load32(frame.Address(20)), alsoUnits);
        const uint32_t actor4 = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
        if (actor4 == 0)
            break;
    }
    return ctx.r3.u32;
})

// Makes a list with all actors and squads that could be deleted to make room, 256 at most, and sorts it by time.
//   In:  r4 the list: {+0 how many, +2 the next one, +4 the entries, 12 bytes each: {1 = an actor, handle, time}}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F8308, ai_erase_list_make, {
    const uint32_t list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    Store16(list, 0);
    Store16(list + 2, 0);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        // +20 the actors that belong to no squad
        const uint32_t squadHandle = Load32(TlsSlot(ctx, tls::kAiGlobals) + 20);
        Store32(frame.Address(0), kNone);
        Store32(frame.Address(4), kNone);
        Store8(frame.Address(12), 0);
        Store32(frame.Address(8), squadHandle);
    }
    // The actors of the squad.
    const uint32_t firstActor = Call(ctx, base, squad_actor_iterator_next, frame.Address(0));
    uint32_t actor = firstActor;
    if (firstActor != 0)
    {
        do
        {
            const uint32_t count1 = Load16(list);
            if (count1 >= 256)
                break;
            // +76: since when nobody has seen it any more, or kNone. (That is what the use of the list suggests)
            if (Load8(actor + 9) == 0 && Load32(actor + 76) != kNone)
            {
                const uint32_t actorHandle = Load32(frame.Address(4));
                Store8(Signed16(count1) * 12 + list + 4, 1);
                Store32(SignedShort(list) * 12 + list + 8, actorHandle);
                Store32((SignedShort(list) + 1) * 12 + list, Load32(actor + 76));
                Store16(list, uint32_t(Load16(list)) + 1);
            }
            actor = Call(ctx, base, squad_actor_iterator_next, frame.Address(0));
        } while (actor != 0);
    }
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), TlsSlot(ctx, tls::kSquads));
    }
    uint32_t answer = actor;
    // And the squads whose actors were already dead.
    while (true)
    {
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
            break;
        const uint32_t squad = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), squad);
        const uint32_t squadNow = squad != 0 ? squad : 0;
        const uint32_t squadHandle2 = Load32(frame.Address(8));
        Store32(frame.Address(16), uint32_t(uint16_t(squadHandle2)));
        if (squadNow == 0)
        {
            answer = squad;
            break;
        }
        const uint32_t count2 = Load16(list);
        if (count2 >= 256)
        {
            answer = squad;
            break;
        }
        // Only squads that sleep, have members, and have a time at +124
        if ((uint32_t(Load16(squadNow + 2)) & 0x80) != 0 || Short(squadNow + 16) <= 0 || Load32(squadNow + 124) == kNone)
        {
            answer = squad;
            continue;
        }
        Store8(Signed16(count2) * 12 + list + 4, 0);
        Store32(SignedShort(list) * 12 + list + 8, uint32_t(uint16_t(squadHandle2)));
        Store32((SignedShort(list) + 1) * 12 + list, Load32(squadNow + 124));
        Store16(list, uint32_t(Load16(list)) + 1);
        answer = squad;
    }
    const uint32_t count = SignedShort(list);
    // Put them in order of time.
    if (int32_t(count) > 0)
        return Call(ctx, base, ai_erase_list_sort, list + 4, count, 0u, kCompareByTime);
    return answer;
})

// Deletes the next actor or squad of the list, to make room.
//   In:  r4 list: the list from ai_erase_list_make
//        r6 hasMoreAt: where to put whether there are more
//   Out: r3 = how many actors were deleted
// (name unconfirmed)
H3_REPLACE_INT(824F8528, ai_erase_list_delete_next, {
    const uint32_t list = ctx.r4.u32, hasMoreAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = SignedShort(list + 2);
    uint32_t answer = 0;
    // Is there one left?
    if (int32_t(index) < Short(list))
    {
        const uint32_t offset = index * 12;
        const uint32_t entry = offset + list;
        const uint32_t isActor = Load8(entry + 4);
        const uint32_t handle = Load32(entry + 8);
        // A single actor
        if (isActor != 0)
        {
            Call(ctx, base, actor_delete_with_unit, handle, 1u);
            Store16(list + 2, uint32_t(Load16(list + 2)) + 1);
            const uint32_t hasMore = Short(list + 2) >= Short(list) ? 0u : 1u;
            Store8(hasMoreAt, hasMore);
            return 1;
        }
        // A whole squad, with all its members
        const uint32_t memberCount = SignedShort(TlsElement(ctx, tls::kSquads, handle, 176) + 16);
        Call(ctx, base, ai_erase_all, handle, 1u);
        Store16(list + 2, uint32_t(Load16(list + 2)) + 1);
        answer = memberCount;
    }
    const uint32_t hasMore2 = Short(list + 2) >= Short(list) ? 0u : 1u;
    Store8(hasMoreAt, hasMore2);
    return answer;
})

// Tells whether an actor makes room for a player who steals or enters its vehicle.
//   In:  r3 actorHandle: the actor
//        r4 unit: who wants the seat
//        r5 remembers: 1 if the actor shall remember it
//   Out: r3 = 1 if it makes room
// (name unconfirmed)
H3_REPLACE_INT(824F8E28, actor_gives_seat_to_player, {
    const uint32_t actorHandle = ctx.r3.u32, unit = ctx.r4.u32, remembers = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    // +380: which player it is
    if (Load32(data + 380) == kNone)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, Load32(data + 376), SignedShort(actor + 32), remembers);
    // Friends make room, enemies don't
    if (True(areEnemies))
        return 0;
    const uint32_t vehicle = Load32(actor + 904);
    if (vehicle == kNone)
        return 0;
    const uint32_t vehicleData = Data(ctx, vehicle);
    // Does it sit in a vehicle, and not in one whose crew has to stay (bit 9)?
    if ((ShiftBit(Signed8(Load8(vehicleData + 154))) & 2) == 0 || ((Load32(TagData(Load32(vehicleData)) + 780) >> 9) & 1) != 0)
        return 0;
    if (True(remembers))
        Call(ctx, base, actor_leave_seat_for_player, actorHandle, Load32(data + 380));
    return 1;
})

// Teams have changed: works out again for all actors which of those that they know are enemies and which are friends.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F9908, actors_update_team_relations, {
    GuestFrame frame(ctx, base, 96);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        // Begin to go through all actors
        Store8(frame.Address(16), 1);
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), TlsSlot(ctx, kActors));
    }
    const uint32_t firstActor = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
    uint32_t answer = 0;
    if (firstActor == 0)
        return 0;
    uint32_t actor = firstActor;
    // Go through all actors.
    do
    {
        const uint32_t actorHandle = Load32(frame.Address(20));
        uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + 100);
        while (true)
        {
            if (knownHandle == kNone)
                break;
            const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
            const uint32_t nextKnown = Load32(known + 36);
            const uint32_t data = Data(ctx, Load32(known + 16));
            // It is about a living being: do the teams fight each other now?
            if ((ShiftBit(Signed8(Load8(data + 154))) & 0x1003) == 0)
            {
                knownHandle = nextKnown;
                continue;
            }
            const uint32_t target = Load32(known + 12);
            const uint32_t team = Load32(data + 376);
            const uint32_t targetEntry = TlsElement(ctx, kTargets, target, 196);
            // {.., +40 the team, .., +43 is it an enemy, +44 is it a friend}
            Store16(targetEntry + 40, team);
            const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, SignedShort(actor + 32), Signed16(team));
            const uint32_t teamNow = Load16(targetEntry + 40);
            Store8(targetEntry + 43, areEnemies);
            const uint32_t areAllied = Call(ctx, base, teams_are_allied, SignedShort(actor + 32), Signed16(teamNow));
            Store8(targetEntry + 44, areAllied);
            Call(ctx, base, actor_update_prop_importance, actorHandle, knownHandle);
            knownHandle = nextKnown;
        }
        const uint32_t nextActor = Call(ctx, base, ai_iterator_next_marked, frame.Address(0));
        actor = nextActor;
        answer = nextActor;
    } while (actor != 0);
    return answer;
})

// A turret was thrown by a player as a piece of equipment: it gets somebody to steer it, and takes over who threw it.
//   In:  r3 vehicle: the turret
//        r4 unit: who threw it
// (name unconfirmed)
H3_REPLACE_INT(824F9C80, vehicle_begin_as_thrown_turret, {
    const uint32_t vehicle = ctx.r3.u32, unit = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Only a vehicle whose tag says that it is such a turret (bit 13)
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, vehicle) + 3))) & 2) == 0)
        return vehicle;
    const uint32_t data = Data(ctx, vehicle);
    const uint32_t definition = TagData(Load32(data));
    if (((Load32(definition + 780) >> 13) & 1) == 0)
        return vehicle;
    Store32(data + 376, 0);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const uint32_t character = Load32(definition + 428);
        if (character == kNone)
            return Call(ctx, base, unit_begin_plain_task, vehicle, actions::kClose);
        Call(ctx, base, actor_create_for_unit, vehicle, character, kNone, 0u);
        // What it does counts for the one who threw it
        Call(ctx, base, unit_get_damage_owner, vehicle, frame.Address(0));
        Call(ctx, base, object_set_vector_192, vehicle, frame.Address(0), 1u);
        const uint32_t turretPhysicsState = Call(ctx, base, vehicle_get_turret_physics_state, Data(ctx, vehicle) + 1112, vehicle);
        if (turretPhysicsState == 0)
            return Call(ctx, base, unit_begin_plain_task, vehicle, actions::kClose);
        Call(ctx, base, unit_get_damage_owner, unit, turretPhysicsState + 16);
        Store8(turretPhysicsState + 28, 1);
        return Call(ctx, base, unit_begin_plain_task, vehicle, actions::kClose);
    }
    const double nothing = Real(kZero);
    ctx.f1.f64 = nothing;
    ctx.f2.f64 = nothing;
    ctx.f3.f64 = nothing;
    // In a match it has no actor: it shoots by itself
    Call(ctx, base, vehicle_auto_turret, vehicle, kNone, 0u, 0u, 0u, unit);
    return Call(ctx, base, unit_begin_plain_task, vehicle, actions::kClose);
})

// An actor traded weapons with a player: it says whether it got a better one, a worse one or one as good.
//   In:  r3 actorHandle: the actor
//        r4 the player
//        r5 weaponBefore: the one it had before, or -1
//        r6 weaponNow: the one it gets, or -1
// (name unconfirmed)
H3_REPLACE_INT(824FA3A0, actor_say_about_weapon_trade, {
    const uint32_t actorHandle = ctx.r3.u32, player = ctx.r4.u32, weaponBefore = ctx.r5.u32, weaponNow = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return actorHandle;
    const double nothing = Real(kZero);
    double worth1 = nothing;
    // How much are both worth to an actor? The tag says it (+900)
    if (weaponBefore != kNone)
        worth1 = Real(TagData(Load32(Data(ctx, weaponBefore))) + 900);
    double worth2 = nothing;
    if (weaponNow != kNone)
        worth2 = Real(TagData(Load32(Data(ctx, weaponNow))) + 900);
    const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    // 90, 91 and 92 are the kinds of lines for that
    if (worth2 > worth1)
        return Call(ctx, base, actor_say, actorHandle, speech::kGotBetterWeapon, unit);
    if (worth2 < worth1)
        return Call(ctx, base, actor_say, actorHandle, speech::kGotWorseWeapon, unit);
    return Call(ctx, base, actor_say, actorHandle, speech::kGotOtherWeapon, unit);
})

// Forgets what the computer players know about the four players.
// (name unconfirmed)
H3_REPLACE_INT(824FAC30, ai_player_states_initialize, {
    GuestFrame frame(ctx, base, 64);
    // Four players at most, 44 bytes for each
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t offset = index * 44;
        const uint32_t entry = offset + TlsSlot(ctx, tls::kAiPlayerStates);
        // Begin with everything 0
        Call(ctx, base, memory_fill, entry, 0u, 44u);
        Store32(entry, kNone);
        Store32(entry + 4, kNone);
        Store32(entry + 32, Load32(kZeroVector));
        Store32(entry + 36, Load32(kZeroVectorY));
        const uint32_t zeroZ = Load32(kZeroVectorZ);
        Store16(entry + 12, 0xFFFF);
        Store16(entry + 14, 0xFFFF);
        Store32(entry + 40, zeroZ);
    }
    return ctx.r3.u32;
})

// Takes a free place for what the computer players know about a player. Only in the campaign.
//   In:  r3 the player
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824FACC0, ai_player_state_add, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return player;
    uint32_t isDone = 0;
    uint32_t left = 4;
    uint32_t answer = player;
    uint32_t entry = TlsSlot(ctx, tls::kAiPlayerStates);
    do
    {
        uint32_t isDoneNow = isDone;
        // The first free one of the four
        if (Load32(entry) == kNone && !True(isDone))
        {
            // Begin with everything 0
            Call(ctx, base, memory_fill, entry, 0u, 44u);
            Store32(entry, player);
            Store32(entry + 4, kNone);
            Store16(entry + 8, kNone);
            Store16(entry + 10, 0);
            answer = entry;
            isDoneNow = 1;
        }
        isDone = isDoneNow;
        left = left - 1;
        entry = entry + 44;
    } while (left != 0);
    return answer;
})

// Gives the place of a point that a script names, and the two directions of it.
//   In:  r3 point: the point's handle
//        r4 positionAt: where to put the place
//        r5 forwardAt: where to put the direction forward
//        r6 upAt: where to put the direction up
//   Out: r3 = 1 if there is such a point
H3_REPLACE_INT(824FD490, cs_point_get_place, {
    const uint32_t point = ctx.r3.u32, positionAt = ctx.r4.u32, forwardAt = ctx.r5.u32, upAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, point);
    if (!True(isValid))
        return 0;
    // Scripts name points in groups: the upper half of the handle is the group (52 bytes each), the lower one the point (60 bytes)
    const uint32_t points = Load32(uint32_t(uint16_t(uint32_t(int32_t(point) >> 16))) * 52
        + Load32(Load32(Load32(kScenario) + 1064) + 4) + 36);
    const uint32_t offset = uint32_t(uint16_t(point)) * 60;
    const uint32_t entry = points + offset;
    Call(ctx, base, ai_point_get_world_position, entry + 32, positionAt);
    // The point has two angles for where it looks
    Call(ctx, base, vector3d_from_angles, forwardAt, entry + 52);
    Call(ctx, base, reference_frame_vector_to_world, uint32_t(Load16(entry + 44)), forwardAt, forwardAt);
    Call(ctx, base, vector3d_up_perpendicular, forwardAt, upAt);
    return 1;
})

// Makes room in the shared memory for the table with the scripts of actors.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824FD538, command_scripts_share, {
    constexpr uint32_t kScriptsConnect = 0x824FB848;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kCommandScripts, kScriptsConnect);
})

// Makes the tables for the actors, for moving things that places belong to, and for who holds which place to shoot from.
//   Out: r3 = nothing of use
H3_REPLACE_INT(824FD620, actors_initialize, {
    constexpr uint32_t kActorName = 0x82057308, kFramesName = 0x82057310, kOwnersName = 0x82057324, kHandleTypeOffset = 0x8211C3C0,
        kWordsEqual = 0x8211C3D0, kActorMemory = 0x827C36F0, kFramesMemory = 0x827C36FC, kOwnersMemory = 0x827C3708;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actors = Call(ctx, base, data_make, kActorName, 256u, 2700u, 0u, kActorMemory);
    Store32(Load32(ctx.r13.u32) + tls::kActors, actors);
    // Things that move, on which places to shoot from can lie: their positions then count from there
    const uint32_t frames = Call(ctx, base, slot_524_state_allocate, kFramesMemory, kFramesName, 0u, 1200u);
    Store32(Load32(ctx.r13.u32) + tls::kReferenceFrames, frames);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frames, 0u, 1200u);
    // A table in which one can look up quickly who holds a place: 1024 lists for 256 entries of 4 bytes
    const uint32_t owners = CallMethod(ctx, base, kOwnersMemory, 0, 8256u, kOwnersName);
    uint32_t answer = owners;
    if (owners != 0)
    {
        Call(ctx, base, csstrncpy, owners, kOwnersName, 32u);
        Store8(owners + 31, 0);
        Store32(owners + 52, kOwnersMemory);
        Store32(owners + 32, 1024);
        Store32(owners + 36, 256);
        Store32(owners + 44, kHandleTypeOffset);
        Store32(owners + 48, kWordsEqual);
        Store32(owners + 40, 4);
        answer = Call(ctx, base, hash_table_clear, owners);
    }
    Store32(Load32(ctx.r13.u32) + tls::kActorFiringPositions, owners);
    return answer;
})

// Makes an actor or a creature of a swarm where a thing is, for example the infection forms that come out of a carrier form when it bursts. It
// begins with the speed of what the thing stands on.
//   In:  r3 the thing
//        r4 a swarm that it shall belong to, or -1 for an actor of its own
//        r5 the character's tag
//        r6 (2 bytes) how likely a stronger kind comes in its place, as in the level's squads; 0 or less: never
//        r7 (2 bytes) bits for the description of the place
//        r8 where to make it
//   Out: r3 = the actor, or -1
// (name unconfirmed)
H3_REPLACE_INT(825002B8, ai_place_from_object, {
    constexpr uint32_t kNoStrongerOne = 3, kBits = 4, kActor = 364, kBipedsSquad = 1712;
    const uint32_t thing = ctx.r3.u32, swarm = ctx.r4.u32, character = ctx.r5.u32, stronger = ctx.r6.u32, bits = ctx.r7.u32, position = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t speed = frame.Address(0), middle = frame.Address(16), place = frame.Address(32), turning = frame.Address(168);
    const uint32_t data = Data(ctx, thing);
    // Describe the place: {.., +8 where, +20 and +22 on no object, +24 its angles, .., +36 bits, .., +54 how likely a stronger kind comes}
    Call(ctx, base, actor_place_initialize, place);
    Store16(place + 20, kNone);
    Store16(place + 22, kNone);
    Copy(place + 8, position, 12);
    StoreFloat(place + 24, Real(kZero));
    StoreFloat(place + 28, Real(kZero));
    Store32(place + 36, Signed16(bits));
    Store16(place + 54, int16_t(stronger) <= 0 ? kNoStrongerOne : Signed16(stronger));
    // The new one takes over the squad of the actor that this thing had (a dead body still knows its squad), and whether it may be removed when
    // nobody looks
    const uint32_t oldActor = Load32(data + kActor);
    const bool isBiped = (ShiftBit(Signed8(Load8(data + 154))) & 1) != 0;
    const uint32_t squad = oldActor != kNone ? Load32(Actor(ctx, oldActor) + 48) : isBiped ? SignedShort(data + kBipedsSquad) : kNone;
    const uint32_t isDisposable = oldActor != kNone ? uint32_t(Load8(Actor(ctx, oldActor) + 12)) : 0;
    // Does the thing stand on something that moves, such as a lift?
    bool isMoving = false;
    if (isBiped)
    {
        Call(ctx, base, object_get_center_of_mass, thing, middle);
        isMoving = True(Call(ctx, base, object_early_mover_transform_point, thing, middle, speed, turning, 1u, 0u));
    }

    if (swarm != kNone)
    {
        const uint32_t creatureTag = Load32(TagData(character) + 48);
        if (creatureTag == kNone)
            return kNone;
        const uint32_t creature = Call(ctx, base, swarm_new_creature, swarm, character, creatureTag, place, 0u, 1u);
        const uint32_t actorOfSwarm = Load32(TlsElement(ctx, tls::kSwarms, swarm, 52) + 4);
        if (isMoving)
            Call(ctx, base, object_add_velocity, creature, speed);
        return actorOfSwarm;
    }
    const uint32_t handle = Call(ctx, base, actor_create, character, Signed16(squad), kNone, place, kBits);
    if (handle == kNone)
        return handle;
    const uint32_t actor = Actor(ctx, handle);
    if (Load32(actor + 48) == kNone)
    {
        // It has no squad that could wake it, so it is awake for the first second
        const uint32_t ticksPerSecond = Load16(TlsSlot(ctx, kGameTime) + 4);
        Store16(actor + 42, 0);
        Store8(actor + 34, 1);
        Store16(actor + 40, ticksPerSecond);
        Call(ctx, base, actor_set_active, handle, 1u);
    }
    Store8(actor + 12, isDisposable);
    // It can be a whole swarm: then all its creatures get the speed
    if (isMoving && Load8(actor + 7) != 0)
        for (uint32_t creature = FirstCreature(ctx, actor); creature != kNone;)
        {
            const uint32_t now = creature;
            creature = NextCreature(ctx, now);
            Call(ctx, base, object_add_velocity, now, speed);
        }
    return handle;
})

// An actor was put to another place: it forgets its ways and its places, and believes to see all that it knows.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1 if it has a body of its own
// (name unconfirmed)
H3_REPLACE_INT(82500AB8, actor_update_after_teleport, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t hasFreeUnit = Call(ctx, base, actor_has_free_unit, actorHandle);
    if (!True(hasFreeUnit))
        return hasFreeUnit;
    // Everything that it knew about its way is wrong now.
    Call(ctx, base, actor_forget_ways, actorHandle);
    Call(ctx, base, actor_forget_points, actorHandle, 0u);
    Call(ctx, base, actor_set_conversation_target, actorHandle, kNone);
    const uint32_t actor = Actor(ctx, actorHandle);
    Call(ctx, base, map_place_find_on_ground, actor + 856, actor + 880);
    const double upwards = Real(kUpwards);
    uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + 100);
    // Go through those that it knows.
    while (true)
    {
        if (knownHandle == kNone)
            break;
        const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
        const uint32_t trackingHandle = Load32(known + 20);
        const uint32_t nextKnown = Load32(known + 36);
        // Where the other one was seen last, or where the target is now
        const uint32_t lastPlace = trackingHandle != kNone ? TlsElement(ctx, kTrackings, trackingHandle, 256) + 4 : TlsElement(ctx,
            kTargets, Load32(known + 12), 196) + 84;
        uint32_t sight = 0;
        const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, 256);
        if (trackingHandle != kNone && tracking != 0)
            sight = tracking + 116;
        StoreFloat(frame.Address(8), Single(Real(lastPlace + 12) + upwards));
        const double placeY = Real(lastPlace + 8);
        StoreFloat(frame.Address(0), Real(lastPlace + 4));
        StoreFloat(frame.Address(4), placeY);
        Call(ctx, base, cluster_reference_from_point, lastPlace + 52, frame.Address(0));
        Store16(lastPlace + 72, kNone);
        Store16(lastPlace + 74, 0xFFFF);
        // It was looking for this one: that ends, and begins anew
        if (sight == 0 || Load16(sight + 76) != 1)
        {
            knownHandle = nextKnown;
            continue;
        }
        const uint32_t sightBits = Load16(sight);
        Store16(sight + 76, 0);
        Store16(sight + 106, 0);
        Store16(sight + 100, 0);
        Store16(sight, (Signed16(sightBits) & 0xFFFFFF80) | 6);
        knownHandle = nextKnown;
    }
    return hasFreeUnit;
})

// Lets an actor wait a moment and look at a player with whom it trades weapons.
//   In:  r3 actorHandle: the actor
//        r4 player: the player's body
// (name unconfirmed)
H3_REPLACE_INT(82501020, actor_prepare_weapon_trade, {
    const uint32_t actorHandle = ctx.r3.u32, player = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double share = Real(kPartOfSecond);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t waitBefore = SignedShort(actor + 2102);
    const double half = Real(kHalf);
    const uint32_t ticks = ToWhole(Single((ToReal(ticksPerSecond) * share) + half));
    // Wait at least this long
    if (int32_t(waitBefore) < int16_t(ticks))
        Store16(actor + 2102, ticks);
    // Look at them, if nothing more important wants its eyes. A goal for looking: {7 an object, +4 which one}
    if (Short(actor + 2192) <= 2)
    {
        const uint32_t ticksPerSecond2 = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store16(actor + 2194, ToWhole(Single(ToReal(ticksPerSecond2) * share + half)));
        Store32(actor + 2196, 7);
        Store32(actor + 2200, player);
        Store16(actor + 2192, 2);
    }
    // Turn the body to them, too
    Store32(actor + 1672, 9);
    Store8(actor + 1676, 0);
    Copy(actor + 1700, actor + 2196, 20);
    Store16(actor + 1678, ticks);
    return ctx.r3.u32;
})

// Lets an actor forget where it is, where it was going, and where it has last seen others, because these places don't count any more. Used when
// the actor is somewhere else all at once.
//   In:  r3 the actor
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82501E30, actor_forget_ways, {
    constexpr uint32_t kDestination = 1724, kIsPlace = 1;           // where it wants to go {(2 bytes) what kind of goal, ..}
    constexpr uint32_t kDepth = 644, kPlacesOfStates = 628, kStates = 116, kMostBehaviors = 8, kBehaviorCount = 197;
    constexpr uint32_t kBehaviorEntry = 12, kForgetPlaces = 48;     // a function that a behavior can have
    constexpr uint32_t kIsLookedFor = 1;                            // a state of "what it has seen last"
    const uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, handle);
    // The piece of ground where it stands
    Store32(actor + 880, kNone);
    Store8(actor + 917, 0);
    Store16(actor + 936, kNone);
    Store16(actor + 938, kNone);
    // The way that it goes (+1828 to +2014) and its goal. The original does this twice if there is still a goal after the first time
    uint32_t result = 0;
    const auto ForgetWay = [&] {
        const uint32_t own = Actor(ctx, handle);
        Store8(own + 1836, 0);
        Store32(own + 1892, kNone);
        Store16(own + 1896, 0);
        Store16(own + 2012, 0);
        Store16(own + 2014, 0);
        Store16(own + 1828, 0);
        result = own + kDestination;
        Call(ctx, base, destination_initialize, own + kDestination);
    };
    ForgetWay();
    if (Load16(actor + kDestination) == kIsPlace)
        ForgetWay();
    // The goals of the creatures, if it steers a swarm
    if (Load8(actor + 7) != 0)
        for (uint32_t creature = FirstCreature(ctx, actor); creature != kNone;)
        {
            const uint32_t data = Data(ctx, creature), next = NextCreature(ctx, creature);
            if (Load32(data + 368) != 0 || SignedShort(data + 374) + data == 0)
                break;
            Store32(SignedShort(data + 374) + data + 32, kNone);
            creature = next;
        }

    // A behavior can contain another one, up to eight. Each has a state {(2 bytes) which behavior, ..}, and can have a function that forgets the
    // places in it
    for (uint32_t depth = 0; int32_t(depth) <= Short(actor + kDepth); ++depth)
    {
        const uint32_t state = depth < kMostBehaviors ? SignedShort(actor + kPlacesOfStates + depth * 2) + actor + kStates : 0;
        const uint32_t behavior = state != 0 ? Load16(state) : 0xFFFF;
        const uint32_t functions = behavior < kBehaviorCount ? Load32(kBehaviorTable + behavior * kBehaviorEntry) : 0;
        if (functions != 0 && Load32(functions + kForgetPlaces) != 0)
            result = CallIndirect(ctx, base, Load32(functions + kForgetPlaces), handle, state);
    }

    // What it knows about others: {.., +12 the target, .., +20 what it has seen of it, or -1, .., +36 the next one}
    for (uint32_t known = Load32(Actor(ctx, handle) + 100); known != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kProps, known, 60), tracking = Load32(entry + 20);
        known = Load32(entry + 36);
        const uint32_t seen = tracking != kNone ? TlsElement(ctx, kTrackings, tracking, 256) : 0;
        // The ground below the place where it was last
        const uint32_t place = tracking != kNone ? seen + 4 : TlsElement(ctx, kTargets, Load32(entry + 12), 196) + 84;
        Store32(place + 52, kNone);
        Store16(place + 72, kNone);
        Store16(place + 74, kNone);
        // If the actor is looking for it, that begins anew
        if (seen == 0 || Load16(seen + 192) != kIsLookedFor)
            continue;
        const uint32_t bits = SignedShort(seen + 116);
        Store16(seen + 192, 0);
        Store16(seen + 222, 0);
        Store16(seen + 216, 0);
        Store16(seen + 116, (bits & ~0x7Fu) | 6);
    }
    return result;
})

// Lets an actor die, or lets it vanish; if it steers a swarm, all its creatures. The bodies do that by themselves in their next step.
//   In:  r3 the actor
//        r4 (byte) 1 if they shall vanish without a trace, 0 if they shall die
//        r5 (byte) 1 if only the bodies are meant, so that the actor isn't prepared for its death
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82502650, actor_destroy, {
    constexpr uint32_t kBits = 276, kMustDie = 1 << 6, kMustVanish = 1 << 7, kSquad = 48, kBody = 20, kSwarm = 24;
    const uint32_t handle = ctx.r3.u32, vanishes = ctx.r4.u32, onlyBodies = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, handle), squad = Load32(actor + kSquad);
    uint32_t result = handle;
    const auto End = [&](uint32_t body) {
        const uint32_t data = Data(ctx, body);
        Store32(data + kBits, Load32(data + kBits) | (True(vanishes) ? kMustVanish : kMustDie));
        // A sleeping object has no steps
        return Call(ctx, base, object_wake, body);
    };
    // An ordinary actor has one body
    if (Load8(actor + 7) == 0)
        result = End(Load32(actor + kBody));
    else if (Load32(actor + kSwarm) != kNone)
        // One creature after the other. (The original leaves the handle of the last one as its answer)
        for (result = FirstCreature(ctx, actor); result != kNone;)
        {
            const uint32_t data = Data(ctx, result), place = SignedShort(data + 374) + data;
            if (Load32(data + 368) != 0 || place == 0)
                break;
            End(result);
            result = Load32(place + 12);
        }
    // The actor itself: its squad counts anew who is left
    if (True(onlyBodies))
        return result;
    result = Call(ctx, base, actor_prepare_death, handle);
    return squad != kNone ? Call(ctx, base, squad_update_state, squad) : result;
})

// Gives the direction that an actor wants to go to.
//   In:  r3 actorHandle: the actor
//        r4 directionAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82503060, actor_get_facing_for_moving, {
    const uint32_t actorHandle = ctx.r3.u32, directionAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 7) == 0)
    {
        // Bit 0: it moves straight in a direction, without a way
        if ((Load32(actor + 1720) & 1) != 0)
        {
            Store32(directionAt, Load32(actor + 2056));
            Store32(directionAt + 4, Load32(actor + 2060));
            Store32(directionAt + 8, Load32(actor + 2064));
            // Give the direction a length of 1
            Call(ctx, base, vector3d_normalize, directionAt);
            const double length = ctx.f1.f64;
            if (length == Real(kZero))
                return 0;
            return 1;
        }
        // It follows a way: to the next point of it
        if (Load8(actor + 1836) != 0)
        {
            Call(ctx, base, point_to_marker_point_vector, actor + 856, actor + 1856, directionAt);
            answer = 1;
        }
    }
    if (True(answer))
    {
        Call(ctx, base, vector3d_normalize, directionAt);
        const double length2 = ctx.f1.f64;
        if (length2 == Real(kZero))
            return 0;
    }
    return answer;
})

// Lets a new actor begin: the first things to do, and the script that belongs to its place.
//   In:  r3 actorHandle: the actor
//        r4 startingPlace: its place in the map, or 0
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82505120, actor_begin_first_actions, {
    const uint32_t actorHandle = ctx.r3.u32, startingPlace = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t hasPlace = 0;
    uint32_t isHidden = 0;
    if (startingPlace != 0)
    {
        hasPlace = 1;
        isHidden = (uint32_t(Load16(startingPlace)) >> 5) & 1;
    }
    // Bit 5 of the place: it stays hidden at first
    const uint32_t result = Call(ctx, base, actor_begin_at_place, actorHandle, hasPlace, isHidden);
    if (startingPlace == 0)
        return result;
    // Has this place a script of its own?
    const uint32_t script = Load16(startingPlace + 114);
    if (script == 0xFFFF)
        return result;
    return Call(ctx, base, actor_begin_command_script, actorHandle, script, kNone);
})

// Makes room in the shared memory for the table with the actors.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82505778, actors_share, {
    constexpr uint32_t kActorsConnect = 0x824FD5F8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kActors, kActorsConnect);
})

// Takes a piece of the shared state for who holds which place to shoot from.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82505910, firing_position_owners_share, {
    constexpr uint32_t kTlsSet576 = 0x824FD728;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kSharedBlock.pieces, name, kNoSecondName, bytes, 0u, kTlsSet576, 0u, 0u);
    const uint32_t owners = PlaceOfPiece(ctx, kSharedBlock, piece);
    Store32(Load32(ctx.r13.u32) + tls::kActorFiringPositions, owners);
    // The addresses in it fit to where the piece lies now
    if (owners != 0)
        Call(ctx, base, hash_table_relocate, owners);
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kSharedBlock, piece);
})
