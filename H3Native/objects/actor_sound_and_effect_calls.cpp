// Medium-sized functions from many places: what AI characters decide in a fight, how loud the sounds are while a level loads,
// how particles start and move, lists of the renderer, and values that change along a curve.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "hooks/random_seed.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A9D08, team_get_allegiance_kind);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C16F8, actor_get_weapon_ranges);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820D07B8, object_get_hoist_markers);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8210FF20, object_get_attachment_marker);
H3_GAME_FUNCTION(82129F90, sound_cache_entry_lock);
H3_GAME_FUNCTION(821432E0, particle_emitter_and_row_new);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(8218B848, camera_project_point);
H3_GAME_FUNCTION(8219D018, quaternion_transform_vector);
H3_GAME_FUNCTION(821BE940, objects_zone_entries_reset);
H3_GAME_FUNCTION(821ED030, axes_are_valid);
H3_GAME_FUNCTION(821F5280, loading_progress_get);
H3_GAME_FUNCTION(821FAE50, sound_class_is_valid);
H3_GAME_FUNCTION(821FB1F0, sound_gain_set);
H3_GAME_FUNCTION(822202A0, polygon2d_contains_point);
H3_GAME_FUNCTION(8223BD20, light_color_split);
H3_GAME_FUNCTION(822B42B0, effect_inputs_refresh);
H3_GAME_FUNCTION(822B6018, effect_property_evaluate);
H3_GAME_FUNCTION(822FAA68, animation_state_pivot_get);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(823348F0, vector3d_orthonormalize_against);
H3_GAME_FUNCTION(82347268, unit_get_weapon_in_use);
H3_GAME_FUNCTION(82348ED0, machine_is_in_clusters);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82450BC0, loading_is_recent);
H3_GAME_FUNCTION(82463A38, rasterizer_chain_delete);
H3_GAME_FUNCTION(82464A28, rasterizer_chain_delete2);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(82510E20, scenario_path_get_direction);
H3_GAME_FUNCTION(82529F10, segment_point_nearest_inset);
H3_GAME_FUNCTION(82552D78, prop_reference_clear_target);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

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
    // Slots of the thread's own storage that hold one of the game's tables or states each

    // Numbers that the game keeps in its read-only memory
    constexpr uint32_t kZero = 0x8202251C, kOne = 0x820221FC, kHalf = 0x82022DC0;
    constexpr uint32_t kRandomToUnit = 0x82000B34;  // 0.000015259022: makes 0..65535 to 0..1
    constexpr uint32_t kZeroVector = 0x8203AA90;      // three zeros
    constexpr uint32_t kIdentityMatrix = 0x8203AAC8;  // turns and moves nothing (52 bytes)

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with the address of its data at +12
    uint32_t Data(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    // An element of a table: the table's address, which element, and how large each one is
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size) { return Load32(array + 68) + (handle & 0xFFFF) * size; }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    // An AI character's data
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // Many functions answer yes or no in the lowest byte only
    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The next random number of a seed, as a whole; its upper 16 bits are the ones to use. What is only seen and heard has
    // a seed of its own (LocalRandomSeedAddress), so that it can't change the game itself
    uint32_t NextRandom(uint32_t seed)
    {
        uint32_t next = Load32(seed) * 0x19660D + 0x3C6EF35F;
        Store32(seed, next);
        return next;
    }

    // Keeps a number between 0 and 1. A number that isn't one (NaN) becomes 0, as in the original
    double ClampToUnit(double value)
    {
        if (!(value > Real(kZero)))
            return Real(kZero);
        return value < Real(kOne) ? value : Real(kOne);
    }

    // One value of a curve that is given as points in time: which two points is `time` between, and how far?
    //   keys {+0 how many points, +4 the points, +12 a function for the position between two points}
    //   point {time in ticks, `values` numbers}
    // With no keys the results are 1. The answer in r3 is what the called function leaves (0 without keys)
    uint32_t EvaluateKeys(PPCContext& ctx, uint8_t* base, uint32_t values)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double time = ctx.f1.f64, input = ctx.f2.f64, range = ctx.f3.f64;
        const uint32_t keys = ctx.r3.u32, out = ctx.r7.u32, size = (values + 1) * 4;
        for (uint32_t i = 0; i < values; ++i)
            StoreFloat(out + i * 4, Real(kOne));
        if (keys == 0)
            return 0;
        // Where we are, in ticks
        ctx.f1.f64 = input;
        ctx.f2.f64 = Real(kOne);
        uint32_t result = Call(ctx, base, function_evaluate, keys + 12);
        double position = Single(ctx.f1.f64 * range);
        // Look for the last point that has begun, from the last but one backwards
        const uint32_t points = Load32(keys + 4);
        int32_t index = int32_t(Load32(keys)) - 2;
        while (index > 0 && Single(double(Load32(points + uint32_t(index) * size))) > time)
            --index;
        // How far between this point and the next one, 0 to 1?
        const uint32_t point = points + uint32_t(index) * size, next = point + size;
        double begins = Single(double(Load32(point))), lasts = Single(double(Load32(next) - Load32(point)));
        double part = ClampToUnit(Single(Single(position - begins) / lasts));
        // Mix the values of both points
        for (uint32_t i = 0; i < values; ++i)
        {
            double from = Real(point + 4 + i * 4), step = Single(Real(next + 4 + i * 4) - from);
            StoreFloat(out + i * 4, Single(step * part + from));
        }
        return result;
    }

    // Where the renderer keeps one kind of list: the slots of its tables, and the two bytes that say how it went
    struct ChainKind
    {
        uint32_t chains;       // the lists: {.., +4 whose, +8 first block, +12 count}, 16 bytes each
        uint32_t owners;       // 52 bytes each: +12 which part of the model, +16 which use of it
        uint32_t uses;         // +8 which model
        uint32_t useSize;
        uint32_t models;       // 44 bytes each: +16 the tag
        uint32_t partSize;     // a part in the tag
        uint32_t countOffset;  // where a part says how many entries it needs
        uint32_t most;         // never more than this
        uint32_t blocks;       // 12 bytes each: {+4 next, +8 the one before}; one holds 16 entries
        uint32_t limitOffset;  // where the settings say how many blocks each view may use
        uint32_t blockFlags;   // one byte per view: a block was made
        uint32_t chainFlags;   // one byte per view: the last list was made
        PPCFunc* remove;       // gives back all blocks of a list
    };

    // Makes a list with enough blocks for everything a part of a model needs.
    //   r3 which view; r4 whose. The answer is the list's handle, or -1 when there is no room
    uint32_t MakeChain(PPCContext& ctx, uint8_t* base, const ChainKind& kind)
    {
        const uint32_t view = ctx.r3.u32 & 0xFF, owner = ctx.r4.u32;
        const uint32_t handle = Call(ctx, base, datum_new, objects::TlsSlot(ctx, kind.chains));
        const uint32_t chain = TlsElement(ctx, kind.chains, handle, 16);
        Store32(chain + 4, owner);
        // From the owner to the part of the model's tag that says how many entries it has
        const uint32_t from = TlsElement(ctx, kind.owners, owner, 52), part = Load32(from + 12);
        const uint32_t use = TlsElement(ctx, kind.uses, Load32(from + 16), kind.useSize);
        const uint32_t model = TlsElement(ctx, kind.models, Load32(use + 8), 44);
        Store32(chain + 8, kNone);
        const uint32_t definition = Load32(objects::RawTagAddress(Load32(model + 16)) + 4) + part * kind.partSize;
        Store16(chain + 12, 0);
        uint32_t entries = Load32(definition + kind.countOffset);
        if (entries > kind.most)
            entries = kind.most;

        bool room = true;
        const uint32_t limits = Load32(kEffectLimits);
        for (uint32_t done = 0; done < entries; done += 16)
        {
            const uint32_t limit = Load32(Load32(limits + 4) + kind.limitOffset) + view * 16;
            uint32_t blocks = objects::TlsSlot(ctx, kind.blocks);
            const uint32_t before = Load32(chain + 8);
            // This view has used up its blocks
            room = Load32(blocks + 60) + 1 <= Load32(limit + 12);
            if (!room)
                break;
            // A new block: nothing after it, and the last one before it
            const uint32_t block = Call(ctx, base, datum_new, blocks);
            blocks = objects::TlsSlot(ctx, kind.blocks);
            const uint32_t entry = Element(blocks, block, 12);
            Store16(entry + 2, block);
            Store32(entry + 4, kNone);
            Store32(entry + 8, before);
            // Tell the one before, if it still exists: its number has to fit the one in the handle
            if (before != kNone && int32_t(before & 0xFFFF) < int32_t(Load32(blocks + 56)))
            {
                const uint32_t previous = (before & 0xFFFF) * Load32(blocks + 36) + Load32(blocks + 68);
                const int32_t salt = Short(previous);
                if (salt != 0 && salt == int32_t(before) >> 16)
                    Store32(previous + 4, block);
            }
            Store8(kind.blockFlags + view, 1);
            // The table of blocks was full
            room = block != kNone;
            if (!room)
                break;
            Store32(chain + 8, block);
            if (kind.most == kNone)
                entries = Load32(definition + kind.countOffset);
        }
        if (room)
        {
            Store8(kind.chainFlags + view, 1);
            return handle;
        }
        // No room: give back what we have got so far
        Store8(kind.chainFlags + view, 0);
        if (handle != kNone)
        {
            const uint32_t failed = TlsElement(ctx, kind.chains, handle, 16);
            Call(ctx, base, *kind.remove, Load32(failed + 8), 1u);
            Store32(failed + 8, kNone);
            Store16(failed + 12, 0);
            Call(ctx, base, datum_delete, objects::TlsSlot(ctx, kind.chains), handle);
        }
        return kNone;
    }

    // Turns a direction with a matrix {scale, forward, left, up, position}, without its scale
    void RotateVector(uint32_t matrix, uint32_t vector, uint32_t out)
    {
        double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            double sum = Single(Real(matrix + 28 + i) * z);
            sum = Single(Real(matrix + 4 + i) * x + sum);
            StoreFloat(out + i, Single(Real(matrix + 16 + i) * y + sum));
        }
    }

    // The direction that stands on both others (a cross b)
    void Cross(uint32_t a, uint32_t b, uint32_t out)
    {
        double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
        StoreFloat(out + 8, Single(ax * by - Single(bx * ay)));
        StoreFloat(out, Single(bz * ay - Single(az * by)));
        StoreFloat(out + 4, Single(az * bx - Single(bz * ax)));
    }
}

