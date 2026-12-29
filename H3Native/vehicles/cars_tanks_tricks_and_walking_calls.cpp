// Things that move by themselves or are driven: characters that walk or fly, tanks, cars, and the tricks that vehicles do in the air. Also
// how the things that one object throws out in great numbers are drawn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);
H3_GAME_FUNCTION(820E1640, character_physics_input_set);
H3_GAME_FUNCTION(820E24A0, flying_character_get_velocity);
H3_GAME_FUNCTION(820E66F8, object_rotate_nodes_between);
H3_GAME_FUNCTION(820E6E60, object_motion_state_update);
H3_GAME_FUNCTION(820F0748, effect_kind_get_strength);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(8210F0D8, creature_get_eye_position);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(82170C98, object_set_ambient_light);
H3_GAME_FUNCTION(82170F30, device_set_viewport_planes);
H3_GAME_FUNCTION(821710C8, device_begin_corners);
H3_GAME_FUNCTION(821711D0, models_set_object);
H3_GAME_FUNCTION(821713F0, part_draw_if_visible);
H3_GAME_FUNCTION(82175898, matrix4x3_to_float4x3_transposed);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(822B1B38, flying_character_get_axes_upright);
H3_GAME_FUNCTION(822DF170, flying_character_get_axes_on_surface);
H3_GAME_FUNCTION(82300158, flying_character_get_axes_banked);
H3_GAME_FUNCTION(823463C0, biped_get_gravity_scale);
H3_GAME_FUNCTION(823479C0, biped_plan_melee);
H3_GAME_FUNCTION(82366800, vehicle_throttle_speed_get);
H3_GAME_FUNCTION(82366898, object_update_still_ticks);
H3_GAME_FUNCTION(82366998, object_get_still_fraction);
H3_GAME_FUNCTION(82366A98, object_visible_turn_counter_update);
H3_GAME_FUNCTION(82366BE8, vehicle_boost_goes_on);
H3_GAME_FUNCTION(8236DDA0, player_get_run_speed);
H3_GAME_FUNCTION(8236FE10, tank_get_track_speeds);
H3_GAME_FUNCTION(82373D50, vehicle_trick_get_progress_curve);
H3_GAME_FUNCTION(82394B78, ease_in_out_get);
H3_GAME_FUNCTION(82394D68, gait_choose);
H3_GAME_FUNCTION(82394F98, vehicle_update_engine);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kBodySize = 144;
    constexpr uint32_t kUp = 0x8203AAE4, kForward = 0x8203AACC;  // two vectors: (0, 0, 1) and (1, 0, 0)
    constexpr uint32_t kNearZero = 0x8203AA78;                   // 0.001
    constexpr uint32_t kGearSize = 68;

    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }
    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }

    // part / whole, or 0 if the whole is nearly nothing
    double Share(double part, double whole) { return std::fabs(whole) > Real(kNearZero) ? Single(part / whole) : 0.0; }

    // How much faster the wheels turn in a gear. -1 is backwards, which has no number
    //   gears: {how many, +4 where}, 68 bytes each {.., +56 the number}
    double GearRatio(uint32_t gears, int32_t gear)
    {
        return gear < 0 || gear >= int32_t(Load32(gears)) ? 0.0 : Real(Load32(gears + 4) + uint32_t(gear) * kGearSize + 56);
    }

    // How hard an engine sounds: how fast it turns, by a curve that is slow at both ends
    double EngineSound(PPCContext& ctx, uint8_t* base, uint32_t engine, double turns, uint32_t valueAt)
    {
        StoreFloat(valueAt, turns);
        Call(ctx, base, ease_in_out_get, engine);
        const double value = Single(ctx.f1.f64 * turns);
        StoreFloat(valueAt, value);
        return value;
    }

    // to = a x b: the vector at right angles to both
    void Cross(uint32_t to, uint32_t a, uint32_t b)
    {
        const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
        StoreFloat(to + 4, Single(az * bx - Single(ax * bz)));
        StoreFloat(to + 8, Single(ax * by - Single(ay * bx)));
        StoreFloat(to, Single(ay * bz - Single(az * by)));
    }

    // Keeps a turning part between 0 and one whole turn
    void Turn(PPCContext& ctx, uint8_t* base, uint32_t angleAt, double by, uint32_t wholeAt)
    {
        const double angle = Single(by + Real(angleAt));
        StoreFloat(angleAt, angle);
        double rest = 0.0;
        if (Real(wholeAt) > Real(kNearZero))
        {
            ctx.f1.f64 = angle;
            ctx.f2.f64 = Real(wholeAt);
            Call(ctx, base, game_fmod);
            rest = Single(ctx.f1.f64);
        }
        StoreFloat(angleAt, rest);
        if (rest < 0.0)
            StoreFloat(angleAt, Single(rest + Real(wholeAt)));
    }
}

