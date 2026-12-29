// How things move and turn: spinning projectiles, turning barrels, shells flying out of a weapon, limits for turning. And a
// few other small things: how loud a kind of sound is, sprites, and colors of light.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin (hooked)
H3_GAME_FUNCTION(82081428, math_cosine);  // cos (hooked)
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D3650, movement_order_initialize);
H3_GAME_FUNCTION(820D83C0, unit_weapon_ready_part);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9610, game_log);  // log: logarithm
H3_GAME_FUNCTION(820FD350, object_hangs_on);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82100748, weapon_is_dual_wielded);
H3_GAME_FUNCTION(82112C68, object_memory_free_get);
H3_GAME_FUNCTION(821FAE50, sound_class_is_valid);
H3_GAME_FUNCTION(82320050, object_find_by_placement);  // an object by its placement
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    using namespace h3::native::cseries::vectors;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kMutedGain = 0x8202B10C;  // 0.15
    constexpr uint32_t kQuietGain = 0x8203385C;  // 0.2
    constexpr uint32_t kPatternBegin = 0x82000C88;  // 1 (a double)

    constexpr uint32_t kLightReady = 0x8319B01C;  // whether these two are worked out
    constexpr uint32_t kLightScale = 0x8319B018;  // a factor, worked out the first time
    constexpr uint32_t kLightLogScale = 0x8319B014;  // a factor, worked out the first time
    constexpr uint32_t kLightScaleSource = 0x820587F8;  // 4 * pi (a double)
    constexpr uint32_t kLightLogSource = 0x82001258;  // 2.0

    double LoadDouble(uint32_t address)
    {
        // 8 bytes, the highest one first
        uint64_t bits = uint64_t(Load32(address)) << 32 | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // Makes a vector 1 long. Gives how long it was
    double MakeOneLong(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }

    // Turns a direction around an axis by an angle
    void TurnAround(PPCContext& ctx, uint8_t* base, uint32_t direction, uint32_t axis, double angle)
    {
        // The function for that wants the sine and the cosine
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, vector3d_rotate_about_axis, direction, axis);
    }

    // A random number between two limits, which stand one behind the other. The number goes over the stack, as in the original
    double RandomBetween(uint32_t limits, uint32_t scratch)
    {
        const uint32_t random = NextRandom(h3::hooks::LocalRandomSeedAddress()) >> 16;
        Store64(scratch, random);
        const double low = Real(limits);
        return Single(Single(ToReal(random) * Real(kRandomToUnit)) * Single(Real(limits + 4) - low) + low);
    }

    // A random whole number, 0 to count - 1. Both are numbers of 16 bits
    uint32_t RandomBelow(uint32_t count)
    {
        return Signed16((NextRandom(h3::hooks::LocalRandomSeedAddress()) >> 16) * Signed16(count) >> 16);
    }
}

// Prepares how a projectile turns around itself: the axis, and sine and cosine of the angle for each tick, so that they needn't be worked out each
// time.
//   In:  r3 projectile {+132 how it turns, +352 bit 0: it does, +452 axis, +464 sine, +468 cosine}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82342640, projectile_set_spin, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t projectile = ctx.r3.u32;
    constexpr uint32_t kTurns = 1;
    GuestFrame frame(ctx, base, 48);
    // Its direction is the axis, its length how fast it turns
    const uint32_t data = Data(ctx, projectile), axis = frame.Address(0);
    Copy(axis, data + 132, 12);
    const double speed = MakeOneLong(ctx, base, axis);
    if (!(speed > Real(kAlmostNothing)))
    {
        // It doesn't turn: the sine is 0, the cosine 1
        Store32(data + 352, Load32(data + 352) & ~kTurns);
        StoreFloat(data + 464, Real(kZero));
        StoreFloat(data + 468, Real(kOne));
        return ctx.r3.u32;
    }
    // How far it turns in one tick
    const double angle = Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * speed);
    Store32(data + 352, Load32(data + 352) | kTurns);
    Copy(data + 452, axis, 12);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    StoreFloat(data + 464, Single(ctx.f1.f64));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    StoreFloat(data + 468, Single(ctx.f1.f64));
    return ctx.r3.u32;
})

