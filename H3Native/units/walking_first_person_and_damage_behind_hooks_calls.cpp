// Three large functions with a hook of ours around them: how characters walk, how the weapon in the player's hands moves, and what
// happens when something gets hurt.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "comes_from.h"
#include "cseries/random_seeds.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/mixing_boards.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820C0CC8, mixing_board_get_weight);
H3_GAME_FUNCTION(820D63F8, game_time_timer_update);
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820D7278, smooth_number_update);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820DF7D8, animation_channel_advance_if_playing);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820F52C8, object_get_timer_block_index);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F5AF0, object_damage_aftermath);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(821022B8, animation_get_dominant_animation);
H3_GAME_FUNCTION(8211A078, value_approach_target);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(8211A288, user_trigger_get);
H3_GAME_FUNCTION(8211A2B8, user_input_weapon_get);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(822A64C8, player_unlock_achievement);
H3_GAME_FUNCTION(822B19F8, direction_step_limited);
H3_GAME_FUNCTION(822FBB38, animation_channel_get_seconds_remaining);
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);
H3_GAME_FUNCTION(82324F70, unit_get_parent_seat_definition);
H3_GAME_FUNCTION(82327440, unit_target_outside_view);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(823387D0, object_damage_sections_by_blast);
H3_GAME_FUNCTION(82339050, object_damage_health);
H3_GAME_FUNCTION(823396B8, object_damage_shield);
H3_GAME_FUNCTION(82339C80, object_describe_hit);
H3_GAME_FUNCTION(82339FB0, object_push_by_damage);
H3_GAME_FUNCTION(8233A1F0, damage_get_amount);
H3_GAME_FUNCTION(8233BFA8, vehicle_find_passengers);
H3_GAME_FUNCTION(8233C260, damage_pass_to_riders);
H3_GAME_FUNCTION(8233CE18, object_break_off_parts);
H3_GAME_FUNCTION(8233D3F0, damage_get_seat_share);
H3_GAME_FUNCTION(82473DA8, first_person_animation_ended);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(82474C60, first_person_begin_blending);
H3_GAME_FUNCTION(82474F30, first_person_camera_matrix_update);
H3_GAME_FUNCTION(82475C10, player_weapon_note_animation_events);
H3_GAME_FUNCTION(82475CE0, first_person_update_bones);
H3_GAME_FUNCTION(82478170, first_person_play_custom_animation);
H3_GAME_FUNCTION(824782D0, player_update_first_person_animation);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::names;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kGameGlobalsTag = 0x827CF604;  // the tag with settings of the game

    namespace names = h3::native::names;  // the game's own names for animations

    using namespace h3::native::cseries::vectors;

    // What two directions have in common (the scalar product)
    double Dot(const Vector& a, const Vector& b) { return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y))); }
    // scale * a + b
    Vector ScaleAndAdd(const Vector& a, double scale, const Vector& b)
    {
        return {Single(a.x * scale + b.x), Single(a.y * scale + b.y), Single(a.z * scale + b.z)};
    }
    // The objects that are bipeds, vehicles or giants, one bit for each type
    constexpr uint32_t kUnitTypes = 0x1003;
    bool IsUnit(uint32_t data) { return (ShiftBit(Signed8(Load8(data + 154))) & kUnitTypes) != 0; }
    // Does this animation channel play something?
    bool IsPlaying(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }
}

