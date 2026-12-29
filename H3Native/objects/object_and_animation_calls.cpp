// More small functions from many places: animations, weapons, the frame rate, what actors know, memory, effects, lists for
// scripts, ranks, models, paths, loading.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820B17B8, actor_can_hear_sound);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(821009F0, weapon_get_function_value);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
PPC_EXTERN_FUNC(sub_82137AA8);  // recording_use_ended
PPC_EXTERN_FUNC(sub_82137BD8);  // decoder_get_status
PPC_EXTERN_FUNC(sub_821394C0);  // channel_stop_voice
H3_GAME_FUNCTION(821460C0, light_volume_system_new);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214BC18, draw_state_set_shader);
H3_GAME_FUNCTION(8214BCF0, effect_inputs_update);
H3_GAME_FUNCTION(8215A898, object_get_drawn_details);
H3_GAME_FUNCTION(821820C8, light_volume_draw);
H3_GAME_FUNCTION(822360E0, effect_marker_get_matrix);
H3_GAME_FUNCTION(8223AF38, chain_cursor_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8223B178, effect_exists);
H3_GAME_FUNCTION(822861E8, offset_list_insert);
H3_GAME_FUNCTION(822862B8, heap_allocate_at_end);
H3_GAME_FUNCTION(82286358, heap_allocate_after_gap);
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(822AB988, cache_block_request);
H3_GAME_FUNCTION(822ABF40, pool_walk_next_unloaded);
H3_GAME_FUNCTION(822AD008, data_source_get_size);
H3_GAME_FUNCTION(822FBD90, animation_frames_play);
H3_GAME_FUNCTION(822FFEC8, render_model_get_region_permutations);
H3_GAME_FUNCTION(82353DB8, animation_advance);
H3_GAME_FUNCTION(8235E4A8, giant_get_buckle_value);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(8237E6A8, unit_put_away_weapon);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B53B8, frame_rate_quality_get);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(82473B48, first_person_weapon_find);
H3_GAME_FUNCTION(8251E6D0, actor_cry);
H3_GAME_FUNCTION(8251F900, speech_try_rule);
H3_GAME_FUNCTION(82557508, actor_prop_unlink);
H3_GAME_FUNCTION(825575D8, prop_link_unlink);
H3_GAME_FUNCTION(8258E090, memory_copy);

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

    // An element of the data array at Load32(global), `size` bytes each.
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

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(kLifeCycle + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        // A fixed time can be set for a whole frame, so that everybody sees the same
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, clock);  // whether the time is stopped; +4 the time then
    }

    // Lets a unit play the animation that belongs to its seat. The state remembers which one it is, and from
    // where on it shall play
    uint32_t PlaySeatAnimation(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction choose, h3::native::GuestFunction start,
        h3::native::GuestFunction play,
                               uint32_t known, uint32_t time)
    {
        uint32_t state = ctx.r3.u32, unit = ctx.r4.u32, events = ctx.r6.u32, channel = ctx.r7.u32;
        bool find = True(ctx.r8.u32);
        uint32_t data = Data(ctx, unit), animations = data + uint32_t(Short(data + 336));
        // From the object to its model, and from that to the skeleton
        uint32_t model = objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(data)) + 64)),
            nodes = objects::RawTagAddress(Load32(model + 12));
        GuestFrame frame(ctx, base, 64);
        uint32_t result = state;
        // Find it by its name (for how it stands and what it holds now), and keep it for the next time
        if (find)
        {
            result = Call(ctx, base, choose, frame.Address(0), animations, 226u, 226u, 124u);
            Store16(state + known, Load16(result));
            Store16(state + known + 2, Load16(result + 2));
        }
        if (Load16(state + known + 2) >= 0x8000)
            return result;
        result = Call(ctx, base, start, animations, channel, Load32(state + known), 0u);
        if (!True(result))
            return result;
        // From this frame on, not mixed with others
        ctx.f1.f64 = Real(state + time);
        ctx.f2.f64 = Real(0x8202251C);  // 0.0
        ctx.f3.f64 = Real(0x820221FC);
        return Call(ctx, base, play, unit, nodes, channel, 0u, 0u, 0u, events);
    }
}

