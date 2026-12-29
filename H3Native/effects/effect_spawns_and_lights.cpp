// Effects, decals, sounds and lights (docs/ROADMAP.md 6.4).
//
// Effects creating their beams and contrails, decals queued and deleted, screen effects, sound sources and lights;
// also reading an animation channel's length and movement.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E1DA0, animation_state_offset_get);  // animation_state_offset_get
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F7848, data_array_new_in_range);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(8210DC58, reference_record_release_list);
H3_GAME_FUNCTION(82129F90, sound_cache_entry_lock);
H3_GAME_FUNCTION(82145B68, particle_gpu_row_new_if_room);
H3_GAME_FUNCTION(821F7A30, counted_sound_use_add);
H3_GAME_FUNCTION(8222D3A0, particle_vertex_buffer_get);
H3_GAME_FUNCTION(8222D3F0, particle_state_buffer_get);
H3_GAME_FUNCTION(8222D758, cluster_iterator_next_cluster);
H3_GAME_FUNCTION(82230060, distance_fade_get);
H3_GAME_FUNCTION(82232C40, contrail_try_and_get);
H3_GAME_FUNCTION(82235DA0, effect_place_get_matrix);
H3_GAME_FUNCTION(82237028, animation_chain_begin);
H3_GAME_FUNCTION(8223B178, effect_exists);
H3_GAME_FUNCTION(8223D658, screen_effect_follow);
H3_GAME_FUNCTION(8223E610, damage_response_start_for_user);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(822B3A00, effect_parameters_evaluate_two);
H3_GAME_FUNCTION(822B4840, contrail_system_new_if_room);
H3_GAME_FUNCTION(822B5630, particle_begin);
H3_GAME_FUNCTION(822B5830, contrail_add_profile);
H3_GAME_FUNCTION(822B5E68, contrail_profile_new_random);
H3_GAME_FUNCTION(822B6B58, beam_system_new_if_room);
H3_GAME_FUNCTION(822B7830, beam_property_evaluate);
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);  // animation_channel_get_length_seconds
H3_GAME_FUNCTION(82300598, script_values_refresh);
H3_GAME_FUNCTION(82333DA8, light_set_flag_2);
H3_GAME_FUNCTION(8245D2D8, light_get_shader_constants);
H3_GAME_FUNCTION(824616A0, contrail_point_send);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8222F760, decal_system_delete);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::DatumTryAndGet;
    using h3::native::GuestFunction;

    // Creates one beam or contrail for an effect: finds its definition in the effect's tag and calls `spawn`.
    // The spawn record: +4 effect handle, +8 effect tag, +16 which event (68-byte blocks at tag +48), +18
    // location, then from +24 the particle's own data (+32 there picks the definition, 96 bytes each).
    // The effect goes along as the owner only while it still exists (sub_8223B178); it spawns either way.
    struct Spawned
    {
        uint32_t handle, record, entry;
    };

    Spawned SpawnSystem(PPCContext& ctx, uint8_t* base, uint32_t record, GuestFunction spawn)
    {
        GuestFrame frame(ctx, base, 32);
        // Find the definition in the effect's tag: first the event, then the part of it
        uint32_t extra = record + 24, block = Load8(record + 16), owner = Load32(record + 4);
        uint32_t tag = objects::RawTagAddress(Load32(record + 8));
        uint32_t entry = Load32(Load32(tag + 48) + block * 68 + 36) + Load32(extra + 32) * 96;
        // sub_8223B178 only decides whether the owner goes along (r5: it when true, else NONE); the marker spawns
        // either way.
        uint32_t known = Call(ctx, base, effect_exists, owner);
        // Which tag to make it from
        uint32_t marker = Load32(entry + 28);
        Store32(frame.Address(0), marker);
        uint32_t handle = Call(ctx, base, spawn, Load8(entry + 10), marker, True(known) ? owner : kNone, block & 0xFF,
            Load16(record + 18), Load32(record + 8), Load8(entry + 11), marker);
        return { handle, extra, entry };
    }

    // An object's entry in the object table (16 bytes): +0 its salt, +3 its type, +12 where its data is
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // An object's data from its handle (the same as ObjectOf).
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// Makes every part of an object forget the thing that is removed: goes through what touches the object (object_contact_iterator_next) and
// empties one number in each entry.
//   In:  r3 record: {.., +8 the object, .., +16 a handle of its own}
//   Out: r3 is what the last function leaves. +4 of each entry (68 bytes, in the object's physics) = kNone; +16 of the record = kNone
// (name unconfirmed)
H3_REPLACE_INT(82255D70, body_forget_impacts, {
    uint32_t effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Set up the cursor over all frame events of the object
    uint32_t walk = frame.Address(0);
    Store16(walk + 10, 0xFFFF);
    Store32(walk + 4, Load32(effect + 8));
    Store16(walk + 8, 0);
    Store8(walk, 0);
    Call(ctx, base, object_contact_iterator_next, walk);
    uint32_t more = Call(ctx, base, object_contact_iterator_is_valid, walk);
    while (True(more))
    {
        // The object's physics record (144 bytes), then the body (72 bytes) and the entry in it (68 bytes)
        uint32_t models = Load32(kPhysicsBodies);  // the physics bodies, 144 bytes each
        uint32_t object = ObjectOf(ctx, Load32(walk + 4));
        int32_t part = int16_t(Load16(walk + 8)), slot = int16_t(Load16(walk + 10));
        uint32_t model = Load32(models + 68) + (Load32(object + 160) & 0xFFFF) * 144;
        uint32_t parts = Load32(Load32(model + 32) + uint32_t(part) * 72) + uint32_t(slot) * 68;
        // Forget the handle
        Store32(parts + 4, kNone);
        Call(ctx, base, object_contact_iterator_next, walk);
        more = Call(ctx, base, object_contact_iterator_is_valid, walk);
    }
    // And forget our own
    if (Load32(effect + 16) != kNone)
        Store32(effect + 16, kNone);
    return more;
})

