// What moves on in every tick: lights, antennas, cameras and the points of the campaign. And how an AI character chooses the place where it
// wants to stand: what it looks at before, and the choice itself.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BB38, place_get_cluster);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7868, target_kind_is_allowed);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CC5B0, creature_find_way_and_tell);
H3_GAME_FUNCTION(820CCBF8, group_find_used_hints);
H3_GAME_FUNCTION(820CD3D8, actor_get_path_settings);
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F7998, effect_detach);
H3_GAME_FUNCTION(8210DC58, reference_record_release_list);
H3_GAME_FUNCTION(8210DCC8, light_connect_to_map);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8211BA70, actor_target_offset_get);
H3_GAME_FUNCTION(8211D200, actor_get_combat_ranges);
H3_GAME_FUNCTION(8211D450, path_measure);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211ED38, destination_is_same);
H3_GAME_FUNCTION(82126F80, sounds_update);
H3_GAME_FUNCTION(8212A188, script_interpolators_step);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82218CE8, campaign_metagame_get_multiplier);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(822195D8, campaign_metagame_get_player);
H3_GAME_FUNCTION(82248478, impact_delete);
H3_GAME_FUNCTION(822870A0, keyed_table_find);
H3_GAME_FUNCTION(82333E30, light_update);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(82367740, antenna_update);
H3_GAME_FUNCTION(823D9388, connection_note_results);
H3_GAME_FUNCTION(823DC780, connection_begin_measuring);
H3_GAME_FUNCTION(8244D7D8, widget_blend_step);
H3_GAME_FUNCTION(824FB688, object_recent_entry_position);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515560, actor_wish_go_to_goal);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(8255A690, actor_find_moving_cover);
H3_GAME_FUNCTION(82560940, place_find_view);
H3_GAME_FUNCTION(82561630, ai_event_tell_all);
H3_GAME_FUNCTION(825616C0, ai_event_is_allowed);
H3_GAME_FUNCTION(82561800, firing_position_evaluate);
H3_GAME_FUNCTION(82561B00, firing_position_measure_distance);
H3_GAME_FUNCTION(825622D8, actor_recent_values_reset);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    using h3::native::CallIndirect;

    // The handle of the next element in use of one of the game's tables, or kNone.
    //   table {.., +36 bytes of an element, .., +68 the elements, which begin with the upper half of their handle}
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        if (index == kNone)
            return kNone;
        return uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * index)) << 16 | index;
    }

    // The console's instructions for four numbers at once treat tiny numbers as 0, others don't. This turns that on as long as it exists
    class TinyNumbersAreZero
    {
    public:
        explicit TinyNumbersAreZero(PPCContext& ctx) : m_ctx(ctx) { ctx.fpscr.enableFlushMode(); }
        ~TinyNumbersAreZero() { m_ctx.fpscr.disableFlushMode(); }
        TinyNumbersAreZero(const TinyNumbersAreZero&) = delete;
        TinyNumbersAreZero& operator=(const TinyNumbersAreZero&) = delete;

    private:
        PPCContext& m_ctx;
    };

    // Sine and cosine of an angle, as long sums of its powers: x - x^3 / 6 + x^5 / 120 - .. and 1 - x^2 / 2 + x^4 / 24 - ..
    //   Each table has the numbers before the powers in three groups of four
    [[gnu::noinline]] void SineAndCosine(float angle, float& sine, float& cosine)
    {
        constexpr uint32_t kTurn = 0x82001744, kTurnsPerAngle = 0x8200174C;  // 2 pi and 1 / (2 pi)
        constexpr uint32_t kSine[] = {0x82000F10, 0x82000F30, 0x82000E40}, kCosine[] = {0x82000F20, 0x82000ED0, 0x82000E80};
        // Whole turns don't matter; without them the angle is between -pi and pi
        const float turns = std::nearbyintf(angle * objects::LoadFloat(kTurnsPerAngle));
        const float x = -(objects::LoadFloat(kTurn) * turns - angle);
        // All powers, each from two smaller ones
        float power[24] = {1.0f, x};
        for (int i = 2; i < 24; ++i)
            power[i] = power[i - i / 2] * power[i / 2];
        sine = x;
        cosine = 1.0f;
        for (uint32_t i = 1; i < 12; ++i)
        {
            sine = objects::LoadFloat(kSine[i / 4] + 4 * (i % 4)) * power[2 * i + 1] + sine;
            cosine = objects::LoadFloat(kCosine[i / 4] + 4 * (i % 4)) * power[2 * i] + cosine;
        }
    }

    // How fast a point of a turning thing moves: the turning "times" the way from the middle to the point (the cross product), plus how
    // the whole thing moves
    [[gnu::noinline]] void SpeedOfPoint(uint32_t point, uint32_t middle, uint32_t speed, uint32_t turning, float (&out)[3])
    {
        float way[3], turn[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            way[i] = objects::LoadFloat(point + 4 * i) - objects::LoadFloat(middle + 4 * i);
            turn[i] = objects::LoadFloat(turning + 4 * i);
        }
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t next = (i + 1) % 3, last = (i + 2) % 3;
            const float across = turn[next] * way[last] - turn[last] * way[next];
            out[i] = across + objects::LoadFloat(speed + 4 * i);
        }
    }

    // The matrix of three turns {forward, left, up}, 3 numbers each, with the fourth lane of the console's calculation (`none`: sine 0,
    // cosine 1), which only matters for the sign of a 0
    struct Turn { float sine, cosine; };
    [[gnu::noinline]] void TurnsToMatrix(Turn roll, Turn pitch, Turn yaw, Turn none, float (&out)[9])
    {
        // Forward
        out[0] = pitch.cosine * yaw.cosine;
        out[1] = pitch.cosine * yaw.sine;
        out[2] = pitch.sine * none.cosine;
        // Left and up: first as if only yaw and pitch had been done, then turned around forward
        const float back[3] = {yaw.cosine * -pitch.sine, yaw.sine * -pitch.sine, pitch.cosine};
        const float left[3] = {-roll.cosine * yaw.sine, roll.cosine * yaw.cosine, roll.cosine * none.sine};
        const float up[3] = {roll.sine * yaw.sine, -roll.sine * yaw.cosine, roll.sine * none.sine};
        for (int i = 0; i < 3; ++i)
        {
            out[3 + i] = roll.sine * back[i] + left[i];
            out[6 + i] = roll.cosine * back[i] + up[i];
        }
    }
}

// Lets all effects that hang on an object stay where they are, for example because the object goes away.
//   In:  r3 object
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(82112048, object_detach_effects, {
    constexpr uint32_t kEffectBytes = 156;  // slot
    const uint32_t object = ctx.r3.u32, effects = TlsSlot(ctx, tls::kEffects);
    for (uint32_t effect = Call(ctx, base, data_next_handle, effects, kNone); effect != kNone; effect = NextHandle(ctx, base, effects,
        effect)) if (Load32(Element(effects, effect, kEffectBytes) + 48) == object) Call(ctx, base, effect_detach, effect);
    return kNone;
})

// Tells the cameras of all four players something, for example that an object is gone which one of them may be following.
//   In:  r3 passed on
//   Out: r3 is what the last camera's function left
// (name unconfirmed)
H3_REPLACE_INT(82112380, directors_notify, {
    constexpr uint32_t kDirectorBytes = 352, kPlayersHere = 4, kNotify = 28;  // slot; function number 7
    const uint32_t what = ctx.r3.u32, directors = TlsSlot(ctx, tls::kDirectors);
    uint32_t result = what;
    for (uint32_t i = 0; i < kPlayersHere; ++i)
    {
        const uint32_t director = directors + i * kDirectorBytes;
        result = CallMethod(ctx, base, director, kNotify, what);
    }
    return result;
})

// Hands a question on to a part of the object that is asked, which has its own list of functions.
//   In:  r3 {.., +4 the part}; everything else as the part's function 12 wants it
//   Out: r3 is what that function left
// (name unconfirmed)
H3_REPLACE_INT(821123D0, inner_object_ask, {
    const uint32_t part = ctx.r3.u32 + 4;
    return CallMethod(ctx, base, part, 48);
})

// Ends all "impacts" (two bodies that touch, with sound and dust) in which an object takes part.
//   In:  r3 object
//   Out: r3 = 0, or a leftover when there was nothing to do
// (name unconfirmed)
H3_REPLACE_INT(82112528, object_end_impacts, {
    const uint32_t object = ctx.r3.u32;
    if (Load8(TlsSlot(ctx, tls::kImpactGlobals) + 132) == 0)
        return object;  // the impacts aren't in use
    const uint32_t takesPart = Call(ctx, base, object_is_affected_by_phantom_volumes, object, Load32(Data(ctx, object)));
    if (!True(takesPart))
        return takesPart;

    GuestFrame frame(ctx, base, 112 - 80);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kImpacts));
    // Go through all entries of the table that are in use
    while (const uint32_t impact = Call(ctx, base, data_iterator_next, search))
    {
        // It is one of the two
        if (Load32(impact + 44) == object || Load32(impact + 48) == object)
            Call(ctx, base, impact_delete, Load32(search + 4));
    }
    return 0u;
})

