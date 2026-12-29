// Drawing: the particles of smoke, sparks and rain, what the graphics chip is told before it draws, and which rooms, things and objects of
// the level can be seen from the camera.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "render/device_changes.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

PPC_EXTERN_FUNC(__imp__KeBugCheck);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(8209E700, thread_cache_reset);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820B0C08, hash_table_find);
H3_GAME_FUNCTION(820B0C90, hash_table_insert);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(82143E98, vector_slerp);
H3_GAME_FUNCTION(82144688, particle_choose_start);
H3_GAME_FUNCTION(82145528, particle_system_get_particle);
H3_GAME_FUNCTION(82145588, particle_write_for_chip);
H3_GAME_FUNCTION(8214AB60, particles_apply_movers);
H3_GAME_FUNCTION(8214F818, device_update_early_depth_test);
H3_GAME_FUNCTION(8214FA18, device_load_shader_constants);
H3_GAME_FUNCTION(8214FAC8, vertex_shader_make_fit);
H3_GAME_FUNCTION(821545C0, matrix4x3_transform_points);
H3_GAME_FUNCTION(82154F20, visibility_bsp_buffers_new);
H3_GAME_FUNCTION(82155020, cluster_list_insert);
H3_GAME_FUNCTION(821550D0, structure_cluster_get_zone_set_entry);
H3_GAME_FUNCTION(82155718, polygon_clip_to_plane);
H3_GAME_FUNCTION(82156B40, view_test_ball);
H3_GAME_FUNCTION(82156ED0, render_object_get_lod_fraction);
H3_GAME_FUNCTION(821571B0, keyed_word_table_find);
H3_GAME_FUNCTION(82157248, visible_instances_prepare);
H3_GAME_FUNCTION(821591F0, view_add_object_once);
H3_GAME_FUNCTION(8215C180, view_add_object);
H3_GAME_FUNCTION(82162750, render_state_clear_pending);
H3_GAME_FUNCTION(82176600, device_send_vertex_shader);
H3_GAME_FUNCTION(822B0078, list256_add_copy);
H3_GAME_FUNCTION(822B0110, visible_rooms_collect);
H3_GAME_FUNCTION(822B09E0, visibility_merge_cluster_rectangles);
H3_GAME_FUNCTION(822B0EB0, cluster_instances_add);
H3_GAME_FUNCTION(822B0F98, room_find_neighbor_outside);
H3_GAME_FUNCTION(822B13C0, plane_polygon_contains_point);
H3_GAME_FUNCTION(822B3738, effect_parameters_set_short_source);
H3_GAME_FUNCTION(822B37B0, particle_make_effects);
H3_GAME_FUNCTION(82314810, point_pair_record_build);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::render;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // The tables of the particle effects. A system (one smoke cloud, one shower of sparks) can be seen in several places; each place has
    // emitters, which make the particles
    constexpr uint32_t kSystemSize = 88, kPlaceSize = 96, kEmitterSize = 144;
    constexpr uint32_t kParticleSize = 124;
    constexpr uint32_t kFrameSize = 24;  // one for each emitter: the vertices that are drawn {.., +20 how many particles}

    // Bits of a particle (its +2). The lowest three count the ticks until the next search for something in its way
    constexpr uint32_t kWaitMask = 7, kDead = 8, kHasTouched = 16, kIsNew = 32, kRests = 64, kLiesOnGround = 128;

    constexpr uint32_t kSmallGap = 0x820226B4;    // 0.005: how far from a wall a particle is put
    constexpr uint32_t kUpwards = 0x8203AAE4;     // the direction (0, 0, 1)
    constexpr uint32_t kDownwards = 0x8203AB18;   // the direction (0, 0, -1)
    constexpr uint32_t kMinusOne = 0x82032938;

    // The part of an effect's tag that describes this particle system {.., +16 the particle's tag, +24 0: moves with the world, .., +34
    // bits, .., +80 the emitters}
    uint32_t SystemPart(uint32_t system)
    {
        const uint32_t event = Load32(TagData(Load32(system + 12)) + 48) + uint32_t(Load8(system + 16)) * 68;
        return Load32(event + 60) + uint32_t(Load16(system + 10)) * 92;
    }
    // The tag of its particles; 0 if there is none
    uint32_t ParticleTag(uint32_t part)
    {
        const uint32_t tag = Load32(part + 16);
        return tag == kNone ? 0 : TagData(tag);
    }

    // Is a particle still on its way? Not if it is dead, rests, or its time (0 to 1) is over
    bool ParticleMoves(uint32_t particle)
    {
        return (Load16(particle + 2) & (kDead | kRests)) == 0 && !(Real(particle + 16) > Real(kOne));
    }
    void AddBits(uint32_t particle, uint32_t bits) { Store16(particle + 2, Load16(particle + 2) | bits); }

    // place += speed * seconds, for each of the three directions
    void MoveBy(uint32_t place, uint32_t speed, double seconds)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(speed + i) * seconds + Real(place + i)));
    }
}

