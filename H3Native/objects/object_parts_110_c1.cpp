// More small functions from many places: players at this console, the network session, saved films, controllers, the AI's
// zones, and how objects move.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_tasks = h3::native::motor_tasks;

H3_GAME_FUNCTION(820803E0, controller_read);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A588, controller_get_sign_in_state);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208D1F0, overlapped_work_state_get);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AADA8, hs_thread_record_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB278, script_thread_run);
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820B0B70, thread_hash_table_add);
H3_GAME_FUNCTION(820B0D20, collision_test_instance_piece);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C9C20, path_walk_sectors);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(82139160, texture_set_get_second_format);
H3_GAME_FUNCTION(821391D0, packet_pool_take);
H3_GAME_FUNCTION(821A1F78, input_update_rumble);
H3_GAME_FUNCTION(821AB328, character_is_space);
H3_GAME_FUNCTION(821AB5C0, character_is_wide);
H3_GAME_FUNCTION(821AB630, letter_cannot_begin_line);
H3_GAME_FUNCTION(821AC1A8, letter_cannot_end_line);
H3_GAME_FUNCTION(821B1B68, level_get_shared_files);
H3_GAME_FUNCTION(821B1C80, data_store_open_map);
H3_GAME_FUNCTION(821BBDA0, object_remove_physics);
H3_GAME_FUNCTION(821E2A68, saved_film_is_at_end);
H3_GAME_FUNCTION(821EE360, stream_read);
H3_GAME_FUNCTION(82249278, contact_effect_matches);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8235BCD0, unit_get_animation_speed);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(8250D248, objective_update);
H3_GAME_FUNCTION(8250D890, objective_share_out_tasks);
H3_GAME_FUNCTION(825510C0, path_search_add_start);
H3_GAME_FUNCTION(82551310, path_search_run);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at `array`, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    void Copy8(uint32_t to, uint32_t from)
    {
        uint32_t high = Load32(from), low = Load32(from + 4);
        Store32(to, high);
        Store32(to + 4, low);
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(kLifeCycle + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The network session the manager (0x82F11308) has, in any state but 0, or 0.
    uint32_t LiveSession()
    {
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        // State 0 means that there is no session
        uint32_t session = Load32(kLifeCycle + 88);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }
}

// Checks the textures of a set before they are used, and passes on what is wrong with them.
//   In:  r3 set {+40 how many, +168 the textures}; r4 passed on; r5 the result so far
//   Out: r3 is what sub_821391D0 left
// (name unconfirmed)
H3_REPLACE_INT(821390B8, texture_set_check, {
    uint32_t set = ctx.r3.u32, argument = ctx.r4.u32, status = ctx.r5.u32;
    if (Load8(set + 40) != 0)
    {
        uint32_t i = 0;
        do
        {
            // One isn't there. (0x8004.... are error numbers of Windows)
            if (Call(ctx, base, texture_set_get_second_format, Load32(set + 168), i) != 0)
                status = 0x80040002;
            // (Here the original also calls sub_82139198, which only reads memory, and ignores what it gives)
            uint32_t flags = Load32(set + 168) + 4;
            // One has the flag for "changed": report it, and turn the flag off
            if ((Load32(flags) & 0x80000) != 0)
            {
                status = 0x80040003;
                Store32(flags, Load32(flags) & ~0x80000u);
            }
            // The original counts with 8 bits
            i = (i + 1) & 0xFF;
        } while (i < Load8(set + 40));
    }
    return Call(ctx, base, packet_pool_take, set, argument, status);
})

// Gives which mode the session is in (matchmaking, custom game...).
//   In:  nothing
//   Out: r3 = the mode, or -1 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(8208DC48, network_session_get_mode, {
    uint32_t session = EstablishedSession();
    // Flag 1 says that it is known
    if (session == 0 || (Load32(session + 20476) & 1) == 0)
        return kNone;
    return Load32(session + 20480);
})

