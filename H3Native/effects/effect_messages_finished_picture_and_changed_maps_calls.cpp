// Effects that ask for their parts (particles, trails, beams, marks) with messages, how the finished picture is put together, and things
// of changed maps.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.
// The functions with H3_REPLACE_BEHIND_HOOK_.. are called by a hook of ours (H3Recomp/hooks/effect_messages.cpp), which first sets the part
// of the stack that they use to 0, so that films play the same every time.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152218, device_enable_scissor);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216EF90, render_target_get_scale);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82185928, texture_choose_surface_or_plain);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821A1B68, tag_iterator_next);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D2A40, map_variant_place_object);
H3_GAME_FUNCTION(822084A0, match_get_kind_of_game);
H3_GAME_FUNCTION(8220A480, rules_level_begins_anew);
H3_GAME_FUNCTION(8220A4B8, match_is_symmetric);
H3_GAME_FUNCTION(8220A500, match_is_asymmetric);
H3_GAME_FUNCTION(8221A0C0, globals_get_grenade_type_from_equipment);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82235058, effect_random_velocity);
H3_GAME_FUNCTION(82236150, effect_location_get_matrix);
H3_GAME_FUNCTION(82236C78, effect_request_contrail_begin);
H3_GAME_FUNCTION(822373F0, effect_request_light_volume_begin);
H3_GAME_FUNCTION(82237768, effect_request_beam_begin);
H3_GAME_FUNCTION(82238100, effect_send_places);
H3_GAME_FUNCTION(82239CE8, particle_get_matrix);
H3_GAME_FUNCTION(8223A398, effect_part_make);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8223C4E0, effect_budget_take);
H3_GAME_FUNCTION(8223CB78, shared_list_add_92);
H3_GAME_FUNCTION(8225E2D8, material_effects_type_find_material);
H3_GAME_FUNCTION(8225E3B0, material_effects_find_type);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82273400, map_replace_weapon);
H3_GAME_FUNCTION(82273510, map_replace_vehicle);
H3_GAME_FUNCTION(8228C640, place_find_middle_between_walls);
H3_GAME_FUNCTION(8244A7F0, exposure_get_settings);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::vars;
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

    // Where the addresses of some of the game's tables are in the thread's list
    // the running effects, 156 bytes each {.., +4 bits, +8 the tag, .., +48 the object, .., +72 the event, ..}
    // the film scene that runs now {.., +16 how many objects, +20 their names and handles, 40 bytes each}
    // the running events of effects, 20 bytes each {.., +2 bits: 4 it is over, +3 (byte) which event of the tag, ..}
    // places where effects are, 64 bytes each {.., +2 which bone, .., +8 the next place, +12 the matrix}

    // Places in the game's memory
    constexpr uint32_t kTwoTo32 = 0x820009C4;  // 4294967300.0: 2 to the power of 32
    constexpr uint32_t kPlainRange = 0x82000A80;  // 65535
    constexpr uint32_t kCurveHeight = 0x82000B3C;  // 1.4938
    constexpr uint32_t kCurveFirst = 0x82000B50;  // 1.00415
    constexpr uint32_t kCurveThird = 0x82000B54;  // -0.15
    constexpr uint32_t kOneDouble = 0x82000C88;  // 1, in double precision
    constexpr uint32_t kMinusOneDouble = 0x82000D48;  // -1, in double precision
    constexpr uint32_t kNearlyStraight = 0x820265BC;  // 0.9
    constexpr uint32_t kWhyParticles = 0x8203E804;  // a text that says what a random number is for: "creating-particle-system"
    constexpr uint32_t kWhyContrail = 0x8203E820;  // "event-request-contrail-system"
    constexpr uint32_t kWhyLightVolume = 0x8203E840;  // "event-request-light_volume-system"
    constexpr uint32_t kWhyBeam = 0x8203E888;  // "event-request-beam-system"
    constexpr uint32_t kWhyDecal = 0x8203E8A4;  // "event-request-decal-system"
    constexpr uint32_t kWhyPart = 0x8203E90C;  // "effect-generate-part"
    constexpr uint32_t kScaleSquared = 0x82058B28;  // 2.5, in double precision
    // how the picture is finished: 1 without the glow (and with another shader), 2 without the streaks
    constexpr uint32_t kPictureChoice = 0x82737634;
    constexpr uint32_t kSmoothPicture = 0x8273763C;  // 1 if the picture is smoothed when it is made larger
    constexpr uint32_t kCurveScale = 0x82737658;  // how strong the curve for the brightness is
    constexpr uint32_t kNoArea = 0x8273A160;  // what was drawn last, as it is when nothing was
    constexpr uint32_t kWaterNumbers = 0x827C6010;  // the numbers for the shader, four at a time
    constexpr uint32_t kWaterScale = 0x827C604C;  // one of them: how large the picture is that is drawn into
    constexpr uint32_t kDepthPicture = 0x82832B78;  // the picture with the depth of each point
    constexpr uint32_t kPicture26 = 0x828332A8;  // the picture that is finished here
    constexpr uint32_t kWaterPixelShader = 0x8283690C;  // the shader for the points
    constexpr uint32_t kWaterVertexShader = 0x8283692C;  // the shader for the corners
    // {.., +4 the definition: +92 for each importance 16 bytes, the last 4: how many messages there may be}
    constexpr uint32_t kWaterFirst = 0x829E7AEC;  // the first texture of each surface, 216 bytes apart
    constexpr uint32_t kWaterSecond = 0x829E7B20;  // the second
    constexpr uint32_t kWaterThird = 0x829E7B54;  // the third
    constexpr uint32_t kWaterFourth = 0x829E7B88;  // the fourth
    constexpr uint32_t kWaterHasFourth = 0x829E7CD8;  // whether each surface has a fourth texture, 48 bytes apart

    // Does a part or a particle system of an effect fit to how the effect is now? Both begin with the same two numbers.
    //   wish: {(2 bytes) 0 everywhere, 1 only in the air, 2 only under water, +2 (2 bytes) 0 always, 1 only without violence, 2 only with it}
    bool FitsToEffect(uint32_t effectBits, uint32_t wish)
    {
        const bool isUnderWater = (effectBits >> 23 & 1) != 0, isViolent = (effectBits >> 4 & 1) != 0;
        const uint32_t surroundings = Load16(wish), violence = Load16(wish + 2);
        return (surroundings == 0 || surroundings == (isUnderWater ? 2 : 1)) && violence != (isViolent ? 1 : 2);
    }
    // The head that all messages about effects have: {the kind, +4 the effect, +8 its tag, +12 the event, +16 (byte) which event of the tag,
    // +17 (byte) importance, +18 (2 bytes) the event's own number, .. what the kind needs}
    void WriteMessageHead(const PPCContext& ctx, uint32_t message, uint32_t kind, uint32_t effect, uint32_t event, uint32_t importance)
    {
        const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
        Store32(message, kind);
        Store32(message + 4, effect);
        Store32(message + 8, Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8));
        Store32(message + 12, event);
        Store8(message + 16, Load8(eventData + 3));
        Store8(message + 17, importance);
        Store16(message + 18, Load16(eventData + 4));
    }

    // Hands a message to the threads that draw, if there is room for one of this importance. For each importance there are 16 bytes, +12 how
    // many there may be
    void SendEffectMessage(PPCContext& ctx, uint8_t* base, uint32_t message)
    {
        const uint32_t count = Load32(kEffectMessageCount) + 1, limits = Load32(Load32(Load32(kEffectLimits) + 4) + 92);
        if (count > Load32(limits + Load8(message + 17) * 16 + 12))
            return;
        Store32(kEffectMessageCount, count);
        Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), message);
    }
}