// Lets those parts of an object's kind do their work that were noted to have something to do: each kind (biped, weapon ..) is made of
// several parts, such as "object" and "item".
//   In:  r3 object
//   Out: r3 is what the last part's function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(82112830, object_run_noted_parts, {
    constexpr uint32_t kParts = 172, kWork = 72, kNoted = 300;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    const uint32_t parts = Load32(kObjectTypes + uint32_t(Byte(data + 154)) * 4) + kParts;
    uint32_t result = object;
    // The list of parts ends with a 0
    for (uint32_t i = 0; Load32(parts + 4 * i) != 0; ++i)
    {
        // The bit is set when the part has something to do later; then it is taken away
        const uint32_t work = Load32(Load32(parts + 4 * i) + kWork), noted = data + kNoted + i / 32 * 4, bit = 1u << (i & 31);
        if (work == 0 || (Load32(noted) & bit) == 0)
            continue;
        result = CallIndirect(ctx, base, work, object);
        Store32(noted, Load32(noted) & ~bit);
    }
    return result;
})

// Gives how fast a body moves at a certain point: one that turns moves faster further away from its middle.
//   In:  r3 {.., +32 list of bodies, 72 bytes each}; r4 which; r5 where to put the speed; r6 the point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82113F00, body_get_speed_at_point, {
    constexpr uint32_t kIsFixed = 7;  // it never moves
    const uint32_t body = Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64), out = ctx.r5.u32;
    if (Load8(body + 168) == kIsFixed)
    {
        Copy(out, kZeroVector, 12);
        return ctx.r3.u32;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    float speed[3];
    {
        TinyNumbersAreZero tiny(ctx);
        SpeedOfPoint(ctx.r6.u32, body + 256, body + 384, body + 400, speed);
    }
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(out + 4 * i, double(speed[i]));
    return ctx.r3.u32;
})

// Finds the sound and the effect of something that touches the level or another thing, such as a foot or a hand.
//   In:  r3 object, or NONE; r4 what it holds, or NONE; r5 direction; r6 how strongly; r7 (byte) the point is right where it should be;
//        r8 the point; r9 and r10 passed on; then on the stack which side, +92 where to put the result
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82115610, object_touch_find_effects, {
    constexpr uint32_t kALittle = 0x8275DD10, kFirstKind = 10, kKindForSides = 13;
    const uint32_t object = ctx.r3.u32, held = ctx.r4.u32, direction = ctx.r5.u32, strength = ctx.r6.u32, point = ctx.r8.u32;
    const uint32_t useGround = ctx.r9.u32, material = ctx.r10.u32;
    const uint32_t side = Load32(ctx.r1.u32 + 84), out = Load32(ctx.r1.u32 + 92);
    const bool isExact = True(ctx.r7.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192 - 80);
    const uint32_t found = frame.Address(16), from = frame.Address(24);

    // Look where the point is in the level, from a little further on. (Nobody uses the answer)
    Copy(from, point, 12);
    if (!isExact)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(from + i, Single(Real(kALittle) * Real(direction + i) + Real(from + i)));
    Call(ctx, base, cluster_reference_from_point, found, from);

    // The object's own list of effects, unless it holds something
    uint32_t list = kNone;
    if (object != kNone && held == kNone)
        list = Load32(TagData(Load32(Data(ctx, object))) + 140);
    const uint32_t kind = side != 0 ? (side == 2 ? 1u : 0u) + kKindForSides : strength + kFirstKind;
    Store32(frame.Address(4), out);  // the ninth value goes over the stack
    return Call(ctx, base, material_hit_find_effects, 0u, point, list, useGround, material, 0u, kind, strength);
})

// Gives a number that belongs to one of four kinds. In this version of the game it is 1 for all of them.
//   In:  r3 which kind, 0 to 3
//   Out: f1 = 1
// (name unconfirmed)
H3_REPLACE_FLOAT(82115848, kind_get_factor, { return float(Real(kOne)); })

// Moves all lights on by one tick: those on moving things go along, and those whose time is over go out.
//   In:  nothing
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(82116870, lights_update, {
    constexpr uint32_t kLightBytes = 228, kIsAttached = 8, kHasEnd = 16, kHasMoved = 4;  // slot
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, kGameTime), lights = TlsSlot(ctx, tls::kLights), now = Load32(time + 12);
    for (uint32_t handle = Call(ctx, base, data_next_handle, lights, kNone); handle != kNone; handle = NextHandle(ctx, base, lights,
        handle))
    {
        const uint32_t light = Element(lights, handle, kLightBytes), definition = TagData(Load32(light + 4));
        Call(ctx, base, light_update, handle);

        // It hangs on an object: when that has moved, find out anew which parts of the level it shines into
        if ((Load16(light + 2) & kIsAttached) != 0)
        {
            const uint32_t object = Load32(light + 68) != kNone ? Load32(light + 68) : Load32(light + 80);
            if (object != kNone && (Load8(ObjectEntry(ctx, object) + 2) & kHasMoved) != 0)
            {
                Call(ctx, base, reference_record_release_list, handle);
                Call(ctx, base, light_connect_to_map, handle);
            }
        }
        // It only shines for some seconds
        if ((Load16(light + 2) & kHasEnd) != 0)
        {
            const double age = ToReal(now - Load32(light + 16));
            const double ticksPerSecond = Single(double(Short(time + 4)));
            if (age > Single(ticksPerSecond * Real(definition + 124)))
                Call(ctx, base, light_delete, handle, 1u);
        }
    }
    return kNone;
})

// Counts the points of the campaign's scoring. What a player has done waits for some seconds in a list: if enough comes together in that
// time, all of it counts more ("multikill"). Then the points are given, multiplied by the difficulty and the skulls.
//   In:  nothing
//   Out: r3 = how many entries still wait, or as it came when points don't count
// (name unconfirmed)
H3_REPLACE_INT(82118E90, campaign_points_update, {
    enum { kIsTogether = 1, kIsOn = 2, kIsPaused = 4, kIsOver = 8 };  // bits of the scoring
    constexpr uint32_t kEntries = 4136, kEntryBytes = 20, kCount = 9256, kBits = 9260;  // slot
    constexpr uint32_t kCampaign = 1, kKinds = 8, kMultikillLine = 111;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t asItCame = ctx.r3.u32;
    const auto Points = [&]() { return TlsSlot(ctx, tls::kCampaignScore); };
    uint32_t points = Points();
    if (points == 0 || (Load32(points + kBits) & kIsOn) == 0 || (Load32(points + kBits) & (kIsOver | kIsPaused)) != 0)
        return asItCame;

    // The rules: {how many kinds, +4 points {for each kind, .., +20 for a multikill, .., +28 for a hit in the head}, .., +60 how many
    // make a multikill, +64 in how many seconds}
    const uint32_t shared = Load32(kGameGlobalsTag), rules = shared != 0 && Load32(shared + 432) == 1 ? Load32(shared + 436) : 0;
    if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign || rules == 0 || Load32(rules) != kKinds)
        return asItCame;

    GuestFrame frame(ctx, base, 1008 - 80);
    const uint32_t search = frame.Address(36), situation = frame.Address(160);
    std::array<uint32_t, 8> isKnown{}, isDone{};  // a bit for each entry: some player owns it; its points were given
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const int32_t now = int32_t(Load32(time + 12));
    const int32_t window =
        objects::TruncateToInt32(Single(Single(double(Short(time + 4))) * Real(rules + 64) + Real(kHalf)));
    const bool isAlone = (Load32(points + kBits) & kIsTogether) == 0;
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    if (isAlone)
        Store32(kCampaignTotalPoints, Load32(kCampaignTotalPoints) + 1);

    const auto CountUp = [](uint32_t address) { Store32(address, Load32(address) + 1); };
    while (Call(ctx, base, data_iterator_next, search) != 0)
    {
        const uint32_t player = Load32(search + 4);
        const uint32_t own = Call(ctx, base, campaign_points_find_player, points, player, 1u);
        for (const uint32_t wait : {956u, 964u, 972u})  // what is shown goes away after a while
            if (int32_t(Load32(own + wait)) > 0)
                Store32(own + wait, Load32(own + wait) - 1);
        Call(ctx, base, campaign_metagame_get_player, kCampaignTotalPoints, player);

        // How many entries does the player have, and is the time of one over?
        int32_t together = 0;
        bool isTime = false;
        const int32_t count = int32_t(Load32(points + kCount));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t entry = points + kEntries + uint32_t(i) * kEntryBytes;
            if (Load32(entry + 12) != player)
                continue;
            if ((isKnown[size_t(i / 32)] & 1u << (i & 31)) == 0)
            {
                isKnown[size_t(i / 32)] |= 1u << (i & 31);
                ++together;
            }
            const int32_t when = int32_t(Load32(entry + 8));
            if (when < now - window || when > now)
                isTime = true;
        }

        // What still waits is counted anew in every tick
        Store32(own + 8, 0);
        const bool isMultikill = together >= int32_t(Load32(rules + 60));
        const double extra = isMultikill ? Real(Load32(rules + 4) + 20) : Real(kZero);
        if (isTime && isMultikill)
        {
            // Show it for two seconds, and let a character say something about it
            Store32(own + 956, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)) * 2);
            CountUp(own + 940);
            if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
            {
                const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
                Call(ctx, base, speech_event_begin, situation, kMultikillLine, unit, kNone, kNone, kNone, 0u);
                Call(ctx, base, ai_dialogue_say_fitting, situation);
            }
        }

        points = Points();
        for (int32_t i = 0; i < int32_t(Load32(points + kCount)); ++i)
        {
            // An entry {.., +1 and +2 (bytes) what was hit, +4 (2 bytes) points, +8 when, +12 player, +16 (byte) kind or -1, .., +18 (byte)
            // in the head}
            const uint32_t entry = points + kEntries + uint32_t(i) * kEntryBytes;
            if (Load32(entry + 12) != player)
                continue;
            const int32_t kind = Byte(entry + 16);
            double factor = extra;
            if (kind != -1)
            {
                factor = Single(Real(Load32(rules + 4) + uint32_t(kind) * 4) + extra);
                if (isTime)
                    CountUp(own + uint32_t(kind + 230) * 4);
            }
            if (Load8(entry + 18) != 0)
            {
                factor = Single(Real(Load32(rules + 4) + 28) + factor);
                if (isTime)
                    CountUp(own + 948);
            }
            if (factor == Real(kZero))
                factor = Real(kOne);
            const double worth = Single(Single(double(Short(entry + 4))) * factor);
            if (isTime)
                CountUp(own + uint32_t(Byte(entry + 1) * 8 + Byte(entry + 2) + 6) * 4);

            // Difficulty and skulls
            Call(ctx, base, campaign_metagame_get_multiplier);
            const double whole = Single(double(objects::TruncateToInt32(Single(worth + Real(kHalf)))));
            const int32_t total = objects::TruncateToInt32(Single(ctx.f1.f64 * whole));
            if (!isTime)
            {
                // It is only shown as waiting
                Store32(own + 8, Load32(own + 8) + uint32_t(total));
                continue;
            }
            Store32(own + 12, Load32(own + 12) + uint32_t(total));
            // And how much of it is extra: more than the plain points would have given
            Call(ctx, base, campaign_metagame_get_multiplier);
            const double plain = Single(double(objects::TruncateToInt32(Single(Single(double(Short(entry + 4))) + Real(kHalf)))));
            const double more = Single(-(ctx.f1.f64 * plain - Single(double(total))));
            Store32(own + 16, Load32(own + 16) + uint32_t(objects::TruncateToInt32(more)));
            isDone[size_t(i / 32)] |= 1u << (i & 31);
        }
    }

    // Take out what was given, and what belongs to nobody; the others move up
    points = Points();
    const int32_t count = int32_t(Load32(points + kCount));
    uint32_t kept = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t bit = 1u << (i & 31);
        if ((isKnown[size_t(i / 32)] & bit) == 0 || (isDone[size_t(i / 32)] & bit) != 0)
            continue;
        Copy(points + kEntries + kept * kEntryBytes, points + kEntries + uint32_t(i) * kEntryBytes, kEntryBytes);
        ++kept;
    }
    Store32(points + kCount, kept);
    return kept;
})