// Makes a sorted list of all impacts (what bumps or scratches against what just now), so that the unimportant ones can make way.
//   In:  nothing (the impacts are in TLS 260, the list in TLS 316)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82248F88, effect_list_sort, {
    GuestFrame frame(ctx, base, 80);
    // Set up a cursor over all impacts on the stack
    uint32_t iterator = frame.Address(4);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kImpacts));
    uint32_t sorted = objects::TlsSlot(ctx, tls::kImpactGlobals), list = sorted + 4, count = 0;
    uint32_t nextEntry = Call(ctx, base, data_iterator_next, iterator);
    while (nextEntry != 0)
    {
        Store32(list + count++ * 4, Load32(iterator + 4));
        nextEntry = Call(ctx, base, data_iterator_next, iterator);
    }
    // Sort it; 0x82249090 is the function that compares two of them
    if (count > 1)
        nextEntry = Call(ctx, base, sort_values, list, count, 0x82249090u, 0u);
    // Every impact knows its place in the list
    for (uint32_t i = 0; i < count; ++i)
        Store8(TlsElement(ctx, tls::kImpacts, Load32(list + i * 4), 180) + 3, i);
    Store32(sorted, count - 1);
    return nextEntry;
})

// Chooses which version of each part of an object's model is drawn, and how detailed.
//   In:  r3 object; r4 model; r5 which player's view; r6 how detailed; r8 and r10 passed on; r9 where to put how
//        many bones
//   Out: r3 = 1 when the model has anything to draw, else 0
// (name unconfirmed)
H3_REPLACE_INT(822FFDC0, object_choose_permutations, {
    uint32_t object = ctx.r3.u32, model = ctx.r4.u32, user = ctx.r5.u32, level = ctx.r6.u32, a = ctx.r8.u32, count = ctx.r9.u32, b = ctx.r10.u32;
    uint32_t definition = objects::RawTagAddress(model), known = 0;
    GuestFrame frame(ctx, base, 96);
    uint32_t list = frame.Address(0);
    Call(ctx, base, object_get_node_counts, object, count, list, frame.Address(4), 0u);
    // At the lowest detail one bone is enough
    if (Short(level) == 0)
        Store32(count, 1);
    // It may have been chosen before
    uint32_t cache = Call(ctx, base, object_get_render_state, object);
    if (cache != kNone)
        known = TlsElement(ctx, tls::kObjectRenderStates, cache, 1228) + 1161;
    Call(ctx, base, render_model_get_region_permutations, model, Load32(count), Load32(list), known, uint32_t(Short(level)), 1u, a, b);
    uint32_t chosen = Load16(level);
    // Remember the level for this player's view
    if (user <= 3)
        Store8(Call(ctx, base, object_get_drawn_details, object), chosen);
    return int32_t(Load32(definition + 104)) > 0 ? 1u : 0u;
})

// Has a unit put its weapon away.
//   In:  r3 unit; r4 1 to play the animation
//   Out: r3 = 1, or 0 when it doesn't
// (name unconfirmed)
H3_REPLACE_INT(8237E9A8, unit_holster_weapon, {
    uint32_t unit = ctx.r3.u32, play = ctx.r4.u32, actor = Load32(Data(ctx, unit) + 364);
    if (actor != kNone)
    {
        // Some kinds of characters never do that (flag 0x40)
        uint32_t character = Call(ctx, base, character_get_general_properties, Load32(Actor(ctx, actor) + 92));
        if (character != 0 && (Load32(character) & 0x40) != 0)
            return 0;
    }
    if (!True(Call(ctx, base, unit_put_away_weapon, unit, kNone, 1u, 0u, 0u, 1u)))
        return 0;
    // No weapon is to come out next
    Store8(Data(ctx, unit) + 606, kNone);
    // 135 is the name of the animation
    if (True(play))
        Call(ctx, base, unit_change_seat_animation, unit, 135u, 0u, 1u);
    return 1;
})

