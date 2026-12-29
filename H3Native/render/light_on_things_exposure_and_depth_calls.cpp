// The light that falls on things, how bright the picture is made (like an eye that gets used to light), how depth is tested, and the
// faces of characters. A hook of ours is around each of these functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "comes_from.h"
#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/mixing_boards.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8215CEE8, object_find_lit_ground);
H3_GAME_FUNCTION(8215DD78, find_surface_on_line);
H3_GAME_FUNCTION(8215EFC8, lightprobe_unpack);
H3_GAME_FUNCTION(8215F880, scenario_structure_bsp_lightmap_valid);
H3_GAME_FUNCTION(82161F78, weighted_vector_combine_normalize);
H3_GAME_FUNCTION(82161FF0, light_find_main_lamp);
H3_GAME_FUNCTION(82162340, floats_scale9);
H3_GAME_FUNCTION(821623C0, light_from_direction);
H3_GAME_FUNCTION(821624A0, sh_eval_directional_light);
H3_GAME_FUNCTION(821626B0, floats_add9);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168A58, device_set_slope_scaled_depth_bias);
H3_GAME_FUNCTION(82168B00, device_set_depth_bias);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216B4B8, exposure_update);
H3_GAME_FUNCTION(8216B718, exposure_open_measurement);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(8216B908, real_from_half);
H3_GAME_FUNCTION(8216BA68, exposure_get_lowest_wanted);
H3_GAME_FUNCTION(8216BC40, exposure_step);
H3_GAME_FUNCTION(8216F878, device_set_depth_write_enable);
H3_GAME_FUNCTION(8216F898, device_set_depth_function);
H3_GAME_FUNCTION(8216FE38, device_set_alpha_test_enable);
H3_GAME_FUNCTION(8216FE60, device_set_alpha_function);
H3_GAME_FUNCTION(8216FE80, device_set_alpha_reference);
H3_GAME_FUNCTION(821761E8, light_find_main_direction);
H3_GAME_FUNCTION(822B7B28, object_has_volume_samples);
H3_GAME_FUNCTION(822B7EC0, light_picture_read);
H3_GAME_FUNCTION(822B8310, surface_get_light_color);
H3_GAME_FUNCTION(822B8BA8, light_probe_list_sample);
H3_GAME_FUNCTION(8244DAB8, exposure_get_highest_wanted);
H3_GAME_FUNCTION(8245C340, weapon_lights_get);
H3_GAME_FUNCTION(825804A0, probe_light_unpack);
PPC_EXTERN_FUNC(sub_825805B0);
PPC_EXTERN_FUNC(sub_82580628);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A5B00, D3DDevice_SetRenderState_AlphaToMaskEnable);
H3_GAME_FUNCTION(825A5B30, D3DDevice_SetRenderState_AlphaToMaskOffsets);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::Four;
    using h3::native::With;

    // Where the addresses of some of the game's tables are in the thread's list
    // what a script does to the exposure {+0 bits: 1 it changes at once, 2 it stays, .., +8 stops to add, +12 how much the script's own
    // counts, +16 the script's own}
    // what is only needed to draw objects, 1228 bytes each {.., +3 (byte) 1: it has light, .., +608 red, +752 green, +896 blue, ..,
    // +1064 the main direction, +1076 its color, +1088 how well that fits}

    // Places in the game's memory
    constexpr uint32_t kMostOfIt = 0x82000CE8;  // 0.95, with 64 bits
    constexpr uint32_t kFromFirstNumber = 0x820019F4;  // 3.545: makes the first of the nine numbers to a brightness
    constexpr uint32_t kLowest = 0x82022024;  // -the largest number: -the largest number: -the largest number: the smallest number that there is
    constexpr uint32_t kTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kUp = 0x8203AAE4;  // the usual direction up: 0, 0, 1
    constexpr uint32_t kLittleOfIt = 0x820586B0;  // 0.1, with 64 bits
    constexpr uint32_t kNearlyAll = 0x82058780;  // 0.9, with 64 bits
    constexpr uint32_t kExposureIsLocked = 0x8273765C;  // (byte) 1: the exposure stays as it is, for the game's makers
    constexpr uint32_t kUsualLight = 0x82744270;  // the light that things get if the level gives none
    constexpr uint32_t kBounceLightIntensity = 0x82744468;  // how strong the light is that comes back from the ground
    constexpr uint32_t kScenarioDatum = 0x8274B794;  // the handle of the scenario's tag
    constexpr uint32_t kGameGlobalsTag = 0x827CF604;  // the tag with settings of the game
    constexpr uint32_t kScenarioTag = 0x827CFF08;  // the scenario (the level) that is loaded
    constexpr uint32_t kDepthWay = 0x8281DAB0;  // which way of testing the depth it has now
    constexpr uint32_t kBlendWay = 0x8281DAB8;  // how new points are mixed with the picture now, 0 = not at all
    constexpr uint32_t kPartLights = 0x8281DC6C;  // for each part of the level: the tag content with its light, or 0
    constexpr uint32_t kDrawTargets = 0x82832A88;  // the pictures that can be drawn into, 80 bytes each
    constexpr uint32_t kBounceLightOnly = 0x828C43B8;  // (byte) 1: only that light, for the game's makers
    constexpr uint32_t kUsesCoverage = 0x828C446F;  // (byte) 1: parts of a point can be covered, so that edges look smoother
    constexpr uint32_t kGraphicsDevice = 0x828C4694;  // the graphics chip's data
    constexpr uint32_t kDepthWasReversed = 0x828C46AF;  // (byte) which order of depths the chip was told
    constexpr uint32_t kDepthIsReversed = 0x828C46BC;  // (byte) 1: near is 1 and far is 0, which is more exact
    constexpr uint32_t kDepthBias = 0x828C46D0;  // how far things are moved in depth usually: 0
    constexpr uint32_t kBiasOfSpotlights = 0x828C46D4;  // 0, too
    constexpr uint32_t kBiasBySlopeOfLast = 0x828C46D8;  // 0, too
    constexpr uint32_t kKeepsBlending = 0x828C482D;  // (byte) 1 while materials may not change how colors are mixed

    // The light at a place, 504 bytes. Red, green and blue have room for 36 numbers each, but only nine are used: they say how much light
    // comes from where ("spherical harmonics")
    enum Light : uint32_t
    {
        kRed = 12, kGreen = 156, kBlue = 300,
        kSurfaceColor = 444,      // the color of the surface below
        kSurfaceDirection = 456,  // where that surface looks to
        kMainDirection = 468,     // where most of the light goes to or comes from
        kMainColor = 480,
        kFit = 492,               // how well the main direction and color describe all of the light
        kIsSet = 496,             // (byte)
        kLightSize = 504
    };
    // What a line has hit (see find_surface_on_line)
    enum Hit : uint32_t
    {
        kHitPicture = 32,      // where in the pictures of light
        kHitDirection = 40,    // where the surface looks to
        kHitPart = 52,         // which part of the level
        kHitSurface = 56,      // which of its surfaces, or -1
        kHitPiece = 60,        // or which piece that is there several times, or -1
        kHitObject = 64,       // the object, or -1
        kHasFour = 68, kHasPicture = 69, kHasNine = 70,  // (bytes) in which form the light is there
        kNineNumbers = 72,     // nine numbers for red, green and blue
        kFourNumbers = 180,    // or four for each,
        kFourColor = 228,      // and the main color
        kHitColor = 336,       // where the surface's color comes from, or -1
        kHitMaterial = 340     // (2 bytes)
    };

    // How bright the picture is made (its exposure). It is counted in stops: one more is twice as bright
    enum Exposure : uint32_t
    {
        kMeasurement = 4,      // which of eight pictures of one point has the measured brightness, or -1
        kExposureBefore = 8, kExposureNow = 12, kWaits = 16,
        kHistory = 20,         // what was wanted in the last 60 pictures
        kNextInHistory = 260, kTimePassed = 264, kSensitivityNow = 268, kAntiBloomNow = 272, kBloomPointNow = 276, kInherentBloomNow = 280,
        kBloomIntensityNow = 284, kLargeColorNow = 304, kMediumColorNow = 316, kSmallColorNow = 328, kPreferredNow = 340, kChangeNow = 344,
        kExposureOfLamps = 348  // for things that shine by themselves
    };
    // The settings of a camera effects tag ("camera_fx_settings"). Most of them begin with bits; {bits, +4 what it should be, +8 the
    // largest step in one picture, less than 0 for any, +12 how fast: the part of the way in one picture}
    enum Settings : uint32_t
    {
        kExposure = 0, kLargestStep = 8, kSpeed = 12, kLowestExposure = 16, kHighestExposure = 20, kScreenBrightness = 24, kDelay = 28,
        kSensitivity = 32, kAntiBloom = 40, kBloomPoint = 48, kInherentBloom = 64, kBloomIntensity = 80, kLargeColor = 96,
            kMediumColor = 112, kSmallColor = 128, kPreferredExposure = 196, kExposureChange = 212
    };
    enum : uint32_t { kAsksTheNext = 1, kStepIsPart = 2, kIsAutomatic = 4 };        // bits of the settings
    enum : uint32_t { kChangesAtOnce = 1, kStays = 2 };                             // bits of kScriptExposure
    constexpr int32_t kHistoryLength = 60;

    uint32_t ScriptBits(const PPCContext& ctx) { return Load32(TlsSlot(ctx, tls::kScriptedExposure)); }

    void CopyNumbers(uint32_t to, uint32_t from, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i)
            StoreFloat(to + i * 4, Real(from + i * 4));
    }

    // Gives `use` what was wanted in the pictures of the last seconds, the oldest first; at least one, and never more than there are
    template <typename Use> void ForLastExposures(const PPCContext& ctx, uint32_t exposure, double seconds, Use use)
    {
        const double ticksInSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const int32_t wanted = int32_t(ppc::Fctiwz(Single(ticksInSecond * seconds)));
        const int32_t count = wanted > 1 ? std::min(wanted, kHistoryLength) : 1;
        int32_t at = int32_t(Load32(exposure + kNextInHistory) - uint32_t(count));
        if (at < 0)
            at += kHistoryLength;
        for (int32_t i = 0; i < count; ++i)
        {
            use(Real(exposure + kHistory + uint32_t(at) * 4));
            at = int32_t(uint32_t(at) + 1) % kHistoryLength;
        }
    }

    // Light at a place of the level: how much comes from where, in the form in which this surface has it
    void ReadSurfaceLight(PPCContext& ctx, uint8_t* base, uint32_t hit, uint32_t stackPlace, uint32_t lights, uint32_t inPicture,
        uint32_t light)
    {
        const uint32_t red = light + kRed, green = light + kGreen, blue = light + kBlue, direction = light + kMainDirection,
            color = light + kMainColor;
        const uint32_t fit = light + kFit;
        if (Load8(hit + kHasFour) != 0)
        {
            CopyNumbers(red, hit + kFourNumbers, 4);
            CopyNumbers(green, hit + kFourNumbers + 16, 4);
            CopyNumbers(blue, hit + kFourNumbers + 32, 4);
            Copy(color, hit + kFourColor, 12);
            Call(ctx, base, weighted_vector_combine_normalize, red, green, blue, direction);
            Call(ctx, base, light_find_main_lamp, red, green, blue, color, direction, fit);
        }
        else if (Load8(hit + kHasPicture) != 0)
        {
            // The last two values don't fit into registers
            Store32(stackPlace + 4, color);
            Store32(stackPlace + 12, fit);
            Call(ctx, base, light_picture_read, Load32(hit + kHitPart), lights, inPicture, hit + kHitPicture, red, green, blue, direction);
        }
        else if (Load8(hit + kHasNine) != 0)
        {
            CopyNumbers(red, hit + kNineNumbers, 9);
            CopyNumbers(green, hit + kNineNumbers + 36, 9);
            CopyNumbers(blue, hit + kNineNumbers + 72, 9);
            Call(ctx, base, light_find_main_direction, red, green, blue, direction, color, fit);
        }
        else
        {
            // The same from everywhere
            for (const uint32_t numbers : { red, green, blue })
                StoreFloat(numbers, 1);
        }
    }

    // What falls onto the surface is thrown back in the surface's own color: so there is light from below, too
    //   room: 208 bytes for a direction and three times nine numbers
    void AddLightFromBelow(PPCContext& ctx, uint8_t* base, uint32_t hit, uint32_t back, uint32_t room, uint32_t light)
    {
        constexpr uint32_t kColorBytes = kGreen - kRed;
        const uint32_t red = light + kRed, green = light + kGreen, blue = light + kBlue, direction = hit + kHitDirection;
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(back + at, -Real(direction + at));
        double falls[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            Call(ctx, base, light_from_direction, direction, red + i * kColorBytes);
            falls[i] = ctx.f1.f64 > 0 ? ctx.f1.f64 : 0;
        }
        if (Load8(kBounceLightOnly) != 0)
        {
            for (const uint32_t numbers : { red, green, blue })
                Call(ctx, base, memory_fill, numbers, 0u, kColorBytes);
        }
        const double intensity = Real(kBounceLightIntensity);
        const auto Back = [&](uint32_t which) {
            return Single(Single(Real(light + kSurfaceColor + which * 4) * falls[which]) * intensity);
        };
        ctx.f1.f64 = Back(0);
        ctx.f2.f64 = Back(1);
        ctx.f3.f64 = Back(2);
        const uint32_t backRed = room, backBlue = room + 48, backGreen = room + 96;
        Call(ctx, base, sh_eval_directional_light, 3u, back, 0u, 0u, 0u, backRed, backGreen, backBlue);
        Call(ctx, base, floats_add9, red, 0u, red, backRed);
        Call(ctx, base, floats_add9, green, 0u, green, backGreen);
        Call(ctx, base, floats_add9, blue, 0u, blue, backBlue);
    }

    // The ways to test and write depth, see rasterizer_set_depth_mode
    struct DepthWay
    {
        bool writes;
        uint32_t bySlope, always;  // addresses of two numbers: how far things are moved away, for each bit of steepness and in any case
    };
    constexpr uint32_t kDepthWays = 8, kUntested = 2;
    const DepthWay kWays[kDepthWays] = {
        { true, kDepthBias, kDepthBias },
        { false, kDepthBias, kDepthBias },
        { false, kDepthBias, kDepthBias },
        { true, 0x8273A1B0, 0x8202A104 },        // 1.414 and 0.003
        { true, 0x8273A1B0, 0x8273A1BC },        // 1.414 and 0.0008
        { false, 0x8273A1C0, kBiasOfSpotlights },  // -0.1 and 0
        { false, 0x820254E4, 0x820254E8 },       // -0.5 and -0.000005
        { false, kBiasBySlopeOfLast, 0x8273A1C4 }  // 0 and -0.0001
    };
}