// Makes the three directions of a thing from its angles.
//   In:  r3 where to put them {forward, left, up}, 9 numbers; f1 yaw (left and right); f2 pitch (up and down); f3 roll (to the side)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211A5F8, matrix3x3_from_angles, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const float roll = float(ctx.f3.f64), pitch = float(ctx.f2.f64), yaw = float(ctx.f1.f64), none = objects::LoadFloat(kZero);
    float matrix[9];
    {
        // Sine and cosine of all three at once, as the original does
        TinyNumbersAreZero tiny(ctx);
        Turn turns[4];
        const float angles[4] = {roll, pitch, yaw, none};
        for (int i = 0; i < 4; ++i)
            SineAndCosine(angles[i], turns[i].sine, turns[i].cosine);
        TurnsToMatrix(turns[0], turns[1], turns[2], turns[3], matrix);
    }
    for (uint32_t i = 0; i < 9; ++i)
        StoreFloat(out + 4 * i, double(matrix[i]));
    return ctx.r1.u32 - 128 + 96;  // the original's place for the sines
})

// Gives sine and cosine of four angles at once.
//   In:  v1 the angles; r3 where to put the sines, r4 where to put the cosines, 16 bytes each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8211A738, vector4_sine_cosine, {
    ppc::FlushModeOff flushModeOff(ctx);
    float sines[4];
    float cosines[4];
    {
        TinyNumbersAreZero tiny(ctx);
        // The first number is the last one in the register: this machine counts the other way around
        for (int i = 0; i < 4; ++i)
            SineAndCosine(ctx.v1.f32[3 - i], sines[i], cosines[i]);
    }
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat((ctx.r4.u32 & ~15u) + 4 * i, double(cosines[i]));
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat((ctx.r3.u32 & ~15u) + 4 * i, double(sines[i]));
    return ctx.r3.u32;
})

namespace
{
    // What an AI character knows about somebody (table 104, 60 bytes) and how it sees them
    constexpr uint32_t kKnownBytes = 60, kSeenBytes = 256, kRememberedBytes = 196;  // slot; sizes
    uint32_t Known(PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kProps, handle, kKnownBytes); }

    // The kinds of reasons to look for a place (short, at +0 of the choice)
    enum { kToHide = 2, kToFollow = 4, kToSearch = 6 };

    // The choice of a place. All that the character knows is written into it first, then the rules only look here
    namespace choice
    {
        constexpr uint32_t kReach = 28, kIsGiven = 32, kNoFixedView = 80, kAnyCover = 82, kKeepsPlace = 84, kWantsWay = 85;
        constexpr uint32_t kWantsDirection = 86, kIsHurried = 88, kMayTurn = 89, kHasEnemy = 1816, kEnemyPlace = 1824;
        constexpr uint32_t kEnemyEyes = 1836, kEnemyMiddle = 1848, kEnemySector = 1868, kEnemyPathPoint = 1872, kEnemyRoom = 1888;
        constexpr uint32_t kEnemy = 1892, kCorners = 756, kHasCorners = 2269;
    }

    // The way from one place to another, added up as the original does it
    double Distance(uint32_t to, uint32_t from)
    {
        const double y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
        const double x = Single(Real(to) - Real(from));
        return Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    }
    bool Differs(uint32_t a, uint32_t b, uint32_t at) { return Real(a + at) != Real(b + at); }
}

