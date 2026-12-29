// Hints for new players, when to show one and when it was followed; the places on level parts that a ball touches; effects that begin,
// their messages between consoles and their light spots; how the view and the controllers shake; a body that is held in front of a player;
// and functions of the level scripts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__XNotifyDelayUI);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB1D8, script_thread_get_name);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AB9C0, hs_global_get_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D5BC8, user_first_controller_get);
H3_GAME_FUNCTION(820D80B8, vehicle_is_doing_trick);
H3_GAME_FUNCTION(820F7848, data_array_new_in_range);
H3_GAME_FUNCTION(820F7EF0, particle_system_follow_effect);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(82118B80, player_get_voice_state);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(8212FD70, weapon_get_display_values);
H3_GAME_FUNCTION(82142F48, particle_system_add_place);
H3_GAME_FUNCTION(821461C0, effect_event_add_part);
H3_GAME_FUNCTION(821467F0, light_volume_system_update_place);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219A4A0, text_compare_any_case);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(8219D880, triangle_get_distance);
H3_GAME_FUNCTION(821A2A70, voices_stop_or_restart_all);
H3_GAME_FUNCTION(821BE390, physics_add_level_shapes);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8221F4A0, collector_add_room_surface_kinds);
H3_GAME_FUNCTION(8221F580, material_collect_effects);
H3_GAME_FUNCTION(82224338, user_both_bits_set);
H3_GAME_FUNCTION(82225EB8, unit_is_driving_player_training_vehicle);
H3_GAME_FUNCTION(82227F30, scenario_soft_ceiling_get_enabled);
H3_GAME_FUNCTION(8222CD88, breakable_surface_break);
H3_GAME_FUNCTION(8222F218, mark_new);
H3_GAME_FUNCTION(822349B8, effect_delete);
H3_GAME_FUNCTION(82235450, effect_events_allocate);
H3_GAME_FUNCTION(82236820, particle_system_new_from_record);
H3_GAME_FUNCTION(82236EF8, effect_spawn_contrail);
H3_GAME_FUNCTION(82237650, particle_message_start_system);
H3_GAME_FUNCTION(822379D8, effect_spawn_beam);
H3_GAME_FUNCTION(822382E8, effect_location_update_queue);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8223B868, effect_geometry_sample_new_if_flagged);
H3_GAME_FUNCTION(8223B938, effect_update_light);
H3_GAME_FUNCTION(8223FF48, cinematic_shot_prepare_sounds);
H3_GAME_FUNCTION(822428B8, rotation_get_axis);
H3_GAME_FUNCTION(82242978, arc_cosine_safe);
H3_GAME_FUNCTION(8224D2F0, hs_global_get_value);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(8224E598, script_variable_write_to_game);
H3_GAME_FUNCTION(822B49B0, effect_event_add_particle_system);
H3_GAME_FUNCTION(822B4A98, effect_scale_update);
H3_GAME_FUNCTION(822B4B50, particle_system_update_emitters);
H3_GAME_FUNCTION(822B6C58, effect_event_add_beam);
H3_GAME_FUNCTION(822B6D40, beam_system_update_place);
H3_GAME_FUNCTION(8231D7F8, special_day_get_value);
H3_GAME_FUNCTION(82327440, unit_target_outside_view);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(8234AD70, weapon_has_magnification);
H3_GAME_FUNCTION(8245AA78, lens_flare_submit);
H3_GAME_FUNCTION(824A3B18, hint_enemy_is_near);
H3_GAME_FUNCTION(824A3C20, hint_vehicle_can_be_boarded);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8263B708, havok_body_wake);  // wakes a body of the physics
PPC_EXTERN_FUNC(sub_82677858);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kUserBytes = 532, kPadBytes = 10368, kEffectBytes = 156;

    // {length, direction}: how far apart two places are, squared
    double DistanceSquared(double dx, double dy, double dz)
    {
        return Single(std::fma(dy, dy, Single(std::fma(dx, dx, Single(dz * dz)))));
    }

    // One of the weapons that a unit carries: `at` is where the number of the one in this hand is
    enum : uint32_t { kFirstHand = 602, kOtherHand = 603 };
    uint32_t WeaponIn(uint32_t unit, uint32_t hand)
    {
        const int32_t place = Byte(unit + hand);
        return place == -1 ? kNone : Load32(unit + uint32_t(place + 152) * 4);
    }

    // The part of a list of bits that is above one bit; and the number of the lowest bit, or -1
    uint32_t BitsAbove(uint32_t bits, int32_t bit) { return bit >= 31 ? 0 : bits & ~((2u << bit) - 1); }
    int32_t LowestBit(uint32_t bits) { return bits == 0 ? -1 : std::countr_zero(bits); }

    // One entry of the parts of the level (108 bytes each)
    uint32_t LevelPart(int32_t which) { return Load32(Load32(kScenario) + 24) + uint32_t(which) * 108; }

    // A list on the stack that grows {where its numbers are, +4 how many, +8 for how many there is room, .., its own first room}. If it
    // needed more room, that is given back to the thread's store
    constexpr uint32_t kIsOwnRoom = 0x80000000, kListMemory = 21;
    void EndList(PPCContext& ctx, uint8_t* base, uint32_t list)
    {
        const uint32_t room = Load32(list + 8);
        if ((room & kIsOwnRoom) == 0)
            ReleaseMemory(ctx, base, list, room << 2, kListMemory);
    }

    // Level scripts. A thread's stack: what it runs is noted at +16 {.., +36 the part of the script that is run, .., +48}.
    // Parts of a script: 24 bytes each {.., +4 the kind of its value, +8 the next one, .., +16 the value or the first part inside, +20 the
    // line}
    constexpr uint32_t kThreadBytes = 1316;
    constexpr uint32_t kUnknownText = 0x820400E8;
    enum : int32_t { kIsObjectList = 31, kFirstObjectKind = 65, kLastObjectKind = 71 };
    uint32_t Thread(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kScriptThreads, handle, kThreadBytes); }
    uint32_t ScriptPart(uint32_t handle) { return Load32(Load32(kScriptNodes) + 68) + (handle & 0xFFFF) * 24; }
    uint32_t RunPart(uint32_t thread) { return Load32(thread + uint32_t(Short(thread + 16)) + 36); }
    // The first part inside what a thread runs is the function's name; its arguments follow
    uint32_t FirstArgument(uint32_t thread) { return Load32(ScriptPart(Load32(ScriptPart(RunPart(thread)) + 16)) + 8); }
    // A list of objects is kept as long as something uses it
    void CountListUse(const PPCContext& ctx, uint32_t list, int32_t change)
    {
        const uint32_t uses = TlsElement(ctx, tls::kObjectLists, list, 12) + 4;
        Store16(uses, Load16(uses) + uint32_t(change));
    }

    // Four numbers at once, as the console's vector unit works with them: numbers that are almost 0 count as 0
    struct Four { float n[4]; };
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
    float Times(float a, float b) { const float product = Flushed(a) * Flushed(b); return Flushed(product); }
    float Plus(float a, float b) { const float sum = Flushed(a) + Flushed(b); return Flushed(sum); }
    float Number(uint32_t at) { return float(Real(at)); }
    // The processor reads and writes groups of four only at addresses that divide by 16: it leaves the last 4 bits of others out
    Four LoadFour(uint32_t from)
    {
        const uint32_t at = from & ~15u;
        return {Number(at), Number(at + 4), Number(at + 8), Number(at + 12)};
    }
    void StoreFour(uint32_t to, const Four& v)
    {
        const uint32_t at = to & ~15u;
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(at + i * 4, v.n[i]);
    }
    template <typename Rule>
    Four Each(const Four& a, const Four& b, Rule rule)
    {
        return {rule(a.n[0], b.n[0]), rule(a.n[1], b.n[1]), rule(a.n[2], b.n[2]), rule(a.n[3], b.n[3])};
    }
    Four operator*(const Four& a, const Four& b) { return Each(a, b, Times); }
    Four operator+(const Four& a, const Four& b) { return Each(a, b, Plus); }
    Four operator-(const Four& a, const Four& b) { return Each(a, b, [](float x, float y) { return Plus(x, -y); }); }
    Four operator*(const Four& a, double by) { const float b = float(by); return a * Four{b, b, b, b}; }
    Four Next(const Four& v) { return {v.n[1], v.n[2], v.n[0], v.n[3]}; }      // y, z, x
    Four Previous(const Four& v) { return {v.n[2], v.n[0], v.n[1], v.n[3]}; }  // z, x, y
    double Dot3(const Four& a, const Four& b)
    {
        // The order matters for the last digit: x is added at the end
        const float yz = Plus(Times(a.n[1], b.n[1]), Times(a.n[2], b.n[2]));
        return Plus(Times(a.n[0], b.n[0]), yz);
    }
    double Dot4(const Four& a, const Four& b)
    {
        const float zw = Plus(Times(a.n[2], b.n[2]), Times(a.n[3], b.n[3]));
        return Plus(Times(a.n[0], b.n[0]), Plus(Times(a.n[1], b.n[1]), zw));
    }
    double Root(double value) { return Single(std::sqrt(value)); }
}