// Tells the session once a second how smoothly the game runs here, so that a good console becomes the host.
//   In:  nothing
//   Out: r3 = the time
// (name unconfirmed)
H3_REPLACE_INT(823B5630, network_session_report_frame_rate, {
    constexpr uint32_t kLast = 0x8319A488;  // when it was the last time
    uint32_t last = Load32(kLast), now = ClockNow(ctx, base, system_milliseconds);
    // Not a second yet (1000 thousandths)
    if (int32_t(now - last) < 1000)
        return now;
    uint32_t session = EstablishedSession();
    // Only while a session runs
    if (session != 0 && True(Call(ctx, base, session_is_host, session)))
    {
        GuestFrame frame(ctx, base, 48);
        Store32(frame.Address(0), Call(ctx, base, frame_rate_quality_get));
        Call(ctx, base, session_part_set_number, session + 0x6780C, frame.Address(0));
    }
    now = ClockNow(ctx, base, system_milliseconds);
    Store32(kLast, now);
    return now;
})

// Makes a clump (a group of actors near each other) forget something, and with it all of its actors.
//   In:  r3 clump; r4 what (a "prop")
//   Out: r3 is what sub_82085528<datum_delete> left
// (name unconfirmed)
H3_REPLACE_INT(82557400, actor_clump_delete_prop, {
    uint32_t clump = ctx.r3.u32, prop = ctx.r4.u32;
    // Each actor has a record of its own about it: take it out of both lists, and delete it
    for (uint32_t handle = Load32(TlsElement(ctx, tls::kProps, prop, 196) + 32); handle != kNone;)
    {
        uint32_t reference = TlsElement(ctx, tls::kPropReferences, handle, 60), next = Load32(reference + 44);
        Call(ctx, base, actor_prop_unlink, reference);
        Call(ctx, base, prop_link_unlink, reference);
        uint32_t state = Load32(reference + 20);
        // It can have a tracking record too
        if (state != kNone)
            Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kTrackings), state);
        Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kPropReferences), handle);
        handle = next;
    }
    // Find what points at the prop, and let that point at the next one
    for (uint32_t link = clump + 28; Load32(link) != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kProps, Load32(link), 196);
        if ((Load32(link) & 0xFFFF) == (prop & 0xFFFF))
        {
            Store32(link, Load32(element + 28));
            break;
        }
        link = element + 28;
    }
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kProps), prop);
})

// Takes a piece of memory from a heap.
//   In:  r3 heap {+40 size, +48 first, +52 last, +61 fast, +63 guarded}; r4 size
//   Out: r3 = the piece, or what sub_822862B8 finds
// (name unconfirmed)
H3_REPLACE_INT(82286430, heap_block_allocate, {
    uint32_t heap = ctx.r3.u32, size = ctx.r4.u32;
    // The fast ways: behind the piece that was last freed...
    if (Load8(heap + 61) != 0)
    {
        uint32_t block = Call(ctx, base, heap_allocate_after_gap, heap, size);
        if (block != 0)
            return block;
        // ... or in front of all others
        uint32_t last = Load32(heap + 52), first = Load32(heap + 48), start = first != 0 ? heap + first : 0u;
        uint32_t end = last != 0 ? heap + last - (Load8(heap + 63) != 0 ? 16 : 0) : Load32(heap + 40) + start;
        // Is there enough room?
        if (start + size <= end)
        {
            block = Call(ctx, base, offset_list_insert, heap, start, size, 0u, 0u, last != 0 ? heap + last : 0u, 0u);
            if (block != 0)
                return block;
        }
    }
    // Otherwise search through all pieces
    return Call(ctx, base, heap_allocate_at_end, heap, size);
})

// Plays the events (footsteps, sounds) of an animation channel for a step, forward or back.
//   In:  r3 channel; r4 what to call for each event; r6 the last frame, r7 the first; r8 to r10 passed on; f1 step;
//        one more argument on the stack
//   Out: r3 is what the last function left, or the channel
// (name unconfirmed)
H3_REPLACE_INT(822FDB00, animation_channel_play, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, events = ctx.r4.u32, forward = ctx.r6.u32, back = ctx.r7.u32, a = ctx.r8.u32, b = ctx.r9.u32, c = ctx.r10.u32;
    // The last argument is on the caller's stack
    uint32_t out = Load32(ctx.r1.u32 + 92);
    double step = ctx.f1.f64, none = Real(0x8202251C);  // 0.0
    // Nothing plays
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return channel;
    uint32_t frames = forward;
    // Not forward
    if (!(step > Real(0x8202490C)))  // the same + 9200
    {
        if (!(step < Real(0x8273A1C4)))
            return channel;
        // Backward: turn the sign around
        step = ppc::Neg(step);
        if (!(step > none))
            step = none;
        frames = back;
    }
    GuestFrame frame(ctx, base, 48);
    // The function has more arguments than registers; the rest go over the stack
    Store8(frame.Address(23), 0);  // stack arguments
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), out);
    ctx.f1.f64 = Single(double(int32_t(frames)));
    ctx.f2.f64 = step;
    return Call(ctx, base, animation_frames_play, channel, Load32(channel + 8), events, events, frames, a, b, c);
})