// Gives the face of a character an expression, such as anger or fear. Nine of them can be there at the same time, each with its own
// strength. Our hook (object_lighting_log.cpp) can write that down or leave it out, to see a face without it.
//   In:  r3 unit: who
//        r4 emotion: which one, 0 to 8
//        f1 strength: -1 to 1
//        f2 seconds: how long it takes until the face has it
//   Out: r3 = the unit
H3_REPLACE_BEHIND_HOOK_INT(8211FC98, unit_set_emotion, {
    const uint32_t unit = ctx.r3.u32, emotion = ctx.r4.u32;
    const double strength = ctx.f1.f64;
    const double seconds = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    if (unit == kNone)
        return unit;
    // The face is a part of the character's animation. Where it is depends on the kind of body, and only bipeds have one
    const uint32_t data = Data(ctx, unit), animation = data + SignedShort(data + 336), kind = Load32(animation + 116);
    constexpr uint32_t kKinds = 3, kFacesBegin = 52, kFaces = 56, kFeelings = 9, kAnimationData = 176;
    const uint32_t board = h3::native::mixing_boards::kBoards + kind * h3::native::mixing_boards::kBoardSize;
    if (kind >= kKinds || int32_t(Load32(board + kFaces)) <= 0)
        return unit;
    const uint32_t face = animation + kAnimationData + Load32(board + kFacesBegin);
    if (face == 0 || emotion >= kFeelings)
        return unit;
    // Each expression has four bytes: {+0 (2 bytes) the time, in parts of 1/256 second, .., +3 (byte) how strong it becomes, -127 to 127}
    constexpr uint32_t kExpressions = 28;
    const double strengthNow = Single(strength * 127), above = strengthNow > -127 ? strengthNow : -127, wanted = above < 127 ? above : 127;
    Store8(face + kExpressions + emotion * 4 + 3, ToWhole(wanted));
    Store16(face + kExpressions + emotion * 4, ToWhole(Single(seconds * 256)));
    return unit;
})