// Where on a player's part of the screen is the point straight ahead at the height of the horizon?
//   In:  r3 player at this console; r4 where to put it {x, y}, 0 to 1 across the view
//   Out: r3 is what the projection says
// (name unconfirmed)
H3_REPLACE_INT(824A0958, player_view_aim_point_get, {
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32;
    const uint32_t camera = Load32(kViewNow) + 4, full = camera + 48;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);  // +0 the point on the screen, +24 the direction
    // The direction as the camera sees it: how far up or down the player's own offset is, and forwards
    StoreFloat(frame.Address(24), Real(kZero));
    StoreFloat(frame.Address(28), -Real(objects::TlsSlot(ctx, tls::kObservers) + player * 968 + 372));
    StoreFloat(frame.Address(32), Real(0x82032938));
    uint32_t result = Call(ctx, base, camera_project_point, camera, camera + 136, full, frame.Address(24), frame.Address(0));
    double x = Real(frame.Address(0)), y = Real(frame.Address(4));
    // The edges of the picture: top, left, bottom, right (16 bits each)
    const int32_t left = Short(camera + 50), top = Short(full), right = Short(camera + 54), bottom = Short(camera + 52);
    const double width = Single(double(right - left)), height = Single(double(bottom - top));
    if (Load8(camera + 116) != 0)
    {
        // The picture is only a piece of a larger one: move the point to where it is in this piece
        const double half = Real(kHalf);
        double ratioX = Single(Real(camera + 120) / Real(camera + 128));
        double ratioY = Single(Single(Real(camera + 124) / Real(camera + 132)) + Real(kOne));
        double shiftX = Single(-(ratioX * half - half)), shiftY = Single(ratioY * half);
        double movedX = Single(-(shiftX * width - x)), movedY = Single(-(shiftY * height - y));
        x = Single(movedX * Real(camera + 128) + Single(width * half));
        y = Single(movedY * Real(camera + 132) + Single(height * half));
    }
    // From dots to a part of the picture
    StoreFloat(out, Single(Single(x - Single(double(left))) / width));
    StoreFloat(out + 4, Single(Single(y - Single(double(top))) / height));
    return result;
})

// Looks for the objects that a level names for the parts of the map that are loaded now, and switches them on.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BE9D8, level_named_objects_activate, {
    // The settings for this set of map parts: 36 bytes each in the level, and the 44 bytes that they point to
    const uint32_t scenario = Load32(kScenario), set = Load32(kZoneSet);
    const uint32_t zone = Load32(Load32(scenario + 88) + set * 36 + 4) * 44 + Load32(scenario + 64);
    uint32_t result = Call(ctx, base, objects_zone_entries_reset);
    GuestFrame frame(ctx, base, 192);  // +0 an answer, +16 the search
    for (uint32_t part = 0; part < 32; ++part)
    {
        if ((Load32(kActiveParts) >> part & 1) == 0)
            continue;
        // The names in this part, 12 bytes each: {which object, .., +8 and +10 where it belongs}
        const uint32_t list = Load32(zone + 36) + part * 24;
        for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
        {
            const uint32_t name = Load32(list + 4) + uint32_t(i) * 12, search = frame.Address(16);
            // Go through all objects of type 7
            Store32(search, 0);
            Store32(search + 4, 128);
            Store32(search + 8, 0);
            Store32(search + 12, 0);
            Store32(search + 16, 0);
            Store32(search + 20, kNone);
            Store32(search + 24, 0x86868686);
            while (True(result = Call(ctx, base, object_iterator_next, search)))
            {
                const uint32_t object = Load32(search + 20), data = Data(ctx, object);
                // Is it the one with this name?
                result = Call(ctx, base, object_ids_equal, name, data + 148);
                if (!True(result))
                    continue;
                // Note where it belongs, and let it start if it is allowed to
                Store16(data + 562, Load16(name + 8));
                Store16(data + 566, part);
                Store16(data + 564, Load16(name + 10));
                result = Call(ctx, base, machine_is_in_clusters, object, objects::TlsSlot(ctx, tls::kGameGlobals) + 64568, frame.Address(0));
                if (True(result) && Load8(frame.Address(0)) != 0)
                    result = Call(ctx, base, object_set_active, object);
                break;
            }
        }
    }
    return result;
})