// Plays animation 124 of a vehicle or creature from a certain frame: a pose for each speed, say. See
// PlaySeatAnimation.
//   In:  r3 state {+0 the animation, +12 frame}; r4 object; r6 bones; r7 channel; r8 1 to look the animation up
//        again
//   Out: r3 is what the last function left, or the state
// (name unconfirmed)
H3_REPLACE_INT(82373A70, unit_seat_animation_play, {
    return PlaySeatAnimation(ctx, base, animation_find, object_play_animation, animation_advance, 0, 12);
})

// The same for another kind of vehicle, whose state is laid out differently.
//   In:  r3 state {+24 frame, +28 the animation}; r4 object; r6 bones; r7 channel; r8 1 to look the animation up
//        again
//   Out: r3 is what the last function left, or the state
// (name unconfirmed)
H3_REPLACE_INT(82372388, unit_seat_animation_play2, {
    return PlaySeatAnimation(ctx, base, animation_find, object_play_animation, animation_advance, 28, 24);
})

// Gives where a part of an effect is, and how it is turned.
//   In:  r3 effect {+48 object, +66 in first person, +67 which player}; r4 place {+2 bone, +12 matrix}; r5 where to
//        put it; r6 1 when first person counts
//   Out: r3 = the matrix' address
// (name unconfirmed)
H3_REPLACE_INT(82236150, effect_location_get_matrix, {
    uint32_t system = ctx.r3.u32, location = ctx.r4.u32, out = ctx.r5.u32, marker = Load16(location + 2), object = Load32(system + 48);
    // It isn't attached to anything: it is where it is
    if (marker == 0xFFFF || object == kNone)
        return location + 12;
    GuestFrame frame(ctx, base, 80);
    uint32_t matrix = frame.Address(0);
    // On the first-person weapon (flag 0x8000; 0x7FFF is the bone's number): take the bone from there
    if (True(ctx.r6.u32) && (marker & 0x8000) != 0 && Load8(system + 66) != 0)
    {
        uint32_t user = uint32_t(int32_t(int8_t(Load8(system + 67))));
        uint32_t weapon = Call(ctx, base, first_person_weapon_find, user, object);
        uint32_t nodes = objects::TlsSlot(ctx, tls::kFirstPersonWeapons) + user * 9264 + weapon * 4540 + 1188;
        Call(ctx, base, memory_copy, matrix, nodes + (marker & 0x7FFF) * 52, 52u);
    }
    // Otherwise from the object
    else
        Call(ctx, base, effect_get_node_matrix, system, marker, matrix);
    // Its own matrix, seen from the bone
    Call(ctx, base, matrix4x3_multiply, matrix, location + 12, out);
    return out;
})

// For scripts: makes a list of all objects that belong to some AI (a squad, an actor...).
//   In:  r3 which AI, or NONE
//   Out: r3 = the list, or NONE
// (name unconfirmed)
H3_REPLACE_INT(825065E0, ai_reference_get_object_list, {
    uint32_t reference = ctx.r3.u32;
    if (reference == kNone)
        return kNone;
    uint32_t list = Call(ctx, base, object_list_new);
    if (list == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 96);
    // Set up a cursor over its actors, on the stack
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, reference, iterator);
    for (uint32_t actor = Call(ctx, base, squad_actors_iterator_next, iterator); actor != 0; actor = Call(ctx, base,
        squad_actors_iterator_next, iterator))
    {
        // The actor's body
        if (Load32(actor + 20) != kNone)
            Call(ctx, base, object_list_link_new, list, Load32(actor + 20));
        if (Load32(actor + 24) == kNone)
            continue;
        // A swarm has many bodies, and each knows the next one
        for (uint32_t object = Load32(TlsElement(ctx, tls::kSwarms, Load32(actor + 24), 52) + 24); object != kNone;)
        {
            uint32_t data = Data(ctx, object), next = kNone;
            // +374 says where the part about the swarm is in the object's data
            if (Load32(data + 368) == 0)
            {
                uint32_t part = data + uint32_t(Short(data + 374));
                if (part != 0)
                    next = Load32(part + 12);
            }
            // Put this one on the list
            Call(ctx, base, object_list_link_new, list, object);
            object = next;
        }
    }
    return list;
})