// Finds the light that falls on an object. There are many sources: some models have light of their own, some things got theirs when the
// level was made, others take it from points in the air or from the ground below them. Our hook (object_lighting_log.cpp) can write down
// what was found.
//   In:  r3 the object
//        r5 light: where to put the light, 504 bytes
//        r6 mustBeLoaded: (byte) 1: if the ground there isn't loaded, don't look for other light, but try again later
//   Out: r3 = 1 if there is light, else 0
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8215CA08, object_sample_light, {
    const uint32_t object = ctx.r3.u32, light = ctx.r5.u32, mustBeLoaded = ctx.r6.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t place = frame.Address(0), data = Data(ctx, object), definition = TagData(Load32(data)), model = Load32(definition + 64);
    constexpr uint32_t kHasOwnLight = 8, kTakesItFromAir = 0x20;  // bits of the model
    const uint32_t modelBits = model == kNone ? 0 : Load32(TagData(model) + 232);
    const auto LightOfRoom = [&] { return Call(ctx, base, sub_82580628, object, light) == 0; };
    const auto LightInAir = [&](uint32_t bits) { return Call(ctx, base, sub_825805B0, bits, object, data + 32, light); };
    if ((modelBits & kHasOwnLight) != 0)
        return LightOfRoom() ? 1 : 0;

    const uint32_t level = Load32(kScenarioTag);
    bool found = (modelBits & kTakesItFromAir) != 0 && LightInAir(0) == 0;
    const auto LevelHasLight = [&] { return Load32(level + 1788) != kNone; };
    // The number of the point in the air that was chosen for it when the level was made. 30000 means: look for the nearest ones
    constexpr uint32_t kNearestOnes = 30000;
    const uint32_t point = Load32(data + 344);
    if (!found && point != kNone && LevelHasLight())
    {
        if (point == kNearestOnes)
            found = LightInAir(0) == 0;
        else if (int32_t(point) >= 0)
            found = Call(ctx, base, lightprobe_unpack, data + 32, point, light) == 0;
    }

    // Things that were in the level from the beginning got light of their own then. It isn't right any more if they were moved
    constexpr uint32_t kScenery = 6, kMachine = 7, kHasMoved = 0x10;
    if (const uint32_t number = found ? kNone : Load32(data + 348); number != kNone && LevelHasLight())
    {
        const uint32_t kind = Load8(ObjectEntry(ctx, object) + 3), lights = TagData(Load32(level + 1788));
        const bool hasMoved = (Load8(ObjectEntry(ctx, object) + 2) & kHasMoved) != 0;
        uint32_t stored = 0;
        if (kind == kScenery && !hasMoved)
            stored = Load32(lights + 56) + number * 80 + 8;
        else if (kind == kMachine && !hasMoved)
        {
            // Machines, such as doors, have light for several positions. This takes the first
            const uint32_t positions = Load32(lights + 68) + number * 44;
            if (int32_t(Load32(positions + 32)) > 0)
                stored = Load32(positions + 36) + 12;
        }
        if (stored != 0)
        {
            Copy(place, data + 32, 12);
            Call(ctx, base, probe_light_unpack, stored, place, light);
            found = true;
        }
    }
    if (found)
        return 1;

    // Everything else gets it from the ground. What flies only looks straight down and up
    constexpr uint32_t kBiped = 0, kVehicle = 1, kCreature = 11, kIsFlying = 2;
    constexpr uint32_t kFlyingVehicles = 1u << 2 | 1u << 4 | 1u << 7;  // which kinds of vehicles fly
    const uint32_t type = SignedShort(definition);
    bool flies = false;
    if (type == kVehicle)
        flies = (ShiftBit(Call(ctx, base, vehicle_get_physics_type, object)) & kFlyingVehicles) != 0;
    else if (type == kBiped)
        flies = Load8(Data(ctx, object) + 1218) == kIsFlying;
    else if (type == kCreature)
        flies = (Load32(TagData(Load32(Data(ctx, object))) + 272) >> 4 & 1) != 0;
    // Bit 1: along the same lines each time. Either the object or its kind can want that
    const uint32_t bits = (Load32(data + 4) >> 13 & 1) | (Load16(definition + 2) >> 1 & 1);
    constexpr uint32_t kUsual = 4, kNotLoaded = 3;
    const auto IsMissing = [](uint32_t answer) { return answer >= 1 && answer <= 4; };
    const auto LookForGround = [&] { return Call(ctx, base, object_find_lit_ground, bits, object, object, 0u, data + 32, light, 0u,
        flies ? 1u : 0u); };
    uint32_t ground = LookForGround();
    bool isMissing = IsMissing(ground), isNotLoaded = ground == kNotLoaded;
    if (isMissing && !flies && (bits & 1) != 0)
    {
        // The original does exactly the same once more. Probably it was meant to use other lines
        ground = LookForGround();
        isMissing = IsMissing(ground);
        isNotLoaded |= ground == kNotLoaded;
    }
    // No ground: points in the air, and at last the light of the room
    const bool goesOn = !isNotLoaded || !True(mustBeLoaded);
    if (isMissing && ground != kUsual && goesOn)
        isMissing = IsMissing(LightInAir(bits));
    if (isMissing && goesOn && LightOfRoom())
        isMissing = false;
    return isMissing ? 0 : 1;
})