// Finds all places on a kind of tag data that a search touches, and tells each of them to what uses it: the user is asked if it knows them
// already; if not, it notes the beginning, gets each place and then the end.
//   In:  r3 the user, with functions of its own; r4 the search; r5 the tag; r6 a number for the search, 16 bits, or -1 for none
// (name unconfirmed)
H3_REPLACE_INT(8221F718, places_of_tag_collect, {
    enum : uint32_t { kFind = 0, kIsKnown = 4, kBegin = 8, kEnd = 12 };  // the user's functions
    constexpr uint32_t kBitsType = 0x8203E4A4;
    constexpr int32_t kMostPlaces = 256;
    const uint32_t user = ctx.r3.u32, search = ctx.r4.u32, tag = ctx.r5.u32, number = ctx.r6.u32;
    const uint32_t caller = ctx.r1.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t found = frame.Address(0);  // {a list of functions, +4 256 bits}
    // Without a number there is nothing to look for. (The original keeps it as 16 bits in the caller's part of the stack)
    Store16(caller + 46, number);
    if (Byte(caller + 46) == -1)
        return ctx.r3.u32;
    const auto Function = [&](uint32_t which) { return Load32(Load32(user) + which); };
    // The user gives a key for this search, by which it knows later that it has the result already
    const uint32_t key = CallIndirect(ctx, base, Function(kFind), user, search, 0u, uint32_t(int32_t(int16_t(number))));
    if (True(CallIndirect(ctx, base, Function(kIsKnown), user, key)))
        return ctx.r3.u32;
    CallIndirect(ctx, base, Function(kBegin), user, key);
    // The search sets one bit for each kind of ground that it touches
    Store32(found, kBitsType);
    for (uint32_t i = 0; i < 8; ++i)
        Store32(found + 4 + i * 4, 0);
    Call(ctx, base, collector_add_room_surface_kinds, found, search, number);
    // Then tell the user which entry of the tag belongs to each of them, or that there is none
    const uint32_t data = TagData(tag);
    for (int32_t i = 0; i < kMostPlaces; ++i)
    {
        if ((Load32(found + 4 + uint32_t(i >> 5) * 4) & (1u << (i & 31))) == 0)
            continue;
        const uint32_t place = i < int32_t(Load32(data + 380)) ? uint32_t(i) : kNone;
        Call(ctx, base, material_collect_effects, user, tag, place);
    }
    CallIndirect(ctx, base, Function(kEnd), user);
    return ctx.r3.u32;
})

// Would one of the hints for new players help a user now? For some of them it is noted that they begin.
//   In:  r3 which user; r4 which hint, 0 to 34
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(822243B8, user_hint_is_useful, {
    constexpr uint32_t kNear = 0x8202A1A4, kAlmostHidden = 0x82033BC0;
    constexpr uint32_t kMultiplayer = 2, kNoSeat = 0xFFFF, kUnitTypes = 0xFFFFFFFF;
    const uint32_t which = ctx.r3.u32, hint = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    if (which == kNone)
        return 0;
    // {.., +148 which hint is shown, +156 and +160 bits for what the user did already, .., +396 the last message .., +476 bits for buttons,
    //  .., +487 how long they aimed badly, .., +492, +508 and +524 1 when a hint has begun}
    const uint32_t user = TlsSlot(ctx, tls::kPlayerTraining) + which * kUserBytes;
    const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (which + 1) * 4);
    // {.., +48 how many, +52 the hints: their text, .., +16 bits}
    const uint32_t hints = Load32(kDisplaySettings);
    uint32_t entry = 0;
    if (hints != 0 && int32_t(hint) >= 0 && int32_t(hint) < int32_t(Load32(hints + 48)))
        entry = Load32(hints + 52) + hint * 20;
    if (player == kNone || entry == 0 || Load32(entry) == 0)
        return 0;
    const auto GameKind = [&] { return Load32(TlsSlot(ctx, kGame) + 16); };
    if ((Load16(entry + 16) & 1) != 0 && GameKind() == kMultiplayer)
        return 0;

    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
    const uint32_t controller = Call(ctx, base, user_first_controller_get, player);
    const auto Unit = [&] { return Load32(playerData + 40); };
    if (Unit() == kNone)
        return 0;
    const uint32_t unit = Data(ctx, Unit());
    const auto PadOf = [&](uint32_t number) { return TlsSlot(ctx, tls::kChudUserData) + number * kPadBytes + 580; };
    uint32_t aimsClosely = 0;
    if (controller != kNone && controller <= 3)
        aimsClosely = Call(ctx, base, hint_enemy_is_near, PadOf(controller)) & 0xFF;

    const auto PlaysBack = [&] {
        const uint32_t playback = TlsSlot(ctx, tls::kCinematics);
        return playback != 0 && Load8(playback + 5) != 0;
    };
    const auto DidAlready = [&](uint32_t bit) { return (Load32(user + 156) & bit) != 0; };
    const auto Vehicle = [&] { return Load32(unit + 16); };
    const auto HasNoSeat = [&] { return Load16(unit + 582) == kNoSeat; };
    const auto Drives = [&](uint32_t kind,
        uint32_t onlyFirst) { return True(Call(ctx, base, unit_is_driving_player_training_vehicle, Unit(), kind, onlyFirst)); };
    // The hint begins: what was noted for the last one of this kind is wiped away
    const auto Begin = [&](uint32_t bit, uint32_t noted) {
        if (!DidAlready(bit))
            Store8(user + noted, 0);
        return 1u;
    };
    // Could this weapon be loaded, and is it more than half empty?
    const auto CouldLoad = [&](uint32_t hand) {
        if (WeaponIn(Data(ctx, Unit()), hand) == kNone)
            return false;
        const uint32_t shown = frame.Address(32);  // {.., +40 how many magazines, .., +44 shots in it, +46 how many fit, +48 and +50 left}
        Call(ctx, base, weapon_get_display_values, WeaponIn(Data(ctx, Unit()), hand), shown);
        return Short(shown + 40) > 0 && Load16(shown + 46) != 0 && Short(shown + 44) * 2 <= Short(shown + 46) &&
               Load16(shown + 50) != 0 && Short(shown + 48) > 0;
    };
    const auto Button = [&](uint32_t bit) { return (Load8(user + 476) >> bit) & 1u; };
    enum : uint32_t { kLastKind = 396, kLastTicks = 404, kLastOtherTicks = 406, kLastBits = 408 };  // of the last message
    const auto LastWas = [&](uint32_t kind) { return Load16(user + kLastKind) == kind; };

    switch (hint)
    {
        case 0: return HasNoSeat() ? Button(0) : 0;
        case 1: return Button(1);
        case 31: return Button(2);
        case 33: return Button(4);

        case 2:  // on foot, and somebody shoots at them
            if (PlaysBack() || !True(Call(ctx, base, user_both_bits_set, which, 12u)) || Vehicle() != kNone)
                return 0;
            return Begin(4, 492);

        case 4:  // sits in a vehicle of which they could take another seat, if nobody drives it
        {
            if (PlaysBack() || Vehicle() == kNone || HasNoSeat())
                return 0;
            constexpr uint32_t kSeatBytes = 228, kIsDriver = 4, kOthers = 8 | 0x800;
            const uint32_t vehicle = Vehicle(), seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
            if ((Load32(seats + uint32_t(Short(unit + 582)) * kSeatBytes) & (kIsDriver | kOthers)) != 0)
                return 0;
            const uint32_t riders = frame.Address(16);  // {the vehicle, +4 who, +8 their seat, +12 the next one}
            Store32(riders + 4, kNone);
            Store16(riders + 8, kNone);
            Store32(riders, vehicle);
            Store32(riders + 12, Load32(Data(ctx, vehicle) + 12));
            while (Call(ctx, base, unit_child_iterator_next, riders) != 0)
            {
                const int32_t seat = Short(riders + 8);
                if (seat != -1 && Load32(riders + 4) != Unit() && (Load32(seats + uint32_t(seat) * kSeatBytes) & kIsDriver) != 0)
                    return 0;
            }
            return 1;
        }

        case 5: return LastWas(3) && Load16(user + kLastTicks) >= 3 ? 1 : 0;
        case 6:  // stands at something of a kind that can be used
        {
            if (!LastWas(5) || Load16(user + kLastTicks) < 3)
                return 0;
            const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, Load32(user + 400), 2u);
            return object != 0 && Load8(TagData(Load32(object)) + 1000) != 0 ? 1 : 0;
        }
        case 7: return LastWas(1) && (Load16(user + kLastBits) & 3) != 0 && Load16(user + kLastTicks) >= 3 ? 1 : 0;
        case 8: return LastWas(1) && (Load16(user + kLastBits) & 12) != 0 && Load16(user + kLastOtherTicks) >= 3 ? 1 : 0;

        case 9:  // the weapon in the other hand has shots
            if (WeaponIn(Data(ctx, Unit()), kOtherHand) == kNone)
                return 0;
            return True(Call(ctx, base, weapon_has_ammo, WeaponIn(Data(ctx, Unit()), kOtherHand))) ? 1 : 0;

        case 10:  // drives
        case 11:
            if (PlaysBack() || HasNoSeat() || Vehicle() == kNone || !Drives(kNone, 1))
                return 0;
            return hint == 10 ? Begin(0x400, 492) : Begin(0x800, 508);

        case 12:  // on foot
        case 13:
        {
            if (PlaysBack() || Vehicle() != kNone)
                return 0;
            if (Load32(user + 148) != hint)
                Store8(user + (hint == 12 ? 492 : 508), 0);
            return 1;
        }

        case 14:  // aims at something, but is not zoomed in
            if ((Load16(user + 452) & 1) != 0 || (Load16(user + 444) & 1) != 0)
                return 0;
            return Load8(Data(ctx, Unit()) + 656) != 0xFF ? 1 : 0;

        case 15: return WeaponIn(Data(ctx, Unit()), kFirstHand) != kNone && aimsClosely == 0 ? 1 : 0;

        case 16:  // has a weapon that they can look through, and only this one
        {
            if (aimsClosely != 0 || WeaponIn(Data(ctx, Unit()), kFirstHand) == kNone || WeaponIn(Data(ctx, Unit()), kOtherHand) != kNone)
                return 0;
            if (!True(Call(ctx, base, weapon_has_magnification, WeaponIn(Data(ctx, Unit()), kFirstHand))))
                return 0;
            if (int16_t(Call(ctx, base, weapon_get_next_zoom_level, WeaponIn(Data(ctx, Unit()), kFirstHand), 0u)) == -1)
                return 0;
            return Begin(0x10000, 524);
        }

        case 17:  // could throw something
            if (!HasNoSeat() || WeaponIn(Data(ctx, Unit()), kOtherHand) != kNone)
                return 0;
            return Load8(user + 484) != 0 || DidAlready(0x20000) ? 1 : 0;

        case 18:
            if (WeaponIn(Data(ctx, Unit()), kFirstHand) != kNone && aimsClosely == 0
                && True(Call(ctx, base, user_both_bits_set, which, 15u))) return 1;
            return DidAlready(0x40000) ? 1 : 0;

        case 19:  // is near somebody whom they could hit from behind, for some ticks
        {
            if (Vehicle() != kNone || Load32(unit + 536) == kNone)
                return 0;
            constexpr uint32_t kFewTicks = 5;
            const uint32_t target = Load32(unit + 536);
            const uint32_t other = Call(ctx, base, object_try_and_get_and_verify_type, target, kUnitTypes);
            const auto IsPerson = [&] { return (ShiftBit(uint32_t(Byte(other + 154))) & 1) != 0; };
            if (!(Real(unit + 544) < Real(kOne)) && other != 0 && IsPerson() &&
                True(Call(ctx, base, unit_target_outside_view, target, unit + 84)) &&
                DistanceSquared(Single(Real(other + 32) - Real(unit + 32)), Single(Real(other + 36) - Real(unit + 36)),
                                Single(Real(other + 40) - Real(unit + 40))) < Real(kNear))
            {
                Store8(user + 487, Load8(user + 487) + 1);
                return Load8(user + 487) > kFewTicks ? 1 : 0;
            }
            if (DidAlready(0x80000))
                return 1;
            Store8(user + 487, 0);
            return 0;
        }

        case 20:
            if (!HasNoSeat())
                return 0;
            if (which <= 3 && True(Call(ctx, base, hint_vehicle_can_be_boarded, PadOf(which))))
                return 1;
            return DidAlready(0x100000) ? 1 : 0;

        case 21:  // is hidden (+276, bit 10; +252 how well they are seen)
            if (DidAlready(0x200000))
                return 1;
            return ((Load32(unit + 276) >> 10) & 1) != 0 && Real(unit + 252) < Real(kAlmostHidden) ? 1 : 0;
        case 22:
            if (DidAlready(0x400000))
                return 1;
            return Real(unit + 252) < Real(kAlmostHidden) && ((Load32(unit + 276) >> 10) & 1) == 0 ? 1 : 0;

        case 23: return aimsClosely == 0 && CouldLoad(kFirstHand) ? 1 : 0;
        case 34: return aimsClosely == 0 && CouldLoad(kOtherHand) ? 1 : 0;

        case 24: return Drives(1, 0) ? 1 : 0;
        case 25:
        case 28: return Drives(3, 0) ? 1 : 0;
        case 26:
        case 27:
        case 29: return Drives(4, 0) ? 1 : 0;

        case 30:  // others could hear them
        {
            if (GameKind() != kMultiplayer && !True(Call(ctx, base, game_has_several_coop_players)))
                return 0;
            constexpr uint32_t kCouldSpeak = 3;
            const uint32_t state = frame.Address(0);
            Call(ctx, base, player_get_voice_state, player & 0xFFFF, state, frame.Address(4));
            return Load32(state) == kCouldSpeak ? 1 : 0;
        }

        case 32:  // could hold a second weapon
            if (!HasNoSeat() || WeaponIn(Data(ctx, Unit()), kOtherHand) != kNone)
                return 0;
            return Load32(Data(ctx, Unit()) + 640) != kNone || (Load32(user + 160) & 1) != 0 ? 1 : 0;

        default: return 0;
    }
})

