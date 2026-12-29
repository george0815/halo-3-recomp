// Script functions with which level scripts give orders to AI characters, switch parts of the game on and off, and make characters talk or
// move; and the light that falls on objects from the light probes of a level or a cutscene.
//
// A script function gets r3 which function it is, r4 the script thread that calls it, and r5 1 when it is called for the first time. Its
// values have to be worked out first, which can take several calls: until then it does nothing and gives 0. At the end it hands its
// answer to the thread.
//
// H3Native/README.md explains how to read these functions. Script functions have the names from the game's own list; the others are
// guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(821626B0, floats_add9);
H3_GAME_FUNCTION(8216B908, real_from_half);
H3_GAME_FUNCTION(823008E8, sh_eval_round_light);
H3_GAME_FUNCTION(82300D90, matrix_get_aim_vectors);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(8244D778, scripted_exposure_set);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FBE40, actor_end_command_script);  // vs_release
H3_GAME_FUNCTION(82512CE0, command_script_play_animation);
H3_GAME_FUNCTION(82567A88, actor_say_prepared_line);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kThreadSize = 1316, kOrdersSize = 392;
    // In a script thread's +8: it sleeps until the AI characters in +32 have finished what they were told
    constexpr uint32_t kWaitForOrders = uint32_t(-3);

    // Hands the script function's answer to the thread that called it. Gives what that leaves in r3
    uint32_t Answer(PPCContext& ctx, uint8_t* base, uint32_t thread, uint32_t value = 0)
    {
        return Call(ctx, base, hs_thread_return, thread, value);
    }

    // What AI characters were ordered to do by a script ("command script")
    uint32_t Orders(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kCommandScripts, handle, kOrdersSize); }

    // The orders that the calling thread itself gives to its own AI character. kNone if there is no such character, or if it has other
    // orders
    uint32_t OwnOrders(PPCContext& ctx, uint8_t* base, uint32_t thread)
    {
        const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize) + 32));
        return actor == kNone ? kNone : Call(ctx, base, actor_find_command_script, actor, thread, 0u);
    }

    // Does something for each AI character that a script means: it can name one character, a squad, or a whole group.
    //   walk: room for the walk through them {+0 the character's handle now, ..}
    //   function(the character's handle, its data)
    template <typename Function>
    void ForEachActor(PPCContext& ctx, uint8_t* base, uint32_t reference, uint32_t walk, Function function)
    {
        Call(ctx, base, ai_reference_search_begin, reference, walk);
        while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, walk))
            function(Load32(walk), actor);
    }
}