// Makes one new particle: gives it a place, a speed and random numbers of its own.
//   In:  r3 the emitter {salt, +2 how many particles, .., +8 its newest particle, .., +16 its vertices, .., +96 how it is turned,
//        +132 its place}; r4 what its numbers come from; r5 the system; r6 the emitter's part of the tag {.., +4 shape, +5 bits};
//        r7 where the emitter was before; f1 when it is made (0 the beginning of this step, 1 its end); f2 how long the step is;
//        f3 how much the speed counts
//   Out: r3 is a leftover, which nobody uses. The particle {.., +4 the next one, +8 its emitter, .., +16 age, .., +28 eight random
//        numbers, +44 place, +56 speed, ..}
// (name unconfirmed)
H3_REPLACE_INT(821440C8, particle_make, {
    constexpr uint32_t kIsKept = 2, kIsDrawn = 4;    // bits of the emitter's part
    constexpr uint32_t kFallsOnGround = 8;           // a shape of the emitter
    constexpr uint32_t kSpare = 0x831DB308;          // a particle that is only drawn once, and not kept
    constexpr uint32_t kLargestShort = 0x82000A80;   // 65535
    constexpr uint32_t kWindSize = 156;
    const uint32_t emitter = ctx.r3.u32, inputs = ctx.r4.u32, system = ctx.r5.u32, settings = ctx.r6.u32, from = ctx.r7.u32;
    const double at = ctx.f1.f64, seconds = ctx.f2.f64, speedShare = ctx.f3.f64;
    const uint32_t users = Load8(system + 17), kinds = Load8(settings + 5);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t start = frame.Address(8), way = frame.Address(24), hit = frame.Address(48), record = frame.Address(144);

    uint32_t particle;
    if ((kinds & kIsKept) == 0)
    {
        if ((kinds & kIsDrawn) == 0)
            return emitter;
        particle = kSpare;
    }
    else
    {
        // Take a free one from the table, unless there are too many already for this many players at one screen
        const uint32_t table = TlsSlot(ctx, tls::kParticles), limits = Load32(Load32(Load32(kEffectLimits) + 4) + 492);
        if (Load32(table + 60) + 1 > Load32(limits + (users & 0xFF) * 16 + 12))
            return table;
        const uint32_t handle = Call(ctx, base, datum_new, table);
        if (handle == kNone)
            return handle;
        particle = TlsElement(ctx, tls::kParticles, handle, kParticleSize);
        // Its emitter's handle: which one it is in the table, and its salt
        const int32_t index = int32_t(emitter - Load32(TlsSlot(ctx, tls::kParticleEmitters) + 68)) / int32_t(kEmitterSize);
        Store32(particle + 8, uint32_t(index) | uint32_t(Load16(emitter)) << 16);
        // Put it at the front of the emitter's list
        Store16(emitter + 2, Load16(emitter + 2) + 1);
        Store32(particle + 4, Load32(emitter + 8));
        Store32(emitter + 8, handle);
    }

    const uint32_t part = SystemPart(system);
    for (uint32_t i = 104; i <= 120; i += 4)
        Store32(particle + i, kNone);
    Store32(particle + 12, kNone);
    Store16(particle + 2, kIsNew);
    // One random number is thrown away here, as in the original. What is only seen has a seed of its own
    NextRandom(h3::hooks::LocalRandomSeedAddress());
    StoreFloat(particle + 16, Real(kZero));
    for (uint32_t i = 0; i < 8; ++i)
    {
        const double unit = Single(Single(double(NextRandom(system + 44) >> 16)) * Real(kRandomToUnit));
        Store16(particle + 28 + i * 2, ToWhole(Single(unit * Real(kLargestShort))));
    }
    Store32(particle + 24, Load32(system + 4));

    // From now on the numbers come from this particle. Work out its place and its speed, as if the emitter stood still
    Call(ctx, base, effect_parameters_set_short_source, inputs, particle);
    uint32_t result = Call(ctx, base, particle_choose_start, settings, inputs, particle, emitter, system);
    const uint32_t place = particle + 44, speed = particle + 56;
    double moved[3];
    for (uint32_t i = 0; i < 3; ++i)
        moved[i] = Single(speedShare * Real(place + i * 4));
    const double age = Single(Real(particle + 20) * at);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(place + i * 4, moved[i]);
    StoreFloat(particle + 16, Single(age * seconds + Real(particle + 16)));

    const double left = Single(Real(kOne) - at);
    if (Load16(part + 24) == 0)
    {
        // It is free in the world. Where was the emitter at that moment, between the last place and this one?
        const uint32_t turn = emitter + 96, now = emitter + 132;
        const double x = Single(Real(now) * at + Single(Real(from) * left));
        const double y = Single(Real(from + 4) * left + Single(Real(now + 4) * at));
        const double z = Single(Real(from + 8) * left + Single(Real(now + 8) * at));
        Call(ctx, base, matrix3x3_transform_vector, turn, place, place);
        StoreFloat(place, Single(x + Real(place)));
        StoreFloat(place + 4, Single(y + Real(place + 4)));
        StoreFloat(place + 8, Single(z + Real(place + 8)));
        result = Call(ctx, base, matrix3x3_transform_vector, turn, speed, speed);
        if (Load8(settings + 4) == kFallsOnGround)
        {
            // Rain and the like: search the ground below it, on a line that begins 1 above it and is 1 long
            Store16(hit + 32, kNone);
            Copy(start, place, 12);
            StoreFloat(way, Real(kZero));
            StoreFloat(way + 4, Real(kZero));
            StoreFloat(way + 8, Real(kMinusOne));
            StoreFloat(start + 8, Single(Real(start + 8) + Real(kOne)));
            result = Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestLevelOnly)}, 0u, start, way, kNone, kNone, kNone, hit);
            if (True(result))
            {
                // It lies there, a little above the ground, and its direction is the ground's
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(place + i, Single(Real(hit + 36 + i) * Real(kSmallGap) + Real(hit + 8 + i)));
                Store16(particle + 2, Load16(particle + 2) | kHasTouched | kRests);
                Copy(speed, hit + 36, 12);
            }
            else
                AddBits(particle, kDead);
        }
        // Does the wind move it?
        if ((Load16(part + 34) >> 6 & 1) != 0)
        {
            const uint32_t about = Load32(system + 20);
            const uint32_t wind = about != kNone ? TlsElement(ctx, tls::kEffects, about, kWindSize) + 36 : kZeroVector;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(speed + i, Single(Real(speed + i) + Real(wind + i)));
        }
    }
    else
    {
        // It moves along with the emitter, so only its own way since it was made counts
        const double time = Single(left * seconds);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(place + i * 4, Single(Real(speed + i * 4) * time + moved[i]));
    }

    // Some particles start another effect when they are made
    Store16(record + 36, kNone);
    if ((Load32(ParticleTag(part)) >> 6 & 1) != 0)
    {
        Store16(frame.Address(0), 0);
        Call(ctx, base, point_pair_record_build, record, place, speed, kUpwards, uint32_t(Load16(frame.Address(0))));
        result = Call(ctx, base, particle_make_effects, particle, 0u, Load32(emitter + 8), record, inputs);
    }
    if ((Load8(settings + 5) & kIsDrawn) != 0)
    {
        ctx.f1.f64 = seconds;
        result = Call(ctx, base, particle_write_for_chip, TlsElement(ctx, tls::kParticleGpu, Load32(emitter + 16), kFrameSize), users, particle, 0u,
            0u);
        Store32(particle + 12, result);
    }
    return result;
})

// Moves all particles of one emitter by one step: they get older, faster and slower, turn, come to rest, and disappear.
//   In:  r3 the emitter {.., +2 how many particles, +4 bits, +8 the first one, .., +16 its vertices, +20 its place}; r4 what its numbers
//        come from; f1 how much time has passed
//   Out: r3 = how many particles there are to draw
// (name unconfirmed)
H3_REPLACE_INT(8214A410, particle_emitter_move_particles, {
    constexpr uint32_t kIsPaused = 1, kIsStopped = 2, kIsMoving = 8;  // bits of the emitter
    constexpr uint32_t kSlow = 0x82001094;     // 1/16, the square of a speed: slower ones come to rest
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    const uint32_t emitter = ctx.r3.u32, inputs = ctx.r4.u32;
    const double seconds = ctx.f1.f64;
    const uint32_t place = TlsElement(ctx, tls::kParticleLocations, Load32(emitter + 20), kPlaceSize);
    const uint32_t list = TlsElement(ctx, tls::kParticleGpu, Load32(emitter + 16), kFrameSize);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(place + 20), kSystemSize), part = SystemPart(system);
    const uint32_t emitterBits = Load16(emitter + 4);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const double zero = Real(kZero), one = Real(kOne);

    // Those of an emitter that has stopped may freeze in the air, if the tag says so
    const bool isActive = (emitterBits & kIsPaused) != 0 || (emitterBits & kIsStopped) == 0;
    const bool moves = isActive || (Load16(part + 34) & 1) == 0;
    Store32(frame.Address(0), moves ? 1 : 0);
    if (moves)
    {
        const uint32_t settings = Load32(part + 80) + Load32(emitter + 24) * 752, tag = ParticleTag(part);
        const uint32_t users = Load8(system + 17);
        // What pulls and stops them: gravity, air, walls, swirls
        if (const uint32_t first = Load32(emitter + 8); first != kNone)
        {
            ctx.f1.f64 = seconds;
            Call(ctx, base, particles_apply_movers, settings + 360, system, place, first);
        }

        uint32_t previous = 0, next = kNone;
        for (uint32_t handle = Load32(emitter + 8); handle != kNone; handle = next)
        {
            const uint32_t particle = TlsElement(ctx, tls::kParticles, handle, kParticleSize), speed = particle + 56;
            // Its age goes from 0 to 1; +20 is how much of that is one second
            const double age = Single(Real(particle + 20) * seconds + Real(particle + 16));
            next = Load32(particle + 4);
            StoreFloat(particle + 16, age);
            if (age > one)
                AddBits(particle, kDead);

            if ((Load16(particle + 2) & kDead) == 0 && !(age > one))
            {
                // Something may push it all the time (+112). That is worked out once, or always if it changes
                Call(ctx, base, effect_parameters_set_short_source, inputs, particle);
                const uint32_t push = particle + 112;
                if (Load32(push) == kNone || (Load8(settings + 420) & 0x80) == 0)
                {
                    const uint32_t range = settings + 392, now = frame.Address(8);
                    Call(ctx, base, effect_property_get, range, inputs);
                    Call(ctx, base, vector_slerp, now, range);  // f1 is still how far between its two directions
                    Copy(push, now, 12);
                }
                MoveBy(speed, push, seconds);
            }

            const uint32_t bits = Load16(particle + 2);
            if (ParticleMoves(particle))
            {
                const auto IsSlow = [&] {
                    double square = Single(Real(speed + 4) * Real(speed + 4));
                    square = Single(Real(speed) * Real(speed) + square);
                    return !(Single(Real(speed + 8) * Real(speed + 8) + square) > Real(kSlow));
                };
                if ((bits & kLiesOnGround) != 0 && IsSlow())
                    Store16(particle + 2, bits | kRests);
                else
                {
                    // Move and turn it. One whole turn is 1, and only the part after the point counts
                    const double turned = Single(Real(particle + 68) * seconds + Real(particle + 72));
                    Store16(particle + 2, bits & (0xFFFF & ~kLiesOnGround));
                    MoveBy(particle + 44, speed, seconds);
                    StoreFloat(particle + 72, turned);
                    ctx.f1.f64 = turned;
                    Call(ctx, base, game_floor);
                    StoreFloat(particle + 72, Single(Real(particle + 72) - Single(ctx.f1.f64)));
                }
            }
            else if ((bits & kRests) != 0 && (Load32(tag) & 1) != 0)
                Store16(particle + 2, bits | kDead);  // this kind disappears when it comes to rest

            if ((Load16(particle + 2) & kDead) == 0)
            {
                uint32_t isMoving = 1;
                if ((Load16(particle + 2) & kRests) != 0 && (Load8(settings + 5) & 8) != 0)
                {
                    // It has come to rest and is drawn for the last time: only its direction is kept, almost without a length
                    Call(ctx, base, vector3d_normalize, speed);  // f1: how long it was
                    const uint32_t direction = ctx.f1.f64 > zero ? speed : kDownwards;
                    isMoving = 0;
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(speed + i, Single(Real(direction + i) * Real(kThousandth)));
                    StoreFloat(particle + 68, zero);
                    AddBits(particle, kDead);
                }
                ctx.f1.f64 = seconds;
                Store32(particle + 12, Call(ctx, base, particle_write_for_chip, list, users, particle, 0u, isMoving));
            }

            if ((Load16(particle + 2) & kDead) == 0)
            {
                previous = particle;
                continue;
            }
            // Its end. Some start another effect then
            if ((Load32(ParticleTag(SystemPart(system))) >> 8 & 1) != 0)
            {
                StoreFloat(particle + 16, one);
                Call(ctx, base, effect_parameters_set_short_source, inputs, particle);
                Call(ctx, base, particle_make_effects, particle, 2u, kNone, 0u, inputs);
            }
            // Take it out of the emitter's list
            Store32(particle + 4, kNone);
            Store16(emitter + 2, Load16(emitter + 2) - 1);
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kParticles), handle);
            Store32(previous != 0 ? previous + 4 : emitter + 8, next);
        }
    }

    // Remember whether the game stood still in this step, and whether the particles moved
    const uint32_t settings = TlsSlot(ctx, tls::kCinematics);
    const bool isPaused = settings != 0 && Load8(settings + 5) != 0;
    uint32_t after = isPaused ? Load16(emitter + 4) | kIsPaused : Load16(emitter + 4) & ~kIsPaused;
    after &= ~kIsStopped;
    Store16(emitter + 4, moves ? after | kIsMoving : after & ~kIsMoving);
    return Load16(list + 20);
})