// Writes down for the choice of a new place all that an AI character knows: where its enemy is, where that one looks, how the character
// can shoot, and which other enemies and friends are near.
//   In:  r3 the character; r4 the choice (see namespace choice above; +0 why it looks for a place)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211AE50, place_choice_note_situation, {
    using namespace choice;
    constexpr uint32_t kFar = 0x82032900, kNear = 0x8202A318, kGiantFar = 0x82000B88, kSeconds = 0x820242D4;
    namespace names = h3::native::names;
    constexpr uint32_t kSquadBytes = 264, kMostNear = 32;
    const uint32_t actorHandle = ctx.r3.u32, choice = ctx.r4.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256 - 80);
    const uint32_t point = frame.Address(0);

    // How far away may the place be?
    double reach;
    if (True(Call(ctx, base, record_object_is_creature, actor)))
        reach = Real(kGiantFar);
    else if (Short(actor + 908) > 0 || Load8(actor + 825) != 0)
        reach = Real(kNear);
    else
        reach = Real(kFar);
    StoreFloat(choice + 24, reach);
    if (Real(choice + kReach) == Real(kZero))
        StoreFloat(choice + kReach, Real(choice + 24));

    // Where the character itself is (or the vehicle that it drives)
    Call(ctx, base, object_get_aim_point, Load32(actor + 904) != kNone ? Load32(actor + 904) : Load32(actor + 20), choice + 1804);
    const int32_t why = Short(choice);
    Store8(choice + kKeepsPlace, why == 5 || why == 8 || why == 3 ? 1 : 0);
    Store16(choice + 2012, Call(ctx, base, actor_get_squad_leader_relation, actorHandle));
    Store8(choice + kHasEnemy, 0);

    if (why == kToFollow && Load8(choice + kWantsDirection) == 0)
    {
        // No enemy matters
    }
    else if (Load8(choice + kIsGiven) != 0)
    {
        // Whoever asked has said which place counts as the enemy's
        const uint32_t enemy = choice + kEnemyPlace;
        Store8(choice + kHasEnemy, 1);
        Copy(enemy, choice + 36, 12);
        Copy(choice + kEnemyPathPoint, choice + 48, 16);
        Copy(choice + kEnemySector, choice + 64, 4);
        Store16(choice + kEnemyRoom, Load16(choice + 68));
        Store32(choice + kEnemy, kNone);
        StoreFloat(choice + 1896, Real(kZero));
        Store32(choice + 1864, kNone);
        StoreFloat(choice + 1820, Distance(enemy, actor + 856));
        // The enemy would look at this place from where the character's own eyes would be
        Call(ctx, base, object_get_point, Load32(actor + 20), 1u, enemy, 0u, 0u, 0u, choice + kEnemyEyes);
        Copy(choice + kEnemyMiddle, choice + kEnemyEyes, 12);
    }
    else if (const uint32_t target = Load32(actor + (why == 1 ? 1204 : 1196)); target != kNone)
    {
        // The enemy that it knows about, where it thinks that they are
        const uint32_t known = Known(ctx, target), place = Call(ctx, base, prop_reference_position, known);
        uint32_t seen = 0;
        if (Load32(known + 20) != kNone)
        {
            seen = TlsElement(ctx, tls::kTrackings, Load32(known + 20), kSeenBytes);
            if (seen != 0)
                seen += 116;
        }
        const uint32_t object = Load32(known + 16), data = Data(ctx, object);
        Call(ctx, base, target_find_way_place, actorHandle, target);
        Store8(choice + kHasEnemy, 1);
        Copy(choice + kEnemyPlace, place + 4, 12);
        Copy(choice + kEnemyPathPoint, place + 76, 16);
        Copy(choice + kEnemySector, place + 72, 4);
        StoreFloat(choice + 1820, Real(known + 52));
        Store32(choice + kEnemy, target);
        Store32(choice + 1864, kNone);
        Copy(choice + kEnemyEyes, place + 56, 12);
        if (Load8(place + 52) != 0xFF)
        {
            Store8(choice + kEnemyRoom, Load8(place + 52));
            Store8(choice + kEnemyRoom + 1, Load8(place + 53));
        }
        else
        {
            Store16(choice + kEnemyRoom, 0xFFFF);
        }
        // What they stand in or sit on: the outermost thing
        const uint32_t holder = Load8(data + 154) == 0 ? Load32(data + 16) : kNone;  // (0: a biped)
        uint32_t outermost = kNone;
        for (uint32_t next = holder != kNone ? holder : Load32(known + 16); next != kNone; next = Load32(Data(ctx, next) + 16))
            outermost = next;
        Store32(choice + 1864, outermost);

        // To hide from somebody who doesn't see it at the moment, what counts is where they were seen last
        constexpr uint32_t kWithEyes = 1u << 0 | 1u << 1 | 1u << 12;  // bipeds, vehicles, giants
        const int32_t awareness = int32_t(uint32_t(Load8(known + 30)) << 24) >> 28;  // the upper half of a byte, with sign
        if (Load16(choice) == kToHide && (ShiftBit(uint32_t(Byte(data + 154))) & kWithEyes) != 0 && awareness < 1 && seen != 0 &&
            int32_t(Load32(seen + 16)) >= 0)
        {
            Call(ctx, base, ai_point_get_world_position, seen + 24, point);
            Call(ctx, base, object_get_point, Load32(known + 16), 1u, point, 0u, 0u, 0u, choice + kEnemyMiddle);
            Store16(choice + kEnemyRoom, Call(ctx, base, place_get_cluster, choice + kEnemyMiddle));
        }
        else
        {
            Copy(choice + kEnemyMiddle, place + 16, 12);
        }
        const uint32_t view = Call(ctx, base, character_get_vitality_properties, Load32(actor + 92));
        StoreFloat(choice + 1896, Real(view != 0 ? view + 100 : kZero));

        // It sees them well: the direction in which they look
        if (seen != 0 && Byte(known + 28) >= 3 && Load8(choice + 1900) == 0)
        {
            Store8(choice + 1900, 1);
            Copy(choice + 1904, seen + 108, 12);
        }
        const int32_t reason = Short(choice);
        if (reason == kToFollow || reason == kToSearch)
            Store8(choice + 1860, Load8(choice + 1860) | 1);
    }

    if (Load8(choice + kHasEnemy) != 0)
    {
        const int32_t reason = Short(choice);
        if (reason == 0 || reason == 3 || reason == kToHide || reason == kToSearch)
            Store8(choice + kWantsDirection, 1);
    }
    if (Load8(choice + 1900) != 0)
    {
        // Only left and right count for where they look
        StoreFloat(choice + 1912, Real(kZero));
        Call(ctx, base, vector3d_normalize, choice + 1904);
        Store8(choice + 1900, ctx.f1.f64 > Real(kZero) ? 1 : 0);
    }

    // Does the character shoot from a point beside its middle?
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, actorHandle);
    bool shootsBeside = false;
    if (weapon != 0)
    {
        const double x = Real(weapon + 104), y = Real(weapon + 108), z = Real(weapon + 112);
        if (Single(z * z + Single(x * x + Single(y * y))) > Real(kAlmostNothing))
        {
            shootsBeside = true;
            Store8(choice + 1788, 1);
            Copy(choice + 1792, weapon + 104, 12);
        }
    }
    if (!shootsBeside)
        Store8(choice + 1788, 0);

    // Can its body crouch? (Without a body the note stays as it is)
    if (const uint32_t body = Load32(actor + 20); body != kNone)
        Store8(choice + 90, Call(ctx, base, object_animation_graph_has_mode, body, names::kCrouch));
    if (Short(actor + 1220) > 0)
    {
        // It looks at something on purpose: unless it sees that well and has just begun, any cover is good
        const uint32_t lookedAt = Load32(actor + 1236);
        const bool isSeen = lookedAt == kNone || Byte(Known(ctx, lookedAt) + 28) >= 1;
        if (isSeen && Real(actor + 1280) < Single(Real(actor + 1288) + Real(kSeconds)))
        {
            Store8(choice + kAnyCover, 1);
            Store8(choice + 81, 1);
        }
    }
    if (Load16(actor + 908) == 4)
    {
        Store8(choice + 96, 1);
        Store8(choice + 97, 1);
    }
    Store8(choice + kIsHurried, Load8(choice + kIsHurried) | Load8(actor + 825));

    // What the character's kind says about cover
    enum { kLeansOut = 0x40, kLeansOutToo = 0x80, kStaysBehind = 0x100, kLikesCover = 0x200 };
    const uint32_t style = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    uint32_t leftover = style;  // what the last called function leaves
    if (style != 0)
    {
        if (Load8(choice + 94) != 0)
        {
            Store8(choice + 93, 0);
            Store8(choice + 92, 0);
        }
        else
        {
            const uint32_t stays = ((Load32(style) & kStaysBehind) != 0 ? 1u : 0u) | Load8(choice + 93);
            const uint32_t either = stays | Load8(choice + 92);
            Store8(choice + 93, stays);
            Store8(choice + 92, either);
            Store8(choice + 92, either & ((Load32(style) & (kLeansOut | kLeansOutToo)) != 0 ? 1u : 0u));
        }
        if ((Load32(style) & kLikesCover) != 0)
        {
            if (Load8(choice + 92) != 0)
                Store8(choice + 95, 1);
            Store8(choice + kMayTurn, 1);
        }
        // It sits on a wall, although its kind doesn't fly: then the ways on the ground don't count
        constexpr uint32_t kFlying = 1 << 1;
        const uint32_t unit = Data(ctx, Load32(actor + 20));
        if (Load32(unit + uint32_t(Short(unit + 358))) == h3::native::motor_states::kPerch)
        {
            const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
            leftover = general;
            if (general != 0 && (Load32(general) & kFlying) == 0 && (Load32(style) & kLikesCover) != 0)
                Store8(choice + kIsHurried, 1);
        }
    }
    else
    {
        Store8(choice + 92, 0);
        Store8(choice + kMayTurn, 0);
        Store8(choice + 95, 0);
    }
    Store16(choice + kCorners, 0);
    Store8(choice + kMayTurn, Load8(choice + kMayTurn) | Load8(choice + kIsHurried));
    Store16(choice + kCorners + 2, 0);
    Store16(choice + kCorners + 4, 0);

    // Who else is near, so that the place isn't too close to them? Only when the squad has several members and it fits the reason
    const uint32_t squad = Load32(actor + 108), reasonNow = Load16(choice);
    const bool inSquad = Short(actor + 770) >= 5 && squad != kNone && Short(TlsElement(ctx, tls::kClumps, squad, kSquadBytes) + 16) > 1;
    if (inSquad && (reasonNow == 0 || reasonNow == 2 || reasonNow == 3 || reasonNow == 6))
    {
        // An entry: 32 bytes from +764 on {(2 bytes) an enemy, +4 where they are, +16 the point they look at, +28 the object}
        const auto Note = [&](bool isEnemy, uint32_t place, uint32_t who) {
            const uint32_t entry = choice + uint32_t(Short(choice + kCorners)) * 32;
            Store16(entry + 764, isEnemy ? 1 : 0);
            Copy(entry + 768, place, 12);
            Copy(entry + 780, point, 12);
            Store32(entry + 792, Load32(who));
            Store16(choice + kCorners, uint32_t(Load16(choice + kCorners)) + 1);
            Store16(choice + kCorners + 2, uint32_t(Load16(choice + kCorners + 2)) + 1);
        };
        // Enemies that the character sees
        uint32_t next = Load32(actor + 100);
        do
        {
            if (next == kNone)
                break;
            const uint32_t known = TlsElement(ctx, tls::kPropReferences, next, kKnownBytes);
            next = Load32(known + 36);
            const uint32_t remembered = TlsElement(ctx, tls::kProps, Load32(known + 12), kRememberedBytes);
            const uint32_t state =
                Load32(known + 20) != kNone ? TlsElement(ctx, tls::kTrackings, Load32(known + 20), kSeenBytes) + 4 : remembered + 84;
            if (Byte(known + 28) < 1 || Load32(state + 68) != kNone || Load8(state + 100) != 0 || Load8(remembered + 43) != 0 ||
                Load8(remembered + 45) == 0)
                continue;
            leftover = Call(ctx, base, object_recent_entry_position, Load32(remembered + 8), point);
            if (True(leftover))
                Note(true, state + 4, remembered + 8);
        } while (Short(choice + kCorners) < int32_t(kMostNear));

        // Friends of the same squad
        const uint32_t ownSquad = Load32(actor + 108);
        if (ownSquad != kNone)
        {
            uint32_t friendHandle = Load32(TlsElement(ctx, tls::kClumps, ownSquad, kSquadBytes) + 32);
            while (Short(choice + kCorners) < int32_t(kMostNear) && friendHandle != kNone)
            {
                const uint32_t handle = friendHandle, other = Actor(ctx, handle);
                friendHandle = Load32(other + 112);
                leftover = handle;
                if (other == actor || Load32(other + 904) != kNone)
                    continue;  // itself, or in a vehicle
                leftover = Call(ctx, base, actor_target_offset_get, handle, point);
                if (True(leftover))
                    Note(false, other + 856, other + 20);
            }
        }
    }

    if (Load8(actor + 822) == 0 || (Load32(actor + 1360) != kNone && Short(actor + 1376) >= 2))
        Store8(choice + 22, 1);

    // Corners are only for those who have the movements for them
    if (Load8(choice + kHasCorners) != 0)
    {
        const uint32_t unit = Load32(actor + 20);
        const auto HasMode = [&](uint32_t mode) {
            leftover = Call(ctx, base, object_animation_graph_has_mode, unit, mode);
            return True(leftover);
        };
        if (Load8(actor + 34) != 0 || unit == kNone || !HasMode(names::kCornerCoverLeft) || !HasMode(names::kCornerCoverRight))
            Store8(choice + kHasCorners, 0);
    }
    if (Load8(choice + 22) == 0 && (Load8(choice + kHasCorners) != 0 || Load16(choice) == kToHide))
    {
        leftover = Call(ctx, base, actor_find_moving_cover, actorHandle, choice, uint32_t(Load8(choice + kHasCorners)), Short(choice) == kToHide
            ? 1u : 0u);
        Store8(choice + 2270, leftover);
    }
    Store16(choice + 2254, 0);
    return leftover;
})