// Draws a group of things that belong to one object and have the same model, such as the many small creatures or pieces that it carries.
//   In:  r3 the group's number, r4 which part of the picture is made now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236C1B0, object_group_draw, {
    constexpr uint32_t kGroupSize = 6288, kThingSize = 196, kLinkedSize = 1228;
    constexpr uint32_t kMatrixSize = 52, kRowsSize = 48, kMeshSize = 76, kPieceSize = 16, kMaterialSize = 36;
    constexpr uint32_t kSeen = 2, kNeverDrawn = 5;
    const uint32_t group = TlsElement(ctx, tls::kMuffins, ctx.r3.u32, kGroupSize), part = ctx.r4.u32;
    const uint32_t description = TagData(Load32(group + 6276));
    GuestFrame frame(ctx, base, 144);
    uint32_t result = Call(ctx, base, object_get_render_state, Load32(group + 6280));
    if (result == kNone || Load32(description + 12) == kNone)
        return result;

    // The light and the shapes are those of the object
    const uint32_t light = TlsElement(ctx, tls::kObjectRenderStates, result, kLinkedSize), model = TagData(Load32(description + 12));
    Call(ctx, base, device_set_viewport_planes, Load32(model + 120));
    const uint32_t views = Load32(kActiveParts);
    result = Call(ctx, base, models_set_object, 31u - uint32_t(std::countl_zero(views & (0u - views))), light + 568);
    if (int32_t(part) >= 5)
        result = Call(ctx, base, object_set_ambient_light, light + 584, 0u, part);

    for (int32_t i = 0; i < int32_t(Load8(group + 3)); ++i)
    {
        // A thing: {bits, .., +3 which mesh, .., +92 two matrices}
        const uint32_t thing = group + 4 + uint32_t(i) * kThingSize;
        if ((Load8(thing) & kSeen) == 0)
            continue;
        if (Load8(kInFirstPass) == 0)
        {
            for (uint32_t k = 0; k < 2; ++k)
            {
                // Three rows of a matrix, beginning with number 16 or 19. The chip gets numbers in groups of four: which ones changed
                const uint32_t first = 16 + k * 3, group1 = first / 4, groups = (first + 2) / 4 - group1;
                const uint64_t changed = uint64_t(int64_t(1ull << 63) >> groups) >> group1;
                Call(ctx, base, matrix4x3_to_float4x3_transposed, frame.Address(0), thing + 92 + k * kMatrixSize);
                result = Call(ctx, base, device_set_constants, Load32(kGraphicsDevice), first, frame.Address(0), 3u, Whole{ changed });
            }
        }
        else
        {
            result = Call(ctx, base, device_begin_corners, Load32(kGraphicsDevice), 0u, 16u, 8u);
            for (uint32_t k = 0; k < 2; ++k)
                result = Call(ctx, base, matrix4x3_to_float4x3_transposed, result, thing + 92 + k * kMatrixSize) + kRowsSize;
        }

        const uint32_t mesh = Load32(model + 108) + uint32_t(Load8(thing + 3)) * kMeshSize;
        for (int32_t j = 0; j < int32_t(Load32(mesh)); ++j)
        {
            // A piece of the mesh: {material, .., +12 how it is drawn}
            const uint32_t piece = Load32(mesh + 4) + uint32_t(j) * kPieceSize;
            const int32_t material = Short(piece);
            if (Load8(piece + 12) == kNeverDrawn || material == -1 ||
                Load32(Load32(model + 76) + uint32_t(material) * kMaterialSize + 12) == kNone)
                continue;
            // The key by which its visibility is looked up: the piece, the mesh, and the model
            const uint64_t which = (uint64_t(int64_t(int16_t(j))) << 16) + Load8(thing + 3);
            const uint64_t key = (which << 32) + uint64_t(int64_t(int32_t(model + 100)));
            result = Call(ctx, base, part_draw_if_visible, Whole{ key }, model + 100, mesh, piece, part, 0u, Load32(model + 76));
        }
    }
    return result;
})