// Lets the particles of an emitter bounce off walls, water and objects. A particle for which nothing is to be found waits some steps.
//   In:  r3 this part of the emitter's settings {.., +8 where its numbers are (at +4: friction, then bounce, 36 bytes each), .., +16 which
//        of them are the same for all particles, one bit each}; r4 the system; r6 the first particle; r8 bits: what stops them;
//        f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214AEE0, particles_bounce, {
    constexpr uint32_t kSteep = 0x82022510;  // 0.8: a flatter ground lets them lie down
    constexpr uint32_t kNumbers = 2, kNumberSize = 36, kUsualInputs = 0x100000;
    constexpr uint32_t kFriction = 0, kBounce = 4;
    const uint32_t settings = ctx.r3.u32, system = ctx.r4.u32, first = ctx.r6.u32, stoppers = ctx.r8.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t what = frame.Address(0), numbers = frame.Address(16), way = frame.Address(40), along = frame.Address(56);
    const uint32_t across = frame.Address(72), hit = frame.Address(96), inputs = frame.Address(192), record = frame.Address(336);
    const uint32_t normal = hit + 36;  // which way the wall faces
    const uint32_t tag = Call(ctx, base, particle_system_get_particle, system), properties = Load32(settings + 8) + 4;
    const double one = Real(kOne);

    // Where the numbers come from: first only from the system
    for (uint32_t i = 116; i <= 128; i += 4)
        Store32(inputs + i, 0);
    StoreFloat(inputs + 80, Real(kZero));
    StoreFloat(numbers + kFriction, Real(kZero));
    StoreFloat(numbers + kBounce, Real(kZero));
    Store32(inputs + 108, Load32(kEffectSources));
    Store32(inputs + 112, kUsualInputs);
    uint32_t result = Call(ctx, base, effect_parameters_set_real_source, inputs, system);
    const auto WorkOut = [&](uint32_t which) {
        result = Call(ctx, base, effect_property_get, properties + which * kNumberSize, inputs);
        StoreFloat(numbers + which * 4, ctx.f1.f64);
    };
    const uint32_t sameForAll = Load32(settings + 16);
    for (uint32_t i = 0; i < kNumbers; ++i)
        if ((sameForAll >> i & 1) != 0)
            WorkOut(i);

    uint32_t next = kNone;
    for (uint32_t handle = first; handle != kNone; handle = next)
    {
        const uint32_t particle = TlsElement(ctx, tls::kParticles, handle, kParticleSize), place = particle + 44, speed = particle + 56;
        const uint32_t bits = Load16(particle + 2);
        next = Load32(particle + 4);
        if (!ParticleMoves(particle))
            continue;
        // The lowest three bits count how many steps it still waits. This is done after a search, too: from 0 it goes on with 7
        const auto WaitOneStep = [&] {
            const uint32_t now = Load16(particle + 2);
            Store16(particle + 2, (now & ~kWaitMask) | ((now - 1) & kWaitMask));
        };
        if ((bits & kWaitMask) != 0)
        {
            WaitOneStep();  // not its turn yet
            continue;
        }
        // What can stop it, in the form that the search wants: two words of bits
        uint32_t kinds = 0x4800, objectKinds = 0;
        if ((stoppers & 2) != 0)
            kinds |= 1 | 8;
        if ((stoppers & 4) != 0)
            kinds |= 2;
        if ((stoppers & 16) != 0)
            objectKinds |= 4;
        if ((stoppers & 8) != 0)
            objectKinds |= 128;
        if ((stoppers & 32) != 0)
            objectKinds |= 2;
        if (objectKinds != 0)
            objectKinds |= 1;
        Store32(what, kinds);
        Store32(what + 4, objectKinds);
        if ((kinds & (1 | 2 | 8)) == 0 && (objectKinds & 1) == 0)
        {
            Store16(particle + 2, bits & ~kHasTouched);  // nothing can
            WaitOneStep();
            continue;
        }
        // Search the way of this step
        const auto SearchNextStep = [&] {
            Store16(particle + 2, (Load16(particle + 2) & ~kWaitMask) | 1);
            WaitOneStep();
        };
        Store16(hit + 32, kNone);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(seconds * Real(speed + i)));
        result = Call(ctx, base, collision_test_vector, Whole{Load64(what)}, 0u, place, way, kNone, kNone, kNone, hit);
        if (!True(result))
        {
            Store16(particle + 2, Load16(particle + 2) & ~kHasTouched);
            SearchNextStep();
            continue;
        }
        if (!(Real(hit + 4) < one))
        {
            SearchNextStep();
            continue;
        }

        // It hits something. Work out the numbers that are different for each particle
        result = Call(ctx, base, effect_parameters_set_short_source, inputs, particle);
        for (uint32_t i = 0; i < kNumbers; ++i)
            if ((Load32(settings + 16) >> i & 1) == 0)
                WorkOut(i);
        const double kept = Single(one - Real(numbers + kFriction));
        Store16(record + 36, kNone);
        // Split the speed: towards the wall, and along it
        Call(ctx, base, vector3d_project, speed, normal, along, across);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(normal + i) * Real(kSmallGap) + Real(hit + 8 + i)));
        result = Call(ctx, base, point_pair_record_build, record, place, speed, normal, uint32_t(Load16(hit + 32)));
        // Friction makes it slower along the wall; the part towards the wall turns round, as far as it bounces
        const double bounce = Real(numbers + kBounce);
        StoreFloat(particle + 68, Single(Real(particle + 68) * kept));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speed + i, Single(Real(across + i) * kept - Single(Real(along + i) * bounce)));

        if ((Load16(particle + 2) & kHasTouched) == 0)
        {
            // The first touch. Some start another effect then
            if (Load16(SystemPart(system) + 30) != 1 && (Load32(tag) >> 7 & 1) != 0)
                result = Call(ctx, base, particle_make_effects, particle, 1u, kNone, record, inputs);
            AddBits(particle, kHasTouched);
        }
        if (Real(normal + 8) > Real(kSteep))
            AddBits(particle, kLiesOnGround);
        else
            Store16(particle + 2, Load16(particle + 2) & ~kLiesOnGround);
        // Some kinds disappear when they touch the level (1 or 3), or water (2)
        const uint32_t touched = Load32(hit);
        if (((touched == 1 || touched == 3) && (Load32(tag) >> 1 & 1) != 0) || (touched == 2 && (Load32(tag) >> 2 & 1) != 0))
            AddBits(particle, kDead);
        SearchNextStep();
    }
    return result;
})

