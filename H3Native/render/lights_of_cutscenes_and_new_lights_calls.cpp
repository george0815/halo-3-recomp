// The light in cutscenes, and how a new light is made. A hook of ours is around each of these functions: it can write down who made
// which light (object_lighting_log.cpp, see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82240C08, cinematic_object_get);
H3_GAME_FUNCTION(82292D28, scripted_camera_get_picture_place);
H3_GAME_FUNCTION(822B91E0, cinematic_light_object);
H3_GAME_FUNCTION(822B93B0, cinematic_lights_initialize_for_shot);
H3_GAME_FUNCTION(822B94C0, cinematic_lights_destroy);
H3_GAME_FUNCTION(82300D90, matrix_get_aim_vectors);
H3_GAME_FUNCTION(823336A0, light_new);
H3_GAME_FUNCTION(82333E30, light_update);
H3_GAME_FUNCTION(8244D778, scripted_exposure_set);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoPlace = 0x8203AAC8;  // a place without turn or shift, 52 bytes

    // Copies three numbers
    void CopyThree(uint32_t to, uint32_t from) { Copy(to, from, 12); }
}

// Prepares the light for one shot of a cutscene: how bright the picture is, and lamps that belong to the objects in it. Our hook
// (object_lighting_log.cpp) can write down when that happens.
//   In:  r3 shot: which shot of the scene
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(822B93B0, cinematic_lights_initialize_for_shot, {
    const uint32_t shot = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kShotSize = 164, kLightSize = 24, kToStops = 0x82026480;  // 8
    uint32_t result = Call(ctx, base, cinematic_lights_destroy);
    const uint32_t sceneTag = Load32(TlsSlot(ctx, tls::kCinematicNow) + 4), scene = sceneTag != kNone ? TagData(sceneTag) : 0;
    if (scene == 0 || int32_t(shot) < 0 || int32_t(shot) >= int32_t(Load32(scene + 72)))
        return result;
    // The shot: {.., +24 how bright, .., +32 how many lights, +36 the lights, .., +152 how many pictures, +156 the pictures}
    const uint32_t data = Load32(scene + 76) + shot * kShotSize, matrix = frame.Address(0);
    ctx.f1.f64 = Single(Real(data + 24) * Real(kToStops));
    Call(ctx, base, scripted_exposure_set);
    // The lamps are placed as the camera of the first picture sees them
    result = Call(ctx, base, memory_copy, matrix, kNoPlace, 52u);
    if (int32_t(Load32(data + 152)) > 0)
        result = Call(ctx, base, scripted_camera_get_picture_place, Load32(data + 156), matrix);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(data + 32)); ++i)
    {
        // {.., +12 the lighting's tag, +16 which object of the cutscene, +20 the name of a marker on it}
        const uint32_t light = Load32(data + 36) + i * kLightSize, tag = Load32(light + 12);
        if (tag == kNone)
            continue;
        const uint32_t object = Call(ctx, base, cinematic_object_get, Load32(light + 16));
        result = object != kNone ? Call(ctx, base, cinematic_light_object, object, Load32(light + 20), tag, matrix) : object;
    }
    return result;
})

