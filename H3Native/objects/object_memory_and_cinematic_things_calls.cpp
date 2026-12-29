// Functions for recording films, for the memory of the objects, for the things in cinematics, and for reading animations.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82098870, players_count_active);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820E3620, object_set_always_active);
H3_GAME_FUNCTION(820FC8C8, object_add_to_clusters);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82142CD8, effect_parameters_refresh);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(821A7DC8, film_writer_begin_packing);
H3_GAME_FUNCTION(821A7EA8, film_writer_write_packed);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(821FE0F0, sound_looping_start);
H3_GAME_FUNCTION(82240A28, cinematic_object_create);
H3_GAME_FUNCTION(82240B88, cinematic_object_find);
H3_GAME_FUNCTION(82285C70, memory_pool_new);
H3_GAME_FUNCTION(82285CD8, memory_pool_dispose);
H3_GAME_FUNCTION(822860B0, memory_pool_compact);
H3_GAME_FUNCTION(822BA9F8, object_create_anew);
H3_GAME_FUNCTION(822FF258, film_writer_note_chunk);
H3_GAME_FUNCTION(822FF2E8, film_writer_end_chunk);
H3_GAME_FUNCTION(82301180, cinematic_get_scene);
H3_GAME_FUNCTION(82301278, cinematic_scripting_object_coop_flags_valid);
H3_GAME_FUNCTION(82301330, cinematic_scripting_create_object);
H3_GAME_FUNCTION(82301498, cinematic_scripting_create_cinematic_object);
H3_GAME_FUNCTION(823015A0, cinematic_scripting_start_animation);
H3_GAME_FUNCTION(82313D70, particle_keep_distance);
H3_GAME_FUNCTION(82313EC0, particle_avoid_walls);
H3_GAME_FUNCTION(8231A950, object_connect_to_map);
H3_GAME_FUNCTION(8231ABC8, object_disconnect_from_map);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231BDA0, object_set_model_variant_index);
H3_GAME_FUNCTION(8231BE68, object_choose_look);
H3_GAME_FUNCTION(8231C860, named_object_make);
H3_GAME_FUNCTION(8231EC30, object_choose_colors);
H3_GAME_FUNCTION(8231FFB8, object_find_cluster);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(823201B0, objects_collect_children);
H3_GAME_FUNCTION(82320588, objects_find_fake_lightprobes);
H3_GAME_FUNCTION(82320618, object_find_fake_lightprobe);
H3_GAME_FUNCTION(823209F0, object_messages_add_to_buffer);
H3_GAME_FUNCTION(82320AC8, object_globals_add_to_buffer);
H3_GAME_FUNCTION(82320C60, object_names_add_to_buffer);
H3_GAME_FUNCTION(82320D38, object_draw_data_add_to_buffer);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(8232E728, unit_enter_seat_by_name);
H3_GAME_FUNCTION(82333390, lights_initialize);
H3_GAME_FUNCTION(82333488, lights_connect_to_new_parts);
H3_GAME_FUNCTION(82333588, lights_release_old_parts);
H3_GAME_FUNCTION(82335660, level_things_make);
H3_GAME_FUNCTION(82335830, widgets_delete_in_parts);
H3_GAME_FUNCTION(8233E470, damage_globals_add_to_buffer);
H3_GAME_FUNCTION(82349058, object_types_initialize);
H3_GAME_FUNCTION(8235AF70, unit_limit_lipsync_to_mouth_only);
H3_GAME_FUNCTION(8235BC40, custom_animation_relative);
H3_GAME_FUNCTION(82361278, scenery_animation_begin);
H3_GAME_FUNCTION(82364010, recycling_clear);
H3_GAME_FUNCTION(82364740, recycling_add_to_buffer);
H3_GAME_FUNCTION(8244F740, object_light_forget);
H3_GAME_FUNCTION(82577698, cluster_lists_new);
H3_GAME_FUNCTION(82577758, object_places_reset);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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

    // A scene of a cinematic {.., +4 the name of its fixed point, .., +36 (2 bytes) how its things are lit, .., +60 how many things, +64 the
    // things}, and each thing in it {its name, .., +52 its animations (a tag), .., +72 bits, .., +80 with how many players it is left out}
    constexpr uint32_t kSceneFixedPoint = 4, kSceneLight = 36, kThingCount = 60, kThings = 64;
    constexpr uint32_t kThingSize = 116, kThingAnimations = 52, kThingBits = 72, kThingLeftOut = 80;
    enum ThingBits : uint32_t { kIsPlaced = 1, kIsOfTheGame = 2, kIsEffect = 8, kThrowsNoShadow = 16 };

    // Is this cinematic running? There is one bit for each of 32; one without such a number always counts as running
    bool CinematicRuns(uint32_t cinematic)
    {
        constexpr uint32_t kMostNumbers = 1000;
        return cinematic > kMostNumbers || (cinematic < 32 && (Load32(kActiveCinematics) & ShiftBit(cinematic)) != 0);
    }

    // A thing of a scene, or 0 if it has none with this number
    uint32_t ThingOfScene(uint32_t scene, uint32_t number)
    {
        if (scene == 0 || int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(scene + kThingCount)))
            return 0;
        return Load32(scene + kThings) + number * kThingSize;
    }

    // The object that has this name in the level now, or NONE
    uint32_t NamedObject(const PPCContext& ctx, uint32_t name)
    {
        constexpr int32_t kNames = 2048;
        const int32_t number = int16_t(name);
        return number >= 0 && number < kNames ? Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(number) * 4) : kNone;
    }

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kObjectMemory = 8;  // the memory in which the objects lie
    constexpr uint32_t kClusterSolids = 12;  // which solid objects are in a part of the level
    constexpr uint32_t kSolidClusters = 16;  // in which parts of the level a solid object is ("collideable object cluster reference")
    constexpr uint32_t kSolidMarks = 20;  // a third table for solid objects
    constexpr uint32_t kClusterLoose = 24;  // which not solid objects are in a part of the level
    constexpr uint32_t kLooseClusters = 28;  // in which parts of the level a not solid object is
    constexpr uint32_t kLooseMarks = 32;  // a third table for not solid objects
    constexpr uint32_t kClusterLights = 36;  // which lights reach a part of the level ("cluster light reference")
    constexpr uint32_t kLightClusters = 40;  // which parts of the level a light reaches ("light cluster reference")
    constexpr uint32_t kLightMarks = 44;  // a third table for lights
    constexpr uint32_t kObjects = 168;

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x820009C0;  // an empty text
    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kTextObject = 0x8203EBC4;  // the text "object"
    constexpr uint32_t kConsoleName = 0x820428F0;  // the text "Xenon"
    constexpr uint32_t kTextObjects = 0x82042A64;  // the text "objects"
    constexpr uint32_t kTextRender = 0x82042A6C;  // the text "Render"
    constexpr uint32_t kTextOBJRenderData = 0x82042A74;  // the text "OBJ: Render Data"
    constexpr uint32_t kTextObjectGlobals = 0x82042A88;  // the text "object globals"
    constexpr uint32_t kTextObjectMessagingQueue = 0x82042A98;  // the text "object messaging queue"
    constexpr uint32_t kTextCollideableObject = 0x82042AB0;  // the text "collideable object"
    constexpr uint32_t kTextNoncollideableObject = 0x82042AC4;  // the text "noncollideable object"
    constexpr uint32_t kTextObjectNameList = 0x82042ADC;  // the text "object name list"
    constexpr uint32_t kTextWidget = 0x82042D08;  // the text "widget"
    constexpr uint32_t kTextDamageGlobals = 0x82042D18;  // the text "damage globals"
    constexpr uint32_t kTextRecyclingGroup = 0x820437A8;  // the text "recycling_group"
    constexpr uint32_t kTextRecyclingVolumes = 0x820437B8;  // the text "recycling_volumes"
    constexpr uint32_t kCopyQueue = 0x823206F8;  // a function that copies the messages for objects
    constexpr uint32_t kWidgetInitialize = 0x8273E320;  // for each kind of small thing, its function for the start of the game
    constexpr uint32_t kWidgetNewMap = 0x8273E324;  // for each kind of small thing, its function for a new level
    constexpr uint32_t kWidgetDispose = 0x8273E32C;  // for each kind of small thing, its function for the end of the game
    constexpr uint32_t kMoveKinds = 0x8273E4F0;  // a table: which numbers belong to a recorded move
    constexpr uint32_t kData9DA30 = 0x8279DA30;  // numbers at a fixed place
    constexpr uint32_t kData9DA3C = 0x8279DA3C;  // numbers at a fixed place
    constexpr uint32_t kData9DA48 = 0x8279DA48;  // numbers at a fixed place
    constexpr uint32_t kData9DA54 = 0x8279DA54;  // numbers at a fixed place
    constexpr uint32_t kData9DA60 = 0x8279DA60;  // numbers at a fixed place
    constexpr uint32_t kData9DA6C = 0x8279DA6C;  // numbers at a fixed place
    constexpr uint32_t kData9DA78 = 0x8279DA78;  // numbers at a fixed place
    constexpr uint32_t kData9DA84 = 0x8279DA84;  // numbers at a fixed place
    constexpr uint32_t kData9DA90 = 0x8279DA90;  // numbers at a fixed place
    constexpr uint32_t kData9DA9C = 0x8279DA9C;  // numbers at a fixed place
    constexpr uint32_t kData9DAA8 = 0x8279DAA8;  // numbers at a fixed place
    constexpr uint32_t kData9DAB4 = 0x8279DAB4;  // numbers at a fixed place
    constexpr uint32_t kData9DB70 = 0x8279DB70;  // numbers at a fixed place
    constexpr uint32_t kData9DB8C = 0x8279DB8C;  // numbers at a fixed place
    constexpr uint32_t kData9DC38 = 0x8279DC38;  // numbers at a fixed place
    constexpr uint32_t kData9DC44 = 0x8279DC44;  // numbers at a fixed place
    constexpr uint32_t kObjectMemoryIsReady = 0x827F1954;  // 1 while there is memory for objects
}