// Sends everything that has changed since the last picture part to the graphics chip, and then draws triangles, lines or points.
//   In:  r3 the device {+0 to +32: one bit for each changed setting, in five groups, .., +48 where the next command goes}; r4 what is
//        drawn: which shape the corners form; r5 the first corner; r6 how many corners
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214EAB8, device_draw_vertices, {
    constexpr uint32_t kShapes = 0x82001D00;  // for each shape {corners of one piece, +4 how many the next piece shares with it}
    constexpr uint32_t kSetFirst = 8450;      // command: the first corner
    constexpr uint32_t kMostAtOnce = 65535;
    const uint32_t device = ctx.r3.u32, shape = ctx.r4.u32;
    uint32_t first = ctx.r5.u32, count = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    SendAllChanges(ctx, base, device);

    // The chip draws 65535 corners at once. More are drawn in several steps
    const uint32_t cornersOfOne = Load32(kShapes + shape * 8), shared = Load32(kShapes + shape * 8 + 4);
    while (true)
    {
        uint32_t at = CommandPlace(ctx, base, device), result = at + 4;
        Store32(at += 4, kSetFirst);
        Store32(at += 4, first);
        // Only whole shapes, and an even number of them, so that the next step begins like this one
        const uint32_t now = count > kMostAtOnce ? (kMostAtOnce / cornersOfOne & ~1u) * cornersOfOne : count;
        Store32(device + 48, PutDraw(ctx, base, device, at, shape, now, result));
        const uint32_t left = count - now;
        if (left == 0)
            return result;
        // Lines and strips go on from the last corners
        first += now - shared;
        count = left + shared;
    }
})

// Tells the graphics chip which shaders to use, when they have changed. (A shader is a small program for the chip: the vertex shader
// places the corners, the pixel shader makes the colors.)
//   In:  r3 the device {.., +12684 the pixel shader or 0, +12688 the vertex shader, ..}; r4 one bit for each changed setting (64 bits)
//   Out: r3 the bits that are left to do, and those that this function has changed (64 bits)
// (name unconfirmed)
H3_REPLACE_INT64(8214F000, device_send_shaders, {
    constexpr uint64_t kEarlyTest = 0x20000, kPixelShader = 0x100000, kVertexShader = 0x80000, kColorMode = 8;
    constexpr uint64_t kColorMask = uint64_t(1) << 56, kProgram = 0x18000, kPixelSent = 0x4000;
    constexpr uint32_t kSetPieces = 0xC0006000, kSetVisible = 0xC0006100;          // commands: for which pieces the next ones count
    constexpr uint32_t kSetOne = 0xC0012D01, kSetTwo = 0xC0022D01;                 // change settings
    constexpr uint32_t kLoadShader = 0xC0012700, kLoadVertexShader = 0xC0012701;   // use this shader
    constexpr uint32_t kDepthOnly = 5, kColorAndDepth = 4;                         // lowest three bits of the color mode
    constexpr uint32_t kInPieces = 0x40, kAlways = 0x80;                           // bits of the device's +10940
    constexpr uint32_t kTwoVersions = 0x20, kAdapted = 0x40, kChecked = 0x10;      // bits of a shader
    constexpr uint32_t kFirstPass = 0x40;                                          // bit of the device's +10942
    constexpr uint32_t kVersionSize = 416;
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    GuestFrame frame(ctx, base, 176);
    const uint32_t control = frame.Address(0);
    if ((changed & kEarlyTest) != 0)
    {
        Call(ctx, base, device_update_early_depth_test, device, Whole{changed});
        changed = ctx.r3.u64;
    }
    const uint32_t vertex = Load32(device + 12688), layout = Load32(device + 11812), pixel = Load32(device + 12684);
    if (vertex == 0)
        return changed;

    const auto SetColorMode = [&](uint32_t mode) { Store32(device + 10580, (Load32(device + 10580) & ~7u) | mode); };
    const auto MasksColors = [&] { return (Load8(device + 10943) & 4) != 0; };
    // The vertex shader can have two versions {+872 its place, .., +880 and +884 how many registers it needs, .., +892 what it hands over}
    uint32_t version = 0, vertexPart = vertex + Load32(vertex + 896) + 872;
    uint32_t pixelPart = 0, pixelControl = 0, pixelControlMore = 0;
    bool differs;  // do the two shaders not agree about what is handed over from one to the other?
    if (pixel == 0)
    {
        // No colors at all, only depths
        if ((Load32(vertex + 872) & kTwoVersions) != 0)
        {
            version = 1;
            vertexPart = vertex + Load32(vertex + 904) + 872;
        }
        if ((Load32(device + 10580) & 7) != kDepthOnly)
        {
            changed |= kVertexShader | kColorMode;
            SetColorMode(kDepthOnly);
            if (MasksColors())
            {
                changed |= kColorMask;
                Store32(device + 10372, Load32(device + 10372) & 0xFFF0FFFF);
            }
        }
        differs = (Load32(vertexPart + 20) & 31) != 0;
    }
    else
    {
        pixelPart = pixel + Load32(pixel + 64) + 40;
        pixelControl = Load32(pixelPart + 8);
        pixelControlMore = Load32(pixelPart + 12);
        if ((pixelControl & 0x70000000) > 0x10000000)
            Store8(device + 10942, Load8(device + 10942) | 8);  // it writes more than one color
        if ((changed & kPixelShader) != 0)
        {
            const uint32_t memory = Load32(pixel + 24);
            Call(ctx, base, device_load_shader_constants, device, pixel + 40, memory);
            uint32_t at = CommandPlace(ctx, base, device);
            changed |= kPixelSent;
            Store32(at += 4, kLoadShader);
            Store32(at += 4, ChipPlace((Load32(pixelPart) + memory) & ~1u) | 1);
            Store32(at += 4, Load32(pixelPart + 4) >> 2);
            Store32(device + 48, at);
            Store32(device + 10536, Load32(pixelPart + 24));
            if ((Load32(device + 10580) & 7) != kColorAndDepth)
            {
                changed |= kVertexShader | kColorMode;
                SetColorMode(kColorAndDepth);
                if (MasksColors())
                {
                    changed |= kColorMask;
                    Store32(device + 10372, Load32(Load32(device + 12432) + 28));
                }
            }
        }
        differs = ((Load32(pixelPart + 20) ^ Load32(vertexPart + 20)) & 0x7FFFF) != 0;
    }
    // Shaders that were made for tests stop the console, unless that is switched off
    if (Load32(device + 13488) == 0
        && ((pixel != 0 && (Load32(pixel + 40) & kChecked) != 0) || (Load32(vertex + 872) & kChecked) != 0))
        Call(ctx, base, __imp__KeBugCheck, 245u);

    // When the picture is drawn in pieces, a first pass over all of it only makes depths. What must be different there? (-1: nothing)
    uint32_t firstMode = kNone, firstMask = kNone, firstControl = kNone, firstControlMore = kNone, firstVersion = kNone;
    uint32_t loadedVersion = kNone;
    const uint32_t mode = Load32(device + 10580), vertexControlMore = Load32(vertexPart + 12);
    Store32(control, Load32(vertexPart + 8));
    uint32_t passMode = mode;
    if ((Load8(device + 10940) & kInPieces) != 0)
    {
        // Without colors, if the pixel shader doesn't decide which points are drawn, nor changes their depth
        const bool needsPixels = pixelPart != 0 && ((Load32(device + 10556) & 8) != 0 || (Load32(pixelPart + 28) & 0x30) != 0);
        if (!needsPixels)
            passMode = (passMode & ~7u) | kDepthOnly;
        if (passMode != Load32(device + 12692) || (changed & kColorMode) != 0)
        {
            changed |= kColorMode;
            firstMode = passMode;
            Store32(device + 12692, passMode);
            if (MasksColors())
            {
                firstMask = Load32(device + 10372);
                if ((passMode & 7) == kDepthOnly)
                    firstMask &= 0xFFF0FFFF;
            }
        }
    }

    const auto LoadConstants = [&] {
        Store8(device + 10942, Load8(device + 10942) & ~kFirstPass);
        Call(ctx, base, device_load_shader_constants, device, vertex + 872, Load32(vertex + 32));
    };
    // Makes a copy of the vertex shader that fits this pixel shader and these vertices
    const auto SendAdapted = [&](uint32_t how) {
        Call(ctx, base, device_send_vertex_shader, device, how, vertex, control, layout, vertexPart, pixelPart, version);
    };
    // Is the shader in its memory made for these vertices already, or can it be changed there?
    const auto Fits = [&](uint32_t which) { return Call(ctx, base, vertex_shader_make_fit, device, vertex, layout, which) != 0; };
    const auto UseFirstPass = [&] {
        Store8(device + 10942, Load8(device + 10942) | kFirstPass);
        firstVersion = 1;
    };
    const bool passDiffers = ((passMode ^ mode) & 7) != 0;
    if ((Load8(device + 10942) & 0x80) != 0 || differs)
    {
        if ((changed & (kPixelShader | kVertexShader)) != 0)
        {
            LoadConstants();
            SendAdapted(differs ? 1 : 0);
        }
    }
    else if ((changed & kVertexShader) != 0)
    {
        LoadConstants();
        const uint32_t bits = vertex + 872;
        if (layout != 0 && (Load32(bits) & kAdapted) == 0)
        {
            if ((Load8(device + 10940) & kAlways) == 0)
            {
                if (Fits(version))
                    loadedVersion = version;
                else
                    SendAdapted(0);
                if (passDiffers && (Load32(bits) & kTwoVersions) != 0 && Fits(1))
                    UseFirstPass();
            }
            else
                SendAdapted(0);
        }
        else
        {
            loadedVersion = version;
            if (passDiffers && (Load32(bits) & kTwoVersions) != 0)
                UseFirstPass();
        }
    }
    if ((changed & (kPixelShader | kVertexShader)) != 0)
    {
        // How many registers both need together
        changed |= kProgram;
        Store32(device + 10532, vertexControlMore | pixelControlMore);
        Store32(device + 10528, Load32(control) | pixelControl);
        if ((Load8(device + 10942) & kFirstPass) != 0)
        {
            const uint32_t second = vertex + Load32(vertex + 904);
            firstControl = Load32(second + 880) | pixelControl;
            firstControlMore = Load32(second + 884) | pixelControlMore;
        }
    }

    uint32_t at = 0;
    const auto Put = [&](std::initializer_list<uint32_t> words) {
        for (const uint32_t word : words)
            Store32(at += 4, word);
    };
    // The command to use one version of the vertex shader. Its memory is in use from now on (+64)
    const auto PutVertexShader = [&](uint32_t command, uint32_t which) {
        const uint32_t part = vertex + Load32(vertex + (which + 112) * 8), own = vertex + which * kVersionSize;
        Put({command, ChipPlace(Load32(part + 872) + Load32(vertex + 32)), Load32(part + 876) >> 2});
        Store32(own + 64, Load32(device + 10908));
    };
    if ((Load8(device + 10940) & kInPieces) == 0)
    {
        if (loadedVersion == kNone)
            return changed;
        at = CommandPlace(ctx, base, device);
        PutVertexShader(kLoadShader, loadedVersion);
        Store32(device + 48, at);
        return changed;
    }
    // In pieces: first the settings of the first pass, or those that are the same for both
    at = CommandPlace(ctx, base, device);
    Put({kSetPieces, 0x15555555, kSetVisible, 0});
    if ((changed & kColorMode) != 0)
    {
        changed &= ~kColorMode;
        Put({0x2208, Load32(device + 10580)});
    }
    if (firstMode != kNone)
        Put({kSetOne, 0x00040208, firstMode});
    if ((changed & kColorMask) != 0)
    {
        changed &= ~kColorMask;
        Put({0x2001, Load32(device + 10372)});
    }
    if (firstMask != kNone)
        Put({kSetOne, 0x00040001, firstMask});
    if ((changed & 0x10000) != 0)
    {
        changed &= ~kProgram;
        Put({0x00012180, Load32(device + 10528), Load32(device + 10532)});
    }
    if (firstControl != kNone)
        Put({kSetTwo, 0x00040180, firstControl, firstControlMore});
    if (firstVersion == kNone)
    {
        if (loadedVersion != kNone)
            PutVertexShader(kLoadShader, loadedVersion);
    }
    else
    {
        PutVertexShader(kLoadVertexShader, firstVersion);
        if (loadedVersion != kNone)
        {
            Put({kSetPieces, 0x2AAAAAAA});  // the other version for the passes that make colors
            PutVertexShader(kLoadVertexShader, loadedVersion);
        }
    }
    Put({kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)});
    Store32(device + 48, at);
    return changed;
})