// Reserves one entry in a pool that stores its entries in chunks of 16. Uses the pool's current chunk while it has
// room, else makes a new one. The chunk remembers the latest time any of its entries needs.
//   In:  r3 pool {+16 current chunk, +20 how many entries}; r4 key for a new chunk; f1 time
//   Out: r3 = the entry's index over all chunks, or NONE when there is no room
// (name unconfirmed)
H3_REPLACE_INT(82145A70, chunk_pool_add_entry, {
    uint32_t pool = ctx.r3.u32, other = ctx.r4.u32;
    double time = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    // Is there room in the chunk we are filling? A chunk holds 16 entries
    uint32_t handle = Load32(pool + 16), block = 0;
    if (handle != kNone)
    {
        block = Load32(objects::TlsSlot(ctx, tls::kParticleGpuRows) + 68) + (handle & 0xFFFF) * 20;
        if (block != 0 && Load8(block + 14) >= 16)
            block = 0;
    }
    // No: get a new one
    if (block == 0)
    {
        handle = Call(ctx, base, particle_gpu_row_new_if_room, other, handle);
        if (handle == kNone)
            return kNone;
        Store32(pool + 16, handle);
        block = Load32(objects::TlsSlot(ctx, tls::kParticleGpuRows) + 68) + (handle & 0xFFFF) * 20;
    }
    // The chunk has to live as long as the entry that needs it longest
    double latest = Real(block + 16);
    if (!(latest > time))
        latest = time;
    // One more entry, in the chunk and in the pool
    uint32_t count = Load8(block + 14);
    StoreFloat(block + 16, latest);
    Store8(block + 14, count + 1);
    Store16(pool + 20, Load16(pool + 20) + 1);
    // The chunk's number times 16, plus the place in it. (The original counts backwards from the end of the chunk)
    return ((Load16(block + 12) + 1) << 4) - Load8(block + 14);
})

// Creates a beam for an effect and fills in what the effect decides.
//   In:  r3 spawn record (see SpawnSystem above)
//   Out: r3 = the beam's handle or NONE, also kept at 0x82745CD4; the beam's +12, +27, +32, +36
// (name unconfirmed)
H3_REPLACE_INT(822379D8, effect_spawn_beam, {
    Spawned spawned = SpawnSystem(ctx, base, ctx.r3.u32, beam_system_new_if_room);
    // There was no room
    if (spawned.handle == kNone)
    {
        Store32(0x82745CD4, kNone);
        return spawned.handle;
    }
    uint32_t extra = spawned.record, first = Load32(extra + 32);
    Store32(0x82745CD4, spawned.handle);
    // Fill in what the effect knows and the beam doesn't
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kBeamSystems) + 68) + (spawned.handle & 0xFFFF) * 44;
    Store32(entry + 12, first);
    Store32(entry + 32, Load32(extra + 16));
    Store32(entry + 36, Load32(extra + 20));
    Store8(entry + 27, Load32(extra + 28));
    return spawned.handle;
})

// Creates a contrail (a trail behind something moving) for an effect; like effect_spawn_beam.
//   In:  r3 spawn record (see SpawnSystem above)
//   Out: r3 = the contrail's handle or NONE, also kept at 0x82745CCC; its +12, +20, +31, +36, +40
// (name unconfirmed)
H3_REPLACE_INT(82236EF8, effect_spawn_contrail, {
    Spawned spawned = SpawnSystem(ctx, base, ctx.r3.u32, contrail_system_new_if_room);
    // There was no room
    if (spawned.handle == kNone)
    {
        Store32(0x82745CCC, kNone);
        return spawned.handle;
    }
    uint32_t extra = spawned.record;
    Store32(0x82745CCC, spawned.handle);
    uint32_t first = Load32(extra + 32);
    // Fill in what the effect knows and the contrail doesn't
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kContrailSystems) + 68) + (spawned.handle & 0xFFFF) * 48;
    Store32(entry + 12, first);
    Store32(entry + 20, uint32_t(ppc::Fctiwz(Real(extra + 12))));
    Store32(entry + 36, Load32(extra + 16));
    Store32(entry + 40, Load32(extra + 20));
    Store8(entry + 31, Load32(extra + 28));
    return spawned.handle;
})

// Queues a decal to be drawn in this frame, unless it has faded out completely.
// Its strength is how much of its fade-in has passed (0 to 1) times its fade by distance (distance_fade_get).
//   In:  r3 decal part {+4 which definition, +8 decal system, +32 start, +36 now, +40 length}
//   Out: the part added to the list of its render pass; r3 = its decal system
// (name unconfirmed)
H3_REPLACE_INT(8216E5F8, decal_queue_for_draw, {
    uint32_t decal = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    double fade;
    // The decal system it belongs to (80 bytes each)
    uint32_t element = Load32(objects::TlsSlot(ctx, tls::kDecalSystems) + 68) + (Load32(decal + 8) & 0xFFFF) * 80;
    double zero = Real(kZero);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How much of its time has passed, from 0 to 1
        double start = Real(decal + 32), span = Single(Real(decal + 36) - start), one = Real(kOne);
        double inverse = Single(one / Real(decal + 40));
        fade = zero;
        bool full = false;
        if (Single(inverse * span) > zero && !(Single(span * inverse) < one))
        {
            fade = one;
            full = true;
        }
        if (!full && Single(inverse * span) > zero)
            fade = Single(inverse * span);
    }
    // And how much is left of it at this distance (comes back in f1)
    uint32_t r3 = Call(ctx, base, distance_fade_get, element);
    double weight;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        weight = Single(ctx.f1.f64 * fade);
    }
    // Nothing to see: don't draw it
    if (!(weight > zero))  // "Not a number" (NaN) has to go the same way here as on the console
        return r3;
    uint32_t tag = objects::RawTagAddress(Load32(element + 4));
    // Which pass it is drawn in is in its definition
    uint32_t pass = Load32(Load32(tag + 24) + Load32(decal + 4) * 116 + 104);
    // There are two sets of lists: one for decals in a cluster, with room for 448 in each pass, and one for the
    // others with room for 256
    uint32_t counts, lists, slot;
    if ((Load32(element + 12) & 1) != 0)
    {
        slot = pass * 448;
        counts = kDecalViewCounts;
        lists = 0x828C29D8;  // + 10712
    }
    else
    {
        slot = pass << 8;
        counts = kDecalViewCountsSecond;  // + 16352
        lists = 0x828C37E0;  // + 14304
    }
    // Put it at the end of its list
    uint32_t count = Load32(counts + pass * 4);
    Store32(counts + pass * 4, count + 1);
    Store32(lists + (slot + count) * 4, decal);
    return r3;
})