// Has a user done what a hint told them?
//   In:  r3 which user; r4 which hint, 0 to 34
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(82225308, user_hint_was_followed, {
    constexpr uint32_t kHalfTurn = 0x82024F00, kWholeTurn = 0x820249C8, kHalfTurnBack = 0x82000C20;
    constexpr uint32_t kTurnedEnough = 0x82001470, kTurnedRight = 0x82058A90, kTurnedLeft = 0x82058608;
    constexpr uint32_t kMovedEnough = 0x82033BC0, kAlmostAll = 0x82000910, kMultiplayer = 2;
    const uint32_t which = ctx.r3.u32, hint = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    if (which == kNone)
        return 0;
    const uint32_t user = TlsSlot(ctx, tls::kPlayerTraining) + which * kUserBytes;
    const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (which + 1) * 4);
    if (player == kNone)
        return 0;
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880), unitHandle = Load32(playerData + 40);
    if (unitHandle == kNone)
        return 0;
    const uint32_t unit = Data(ctx, unitHandle);

    const auto IsShown = [&] { return Load32(user + 148) == hint; };
    const auto Pressed = [&](uint32_t bits) { return (Load32(user + 172) & bits) != 0; };  // the buttons of this tick
    // What was noted since the hint began: +492 1 if so, +496 and +500 where they looked; +508 1 if so, +512 where they were
    const auto TurnedSince = [&] {
        double turned = Single(Real(user + 176) - Real(user + 496));
        if (turned > Real(kHalfTurn))
            turned = Single(turned - Real(kWholeTurn));
        if (turned < Real(kHalfTurnBack))
            turned = Single(turned + Real(kWholeTurn));
        return turned;
    };
    const auto MovedFrom = [&](uint32_t now) {
        const double dx = Single(Real(user + 512) - Real(now)), dz = Single(Real(user + 520) - Real(now + 8));
        const double dy = Single(Real(user + 516) - Real(now + 4));
        return DistanceSquared(dx, dy, dz) > Real(kMovedEnough);
    };
    // Something that was noted is used up
    const auto Take = [&](uint32_t noted) {
        if (Load8(user + noted) == 0)
            return 0u;
        Store8(user + noted, 0);
        return 1u;
    };
    // A button was pressed: it isn't waited for any longer
    const auto ButtonDone = [&](bool isPressed, uint32_t bit) {
        if (!isPressed)
            return 0u;
        Store8(user + 476, Load8(user + 476) & ~bit);
        return 1u;
    };
    // Did they do something of this kind in the last second? The last four things: {when, +4 what}
    const auto DidLately = [&](uint32_t what) {
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        const int32_t second = Short(time + 4);
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t done = user + 412 + i * 8;
            if (Load16(done + 4) == what && int32_t(Load32(time + 12) - Load32(done)) < second)
                return 1u;
        }
        return 0u;
    };
    // Is the weapon being loaded, though it isn't full?
    const auto Loads = [&](uint32_t hand, uint32_t bit) {
        const uint32_t weapon = WeaponIn(Data(ctx, Load32(playerData + 40)), hand);
        if (weapon == kNone)
            return 0u;
        const uint32_t shown = frame.Address(32);  // {.., +40 how many magazines, .., +44 shots in it, +46 how many fit}
        Call(ctx, base, weapon_get_display_values, weapon, shown);
        const bool isNotFull = Short(shown + 40) > 0 && Load16(shown + 46) != 0 && Short(shown + 44) < Short(shown + 46);
        return isNotFull && (Load32(unit + 392) & bit) != 0 ? 1u : 0u;
    };

    switch (hint)
    {
        case 0: return ButtonDone(Pressed(4) || ((Load32(unit + 372) >> 27) & 1) != 0, 1);
        case 1: return ButtonDone(Pressed(1), 2);
        case 31: return ButtonDone(Pressed(4), 4);
        case 32: return ButtonDone(Pressed(0x10), 8);
        case 33: return ButtonDone(Pressed(2), 16);

        case 2:  // look to both sides
        {
            if (!IsShown())
                return 0;
            if (Load8(user + 492) == 0)
            {
                StoreFloat(user + 496, Real(user + 176));
                Store8(user + 504, 0);
                Store8(user + 505, 0);
                Store8(user + 492, 1);
                return 0;
            }
            const double turned = TurnedSince();
            if (turned < Real(kTurnedRight))
                Store8(user + 504, 1);
            if (turned > Real(kTurnedLeft))
                Store8(user + 505, 1);
            return Load8(user + 505) != 0 && Load8(user + 504) != 0 ? 1 : 0;
        }

        case 4: return DidLately(13);
        case 6: return DidLately(17);
        case 20: return DidLately(16);

        case 5: return Load8(user + 477) != 0 ? 1 : 0;
        case 7:
        case 8:  // {the last message: +396 its kind, .., +404 for how many ticks, .., +408 bits}
        {
            const uint32_t bits = hint == 7 ? 3 : 12;
            if (Load16(user + 396) != 1 || (Load16(user + 408) & bits) == 0)
                return 0;
            if (hint == 7 && Load16(user + 404) < 3)
                return 0;
            return (Load16(user + 216) & (hint == 7 ? 2 : 0x20)) != 0 ? 1 : 0;
        }

        case 10:
        case 12:  // look around
            if (!IsShown())
                return 0;
            if (Load8(user + 492) == 0)
            {
                const double up = Real(user + 180);
                StoreFloat(user + 496, Real(user + 176));
                StoreFloat(user + 500, up);
                Store8(user + 492, 1);
                return 0;
            }
            if (std::fabs(TurnedSince()) > Real(kTurnedEnough))
                return 1;
            return std::fabs(Single(Real(user + 180) - Real(user + 500))) > Real(kTurnedEnough) ? 1 : 0;

        case 11:  // drive
        {
            if (!IsShown())
                return 0;
            if (Load8(user + 508) == 0)
            {
                Call(ctx, base, object_get_origin, unitHandle, user + 512);
                Store8(user + 508, 1);
                return 0;
            }
            const uint32_t now = frame.Address(8);
            Call(ctx, base, object_get_origin, unitHandle, now);
            return MovedFrom(now) ? 1 : 0;
        }
        case 13:  // walk
            if (!IsShown())
                return 0;
            if (Load8(user + 508) == 0)
            {
                Copy(user + 512, unit + 84, 8);
                const uint32_t height = Load32(unit + 92);
                Store8(user + 508, 1);
                Store32(user + 520, height);
                return 0;
            }
            return MovedFrom(unit + 84) ? 1 : 0;

        case 14: return Load8(unit + 656) == 0xFF ? 1 : 0;

        case 15: return Take(483);
        case 17: return Take(480);
        case 18: return Take(481);
        case 19: return Take(482);

        case 16:  // zoom in, for half a second
            if (!IsShown())
                return 0;
            if (Load8(user + 524) == 0)
            {
                Store32(user + 528, 0);
                Store8(user + 524, 1);
                return 0;
            }
            Store32(user + 528, Load8(unit + 656) != 0xFF ? Load32(user + 528) + 1 : 0);
            return int32_t(Load32(user + 528)) > Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4) / 2 ? 1 : 0;

        case 9: return Pressed(0x800000) ? 1 : 0;
        case 24: return Pressed(0x4000) ? 1 : 0;
        case 25: return Pressed(0x40000) ? 1 : 0;
        case 26:
        case 28: return Pressed(0x800) ? 1 : 0;
        case 27: return Pressed(0x80000000) ? 1 : 0;

        case 21: return Real(unit + 252) < Real(kAlmostAll) ? 0 : 1;
        case 22: return (Load32(unit + 276) >> 10) & 1;

        case 23: return Loads(kFirstHand, 0x20000000);
        case 34: return Loads(kOtherHand, 0x40000000);

        case 29:  // do a trick with the vehicle
            if (!True(Call(ctx, base, unit_is_driving_player_training_vehicle, unitHandle, 4u, 0u)))
                return 0;
            return True(Call(ctx, base, vehicle_is_doing_trick, Load32(unit + 16))) ? 1 : 0;

        case 30:  // speak
        {
            if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer && !True(Call(ctx, base, game_has_several_coop_players)))
                return 0;
            constexpr uint32_t kSpeaks = 1;
            const uint32_t state = frame.Address(0);
            Call(ctx, base, player_get_voice_state, player & 0xFFFF, frame.Address(4), state);
            return Load32(state) == kSpeaks ? 1 : 0;
        }

        default: return 0;
    }
})