// Finds out which rooms of the level can be seen from a room: begins there with the whole picture, and goes on through doors and windows.
//   In:  r3 how many views; r4 the views (560 bytes each); r5 the room in which the camera is {part of the level, room}; r7 where to put
//        the result {+0 how many views, +16 a copy of them, .., +3376 how many rooms, .., +6708 how many of them are listed, ..};
//        r8 1: only this room and what it touches
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82154B00, visible_rooms_find, {
    constexpr uint32_t kOrder = 0x822B1180;  // which of two rooms comes first
    constexpr uint32_t kViewSize = 560, kRectangleSize = 44, kQueueLength = 256, kFirstsSize = 8192;
    constexpr uint32_t kNoPart = 255;
    const uint32_t count = ctx.r3.u32, views = ctx.r4.u32, camera = ctx.r5.u32, out = ctx.r7.u32;
    const bool onlyHere = True(ctx.r8.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 149360);
    // Large tables on the stack, at the same places as in the original
    const uint32_t roomCount = frame.Address(8), neighbors = frame.Address(32), queue = frame.Address(112);
    const uint32_t queueEnd = queue + 4, queued = queue + 8;     // a ring: the first one that waits, where the next goes, the numbers
    const uint32_t lists = frame.Address(640);                   // for each room: its rectangles
    const uint32_t rectangles = frame.Address(9856);             // {how many, +4 the rectangles}
    const uint32_t corners = frame.Address(21136);               // {how many are used, .., +16 the corners {x, y}}
    const uint32_t firsts = frame.Address(62112), notes = frame.Address(70304);

    Store16(out, count);
    uint32_t result = out + 16;
    if (views != out + 16)
        result = Call(ctx, base, memory_copy, out + 16, views, count * kViewSize);
    Store16(out + 3376, 0);
    Store16(out + 7220, 0);
    if ((camera >> 8 & 0xFF) != kNoPart)
    {
        const uint32_t room = Call(ctx, base, room_find_neighbor_outside, camera);
        result = Call(ctx, base, memory_fill, firsts, kNone, kFirstsSize);
        for (int32_t i = 0; i < int32_t(count); ++i)
        {
            const uint32_t view = views + uint32_t(i) * kViewSize;
            Store32(rectangles, 0);
            for (uint32_t j = 0; j < 16; j += 4)
                Store32(corners + j, 0);
            Call(ctx, base, visibility_bsp_buffers_new, notes, view);
            // Empty the bits of the rooms, for each part of the level that is loaded
            const uint32_t loaded = Load32(kActiveParts);
            for (uint32_t part = 0; part < 32; ++part)
            {
                if ((loaded >> part & 1) != 0)
                {
                    const uint32_t parts = Load32(Load32(kScenario) + 24);
                    const int32_t rooms = int32_t(Load32(TagData(Load32(parts + part * 108 + 12)) + 180));
                    Call(ctx, base, memory_fill, lists + part * 32, 0u, uint32_t((rooms + 31) >> 5) * 4);
                }
            }

            // The first rectangle is the whole picture
            const uint32_t used = Load32(rectangles), first = uint32_t(int32_t(int16_t(used)));
            const uint32_t rectangle = rectangles + 4 + first * kRectangleSize, sides = Load32(view + 512);
            const uint32_t place = corners + 16 + Load32(corners) * 8;
            Store32(queue, 0);
            Store32(rectangles, used + 1);
            Store16(rectangle, kNone);
            Store16(rectangle + 2, kNone);
            Copy(rectangle + 12, view + 252, 16);
            Store16(rectangle + 6, kNone);
            Store32(rectangle + 40, kNone);
            Store16(rectangle + 4, room);
            Store32(corners, ((sides + 1) & ~1u) + Load32(corners));
            Store32(rectangle + 32, place);
            Call(ctx, base, memory_copy, place, view + 516, sides * 8);
            StoreFloat(rectangle + 36, Real(kZero));
            Store8(rectangle + 8, 0);
            Store16(rectangle + 28, Load32(view + 512));
            Call(ctx, base, cluster_list_insert, lists, room, first);
            Store16(queued, first);
            Store32(queueEnd, 1);

            // Adds a room that can be seen completely, and lets it wait for its turn
            const auto AddRoom = [&](uint32_t which, uint32_t isTouched) {
                const uint32_t added = uint32_t(int32_t(int16_t(Call(ctx, base, list256_add_copy, rectangles, first, which, isTouched))));
                Call(ctx, base, cluster_list_insert, lists, which, added);
                const uint32_t end = Load32(queueEnd);
                Store32(queueEnd, end + 1 == kQueueLength ? 0 : end + 1);
                Store16(queued + end * 2, added);
            };
            // Rooms in other parts of the level that this one is connected to
            Store32(neighbors, 0);
            if (True(Call(ctx, base, structure_cluster_get_portal_neighbors, Load32(kScenarioTagNumber), room, 0u, neighbors)))
            {
                const int32_t connected = int32_t(Load32(neighbors));
                for (int32_t j = 0; j < connected; ++j)
                    AddRoom(Load16(neighbors + 4 + uint32_t(j) * 2), 0);
            }
            // Rooms that always belong to it: one byte each
            const uint32_t together = Call(ctx, base, structure_cluster_get_zone_set_entry, room, roomCount);
            const int32_t inGroup = int32_t(Load32(roomCount));
            for (int32_t j = 0; j < inGroup; ++j)
                AddRoom((room & 0xFF00) | Load8(together + uint32_t(j)), 1);

            // From there through all doors and windows
            if (!onlyHere)
                Call(ctx, base, visible_rooms_collect, uint32_t(int32_t(int16_t(i))), rectangles, lists, queue, notes);
            Call(ctx, base, visibility_merge_cluster_rectangles, lists, rectangles);
            result = Call(ctx, base, cluster_instances_add, lists, rectangles, firsts, views, uint32_t(i), out);
        }
    }
    // Sort them, so that near ones are drawn first
    const uint32_t found = uint32_t(int32_t(Short(out + 3376)));
    if (found >= 2)
        return Call(ctx, base, sort_values, out + 6708, found, kOrder, out);
    return result;
})