// Adds some bytes to a film that is being recorded. If that fails, the recording is stopped.
//   In:  r3 writer: the film: +12 how many bytes it has
//        r4 bytes: what to write
//        r5 size: how many bytes
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(822FEDC0, film_writer_write, {
    const uint32_t writer = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The bytes are packed before they go into the file
    const uint32_t wasWritten = Call(ctx, base, film_writer_write_packed, writer + 4400, bytes, size, 0u);
    if (True(wasWritten))
    {
        Store32(writer + 12, Load32(writer + 12) + size);
        return 1;
    }
    // Function 1 of a film: stop it
    CallMethod(ctx, base, writer, 4);
    return 0;
})

// Begins the next piece of a film that is being recorded. If that fails, the recording is stopped.
//   In:  r3 writer: the film: +8 which piece, +12 the time
//        r4 time: the time of the piece
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(822FEE30, film_writer_begin_chunk, {
    const uint32_t writer = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(writer + 12, time);
    const uint32_t wasEnded = Call(ctx, base, film_writer_end_chunk, writer);
    // The next one: note where it begins
    if (True(wasEnded))
    {
        Store32(writer + 8, Load32(writer + 8) + 1);
        const uint32_t wasBegun = Call(ctx, base, film_writer_note_chunk, writer);
        if (True(wasBegun))
            return 1;
    }
    // Function 1 of a film: stop it
    CallMethod(ctx, base, writer, 4);
    return 0;
})

// Notes where a piece of a film begins, for up to ten pieces.
//   In:  r3 writer: the film: +8 which piece, +300 how much has been written
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(822FF258, film_writer_note_chunk, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t piece = Load32(writer + 8);
    // 24 bytes for each of the ten pieces
    if (int32_t(piece) >= 10)
        return 0;
    const uint32_t offset = piece * 24;
    Store32(kFilmPieces + offset, 0);
    Store32(kFilmPiecePlaces + offset, Load32(Load32(writer + 288) + 268) + Load32(writer + 300));
    const uint32_t position = CallMethod(ctx, base, writer, 20);
    Store32(kFilmPieceResults + offset, position);
    // Each piece is packed on its own, so that one can begin to watch at any of them
    const uint32_t isFine = Call(ctx, base, film_writer_begin_packing, writer + 4400);
    if (True(isFine))
        return 1;
    return 0;
})

// Fills in a part of a crash dump: facts about the program. The dump has the form of Windows, where this part is MINIDUMP_MISC_INFO.
//   In:  r4 numbers: where they go (24 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(822FF9E8, minidump_fill_misc_info, {
    const uint32_t numbers = ctx.r4.u32;
    if (numbers == 0)
        return ctx.r3.u32;
    // {its size, +4 what is filled in: 1 the number of the program, +8 that number, always the same, +12 times}
    Store32(numbers, 24);
    Store32(numbers + 8, 0xA5C0B46F);
    Store32(numbers + 12, 0);
    Store32(numbers + 4, 1);
    Store32(numbers + 16, 0);
    Store32(numbers + 20, 0);
    return ctx.r3.u32;
})

// Fills in a part of a crash dump: facts about the machine. The dump has the form of Windows, where this part is MINIDUMP_SYSTEM_INFO.
//   In:  r4 numbers: where they go (48 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(822FFA20, minidump_fill_system_info, {
    const uint32_t numbers = ctx.r4.u32;
    if (numbers == 0)
        return ctx.r3.u32;
    // Processor: kind 3 (PowerPC), level, revision; +6 how many, +7 kind of product
    Store16(numbers, 3);
    Store16(numbers + 2, 1);
    Store16(numbers + 4, 1);
    Store8(numbers + 6, 2);
    Store8(numbers + 7, 1);
    // System: version 5.1, build 2920, platform 2
    Store32(numbers + 8, 5);
    Store32(numbers + 12, 1);
    Store32(numbers + 16, 2920);
    Store32(numbers + 20, 2);
    Store16(numbers + 28, 0);
    Store64(numbers + 32, 0);
    Store64(numbers + 40, 0);
    Store32(numbers + 24, 0);
    return ctx.r3.u32;
})

// Fills in a part of a crash dump: the name of the machine, "Xenon".
//   In:  r4 text: where the name goes, or 0
//        r5 size: how many bytes there are
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(822FFA78, minidump_fill_console_name, {
    const uint32_t argument1 = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (text == 0)
        return argument1;
    Call(ctx, base, csstrncpy, text, kConsoleName, size);
    // The text must have an end, also when it was cut
    Store8(text + size - 1, 0);
    return text;
})

// Finds room for a list of numbers in a packed block, and notes where the list begins. Lists begin at multiples of 4.
//   In:  r3 the list: +4 where to note its beginning, +8 how many numbers it has
//        r4 the block: +8 how much is used
H3_REPLACE_INT(822FFAD0, packed_list_place, {
    const uint32_t list = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t count = Load32(list + 8);
    const uint32_t header = Load32(list + 4);
    // An empty list doesn't lie anywhere
    if (count == 0)
    {
        Store32(header, count);
        Store32(header + 4, 0);
        return ctx.r3.u32;
    }
    // Round up to the next multiple of 4, and reserve 4 bytes for each number
    const uint32_t used = Load32(block + 8);
    const uint32_t usedRounded = used + 3;
    Store32(block + 8, (count << 2) + (usedRounded & 0xFFFFFFFC));
    Store32(header + 4, usedRounded & 0xFFFFFFFC);
    Store32(header, count);
    return ctx.r3.u32;
})

// Asks for memory for a table in the block that is shared with the part that draws.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(823004D8, draw_buffer_add_table_428, {
    constexpr uint32_t kGameStateConnectTls428 = 0x823004C0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticleEmitters, kGameStateConnectTls428);
})

// Gives the memory of that table back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82300578, draw_buffer_remove_table_428, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kParticleEmitters + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Does nothing.
H3_REPLACE_INT(8230075C, unused_function_8230075c, {
    return ctx.r3.u32;
})