// Asks a small task of a character's motor system something: the function at +8 of the task's description.
//   In:  r3 character, r4 the task's slot {.., +4 which action}
//   Out: r3 the answer, or 0 if the task has no such function
// (name unconfirmed)
H3_REPLACE_INT(8236D448, unit_motor_action_ask, {
    const uint32_t unit = ctx.r3.u32, slot = ctx.r4.u32, data = Data(ctx, unit), state = Load32(data + uint32_t(Short(data + 358)));
    GuestFrame frame(ctx, base, 16);
    const uint32_t description = state == kNone ? 0 : Load32(kMotorStates + state * 4);
    const uint32_t task = Call(ctx, base, motor_state_find_task, description, Load32(slot + 4));
    const uint32_t function = task != 0 ? Load32(task + 8) : 0;
    return function != 0 ? CallIndirect(ctx, base, function, unit, slot) : 0;
})

// Works out how a character moves in this tick and notes it for the physics: walking, jumping, flying, hitting somebody, being dead.
//   In:  r3 character, r4 where to note it, r5 1: it must not move by itself, r6 1: its own gravity counts, r8 a note for falling, r9 1: it
//        may go through others, f1 how fast it flies
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236DF68, biped_prepare_movement, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The ways to move (+1218): on the ground, in the air, as a dead body ..
    enum : uint32_t { kGround = 1, kFlying = 2, kFalling = 3, kDead = 4, kDying = 5, kStriking = 6 };
    constexpr uint32_t kPlayerSize = 880, kSpreadParts = 137, kSpread = 0x82058B7C;  // 1/137
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, stopped = ctx.r5.u32, ownGravity = ctx.r6.u32, fallNote = ctx.r8.u32;
    const uint32_t throughOthers = ctx.r9.u32;
    const double flySpeed = ctx.f1.f64;
    const uint32_t data = Data(ctx, unit), definition = Definition(data), movement = data + 1216;
    const uint32_t state = data + uint32_t(Short(data + 336));
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + uint32_t(Load16(data + 162)) * kBodySize;
    GuestFrame frame(ctx, base, 512);
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
    double gravity = Real(TlsSlot(ctx, tls::kPhysicsConstants)), speed = 1.0, animation = 1.0;
    // How long it has been moving, as a part of the time that it needs to get going
    const double going = Single(Single(tick * double(Load8(data + 1170))) / Real(definition + 820));
    const uint32_t notes = Load16(movement);
    const bool slides = Load32(state + 144) == 182;

    const uint32_t place = frame.Address(216), forward = frame.Address(200), velocity = frame.Address(232), eyes = frame.Address(184);
    Call(ctx, base, object_get_origin, unit, place);
    Call(ctx, base, physics_body_part_get_velocity, body, 0u, velocity);
    Copy(forward, Bit(Load32(definition + 248), 11) ? data + 96 : data + 424, 12);

    if (True(stopped))
        speed = 0.0;
    else
    {
        // On the ground some are slower in the dark or while they have something on their mind (+912), but not while they slide
        if (Load8(data + 1218) == kGround && Bit(Load32(definition + 908), 2) && !slides)
        {
            const uint32_t running = Load32(Load32(kGameGlobalsTag) + 348);
            Call(ctx, base, player_get_run_speed, unit);
            speed = Single(Single(1.0 - Real(data + 912) * Real(running + 52)) * ctx.f1.f64);
        }
        // Some kinds don't all walk at the same speed, so that a crowd looks better. It depends on the character's number
        if (Bit(Load32(definition + 784), 6) && Load8(data + 521) == 0)
        {
            const uint32_t game = TlsSlot(ctx, kGame);
            const int32_t difficulty = Load32(game + 16) == 1 ? Short(game + 332) : 1;
            Call(ctx, base, game_difficulty_get_real_value, 8u, uint32_t(difficulty));
            const double spread = ctx.f1.f64;
            speed = Single(Single(double(unit % kSpreadParts) * Real(kSpread)) * spread + 1.0);
        }
    }

    // How steep the ground may be, and how high its steps
    uint32_t limits = 0;
    const uint32_t bits = Load32(data + 392);
    if (!Bit(bits, 0) && Bit(Load32(data + 372), 22))
    {
        if (Load32(definition + 952) == 0)
            limits = Load32(definition + 968) + (Bit(Load32(definition + 908), 0) ? 32 : 64);
        else
            limits = Load32(definition + 956) + 32;
    }
    // Gravity can be different for a player, or for this character
    if (const uint32_t player = Load32(data + 380); player != kNone)
    {
        Call(ctx, base, effect_kind_get_strength, TlsElement(ctx, kPlayers, player, kPlayerSize) + 736);
        gravity = Single(ctx.f1.f64 * gravity);
    }
    else if (True(ownGravity))
    {
        Call(ctx, base, biped_get_gravity_scale, unit);
        gravity = Single(ctx.f1.f64 * gravity);
    }
    const uint32_t passes = (Load32(definition + 908) >> 3 & 1) | (throughOthers & 0xFF);
    if (Bit(bits, 11))
    {
        Call(ctx, base, unit_get_boost, unit);
        animation = Single(ctx.f1.f64 * Single(Real(definition + 720) - 1.0) + 1.0);
    }

    // All of this goes to the physics. The yes/no answers and addresses go over the stack, each in 8 bytes
    const uint32_t action = Load32(state + 144), moreNotes = Load32(data + 172), stateNotes = Load16(data + 1096);
    const uint32_t answers[12] = { moreNotes >> 7 & 1, action == 15 || action == 16 ? 1u : 0u, bits >> 3 & 1,
        uint32_t(Load16(data + uint32_t(Short(data + 1018)))) >> 2 & 1, moreNotes >> 9 & 1, ownGravity, stateNotes >> 10 & 1, notes & 1,
        going > 0.0 ? 1u : 0u, passes, passes, stateNotes >> 14 & 1 };
    for (uint32_t i = 0; i < 12; ++i)
        Store8(frame.Address(7 + i * 8), answers[i]);
    const uint32_t vectors[8] = { data + 496, place, data + 96, data + 108, data + 400, forward, velocity, limits };
    for (uint32_t i = 0; i < 8; ++i)
        Store32(frame.Address(116 + i * 8), vectors[i]);
    ctx.f1.f64 = speed;
    ctx.f2.f64 = gravity;
    ctx.f3.f64 = animation;
    Call(ctx, base, character_physics_input_set, unit, out, movement, definition + 908, Load32(data + 160), state, 0u, 11u);

    switch (Load8(data + 1218))
    {
    case kGround:
        ctx.f1.f64 = going;
        ctx.f2.f64 = Real(data + 880);
        Call(ctx, base, object_motion_state_update, out, movement, slides ? 1u : 0u, Load32(state + 132) == 137 ? 1u : 0u,
            uint32_t(Load16(data + 1096)) >> 2 & 1);
        if (Real(definition + 1032) > 0.0)
            StoreFloat(out + 172, Real(definition + 1032));
        break;
    case kFlying:
        ctx.f1.f64 = flySpeed;
        ctx.f2.f64 = Real(data + 880);
        Call(ctx, base, flying_character_get_velocity, unit, out);
        break;
    case kFalling:
        Copy(out + 180, Load8(data + 1224 + 13) != 0 ? data + 1224 : kUp, 12);
        Store8(out + 193, fallNote);
        Store8(out + 192, 1);
        Store8(out + 4, 1);
        break;
    case kStriking:
    {
        // It jumps at another character: where to, and where it must be at the end
        const uint32_t target = Load32(data + 1232), plan = frame.Address(256);
        const double reach = Real(definition + 920);
        double first = 0.0, second = 0.0;
        uint32_t goal = place, way = kZeroVector, found = 0;
        if (target != kNone && (ShiftBit(Load8(ObjectEntry(ctx, target) + 3)) & 1) != 0 && !Bit(Load32(Data(ctx, target) + 276), 2))
        {
            Call(ctx, base, biped_plan_melee, unit, target, data + 424, plan);
            goal = plan + 44;
            way = plan + 56;
            first = Real(plan + 68);
            second = Real(plan + 4);
            found = 1;
        }
        StoreFloat(out + 200, reach);
        StoreFloat(out + 204, first);
        StoreFloat(out + 232, second);
        Store8(out + 196, found);
        Copy(out + 208, goal, 12);
        Copy(out + 220, way, 12);
        Store8(out + 4, 1);
        break;
    }
    case kDead:
    case kDying:
    {
        Call(ctx, base, creature_get_eye_position, unit, place, eyes);
        Copy(forward, Load32(Load32(body + 32) + 64) + 224, 12);  // how fast the body really moves
        // The animation that comes next, if there is one
        const uint32_t next = state + 52;
        const bool hasNext = Load8(next + 17) != 0 && Load32(next) != kNone && Load16(next + 10) < 0x8000;
        Store32(out + 80, Load32((hasNext ? next : state) + 8));
        Copy(out + 44, forward, 12);
        Copy(out + 56, place, 12);
        Copy(out + 68, eyes, 12);
        Store8(out + 4, 1);
        break;
    }
    }

    ctx.fpscr.disableFlushMode();  // very small numbers count again from here on, as in the original
    // Flying characters lean into the way they go
    const uint32_t before = place;
    Copy(before, data + 96, 12);
    if (!Bit(Load32(data + 172), 4))
    {
        switch (Load8(movement + 2))
        {
        case 1: Call(ctx, base, flying_character_get_axes_upright, movement + 8, data + 96, data + 108, out); break;
        case 2: Call(ctx, base, flying_character_get_axes_banked, movement + 8, data + 96, data + 108, out); break;
        case 3: Call(ctx, base, flying_character_get_axes_on_surface, movement + 8, data + 96, data + 108, out); break;
        default: break;
        }
    }
    return Call(ctx, base, object_rotate_nodes_between, unit, before, data + 96);
})