// Looks along a line until something is hit, and gives the light that falls on that. On a surface of the level it is the light that was
// calculated when the level was made; on an object it is the object's light. Our hook (object_lighting_log.cpp) fills in the color and
// the direction of the surface first, because this function forgets them for objects.
//   In:  r3 from: where the line begins
//        r4 way: how far it goes, in each direction
//        r5 leavesOutSmall: (byte) 1: small things are left out
//        r6 ignored: an object that is left out, or kNone
//        r7 wantsLight: (byte) 1: the light, too, not only the surface
//        r8 wantsColor: (byte) 1: the color of the surface, too
//        r9 light: where to put it, 504 bytes, see Light
//   Out: r3 = 0 if there is light, 1 if the level has none at all, 2 if the line hits nothing or something without light, 3 if it
//          hits something that has no light yet, 4 and 5 if it gets the usual light instead
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8215D3A0, light_find_on_line, {
    const uint32_t from = ctx.r3.u32, way = ctx.r4.u32, leavesOutSmall = ctx.r5.u32, ignored = ctx.r6.u32, wantsLight = ctx.r7.u32;
    const uint32_t wantsColor = ctx.r8.u32, light = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    const uint32_t hit = frame.Address(32), point = frame.Address(16);
    const uint32_t level = Load32(kScenarioTag);
    Store8(light + kIsSet, 1);
    // The level has no light at all: the usual one
    if (Load32(level + 1788) == kNone)
    {
        Call(ctx, base, memory_copy, light, kUsualLight, kLightSize);
        Store8(light + kIsSet, 0);
        return 1;
    }
    constexpr uint32_t kNothingHit = 4;
    // What does the line hit first?
    Store16(hit + kHitMaterial, kNone);
    if (const uint32_t answer = Call(ctx, base, find_surface_on_line, from, way, leavesOutSmall, ignored, 0u, 0u, 1u, hit); answer != 0)
        return answer == kNothingHit ? 2 : 3;

    const uint32_t object = Load32(hit + kHitObject);
    if (object != kNone)
    {
        // An object. If it is held by others or a part of them, it has the light of the whole
        const uint32_t data = Data(ctx, object);
        uint32_t whole = object;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            whole = next;
        const uint32_t state = Call(ctx, base, object_get_render_state, whole);
        Copy(light, hit, 12);
        // The original gives back a word of its stack here that nothing was written into
        const uint32_t leftover = frame.Address(28);
        if (state == 0)
            return Load32(leftover);

        // Is its material one that has light inside, such as the glass of a cockpit?
        constexpr uint32_t kMaterialSize = 368, kHasLightInside = 4;
        const uint32_t material = SignedShort(hit + kHitMaterial), globals = Load32(kGameGlobalsTag);
        bool hasLightInside = false;
        if (material != kNone && int32_t(material) >= 0 && int32_t(material) < int32_t(Load32(globals + 380)))
        {
            const uint32_t entry = Load32(globals + 384) + material * kMaterialSize;
            hasLightInside = entry != 0 && (Load16(entry + 10) & kHasLightInside) != 0
                && True(Call(ctx, base, object_has_volume_samples, object));
        }
        if (!hasLightInside)
        {
            const uint32_t own = TlsElement(ctx, tls::kObjectRenderStates, state, 1228);
            if (Load8(own + 3) != 1)
                return 2;
            Copy(light + kRed, own + 608, 36);
            Copy(light + kGreen, own + 752, 36);
            Copy(light + kBlue, own + 896, 36);
            Copy(light + kMainDirection, own + 1064, 12);
            StoreFloat(light + kFit, Real(own + 1088));
            Copy(light + kMainColor, own + 1076, 12);
            Store8(light + kIsSet, 1);
            return 0;
        }

        // The model has points inside for which the light was measured: how bright is it where the line begins?
        const uint32_t model = Load32(TagData(Load32(data)) + 64), renderModel = model != kNone ? Load32(TagData(model) + 12) : kNone;
        if (renderModel == kNone)
            return Load32(leftover);
        const uint32_t points = TagData(renderModel), wholeData = Data(ctx, whole);
        Call(ctx, base, matrix4x3_inverse_transform_point, wholeData + SignedShort(wholeData + 316), from, point);
        if (!True(Call(ctx, base, light_probe_list_sample, points, point, 0u, hit)) || state == kNone)
            return Load32(leftover);
        const double bright = Single(Real(hit + kRed) * Real(kFromFirstNumber)), tenth = Real(kTenth);
        const double part = bright > tenth ? (bright < 1 ? bright : 1) : tenth;
        // So much of the object's light gets there
        const uint32_t own = TlsElement(ctx, tls::kObjectRenderStates, state, 1228);
        ctx.f1.f64 = part;
        Call(ctx, base, floats_scale9, light + kRed, 0u, own + 608);
        ctx.f1.f64 = part;
        Call(ctx, base, floats_scale9, light + kGreen, 0u, own + 752);
        ctx.f1.f64 = part;
        Call(ctx, base, floats_scale9, light + kBlue, 0u, own + 896);
        Call(ctx, base, light_find_main_direction, light + kRed, light + kGreen, light + kBlue, light + kMainDirection, light + kMainColor,
            light + kFit);
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(light + kSurfaceColor + at, 0.5);
        Copy(light + kSurfaceDirection, kUp, 12);
        Store8(light + kIsSet, 1);
        return 0;
    }

    // A part of the level
    const uint32_t part = Load32(hit + kHitPart), lights = Load32(kPartLights + part * 4);
    if (lights == 0 || !True(Call(ctx, base, scenario_structure_bsp_lightmap_valid, Load32(kScenarioDatum), part)))
    {
        Call(ctx, base, weapon_lights_get, light + kRed, light + kGreen, light + kBlue, light + kMainDirection, light + kMainColor);
        Copy(light + kSurfaceDirection, kUp, 12);
        StoreFloat(light + kFit, 10);
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(light + kSurfaceColor + at, 1);
        return 4;
    }
    Call(ctx, base, memory_fill, light, 0u, kLightSize);
    Store8(light + kIsSet, 1);
    const uint32_t piece = Load32(hit + kHitPiece), surface = Load32(hit + kHitSurface), direction = hit + kHitDirection;
    uint32_t inPicture = 0;  // where the surface is in the pictures of light
    if (piece != kNone)
    {
        // A piece that the level has several times, each turned in another way
        constexpr uint32_t kPartSize = 108, kPieceSize = 120;
        const uint32_t pieces = Load32(TagData(Load32(Load32(Load32(kScenarioTag) + 24) + part * kPartSize + 12)) + 436),
            turn = pieces + piece * kPieceSize + 4;
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        for (uint32_t at = 0; at < 12; at += 4)
        {
            const double turned = Single(Real(turn + at) * x + Single(Real(turn + 24 + at) * z + Single(Real(turn + 12 + at) * y)));
            StoreFloat(light + kSurfaceDirection + at, turned);
        }
        inPicture = Load32(lights + 284) + piece * 8;
    }
    else if (surface != kNone)
    {
        Copy(light + kSurfaceDirection, direction, 12);
        inPicture = Load32(lights + 272) + surface * 4;
    }
    else
    {
        Call(ctx, base, memory_copy, light, kUsualLight, kLightSize);
        return 5;
    }

    const uint32_t color = light + kSurfaceColor;
    if (True(wantsColor))
    {
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(color + at, 0);
        if (Load32(hit + kHitColor) != kNone)
            Call(ctx, base, surface_get_light_color, hit, color);
    }
    if (True(wantsLight))
    {
        ReadSurfaceLight(ctx, base, hit, frame.Address(0), lights, inPicture, light);
        if (Real(color) > 0 || Real(color + 4) > 0 || Real(color + 8) > 0)
            AddLightFromBelow(ctx, base, hit, point, frame.Address(384), light);
    }
    return 0;
})