// Whether an actor can hear or see something at another place. First a quick test: can its area be seen from there?
//   In:  r3 actor; r4 the other; r5 which areas are in view, or 0; r6 from where; r7 and r8 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251BB48, actor_has_line_of_sight, {
    uint32_t handle = ctx.r3.u32, other = ctx.r4.u32, clusters = ctx.r5.u32, from = ctx.r6.u32, a = ctx.r7.u32, b = ctx.r8.u32;
    uint32_t actor = Actor(ctx, handle);
    // Not itself, and only an actor that is in the level
    if (handle == other || Load8(actor + 9) == 0 || Load8(actor + 880) == 255)
        return 0;
    if (clusters != 0)
    {
        // The areas (clusters) are a set of bits: 8 words for each BSP
        uint32_t cluster = Load8(actor + 881), word = clusters + uint32_t(int32_t(int8_t(Load8(actor + 880))) * 8 + int32_t(cluster >> 5)) * 4;
        if ((Load32(word) & (1u << (cluster & 31))) == 0)
            return 0;
    }
    GuestFrame frame(ctx, base, 128);
    uint32_t to = frame.Address(16);
    if (!True(Call(ctx, base, actor_damage_or_copy, handle, from, to)))
        return 0;
    ctx.f1.f64 = Real(0x820221FC);  // 1.0
    // How well? 0 is not at all
    return int16_t(Call(ctx, base, actor_can_hear_sound, handle, to, from, a, uint32_t(Load16(b + 2)), 0u, 0u)) >= 1 ? 1u : 0u;
})

// Gives how much a player has done online (for the rank shown beside their name).
//   In:  r3 user, or NONE; r4 where to put five numbers
//   Out: r3 = 1, or 0 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(82211560, user_get_experience, {
    uint32_t user = ctx.r3.u32, out = ctx.r4.u32, player = 0;
    bool known = false;
    if (user != kNone)
    {
        // Find them in the session
        uint32_t index = Call(ctx, base, session_find_local_player, user);
        player = index != kNone ? Call(ctx, base, network_session_get_player, index) : 0u;
        if (player != 0 && Load8(player + 240) != 0)
        {
            // Has their data been read? (State 1 or 2)
            uint32_t controller = uint32_t(Short(kUserPlayer + user * 2512)), save = kNetworkSavesUsers + controller * 2336;
            const uint32_t state = Load32(save + 2328);
            known = controller <= 3 && Load8(save) != 0 && (state == 1 || state == 2);
        }
    }
    // All 0, and no rank
    if (!known)
    {
        Store32(out, 0);
        Store32(out + 4, 0);
        Store32(out + 12, 0);
        Store32(out + 16, 0);
        Store32(out + 8, kNone);
        return 0;
    }
    if (out == 0)
        return 1;
    // The five numbers of the player
    const uint32_t values[] = {Load32(player + 248), Load32(player + 252), Load32(player + 124), Load32(player + 148) + Load32(player + 136),
        Load32(player + 116)};
    for (uint32_t i = 0; i < 5; ++i)
        Store32(out + i * 4, values[i]);
    return 1;
})