// Asks a running effect to stop. An effect that doesn't exist any more is left alone. Its long sound is told to stop, too.
//   In:  r3 effect handle
//        r4 (byte) whether to set flag 8 (stop at once, it seems)
//   Out: r3 = the handle, or what effect_mark_stopping leaves. Flag 2 of the effect is on and its +12 = kNone; an effect without flag 1 is
//        ended here (effect_mark_stopping)
// (name unconfirmed)
H3_REPLACE_INT(822345B0, effect_stop, {
    uint32_t handle = ctx.r3.u32, array = objects::TlsSlot(ctx, tls::kEffects);
    // Not a handle, or past the last place ever used
    if (handle == 0xFFFFFFFF || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
        return handle;
    uint32_t effect = Load32(array + 68) + Load32(array + 36) * (handle & 0xFFFF);
    // The upper half of the handle has to be the same as the effect's salt, or it was deleted since
    int32_t salt = int16_t(Load16(effect));
    if (salt == 0 || salt != (int32_t(handle) >> 16))
        return handle;
    // Its looping sound: flag 2 tells it to stop
    uint32_t light = Load32(effect + 12);
    if (light != 0xFFFFFFFF)
    {
        uint32_t element = Load32(objects::TlsSlot(ctx, tls::kLoopingSounds) + 68) + (light & 0xFFFF) * 28;
        Store16(element + 4, Load16(element + 4) | 2);
        Store32(effect + 12, 0xFFFFFFFF);
    }
    // Flag 2 tells the effect to stop
    uint32_t flags = Load32(effect + 4) | 2;
    Store32(effect + 4, flags);
    // Flag 1 isn't on: end it here
    if ((flags & 1) == 0)
        return Call(ctx, base, effect_mark_stopping, handle, 1u);
    // Otherwise it is ended later. Flag 8 says how
    if ((ctx.r4.u32 & 0xFF) != 0)
        Store32(effect + 4, Load32(effect + 4) | 8);
    else
        Store32(effect + 4, Load32(effect + 4) & ~8u);
    return handle;
})

// Starts a screen effect (a flash, blur or shake of the whole picture) at a point or on an object.
//   In:  r3 definition; r4 object to follow, or kNone; r5 marker on it; r6 position
//   Out: r3 = the new effect's handle, or kNone when the table is full. With an object, r3 is what screen_effect_follow
//        returned after placing it
// (name unconfirmed)
H3_REPLACE_INT(8223D748, screen_effect_new, {
    uint32_t owner = ctx.r3.u32, object = ctx.r4.u32, kind = ctx.r5.u32, point = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // Take a free place in the table of effects over the whole picture
    uint32_t handle = Call(ctx, base, datum_new, objects::TlsSlot(ctx, tls::kScreenEffects));
    if (handle == 0xFFFFFFFF)
        return handle;
    uint32_t impact = Element(objects::TlsSlot(ctx, tls::kScreenEffects), handle, 44);
    Store32(impact + 4, owner);
    // At a point that doesn't move
    if (object == 0xFFFFFFFF)
    {
        Store8(impact + 2, 0);
        Copy(impact + 12, point, 12);
        StoreFloat(impact + 8, Real(kZero));
        return handle;
    }
    // On an object: remember which one, which node of it, and where on that. Then work out where that is now
    Store32(impact + 24, object);
    Store16(impact + 28, kind);
    Store8(impact + 2, 1);
    Copy(impact + 32, point, 12);
    uint32_t result = Call(ctx, base, screen_effect_follow, impact);
    StoreFloat(impact + 8, Real(kZero));
    return result;
})

// Takes ownership of a sound source and makes sure its sound is loaded.
//   In:  r3 handle; r4 source {+0 flags, +92 cache entry, +96 callback, +140 owner, +144 old callback}
//   Out: the source gets the callback 0x82036084 and flag 32; its slot (table at 0x827E3654) +8 = the cache
//        entry: one more use of the one it has (flag 16), else a new one locked. r3 = that entry
// (name unconfirmed)
H3_REPLACE_INT(821FA918, sound_source_attach, {
    uint32_t handle = ctx.r3.u32, source = ctx.r4.u32;
    // The entry for this handle (20 bytes)
    uint32_t slot = Load32(Load32(kPendingSounds) + 68) + (handle & 0xFFFF) * 20;  // the sounds that wait, 20 bytes each
    // Flag 32: somebody owns it already. Keep that one's callback, to call it as well
    bool owned = (Load32(source) & 0x20) != 0;
    Store16(source + 148, 48);
    if (owned)
        Store32(source + 144, Load32(source + 96));
    else
    {
        Store16(slot + 4, Load16(slot + 4) | 8);
        Store32(source + 144, 0);
    }
    Store32(source + 140, handle);
    uint32_t flags = Load32(source) | 32;
    // Now our function is called when something happens to the sound
    Store32(source + 96, 0x82036084);
    Store32(source, flags);
    GuestFrame frame(ctx, base, 32);
    // The sound is in the cache already: count one more use
    if ((flags & 0x10) != 0)
    {
        uint32_t result = Call(ctx, base, counted_sound_use_add, Load32(source + 92));
        Store32(slot + 8, result);
        return result;
    }
    // Otherwise get it into the cache. 16384 marks this kind of handle
    uint32_t key = handle | 16384;
    uint32_t result = Call(ctx, base, sound_cache_entry_lock, key);
    Store32(slot + 8, result);
    if (result != 0xFFFFFFFF)
    {
        Store32(source + 92, key);
        Store32(source, Load32(source) | 16);
    }
    return result;
})

// Stores a new timed event in the oldest of four slots.
//   In:  r3 four slots of 112 bytes; r4 position; r6 what it is (s16); r10 four words, colour perhaps; f1 how long,
//        in seconds; f2 to f4 stored as they are
//   Out: r3 = the slot +44: position, +16 start, +12 end (both in ticks), +20, +24, +32, +36, +40 the rest
// (name unconfirmed: the HUD's code calls it; damage indicators have four slots like this)
H3_REPLACE_INT(82471800, hud_event_slot_fill, {
    uint32_t slots = ctx.r3.u32, position = ctx.r4.u32, source = ctx.r10.u32;
    // Which of the four slots started first?
    int32_t oldest = int32_t(Load32(slots + 60));
    uint32_t pick = 0;
    for (uint32_t i = 1; i < 4; ++i)
    {
        int32_t time = int32_t(Load32(slots + 60 + i * 112));
        if (time <= oldest)
        {
            pick = i;
            oldest = time;
        }
    }
    // Fill it in
    uint32_t slot = slots + pick * 112, time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // Where it is
    Store32(slot + 44, Load32(position));
    Store32(slot + 48, Load32(position + 4));
    uint32_t third = Load32(position + 8);
    Store16(slot + 64, ctx.r6.u32);
    Store32(slot + 52, third);
    uint32_t now = Load32(time + 12);
    // When it began
    Store32(slot + 60, now);
    // And what the caller has given
    StoreFloat(slot + 68, ctx.f2.f64);
    StoreFloat(slot + 76, ctx.f3.f64);
    StoreFloat(slot + 80, ctx.f4.f64);
    int32_t ticks;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // From seconds to ticks, rounded to the nearest
        double count = Single(double(int16_t(Load16(time + 4))));
        ticks = ppc::Fctiwz(Single(count * ctx.f1.f64 + Real(kHalf)));
    }
    // The original leaves this number on the stack too
    Store32(ctx.r1.u32 - 16, uint32_t(ticks));
    Store32(slot + 56, uint32_t(ticks) + now);
    Copy(slot + 84, source, 16);
    return slot + 44;
})