// Chooses the place where an AI character goes: measures how far all places are from it and from its enemy, lets the rules give points,
// and takes the best one that is allowed.
//   In:  r3 the character; r4 the choice (see namespace choice above); r5 the places, 136 bytes each {it, +4 its number, .., +12 where,
//        +24 length of the way, +28 how one arrives, +40 and +52 distance and direction from the enemy, +76 (byte) good, +77 out of
//        reach, +78 not good enough, +79 was looked at, +80 to +92 points}; r6 how many; r7 where to put the chosen one, or 0; r8 where
//        to put who else wants it, or 0; r9 room for a search for the way; r10 where to put (byte) whether that search was begun
//   Out: r3 = the number of the place
// (name unconfirmed)
H3_REPLACE_INT(8211C3E0, place_choice_find_best, {
    using namespace choice;
    constexpr uint32_t kPlaceBytes = 136, kNoNumber = 0x8272D274, kNobody = 0x8272D278;
    constexpr uint32_t kFar = 0x82032900, kRules = 0x82022660, kLeast = 0x82022024, kGoodEnough = 0x82024264;
    constexpr uint32_t kSecond = 0x82022850, kSortFunction = 0x82561748;  // slot
    constexpr uint32_t kCountNoted = 0x828C4958, kPlacesNoted = 0x828C495C, kMostTries = 40, kMostTriesFast = 10;
    const uint32_t actorHandle = ctx.r3.u32, choice = ctx.r4.u32, places = ctx.r5.u32, countArgument = ctx.r6.u32;
    const uint32_t chosenAt = ctx.r7.u32, ownerAt = ctx.r8.u32, search = ctx.r9.u32, isSearchedAt = ctx.r10.u32;
    const int32_t count = int16_t(countArgument);
    const uint32_t enemyPlace = choice + kEnemyPlace;
    const auto Place = [&](int32_t i) { return places + uint32_t(i) * kPlaceBytes; };

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8624 - 80);
    const uint32_t local = frame.Address(8), limits = frame.Address(16), settings = frame.Address(48);
    const uint32_t walking = frame.Address(128), order = frame.Address(160);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t number = Load32(kNoNumber);
    int32_t best = -1;
    bool isEnemyInReach = false;

    Store8(isSearchedAt, 0);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 3, 1);
    const uint32_t actor = Actor(ctx, actorHandle);

    // The way of a place from where the search began, if the choice asks for its direction too
    const auto MeasureWay = [&](uint32_t from, uint32_t place, uint32_t lengthAt, uint32_t nearAt, uint32_t directionAt) {
        const uint32_t point = Load32(place);
        Call(ctx, base, path_measure, from, point, Load32(point + 24), lengthAt, nearAt, directionAt);
    };
    // Places that need a corner which this choice doesn't want
    const auto IsLeftOut = [&](uint32_t place) {
        return (Load8(place + 96) != 0 && Load8(choice + 95) != 0) || (Load8(place + 97) != 0 && Load8(choice + kMayTurn) != 0);
    };

    // First: how far is each place from the enemy?
    const auto MeasureFromEnemy = [&]() {
        bool hasWay = false;
        if (Load8(choice + kHasEnemy) != 0 && Load8(choice + kKeepsPlace) != 0)
        {
            if (Load8(choice + kIsHurried) != 0)
            {
                for (int32_t i = 0; i < count; ++i)
                    Call(ctx, base, firing_position_measure_distance, Place(i), choice);
            }
            else if (True(Call(ctx, base, pathfinding_sector_reference_valid, choice + kEnemySector)))
            {
                // By the ways that the enemy could go
                const uint32_t kind = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
                const uint32_t room = Call(ctx, base, shared_buffer_take);
                Store32(local, room);
                for (uint32_t i = 0; i < 76; i += 4)
                    Store32(settings + i, 0);
                StoreFloat(settings, Real(kind + 4));
                Store32(settings + 4, kNone);
                Store32(settings + 8, kNone);
                StoreFloat(settings + 64, zero);
                Store8(settings + 68, 1);
                Store8(settings + 69, Load8(actor + 1436));
                Copy(settings + 12, choice + kEnemyPathPoint, 16);
                Store8(settings + 70, 1);
                Store32(settings + 28, Load32(choice + kEnemySector));
                StoreFloat(settings + 60, Real(kFar));
                Call(ctx, base, actor_get_pathfinding_settings, actorHandle, limits);
                Call(ctx, base, path_search_prepare, settings, room, 0u, 0u, limits, 0u);
                Call(ctx, base, path_search_start, room);
                for (int32_t i = 0; i < count; ++i)
                {
                    const uint32_t place = Place(i);
                    if (IsLeftOut(place))
                    {
                        Call(ctx, base, firing_position_measure_distance, place, choice);
                        continue;
                    }
                    MeasureWay(room, place, place + 40, 0u, Load8(choice + kWantsWay) != 0 ? place + 52 : 0u);
                    hasWay = true;
                }
                Call(ctx, base, shared_buffer_release, local);
            }
            else if (True(Call(ctx, base, record_object_is_creature, actor)))
            {
                for (int32_t i = 0; i < count; ++i)
                    StoreFloat(Place(i) + 40, Distance(Place(i) + 12, enemyPlace));
            }
        }
        if (hasWay || Load8(choice + kWantsWay) == 0)
            return;
        // The direction in a straight line is good enough
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t place = Place(i);
            for (uint32_t k = 0; k < 12; k += 4)
                StoreFloat(place + 52 + k, Single(Real(place + 12 + k) - Real(enemyPlace + k)));
            Call(ctx, base, vector3d_normalize, place + 52);
        }
    };

    // Then how far is it from the character, and is there a way at all?
    const auto MeasureFromSelf = [&](bool& isNear, bool& isFar) {
        const bool needsWay = Load8(choice + kIsHurried) == 0 && Load8(choice + 87) == 0;
        if (needsWay)
        {
            Call(ctx, base, actor_get_path_settings, actorHandle, settings);
            Store8(settings + 70, 1);
            StoreFloat(settings + 60, Real(choice + kReach));
            const bool isFromChoice = Load8(choice + 70) != 0 && Load8(choice + kHasEnemy) != 0;
            if (isFromChoice)
            {
                // Don't come too close to the enemy on the way
                const uint32_t enemy = Load32(choice + kEnemy);
                Store32(settings + 44, enemy != kNone ? Load32(Known(ctx, enemy) + 16) : kNone);
                StoreFloat(settings + 56, Real(choice + 72));
                StoreFloat(settings + 48, Real(choice + 76));
                Store8(settings + 71, Load8(choice + kNoFixedView) == 0 ? 1 : 0);
                Copy(settings + 32, enemyPlace, 12);
                StoreFloat(settings + 52, Single(Real(choice + 76) * Real(kHalf)));
                Store8(settings + 72, 1);
            }
            else if (Short(actor + 1220) > 0)
            {
                // Or to what it looks at
                Store8(settings + 71, 1);
                StoreFloat(settings + 56, Real(kSecond));
                StoreFloat(settings + 48, Real(actor + 1240));
                Store32(settings + 44, Load32(actor + 1228));
                Copy(settings + 32, actor + 1244, 12);
                StoreFloat(settings + 52, Real(actor + 1240));
                Store8(settings + 72, 1);
            }
            Call(ctx, base, actor_get_pathfinding_settings, actorHandle, walking);
            Call(ctx, base, group_find_used_hints, actorHandle, limits);
            Call(ctx, base, path_search_prepare, settings, search, 0u, 0u, walking, limits);
            if (True(Call(ctx, base, path_search_start, search)))
                Store8(isSearchedAt, 1);
        }
        StoreFloat(local, zero);
        Call(ctx, base, actor_get_combat_ranges, actorHandle, 0u, 0u, local);
        const double range = count > 0 ? Real(local) : 0.0;
        const uint32_t own = actor + 856, wayAt = limits;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t place = Place(i);
            if (Load8(choice + kHasEnemy) != 0)
            {
                const double y = Single(Real(place + 16) - Real(enemyPlace + 4)), z = Single(Real(place + 20) - Real(enemyPlace + 8));
                const double x = Single(Real(place + 12) - Real(enemyPlace));
                const double squared = Single(x * x + Single(z * z + Single(y * y)));
                StoreFloat(place + 48, squared);
                if (!isEnemyInReach && squared < Single(range * range))
                    isEnemyInReach = true;
            }
            const double y = Single(Real(place + 16) - Real(own + 4)), z = Single(Real(place + 20) - Real(own + 8));
            const double x = Single(Real(place + 12) - Real(own)), reach = Real(choice + kReach);
            StoreFloat(wayAt + 4, y);
            StoreFloat(wayAt + 8, z);
            StoreFloat(wayAt, x);
            const double squared = Single(x * x + Single(z * z + Single(y * y)));
            if (squared < Single(reach * reach))
            {
                if (needsWay && !IsLeftOut(place))
                {
                    MeasureWay(search, place, place + 24, place + 44, Load8(choice + kAnyCover) != 0 ? place + 28 : 0u);
                }
                else
                {
                    // In a straight line
                    Call(ctx, base, point_segment_distance_squared, enemyPlace, own, wayAt);
                    double distance = Single(std::sqrt(squared));
                    StoreFloat(place + 44, Single(std::sqrt(ctx.f1.f64)));
                    if (std::fabs(distance) < Real(kAlmostNothing))
                    {
                        distance = zero;
                    }
                    else
                    {
                        const double scale = Single(one / distance);
                        StoreFloat(wayAt, Single(scale * x));
                        StoreFloat(wayAt + 4, Single(y * scale));
                        StoreFloat(wayAt + 8, Single(z * scale));
                    }
                    StoreFloat(place + 24, distance);
                    if (Load8(choice + kAnyCover) != 0)
                        Copy(place + 28, wayAt, 12);
                }
            }
            if (Real(place + 24) < Real(choice + kReach))
            {
                isNear = true;
            }
            else
            {
                Store8(place + 77, 1);
                Store8(place + 76, 0);
                if (Real(place + 24) < Real(kLargest))
                    isFar = true;
            }
        }
    };

    // The points: takes the best place, looks at it closely, and goes on with the next best one when it isn't allowed
    const auto TakeBest = [&]() {
        Call(ctx, base, ai_event_tell_all, actorHandle, choice, countArgument, places);
        for (int32_t i = 0; i < count; ++i)
            Store32(order + 4 * uint32_t(i), uint32_t(i));
        Store16(kCountNoted, countArgument);
        Store32(kPlacesNoted, places);
        if (uint32_t(count) >= 2)
            Call(ctx, base, sort_values, order, uint32_t(count), kSortFunction, 0u);

        // Rules that count for all places, each only for some reasons. One of them can end it
        StoreFloat(choice + 1920, zero);
        uint32_t isStillFine = 1;
        for (uint32_t rule = kRules; Load32(rule + 4) != 0 && True(isStillFine); rule += 8)
            if ((ShiftBit(uint32_t(Short(choice))) & uint32_t(Short(rule))) != 0)
                isStillFine = CallIndirect(ctx, base, Load32(rule + 4), actorHandle, choice, 0u);
        Store8(choice + 1916, isStillFine);

        double bestPoints = zero;
        uint32_t tries = 0;
        while (true)
        {
            // The most points that a place has at the moment, and how many places have as many
            double most = Real(kLeast);
            uint32_t withMost = 0;
            for (int32_t i = 0; i < count; ++i)
            {
                if (Load8(Place(i) + 76) == 0)
                    continue;
                const double points = Real(Place(i) + 92);
                if (points > most)
                {
                    most = points;
                    withMost = 1;
                }
                else if (points == most)
                {
                    ++withMost;
                }
            }
            int32_t left = int16_t(withMost);
            if (left == 0)
                return;
            if (best == -1)
                bestPoints = most;

            bool isFound = false;
            bool isOver = false;
            bool isOutOfTries = false;
            for (int32_t i = 0; i < count; ++i)
            {
                if (isOver && isFound && best != -1)
                    break;
                const int32_t which = int16_t(Load32(order + 4 * uint32_t(i)));
                const uint32_t place = Place(which);
                const uint32_t isGood = Load8(place + 76);
                if (isGood == 0 && Load8(place + 79) == 0)
                {
                    isOutOfTries = true;  // from here on only places that are no good
                    break;
                }
                const double points = Real(place + 92);
                const bool isWorse = points < Single(most - Real(kGoodEnough));
                Store8(place + 78, isWorse ? 1 : 0);
                if (Load8(choice + 1916) != 0 && !isOver)
                    isOver = !(Single(Single(Real(place + 88) + points) + Real(choice + 1920)) > bestPoints);
                if (isGood == 0 || isWorse)
                    continue;
                uint32_t isAllowed = Load8(place + 79);
                if (isOver && points != most)
                    continue;
                if (isAllowed == 0)
                {
                    // Look at it closely: what can be seen from there takes time, so only for some places
                    Store8(place + 79, 1);
                    StoreFloat(place + 80, Real(place + 88));
                    StoreFloat(place + 84, points);
                    if (Load8(choice + kHasEnemy) != 0 || (Load8(choice + 1984) != 0 && Load8(choice + 1986) != 0))
                    {
                        const uint32_t mostTries = Load8(TlsSlot(ctx, tls::kAiGlobals) + 5) != 0 ? kMostTriesFast : kMostTries;
                        if (int32_t(int16_t(tries)) >= int32_t(mostTries))
                        {
                            isOutOfTries = true;
                            break;
                        }
                        Call(ctx, base, place_find_view, actorHandle, choice, place);
                        tries = uint32_t(int16_t(tries)) + 1;
                    }
                    isAllowed = Call(ctx, base, ai_event_is_allowed, actorHandle, choice, place);
                }
                const double pointsNow = Real(place + 92);
                if (pointsNow == most)
                {
                    isFound = isFound || True(isAllowed);
                    left = int16_t(uint32_t(left) - 1);
                    if (left == 0 && !isFound)
                        break;  // all of the best ones are bad: look for the next best
                }
                if (True(isAllowed))
                {
                    const double sum = Single(Real(place + 88) + pointsNow);
                    if (best == -1 || sum > bestPoints)
                    {
                        best = which;
                        bestPoints = sum;
                    }
                }
            }
            if (isOutOfTries || isFound)
                return;
        }
    };

    if (count == 0)
    {
        Call(ctx, base, actor_recent_values_reset, actorHandle);
    }
    else
    {
        MeasureFromEnemy();
        // And the direction to the middle of the enemy
        if (Load8(choice + kHasEnemy) != 0 && Load8(choice + kWantsDirection) != 0)
        {
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t place = Place(i), direction = place + 64;
                for (uint32_t k = 0; k < 12; k += 4)
                    StoreFloat(direction + k, Single(Real(place + 12 + k) - Real(enemyPlace + k)));
                const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
                const double length = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
                if (std::fabs(length) < Real(kAlmostNothing))
                    continue;
                const double scale = Single(one / length);
                StoreFloat(direction, Single(scale * x));
                StoreFloat(direction + 4, Single(scale * y));
                StoreFloat(direction + 8, Single(scale * z));
            }
        }
        bool isNear = false;
        bool isFar = false;
        MeasureFromSelf(isNear, isFar);

        // For how long has nothing been in reach? (Then the character stands where there are no ways)
        bool isLost = !isNear && !isFar && Load8(choice + kIsHurried) == 0 && Load8(actor + 896) == 0;
        if (isLost && True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
            isLost = Load8(isSearchedAt) != 0 && count > 0 && Short(search + 178) < 30;
        Store16(actor + 2054, isLost ? uint32_t(Load16(actor + 2054)) + 1 : 0);

        if (Load8(choice + 21) != 0 && !isNear)
        {
            // Any place is better than none
            Store8(isSearchedAt, 0);
            const uint32_t which = NextRandomBelow(TlsSlot(ctx, kRandomSeed), count);
            Call(ctx, base, actor_recent_values_reset, actorHandle);
            if (True(Call(ctx, base, firing_position_evaluate, actorHandle, choice, Place(int16_t(which)))))
                best = int16_t(which);
        }
        else
        {
            TakeBest();
        }
    }

    if (best != -1)
    {
        const uint32_t place = Place(best);
        if (chosenAt != 0)
            Call(ctx, base, memory_copy, chosenAt, place, kPlaceBytes);
        number = Load32(place + 4);
        if (ownerAt != 0)
        {
            uint32_t owner = kNone;
            if (number != Load32(kNobody))
            {
                // Does somebody else have it already?
                const uint32_t owners = TlsSlot(ctx, tls::kActorFiringPositions);
                Store32(local, kNone);
                if (const uint32_t entry = Call(ctx, base, keyed_table_find, owners, number))
                    Call(ctx, base, memory_copy, local, entry + 12, Load32(owners + 40));
                owner = Load32(local);
            }
            Store32(ownerAt, owner == actorHandle ? kNone : owner);
        }
        if ((Load8(place + 96) != 0 && Load8(choice + 95) != 0) || Load8(place + 97) != 0)
        {
            // It stands behind a corner there, so the way ends in a certain manner
            if (Load8(isSearchedAt) == 0)
            {
                Call(ctx, base, actor_get_path_settings, actorHandle, settings);
                Call(ctx, base, path_search_prepare, settings, search, 0u, 0u, 0u, 0u);
                Store8(isSearchedAt, 1);
            }
            Call(ctx, base, memory_copy, search + 0x30000 - 32534, choice + 2014, 242u);
        }
    }

    // The enemy can be shot from none of the places, or there is no place: have another look at them
    const uint32_t enemy = Load32(choice + kEnemy);
    if (Load8(choice + kHasEnemy) != 0 && enemy != kNone)
    {
        const int32_t awareness = int32_t(uint32_t(Load8(Known(ctx, enemy) + 30)) << 28) >> 28;  // the lower half of a byte, with sign
        const bool mustLook = !isEnemyInReach && Load8(choice + 23) == 0 && awareness <= 1;
        if (mustLook || (Load16(choice) == 0 && best == -1))
            Call(ctx, base, actor_prop_set_next_look, actorHandle, enemy, 1u, 1u);
    }
    return number;
})