// Gives a new decal or particle its size, its turn and its color.
//   In:  r3 its settings; r4 passed on; r5 its state: +72 turn, +76 brightness, +80 color, +108 size; r6 which light or effect
//        it takes the color from, or -1
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82145358, particle_appearance_init, {
    const uint32_t settings = ctx.r3.u32, state = ctx.r5.u32, source = ctx.r6.u32;
    uint32_t result = settings;
    ppc::FlushModeOff flushModeOff(ctx);
    // The size: work it out if there is none yet, or if it has to be made new each time
    if (Load32(state + 108) == kNone || (Load8(settings + 316) & 0x80) == 0)
    {
        result = Call(ctx, base, effect_property_get, settings + 288, ctx.r4.u32);
        StoreFloat(state + 108, ctx.f1.f64);
    }
    // Bit 2: turned by chance
    if ((Load32(settings + 16) & 4) != 0)
        StoreFloat(state + 72, Single(Single(double(NextRandom(h3::hooks::LocalRandomSeedAddress()) >> 16)) * Real(kRandomToUnit)));
    // Not bright, and white
    StoreFloat(state + 76, Real(kZero));
    Copy(state + 80, 0x8203AC94, 12);
    // Bit 3: take on the color of the light at this place {brightness, red, green, blue}
    if ((Load32(settings + 16) >> 3 & 1) != 0)
    {
        GuestFrame frame(ctx, base, 48);
        const uint32_t light = frame.Address(0);
        result = Call(ctx, base, light_color_split, light, source);
        Copy(light, result, 16);
        double brightness = Real(state + 76);
        double red = Single(Real(state + 80) * Real(light + 4)), green = Single(Real(state + 84) * Real(light + 8));
        StoreFloat(state + 80, red);
        StoreFloat(state + 84, green);
        StoreFloat(state + 88, Single(Real(state + 88) * Real(light + 12)));
        StoreFloat(state + 76, Single(brightness + Real(light)));
    }
    // Bit 4: and the color that the effect itself was given
    if ((Load32(settings + 16) >> 4 & 1) == 0)
        return result;
    uint32_t colors = kUsualLight;  // for "no effect"
    if (source != kNone)
    {
        const uint32_t entry = objects::TlsSlot(ctx, tls::kEffectLightprobes) + (source & 0xFFFF) * 508;
        if ((Load8(entry) & 1) != 0)
            colors = entry + 4;
    }
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(state + 80 + i, Single(Real(colors + 444 + i) * Real(state + 80 + i)));
    return result;
})

// Looks for the best place near a character where it could take cover or jump, out of up to 32.
//   In:  r3 character; r4 which object to search; r6 where to put the place (112 bytes); r7 where to put the point to go to, or
//        0; f1 passed on
//   Out: r3 = 1 when there is one
// (name unconfirmed)
H3_REPLACE_INT(82529D40, actor_find_nearest_marker, {
    const uint32_t object = ctx.r4.u32, out = ctx.r6.u32, point = ctx.r7.u32, actor = Actor(ctx, ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double given = ctx.f1.f64;
    const uint32_t properties = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    if (properties == 0)
        return 0;
    GuestFrame frame(ctx, base, 3680);  // +0 a direction, +16 the places, 112 bytes each
    const uint32_t places = frame.Address(16);
    const int32_t count = int16_t(Call(ctx, base, object_get_hoist_markers, object, places, 32u,
        uint32_t(int32_t(int16_t(Load32(properties + 28))))));
    int32_t best = -1;
    double nearest = Real(0x82021694);  // the largest number there is
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = places + uint32_t(i) * 112;
        // Leave out those that don't point upwards
        double up = Single(Single(Real(place + 64) + Real(place + 60)) * Real(kZero) + Real(place + 68));
        if (!(up > Real(0x8202215C)))
            continue;
        // From the place into its direction, as far as it reaches: how close does that come to the character?
        double reach = Real(place + 108);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(frame.Address(axis), Single(Real(place + 84 + axis) * reach));
        Call(ctx, base, point_segment_distance_squared, actor + 856, place + 96, frame.Address(0));
        if (!(ctx.f1.f64 < nearest))
            continue;
        nearest = ctx.f1.f64;
        best = i;
    }
    if (best == -1)
        return 0;
    Call(ctx, base, memory_copy, out, places + uint32_t(best) * 112, 112u);
    if (point == 0)
        return 1;
    // The point to go to: worked out if possible, else the place itself
    ctx.f1.f64 = given;
    if (!True(Call(ctx, base, segment_point_nearest_inset, out, actor + 856, 112u, point)))
        Copy(point, out + 96, 12);
    return 1;
})

// Remembers from where a character has seen something, once that has moved far enough.
//   In:  r3 character; r4 what it knows about the other one (a "prop")
//   Out: r3 as it came when nothing happened, else what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820B3958, actor_prop_note_position, {
    const uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32, prop = TlsElement(ctx, tls::kPropReferences, handle, 60);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where the other one is now: in what the character follows, or else in the table of all targets
    const uint32_t tracking = Load32(prop + 20);
    uint32_t now = TlsElement(ctx, tls::kProps, Load32(prop + 12), 196) + 84, memory = 0;
    if (tracking != kNone)
    {
        const uint32_t entry = TlsElement(ctx, tls::kTrackings, tracking, 256);
        now = entry + 4;
        memory = entry != 0 ? entry + 116 : 0;
    }
    // How far is far enough? More when it is further away
    double distance = Real(prop + 52), far = Real(0x82022850), limit = Real(0x82026484);
    if (!(distance < far))
        limit = Single(Single(distance - far) * Real(kHalf) + limit);
    // Bit 7: there is a remembered place already
    if ((Load16(memory) & 0x80) != 0)
    {
        double y = Single(Real(memory + 132) - Real(now + 8)), z = Single(Real(memory + 136) - Real(now + 12));
        double x = Single(Real(memory + 128) - Real(now + 4));
        double moved = Single(x * x + Single(z * z + Single(y * y)));
        if (!(moved > Single(limit * limit)))
            return actor;
    }
    Call(ctx, base, prop_reference_clear_target, handle, 0u);
    if ((Load16(memory) & 0x80) != 0)
    {
        // The direction in which it went
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(memory + 108 + i, Single(Real(now + 4 + i) - Real(memory + 128 + i)));
        Call(ctx, base, vector3d_normalize, memory + 108);
    }
    else
        Copy(memory + 108, kZeroVector, 12);
    // Remember the new place
    const uint32_t flags = Load16(memory);
    Store32(memory + 128, Load32(now + 4));
    Store32(memory + 132, Load32(now + 8));
    const uint32_t last = Load32(now + 12);
    Store16(memory, flags | 0x80);
    Store32(memory + 136, last);
    return Call(ctx, base, actor_prop_set_next_look, actor, handle, 0u, 1u);
})

// Fades the game's sounds out while a level loads, and in again afterwards.
//   In:  r3 the fade {+4 last time, +288 how much is faded out, 0 to 1, +292 fade out, not in, +293 keep it so}; r4 time now in
//        milliseconds, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208CCE8, loading_sound_fade_update, {
    const uint32_t fade = ctx.r3.u32, time = ctx.r4.u32;
    uint32_t result = fade;
    ppc::FlushModeOff flushModeOff(ctx);
    if (time != 0)
    {
        // Go on by the time that has passed. Out and in take a different time (in is negative)
        double lasts = Load8(fade + 292) != 0 ? Real(0x82024900) : Real(0x82000B24);
        double passed = Single(Single(double(time - Load32(fade + 4))) / lasts);
        StoreFloat(fade + 288, ClampToUnit(Single(Real(fade + 288) + passed)));
    }
    // Fading out, but nothing loads any more: turn around
    if (Load8(fade + 292) != 0 && True(result = Call(ctx, base, session_is_active)) && Load8(fade + 293) == 0 &&
        !True(result = Call(ctx, base, life_cycle_game_is_running)))
        Store8(fade + 292, 0);
    // How loud: nothing at all while a saved film is being searched, else what the fade leaves
    bool silent = Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0 && Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) == 3;
    double gain = silent ? Real(kZero) : Single(Real(kOne) - Real(fade + 288));
    // For each of the 54 kinds of sound
    for (uint32_t kind = 0; kind < 54; ++kind)
    {
        const uint32_t globals = Load32(kGameGlobalsTag);
        result = Call(ctx, base, sound_class_is_valid, kind);
        if (!True(result))
            continue;
        const uint32_t shared = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
        const uint32_t classes = Load32(objects::RawTagAddress(Load32(shared + 12)) + 4);
        // Some kinds, such as the music of the menu, are heard anyway
        if ((Load16(classes + kind * 152 + 10) & 1) != 0)
            continue;
        ctx.f1.f64 = gain;
        const uint32_t decibels = Call(ctx, base, gain_to_decibels);
        ctx.f1.f64 = Real(kZero);  // at once
        result = Call(ctx, base, sound_gain_set, kind, decibels, ctx.r5.u32, 3u);
    }
    return result;
})