// Works out the light at a place from the light probes of the level: points for which the light was calculated when the level was made.
// Mixes the nearest ones, up to six; the nearer, the stronger.
//   In:  r3 the place; r4 where to put the light {+0 the place, +12, +156 and +300 nine numbers each that say how much light comes from
//        where (one list for each color), +444 color, +456 a direction, +468 the main direction of the light, +480 its color, +492 10, +496
//        1: it is valid}
//   Out: r3 = 0, or 1 if there is no probe near
// (name unconfirmed)
H3_REPLACE_INT(822B8600, light_probes_sample, {
    constexpr uint32_t kMaxDistance = 0x82035AD0, kLeastDistance = 0x820334A8;  // 60; 0.01
    constexpr uint32_t kNoDistance = 0x82058940;                       // -100: nearer than any probe can be
    constexpr uint32_t kDefaultDirection = 0x8203AAE4, kTen = 0x82022850;
    constexpr uint32_t kMaxFound = 6, kProbeSize = 92, kLightSize = 504;
    const uint32_t place = ctx.r3.u32, light = ctx.r4.u32, scenario = Load32(kScenario);
    const uint32_t lightingTag = Load32(scenario + 1788);
    if (lightingTag == kNone)
        return 1;
    // Each probe knows by its bits (+16) in which parts of the level it counts
    const uint32_t loaded = Load32(Load32(scenario + 88) + Load32(kZoneSet) * 36 + 12);
    const uint32_t probes = TagData(lightingTag) + 40;  // {how many, +4 where}
    const int32_t count = int32_t(Load32(probes));
    ppc::FlushModeOff flushModeOff(ctx);

    // Find the nearest ones
    double distances[kMaxFound] = {};
    uint32_t indices[kMaxFound] = {};
    uint32_t found = 0, farthest = 0;  // how many we have, and which of them is the farthest
    double farthestDistance = Real(kNoDistance);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t probe = Load32(probes + 4) + uint32_t(i) * kProbeSize;
        if ((Load16(probe + 16) & loaded) == 0)
            continue;
        const double x = Single(Real(place) - Real(probe)), z = Single(Real(place + 8) - Real(probe + 8));
        const double y = Single(Real(place + 4) - Real(probe + 4));
        const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        if (!(distance < Real(kMaxDistance)))
            continue;
        if (found < kMaxFound)
        {
            // There is still room
            distances[found] = distance;
            indices[found] = uint32_t(i);
            if (distance > farthestDistance)
            {
                farthestDistance = distance;
                farthest = found;
            }
            ++found;
        }
        else if (distance < farthestDistance)
        {
            // It takes the place of the farthest one. Look which one is the farthest now
            distances[farthest] = distance;
            indices[farthest] = uint32_t(i);
            farthestDistance = Real(kNoDistance);
            for (uint32_t k = 0; k < kMaxFound; ++k)
                if (distances[k] > farthestDistance)
                {
                    farthestDistance = distances[k];
                    farthest = k;
                }
        }
    }
    if (found == 0)
        return 1;

    // How much each one counts: 1 / distance^3. Together they make 1
    double weights[kMaxFound] = {};
    double total = Real(kZero);
    for (uint32_t i = 0; i < found; ++i)
    {
        const double least = Real(kLeastDistance), distance = distances[i] > least ? distances[i] : least;
        weights[i] = Single(Real(kOne) / Single(Single(distance * distance) * distance));
        total = Single(weights[i] + total);
    }
    const double share = Single(Real(kOne) / total);
    for (uint32_t i = 0; i < found; ++i)
        weights[i] = Single(weights[i] * share);

    // Begin with no light at all
    Call(ctx, base, memory_fill, light, 0u, kLightSize);
    const double zero = Real(kZero);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(light + 444 + i, zero);
    Copy(light + 456, kDefaultDirection, 12);
    Store8(light + 496, 1);
    StoreFloat(light + 492, Real(kTen));
    Copy(light, place, 12);

    // Add the probes. Their numbers are stored in half the size (16 bits), so each has to be converted
    for (uint32_t i = 0; i < found; ++i)
    {
        const uint32_t probe = Load32(probes + 4) + indices[i] * kProbeSize;
        const auto Add = [&](uint32_t to, uint32_t from) {
            Call(ctx, base, real_from_half, uint32_t(Load16(from)));
            StoreFloat(to, Single(ctx.f1.f64 * weights[i] + Real(to)));
        };
        for (uint32_t k = 0; k < 3; ++k)
            Add(light + 468 + k * 4, probe + 20 + k * 2);
        for (uint32_t k = 0; k < 3; ++k)
            Add(light + 480 + k * 4, probe + 28 + k * 2);
        for (uint32_t k = 0; k < 9; ++k)
            for (uint32_t color = 0; color < 3; ++color)
                Add(light + 12 + color * 144 + k * 4, probe + 36 + color * 18 + k * 2);
    }

    // The mixed direction must have a length of 1 again
    const uint32_t direction = light + 468;
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    const double length = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    if (!(std::fabs(length) < Real(kAlmostNothing)))
    {
        const double scale = Single(Real(kOne) / length);
        StoreFloat(direction, Single(x * scale));
        StoreFloat(direction + 4, Single(y * scale));
        StoreFloat(direction + 8, Single(z * scale));
    }
    return 0;
})