// Prepares the light for one shot of a cutscene. In scripts: "cinematic_lights_initialize_for_shot". Our hook (object_lighting_log.cpp)
// can write down when that happens.
//   In:  r3 which: which script function this is
//        r4 thread: the script's thread
//        r5 isFirstTime: 1 for the first call
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(822D5D48, hs_cinematic_lights_initialize_for_shot, {
    const uint32_t which = ctx.r3.u32, thread = ctx.r4.u32, isFirstTime = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, which, thread, isFirstTime);
    if (arguments == 0)
        return arguments;
    Call(ctx, base, cinematic_lights_initialize_for_shot, Load32(arguments));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Works out nine numbers that say how much light from one direction reaches each side of a thing: one for all sides, three for light
// from one side, five for light between two sides ("spherical harmonics", see sh_basis_weights). They are not scaled as usual: the
// caller does that for each of the three groups. Our hook (object_lighting_log.cpp) can write them down.
//   In:  r4 axes: three directions, 12 bytes with a gap each: the last one, at +32, is the one that counts
//        r5 numbers: gets the nine numbers
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(82300828, sh_basis_for_direction, {
    const uint32_t axes = ctx.r4.u32, numbers = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFive = 0x82000DB0, kFifteen = 0x82000DC8;                              // with 64 bits
    constexpr uint32_t kTenth = 0x82022DBC, kFifth = 0x8203385C, kMinusFifth = 0x8202AAF0;
    const double x = Real(axes + 32), y = Real(axes + 36);
    StoreFloat(numbers, 1);
    StoreFloat(numbers + 12, -x);
    StoreFloat(numbers + 4, -y);
    const double z = Real(axes + 40);
    StoreFloat(numbers + 8, z);
    // The square root of 75, as a product of two roots. A fifth of it is the root of 3
    const double root5 = Single(std::sqrt(std::bit_cast<double>(Load64(kFive)))),
        root15 = Single(std::sqrt(std::bit_cast<double>(Load64(kFifteen))));
    const double root = Single(root5 * root15), xx = Single(x * x), yy = Single(y * y), withZ = Single(root * z);
    StoreFloat(numbers + 16, Single(Single(Single(root * y) * x) * Real(kFifth)));
    StoreFloat(numbers + 24, -Single(yy * 0.5 - Single(z * z - Single(xx * 0.5))));
    StoreFloat(numbers + 32, Single(Single(xx * root) * Real(kTenth) - Single(Single(yy * root) * Real(kTenth))));
    StoreFloat(numbers + 20, Single(Single(withZ * y) * Real(kMinusFifth)));
    StoreFloat(numbers + 28, Single(Single(withZ * x) * Real(kMinusFifth)));
    return ctx.r3.u32;
})

// Makes one light of a cutscene, for an object: at the object's marker, or at a distance from it in a direction that is given by two
// angles. It can move along with the object. Our hook (object_lighting_log.cpp) can write down where that is.
//   In:  r3 entry: what the cutscene's tag says about it {+0 bits: 2 moves along, 4 stands as the marker does, +4 two angles, +12 how
//          far away, .., +28 the light's tag}
//        r4 place: where the object is
//        r5 matrix: the cutscene's own place and turn
//        r6 the object, or kNone
//        r7 marker: the name of a marker on it, or 0
//   Out: r3 = the light, or kNone
H3_REPLACE_BEHIND_HOOK_INT(82300E60, cinematic_light_new_for_object, {
    const uint32_t entry = ctx.r3.u32, place = ctx.r4.u32, matrix = ctx.r5.u32, object = ctx.r6.u32, marker = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    constexpr uint32_t kMovesAlong = 2, kStandsAsMarker = 4;
    if (Load32(entry + 28) == kNone)
        return kNone;
    // A marker: {+0 (2 bytes) which node, .., +60 forward, .., +84 up, +96 where}
    const uint32_t found = frame.Address(128), forward = frame.Address(0), at = frame.Address(16), up = frame.Address(32),
        side = frame.Address(48);
    const bool hasMarker = object != kNone && marker != 0 && Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0
        && int16_t(Call(ctx, base, object_markers_get, object, marker, found, 1u, 0u)) > 0;
    if ((Load32(entry) & kStandsAsMarker) != 0 && hasMarker)
    {
        CopyThree(at, found + 96);
        CopyThree(forward, found + 60);
        CopyThree(up, found + 84);
    }
    else
    {
        // So far away from the place that it shines onto it
        Call(ctx, base, matrix_get_aim_vectors, entry + 4, matrix, forward, up);
        const double back = -Real(entry + 12);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(at + i, Single(Real(forward + i) * back + Real(place + i)));
    }
    Call(ctx, base, basis_from_forward_with_up_fallback, forward, up, forward, side, up);

    uint32_t follows = kNone, node = kNone;
    if ((Load32(entry) & kMovesAlong) != 0)
    {
        // Then the light needs its place as that part of the object sees it. Only the place and forward are changed for that,
        // the direction to the side isn't
        follows = object;
        node = hasMarker ? SignedShort(found) : 0;
        const uint32_t data = Data(ctx, object), back = frame.Address(64);
        Call(ctx, base, matrix4x3_inverse, data + SignedShort(data + 316) + node * 52, back);
        Call(ctx, base, matrix4x3_transform_point, back, at, at);
        const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
        const auto Number = [&](uint32_t i) { return Real(back + 4 + i * 4); };
        StoreFloat(forward, Single(Number(3) * y + Single(Number(6) * z + Single(Number(0) * x))));
        StoreFloat(forward + 4, Single(Number(4) * y + Single(Number(1) * x + Single(Number(7) * z))));
        StoreFloat(forward + 8, Single(Number(8) * z + Single(Number(5) * y + Single(Number(2) * x))));
    }
    ctx.f1.f64 = 1;
    return Call(ctx, base, light_new, Load32(entry + 28), follows, node, at, forward, side);
})

// Makes a new light in the level, either at a place or on a part of an object. Our hook (object_lighting_log.cpp) can write down where
// it is and who made it.
//   In:  r3 tag: the light's tag
//        r4 object: an object that it moves along with, or kNone
//        r5 node: which part of the object
//        r6 place: where, as the object's part sees it
//        r7 forward: where it shines to
//        r8 up: which way is up for it
//        f1 strength: how strong it is
//   Out: r3 = the light, or kNone if there are too many
H3_REPLACE_BEHIND_HOOK_INT(823336A0, light_new, {
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32, node = ctx.r5.u32, place = ctx.r6.u32, forward = ctx.r7.u32, up = ctx.r8.u32;
    const double strength = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kLightSize = 228, kIsOn = 1, kRunsOnce = 16, kHasLights = 0x40;
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLights));
    if (handle == kNone)
        return handle;
    const uint32_t definition = TagData(tag), light = TlsElement(ctx, tls::kLights, handle, kLightSize);
    Store32(light + 4, tag);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    // How strong it is: as made, and as it is now
    StoreFloat(light + 200, strength);
    Store32(light + 72, 0);
    StoreFloat(light + 196, strength);
    Store16(light + 78, 0);
    Store32(light + 8, kNone);
    Store32(light + 68, kNone);
    Store16(light + 76, kNone);
    Store32(light + 16, now);
    // Some go out by themselves after a time that the tag gives
    Store16(light + 2, Real(definition + 124) > 0 ? kIsOn | kRunsOnce : kIsOn);
    Store32(light + 12, kNone);
    if (object == kNone)
    {
        // {.., +124 where, +136 a point in front of it, .., +164 forward, +176 up}
        CopyThree(light + 124, place);
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(light + 136 + at, Single(Real(place + at) + Real(forward + at)));
        CopyThree(light + 164, forward);
        CopyThree(light + 176, up);
        Store32(light + 80, kNone);
        Store16(light + 84, kNone);
    }
    else
    {
        // {.., +80 the object, +84 which part, +88 where, +100 forward, +112 up, all as that part sees it}
        const uint32_t data = Data(ctx, object);
        CopyThree(light + 88, place);
        CopyThree(light + 100, forward);
        CopyThree(light + 112, up);
        Store32(light + 80, object);
        Store16(light + 84, node);
        Store32(data + 4, Load32(data + 4) | kHasLights);
    }
    // Work out at once what depends on time and place
    Call(ctx, base, light_update, handle);
    Store32(light + 224, kNone);
    return handle;
})