// Gives an AI character a new goal to go to.
//   In:  r3 the character; r4 the goal (see destination_is_same below), 104 bytes; r5 a search for a way that somebody has begun, or 0
//   Out: r3 (bool) it has a way, or needs none
// (name unconfirmed)
H3_REPLACE_INT(8211EBA8, actor_set_destination, {
    constexpr uint32_t kGoal = 1724, kGoalBytes = 104, kFloats = 4, kFlies = 5;
    const uint32_t actorHandle = ctx.r3.u32, goal = ctx.r4.u32, actor = Actor(ctx, actorHandle), own = actor + kGoal;
    uint32_t search = ctx.r5.u32;
    uint32_t isNew = 0;
    if (!True(Call(ctx, base, destination_is_same, own, actorHandle, goal)))
    {
        // Forget everything about the old one
        Store8(actor + 1836, 0);
        Store32(actor + 1892, kNone);
        for (const uint32_t at : {1896u, 2012u, 2014u, 1828u})
            Store16(actor + at, 0);
        Call(ctx, base, destination_initialize, own);
        if (search != 0)
            Copy(actor + 2012, search + 120, 28);  // how the search has gone so far
        if (Load8(actor + 825) != 0)
            Store16(actor + 2142, 0);

        // One that floats or flies needs a goal in the air
        const uint32_t unit = Data(ctx, Load32(actor + 20)), moves = Load32(unit + uint32_t(Short(unit + 358)));
        if ((moves == kFloats || moves == kFlies) && True(Call(ctx, base, target_kind_is_allowed, goal)))
            Call(ctx, base, actor_wish_go_to_goal, goal, actorHandle);
        Call(ctx, base, memory_copy, own, goal, kGoalBytes);
        isNew = 1;
    }
    else if (Short(actor + 2012) > 0)
    {
        search = 0;
    }
    Store8(actor + 2580, 0);
    Copy(actor + 2584, kZeroVector, 12);
    return Call(ctx, base, creature_find_way_and_tell, actorHandle, isNew, search);
})