// Works out through which part of the picture a door or window between two rooms is seen. The answer is kept, as the same one is often
// asked for again.
//   In:  r3 notes {+0 the view, +4 the plane just before the camera, .., +20 bits: which ones are known, +1044 their numbers, +17428 how
//        many, +17432 the answers (40 bytes each), .., +37920 how many corners, +37936 the corners}; r4 which one: part of the level
//        (upper 6 bits) and number in it (10 bits)
//   Out: r3 = the answer {+0 bits of the window, +4 how it is seen: 0 not at all, 1 and 2 from which side, 3 the camera is in it,
//        +6 and +8 the two rooms, +12 how near, +16 least x, most x, least y, most y, +32 how many corners, +36 the corners}; 0 if there
//        is no room for it
// (name unconfirmed)
H3_REPLACE_INT(821551D8, visible_window_get, {
    constexpr int32_t kMostAnswers = 512, kMostCorners = 5120, kCornersOfOne = 128;
    constexpr uint32_t kNotSeen = 0, kFromFront = 1, kFromBack = 2, kInside = 3;
    constexpr uint32_t kNearPlane = 0x82000934, kVeryNear = 0x82000C10;  // 1/64
    constexpr uint32_t kEmptyBounds = 0x827C5D34;                       // the least is too large and the most too small
    constexpr uint32_t kFar = 0x82058AC8, kMargin = 0x82000A7C;
    const uint32_t notes = ctx.r3.u32, which = ctx.r4.u32;
    // Both numbers can be below 0 in the original, too
    const int32_t window = int32_t(which << 22) >> 22, part = int32_t(which << 16) >> 26;
    const uint32_t bitAt = notes + uint32_t(part * 16 + (window >> 5) + 5) * 4, bit = 1u << (window & 31);
    const uint32_t numberAt = notes + uint32_t(part * 512 + window + 522) * 2, answers = notes + 17432;
    if ((Load32(bitAt) & bit) != 0)
        return answers + uint32_t(Short(numberAt)) * 40;

    const uint32_t cornersUsed = notes + 37920;
    const uint32_t number = Load32(notes + 17428);
    if (int32_t(number) == kMostAnswers || kMostCorners - int32_t(Load32(cornersUsed)) < kCornersOfOne)
        return 0;
    Store32(notes + 17428, number + 1);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3184);
    const uint32_t turned = frame.Address(0), cut = frame.Address(1536);

    // The window {+0 the rooms on both sides, +4 its plane, .., +24 bits, +28 how many corners, +32 the corners}
    const uint32_t map = Load32(Load32(kScenario) + 24) + uint32_t(part) * 108, level = TagData(Load32(map + 12));
    const uint32_t shape = Load32(level + 112) + uint32_t(window) * 40, data = level + 880;
    const uint32_t geometry = Load32(data + 20) != 0 ? Call(ctx, base, tag_resource_data_get, data + 12) : Load32(data + 4);
    const uint32_t plane = Load32(Load32(geometry + 4) + 16) + Load32(shape + 4) * 16, answer = answers + number * 40;

    // Its corners as the camera sees them, without what is behind the camera
    Call(ctx, base, matrix4x3_transform_points, Load32(notes) + 4, Load32(shape + 28), Load32(shape + 32), turned);
    ctx.f1.f64 = Real(kNearPlane);
    ctx.r8.u64 = uint32_t(kCornersOfOne);
    ctx.r9.u64 = cut;
    int32_t count = int32_t(Call(ctx, base, polygon_clip_to_plane, notes + 4, 1u, ctx.r5.u32, Load32(shape + 28), turned));

    // How far is the camera away from the window's plane, and on which side?
    const uint32_t camera = Load32(notes) + 96;
    double distance = Single(Real(camera + 4) * Real(plane + 4));
    distance = Single(Real(camera + 8) * Real(plane + 8) + distance);
    distance = Single(Real(plane) * Real(camera) + distance);
    distance = Single(distance - Real(plane + 12));
    const double veryNear = Real(kVeryNear);
    uint32_t kind = kNotSeen;
    bool isInIt = false;
    if (std::fabs(distance) > veryNear)
    {
        if (count >= 3)
            kind = distance < Real(kZero) ? kFromFront : kFromBack;
        else if (count > 0)
            kind = kInside;
    }
    else
    {
        isInIt = True(Call(ctx, base, plane_polygon_contains_point, notes, shape, plane));
        if (isInIt || count > 0)
            kind = kInside;
    }

    const uint32_t nearest = answer + 12, bounds = answer + 16, countAt = answer + 32, cornersAt = answer + 36;
    Store8(answer + 4, kind);
    Store16(answer + 6, Load16(shape));
    Store16(answer + 8, Load16(shape + 2));
    StoreFloat(nearest, Real(kLargest));
    Copy(bounds, kEmptyBounds, 16);
    Store32(answer, Load32(shape + 24));
    if (kind == kNotSeen)
    {
        Store32(cornersAt, 0);
        Store16(countAt, 0);
    }
    else
    {
        // The corners on the screen. Seen from the front, their order must be turned round
        const uint32_t used = Load32(cornersUsed), corners = cornersUsed + (used + 2) * 8;
        const int32_t step = kind == kFromFront ? -8 : 8;
        int32_t to = kind == kFromFront ? (count - 1) * 8 : 0;
        Store32(cornersUsed, used + uint32_t(kCornersOfOne));
        Store16(countAt, uint32_t(count));
        Store32(cornersAt, corners);
        for (int32_t i = 0; i < count; ++i, to += step)
        {
            // Things look smaller the farther away they are (z is below 0 before the camera)
            const uint32_t from = cut + uint32_t(i) * 12, corner = Load32(cornersAt) + uint32_t(to);
            const double depth = Real(from + 8), scale = Single(Real(kMinusOne) / depth);
            StoreFloat(corner, Single(Real(from) * scale));
            StoreFloat(corner + 4, Single(Real(from + 4) * scale));
            for (uint32_t axis = 0; axis < 2; ++axis)
            {
                const uint32_t least = bounds + axis * 8, most = least + 4;
                if (Real(least) > Real(corner + axis * 4))
                    StoreFloat(least, Real(corner + axis * 4));
                if (Real(most) < Real(corner + axis * 4))
                    StoreFloat(most, Real(corner + axis * 4));
            }
            const double before = Real(nearest);
            StoreFloat(nearest, before > -depth ? -depth : before);
        }

        if (Load8(answer + 4) == kInside)
        {
            if (isInIt)
            {
                // Standing in the door, both rooms are seen completely
                if (Real(nearest) > veryNear)
                    StoreFloat(nearest, Single(std::bit_cast<double>(Load64(kFar))));
                const uint32_t view = Load32(notes);
                Copy(bounds, view + 252, 16);
                Store16(countAt, Load32(view + 512));
                Call(ctx, base, memory_copy, Load32(cornersAt), view + 516, Load32(view + 512) * 8);
            }
            else
            {
                // Seen from the edge: a rectangle that is a little larger
                const double margin = Real(kMargin);
                const uint32_t left = bounds, right = bounds + 4, low = bounds + 8, high = bounds + 12;
                StoreFloat(left, Single(Real(left) - margin));
                StoreFloat(right, Single(Real(right) + margin));
                StoreFloat(low, Single(Real(low) - margin));
                StoreFloat(high, Single(Real(high) + margin));
                uint32_t corner = Load32(cornersAt);
                for (const uint32_t side : {left, low, right, low, right, high, left, high})
                {
                    StoreFloat(corner, Real(side));
                    corner += 4;
                }
                Store16(countAt, 4);
            }
        }
        // Some views don't look farther than this
        const uint32_t view = Load32(notes);
        if (Load8(view + 132) != 0 && Real(nearest) > Real(view + 136))
            Store8(answer + 4, kNotSeen);
        // Give back the room for corners that weren't needed. An even number stays in use
        const uint32_t begin = uint32_t(int32_t(Load32(cornersAt) - cornersUsed - 16) >> 3);
        Store32(cornersUsed, begin + (uint32_t(Short(countAt) + 1) & ~1u));
    }
    Store32(bitAt, bit | Load32(bitAt));
    Store16(numberAt, number);
    return answer;
})