// Asks for the particles of an event of an effect. For each particle system that fits (in the air or under water, violence, first or
// third person) it writes one message that it begins, one for each place, and one that these were all.
//   In:  r3 the effect
//        r4 event: which of its events
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82236260, effect_request_particle_systems, {
    enum MessageKind : uint32_t { kBegins = 0, kPlace = 1, kEnds = 2 };
    constexpr uint32_t kEventBytes = 68, kSystemBytes = 92, kPlaceBytes = 64, kIsLeftOutToSaveTime = 0x10, kInFirstPerson = 1;
    const uint32_t event = ctx.r4.u32, effect = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t screens = SignedShort(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180);
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156), isFirstPerson = Load8(effectData + 66),
        isFirstPerson2 = Load8(effectData + 65);
    // The event in the effect's tag: {.., +4 bits, .., +56 how many particle systems, +60 where they are}
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t definition = Load32(TagData(Load32(effectData + 8)) + 48) + Load8(eventData + 3) * kEventBytes, eventBits = Load32(definition + 4);
    Store32(frame.Address(8), definition);
    // With three or four players on one screen, some systems are left out; not in film scenes
    bool mustSave = false;
    if (int32_t(screens) > 2)
    {
        const uint32_t cinematics = TlsSlot(ctx, tls::kCinematics);
        const bool inFilmScene = cinematics != 0 && Load8(cinematics + 5) != 0;
        mustSave = !inFilmScene && Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) == 0;
    }
    if (int32_t(Load32(definition + 56)) <= 0)
        return effect;
    const double zero = Real(kZero), one = Real(kOne), twoTo32 = Real(kTwoTo32);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), kWhyParticles);
    for (uint32_t number = 0; int32_t(number) < int32_t(Load32(definition + 56)); ++number, Store32(frame.Address(4), number * kSystemBytes))
    {
        // {importance (byte), .., +20 at which kind of place, +24 how the place is turned, +26 surroundings, +28 violence, +30 view, .., +34 bits}
        const uint32_t system = Load32(definition + 60) + number * kSystemBytes, view = Load16(system + 30), effectBits = Load32(effectData + 4);
        if (!FitsToEffect(effectBits, system + 26) || (view == kInFirstPerson && (effectBits >> 7 & 1) == 0))
            continue;
        if (mustSave && (Load16(system + 34) & kIsLeftOutToSaveTime) != 0)
            continue;

        // The first message: a particle system begins. Behind the head come the numbers that all its places share
        const uint32_t begin = frame.Address(32);
        WriteMessageHead(ctx, begin, kBegins, effect, event, Load8(system));
        Store32(begin + 24, Load32(effectData + 32));
        StoreFloat(begin + 32, Real(eventData + 16));
        Store32(begin + 56, number);
        Store32(begin + 60, Load32(effectData + 136));
        // A number by chance, so that all consoles make the same particles from it
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, random_real_in_range, Load32(frame.Address(12)), 0u, effectData);
        Store32(begin + 28, uint32_t(ppc::Fctidz(Single(ctx.f1.f64 * twoTo32))));
        // Since when it runs, how large and how strong it is (the effect's two scales), what it hangs on, and in which view it is seen
        const uint32_t seconds = Load32(effectData + 124), bits = Load32(effectData + 4);
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(seconds))));
        StoreFloat(begin + 36, ToReal(seconds));
        StoreFloat(begin + 40, Real(effectData + 76));
        StoreFloat(begin + 44, Real(effectData + 80));
        Store32(begin + 48, Load32(effectData + 48));
        Store32(begin + 52, Signed16(Signed8(isFirstPerson) | Signed8(isFirstPerson2)));
        // Bits of the message: 2 comes from the event, 4 and 8 from the effect
        Store32(begin + 20, (eventBits & 2) | (bits >> 15 & 1) << 2 | (bits >> 16 & 1) << 3);
        SendEffectMessage(ctx, base, begin);

        // One more message for each place where the particles come from
        const uint32_t message = frame.Address(128);
        uint32_t place = Call(ctx, base, effect_location_next, effectData, Load32(effectData + (Load32(system + 20) + 23) * 4), view);
        while (place != kNone)
        {
            // Where it is and how it is turned: the scale, three directions and the place, 52 bytes together. Behind that how fast the effect moves
            const uint32_t placeData = TlsElement(ctx, tls::kEffectLocations, place, kPlaceBytes);
            const uint32_t matrix = Call(ctx, base, effect_location_get_matrix, effectData, placeData, frame.Address(320), Load16(system + 24) != 0
                ? 1u : 0u);
            WriteMessageHead(ctx, message, kPlace, effect, event, Load8(system));
            Call(ctx, base, memory_copy, message + 24, matrix, 52u);
            Copy(message + 76, effectData + 36, 12);
            // Is the place in the first person view?
            const uint32_t bone = Load16(placeData + 2);
            Store32(message + 20, bone != 0xFFFF && (bone & 0x8000) != 0 ? 1 : 0);
            SendEffectMessage(ctx, base, message);
            place = Call(ctx, base, effect_location_next, effectData, Load32(placeData + 8), view);
        }
        // The last message: these were all places
        const uint32_t end = frame.Address(224);
        WriteMessageHead(ctx, end, kEnds, effect, event, Load8(system));
        Store32(end + 20, 0);
        SendEffectMessage(ctx, base, end);
    }
    return effect;
})

// Asks for a trail of an effect: writes a message that it begins. The message begins as in effect_request_particle_systems.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event {.., +10 (byte) importance, .., +28 the trail's tag, ..}
//        r6 partNumber: which part it is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82236C78, effect_request_contrail_begin, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, partNumber = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    // The event is over: nothing more to ask for.
    if ((uint32_t(Load8(eventData + 2)) & 4) != 0)
        return 136;
    // What all its places share: how strong and how large, since when it runs, how important it is
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    const uint32_t seconds = Load32(effectData + 124);
    const uint32_t importance = Load8(part + 10);
    StoreFloat(frame.Address(48), Real(eventData + 16));
    StoreFloat(frame.Address(56), Real(effectData + 76));
    const uint32_t isFirstPerson = Load8(effectData + 65);
    const uint32_t effectTag = Load32(effectData + 8);
    const uint32_t isFirstPerson2 = Load8(effectData + 66);
    StoreFloat(frame.Address(60), Real(effectData + 80));
    Store8(frame.Address(33), importance);
    // Which effect it is, and which object it hangs on
    const uint32_t effectNumber = Load32(effectData + 32);
    const uint32_t object = Load32(effectData + 48);
    Store32(frame.Address(24), effectTag);
    Store32(frame.Address(20), effect);
    Store32(frame.Address(28), event);
    Store32(frame.Address(40), effectNumber);
    Store32(frame.Address(64), object);
    Store32(frame.Address(72), partNumber);
    Store32(frame.Address(36), 0);
    // The kind of the message: a trail begins.
    Store32(frame.Address(16), 3);
    Store32(frame.Address(68), Signed8(isFirstPerson2) | Signed8(isFirstPerson));
    Store8(frame.Address(32), Load8(eventData + 3));
    Store16(frame.Address(34), Load16(eventData + 4));
    StoreFloat(frame.Address(52), ToReal(seconds));
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(16));
})

// Asks for a trail at one place: writes a message with the place, a speed by chance and a number by chance.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event {.., +10 (byte) importance, .., +32 and +36 the speed from and to, .., +48 an angle, .., +88
//          bits}
//        r6 place: the place {scale, +4 forward, +16 left, +28 up, +40 where}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82236D90, effect_request_contrail_place, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, place = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // The event is over.
    if ((uint32_t(Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 2)) & 4) != 0)
        return effect;
    // The speed that the tag wants: between two numbers, and at most this angle away from forward
    const uint32_t scaleBits = Load32(part + 88);
    const double angle = Real(part + 48);
    const double speedTo = Real(part + 36);
    const double speedFrom = Real(part + 32);
    Store32(frame.Address(20), Load32(part + 92));
    Store32(frame.Address(12), scaleBits);
    // A speed by chance, in a cone around forward.
    ctx.f1.f64 = speedFrom;
    ctx.f2.f64 = speedTo;
    ctx.f3.f64 = angle;
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    Call(ctx, base, effect_random_velocity, kWhyContrail, 0u, effectData, place + 4, frame.Address(48), frame.Address(32));
    // The head of the message: which effect, which event, how important
    const uint32_t importance = Load8(part + 10);
    Store32(frame.Address(68), effect);
    Store32(frame.Address(76), event);
    Store8(frame.Address(81), importance);
    const uint32_t effectTag = Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8);
    // The kind of the message: one more place for a trail.
    Store32(frame.Address(64), 4);
    Store32(frame.Address(72), effectTag);
    // Which event of the tag, and its running number
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(80), Load8(eventData + 3));
    Store16(frame.Address(82), eventSerial);
    // The place, and the speed.
    Call(ctx, base, memory_copy, frame.Address(88), place, 52u);
    const double one = Real(kOne);
    const double zero = Real(kZero);
    Store32(frame.Address(140), Load32(frame.Address(32)));
    Store32(frame.Address(144), Load32(frame.Address(36)));
    Store32(frame.Address(148), Load32(frame.Address(40)));
    // A number by chance, so that the trail looks the same on all consoles.
    ctx.f1.f64 = zero;
    ctx.f2.f64 = one;
    Call(ctx, base, random_real_in_range, kWhyContrail, 0u, effectData);
    const double random = ctx.f1.f64;
    Store32(frame.Address(152), uint32_t(ppc::Fctidz(Single(random * Real(kTwoTo32)))));
    Store32(frame.Address(84), 0);
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(64));
})