// Finds the triangles of the level's soft borders (those that push players and vehicles back) that a ball touches.
//   In:  r3 where to put them {which is the nearest, +4 how far, +8 its place, +20 how many, +24 up to 256 times: which part of the level,
//        +4 which triangle, +6 which border, +8 the triangle, +12 how far its plane is, +16 how far it is, +20 the nearest place}; r4 where
//        to put one bit for each other kind of border that was touched; r5 who asks: a bit number; r6 1 if only borders with a mark count;
//        f1 and f2 how large the ball is for borders of the second and the first kind; r9 its center; r10 1 if borders of the third kind
//        count
// (name unconfirmed)
H3_REPLACE_INT(82227A18, soft_borders_find_near, {
    constexpr uint32_t kNearest = 0x82022024, kLittle = 0x82022DBC, kThirdSize = 0x8203385C;
    constexpr uint32_t kMostFound = 256, kFoundBytes = 32, kRoom = 0x80002000, kPlayersAndOthers = 0x1003;
    enum : int32_t { kPushes = 0, kSecond = 1, kThird = 2, kUnused = -1 };  // kinds of borders
    const uint32_t found = ctx.r3.u32, touched = ctx.r4.u32, who = ctx.r5.u32, center = ctx.r9.u32, caller = ctx.r1.u32;
    const double secondSize = ctx.f1.f64, size = ctx.f2.f64;
    // The original keeps these two in the caller's part of the stack
    Store8(caller + 79, ctx.r10.u32);
    Store8(caller + 47, ctx.r6.u32);
    GuestFrame frame(ctx, base, 33072);
    const uint32_t place = frame.Address(0), ball = frame.Address(32), list = frame.Address(48);
    double most = size;  // how far one may be away; gets smaller when one is found
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Real(center + i));
    // Nothing is found yet: the nearest one is as far away as a number can say
    Store32(touched, 0);
    Store32(found + 20, 0);
    StoreFloat(found + 4, Real(kLargest));
    StoreFloat(place + 12, Real(kZero));
    Store32(found, kNone);
    // The parts of the level that are loaded, one bit each
    for (uint32_t bits = Load32(kActiveParts); bits != 0;)
    {
        const int32_t part = LowestBit(bits);
        // A part without soft borders is left out
        const uint32_t tag = Load32(LevelPart(part) + 28);
        const uint32_t borders = tag != kNone ? TagData(tag) : 0;  // {bits, +4 how many triangles, +8 their tree, .., +20 the borders}
        if (borders == 0 || Load32(borders + 4) == 0)
        {
            bits = BitsAbove(bits, part);
            continue;
        }
        // The tree gives all triangles that the ball might touch. There is room for 8192 numbers here; if that isn't enough, it takes memory
        Store32(list + 4, 0);
        Store32(list + 8, kRoom);
        Copy(ball, place, 12);
        StoreFloat(ball + 12, size);
        Store32(list, list + 12);
        Call(ctx, base, sub_82677858, Load32(borders + 8), ball, list);
        int32_t lastBorder = -1, kind = kUnused;
        uint32_t border = 0;
        double kindSize = 0;
        for (int32_t i = 0; i < int32_t(Load32(list + 4)); ++i)
        {
            const uint32_t number = Load32(Load32(list) + uint32_t(i) * 4);
            const uint32_t which = number >> 16, triangle = number & 0xFFFF;
            if (int32_t(which) != lastBorder)
            {
                // Another border {its name, +4 its kind, .., +12 its triangles}: is it switched on, and does it count for who asks?
                border = Load32(borders + 20) + which * 20;
                const uint32_t state = Call(ctx, base, scenario_soft_ceiling_get_enabled, Load32(border));
                kind = kUnused;
                if (state != 0)
                {
                    const int32_t itsKind = Short(border + 4);
                    if (itsKind == kPushes)
                    {
                        // The state's bits say for whom it is switched off
                        const uint32_t offBit = Load8(caller + 47) != 0 ? 8 : (ShiftBit(who) & 1) != 0 ? 1 : 2;
                        if ((Load16(state) & offBit) == 0)
                            kind = kPushes;
                    }
                    else if (itsKind == kSecond)
                    {
                        kindSize = secondSize;
                        if ((ShiftBit(who) & kPlayersAndOthers) != 0)
                            kind = kSecond;
                    }
                    else if (itsKind == kThird)
                    {
                        kindSize = Real(kThirdSize);
                        if (Load8(caller + 79) != 0)
                            kind = kThird;
                    }
                }
                lastBorder = int32_t(which);
            }
            if (kind == kUnused)
                continue;
            // {its plane: a direction, +12 how far, +16 its middle, +28 how large, +32 its corners}
            const uint32_t t = Load32(border + 12) + triangle * 68;
            const auto IsNear = [&](double ballSize) {
                const double dy = Single(Real(center + 4) - Real(t + 20)), dz = Single(Real(center + 8) - Real(t + 24));
                const double dx = Single(Real(center) - Real(t + 16)), reach = Single(Real(t + 28) + ballSize);
                const double apart = Single(std::fma(dx, dx, Single(std::fma(dz, dz, Single(dy * dy)))));
                return apart < Single(reach * reach);
            };
            if (kind != kPushes)
            {
                const uint32_t bit = ShiftBit(uint32_t(kind));
                // The other kinds only need to be touched once, it doesn't matter by which triangle
                if ((Load32(touched) & bit) != 0 || !IsNear(kindSize))
                    continue;
                if (Call(ctx, base, triangle_get_distance, center, t + 32, 0u), ctx.f1.f64 < kindSize)
                    Store32(touched, Load32(touched) | bit);
                continue;
            }
            const double nx = Real(t), ny = Real(t + 4), nz = Real(t + 8);
            if (int32_t(Load32(borders)) < 1)
            {
                // Old data may have triangles without a direction
                const double length = Single(std::fma(nx, nx, Single(std::fma(ny, ny, Single(nz * nz)))));
                if (!(length > Real(kZero)))
                    continue;
            }
            const double along = Single(std::fma(Real(center), nx, Single(std::fma(nz, Real(center + 8), Single(ny * Real(center + 4))))));
            const double above = Single(along - Real(t + 12));
            // Two quick questions first: is its plane near, and is it near itself?
            if (!(std::fabs(above) < most) || !IsNear(most))
                continue;
            Call(ctx, base, triangle_get_distance, center, t + 32, place);
            const double far = ctx.f1.f64;
            if (!(far < most))
                continue;
            uint32_t index = Load32(found + 20);
            if (index < kMostFound)
                Store32(found + 20, index + 1);
            else
            {
                // All are used: take the place of the one that is farthest away
                index = kNone;
                double farthest = Real(kNearest);
                for (int32_t k = 0; k < int32_t(Load32(found + 20)); ++k)
                {
                    const double its = Real(found + 40 + uint32_t(k) * kFoundBytes);
                    if (its > farthest)
                    {
                        index = uint32_t(k);
                        farthest = its;
                    }
                }
                if (!(far < farthest))
                    continue;
            }
            if (index == kNone)
                continue;
            // Note it, and whether it is the nearest one so far
            const uint32_t entry = found + 24 + index * kFoundBytes;
            StoreFloat(entry + 12, above);
            Store32(entry, uint32_t(part));
            StoreFloat(entry + 16, far);
            Store16(entry + 4, triangle);
            Store16(entry + 6, which);
            Store32(entry + 8, t);
            Copy(entry + 20, place, 12);
            if (!(far < Real(found + 4)))
                continue;
            const double nowMost = Single(far + Real(kLittle));
            StoreFloat(found + 4, far);
            Store32(found, index);
            Copy(found + 8, place, 12);
            // Only what is about as near as this one still matters
            if (most > nowMost)
                most = nowMost;
        }
        EndList(ctx, base, list);
        bits = BitsAbove(Load32(kActiveParts), part);
    }
    return ctx.r3.u32;
})