// Deletes a light, and tells its object whether it still has other lights.
//   In:  r3 light handle; r4 whether to update the object (+80)
//   Out: object flag 64 on when another light is attached to the same object, else off; the light gone; r3 is what
//        datum_delete left
// (name unconfirmed)
H3_REPLACE_INT(82334BE8, light_delete, {
    uint32_t handle = ctx.r3.u32, flag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t light = Load32(objects::TlsSlot(ctx, tls::kLights) + 68) + (handle & 0xFFFF) * 228;
    // Flag 8: it is in the lists of clusters; take it out
    if ((Load16(light + 2) & 8) != 0)
        Call(ctx, base, reference_record_release_list, handle);
    // The object it is attached to
    uint32_t owner = Load32(light + 80);
    if (owner != kNone && (flag & 0xFF) != 0)
    {
        // Set up a cursor over all lights on the stack
        uint32_t current = frame.Address(0), iterator = frame.Address(4);
        Store32(iterator, objects::TlsSlot(ctx, tls::kLights));
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        uint32_t object = ObjectOf(ctx, owner);
        bool shared = false;
        uint32_t other = Call(ctx, base, data_iterator_next, iterator);
        Store32(current, other);
        while (other != 0)
        {
            // Another light of the same object
            if (Load32(iterator + 4) != handle && Load32(other + 80) == Load32(light + 80))
            {
                shared = true;
                break;
            }
            other = Call(ctx, base, data_iterator_next, iterator);
            Store32(current, other);
        }
        // Flag 64 of the object says that it has lights
        uint32_t flags = Load32(object + 4);
        Store32(object + 4, shared ? (flags | 64) : (flags & ~64u));
    }
    Call(ctx, base, light_set_flag_2, handle, 0u);
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kLights), handle);
})

// Keeps a location of an effect at the place where its effect is now.
//   In:  r3 location: {.., +4 the effect, ..}
//        f1 seconds: only handed on to animation_chain_begin
//   Out: r3 is a leftover. The effect's time and place are copied; +4 = kNone when the effect is gone
// (name unconfirmed)
H3_REPLACE_INT(822372A0, effect_location_update, {
    uint32_t location = ctx.r3.u32;
    double seconds = ctx.f1.f64;
    // Does the effect still exist?
    uint32_t effect = DatumTryAndGet(objects::TlsSlot(ctx, tls::kEffects), Load32(location + 4));
    if (effect == 0)
    {
        Store32(location + 4, kNone);
        return location;
    }
    // Is it shown? Some effects are only for one player's screen, and in cinematics all are
    bool shown = Load8(effect + 32) != 255;
    if (!shown)
    {
        uint32_t global = objects::TlsSlot(ctx, tls::kCinematics);
        shown = global != 0 && Load8(global + 5) != 0;
    }
    if (!shown)
        return location;
    // What the effect is on has to exist as well
    uint32_t result = Load32(effect + 68);
    if (result != kNone)
    {
        result = Call(ctx, base, contrail_try_and_get, result);
        if (result == 0)
            return result;
    }
    // Copy from the effect what this place needs
    uint32_t flags = uint32_t(int32_t(int8_t(Load8(effect + 66))) | int32_t(int8_t(Load8(effect + 65))));
    Store32(location + 20, Load32(effect + 124));
    Store32(location + 36, Load32(effect + 76));
    Store32(location + 40, Load32(effect + 80));
    Store8(location + 31, flags);
    ctx.f1.f64 = seconds;
    return Call(ctx, base, animation_chain_begin, effect, location);
})