// Asks for a light volume of an effect (such as the light of a jet): writes a message that it begins.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event, see effect_request_contrail_begin
//        r6 partNumber: which part it is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(822373F0, effect_request_light_volume_begin, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, partNumber = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    // The event is over: nothing more to ask for.
    if ((uint32_t(Load8(eventData + 2)) & 4) != 0)
        return 136;
    // What all its places share: how strong and how large, since when it runs, how important it is
    const uint32_t importance = Load8(part + 10);
    StoreFloat(frame.Address(32), Real(eventData + 16));
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    const uint32_t isFirstPerson = Load8(effectData + 66);
    const uint32_t isFirstPerson2 = Load8(effectData + 65);
    StoreFloat(frame.Address(40), Real(effectData + 76));
    const uint32_t effectTag = Load32(effectData + 8);
    const double secondScale = Real(effectData + 80);
    Store8(frame.Address(17), importance);
    // Which effect it is, and which object it hangs on
    const uint32_t effectNumber = Load32(effectData + 32);
    const uint32_t object = Load32(effectData + 48);
    StoreFloat(frame.Address(44), secondScale);
    Store32(frame.Address(8), effectTag);
    Store32(frame.Address(4), effect);
    Store32(frame.Address(12), event);
    Store32(frame.Address(24), effectNumber);
    Store32(frame.Address(48), object);
    Store32(frame.Address(56), partNumber);
    Store32(frame.Address(20), 0);
    // The kind of the message: a light volume begins.
    Store32(frame.Address(0), 6);
    Store32(frame.Address(52), Signed8(isFirstPerson) | Signed8(isFirstPerson2));
    Store8(frame.Address(16), Load8(eventData + 3));
    Store16(frame.Address(18), Load16(eventData + 4));
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(0));
})

// Asks for a light volume at one place, as effect_request_contrail_place does for a trail.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event, see effect_request_contrail_place
//        r6 place: the place {scale, +4 forward, +16 left, +28 up, +40 where}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(822374E8, effect_request_light_volume_place, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, place = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // The event is over.
    if ((uint32_t(Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 2)) & 4) != 0)
        return effect;
    // The speed that the tag wants: between two numbers, and at most this angle away from forward
    const uint32_t scaleBits = Load32(part + 88);
    const double angle = Real(part + 48);
    const double speedTo = Real(part + 36);
    const double speedFrom = Real(part + 32);
    Store32(frame.Address(20), Load32(part + 92));
    Store32(frame.Address(12), scaleBits);
    // A speed by chance, in a cone around forward.
    ctx.f1.f64 = speedFrom;
    ctx.f2.f64 = speedTo;
    ctx.f3.f64 = angle;
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    Call(ctx, base, effect_random_velocity, kWhyLightVolume, 0u, effectData, place + 4, frame.Address(48), frame.Address(32));
    // The head of the message: which effect, which event, how important
    const uint32_t importance = Load8(part + 10);
    Store32(frame.Address(68), effect);
    Store32(frame.Address(76), event);
    Store8(frame.Address(81), importance);
    const uint32_t effectTag = Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8);
    // The kind of the message: one more place for a light volume.
    Store32(frame.Address(64), 7);
    Store32(frame.Address(72), effectTag);
    // Which event of the tag, and its running number
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(80), Load8(eventData + 3));
    Store16(frame.Address(82), eventSerial);
    // The place, and the speed.
    Call(ctx, base, memory_copy, frame.Address(88), place, 52u);
    const double one = Real(kOne);
    const double zero = Real(kZero);
    Store32(frame.Address(140), Load32(frame.Address(32)));
    Store32(frame.Address(144), Load32(frame.Address(36)));
    Store32(frame.Address(148), Load32(frame.Address(40)));
    // A number by chance, so that it looks the same on all consoles.
    ctx.f1.f64 = zero;
    ctx.f2.f64 = one;
    Call(ctx, base, random_real_in_range, kWhyLightVolume, 0u, effectData);
    const double random = ctx.f1.f64;
    Store32(frame.Address(152), uint32_t(ppc::Fctidz(Single(random * Real(kTwoTo32)))));
    Store32(frame.Address(84), 0);
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(64));
})

// Asks for a beam of an effect: writes a message that it begins.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event, see effect_request_contrail_begin
//        r6 partNumber: which part it is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82237768, effect_request_beam_begin, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, partNumber = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    // The event is over: nothing more to ask for.
    if ((uint32_t(Load8(eventData + 2)) & 4) != 0)
        return 136;
    // What all its places share: how strong and how large, since when it runs, how important it is
    const uint32_t importance = Load8(part + 10);
    StoreFloat(frame.Address(32), Real(eventData + 16));
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    const uint32_t isFirstPerson = Load8(effectData + 66);
    const uint32_t isFirstPerson2 = Load8(effectData + 65);
    StoreFloat(frame.Address(40), Real(effectData + 76));
    const uint32_t effectTag = Load32(effectData + 8);
    const double secondScale = Real(effectData + 80);
    Store8(frame.Address(17), importance);
    // Which effect it is, and which object it hangs on
    const uint32_t effectNumber = Load32(effectData + 32);
    const uint32_t object = Load32(effectData + 48);
    StoreFloat(frame.Address(44), secondScale);
    Store32(frame.Address(8), effectTag);
    Store32(frame.Address(4), effect);
    Store32(frame.Address(12), event);
    Store32(frame.Address(24), effectNumber);
    Store32(frame.Address(48), object);
    Store32(frame.Address(56), partNumber);
    Store32(frame.Address(20), 0);
    // The kind of the message: a beam begins.
    Store32(frame.Address(0), 9);
    Store32(frame.Address(52), Signed8(isFirstPerson) | Signed8(isFirstPerson2));
    Store8(frame.Address(16), Load8(eventData + 3));
    Store16(frame.Address(18), Load16(eventData + 4));
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(0));
})

// Asks for a beam at one place, as effect_request_contrail_place does for a trail.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event, see effect_request_contrail_place
//        r6 place: the place {scale, +4 forward, +16 left, +28 up, +40 where}
//        r7 inFirstPerson: (byte) 1: the place is in the first person view
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82237860, effect_request_beam_place, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, place = ctx.r6.u32, inFirstPerson = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    // The event is over.
    if ((uint32_t(Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 2)) & 4) != 0)
        return effect;
    // The speed that the tag wants: between two numbers, and at most this angle away from forward
    const uint32_t scaleBits = Load32(part + 88);
    const double angle = Real(part + 48);
    const double speedTo = Real(part + 36);
    const double speedFrom = Real(part + 32);
    Store32(frame.Address(20), Load32(part + 92));
    Store32(frame.Address(12), scaleBits);
    // A speed by chance, in a cone around forward.
    ctx.f1.f64 = speedFrom;
    ctx.f2.f64 = speedTo;
    ctx.f3.f64 = angle;
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    Call(ctx, base, effect_random_velocity, kWhyBeam, 0u, effectData, place + 4, frame.Address(48), frame.Address(32));
    // The head of the message: which effect, which event, how important
    const uint32_t importance = Load8(part + 10);
    Store32(frame.Address(68), effect);
    Store32(frame.Address(76), event);
    Store8(frame.Address(81), importance);
    const uint32_t effectTag = Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8);
    // The kind of the message: one more place for a beam.
    Store32(frame.Address(64), 10);
    Store32(frame.Address(72), effectTag);
    // Which event of the tag, and its running number
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(80), Load8(eventData + 3));
    Store16(frame.Address(82), eventSerial);
    // The place, and the speed.
    Call(ctx, base, memory_copy, frame.Address(88), place, 52u);
    const double one = Real(kOne);
    const double zero = Real(kZero);
    Store32(frame.Address(140), Load32(frame.Address(32)));
    Store32(frame.Address(144), Load32(frame.Address(36)));
    Store32(frame.Address(148), Load32(frame.Address(40)));
    // A number by chance, so that it looks the same on all consoles.
    ctx.f1.f64 = zero;
    ctx.f2.f64 = one;
    Call(ctx, base, random_real_in_range, kWhyBeam, 0u, effectData);
    const double random = ctx.f1.f64;
    Store32(frame.Address(152), uint32_t(ppc::Fctidz(Single(random * Real(kTwoTo32)))));
    // A beam from the player's own weapon is drawn together with the weapon
    Store32(frame.Address(84), (uint32_t(uint8_t(inFirstPerson)) != 0 ? 1u : 0u));
    // It is only sent if there is room for a message of this importance
    return Call(ctx, base, effect_budget_take, frame.Address(64));
})

