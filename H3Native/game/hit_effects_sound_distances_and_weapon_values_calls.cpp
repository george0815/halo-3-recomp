// Sounds and effects around the player: which sound and effect belong to a hit on a material, what is drawn of the effects, how far away a sound is
// and how loud its kind is now. Also removing objects, creatures that notice something, and the values that weapons give to their displays.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_sound.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E9B88, unit_get_function_value);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F67E8, any_user_is_within);
H3_GAME_FUNCTION(820F6900, material_effects_find_material);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820FB278, actor_hear_news);
H3_GAME_FUNCTION(820FB958, clump_find_prop_of);
H3_GAME_FUNCTION(820FC768, object_root_has_flag_40);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(820FCA20, object_name_forget);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FCC10, object_delete_simulation_entity);
H3_GAME_FUNCTION(820FCCF8, object_scripting_forget);
H3_GAME_FUNCTION(821009F0, weapon_get_function_value);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(821795A8, particles_submit_all);
H3_GAME_FUNCTION(82179708, trails_submit_all);
H3_GAME_FUNCTION(821797E0, beams_submit_all);
H3_GAME_FUNCTION(82180980, particle_system_draw);  // effect_place_move_parts
H3_GAME_FUNCTION(821CFE70, map_variant_object_is_deleted);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8220C620, game_engine_object_is_assault_bomb);
H3_GAME_FUNCTION(82223638, ai_allegiance_break);
H3_GAME_FUNCTION(82239590, effect_draw_light_spots);
H3_GAME_FUNCTION(8223CC98, shared_bit_set);
H3_GAME_FUNCTION(8225A7D0, physics_wake_objects_in_box);
H3_GAME_FUNCTION(8225AC50, object_get_box);
H3_GAME_FUNCTION(8225E4C0, global_material_find_effect);
H3_GAME_FUNCTION(822744E0, clean_up_forget_object);
H3_GAME_FUNCTION(822A2C28, bomb_get_arming_share);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(823208C8, object_type_slot_forget);
H3_GAME_FUNCTION(8234BC18, weapon_trigger_get_charge_fraction);
H3_GAME_FUNCTION(8234C410, weapon_barrel_may_fire_now);
H3_GAME_FUNCTION(82351268, weapon_get_age);  // vehicle_camouflage_get
H3_GAME_FUNCTION(8251BB48, actor_has_line_of_sight);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // The list of the players' ears and other states of the sounds
    constexpr uint32_t kListenerSize = 80, kListeners = 172, kListenerPlace = 52;
    uint32_t ListenerAt(uint32_t user) { return Load32(kSoundSystem) + user * kListenerSize + kListeners; }
}

// Finds which sound and which effect belong to something that hits or moves over a material: steps, wheels, bullet shells. Far away from all players
// nothing is looked up.
//   In:  r3 (bool) also far away; r4 place; r5 the thing's own list (tag), or -1; r6 list for all things; r7 material; r8 (bool) use the material of
//        the ground at that place; r9 what happens; r10 how strongly, 0 to .., or -1; the ninth value: where to put seven tags
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F64D0, material_hit_find_effects, {
    constexpr uint32_t kForty = 0x8202A318, kFifteen = 0x82022BBC, kSeventy = 0x820009A4, kTwenty = 0x82032900, kTen = 0x82022850;
    constexpr uint32_t kMaterialSize = 368, kResults = 7;
    enum : uint32_t { kFirstOfPair = 13, kSecondOfPair = 14 };  // two things that happen, which belong together
    const uint32_t anywhere = ctx.r3.u32, place = ctx.r4.u32, ownList = ctx.r5.u32, commonList = ctx.r6.u32, usesGround = ctx.r8.u32;
    const uint32_t what = ctx.r9.u32, strength = ctx.r10.u32, out = Load32(ctx.r1.u32 + 84);
    uint32_t materialIndex = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    // Nothing found yet
    for (uint32_t i = 0; i < kResults; ++i)
        Store32(out + i * 4, kNone);

    if (!True(anywhere))
    {
        // Each kind can be noticed from another distance
        uint32_t distance = kTen;
        if (what == 12)
            distance = kForty;
        else if (what == kFirstOfPair || what == kSecondOfPair)
            distance = kFifteen;
        else if (what == 15 || what == 17)
            distance = kSeventy;
        else if (what == 11 || what == 16 || (what >= 18 && what <= 22))
            distance = kTwenty;
        ctx.f1.f64 = Real(distance);
        if (!True(Call(ctx, base, any_user_is_within, place)))
            return ctx.r3.u32;
    }
    // What is the ground made of there?
    if (True(usesGround))
        materialIndex = Load16(Call(ctx, base, point_get_ground_material, frame.Address(0), materialIndex, place));
    const int32_t index = int16_t(materialIndex);
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t material = index >= 0 && index < int32_t(Load32(globals + 380)) ? Load32(globals + 384) + uint32_t(index) * kMaterialSize : 0;

    // The thing's own list comes first, then the one for all things. The first of the pair makes the same effect as the second one
    const uint32_t effectOf = what == kFirstOfPair ? kSecondOfPair : what;
    uint32_t effect = 0;
    uint32_t sound = 0;
    if (ownList != kNone)
    {
        effect = Call(ctx, base, material_effects_find_material, ownList, effectOf, 0u, materialIndex);
        sound = Call(ctx, base, material_effects_find_material, ownList, what, 1u, materialIndex);
    }
    if (effect == 0)
        effect = Call(ctx, base, global_material_find_effect, commonList, effectOf, 0u, materialIndex);
    if (sound == 0)
        sound = Call(ctx, base, global_material_find_effect, commonList, what, 1u, materialIndex);

    // An entry of a list {.., +12 tag, .., +28 another tag, .., +38 (bool) the material has its own one for each strength}
    const bool isOfPair = int32_t(what) >= int32_t(kFirstOfPair) && int32_t(what) <= int32_t(kSecondOfPair);
    const auto OfStrength = [&](uint32_t list) { return Load32(material + strength * 16 + list); };
    if (effect != 0)
    {
        if (Load8(effect + 38) == 1 && strength != kNone)
            Store32(out + 4, isOfPair ? Load32(material + 124) : OfStrength(76));
        const uint32_t second = Load32(effect + 28);
        Store32(out, Load32(effect + 12));
        Store32(out + 8, second);
    }
    if (sound != 0)
    {
        if (Load8(sound + 38) == 1 && strength != kNone)
            Store32(out + 16, isOfPair ? Load32(material + (what == kFirstOfPair ? 268 : 252)) : OfStrength(204));
        const uint32_t second = Load32(sound + 28);
        Store32(out + 12, Load32(sound + 12));
        Store32(out + 20, second);
    }
    // The last one always comes from the material itself
    if (material != 0 && strength != kNone)
        Store32(out + 24, OfStrength(300));
    return ctx.r3.u32;
})