// Breaks all things of the level that can break (glass, for example) and that a ball touches.
//   In:  r3 what breaks them {its kind, one byte}; r4 the ball's center; f1 how large it is
// (name unconfirmed)
H3_REPLACE_INT(8222C3C8, breakable_things_break_near, {
    constexpr uint32_t kLargestBall = 0x8273D02C, kLeastBall = 0x82022DBC, kRoom = 0x80000800, kNothing = 0xFF;
    const uint32_t what = ctx.r3.u32, center = ctx.r4.u32;
    double size = ctx.f1.f64;
    GuestFrame frame(ctx, base, 8400);
    const uint32_t place = frame.Address(0), ball = frame.Address(16), list = frame.Address(32);
    if (Load8(TlsSlot(ctx, tls::kBreakableSurfaces)) != 0 && Load8(what) != kNothing)
    {
        // Not too large, since each part of the level has thousands of them
        if (size > Real(kLargestBall))
            size = Real(kLargestBall);
        // The parts of the level that are loaded, one bit each
        for (uint32_t bits = Load32(kActiveParts); bits != 0;)
        {
            const int32_t part = LowestBit(bits);
            // {.., +40 how many, +44 their tree, .., +56 their triangles, 32 bytes each}
            const uint32_t things = TagData(Load32(LevelPart(part) + 12)) + 648;
            if (int32_t(Load32(things + 40)) <= 0)
            {
                bits = BitsAbove(bits, part);
                continue;
            }
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(place + i, Real(center + i));
            StoreFloat(place + 12, Real(kZero));
            // The tree of this part gives the triangles that the ball touches
            Store32(list + 4, 0);
            Store32(list + 8, kRoom);
            Store32(list, list + 12);
            Copy(ball, place, 12);
            StoreFloat(ball + 12, size > Real(kLeastBall) ? size : Real(kLeastBall));
            Call(ctx, base, sub_82677858, Load32(things + 44), ball, list);
            // {(2 bytes) which thing, +2 (byte) which surface, +3 (byte), +4 which piece, ..}
            for (int32_t i = 0; i < int32_t(Load32(list + 4)); ++i)
            {
                const uint32_t triangle = Load32(things + 56) + Load32(Load32(list) + uint32_t(i) * 4) * 32;
                Call(ctx, base, breakable_surface_break, uint32_t(part), uint32_t(Short(triangle)), uint32_t(Load8(triangle + 2)),
                     uint32_t(Load8(triangle + 3)), Load32(triangle + 4), center, what, 0u);
            }
            EndList(ctx, base, list);
            bits = BitsAbove(Load32(kActiveParts), part);
        }
    }
    // If something is gone, bodies must find out that they lie on nothing
    const uint32_t state = TlsSlot(ctx, tls::kBreakableSurfaces);
    if (Load8(state + 2) != 0)
    {
        Call(ctx, base, physics_add_level_shapes, kNone, kNone, kNone, kNone, kNone);
        Store8(TlsSlot(ctx, tls::kBreakableSurfaces) + 2, 0);
    }
    return ctx.r3.u32;
})

// How wide the picture is for the text, compared with how high it is.
//   In:  r4 how many lines the picture has, 720 if it is always the wide one
//   Out: f1 = that
// (name unconfirmed)
H3_REPLACE_FLOAT(82230530, screen_shape_for_lines, {
    constexpr uint32_t kWideLines = 720;
    if (ctx.r4.u32 != kWideLines)
    {
        const uint32_t screen = Load32(kDecalNow);
        return Real(screen + 32) / Real(screen + 36);
    }
    special_day_get_value(ctx, base);
    return ctx.f1.f64;
})

// Begins an effect (an explosion, sparks, dust ..), if there aren't too many of its kind already.
//   In:  r3 what is wanted {bits, +4 the effect's tag, .., +12 where or on what, .., +24 a byte, .., +108 colors or 0}
//   Out: r3 = the effect's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(822351E0, effect_begin, {
    constexpr uint32_t kLimitSet = 0x828C4030, kHasRoom = 0x8319A420;
    constexpr uint32_t kPlaces = 320, kIsImportant = 4, kHasColors = 0x40000, kIsPlainKind = 0x4000;
    const uint32_t wanted = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t tag = Load32(wanted + 4);
    if (tag == kNone)
        return kNone;
    // {bits, .., +20 how important, .., +44 how many events}
    const uint32_t data = TagData(tag);
    const auto IsPlain = [&] { return ((Load32(data) >> 9) & 1) != 0; };
    // Effects of the plain kind only begin when somebody says that this one is important
    if ((Load32(wanted) & kIsImportant) == 0 && IsPlain())
        return kNone;
    if (int32_t(Load32(data + 44)) <= 0)
        return kNone;
    // There are two groups, each with a limit for each importance
    const uint32_t isPlain = IsPlain() ? 1 : 0, importance = Load8(data + 20);
    const uint32_t limits = Load32(Load32(Load32(kEffectLimits) + 4) + Load32(kLimitSet) * 20 + 12) + importance * 16;
    const uint32_t count = TlsSlot(ctx, tls::kEffectCounts) + isPlain * 12;
    // There are enough of them
    if (Load32(count) + 1 > Load32(limits + 12))
    {
        Store8(kHasRoom + importance, 0);
        return kNone;
    }
    const uint32_t firstPlace = isPlain != 0 ? 0 : kPlaces;
    const uint32_t handle = Call(ctx, base, data_array_new_in_range, TlsSlot(ctx, tls::kEffects), firstPlace, kPlaces, isPlain != 0 ? 0u : 1u);
    Store32(count, Load32(count) + 1);
    Store8(kHasRoom + Load8(data + 20), 1);
    const auto Effect = [&] { return TlsElement(ctx, tls::kEffects, handle, kEffectBytes); };
    // What it is, where, and that nothing is known yet: no events, no light, no sample of what is around it
    const uint32_t effect = Effect();
    Store32(effect + 8, Load32(wanted + 4));
    Copy(effect + 52, wanted + 12, 12);
    const uint32_t kind = Load8(wanted + 24);
    Store8(effect + 65, 0);
    Store8(effect + 66, 0);
    Store32(effect + 4, 0);
    Store32(effect + 12, kNone);
    Store32(effect + 48, kNone);
    Store32(effect + 68, kNone);
    Store8(effect + 64, kind);
    Store8(effect + 67, kNone);
    Store32(effect + 4, isPlain != 0 ? kIsPlainKind : 0);
    Store32(effect + 124, kNone);
    // It hasn't run for any time yet
    StoreFloat(effect + 84, Real(kZero));
    StoreFloat(effect + 88, Real(kZero));
    // Somebody may give it a color, for example that of a team
    if (const uint32_t colors = Load32(wanted + 108))
    {
        Copy(effect + 140, colors, 16);
        Store32(effect + 4, Load32(effect + 4) | kHasColors);
    }
    // Up to eight other effects or things that belong to it
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(effect + 92 + i, kNone);
    Call(ctx, base, effect_geometry_sample_new_if_flagged, effect);
    // Without its events it can't do anything
    const uint32_t events = Call(ctx, base, effect_events_allocate, TagData(Load32(Effect() + 8)));
    Store32(Effect() + 72, events);
    if (events != kNone)
        return handle;
    Call(ctx, base, effect_delete, handle, 1u);
    return kNone;
})

// Draws the light spots (lens flares) of an effect, at every place where the effect is.
//   In:  r3 the effect's handle; r4 which view
// (name unconfirmed)
H3_REPLACE_INT(82239590, effect_draw_light_spots, {
    constexpr uint32_t kLightSpot = 0x6C656E73, kUp = 0x8203AC90;  // "lens"
    constexpr uint32_t kFadesSize = 0x20, kNoNode = 0xFFFF, kIsInFirstPerson = 0x8000;
    const uint32_t handle = ctx.r3.u32, view = ctx.r4.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t direction = frame.Address(32), place = frame.Address(48), up = frame.Address(64), matrix = frame.Address(80);
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, kEffectBytes), data = TagData(Load32(effect + 8));
    uint32_t event;
    for (uint32_t next = Load32(effect + 72); next != kNone; next = Load32(event + 8))
    {
        // {.., +2 bits, +3 which one of the tag's, .., +8 the next one, +12 how long it runs, +16 how long all of it is}
        event = TlsElement(ctx, tls::kEffectEvents, next, 20);
        const uint32_t description = Load32(data + 48) + Load8(event + 3) * 68;  // {.., +32 how many parts, +36 the parts, 96 bytes each}
        if ((Load8(event + 2) & 2) != 0)
            continue;
        for (int32_t i = 0; i < int32_t(Load32(description + 32)); ++i)
        {
            // {.., +4 at which place, .., +11 a byte, .., +16 what it is, .., +28 its tag, .., +88 and +92 what makes it weaker}
            const uint32_t part = Load32(description + 36) + uint32_t(i) * 96;
            const int32_t where = Short(part + 4);
            if (Load32(part + 16) != kLightSpot || Load32(part + 28) == kNone || where < 0 || where >= int32_t(Load32(data + 32)))
                continue;
            const uint32_t filter = Load8(part + 11);
            uint32_t count = 0;
            uint32_t at = Load32(effect + uint32_t(where + 23) * 4);
            while ((at = Call(ctx, base, effect_location_next, effect, at, filter)) != kNone)
            {
                const bool fades = (Load32(part + 88) & kFadesSize) != 0;
                // {.., +2 the node, .., +8 the next one, .., +16 direction, .., +52 place}
                const uint32_t spot = TlsElement(ctx, tls::kEffectLocations, at, 64);
                Copy(up, kUp + 4, 12);
                at = Load32(spot + 8);
                Copy(place, spot + 52, 12);
                Copy(direction, spot + 16, 12);
                double strength = fades ? Real(effect + 76) : Real(kOne);
                if ((Load32(part + 92) & kFadesSize) != 0)
                    strength = Single(Real(effect + 80) * strength);
                if (Load16(spot + 2) != kNoNode)
                {
                    // It is told relative to a node: {how large, +4 three directions, +40 a place}
                    Call(ctx, base, effect_get_node_matrix, effect, uint32_t(Load16(spot + 2)), matrix);
                    const double size = Real(matrix);
                    const double px = Single(size * Real(place)), py = Single(size * Real(place + 4)), pz = Single(size * Real(place + 8));
                    const double dx = Real(direction), dy = Real(direction + 4), dz = Real(direction + 8);
                    for (uint32_t c = 0; c < 12; c += 4)
                    {
                        const double fromX = Real(matrix + 4 + c), fromY = Real(matrix + 16 + c), fromZ = Real(matrix + 28 + c);
                        const auto Turn = [&](double x, double y, double z) {
                            return Single(std::fma(x, fromX, Single(std::fma(z, fromZ, Single(y * fromY)))));
                        };
                        StoreFloat(direction + c, Turn(dx, dy, dz));
                        StoreFloat(place + c, Turn(px, py, pz) + Real(matrix + 40 + c));
                    }
                }
                double time = Real(event + 12);
                if (Real(event + 16) != Real(kZero))
                {
                    // It gets weaker towards the end, by a curve
                    time = Single(time / Real(event + 16));
                    ctx.f1.f64 = time;
                    Call(ctx, base, transition_function_evaluate, uint32_t(Load16(TagData(Load32(part + 28)) + 60)));
                    strength = Single(Single(Real(kOne) - ctx.f1.f64) * strength);
                }
                const uint32_t node = Load16(spot + 2);
                Store32(frame.Address(28), view);
                Store8(frame.Address(23), node != kNoNode && (node & kIsInFirstPerson) != 0 ? 1 : 0);
                ctx.f1.f64 = time;
                ctx.f2.f64 = strength;
                ctx.f3.f64 = Real(kOne);
                Call(ctx, base, lens_flare_submit, Load32(part + 28), 0u, handle, (count + uint32_t(i) * 8) & 0xFFFF, place, direction, up);
                count = (count + 1) & 0xFFFF;
            }
        }
    }
    return ctx.r3.u32;
})