// Asks for a mark on a surface (a bullet hole, a burn). Its direction can be turned a little by chance.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 part: the part of the event {.., +10 (byte) importance, .., +28 the mark's tag, +32 and +36 the speed from and to, .., +48
//          an angle, .., +88 bits}
//        r6 place: the place {scale, +4 forward, +16 left, +28 up, +40 where}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82237F70, effect_request_decal, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, part = ctx.r5.u32, place = ctx.r6.u32;
    constexpr uint32_t kMark = 12;                                                                                    // a kind of message
    constexpr uint32_t kImportance = 10, kTag = 28, kSpeedFrom = 32, kSpeedTo = 36, kAngle = 48, kScaleBits = 88;     // in the part
    constexpr uint32_t kForward = 4, kWhere = 40;                                                                     // in the place
    constexpr uint32_t kLimitSize = 16, kMostMessages = 12;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // The message: {its kind, +4 which effect, +8 the effect's tag, +12 which event, +16 and +18 more of the event, +17 importance, +20 0, +24 the
    // place, +36 the direction, +48 the mark's tag, +52 the object that the effect hangs on, +56 importance}
    const uint32_t message = frame.Address(64), importance = Load8(part + kImportance);
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156), eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    Store32(message, kMark);
    Store32(message + 4, effect);
    Store32(message + 8, Load32(effectData + 8));
    Store32(message + 12, event);
    Store8(message + 16, Load8(eventData + 3));
    Store8(message + 17, importance);
    Store16(message + 18, Load16(eventData + 4));
    Store32(message + 20, 0);
    // Without a speed it points straight forward; or by chance in a cone around forward
    const double speedFrom = Real(part + kSpeedFrom), speedTo = Real(part + kSpeedTo);
    if (speedFrom == Real(kZero) && speedTo == Real(kZero))
    {
        Copy(message + 36, place + kForward, 12);
    }
    else
    {
        Store32(frame.Address(12), Load32(part + kScaleBits));
        Store32(frame.Address(20), Load32(part + kScaleBits + 4));
        ctx.f1.f64 = speedFrom;
        ctx.f2.f64 = speedTo;
        ctx.f3.f64 = Real(part + kAngle);
        const uint32_t direction = frame.Address(32);
        Call(ctx, base, effect_random_velocity, kWhyDecal, 0u, effectData, place + kForward, frame.Address(48), direction);
        Copy(message + 36, direction, 12);
    }
    Copy(message + 24, place + kWhere, 12);
    Store32(message + 48, Load32(part + kTag));
    Store32(message + 52, Load32(effectData + 48));
    Store8(message + 56, Load8(part + kImportance));
    // Is there room for one more of this importance?
    const uint32_t limits = Load32(Load32(Load32(kEffectLimits) + 4) + 92), most = Load32(limits + importance * kLimitSize + kMostMessages);
    const uint32_t count = Load32(kEffectMessageCount) + 1;
    if (count > most)
        return Load8(part + kImportance);
    Store32(kEffectMessageCount, count);
    return Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), message);
})

// Tells the threads that draw where the places of an effect are now that moves with an object. One message for each place of those kinds
// that ask for it.
//   In:  r3 the effect
//        r4 isNew: (byte) 1: the effect has just been attached
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82238100, effect_send_places, {
    constexpr uint32_t kPlaceMoves = 15, kIsNew = 16, kPlaceBytes = 64, kPlaceKindBytes = 12;
    const uint32_t isNew = ctx.r4.u32, effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156), definition = TagData(Load32(effectData + 8));
    uint32_t place = effect;
    // Only effects whose definition says that they follow
    if ((Load32(definition) >> 15 & 1) == 0)
        return place;
    // The head of the message is the same for all places, so it is written only once
    const uint32_t message = frame.Address(0);
    WriteMessageHead(ctx, message, kPlaceMoves, effect, Load32(effectData + 72), Load8(definition + 20));
    Store32(message + 20, True(isNew) ? kIsNew : 0);
    for (uint32_t kind = 0; int32_t(kind) < int32_t(Load32(definition + 32)); ++kind)
    {
        // Does this kind of place move? {.., +4 bits: 4 it does}
        if ((Load32(Load32(definition + 36) + kind * kPlaceKindBytes + 4) & 4) == 0)
            continue;
        place = Call(ctx, base, effect_location_next, effectData, Load32(effectData + 92 + kind * 4), 0u);
        while (place != kNone)
        {
            Store32(message + 24, place);
            const uint32_t placeData = TlsElement(ctx, tls::kEffectLocations, place, kPlaceBytes), bone = Load16(placeData + 2);
            uint32_t matrix = placeData + 12;
            // On a bone: where that is, times where the place is on it
            if (bone != 0xFFFF && Load32(effectData + 48) != kNone)
            {
                const uint32_t boneMatrix = frame.Address(160);
                Call(ctx, base, effect_get_node_matrix, effectData, bone, boneMatrix);
                matrix = frame.Address(96);
                Call(ctx, base, matrix4x3_multiply, boneMatrix, placeData + 12, matrix);
            }
            Call(ctx, base, memory_copy, message + 28, matrix, 52u);
            SendEffectMessage(ctx, base, message);
            place = Call(ctx, base, effect_location_next, effectData, Load32(placeData + 8), 0u);
        }
    }
    return place;
})

// Tells the threads that draw that an effect is attached now, and where all its places are.
//   In:  r3 the effect
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82238408, effect_send_begin_and_places, {
    const uint32_t effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // How many messages there may be for each importance, and how many there are already
    const uint32_t settings = Load32(kEffectLimits);
    Store32(frame.Address(4), effect);
    const uint32_t limits = Load32(settings + 4);
    const uint32_t limitsAt = Load32(limits + 92);
    const uint32_t countBefore = Load32(kEffectMessageCount);
    Store32(frame.Address(20), 0);
    // The kind of the message: an effect is attached.
    Store32(frame.Address(0), 16);
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    const uint32_t effectTag = Load32(effectData + 8);
    const uint32_t event = Load32(effectData + 72);
    Store32(frame.Address(12), event);
    Store32(frame.Address(8), effectTag);
    // The importance is in the effect's tag, at +20
    const uint32_t importance = Load8(TagData(effectTag) + 20);
    Store8(frame.Address(17), importance);
    const uint32_t most = Load32(limitsAt + std::rotl(importance, 4) + 12);
    // Which event of the tag, and its running number
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(16), Load8(eventData + 3));
    Store16(frame.Address(18), eventSerial);
    const uint32_t countAfter = countBefore + 1;
    // Is there room for a message of this importance?
    if (countAfter <= most)
    {
        Store32(kEffectMessageCount, countAfter);
        Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), frame.Address(0));
    }
    // Then the places.
    return Call(ctx, base, effect_send_places, effect, 1u);
})

// Tells the threads that draw that an event of an effect goes on.
//   In:  r3 the effect
//        r4 event: which of its events
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82238510, effect_send_next_event, {
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    Store32(frame.Address(12), event);
    Store32(frame.Address(4), effect);
    // How many messages there may be for each importance, and how many there are already
    const uint32_t settings = Load32(kEffectLimits);
    const uint32_t limits = Load32(settings + 4);
    const uint32_t countBefore = Load32(kEffectMessageCount);
    const uint32_t limitsAt = Load32(limits + 92);
    Store32(frame.Address(20), 0);
    // The kind of the message: an event goes on.
    Store32(frame.Address(0), 17);
    const uint32_t effectTag = Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8);
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventNumber = Load8(eventData + 3);
    Store32(frame.Address(8), effectTag);
    // Here the importance is that of the event (68 bytes each in the tag, +8)
    const uint32_t importance = uint32_t(Load8(Load32(TagData(effectTag) + 48) + eventNumber * 68 + 8));
    Store8(frame.Address(17), importance);
    const uint32_t most = Load32(limitsAt + std::rotl(importance, 4) + 12);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(16), Load8(eventData + 3));
    Store16(frame.Address(18), eventSerial);
    const uint32_t countAfter = countBefore + 1;
    // No room for a message of this importance.
    if (countAfter > most)
        return TlsSlot(ctx, tls::kEffects);
    Store32(kEffectMessageCount, countAfter);
    return Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), frame.Address(0));
})