// A barrel of a weapon fires: its shots go astray more and more, and in the direction of a pattern that goes on with time. weapon_update lets both
// numbers get less when the barrel doesn't fire.
//   In:  r3 weapon {+353 whether somebody holds it, +364 who}; r4 which barrel; 52 bytes each from +436 {.., +28 how far shots go astray, +32
//          how far the pattern is, both 0 to 1}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234A1D8, weapon_barrel_grow_error, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weapon = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kOnlyYesOrNo = 1 << 27;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data));
    // It hasn't got that many barrels
    if (int32_t(Load32(definition + 1116)) <= int32_t(number))
        return weapon;
    // In the definition a barrel has 308 bytes {+92 how fast shots go astray when it is ready, +264 speed of the pattern, +288 as +92, when it isn't}
    const uint32_t barrel = data + 436 + number * 52, kind = Load32(definition + 1120) + number * 308;
    const uint32_t isDual = Call(ctx, base, weapon_is_dual_wielded, weapon) & 0xFF;
    // How far is the hand that holds it ready, 0 to 1? One kind of weapon knows only "yes" and "no"
    Call(ctx, base, unit_weapon_ready_part, Load8(data + 353) != 0 ? Load32(data + 364) : kNone, weapon);
    double ready = ctx.f1.f64;
    const double one = Real(kOne), tick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    if ((Load32(definition + 428) & kOnlyYesOrNo) != 0)
        ready = isDual != 0 ? one : Real(kZero);
    // The pattern goes on; after the end it doesn't begin at 0 but at a number that is set
    const double pattern = Single(Real(kind + 264) * tick + Real(barrel + 32));
    StoreFloat(barrel + 32, pattern > one ? Single(LoadDouble(kPatternBegin)) : pattern);
    // How far shots go astray: a mix of both speeds, times the seconds of a tick; 1 at most
    const double growth = Single(Single(one - ready) * Real(kind + 288) + Single(Real(kind + 92) * ready));
    const double astray = Single(growth * tick + Real(barrel + 28));
    StoreFloat(barrel + 28, astray > one ? one : astray);
    return ctx.r3.u32;
})

// Tells a small creature's body how it wants to move: copies what the AI has decided.
//   In:  r3 creature {+368 kind, +374 where the AI's record is, +376 where to put it: 48 bytes}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(825267D8, creature_impulse_record_set, {
    const uint32_t creature = ctx.r3.u32;
    constexpr uint32_t kIsFlag16 = 0x10, kHasAnimation = 1;  // flags of the record
    GuestFrame frame(ctx, base, 96);
    const uint32_t data = Data(ctx, creature);
    if (Load32(data + 368) != 0)
        return ctx.r3.u32;
    // The AI's record {+87 a flag, +128 and +140 directions, +152 where to go, +164 a new animation (+168 and +172) is wanted}
    const uint32_t wish = data + SignedShort(data + 374);
    if (wish == 0)
        return ctx.r3.u32;
    // The record for the body begins with the usual values: standing ("idle") in the way for fights ("combat")
    const uint32_t order = frame.Address(0);
    Call(ctx, base, movement_order_initialize, order);
    uint32_t flags = Load16(order + 8);
    flags = Load8(wish + 87) != 0 ? flags | kIsFlag16 : flags & ~kIsFlag16;
    Copy(order + 24, wish + 128, 12);
    Copy(order + 36, wish + 140, 12);
    Copy(order + 12, wish + 152, 12);
    // A new animation is only told once
    if (Load8(wish + 164) != 0)
    {
        Store32(order, Load32(wish + 172));
        Store32(order + 4, Load32(wish + 168));
        flags |= kHasAnimation;
        Store8(wish + 164, 0);
    }
    Store16(order + 8, flags);
    Call(ctx, base, memory_copy, Data(ctx, creature) + 376, order, 48);
    return ctx.r3.u32;
})