// Works out the light at a place from a list of light probes that moves along with a cutscene. The nearer a probe, the stronger it counts.
//   In:  r3 the probes {.., +436 how many, +440 where: 336 bytes for each {place, +12 its 81 numbers}}, or 0; r4 the place; r6 where to put
//        the light {.., +12 81 numbers: 27 for each color, which say how much light comes from where}
//   Out: r3 = 1, or 0 if there are no probes
// (name unconfirmed)
H3_REPLACE_INT(822B8BA8, light_probe_list_sample, {
    constexpr uint32_t kLeastExponent = 0x820587E0, kFalloff = 0x820009A0;  // -5 (a double); -5
    constexpr uint32_t kProbeSize = 336, kNumbers = 81;
    const uint32_t probes = ctx.r3.u32, place = ctx.r4.u32, light = ctx.r6.u32;
    if (probes == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // e^x, for how much a probe counts
    const auto Exp = [&](double exponent) {
        ctx.f1.f64 = exponent;
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    // A probe that counts less than this (about 0.1) isn't used
    const double leastWeight = Exp(ppc::LoadDouble(kLeastExponent));
    const uint32_t numbers = light + 12;
    Call(ctx, base, memory_fill, numbers, 0u, kNumbers * 4);
    if (int32_t(Load32(probes + 436)) <= 0)
        return 0;

    double total = Real(kZero);
    for (int32_t i = 0; i < int32_t(Load32(probes + 436)); ++i)
    {
        const uint32_t probe = Load32(probes + 440) + uint32_t(i) * kProbeSize;
        const double x = Single(Real(place) - Real(probe)), y = Single(Real(place + 4) - Real(probe + 4));
        const double z = Single(Real(place + 8) - Real(probe + 8));
        const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        const double weight = Exp(Single(distance * Real(kFalloff)));
        if (!(weight > leastWeight))
            continue;
        for (uint32_t k = 0; k < kNumbers * 4; k += 4)
            StoreFloat(numbers + k, Single(Real(probe + 12 + k) * weight + Real(numbers + k)));
        total = Single(weight + total);
    }
    // All weights together must make 1
    const double share = Single(Real(kOne) / total);
    for (uint32_t k = 0; k < kNumbers * 4; k += 4)
        StoreFloat(numbers + k, Single(Real(numbers + k) * share));
    return 1;
})

// Adds the lamps of a cutscene's lighting to the light that a character in it gets.
//   In:  r3 the light {.., +540 how bright the light of the level is, +544, +580 and +616 nine numbers for each color that say how much
//        light comes from where, +652 the lighting's tag, +656 its place and directions}; r4 the lighting's tag {how many lamps, +4 where,
//        .., +24 how bright the light of the level stays}; r5 a matrix: the place and the directions of the cutscene
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B9030, cinematic_lighting_rebuild_all, {
    constexpr uint32_t kTwo = 0x82001258, kMost = 0x82001040, kPi = 0x82024F00;  // 2 as a double; 1024; 3.14159
    constexpr uint32_t kMatrixSize = 52, kLampSize = 32, kNumbers = 3;           // 3 * 3 numbers for each color
    const uint32_t light = ctx.r3.u32, tag = ctx.r4.u32, matrix = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t lighting = TagData(tag);
    Store32(light + 652, tag);
    uint32_t result = Call(ctx, base, memory_copy, light + 656, matrix, kMatrixSize);
    StoreFloat(light + 540, Single(Real(lighting + 24) * Real(light + 540)));

    const uint32_t direction = frame.Address(16), up = frame.Address(32);
    const uint32_t red = frame.Address(48), green = frame.Address(96), blue = frame.Address(144);
    for (int32_t i = 0; i < int32_t(Load32(lighting)); ++i)
    {
        // A lamp {.., +4 its two angles, +12 how bright, +16 its color, +28 how wide}
        const uint32_t lamp = Load32(lighting + 4) + uint32_t(i) * kLampSize;
        // We need to know where the light comes from, not where it goes
        Call(ctx, base, matrix_get_aim_vectors, lamp + 4, matrix, direction, up);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(direction + k, -Real(direction + k));
        // The brightness is given in steps, as on a camera: each one doubles it. 0 means no light, hence the - 1
        ctx.f1.f64 = ppc::LoadDouble(kTwo);
        ctx.f2.f64 = Real(lamp + 12);
        Call(ctx, base, game_pow);
        double bright = Single(Single(ctx.f1.f64) - Real(kOne));
        bright = !(bright > Real(kZero)) ? Real(kZero) : bright < Real(kMost) ? bright : Real(kMost);

        // Turn the lamp into the same kind of numbers as the light, and add them
        ctx.f1.f64 = Single(Real(lamp + 28) * Real(kPi));
        ctx.f2.f64 = Single(Real(lamp + 16) * bright);
        ctx.f3.f64 = Single(Real(lamp + 20) * bright);
        ctx.f4.f64 = Single(Real(lamp + 24) * bright);
        Store32(frame.Address(4), blue);  // the tenth value, which has no register
        // (The four fractions take the places of r5 to r8)
        Call(ctx, base, sh_eval_round_light, kNumbers, direction, 0u, 0u, 0u, 0u, red, green);
        Call(ctx, base, floats_add9, light + 544, kNumbers, light + 544, red);
        Call(ctx, base, floats_add9, light + 580, kNumbers, light + 580, green);
        result = Call(ctx, base, floats_add9, light + 616, kNumbers, light + 616, blue);
    }
    return result;
})

// Ends the lighting of a cutscene: removes its lamps, gives the objects the light of the level back, and the picture its usual brightness.
//   In:  TLS 704 {how many lamps, +8 for each: its handle and 4 more bytes, .., +132 how many objects, +136 for each 708 bytes {its handle,
//        ..}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B94C0, cinematic_lights_destroy, {
    constexpr uint32_t kHasOwnLight = 0x01000000;
    const uint32_t cutscene = TlsSlot(ctx, tls::kCinematicLights);
    for (int32_t i = 0; i < int32_t(Load32(cutscene)); ++i)
    {
        const uint32_t handleAt = cutscene + 8 + uint32_t(i) * 8, handle = Load32(handleAt);
        if (handle == kNone)
            continue;
        // Is it still there? The upper half of a handle must be the same as in the table
        const uint32_t lights = TlsSlot(ctx, tls::kLights), index = handle & 0xFFFF;
        if (int32_t(index) < int32_t(Load32(lights + 56)))
        {
            const int32_t salt = Short(Load32(lights + 68) + Load32(lights + 36) * index);
            if (salt != 0 && salt == int32_t(handle) >> 16)
                Call(ctx, base, light_delete, handle, 1u);
        }
        Store32(handleAt, kNone);
    }
    Store32(cutscene, 0);

    // The objects that had light of their own for the cutscene get the usual light again
    for (int32_t i = 0; i < int32_t(Load32(cutscene + 132)); ++i)
    {
        const uint32_t handleAt = cutscene + 136 + uint32_t(i) * 708;
        if (Load32(handleAt) == kNone)
            continue;
        if (const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, Load32(handleAt), kNone); object != 0)
            Store32(object + 4, Load32(object + 4) & ~kHasOwnLight);
        Store32(handleAt, kNone);
    }
    Store32(cutscene + 132, 0);
    ctx.f1.f64 = Real(kZero);  // at once
    return Call(ctx, base, scripted_exposure_set);
})