// Does what a message about effects says; they come from the game's step and are carried out when the picture is made. Some build one
// thing out of several messages: the beginning is kept, then its parts are added, then it ends.
//   In:  r3 the message {what, .. , +4 the effect, +8 its tag, +12 an event, .., +20 bits, +24 more}
// (name unconfirmed)
H3_REPLACE_INT(8223BF78, effect_message_carry_out, {
    // What is being built now: particles, a trail, a light, a beam
    constexpr uint32_t kTrail = 0x82745CCC, kLight = 0x82745CD0, kBeam = 0x82745CD4;
    enum : uint32_t {
        kNewParticles, kParticlePart, kParticlesEnd, kNewTrail, kTrailPart, kTrailEnd, kNewLight, kLightPart, kLightEnd, kNewBeam,
        kBeamPart, kBeamEnd, kMark, kTagIsUsed, kNothing, kNewPlace, kEffectStarted, kEventEnds, kPictureLight
    };
    // Four things can be built at the same time, one of each kind; their variables are NONE when nothing is being built
    const uint32_t message = ctx.r3.u32, more = message + 24;
    GuestFrame frame(ctx, base, 32);
    const auto SetFirstBit = [&](uint32_t bits) { Store32(bits, (Load32(message + 20) & 1) != 0 ? Load32(bits) | 1 : Load32(bits) & ~1u); };
    // The effect that the message is about, if it is still there
    uint32_t effect = 0;
    const auto EffectExists = [&] {
        const uint32_t handle = Load32(message + 4);
        if (handle == kNone)
            return false;
        const uint32_t effects = TlsSlot(ctx, tls::kEffects);
        if (int32_t(handle & 0xFFFF) >= int32_t(Load32(effects + 56)))
            return false;
        effect = Load32(effects + 68) + Load32(effects + 36) * (handle & 0xFFFF);
        if (Load32(message) == kPictureLight)
            ctx.r3.u64 = effect;  // what the original leaves there
        const int32_t salt = Short(effect);
        return salt != 0 && salt == int32_t(handle) >> 16;
    };

    // Particles: the beginning notes which system it is, and each part adds a place where they come from
    switch (Load32(message))
    {
        case kNewParticles: Call(ctx, base, particle_system_new_from_record, message); break;
        case kParticlePart:
        {
            if (Load32(kLastParticleSystem) == kNone)
                break;
            const uint32_t place = Call(ctx, base, particle_system_add_place, TlsElement(ctx, tls::kParticleSystems, Load32(kLastParticleSystem),
                88));
            if (place == kNone)
                break;
            const uint32_t part = TlsElement(ctx, tls::kParticleLocations, place, 96);
            Call(ctx, base, memory_copy, part + 24, more, 52u);
            SetFirstBit(part + 4);
            break;
        }
        case kParticlesEnd:
            if (Load32(kLastParticleSystem) != kNone)
                Call(ctx, base, particle_system_follow_effect, TlsElement(ctx, tls::kParticleSystems, Load32(kLastParticleSystem), 88));
            Store32(kLastParticleSystem, kNone);
            break;

        // A trail behind something that flies
        case kNewTrail: Call(ctx, base, effect_spawn_contrail, message); break;
        case kTrailPart:
            // Only if the beginning could make one
            if (Load32(kTrail) != kNone)
                Call(ctx, base, effect_event_add_particle_system, TlsElement(ctx, tls::kContrailSystems, Load32(kTrail), 48), more,
                    Load32(more + 64));
            break;
        case kTrailEnd:
            if (Load32(kTrail) != kNone)
            {
                // It is complete: begin its first step at once, without waiting for the next tick
                const uint32_t trail = TlsElement(ctx, tls::kContrailSystems, Load32(kTrail), 48);
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, effect_scale_update, trail);
                if (((Load16(trail + 28) >> 1) & 1) != 0)
                {
                    ctx.f1.f64 = Real(kZero);
                    Call(ctx, base, particle_system_update_emitters, trail, 0u, 1u);
                }
            }
            Store32(kTrail, kNone);
            break;

        // A beam of light (light volume)
        case kNewLight: Call(ctx, base, particle_message_start_system, message); break;
        case kLightPart:
            if (Load32(kLight) != kNone)
                Call(ctx, base, effect_event_add_part, TlsElement(ctx, tls::kLightVolumeSystems, Load32(kLight), 44), more, Load32(more + 64));
            break;
        case kLightEnd:
            if (Load32(kLight) != kNone)
            {
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, light_volume_system_update_place, TlsElement(ctx, tls::kLightVolumeSystems, Load32(kLight), 44));
            }
            Store32(kLight, kNone);
            break;

        // A beam such as that of a laser
        case kNewBeam: Call(ctx, base, effect_spawn_beam, message); break;
        case kBeamPart:
        {
            if (Load32(kBeam) == kNone)
                break;
            const uint32_t part = Call(ctx, base, effect_event_add_beam, TlsElement(ctx, tls::kBeamSystems, Load32(kBeam), 44), more,
                Load32(more + 64));
            if (part != kNone)
                SetFirstBit(TlsElement(ctx, tls::kBeams, part, 48) + 16);
            break;
        }
        case kBeamEnd:
            if (Load32(kBeam) != kNone)
            {
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, beam_system_update_place, TlsElement(ctx, tls::kBeamSystems, Load32(kBeam), 44));
            }
            Store32(kBeam, kNone);
            break;

        // Single things: a mark on a surface (a hole, a burn), or a note about an effect
        case kMark:
            Call(ctx, base, mark_new, uint32_t(Load8(more + 32)), kNone, Load32(more + 24), Load32(more + 28), 0u, more, more + 12, 0u);
            break;
        case kTagIsUsed:
        {
            const uint32_t data = TagData(Load32(message + 8));
            Store32(data, Load32(data) | 0x2000);
            break;
        }
        case kNothing: break;
        case kNewPlace: Call(ctx, base, effect_location_update_queue, message); break;
        case kEffectStarted:
            if (EffectExists())
                Store32(effect + 4, Load32(effect + 4) | 0x1000);
            break;
        case kEventEnds:
            if (EffectExists())
            {
                const uint32_t event = TlsElement(ctx, tls::kEffectEvents, Load32(message + 12), 20);
                Store8(event + 2, Load8(event + 2) | 8);
            }
            break;
        case kPictureLight:
            if (EffectExists())
            {
                const uint32_t light = TlsSlot(ctx, tls::kEffectLightprobes) + (Load32(effect + 124) & 0xFFFF) * 508;
                Store8(light, Load8(light) & 0xFC);
                Call(ctx, base, effect_update_light, effect);
            }
            break;
        // Not a message about effects: the original handles it
        default: return std::nullopt;
    }
    return ctx.r3.u32;
})

// Lets a user's view be pushed (by a hit or an explosion), unless a more important push still goes on.
//   In:  r4 the user's shaking {.., +56 the push that goes on, 20 bytes, .., +130 how many ticks are left, .., +140 bits}; f1 how strong;
//        r5 the push {how long, +4 how important, +8 how much in three directions}
// (name unconfirmed)
H3_REPLACE_INT(8223ED80, view_push_begin, {
    constexpr uint32_t kIsPushed = 2;
    const uint32_t shaking = ctx.r4.u32, push = ctx.r5.u32, now = shaking + 56;
    const double strength = ctx.f1.f64;
    // The one that goes on is more important: only if it is nearly over, it is replaced
    if (Short(now + 4) > Short(push + 4))
    {
        const double left = Single(double(Short(shaking + 130)) * Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
        if (left > Real(push))
            return ctx.r3.u32;
    }
    // Take the new one, as strong as it is wanted
    Copy(now, push, 20);
    for (uint32_t i = 8; i < 20; i += 4)
        StoreFloat(now + i, Real(now + i) * strength);
    Store8(shaking + 140, Load8(shaking + 140) | kIsPushed);
    // From now on its time counts in ticks
    const double ticks = Single(double(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4)) * Real(now));
    StoreFloat(now, ticks);
    Store16(shaking + 130, ToWhole(ticks));
    return ctx.r3.u32;
})

// Lets a user's controller or view shake, if that is stronger or longer than what goes on.
//   In:  r4 the user's shaking {.., +100 the one that goes on, 28 bytes, .., +134 how many ticks are left, .., +140 bits, .., +156 how
//        strong}; f1 how strong; r5 the shaking {how long, ..}
// (name unconfirmed)
H3_REPLACE_INT(8223F188, view_shaking_begin, {
    constexpr uint32_t kShakes = 8;
    const uint32_t shaking = ctx.r4.u32, wanted = ctx.r5.u32, time = TlsSlot(ctx, tls::kGameTimeGlobals);
    const double strength = ctx.f1.f64;
    // How many seconds are left of the one that goes on? It stays if it is as strong and lasts longer
    const double left = Single(Real(time + 8) * double(Short(shaking + 134)));
    if (!(left < Real(wanted)) && !(strength > Real(shaking + 156)))
        return ctx.r3.u32;
    // Take the new one, and count how many ticks it lasts (rounded)
    Copy(shaking + 100, wanted, 28);
    StoreFloat(shaking + 156, strength);
    Store8(shaking + 140, Load8(shaking + 140) | kShakes);
    const double ticks = Single(std::fma(double(Short(time + 4)), Real(shaking + 100), Real(kHalf)));
    Store16(shaking + 134, ToWhole(ticks));
    return ctx.r3.u32;
})