// Gives one of the numbers by which a tank's looks and sounds are driven, such as where its tracks are.
//   In:  r3 tank: the tank's own data: {.., +4 how fast the engine turns, .., +12 gear, .., +24 how fast it goes, +28 and +32 the tracks}
//        r4 object: the tank
//        r5 name: the number's name
//        r6 valueAt: where to put it
//        r7 isOnAt: where to put 1 if it is on (1 byte; only for the engine's power)
//   Out: r3 = 1, or 0 if a tank has no such number
// (name unconfirmed)
H3_REPLACE_INT(8236FF40, tank_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Names: left_tread_position, right_tread_position, left_tread_velocity, right_tread_velocity, tread_grind
    constexpr uint32_t kLeftPlace = 542, kRightPlace = 543, kLeftSpeed = 544, kRightSpeed = 545, kGrind = 763;
    const uint32_t tank = ctx.r3.u32, object = ctx.r4.u32, name = ctx.r5.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32;
    const uint32_t data = Data(ctx, object);
    const uint32_t settings = Load32(Definition(data) + 788);  // {.., +12 and +28 speeds, +48 turns of the engine, +52 gears, +80 track}
    GuestFrame frame(ctx, base, 48);
    const int32_t gear = Byte(tank + 12);
    switch (name)
    {
    // The engine: nothing at all when it is off
    case names::kEnginePower:
        EngineSound(ctx, base, tank, Share(Real(tank + 4), Real(settings + 48)), valueAt);
        if (!(Real(data + 684) > 0.0))
        {
            StoreFloat(valueAt, 0.0);
            Store8(isOnAt, 0);
        }
        else
            Store8(isOnAt, 1);
        return 1;
    case names::kEngineRpm:
        EngineSound(ctx, base, tank, Share(Real(tank + 4), Real(settings + 48)), valueAt);
        return 1;
    // How the tracks grind: half from the engine, half from how fast it goes. Out of gear they don't
    case kGrind:
    {
        if (gear == -2 || gear == -1)
            return 1;
        const double going = Share(std::fabs(Real(tank + 24)), std::fabs(Real(settings + (gear == 0 ? 28 : 12))));
        StoreFloat(valueAt, going);
        StoreFloat(valueAt, Single(Single(Share(Real(tank + 4), Real(settings + 48)) + going) * 0.5));
        return 1;
    }
    // How far each track has moved, as a part of its length: for the picture on it
    case kLeftPlace: StoreFloat(valueAt, Share(Real(tank + 28), Real(settings + 80))); return 1;
    case kRightPlace: StoreFloat(valueAt, Share(Real(tank + 32), Real(settings + 80))); return 1;
    // How fast each track moves, compared with the fastest that this gear allows
    case kLeftSpeed:
    case kRightSpeed:
    {
        const uint32_t left = frame.Address(0), right = frame.Address(4);
        Call(ctx, base, tank_get_track_speeds, tank, object, left, right);
        const double fastest = std::fabs(Single(Real(settings + 48) * GearRatio(settings + 52, Byte(tank + 12))));
        StoreFloat(valueAt, Share(std::fabs(Real(name == kLeftSpeed ? left : right)), fastest));
        return 1;
    }
    default: return 0;
    }
})