// Gives a giant's number with a certain name. Such numbers drive lights, moving parts, and so on.
//   In:  r3 giant; r4 name (a string id); r5 and r8 passed on; r6 where to put it; r7 where to put whether it is on
//   Out: r3 = 1 when there is such a number, else 0
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235E390, giant_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, a = ctx.r5.u32, out = ctx.r6.u32, on = ctx.r7.u32, b = ctx.r8.u32;
    double none = Real(0x8202251C);  // 0.0
    ctx.f1.f64 = none;
    // A giant's knees giving way. Limit it to 0 to 1
    if (name == names::kBuckle)
    {
        Call(ctx, base, giant_get_buckle_value, unit);
        double value = ctx.f1.f64, one = Real(0x820221FC);
        if (value > none)
        {
            if (value >= one)
                value = one;
        }
        else
            value = none;
        // It is on as soon as it is above 0
        StoreFloat(out, value);
        Store8(on, value > none ? 1 : 0);
        return 1;
    }
    uint32_t data = Data(ctx, unit);
    // Anything else is the weapon's in its hand (at +608, which is 152 words)
    int32_t held = int8_t(Load8(data + 602));
    uint32_t weapon = held != -1 ? Load32(data + uint32_t(held + 152) * 4) : kNone;
    return weapon != kNone ? Call(ctx, base, weapon_get_function_value, weapon, name, a, out, on, b) : 0u;
})

// Whether a unit is an Arbiter or Elite that fights on our side, by its model.
//   In:  r3 unit
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82491908, unit_is_elite_player, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    // Not a player, but an actor, and a friend
    if (Load32(data + 380) != kNone || Load32(data + 364) == kNone || True(Call(ctx, base, teams_are_enemies, Load32(data + 376), 1u)))
        return 0;
    // The second kind of player's body in the game's globals
    uint32_t globals = Load32(kGameGlobalsTag);  // the game's globals: values that count for the whole game
    if (globals == 0 || int32_t(Load32(globals + 356)) <= 1)
        return 0;
    uint32_t unit = Load32(Load32(globals + 360) + 128);
    if (unit == kNone)
        return 0;
    uint32_t theirs = Load32(objects::RawTagAddress(unit) + 64), own = Load32(objects::RawTagAddress(Load32(data)) + 64);
    if (theirs == kNone || own == kNone)
        return 0;
    // Do the two use the same model?
    return Load32(objects::RawTagAddress(own) + 12) == Load32(objects::RawTagAddress(theirs) + 12) ? 1u : 0u;
})

// Has an actor that holds a posture say something again and again, with a pause that is different each time.
//   In:  r3 actor; r4 the behavior's state {+36 ticks left, +38 what to say}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "posture")
H3_REPLACE_INT(82547EA8, behavior_posture_decide, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r4.u32, line = Load16(state + 38);
    int32_t ticks = Short(state + 36);
    // Nothing to say
    if (line == 0xFFFF || ticks <= 0)
        return 1;
    Store16(state + 36, uint32_t(ticks - 1));
    if (ticks != 1)
        return 1;
    Call(ctx, base, actor_cry, ctx.r3.u32, line);
    // The next random number; the game's own way to make them (see simulation_state_setters.cpp)
    uint32_t seeds = objects::TlsSlot(ctx, tls::kRandomState), seed = Load32(seeds) * 0x19660D + 0x3C6EF35F;
    Store32(seeds, seed);
    double rate = Single(double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)));
    // Between 1 and 2 times the standard, in ticks
    double share = Single(double(seed >> 16) * Real(0x82000B34) + Real(0x820221FC));  // 1 / 65535; 1.0
    double seconds = Single(share * Real(0x8202A1A4));                              // the same + 29668
    Store16(state + 36, uint32_t(ppc::Fctiwz(Single(seconds * rate + Real(0x82022DC0)))));
    return 1;
})

// Starts a light volume (a ray of light) that belongs to an effect.
//   In:  r3 message {+4 effect, +8 definition, +16 event, +18, +40, +44 values, +56 which part}
//   Out: r3 = the light volume, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82237650, particle_message_start_system, {
    uint32_t message = ctx.r3.u32, stage = Load8(message + 16), owner = Load32(message + 4);
    // From the effect's definition to the event (68 bytes each), and there to the part (96 bytes each)
    uint32_t definition = Load32(objects::RawTagAddress(Load32(message + 8)) + 48) + stage * 68;
    uint32_t entry = Load32(definition + 36) + Load32(message + 56) * 96;
    // The effect is gone: the light volume belongs to nobody
    if (!True(Call(ctx, base, effect_exists, owner)))
        owner = kNone;
    // Start it, with what the message says
    uint32_t started = Call(ctx, base, light_volume_system_new, uint32_t(Load8(entry + 10)), Load32(entry + 28), owner, stage,
        uint32_t(Load16(message + 18)), Load32(message + 8), uint32_t(Load8(entry + 11)));
    Store32(0x82745CD0, started);
    if (started == kNone)
        return started;
    // Now put in the rest
    uint32_t element = TlsElement(ctx, tls::kLightVolumeSystems, started, 44);
    Store32(element + 12, Load32(message + 56));
    StoreFloat(element + 32, Real(message + 40));
    StoreFloat(element + 36, Real(message + 44));
    Store8(element + 27, Load32(message + 52));
    return started;
})