// Gives a random speed and direction within limits: for an empty shell that flies out of a weapon, for example.
//   In:  r3 limits {+36 and +44 angles from-to, +52 speed from-to}; r4 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F9AA0, cone_random_velocity, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t limits = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t angles = frame.Address(0);
    const double speed = RandomBetween(limits + 52, angles);
    if (speed == Real(kZero))
    {
        // It doesn't fly: nothing to work out
        Copy(out, kZeroVector, 12);
        return ctx.r3.u32;
    }
    // Two angles by chance: how far to the side and how far up. The original draws them in this order
    const double second = RandomBetween(limits + 44, angles), first = RandomBetween(limits + 36, angles + 8);
    StoreFloat(angles + 4, second);
    StoreFloat(angles, first);
    // From two angles to a direction; times the speed
    Call(ctx, base, vector3d_from_angles, out, angles);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * speed));
    return ctx.r3.u32;
})

// Makes a kind of sound quieter while a video plays, or silent when all sound is off, and back again after it.
//   In:  r3 kind of sound
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821FB078, sound_class_scale_update, {
    const uint32_t soundClass = ctx.r3.u32;
    constexpr uint32_t kAsUsual = 0, kSilent = 1, kQuiet = 2, kMainMenu = 3;
    GuestFrame frame(ctx, base, 16);
    const uint32_t number = Signed16(soundClass);
    if ((Call(ctx, base, sound_class_is_valid, number) & 0xFF) == 0)
        return ctx.r3.u32;
    // This kind stays as it is
    if ((Load16(Call(ctx, base, sound_class_get, soundClass) + 10) & 1) != 0)
        return ctx.r3.u32;
    // Silent while the console's guide is open; quiet while a menu is, but not in the main menu, where videos play in the background
    const uint32_t state = TlsSlot(ctx, tls::kSoundClasses) + number * 68, isOpen = Call(ctx, base, slot_list_find_last, kMenus, 4, menu::kStartMenu);
    const bool isInMainMenu = Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == kMainMenu;
    const uint32_t wanted = Load8(kGuideIsOpen) != 0 ? kSilent : isOpen != 0 && !isInMainMenu ? kQuiet : kAsUsual;
    if (Load32(state + 64) == wanted)
        return ctx.r3.u32;
    Store32(state + 64, wanted);
    // Not at once: over one second, or five
    StoreFloat(state + 48, Real(wanted != kQuiet && isInMainMenu ? kRealFive : kOne));
    // In decibels, as sound is measured
    ctx.f1.f64 = Real(wanted == kSilent ? kMutedGain : wanted == kQuiet ? kQuietGain : kOne);
    Store32(state + 8, Call(ctx, base, gain_to_decibels));
    return ctx.r3.u32;
})

// Finds the controller of the player who looks through something (or holds it), once.
//   In:  r3 object; r4 1 when it isn't found yet; r5 where to put which controller, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822008F0, player_controller_claim, {
    const uint32_t object = ctx.r3.u32, isWanted = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kControllers = 4, kOwnEyes = 3;  // kOwnEyes: two kinds of cameras, one bit each
    GuestFrame frame(ctx, base, 64);
    if (out != 0)
        Store32(out, kNone);
    if (Load8(isWanted) != 1)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < kControllers; i++)
    {
        // This one has to be in use and to see through a player's own eyes, and the player has to have a body
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals), camera = Load32(TlsSlot(ctx, tls::kDirectors) + i * 12 + 1412);
        const uint32_t body = Load32(players + 200 + i * 4);
        if (Load32(players + 184 + i * 4) == kNone || (ShiftBit(camera) & kOwnEyes) == 0 || body == kNone)
            continue;
        // Does one hang on the other, whichever way round?
        if ((Call(ctx, base, object_hangs_on, body, object) & 0xFF) == 0 && (Call(ctx, base, object_hangs_on, object, body) & 0xFF) == 0)
            continue;
        // Found: don't search again
        if (out != 0)
            Store32(out, i);
        Store8(isWanted, 0);
        break;
    }
    return ctx.r3.u32;
})