// Draws the effects: contrails, light volumes, beams and particles, in one of two passes.
//   In:  r3 for which player's view; r4 pass, 0 or 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F76E0, effects_draw, {
    constexpr uint32_t kEffectSize = 156, kSystemSize = 88;
    constexpr uint32_t kVisibleSize = 2564, kVisibleCount = 2560;
    constexpr uint32_t kDoesNotDraw = 1u << 1 | 1u << 2 | 1u << 5;
    const uint32_t view = ctx.r3.u32, pass = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, rasterizer_set_depth_mode, pass != 0 ? 1u : 0u);
    if (pass == 1)
    {
        uint32_t effect = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), kNone);
        while (effect != kNone)
        {
            if ((Load32(TlsElement(ctx, tls::kEffects, effect, kEffectSize) + 4) & kDoesNotDraw) == 0)
                Call(ctx, base, effect_draw_light_spots, effect, view);
            // The handle of the next one: its place in the table and the number that stands there
            const uint32_t table = TlsSlot(ctx, tls::kEffects), next = Call(ctx, base, data_next_index, table, (effect + 1) & 0xFFFF);
            effect = next == kNone ? kNone : uint32_t(Load16(Load32(table + 68) + next * Load32(table + 36))) << 16 | next;
        }
    }
    // What isn't drawn on its own is collected first
    Call(ctx, base, particles_submit_all, view, pass);
    Call(ctx, base, trails_submit_all, view, pass);
    Call(ctx, base, beams_submit_all, view, pass);
    // Then those particles that a camera sees, a list for each pass
    const uint32_t visible = kParticlesToDraw + pass * kVisibleSize;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(visible + kVisibleCount)); ++i)
    {
        const uint32_t entry = visible + i * 8;
        Call(ctx, base, particle_system_draw, TlsElement(ctx, tls::kParticleSystems, Load32(entry), kSystemSize), view,
            uint32_t(Load8(entry + 4)), pass);
    }
    return ctx.r3.u32;
})