// Works out how fast a character moves in the next step: along the ground, through the air, or freely. A slope makes it slower or
// faster, and it is pushed onto the ground a little so that it doesn't jump at every bump. Our hook (biped_physics.cpp) makes that push
// smaller when the game runs with more steps in a second.
//   In:  r3 memory: what is kept from step to step {.., +12 the last tick, +16 what was wanted then}
//        r4 result: {+0 bits: 1 falls, 0x10 may be faster than its speed, 0x20 was that, .., +12 gets the speed, .., +100 the speed of
//          the ground}
//        r5 body: how the character is now, see below
//        r7 speed: its speed over the ground
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(820E7A38, walking_find_speed, {
    const uint32_t memory = ctx.r3.u32, result = ctx.r4.u32, body = ctx.r5.u32, speed = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // The body {.., +8 the settings, +12 bits, .., +32 its highest speed, .., +144 which way the ground looks, +156 how much it is held
    // back, +160 forward, .., +172 how strong it is pushed down, +176 (byte) 1: not at all, .., +272 up, .., +296 which way it leans, +308
    // its real speed, .., +332 gravity, .., +340 what is wanted: forward, left, up, +352 how fast it changes its speed on the ground, +356
    // in the air}
    constexpr uint32_t kWalksOrFalls = 1, kIsInAir = 4, kIsPushedLess = 8, kFalls = 0x10, kIsHeldBack = 0x20, kFollowsGround = 0x40,
        kMayBeFaster = 0x800;
    const uint32_t bits = Load32(body + 12), settings = Load32(body + 8), wasFaster = frame.Address(0), step = frame.Address(8),
        way = frame.Address(24);
    const uint32_t mayBeFaster = (bits & kMayBeFaster) != 0 ? 1 : 0;
    const Vector wanted = ReadVector(body + 340), forward = ReadVector(body + 160);
    const double highest = Real(body + 32);
    // How much gravity adds in one tick
    const auto AfterGravity = [&](double z) { return -Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(body + 332) - z); };
    Store8(wasFaster, 0);
    uint32_t answer = memory;
    bool falls = false;
    if ((bits & kWalksOrFalls) == 0)
    {
        // It can move in all directions, and does so at once
        const Vector up = ReadVector(body + 272), left = Cross(up, forward);
        const auto Mix = [&](double f, double l, double u) {
            const double sum = Single(l * Single(wanted.y * highest) + Single(f * Single(highest * wanted.x)));
            return Single(u * Single(wanted.z * highest) + sum);
        };
        WriteVector(result + 12, {Mix(forward.x, left.x, up.x), Mix(forward.y, left.y, up.y), Mix(forward.z, left.z, up.z)});
    }
    else if ((bits & kIsInAir) != 0)
    {
        // In the air it can steer a little
        const Vector now = ReadVector(speed);
        StoreFloat(way, Single(Single(highest * Single(forward.x * wanted.x - Single(forward.y * wanted.y))) - now.x));
        StoreFloat(way + 4, Single(Single(highest * Single(wanted.y * forward.x + Single(forward.y * wanted.x))) - now.y));
        // One that may be faster can also stop its fall
        StoreFloat(way + 8, mayBeFaster != 0 && -now.z < 0 ? -now.z : 0);
        ctx.f1.f64 = Real(body + 356);
        answer = Call(ctx, base, direction_step_limited, speed, way, step, 0u, mayBeFaster, wasFaster);
        falls = (bits & kFalls) != 0;
        WriteVector(result + 12, ScaleAndAdd(ReadVector(step), 1, ReadVector(speed)));
        StoreFloat(result + 20, AfterGravity(Real(result + 20)));
    }
    else
    {
        // On the ground: which way does it go there?
        const Vector ground = ReadVector(body + 144), upright{0, 0, 1};
        const bool followsGround = (bits & kFollowsGround) != 0;
        if (followsGround)
        {
            // Exactly along the ground, however steep that is. If it looks straight into the ground, another direction has to do
            for (const Vector& ahead : {forward, upright, Vector{1, 0, 0}})
            {
                WriteVector(step, Cross(ground, ahead));
                Call(ctx, base, vector3d_normalize, step);
                if (ctx.f1.f64 != 0)
                    break;
            }
            const Vector side = ReadVector(step);
            WriteVector(way, Cross(side, ground));
            Call(ctx, base, vector3d_normalize, way);
            const Vector ahead = ReadVector(way);
            WriteVector(step, {Single(wanted.x * ahead.x + Single(wanted.y * side.x)),
                Single(wanted.x * ahead.y + Single(wanted.y * side.y)),
                               Single(wanted.x * ahead.z + Single(wanted.y * side.z))});
        }
        else if (constexpr uint32_t kThousandth = 0x8203AA78; ground.z > Real(kThousandth))
        {
            // As seen from above it goes where it wants to, and the ground says how much that goes up or down
            const double x = Single(forward.x * wanted.x - Single(forward.y * wanted.y)),
                y = Single(wanted.y * forward.x + Single(forward.y * wanted.x));
            StoreFloat(step, x);
            StoreFloat(step + 4, y);
            StoreFloat(step + 8, Single(wanted.z - Single(Single(ground.y * y + Single(x * ground.x)) / ground.z)));
        }
        else
        {
            // The ground is a wall: go up or down on it, and to the side
            constexpr uint32_t kFive = 0x82024264;
            Copy(step, body + 296, 12);
            WriteVector(way, Cross(upright, ReadVector(step)));
            Call(ctx, base, vector3d_normalize, way);
            if (ctx.f1.f64 != 0)
            {
                const double angle = Real(settings + 116);
                ctx.f1.f64 = angle;
                Call(ctx, base, math_cosine);
                const double cosine = Single(ctx.f1.f64);
                ctx.f1.f64 = angle;
                Call(ctx, base, math_sine);
                ctx.f1.f64 = Single(ctx.f1.f64);
                ctx.f2.f64 = cosine;
                Call(ctx, base, vector3d_rotate_about_axis, step, way);
            }
            // Of both directions, only what lies in the wall counts
            const Vector lean = ReadVector(step), side = ReadVector(way);
            const Vector ahead = ScaleAndAdd(ground, -Dot(ground, lean), lean), aside = ScaleAndAdd(ground, -Dot(ground, side), side);
            StoreFloat(step, Single(wanted.x * ahead.x + Single(wanted.y * aside.x)));
            StoreFloat(step + 4, Single(wanted.x * ahead.y + Single(wanted.y * aside.y)));
            StoreFloat(step + 8, Single(Single(Single(wanted.x * ahead.z + Single(wanted.y * aside.z)) + wanted.z) * Real(kFive)));
        }
        Call(ctx, base, vector3d_normalize, step);

        // How fast: slower on the way up, and faster or slower on the way down {.., +88 on a steep way down, +92 on a steep way up, ..,
        // +100 from where on it counts as down, +104 from where on as steep, +108 and +112 the same for up}. The original compares with
        // +100 twice, so on the way down there is nothing in between, and +104 is never used
        const auto OnSlope = [&](double rises) -> double {
            if (!(rises > Real(settings + 100)))
                return Real(settings + 88);
            if (!(rises < Real(settings + 112)))
                return Real(settings + 92);
            const double begin = Real(settings + 108);
            if (!(rises > begin))
                return 1;
            const double much = Single(Single(Real(settings + 92) - 1) * Single(rises - begin));
            return Single(Single(much / Single(Real(settings + 112) - begin)) + 1);
        };
        const Vector direction = ReadVector(step), now = ReadVector(speed);
        double length = Single(std::sqrt(Dot({wanted.z, wanted.y, wanted.x}, {wanted.z, wanted.y, wanted.x})));
        if (!followsGround)
            length = Single(OnSlope(direction.z) * length);
        const double fast = Single(highest * length);
        WriteVector(step, {Single(Single(direction.x * fast) - now.x), Single(Single(direction.y * fast) - now.y),
                           Single(Single(direction.z * fast) - now.z)});
        ctx.f1.f64 = Real(body + 352);
        answer = Call(ctx, base, direction_step_limited, speed, step, way, 0u, mayBeFaster, wasFaster);
        falls = True(answer) && !followsGround && (bits & kFalls) != 0;

        // Push it onto the ground, more when it is fast
        Vector change = ReadVector(way);
        const auto IsPushed = [&] {
            return Load8(body + 176) == 0 && int32_t(Load32(TlsSlot(ctx, tls::kPhysicsConstants) + 24) - Load32(TlsSlot(ctx, kGameTime) + 12)) <= 0;
        };
        if (IsPushed())
        {
            // {most, least} with bit 8, and without it
            constexpr uint32_t kPushes = 0x820328DC, kPerSpeed = 0x82000A54;  // 1 / 2.2
            const uint32_t limits = (bits & kIsPushedLess) != 0 ? kPushes : kPushes + 8;
            const double most = Real(limits), least = Real(limits + 4);
            const double total = Single(std::sqrt(Dot({now.x, now.z, now.y}, {now.x, now.z, now.y})));
            double push = Single(Single(total * Real(kPerSpeed)) * most);
            push = push > least ? push : least;
            push = push < most ? push : most;
            if (Real(body + 172) > 0)
                push = Single(Real(body + 172) * push);
            change = ScaleAndAdd(ground, -push, change);
        }
        if ((bits & kIsHeldBack) != 0)
        {
            const double rest = Single(1 - Real(body + 156));
            change.x = Single(rest * change.x);
            change.y = Single(rest * change.y);
        }
        if (falls)
            change.z = AfterGravity(change.z);
        WriteVector(result + 12, ScaleAndAdd(change, 1, now));
    }

    // On the ground the speed may only change as much as the wishes did since the last tick, and a bit more. So a wall that stopped the
    // character is felt in the next tick, too
    constexpr uint32_t kChangesAtOnce = 4;
    if ((Load32(Load32(body + 8)) & kChangesAtOnce) == 0 && (Load32(body + 12) & kIsInAir) == 0)
    {
        const uint32_t last = Load32(memory + 12);
        if (last != kNone && Load32(TlsSlot(ctx, kGameTime) + 12) - 1 == last)
        {
            const Vector before = ReadVector(memory + 16), ofGround = ReadVector(result + 100), real = ReadVector(body + 308);
            const Vector was = ScaleAndAdd(ofGround, -1, real), to = ReadVector(result + 12);
            WriteVector(way, ScaleAndAdd(was, -1, to));
            const double x = Single(ofGround.x + Single(wanted.x - before.x)), y = Single(ofGround.y + Single(wanted.y - before.y)),
                z = Single(ofGround.z + Single(wanted.z - before.z));
            ctx.f1.f64 = Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) + 0.5);
            answer = Call(ctx, base, vector3d_clamp_length, way);
            WriteVector(result + 12, ScaleAndAdd(ReadVector(way), 1, was));
        }
        Copy(memory + 16, body + 340, 12);
        Store32(memory + 12, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    const auto SetBit = [&](uint32_t bit, bool isSet) { Store32(result, isSet ? Load32(result) | bit : Load32(result) & ~bit); };
    SetBit(1, falls);
    SetBit(0x10, mayBeFaster != 0);
    SetBit(0x20, Load8(wasFaster) != 0);
    return answer;
})