// Picks a random picture for a decal out of those its bitmap has.
//   In:  r3 decal {+4 which part of the definition, +8 decal system, +52 to +64 where to put place and size of the picture}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822308C8, decal_sprite_randomize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t decal = ctx.r3.u32;
    constexpr uint32_t kPicksPicture = 4;
    // This one always uses the whole bitmap
    const uint32_t definition = TagData(Load32(TlsElement(ctx, tls::kDecalSystems, Load32(decal + 8), 80) + 4)),
                   part = Load32(definition + 24) + Load32(decal + 4) * 116;
    if ((Load32(part + 4) & kPicksPicture) == 0)
        return decal;
    // Which of its shader's bitmaps has the picture? (24 bytes each)
    const uint32_t shader = Load32(part + 52), slot = SignedShort(shader + 118);
    if (slot == kNone)
        return decal;
    const uint32_t bitmapTag = Load32(Load32(shader + 20) + slot * 24 + 12);
    if (bitmapTag == kNone)
        return decal;
    // A bitmap can hold several sequences of small pictures (64 bytes each, a picture has 32), in one of two lists
    const uint32_t bitmap = TagData(bitmapTag), list = bitmap + (int32_t(Load32(bitmap + 32)) > 0 ? 32 : 84);
    if (int32_t(Load32(list)) <= 0)
        return decal;
    const uint32_t sequence = Load32(list + 4) + RandomBelow(Load32(list)) * 64;
    if (sequence == 0)
        return decal;
    const uint32_t picture = RandomBelow(Load32(sequence + 52)) * 32 + Load32(sequence + 56);
    // Its corner {+8 left, +12 right, +16 top, +20 bottom}, then its size
    StoreFloat(decal + 52, Real(picture + 8));
    StoreFloat(decal + 56, Real(picture + 16));
    StoreFloat(decal + 60, Single(Real(picture + 12) - Real(picture + 8)));
    StoreFloat(decal + 64, Single(Real(picture + 20) - Real(picture + 16)));
    return decal;
})

// Turns the matrix of a character that climbs on a wall or a ceiling (a flood form), so that "up" is away from the surface.
//   In:  r3 biped {+96 forward, +160 body in the physics, +1218 what it stands on, +1324 the direction away from the surface}; r4 matrix {+4
//          forward, +16 left, +28 up, +40 place}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8236F448, motor_climb_turn_matrix_back, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, matrix = ctx.r4.u32;
    constexpr uint32_t kOnSurface = 1;
    GuestFrame frame(ctx, base, 80);
    // It has no body, or isn't on a surface
    const uint32_t data = Data(ctx, biped), away = data + 1324, work = frame.Address(0);
    if (Load32(data + 160) == kNone || Load8(data + 1218) != kOnSurface)
        return ctx.r3.u32;
    const double radius = Real(TagData(Load32(data)) + 920);
    // At right angles to "away from the surface" and to the old "forward": to the side
    const Vector up = ReadVector(away), forward = ReadVector(matrix + 4);
    WriteVector(work, Cross(up, forward));
    const double length = MakeOneLong(ctx, base, work);
    // Both point the same way: use where the body looks instead
    const Vector side = length == Real(kZero) ? Cross(ReadVector(data + 96), forward) : ReadVector(work);
    // From "side" and "up" to a new "forward" that lies on the surface
    WriteVector(work, Cross(side, ReadVector(away)));
    MakeOneLong(ctx, base, work);
    // It should turn, but stay where it is
    const uint32_t x = Load32(matrix + 40), y = Load32(matrix + 44), z = Load32(matrix + 48);
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, work, away);
    Store32(matrix + 40, x);
    Store32(matrix + 44, y);
    Store32(matrix + 48, z);
    // Its middle is one radius above the surface. So far "above" meant straight up: move it up by that, and then back along the new direction
    const double level = Single(radius * Real(kZero));
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double lifted = Single((i == 8 ? radius : level) + Real(matrix + 40 + i));
        StoreFloat(matrix + 40 + i, Single(Real(away + i) * -radius + lifted));
    }
    return ctx.r3.u32;
})