// Tells how far a sound is away from a player's ears. Sounds don't always come from one point; it can also be a line, such as a waterfall.
//   In:  r3 player's place at this console; r4 where the sound is {.., +2 its shape, +3 kind in the upper half, .., +12 place, +24 rotation, ..,
//        +56 length}
//   Out: f1 = the distance times itself; for a sound that is given in relation to the player the distance itself; 0 if it is everywhere
// (name unconfirmed)
H3_REPLACE_FLOAT(820F8E38, sound_get_distance, {
    constexpr uint32_t kInWorld = 1, kLineBetweenEnds = 1;  // a kind (0: everywhere, above 1: in relation to the player); a shape
    constexpr uint32_t kShort = 0x8203AA78;                 // 0.001
    const uint32_t user = ctx.r3.u32, source = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // Kinds with the highest bit set have places too: the comparisons below are without sign
    const uint32_t kind = uint32_t(int8_t(Load8(source + 3)) >> 4), shape = uint32_t(int32_t(int8_t(Load8(source + 2))));

    const Vector place = ReadVector(source + 12);
    if (kind < kInWorld)
        return Real(kZero);
    if (kind != kInWorld)
        return Single(std::sqrt(Single(place.z * place.z + Single(place.x * place.x + Single(place.y * place.y)))));
    const uint32_t ears = ListenerAt(user) + kListenerPlace;
    if (shape < kLineBetweenEnds)
    {
        const Vector at = ReadVector(ears);
        const double y = Single(at.y - place.y), z = Single(at.z - place.z), x = Single(at.x - place.x);
        return Single(x * x + Single(z * z + Single(y * y)));
    }

    // A line that begins at the place and goes up, as the source is turned
    const uint32_t line = frame.Address(0), matrix = frame.Address(16);
    Call(ctx, base, matrix3x3_from_quaternion, matrix, source + 24);
    const Vector up = ReadVector(matrix + 24);
    const double length = Real(source + 56);
    if (shape == kLineBetweenEnds)
    {
        // It can only be heard beside the line, not beyond its ends
        if (length < Real(kShort))
            return Real(kLargest);
        const Vector at = ReadVector(ears);
        const double x = Single(at.x - place.x), y = Single(at.y - place.y), z = Single(at.z - place.z);
        const double part = Single(Single(up.x * x + Single(up.z * z + Single(up.y * y))) / length);
        if (part < Real(kZero) || part > Real(kOne))
            return Real(kLargest);
    }
    WriteVector(line, {Single(up.x * length), Single(up.y * length), Single(up.z * length)});
    Call(ctx, base, point_segment_distance_squared, ears, source + 12, line);
    return ctx.f1.f64;
})

// Works out how much louder a kind of sound has to be now. All sounds can be in a mode, for example while somebody talks in a film. Then kinds get
// louder or quieter, each after its own time.
//   In:  r3 kind of sound
//   Out: r3 = how much louder, a fraction (its bits)
// (name unconfirmed)
H3_REPLACE_INT(820F9810, sound_class_get_gain, {
    constexpr uint32_t kStateSize = 68, kGains = 5, kShort = 0x8203AA78;  // .., .., .., 0.001
    constexpr uint32_t kModeNow = 640, kSecondsNow = 644, kModeBefore = 648, kSecondsBefore = 652;
    const uint32_t which = ctx.r3.u32, sounds = Load32(kSoundSystem);
    const uint32_t state = TlsSlot(ctx, tls::kSoundClasses) + uint32_t(int32_t(int16_t(which))) * kStateSize;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), shortest = Real(kShort);
    double gain = zero;
    for (uint32_t i = 0; i < kGains; ++i)
        gain = Single(gain + Real(state + 20 + i * 4));
    const auto Answer = [](double value) {
        const float bits = float(value);
        return std::bit_cast<uint32_t>(bits);
    };
    if (Load8(sounds + 159) != 0 || (Load16(state + 60) & 1) != 0)
        return Answer(gain);

    // Each kind has for each mode {how much louder, +4 seconds until it is so, +8 seconds that it stays so, +12 seconds until it is as before}
    const uint32_t modes = Call(ctx, base, sound_class_get, which) + 76;
    const uint32_t before = Load32(sounds + kModeBefore), now = Load32(sounds + kModeNow);
    const auto Between = [](double from, double to, double part) { return Single(Single(to - from) * part + from); };
    if (before != kNone && now == before)
    {
        // The same mode began again
        const uint32_t mode = modes + now * 16;
        const double seconds = Real(sounds + kSecondsNow), rest = Single(seconds - Real(sounds + kSecondsBefore));
        const double louder = Real(mode), toBegin = Real(mode + 4), stays = Real(mode + 8), toEnd = Real(mode + 12);
        if (!(rest > stays))
            return Answer(Single(louder + gain));
        if (toBegin < shortest)
            return Answer(gain);
        const double perSecond = Single(one / toBegin);
        double part = one;
        if (!(toEnd < shortest) && Single(toEnd + stays) > rest)
        {
            // It was already on the way back
            const double done = Single(Single(seconds - rest) + Single(Single(Single(rest - stays) * perSecond) * toEnd));
            if (Single(done * perSecond) < one)
                part = Single(done / toBegin);
        }
        else if (const double done = Single(perSecond * Single(seconds - rest)); done < one)
            part = done;
        return Answer(Single(Between(zero, louder, part) + gain));
    }
    if (before != kNone)
    {
        // The mode before ends ..
        const uint32_t mode = modes + before * 16;
        if (const double toEnd = Real(mode + 12); !(toEnd < shortest))
        {
            double part = Single(Real(sounds + kSecondsBefore) - Single(Real(mode + 8) / toEnd));
            if (!(part > zero))
                part = zero;
            else if (!(part < one))
                part = one;
            gain = Single(Between(Real(mode), zero, part) + gain);
        }
    }
    if (now != kNone)
    {
        // .. and the new one begins
        const uint32_t mode = modes + now * 16;
        if (const double toBegin = Real(mode + 4); !(toBegin < shortest))
        {
            const double part = Single(Real(sounds + kSecondsNow) / toBegin);
            gain = Single(Between(zero, Real(mode), part < one ? part : one) + gain);
        }
    }
    return Answer(gain);
})