// Reads the numbers of a recorded move from packed bytes. A table tells how many bits belong to which number.
//   In:  r3 move: where the numbers go (124 bytes)
//        r4 bytesAt: where the packed bytes are; is moved on
//        r5 level: how much was recorded: 1 or more groups of numbers
//   Out: r3 = a leftover
H3_REPLACE_INT(823010C0, recorded_move_unpack, {
    const uint32_t move = ctx.r3.u32, bytesAt = ctx.r4.u32, level = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 64);
    // Begin with everything 0
    Call(ctx, base, memory_fill, move, 0u, 124u);
    Store16(move + 12, kNone);
    // The first group is always there. A group's table {.., +4 for each number: how many bytes, where in the move (or NONE to skip them), ..},
    // 12 bytes each, until NONE
    const uint32_t groups = level <= 1 ? 1 : level;
    uint32_t answer = move;
    for (uint32_t group = 0; group < groups; ++group)
        for (uint32_t number = Load32(kMoveKinds + group * 4) + 4; Load32(number) != kNone; number += 12)
        {
            if (const uint32_t to = Load32(number + 4); to != kNone)
                answer = Call(ctx, base, memory_copy, move + to, Load32(bytesAt), Load32(number));
            Store32(bytesAt, Load32(number) + Load32(bytesAt));
        }
    return answer;
})

// Says whether a thing in a cinematic is shown with this many players. In the campaign each thing can be left out for some numbers of
// players.
//   In:  r3 the cinematic
//        r4 sceneNumber: the scene
//        r5 objectNumber: the thing
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82301278, cinematic_scripting_object_coop_flags_valid, {
    constexpr uint32_t kCampaign = 1;  // a kind of game
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, objectNumber = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t thing = ThingOfScene(Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber), objectNumber);
    if (thing == 0)
        return 0;
    const uint32_t players = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign ? Call(ctx, base, players_count_active) : 0;
    // Bit 0: not with one player, bit 1: not with two, and so on
    return (Load32(thing + kThingLeftOut) & ShiftBit(players - 1)) == 0;
})

// Creates a thing of a cinematic that has a name in the level, and makes it visible.
//   In:  r3 the cinematic, or NONE
//        r4 sceneNumber: the scene
//        r5 objectNumber: the thing
//        r6 name: the number of its name (2 bytes)
//   Out: r3 = a leftover
H3_REPLACE_INT(82301330, cinematic_scripting_create_object, {
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, objectNumber = ctx.r5.u32, name = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber);
    const uint32_t thing = CinematicRuns(cinematic) ? ThingOfScene(scene, objectNumber) : 0;
    if (thing == 0)
        return ctx.r3.u32;
    // Effects are only created if they don't exist yet, all others always anew
    if ((Load32(thing + kThingBits) & kIsEffect) == 0)
        Call(ctx, base, object_create_anew, name);
    else if (int16_t(name) != -1 && NamedObject(ctx, name) == kNone)
        Call(ctx, base, named_object_make, name, 0u, 0u);
    // Show it, and keep it awake
    if (const uint32_t object = NamedObject(ctx, name); object != kNone)
    {
        Call(ctx, base, object_set_hidden, object, 0u);
        Call(ctx, base, object_set_always_active, object, 1u);
    }
    return ctx.r3.u32;
})

// Creates a thing that exists only in a cinematic, and makes it visible.
//   In:  r3 the cinematic, or NONE
//        r4 sceneNumber: the scene
//        r5 objectNumber: the thing
//   Out: r3 = a leftover
H3_REPLACE_INT(82301498, cinematic_scripting_create_cinematic_object, {
    constexpr uint32_t kIsOfCinematic = 1 << 21;  // a bit of an object
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, objectNumber = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber);
    const uint32_t thing = CinematicRuns(cinematic) ? ThingOfScene(scene, objectNumber) : 0;
    if (thing == 0)
        return ctx.r3.u32;
    // Create it, show it, and keep it awake
    Call(ctx, base, cinematic_object_create, thing);
    const uint32_t object = Call(ctx, base, cinematic_object_find, thing);
    if (object != kNone)
    {
        Call(ctx, base, object_set_hidden, object, 0u);
        Call(ctx, base, object_set_always_active, object, 1u);
        const uint32_t data = Data(ctx, object);
        Store32(data + 4, Load32(data + 4) | kIsOfCinematic);
    }
    return ctx.r3.u32;
})

// Lets a thing in a cinematic play its animation. It moves relative to a fixed point of the scene.
//   In:  r3 the cinematic
//        r4 sceneNumber: the scene
//        r5 objectNumber: the thing
//        r6 object: the object that plays it, or NONE
//        r7 animation: the name of the animation
//   Out: r3 = a leftover
H3_REPLACE_INT(823015A0, cinematic_scripting_start_animation, {
    constexpr uint32_t kBipedsVehiclesCreatures = 0x1003, kSceneryAndMachines = 0x2040;  // kinds of objects, one bit each
    constexpr uint32_t kType = 154;                                                      // in the data of an object
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, objectNumber = ctx.r5.u32, object = ctx.r6.u32;
    const uint32_t animation = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber);
    const uint32_t thing = ThingOfScene(scene, objectNumber);
    if (thing == 0 || object == kNone)
        return ctx.r3.u32;
    // Effects have no animation
    const uint32_t type = ShiftBit(uint32_t(Byte(Data(ctx, object) + kType)));
    if ((Load32(thing + kThingBits) & kIsEffect) != 0)
        return ctx.r3.u32;
    if ((type & kSceneryAndMachines) == 0)
    {
        if ((type & kBipedsVehiclesCreatures) != 0)
        {
            const uint32_t fixedPoint = Call(ctx, base, cinematic_object_find, scene + kSceneFixedPoint);
            Call(ctx, base, custom_animation_relative, object, Load32(thing + kThingAnimations), animation, 0u, fixedPoint);
            Call(ctx, base, unit_limit_lipsync_to_mouth_only, object, 1u);
        }
    }
    else
    {
        const uint32_t fixedPoint = Call(ctx, base, cinematic_object_find, scene + kSceneFixedPoint);
        Call(ctx, base, scenery_animation_begin, object, Load32(thing + kThingAnimations), animation, 0u, fixedPoint, 1u, 0u);
    }
    return ctx.r3.u32;
})

// Creates a thing of a cinematic if this many players see it, and lets it play its animation.
//   In:  r3 the cinematic, or NONE
//        r4 sceneNumber: the scene
//        r5 objectNumber: the thing
//        r6 name: the number of its name in the level, if it has one (2 bytes)
//        r7 existingObject: the object, if it exists already
//        r8 animation: the name of the animation
//        r9 isWanted: 0 to do nothing
//   Out: r3 = a leftover
H3_REPLACE_INT(823016C8, cinematic_create_and_animate, {
    enum Light : int32_t { kGameDecides = 0, kAlwaysAnew = 2 };  // "reset object lighting"
    constexpr int32_t kFewThings = 100;
    constexpr uint32_t kHasNoShadow = 1 << 16;  // a bit of an object
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, objectNumber = ctx.r5.u32, name = ctx.r6.u32;
    const uint32_t existingObject = ctx.r7.u32, animation = ctx.r8.u32, isWanted = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber);
    const uint32_t thing = CinematicRuns(cinematic) ? ThingOfScene(scene, objectNumber) : 0;
    if (thing == 0 || !True(Call(ctx, base, cinematic_scripting_object_coop_flags_valid, cinematic, sceneNumber, objectNumber))
        || !True(isWanted))
        return ctx.r3.u32;

    // Take the object that exists, create the one with this name, or create one only for the cinematic
    uint32_t object = existingObject;
    const uint32_t bits = Load32(thing + kThingBits);
    if ((bits & kIsOfTheGame) == 0 && (bits & kIsPlaced) != 0)
    {
        Call(ctx, base, cinematic_scripting_create_object, cinematic, sceneNumber, objectNumber, name);
        object = NamedObject(ctx, name);
    }
    else if ((bits & kIsOfTheGame) == 0)
    {
        Call(ctx, base, cinematic_scripting_create_cinematic_object, cinematic, sceneNumber, objectNumber);
        object = Call(ctx, base, cinematic_object_find, thing);
    }
    if (object != kNone)
    {
        // It throws no shadow on the light of the level: note that, and then anew in which rooms of the level it is
        if ((Load32(thing + kThingBits) & kThrowsNoShadow) != 0)
        {
            const uint32_t data = Data(ctx, object);
            Store32(data + 4, Load32(data + 4) | kHasNoShadow);
            Call(ctx, base, object_add_to_clusters, object);
        }
        // Find out anew how it is lit. If the game decides, only in scenes with few things
        const int32_t light = Short(scene + kSceneLight);
        if (light == kAlwaysAnew || (light == kGameDecides && int32_t(Load32(scene + kThingCount)) < kFewThings))
            Call(ctx, base, object_light_forget, object);
    }
    // At last, the animation
    if ((Load32(thing + kThingBits) & kIsEffect) == 0)
        Call(ctx, base, cinematic_scripting_start_animation, cinematic, sceneNumber, objectNumber, object, animation);
    return ctx.r3.u32;
})