// Script function: sets how wide the picture of the texture camera is, compared to its height. (That camera films something in the level,
// and its picture is shown on a screen there.)
//   In:  values {the ratio}
H3_REPLACE_INT(822C0708, hs_texture_camera_set_aspect_ratio, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 92, Real(values));
    return Answer(ctx, base, thread);
})

// Script function: should the texture camera also see lights that move or change?
//   In:  values {yes or no}
H3_REPLACE_INT(822C09C8, hs_texture_camera_enable_dynamic_lights, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 2, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: may AI characters throw grenades?
//   In:  values {yes or no}
H3_REPLACE_INT(822C46A0, hs_ai_grenades, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 960, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: makes AI characters hold their weapon up, or lets them lower it again.
//   In:  values {which characters, +4 yes or no}
H3_REPLACE_INT(822C5558, hs_ai_set_weapon_up, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    const uint32_t who = Load32(values), isUp = Load8(values + 4);
    if (who != kNone)
        ForEachActor(ctx, base, who, frame.Address(0), [&](uint32_t, uint32_t actor) { Store8(actor + 829, isUp); });
    return Answer(ctx, base, thread);
})

// Script function: stops the clock that counts for the score of the campaign, or lets it go on.
//   In:  values {1: stop it}
H3_REPLACE_INT(822C8540, hs_campaign_metagame_time_pause, {
    constexpr uint32_t kIsPaused = 1;
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    const uint32_t bitsAt = TlsSlot(ctx, tls::kCampaignScore) + 9260, bits = Load32(bitsAt);
    Store32(bitsAt, Load8(values) != 0 ? bits | kIsPaused : bits & ~kIsPaused);
    return Answer(ctx, base, thread);
})

// Script function: ends the orders that this script gave to AI characters. From then on they decide for themselves again.
//   In:  values {which characters}
H3_REPLACE_INT(822C9B98, hs_vs_release, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    ForEachActor(ctx, base, Load32(values), frame.Address(0), [&](uint32_t handle, uint32_t) {
        // Only if the orders are really from this script
        const uint32_t orders = Call(ctx, base, actor_find_command_script, handle, thread, 0u);
        if (orders == kNone)
            return;
        Store8(Orders(ctx, orders) + 22, 0);
        Call(ctx, base, actor_end_command_script, handle, orders);
    });
    return Answer(ctx, base, thread);
})