// Collects the fixed things of the level (rocks, buildings) that can be seen in the rooms that were found, for drawing.
//   In:  r3 where the address of what can be seen is {.., +3376 how many rooms, +3378 the rooms, 26 bytes each: which part of the level
//        (byte), which room there (byte), ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82156478, view_collect_fixed_things, {
    // The lists of what is drawn: where it says how many a list may have and how many it has, the entries, and how large one of them is
    struct List { uint32_t most, count, entries, size; };
    constexpr List kRooms = { kRenderObjects + 121872, kRenderObjects + 121874, kRenderObjects + 121876, 16 };
    constexpr List kGroups = { kRenderObjects + 91144, kRenderObjects + 91146, kRenderObjects + 91148, 12 };
    constexpr List kThings = { kRenderObjects + 103436, kRenderObjects + 103438, kRenderObjects + 103440, 16 };
    // For things that are only partly in the picture: 128 bits that say through which rooms they are seen
    constexpr uint32_t kMaskCount = kRenderObjects + 129726, kMasks = kRenderObjects + 129728, kMaskSize = 16, kMostMasks = 512;
    // In what can be seen: the rooms, bits, a bit for each room of the level (8 words for each of its parts), and each room's place in the list
    constexpr uint32_t kSeenCount = 3376, kSeenRooms = 3378, kSeenSize = 26, kBits = 195660, kRoomBits = 195696, kRoomPlaces = 196208;
    constexpr uint32_t kNoThings = 16, kAlsoOutside = 64;
    constexpr uint32_t kLoadedLevels = kDrawingSteps + 68, kNotesSize = 50196, kNoteTable = 33796, kNotesInUse = 33804;
    constexpr uint32_t kDrawnWhole = 4;  // a bit of a thing: all of it is drawn, without a look at each of its pieces
    constexpr uint32_t k255 = 0x82000A2C;
    const uint32_t visible = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t isInsideAt = frame.Address(0), firstBitAt = frame.Address(1), secondBitAt = frame.Address(2), foundAt = frame.Address(40);
    Call(ctx, base, thread_cache_reset);
    // This thread's own notes: a table with all things that are on the list already
    const uint32_t table = kSearchNotes + TlsSlot(ctx, tls::kThreadIndex) * kNotesSize - kNoteTable;
    const auto View = [&] { return Load32(visible); };

    // Takes the next free entry of a list; false if it is full
    const auto TakeNext = [](const List& list, uint32_t& number, uint32_t& entry) {
        number = Load16(list.count);
        if (number >= Load16(list.most))
            return false;
        Store16(list.count, number + 1);
        entry = list.entries + number * list.size;
        return true;
    };
    // Notes that a thing, by the number of its bits, is seen through this room
    const auto NoteRoom = [](uint32_t mask, int32_t room) {
        const uint32_t word = kMasks + (mask * 4 + uint32_t(room >> 5)) * 4;
        Store32(word, 1u << (room & 31) | Load32(word));
    };
    // New bits for a thing, with this room as the first; kNone if all are in use
    const auto NewMask = [&](int32_t room) -> uint32_t {
        const uint32_t mask = Load16(kMaskCount);
        Store16(kMaskCount, mask + 1);
        if (mask >= kMostMasks)
            return kNone;
        for (uint32_t i = 0; i < kMaskSize; i += 4)
            Store32(kMasks + mask * kMaskSize + i, 0);
        NoteRoom(mask, room);
        return mask;
    };

    // A thing that is on the list already, because another room shows it, too: this room is noted as well
    const auto SeeAgain = [&](uint32_t part, uint32_t thing, int32_t room) {
        if (!True(Call(ctx, base, keyed_word_table_find, part, thing, foundAt)))
            return;
        const uint32_t entry = kThings.entries + Load32(foundAt) * kThings.size;
        if ((Load16(entry) & kDrawnWhole) == 0)
            NoteRoom(uint32_t(Short(entry + 6)), room);
    };

    // Puts a thing on the list, if it is in the picture and not too far away. definition: {.., +64 the middle of a ball around it, +76 its radius}.
    // Gives its place on the list, or kNone
    const auto AddThing = [&](uint32_t part, uint32_t thing, uint32_t definition, int32_t room) -> uint32_t {
        ctx.f1.f64 = Real(definition + 76);
        ctx.r8.u64 = isInsideAt;
        ctx.r9.u64 = firstBitAt;
        ctx.r10.u64 = secondBitAt;
        const bool isSeen = True(Call(ctx, base, view_test_ball, visible, definition + 64, ctx.r5.u32, uint32_t(room) & 0xFFFF, 0u));
        if (!isSeen && (Load32(View() + kBits) & kAlsoOutside) == 0)
            return kNone;
        // Small things far away fade out
        Call(ctx, base, render_object_get_lod_fraction, definition, part);
        const double fade = ctx.f1.f64;
        uint32_t number, entry;
        if (!(fade > Real(kZero)) || !TakeNext(kThings, number, entry))
            return kNone;
        // Only partly inside: then it needs bits for its rooms. If there are none left, all of it is drawn
        uint32_t isInside = Load8(isInsideAt), mask = kNone;
        if (isInside == 0)
        {
            mask = NewMask(room);
            if (mask == kNone)
            {
                isInside = 1;
                Store8(isInsideAt, 1);
            }
        }
        // {bits, +2 which thing, +4 of which part of the level, +6 its bits for the rooms, +8 (byte) how much it has faded, .., +12 a bit for each
        // of its pieces, which come later}. view_test_ball always gives a 1 for the lowest two bits; what they say isn't known
        Store16(entry + 6, mask);
        Store16(entry + 2, thing);
        Store16(entry + 4, part);
        Store32(entry + 12, 0);
        Store16(entry, (isInside != 0 ? kDrawnWhole : 0u) | (Load8(firstBitAt) != 0 ? 1u : 0u) | (Load8(secondBitAt) != 0 ? 2u : 0u));
        Store8(entry + 8, uint32_t(int64_t(Single(fade * Real(k255)))));
        return number;
    };

    // The room itself: its walls and its floor are one mesh {3: what sort of entry, +2 part, +3 room, +4 0, +6 its place in the list of rooms, +8 the
    // mesh, .., +12 a bit for each triangle, which come later}
    const auto AddRoom = [&](uint32_t seen, int32_t room, uint32_t mesh) {
        uint32_t number, entry;
        if (!TakeNext(kRooms, number, entry))
            return;
        Store16(entry, 3);
        Store8(entry + 2, Load8(seen));
        Store8(entry + 3, Load8(seen + 1));
        Store16(entry + 4, 0);
        Store16(entry + 6, uint32_t(room));
        Store32(entry + 12, 0);
        Store16(entry + 8, mesh);
    };

    // All that is seen of one room
    const auto CollectRoom = [&](int32_t room) {
        const uint32_t seen = View() + kSeenRooms + uint32_t(room) * kSeenSize, roomIndex = Load8(seen + 1);
        const int32_t part = Byte(seen);
        const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + uint32_t(part) * 108 + 12));
        // {.., +4 how many meshes, +8 the meshes}
        const uint32_t loaded = Load32(kLoadedLevels + uint32_t(part) * 4), definitions = Load32(level + 436);
        const uint32_t cluster = Load32(level + 184) + roomIndex * 220;
        const int32_t mesh = Short(cluster + 156);
        if (mesh < 0 || mesh >= int32_t(Load32(loaded + 4)))
            return;
        // Note that this room is seen, and in which place of the list it is
        const uint32_t seenAt = View() + kRoomBits + (uint32_t(part) * 8 + (roomIndex >> 5)) * 4;
        Store32(seenAt, ShiftBit(roomIndex & 31) | Load32(seenAt));
        Store8(View() + kRoomPlaces + uint32_t(part) * 256 + roomIndex, uint32_t(room));
        AddRoom(seen, room, Load16(cluster + 156));

        // The things in it, in groups: a group has all things with the same shape {which mesh, .., +4 how many, +8 their numbers}
        const uint32_t groups = Load32(loaded + 8) + uint32_t(Short(cluster + 156)) * 76;
        for (int32_t i = 0; i < int32_t(Load32(groups + 52)); ++i)
        {
            const uint32_t group = Load32(groups + 56) + uint32_t(i) * 16;
            uint32_t number, entry;
            if (!TakeNext(kGroups, number, entry))
                continue;
            // {part, +1 room, +2 0, +4 which group, +6 its first thing on the list, +8 how many it has there, +10 the mesh}
            Store8(entry, Load8(seen));
            Store8(entry + 1, Load8(seen + 1));
            Store16(entry + 2, 0);
            Store16(entry + 4, uint32_t(i));
            Store16(entry + 8, 0);
            Store16(entry + 6, Load16(kThings.count));
            Store16(entry + 10, Load16(group));
            for (int32_t j = 0; j < int32_t(Load32(group + 4)); ++j)
            {
                const uint32_t thing = Load16(Load32(group + 8) + uint32_t(j) * 2), key = (thing | uint32_t(part) << 12) & 0xFFFF;
                if (Call(ctx, base, hash_table_find, table, thing, uint32_t(part), key) != 0)
                {
                    SeeAgain(uint32_t(part), thing, room);
                    continue;
                }
                const uint32_t place = AddThing(uint32_t(part), thing, definitions + thing * 120, room);
                if (place == kNone)
                    continue;
                Store16(entry + 8, Load16(entry + 8) + 1);
                Call(ctx, base, hash_table_insert, table, thing, uint32_t(part), key, place);
            }
            // An empty group isn't needed
            if (Load16(entry + 8) == 0)
                Store16(kGroups.count, Load16(kGroups.count) - 1);
        }
    };

    if ((Load32(View() + kBits) & kNoThings) == 0)
        for (int32_t i = 0; i < Short(View() + kSeenCount); i = int16_t(i + 1))
            CollectRoom(i);
    const uint32_t result = Call(ctx, base, visible_instances_prepare, visible);
    Store8(kSearchNotes + TlsSlot(ctx, tls::kThreadIndex) * kNotesSize - kNotesInUse, 0);  // this thread's notes are free again
    return result;
})