// Starts the music, or another sound, of a cinematic.
//   In:  r3 the cinematic
//        r4 sceneNumber: the scene
//        r5 shotNumber: the shot
//        r6 soundNumber: which of its sounds
//   Out: r3 = a leftover
H3_REPLACE_INT(823019F0, cinematic_scripting_start_music, {
    const uint32_t cinematic = ctx.r3.u32, sceneNumber = ctx.r4.u32, shotNumber = ctx.r5.u32, soundNumber = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, cinematic, sceneNumber);
    if (scene == 0)
        return 0;
    // Is there such a shot (164 bytes each), and such a sound in it?
    if (int32_t(shotNumber) < 0)
        return scene;
    if (int32_t(shotNumber) >= int32_t(Load32(scene + 72)))
        return scene;
    const uint32_t shots = Load32(scene + 76);
    const uint32_t offset = shotNumber * 164;
    const uint32_t shot = offset + shots;
    if (shot == 0)
        return scene;
    if (int32_t(soundNumber) < 0)
        return scene;
    if (int32_t(soundNumber) >= int32_t(Load32(shot + 68)))
        return scene;
    const uint32_t sounds = Load32(shot + 72);
    // {bits, +4 the sound, a reference to a tag, +20 in which frame}
    const uint32_t offset2 = soundNumber * 24;
    const uint32_t sound = sounds + offset2;
    const uint32_t soundKind = Load32(sound + 4);
    // A single sound ("snd!")
    if (soundKind == 0x736E6421)
    {
        ctx.f1.f64 = Real(kOne);
        return Call(ctx, base, scripted_sound_play, Load32(sound + 16), kNone, 0u, 0u, 0u, kNone, 0u);
    }
    // Or a sound that goes on and on ("lsnd")
    if (soundKind != 0x6C736E64)
        return scene;
    ctx.f1.f64 = Real(kOne);
    return Call(ctx, base, sound_looping_start, Load32(sound + 16), kNone, 0u, 0u);
})

// Reads the place of a bone that doesn't move during an animation.
//   In:  r3 animation: the packed animation: +12 where the places are
//        r4 the bone
//        r9 result: gets it at +16 (three numbers)
H3_REPLACE_INT(82307B90, animation_codec_static_get_position, {
    const uint32_t animation = ctx.r3.u32, bone = ctx.r4.u32, result = ctx.r9.u32;
    const uint32_t places = Load32(animation + 12);
    // Three numbers for each bone
    const uint32_t offset = bone * 12;
    const uint32_t positionOffset = places + offset;
    const uint32_t position = positionOffset + animation;
    // (Copied as they are: x, y, z)
    const uint32_t y = Load32(position + 4);
    const uint32_t z = Load32(position + 8);
    Store32(result + 16, Load32(position));
    Store32(result + 20, y);
    Store32(result + 24, z);
    return ctx.r3.u32;
})

// Reads the size of a bone that doesn't change during an animation.
//   In:  r3 animation: the packed animation: +16 where the sizes are
//        r4 the bone
//        r9 result: gets it at +28
H3_REPLACE_INT(82307BC8, animation_codec_static_get_scale, {
    const uint32_t animation = ctx.r3.u32, bone = ctx.r4.u32, result = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(result + 28, Real(Load32(animation + 16) + (bone << 2) + animation));
    return ctx.r3.u32;
})

// Reads the turn of a bone in one frame of an animation.
//   In:  r3 animation: the packed animation: +20 how many bytes a bone has
//        r4 the bone
//        r5 the frame
//        r9 result: gets it at +0 (four numbers)
H3_REPLACE_INT(82307DA0, animation_codec_frames_get_rotation, {
    const uint32_t animation = ctx.r3.u32, bone = ctx.r4.u32, frame = ctx.r5.u32, result = ctx.r9.u32;
    const uint32_t bytesPerBone = Load32(animation + 20);
    // All frames of a bone lie together: four numbers for each
    const uint32_t frameOffset = frame << 4;
    const uint32_t boneOffset = bytesPerBone * bone;
    const uint32_t boneData = boneOffset + animation;
    const uint32_t turns = boneData + 32;
    const uint32_t turn = frameOffset + turns;
    // (Copied as they are: x, y, z, w)
    const uint32_t y = Load32(turn + 4);
    const uint32_t z = Load32(turn + 8);
    const uint32_t w = Load32(turn + 12);
    Store32(result, Load32(turn));
    Store32(result + 4, y);
    Store32(result + 8, z);
    Store32(result + 12, w);
    return ctx.r3.u32;
})

// Reads the place of a bone in one frame of an animation.
//   In:  r3 animation: the packed animation: +12 where the places are, +24 how many bytes a bone has
//        r4 the bone
//        r5 the frame
//        r9 result: gets it at +16 (three numbers)
H3_REPLACE_INT(82307DE0, animation_codec_frames_get_position, {
    const uint32_t animation = ctx.r3.u32, bone = ctx.r4.u32, frame = ctx.r5.u32, result = ctx.r9.u32;
    const uint32_t bytesPerBone = Load32(animation + 24);
    const uint32_t places = Load32(animation + 12);
    // All frames of a bone lie together: three numbers for each
    const uint32_t frameOffset = frame * 12;
    const uint32_t boneOffset = bytesPerBone * bone;
    const uint32_t boneStart = boneOffset + places;
    const uint32_t bonePositions = boneStart + animation;
    const uint32_t position = frameOffset + bonePositions;
    // (Copied as they are: x, y, z)
    const uint32_t y = Load32(position + 4);
    const uint32_t z = Load32(position + 8);
    Store32(result + 16, Load32(position));
    Store32(result + 20, y);
    Store32(result + 24, z);
    return ctx.r3.u32;
})

// Reads the size of a bone in one frame of an animation.
//   In:  r3 animation: the packed animation: +16 where the sizes are, +28 how many bytes a bone has
//        r4 the bone
//        r5 the frame
//        r9 result: gets it at +28
H3_REPLACE_INT(82307E20, animation_codec_frames_get_scale, {
    const uint32_t animation = ctx.r3.u32, bone = ctx.r4.u32, frame = ctx.r5.u32, result = ctx.r9.u32;
    Store32(result + 28, Load32(Load32(animation + 28) * bone + Load32(animation + 16) + (frame << 2) + animation));
    return ctx.r3.u32;
})