// Moves an effect's locations to where its parent's markers are now.
//   In:  r3 effect {+8 tag, +68 parent, +92 locations}
//   Out: one location for each marker the tag names
// (name unconfirmed)
H3_REPLACE_INT(82234438, effect_update_marker_locations, {
    uint32_t effect = ctx.r3.u32;
    uint32_t parentHandle = Load32(effect + 68);
    if (parentHandle == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 1152);
    // `at(80)` is the place that is at +80 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    // What the effect is on
    uint32_t parent = Call(ctx, base, contrail_try_and_get, parentHandle);
    if (parent == 0)
        return 0;
    constexpr uint32_t kAxes = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    // Which way it moves; when it doesn't, a direction from the game's data. Build a matrix from that
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(at(80) + i, Load32(parent + 56 + i));
    Call(ctx, base, vector3d_normalize_with_fallback, at(80), kAxes + 80);
    Call(ctx, base, impact_make_effect_places, parent + 44, at(80), kAxes + 28, at(160));
    Store32(at(152), 7);
    Store32(at(156), at(160));
    // Go through all locations that the effect's tag has
    uint32_t definition = objects::RawTagAddress(Load32(effect + 8));
    Store16(at(96), 0xFFFF);
    uint32_t location = at(368);
    for (int32_t i = 0; i < int32_t(Load32(definition + 32)); ++i, location += 112)
    {
        uint32_t handle = Load32(effect + 92 + uint32_t(i) * 4);
        if (handle == kNone)
            continue;
        // Work out where this one is now and copy the matrix (52 bytes)
        uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kEffectLocations) + 68) + ((handle << 6) & 0x003FFFC0);
        Call(ctx, base, effect_place_get_matrix, location, at(96), uint32_t(int32_t(int16_t(i))), 0u);
        Call(ctx, base, memory_copy, entry + 12, location + 4, 52u);
    }
    return Call(ctx, base, effect_parameters_evaluate_two, parent, 0xEF803u, uint32_t(Load8(effect + 24)), uint32_t(Load8(effect + 28)),
        effect + 76, effect + 80);
})

// Gives the next piece of geometry in a series of clusters, each piece only once.
// A piece can belong to several clusters, so a bit for each remembers those already given.
//   In:  r3 iterator
//   Out: r3 = 1 with the piece at +564, or 0 after the last one
// The original calls itself for the next cluster (cluster_iterator_next_cluster); here that is a loop with the same stack.
// (name unconfirmed)
H3_REPLACE_INT(8222D878, cluster_part_iterator_next, {
    uint32_t it = ctx.r3.u32, entry = ctx.r1.u32, result = 0;
    // Do what the original does with the stack when it calls itself: 96 bytes further down, with the old place
    // stored there
    auto push = [&] {
        uint32_t old = ctx.r1.u32;
        ctx.r1.u64 = old - 96;
        Store32(ctx.r1.u32, old);
    };
    for (;;)
    {
        push();  // the original's frame, once per level of its recursion
        // Are there still pieces in this list?
        if (Load32(it + 556) < Load32(it + 552))
        {
            uint32_t list = Load32(it + 36);
            for (;;)
            {
                // The next one. >> 5 finds the word with its bit (32 bits in each), & 31 the bit in it
                uint32_t position = Load32(it + 556), part = Load16(Load32(list + 8) + position * 2);
                Store32(it + 560, part);
                uint32_t word = it + ((part >> 5) + 10) * 4;
                // It wasn't given yet: mark it, and stop looking
                if ((Load32(word) & objects::ShiftBit(part & 31)) == 0)
                {
                    Store32(word, objects::ShiftBit(part & 31) | Load32(word));
                    break;
                }
                // It was: go on with the next one
                Store32(it + 556, position + 1);
                if (!(position + 1 < Load32(it + 552)))
                    break;
            }
        }
        uint32_t position = Load32(it + 556);
        if (position < Load32(it + 552))
        {
            // We have one: this is the answer (120 bytes each)
            uint32_t entries = Load32(Load32(it + 16) + 436);
            Store32(it + 556, position + 1);
            Store32(it + 564, Load32(it + 560) * 120 + entries);
            result = 1;
            break;
        }
        // The list is at its end
        Store32(it + 564, 0);
        Store32(it + 560, kNone);
        Store32(it + 556, 0);
        uint32_t next = Load32(it + 32);
        // The cluster has more lists: go on with the next one
        if (next < Load32(it + 28))
        {
            uint32_t list = Load32(Load32(it + 24) + 56) + next * 16;
            Store32(it + 36, list);
            Store32(it + 32, next + 1);
            Store32(it + 552, Load32(list + 4));
            continue;
        }
        // It doesn't: on to the next cluster
        Store32(it + 32, 0);
        result = Call(ctx, base, cluster_iterator_next_cluster, it);
        break;
    }
    ctx.r1.u64 = entry;
    return result;
})