// Tells the graphics chip whether what is drawn next is hidden by things in front of it (tested), and whether it hides others itself
// (written). The eight ways: 0 both, 1 tested only, 2 neither, 3 and 4 both, but moved away a little (steep surfaces more), as shadow
// maps need it so that surfaces don't throw shadows on themselves, 5 to 7 tested only, but moved nearer, for things that lie exactly on
// others (5: the light of spotlights). Nothing is done if the chip has that already. Our hook (object_lighting_log.cpp) does nothing
// more.
//   In:  r3 way: which way
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82168258, rasterizer_set_depth_mode, {
    const uint32_t way = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLessOrEqual = 3, kGreaterOrEqual = 6;
    // Which of two depths is nearer depends on how they are counted
    const uint32_t isReversed = Load8(kDepthIsReversed), nearer = isReversed != 0 ? kGreaterOrEqual : kLessOrEqual;
    const double away = isReversed != 0 ? -1 : 1;
    // Does the chip have that already?
    if (way == Load32(kDepthWay) && isReversed == Load8(kDepthWasReversed))
        return way;
    Store8(kDepthWasReversed, isReversed);
    Store32(kDepthWay, way);
    // Is it tested, and is it written?
    const DepthWay& how = kWays[way < kDepthWays ? way : kUntested];
    const double usual = Real(kDepthBias);
    if (way == kUntested)
        Call(ctx, base, device_set_depth_test_enable, Load32(kGraphicsDevice), 0u);
    else if (way < kDepthWays)
    {
        Call(ctx, base, device_set_depth_test_enable, Load32(kGraphicsDevice), 1u);
        Call(ctx, base, device_set_depth_write_enable, Load32(kGraphicsDevice), how.writes ? 1u : 0u);
        Call(ctx, base, device_set_depth_function, Load32(kGraphicsDevice), nearer);
    }
    // How far it is moved toward the camera or away from it: a part that grows with how steep a surface is, and a part that is always the same
    const double bySlope = how.bySlope == kDepthBias ? usual : Real(how.bySlope),
        always = how.always == kDepthBias ? usual : Real(how.always);
    Call(ctx, base, device_set_slope_scaled_depth_bias, Load32(kGraphicsDevice), std::bit_cast<uint32_t>(float(bySlope * away)));
    const uint32_t device = Load32(kGraphicsDevice);
    Call(ctx, base, device_set_depth_bias, device, std::bit_cast<uint32_t>(float(always * away)));
    return device;
})