// Lets particles move like a swarm of insects: each one keeps a distance to its nearest neighbour, flies in the same direction, and is
// drawn to the middle.
//   In:  r3 mover: this kind of movement: +8 its numbers
//        r4 source: what the numbers depend on
//        r5 emitter: where the particles come from: +64 the middle
//        r6 first: the first particle, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(82313FD0, particles_apply_swarm, {
    // A particle {.., +4 the next one, .., +44 where it is, +56 how it moves, ..}
    constexpr uint32_t kNext = 4, kPlace = 44, kSpeed = 56, kParticleSize = 124;
    // The numbers of this movement. Each can depend on the particle's age, on chance and so on, and is worked out for each particle
    constexpr uint32_t kNearDistance = 4, kNearStrength = 40, kMiddleRadius = 76, kMiddleStrength = 112, kSameDirection = 148;
    constexpr uint32_t kWallDistance = 184, kSlowest = 220, kFastest = 256, kStrongest = 292;
    constexpr uint32_t kOfParticle = 0x01EE84F1;  // what the numbers can depend on: the bits that differ between particles
    struct Vector { double x, y, z; };
    const uint32_t emitter = ctx.r5.u32, first = ctx.r6.u32, numbers = Load32(ctx.r3.u32 + 8);
    const double seconds = ctx.f1.f64;  // how long this step is
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const double zero = Real(kZero), one = Real(kOne), almostNothing = Real(kAlmostNothing2);

    // What the numbers depend on {.., +108 which are needed, +112 which are known, .., +128 the particle}
    const uint32_t inputs = frame.Address(64), push = frame.Address(0);
    StoreFloat(inputs + 80, zero);
    Store32(inputs + 108, Load32(kEffectSources));
    Store32(inputs + 112, 0x100000);
    for (uint32_t at = 116; at <= 128; at += 4)
        Store32(inputs + at, 0);
    Call(ctx, base, effect_parameters_set_real_source, inputs, ctx.r4.u32);
    const auto Number = [&](uint32_t which) {
        Call(ctx, base, effect_property_get, numbers + which, inputs);
        return ctx.f1.f64;
    };

    const auto VectorAt = [&](uint32_t place) { return Vector{Real(place), Real(place + 4), Real(place + 8)}; };
    const auto Between = [](const Vector& to, const Vector& from) {
        return Vector{Single(to.x - from.x), Single(to.y - from.y), Single(to.z - from.z)};
    };
    // The squares of three numbers, added in this order from the last to the first (another order would round in another way)
    const auto Squares = [](double a, double b, double c) { return Single(a * a + Single(b * b + Single(c * c))); };
    // Makes a vector 1 long, if it isn't almost nothing. Its squared length is known already
    const auto Normalize = [&](Vector& v, double squared) {
        const double length = Single(std::sqrt(squared));
        if (std::fabs(length) < almostNothing)
            return;
        const double scale = Single(one / length);
        v = {Single(v.x * scale), Single(v.y * scale), Single(v.z * scale)};
    };
    const auto AddPush = [&](const Vector& by, double strength) {
        StoreFloat(push, Single(Single(by.x * strength) + Real(push)));
        StoreFloat(push + 4, Single(Single(by.y * strength) + Real(push + 4)));
        StoreFloat(push + 8, Single(Single(by.z * strength) + Real(push + 8)));
    };

    uint32_t known = Load32(inputs + 112);
    for (uint32_t current = first, next; current != kNone; current = next)
    {
        const uint32_t particle = TlsElement(ctx, tls::kParticles, current, kParticleSize);
        next = Load32(particle + kNext);
        // Look up again what differs between particles
        const uint32_t needed = Load32(inputs + 108) & kOfParticle;
        known &= ~kOfParticle;
        Store32(inputs + 112, known);
        Store32(inputs + 128, particle);
        if (needed != 0)
        {
            Call(ctx, base, effect_parameters_refresh, inputs, needed);
            known = Load32(inputs + 112) | needed;
            Store32(inputs + 112, known);
        }

        // Its nearest neighbour: compares it with all others
        double nearestDistance = zero;
        uint32_t nearest = 0;
        for (uint32_t i = first; i != kNone;)
        {
            const uint32_t other = TlsElement(ctx, tls::kParticles, i, kParticleSize);
            i = Load32(other + kNext);
            if (other == particle)
                continue;
            const Vector to = Between(VectorAt(particle + kPlace), VectorAt(other + kPlace));
            const double distance = Squares(to.y, to.x, to.z);
            if (distance < nearestDistance || nearest == 0)
            {
                nearest = other;
                nearestDistance = distance;
            }
        }

        const double slowest = Number(kSlowest), fastest = Number(kFastest), strongest = Number(kStrongest);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(push + axis, zero);
        if (nearest != 0)
        {
            // Keep a distance to the neighbour
            const double strength = Number(kNearStrength), distance = Number(kNearDistance);
            ctx.f1.f64 = distance;
            ctx.f2.f64 = strength;
            Call(ctx, base, particle_keep_distance, particle, nearest, 0u, 0u, push);
            // And fly in the same direction
            const double sameDirection = Number(kSameDirection);
            Vector own = VectorAt(particle + kSpeed), others = VectorAt(nearest + kSpeed);
            Normalize(own, Squares(own.z, own.x, own.y));
            Normalize(others, Squares(others.z, others.x, others.y));
            AddPush(Between(others, own), sameDirection);
        }
        // A pull to the middle, stronger from farther away
        const double middleStrength = Number(kMiddleStrength), middleRadius = Number(kMiddleRadius);
        if (middleRadius > zero)
        {
            Vector toMiddle = Between(VectorAt(emitter + 64), VectorAt(particle + kPlace));
            const double squared = Squares(toMiddle.y, toMiddle.x, toMiddle.z);
            Normalize(toMiddle, squared);
            AddPush(toMiddle, Single(Single(Single(std::sqrt(squared)) / middleRadius) * middleStrength));
        }
        // And away from a wall that it is about to fly into
        ctx.f1.f64 = Number(kWallDistance);
        Call(ctx, base, particle_avoid_walls, particle, 0u, push);

        // How much the push changes the speed in this step, but not more than the strongest one
        const Vector pushed = VectorAt(push);
        Vector change = {Single(pushed.x * seconds), Single(pushed.y * seconds), Single(pushed.z * seconds)};
        const double squared = Squares(change.x, change.z, change.y);
        if (Single(std::sqrt(squared)) > strongest)
        {
            Normalize(change, squared);
            change = {Single(change.x * strongest), Single(change.y * strongest), Single(change.z * strongest)};
        }
        // The new speed is three quarters of the old one and one quarter of the wanted one: so it turns smoothly
        const auto Mix = [&](double old, double by) {
            return Single(Single(old * Real(kThreeQuarters)) + Single(Single(old + by) * Real(kQuarter)));
        };
        const Vector old = VectorAt(particle + kSpeed);
        Vector speed = {Mix(old.x, change.x), Mix(old.y, change.y), Mix(old.z, change.z)};
        // Not faster than the fastest, and not slower than the slowest
        const double speedSquared = Squares(speed.x, speed.z, speed.y);
        const bool isTooFast = speedSquared > Single(fastest * fastest), isTooSlow = speedSquared < Single(slowest * slowest);
        if (isTooFast || isTooSlow)
        {
            const double limit = isTooFast ? fastest : slowest;
            Normalize(speed, Squares(speed.z, speed.x, speed.y));
            speed = {Single(speed.x * limit), Single(speed.y * limit), Single(speed.z * limit)};
        }
        StoreFloat(particle + kSpeed, speed.x);
        StoreFloat(particle + kSpeed + 4, speed.y);
        StoreFloat(particle + kSpeed + 8, speed.z);
    }
    return 0;
})

// Reads the place of a bone from an animation that is not packed.
//   In:  r3 the animation: +12 where the places are, +24 how many bytes a frame has
//        r4 the frame
//        r5 the bone
//        r9 result: gets it at +16 (three numbers)
H3_REPLACE_INT(823148B8, animation_codec_uncompressed_get_position, {
    const uint32_t animation = ctx.r3.u32, frame = ctx.r4.u32, bone = ctx.r5.u32, result = ctx.r9.u32;
    const uint32_t bytesPerFrame = Load32(animation + 24);
    const uint32_t places = Load32(animation + 12);
    // Here all bones of a frame lie together: three numbers for each
    const uint32_t frameOffset = bytesPerFrame * frame;
    const uint32_t frameStart = frameOffset + places;
    const uint32_t boneOffset = bone * 12;
    const uint32_t positionOffset = frameStart + boneOffset;
    const uint32_t position = positionOffset + animation;
    // (Copied as they are: x, y, z)
    const uint32_t y = Load32(position + 4);
    const uint32_t z = Load32(position + 8);
    Store32(result + 16, Load32(position));
    Store32(result + 20, y);
    Store32(result + 24, z);
    return ctx.r3.u32;
})