// Shows the effect of being hurt (a flash, shake or rumble) to the players who control an object.
//   In:  r3 object handle; r4 one user, or NONE for everyone playing it; r5 a damage response tag ('drdf') or a
//        damage effect tag, whose +144 names one (else the game's default); r6, r7, r10, f1, f2 and a byte on the
//        caller's stack passed along
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8223E4B8, damage_response_start_for_users, {
    uint32_t object = ctx.r3.u32, user = ctx.r4.u32, tag = ctx.r5.u32;
    uint32_t r6 = ctx.r6.u32, r7 = ctx.r7.u32, r10 = ctx.r10.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    // Arguments that don't fit in registers are on the caller's stack
    uint32_t flag = Load8(ctx.r1.u32 + 87);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kGroups = kLevelFile + 12304;
    // What kind of tag did we get? Four letters say so
    uint32_t groups = Load32(Load32(kGroups) + 4), instances = Load32(kTagAddresses);
    int32_t group = int16_t(Load16(instances + uint32_t(int32_t(int16_t(tag)) * 8)));
    uint32_t effect;
    if (Load32(groups + uint32_t(group << 4)) == 0x64726466)  // 'drdf'
        effect = tag;
    else
    {
        // A damage effect tag names the response to use; if it doesn't, use the game's default
        effect = Load32(Load32(instances + (tag & 0xFFFF) * 8 + 4) + 144);
        if (effect == kNone)
            effect = Load32(Load32(Load32(kGameGlobalsTag) + 348) + 188);  // the game's globals: values that count for the whole game
    }
    if (effect == kNone)
        return object;
    // Start it for one user. Floats and the byte on the stack are set by hand
    auto create = [&](uint32_t who) {
        Store8(frame.Address(7), flag);
        ctx.r10.u64 = r10;
        ctx.f2.f64 = f2;
        ctx.f1.f64 = f1;
        return Call(ctx, base, damage_response_start_for_user, object, who, effect, r6, r7);
    };
    // Only one was asked for
    if (user != kNone)
        return create(user);
    // Go through all users that belong to the player who controls the object
    uint32_t player = Load32(Data(ctx, object) + 380), result = object;
    for (uint32_t next = kNone;;)
    {
        if (player != kNone)
            next = result = Call(ctx, base, player_next_user_get, player, next);
        if (next == kNone)
            return result;
        result = create(next);
    }
})

// Takes entries for an effect's events, if its kind of effect isn't using too many already.
//   In:  r3 {+0 flags, +20 kind, +44 how many}
//   Out: r3 = the first (linked by +8), or NONE
// (name unconfirmed)
H3_REPLACE_INT(82235450, effect_events_allocate, {
    uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // Flag 9 chooses which of two halves of the table to use, and flag 1 whether one or several are needed
    uint32_t flags = Load32(description);
    uint32_t second = (flags >> 9) & 1, count;
    if ((flags >> 1) & 1)
        count = Load32(description + 44);
    else
        count = Load32(description + 44) != 0 ? 1 : 0;
    uint32_t kind = Load8(description + 20);
    uint32_t pool = objects::TlsSlot(ctx, tls::kEffectCounts) + second * 12;
    uint32_t start = second ? 0u : 320u;
    constexpr uint32_t kUsed = 0x8319A424;  // whether there was still room, for each kind
    // Every kind of effect has a limit in the game's data
    uint32_t limits = Load32(Load32(Load32(kEffectLimits) + 4) + 32);  // how many of each kind of effect there may be
    // Too many already: note that, and give none
    if (Load32(pool + 4) + count > Load32(limits + (kind << 4) + 12))
    {
        Store8(kUsed + kind, 0);
        return kNone;
    }
    uint32_t first = kNone, previous = 0, link = 8;
    // Take one after the other, each in the list behind the one before
    for (int32_t i = 0; i < int32_t(count); ++i)
    {
        uint32_t handle = Call(ctx, base, data_array_new_in_range, objects::TlsSlot(ctx, tls::kEffectEvents), start, 320u, second == 0 ? 1u : 0u);
        Store32(pool + 4, Load32(pool + 4) + 1);
        Store8(kUsed + kind, 1);
        // The first one is the answer; the others go in +8 of the one before
        if (previous == 0)
            first = handle;
        else
            Store32(link, handle);
        // Find the new entry (20 bytes each), and note which one it is; nothing comes after it yet
        uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kEffectEvents) + 68) + (handle & 0xFFFF) * 20;
        previous = entry;
        link = entry + 8;
        Store8(entry + 3, uint32_t(i));
        Store32(entry + 8, kNone);
        Store16(entry + 4, 0);
    }
    return first;
})

// Deletes one decal, and gives back the memory its shape used.
//   In:  r3 decal handle
//   Out: its two buffers freed and the counts ("decal counts") lowered; r3 is what the deletion left
// (name unconfirmed)
H3_REPLACE_INT(822303D0, decal_system_decal_delete, {
    uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t element = TlsElement(ctx, tls::kDecals, handle, 196);
    // There are two sets of counts, depending on flag 1 of its decal system
    auto counters = [&]() {
        uint32_t owner = Load32(objects::TlsSlot(ctx, tls::kDecalSystems) + 68) + (Load32(element + 8) & 0xFFFF) * 80;
        return ((Load32(owner + 12) << 4) & 0x10) + objects::TlsSlot(ctx, tls::kDecalCounts);
    };
    // The first buffer: give it back, and lower the count of bytes
    uint32_t reference = Load32(element + 16);
    if (reference != kNone)
    {
        uint32_t cache = Call(ctx, base, particle_vertex_buffer_get, element);
        Call(ctx, base, cache_delete_entry, Load32(cache + 16), reference, 0u);
        uint32_t size = Load16(element + 24), counter = counters();
        Store32(counter + 8, Load32(counter + 8) - size);
    }
    // The same for the second one
    reference = Load32(element + 20);
    if (reference != kNone)
    {
        uint32_t cache = Call(ctx, base, particle_state_buffer_get, element);
        Call(ctx, base, cache_delete_entry, Load32(cache + 16), reference, 0u);
        uint32_t size = Load16(element + 26), counter = counters();
        Store32(counter + 12, Load32(counter + 12) - size);
    }
    // One decal fewer
    uint32_t counter = counters();
    Store32(counter + 4, Load32(counter + 4) - 1);
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kDecals), handle);
})