// Works out how a ray of light looks now, point by point.
//   In:  r3 ray {+8 its points, +16 place}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B6760, light_volume_update_profiles, {
    uint32_t trail = ctx.r3.u32, location = TlsElement(ctx, tls::kLightVolumes, Load32(trail + 16), 44);
    GuestFrame frame(ctx, base, 80);
    // Its numbers can depend on others (age, distance...). A record on the stack keeps those that are known
    uint32_t state = frame.Address(0);
    StoreFloat(state + 48, Real(0x8202251C));  // 0.0
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 52, 512);
    Store32(state + 56, Load32(0x828C4428));
    Call(ctx, base, draw_state_set_shader, state, TlsElement(ctx, tls::kLightVolumeSystems, Load32(location + 8), 44));
    // Work out only what has changed
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Call(ctx, base, effect_inputs_update, state, 0u);
    }
    if (trail != Load32(state + 8))
    {
        Store32(state + 8, trail);
        Store32(state + 52, Load32(state + 52) & ~0x30u);
        Call(ctx, base, effect_inputs_update, state, 48u);
    }
    // Then the profile itself
    uint32_t profile = Load32(objects::TlsSlot(ctx, tls::kLightVolumeGpu) + 68) + ((Load32(trail + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, light_volume_draw, profile, state);
})

// Copies the bones of a model for drawing, and moves them along with a matrix if there is one.
//   In:  r3 and r5: kept for later
//        r4 the model
//        r6 the matrix, or 0
//        r7 count: how many
//        r8 nodes: the bones
//        r9 map: which bone goes where, or 0
//        r10 out: where to put them (64 at most)
//   Out: r3 = what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82477868, render_nodes_copy, {
    uint32_t model = ctx.r4.u32, matrix = ctx.r6.u32, count = ctx.r7.u32, nodes = ctx.r8.u32, map = ctx.r9.u32, out = ctx.r10.u32,
        result = ctx.r3.u32;
    Store32(out + 4, result);
    Store32(out, model);
    Store32(out + 8, ctx.r5.u32);
    out += 12;
    // Each bone of this model is another one of the skeleton
    if (map != 0)
    {
        int32_t total = int32_t(Load32(objects::RawTagAddress(model) + 48));
        for (int32_t i = 0; i < total && i < 64; ++i, out += 52)
        {
            uint32_t node = Load32(map + uint32_t(i) * 4);
            if (node == kNone)
                continue;
            result = matrix != 0 ? Call(ctx, base, matrix4x3_multiply, matrix, nodes + node * 52, out) : Call(ctx, base, memory_copy, out,
                nodes + node * 52, 52u);
        }
        return result;
    }
    // No room for more than 64
    if (count > 64)
        count = 64;
    // The bones are in the right order: copy them at once, or move each one
    if (matrix == 0)
        return Call(ctx, base, memory_copy, out, nodes, count * 52);
    for (uint32_t i = 0; i < count; ++i)
        result = Call(ctx, base, matrix4x3_multiply, matrix, nodes + i * 52, out + i * 52);
    return result;
})