// Moves a car for one tick: its engine and gears, how its front wheels are turned, and which way the ground under it leans.
//   In:  r3 the car's own data, r4 the car, r5 its state for the physics
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82370690, car_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWheelSize = 236, kAxleSize = 172, kWheels = 2936, kAxles = 304;
    // {.., +4 turns of the engine, +8 speed, +12 gear, .., +32 which way is up on the ground, +44 and +48 the wheels, +52 how far it
    // steers, +56 how long it stands still, +57 its boost, +58 1: the brake is on}
    const uint32_t car = ctx.r3.u32, vehicle = ctx.r4.u32, physics = ctx.r5.u32;
    const uint32_t data = Data(ctx, vehicle), settings = Load32(Definition(data) + 800), engine = settings + 20;
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
    GuestFrame frame(ctx, base, 224);

    // The engine
    const double halfTurn = Single(Real(car + 52) * 0.5);
    const double cosine = Cosine(ctx, base, halfTurn), sine = Sine(ctx, base, halfTurn);
    Call(ctx, base, vehicle_throttle_speed_get, vehicle);
    const double wanted = ctx.f1.f64, power = wanted < 0.0 ? -wanted : wanted;
    Call(ctx, base, object_visible_turn_counter_update, car + 57, vehicle);
    const uint32_t stops = Call(ctx, base, vehicle_boost_goes_on, car + 57, vehicle);
    ctx.f1.f64 = wanted;
    const uint32_t gear = Call(ctx, base, gait_choose, car, engine, 0u, stops, Load32(data + 664) != kNone ? 1u : 0u, 0u);
    ctx.f1.f64 = power;
    Call(ctx, base, vehicle_update_engine, vehicle, car, engine, 0u, gear, stops);
    double turning = 0.0;  // how fast the wheels turn
    if (!True(stops))
        turning = Single(Real(car + 4) * GearRatio(engine + 8, Byte(car + 12)));

    // The wheels: some steer one way, some the other (the back wheels of a car that turns on the spot)
    constexpr uint32_t kSteers = 2, kSteersBack = 3;
    for (int32_t i = 0; i < int32_t(Load32(Load32(physics + 4) + 72)); ++i)
    {
        const uint32_t notes = Load32(Load32(Load32(physics + 4) + 76) + uint32_t(i) * 76 + 4);
        const uint32_t wheel = physics + kWheels + uint32_t(i) * kWheelSize, matrix = wheel - 40;
        StoreFloat(wheel + 108, turning);
        if (True(stops))
            Store8(wheel + 95, 1);
        if (Bit(notes, kSteers) || Bit(notes, kSteersBack))
        {
            const uint32_t turn = frame.Address(0);  // a quaternion: around the axis that points up
            StoreFloat(turn, 0.0);
            StoreFloat(turn + 4, 0.0);
            StoreFloat(turn + 8, Bit(notes, kSteers) ? sine : -sine);
            StoreFloat(turn + 12, cosine);
            Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, turn);
            for (uint32_t k = 0; k < 3; ++k)
                StoreFloat(matrix + 40 + k * 4, 0.0);
            StoreFloat(matrix, 1.0);
            Call(ctx, base, matrix4x3_multiply, physics + 8, matrix, matrix);
        }
        else
            Copy(matrix + 4, physics + 12, 36);
    }
    for (int32_t i = 0; i < int32_t(Load32(Load32(physics + 4) + 60)); ++i)
        StoreFloat(physics + kAxles + uint32_t(i) * kAxleSize, Real(data + 684));

    // Move it. The brakes work more and more while it stands still
    Call(ctx, base, object_get_still_fraction, car + 56, vehicle);
    Call(ctx, base, vehicle_apply_forces, vehicle, physics, 0u, 1u, 0u, 0u, 0u);
    StoreFloat(car + 8, Real(physics + 112));
    const auto WheelTouches = [&](int32_t i) { return Load8(physics + 3028 + uint32_t(i) * kWheelSize) != 0; };
    bool touches = false;
    for (int32_t i = 0; i < int32_t(Load32(Load32(physics + 4) + 72)) && !touches; ++i)
        touches = WheelTouches(i);
    if (!touches)
        Store8(car + 17, 0);
    ctx.f1.f64 = power;
    const uint32_t result = Call(ctx, base, object_update_still_ticks, car + 56, vehicle, 0u, stops);
    const double step = Single(turning * tick);
    Turn(ctx, base, car + 44, step, settings + 56);
    if (Load8(car + 58) == 0)
        Turn(ctx, base, car + 48, step, settings + 56);

    // Which way is up here: at right angles to three wheels that touch the ground, or the car's own direction
    Copy(car + 32, physics + 36, 12);
    const uint32_t points = frame.Address(16), normal = frame.Address(0);
    uint32_t found = 0;
    for (int32_t i = 0; i < int32_t(Load32(Load32(physics + 4) + 72)) && found < 3; ++i)
        if (WheelTouches(i))
            Copy(points + found++ * 12, physics + 3076 + uint32_t(i) * kWheelSize, 12);
    if (found < 3)
        return result;
    double first[3];
    double second[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        first[i] = Single(Real(points + 12 + i * 4) - Real(points + i * 4));
        second[i] = Single(Real(points + 24 + i * 4) - Real(points + i * 4));
    }
    double z = Single(second[1] * first[0] - Single(first[1] * second[0]));
    double x = Single(second[2] * first[1] - Single(second[1] * first[2]));
    double y = Single(first[2] * second[0] - Single(second[2] * first[0]));
    const double length = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    if (std::fabs(length) < Real(kAlmostNothing))
        return result;
    const double scale = Single(1.0 / length);
    x = Single(scale * x);
    y = Single(y * scale);
    z = Single(z * scale);
    // It must point up, not down
    if (Single(Single(y + x) * 0.0 + z) < 0.0)
    {
        x = -x;
        y = -y;
        z = -z;
    }
    StoreFloat(normal, x);
    StoreFloat(normal + 4, y);
    StoreFloat(normal + 8, z);
    Copy(car + 32, normal, 12);
    return result;
})