// Where an actor looks that stands guard: at its enemy, where the squad's task says, or just around.
//   In:  r3 actor; r4 the behavior's state {+39 whether to crouch, +42 what it guards: 0 the place, 1 or 2 the squad's task}
//   Out: r3 as it came, or what the last function left
// (name from the game's own list of behaviors: "guard")
H3_REPLACE_INT(82536908, behavior_guard_act, {
    const uint32_t handle = ctx.r3.u32, reason = ctx.r4.u32, actor = Actor(ctx, handle);
    uint32_t result = handle;
    // It knows about its target (+1196), and the target is one that it may go after directly
    bool direct = false;
    if (Short(actor + 770) > 1 && Load32(actor + 1196) != kNone)
    {
        const uint32_t prop = TlsElement(ctx, tls::kPropReferences, Load32(actor + 1196), 60);
        const int32_t kind = int8_t(Load8(prop + 28));
        direct = kind >= 1 && kind <= 2 && Load8(prop + 2) == 1;
    }
    if (direct)
    {
        // Look at the target, and it may shoot
        Store16(actor + 1512, 4);
        Store32(actor + 1516, 2);
        Store8(actor + 1636, 1);
    }
    else
    {
        const uint32_t kind = uint32_t(Short(reason + 42));
        bool plain = false;
        if (kind == 0)
            plain = Load32(actor + 1196) != kNone;
        // Look to where the squad's task says, if it still has one
        if ((kind == 0 && !plain) || kind == 1 || kind == 2)
        {
            GuestFrame frame(ctx, base, 80);
            plain = true;
            // Which way does the task want it to look? Not every task says so
            if (Load32(actor + 48) != kNone && Load8(actor + 822) != 0)
            {
                const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), 176);
                result = Call(ctx, base, objective_task_reference_valid, squad);
                if (True(result))
                {
                    result = Call(ctx, base, scenario_path_get_direction, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)),
                        frame.Address(0));
                    plain = !True(result);
                }
            }
            if (!plain)
            {
                // Look in that direction (3, with a 5)
                Store16(actor + 1512, 3);
                Store32(actor + 1516, 5);
                Copy(actor + 1520, frame.Address(0), 12);
            }
        }
        // Otherwise just look around
        if (plain)
        {
            Store32(actor + 1516, 2);
            Store16(actor + 1512, 3);
        }
        // Three switches for this tick: it stands guard
        Store8(actor + 1625, 1);
        Store8(actor + 1662, 1);
        Store8(actor + 1631, 1);
    }
    // It is where it wants to be: crouch if the behavior says so
    if (Load16(actor + 1828) == 2)
        Store8(actor + 1628, Load8(reason + 39));
    // For a squad's task: does the task want its characters to take part in it?
    if (Load16(reason + 42) == 1 && Load32(actor + 48) != kNone)
    {
        const uint32_t task = result = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, Load32(actor + 48), 176));
        if (task != 0)
        {
            result = Call(ctx, base, team_get_allegiance_kind, uint32_t(Load16(actor + 32)), task);
            if (result == 3)
                Store8(actor + 1629, 1);
        }
    }
    return result;
})

// Gets a new particle ready: where it starts, how large, and its color.
//   In:  r3 its emitter {+16 which part, +20 which effect, +44 position, +56 age}; r4 particle; r5 the values that curves are
//        read with; r6 how fast it moves; f1 how much of the tick is left
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B5630, particle_begin, {
    const uint32_t emitter = ctx.r3.u32, particle = ctx.r4.u32, inputs = ctx.r5.u32, velocity = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double left = ctx.f1.f64;
    // From the emitter to its effect, and to the part of the tag that describes it
    const uint32_t use = TlsElement(ctx, tls::kContrails, Load32(emitter + 20), 96), effect = TlsElement(ctx, tls::kContrailSystems, Load32(use + 8),
        48);
    const uint32_t definition = Load32(objects::RawTagAddress(Load32(effect + 16)) + 4) + Load32(emitter + 16) * 620;
    // The values that depend on the particle have to be worked out again for this one
    const uint32_t known = Load32(inputs + 80) & ~0x3Du;
    Store32(inputs + 12, particle);
    Store32(inputs + 80, known);
    Call(ctx, base, effect_inputs_refresh, inputs, 61u);
    uint32_t result = Call(ctx, base, effect_property_evaluate, definition + 68, inputs);
    StoreFloat(emitter + 64, ctx.f1.f64);
    StoreFloat(particle + 16, ctx.f1.f64);
    // Where it is after the rest of the tick
    double x = Single(Real(velocity) * left + Real(emitter + 44)), y = Single(Real(velocity + 4) * left + Real(emitter + 48));
    double z = Single(Real(velocity + 8) * left + Real(emitter + 52));
    StoreFloat(particle + 28, x);
    StoreFloat(particle + 32, y);
    StoreFloat(particle + 36, z);
    if ((Load32(emitter + 24) >> 1 & 1) != 0)
        StoreFloat(particle + 52, Single(Real(emitter + 56) + left));
    // Its color: from the light at this place, or none
    if ((Load16(definition + 300) & 1) != 0)
    {
        GuestFrame frame(ctx, base, 80);
        result = Call(ctx, base, light_color_split, frame.Address(0), Load32(effect + 20));
        Copy(frame.Address(0), result, 16);
        Copy(particle + 56, frame.Address(0), 16);
    }
    else
        Copy(particle + 56, 0x82744474, 16);
    StoreFloat(particle + 72, (Load16(definition + 300) >> 2 & 1) != 0 ? Real(effect + 36) : Real(kOne));
    Copy(particle + 40, kZeroVector, 12);
    return result;
})

// One number that changes along a curve of points in time.
//   In:  r3 the points {+0 how many, +4 where: time and number, +12 function}, or 0; r7 where to put the number; f1 time now; f2
//        what the function is asked with; f3 how long the whole curve takes
//   Out: r3 is what the function left
// (name unconfirmed)
H3_REPLACE_INT(82187098, key_curve_evaluate, { return EvaluateKeys(ctx, base, 1); })

// Two numbers that change along a curve of points in time; the rest is as above.
// (name unconfirmed)
H3_REPLACE_INT(82186E58, key_curve_evaluate_pair, { return EvaluateKeys(ctx, base, 2); })