// Something gets hurt. The damage first meets what the object sits in or hangs on, from the outside to the inside: each of them takes a
// part of it (its shield, then its body) and gives on the rest. Our hook (damage_log.cpp) can write down every hit.
//   In:  r3 damage: the hit, 148 bytes, see below
//        r4 object: what is hit
//        r5 node: (16 bits) which part of the body
//        r6 region: (16 bits) which region of the model
//        r7 material: (16 bits) which of its materials, or -1
//        r8 normal: where the surface that was hit looks to, or 0
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(820F43C8, object_cause_damage, {
    const uint32_t damage = ctx.r3.u32, object = ctx.r4.u32, node = ctx.r5.u32, region = ctx.r6.u32, material = ctx.r7.u32, normal = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    // The hit {+0 its tag, +4 bits, +8 the player who did it, +12 the unit, +16 (byte) the team, .., +48 where it comes from, +60 a
    // direction, .., +84 how much of the full amount, +88 and +92 how hard, .., +105 (byte) hurts in any case, .., +124 how healthy the
    // object is, +128 (16 bits) the material, +130 (16 bits) not known, .., +136 (byte) two bits how it kills, six bits what kind it is,
    // .., +144 which material the explosion found}
    constexpr uint32_t kByExplosion = 1, kKills = 4, kOnSeats = 0x100, kOnlyThis = 0x200, kFromOutside = 0x1000, kNoRiders = 0x4000,
        kOnSections = 0x10000, kNotOnShield = 0x20, kDoesNotTell = 0x80;                          // bits of the hit
    constexpr uint32_t kNeverOnBody = 0x40, kNeverOnShield = 0x200, kSpecialKind = 0x20000;  // bits of its tag (+20); the last one isn't known
    constexpr uint32_t kMultiplayer = 2;
    constexpr uint32_t kHit = 48;
    const uint32_t definition = TagData(Load32(damage)), kind = definition + 16, player = Load32(damage + 8);
    const uint32_t driverIsEnemy = frame.Address(16), sideCounted = frame.Address(20), enemies = frame.Address(92),
        number = frame.Address(96);
    const uint32_t chain = frame.Address(112), description = frame.Address(176);
    // What becomes of the damage at one object {+0 the material, +4 the object's health data, +8 (16 bits) a number of the part of the
    // body, +12 which region, +16 which part, +20 the normal, +24 how much at first, +28 how much is left, +32 how much of the shield is
    // gone, +36 and +40 how much was done to the body, +44 and +46 (16 bits) parts that are gone or damaged, +48 bits}, 60 bytes
    const uint32_t report = frame.Address(32);
    constexpr uint32_t kIsDeleted = 4, kByFriend = 0x10, kSideCounted = 0x20, kIsKilled = 0x40, kIsTarget = 0x100, kIsSpecial = 0x200;
    Store8(sideCounted, 0);
    Store32(enemies, 0);
    Store8(driverIsEnemy, 0);
    const uint32_t onlyPlayers = Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer ? 1 : 0;
    const uint32_t hasEnemies = Call(ctx, base, vehicle_find_passengers, object, onlyPlayers, 0u, player, driverIsEnemy, enemies);
    Call(ctx, base, damage_get_amount, damage, definition, kind, object, sideCounted);
    const double amount = ctx.f1.f64;

    // Which objects are hurt? Usually this one and everything that it sits in or hangs on
    uint32_t count = 0;
    if ((Load32(damage + 4) & (kByExplosion | kKills | kOnlyThis | kOnSeats)) != 0)
    {
        Store32(chain, object);
        count = 1;
    }
    else if ((Load32(damage + 4) & kFromOutside) != 0)
    {
        // Only one: what it hangs on, if it can't be hurt itself
        const uint32_t parent = Load32(Data(ctx, object) + 16), info = Call(ctx, base, object_get_damage_info, object);
        Store32(chain, info == 0 && parent != kNone ? parent : object);
        count = 1;
    }
    else
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            Store32(chain + count++ * 4, next);
    // Is it hurt through those? {bits: 0x10 not its body, 0x40 not its shield, ..}
    const uint32_t info = Call(ctx, base, object_get_damage_info, object);
    const uint32_t infoBits = info != 0 ? Load32(info) : 0;
    const bool reachesBody = (infoBits & 0x10) == 0, reachesShield = (infoBits & 0x40) == 0;

    uint32_t material16 = Signed16(material), answer = info;
    bool wasWoken = false;
    double left = amount;
    for (int32_t i = int32_t(count) - 1; i >= 0; --i)
    {
        const bool isLast = i == 0;
        const uint32_t hurt = Load32(chain + i * 4), data = Data(ctx, hurt);
        // Its model says how much it can take
        uint32_t health = 0, model = 0;
        if (hurt != kNone)
            if (const uint32_t tag = Load32(TagData(Load32(data)) + 64); tag != kNone)
            {
                model = TagData(tag);
                if (int32_t(Load32(model + 136)) > 0)
                    health = Load32(model + 140);
            }
        SetToZero(report, 60);
        StoreFloat(report + 24, amount);
        Store16(report + 8, kNone);
        StoreFloat(report + 28, left);
        const auto AddBit = [&](uint32_t bit) { Store32(report + kHit, Load32(report + kHit) | bit); };
        if (isLast)
            AddBit(kIsTarget);
        // One that is played by a person, hurt by another one
        if (Load16(damage + 130) != 0xFFFF && Load32(damage + 8) != kNone && IsUnit(data) && Load32(data + 380) != kNone)
            Store16(damage + 130, kNone);
        const auto Push = [&] {
            const uint32_t bits = Load32(damage + 4);
            Store8(frame.Address(15), bits & kByExplosion);
            Store8(frame.Address(7), bits >> 13 & 1);
            ctx.f1.f64 = Single(Real(damage + 92) * Real(damage + 84));
            Call(ctx, base, object_push_by_damage, hurt, Load32(damage), Load32(report + 16), damage + 8, 0u, damage + 60, damage + 48,
                Load32(report + kHit) >> 8 & 1);
        };
        // Some things get another material, for as long as somebody holds something that protects them
        const auto SetMaterial = [&](uint32_t to) { Store16(damage + 128, to); };
        const auto CheckMaterial = [&](uint32_t at) {
            SetMaterial(Load16(Call(ctx, base, object_get_timer_block_index, at, hurt, uint32_t(Load16(damage + 128)))));
        };
        if (health == 0)
            Push();
        else
        {
            Store32(report + 4, health);
            const uint32_t part = Signed16(node);
            if (int32_t(part) >= 0 && int32_t(part) < int32_t(Load32(health + 208)))
                Store16(report + 8, Load16(part * 16 + Load32(health + 212)));

            // Which material was hit? {.., +6 (16 bits) which part of the health, .., +16 (16 bits) the material}, 20 bytes each
            constexpr uint32_t kUsual = 222, kOfShield = 220;
            const uint32_t materials = Load32(model + 128);
            if (hurt == object && material16 != kNone)
            {
                Store32(report, material16 * 20 + materials);
                SetMaterial(Load16(material16 * 20 + materials + 16));
            }
            else if ((Load32(damage + 4) & kByExplosion) != 0)
            {
                // The explosion has looked for the nearest one
                const uint32_t found = Load32(damage + 144), entry = found * 20 + materials;
                if (int32_t(found) >= 0 && int32_t(found) < int32_t(Load32(model + 124)) && Load16(damage + 128) == Load16(entry + 16))
                {
                    Store32(report, entry);
                    material16 = Signed16(found);
                }
                else
                    SetMaterial(Load16(health + kUsual));
            }
            else if (hurt == object)
                SetMaterial(Load16(health + kUsual));
            CheckMaterial(number + 2);
            Store32(report + 12, isLast ? Signed16(region) : kNone);
            Store32(report + 16, isLast ? part : kNone);
            Store32(report + 20, isLast ? normal : 0);

            // Is this a part that the shield doesn't cover?
            constexpr uint32_t kHasNoShield = 0x100;
            const int32_t which = int16_t(Load32(report) != 0 ? Load16(Load32(report) + 6) : Load16(health + 8));
            const bool isBare = which >= 0 && which < int32_t(Load32(health + 196))
                && (Load32(Load32(health + 200) + which * 68 + 4) & kHasNoShield) != 0;
            if (left == 0 && isLast)
            {
                if (Real(data + 252) > 0 && !isBare)
                {
                    SetMaterial(Load16(health + kOfShield));
                    StoreFloat(damage + 124, Real(data + 252));
                }
                CheckMaterial(number);
            }
            if (left > 0 || Load8(damage + 105) != 0 || Real(damage + 88) > 0)
            {
                bool kills = (Load32(damage + 4) & kKills) != 0;
                Call(ctx, base, object_set_vector_192, hurt, damage + 8, 0u);
                Push();
                if (Load8(sideCounted) != 0)
                    AddBit(kSideCounted);
                if (const uint32_t team = Signed8(Load8(damage + 16)); team != kNone && IsUnit(data)
                    && True(Call(ctx, base, teams_are_friendly, Load32(data + 376), team)))
                    AddBit(kByFriend);
                if ((Load32(definition + 20) & kSpecialKind) != 0)
                    AddBit(kIsSpecial);

                // A blow from behind kills at once
                constexpr uint32_t kIsBiped = 1, kIsVehicle = 2, kIsBlow = 2, kIsFall = 3, kFromBehind = 2;
                constexpr uint32_t kHasTeam = 0x1003;  // bipeds, vehicles and giants
                const auto Type = [&] { return ShiftBit(uint32_t(Load8(ObjectEntry(ctx, hurt) + 3))); };
                const auto IsOpen = [&] {
                    if ((Type() & kIsBiped) == 0)
                        return false;
                    const uint32_t seat = Call(ctx, base, unit_get_parent_seat_definition, hurt);
                    return seat == 0 || (Load32(seat) >> 20 & 1) != 0;
                };
                if (isLast && IsOpen() && (Load32(damage + 4) & kOnlyThis) == 0 && Load16(definition + 16) == kIsBlow
                    && True(Call(ctx, base, unit_target_outside_view, hurt, damage + 48)) && (Load32(data + 276) >> 8 & 1) == 0
                    && ((Type() & kHasTeam) == 0
                        || !True(Call(ctx, base, teams_are_friendly, Signed8(Load8(damage + 16)), Load32(Data(ctx, hurt) + 376)))))
                {
                    Store8(damage + 136, (Load8(damage + 136) & 0xFC) | kFromBehind);
                    kills = true;
                }
                // What is outside keeps a part of it away from those who sit inside
                if (i + 1 < int32_t(count))
                {
                    Call(ctx, base, damage_get_seat_share, damage, hurt, Load32(chain + i * 4 + 4));
                    StoreFloat(report + 28, Single(ctx.f1.f64 * Real(report + 28)));
                }
                constexpr uint32_t kNeverKilledAtOnce = 0x80, kIsDead = 4;
                if ((Load32(health) & kNeverKilledAtOnce) != 0 || (Load16(data + 276) & 1) != 0)
                    kills = false;
                if (kills && (Load32(data + 276) & kIsDead) == 0)
                {
                    AddBit(kIsKilled);
                    Call(ctx, base, object_destroy_or_kill, hurt, damage, damage + 8, report,
                        (Load32(damage + 4) & kDoesNotTell) == 0 ? 1u : 0u, uint32_t(Load8(damage + 136)));
                }

                // First its shield
                if ((Load32(damage + 4) & kNotOnShield) == 0 && (Load32(definition + 20) & kNeverOnShield) == 0
                    && (!isBare || Load8(damage + 105) != 0 || Load16(definition + 16) == kIsFall) && Real(data + 244) > 0)
                    if (isLast || (reachesShield && (Load32(Load32(report + 4)) & 1) != 0))
                        Call(ctx, base, object_damage_shield, hurt, kind, damage, report);
                // Then those who sit in it
                if (!True(Call(ctx, base, game_is_network_client)))
                {
                    const uint32_t bits = Load32(damage + 4);
                    if ((bits & kOnSeats) == 0 && (Type() & kIsVehicle) != 0 && (bits & kNoRiders) == 0 && isLast && Load32(report + 4) != 0
                        && ((bits & kFromOutside) == 0 || (Load32(health) & 0x100) != 0))
                        Call(ctx, base, damage_pass_to_riders, damage, hurt);
                }
                // Then its body
                if ((Load32(definition + 20) & kNeverOnBody) == 0 && (isLast || (reachesBody && (Load32(Load32(report + 4)) & 2) != 0)))
                {
                    if ((Load32(damage + 4) & kOnSections) != 0)
                    {
                        ctx.f1.f64 = Real(report + 28);
                        Call(ctx, base, object_damage_sections_by_blast, damage, 0u, hurt, report);
                    }
                    Call(ctx, base, object_damage_health, hurt, kind, damage, report);
                }

                // The first one that was really hurt wakes up, and says which effect fits: that of its shield if this took the most
                const double toShield = Real(report + 32), toBody = Real(report + 36), toBodyToo = Real(report + 40), least = Real(kAlmostNothing);
                if (!wasWoken && (toShield > least || toBody > least || toBodyToo > least))
                {
                    double shown = 0;
                    if (toShield > (toBodyToo > toBody ? toBodyToo : toBody))
                    {
                        SetMaterial(Load16(Load32(report + 4) + kOfShield));
                        shown = Real(data + 252);
                    }
                    else if (const double healthy = Real(data + 248); healthy > 0)
                        shown = healthy < 1 ? healthy : 1;
                    StoreFloat(damage + 124, shown);
                    CheckMaterial(number + 4);
                    Call(ctx, base, object_wake, hurt);
                    wasWoken = true;
                }
            }
        }

        if (Load32(data + 160) != kNone)
            if (const uint32_t gone = Load16(report + 44), damaged = Load16(report + 46); gone != 0 || damaged != 0)
                Call(ctx, base, object_break_off_parts, object, gone, damaged);
        Call(ctx, base, object_describe_hit, hurt, damage, report, description);
        const uint32_t state = Load32(description + 4);
        if ((state & 1) != 0 && True(hasEnemies))
            if (const uint32_t killer = Load32(damage + 8); killer != kNone)
            {
                // It is gone, with enemies in it. The kind of hit says with what
                constexpr uint32_t kThisKind = 59, kAchievement = 47, kAchievementForThree = 48, kThree = 3;
                if (Load8(damage + 136) >> 2 == kThisKind && Load8(driverIsEnemy) != 0)
                    Call(ctx, base, player_unlock_achievement, killer, kAchievement);
                if (int32_t(Load32(enemies)) >= int32_t(kThree))
                    Call(ctx, base, player_unlock_achievement, killer, kAchievementForThree);
            }
        // In a match, only the console that leads it says what is gone
        if (True(Call(ctx, base, game_is_network_client)))
            Store32(description + 4, state & ~1u);
        answer = Call(ctx, base, object_damage_aftermath, hurt, description);
        if ((Load32(report + kHit) & kIsDeleted) != 0)
        {
            answer = Call(ctx, base, game_is_network_client);
            if (!True(answer))
                answer = Call(ctx, base, object_delete, hurt);
        }
        left = Real(report + 28);
    }
    return answer;
})