// Gives one of the numbers by which a car's looks and sounds are driven, such as how its wheels turn.
//   In:  r3 car: the car's own data, see car_update
//        r4 vehicle: the car
//        r5 name: the number's name
//        r6 valueAt: where to put it
//        r7 isOnAt: where to put 1 if it is on (1 byte; only for the engine's power)
//   Out: r3 = 1, or 0 if a car has no such number
// (name unconfirmed)
H3_REPLACE_INT(82370E88, car_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Names: speed_absolute, front and back, left and right tire_position and tire_velocity, engine_cruising
    constexpr uint32_t kSpeed = 539, kFrontPlace = 546, kBackPlace = 548, kFrontSpeed = 550, kBackSpeed = 552, kCruising = 557;
    const uint32_t car = ctx.r3.u32, vehicle = ctx.r4.u32, name = ctx.r5.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32;
    // {.., +24 turns of the engine, +28 gears, .., +56 how far a wheel rolls in one turn}
    const uint32_t data = Data(ctx, vehicle), settings = Load32(Definition(data) + 800);
    GuestFrame frame(ctx, base, 32);
    const auto Turns = [&] { return Share(Real(car + 4), Real(settings + 24)); };
    const auto Slides = [&] {  // the wheels stand still while the car goes on
        return True(Call(ctx, base, vehicle_boost_goes_on, car + 57, vehicle)) || Bit(Load32(data + 392), 1);
    };
    switch (name)
    {
    case names::kEnginePower:
        EngineSound(ctx, base, car, Turns(), valueAt);
        if (!(Real(data + 684) > 0.0))
        {
            StoreFloat(valueAt, 0.0);
            Store8(isOnAt, 0);
        }
        else
            Store8(isOnAt, 1);
        return 1;
    case names::kEngineRpm: EngineSound(ctx, base, car, Turns(), valueAt); return 1;
    case kSpeed:
    {
        // As a part of the speed in the highest gear
        const uint32_t gears = settings + 28;
        const double fastest = std::fabs(Single(Real(settings + 24) * GearRatio(gears, int16_t(Load32(gears) - 1))));
        const double now = std::fabs(Single(Real(car + 4) * GearRatio(gears, Byte(car + 12))));
        StoreFloat(valueAt, Share(now, fastest));
        return 1;
    }
    case kCruising:
    {
        double easy = Single(1.0 - Real(car));
        easy = !(easy > 0.0) ? 0.0 : !(easy < 1.0) ? 1.0 : easy;
        StoreFloat(valueAt, Single(easy * Turns()));
        return 1;
    }
    case names::kJump: StoreFloat(valueAt, Slides() || Load8(car + 58) != 0 ? 1.0 : 0.0); return 1;
    // How far the wheels have turned, as a part of one turn: front and back are different when the car skids
    case kFrontPlace:
    case kFrontPlace + 1: StoreFloat(valueAt, Share(Real(car + 44), Real(settings + 56))); return 1;
    case kBackPlace:
    case kBackPlace + 1: StoreFloat(valueAt, Share(Real(car + 48), Real(settings + 56))); return 1;
    // How fast they turn. With the brake on the back wheels stand still
    case kFrontSpeed:
    case kFrontSpeed + 1:
    case kBackSpeed:
    case kBackSpeed + 1:
    {
        const bool stands = Slides() || (name >= kBackSpeed && Load8(car + 58) != 0);
        StoreFloat(valueAt, stands ? 0.0 : Share(std::fabs(Real(car + 4)), std::fabs(Real(settings + 24))));
        return 1;
    }
    default: return 0;
    }
})