// Whether a line of text may be broken between two characters. English breaks after a space; Japanese and Chinese
// have no spaces and may break almost anywhere, but not before a full stop, for example.
//   In:  r3 character before; r4 character after
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AB390, text_can_break_between, {
    uint32_t before = ctx.r3.u32, after = ctx.r4.u32;
    if (before == 0)
        return 0;
    // Some characters may not begin a line, and some may not end one
    bool notBefore = True(Call(ctx, base, letter_cannot_begin_line, after));
    bool notAfter = True(Call(ctx, base, letter_cannot_end_line, before));
    // It needs a space (12 kinds of them), or an East Asian character on one side
    if (!True(Call(ctx, base, character_is_space, before)) &&  // ranges of letters: the first and the last of each
        !True(Call(ctx, base, character_is_wide, before)) && !True(Call(ctx, base, character_is_wide, after)))
        return 0;
    return !notBefore && !notAfter ? 1u : 0u;
})

// Gives the id of the session as Xbox Live knows it.
//   In:  r4 where to put it (8 bytes)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820946B8, network_session_get_address, {
    uint32_t out = ctx.r4.u32, session = LiveSession();
    if (session == 0 || Load32(session + 24) == 0)
        return 0;
    GuestFrame frame(ctx, base, 80);
    // Ask for its whole description, on the stack; the id comes first
    uint32_t descriptionToo = Call(ctx, base, system_session_get_description, Load32(session + 0x682F0), 1u, frame.Address(0), 0u);
    if (True(descriptionToo))
        Copy8(out, frame.Address(0));
    return descriptionToo;
})

// Finds one of the impacts that belong together (scratches from the same object, for example).
//   In:  r3 {+16 handle of the impact array}; r4 and r5 what sub_82249278<contact_effect_matches> compares with
//   Out: r3 = the impact's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82107118, impact_array_find, {
    uint32_t owner = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    int32_t count = int32_t(Call(ctx, base, body_count_impacts, owner));
    if (count <= 0)
        return kNone;
    // The owner has a list of handles; the impacts themselves (180 bytes each) are in an array of their own
    uint32_t list = TlsElement(ctx, tls::kImpactLists, Load32(owner + 16), 136) + 4, elements = Load32(objects::TlsSlot(ctx, tls::kImpacts) + 68);
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t handle = Load32(list + uint32_t(i) * 4);
        if (True(Call(ctx, base, contact_effect_matches, elements + (handle & 0xFFFF) * 180, a, b)))
            return handle;
    }
    return kNone;
})

// Starts to load the parts of a sound playback that aren't loaded yet.
//   In:  r3 playback
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821B21E0, sound_playback_load_parts, {
    uint32_t screen = ctx.r3.u32, groups = Call(ctx, base, level_get_shared_files, screen), result = groups;
    for (int32_t i = 0; i < int32_t(Load32(groups)); ++i)
    {
        // Each part has 264 bytes; flag 2 says that it is wanted
        if ((Load16(Load32(groups + 4) + uint32_t(i) * 264 + 258) & 2) == 0)
            continue;
        // Where the parts' slots are; the fourth has its own place
        uint32_t slot = i + 1 == 4 ? Load32(screen + 80) : Load32(screen + (uint32_t(i) + 1 + 44079) * 4);
        if (slot == kNone)
            result = Call(ctx, base, data_store_open_map, screen, uint32_t(i));
    }
    return result;
})

// Reads the start of the next block in a saved film: what it is, and how long.
//   In:  r3 where to put {type, size}
//   Out: r3 = 1, or 0 at the end of the film or when it is damaged
// (name unconfirmed)
H3_REPLACE_INT(821E1010, saved_film_read_block_header, {
    uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t got = frame.Address(0), word = frame.Address(4);
    Store32(word, 0);
    Store32(got, 0);
    // Read 4 bytes
    Call(ctx, base, stream_read, kFilmStream, word, 4u, got);
    if (Load32(got) != 4)
        return 0;
    // The upper 2 bits are the type (>> 30), the lower 30 the size (0x3FFFFFFF is a mask with 30 bits)
    uint32_t value = Load32(word), type = value >> 30, size = value & 0x3FFFFFFF;
    if (type > 1 || size == 0)
        return 0;
    Store32(out, type);
    Store32(out + 4, size);
    return 1;
})