// Tells the threads that draw that an effect isn't attached any more.
//   In:  r3 the effect
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82238618, effect_send_end, {
    const uint32_t effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    Store32(frame.Address(4), effect);
    // How many messages there may be for each importance, and how many there are already
    const uint32_t settings = Load32(kEffectLimits);
    const uint32_t limits = Load32(settings + 4);
    const uint32_t limitsAt = Load32(limits + 92);
    const uint32_t countBefore = Load32(kEffectMessageCount);
    Store32(frame.Address(20), 0);
    // The kind of the message: an effect is let go.
    Store32(frame.Address(0), 18);
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156);
    const uint32_t effectTag = Load32(effectData + 8);
    const uint32_t event = Load32(effectData + 72);
    Store32(frame.Address(12), event);
    Store32(frame.Address(8), effectTag);
    // The importance is in the effect's tag, at +20
    const uint32_t importance = Load8(TagData(effectTag) + 20);
    Store8(frame.Address(17), importance);
    const uint32_t most = Load32(limitsAt + std::rotl(importance, 4) + 12);
    // Which event of the tag, and its running number
    const uint32_t eventData = TlsElement(ctx, tls::kEffectEvents, event, 20);
    const uint32_t eventSerial = Load16(eventData + 4);
    Store8(frame.Address(16), Load8(eventData + 3));
    Store16(frame.Address(18), eventSerial);
    const uint32_t countAfter = countBefore + 1;
    // No room for a message of this importance.
    if (countAfter > most)
        return effect;
    Store32(kEffectMessageCount, countAfter);
    return Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), frame.Address(0));
})

// Makes all parts of an event of an effect: sounds, lights, objects, damage, beams, trails. Each part is made at each place of its kind.
//   In:  r3 the effect
//        r4 event: which of its events
//        r5 makeAll: (byte) 1: all parts, 0: only those that are made again and again
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82239DB0, effect_make_parts, {
    // What a part is stands in it as four letters: "beam", "cntl" (a trail), "ltvl" (a light volume), "obje" (an object), "char", "jpt!" (damage)
    enum Kind : uint32_t { kBeam = 0x6265616D, kTrail = 0x636E746C, kLightVolume = 0x6C74766C, kObject = 0x6F626A65, kCharacter = 0x63686172,
        kDamage = 0x6A707421 };
    constexpr uint32_t kEventBytes = 68, kPartBytes = 96, kPlaceBytes = 64;
    constexpr uint32_t kIsMoved = 0x02, kIsAlwaysFree = 0x04, kIsRepeated = 0x20;  // bits of a part
    constexpr uint32_t kIsScaled = 0x20;                                           // a bit of its two scales
    const uint32_t makeAll = ctx.r5.u32, event = ctx.r4.u32, effect = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 544);
    Store8(home + 39, makeAll);
    // The event in the effect's tag: {.., +32 how many parts it has, +36 where they are}
    const uint32_t effectData = TlsElement(ctx, tls::kEffects, effect, 156), definition = TagData(Load32(effectData + 8));
    const uint32_t eventDefinition = Load32(definition + 48) + Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 3) * kEventBytes;
    const double one = Real(kOne);
    for (uint32_t partNumber = 0; int32_t(partNumber) < int32_t(Load32(eventDefinition + 32)); partNumber = Signed16(partNumber + 1))
    {
        // {surroundings, +2 violence, +4 the kind of place, .., +8 bits, +10 importance, +11 view, +12 what it is, .., +28 its tag, .., +60 and +64
        // how far it is moved, .., +88 and +92 whether the effect's two scales count}
        const uint32_t part = Load32(eventDefinition + 36) + partNumber * kPartBytes;
        const auto Kind = [&] { return Load32(part + 12); };
        // Not without a tag, nor at a kind of place that the effect doesn't have
        const int32_t placeKind = Short(part + 4);
        if (placeKind < 0 || placeKind >= int32_t(Load32(definition + 32)) || Load32(part + 28) == kNone)
            continue;
        if (!True(makeAll) && (Load16(part + 8) & kIsRepeated) == 0)
            continue;
        if (!FitsToEffect(Load32(effectData + 4), part))
            continue;
        // Beams, trails and light volumes are named first, and get their places afterwards
        if (Kind() == kBeam)
            Call(ctx, base, effect_request_beam_begin, effect, event, part, partNumber);
        else if (Kind() == kTrail)
            Call(ctx, base, effect_request_contrail_begin, effect, event, part, partNumber);
        else if (Kind() == kLightVolume)
            Call(ctx, base, effect_request_light_volume_begin, effect, event, part, partNumber);
        // Then the part at each of its places
        uint32_t place = Call(ctx, base, effect_location_next, effectData, Load32(effectData + (SignedShort(part + 4) + 23) * 4),
            uint32_t(Load8(part + 11)));
        while (place != kNone)
        {
            // Where this place is and how it is turned {the scale, .., +40 the place}
            const uint32_t placeData = TlsElement(ctx, tls::kEffectLocations, place, kPlaceBytes), matrix = frame.Address(320), middle = matrix + 40;
            bool isFree = (Load16(part + 8) & kIsAlwaysFree) != 0;
            Call(ctx, base, particle_get_matrix, effectData, part, placeData, matrix);
            // It is moved to the middle between the walls that are near
            if ((Load16(part + 8) & kIsMoved) != 0)
            {
                ctx.f1.f64 = Real(part + 60);
                ctx.f2.f64 = Real(part + 64);
                Call(ctx, base, random_real_in_range, kWhyPart, 1u, effectData);
                const double distance = ctx.f1.f64;
                // The object itself doesn't count as a wall, nor what it sits on
                uint32_t object = Load32(effectData + 48);
                while (object != kNone)
                {
                    const uint32_t data = Data(ctx, object);
                    if ((Load32(data + 4) >> 26 & 1) == 0)
                        break;
                    object = Load32(data + 16);
                }
                ctx.f1.f64 = distance;
                Call(ctx, base, place_find_middle_between_walls, h3::native::Whole{uint64_t(0xD809) << 32 | 0}, middle, effectData, object, kNone,
                    middle, frame.Address(16));
                isFree = true;
            }
            // How strong it is: scaled with the effect's two scales, if the part says so
            double strength = (Load32(part + 88) & kIsScaled) != 0 ? Real(effectData + 76) : one;
            if ((Load32(part + 92) & kIsScaled) != 0)
                strength = Single(Real(effectData + 80) * strength);
            // In the first person view only beams are made. And some effects make no objects and no characters
            const uint32_t bone = Load16(placeData + 2);
            const bool isInFirstPerson = bone != 0xFFFF && (bone & 0x8000) != 0, makesNoThings = (Load32(effectData + 4) >> 10 & 1) != 0;
            if ((!isInFirstPerson || Kind() == kBeam) && !(makesNoThings && (Kind() == kObject || Kind() == kCharacter)))
            {
                ctx.f1.f64 = strength;
                Call(ctx, base, effect_part_make, effect, event, effectData + 21, part, place, isFree ? 1u : 0u, matrix);
            }
            // Damage and new things can end the effect itself. Then the list of its places can't be followed any further
            if ((Kind() == kDamage || Kind() == kObject || Kind() == kCharacter)
                && Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kEffectLocations), place) == 0)
                break;
            place = Call(ctx, base, effect_location_next, effectData, Load32(placeData + 8), uint32_t(Load8(part + 11)));
        }
        // A message that these were all places
        const auto TellEnd = [&](uint32_t message, uint32_t messageKind)
        {
            if ((Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 2) & 4) != 0)
                return;
            WriteMessageHead(ctx, message, messageKind, effect, event, Load8(part + 10));
            Store32(message + 20, 0);
            Call(ctx, base, effect_budget_take, message);
        };
        if (Kind() == kBeam)
            TellEnd(frame.Address(128), 11);
        else if (Kind() == kTrail)
            TellEnd(frame.Address(224), 5);
        else if (Kind() == kLightVolume)
            TellEnd(frame.Address(32), 8);
    }
    return effect;
})