// Moves the brightness and the glow of a view toward what the settings want for the place where the camera is. Four may have a say: the
// game as a whole, the level, a tag that the place has, and the view's own settings. For each value, the first one counts that doesn't
// leave it to the next. Our hook (exposure.cpp) makes the changes as slow as they were with 30 pictures in a second.
//   In:  r3 exposure: how it is now, see Exposure
//        r4 own: the view's own settings, see Settings
//        r5 room: what the place wants {.., +16 a tag with settings, +20 (byte) bits: which of the next are used, +24 exposure and
//          brightness of the screen, .., +32 lowest and +36 highest exposure, +40 inherent bloom, +44 bloom intensity}, or 0
//        r6 ofLevel: the settings of the level, or 0
//        r7 ofGame: the settings of the whole game, or 0
//        f1 seconds: how much time has passed
//   Out: r3 = whose settings gave the exposure, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(8216AE48, view_update_exposure, {
    const uint32_t exposure = ctx.r3.u32, own = ctx.r4.u32, room = ctx.r5.u32, ofLevel = ctx.r6.u32, ofGame = ctx.r7.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    StoreFloat(exposure + kTimePassed, seconds);
    const uint32_t roomTag = room != 0 ? Load32(room + 16) : kNone, ofRoom = roomTag != kNone ? TagData(roomTag) : 0;
    // Whose value counts: asks one after the other, as long as they leave it to the next
    const auto Chosen = [&](uint32_t which) {
        uint32_t from = own + which;
        for (const uint32_t next : { ofRoom, ofLevel, ofGame })
        {
            if ((Load16(from) & kAsksTheNext) != 0 && next != 0)
                from = next + which;
        }
        return from;
    };
    // One step toward the value that is wanted (see exposure_step)
    const auto Move = [&](uint32_t now, uint32_t settings, double wanted) {
        ctx.f1.f64 = Real(exposure + now);
        ctx.f2.f64 = wanted;
        Call(ctx, base, exposure_step, settings);
        StoreFloat(exposure + now, ctx.f1.f64);
    };

    // The place can want more than its tag says: a fixed exposure or an automatic one, and how far that may go. Not if the view has its own
    constexpr uint32_t kFixed = 1, kAutomatic = 2, kLimits = 4, kGlow = 8;
    const uint32_t source = Chosen(kExposure);
    const uint32_t special = room != 0 && source != own ? Load8(room + 20) : 0;
    uint32_t bits = Load16(source);
    double fixed = Real(source + 4), screen = Real(source + kScreenBrightness), highest = Real(source + kHighestExposure),
        lowest = Real(source + kLowestExposure);
    if ((special & kFixed) != 0)
    {
        fixed = Real(room + 24);
        bits &= ~kIsAutomatic;
    }
    if ((special & kAutomatic) != 0)
    {
        // The tag has a number of its own for this at +28, but the original takes the one for a fixed exposure
        screen = Real(room + 24);
        bits |= kIsAutomatic;
    }
    if ((special & kLimits) != 0)
    {
        highest = Real(room + 36);
        lowest = Real(room + 32);
    }
    ctx.f1.f64 = fixed;
    ctx.f2.f64 = screen;
    ctx.f3.f64 = lowest;
    ctx.f4.f64 = highest;
    Call(ctx, base, exposure_update, source, exposure, bits);

    // The glow around bright things ("bloom")
    StoreFloat(exposure + kSensitivityNow, Real(Chosen(kSensitivity) + 4));
    StoreFloat(exposure + kAntiBloomNow, Real(Chosen(kAntiBloom) + 4));
    const uint32_t bloomPoint = Chosen(kBloomPoint);
    Move(kBloomPointNow, bloomPoint, Real(bloomPoint + 4));
    const auto RoomWantsGlow = [&] { return room != 0 && source != own && (Load8(room + 20) & kGlow) != 0; };
    const uint32_t inherent = Chosen(kInherentBloom);
    Move(kInherentBloomNow, inherent, RoomWantsGlow() ? Real(room + 40) : Real(inherent + 4));
    const uint32_t intensity = Chosen(kBloomIntensity);
    Move(kBloomIntensityNow, intensity, RoomWantsGlow() ? Real(room + 44) : Real(intensity + 4));

    // The glow's color, for three sizes of it. That goes slowly: one part of twenty in each picture
    const double few = Real(kTwentieth), most = std::bit_cast<double>(Load64(kMostOfIt));
    const auto MoveColor = [&](uint32_t now, uint32_t settings) {
        const uint32_t to = exposure + now, from = Chosen(settings) + 4;
        const double red = Real(to), green = Real(to + 4), blue = Real(to + 8);
        StoreFloat(to, Single(red * most + Single(Real(from) * few)));
        StoreFloat(to + 4, Single(green * most + Single(Real(from + 4) * few)));
        StoreFloat(to + 8, Single(blue * most + Single(Real(from + 8) * few)));
    };
    MoveColor(kLargeColorNow, kLargeColor);
    MoveColor(kMediumColorNow, kMediumColor);
    MoveColor(kSmallColorNow, kSmallColor);

    // Lamps and displays: they follow the exposure only for a part, so that they are neither too dark nor too bright
    const uint32_t preferredFrom = Chosen(kPreferredExposure);
    Move(kPreferredNow, preferredFrom, Real(preferredFrom + 4));
    const uint32_t changeFrom = Chosen(kExposureChange);
    Move(kChangeNow, changeFrom, Real(changeFrom + 4));
    // What scripts want: +8 is added, +12 is their share of it, 0 to 1, and +16 the exposure that they want
    const uint32_t script = TlsSlot(ctx, tls::kScriptedExposure);
    const double change = Real(exposure + kChangeNow), preferred = Real(exposure + kPreferredNow), ofScript = Real(script + 12);
    const double mixed = Single(Single(1 - ofScript) * Real(exposure + kExposureNow) + Single(Real(script + 16) * ofScript));
    const double away = Single(Single(mixed + Real(script + 8)) - preferred);
    StoreFloat(exposure + kExposureOfLamps, Single(away * change + preferred));
    return source;
})