// Whether a player at this console is signed in to Xbox Live.
//   In:  r3 user (2512 bytes each at 0x831401E8) {+2 controller}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208AF98, local_user_is_online, {
    uint32_t user = ctx.r3.u32;
    int32_t controller = Short(user + 2);
    // They need one of the four controllers
    if (controller < 0 || controller >= 4)
        return 0;
    bool ready = True(Call(ctx, base, user_is_signed_in, user)) && True(Call(ctx, base, user_account_can_go_online, user));
    // The number of the user is how far in the list it is, divided by the size. State 2 is "online"
    uint32_t state = Call(ctx, base, controller_get_sign_in_state, uint32_t(int32_t(user - kConsoleUsers) / 2512));
    return state == 2 && ready ? 1u : 0u;
})

// Whether a saved film is being watched.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82084C68, game_playback_is_active, {
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    // No game is running
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return 0;
    if (!True(Call(ctx, base, game_is_playback)))
        return 0;
    bool playing = True(Call(ctx, base, saved_film_is_at_end));
    return Load8(kFilmIsOpen) != 0 || playing ? 1u : 0u;
})

// Keeps a list of who plays at this console up to date.
//   In:  r3 list {+0 kind (1: only those online), +4 four ids of 8 bytes}
//   Out: r3 = 1 when something has changed, else 0
// (name unconfirmed)
H3_REPLACE_INT(820968C8, local_user_ids_update, {
    uint32_t ids = ctx.r3.u32, changed = 0;
    GuestFrame frame(ctx, base, 64);
    uint32_t id = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t user = kConsoleUsers + i * 2512, known = ids + 4 + i * 8;  // the players at this console, 2512 bytes each
        // 0 is nobody
        Store32(id, 0);
        Store32(id + 4, 0);
        if (Load32(ids) != 1 || True(Call(ctx, base, local_user_is_online, user)))
            Call(ctx, base, controller_get_account_number, user, id);
        // Compare the two halves of the id
        if (Load32(id) != Load32(known) || Load32(id + 4) != Load32(known + 4))
        {
            changed = 1;
            Copy8(known, id);
        }
    }
    return changed;
})

// Tests a line against one piece of the level's geometry (an "instance": a rock that is used in many places, say).
//   In:  r3 test {+4 how far along the line the nearest hit is, +8 flags, +24 BSP, +28 whether it hit, +32 result};
//        r4 {+4 which instance}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820B0AB0, collision_test_instance, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t test = ctx.r3.u32, instance = Load32(ctx.r4.u32 + 4);
    // Has it been tested already? A line can meet the same instance in several places
    uint32_t result = Call(ctx, base, thread_hash_table_add, Load32(Load32(test + 24)), instance);
    if (!True(result))
        return result;
    result = Call(ctx, base, collision_test_instance_piece, Load32(test + 24), instance, Load32(test + 8), Load32(test + 12),
        Load32(test + 16), Load32(test + 20), Load32(test + 32));
    if (!True(result))
        return result;
    double fraction;
    // Flag 1: any hit will do, so the line can end here (0)
    if ((Load16(test + 8) & 1) == 0)
    {
        fraction = Real(test + 4);
        // Otherwise keep the nearer one
        double found = Real(Load32(test + 32) + 4);
        if (fraction > found)
            fraction = found;
    }
    else
        fraction = Real(0x8202251C);  // 0.0
    StoreFloat(test + 4, fraction);
    Store8(test + 28, 1);
    return result;
})