// Puts the finished picture together: the scene, the glow, the depth of field, the exposure and the noise are mixed by one shader. Its
// settings go to the graphics chip as rows of four numbers (from +6032 of the device on); the highest bits of the number at +8 say which
// rows are new.
//   In:  r3 shader: which shader
//        r4 target: which picture it is drawn into
//        r5 scene: the picture of the scene
//        r7 hasCurve: (byte) 1: with a curve for bright places
//        r9 hasDepthOfField: (byte) 1: far or near things can be out of focus
//        f1 brightness: how bright it is
//        f2 nearest: the smallest distance that is drawn
//        f3 farthest: the largest one
//        r1 + 92 area: which part of the screen
//        r1 + 100 part: 0, or which part of the picture {left, right, top, bottom}
//        r1 + 108 view: which player's view
//   Out: r3 = 1, or 0 if the shader isn't there
// (name unconfirmed)
H3_REPLACE_INT(82186130, picture_finish_with_all_effects, {
    // The rows of numbers for the shader
    enum Row : uint32_t { kPointSizes = 1, kBrightness, kCurve, kNoise, kPart, kDepth, kBlur };
    enum Smoothing : uint32_t { kHardEdges = 1, kSmooth = 2 };
    constexpr uint32_t kUsualShader = 75, kStoredAsFloat = 0x1A220197;
    const uint32_t view = Load32(ctx.r1.u32 + 108), part = Load32(ctx.r1.u32 + 100), area = Load32(ctx.r1.u32 + 92);
    const double farthest = ctx.f3.f64, nearest = ctx.f2.f64, brightness = ctx.f1.f64;
    const uint32_t hasDepthOfField = ctx.r9.u32, hasCurve = ctx.r7.u32, scene = ctx.r5.u32, target = ctx.r4.u32, shader = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // How a texture is smoothed when it is drawn larger or smaller. The device is only told if that changes
    const auto Smooth = [&](uint32_t texture, uint32_t how)
    {
        const uint32_t setting = kSamplerSettings + texture * 4;
        if (Load32(setting) == how)
            return;
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(setting, how);
        Call(ctx, base, texture_set_filter_mode, device, texture, how, how);
    };
    // Hands a row of four numbers to the shader, and notes that it is new: one bit for each four rows
    const auto SetRow = [&](Row row, uint32_t from)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(device + 6016 + row * 16 + i * 4, Real(from + i * 4));
        Store64(device + 8, Load64(device + 8) | uint64_t(1) << (63 - row / 4));
    };
    const auto StoreRow = [](uint32_t to, double a, double b, double c, double d)
    {
        StoreFloat(to, a);
        StoreFloat(to + 4, b);
        StoreFloat(to + 8, c);
        StoreFloat(to + 12, d);
    };
    // How large one point of a picture is, with the whole picture as 1
    const double oneDouble = std::bit_cast<double>(Load64(kOneDouble));
    const auto StorePointSize = [&](uint32_t to, uint32_t picture, uint32_t number)
    {
        for (uint32_t i = 0; i < 2; ++i)
        {
            const uint32_t size = Load32(Call(ctx, base, drawing_table_find_entry, picture, number) + 68 + i * 4);
            Store64(frame.Address(0), uint64_t(int64_t(int32_t(size))));
            StoreFloat(to + i * 4, Single(oneDouble / double(int32_t(size))));
        }
    };

    // Where it is drawn, and the shader: one for all, or the one that was asked for
    Call(ctx, base, render_target_choose, 0u, target);
    const uint32_t ownShader = Load32(kPictureChoice) != 1 ? kUsualShader : shader;
    // The game's own small pictures, such as an all black one
    const uint32_t picturesTag = Load32(Load32(kGameGlobalsTag) + 1272), pictures = picturesTag != kNone ? TagData(picturesTag) : 0;
    // If the shader isn't loaded, there is nothing to draw
    if (!True(Call(ctx, base, device_choose_own_shader, ownShader, 7u, 0u, 0u)))
        return 0;
    Call(ctx, base, device_set_rectangle, area);
    const uint32_t smoothing = Load32(kSmoothPicture) == 0 ? kHardEdges : kSmooth;
    Smooth(0, smoothing);
    Smooth(1, smoothing);
    // The first texture is the glow, the second the streaks of light. Either can be left out: then it is all black
    const auto ChooseLight = [&](uint32_t texture, uint32_t surface)
    {
        if ((Load32(kPictureChoice) & (texture + 1)) == 0)
        {
            Call(ctx, base, device_choose_texture, texture, Call(ctx, base, bitmap_reference_get_image_texture, frame.Address(0), pictures, 5u));
            return;
        }
        Store8(kTargetsAreSplit, 0);
        Call(ctx, base, texture_choose_surface, texture, surface);
    };
    ChooseLight(0, 13);
    ChooseLight(1, 14);
    // The third: the scene
    Call(ctx, base, texture_choose_surface_or_plain, 2u, scene);
    Call(ctx, base, device_set_texture_clamp, 2u, 1u, 1u, 1u);
    Smooth(2, kSmooth);

    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t pointSizes = frame.Address(48), depthRow = frame.Address(64), blurRow = frame.Address(80);
    StorePointSize(pointSizes, kPicture26, 26);
    StoreFloat(pointSizes + 12, zero);
    StoreFloat(pointSizes + 8, zero);
    if (Load8(kDisplayHasNoise) != 0)
    {
        Call(ctx, base, texture_choose_surface, 5u, 58u);
        SetRow(kNoise, kPictureNoise);
    }
    // The depth of field: far or near things are out of focus. Is anything out of focus for this player at the moment, for example while zooming?
    if (True(hasDepthOfField)
        && True(Call(ctx, base, exposure_get_settings, TlsSlot(ctx, tls::kDepthOfField), view, depthRow + 8, depthRow + 12, blurRow,
            frame.Address(0))))
    {
        // The fourth texture: how far away each point is
        Call(ctx, base, texture_choose_surface, 3u, 3u);
        Call(ctx, base, device_set_texture_clamp, 3u, 1u, 1u, 1u);
        Smooth(3, kHardEdges);
        // The fifth: the scene again, but blurred
        Call(ctx, base, texture_choose_surface, 4u, 50u);
        Call(ctx, base, device_set_texture_clamp, 4u, 1u, 1u, 1u);
        Smooth(4, kSmooth);
        // How to get from the stored depth to the distance. That depends on how the depth is stored
        const bool isStoredAsFloat = Load32(Call(ctx, base, drawing_table_find_entry, kDepthPicture, 3u) + 96) == kStoredAsFloat;
        const double factor = Single(Single(farthest - nearest) / Single(nearest * farthest));
        StoreFloat(depthRow + 4, isStoredAsFloat ? factor : -factor);
        StoreFloat(depthRow, Single(one / (isStoredAsFloat ? farthest : nearest)));
        const double blurSize = Real(frame.Address(0));
        SetRow(kDepth, depthRow);
        // How strong things are blurred, at most wholly
        const double share = Single(blurSize / Single(std::sqrt(std::bit_cast<double>(Load64(kScaleSquared)))));
        StoreFloat(blurRow + 4, Single(std::sqrt(share < one ? share : one)));
        StoreFloat(blurRow + 12, zero);
        StoreFloat(blurRow + 8, zero);
        SetRow(kBlur, blurRow);
        // The points of the blurred picture
        StorePointSize(pointSizes + 8, kGlowPicture, 13);
    }
    SetRow(kPointSizes, pointSizes);
    const uint32_t brightnessRow = frame.Address(96), curveRow = frame.Address(16), partRow = frame.Address(32);
    StoreRow(brightnessRow, one, one, brightness, zero);
    SetRow(kBrightness, brightnessRow);
    // The curve for bright places: how far it goes, then its first, second and third power. Without it a straight line
    const double ratio = Single(Real(kCurveHeight) / Real(kCurveScale));
    if (True(hasCurve))
    {
        const double squared = Single(ratio * ratio);
        StoreRow(curveRow, Single(Real(kCurveHeight) / ratio), Single(ratio * Real(kCurveFirst)), Single(squared * zero),
            Single(Single(squared * ratio) * Real(kCurveThird)));
    }
    else
        StoreRow(curveRow, Real(kPlainRange), ratio, zero, zero);
    SetRow(kCurve, curveRow);
    // Which part of the picture is drawn: all of it, or only a rectangle {left, right, top, bottom}. {width and height as a factor, where it begins}
    StoreRow(partRow, one, one, zero, zero);
    if (part != 0)
    {
        const double left = Real(part), top = Real(part + 8);
        const double width = Single(one / Single(Real(part + 4) - left)), height = Single(one / Single(Real(part + 12) - top));
        StoreRow(partRow, width, height, -Single(left * width), -Single(top * height));
    }
    SetRow(kPart, partRow);

    // Draw it
    const uint32_t drawnInto = kDrawTargets + target * 80;
    const uint32_t height = Load32(Call(ctx, base, drawing_table_find_entry, drawnInto, target) + 72);
    Call(ctx, base, device_draw_whole_picture, Load32(Call(ctx, base, drawing_table_find_entry, drawnInto, target) + 68), height);
    // Take all textures away again, and the shaders. What was drawn last isn't known any more
    for (uint32_t texture = 0; texture < 5; ++texture)
    {
        Store32(frame.Address(0), kNone);
        Call(ctx, base, device_choose_texture, texture, frame.Address(0));
    }
    Copy(kLastMaterial, kNoArea, 16);
    Call(ctx, base, device_set_pixel_shader, Load32(kGraphicsDevice), 0u);
    Copy(kLastMaterial, kNoArea, 16);
    Call(ctx, base, device_set_vertex_shader, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, device_enable_scissor, Load32(kGraphicsDevice), 0u);
    return 1;
})