// After a lost connection or the end of a film: has the waiting time run out, so that the game may go on?
//   In:  nothing
//   Out: r3 = 1 when it may
// (name unconfirmed)
H3_REPLACE_INT(8208DCF8, loading_wait_is_over, {
    // Only while a game runs that is of kind 3 (a saved film)
    const uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    bool runs = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (!runs || Load32(game + 16) != 3)
        return 0;
    // Nothing may load, and the session has to be there
    if (True(Call(ctx, base, loading_progress_get, 0u)) || True(Call(ctx, base, session_is_active)))
        return 0;
    if ((Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0) || Load8(kMenuMessages + 204) != 0)
        return 0;
    // How long to wait: the menu's settings say it in seconds
    uint32_t settings = Call(ctx, base, user_interface_shared_globals_get);
    const uint32_t longest = (settings != 0 ? Load32(settings + 348) : 75u) * 1000;
    // How long is it since the last button was pressed, or since the wait began?
    const uint32_t now = Load32(kMenuState + 8), pressed = Load32(kMenuState + 12), began = Load32(kLastInputTime);
    const uint32_t waited = now - (began > pressed ? began : pressed);
    // Is the screen on top the one that waits?
    constexpr uint32_t kWaitingScreen = 0x10080;
    bool waiting = false;
    if (int32_t(Load32(kMenus + 224)) > 0)
    {
        const uint32_t screen = Load32(kMenus + 164 + Load32(kMenus + 224) * 4);
        waiting = screen != 0 && Load32(screen + 64) == kWaitingScreen;
    }
    // For the last part of the time a message is shown, unless that screen is there already
    settings = Call(ctx, base, user_interface_shared_globals_get);
    uint32_t lastPart = settings != 0 ? Load32(settings + 64) : 0;
    if (True(Call(ctx, base, loading_is_recent)))
        lastPart = 3000;
    Store8(0x8272C4E1, waited < longest - lastPart || !waiting);
    return waited >= longest && waiting;
})

// From where, and in which direction, does a creature look?
//   In:  r3 object; r4 where to put the place; r5 where to put the direction
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8210F0D8, creature_get_eye_position, {
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, direction = ctx.r5.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);  // +0 a point, +16 where the object is and how it is turned
    const uint32_t matrix = frame.Address(16);
    // Its animations: the second one counts more than the first
    const uint32_t animations = data + uint32_t(Short(data + 336));
    Call(ctx, base, object_get_world_matrix, object, matrix);
    auto plays = [](uint32_t animation) {
        return Load8(animation + 17) != 0 && Load32(animation) != kNone && Load16(animation + 10) < 0x8000;
    };
    uint32_t animation = plays(animations + 52) ? animations + 52 : plays(animations) ? animations : 0, result = 0;
    // Does the animation itself say where the eyes are? Then only turn that with the object
    if (animation != 0 && True(result = Call(ctx, base, animation_state_pivot_get, animation, place, direction)))
    {
        Call(ctx, base, matrix4x3_transform_point, matrix, place, place);
        return Call(ctx, base, matrix4x3_transform_vector, matrix, direction, direction);
    }
    // Else take the bone that the tag names, if the object has it, at the height of the object itself
    const int32_t bone = Short(objects::RawTagAddress(Load32(data)) + 872);
    const uint32_t objectData = Data(ctx, object);
    if (bone >= 0 && bone < int32_t(uint32_t(Short(objectData + 314)) / 52))
    {
        const uint32_t bones = objectData + uint32_t(Short(objectData + 316));
        result = Call(ctx, base, object_get_origin, object, frame.Address(0));
        double height = Real(frame.Address(8));
        Copy(place, bones + uint32_t(bone) * 52 + 40, 12);
        StoreFloat(place + 8, height);
    }
    // Or the object's own place
    else
        Copy(place, matrix + 40, 12);
    // No direction of its own
    Copy(direction, kZeroVector, 12);
    return result;
})

// Makes the list of blocks that hold a beam's or trail's points (380-byte parts).
//   In:  r3 which view; r4 whose list
//   Out: r3 = the list, or -1 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(821465D0, rasterizer_chain_new, {
    return MakeChain(ctx, base, { 484, 532, 500, 44, 400, 380, 340, kNone, 564, 412, 0x8319A4FC, 0x8319A4F8, rasterizer_chain_delete });
})

// The same for another kind, with 520-byte parts and at most 128 points.
// (name unconfirmed)
H3_REPLACE_INT(82464798, rasterizer_chain_new2, {
    return MakeChain(ctx, base, { 488, 536, 504, 48, 404, 520, 480, 128, 568, 172, 0x8319A504, 0x8319A500, rasterizer_chain_delete2 });
})

// A character's behavior "jump out of the way": goes on with it.
//   In:  r3 character; r4 which object is meant; r6 the behavior's state {+2 wanted, +6 flags, +8 ticks left, +12 and +16 how fast}
//   Out: r3 = 2 to go on, 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(825667C0, actor_evade_behavior_update, {
    constexpr uint32_t kActive = 0x20, kStarted = 0x40, kOnce = 0x80;
    const uint32_t object = ctx.r4.u32, state = ctx.r6.u32;
    if ((Load16(state + 6) & kActive) == 0)
        return 0;
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const bool started = (Load16(state + 6) & kStarted) != 0;
    // It has started, and is done with its own movement (or it was about another object): not wanted any more
    const uint32_t busy = object == Load32(actor + 20) ? Load8(actor + 896) : 1;
    if (started && busy != 0)
        Store16(state + 2, 0);
    if (Load16(state + 2) == 0)
        return 0;
    if (Short(state + 8) > 0)
        Store16(state + 8, uint32_t(Short(state + 8) - 1));
    bool wait;
    if (started)
        wait = Short(state + 8) > 0;
    // Not yet: is there still time to wait, or is the character busy?
    else if (Load16(state + 8) != 0 || Load8(actor + 896) != 0 || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        wait = true;
    else
    {
        // Now jump. The direction is the one in which it looks, along the ground
        GuestFrame frame(ctx, base, 64);
        const uint32_t direction = frame.Address(0);
        Copy(direction, actor + 940, 8);
        Call(ctx, base, vector2d_normalize, direction);
        // It looks straight up or down: take a fixed direction
        const uint32_t from = ctx.f1.f64 == Real(kZero) ? 0x8203AACC : direction;
        const uint32_t x = Load32(from), y = Load32(from + 4);
        Store8(actor + 1592, 1);
        // Is it more forwards than up?
        Store8(actor + 1593, Real(state + 16) < Single(Real(state + 12) * Real(0x820226CC)));
        Store32(actor + 1596, x);
        Store32(actor + 1600, y);
        Store8(actor + 1595, 1);
        StoreFloat(actor + 1604, Real(state + 12));
        StoreFloat(actor + 1608, Real(state + 16));
        Store32(actor + 1612, kNone);
        const uint32_t flags = Load16(state + 6) | kStarted;
        Store16(state + 6, flags);
        // Give it half a second, if it isn't for one tick only
        if ((flags & kOnce) == 0)
        {
            double perSecond = Single(double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))), half = Real(kHalf);
            Store16(state + 8, uint32_t(objects::TruncateToInt32(Single(perSecond * half + half))));
        }
        wait = false;
    }
    if (wait)
    {
        // Keep looking the same way
        Store8(actor + 1568, 1);
        Copy(actor + 1576, actor + 940, 12);
    }
    return 2;
})