// Are two goals the same, so that a character can go on as before?
//   In:  r3 the old goal {(2 bytes) kind, +2 (2 bytes) bits, +4 a place, or whom to follow, .., +20 which piece of ground, +24 to +40
//        exact values, +44 a direction, +56 and +64 what to do there}; r4 the character; r5 the new one
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8211ED38, destination_is_same, {
    enum { kNoGoal, kPlace, kPlaceInAir, kThing, kSomebody };
    constexpr uint32_t kHasTask = 8, kSamePlace = 0x82058714;  // a bit; 0.01
    const uint32_t old = ctx.r3.u32, actorHandle = ctx.r4.u32, fresh = ctx.r5.u32;
    // The kind, the bits, and the exact values must be the same. The direction may differ by almost nothing
    const int32_t kind = Short(old);
    if (Load16(old) != Load16(fresh) || Load16(old + 2) != Load16(fresh + 2) || Load32(old + 24) != Load32(fresh + 24))
        return 0u;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t at = 28; at <= 40; at += 4)
        if (Differs(old, fresh, at))
            return 0u;
    for (uint32_t at = 44; at <= 52; at += 4)
        if (!(std::fabs(Single(Real(old + at) - Real(fresh + at))) < Real(kAlmostNothing)))
            return 0u;
    // What to do there must be the same, too
    if ((Load16(old + 2) & kHasTask) != 0 &&
        (Load32(old + 56) != Load32(fresh + 56) || Load32(old + 64) != Load32(fresh + 64)))
        return 0u;

    switch (kind)
    {
        case kPlace:
            if (Load32(old + 20) != Load32(fresh + 20))
                return 0u;  // on another piece of ground
            [[fallthrough]];
        case kPlaceInAir:
            Call(ctx, base, ai_point_distance_squared, old + 4, fresh + 4);
            return ctx.f1.f64 > Real(kSamePlace) ? 0u : 1u;
        case kThing:
            return Load32(old + 4) == Load32(fresh + 4) ? 1u : 0u;
        case kSomebody:
        {
            // They move: is the place where the way ends still near enough to where they are?
            const uint32_t target = Load32(old + 4);
            if (target != Load32(fresh + 4))
                return 0u;
            if (target == kNone)
                return 1u;
            // Where the way ends (from +1856 on), and where the target is
            const uint32_t actor = Actor(ctx, actorHandle), state = Call(ctx, base, prop_reference_get_state, target);
            Call(ctx, base, target_find_way_place, actorHandle, target);
            if (Load8(actor + 825) != 0)
            {
                Call(ctx, base, ai_point_distance_squared_to_position, actor + 1856, state + 16);
            }
            else
            {
                if (Load16(actor + 1868) != Load16(state + 88) || Load16(actor + 1884) != Load16(state + 72) ||
                    Load16(actor + 1886) != Load16(state + 74))
                    return 0u;
                Call(ctx, base, ai_point_distance_squared, actor + 1856, state + 76);
            }
            return Single(std::sqrt(ctx.f1.f64)) > Real(old + 36) ? 0u : 1u;
        }
        default:
            return 0u;
    }
})