// Chooses which of a sound's pitch ranges fits a pitch. The one that it has now is kept as long as it fits.
//   In:  r3 sound {.., +3 how many ranges, .., +6 the first one}; r5 the range that it has now, or -1; f1 pitch
//   Out: r3 = the range, or -1
// (name unconfirmed)
H3_REPLACE_INT(820FA068, sound_choose_pitch_range, {
    constexpr uint32_t kLimitSize = 14, kRangeSize = 12;
    const uint32_t sound = ctx.r3.u32, present = ctx.r5.u32, all = Load32(kSoundTags);
    const double pitch = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = int8_t(Load8(sound + 3)), first = Short(sound + 6);
    const bool usesUpperBits = Load8(kSoundTags + 4) != 0;
    const auto RangeAt = [&](int32_t place) { return Load32(all + 64) + uint32_t(first + place) * kRangeSize; };
    // {.., +2 lowest in the middle, +4 highest in the middle, +6 lowest, +8 highest}
    const auto LimitsOf = [&](uint32_t range) { return Load32(all + 52) + uint32_t(Short(range + 2)) * kLimitSize; };
    const auto Pitch = [](uint32_t at) { return double(float(Short(at))); };
    const auto Fits = [&](uint32_t limits) { return !(pitch < Pitch(limits + 6)) && !(pitch > Pitch(limits + 8)); };
    const auto HasSounds = [&](uint32_t range) { return (Load32(range + 8) >> (usesUpperBits ? 26 : 20) & 0x3F) != 0; };

    // Still right?
    if (const int32_t place = int16_t(present); place != -1 && place < count)
        if (const uint32_t range = RangeAt(place); Fits(LimitsOf(range)) && HasSounds(range))
            return present;

    // Else the first one that fits, or the one that is nearest
    uint32_t nearest = kNone;
    double least = Real(kLargest);
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        const uint32_t range = RangeAt(i);
        if (!HasSounds(range))
            continue;
        const uint32_t limits = LimitsOf(range);
        if (Fits(limits))
            return uint32_t(i);
        const double highest = Pitch(limits + 4);
        const double distance = highest < pitch ? Single(pitch - highest) : Single(Pitch(limits + 2) - pitch);
        if (!(distance < least))
            continue;
        nearest = uint32_t(i);
        least = distance;
    }
    return nearest;
})

// Lets the creatures of a group notice what an object did: a shot, a step, an explosion. If the group knows the object already, only those who
// follow it are asked.
//   In:  r3 group; r4 who did it; r5 object; r6 (bool) only those who can see it; r7 passed on; r8 what happened {how, .., +4 kind, .., +12, +14 and
//        +16 two sides that become enemies, and how}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FB6E8, clump_notice_object, {
    constexpr uint32_t kGroupSize = 264, kGroupTargetSize = 196, kPropSize = 60, kBreaksPeace = 1;
    const uint32_t group = ctx.r3.u32, by = ctx.r4.u32, object = ctx.r5.u32, needsSight = ctx.r6.u32, clusters = ctx.r7.u32, event = ctx.r8.u32;
    const uint32_t groupData = TlsElement(ctx, tls::kClumps, group, kGroupSize), data = Data(ctx, object);
    GuestFrame frame(ctx, base, 112);
    // Friends who have become enemies: that is for all, not for one group
    if (Load16(event) == 0 && Load32(event + 4) == kBreaksPeace)
        return Call(ctx, base, ai_allegiance_break, uint32_t(Short(event + 12)), uint32_t(Short(event + 14)), uint32_t(Load16(event + 16)));

    // The middle of the whole thing, if the object is a part of another one
    const uint32_t origin = frame.Address(0);
    Call(ctx, base, object_get_origin, object, origin);
    uint32_t middle = data + 28;
    if (Load32(data + 16) != kNone)
    {
        uint32_t whole = kNone;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            whole = next;
        middle = Data(ctx, whole) + 28;
    }
    const auto IsActive = [&](uint32_t actor) { return Load8(Actor(ctx, actor) + 9) != 0; };
    const auto Notices = [&](uint32_t actor) {
        return !True(needsSight) || True(Call(ctx, base, actor_has_line_of_sight, actor, by, clusters, origin, middle, event));
    };
    const uint32_t target = Call(ctx, base, clump_find_prop_of, group, object);
    if (target == kNone)
    {
        // Nobody knows it yet: all of them
        for (uint32_t actor = Load32(groupData + 32); actor != kNone;)
        {
            const uint32_t next = Load32(Actor(ctx, actor) + 112);
            if (IsActive(actor) && Notices(actor))
                Call(ctx, base, actor_hear_news, actor, by, object, kNone, event);
            actor = next;
        }
        return ctx.r3.u32;
    }
    const uint32_t targetData = TlsElement(ctx, tls::kProps, target, kGroupTargetSize);
    // (What +46 says isn't known)
    if (Load8(targetData + 46) != 0)
        return ctx.r3.u32;
    // Those who follow it, one after the other
    uint32_t prop = Load32(targetData + 32);
    while (prop != kNone)
    {
        const uint32_t propData = TlsElement(ctx, kProps, prop, kPropSize), actor = Load32(propData + 8);
        ctx.r3.u64 = actor;
        // (Whose it is, is read again after the question whether they see it)
        if (IsActive(actor) && Notices(actor))
            Call(ctx, base, actor_hear_news, Load32(propData + 8), by, object, prop, event);
        prop = Load32(propData + 44);
    }
    return ctx.r3.u32;
})