// Reads the size of a bone from an animation that is not packed.
//   In:  r3 the animation: +16 where the sizes are, +28 how many bytes a frame has
//        r4 the frame
//        r5 the bone
//        r9 result: gets it at +28
H3_REPLACE_INT(82314900, animation_codec_uncompressed_get_scale, {
    const uint32_t animation = ctx.r3.u32, frame = ctx.r4.u32, bone = ctx.r5.u32, result = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(result + 28, Real(Load32(animation + 28) * frame + Load32(animation + 16) + (bone << 2) + animation));
    return ctx.r3.u32;
})

// Unpacking has used up its bytes: gives back what is known, and lets the one who has asked for it go on. (The work goes on later at
// this place.)
//   In:  r3 state: the state of unpacking
//        r4 reason: why it stops; 0 counts as -9
//        r8 sixth
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82314928, inflate_wait_for_more, {
    const uint32_t state = ctx.r3.u32, reason = ctx.r4.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t reasonNow = reason == 0 ? 0xFFFFFFF7 : reason;
    // Tell the one who asked how many bytes and how much room are left
    const uint32_t bytesLeftAt = Load32(state + 6140);
    Store32(bytesLeftAt, Load32(bytesLeftAt) - Load32(state + 6152));
    const uint32_t roomLeftAt = Load32(state + 6144);
    const uint32_t roomUsed = Load32(state + 6164);
    const uint32_t roomLeft = Load32(roomLeftAt);
    const uint32_t roomLeftNow = roomLeft - roomUsed;
    Store32(roomLeftAt, roomLeftNow);
    Store32(state + 6172, reasonNow);
    const uint32_t otherFiber = Load32(state + 6180);
    // Unpacking runs on a stack of its own (a "fiber"): go over to the other one. It can come back later
    if (otherFiber != 0)
        Call(ctx, base, SwitchToFiber, otherFiber, reasonNow, 0u, 0u, 0u, sixth, roomLeft, roomLeftNow);
    // Nobody to go back to: that can't happen
    return Call(ctx, base, game_abort);
})

// Notes in the list of objects where the memory of an object is.
//   In:  r3 the object
//        r4 offset: where it lies in the memory of the objects, or 0 for nowhere
H3_REPLACE_INT(823176D8, object_entry_set_memory, {
    const uint32_t object = ctx.r3.u32, offset = ctx.r4.u32;
    const uint32_t entry = ObjectEntry(ctx, object);
    Store32(entry + 8, offset);
    // +8 keeps the distance, which stays true when the memory is stored; +12 the address itself
    if (offset != 0)
    {
        Store32(entry + 12, TlsSlot(ctx, tls::kObjectPool) + offset);
        return ctx.r3.u32;
    }
    Store32(entry + 12, 0);
    return ctx.r3.u32;
})

// Prepares everything for objects when the game starts: asks for memory for all lists.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82317720, objects_initialize, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t damageGlobals = Call(ctx, base, damage_globals_add_to_buffer, kData9DB8C, kTextDamageGlobals, 0u, 2064u);
    Store32(Load32(ctx.r13.u32) + tls::kDamageGlobals, damageGlobals);
    // Small things attached to objects
    const uint32_t widgets = Call(ctx, base, data_make, kTextWidget, 64u, 12u, 0u, kData9DB70);
    Store32(Load32(ctx.r13.u32) + tls::kWidgets, widgets);
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t function = Load32(kWidgetInitialize + (index << 6));
        if (function != 0)
            CallIndirect(ctx, base, function);
    }
    Call(ctx, base, object_types_initialize);
    Call(ctx, base, lights_initialize);
    // Clearing away old objects
    const uint32_t recyclingGroups = Call(ctx, base, data_make, kTextRecyclingGroup, 128u, 20u, 0u, kData9DC38);
    Store32(Load32(ctx.r13.u32) + tls::kRecyclingGroups, recyclingGroups);
    const uint32_t recycling = Call(ctx, base, recycling_add_to_buffer, kData9DC44, kTextRecyclingVolumes, 0u, 328u);
    Store32(Load32(ctx.r13.u32) + tls::kRecyclingVolumes, recycling);
    Call(ctx, base, memory_fill, recycling, 0u, 328u);
    Call(ctx, base, recycling_clear);
    // At most 2,048 objects, with 1.5 megabytes of memory
    Store32(kDrawDataCount, 2048);
    const uint32_t objects = Call(ctx, base, data_make, kTextObject, 2048u, 16u, 0u, kData9DA48);
    Store32(Load32(ctx.r13.u32) + tls::kObjects, objects);
    const uint32_t objectMemory = Call(ctx, base, memory_pool_new, kTextObjects, 0x180000u, 1u, kData9DA6C);
    Store32(Load32(ctx.r13.u32) + tls::kObjectPool, objectMemory);
    Store8(kObjectMemoryIsReady, 0);
    // What is kept for drawing them
    const uint32_t drawData = Call(ctx, base, object_draw_data_add_to_buffer, kData9DA60, kTextOBJRenderData, kTextRender, 8192u);
    const uint32_t count = Load32(kDrawDataCount);
    Store32(Load32(ctx.r13.u32) + tls::kObjectRenderData, drawData);
    if (int32_t(count) > 0 && count != 0)
    {
        uint32_t left = count;
        uint32_t at = drawData;
        do
        {
            Store32(at, kNone);
            left = left - 1;
            at = at + 4;
        } while (left != 0);
    }
    // Facts about all objects, and messages between them
    const uint32_t objectGlobals = Call(ctx, base, object_globals_add_to_buffer, kData9DA3C, kTextObjectGlobals, 0u, 0x5E64u);
    Store32(Load32(ctx.r13.u32) + tls::kObjectGlobals, objectGlobals);
    Call(ctx, base, memory_fill, objectGlobals, 0u, 0x5E64u);
    Call(ctx, base, memory_fill, kObjectSearches, 0u, 0x8010u);
    const uint32_t messages = Call(ctx, base, object_messages_add_to_buffer, kData9DA30, kTextObjectMessagingQueue, 0u, 0x4104u, 4u);
    Store32(Load32(ctx.r13.u32) + tls::kObjectMessages, messages);
    Call(ctx, base, shared_list_clear_2048, messages);
    // The objects with a name, and what is in which part of the level
    const uint32_t namedObjects = Call(ctx, base, object_names_add_to_buffer, kData9DA54, kTextObjectNameList, 0u, 8192u);
    Store32(Load32(ctx.r13.u32) + tls::kNamedObjects, namedObjects);
    Call(ctx, base, cluster_lists_new, Load32(ctx.r13.u32) + tls::kClusterCollideables, kTextCollideableObject, 20u, kData9DA78, kData9DA84,
        kData9DA90);
    return Call(ctx, base, cluster_lists_new, Load32(ctx.r13.u32) + tls::kClusterNoncollideables, kTextNoncollideableObject, 20u, kData9DA9C,
        kData9DAA8, kData9DAB4);
})

// Gives everything back that belongs to objects, when the game ends.
//   In:  r3 only handed on
//   Out: r3 = a leftover
H3_REPLACE_INT(823179F0, objects_dispose, {
    constexpr uint32_t kWidgetKinds = 4, kWidgetKindSize = 64, kDispose = 32, kNextShaderKind = 236;
    GuestFrame frame(ctx, base, 32);
    // The small things attached to objects
    for (uint32_t kind = 0; kind < kWidgetKinds; ++kind)
        if (const uint32_t dispose = Load32(kWidgetDispose + kind * kWidgetKindSize); dispose != 0)
            CallIndirect(ctx, base, dispose);
    // A list of parts that want to be told
    for (uint32_t kind = Load32(kObjectTypeParts); kind != 0; kind = Load32(kind + kNextShaderKind))
        if (const uint32_t dispose = Load32(kind + kDispose); dispose != 0)
            CallIndirect(ctx, base, dispose);

    // From now on the thread's list of tables knows nothing of them any more. The memory itself goes away with the block of the game's state
    const uint32_t slots = Load32(ctx.r13.u32);
    const auto Forget = [&](std::initializer_list<uint32_t> which) {
        for (const uint32_t slot : which)
            if (Load32(slots + slot) != 0)
                Store32(slots + slot, 0);
    };
    Forget({kLightMarks, kLightClusters, kClusterLights});
    if (Load8(kObjectMemoryIsReady) != 0)
    {
        Call(ctx, base, memory_pool_dispose, TlsSlot(ctx, tls::kObjectPool));
        Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kObjects));
    }
    const int32_t count = int32_t(Load32(kDrawDataCount));
    Store32(slots + kObjects, 0);
    Store32(slots + kObjectMemory, 0);
    const uint32_t drawData = TlsSlot(ctx, tls::kObjectRenderData);
    for (int32_t i = 0; i < count; ++i)
        Store32(drawData + uint32_t(i) * 4, kNone);
    // The tables of what is where
    Forget({kSolidMarks, kSolidClusters, kClusterSolids});
    Forget({kLooseMarks, kLooseClusters, kClusterLoose});
    return ctx.r3.u32;
})