// Works out the turn that brings one direction onto another, as a matrix.
//   In:  r3 where to put the matrix; r4 from this direction; r5 to that one (both of length 1)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821EC898, matrix4x3_from_vector_to_vector, {
    const uint32_t matrix = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);  // the turn: an axis times the sine of half the angle, and the cosine of it
    const uint32_t turn = frame.Address(0);
    const double fx = Real(from), fy = Real(from + 4), fz = Real(from + 8), tx = Real(to), ty = Real(to + 4), tz = Real(to + 8);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), lowest = Real(0x82032938);  // -1
    // How much do they point the same way? 1 the same, -1 the opposite
    double same = Single(tz * fz + Single(tx * fx + Single(fy * ty)));
    same = !(same > lowest) ? lowest : same < one ? same : one;
    // From the cosine of the angle to the cosine and sine of half of it
    double cosine = Single(std::sqrt(Single(Single(same + one) * half)));
    double sine = Single(std::sqrt(Single(Single(one - same) * half)));
    double whole = Single(Single(sine * cosine) * Real(0x820242D8));  // the sine of the whole angle
    if (whole != zero)
    {
        // The axis stands on both directions
        double scale = Single(sine / whole);
        StoreFloat(turn + 12, cosine);
        StoreFloat(turn, Single(Single(tz * fy - Single(ty * fz)) * scale));
        StoreFloat(turn + 4, Single(Single(fz * tx - Single(tz * fx)) * scale));
        StoreFloat(turn + 8, Single(Single(ty * fx - Single(fy * tx)) * scale));
    }
    else if (same < zero)
    {
        // Opposite: turn half around, on any axis that stands on it
        Call(ctx, base, vector3d_perpendicular, from, turn);
        StoreFloat(turn + 12, zero);
    }
    // The same: no turn
    else
        Copy(turn, 0x8203AAA8, 16);
    // Begin with a matrix that does nothing, and turn its three directions
    const uint32_t forward = matrix + 4, left = matrix + 16, up = matrix + 28;
    Call(ctx, base, memory_copy, matrix, kIdentityMatrix, 52u);
    Call(ctx, base, quaternion_transform_vector, turn, forward, forward);
    Call(ctx, base, quaternion_transform_vector, turn, up, up);
    Call(ctx, base, quaternion_transform_vector, turn, left, left);
    uint32_t result = Call(ctx, base, axes_are_valid, forward, left, up);
    if (True(result))
        return result;
    // Rounding has bent it a little: make the three stand on each other again
    Call(ctx, base, vector3d_normalize, up);
    Cross(up, forward, left);
    result = Call(ctx, base, vector3d_normalize, left);
    Cross(left, up, forward);
    return result;
})

// Is a vehicle with a free seat of a certain kind close to any player?
//   In:  r3 where to put the vehicle
//   Out: r3 = 1 when there is one
// (name unconfirmed)
H3_REPLACE_INT(82354668, players_find_nearby_vehicle, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);  // +0 a search, +32 the players' objects, +96 their places
    const uint32_t search = frame.Address(0), handles = frame.Address(32), places = frame.Address(96);
    // Note every player who has a body
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, objects::TlsSlot(ctx, tls::kPlayers));
    int32_t count = 0;
    while (uint32_t player = Call(ctx, base, data_iterator_next, search + 4))
    {
        const uint32_t object = Load32(player + 40);
        if (object == kNone)
            continue;
        Store32(handles + uint32_t(count) * 4, object);
        Copy(places + uint32_t(count) * 12, Data(ctx, object) + 32, 12);
        ++count;
    }
    if (count == 0)
        return 0;
    // Go through all objects of type 1 (vehicles)
    Store32(search, 0);
    Store32(search + 8, 0);
    Store32(search + 12, 0);
    Store32(search + 16, 0);
    Store32(search + 20, kNone);
    Store32(search + 24, 0x86868686);
    Store32(search + 4, 2);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t vehicle = Load32(search + 20), data = Load32(search);
        for (int32_t i = 0; i < count; ++i)
        {
            // The player sits in it already
            if (Load32(Data(ctx, Load32(handles + uint32_t(i) * 4)) + 16) == vehicle)
                continue;
            const uint32_t place = places + uint32_t(i) * 12;
            double y = Single(Real(data + 36) - Real(place + 4)), z = Single(Real(data + 40) - Real(place + 8));
            double x = Single(Real(data + 32) - Real(place));
            double distance = Single(x * x + Single(z * z + Single(y * y)));
            if (!(distance < Real(0x82022BA4)) || (Load32(data + 276) >> 2 & 1) == 0)
                continue;
            // Its regions, 8 bytes each: is one of them in use?
            const int32_t regions = int32_t(uint32_t(Short(data + 326)) >> 3);
            const uint32_t list = data + uint32_t(Short(data + 328)) + 4;
            for (int32_t j = 0; j < regions; ++j)
                if ((Load16(list + uint32_t(j) * 8) & 0xFFF) != 0)
                {
                    Store32(out, vehicle);
                    return 1;
                }
        }
    }
    return 0;
})

// Makes one place where the particles of a system come from, with all its emitters.
//   In:  r3 which view; r4 whose; r5 a setting to keep
//   Out: r3 = the new one, or -1 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(821430B0, particle_place_new, {
    constexpr uint32_t kMadeFlags = 0x8319A444;
    const uint32_t view = ctx.r3.u32 & 0xFF, owner = ctx.r4.u32, setting = ctx.r5.u32;
    const uint32_t limit = Load32(Load32(Load32(kEffectLimits) + 4) + 452) + view * 16, places = objects::TlsSlot(ctx, tls::kParticleLocations);
    // This view has used up its places
    if (Load32(places + 60) + 1 > Load32(limit + 12))
    {
        Store8(kMadeFlags + view, 0);
        return kNone;
    }
    const uint32_t handle = Call(ctx, base, datum_new, places), place = TlsElement(ctx, tls::kParticleLocations, handle, 96);
    // No emitters yet (+8 first, +12 last), not turned and not moved
    Store32(place + 8, kNone);
    Store32(place + 12, kNone);
    Store32(place + 16, kNone);
    Call(ctx, base, memory_copy, place + 24, kIdentityMatrix, 52u);
    Copy(place + 80, kZeroVector, 12);
    StoreFloat(place + 92, Real(kZero));
    Store8(place + 2, setting);
    StoreFloat(place + 76, Real(kOne));
    Store32(place + 4, 0);
    Store32(place + 20, owner);
    // The part of the effect's tag that it is made from
    const uint32_t from = TlsElement(ctx, tls::kParticleSystems, owner, 88);
    const uint32_t part = Load32(objects::RawTagAddress(Load32(from + 12)) + 48) + Load8(from + 16) * 68;
    const uint32_t definition = Load32(part + 60) + Load16(from + 10) * 92;
    for (int32_t i = 0; i < int32_t(Load32(definition + 76)); ++i)
    {
        const uint32_t made = Call(ctx, base, particle_emitter_and_row_new, uint32_t(Load8(from + 17)), handle, uint32_t(i));
        if (made == kNone)
            continue;
        // Its handle: the number that tells whether it still exists, and which one it is
        const uint32_t emitter = TlsElement(ctx, tls::kParticleEmitters, made, 144), link = uint32_t(Load16(emitter)) << 16 | (made & 0xFFFF);
        Store32(emitter + 12, kNone);
        // Put it at the end of the list
        if (Load32(place + 8) == kNone)
            Store32(place + 8, link);
        if (Load32(place + 12) != kNone)
            Store32(TlsElement(ctx, tls::kParticleEmitters, Load32(place + 12), 144) + 12, link);
        Store32(place + 12, link);
    }
    Store8(kMadeFlags + view, 1);
    return handle;
})