// Plays the sound of something that flies past a player: a bullet or a rocket.
//   In:  r3 player's place at this console; r4 the player who shot it; r5 sound; r6 where it was; r7 how far and where it flew in this tick; r8 in
//        which part of the level, a byte 255 if not known
//   Out: r3 (bool) the sound plays. It doesn't if this player shot it themselves, or if it doesn't pass near their ears
// (name unconfirmed)
H3_REPLACE_INT(820FC000, projectile_play_flyby_sound, {
    constexpr uint32_t kSeesThroughEyes = 0x3;  // .., .., the first two kinds of cameras
    const uint32_t user = ctx.r3.u32, by = ctx.r4.u32, sound = ctx.r5.u32, from = ctx.r6.u32, way = ctx.r7.u32, cluster = ctx.r8.u32;
    const uint32_t listener = ListenerAt(user);
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    // Nobody listens here
    if (Load8(listener + 10) == 0)
        return 0;
    if ((ShiftBit(Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412)) & kSeesThroughEyes) != 0)
        if (by == (user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4)))
            return 0;
    Call(ctx, base, sound_get_maximum_distance, sound);
    const double farthest = ctx.f1.f64, zero = Real(kZero);
    const Vector ears = ReadVector(listener + kListenerPlace), begin = ReadVector(from), move = ReadVector(way);
    const Vector toEars{Single(ears.x - begin.x), Single(ears.y - begin.y), Single(ears.z - begin.z)};
    const double length = Single(Single(move.y * move.y + Single(move.z * move.z)) + Single(move.x * move.x));

    // The point of the way that is next to the ears, and from there to the ears
    Vector along{zero, zero, zero};
    Vector beside = toEars;
    if (length != zero)
    {
        const double part = Single(Single(move.x * toEars.x + Single(move.z * toEars.z + Single(move.y * toEars.y))) / length);
        along = {Single(move.x * part), Single(move.y * part), Single(move.z * part)};
        beside = {Single(toEars.x - along.x), Single(toEars.y - along.y), Single(toEars.z - along.z)};
    }
    const double passed = Single(move.y * along.y + Single(move.z * along.z + Single(move.x * along.x)));
    // It isn't there yet, or was there before
    if (passed < zero || !(passed < length))
        return 0;
    const double squared = Single(beside.x * beside.x + Single(beside.z * beside.z + Single(beside.y * beside.y)));
    // Too far to be heard
    if (!(squared < Single(farthest * farthest)))
        return 0;

    // The sound comes from the point of the way that is nearest
    const double back = -Single(std::sqrt(squared));
    const uint32_t direction = frame.Address(16), source = frame.Address(32);  // {place, +12 rotation, +28 speed, +40 part of the level}
    Copy(direction, way, 12);
    WriteVector(source, {Single(beside.x * back + ears.x), Single(beside.y * back + ears.y), Single(beside.z * back + ears.z)});
    Call(ctx, base, vector3d_normalize, direction);
    Call(ctx, base, node_rotation_from_direction, source, direction);
    Copy(source + 28, kZeroVector, 12);
    Store32(source + 40, Load8(cluster) == 0xFF ? Load32(listener + 4) : Load32(cluster));
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, sound_start_at_place, sound, source);
    return 1;
})