// Collects the objects that can be seen in the rooms that were found, for drawing.
//   In:  r3 where the address of what can be seen is {.., +3376 how many rooms, +3378 the rooms (26 bytes each)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82158D60, visible_objects_collect, {
    constexpr uint32_t kInRoom = 12, kReachingInto = 24, kLightObjects = 36;  // slots: lists of objects for each room
    constexpr uint32_t kDrawing = 0x827FC358;                                // {1 while things are collected, .., +4 how often}
    constexpr uint32_t kSeenSize = 16392;
    constexpr uint32_t kSmallMost = kRenderObjects + 127648, kSmallCount = kSmallMost + 2, kSmall = kSmallMost + 4;
    constexpr uint32_t kNoObjects = 32, kNoLights = 8, kSmallType = 4;
    const uint32_t visible = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    Store32(kDrawing + 4, Load32(kDrawing + 4) + 1);
    Store8(kDrawing, 1);
    // The threads count from 1
    const uint32_t seen = kObjectSearches + TlsSlot(ctx, tls::kThreadIndex) * kSeenSize - kSeenSize;
    Store8(seen, 1);
    Store32(seen + 4, Load32(seen + 4) + 1);
    const auto View = [&] { return Load32(visible); };
    const auto Bits = [&] { return Load32(View() + 195660); };
    const auto IsForShadows = [&] { return Load32(View() + 195684) != 0; };

    for (int32_t i = 0; i < Short(View() + 3376); ++i)
    {
        const uint32_t room = View() + 3378 + uint32_t(i) * 26;
        // Goes through one of the room's lists: {table of the entries, .., +8 the first entry of each room}. An entry has {.., +4 the
        // object, +8 the next entry, +12 more about it}
        const auto ForEachObject = [&](uint32_t slot, auto&& what) {
            const uint32_t index = uint32_t(Byte(room)) * 256 + Load8(room + 1);
            for (uint32_t handle = Load32(TlsSlot(ctx, slot + 8) + index * 4); handle != kNone;)
            {
                const uint32_t entries = TlsSlot(ctx, slot), entry = Element(entries, handle, Load32(entries + 36));
                const uint32_t object = Load32(entry + 4);
                handle = Load32(entry + 8);
                if (object == kNone)
                    break;
                what(object, entry + 12);
            }
        };
        if ((Bits() & kNoObjects) == 0)
        {
            // What the original leaves in r3 when none of them is drawn: the first object, or -1
            const uint32_t first = Load32(TlsSlot(ctx, kInRoom + 8) + (uint32_t(Byte(room)) * 256 + Load8(room + 1)) * 4);
            ctx.r3.u64 = kNone;
            if (first != kNone)
            {
                const uint32_t entries = TlsSlot(ctx, tls::kClusterCollideables);
                ctx.r3.u64 = Load32(Element(entries, first, Load32(entries + 36)) + 4);
            }
            ForEachObject(kInRoom, [&](uint32_t object, uint32_t about) {
                if ((Load8(about + 1) & 1) == 0)
                    Call(ctx, base, view_add_object_once, visible, object, uint32_t(i), about);
            });
            ForEachObject(kReachingInto, [&](uint32_t object, uint32_t about) {
                if ((Load8(about + 1) & 1) != 0)
                    return;
                if (Load8(Data(ctx, object) + 155) != kSmallType)
                {
                    Call(ctx, base, view_add_object_once, visible, object, uint32_t(i), about);
                    return;
                }
                // Small ones only go on a list, once in each picture
                const uint32_t lastAt = seen + ((object & 0xFFFF) + 2) * 4, now = Load32(seen + 4);
                const uint32_t next = Load16(kSmallCount);
                if (Load32(lastAt) == now || IsForShadows() || next >= Load16(kSmallMost))
                    return;
                Store16(kSmallCount, next + 1);
                Store32(kSmall + next * 4, object);
                Store32(lastAt, Load32(seen + 4));
            });
        }
        if (!IsForShadows() && (Bits() & kNoLights) == 0)
            ForEachObject(kLightObjects,
                          [&](uint32_t object, uint32_t) { Call(ctx, base, view_add_object, visible, object, uint32_t(i)); });
    }
    const uint32_t result = Call(ctx, base, render_state_clear_pending);
    Store8(kDrawing, 0);
    Store8(seen, 0);
    return result;
})

// Collects the rooms around a ball of light or the like: every room that can be reached from the middle within the radius counts as
// visible, whatever way the camera looks.
//   In:  r3 where the address of what can be seen is {.., +3376 (short) how many rooms, +3378 the rooms (26 bytes each), .., +6708 their
//        order (a number each), .., +195648 (short) the room in the middle, +195668 the middle, +195680 the radius}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82222E78, view_collect_rooms_around, {
    constexpr uint32_t kRoomCount = 3376, kRooms = 3378, kRoomSize = 26, kRoomOrder = 6708, kMostRooms = 256;
    constexpr uint32_t kMiddleRoom = 195648, kMiddle = 195668, kRadius = 195680;
    constexpr uint32_t kVisibleRoomComesLater = 0x82222E18;
    const uint32_t visible = ctx.r3.u32;
    GuestFrame frame(ctx, base, 528);
    const uint32_t found = frame.Address(0);  // {(byte) the part of the level, (byte) the room} each
    const auto View = [&] { return Load32(visible); };
    ctx.f1.f64 = Real(View() + kRadius);
    const uint32_t foundCount = Call(ctx, base, clusters_find_connected, uint32_t(Load16(View() + kMiddleRoom)), View() + kMiddle, 0u,
        kMostRooms, found, 0u);
    Store16(View() + kRoomCount, foundCount);
    for (int32_t i = 0; i < Short(View() + kRoomCount); ++i)
    {
        const uint32_t room = View() + kRooms + uint32_t(i) * kRoomSize;
        Store16(room + 2, 0);  // no rectangle on the screen yet
        Store8(room, Load8(found + uint32_t(i) * 2));
        Store8(room + 1, Load8(found + uint32_t(i) * 2 + 1));
        Store32(View() + kRoomOrder + uint32_t(i) * 4, uint32_t(i));
    }
    const uint32_t view = View(), count = uint32_t(int32_t(Short(view + kRoomCount)));
    if (count < 2)
        return ctx.r3.u32;
    return Call(ctx, base, sort_values, view + kRoomOrder, count, kVisibleRoomComesLater, view);
})