// An object isn't looked at in every tick any more: takes it out of the physics. A limp body gets the pose of one that lies still.
//   In:  r3 object
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(821BBF08, object_take_out_of_physics, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), result = object;
    // Not when it is attached to something
    if (Load32(data + 16) != kNone)
        return result;
    // Only for a biped (type 0, so bit 0)
    if ((objects::ShiftBit(Load8(header + 3)) & 1) != 0)
    {
        result = Call(ctx, base, unit_state_ask_at_32, object);
        if (int16_t(result) == 1 && Load8(data + 1218) == 3)
        {
            GuestFrame frame(ctx, base, 96);
            // Write down on the stack what it should do
            uint32_t wish = frame.Address(0);
            Store32(wish + 12, 1);
            Store8(wish, 1);
            Store32(wish + 8, kNone);
            Store8(wish + 1, 0);
            Store8(wish + 16, 0);
            Store32(wish + 4, motor_tasks::kBipedDeadForceRelaxationState);
            result = Call(ctx, base, motor_submit_task, object, wish);
        }
    }
    // Does it have physics of its own? Then take it out of the simulation
    if (Load32(data + 160) != kNone)
        result = Call(ctx, base, object_remove_physics, object, 1u);
    return result;
})

// Reads the four controllers, once per frame.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82080320, input_update, {
    // Not set up yet
    if (Load8(kInputState) == 0)
        return ctx.r3.u32;
    uint32_t now = Call(ctx, base, system_milliseconds);
    // How many thousandths of a second since the last time? At most 100, in case the game has stood still
    int32_t elapsed = int32_t(now - Load32(kInputState + 4));
    elapsed = elapsed <= 0 ? 0 : elapsed >= 100 ? 100 : elapsed;
    Store8(kInputState + 1, 0);
    Store32(kInputState + 4, now);
    for (uint32_t i = 0; i < 4; ++i)
    {
        // The answer says whether the controller is there
        uint32_t connected = Call(ctx, base, controller_read, i, uint32_t(elapsed), kInputState + 22 + i * 60, 0u);
        Store8(kInputState + 18 + i, True(connected) ? 1 : 0);
    }
    // Then make them shake
    return Call(ctx, base, input_update_rumble);
})

// Gives how fast an object moves; for some units that includes the movement from an animation.
//   In:  r3 object; r4 where to put the velocity
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820FE0B0, object_get_total_velocity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, type = Load8(Header(ctx, object) + 3);
    uint32_t velocities = Call(ctx, base, object_get_velocities, object, out, 0u);
    // 0x1003 is bits 0, 1 and 12: bipeds, vehicles and giants
    if ((objects::ShiftBit(type) & 0x1003) == 0)
        return velocities;
    // Only while an animation plays that a script or a cutscene has chosen
    if (object == kNone)
        return 0;
    velocities = Call(ctx, base, unit_does_action, object, uint32_t(h3::native::actions::kCustomAnimation));
    if (!True(velocities))
        return velocities;
    GuestFrame frame(ctx, base, 48);
    uint32_t added = frame.Address(0);
    velocities = Call(ctx, base, unit_get_animation_speed, object, added);
    if (!True(velocities))
        return velocities;
    // Add the two
    double x = Single(Real(out) + Real(added)), y = Single(Real(out + 4) + Real(added + 4)), z = Single(Real(out + 8) + Real(added + 8));
    StoreFloat(out, x);
    StoreFloat(out + 4, y);
    StoreFloat(out + 8, z);
    return velocities;
})