// Lets the sounds stop when the game is paused while a film plays, and go on afterwards.
//   In:  r3 1 if the game is paused
// (name unconfirmed)
H3_REPLACE_INT(8223F818, sounds_pause_with_game, {
    const bool isPaused = True(ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    // {.., +155 (byte) 1 = the sounds have stopped}
    if (!isPaused)
    {
        if (Load8(Load32(kSoundSystem) + 155) != 0)
            Call(ctx, base, voices_stop_or_restart_all, 1u, 0u);
        return ctx.r3.u32;
    }
    // Only while a film of the game itself (a cutscene) plays; otherwise the game stops its sounds in another way
    const uint32_t playback = TlsSlot(ctx, tls::kCinematics);
    if (playback == 0 || Load8(playback + 5) == 0)
        return ctx.r3.u32;
    // Messages of the console may come up again at once
    Call(ctx, base, __imp__XNotifyDelayUI, 0u);
    if (Load8(Load32(kSoundSystem) + 155) != 1)
        Call(ctx, base, voices_stop_or_restart_all, 0u, 1u);
    return ctx.r3.u32;
})

// Gets the sounds of a part of a scene ready, from its beginning.
//   In:  r3 the scene's data; r4 which part; r5 a number for the work
// (name unconfirmed)
H3_REPLACE_INT(8223FFD8, scene_part_prepare_sounds, {
    return Call(ctx, base, cinematic_shot_prepare_sounds, ctx.r3.u32, ctx.r4.u32, 0u, ctx.r5.u32);
})

// Lets a body of the physics move to where it is held, in one tick: gives it the speed and the turning that it needs, but not more than it
// may have.
//   In:  r3 the place; r4 the rotation, as four numbers; f1 how many ticks a second has; r6 the speed of who holds it, which it may have
//        in addition; r7 the body {.., +160 its motion, .., +256 its middle, .., +288 its rotation, +304 where its middle is inside it, ..,
//        +384 its speed, +400 its turning}
// (name unconfirmed)
H3_REPLACE_INT(822422E0, body_move_to_place, {
    enum : uint32_t { kSetSpeed = 60, kSetTurning = 64 };  // the motion's functions
    constexpr uint32_t kMinusHalf = 0x82014D90, kSomeSpeed = 0x82000A6C, kMostSpeed = 0x820242D4, kTwice = 0x820242D8;
    constexpr uint32_t kSomeTurning = 0x82000A70, kMostChange = 0x82000B04, kMuchTurning = 0x82000A14, kMostTurning = 0x82024F00;
    const uint32_t placeAt = ctx.r3.u32, rotationAt = ctx.r4.u32, body = ctx.r7.u32, motion = body + 160;
    const double ticks = ctx.f1.f64;
    StoreFloat(ctx.r1.u32 + 36, ticks);  // the original keeps it in the caller's part of the stack
    GuestFrame frame(ctx, base, 144);
    const uint32_t difference = frame.Address(16), turningAt = frame.Address(32), speedAt = frame.Address(48);
    const Four holder = LoadFour(ctx.r6.u32), rotation = LoadFour(rotationAt);
    const Four inside = LoadFour(body + 304), middle = LoadFour(body + 256);
    const auto All = [](float value) { return Four{value, value, value, value}; };
    const Four w = All(rotation.n[3]);

    // Where the middle has to be: turned as the body will be turned, and moved to the place
    const Four sideways = Next(rotation) * Previous(inside) - Previous(rotation) * Next(inside);
    // (The usual formula for turning a point with four numbers: 2 * (r * (r . p) + p * (w * w - 1/2) + w * (r x p)))
    Four wanted = All(float(Dot3(rotation, inside))) * rotation + inside * (w * w + LoadFour(kMinusHalf));
    wanted = sideways * w + wanted;
    Four speed = ((wanted + wanted) + LoadFour(placeAt) - middle) * ticks;

    // May be faster than usual if the holder moves the same way
    double holderSpeed = Real(kZero);
    if (Dot3(holder, holder) > Real(kSomeSpeed))
    {
        const double along = Dot3(holder, speed);
        holderSpeed = along > Real(kZero) ? along : Real(kZero);
    }
    const Four speedNow = LoadFour(body + 384);
    speed = speed - speedNow;
    if (const double change = Dot3(speed, speed); change > Real(kOne))
        speed = speed * Single(Real(kOne) / Root(change));
    // And not faster than allowed
    speed = speedNow + speed;
    const double most = Single(holderSpeed + Real(kMostSpeed)), length = Dot3(speed, speed);
    if (length > Single(most * most))
        speed = speed * Single(most / Root(length));
    StoreFour(speedAt, speed);
    Call(ctx, base, havok_body_wake, body);
    CallMethod(ctx, base, motion, kSetSpeed, speedAt);

    // The rotation from what it has to what it shall have
    const Four goal = LoadFour(rotationAt), now = LoadFour(body + 288);
    // The turning between both: the goal times the reverse of the present one
    const Four across = Next(now) * Previous(goal) - Previous(now) * Next(goal);
    Four turn = now * All(goal.n[3]) - across;
    for (float& number : turn.n)
        number = -number;
    turn = goal * All(now.n[3]) + turn;
    turn.n[3] = float(Dot4(goal, now));
    // Four numbers stand for a rotation only if they have length 1
    turn = turn * Single(Real(kOne) / Root(Dot4(turn, turn)));
    StoreFour(difference, turn);
    ctx.f1.f64 = std::fabs(Real(difference + 12));
    Call(ctx, base, arc_cosine_safe);
    const double angle = Single(ctx.f1.f64 * Real(kTwice));
    Four turning = All(0);
    // Around which axis, and how fast, to be there after one tick
    if (!(angle < Real(kAlmostNothing)))
    {
        Call(ctx, base, rotation_get_axis, difference, turningAt);
        turning = LoadFour(turningAt) * Single(angle * ticks);
    }
    const Four turningNow = LoadFour(body + 400);
    turning = turning - turningNow;
    // The same limits as for the speed: how much it may change in one tick, and how fast it may be
    if (const double change = Dot3(turning, turning); change > Real(kSomeTurning))
        turning = turning * Single(Real(kMostChange) / Root(change));
    turning = turningNow + turning;
    if (const double fast = Dot3(turning, turning); fast > Real(kMuchTurning))
        turning = turning * Single(Real(kMostTurning) / Root(fast));
    StoreFour(turningAt, turning);
    Call(ctx, base, havok_body_wake, body);
    CallMethod(ctx, base, motion, kSetTurning, turningAt);
    return ctx.r3.u32;
})

// The axis of a rotation that is given as four numbers.
//   In:  r3 the rotation; r4 where to put the axis
// (name unconfirmed)
H3_REPLACE_INT(822428B8, rotation_get_axis, {
    constexpr uint32_t kSigns = 0x82000F00;  // the bits to change for the opposite direction
    const uint32_t rotationAt = ctx.r3.u32, axisAt = ctx.r4.u32;
    const Four rotation = LoadFour(rotationAt);
    StoreFour(axisAt, rotation * Single(Real(kOne) / Root(Dot3(rotation, rotation))));
    if (Real(rotationAt + 12) < Real(kZero))
    {
        const uint32_t to = axisAt & ~15u;
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(to + i, Load32(to + i) ^ Load32(kSigns + i));
    }
    return ctx.r3.u32;
})

// A level script gives a value to a variable: first works out the value, then writes it.
//   In:  r4 the thread; r5 1 if this is the first time
// (name unconfirmed)
H3_REPLACE_INT(8224BF70, script_variable_set, {
    constexpr uint32_t kShowsAll = 0x828C4258, kShowsThis = 0x10, kOwnValues = 1262, kTextBytes = 1024;
    const uint32_t handle = ctx.r4.u32, isFirst = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 1104);
    const uint32_t valueFor = frame.Address(0), text = frame.Address(16);
    const uint32_t thread = Thread(ctx, handle);
    const uint32_t name = FirstArgument(thread) & 0xFFFF;  // the part that names the variable; the value follows
    // Room for the answer. If there is none, the script ends with a message
    if (Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, 0u) == 0)
        return ctx.r3.u32;
    const auto Variable = [&] { return Load32(ScriptPart(name) + 16) & 0xFFFF; };
    const uint32_t variable = Variable();
    const int32_t kind = int16_t(Call(ctx, base, hs_global_get_type, variable));
    // The first time: let the value be worked out. It comes straight into the variable
    if (isFirst != 0)
    {
        Store32(valueFor, 0);
        Store16(valueFor + 2, variable);
        Store16(valueFor, 2);  // the value goes into a variable
        if (kind == kIsObjectList)
        {
            const uint32_t list = Call(ctx, base, hs_global_get_value, variable);
            if (list != kNone)
                CountListUse(ctx, list, -1);
        }
        return Call(ctx, base, script_thread_evaluate, handle, Load32(ScriptPart(name) + 8), Load32(valueFor), 0u);
    }
    // The value is there: tell the game if the variable is one of its own
    Call(ctx, base, script_variable_write_to_game, variable);
    if (kind == kIsObjectList)
    {
        const uint32_t list = Call(ctx, base, hs_global_get_value, Variable());
        if (list != kNone)
            CountListUse(ctx, list, 1);
    }
    const uint32_t part = ScriptPart(name);
    if (Load8(kShowsAll) != 0 || (Load8(thread + 29) & kShowsThis) != 0)
    {
        // A text of the value, for somebody who looks for a mistake in the script
        if (const uint32_t makeText = Load32(kScriptValueTexts + uint32_t(Short(part + 4)) * 4))
        {
            const uint32_t which = Load32(part + 16);
            const uint32_t number = (which & 0x7FFF) + ((which & 0x8000) != 0 ? 0 : kOwnValues);
            const uint32_t value = Load32(TlsElement(ctx, tls::kHsGlobals, number, 8) + 4);
            CallIndirect(ctx, base, makeText, uint32_t(Load16(part + 4)), value, text, kTextBytes);
        }
        else
        {
            Call(ctx, base, csstrncpy, text, kUnknownText, kTextBytes);
            Store8(text + kTextBytes - 1, 0);
        }
    }
    // The answer of the whole is the new value
    const uint32_t value = Call(ctx, base, hs_global_get_value, Load32(part + 16) & 0xFFFF);
    return Call(ctx, base, hs_thread_return, handle, value);
})