// Finds the lines that somebody can say about what has happened: tries all rules for this kind of event.
//   In:  r3 dialogue: the tag with all lines: {.., +32 the rules, 52 bytes each, .., +52 how many kinds of events, +56 for each: its first rule and
//          how many, 2 bytes each}
//        r4 event: what has happened: {(2 bytes) which kind, ..}
//        r5 list: where to put the lines that fit, or 0: only see whether there is one
//        r6 most: how many at most
//        r7 countAt: how many are in the list (2 bytes)
//   Out: r3 = 1 when there is any, else 0
// (name unconfirmed)
H3_REPLACE_INT(82520130, speech_find_rules, {
    const uint32_t dialogue = ctx.r3.u32, event = ctx.r4.u32, list = ctx.r5.u32, most = ctx.r6.u32, countAt = ctx.r7.u32;
    uint32_t any = 0;
    const int32_t kind = Short(event);
    // There is no such kind
    if (kind < 0 || kind >= int32_t(Load32(dialogue + 52)))
    {
        if (countAt != 0)
            Store16(countAt, 0);
        return 0;
    }
    const uint32_t range = Load32(dialogue + 56) + uint32_t(kind) * 4;
    if (Short(range + 2) <= 0)
        return 0;
    for (int32_t i = Short(range); i < Short(range) + Short(range + 2); i = int16_t(i + 1))
    {
        // The list is full
        if (list != 0 && Short(countAt) >= int16_t(most))
            break;
        any |= Call(ctx, base, speech_try_rule, dialogue, event, Load32(dialogue + 32) + uint32_t(i) * 52, list, most, countAt) & 0xFF;
        // One is enough when nobody wants the list
        if (any != 0 && list == 0)
            break;
    }
    return any;
})

// Gives where an effect is, in which direction it points, and how large it is.
//   In:  r3 effect; r4, r5 and r6 where to put them
//   Out: r3 = 1, or 0 when it has no such place
// (name unconfirmed)
H3_REPLACE_INT(8223B668, effect_system_get_location, {
    uint32_t position = ctx.r4.u32, direction = ctx.r5.u32, scale = ctx.r6.u32, system = TlsElement(ctx, tls::kEffects, ctx.r3.u32, 156);
    if (system == 0)
        return 0;
    uint32_t definition = objects::RawTagAddress(Load32(system + 8));
    // The definition says which of its places counts
    int32_t index = int8_t(Load8(definition + 72));
    if (index == -1)
        return 0;
    GuestFrame frame(ctx, base, 128);
    // +92 is 23 words
    uint32_t iterator = frame.Address(0);
    Store32(iterator, Load32(system + uint32_t(index + 23) * 4));
    uint32_t location = Call(ctx, base, chain_cursor_next, system, iterator, 0u);
    if (location == 0)
        return 0;
    uint32_t matrix = Call(ctx, base, effect_marker_get_matrix, system, location, frame.Address(16));
    Copy12(position, matrix + 40);
    // The matrix has the direction at +4 and the position at +40
    const uint32_t forward[] = {Load32(matrix + 4), Load32(matrix + 8), Load32(matrix + 12)};
    uint32_t kind = Load8(definition + 73);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(direction + i * 4, forward[i]);
    StoreFloat(scale, kind != 255 ? Real(system + 76) : Real(0x820221FC));  // 1.0
    return 1;
})

// One step of loading data that will be needed soon. The one that is being loaded gets a request, then comes the
// next.
//   In:  r3 loader {+0 all blocks, +24 what is wanted, +76 the present one, +84 done, +92 bytes}; r4 time
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822ABBF8, resource_loader_step, {
    uint32_t loader = ctx.r3.u32, time = ctx.r4.u32, result = loader;
    // Choose the first
    if (Load8(loader + 84) == 0 && Load32(loader + 76) == kNone)
        result = Call(ctx, base, pool_walk_next_unloaded, loader);
    if (Load8(loader + 84) != 0)
        return result;
    GuestFrame frame(ctx, base, 64);
    // A record on the stack for the function that asks for the data
    uint32_t request = frame.Address(0), current = Load32(loader + 76);
    Store32(request + 8, Load32(loader + 48));
    Store32(request, current);
    Store32(request + 12, Load32(loader + 52));
    uint32_t element = Element(Load32(loader), current, 20);
    Store32(request + 4, element);
    uint32_t queue = Load32(loader + 24);
    // It isn't loaded yet, and there is still room for a request
    if (Load8(element + 3) < 2 && int32_t(Load32(queue + 60)) < int32_t(Load32(queue + 32)))
    {
        result = Call(ctx, base, cache_block_request, loader, current, time);
        if (Load8(element + 3) < 2)
        {
            result = Call(ctx, base, data_source_get_size, request);
            Store32(loader + 92, result + Load32(loader + 92));
        }
    }
    // It is on its way: wait
    else if (Load8(element + 3) < 3)
        return result;
    return Call(ctx, base, pool_walk_next_unloaded, loader);
})
