// The zoom of weapons, how much damage a player takes, days with a special value, counting the objects of a kind, animals, and effects
// for sounds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820900C8, module_find);
H3_GAME_FUNCTION(82090108, module_find_section);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(821B9C70, calendar_get_special_day);
H3_GAME_FUNCTION(822F7BA8, sound_effect_check_version);
H3_GAME_FUNCTION(822F85B0, string_assign);
H3_GAME_FUNCTION(8234AD70, weapon_has_magnification);
H3_GAME_FUNCTION(82354B38, object_set_planar_forward);
H3_GAME_FUNCTION(82355538, unit_animation_available);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::TlsSlot;
    using objects::LoadFloat;

    // An object's data begins with the tag of its kind
    uint32_t Definition(uint32_t data) { return TagData(Load32(data)); }

    // The weapon that somebody has in hand
    uint32_t WeaponInHand(uint32_t unitData)
    {
        const int32_t which = int8_t(Load8(unitData + 602));
        return which != -1 ? Load32(unitData + 608 + uint32_t(which) * 4) : kNone;
    }

    // The library for sounds isn't always there. These are the places with the addresses of its functions
    constexpr uint32_t kIsLibraryReady = 0x828C43BB, kStartEffect = 0x828C43E0, kLoadProgram = 0x828C441C;
    constexpr uint32_t kSetProgram = 0x828C43F8, kSetValue = 0x828C43F4;
}

// Gives how far somebody zooms after the button is pressed once more: with the weapon in hand, with the one of the vehicle that
// they drive, or without one.
//   In:  r3 unit: who
//        r4 level: (16 bits) the present level, -1 for not at all
//   Out: r3 = the next level, or kNone
H3_REPLACE_INT(82324A88, unit_get_next_zoom_level, {
    const uint32_t unit = ctx.r3.u32, level = Signed16(ctx.r4.u32), data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 16);
    const auto CanZoom = [&](uint32_t weapon) { return True(Call(ctx, base, weapon_has_magnification, weapon)); };
    if (const uint32_t weapon = WeaponInHand(data); weapon != kNone)
    {
        const bool preventsZoom = (Load16(Definition(Data(ctx, weapon)) + 428) & 1) != 0;
        if (CanZoom(weapon))
            return Call(ctx, base, weapon_get_next_zoom_level, weapon, ctx.r4.u32);
        if (preventsZoom)
            return kNone;
    }
    else if (const uint32_t vehicle = Load32(data + 16); vehicle != kNone)
    {
        // Who drives may use the weapon of the vehicle
        constexpr uint32_t kSeatSize = 228, kDrives = 1 << 3;
        const uint32_t vehicleData = Data(ctx, vehicle), seat = SignedShort(data + 582);
        if (seat != kNone && (Load32(Load32(Definition(vehicleData) + 676) + seat * kSeatSize) & kDrives) != 0)
            if (const uint32_t weapon = WeaponInHand(vehicleData); weapon != kNone && CanZoom(weapon))
                return Call(ctx, base, weapon_get_next_zoom_level, weapon, ctx.r4.u32);
    }
    // Without a weapon that can do it: the same for all
    const int32_t levels = int32_t(Load32(Load32(Load32(0x827CF604) + 348) + 132)), next = int32_t(level + 1);
    return levels > 0 && next < levels ? Signed16(uint32_t(next)) : kNone;
})

// Lets somebody on the ground play an animation of their whole body.
//   In:  r3 biped: who
//        r4 wish: {.., +1 (byte) is handed on, .., +8 the action, +12 the way to stand, +16 the animation's name, +20 where in it to
//          begin (a fraction), +24 (byte) turn first, +25 (byte) only with the way that is wished, .., +28 in which direction to turn}
//   Out: r3 = 2 if it has begun, or 0
H3_REPLACE_INT(82382850, motor_task_biped_ground_animation_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kFails = 0, kGoesOn = 2 };                     // what a task gives back
    constexpr uint32_t kIsOnGround = 1, kWholeBody = 35;
    const uint32_t biped = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t needsCombat = frame.Address(16);  // the animation is only there for the way to stand "combat"
    Store8(needsCombat, 0);
    const uint32_t data = Data(ctx, biped);
    if (Load16(data + SignedShort(data + 358) + 32) == kIsOnGround)
        return kFails;
    if (!True(Call(ctx, base, unit_animation_available, biped, Load32(wish + 12), Load32(wish + 16), needsCombat)))
        return kFails;

    // Is there this animation for the way they stand? If not, the one for "combat" may do
    uint32_t mode = Load32(wish + 12);
    if (Load8(needsCombat) == 0)
    {
        if (mode == kNone)
            return kFails;
    }
    else
    {
        if (Load8(wish + 25) != 0)
            return kFails;
        mode = names::kCombat;
    }
    Store8(frame.Address(7), Load8(wish + 1));
    ctx.f1.f64 = LoadFloat(wish + 20);
    if (Call(ctx, base, unit_begin_action, biped, kWholeBody, Load32(wish + 8), Load32(wish + 16), mode, 0u, 0u) == 0)
        return kFails;
    if (Load8(wish + 24) != 0 && Load32(Data(ctx, biped) + 16) == kNone)
        Call(ctx, base, object_set_planar_forward, biped, wish + 28);
    return kGoesOn;
})