// Takes a light's color apart into how bright it is (on a scale like the eye's) and what remains, so that both fit into small numbers.
//   In:  r3 where to put it {how bright, red, green, blue}; r4 which light, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223BD20, light_color_split, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, light = ctx.r4.u32;
    constexpr uint32_t kIsUsed = 1, kScaleIsReady = 1, kMostIsReady = 2;
    GuestFrame frame(ctx, base, 64);
    // Until we know better, the color comes from the usual light. An own one has 508 bytes: flags, then the same as in the usual one
    uint32_t source = kUsualLight;
    if (light != kNone)
    {
        const uint32_t own = TlsSlot(ctx, tls::kEffectLightprobes) + (light & 0xFFFF) * 508;
        if ((Load8(own) & kIsUsed) != 0)
            source = own + 4;
    }
    // Two numbers are only worked out the first time
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t ready = Load32(kLightReady);
    if ((ready & kScaleIsReady) == 0)
    {
        Store32(kLightReady, ready | kScaleIsReady);
        StoreFloat(kLightScale, Single(one / Single(std::sqrt(LoadDouble(kLightScaleSource)))));
    }
    // The three colors, each times the scale
    StoreFloat(out, zero);
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(out + 4 + i * 4, Single(Real(source + 12 + i * 144) * Real(kLightScale)));
    const auto Logarithm = [&](double number) {
        ctx.f1.f64 = number;
        Call(ctx, base, game_log);
        return Single(ctx.f1.f64);
    };
    if ((ready & kMostIsReady) == 0)
    {
        Store32(kLightReady, ready | kScaleIsReady | kMostIsReady);
        StoreFloat(kLightLogScale, Logarithm(LoadDouble(kLightLogSource)));
    }
    // The strongest of the three counts, but never 0
    const double red = Real(out + 4), green = Real(out + 8), blue = Real(out + 12), least = Real(kAlmostNothing);
    double brightest = red > green ? red : green;
    brightest = brightest > blue ? brightest : blue;
    brightest = brightest > least ? brightest : least;
    // How many times brighter, on a scale where each step is a multiplication; as a part of the most, kept between 0 and 1.
    // (The original works the logarithm out again for each comparison)
    const auto Part = [&] { return Single(Logarithm(brightest) / Real(kLightLogScale)); };
    double part;
    if (Part() > zero && !(Single(Logarithm(brightest) * Single(one / Real(kLightLogScale))) < one))
        part = one;
    else
        part = Part() > zero ? Part() : zero;
    StoreFloat(out, part);
    // Take that out of the colors
    ctx.f1.f64 = -Single(part * Real(kLightLogScale));
    Call(ctx, base, game_exp);
    const double rest = Single(ctx.f1.f64);
    for (uint32_t i = 4; i < 16; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * rest));
    return out;
})

// Turns a direction away from another one until there is a certain angle between them.
//   In:  r3 the one to keep away from; r5 the one that is turned; f1 angle
//   Out: r3 = 1, or 0 when it is far enough away already
// (name unconfirmed)
H3_REPLACE_INT(823697D8, vector_turn_away, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, vector = ctx.r5.u32;
    const double least = ppc::Abs(ctx.f1.f64);
    GuestFrame frame(ctx, base, 80);
    // Copies of both, 1 long. Remember how long the second one was
    const uint32_t axis = frame.Address(16), direction = frame.Address(0);
    Copy(axis, from, 12);
    Copy(direction, vector, 12);
    MakeOneLong(ctx, base, axis);
    const double length = MakeOneLong(ctx, base, direction);
    Call(ctx, base, vector3d_angle_between_any, axis, direction);
    const double angle = ctx.f1.f64;
    if (!(angle < least))
        return 0;
    // The axis is at right angles to both. Turn it by what is missing
    WriteVector(axis, Cross(ReadVector(axis), ReadVector(direction)));
    MakeOneLong(ctx, base, axis);
    TurnAround(ctx, base, direction, axis, Single(least - angle));
    // As long as it was before
    MakeOneLong(ctx, base, direction);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(vector + i, Single(Real(direction + i) * length));
    return 1;
})