// Adds a light to the list the renderer lights the scene with (at most 16).
//   In:  r3 light handle; r6 list {+4148 how many, +4232 the entries}; f1 brightness
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8245D5B8, light_add_to_list, {
    uint32_t list = ctx.r6.u32;
    double scale = ctx.f1.f64;
    GuestFrame frame(ctx, base, 112);
    // `at(128)` is the place that is at +128 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };  // the original's r1 offsets
    uint32_t light = TlsElement(ctx, tls::kLights, ctx.r3.u32, 228);
    uint32_t definition = objects::RawTagAddress(Load32(light + 4));
    ppc::FlushModeOff flushModeOff(ctx);
    // Its colour, times how bright it is now
    StoreFloat(at(128), Single(Real(light + 204) * scale));
    StoreFloat(at(132), Single(Real(light + 208) * scale));
    StoreFloat(at(136), Single(Real(light + 212) * scale));
    constexpr uint32_t kBase = 0x82022DC0;  // 0.5
    double one = Real(kBase - 3012);
    // Shape and range come from the tag
    double f5 = Load16(definition + 4) == 0 ? one : Real(definition + 120);
    double f4 = Real(definition + 116), f3 = Real(definition + 20), f2 = Real(definition + 8), f1 = Real(definition + 112);
    uint32_t count = Load32(list + 4148);
    // Where it is, and which way it shines
    Store32(at(144), Load32(light + 164));
    Store32(at(160), Load32(light + 124));
    Store32(at(148), Load32(light + 168));
    Store32(at(164), Load32(light + 128));
    uint32_t farZ = Load32(light + 172), nearZ = Load32(light + 132);
    // The list is full
    if (int32_t(count) >= 16)
        return ctx.r3.u32;
    // Where the tag doesn't have a value above 0, use a usual one
    double least = Real(kBase - 2212);
    if (!(f2 > least))
        f2 = Real(kBase + 5284);
    if (!(f3 > least))
        f3 = Real(kBase);
    if (!(f4 > least))
        f4 = one;
    Store32(at(88), farZ);
    Store32(list + 4148, count + 1);
    // Two words in one 64-bit register: that is how the original hands over the vectors
    auto pair = [](uint32_t address) { return uint64_t(Load32(address)) << 32 | Load32(address + 4); };
    // The address of the new light, at the end of the list
    ctx.r3.u64 = list + 4232 + count * 80;
    ctx.r4.u64 = pair(at(160));
    ctx.r5.u64 = uint64_t(nearZ) << 32;
    ctx.r6.u64 = pair(at(128));
    ctx.r7.u64 = uint64_t(Load32(at(136))) << 32;
    ctx.r8.u64 = list;
    ctx.r9.u64 = count;
    ctx.r10.u64 = pair(at(144));
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = f3;
    ctx.f4.f64 = f4;
    ctx.f5.f64 = f5;
    // The function is called by hand because "Call" can't hand over such pairs
    Call(ctx, base, light_get_shader_constants);
    return ctx.r3.u32;
})

// Adds a point to a contrail (a trail behind something moving), or moves its newest one along.
//   In:  r3 contrail part {+12 newest point}; r4, r5 and r7 passed along; r6 whether the point stays movable; f1
//   Out: a fixed point's position and time kept for the next one (+44, +56); the point sent to the GPU
// (name unconfirmed)
H3_REPLACE_INT(822B5830, contrail_add_profile, {
    uint32_t layer = ctx.r3.u32, r4 = ctx.r4.u32, r5 = ctx.r5.u32, keep = ctx.r6.u32, r7 = ctx.r7.u32;
    double f1 = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    // The points of contrails are 76 bytes each
    auto piece = [&](uint32_t handle) { return Load32(objects::TlsSlot(ctx, tls::kContrailProfiles) + 68) + (handle & 0xFFFF) * 76; };
    // Is the newest point still movable (flag 1)? Otherwise we need a new one
    uint32_t handle = Load32(layer + 12);
    if (handle == kNone || (Load32(piece(handle) + 8) & 1) == 0)
    {
        handle = Call(ctx, base, contrail_profile_new_random, layer);
        if (handle == kNone)
            return handle;
    }
    uint32_t current = Load32(layer + 12), entry = piece(handle);
    // A new one goes in front of the list
    if (handle != current)
    {
        Store32(entry + 4, current);
        Store32(layer + 12, handle);
    }
    ctx.f1.f64 = f1;
    Call(ctx, base, particle_begin, layer, entry, r5, r7);
    // Flag 1 says whether it stays movable
    bool open = (keep & 0xFF) != 0;
    uint32_t flags = Load32(entry + 8);
    Store32(entry + 8, open ? flags | 1 : flags & ~1u);
    // It is fixed now: the next stretch begins here
    if (!open)
    {
        Store32(layer + 24, Load32(layer + 24) | 2);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(layer + 44 + i, Load32(entry + 28 + i));
        Store32(layer + 56, Load32(entry + 52));
    }
    // Send it to the GPU's copy of the contrail. After that our own point isn't needed any more
    uint32_t owner = Load32(objects::TlsSlot(ctx, tls::kContrailGpu) + 68) + ((Load32(layer + 8) << 4) & 0x000FFFF0);
    Call(ctx, base, contrail_point_send, owner, r4, entry, keep);
    uint32_t result = Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kContrailProfiles), handle);
    Store32(layer + 12, kNone);
    return result;
})