// Puts the things into a new round that a changed map has besides those of the level itself (84 bytes each, from +304 on). Whether a
// thing appears depends on the kind of game, and on whether the teams have changed sides.
//   In:  r3 map: the changed map {.., +250 how many things the level has, +252 how many there are with the added ones, .., +54092 the
//          kinds of things, 12 bytes each}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821D2E28, map_variant_place_new_objects, {
    enum Kind : uint32_t { kVehicle = 1, kWeapon = 2 };  // of an object
    constexpr uint32_t kThingBytes = 84, kKindBytes = 12, kIsUsed = 0x3FF, kWasMoved = 0x100, kMovedToo = 0x200;
    constexpr uint32_t kForFirstSides = 4, kForSecondSides = 8;
    const uint32_t map = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    if (!True(Call(ctx, base, map_variant_is_valid, map)))
        return 0;
    // A copy of one thing: {(2 bytes) bits, .., +12 its kind, +16 the place, +28 forward, +40 up, +52 .., +60 (2 bytes) in which kinds of games,
    // +62 (byte) bits for the two halves of a game}
    const uint32_t thing = frame.Address(32);
    // Which bit stands for the kind of game that is played? The numbers in the map are in another order
    const auto GameBit = [](uint32_t gameKind) -> uint32_t
    {
        switch (gameKind)
        {
        case 1: return 0;
        case 2: return 1;
        case 3: return 2;
        case 4: return 3;
        case 6: return 7;
        case 7: return 4;
        case 8: return 5;
        case 9: return 6;
        case 10: return 8;
        default: return 10;
        }
    };
    // Does it belong to this game? Asks for the half of a game with two sides, the kind of game, and for grenades whether the level begins anew
    const auto FitsToGame = [&](uint32_t tag)
    {
        bool fits = True(Call(ctx, base, match_is_symmetric)) && (Load8(thing + 62) & kForFirstSides) != 0;
        if (!fits)
            fits = True(Call(ctx, base, match_is_asymmetric)) && (Load8(thing + 62) & kForSecondSides) != 0;
        if ((ShiftBit(GameBit(Call(ctx, base, match_get_kind_of_game))) & Load16(thing + 60)) == 0)
            fits = false;
        if (Call(ctx, base, globals_get_grenade_type_from_equipment, tag) != kNone && (Call(ctx, base, rules_level_begins_anew) & 1) == 0)
            fits = false;
        return fits;
    };
    // Only the things behind those of the level are new
    for (uint32_t number = SignedShort(map + 250); int32_t(number) < Short(map + 252); ++number)
    {
        Call(ctx, base, memory_copy, thing, map + 304 + number * kThingBytes, kThingBytes);
        const uint32_t bits = Load16(thing);
        if ((bits & kIsUsed) == 0)
            continue;
        // It was moved: note in the match where it stands now
        uint32_t placeBits = 0;
        if ((bits & kWasMoved) != 0)
        {
            const uint32_t stored = TlsSlot(ctx, tls::kGameEngineGlobals) + 424 + number * kThingBytes;
            Store64(stored + 52, Load64(thing + 52));
            Copy(stored + 16, thing + 16, 12);
            placeBits = kWasMoved | (bits & kMovedToo);
        }
        // What it is. The map has a list of the kinds that it uses, and each thing has a number in that list
        const uint32_t kind = Load32(thing + 12);
        if (kind == kNone)
            continue;
        uint32_t tag = Load32(map + 54092 + kind * kKindBytes);
        // In the forge everything is there, in a game it depends on the rules. They can also replace weapons and vehicles
        if (!True(Call(ctx, base, forge_is_running)))
        {
            const bool fits = FitsToGame(tag);
            const uint32_t objectKind = SignedShort(TagData(tag));
            if (objectKind == kVehicle)
                tag = Call(ctx, base, map_replace_vehicle, tag);
            else if (objectKind == kWeapon)
                tag = Call(ctx, base, map_replace_weapon, tag);
            if (!fits)
                continue;
        }
        if (tag == kNone)
            continue;
        // Put it into the game. Arguments 9 to 11 are on the stack: nothing, the bits for the kinds of games, the bits for the place
        Store16(frame.Address(22), placeBits);
        Store32(frame.Address(4), kNone);
        Store32(frame.Address(12), Load32(thing + 60));
        Call(ctx, base, map_variant_place_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, tag, 1u, number, thing + 16, thing + 28, thing + 40,
            kNone);
    }
    return 0;
})

// Finds a scenery object of the film scene that runs, by its name. For the scripts of the levels.
//   In:  r3 objectName: the name
//   Out: r3 = the object, or none
// (name unconfirmed)
H3_REPLACE_INT(82240DC8, cinematic_object_get_scenery, {
    constexpr uint32_t kEntryBytes = 40, kScenery = 1 << 6 | 1 << 13;  // kinds of objects, one bit each: scenery, and what is only there for scenes
    const uint32_t objectName = ctx.r3.u32;
    // The scene has a list of its things: {the name, +32 the object, ..}
    const uint32_t scene = TlsSlot(ctx, tls::kCinematicNow), count = Load32(scene + 16);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t entry = scene + 20 + i * kEntryBytes, object = Load32(entry + 32);
        if (CompareTexts(objectName, entry) != 0 || object == kNone)
            continue;
        // The name fits: is it scenery, and not a character or something else?
        if ((ShiftBit(Signed8(Load8(Data(ctx, object) + 154))) & kScenery) != 0)
            return object;
    }
    return kNone;
})

// Sets four bits of a register of the graphics chip. What they are for isn't known; they stay 0 as long as the device has nothing at
// +12444.
//   In:  r3 device: the graphics device {.., +16 marks what is new, .., +10460 the register, .., +11864 the wish, .., +12444 what the
//          setting needs}
//        r4 wanted: the wish
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(8216CE88, device_set_setting_12_to_15, {
    const uint32_t device = ctx.r3.u32, wanted = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t needed = Load32(device + 12444);
    Store32(device + 11864, wanted);
    const uint32_t used = needed == 0 ? 0 : wanted;
    // Bits 12 to 15 of the register.
    Store32(device + 10460, (Load32(device + 10460) & 0xFFFF0FFF) | ((used << 12) & 0xF000));
    // Mark it as new.
    Store64(device + 16, (Load64(device + 16)) | uint64_t(1) << 37);
    return ctx.r3.u32;
})