// Prepares everything for objects when a new level begins: all lists are empty.
//   Out: r3 = a leftover
H3_REPLACE_INT(82317B88, objects_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kObjectGlobals), 0u, 0x5E64u);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kDamageGlobals), 0u, 2064u);
    Store8(TlsSlot(ctx, tls::kWidgets) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kWidgets));
    // The small things attached to objects
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t function = Load32(kWidgetNewMap + (index << 6));
        if (function != 0)
            CallIndirect(ctx, base, function);
    }
    // A list of parts that want to be told
    for (uint32_t entry = Load32(kObjectTypeParts); entry != 0; entry = Load32(entry + 236))
        if (const uint32_t function = Load32(entry + 36); function != 0)
            CallIndirect(ctx, base, function);
    // The lights
    Store8(TlsSlot(ctx, tls::kLights) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLights));
    Store8(TlsSlot(ctx, tls::kLightGlobals) + 8, 1);
    Call(ctx, base, object_places_reset, Load32(ctx.r13.u32) + tls::kClusterLights);
    Store8(TlsSlot(ctx, tls::kLightGlobals), 1);
    Store32(TlsSlot(ctx, tls::kLightGlobals) + 4, 0);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kLightGlobals) + 12, 0u, 52u);
    // Clearing away old objects
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kRecyclingVolumes), 0u, 328u);
    Store8(TlsSlot(ctx, tls::kRecyclingGroups) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kRecyclingGroups));
    Call(ctx, base, recycling_clear);
    // The objects, and those with a name
    Store8(TlsSlot(ctx, tls::kObjects) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kObjects));
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kNamedObjects), kNone, 8192u);
    Call(ctx, base, object_places_reset, Load32(ctx.r13.u32) + tls::kClusterCollideables);
    const uint32_t wasCleared = Call(ctx, base, object_places_reset, Load32(ctx.r13.u32) + tls::kClusterNoncollideables);
    // Facts about all objects
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 3, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 8, kNone);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 4, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 12, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 16, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 20, 0);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 585, 0);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 584, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 24, 0);
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 28, kNone);
    FillWords(TlsSlot(ctx, tls::kObjectGlobals) + 644, kNone, 5880);
    FillWords(TlsSlot(ctx, tls::kObjectGlobals) + 588, kNone, 14);
    // Where the names of each kind of object begin
    const uint32_t scenario = Load32(kScenario);
    uint32_t nameIndex = 0;
    for (uint32_t kind = 0; kind < 14; ++kind)
    {
        // {.., +10 where the level's tag says how many are placed, +12 .., or -1 for kinds that can't be placed}
        const uint32_t facts = Load32(kObjectTypes + kind * 4);
        if (Load16(facts + 10) == 0xFFFF || Load16(facts + 12) == 0xFFFF)
            continue;
        const uint32_t countAt = scenario + SignedShort(facts + 10);
        Store32(TlsSlot(ctx, tls::kObjectGlobals) + 588 + kind * 4, nameIndex);
        nameIndex += Load32(countAt);
    }
    return wasCleared;
})

// Is called when new parts of the level are there: puts all objects at their places in it, and tells each one.
//   In:  r3 newParts: one bit for each new part
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82317DB0, objects_initialize_for_new_structure_bsp, {
    const uint32_t newParts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t calls = Load32(kPhysicsLockCount);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(32), 0);
    Store32(kPhysicsLockCount, calls + 1);
    Store32(frame.Address(40), 0x86868686);
    Store32(frame.Address(20), kNone);
    Store32(frame.Address(36), kNone);
    Store8(TlsSlot(ctx, tls::kObjectGlobals), 1);
    // Go through all objects of the kinds that are wanted
    while (True(Call(ctx, base, object_iterator_next, frame.Address(16))))
    {
        const uint32_t entry = Load32(frame.Address(16));
        const uint32_t object = Load32(frame.Address(36));
        // An object that is nowhere yet
        if (Load32(entry + 16) == kNone && ((Load32(entry + 4) >> 7) & 1) == 0)
        {
            Call(ctx, base, object_find_cluster, object, frame.Address(0));
            Call(ctx, base, object_connect_to_map, object, 1u, frame.Address(0));
        }
        const uint32_t objectKind = Load32(kObjectTypes + (Signed8(Load8(Data(ctx, object) + 154)) << 2));
        // Each kind of object has functions for this
        if (Load32(objectKind + 172) == 0)
            continue;
        uint32_t partAt = objectKind + 172;
        uint32_t index = 0;
        // Now what belongs to each new part
        do
        {
            const uint32_t function = Load32(Load32(partAt) + 44);
            if (function != 0)
                CallIndirect(ctx, base, function, object);
            const uint32_t nextIndex = index + 1;
            partAt = ((Signed16(nextIndex) + 43) << 2) + objectKind;
            index = Signed16(nextIndex);
        } while (Load32(partAt) != 0);
    }
    for (uint32_t part = 0; part < 16; ++part)
    {
        if ((ShiftBit(part) & newParts) != 0)
            Call(ctx, base, objects_find_fake_lightprobes, part);
    }
    Call(ctx, base, lights_connect_to_new_parts, newParts);
    const uint32_t left = Call(ctx, base, level_things_make, newParts);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return left;
})

// Is called when parts of the level are left: takes all objects out of it, and tells each one.
//   In:  r3 oldParts: one bit for each part that is left
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82317F50, objects_dispose_from_old_structure_bsp, {
    constexpr uint32_t kParts = 172, kNoteNoPlace = 48;  // the parts of a kind of object, and the 13th function of a part
    constexpr uint32_t kIsInLevel = 1 << 8;
    const uint32_t oldParts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    Call(ctx, base, lights_release_old_parts, oldParts);
    // Go through all objects
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, kNone);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), object = Load32(search + 20);
        if ((Load32(data + 4) & kIsInLevel) != 0)
            Call(ctx, base, object_disconnect_from_map, object, 1u);
        // An object consists of parts (character, item, weapon ..), and each part has a list of functions
        const uint32_t kind = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
        for (uint32_t i = 0; Load32(kind + kParts + i * 4) != 0; ++i)
            if (const uint32_t function = Load32(Load32(kind + kParts + i * 4) + kNoteNoPlace); function != 0)
                CallIndirect(ctx, base, function, object);
        // It is nowhere now
        Store16(ObjectEntry(ctx, object) + 4, kNone);
        Store32(data + 28, kNone);
    }
    Store8(TlsSlot(ctx, tls::kObjectGlobals), 0);
    const uint32_t answer = Call(ctx, base, widgets_delete_in_parts, oldParts);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return answer;
})

// Does nothing.
H3_REPLACE_INT(82318CEC, unused_function_82318cec, {
    return ctx.r3.u32;
})

// Switches a bit of an object that its body depends on, and makes the body anew. Some objects never change.
//   In:  r3 the object
//        r4 isOn: 1 or 0
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82318CF0, object_set_movable, {
    const uint32_t object = ctx.r3.u32, isOn = ctx.r4.u32;
    const uint32_t data = Data(ctx, object);
    // A flag in the object's tag (bit 11) forbids it
    if (((uint32_t(Load16(TagData(Load32(data)) + 2)) >> 11) & 1) != 0)
        return object;
    // It is like that already
    if (((Load32(data + 172) >> 20) & 1) == uint32_t(uint8_t(isOn)))
        return object;
    const uint32_t bits = Load32(data + 172);
    if (True(isOn))
    {
        Store32(data + 172, bits | 0x100000);
        return Call(ctx, base, object_restart_body, object, 0u);
    }
    Store32(data + 172, bits & 0xFFEFFFFF);
    return Call(ctx, base, object_restart_body, object, 0u);
})