// Goes on with the AI's work on the level's zones, one per tick.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820A9B38, ai_zones_update, {
    uint32_t scenario = Load32(kScenario), result = ctx.r3.u32;  // the level's definition (the "scenario")
    if (int32_t(Load32(scenario + 1820)) <= 0)
        return result;
    // Look at all of them quickly
    for (int32_t zone = 0; zone < int32_t(Load32(scenario + 1820)); zone = int16_t(zone + 1))
        Call(ctx, base, objective_update, uint32_t(zone));
    result = 0;
    // Then do the slow work for one: the next in turn that needs any
    for (int32_t left = int16_t(Load32(scenario + 1820)); left > 0 && !True(result); left = int16_t(left - 1))
    {
        uint32_t next = objects::TlsSlot(ctx, tls::kAiGlobals) + 18;
        // After the last one go on with the first
        if (Short(next) < 0 || Short(next) >= int32_t(Load32(scenario + 1820)))
            Store16(next, 0);
        result = Call(ctx, base, objective_share_out_tasks, uint32_t(Short(next)));
        next = objects::TlsSlot(ctx, tls::kAiGlobals) + 18;
        Store16(next, Load16(next) + 1);
    }
    return result;
})

// Finds a way between two places for the AI, with the flags of the ground at both ends.
//   In:  r3 and r6 to r9 passed on; r4 and r5 the two sectors {BSP, sector}; f1... passed on
//   Out: r3 is what sub_820C9C20 left
// (name unconfirmed)
H3_REPLACE_INT(820C9B58, ai_sector_path_test, {
    uint32_t a = ctx.r3.u32, surfaces[] = {ctx.r4.u32, ctx.r5.u32}, b = ctx.r6.u32, d = ctx.r8.u32, e = ctx.r9.u32;
    // The original puts the two on the stack, at the place that belongs to its arguments
    uint32_t homes[] = {ctx.r1.u32 + 28, ctx.r1.u32 + 36}, flags = 0;  // its arguments' places on the stack
    Store32(homes[0], surfaces[0]);
    Store32(homes[1], surfaces[1]);
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < 2; ++i)
    {
        // Not a sector that exists
        if (!True(Call(ctx, base, pathfinding_sector_reference_valid, homes[i])))
            break;
        uint32_t table = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(homes[i])));
        // The sector's flags (8 bytes for each sector)
        uint32_t kind = Load16(Load32(table + 4) + uint32_t(Short(homes[i] + 2)) * 8);
        flags |= kind & 0x3F0;
        if (i == 1 && (kind & 0x1000) != 0)
            flags |= 16;
    }
    return Call(ctx, base, path_walk_sectors, a, surfaces[0], surfaces[1], b, 0u, flags, d, e);
})

// Starts the animation that a character always plays on top of the others ("constant_overlay").
//   In:  r3 biped
//   Out: r3 is what sub_82122200<animation_manager_start_named> left
// (name unconfirmed)
H3_REPLACE_INT(82122138, biped_start_constant_overlay, {
    uint32_t data = Data(ctx, ctx.r3.u32), animation = data + uint32_t(Short(data + 336)), flags = data + uint32_t(Short(data + 1018));
    // The place "overlay" (entry 2) on its mixing board
    uint32_t kind = Load32(animation + 116), entry = kind <= 2 ? kMixingBoards + kind * 300 : 0;
    uint32_t name = Load32(0x8273DDF8) * 2 + Load32(entry + 28) + animation + 176;
    // For how it stands and what it holds now
    uint32_t result = Call(ctx, base, animation_manager_start_named, animation, name, names::kCurrent, names::kCurrent,
        names::kConstantOverlay, 31u);
    // 0xFDFF turns flag 0x200 off
    if (True(result))
        Store16(flags, Load16(flags) & 0xFDFF);
    return result;
})

// Runs a small script about a unit at once, and gives its result.
//   In:  r3 unit
//   Out: r3 = the result, or -1
// (name unconfirmed)
H3_REPLACE_INT(820AACD8, script_evaluate_for_unit, {
    uint32_t unit = ctx.r3.u32;
    // Scripts aren't running
    if (Load8(objects::TlsSlot(ctx, tls::kScriptRuntime)) == 0 || unit == kNone)
        return kNone;
    // Make a new thread
    uint32_t handle = Call(ctx, base, hs_thread_record_new, 3u, kNone);
    if (handle == kNone)
        return kNone;
    uint32_t element = TlsElement(ctx, tls::kScriptThreads, handle, 1316);
    Call(ctx, base, script_thread_evaluate, handle, unit, 0x00030000u, 0u);
    // Run it if it is ready
    if ((Load8(element + 29) & 1) != 0)
        Call(ctx, base, script_thread_run, handle);
    // Take the result, and delete the thread again
    uint32_t result = Load32(element + 20);
    Call(ctx, base, script_datum_delete_clearing_references, handle);
    return result;
})