// Removes an object from the game. All who know it are told: the rules of the game, the physics, films, effects that hang on it. The memory is freed
// later.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FC560, object_delete, {
    constexpr uint32_t kIsBeingDeleted = 0x10, kWakesOthers = 17;             // bits
    constexpr uint32_t kRules = 0x10538, kMultiplayer = 2, kOnDelete = 164;
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    GuestFrame frame(ctx, base, 80);
    // What can be seen: its lights go out first
    if (!True(Call(ctx, base, object_or_parent_is_hidden, object)) && True(Call(ctx, base, object_root_has_flag_40, object)))
        Call(ctx, base, object_update_lights, object, 1u, 0u, 0u, 0u);
    // Only once for each object
    if ((Load8(entry + 2) & kIsBeingDeleted) == 0)
    {
        Call(ctx, base, object_type_slot_forget, object);
        if (True(Call(ctx, base, game_engine_is_running)))
        {
            const uint32_t players = TlsSlot(ctx, tls::kGameEngineGlobals);
            if (EngineOfMatch(ctx) != 0 && Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
            {
                Call(ctx, base, clean_up_forget_object, players + kRules, object);
                const uint32_t rules = Call(ctx, base, multiplayer_engine_get);
                CallMethod(ctx, base, rules, kOnDelete, object);
            }
            Call(ctx, base, map_variant_object_is_deleted, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, object);
        }
        Store8(entry + 2, Load8(entry + 2) | kIsBeingDeleted);
        if ((Load32(data + 172) >> kWakesOthers & 1) != 0 && Load32(data + 160) != kNone)
        {
            // What lay on it has to fall now
            const uint32_t box = frame.Address(0);
            Call(ctx, base, physics_wake_objects_in_box, Call(ctx, base, object_get_box, object, box), box);
        }
    }
    // Out of the lists: the room it was in, its name, its place in the level
    Call(ctx, base, object_refresh_clusters, object);
    Call(ctx, base, object_name_forget, object);
    Store8(data + 155, 0xFF);
    Store16(data + 152, 0xFFFF);
    Store32(data + 148, kNone);
    Call(ctx, base, object_recycling_candidate_set, object, 0u, kNone);
    Call(ctx, base, object_delete_simulation_entity, object);
    Call(ctx, base, object_scripting_forget, object);

    // What waits to be told about objects: this one isn't needed any more
    const uint32_t waiting = TlsSlot(ctx, tls::kObjectMessages);
    const int32_t count = int32_t(Load32(waiting));
    atomics::Barrier();
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t bits = Load32(waiting + 4 + uint32_t(i >> 5) * 4);
        atomics::Barrier();
        if ((bits >> (i & 31) & 1) != 0 && Load32(waiting + 260 + uint32_t(i) * 8) == object)
            Call(ctx, base, shared_bit_set, waiting + 4, uint32_t(i), 0u);
    }
    return ctx.r3.u32;
})