// A level script works with numbers: + - * / min max, with any number of arguments that are worked out one after the other.
//   In:  r3 which function, 7 to 12; r4 the thread; r5 1 if this is the first time
// (name unconfirmed)
H3_REPLACE_INT(8224C1E8, script_numbers_combine, {
    enum : uint32_t { kPlus = 7, kMinus, kTimes, kDivide, kLeast, kMost };
    const uint32_t function = uint32_t(int32_t(int16_t(ctx.r3.u32))), handle = ctx.r4.u32, isFirst = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 80);
    const uint32_t argumentPlace = frame.Address(0), answer = frame.Address(4);
    const uint32_t thread = Thread(ctx, handle);
    // What must be kept until the next argument is there lies on the thread's own stack
    const uint32_t countAt = Call(ctx, base, script_thread_stack_allocate, handle, 2u, 1u, 0u);
    const uint32_t nextAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, 0u);
    const uint32_t argumentAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, argumentPlace);
    const uint32_t resultAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, 0u);
    if (countAt == 0 || nextAt == 0 || argumentAt == 0 || resultAt == 0)
        return ctx.r3.u32;
    if (isFirst != 0)
    {
        Store16(countAt, 0);
        Store32(nextAt, FirstArgument(thread));
    }
    else
    {
        // An argument was worked out: put it together with the others
        const double argument = Real(argumentAt), result = Real(resultAt);
        if (Load16(countAt) == 0)
            StoreFloat(resultAt, argument);
        else
        {
            switch (function)
            {
                case kPlus: StoreFloat(resultAt, result + argument); break;
                case kMinus: StoreFloat(resultAt, result - argument); break;
                case kTimes: StoreFloat(resultAt, result * argument); break;
                case kDivide: StoreFloat(resultAt, result / argument); break;
                case kLeast: StoreFloat(resultAt, result > argument ? argument : result); break;
                case kMost: StoreFloat(resultAt, result > argument ? result : argument); break;
                default: break;
            }
        }
        Store16(countAt, Load16(countAt) + 1);
    }
    // No more arguments: the result is the answer
    const uint32_t next = Load32(nextAt);
    if (next == kNone)
    {
        StoreFloat(answer, Real(resultAt));
        return Call(ctx, base, hs_thread_return, handle, Load32(answer));
    }
    // Otherwise let the next one be worked out
    Store32(answer, 0);
    Store16(answer, 1);  // the value goes onto the thread's stack
    Store16(answer + 2, Load16(argumentPlace));
    Call(ctx, base, script_thread_evaluate, handle, next, Load32(answer), 0u);
    Store32(nextAt, Load32(ScriptPart(Load32(nextAt)) + 8));
    return ctx.r3.u32;
})

// A level script calls another one: works out the arguments one after the other, runs the other script, and hands on what it returns.
//   In:  r3 which script, or -1; r4 the thread; r5 1 if this is the first time
// (name unconfirmed)
H3_REPLACE_INT(8224D348, script_call_script, {
    constexpr uint32_t kScripts = 1016, kScriptBytes = 52, kArgumentBytes = 36, kShowsThis = 0x10, kTextBytes = 10240, kPieceBytes = 100;
    constexpr uint32_t kBeginText = 0x820401CC, kArgumentText = 0x820401D4, kLineText = 0x820401D8, kIsUsed = 0x10000000;
    const int32_t which = int16_t(ctx.r3.u32);
    const uint32_t handle = ctx.r4.u32, isFirst = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 10544);
    const uint32_t argumentsPlace = frame.Address(48), resultPlace = frame.Address(52);
    const uint32_t piece = frame.Address(64), text = frame.Address(176);
    // There is no such script: the answer is 0
    if (which == -1)
        return Call(ctx, base, hs_thread_return, handle, 0u);
    // {its name, .., +36 its first part, +40 how many arguments, +44 those: .., +32 the kind}
    const uint32_t script = Load32(Load32(kScenario) + kScripts) + uint32_t(which) * kScriptBytes;
    const uint32_t thread = Thread(ctx, handle);
    // What must be kept while the arguments are worked out lies on the thread's own stack
    const uint32_t stepAt = Call(ctx, base, script_thread_stack_allocate, handle, 2u, 1u, 0u);
    const uint32_t nextAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, 0u);
    const uint32_t resultAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, resultPlace);
    if (stepAt == 0 || nextAt == 0 || resultAt == 0)
        return ctx.r3.u32;
    const auto Count = [&] { return int32_t(Load32(script + 40)); };
    // And room for the arguments, 4 bytes each
    uint32_t arguments = 0, argumentsOffset = 0xFFFF;
    Store16(argumentsPlace, kNone);
    if (Count() > 0)
    {
        arguments = Call(ctx, base, script_thread_stack_allocate, handle, uint32_t(Count()) * 4, 2u, argumentsPlace);
        if (arguments == 0)
            return ctx.r3.u32;
        argumentsOffset = Load16(argumentsPlace);
    }
    const auto KindOf = [&](int32_t i) { return Load32(script + 44) + uint32_t(i) * kArgumentBytes + 32; };
    // Begin with the first argument
    if (isFirst != 0)
    {
        Store16(stepAt, 0);
        Store32(nextAt, FirstArgument(thread));
    }
    const int32_t step = Short(stepAt);
    if (step < Count())
    {
        // Work out the next argument
        const uint32_t next = Load32(nextAt);
        Store32(resultPlace, 0);
        Store16(resultPlace + 2, uint32_t(step) * 4 + argumentsOffset);
        Store16(resultPlace, 1);
        Call(ctx, base, script_thread_evaluate, handle, next, Load32(resultPlace), 0u);
        Store32(nextAt, Load32(ScriptPart(Load32(nextAt)) + 8));
        Store16(stepAt, Load16(stepAt) + 1);
        return ctx.r3.u32;
    }
    if (step > Count())
    {
        // The script has ended: its lists of objects aren't used any longer
        for (int32_t i = 0; i < Count(); i = int16_t(i + 1))
        {
            const uint32_t value = Load32(arguments + uint32_t(i) * 4);
            if (Load16(KindOf(i)) == kIsObjectList && value != kNone)
                CountListUse(ctx, value, -1);
        }
        Call(ctx, base, hs_thread_return, handle, Load32(resultAt));
        Store16(stepAt, Load16(stepAt) + 1);
        return ctx.r3.u32;
    }

    // All arguments are there: run it
    const uint32_t caller = RunPart(thread);
    // (Its answer goes to the place that was taken above)
    Store32(argumentsPlace, 0);
    Store16(argumentsPlace, 1);
    Store16(argumentsPlace + 2, Load16(resultPlace));
    if (!True(Call(ctx, base, script_thread_evaluate, handle, Load32(script + 36), Load32(argumentsPlace), 0u)))
    {
        Store16(stepAt, Load16(stepAt) + 1);
        return ctx.r3.u32;
    }
    if ((Load8(thread + 29) & kShowsThis) != 0)
    {
        // A text of the call, for somebody who looks for a mistake in the script
        const uint32_t threadName = Call(ctx, base, script_thread_get_name, handle);
        Call(ctx, base, text_print_limited, text, kTextBytes, kBeginText, threadName, script);
        for (int32_t i = 0; arguments != 0 && i < Count(); i = int16_t(i + 1))
        {
            const uint32_t kind = Load16(KindOf(i));
            if (const uint32_t makeText = Load32(kScriptValueTexts + uint32_t(int32_t(int16_t(kind))) * 4))
                CallIndirect(ctx, base, makeText, kind, Load32(arguments + uint32_t(i) * 4), piece, kPieceBytes);
            else
            {
                Call(ctx, base, csstrncpy, piece, kUnknownText, kPieceBytes);
                Store8(piece + kPieceBytes - 1, 0);
            }
            Call(ctx, base, csnzappendf, text, kTextBytes, kArgumentText, piece);
        }
        if (caller != kNone)
            Call(ctx, base, csnzappendf, text, kTextBytes, kLineText, uint32_t(Short(ScriptPart(caller) + 20)));
    }
    for (int32_t i = 0; i < Count(); i = int16_t(i + 1))
    {
        const int32_t kind = Short(KindOf(i));
        const uint32_t value = Load32(arguments + uint32_t(i) * 4);
        if (value == kNone)
            continue;
        if (kind >= kFirstObjectKind && kind <= kLastObjectKind)
        {
            const uint32_t bits = Data(ctx, value) + 4;
            Store32(bits, Load32(bits) | kIsUsed);
        }
        else if (kind == kIsObjectList)
            CountListUse(ctx, value, 1);
    }
    // The thread notes which script runs in this part of its stack, and where the arguments are
    Store16(thread + uint32_t(Short(thread + 16)) + 48, argumentsOffset);
    Store32(thread + uint32_t(Short(thread + 16)) + 40, uint32_t(which));
    Store16(stepAt, Load16(stepAt) + 1);
    return ctx.r3.u32;
})

// Finds the thread that runs a level script, given the script's name.
//   In:  r3 the name
//   Out: r3 = the thread's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(8224DD40, script_thread_find_by_name, {
    constexpr uint32_t kScripts = 1016, kScriptBytes = 52;
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);
    Call(ctx, base, hs_thread_cursor_reset, search);
    const uint32_t runs = TlsSlot(ctx, tls::kScriptRuntime), scenario = Load32(kScenario);
    uint32_t next = Load32(search);
    while (Load8(runs) != 0 && next != kNone)
    {
        // The next thread is looked for before this one is compared
        const uint32_t handle = next, threads = TlsSlot(ctx, tls::kScriptThreads);
        const uint32_t index = Call(ctx, base, data_next_index, threads, (handle + 1) & 0xFFFF);
        next = kNone;
        if (index != kNone)
            next = uint32_t(Load16(Load32(threads + 68) + Load32(threads + 36) * index)) << 16 | index;
        const int32_t script = Short(Thread(ctx, handle) + 2);
        // Does this one run a script with that name?
        if (script != -1 && Call(ctx, base, text_compare_any_case, Load32(scenario + kScripts) + uint32_t(script) * kScriptBytes,
            name) == 0) return handle;
    }
    return kNone;
})

// Makes a list of objects for the level scripts that has one object in it.
//   In:  r3 the object, or -1
//   Out: r3 = the list, or -1
// (name unconfirmed)
H3_REPLACE_INT(8224E020, object_list_new_with, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Without an object there is no list
    if (object == kNone)
        return kNone;
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list != kNone)
        Call(ctx, base, object_list_link_new, list, object);
    return list;
})