// Counts how many objects of a kind there are. Those that belong to a place of the map variant and were made for one count only if it is
// a certain one.
//   In:  r3 variant: the map variant {.., +8192 its places, 12 bytes each}
//        r4 place: which one
//        r5 the kind: a tag
//   Out: r3 = how many
H3_REPLACE_INT(82274638, map_variant_count_objects_of_kind, {
    constexpr uint32_t kMostTypes = 13, kPlaces = 8192, kPlaceCount = 512, kPlaceSize = 12, kIsFromVariant = 1 << 6;
    const uint32_t variant = ctx.r3.u32, place = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Only things that a map variant can contain
    if (kind == kNone)
        return 0;
    const uint32_t type = SignedShort(TagData(kind));
    if (type > kMostTypes)
        return 0;

    // {the object's data, +4 which types, .., +16 which one is next, +20 the object, +24 a mark that it was set up}
    const uint32_t search = frame.Address(0);
    const uint32_t types = ShiftBit(type);
    Store32(search, 0);
    Store32(search + 24, 0x86868686);
    Store32(search + 4, types == 0 ? kNone : types);
    Store32(search + 8, 0);
    Store32(search + 12, 0);
    Store32(search + 16, 0);
    Store32(search + 20, kNone);
    uint32_t count = 0;
    // Go through all objects of this type
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), object = Load32(search + 20);
        if (Load32(data) != kind)
            continue;
        bool counts = true;
        // An object of the map variant counts for its own place only
        if (Load16(Data(ctx, object) + 340) != 0xFFFF && object != kNone)
        {
            for (uint32_t i = 0; i < kPlaceCount; ++i)
            {
                if (Load32(variant + kPlaces + i * kPlaceSize) != object)
                    continue;
                if ((Load16(data + SignedShort(data + 340)) & kIsFromVariant) != 0)
                    counts = SignedShort(data + 24) == place;
                break;
            }
        }
        count += counts ? 1 : 0;
    }
    return count;
})

// Gives how much damage a player does, as the rules of the match want it.
//   In:  r3 traits: {.., +4 (byte) 1 to 12; anything else: as usual}
//   Out: r3 = how many times as much as usual
H3_REPLACE_FLOAT(822662B8, player_traits_get_damage, {
    ppc::FlushModeOff flushModeOff(ctx);
    // By the number in the rules: nothing, a quarter, .. 5 is a little less, 6 as usual, .. 12 one hit is enough
    static constexpr float kTimes[] = { 0.0f, 0.25f, 0.5f, 0.75f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 2.0f, 3.0f, 1000.0f };
    const uint32_t which = Load8(ctx.r3.u32 + 4) - 1;
    return which < 12 ? kTimes[which] : 1.0f;
})

// Gives an object's number for the present day: each special day of the year has another one, so that things in a level can look
// different on it.
//   Out: r3 = 0 on a usual day, else 1/8 to 1
H3_REPLACE_FLOAT(8231D7F8, special_day_get_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t day = Call(ctx, base, calendar_get_special_day);  // 1 to 9; the day 8 isn't used
    if (day == 9)
        return 1.0f;
    if (day == 3)
        return LoadFloat(0x827C6054);  // 3/8, too, but in a place that could be changed
    return day >= 1 && day <= 7 ? float(day) / 8 : 0.0f;
})

// Takes all birds and other small animals out of the game, when the level is left.
H3_REPLACE_INT(8255AEC0, flocks_delete_animals, {
    constexpr uint32_t kFlockSize = 76, kIsAnimal = 1;
    GuestFrame frame(ctx, base, 64);
    const auto Exists = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    const uint32_t search = frame.Address(4);  // {the table, +4 the handle of the flock, +8 how far it is}
    if (Exists())
    {
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        Store32(search, TlsSlot(ctx, tls::kFlocks));
    }
    while (Exists() && Call(ctx, base, data_iterator_next, search) != 0)
    {
        for (uint32_t animal = Load32(TlsElement(ctx, tls::kFlocks, Load32(search + 4), kFlockSize) + 8); animal != kNone;)
        {
            // Take each one off the list first {.., +0 its flock, +4 the next animal}
            uint32_t next = kNone;
            if (const uint32_t data = Data(ctx, animal); Load32(data + 368) == kIsAnimal)
            {
                const uint32_t link = data + SignedShort(data + 374);
                next = Load32(link + 4);
                Store32(link, kNone);
            }
            Call(ctx, base, object_delete, animal);
            animal = next;
        }
    }
    Store8(TlsSlot(ctx, tls::kFlocks) + 41, 0);
    return ctx.r3.u32;
})