// Script function: lets the AI character that runs this script jump to a point, and waits until it is there.
//   In:  values {how fast forward, +4 how fast upward}
H3_REPLACE_INT(822CCB98, hs_cs_jump_to_point, {
    constexpr uint32_t kJump = 11;  // the kind of order
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    if (const uint32_t orders = OwnOrders(ctx, base, thread); orders != kNone)
    {
        const double forward = Real(values), upward = Real(values + 4);
        const uint32_t order = Call(ctx, base, command_script_order_begin, orders, kJump, 1u);
        StoreFloat(order + 4, forward);
        StoreFloat(order + 8, upward);
        Store32(TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize) + 8, kWaitForOrders);
    }
    return Answer(ctx, base, thread);
})

// Script function: lets AI characters play an animation from a certain file.
//   In:  values {which characters, +4 1: the script waits until they are done, +8 the file, +12 the animation's name, +16 1: change to it
//        softly}
H3_REPLACE_INT(822CDB78, hs_vs_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    const uint32_t who = Load32(values), waits = Load8(values + 4), scriptThread = TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize);
    bool hasOne = false;
    ForEachActor(ctx, base, who, frame.Address(16), [&](uint32_t handle, uint32_t) {
        const uint32_t orders = Call(ctx, base, actor_find_command_script, handle, thread, 1u);
        if (orders == kNone)
            return;
        hasOne = true;
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        Call(ctx, base, command_script_play_animation, handle, orders, waits, 0u, Load32(values + 8), Load32(values + 12),
            uint32_t(Load8(values + 16)), kNone);
    });
    // The script goes on when all of them are done
    if (hasOne && waits != 0)
    {
        Store32(scriptThread + 32, who);
        Store32(scriptThread + 8, kWaitForOrders);
    }
    return Answer(ctx, base, thread);
})

// Script function: lets AI characters say a line of the level's dialogue.
//   In:  values {which characters, +4 1: the script waits until they are done, +8 the line's name}
H3_REPLACE_INT(822CE658, hs_vs_play_line, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    const uint32_t who = Load32(values), waits = Load8(values + 4), scriptThread = TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize);
    bool hasOne = false;
    // Only characters that follow orders of this script
    ForEachActor(ctx, base, who, frame.Address(0), [&](uint32_t handle, uint32_t) {
        const uint32_t orders = Call(ctx, base, actor_find_command_script, handle, thread, 1u);
        if (orders == kNone)
            return;
        hasOne = true;
        if (handle != kNone)
            Call(ctx, base, actor_say_prepared_line, handle, orders, waits, Load32(values + 8), 0u);
    });
    // The script goes on when all of them are done
    if (hasOne && waits != 0)
    {
        Store32(scriptThread + 32, who);
        Store32(scriptThread + 8, kWaitForOrders);
    }
    return Answer(ctx, base, thread);
})

// Script function: makes the AI character that runs this script behave as if it were calm, alert or fighting.
//   In:  values {0 to 3}
H3_REPLACE_INT(822CF428, hs_cs_force_combat_status, {
    constexpr int32_t kLastStatus = 3;
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    if (const uint32_t orders = OwnOrders(ctx, base, thread); orders != kNone)
        // Other numbers are left alone
        if (const int32_t status = Short(values); status >= 0 && status <= kLastStatus)
            Store16(Orders(ctx, orders) + 338, uint32_t(status));
    return Answer(ctx, base, thread);
})