// Whether an actor wants to leap at its target.
//   In:  r3 actor
//   Out: r3 = 0 no; 3 yes, by chance; 4 yes, because the target asks for it
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_INT(8252D530, behavior_melee_leaping_charge_wants, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t charge = Call(ctx, base, actor_get_charge_properties, handle), object = Load32(actor + 20),
        target = Load32(actor + 1196);
    // It has to be able to, to have a target, and to be free
    if ((Load8(Data(ctx, object) + 21) & 1) != 0 || charge == 0 || target == kNone)
        return 0;
    const double chance = Real(charge + 36);
    if (chance < Real(kZero) || Load8(actor + 825) != 0 || True(Call(ctx, base, unit_has_active_stimulus, object)))
        return 0;
    // Not again too soon, unless the target is special or the game's rules say otherwise
    const bool special = True(Call(ctx, base, prop_is_attached, target));
    if (!special)
    {
        const uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), rules = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
        const uint32_t last = Load32(actor + 724), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        if ((rules >> 2 & 1) == 0 && last != kNone)
        {
            double seconds = Single(Single(double(int32_t(Load32(time + 12) - last))) * Real(time + 8));
            if (!(seconds > Real(charge + 52)))
                return 0;
        }
    }
    const uint32_t prop = TlsElement(ctx, tls::kPropReferences, target, 60), known = Call(ctx, base, prop_reference_position, prop);
    // It has to know well enough where the target is (the upper half of the byte, 1 to 7)
    if (int32_t((uint32_t(Load8(prop + 30)) << 24) & 0xF0000000) < 0x10000000)
        return 0;
    // Neither too close nor too far away. A target that can't be reached otherwise (+105) may be close
    const uint32_t cornered = Load8(known + 105);
    const double distance = Real(prop + 52);
    if (cornered == 0 && !(distance > Real(charge + 28)) && !special)
        return 0;
    if (!(distance < Real(charge + 32)))
        return 0;
    if (cornered != 0 && !True(Call(ctx, base, actor_has_weapon_that_shoots, handle)))
        return 4;
    if (special)
        return 4;
    // By chance: from "how likely in a second" to "how likely in this tick"
    ctx.f1.f64 = chance;
    Call(ctx, base, tick_part_of_second);
    double drawn = Single(Single(double(NextRandom(objects::TlsSlot(ctx, tls::kRandomState)) >> 16)) * Real(kRandomToUnit));
    return drawn < ctx.f1.f64 ? 3 : 0;
})

// Works out the place and the two directions of a light or camera that is fixed to an object.
//   In:  r3 its state: +68 object and +76 marker, or +80 object, +84 bone and +88 where on it; results at +124 (place), +136 (the
//        point it looks at), +164 (forwards), +176 (up)
//   Out: r3 = 0 when the marker doesn't exist
// (name unconfirmed)
H3_REPLACE_INT(823349B0, attached_frame_update, {
    const uint32_t state = ctx.r3.u32, forward = state + 164, up = state + 176;
    uint32_t found = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load16(state + 76) != 0xFFFF)
    {
        // Fixed to a marker of the object's model
        GuestFrame frame(ctx, base, 144);
        const uint32_t object = Load32(state + 68), marker = Call(ctx, base, object_get_attachment_marker, object,
            uint32_t(Load16(state + 76)));
        if (int16_t(Call(ctx, base, object_markers_get, object, marker, frame.Address(0), 1u, 0u)) <= 0)
            found = 0;
        else
        {
            // The marker's matrix: forwards at +60, up at +84, its place at +96
            Copy(state + 124, frame.Address(96), 12);
            Copy(forward, frame.Address(60), 12);
            Copy(up, frame.Address(84), 12);
        }
    }
    else
    {
        // Fixed to a bone: turn and move everything with it
        const uint32_t object = Load32(state + 80);
        if (object == kNone)
            return found;
        const uint32_t data = Data(ctx, object), bone = data + uint32_t(Short(data + 316) + Short(state + 84) * 52);
        Call(ctx, base, matrix4x3_transform_point, bone, state + 88, state + 124);
        RotateVector(bone, state + 100, forward);
        RotateVector(bone, state + 112, up);
    }
    // A point straight ahead, and make sure that "up" stands on "forwards"
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(state + 136 + i, Single(Real(state + 124 + i) + Real(forward + i)));
    Call(ctx, base, vector3d_orthonormalize_against, forward, up);
    return found;
})

// Has an actor ask the nearest comrade who goes after the same target to cover it.
//   In:  r3 actor
//   Out: r3 = -1 always
// (name from the game's own list of behaviors: "coverme_investigate")
H3_REPLACE_INT(8253AB30, impulse_coverme_investigate, {
    const uint32_t asker = ctx.r3.u32, actor = Actor(ctx, asker);
    if (Load32(actor + 1196) == kNone || Load32(actor + 108) == kNone)
        return kNone;
    // What it follows: does it know anything, and is nobody helping yet (+76)?
    auto free = [&](uint32_t prop) {
        const uint32_t tracking = Load32(prop + 20);
        if (tracking == kNone)
            return false;
        const uint32_t entry = TlsElement(ctx, tls::kTrackings, tracking, 256);
        return entry != 0 && entry + 116 != 0 && Load16(entry + 116 + 76) == 0;
    };
    const uint32_t target = TlsElement(ctx, tls::kPropReferences, Load32(actor + 1196), 60);
    if (!free(target))
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    double bestScore = Real(kZero);
    uint32_t best = kNone, next = kNone;
    // Go through the characters of the same group (+32 the first, +112 the next)
    for (uint32_t other = Load32(TlsElement(ctx, tls::kClumps, Load32(actor + 108), 264) + 32); other != kNone; other = next)
    {
        const uint32_t comrade = Actor(ctx, other);
        next = Load32(comrade + 112);
        if (comrade == actor || Load32(comrade + 1196) == kNone)
            continue;
        // The same target?
        const uint32_t prop = TlsElement(ctx, tls::kPropReferences, Load32(comrade + 1196), 60);
        if (Load32(prop + 12) != Load32(target + 12))
            continue;
        // It has to be fighting (behavior 56 or 46)
        if (int16_t(Call(ctx, base, actor_find_behavior_depth, other, 56u)) == -1
            && int16_t(Call(ctx, base, actor_find_behavior_depth, other, 46u)) == -1) continue;
        if (!free(prop))
            continue;
        double x = Single(Real(comrade + 856) - Real(actor + 856)), z = Single(Real(comrade + 864) - Real(actor + 864));
        double y = Single(Real(comrade + 860) - Real(actor + 860));
        double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        if (!(distance < Real(0x8202A1A4)))
            continue;
        // Somebody helps already (behavior 11)
        if (int16_t(Call(ctx, base, actor_find_behavior_depth, other, 11u)) != -1)
            return kNone;
        // The closer the better
        double score = Single(Real(kOne) / Single(distance + Real(kOne)));
        if (!(score > bestScore))
            continue;
        bestScore = score;
        best = other;
    }
    if (best == kNone)
        return kNone;
    // Tell the best one who asks, and what to do
    const uint32_t helper = Actor(ctx, best);
    Store32(helper + 1336, asker);
    Store16(helper + 1340, 58);
    Store16(helper + 1342, 80);
    Call(ctx, base, actor_key_slot_set, best, 11u, uint32_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)), 3u);
    return kNone;
})