// Notes what the game is short of, so that it can throw away old objects.
//   In:  r3 where to put it: 1 memory for objects, 2 places in the list, 4 too many weapons lie around, 8 it is urgent; r4 which of the first
//          three to look at
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82363B90, object_budget_flags_get, {
    const uint32_t out = ctx.r3.u32, wanted = ctx.r4.u32;
    constexpr uint32_t kMemory = 1, kPlaces = 2, kWeapons = 4, kUrgent = 8;
    constexpr uint32_t kFewBytes = 0x8279DC30, kVeryFewBytes = 0x8279DC28;  // limits for the free memory
    constexpr int32_t kFewPlaces = 204, kVeryFewPlaces = 51, kManyWeapons = 115;  // there are places for 2048 objects
    GuestFrame frame(ctx, base, 16);
    Store32(out, 0);
    const int32_t bytes = int32_t(Call(ctx, base, object_memory_free_get)), weapons = int32_t(Load32(TlsSlot(ctx, tls::kObjectGlobals) + 4));
    const uint32_t objects = TlsSlot(ctx, tls::kObjects);
    const int32_t places = int32_t(Load32(objects + 32) - Load32(objects + 56));
    // One bit for each reason to clean up. The first three only count when the caller asks for them, the last always
    uint32_t flags = 0;
    if ((wanted & kMemory) != 0 && bytes < int32_t(Load32(kFewBytes)))
        flags |= kMemory;
    if ((wanted & kPlaces) != 0 && places < kFewPlaces)
        flags |= kPlaces;
    if ((wanted & kWeapons) != 0 && weapons > kManyWeapons)
        flags |= kWeapons;
    if (bytes < int32_t(Load32(kVeryFewBytes)) || places < kVeryFewPlaces)
        flags |= kUrgent;
    Store32(out, flags);
    return out;
})

// Gives the place of one thing of a changed map, and how it is turned. When it stands on another thing, its place is worked out from where that one
// is now.
//   In:  r3 the changed map {+252 how many things, +304 the things, 84 bytes each: +0 flags, +16 place, +28 forward, +40 up, +52 on what it
//          stands, +58 255 for nothing}; r4 which thing; r5 place, r6 forward, r7 up: where to put them, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821D1F20, map_variant_get_placement_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t map = ctx.r3.u32, number = ctx.r4.u32, placeAt = ctx.r5.u32, forwardAt = ctx.r6.u32, upAt = ctx.r7.u32;
    constexpr uint32_t kIsUsed = 1, kNothing = 255;
    GuestFrame frame(ctx, base, 208);
    if (int32_t(number) < 0 || int32_t(number) >= Short(map + 252))
        return ctx.r3.u32;
    // Read everything first: place, forward and up, three words each
    const uint32_t thing = map + number * 84 + 304;
    uint32_t words[9];
    for (uint32_t i = 0; i < 9; i++)
        words[i] = Load32(thing + 16 + i * 4);
    // It stands on something: does that exist now?
    if ((Load8(thing) & kIsUsed) != 0 && Load8(thing + 58) != kNothing)
    {
        const uint32_t object = Call(ctx, base, object_find_by_placement, thing + 52);
        if (object != kNone)
        {
            // How the place is turned with the object: its first node says that. Only the turning is wanted, so the node goes to 0, 0, 0
            const uint32_t turned = frame.Address(0), origin = frame.Address(16), matrix = frame.Address(32);
            Call(ctx, base, object_get_origin, object, origin);
            const uint32_t data = Data(ctx, object);
            Call(ctx, base, memory_copy, matrix, data + SignedShort(data + 316), 52);
            Copy(matrix + 40, kZeroVector, 12);
            Call(ctx, base, matrix4x3_transform_point, matrix, thing + 16, turned);
            // The object's place less that
            for (uint32_t i = 0; i < 3; i++)
            {
                StoreFloat(turned + i * 4, Single(Real(origin + i * 4) + -Real(turned + i * 4)));
                words[i] = Load32(turned + i * 4);
            }
        }
    }
    // Hand out those that the caller wants
    const uint32_t wanted[] = {placeAt, forwardAt, upAt};
    for (uint32_t i = 0; i < 9; i++)
        if (wanted[i / 3] != 0)
            Store32(wanted[i / 3] + i % 3 * 4, words[i]);
    return ctx.r3.u32;
})

