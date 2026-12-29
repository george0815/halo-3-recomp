// The long sounds of objects, places and effects; and what happens when a weapon fires.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.
// The functions with H3_REPLACE_BEHIND_HOOK_.. are called by a hook of ours in H3Recomp/hooks, which adds something to them.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820905C8, game_state_is_4_or_5);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B368, player_help_aiming);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE108, object_get_first_independent_parent);
H3_GAME_FUNCTION(820C0AA8, projectile_get_ai_velocity_scale);
H3_GAME_FUNCTION(820D83C0, unit_weapon_ready_part);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820F8E38, sound_get_distance);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82100748, weapon_is_dual_wielded);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82128430, sound_source_get);
H3_GAME_FUNCTION(821289E8, looping_sound_update);
H3_GAME_FUNCTION(82129D58, sound_set_doppler);
H3_GAME_FUNCTION(821301A8, target_takes_plasma_tracking);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(821F7968, looping_sound_find);
H3_GAME_FUNCTION(82200528, looping_sound_find_newest);
H3_GAME_FUNCTION(82276BA8, player_event_slot_take);
H3_GAME_FUNCTION(8228C500, world_point_before_wall);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82324588, unit_adjust_shot_start);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(823400D8, projectile_split);
H3_GAME_FUNCTION(8234B628, weapon_get_barrel_marker_name);
H3_GAME_FUNCTION(8234BA40, object_get_model_source);
H3_GAME_FUNCTION(8234BB00, unit_get_controlling_unit);
H3_GAME_FUNCTION(8234BF00, weapon_barrel_can_fire);
H3_GAME_FUNCTION(82350250, projectile_spread_rotate);
H3_GAME_FUNCTION(823511E8, weapon_has_autofire_charge_trigger);
H3_GAME_FUNCTION(82351588, weapon_may_hit_region);
H3_GAME_FUNCTION(823A9430, object_may_be_made_here);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(823AAA10, weapon_tell_fired);  // tells the other consoles about the shots of a weapon
H3_GAME_FUNCTION(8251C360, actor_get_launch_direction);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return ctx.f1.f64;
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return ctx.f1.f64;
    }
}