// Starts to look for a way through the level for an actor.
//   In:  r3 search {+120 how often it has failed}
//   Out: r3 = 1 when a way was found, else 0
// (name unconfirmed)
H3_REPLACE_INT(820CD758, path_search_start, {
    uint32_t search = ctx.r3.u32, result = 0;
    Store16(search + 178, 0);
    Store16(search + 0x220B4, 1);
    // Begin with an empty table: -1 in all places
    Call(ctx, base, memory_fill, search + 0x240BA, kNone, 16384u);
    double none = Real(0x82021694);
    // "Very far": every way that is found is shorter
    StoreFloat(search + 152, none);
    Store16(search + 148, kNone);
    StoreFloat(search + 156, none);
    if (True(Call(ctx, base, path_search_add_start, search)))
        result = Call(ctx, base, path_search_run, search);
    if (True(result))
        return result;
    // Count the failures: after 32 of them the count starts again at 0
    if (Load16(search + 120) == 0)
    {
        Store16(search + 120, 32);
        return result;
    }
    int32_t failures = int16_t(Load16(search + 120) + 1);
    Store16(search + 120, uint32_t(failures));
    if (failures > 32)
        Store16(search + 120, 0);
    return result;
})

// Removes messages for players who are gone, or who can't see them now.
//   In:  r3 messages (32 of 1060 bytes) {+0 in use, +2 kind, +28 player}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208D360, notifications_drop_stale, {
    uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Is there exactly one player whom the console's own menu is showing something?
    uint32_t count = Call(ctx, base, overlapped_work_state_get, frame.Address(0)), only = Load32(frame.Address(0)), result = count;
    for (uint32_t entry = list; entry != list + 32 * 1060; entry += 1060)
    {
        uint32_t index = Load32(entry + 28);
        // 255 is for everybody
        if (Load8(entry) == 0 || index == 255)
            continue;
        uint32_t user = kConsoleUsers + index * 2512;  // the players at this console, 2512 bytes each
        result = Call(ctx, base, user_is_signed_in, user);
        // Signed in, or a guest (flag 4)
        bool there = True(result) || (Load16(user) & 4) != 0;
        if (!there || (count == 1 && only != 255 && index != only && Load8(entry + 2) != 0))
            Store8(entry, 0);
    }
    return result;
})

// Gives the rules of the game (the "game variant") in packed form, to send them to the other consoles.
//   In:  r3 session; r4 where to put the address, or 0; r5 where to put the size, or 0
//   Out: r3 = what kind of data there is (2: a variant)
// (name unconfirmed)
H3_REPLACE_INT(82093218, game_variant_get_packed, {
    uint32_t session = ctx.r3.u32, out = ctx.r4.u32, outSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t data = frame.Address(0), size = frame.Address(4);
    Store32(size, 0);
    Store32(data, 0);
    uint32_t kind = Call(ctx, base, wanted_file_get_state, session, data, size);
    // There is none
    if (kind != 2 || Load32(data) == 0)
    {
        Store32(session + 4504, 0);
        Store32(session + 4508, 0);
    }
    // Only pack it when it has changed. 0x67766172 is the text 'gvar'
    else if (Load32(session + 4500) != Load32(session + 1676))
        Store32(session + 4504, Call(ctx, base, network_message_unpack, Load32(data), Load32(size), 0x67766172u, 10u, 0u, session + 4508));
    if (out != 0)
        Store32(out, Load32(session + 4504));
    if (outSize != 0)
        Store32(outSize, Load32(session + 4504) != 0 ? Load32(session + 4508) : 0u);
    return kind;
})