// Starts a sound that goes on and on (wind, engines, music), with all its tracks and details.
//   In:  r3 its tag; r4 a number to keep; r5 whose; r6 which sound source; r7 another number to keep
//   Out: r3 = the new entry, or -1
// (name unconfirmed)
H3_REPLACE_INT(821F8378, looping_sound_new, {
    const uint32_t tag = ctx.r3.u32, number = ctx.r4.u32, owner = ctx.r5.u32, source = ctx.r6.u32, other = ctx.r7.u32;
    // Is there any sound at all?
    const uint32_t sound = Load32(kSoundSystem);
    if (Load8(sound + 152) == 0 || Load8(sound + 153) == 0 || Load8(sound + 154) == 0)
        return kNone;
    const uint32_t handle = Call(ctx, base, datum_new, Load32(kLoopingSoundTable));
    if (handle == kNone)
        return kNone;
    const uint32_t entry = Element(Load32(kLoopingSoundTable), handle, 292);
    Store32(entry + 4, tag);
    Store16(entry + 2, number);
    Store32(entry + 8, owner);
    Store32(entry + 12, other);
    Store32(entry + 96, Call(ctx, base, sound_cache_entry_lock, source));
    Store8(entry + 93, 0);
    Store8(entry + 92, 0);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t definition = objects::RawTagAddress(tag);
    // The details (60 bytes each) play now and then: when does each one play for the first time?
    for (int32_t i = 0; i < int32_t(Load32(definition + 52)); ++i)
    {
        const uint32_t detail = Load32(definition + 56) + uint32_t(i) * 60;
        double wait = Real(kZero);
        // Bit 2: at once. Else by chance between two times, in seconds
        if ((Load32(detail + 32) & 4) == 0)
        {
            double shortest = Real(detail + 20), range = Single(Real(detail + 24) - shortest);
            wait = Single(range * Single(Single(double(NextRandom(h3::hooks::LocalRandomSeedAddress()) >> 16)) * Real(kRandomToUnit)) + shortest);
        }
        double now = Single(double(int32_t(Load32(Load32(kSoundSystem) + 168))));
        Store32(entry + 100 + uint32_t(i) * 4, uint32_t(objects::TruncateToInt32(Single(wait * Real(0x820336F0) + now))));
    }
    // Bits 4 and 5: its tracks choose by chance, each with a seed of its own
    if ((Load32(definition) & 0x30) == 0)
        return handle;
    const uint32_t from = Load32(entry + 96);
    const uint32_t chooser = from == kNone ? Load32(kSoundCache) : Element(Load32(kSoundImpulses), from, 28);
    for (int32_t i = 0; i < int32_t(Load32(definition + 40)); ++i)
    {
        // A source that isn't fixed to anything gives a new number each time
        if (Load32(chooser + 4) == kNone)
            NextRandom(chooser + 8);
        Store32(entry + 156 + uint32_t(i) * 36, Load32(chooser + 8));
    }
    return handle;
})

// Is a point inside of a flat shape with corners (in space)?
//   In:  r3 where the address of the point is noted (+96 in there); r4 the shape {+28 how many corners, +32 the corners}; r5 the
//        plane it lies in
//   Out: r3 = 1 when it is
// (name unconfirmed)
H3_REPLACE_INT(822B13C0, plane_polygon_contains_point, {
    const uint32_t point = Load32(ctx.r3.u32) + 96, shape = ctx.r4.u32, plane = ctx.r5.u32;
    const int32_t count = int32_t(Load32(shape + 28));
    // More corners than the original has room for
    constexpr int32_t kMostCorners = 132;
    if (count > kMostCorners)
        return std::nullopt;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1088);  // +0 the point in the plane, +16 the same with two numbers, +32 the corners
    // Look at it from the side where it is largest: leave out the axis along which the plane faces most
    const double nx = Real(plane), ny = Real(plane + 4), nz = Real(plane + 8);
    const double ax = std::fabs(nx), ay = std::fabs(ny), az = std::fabs(nz);
    uint32_t axis = !(az < ay) && !(az < ax) ? 2 : !(ay < ax) ? 1 : 0;
    // Which two numbers are left, and in which order, so that the corners always go round the same way?
    const bool positive = Real(plane + axis * 4) > Real(kZero);
    const uint32_t order = 0x8203AB30 + (axis * 2 + (positive ? 1 : 0)) * 6;
    const uint32_t first = uint32_t(Short(order)) * 4, second = uint32_t(Short(order + 2)) * 4;
    // Move the point straight onto the plane
    const double px = Real(point), py = Real(point + 4), pz = Real(point + 8);
    double above = Single(px * nx + Single(py * ny + Single(pz * nz)));
    above = -Single(above - Real(plane + 12));
    StoreFloat(frame.Address(0), Single(nx * above + px));
    StoreFloat(frame.Address(4), Single(ny * above + py));
    StoreFloat(frame.Address(8), Single(nz * above + pz));
    StoreFloat(frame.Address(16), Real(frame.Address(first)));
    StoreFloat(frame.Address(20), Real(frame.Address(second)));
    // The corners, with the same two numbers
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t corner = Load32(shape + 32) + uint32_t(i) * 12, flat = frame.Address(32) + uint32_t(i) * 8;
        StoreFloat(flat, Real(corner + first));
        StoreFloat(flat + 4, Real(corner + second));
    }
    ctx.f1.f64 = Real(0x8202490C);
    return True(Call(ctx, base, polygon2d_contains_point, uint32_t(int32_t(int16_t(count))), frame.Address(32), frame.Address(16)));
})

// How far does a character's weapon reach? In a vehicle, that of the crew member who can shoot the furthest or at the closest.
//   In:  r3 character; r4, r5, r6 where to put three distances (each can be 0)
//   Out: r3 = 1 when there is an answer
// (name unconfirmed)
H3_REPLACE_INT(8211D200, actor_get_combat_ranges, {
    const uint32_t handle = ctx.r3.u32, nearOut = ctx.r4.u32, middleOut = ctx.r5.u32, farOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The weapon in its own hands
    uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, handle), result = 0;
    const uint32_t vehicle = Load32(Actor(ctx, handle) + 904);
    if (weapon == 0 && vehicle != kNone)
    {
        // None: go through everybody in the vehicle
        GuestFrame frame(ctx, base, 128);  // +12 the vehicle of the seat, +16 who, +20 which seat
        bool haveGunner = false;
        Call(ctx, base, vehicle_passenger_iterator_new, frame.Address(0), vehicle);
        while (True(Call(ctx, base, object_passenger_iterator_next, frame.Address(0))))
        {
            const uint32_t rider = Load32(frame.Address(16)), data = Data(ctx, rider);
            if (Load8(data + 154) != 0)
                continue;
            const uint32_t held = Call(ctx, base, unit_get_weapon_in_use, rider);
            if (held == kNone)
                continue;
            // How that one uses this weapon; somebody without a mind of their own counts as we do
            const uint32_t mind = Load32(data + 364);
            const uint32_t character = Load32(Actor(ctx, mind != kNone ? mind : handle) + 92);
            const uint32_t properties = Call(ctx, base, character_get_weapon_properties, character, Load32(Data(ctx, held)));
            if (properties == 0)
                continue;
            // Is it the seat of a gunner?
            bool gunner = false;
            const int32_t seat = Short(frame.Address(20));
            const uint32_t seatVehicle = Load32(frame.Address(12));
            if (seat != -1 && seatVehicle != kNone)
            {
                const uint32_t definition = objects::RawTagAddress(Load32(Data(ctx, seatVehicle)));
                gunner = (Load32(Load32(definition + 676) + uint32_t(seat) * 228) >> 3 & 1) != 0;
            }
            // The first one, the first gunner, or one with a smaller distance
            if (weapon == 0 || (gunner && !haveGunner) || Real(weapon + 20) > Real(properties + 20))
                weapon = properties;
            haveGunner = haveGunner || gunner;
        }
    }
    if (weapon != 0)
        result = Call(ctx, base, actor_get_weapon_ranges, handle, weapon, nearOut, middleOut, farOut);
    if (True(result))
        return result;
    // No answer. Somebody who follows a player gets fixed distances
    if (int16_t(Call(ctx, base, actor_get_squad_leader_relation, handle)) != 3)
        return result;
    if (nearOut != 0)
        StoreFloat(nearOut, Real(0x820242D4));
    if (middleOut != 0)
        StoreFloat(middleOut, Real(0x820397E4));
    if (farOut != 0)
        StoreFloat(farOut, Real(0x82022BBC));
    return 1;
})