// Works out how a vehicle is turned while it does a trick in the air: a loop, or a roll to one side.
//   In:  r3 the trick {.., +24 which: 1 and 2 are rolls, else a loop}, r4 vehicle, r5 how it is turned now {.., +12 forward, +24 left,
//        +36 up}, r6 where to put how it would be turned without the trick, r7 where to put how it is turned {forward, +12 left, +24 up}
//   Out: r3 = 1 if the trick has begun
// (name unconfirmed)
H3_REPLACE_INT(82374058, vehicle_trick_get_turn, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWholeTurn = 0x820249C8;  // 6.2831855: 2 pi
    constexpr uint32_t kRollTurn = 0x82058914, kRollBegin = 0x82058910;       // a bit less than 2 pi, and what is missing at the beginning
    constexpr uint32_t kRollLeft = 1, kRollRight = 2;
    const uint32_t trick = ctx.r3.u32, vehicle = ctx.r4.u32, matrix = ctx.r5.u32, level = ctx.r6.u32, out = ctx.r7.u32;
    const uint32_t data = Data(ctx, vehicle);
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, vehicle_trick_get_progress_curve, trick, vehicle);
    const double done = ctx.f1.f64;
    const bool begun = done > 0.0;

    // The way it flies, and the direction at right angles to it that points up most
    const uint32_t forward = level, up = level + 24;
    Copy(forward, data + 400, 12);
    const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
    Copy(up, kUp, 12);
    const double upX = Real(up);
    const double along = Single(upX * x + Single(Real(up + 8) * z + Single(Real(up + 4) * y)));
    StoreFloat(up, Single(upX - Single(x * along)));
    StoreFloat(up + 4, Single(Real(up + 4) - Single(y * along)));
    StoreFloat(up + 8, Single(Real(up + 8) - Single(z * along)));
    Call(ctx, base, vector3d_normalize, up);
    if (ctx.f1.f64 == 0.0)
        Copy(up, kForward, 12);  // it flies straight up or down
    Cross(level + 12, up, forward);

    if (!begun)
    {
        Copy(out, matrix + 12, 36);
        return 0;
    }
    Copy(out, level, 36);
    const uint32_t outForward = out, outUp = out + 24, kind = uint32_t(Byte(trick + 24));
    const double fx = Real(outForward), fy = Real(outForward + 4), fz = Real(outForward + 8);
    if (kind != kRollLeft && kind != kRollRight)
    {
        // A loop: forward and up turn around the axis to the left
        const double angle = Single(done * Real(kWholeTurn));
        const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
        const double ux = Real(outUp), uy = Real(outUp + 4), uz = Real(outUp + 8);
        StoreFloat(outForward, Single(fx * cosine + Single(ux * sine)));
        StoreFloat(outForward + 4, Single(fy * cosine + Single(sine * uy)));
        StoreFloat(outForward + 8, Single(fz * cosine + Single(uz * sine)));
        StoreFloat(outUp, Single(ux * cosine + Single(-fx * sine)));
        StoreFloat(outUp + 8, Single(uz * cosine + Single(-fz * sine)));
        StoreFloat(outUp + 4, Single(-fy * sine + Single(cosine * uy)));
    }
    else
    {
        // A roll: up turns around the axis that points forward
        const double turned = Single(done * Real(kRollTurn) - Real(kRollBegin)), angle = kind == kRollLeft ? -turned : turned;
        const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
        const double ux = Real(outUp), uy = Real(outUp + 4), uz = Real(outUp + 8);
        const double sideX = Single(Single(uz * fy - Single(uy * fz)) * sine);
        const double sideY = Single(Single(ux * fz - Single(uz * fx)) * sine);
        const double sideZ = Single(Single(uy * fx - Single(ux * fy)) * sine);
        StoreFloat(outUp + 8, Single(uz * cosine + sideZ));
        StoreFloat(outUp + 4, Single(uy * cosine + sideY));
        StoreFloat(outUp, Single(ux * cosine + sideX));
    }
    Cross(out + 12, outUp, outForward);
    return 1;
})