// Changes how a sound effect works.
//   In:  r3 effect: {.., +16 the running effect, or 0, .., +48 which program, .., +56 its value (8 bytes)}
//        r4 parameter: (byte) 0: which program, 1: its value
//        r6 valueAt: the number (a fraction)
//   Out: r3 = 0: all is well, or an error
H3_REPLACE_INT(822F80F0, sound_effect_set_parameter, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kWhichProgram = 0, kItsValue = 1 };
    constexpr uint32_t kFails = 0x80004005;
    const uint32_t effect = ctx.r3.u32, parameter = uint8_t(ctx.r4.u32), valueAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Another program: tell the running effect at once
    if (parameter == kWhichProgram)
    {
        const uint32_t program = uint32_t(ppc::Fctidz(LoadFloat(valueAt)));
        Store32(effect + 48, program);
        CallIndirect(ctx, base, Load32(kSetProgram), Load32(effect + 16), program, effect + 56);
        return 0;
    }
    // There are only these two
    if (parameter != kItsValue)
        return kFails;
    ctx.f1.f64 = LoadFloat(valueAt);
    // Another value: keep it, and tell the effect if it runs
    Store64(effect + 56, std::bit_cast<uint64_t>(ctx.f1.f64));
    if (const uint32_t running = Load32(effect + 16); running != 0)
        CallIndirect(ctx, base, Load32(kSetValue), running, Load32(effect + 48));
    return 0;
})

// Makes an effect for sounds: remembers its name, starts it in the library for sounds, and gives it its program. If one of it doesn't
// work, the game ends.
//   In:  r3 effect: the memory for it {its functions, +4 the library, +8 how many use it, +12 how many parameters, +16 the running
//          effect, +20 its name, .., +48 which program, .., +56 its value (8 bytes)}
//        r4 library: the file in which it is
//        r5 name: its name in there
//        r6 program: which program
//        r8 parameterCount: how many parameters it has
//   Out: r3 = effect
H3_REPLACE_INT(822F7DE0, sound_effect_start, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x82042564, kSamplesPerSecond = 48000, kFirstValue = 0x407F4000;  // 500
    const uint32_t effect = ctx.r3.u32, library = ctx.r4.u32, name = ctx.r5.u32, program = ctx.r6.u32, parameterCount = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const auto EndGame = [&] { Call(ctx, base, game_stop_for_bad_disc); };
    Store32(effect, kFunctions);
    // The name: a text that is still empty {.., +4 (byte) its letters, .., +20 how many, +24 how many there is room for}
    const uint32_t itsName = effect + 20;
    Store32(itsName + 20, 0);
    Store32(itsName + 24, 15);
    Store8(itsName + 4, 0);
    if (Load8(kIsLibraryReady) == 0)
        EndGame();
    Store32(effect + 4, library);
    Store32(effect + 12, parameterCount);
    Store32(effect + 8, 1);
    uint32_t length = 0;
    while (Load8(name + length) != 0)
        ++length;
    Call(ctx, base, string_assign, itsName, name, length);
    // Start it in the library
    Store32(effect + 48, program);
    Store32(effect + 56, kFirstValue);
    Store32(effect + 60, 0);
    Store32(effect + 16, CallIndirect(ctx, base, Load32(kStartEffect), name, kSamplesPerSecond, 0u));
    if (Load32(effect + 16) == 0)
        EndGame();
    Call(ctx, base, sound_effect_check_version, ctx.r3.u32, name);

    // Its program is a section of the file
    if (Load32(effect + 16) != 0 && library != 0)
    {
        const uint32_t module = Call(ctx, base, module_find, 0u);
        if (module != 0)
        {
            const uint32_t startAt = frame.Address(0), sizeAt = frame.Address(4);
            if (Call(ctx, base, module_find_section, module, library, startAt, sizeAt) != 1)
                EndGame();
            if (CallIndirect(ctx, base, Load32(kLoadProgram), Load32(effect + 16), Load32(startAt), 0u) == 1)
                return effect;
            EndGame();
        }
        EndGame();
    }
    EndGame();
    return effect;
})