// Keeps a long sound (an engine, a waterfall, an alarm, music ..) going in this tick: does its owner still want it, can one of the players
// hear it, where is it? Begins it, goes on with it or lets it end, and deletes its entry once nobody needs it any more.
//   In:  r3 the entry's handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821FE5C0, looping_sound_entry_update, {
    // An entry {.., +2 (byte) state, +3 (byte) what the sound belongs to, +4 (16 bits) bits, +8 how strong, +12 the sound's tag, +16 a number
    // that is passed on, +20 the object, +24 name of the object's function that turns it on, or whose sound it is, +26 (byte) .., 28 bytes}
    constexpr uint32_t kEntryBytes = 28;  // the list's place in the thread's list
    enum : uint32_t { kBegins = 0, kGoesOn = 1, kEnds = 2, kIsOver = 3 };       // states
    enum : uint32_t { kOfScenery = 0, kOfObject = 1, kUntilTick = 4 };           // whom it belongs to, or 4: it ends at a tick
    enum : uint32_t  // bits of an entry
    {
        kAlwaysOn = 0x1, kTurnedOff = 0x2, kFadesOut = 0x4, kFadesQuickly = 0x8, kOtherState = 0x10, kIsLinked = 0x20, kEntry100 = 0x100,
        kHasBegun = 0x200, kEntry800 = 0x800
    };
    enum : uint32_t { kPlaysOnce = 0x2, kIsHeardFar = 0x8, kFollowsObject = 0x10, kFollowsAll = 0x20, kIsHeardFar2 = 0x40 };  // bits of the tag
    constexpr uint32_t kListenerBytes = 80;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, handle, kEntryBytes), tag = TagData(Load32(entry + 12));
    const uint32_t strength = frame.Address(52), source = frame.Address(112);
    const auto Kind = [&] { return uint32_t(int32_t(int8_t(Load8(entry + 3)))); };
    const auto SetBits = [&](uint32_t bits) { Store16(entry + 4, bits); };
    StoreFloat(strength, Real(entry + 8));
    const uint32_t firstBits = Load16(entry + 4);
    const bool hasBegun = (firstBits & kHasBegun) != 0;

    // Should it be heard now? Either the entry says so itself, or a function of the object, such as how fast an engine turns
    bool isOn;
    if ((firstBits & kAlwaysOn) == 0)
    {
        uint32_t objectTag = kNone, object = kNone;
        if (Kind() == kOfObject)
        {
            if (const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, Load32(entry + 20), kNone); data != 0)
                objectTag = Load32(data);
            object = Load32(entry + 20);
        }
        isOn = True(Call(ctx, base, object_get_function_value, object, Load32(entry + 24), objectTag, strength, frame.Address(16)));
    }
    else
        isOn = (firstBits & (kTurnedOff | kEntry800)) == 0;

    // Whose sound is it, and from which source does it come?
    // (the original looks the entry up again for the first question)
    const uint32_t again = TlsElement(ctx, tls::kLoopingSounds, handle, kEntryBytes);
    uint32_t whose = handle, from = kNone;
    if (Load8(again + 3) == kOfScenery && Load8(again + 26) != 255)
        whose = Load32(again + 12) | 0x8000;
    else if (Load8(again + 3) == kUntilTick)
        whose = Load32(again + 24) | 0xA000;
    const uint32_t kind = Kind();
    const uint32_t tagBits = Load32(tag);
    if (((tagBits & kFollowsObject) != 0 && kind == kOfObject) || (tagBits & kFollowsAll) != 0)
        from = kind == kOfObject && Load32(entry + 20) != kNone ? Load32(entry + 20) : handle | 0x2000;

    const auto Update = [&] {
        const uint32_t state = Load8(entry + 2);
        if (!isOn && (state == kIsOver || !hasBegun))
        {
            // It is over, or it never began
            if (state != kIsOver)
                Store8(entry + 2, kIsOver);
            return;
        }
        enum : uint32_t { kNotFar = 1, kOnlyWhenNear = 2 };
        uint32_t how = (tagBits & kIsHeardFar) == 0 ? kNotFar : 0;
        if ((ShiftBit(kind) & 0xE) != 0 && (tagBits & kIsHeardFar2) == 0)
            how |= kOnlyWhenNear;
        Store16(source, 0);
        Call(ctx, base, sound_source_get, handle, source);
        const uint32_t sourceBits = Load16(source);
        const double farthest = Real((sourceBits & 8) != 0 ? source + 64 : tag + 16);
        const uint32_t bits = Load16(entry + 4);
        const uint32_t choice = ((bits & kOtherState) != 0 ? 1u : 0u) | ((bits & kEntry100) != 0 ? 4u : 0u) | (Kind() == kUntilTick ? 16u : 0u);

        // Is one of the players near enough?
        if ((how & kOnlyWhenNear) != 0 && (sourceBits & 2) == 0)
        {
            const double most = Single(farthest * farthest);
            uint32_t listener = Load32(kSoundSystem) + 182;
            bool isHeard = false;
            for (uint32_t user = 0; user < 4 && !isHeard; ++user, listener += kListenerBytes)
                if (Load8(listener) != 0)
                {
                    Call(ctx, base, sound_get_distance, user, source);
                    isHeard = !(ctx.f1.f64 > most);
                }
            if (!isHeard)
            {
                SetBits(Load16(entry + 4) & ~kHasBegun);
                return;
            }
        }
        const auto Play = [&](uint32_t what) {
            return True(Call(ctx, base, looping_sound_update, Load32(entry + 12), how, whose, from, Load32(entry + 16), source, what,
                choice));
        };
        const auto MarkBegun = [&] { SetBits(Load16(entry + 4) | kHasBegun); };
        if (!isOn)
        {
            // Not wanted any more: it fades out, either as its tag says or as the game's settings do
            constexpr uint32_t kFourSeconds = 0x8202A1A4, kHundredth = 0x820334A8;
            double seconds = Real(kZero);
            if ((bits & kFadesOut) != 0)
            {
                const uint32_t settings = Load32(kGameGlobalsTag), list = Load32(settings + 188) != 0 ? Load32(settings + 192) : 0;
                const uint32_t fading = Load32(list + 44);
                seconds = Real(fading != kNone ? TagData(fading) + 84 : kFourSeconds);
            }
            else if ((bits & kFadesQuickly) != 0)
                seconds = Real(kHundredth);
            ctx.f1.f64 = seconds;
            Store8(entry + 2, Play(kEnds) ? kIsOver : kEnds);
            MarkBegun();
            return;
        }

        // While a film of the level is shown, the sounds of vehicles don't begin anew
        constexpr uint32_t kVehicles = 2;
        const uint32_t switches = TlsSlot(ctx, tls::kCinematics);
        bool goesOn = switches != 0 && Load8(switches + 5) != 0 && Kind() == kOfObject &&
            (ShiftBit(Load8(TlsElement(ctx, tls::kObjects, Load32(entry + 20), 16) + 3)) & kVehicles) != 0;
        goesOn = goesOn || (ShiftBit(uint32_t(int32_t(int8_t(Load8(entry + 2))))) & (1u << kBegins | 1u << kGoesOn)) != 0;
        Store8(entry + 2, goesOn ? kGoesOn : kBegins);
        ctx.f1.f64 = Real(kZero);
        if (Play(goesOn ? kGoesOn : kBegins))
        {
            // Played to its end
            if ((Load32(tag) & kPlaysOnce) != 0)
                SetBits(Load16(entry + 4) | kTurnedOff);
            Store8(entry + 2, kIsOver);
            MarkBegun();
            return;
        }

        // It goes on. Its pitch depends on how fast it moves towards the player
        if (from != kNone)
        {
            const uint32_t moving = frame.Address(192);
            Call(ctx, base, memory_copy, moving, source, 76u);
            if (Load8(entry + 3) == kOfObject)
            {
                const uint32_t object = Load32(entry + 20), up = frame.Address(24), forward = frame.Address(40), axes = frame.Address(64);
                Call(ctx, base, object_get_origin, object, moving + 12);
                Call(ctx, base, object_get_orientation, object, forward, up);
                // How the object is turned: forward, left, up. The result goes into the first copy, not the one that is used (an error in
                // the game)
                const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8);
                const double ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
                Copy(axes, forward, 12);
                StoreFloat(axes + 12, Single(fz * uy - Single(uz * fy)));
                StoreFloat(axes + 16, Single(uz * fx - Single(fz * ux)));
                StoreFloat(axes + 20, Single(fy * ux - Single(uy * fx)));
                Copy(axes + 24, up, 12);
                Call(ctx, base, matrix3x3_to_quaternion, axes, source + 24);
                Call(ctx, base, object_get_velocities, Load8(entry + 3) == kOfObject ? Load32(entry + 20) : kNone, moving + 40, 0u);
            }
            const uint32_t settings = Load32(kSoundSystem);
            if (Load8(settings + 152) != 0 && Load8(settings + 153) != 0 && Load8(settings + 154) != 0)
            {
                const uint32_t playing = Call(ctx, base, looping_sound_find, from);
                if (playing != kNone)
                    if (const uint32_t state = Call(ctx, base, datum_try_and_get, Load32(kSoundImpulses), playing); state != 0)
                        Call(ctx, base, sound_set_doppler, state, moving, Load8(settings + 160) & 1u);
            }
        }
        MarkBegun();
    };
    Update();

    // Delete the entry when it is over and was only there for this one time
    const uint32_t bits = Load16(entry + 4);
    if (Load8(entry + 2) == kIsOver && (bits & (kTurnedOff | kFadesOut | kFadesQuickly)) != 0 && (bits & kAlwaysOn) != 0)
    {
        if (Call(ctx, base, looping_sound_find_newest, Load32(entry + 12)) == handle)
        {
            // Others may wait for this one
            const uint32_t sound = Load32(entry + 12), linked = Call(ctx, base, looping_sound_find_newest, sound);
            if (linked != kNone)
                if (const uint32_t other = TlsElement(ctx, tls::kLoopingSounds, linked, kEntryBytes); Load32(other + 12) == sound)
                    Store16(other + 4, Load16(other + 4) & ~kIsLinked);
        }
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLoopingSounds), handle);
    }
    return ctx.r3.u32;
})