// Lets a direction turn towards another one, but only by so much. For cameras.
//   In:  r3 where it should look; r4 where it looks; r5 two angles for a camera that looks straight up or down, or 0; r7 where to put the
//          result; r8 which way round it turns (1 or -1), or 0; f1 the most it may turn
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82136F08, direction_limit_turn, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNearPole = 0x82000D70, kHalfCircle = 0x827614E0, kCircle = 0x827614DC;  // kNearPole: 1.54953, almost a quarter
    constexpr uint32_t kSideHalfCircle = 0x827C1BF0, kSideCircle = 0x827C1BEC, kSideMargin = 0x82000974;  // kSideMargin: 0.523599, 30 degrees
    const uint32_t wanted = ctx.r3.u32, from = ctx.r4.u32, pole = ctx.r5.u32, out = ctx.r7.u32, sideAt = ctx.r8.u32;
    const double most = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    // Until we know better it looks there at once. Turn both into two angles: around, and up or down
    const uint32_t start = frame.Address(0), end = frame.Address(8), poleWay = frame.Address(16);
    Copy(out, wanted, 12);
    Call(ctx, base, vector3d_to_angles, end, wanted);
    Call(ctx, base, vector3d_to_angles, start, from);
    if (pole != 0)
    {
        // Nearly straight up "around" says nothing any more. How much do they point the same way? That is the product of both
        Call(ctx, base, vector3d_from_angles, poleWay, pole);
        double same = Single(Real(from + 4) * Real(poleWay + 4));
        same = Single(Real(from + 8) * Real(poleWay + 8) + same);
        same = Single(Real(from) * Real(poleWay) + same);
        // So near that the angle can't be trusted: take the ones the caller gives
        ctx.f1.f64 = LoadDouble(kNearPole);
        Call(ctx, base, math_cosine);
        if (same > Single(ctx.f1.f64))
            Store64(start, Load64(pole));
    }
    // How far to turn. More than half a circle: the other way round is shorter
    const double startAround = Real(start), startUp = Real(start + 4), half = Real(kHalfCircle), circle = Real(kCircle);
    double around = Single(Real(end) - startAround);
    if (!(around < half))
        around = Single(around - circle);
    if (!(around > -half))
        around = Single(around + circle);
    const double up = Single(Real(end + 4) - startUp);
    // At almost exactly half a circle it could change its mind each time: keep on the same way
    double turn = around;
    if (sideAt != 0)
    {
        const double side = Real(sideAt), zero = Real(kZero);
        if (ppc::Abs(around) > Single(Real(kSideHalfCircle) - Real(kSideMargin)))
        {
            // It went the one way before: go that way again, also if it is a bit longer
            if (side > zero && around < zero)
                turn = Single(around + Real(kSideCircle));
            else if (side < zero && around > zero)
                turn = Single(around - Real(kSideCircle));
        }
        // Remember which way it is now
        StoreFloat(sideAt, Real(turn > zero ? kOne : kMinusOne));
    }
    // How far is it in all, by Pythagoras? Near enough: go there at once
    const double length = Single(std::sqrt(Single(up * up + Single(turn * turn))));
    if (!(length > most))
        return ctx.r3.u32;
    // Only a part of the way
    const double part = Single(most / length);
    StoreFloat(end, Single(part * turn + startAround));
    StoreFloat(end + 4, Single(part * up + startUp));
    Call(ctx, base, vector3d_from_angles, out, end);
    return ctx.r3.u32;
})

// Works out how a flying character is turned that lies against a surface: its up goes to the direction of that surface.
//   In:  r3 what it remembers {.., +12 and +13 for how many ticks it has touched something}; r4 where to put forward; r5 where to put up; r6
//          the character's movement in this tick {+12 flags, +180 the direction of the surface, +193 it is only passing, probably, +260 its forward
//          now, +272 its up now}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822DF170, flying_character_get_axes_on_surface, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t memory = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32, movement = ctx.r6.u32;
    constexpr uint32_t kStays = 0x200, kFewTicks = 2;
    GuestFrame frame(ctx, base, 80);
    const uint32_t surface = movement + 180, forwardNow = movement + 260, upNow = movement + 272;
    if ((Load32(movement + 12) & kStays) != 0 || Load8(movement + 193) != 0 || Load8(memory + 13) <= kFewTicks || Load8(memory + 12) <= kFewTicks)
    {
        // Nothing to correct: it stays as it is
        Copy(forward, forwardNow, 12);
        Copy(up, upNow, 12);
        return ctx.r3.u32;
    }
    // The cosine of the angle between its up and the surface: their product, kept between -1 and 1
    const Vector wanted = ReadVector(surface), now = ReadVector(upNow);
    const double zero = Real(kZero), one = Real(kOne), least = Real(kMinusOne);
    double cosine = Single(now.x * wanted.x + Single(now.z * wanted.z + Single(now.y * wanted.y)));
    cosine = !(cosine > least) ? least : cosine < one ? cosine : one;
    // They point the same way. (Then the two results aren't written, as in the original)
    if (ppc::Abs(Single(cosine - one)) < Real(kAlmostNothing))
        return ctx.r3.u32;
    ctx.f1.f64 = cosine;
    Call(ctx, base, arc_cosine_clamped);
    const double angle = ctx.f1.f64;
    if (angle == zero)
        return ctx.r3.u32;
    // The axis around which to turn is at right angles to both. For exactly the opposite direction there is none
    const uint32_t axis = frame.Address(0);
    WriteVector(axis, Cross(now, wanted));
    if (MakeOneLong(ctx, base, axis) == zero)
        return ctx.r3.u32;
    // Turn both by that angle, and make them 1 long again: turning loses a little
    Copy(up, upNow, 12);
    Copy(forward, forwardNow, 12);
    TurnAround(ctx, base, up, axis, angle);
    TurnAround(ctx, base, forward, axis, angle);
    MakeOneLong(ctx, base, up);
    MakeOneLong(ctx, base, forward);
    return ctx.r3.u32;
})