// Script function: may the AI character that runs this script choose targets by itself? If so, it may also look around.
//   In:  values {yes or no}
H3_REPLACE_INT(822CF5E8, hs_cs_enable_targeting, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    if (const uint32_t handle = OwnOrders(ctx, base, thread); handle != kNone)
    {
        // It is noted in the orders that the character follows. Looking around stays allowed even if choosing targets is forbidden again
        const uint32_t orders = Orders(ctx, handle), mayTarget = Load8(values);
        Store8(orders + 331, mayTarget);
        if (mayTarget != 0)
            Store8(orders + 332, mayTarget);
    }
    return Answer(ctx, base, thread);
})

// Script function: may the AI character that runs this script look around by itself?
//   In:  values {yes or no}
H3_REPLACE_INT(822CF798, hs_cs_enable_looking, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    if (const uint32_t orders = OwnOrders(ctx, base, thread); orders != kNone)
        Store8(Orders(ctx, orders) + 332, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: if the AI character that runs this script doesn't find a way to where it should go, may the game help it to get there
// anyway?
//   In:  values {yes or no}
H3_REPLACE_INT(822D1AA0, hs_cs_enable_pathfinding_failsafe, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    if (const uint32_t orders = OwnOrders(ctx, base, thread); orders != kNone)
        Store8(Orders(ctx, orders) + 330, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: in which way AI characters move while they follow this script's orders.
//   In:  values {which characters, +4 the way: 0 to 8, all others: as they like}
H3_REPLACE_INT(822D2148, hs_vs_movement_mode, {
    constexpr int32_t kWayCount = 9;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    ForEachActor(ctx, base, Load32(values), frame.Address(0), [&](uint32_t handle, uint32_t) {
        const uint32_t orders = Call(ctx, base, actor_find_command_script, handle, thread, 1u);
        // It doesn't follow orders of this script
        if (orders == kNone)
            return;
        // The number of the way becomes the name of its animations
        const int32_t way = Short(values + 4);
        Store32(Orders(ctx, orders) + 348, way >= 0 && way < kWayCount ? Load32(kMovementModeNames + uint32_t(way) * 4) : kNone);
    });
    return Answer(ctx, base, thread);
})

// Script function: do the players' controllers work?
//   In:  values {yes or no}
H3_REPLACE_INT(822D4320, hs_player_enable_input, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    // The game keeps the opposite: is it switched off?
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 4, Load8(values) == 0 ? 1 : 0);
    return Answer(ctx, base, thread);
})

// Script function: keeps the players from walking; they can still look around.
//   In:  values {1: they can't walk}
H3_REPLACE_INT(822D43A0, hs_player_disable_movement, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 5, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: moves the black bars of a cutscene into the picture, or out of it.
//   In:  values {yes or no}
H3_REPLACE_INT(822D55D0, hs_cinematic_show_letterbox, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kCinematics) + 4, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: shows the black bars of a cutscene at once, or removes them at once.
//   In:  values {yes or no}
H3_REPLACE_INT(822D5648, hs_cinematic_show_letterbox_immediate, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    // {+0 how far they are in the picture, from 0 to 1, +4 whether they should be there}
    const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics), isShown = Load8(values);
    Store8(cutscene + 4, isShown);
    StoreFloat(cutscene, Real(isShown != 0 ? kOne : kZero));
    return Answer(ctx, base, thread);
})

// Script function: may the game show hints for beginners?
//   In:  values {yes or no}
H3_REPLACE_INT(822D8D38, hs_hud_enable_training, {
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kPlayerTraining) + 2133, Load8(values));
    return Answer(ctx, base, thread);
})

// Script function: shows the level's objectives up to a certain one to the players.
//   In:  values {the last one, from 0 to 9}
H3_REPLACE_INT(822D9EF0, hs_objectives_show_up_to, {
    constexpr uint32_t kHidden = 0, kShown = 2, kLastObjective = 9;
    const uint32_t thread = ctx.r4.u32, values = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (values == 0)
        return 0;
    const uint32_t last = Load32(values);
    // Those that are done already stay that way
    if (last <= kLastObjective)
        for (uint32_t i = 0; i <= last; ++i)
            if (const uint32_t objective = TlsSlot(ctx, tls::kCampaignObjectives) + i; Load8(objective) == kHidden)
                Store8(objective, kShown);
    return Answer(ctx, base, thread);
})