// Gives a value of a weapon by its name: how hot it is, how many shots are left, whether it fires. Its display, lights and moving parts use them.
//   In:  r3 weapon; r4 name; r5 passed on; r6 where to put the value, 0 to 1; r7 where to put a (bool): it is more than 0; r8 passed on
//   Out: r3 (bool) weapons have such a value
H3_REPLACE_INT(821009F0, weapon_get_function_value, {
    // The game's own names
    enum : uint32_t
    {
        kReady = names::kReady,
        kOverheated = names::kOverheated,
        kPower = names::kPower,
        kActiveCamouflage = names::kActiveCamouflage,
        kFlashlightIntensity = names::kFlashlightIntensity,
        kHeat = names::kHeat,
        kTurnedOn = names::kTurnedOn,
        kTurningOn = names::kTurningOn,
        kIllumination = names::kIllumination,
        kPrimaryAmmunition = names::kPrimaryAmmunition,
        kPrimaryAmmunitionOnes = names::kPrimaryAmmunitionOnes,
        kPrimaryAmmunitionTens = names::kPrimaryAmmunitionTens,
        kSecondaryAmmunition = names::kSecondaryAmmunition,
        kPrimaryEjectionPort = names::kPrimaryEjectionPort,
        kSecondaryEjectionPort = names::kSecondaryEjectionPort,
        kPrimaryRateOfFire = names::kPrimaryRateOfFire,
        kSecondaryRateOfFire = names::kSecondaryRateOfFire,
        kPrimaryFiring = names::kPrimaryFiring,
        kSecondaryFiring = names::kSecondaryFiring,
        kPrimaryCharged = names::kPrimaryCharged,
        kSecondaryCharged = names::kSecondaryCharged,
        kAge = names::kAge,
        kPrimaryTriggerDown = names::kPrimaryTriggerDown,
        kSecondaryTriggerDown = names::kSecondaryTriggerDown,
        kPrimaryBarrelFiring = names::kPrimaryBarrelFiring,
        kSecondaryBarrelFiring = names::kSecondaryBarrelFiring,
        kPrimaryBarrelFiringSingle = names::kPrimaryBarrelFiringSingle,
        kPrimaryBarrelFiringDualLeft = names::kPrimaryBarrelFiringDualLeft,
        kPrimaryBarrelFiringDualRight = names::kPrimaryBarrelFiringDualRight,
        kIntegratedLightPower = names::kIntegratedLightPower,
        kWeaponBatteryEmpty = names::kWeaponBatteryEmpty,
        kBarrelSpin = names::kBarrelSpin,
        kBarrelSpinRate = names::kBarrelSpinRate,
        kBombArmingAmount = names::kBombArmingAmount,
        kBombIsUnarmed = names::kBombIsUnarmed,
        kBombIsArming = names::kBombIsArming,
        kBombIsArmed = names::kBombIsArmed,
        kWarthogChaingunIllumination = names::kWarthogChaingunIllumination,
        kStowed = names::kStowed
    };
    enum : uint32_t { kLies = 0, kIsHeld = 1, kIsOnBack = 3 };                       // where it is, at +353
    constexpr uint32_t kCarrier = 364, kHeatAt = 396, kIsOverheated = 1, kIsOn = 5;  // .., .., bits at +372
    constexpr uint32_t kMagazineCount = 1092, kMagazines = 1096, kTriggerCount = 1104, kTriggers = 1108, kBarrelCount = 1116;  // in the tag
    constexpr uint32_t kBarrelSize = 52, kIsFiring = 437, kRateOfFire = 452, kEjection = 456, kLight = 460;                    // of the weapon
    constexpr uint32_t kTenth = 0x82022DBC, kPerByte = 0x82039294, kMultiplayer = 2, kAssault = 9;                             // .., 1/255, ..
    const uint32_t weapon = ctx.r3.u32, name = ctx.r4.u32, forWeapon = ctx.r5.u32, out = ctx.r6.u32, isMoreOut = ctx.r7.u32, last = ctx.r8.u32;
    const uint32_t data = Data(ctx, weapon), tag = TagData(Load32(data)), where = Load8(data + 353), carrier = Load32(data + kCarrier);
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t answer = frame.Address(8);
    StoreFloat(answer, zero);

    const auto Bit = [](uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; };
    const auto YesNo = [&](bool isTrue) { return isTrue ? one : zero; };
    const auto Count = [&](uint32_t at) { return int32_t(Load32(tag + at)); };
    const auto OfBarrel = [&](int32_t which, uint32_t at) {
        return which < Count(kBarrelCount) ? Real(data + uint32_t(which) * kBarrelSize + at) : zero;
    };
    // How far the battery is used up, 0 to 1
    const auto Age = [&] {
        Call(ctx, base, weapon_get_age, weapon);
        return ctx.f1.f64;
    };
    // How far a trigger is charged, such as that of the plasma pistol
    const auto Charge = [&](int32_t trigger) {
        Call(ctx, base, weapon_trigger_get_charge_fraction, weapon, uint32_t(trigger));
        return ctx.f1.f64;
    };
    // One digit of the shots that are in the weapon, for numbers on its display: 0.0 to 0.9
    const auto Digit = [&](int32_t divisor) {
        return Count(kMagazineCount) > 0 ? Single(double(float(Short(data + 574) / divisor % 10)) * Real(kTenth)) : zero;
    };
    // How full a magazine is
    const auto Ammunition = [&](int32_t magazine) {
        if (magazine >= Count(kMagazineCount))
            return zero;
        const int32_t most = Short(Load32(tag + kMagazines) + uint32_t(magazine) * 128 + 10);
        return most == 0 ? zero : Single(double(float(Short(data + uint32_t(magazine) * 24 + 574))) / double(float(most)));
    };
    // Everything on it that shines: its barrels, its triggers when charged, and its heat. The brightest one counts
    const auto Illumination = [&] {
        double brightest = zero;
        const auto Add = [&](double light) {
            if (!(brightest > light))
                brightest = light;
        };
        for (int32_t i = 0; i < Count(kBarrelCount); ++i)
            Add(Real(data + uint32_t(i) * kBarrelSize + kLight));
        for (int32_t i = 0; i < Count(kTriggerCount); ++i)
        {
            constexpr uint32_t kIsCharged = 2;
            const uint32_t trigger = Load32(tag + kTriggers) + uint32_t(i) * 144;
            if (Real(trigger + 28) > zero)
                Add(Single(Charge(int16_t(i)) * Real(trigger + 40)));
            if (Load8(data + 540 + uint32_t(i) * 12) == kIsCharged)
                Add(Single(Single(one - Real(trigger + 40)) * Real(data + 408) + Real(trigger + 40)));
        }
        Add(Single(Real(tag + 504) * Real(data + kHeatAt)));
        return brightest;
    };
    // Weapons can be fired with one or with two hands, which makes a difference for the arms that are seen
    const auto BarrelFires = [&] {
        bool fits = true;
        // What the unit has in its right and left hand: +602 and +603 say which of its weapons (from +608 on)
        if (name >= kPrimaryBarrelFiringSingle && where != kLies && carrier != kNone)
        {
            const uint32_t unit = Data(ctx, carrier);
            const auto InHand = [&](uint32_t at) {
                const int32_t place = int8_t(Load8(unit + at));
                return place == -1 ? kNone : Load32(unit + 608 + uint32_t(place) * 4);
            };
            const uint32_t right = InHand(602), left = InHand(603);
            if (name == kPrimaryBarrelFiringSingle)
                fits = left == kNone && right == weapon;
            else if (name == kPrimaryBarrelFiringDualLeft)
                fits = left == weapon && right != kNone;
            else
                fits = left != kNone && right == weapon;
        }
        const int32_t barrel = name == kSecondaryBarrelFiring ? 1 : 0;
        return barrel < Count(kBarrelCount) && fits && Load8(data + uint32_t(barrel) * kBarrelSize + kIsFiring) == 1;
    };
    // The bomb of the game "Assault"
    const uint32_t game = TlsSlot(ctx, kGame);
    const auto IsBomb = [&] {
        // (+390 is the team of a thing in a match, or -1)
        return Load32(game + 16) == kMultiplayer && Load16(data + 390) != 0xFFFF
            && True(Call(ctx, base, game_engine_object_is_assault_bomb, weapon));
    };
    const auto Arming = [&] {
        if (Load32(game + 568) != kAssault)
            return zero;
        Call(ctx, base, bomb_get_arming_share, weapon);
        return ctx.f1.f64;
    };

    double value = zero;
    switch (name)
    {
    case kReady:
        value = YesNo(where == kIsHeld);
        break;
    case kOverheated:
        // From where it is too hot, up to 1
        if (const double limit = Real(tag + 484); Bit(Load16(data + 372), kIsOverheated) && limit != one)
            value = Single(Single(Real(data + kHeatAt) - limit) / Single(one - limit));
        break;
    case kPower:
        // A number that goes slowly to a goal, see the weapon's update
        value = Real(data + 412);
        break;
    case kActiveCamouflage:
        // As invisible as the one who carries it
        if (where != kLies && carrier != kNone)
        {
            Call(ctx, base, unit_get_function_value, carrier, kActiveCamouflage, forWeapon, answer, isMoreOut, last);
            value = Real(answer);
        }
        break;
    case kFlashlightIntensity:
        if (where != kLies && carrier != kNone && where != kIsOnBack && !Bit(Load32(TagData(Load32(Data(ctx, carrier))) + 248), 17))
            value = double(float(Call(ctx, base, object_get_function_value, carrier, kIntegratedLightPower, forWeapon, answer,
                frame.Address(0)) & 0xFF));
        break;
    case kHeat:
        value = Real(data + kHeatAt);
        break;
    case kTurnedOn:
        if (where != kIsOnBack && (where != kIsHeld || Bit(Load16(data + 372), kIsOn)))
            value = YesNo(Age() < one);
        break;
    case kTurningOn:
        if (where == kIsHeld && !Bit(Load16(data + 372), kIsOn))
            value = YesNo(Age() < one);
        break;
    case kIllumination:
        value = Illumination();
        break;
    case kPrimaryAmmunition:
    case kSecondaryAmmunition:
        value = Ammunition(name == kPrimaryAmmunition ? 0 : 1);
        break;
    case kPrimaryAmmunitionOnes:
        value = Digit(1);
        break;
    case kPrimaryAmmunitionTens:
        value = Digit(10);
        break;
    case kPrimaryEjectionPort:
    case kSecondaryEjectionPort:
        value = OfBarrel(name == kPrimaryEjectionPort ? 0 : 1, kEjection);
        break;
    case kPrimaryRateOfFire:
    case kSecondaryRateOfFire:
        value = OfBarrel(name == kPrimaryRateOfFire ? 0 : 1, kRateOfFire);
        break;
    case kPrimaryFiring:
    case kSecondaryFiring:
        // Only right after a shot
        if (int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(data + 616)) <= 1)
            value = OfBarrel(name == kPrimaryFiring ? 0 : 1, kRateOfFire);
        break;
    case kPrimaryCharged:
    case kSecondaryCharged:
        if (const int32_t trigger = name == kPrimaryCharged ? 0 : 1; trigger < Count(kTriggerCount))
            value = Charge(trigger);
        break;
    case kAge:
        value = Age();
        break;
    case kPrimaryTriggerDown:
        if (Bit(Load16(data + 374), 1))
            value = YesNo(True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, 0u, 0u)));
        break;
    case kSecondaryTriggerDown:
        value = YesNo(Bit(Load16(data + 374), 2));
        break;
    case kPrimaryBarrelFiring:
    case kSecondaryBarrelFiring:
    case kPrimaryBarrelFiringSingle:
    case kPrimaryBarrelFiringDualLeft:
    case kPrimaryBarrelFiringDualRight:
        value = YesNo(BarrelFires());
        break;
    case kWeaponBatteryEmpty:
        value = YesNo(!(Age() < one));
        break;
    case kBarrelSpin:
        // Kept as a byte, 255 is as fast as it can
        value = Single(double(float(Load8(data + 381))) * Real(kPerByte));
        break;
    case kBarrelSpinRate:
        value = OfBarrel(0, kRateOfFire);
        break;
    case kBombArmingAmount:
        if (IsBomb())
            value = Arming();
        break;
    case kBombIsUnarmed:
        if (IsBomb())
            value = YesNo(!(Arming() != zero));
        break;
    case kBombIsArming:
        if (IsBomb())
            if (const double amount = Arming(); amount > zero && amount < one)
                value = one;
        break;
    case kBombIsArmed:
        if (IsBomb())
            value = YesNo(Arming() == one);
        break;
    case kWarthogChaingunIllumination:
        // It shines only while the lights of the level don't
        if (Load8(TlsSlot(ctx, tls::kObjectGlobals) + 586) == 0)
            return Call(ctx, base, weapon_get_function_value, weapon, kIllumination, forWeapon, out, isMoreOut);
        break;
    case kStowed:
        value = YesNo(where == kIsOnBack);
        break;
    default:
        return 0;
    }
    // Between 0 and 1, whatever came out
    if (!(value > zero))
        value = zero;
    else if (!(value < one))
        value = one;
    StoreFloat(out, value);
    Store8(isMoreOut, value > zero ? 1 : 0);
    return 1;
})