// Changes how bright the picture is made, like an eye that gets used to light. If it is automatic, the graphics chip has measured how
// bright a picture was before; from that comes what would be right now. The exposure only begins to move when all pictures of the last
// moment wanted the same direction. Our hooks (exposure.cpp) make it as slow as it was with 30 pictures in a second: they change the
// speed (+12 of the settings) while one of the two calls below runs. They find those by the return address, and the settings in r28.
//   In:  r3 settings: see Settings
//        r4 exposure: see Exposure
//        r5 bits: 1, 2, 4: see the bits of the settings
//        f1 fixed: the exposure if it isn't automatic
//        f2 screen: how bright the screen should be
//        f3 lowest: the lowest exposure
//        f4 highest: the highest one
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(8216B4B8, exposure_update, {
    const uint32_t settings = ctx.r3.u32, exposure = ctx.r4.u32, bits = ctx.r5.u32;
    const double fixed = ctx.f1.f64;
    const double screen = ctx.f2.f64;
    const double lowest = ctx.f3.f64;
    const double highest = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    uint32_t result = settings;
    double target = fixed;
    // Automatic: the chip has written how dark the picture before was, as one number of 16 bits. What it was before and how bright the screen should
    // be are added to that
    if ((bits & kIsAutomatic) != 0)
    {
        constexpr uint32_t kFirstOfThem = 42, kTargetSize = 80;
        const uint32_t measurement = Load32(exposure + kMeasurement), place = frame.Address(0), row = frame.Address(4);
        const double before = Real(exposure + kExposureBefore);
        Store32(place, 0);
        Store32(row, 0);
        double darkness = 0;
        if (measurement != kNone)
        {
            const uint32_t picture = measurement + kFirstOfThem;
            Call(ctx, base, exposure_open_measurement, picture, 0u, place, row);
            Call(ctx, base, real_from_half, uint32_t(Load16(Load32(place))));
            darkness = -ctx.f1.f64;
            const uint32_t entry = Call(ctx, base, drawing_table_find_entry, kDrawTargets + picture * kTargetSize, picture);
            result = Call(ctx, base, texture_unlock_memory, Load32(entry + 4));
        }
        target = Single(darkness + Single(before + screen));
    }
    // Not under the lowest and not over the highest
    StoreFloat(exposure + kExposureBefore, Real(exposure + kExposureNow));
    const double above = target > lowest ? target : lowest, wanted = above < highest ? above : highest;

    // Notes it in the history
    if ((ScriptBits(ctx) & kStays) == 0)
    {
        StoreFloat(exposure + kHistory + Load32(exposure + kNextInHistory) * 4, wanted);
        const int32_t next = int32_t(Load32(exposure + kNextInHistory) + 1);
        Store32(exposure + kNextInHistory, next);
        if (next >= kHistoryLength)
            Store32(exposure + kNextInHistory, 0);
    }
    const double now = Real(exposure + kExposureNow);
    // A script wants the change at once: nearly the whole way in this picture
    if ((ScriptBits(ctx) & (kStays | kChangesAtOnce)) == kChangesAtOnce)
    {
        const double little = std::bit_cast<double>(Load64(kLittleOfIt)), nearlyAll = std::bit_cast<double>(Load64(kNearlyAll));
        StoreFloat(exposure + kExposureNow, Single(now * little + (wanted * nearlyAll)));
        return result;
    }

    // One step: a part of the way, less if it isn't far any more
    const auto Step = [&] {
        const double speed = Real(settings + kSpeed), little = Single(std::fabs(Single(now - wanted)) * Real(kTwentieth));
        const double part = speed > little ? little : speed;
        if (Load8(kExposureIsLocked) == 0 && (ScriptBits(ctx) & kStays) == 0)
            StoreFloat(exposure + kExposureNow, Single(Single(1 - part) * now + Single(part * wanted)));
    };
    const KeptRegister settingsForHook(ctx.r28, settings);
    if (now < wanted)
    {
        // Too dark: did all pictures of the last moment want it brighter than now?
        ctx.f1.f64 = Real(settings + kDelay);
        {
            const h3::native::ComesFrom place(ctx, 0x8216B674);
            Call(ctx, base, exposure_get_lowest_wanted, exposure);
        }
        result = exposure;
        if (now < ctx.f1.f64)
        {
            Step();
            return result;
        }
    }
    if (now > wanted)
    {
        // Too bright: the same for darker
        ctx.f1.f64 = Real(settings + kDelay);
        {
            const h3::native::ComesFrom place(ctx, 0x8216B690);
            Call(ctx, base, exposure_get_highest_wanted, exposure);
        }
        result = exposure;
        if (now > ctx.f1.f64)
        {
            Step();
            return result;
        }
    }
    StoreFloat(exposure + kWaits, 0);
    return result;
})