// Notes a hit while the physics library looks for what a line meets: only the nearest one counts.
//   In:  r3 collector {+4 how far, +8 result, +12 and +16 objects to leave out, +20 found}; r4 shape that was hit {+0 kind, +12 what it is a
//          part of, +16 from here to its body, +24 1 when it has one}; r5 hit {+0 direction away from the surface, +16 how far along the line, 0 to
//          1}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8225BBD0, physics_cast_hit_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t collector = ctx.r3.u32, shape = ctx.r4.u32, hit = ctx.r5.u32;
    constexpr uint32_t kKindWithParts = 30;
    GuestFrame frame(ctx, base, 64);
    // Is it on the line at all, and is there no nearer one? {+12 the line's direction, +24 how far, +28 direction of the surface, +40 part, +44
    // object}
    const uint32_t result = Load32(collector + 8);
    const double far = Real(hit + 16);
    if (!(far < Real(kOne)) || !(far < Real(result + 24)))
        return ctx.r3.u32;
    // A shape can be part of another: go up to the outermost. That one knows its body
    uint32_t outermost = shape;
    while (Load32(outermost + 12) != 0)
        outermost = Load32(outermost + 12);
    if (Load8(outermost + 24) != 1)
        return ctx.r3.u32;
    const uint32_t body = outermost + Signed8(Load8(outermost + 16));
    if (body == 0)
        return ctx.r3.u32;
    // Is it one of the objects to leave out? (The original asks for the object again for each comparison)
    const auto ObjectOfBody = [&] { return Call(ctx, base, havok_body_get_object, body); };
    if (const uint32_t without = Load32(collector + 12); without != kNone && ObjectOfBody() != kNone)
        if (ObjectOfBody() == without || ObjectOfBody() == Load32(collector + 16))
            return ctx.r3.u32;
    // Against the line's direction: only the front of a surface counts
    const uint32_t normal = frame.Address(0);
    Copy(normal, hit, 12);
    double same = Single(Real(result + 16) * Real(normal + 4));
    same = Single(Real(result + 20) * Real(normal + 8) + same);
    same = Single(Real(normal) * Real(result + 12) + same);
    if (!(same < Real(kZero)))
        return ctx.r3.u32;
    // Note it: at which part of the way it is, and which way the surface looks
    Store8(collector + 20, 1);
    StoreFloat(result + 24, far);
    Copy(Load32(collector + 8) + 28, normal, 12);
    Store32(Load32(collector + 8) + 40, 0);
    Store32(Load32(collector + 8) + 44, kNone);
    StoreFloat(collector + 4, far);
    // Which object does the body belong to?
    if (const uint32_t object = ObjectOfBody(); object != kNone)
        Store32(Load32(collector + 8) + 44, Load32(Element(Load32(kPhysicsBodies), object, 144) + 8));
    // Which part of the shape, for the one kind that has parts
    const uint32_t kind = Load32(shape);
    if (Load32(kind + 12) == kKindWithParts)
        Store32(Load32(collector + 8) + 40, Load8(kind + 30));
    return ctx.r3.u32;
})