// Does nothing.
H3_REPLACE_INT(82318D70, unused_function_82318d70, {
    return ctx.r3.u32;
})

// Gives an existing object everything from a description: its look, its colors, and to what it is attached.
//   In:  r3 the object
//        r4 the description
//   Out: r3 = a leftover
H3_REPLACE_INT(8231A598, object_apply_description, {
    const uint32_t object = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, object);
    // Its look: which variant of the model, which pieces, which colors
    Store8(data + 158, Load8(description + 20));
    Call(ctx, base, object_set_model_variant_index, object, Load32(description + 12));
    Call(ctx, base, object_choose_look, object, Load32(description + 300), description + 172, Load32(description + 168));
    const uint32_t colors = Call(ctx, base, object_choose_colors, object, Load32(description + 116), description + 120);
    uint32_t left = colors;
    // Take it off from where it is attached now
    if (Load32(data + 16) != kNone)
        left = Call(ctx, base, objects_detach, object);
    const uint32_t parent = Load32(description + 324);
    if (parent == kNone)
        return left;
    const uint32_t parentData = Call(ctx, base, object_try_and_get_and_verify_type, parent, kNone);
    if (parentData == 0)
        return 0;
    // A character that belongs to a vehicle or a character takes a seat. Everything else is fixed to a point of it
    if ((ShiftBit(Signed8(Load8(data + 154))) & 0x1003) != 0 && (ShiftBit(Signed8(Load8(parentData + 154))) & 0x1003) != 0)
    {
        const uint32_t isSeated = Call(ctx, base, unit_enter_seat_by_name, object, parent, Load32(description + 328));
        if (True(isSeated))
            return isSeated;
    }
    return Call(ctx, base, object_attach_to_marker, Load32(description + 324), Load32(description + 328), object,
        Load32(description + 332));
})

// Goes through an object, those attached to it, and those next to it, and puts all of one kind into a list.
//   In:  r3 the first object
//        r4 kind: the kind (a tag), or kNone for all
//        r5 the list
//   Out: r3 = kNone
H3_REPLACE_INT(823201B0, objects_collect_children, {
    const uint32_t firstObject = ctx.r3.u32, kind = ctx.r4.u32, list = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t object = firstObject;
    do
    {
        // {its tag, .., +8 the first one attached to it, +12 the next one beside it}
        const uint32_t data = Data(ctx, object);
        // Is it of that kind? Then note it. Those attached to it are looked at in the same way
        if (Load32(data) == kind || kind == kNone)
            Call(ctx, base, object_list_link_new, list, object);
        const uint32_t child = Load32(data + 8);
        if (child != kNone)
            Call(ctx, base, objects_collect_children, child, kind, list);
        object = Load32(data + 12);
    } while (object != kNone);
    return object;
})

// Does nothing.
H3_REPLACE_INT(8232035C, unused_function_8232035c, {
    return ctx.r3.u32;
})

// Finds for all objects the light that the designers' tools worked out for them, in one part of the level.
//   In:  r3 the part
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82320588, objects_find_fake_lightprobes, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // {.., +4 which kinds, .., +20 the object, +24 a mark of the search}
    Store32(frame.Address(0), 0);
    Store32(frame.Address(24), 0x86868686);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(4), kNone);
    Store32(frame.Address(20), kNone);
    // Go through all objects of the kinds that are wanted
    const uint32_t hasObject = Call(ctx, base, object_iterator_next, frame.Address(0));
    if (!True(hasObject))
        return hasObject;
    while (true)
    {
        Call(ctx, base, object_find_fake_lightprobe, part, Load32(frame.Address(20)));
        const uint32_t hasNext = Call(ctx, base, object_iterator_next, frame.Address(0));
        if (!True(hasNext))
            break;
    }
    return ctx.r3.u32;
})

// Finds the light that the designers' tools worked out for an object ("fake lightprobe"), by the object's id.
//   In:  r3 part: the part of the level
//        r4 the object
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82320618, object_find_fake_lightprobe, {
    constexpr uint32_t kPartSize = 108, kLights = 724, kLightSize = 92;  // a part of the level; the lights in it
    constexpr uint32_t kObjectId = 148, kItsLight = 204;                 // of the object
    const uint32_t part = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, object), partOfLevel = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 12));
    // Only for objects whose tag says that such a light is used
    if ((Load8(TagData(Load32(data)) + 2) & 1) != 0)
    {
        // {the object's id, .., the light}
        const uint32_t count = Load32(partOfLevel + kLights), lights = Load32(partOfLevel + kLights + 4);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (const uint32_t isSame = Call(ctx, base, object_ids_equal, lights + i * kLightSize, data + kObjectId); True(isSame))
            {
                Store16(data + kItsLight, i);
                return isSame;
            }
    }
    Store16(data + kItsLight, kNone);
    return ctx.r3.u32;
})

// Moves the memory of the objects together, so that the free memory is in one piece.
//   Out: r3 = how much was gained
// (name unconfirmed)
H3_REPLACE_INT(82320800, object_memory_compact, {
    GuestFrame frame(ctx, base, 32);
    const auto Pool = [&] { return TlsSlot(ctx, tls::kObjectPool); };
    // How much is free behind the last piece? The memory {.., +40 how big it is, .., +48 the first piece, .., +56 the last piece (both
    // from the beginning of the memory on, 0 for none)}; a piece begins with its size
    const auto FreeAtEnd = [&] {
        const uint32_t last = Load32(Pool() + 56);
        if (last == 0)
            return Load32(Pool() + 40);
        const uint32_t first = Load32(Pool() + 48), firstAt = first != 0 ? Pool() + first : 0, lastAt = Pool() + last;
        const uint32_t used = Load32(lastAt) - firstAt + lastAt;
        return Load32(Pool() + 40) - used;
    };
    const uint32_t before = FreeAtEnd();
    Call(ctx, base, memory_pool_compact, Pool());
    return FreeAtEnd() - before;
})

// Asks for memory for the messages between objects, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(823209F0, object_messages_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectMessagingQueue = 0x82317478;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kObjectMessages, kGameStateSetObjectMessagingQueue, alignment,
        kCopyQueue);
})

// Asks for memory for the messages between objects. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82320A90, object_messages_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_messages_add_to_buffer, part, name, kNoText, size, 0u);
})

// Gives the memory for the messages between objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320AA8, object_messages_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectMessages + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Asks for memory for the facts about all objects, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320AC8, object_globals_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectGlobals = 0x82317488;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kObjectGlobals, kGameStateSetObjectGlobals);
})

// Asks for memory for the facts about all objects. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82320B68, object_globals_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_globals_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the facts about all objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320B80, object_globals_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Asks for memory for the list of objects, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320BA0, object_list_allocate, {
    constexpr uint32_t kGameStateConnectObject = 0x82317498;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kObjects, kGameStateConnectObject);
})

// Gives the memory for the list of objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320C40, object_list_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kObjects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the objects that have a name, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320C60, object_names_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectNameList = 0x823174B0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kNamedObjects, kGameStateSetObjectNameList);
})

// Asks for memory for the objects that have a name. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82320D00, object_names_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_names_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the objects that have a name back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320D18, object_names_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kNamedObjects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Asks for memory for what is kept for drawing objects, in the block that is shared with the part that draws.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320D38, object_draw_data_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectRenderData = 0x823174C0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDrawBlock, owner, name, secondName, bytes, tls::kObjectRenderData, kGameStateSetObjectRenderData);
})

// Asks for memory for what is kept for drawing objects. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82320DD8, object_draw_data_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_draw_data_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for what is kept for drawing objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320DF0, object_draw_data_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectRenderData + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, number);
})