// Lets the program read the brightness that the graphics chip has measured: a picture of one point. Our hook (exposure.cpp) waits in
// film tests until the chip has finished it, because otherwise the number could be an older one.
//   In:  r3 picture: which of the pictures that can be drawn into
//        r5 placeOut: gets where the number is
//        r6 rowOut: gets how many bytes a row has
//   Out: r3 = 1
H3_REPLACE_BEHIND_HOOK_INT(8216B718, exposure_open_measurement, {
    const uint32_t picture = ctx.r3.u32, placeOut = ctx.r5.u32, rowOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kTargetSize = 80, kReadOnly = 16;
    const uint32_t locked = frame.Address(0);
    // Find the picture, and open its memory only for reading
    const uint32_t entry = Call(ctx, base, drawing_table_find_entry, kDrawTargets + picture * kTargetSize, picture);
    Call(ctx, base, picture_open_for_writing, Load32(entry + 4), 0u, locked, 0u, kReadOnly);
    // The answer is {how many bytes a row has, +4 where the picture is}
    const uint32_t row = Load32(locked), place = Load32(locked + 4);
    Store32(placeOut, place);
    Store32(rowOut, row);
    return 1;
})

// Gives the lowest exposure that was wanted in the last moment. Our hook (exposure.cpp) uses the call of this to change how fast the
// exposure moves.
//   In:  r3 exposure: see Exposure
//        f1 seconds: how long that moment is
//   Out: f1 = the lowest one
H3_REPLACE_BEHIND_HOOK_DOUBLE(8216BA68, exposure_get_lowest_wanted, {
    const uint32_t exposure = ctx.r3.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Begin with the largest number that there is, so that the first one is always lower
    double lowest = Real(kLargest);
    ForLastExposures(ctx, exposure, seconds, [&](double wanted) {
        if (lowest > wanted)
            lowest = wanted;
    });
    return lowest;
})

// Moves a value of a view (such as how strong the glow is) one step toward what is wanted. The step can have a limit. Our hook
// (exposure.cpp) makes the part smaller if there are more pictures in a second than on the console.
//   In:  r3 settings: {bits: 2 the limit is a part of the value, .., +8 the largest step, less than 0 for any, +12 how fast: the part of
//          the way in one step}
//        f1 now: the value
//        f2 wanted: where it should go
//   Out: f1 = the new value
H3_REPLACE_BEHIND_HOOK_DOUBLE(8216BC40, exposure_step, {
    const uint32_t settings = ctx.r3.u32;
    const double now = ctx.f1.f64;
    const double wanted = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Go a part of the way
    const double limit = Real(settings + kLargestStep), part = Real(settings + kSpeed);
    const double next = Single((1 - part) * now + Single(part * wanted));
    // Is that step allowed?
    if (limit < 0)
        return next;
    const double most = (Load16(settings) & kStepIsPart) != 0 ? Single(std::fabs(now) * limit) : limit, step = Single(next - now);
    if (!(std::fabs(step) > most))
        return next;
    // Too far: only as far as the limit allows, up or down
    return Single((step > -most ? most : -most) + now);
})

// Prepares the graphics chip for things with holes, such as leaves and fences: each point is either there or not, instead of being half
// transparent. With smooth edges, parts of a point can be covered. Our hook (object_lighting_log.cpp) can write down who asked for that.
//   In:  r3 isOn: (byte) 1 to begin, 0 for the end of it
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(8216FD28, rasterizer_set_alpha_to_coverage, {
    const uint32_t isOn = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kGreaterOrEqual = 6, kHalf = 128;
    if (True(isOn))
    {
        // Nothing is mixed with what is behind it
        if (Load8(kKeepsBlending) == 0 && Load32(kBlendWay) != 0)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kBlendWay, 0);
            Call(ctx, base, device_set_blend_enable, device, 0u);
        }
        const uint32_t device = Load32(kGraphicsDevice);
        if (Load8(kUsesCoverage) != 0)
        {
            // Neighbors use other parts of a point, so that the pattern isn't seen
            constexpr uint32_t kPattern = 0xAA;
            Call(ctx, base, D3DDevice_SetRenderState_AlphaToMaskEnable, device, 1u);
            const uint32_t deviceNow = Load32(kGraphicsDevice);
            Call(ctx, base, D3DDevice_SetRenderState_AlphaToMaskOffsets, deviceNow, kPattern);
            return deviceNow;
        }
        // Only points that are at least half there
        Call(ctx, base, device_set_alpha_test_enable, device, 1u);
        Call(ctx, base, device_set_alpha_function, Load32(kGraphicsDevice), kGreaterOrEqual);
        const uint32_t deviceNow = Load32(kGraphicsDevice);
        Call(ctx, base, device_set_alpha_reference, deviceNow, kHalf);
        return deviceNow;
    }
    const uint32_t device = Load32(kGraphicsDevice);
    if (Load8(kUsesCoverage) != 0)
        Call(ctx, base, D3DDevice_SetRenderState_AlphaToMaskEnable, device, 0u);
    else
        Call(ctx, base, device_set_alpha_test_enable, device, 0u);
    return device;
})

// Gives the highest exposure that was wanted in the last moment. Our hook (exposure.cpp) uses the call of this to change how fast the
// exposure moves.
//   In:  r3 exposure: see Exposure
//        f1 seconds: how long that moment is
//   Out: f1 = the highest one
H3_REPLACE_BEHIND_HOOK_DOUBLE(8244DAB8, exposure_get_highest_wanted, {
    const uint32_t exposure = ctx.r3.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Begin with the lowest number that there is, so that the first one is always higher
    double highest = Real(kLowest);
    ForLastExposures(ctx, exposure, seconds, [&](double wanted) {
        if (!(highest > wanted))
            highest = wanted;
    });
    return highest;
})