// Fires one barrel of a weapon: works out from where and in which direction, turns the direction a little by chance, makes the shots
// (projectiles), tells the other consoles about them, and hurts what is right in front of the barrel if the weapon does that.
//   In:  r3 weapon; r4 barrel, 0 or 1; r5 shots whose way is known already, from another console {+0 which shot, +4 (byte) 1 the place that it
//        hits is known: +8, +20 (byte) 1 how it breaks up is known: +22 (16 bits) the number that the chance begins with; 24 bytes}; r6 how
//        many of those; r7 (byte) 1 if another console decided that it fires
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8234EBA0, weapon_barrel_fire, {
    // The weapon's data {.., +16 what it hangs on, .., +353 (byte) 1 somebody holds it, +364 who, .., +374 (16 bits) bits, +382 (byte) and +420
    // the part and the object that it is locked on to, +432 (16 bits) how many shots the second trigger adds, +436 the barrels}
    constexpr uint32_t kBarrels = 436, kBarrelBytes = 52, kBarrelTagBytes = 308, kMarkerBytes = 112, kMostMarkers = 64;
    // A barrel now {.., +4 (16 bits) bits, +6 (16 bits) shots since the trigger was pulled, .., +14 (16 bits) shots since the last one that
    // glows, +16 .., +28 how far the shots spread now (0 to 1), .., +44 (16 bits) shots to add, +46 (byte) which muzzle is next}
    constexpr uint32_t kTurnsOneShot = 0x20;
    enum : uint32_t  // bits of a barrel's tag
    {
        kHelpsAiming = 0x1, kFromMuzzle = 0x8, kSpreadsLess = 0x20, kIgnoresHolder = 0x40, kAllTheSameWay = 0x80, kAiAimsFromMiddle = 0x100,
        kOneMuzzleAtATime = 0x1000, kNeedsLock = 0x2000, kIgnoresLock = 0x10000, kKnowsWeapon = 0x40000
    };
    constexpr uint32_t kNumbers = 0x820249C8, kFullTurn = kNumbers, kToRadians = kNumbers + 1548, kTooShort = kNumbers - 188;
    constexpr uint32_t kOneOf65535 = 0x82000B34, kNobody = kNumbers + 19800, kNoMovement = 0x8203AA90;
    constexpr uint32_t kUnits = 4099, kVehicles = 2;  // kinds of objects, one bit each

    const uint32_t weapon = ctx.r3.u32, barrelIndex = uint32_t(int32_t(int16_t(ctx.r4.u32))), known = ctx.r5.u32;
    const int32_t knownCount = int32_t(ctx.r6.u32);
    const bool isTold = True(ctx.r7.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8944);
    // Room on the stack, by its place in the original
    const auto Room = [&](uint32_t place) { return frame.Address(place - 80); };
    const uint32_t answer = Room(80), direction = Room(88), target = Room(104), spreadAt = Room(116), middle = Room(120), start = Room(136);
    const uint32_t speedAt = Room(192), moverSpeed = Room(200), ownSpeed = Room(224), keptDirection = Room(264), owner = Room(280);
    const uint32_t message = Room(304), beforeWall = Room(336), eye = Room(368), center = Room(384), description = Room(400);
    const uint32_t messages = Room(1040), markers = Room(1552);
    const uint32_t newDirection = description + 40, newUp = description + 52, newSpeed = description + 64;

    const uint32_t data = Data(ctx, weapon), barrel = data + kBarrels + barrelIndex * kBarrelBytes, definition = TagData(Load32(data));
    const uint32_t barrelTag = Load32(definition + 1120) + barrelIndex * kBarrelTagBytes;
    const uint32_t holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t shooter = Call(ctx, base, unit_get_controlling_unit, weapon);
    const bool isOneOfTwo = True(Call(ctx, base, weapon_is_dual_wielded, weapon));
    Call(ctx, base, unit_weapon_ready_part, holder, weapon);
    double calm = ctx.f1.f64;  // 0 the weapon has just been taken out, 1 it is ready: how much its best values count
    uint32_t messageCount = 0;
    Call(ctx, base, memory_fill, messages, 0u, 512u);

    // Which hand is it in? 0 the only weapon, 1 the first and 2 the second of two
    const auto WeaponIn = [](uint32_t holderData, uint32_t slotAt) {
        const uint32_t slot = uint32_t(int32_t(int8_t(Load8(holderData + slotAt))));
        return slot != kNone ? Load32(holderData + (slot + 152) * 4) : kNone;
    };
    uint32_t hand = 0;
    if (holder != kNone)
        if (const uint32_t holderData = Data(ctx, holder); Load8(holderData + 602) != 255 && Load8(holderData + 603) != 255)
            hand = WeaponIn(holderData, 603) == weapon ? 2 : 1;
    if ((Load32(definition + 428) & 0x8000000) != 0)
        calm = isOneOfTwo ? one : zero;
    const double notCalm = Single(one - calm);

    // In a network game of several players: who makes the shots? The console that decides, and for some weapons each one for itself
    enum : uint32_t { kEachForItself = 1, kBoth = 2 };
    constexpr uint32_t kTakesPart = 4, kDecides = 5;
    const uint32_t gameMode = Load8(TlsSlot(ctx, tls::kGameGlobals) + 20);
    bool isTheSame = false, tellsOthers = false, makesShots = true;
    if (gameMode == kTakesPart || gameMode == kDecides)
    {
        const uint32_t kind = Load16(barrelTag + 52);
        if (kind == kBoth)
        {
            tellsOthers = true;
            makesShots = gameMode == kTakesPart || isTold;
        }
        else if (kind != kEachForItself)
        {
            tellsOthers = true;
            isTheSame = true;
            makesShots = isTold && gameMode != kTakesPart;
        }
    }

    // Where does the shot come out? One place, or several
    const uint32_t name = Call(ctx, base, weapon_get_barrel_marker_name, weapon, barrelIndex);
    const uint32_t model = Call(ctx, base, object_get_model_source, weapon);
    uint32_t found = Call(ctx, base, object_markers_get, model, name, markers, kMostMarkers, 0u);
    if ((found & 0xFFFF) == 0 || (Load32(barrelTag) & kFromMuzzle) == 0)
        found = 1;
    const int32_t muzzles = int16_t(found);
    const auto MuzzlePlace = [&](uint32_t muzzle) { return markers + muzzle * kMarkerBytes + 96; };
    if (muzzles > 1)
    {
        double x = Real(kNoMovement), y = Real(kNoMovement + 4), z = Real(kNoMovement + 8);
        for (int32_t muzzle = 0; muzzle < muzzles; ++muzzle)
        {
            const uint32_t place = MuzzlePlace(uint32_t(muzzle));
            x = Single(x + Real(place));
            y = Single(Real(place + 4) + y);
            z = Single(Real(place + 8) + z);
        }
        // The original turns the number of muzzles into a real one by way of the place on the stack where the target will be. The last two of
        // these 8 bytes are never written again, and go into the projectile together with the target: so they have to be the same
        Store64(target, uint64_t(int64_t(muzzles)));
        const double part = Single(one / Single(double(muzzles)));
        StoreFloat(middle, Single(x * part));
        StoreFloat(middle + 4, Single(y * part));
        StoreFloat(middle + 8, Single(z * part));
    }
    else if (muzzles > 0)
        Copy(middle, MuzzlePlace(0), 12);

    // For some weapons, one of the shots goes to the side, more than the others
    constexpr uint32_t kFactor = 0x19660D, kStep = 0x3C6EF35F;  // of the chance
    uint32_t seed = weapon, turned = kNone;
    if ((Load16(barrel + 4) & kTurnsOneShot) != 0)
    {
        seed = weapon * kFactor + kStep;
        turned = uint32_t(int32_t(seed >> 16) % muzzles);
    }
    uint32_t event = 0xFFFF;
    if (const uint32_t projectile = Load32(barrelTag + 164); projectile != kNone && shooter != kNone && makesShots)
        if (const uint32_t player = Load32(Data(ctx, shooter) + 380); player != kNone)
            event = Call(ctx, base, player_event_slot_take, player, Load8(TagData(projectile) + 424) << 2 & 0xFC);

    // Makes a direction as long as 1, if it isn't much too short for that. (The order of adding changes the last digits)
    const auto Normalize = [&](uint32_t at, bool addsUpFirst) {
        const double x = Real(at), y = Real(at + 4), z = Real(at + 8), first = Single(y * y);
        const double square = addsUpFirst ? Single(x * x + Single(z * z + first)) : Single(z * z + Single(x * x + first));
        const double length = Single(std::sqrt(square));
        if (std::fabs(length) < Real(kTooShort))
            return;
        const double by = Single(one / length);
        StoreFloat(at, Single(by * x));
        StoreFloat(at + 4, Single(by * y));
        StoreFloat(at + 8, Single(by * z));
    };
    // Finds a shot whose way is known already
    const auto FindKnown = [&](uint32_t shot, uint32_t what) -> uint32_t {
        for (int32_t i = 0; i < knownCount; ++i)
            if (const uint32_t entry = known + uint32_t(i) * 24; Load8(entry + what) != 0 && Load32(entry) == shot)
                return entry;
        return 0;
    };

    // What is known about the muzzle that shoots now
    struct
    {
        uint32_t marker;                    // where it is {.., +60 forward, .., +84 up, .., +96 its place}
        uint32_t projectile, thing, count;  // what comes out, or another object in place of that; and how many at once
        bool isAimed, isMoved;              // a player aims; the shot begins on a lift or a ship
        double along;                       // how fast the one who shoots moves in the direction of the shot
        double spread, speed;               // how far to the side and how fast, if an AI character has chosen that, or 0
    } now;

    // What does the muzzle shoot, and how many at once? The barrel's tag: {.., +118 (16 bits) how many, .., +164 the projectile, +180 the one for the
    // second shot and later, .., +196 damage right in front, .., +212 another object in place of the projectile}
    const auto ChooseProjectile = [&] {
        uint32_t later;
        if (barrelIndex == 0 && Short(data + 432) > 0)
        {
            // The second barrel's projectiles together with the first
            const uint32_t second = Load32(definition + 1120) + kBarrelTagBytes;
            now.count = Load16(barrelTag + 118) * Load16(data + 432);
            now.projectile = Load32(second + 164);
            now.thing = Load32(second + 212);
            Store16(data + 432, 0);
            later = Load32(second + 180);
        }
        else
        {
            now.projectile = Load32(barrelTag + 164);
            later = Load32(barrelTag + 180);
            now.thing = Load32(barrelTag + 212);
            now.count = Load16(barrelTag + 118);
        }
        if (later != kNone && Load16(barrel + 6) > 1)
            now.projectile = later;
    };

    // What the projectile will follow: an object, and which part of it
    const auto SetTarget = [&](uint32_t object, uint32_t part) {
        Store32(target, object);
        Store16(target + 4, part);
    };

    // Helps a player with aiming. `aim` is what they aim at {.., +4 the object, +8 which part of it, +12 how surely}
    const auto HelpPlayer = [&](uint32_t player, uint32_t aim) {
        const bool isFirst = WeaponIn(Data(ctx, holder), 602) == weapon;
        const uint32_t bits = Load32(barrelTag), aimedAt = Load32(aim + 4), locked = Load32(data + 420);
        const bool isKind1 = Load16(definition + 1032) == 1;
        if ((bits & kHelpsAiming) != 0 && !isKind1 && aimedAt != kNone && Real(aim + 12) > zero)
        {
            // The shot follows what the player aims at. The charged shot of a weapon like the plasma pistol only if that isn't dead
            bool follows = true;
            if (True(Call(ctx, base, weapon_has_autofire_charge_trigger, weapon, 1u)) && barrelIndex == 1)
                follows = True(Call(ctx, base, target_takes_plasma_tracking, aim));
            if (follows)
                SetTarget(aimedAt, Load32(aim + 8));
        }
        else if (locked != kNone && (bits & kIgnoresLock) == 0)
        {
            if ((bits & kNeedsLock) != 0 || isKind1)
                SetTarget(locked, uint32_t(int32_t(int8_t(Load8(data + 382)))));
        }
        else
            Call(ctx, base, player_help_aiming, player, aim, now.projectile, isFirst ? 1u : 0u, start, middle, direction);
    };

    // An AI character decides for itself in which direction, and how strong. Gives false if it doesn't shoot
    const auto AskActor = [&](uint32_t actor) {
        const bool fromMiddle = (Load32(barrelTag) & kAiAimsFromMiddle) != 0;
        const uint32_t shoots =
            Call(ctx, base, actor_get_launch_direction, actor, fromMiddle ? middle : start, direction, speedAt, spreadAt, target);
        if ((Load32(barrelTag) & kNeedsLock) != 0 && Load32(target) != kNone)
        {
            // Only vehicles, and people of a certain kind, can be followed
            const uint32_t object = TlsElement(ctx, tls::kObjects, Load32(target), 16), type = Load8(object + 3);
            if (type == 0 ? Load16(Load32(object + 12) + 582) == 0xFFFF : type != 1)
                SetTarget(kNone, 0xFFFF);
        }
        if (!True(shoots))
            return false;
        now.spread = Real(spreadAt);
        now.speed = Real(speedAt);
        return true;
    };

    // The one who holds the weapon has a part in the direction. Gives false if they don't want to shoot
    const auto BeginAtHolder = [&] {
        const uint32_t holderData = holder != kNone ? Data(ctx, holder) : 0;
        // Not if the barrel does without them, and not if they are dead
        if ((Load32(barrelTag) & kIgnoresHolder) != 0 || holder == kNone || (Load32(holderData + 276) & 4) != 0)
            return true;
        const uint32_t next = Load32(holderData + 668);
        uint32_t unit = holder, player = Load32(holderData + 380), actor = Load32(holderData + 364), aim = holderData + 532;
        uint32_t moveBy = 0;
        const uint32_t putsOnLine = Load32(TagData(Load32(holderData)) + 248) >> 3 & 1;
        if (player != kNone)
        {
            // Where a player's shots come from, for each hand
            if (int32_t(hand) >= 0 && int32_t(hand) < int32_t(Load32(barrelTag + 136)))
                moveBy = Load32(barrelTag + 140) + hand * 12;
            now.isAimed = true;
        }
        // Who controls the thing that it sits in?
        for (uint32_t other = next; other != kNone;)
        {
            const uint32_t otherData = Data(ctx, other);
            unit = other;
            aim = otherData + 532;
            other = Load32(otherData + 668);
            player = Load32(otherData + 380);
            actor = Load32(otherData + 364);
        }
        uint32_t ownDirection = 1;
        if (actor != kNone && Load16(TlsElement(ctx, tls::kActors, actor, 2700) + 2314) == 4)
            ownDirection = 0;
        if (next != kNone)
            ownDirection = 0;
        Call(ctx, base, unit_adjust_shot_start, unit, start, direction, ownSpeed, moveBy, putsOnLine, ownDirection);
        if ((Load32(holderData + 172) & 8) != 0)
        {
            // On a lift or a ship, the shot moves along with that
            Call(ctx, base, object_get_center_of_mass, unit, center);
            now.isMoved = True(Call(ctx, base, object_early_mover_transform_point, unit, center, moverSpeed, Room(952), 1u, 0u));
        }
        const double byZ = Single(Real(ownSpeed + 8) * Real(direction + 8));
        now.along = Single(Real(direction) * Real(ownSpeed) + Single(Real(ownSpeed + 4) * Real(direction + 4) + byZ));
        if (now.along < zero)
            now.along = zero;

        // It must not begin behind a wall
        const bool fromMuzzle = (Load32(barrelTag) & kFromMuzzle) != 0;
        if (fromMuzzle || Load32(holderData + 380) != kNone)
        {
            if (fromMuzzle)
                Copy(start, now.marker + 96, 12);
            Call(ctx, base, unit_get_eye_place, holder, eye);
            const uint32_t ignored = Call(ctx, base, object_get_first_independent_parent, holder);
            if (True(Call(ctx, base, world_point_before_wall, eye, start, beforeWall, ignored)))
                Copy(start, beforeWall, 12);
        }
        if (muzzles == 1)
            Copy(middle, start, 12);
        if (player != kNone)
            HelpPlayer(player, aim);
        else if (actor != kNone)
            return AskActor(actor);
        return true;
    };

    // Turns the muzzle's upper side around the direction by any angle, and then the direction around that by a small one
    const auto TurnToTheSide = [&] {
        const double toRadians = Real(kToRadians), least = Single(Real(barrelTag + 64) * toRadians);
        const double more = Single(Real(barrelTag + 68) * toRadians - least);
        const auto Chance = [&] {
            seed = seed * kFactor + kStep;
            return Single(Single(double(seed >> 16)) * Real(kOneOf65535));
        };
        const double angle = Single(more * Chance() + least), around = Single(Chance() * Real(kFullTurn));
        struct Three { double x, y, z; };
        // Turns a vector around an axis: `added` is what the axis adds to it, `side` what goes to the side
        const auto Turn = [&](const Three& v, const Three& axis, double by, bool isSecond) {
            const double cosine = Single(Cosine(ctx, base, by)), sine = Single(Sine(ctx, base, by));
            const Three side = { Single(v.y * axis.z - Single(v.z * axis.y)), Single(v.z * axis.x - Single(v.x * axis.z)),
                Single(v.x * axis.y - Single(v.y * axis.x)) };
            const double dot = Single(axis.z * v.z + Single(v.x * axis.x + Single(v.y * axis.y)));
            const double added = Single(dot * Single(one - cosine));
            // (the original rounds the first number of the second turn in another place)
            const double x = isSecond ? Single(cosine * v.x + Single(added * axis.x)) : Single(added * axis.x + Single(v.x * cosine));
            const double y = Single(axis.y * added + Single(v.y * cosine)), z = Single(axis.z * added + Single(v.z * cosine));
            return Three{ Single(-(side.x * sine - x)), Single(-(side.y * sine - y)), Single(-(side.z * sine - z)) };
        };
        const Three forward = { Real(direction), Real(direction + 4), Real(direction + 8) };
        const Three up = { Real(now.marker + 84), Real(now.marker + 88), Real(now.marker + 92) };
        const Three result = Turn(forward, Turn(up, forward, around, false), angle, true);
        StoreFloat(direction, result.x);
        StoreFloat(direction + 4, result.y);
        StoreFloat(direction + 8, result.z);
    };

    // The direction of one shot, which begins with that of the muzzle: a bit to the side, by chance
    const auto ChooseDirection = [&](uint32_t shot) {
        // How far may it go to the side? More the longer the weapon shoots, less when it is ready
        if (now.spread == zero)
        {
            const double least = Real(barrelTag + 104) != zero ? Real(barrelTag + 104) : Real(barrelTag + 128);
            const double most = Real(barrelTag + 108) != zero ? Real(barrelTag + 108) : Real(barrelTag + 132);
            const double leastNow = Single(Real(barrelTag + 128) * notCalm + Single(least * calm));
            const double mostNow = Single(Real(barrelTag + 132) * notCalm + Single(most * calm));
            now.spread = Single(Single(mostNow - leastNow) * Real(barrel + 28) + leastNow);
        }
        if ((Load32(barrelTag) & kSpreadsLess) == 0 || (Load16(data + 374) & 0x80) == 0)
        {
            constexpr uint32_t kText = 0x82042E18, kFile = 0x82042E00, kLine = 7301;  // for reports about the chance
            ctx.f2.f64 = now.spread;
            ctx.f1.f64 = Single(notCalm * Real(barrelTag + 124) + Single(Real(barrelTag + 100) * calm));
            Call(ctx, base, direction_randomize, TlsSlot(ctx, tls::kRandomState), kText, kFile, kLine, newDirection, ctx.r8.u32, ctx.r9.u32,
                newDirection);
        }
        if ((Load32(barrelTag) & kAllTheSameWay) != 0)
        {
            if (shot == 0)
                Copy(keptDirection, newDirection, 12);
            else
                Copy(newDirection, keptDirection, 12);
        }
        Normalize(Call(ctx, base, vector3d_perpendicular, newDirection, newUp), false);
        ctx.f1.f64 = Real(barrelTag + 120);
        Call(ctx, base, projectile_spread_rotate, newDirection, newUp, uint32_t(Load16(barrelTag + 116)), ctx.r6.u32, shot,
            now.count & 0xFFFF);
    };

    // Makes the shot faster in its own direction
    const auto Faster = [&](double by) {
        StoreFloat(newSpeed, Single(by * Real(newDirection) + Real(newSpeed)));
        StoreFloat(newSpeed + 4, Single(Real(newDirection + 4) * by + Real(newSpeed + 4)));
        StoreFloat(newSpeed + 8, Single(Real(newDirection + 8) * by + Real(newSpeed + 8)));
    };

    // Its speed: that of the one who shoots, of the lift or ship, and for an AI character the one that it chose
    const auto ChooseSpeed = [&] {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(newSpeed + i, Single(Real(newDirection + i) * now.along));
        if (now.isMoved)
        {
            const double forward = Single(Real(newDirection) * Real(moverSpeed) +
                Single(Real(moverSpeed + 8) * Real(newDirection + 8) + Single(Real(moverSpeed + 4) * Real(newDirection + 4))));
            for (uint32_t i = 0; i < 12; i += 4)
            {
                const double toTheSide = Single(Real(moverSpeed + i) - Single(Real(newDirection + i) * forward));
                StoreFloat(newSpeed + i, Single(toTheSide + Real(newSpeed + i)));
            }
        }
        if (now.speed > zero)
            if (const double usual = Real(TagData(Load32(barrelTag + 164)) + 572); now.speed < usual)
            {
                double scale = one;
                if (shooter != kNone && Load32(Data(ctx, shooter) + 380) == kNone)
                {
                    Call(ctx, base, projectile_get_ai_velocity_scale, Load32(barrelTag + 164));
                    scale = ctx.f1.f64;
                }
                Faster(Single(-(usual * scale - now.speed)));
            }
    };

    // One in so many shots glows, so that one sees where they go
    const auto IsOneThatGlows = [&] {
        bool glows = true;
        if (Real(barrel + 16) != zero)
        {
            const uint32_t since = Load16(barrel + 14);
            Store16(barrel + 14, since + 1);
            glows = int16_t(since) >= Short(barrelTag + 46);
        }
        if (glows)
            Store16(barrel + 14, 0);
        return glows;
    };

    // Notes for the projectile from which vehicle or giant it was shot, and the weapon or seat on that
    const auto NoteVehicle = [&](uint32_t shotData) {
        uint32_t on = weapon;
        for (uint32_t parent = Load32(data + 16); parent != kNone;)
        {
            const uint32_t entry = TlsElement(ctx, tls::kObjects, parent, 16), kind = ShiftBit(Load8(entry + 3));
            if ((kind & kUnits) == 0)
                break;
            const uint32_t parentData = Load32(entry + 12);
            const bool isTheOne = (kind & kVehicles) != 0 ? (Load32(TagData(Load32(parentData)) + 780) & 0x800) != 0 :
                                                            (kind & 0x1000) != 0;
            if (isTheOne)
            {
                Store32(shotData + 372, on);
                break;
            }
            on = parent;
            parent = Load32(parentData + 16);
        }
    };

    // Notes what the other consoles have to know about a shot, if it has hit something already or has broken up: {which shot, +4 (byte) 1 it has hit
    // something: +8 what, +12 which part, +16 where, as seen from that part; +28 (byte) 1 it broke up: +30 (16 bits) with this number for the chance}
    const auto NoteForOthers = [&](uint32_t shot, uint32_t shotData, uint32_t splitSeed) {
        for (uint32_t i = 4; i < 32; i += 4)
            Store32(message + i, 0);
        Store32(message, shot);
        if (Load8(answer) != 0)
        {
            Store8(message + 28, 1);
            Store16(message + 30, Load16(splitSeed));
        }
        if (Load16(barrelTag + 52) == kBoth)
            if (const uint32_t shotTag = TagData(Load32(shotData)); (Load32(shotTag + 248) & 0x20) != 0 && Load32(shotTag + 660) == 0 &&
                (Load32(shotData + 352) & 0x800) != 0 && (Load32(shotData + 352) & 0x2000) != 0)
            {
                const uint32_t hit = Load32(shotData + 392), hitData = Data(ctx, hit);
                if (Load32(hitData + 208) != kNone)
                {
                    const int32_t part = int32_t(Load32(shotData + 396));
                    if (part >= 0 && part < int32_t(uint32_t(Short(hitData + 314)) / 52))
                    {
                        const uint32_t matrix = hitData + uint32_t(Short(hitData + 316)) + uint32_t(part) * 52, inverse = Room(976);
                        Call(ctx, base, matrix4x3_inverse, matrix, inverse);
                        Call(ctx, base, matrix4x3_transform_point, inverse, shotData + 400, message + 16);
                        Store32(message + 12, uint32_t(part));
                        Store32(message + 8, hit);
                        Store8(message + 4, 1);
                    }
                }
            }
        constexpr uint32_t kMostMessages = 16;
        if ((Load8(message + 4) != 0 || Load8(message + 28) != 0) && messageCount < kMostMessages)
            Copy(messages + messageCount++ * 32, message, 32);
    };

    // Makes one of the shots of a muzzle
    const auto FireShot = [&](uint32_t shot, uint64_t targetNow) {
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        if (shooter != kNone)
            Call(ctx, base, unit_get_damage_owner, shooter, owner);
        else
            Copy(owner, kNobody, 12);
        Call(ctx, base, object_description_begin, description, now.thing != kNone ? now.thing : now.projectile, shooter, owner);
        Copy(description + 28, start, 12);
        Copy(newDirection, direction, 12);
        if (now.isAimed)
            Store32(description + 24, Load32(description + 24) | 4);
        const bool glows = IsOneThatGlows();
        ChooseDirection(shot);
        ChooseSpeed();
        if (!makesShots)
            return;

        // The other console knows better where it goes
        if (const uint32_t given = FindKnown(shot, 4); given != 0)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(newDirection + i, Single(Real(given + 8 + i) - Real(description + 28 + i)));
            Normalize(newDirection, true);
            Normalize(Call(ctx, base, vector3d_perpendicular, newDirection, newUp), false);
        }
        if (now.thing != kNone)
        {
            // Something else than a projectile, such as a grenade that is thrown
            Faster(Real(barrelTag + 216));
            if (True(Call(ctx, base, object_may_be_made_here, description)))
                if (const uint32_t object = Call(ctx, base, object_new, description); object != kNone)
                    Call(ctx, base, game_mode_objects_attach, object);
            return;
        }
        const uint32_t object = Call(ctx, base, object_new, description);
        if (object == kNone)
            return;

        // The projectile's data {.., +352 bits, .., +372 the vehicle that it was shot from, +380 the target, +388 the weapon, +392 what it
        // has hit, +396 which part of that, +400 where, .., +472 how strong the damage is, .., +500 (16 bits) the event's number}
        const uint32_t shotData = Data(ctx, object);
        const double strength = Single(Real(barrelTag + 112) * calm + notCalm);
        NoteVehicle(shotData);
        if ((Load32(barrelTag) & kKnowsWeapon) != 0)
            Store32(shotData + 388, weapon);
        StoreFloat(shotData + 472, strength);
        Store16(shotData + 500, event);
        if (now.speed > zero)
            Store32(shotData + 352, Load32(shotData + 352) | 0x100);
        if (True(Call(ctx, base, weapon_may_hit_region, weapon, target)))
            Store64(Data(ctx, object) + 380, targetNow);
        if (!glows)
            Store32(Data(ctx, object) + 352, Load32(Data(ctx, object) + 352) & ~2u);
        if (isTheSame)
            Call(ctx, base, game_mode_objects_attach, object);

        // It may break up at once (a shotgun's shell, for example)
        const uint32_t given = FindKnown(shot, 20), splitSeed = spreadAt;
        Store8(answer, 0);
        Store16(splitSeed, 0);
        Call(ctx, base, projectile_split, object, given != 0 ? 1u : 0u, given != 0 ? uint32_t(Load16(given + 22)) : 0u, answer,
            splitSeed);
        if (tellsOthers)
            NoteForOthers(shot, shotData, splitSeed);
    };

    // Hurts what is right in front of the muzzle (a shot from very near, for example)
    const auto HurtInFront = [&] {
        if (True(Call(ctx, base, game_state_is_4_or_5)) && (!isTold || True(Call(ctx, base, game_is_network_client))))
            return;
        if (Load32(barrelTag + 196) == kNone)
            return;
        const uint32_t damage = Room(800);
        Store16(damage + 128, 0xFFFF);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(barrelTag + 196));
        StoreFloat(damage + 84, one);
        Copy(damage + 36, start, 12);
        Copy(damage + 48, start, 12);
        Store32(damage + 4, Load32(damage + 4) | 8);
        Store32(damage + 24, holder);
        Copy(damage + 108, direction, 12);
        Store8(damage + 136, Load8(barrelTag + 148) << 2);
        Call(ctx, base, object_get_root_location, weapon, damage + 32);
        if (holder != kNone)
            Call(ctx, base, unit_get_damage_owner, holder, damage + 8);
        Call(ctx, base, damage_area, damage, kNone, holder);
    };

    // All shots that come out of one muzzle
    const auto FireMuzzle = [&](uint32_t muzzle) {
        Copy(ownSpeed, kNoMovement, 12);
        StoreFloat(spreadAt, zero);
        StoreFloat(speedAt, zero);
        if (muzzles > 1 && (Load32(barrelTag) & kOneMuzzleAtATime) != 0 && uint32_t(int32_t(Load8(barrel + 46)) % muzzles) != muzzle)
            return;
        now = {};
        now.marker = markers + muzzle * kMarkerBytes;
        Store32(target, kNone);
        Store16(target + 4, 0xFFFF);
        Copy(direction, now.marker + 60, 12);
        Copy(start, now.marker + 96, 12);
        ChooseProjectile();
        if (!BeginAtHolder())
            return;
        if ((Load16(barrel + 4) & kTurnsOneShot) != 0 && muzzle == turned)
            TurnToTheSide();
        if (const uint32_t extra = Load16(barrel + 44); extra != 0)
        {
            Store16(barrel + 44, 0);
            now.count = (extra + 1) * now.count;
        }

        const int32_t shots = int16_t(now.count);
        if (now.projectile != kNone || now.thing != kNone)
        {
            const uint64_t targetNow = Load64(target);
            for (uint32_t shot = 0; int32_t(shot) < shots; shot = uint32_t(int32_t(int16_t(shot + 1))))
                FireShot(shot, targetNow);
        }
        HurtInFront();
    };
    for (int32_t muzzle = 0; muzzle < muzzles; muzzle = int16_t(muzzle + 1))
        FireMuzzle(uint32_t(muzzle));

    // Tell the other consoles that it fired, and whether that was the last shot for now
    if (tellsOthers)
    {
        const bool decidedHere = Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient && !isTold;
        const uint32_t mayStop = Room(80), mustStop = Room(81), isHeldBack = Room(82);
        Store8(mayStop, 0);
        Store8(mustStop, 0);
        Store8(isHeldBack, 0);
        Call(ctx, base, weapon_barrel_can_fire, weapon, barrelIndex & 0xFFFF, mayStop, mustStop, isHeldBack);
        const bool stops = Load8(mayStop) != 0 || Load8(mustStop) != 0;
        Call(ctx, base, weapon_tell_fired, weapon, barrelIndex, stops ? 1u : 0u, messages, messageCount, decidedHere ? 1u : 0u);
    }
    return ctx.r3.u32;
})