// Adds a stretch of contrail, with extra points where it crosses the ends of its fade.
//   In:  r3 contrail part; r4 to r7 as contrail_add_profile; f1 how long the stretch is
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(822B5990, contrail_add_profiles_split, {
    uint32_t layer = ctx.r3.u32, r4 = ctx.r4.u32, r5 = ctx.r5.u32, keep = ctx.r6.u32, r7 = ctx.r7.u32;
    double length = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    // Flag 2: there is a fixed point before this one
    uint32_t pieceIndex = Load32(layer + 20) & 0xFFFF, split = (Load32(layer + 24) >> 1) & 1;
    // The stretch goes from here to there, measured in time
    double from = Real(layer + 56), to;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        to = Single(from + length);
    }
    // From the part to its contrail, and to the definition in the contrail's tag
    uint32_t piece = Load32(objects::TlsSlot(ctx, tls::kContrails) + 68) + pieceIndex * 96;
    uint32_t owner = Load32(objects::TlsSlot(ctx, tls::kContrailSystems) + 68) + (Load32(piece + 8) & 0xFFFF) * 48;
    uint32_t surface = Load32(objects::RawTagAddress(Load32(owner + 16)) + 4) + Load32(layer + 16) * 620;
    // Add one point, at the time `at`
    auto finish = [&](uint32_t open, double at) {
        {
            ppc::FlushModeOff flushModeOff(ctx);
            ctx.f1.f64 = Single(at - from);
        }
        Call(ctx, base, contrail_add_profile, layer, r4, r5, open, r7);
    };
    // Flag 32 of the definition: the contrail has a fade
    if (split && ((Load16(surface + 300) >> 5) & 1))
    {
        constexpr uint32_t kInset = 0x8202490C;  // 0.0001
        // Where the fade begins. If that is inside our stretch (not right at an end), it gets a point of its own
        double edge = Real(surface + 8);
        bool inside;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            inside = edge > Single(from + Real(kInset)) && edge < Single(to - Real(kInset));
        }
        if (inside)
        {
            finish(0, edge);
            from = edge;
        }
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // The same for where it ends
            edge = Single(Real(surface + 4) + Real(surface + 8));
            inside = edge > Single(from + Real(kInset)) && edge < Single(to - Real(kInset));
        }
        if (inside)
        {
            finish(0, edge);
            from = edge;
        }
    }
    // And the end of the stretch itself
    finish(keep, to);
    return ctx.r3.u32;
})

// Works out how long a beam lasts, and two more of its values, from its definition.
// A value that never changes is only worked out once.
//   In:  r3 beam part {+24, +32 and +36 the values, +28 the result}; r5 state for evaluating them
//   Out: +28 = the length, but no more than what is left of the beam
// (name unconfirmed)
H3_REPLACE_INT(822B7480, beam_update_lengths, {
    uint32_t layer = ctx.r3.u32, state = ctx.r5.u32, result = layer;
    GuestFrame frame(ctx, base, 48);
    // The values that were worked out last are those of another beam: work them out again (0x60 = 96 is two of the
    // flags)
    if (layer != Load32(state + 8))
    {
        uint32_t flags = Load32(state + 60);
        Store32(state + 8, layer);
        Store32(state + 60, flags & ~0x60u);
        result = Call(ctx, base, script_values_refresh, state, 96u);
    }
    // From the part to its beam, and to the definition in the beam's tag
    auto piece = [&]() { return Load32(objects::TlsSlot(ctx, tls::kBeams) + 68) + (Load32(layer + 16) & 0xFFFF) * 48; };
    uint32_t owner = Load32(objects::TlsSlot(ctx, tls::kBeamSystems) + 68) + (Load32(piece() + 8) & 0xFFFF) * 44;
    uint32_t fades = Load32(objects::RawTagAddress(Load32(owner + 16)) + 4) + Load32(layer + 12) * 520;
    // Three values. Each one is worked out if it has never been, or if it changes with time (flag 0x80)
    for (uint32_t i = 0; i < 3; ++i)
    {
        static constexpr uint32_t kTimes[] = { 24, 32, 36 };
        uint32_t time = layer + kTimes[i];
        if (Load32(time) == kNone || (Load8(fades + 132 + i * 32) & 0x80) == 0)
        {
            result = Call(ctx, base, beam_property_evaluate, fades + 104 + i * 32, state);
            StoreFloat(time, ctx.f1.f64);
        }
    }
    // What is left of the beam, if that is a real number and shorter
    uint32_t pieceTime = piece() + 44;
    double value = Real(pieceTime), zero = Real(0x8202251C);  // 0.0
    uint32_t chosen = (value == zero || value > Real(layer + 24)) ? layer + 24 : pieceTime;
    Store32(layer + 28, Load32(chosen));
    return result;
})

// Deletes every decal system in one cluster (a piece of the level) and marks the cluster as having none.
//   In:  r3 cluster reference {+0 which BSP, +1 cluster}
//   Out: the decal systems there deleted; the cluster's bit in 0x82A31558 cleared; r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8222F148, cluster_decals_delete, {
    uint32_t key = ctx.r3.u32;
    // Set up a cursor over all decal systems on the stack
    GuestFrame frame(ctx, base, 32);
    uint32_t current = frame.Address(0), iterator = frame.Address(4);
    Store32(iterator + 8, 0xFFFFFFFF);
    Store32(iterator + 4, 0xFFFFFFFF);
    Store32(iterator, objects::TlsSlot(ctx, tls::kDecalSystems));
    uint32_t member = Call(ctx, base, data_iterator_next, iterator);
    Store32(current, member);
    // Go through all of them
    while (member != 0)
    {
        // Is it in a cluster at all (flag 1), and is it this one? Both numbers are compared at once
        if ((Load32(member + 12) & 1) != 0 && Load16(member + 16) == Load16(key))
            Call(ctx, base, decal_system_delete, Load32(iterator + 4));
        member = Call(ctx, base, data_iterator_next, iterator);
        Store32(current, member);
    }
    // Which bit is the cluster's? 32 bytes for each BSP, >> 5 finds the word in it (32 bits in each), & 31 the bit
    uint32_t group = uint32_t(int32_t(int8_t(Load8(key)))), index = Load8(key + 1);
    uint32_t bits = (group << 5) + kDecalClusters + (index >> 5) * 4;
    Store32(bits, Load32(bits) & ~(1u << (index & 31)));
    return member;
})