// Draws a part of a picture as a rectangle on the screen. Both rectangles count from 0 to 1.
//   In:  r3 width and r4 height of the screen, in points
//        r5 to: where on the screen {left, right, top, bottom}
//        r6 from: which part of the picture {left, right, top, bottom}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218FDB8, picture_draw_part, {
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, to = ctx.r5.u32, from = ctx.r6.u32;
    constexpr uint32_t kTwo = 0x820242D8, kWhite = 0xFFFFFFFF;
    constexpr uint32_t kRectangle = 8, kCorners = 3, kCornerBytes = 20;  // three corners are enough for a rectangle
    constexpr uint32_t kDrawBothSides = 0, kUsualSides = 2;
    constexpr uint32_t kLeft = 0, kRight = 4, kTop = 8, kBottom = 12;  // in both rectangles
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // The screen goes from -1 to 1, and up is more. Half a point is added, so that the points of the picture and of the screen meet exactly
    const double one = Real(kOne), two = Real(kTwo);
    const double halfAcross = Single(std::bit_cast<double>(Load64(kMinusOneDouble)) / double(int32_t(width)));
    const double halfDown = Single(std::bit_cast<double>(Load64(kOneDouble)) / double(int32_t(height)));
    const uint32_t corners = frame.Address(16);
    const auto SetCorner = [&](uint32_t which, uint32_t side, uint32_t level) {
        const uint32_t corner = corners + which * kCornerBytes;
        StoreFloat(corner, Single(Single(Real(to + side) * two - one) + halfAcross));
        StoreFloat(corner + 4, Single(one - Single(Real(to + level) * two - halfDown)));
        StoreFloat(corner + 8, Real(from + side));
        StoreFloat(corner + 12, Real(from + level));
        Store32(corner + 16, kWhite);
    };
    SetCorner(0, kLeft, kTop);
    SetCorner(1, kRight, kTop);
    SetCorner(2, kLeft, kBottom);
    // Both sides, so that the order of the corners doesn't matter
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), kDrawBothSides);
    Call(ctx, base, device_change_block, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), kRectangle, kCorners, corners, kCornerBytes);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), kUsualSides);
})

// Sets the graphics chip up for one surface of water: shaders, four textures, the numbers for the shader and how it is mixed with the picture.
//   In:  r3 surface: which surface, 216 bytes each
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8220F778, water_choose_shaders_and_textures, {
    constexpr uint32_t kSurfaceBytes = 216, kSmooth = 2, kMovieRuns = 0x100, kMovieIsQuiet = 0x400, kOverThePicture = 3;
    const uint32_t surface = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The two shaders for water: one for its points, one for its corners
    Call(ctx, base, device_set_pixel_shader, Load32(kGraphicsDevice), Load32(kWaterPixelShader));
    Call(ctx, base, device_set_vertex_shader, Load32(kGraphicsDevice), Load32(kWaterVertexShader));
    // Four textures, each with its edges held and smoothed between its points
    constexpr uint32_t kTextures[] = {kWaterFirst, kWaterSecond, kWaterThird, kWaterFourth};
    for (uint32_t texture = 0; texture < 4; ++texture)
    {
        // The fourth can be missing: then an all black one takes its place
        if (texture == 3 && Load32(kWaterHasFourth + surface * 48) == 0 && (Load32(kMovieOptions) & kMovieRuns) == 0)
        {
            const uint32_t picturesTag = Load32(Load32(kGameGlobalsTag) + 1272), pictures = picturesTag != kNone ? TagData(picturesTag) : 0;
            const uint32_t black = frame.Address(0);
            Call(ctx, base, bitmap_reference_get_image_texture, black, pictures, 0u);
            Call(ctx, base, device_choose_texture, texture, black);
        }
        else
            Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), texture, kTextures[texture] + surface * kSurfaceBytes,
                0x80000000u >> texture);
        Call(ctx, base, device_set_texture_clamp, texture, 1u, 1u, 1u);
        // Only tell the chip when it is another setting than last time
        if (const uint32_t setting = kSamplerSettings + texture * 4; Load32(setting) != kSmooth)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(setting, kSmooth);
            Call(ctx, base, texture_set_filter_mode, device, texture, kSmooth, kSmooth);
        }
    }
    // The numbers for the shader depend on how large the picture is that is drawn into. While a video plays in the menu there is one more factor
    Call(ctx, base, render_target_get_scale, 0u);
    const double scale = ctx.f1.f64;
    const uint32_t movieBits = Load32(kMovieOptions);
    StoreFloat(kWaterScale, scale);
    if ((movieBits & kMovieRuns) != 0 && (movieBits & kMovieIsQuiet) == 0)
        StoreFloat(kWaterScale, Single(Real(kMovieLoudness) * scale));
    Call(ctx, base, device_set_pixel_constants, Load32(kGraphicsDevice), 3u, kWaterNumbers, 4u, h3::native::Whole{0xC000000000000000ull});
    // How new points are mixed with the picture
    if (Load32(kBlendWay) != kOverThePicture)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(kBlendWay, kOverThePicture);
        Call(ctx, base, device_set_mixing, device, kOverThePicture);
    }
    return 0;
})

// Names all effects and sounds that belong to a material: its own 17, and those that steps, tires and hits make on it. Each goes to a
// function of the collector.
//   In:  r3 collector: the collector {its functions: .., the sixth takes a tag}
//        r5 materialNumber: (2 bytes) which material
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8221F580, material_collect_effects, {
    const uint32_t collector = ctx.r3.u32, materialNumber = ctx.r5.u32;
    constexpr uint32_t kTake = 20;                                        // a function of the collector
    // an entry of the game's materials, with 17 tags from +76 on, 16 bytes each
    constexpr uint32_t kMaterialSize = 368, kOwnTags = 17, kActions = 23;
    constexpr uint32_t kFoot = 0x666F6F74;                                // "foot": tags with effects for materials
    GuestFrame frame(ctx, base, 80);
    const uint32_t number = Signed16(materialNumber), globals = Load32(kGameGlobalsTag);
    if (int16_t(materialNumber) == -1)
        return collector;
    uint32_t material = 0;
    if (int16_t(materialNumber) >= 0 && int32_t(number) < int32_t(Load32(globals + 380)))
        material = Load32(globals + 384) + number * kMaterialSize;
    // Its own effects and sounds
    for (uint32_t i = 0; i < kOwnTags; ++i)
        if (const uint32_t tag = Load32(material + 76 + i * 16); tag != kNone)
            CallMethod(ctx, base, collector, kTake, tag, materialNumber);
    // Then those in all tags of the kind "foot". Each has a list of what can happen (steps, tires, hits ..), 36 bytes each, and each of these a list
    // of
    // materials {.., +12 the effect, .., +28 the sound}
    const uint32_t walk = frame.Address(0);
    Store32(walk + 12, 0);
    Store32(walk + 16, kFoot);
    uint32_t tag = Call(ctx, base, tag_iterator_next, walk);
    if (tag == kNone)
        return tag;
    for (; tag != kNone; tag = Call(ctx, base, tag_iterator_next, walk))
        for (uint32_t action = 0; action < kActions; ++action)
        {
            const uint32_t type = Call(ctx, base, material_effects_find_type, tag, 1u, action);
            if (type == kNone)
                continue;
            const uint32_t entry = Call(ctx, base, material_effects_type_find_material, Load32(TagData(tag) + 4) + type * 36, 1u, materialNumber);
            if (entry != 0)
            {
                CallMethod(ctx, base, collector, kTake, Load32(entry + 12));
                CallMethod(ctx, base, collector, kTake, Load32(entry + 28));
            }
        }
    return ctx.r3.u32;
})

// Makes two directions along the surface of a contact that are at right angles to each other. The first follows the object, as far as
// that is possible.
//   In:  r3 contact: the contact {.., +112 the surface's direction}
//        r4 object: the object {.., +96 forward, +108 up}
//        r5 to: gets both directions, and at +24 the surface's
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82249588, contact_make_directions, {
    constexpr uint32_t kForward = 96, kUp = 108;
    const uint32_t to = ctx.r5.u32, object = ctx.r4.u32, contact = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object), first = to, second = to + 12, normalAt = to + 24;
    // The third direction is known: straight out of the surface
    Copy(normalAt, contact + 112, 12);
    const Vector normal = ReadVector(normalAt), forward = ReadVector(data + kForward);
    // Forward, or up if forward points nearly straight into the surface
    const double along = Single(forward.x * normal.x + Single(forward.z * normal.z + Single(forward.y * normal.y)));
    Copy(first, data + (std::fabs(along) < Real(kNearlyStraight) ? kForward : kUp), 12);
    // The first direction: the chosen one, laid flat on the surface. For that, take away its share that points out of the surface
    const Vector chosen = ReadVector(first);
    const double share = Single(normal.x * chosen.x + Single(normal.y * chosen.y + Single(normal.z * chosen.z)));
    WriteVector(first, { Single(chosen.x - Single(normal.x * share)), Single(chosen.y - Single(normal.y * share)),
        Single(chosen.z - Single(normal.z * share)) });
    Call(ctx, base, vector3d_normalize, first);
    // The second: at right angles to both
    WriteVector(second, Cross(ReadVector(normalAt), ReadVector(first)));
    Call(ctx, base, vector3d_normalize, second);
    return second;
})