// Looks after the connections to the other consoles of a game, once in a while: who should be connected, who is, and what changed. How
// urgently each connection is wanted decides whether it is begun, and how much is sent over it.
//   In:  r3 the connections {.., +20 four who may want one, 8 bytes each, .., +56 32 connections of 4328 bytes, .., +138761 (byte) all
//        are wanted}; r4 where to put (byte) whether something changed for every one of them
//   Out: r3 (byte) whether something changed
// (name unconfirmed)
H3_REPLACE_INT(82125E10, connections_update, {
    constexpr uint32_t kCount = 32, kFirst = 56, kBytes = 4328, kAskers = 20, kIsReady = 5, kAllWanted = 0x20000 + 7689;
    constexpr uint32_t kWindow = 0x100000;  // "connection disconnected"
    constexpr uint32_t kLinkBytes = 1592, kLinkIsUp = 2, kLinkIsGood = 2;
    // Of one connection
    constexpr uint32_t kState = 2672, kWhoAsks = 2681, kIsWanted = 4076, kLevel1 = 4077, kIsOpen = 4078, kIsActive = 4079;
    constexpr uint32_t kLevel2 = 4081, kLevel3 = 4082, kWasTold = 4233, kTries = 4056;
    const uint32_t all = ctx.r3.u32, out = ctx.r4.u32, allWanted = Load8(all + kAllWanted);
    bool haveAllChanged = true;
    bool hasChanged = false;
    bool changedLevel3 = false;
    bool mustRestart = false;
    bool canRest = allWanted == 0;

    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t connection = all + kFirst + i * kBytes;
        if (Load32(connection + kState) == 0)
            continue;  // not in use

        // How much is it wanted? The one who wants it most decides
        int32_t wish = 0;
        for (uint32_t k = 0; k < 4; ++k)
        {
            if ((uint32_t(Load8(connection + kWhoAsks)) & 1u << k) == 0)
                continue;
            const uint32_t asker = Load32(all + kAskers + 8 * k);
            wish = std::max(wish, int32_t(CallMethod(ctx, base, asker, 4, i)));
        }
        const uint32_t level1 = wish >= 1 ? 1 : 0, level2 = wish >= 2 ? 1 : 0, level3 = wish >= 3 ? 1 : 0;
        const bool isWanted = allWanted != 0 && !(level2 != 0 && level3 == 0);
        if (!isWanted)
            canRest = true;

        bool changed = false;
        uint32_t wasOpen = 0;
        if (Load8(connection + kIsWanted) != 0)
        {
            wasOpen = Load8(connection + kIsOpen);
            // All is as it should be if it is ready, and what we know about it is still true
            const uint32_t state = Load32(connection + 2572), channel = Load32(connection + 2556);
            const bool isFine = isWanted && state == kIsReady && (channel != 0 ? 1u : 0u) == wasOpen &&
                (channel != 0 && Load8(channel + 48) != 0 ? 1u : 0u) == Load8(connection + kIsActive);
            if (!isFine)
            {
                // It was open and is no longer: note that it failed, and begin anew
                if (state != kIsReady && Load8(kNetworkSettings + 4289) == 0 && Load8(connection + kIsWanted) != 0 &&
                    Load8(connection + kIsOpen) != 0)
                    Call(ctx, base, connection_note_results, all, i, 1u);
                if (Load8(connection + kIsOpen) != 0)
                {
                    Store32(connection + 4032, 0);
                    Store32(connection + 4036, 0);
                    Store32(connection + 4040, kWindow);
                    Store32(connection + 4044, 0);
                    Store32(connection + 4048, 0);
                    Store32(connection + kTries, Load32(connection + kTries) + 1);
                }
                changed = true;
                Store8(connection + kIsWanted, 0);
            }
        }
        if (Load32(connection + 2572) == kIsReady && isWanted && Load8(connection + kIsWanted) == 0)
        {
            // It is ready now
            Call(ctx, base, connection_begin_measuring, all, i);
            changed = true;
        }
        if (Load8(connection + kIsWanted) != 0)
        {
            if (wasOpen == 0 && Load8(connection + kIsOpen) != 0)
                mustRestart = true;
            if (Load8(connection + kLevel1) != level1)
            {
                const bool isOpen = Load8(connection + kIsOpen) != 0;
                Store8(connection + kLevel1, level1);
                if (!isOpen)
                    changed = true;
            }
            if (Load8(connection + kLevel2) != level2 || Load8(connection + kLevel3) != level3)
            {
                if (Load8(connection + kLevel3) != level3)
                    changedLevel3 = true;
                changed = true;
                Store8(connection + kLevel2, level2);
                Store8(connection + kLevel3, level3);
                Store8(connection + kWasTold, 0);
            }
        }
        if (changed)
            hasChanged = true;
        else
            haveAllChanged = false;
    }

    // Somebody isn't connected: look around more often
    if (canRest && Load8(kVoices + 953) != 0)
    {
        Store32(kVoices + 8, 15);
        Store32(kVoices + 12, 15);
    }

    if (mustRestart)
    {
        // A connection has just been opened, so all others get new measurements. Is one of our three links up, but not good yet?
        bool isWeak = false;
        for (uint32_t k = 0; k < 3 && !isWeak; ++k)
        {
            const uint32_t which = Load32(all + 24 + 8 * k);
            if (which == kNone)
                continue;
            const uint32_t link = kSystemSessionTasks + which * kLinkBytes;
            isWeak = Load32(link + 8) == kLinkIsUp && (Load32(link + 16) & kLinkIsGood) == 0;
        }
        for (uint32_t i = 0; i < kCount; ++i)
        {
            const uint32_t connection = all + kFirst + i * kBytes;
            if (Load32(connection + kState) == 0 || Load8(connection + kIsWanted) == 0 || Load8(connection + kIsOpen) == 0)
                continue;
            const uint32_t first = isWeak ? 4311 : 4309;  // which of four notes: weak or not, active or not
            Store8(connection + first + (Load8(connection + kIsActive) != 0 ? 0 : 1), 1);
        }
    }
    if (changedLevel3)
    {
        for (uint32_t i = 0; i < kCount; ++i)
        {
            const uint32_t connection = all + kFirst + i * kBytes;
            if (Load32(connection + kState) != 0 && Load8(connection + kIsWanted) != 0 && Load8(connection + kIsOpen) != 0 &&
                Load8(connection + kLevel2) != 0)
                Store8(connection + kWasTold, 0);
        }
    }
    Store8(out, haveAllChanged ? 1 : 0);
    return hasChanged ? 1u : 0u;
})

// Moves everything on that goes by real time and not by ticks: effects of the players' screens, numbers of scripts, the light.
//   In:  f1 how much time has passed, in seconds
//   Out: r3 is what the last function left, or as it came when no time has passed
// (name unconfirmed)
H3_REPLACE_INT(82126B38, game_time_update_effects, {
    constexpr uint32_t kUpdaterBytes = 64, kUpdaterCount = 4;
    constexpr uint32_t kMustUpdate = 63541;  // slots; a byte of the game's state
    const double seconds = ctx.f1.f64;
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // While time stands still nothing moves on
    if (seconds > Real(kZero))
    {
        for (uint32_t i = 0; i < kUpdaterCount; ++i)
        {
            const uint32_t update = Load32(kAttachmentKinds + i * kUpdaterBytes + 36);
            ctx.f1.f64 = seconds;
            if (update != 0)
                CallIndirect(ctx, base, update);
        }
        ctx.f1.f64 = seconds;
        Call(ctx, base, sounds_update);
        ctx.f1.f64 = seconds;
        Call(ctx, base, script_interpolators_step);
        ctx.f1.f64 = seconds;
        result = Call(ctx, base, widget_blend_step, TlsSlot(ctx, tls::kScriptedExposure));
    }

    // These are noted in any case
    StoreFloat(kEffectTime, Single(Real(kEffectTime) + seconds));
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 48, seconds);
    Store8(TlsSlot(ctx, kGame) + kMustUpdate, 0);
    return result;
})

// Moves all antennas on by one step.
//   In:  nothing
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(82126C18, antennas_update, {
    constexpr uint32_t kAntennaBytes = 100, kStep = 0x827C6058;  // slot; how much time has passed
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t antennas = TlsSlot(ctx, tls::kAntennas);
    for (uint32_t handle = Call(ctx, base, data_next_handle, antennas, kNone); handle != kNone; handle = NextHandle(ctx, base, antennas,
        handle))
    {
        const uint32_t antenna = Element(antennas, handle, kAntennaBytes);
        if (Load8(antenna + 4) != 0 || Load32(antenna + 12) == 0)
            continue;  // it stands still, or belongs to nothing
        ctx.f1.f64 = Real(kStep);
        Call(ctx, base, antenna_update, antenna, TagData(Load32(antenna + 8)));
    }
    return kNone;
})

// Moves the cameras of all players at this console on.
//   In:  f1 how much time has passed, in seconds
//   Out: r3 is what the last camera's function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8212A3A8, directors_update, {
    constexpr uint32_t kMostAtOnce = 0x8203AA44;  // 1/15 of a second
    constexpr uint32_t kDirectorBytes = 352, kPlayersHere = 4;  // slots
    ppc::FlushModeOff flushModeOff(ctx);
    double seconds = ctx.f1.f64;
    if (seconds > Real(kMostAtOnce))
        seconds = Real(kMostAtOnce);
    const uint32_t directors = TlsSlot(ctx, tls::kDirectors);
    const double zero = Real(kZero);

    // How long it is until 0, which can come from both sides
    StoreFloat(directors + 1456, seconds);
    const double left = Real(directors + 1460);
    if (left > zero)
    {
        const double next = Single(left - seconds);
        StoreFloat(directors + 1460, next < zero ? zero : next);
    }
    else if (left < zero)
    {
        const double next = Single(left + seconds);
        StoreFloat(directors + 1460, next < zero ? next : zero);
    }

    uint32_t result = ctx.r3.u32;
    for (uint32_t i = 0; i < kPlayersHere; ++i)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + 4 * i) == kNone)
            continue;  // nobody plays there
        const uint32_t director = TlsSlot(ctx, tls::kDirectors) + i * kDirectorBytes;
        ctx.f1.f64 = seconds;
        result = CallMethod(ctx, base, director, 4);
    }
    return result;
})