// One step of what a player sees of the weapons in their own hands: they sway when the player moves or turns, change from one animation
// to the next, and are held in another way when nothing has happened for a while. Our hook (first_person_weapons.cpp) can write it down,
// and makes one of the changes between animations shorter when the game runs with more steps in a second.
//   In:  r3 user: which user of this console
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(82474FF0, first_person_update, {
    const uint32_t user = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    constexpr uint32_t kUserSize = 9264, kHandSize = 4540, kFirstHand = 48;
    constexpr uint32_t kHasAngles = 1, kOwnWaits = 0x10, kOwnPlays = 0x20, kOwnGoes = 0x40;  // bits of the view
    // The view {+0 bits, +4 the unit, .., +48 two hands, .., +9128 a timer, .., +9140 how much the other hand holds the weapon, .., +9152
    // two numbers: how fast it moves, +9160 their speeds, +9168 how fast it turns, +9176 their speeds, +9184 two angles where it looks,
    // +9192 how far it has turned}
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kUserSize, unit = Load32(view + 4), data = Data(ctx, unit);
    Call(ctx, base, first_person_camera_matrix_update, user);
    if (const uint32_t isSpecial = Call(ctx, base, player_update_first_person_animation, user); True(isSpecial))
        return isSpecial;
    const auto Seconds = [&] { return Real(TlsSlot(ctx, kGameTime) + 8); };
    const uint32_t aim = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * 108 + 972;

    // How the weapon sways: the weapon's tag can say how fast it begins to do that, and how fast it gets
    double begins = Real(0x82001300), most = Real(0x82022BBC), turnBegins = Real(0x820009C8), turnMost = Real(0x820397E4);  // 72, 15, 27, 6
    if (const uint32_t weapon = Load32(view + 60); weapon != kNone)
    {
        const uint32_t tag = TagData(Load32(Data(ctx, weapon)));
        for (const auto& [number, at] : {std::pair{&begins, 1136}, {&most, 1140}, {&turnBegins, 1144}, {&turnMost, 1148}})
            if (const double own = Real(tag + at); own != 0)
                *number = own;
    }
    // Moves a number towards a goal, with a soft beginning and end
    const auto Approach = [&](uint32_t number, uint32_t itsSpeed, double goal, double begin, double fastest, double least) {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = goal;
        ctx.f2.f64 = Seconds();
        ctx.f3.f64 = begin;
        ctx.f4.f64 = fastest;
        ctx.f5.f64 = least;
        Call(ctx, base, value_approach_target, number, itsSpeed);
    };
    // How far it has turned in a tick, as a speed from -1 to 1
    const auto Turned = [&](double angle) -> double {
        const double seconds = Seconds(), rate = Single(angle / seconds);
        if (!(rate > -1))
            return -1;
        return Single(angle * Single(1 / seconds)) < 1 ? rate : 1;
    };
    Approach(view + 9152, view + 9160, Real(data + 496), begins, most, -1);
    Approach(view + 9156, view + 9164, Real(data + 500), begins, most, -1);
    const double aside = Turned(Real(view + 9192)), up = Turned(-Real(view + 9196));
    Approach(view + 9168, view + 9176, aside, turnBegins, turnMost, -1);
    Approach(view + 9172, view + 9180, up, turnBegins, turnMost, -1);

    // How far has the player turned since the last tick?
    const uint32_t bits = Load32(view);
    if ((bits & kHasAngles) != 0)
    {
        constexpr uint32_t kWholeTurn = 0x827614DC, kHalfTurn = 0x827614E0;
        const double half = Real(kHalfTurn), whole = Real(kWholeTurn);
        for (uint32_t at = 0; at < 8; at += 4)
        {
            // The shorter way around
            double angle = Single(Real(aim + at) - Real(view + 9184 + at));
            if (!(angle < half))
                angle = Single(angle - whole);
            if (!(angle > -half))
                angle = Single(angle + whole);
            StoreFloat(view + 9192 + at, angle);
        }
    }
    else
        Store64(view + 9192, 0);
    Copy(view + 9184, aim, 8);
    Store32(view, bits | kHasAngles);

    uint32_t hasAny = 0;
    for (uint32_t which = 0; which < 2; ++which)
    {
        // A hand {+0 bits: 1 holds something, 2 is seen, .., +12 the weapon, +16 the way it is held, .., +44 its animation, .., +148 how
        // far it is from one pose to the next, .., +188 the movement now, .., +220 an animation for walking, .., +272 one for a weapon
        // that is charged, .., +336 a number and its speed, not known, +344 (2 bytes each) for how many ticks nothing has happened, +346
        // how many it may be, +348 counts down, +350 ticks until the next shot, .., +1132 how many bones}
        const uint32_t hand = view + kFirstHand + which * kHandSize, animation = hand + 44, blend = hand + 148, walk = hand + 220,
            charge = hand + 272;
        const uint32_t waysOfHolding = Load32(hand + 16);
        if (Short(hand + 350) > 0)
            Store16(hand + 350, Load16(hand + 350) - 1);
        hasAny |= Call(ctx, base, player_weapon_note_animation_events, user, which) & 0xFF;
        if ((Load32(hand) & 1) != 0)
        {
            const uint32_t weapon = Data(ctx, Load32(hand + 12));
            const auto Movement = [&] { return Load32(hand + 188); };
            const auto Blend = [&](uint32_t seconds) {
                ctx.f1.f64 = Real(seconds);
                Call(ctx, base, first_person_begin_blending, user, which);
            };
            // The movement goes on. Has it come to its end?
            if (True(Call(ctx, base, animation_state_keyframes_enabled, animation)))
            {
                constexpr uint32_t kEvent = 0x82473750, kEventForSecond = 0x82473768;  // functions that hear what happens in it
                const uint32_t bones = TlsSlot(ctx, tls::kFirstPersonBones) + (user * 2 + which) * 4096;
                const bool goesOn = True(Call(ctx, base, animations_step, animation, which == 0 ? kEvent : kEventForSecond, user,
                    Load32(hand + 1132), bones + 2048, bones))
                    && IsPlaying(animation) && (Load8(animation + 50) & 2) == 0
                        && !True(Call(ctx, base, animation_state_needs_start, animation));
                if (!goesOn)
                {
                    const uint32_t now = Load32(view);
                    if ((now & kOwnWaits) != 0)
                    {
                        // An animation of its own has waited for that
                        Store32(view, (now & ~kOwnWaits) | kOwnGoes);
                        Call(ctx, base, first_person_play_custom_animation, user);
                    }
                    else
                    {
                        if ((now & kOwnPlays) != 0)
                            Store32(view, now & 0xFFFFFE0F);
                        Call(ctx, base, first_person_animation_ended, user, which);
                    }
                }
            }

            // On top of it: walking
            constexpr uint32_t kTenth = 0x82022DBC, kWalkEnds = 0x8202AEE0, kWalkBegins = 0x82058684;  // 0.1; 0.27 and 0.13 seconds
            constexpr uint32_t kAnyway = 31;
            const Vector goes = ReadVector(data + 496);
            const double fast = Single(std::sqrt(Dot({goes.z, goes.y, goes.x}, {goes.z, goes.y, goes.x})));
            bool walks = fast > Real(kTenth);
            if (Load8(Data(ctx, Load32(view + 4)) + 154) == 0 && True(Call(ctx, base, unit_state_ask_at_28, Load32(view + 4))))
                walks = false;
            if (IsPlaying(walk))
            {
                if (walks)
                    StoreFloat(walk + 20, !(fast > 0.5) ? 0.5 : fast < 1 ? fast : 1);
                Call(ctx, base, animation_channel_advance_if_playing, animation, walk, 0u, 0u);
                if (!walks || Load32(walk + 4) == names::kSprint)
                {
                    Call(ctx, base, animation_state_initialize, walk);
                    if (!walks && Movement() == names::kIdle)
                        Blend(kWalkEnds);
                }
            }
            if (walks && !IsPlaying(walk) && True(Call(ctx, base, animation_state_keyframes_enabled, animation)))
            {
                Call(ctx, base, animation_manager_start_named, animation, walk, waysOfHolding, names::kCurrent, names::kMoving, kAnyway);
                const h3::native::ComesFrom place(ctx, 0x82475684);  // our hook looks for this call
                Blend(kWalkBegins);
            }

            // And a weapon that is charged, and trembles more and more
            if (IsPlaying(charge))
            {
                if (Movement() == names::kOvercharged)
                {
                    constexpr uint32_t kPerPicture = 0x8202AED4, kPictures = 0x8202AF7C;  // 1 / 30, 30
                    Call(ctx, base, animation_manager_start_named, animation, charge, waysOfHolding, names::kCurrent,
                        names::kOverchargedJitter, kAnyway);
                    const double more = Single(Single(Real(weapon + 408) + 1) * Seconds()),
                        at = Single(Real(charge + 24) * Real(kPerPicture));
                    Call(ctx, base, animation_channel_get_length_seconds, charge);
                    ctx.f2.f64 = ctx.f1.f64;
                    ctx.f1.f64 = Single(more * 2 + at);
                    Call(ctx, base, game_fmod);
                    ctx.f1.f64 = Single(Single(ctx.f1.f64) * Real(kPictures));
                    Call(ctx, base, animation_state_seek, charge);
                }
                else
                    Call(ctx, base, animation_state_initialize, charge);
            }
            Approach(hand + 336, hand + 340, 0, Real(0x82024440), Real(0x820397E4), 0);  // 9, 6
            if (Real(hand + 336) == 1)
                StoreFloat(hand + 340, 0);
            Call(ctx, base, game_time_timer_update, blend);
            if ((Load16(blend + 10) & 2) != 0)
            {
                StoreFloat(blend, 0);
                Store16(blend + 10, 0);
                StoreFloat(blend + 4, 0);
            }

            // When nothing happens for a while, the player looks at the weapon
            Call(ctx, base, user_trigger_get, user);
            bool isStill = ctx.f1.f64 == 0;
            if (isStill)
            {
                isStill = int16_t(Call(ctx, base, user_input_weapon_get, user)) == -1 && Real(hand + 336) == 0;
                for (const uint32_t at : {9152u, 9156u, 9168u, 9172u})
                    isStill = isStill && Real(view + at) == 0;
            }
            if (!isStill)
            {
                Store16(hand + 344, 0);
                if (Movement() == names::kPosing)
                    Call(ctx, base, first_person_try_to_start_movement, user, which, names::kIdle, 1u);
            }
            else if (Movement() != names::kIdle)
                Store16(hand + 344, 0);
            else
            {
                // {.., +72 from and +76 to how many seconds, +80 how likely it is that nothing happens even then}
                const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 348);
                if (Load16(hand + 346) == 0)
                {
                    const double least = Real(settings + 72), span = Single(Real(settings + 76) - least);
                    const double seconds = Single(span * NextRandomUnit(h3::native::cseries::random_seeds::LocalRandomSeed()) + least);
                    const double perSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
                    Store16(hand + 346, ToWhole(Single(seconds * perSecond + 0.5)));
                }
                const uint32_t ticks = Load16(hand + 344) + 1;
                Store16(hand + 344, ticks);
                if (int16_t(ticks) > int32_t(SignedShort(hand + 346)))
                {
                    Store16(hand + 346, 0);
                    const double chance = Real(settings + 80);
                    if (!(NextRandomUnit(h3::native::cseries::random_seeds::LocalRandomSeed()) < chance))
                        Call(ctx, base, first_person_try_to_start_movement, user, which, names::kPosing, 1u);
                }
            }
            if ((Load32(hand) & 2) != 0)
                Call(ctx, base, first_person_update_bones, user, which);
        }
        Store16(hand + 348, Load16(hand + 348) - 1);
    }
    if (hasAny == 0)
        Store32(view, Load32(view) & ~kHasAngles);
    if (!(Real(view + 9132) == 0))
        Call(ctx, base, game_time_timer_update, view + 9128);

    // Does the other hand hold on to the weapon, too?
    constexpr uint32_t kNotAtAll = 1, kFully = 3;  // goals of a weight
    const uint32_t holds = view + 9140;
    if (Load32(view + kFirstHand + 16) == names::kDual || Load32(view + 4) == kNone)
    {
        // No, it has a weapon of its own. {how much, +2 at first, +4 how long, +6 how long yet, .., +9 (byte) the goal}
        Store16(holds + 2, Load16(holds));
        Store16(holds + 4, 0);
        Store16(holds + 6, 0);
        Store8(holds + 9, 0);
        Store8(holds + 9, kNotAtAll);
        Store16(holds, Load16(h3::native::mixing_boards::kWeightGoals + kNotAtAll * 2));
        return Call(ctx, base, smooth_number_update, holds);
    }
    // As it does on the body that others see
    using namespace h3::native::mixing_boards;
    const uint32_t holder = Load32(view + 4), body = Data(ctx, holder);
    bool holdsOnBody = true;
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, holder) + 3))) & 1) != 0)
    {
        const uint32_t animations = SignedShort(body + 336) + body, board = Load32(animations + 116), weight = frame.Address(16);
        const uint32_t weights = Load32((board <= 2 ? board * kBoardSize + kBoards : 0) + 20);
        Call(ctx, base, mixing_board_get_weight, weight, animations, kWeaponIk, 1u);
        holdsOnBody = Load8((Load32(kEntrySizes) + 37) * kWeaponIk + weights + animations) != kNotAtAll && Short(weight) > 0;
    }
    // And the movement must let it. {.., +10 (16 bits) bits of an animation}
    constexpr uint32_t kHandIsFree = 8, kHandComesNow = 0x80;
    const uint32_t main = view + kFirstHand + 44;
    bool lets = false, comesNow = false;
    if (IsPlaying(main))
    {
        const uint32_t played = Call(ctx, base, animation_get_dominant_animation, main);
        lets = played == 0 || (Load16(played + 10) & kHandIsFree) == 0;
        if (Load32(main + 4) == names::kReady)
        {
            // Just before the end of taking it out
            Call(ctx, base, animation_channel_get_seconds_remaining, main);
            comesNow = ctx.f1.f64 < Real(0x8202AEE0);
        }
        if ((Load16(played + 10) & kHandComesNow) != 0)
            comesNow = true;
    }
    const bool isHeld = (lets && holdsOnBody) || comesNow;
    ctx.f1.f64 = Real(isHeld ? 0x82058684 : 0x8203AA44);  // 0.13 or 0.07 seconds
    Call(ctx, base, smooth_number_set_goal, holds, isHeld ? kFully : kNotAtAll, isHeld ? 2u : 3u);
    return Call(ctx, base, smooth_number_update, holds);
})
