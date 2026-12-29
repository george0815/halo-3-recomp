// Pictures for the screen (when they were shown, how bright, how textures are filtered, how new colors mix with old ones), where an AI
// character aims, saved games, distances between lines, and the queue of work on files.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081500, noted_events_write);
H3_GAME_FUNCTION(82081638, lock_take_and_wait);
H3_GAME_FUNCTION(82081770, mutant_release);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820BF268, actor_get_shot_start);
H3_GAME_FUNCTION(820C00C0, prop_get_object);
H3_GAME_FUNCTION(820C01A8, actor_choose_aim_point);
H3_GAME_FUNCTION(820C05E8, actor_aim_weapon);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216DD98, device_set_min_filter);
H3_GAME_FUNCTION(8216DE58, device_set_mag_filter);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(821731C0, device_set_max_anisotropy);
H3_GAME_FUNCTION(821925D8, debugger_begin_part);
H3_GAME_FUNCTION(82195908, stored_settings_get_brightness);
H3_GAME_FUNCTION(821980F0, text_is_allowed_language);  // whether a build string is one this executable accepts
H3_GAME_FUNCTION(82199260, zone_set_choose);
H3_GAME_FUNCTION(82199360, game_change_structure_bsps);
H3_GAME_FUNCTION(8219A060, level_choice_equal);
H3_GAME_FUNCTION(8219BDA0, saved_game_is_valid);
H3_GAME_FUNCTION(8219D018, quaternion_transform_vector);
H3_GAME_FUNCTION(8219EA00, file_work_enqueue);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821B7880, game_options_are_valid);
H3_GAME_FUNCTION(821B8600, game_options_match);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(82468988, screen_make_brightness_table);
H3_GAME_FUNCTION(82468C18, brightness_table_fill);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(825A65A0, D3DDevice_SetGammaRamp);
H3_GAME_FUNCTION(825A6668, D3DDevice_SetPWLGamma);
PPC_EXTERN_FUNC(sub_825A5D48);
PPC_EXTERN_FUNC(sub_825A5E18);
PPC_EXTERN_FUNC(sub_825A5F08);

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

    namespace atomics = h3::native::cseries::atomics;

    using namespace h3::native::cseries::vectors;

    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }
    // A place plus a way, times how far
    Vector Along(const Vector& place, const Vector& way, double far)
    {
        return {Single(way.x * far + place.x), Single(way.y * far + place.y), Single(way.z * far + place.z)};
    }
    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    // Compares two texts of the game's memory
    bool SameText(uint32_t a, uint32_t b)
    {
        for (;; ++a, ++b)
        {
            const uint32_t letter = Load8(a);
            if (letter != Load8(b))
                return false;
            if (letter == 0)
                return true;
        }
    }
}

// Notes when a picture was shown on the screen, and hands that to who measures how long pictures take.
//   In:  r3 the time, 64 bits
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82192768, picture_note_shown, {
    constexpr uint32_t kNotes = kFrameTimes + 4840, kFreeNotes = kFrameTimes + 4848;
    constexpr uint32_t kNote = kFrameTimes + 4864, kNoteBytes = 96, kFirstText = 0x82000FB0, kSecondText = 0x82000FC0;
    const uint64_t time = ctx.r3.u64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t begun = Load32(kScreenPictures + 4);  // the lower half is enough
    Store64(kFrameTimes + 4936, time);
    atomics::Barrier();
    Store64(kFrameTimes + 4944, uint64_t(int64_t(int32_t(begun - uint32_t(time)))));
    Store64(kFrameTimes + 4920, uint64_t(Call(ctx, base, system_milliseconds)));

    // Whoever measures has put empty notes on a list that several threads may use. Fill one and give it back on another list
    const uint32_t note = Call(ctx, base, __imp__InterlockedPopEntrySList, kFreeNotes);
    atomics::Barrier();
    if (note != 0)
    {
        for (uint32_t i = 0; i < kNoteBytes; i += 8)
            Store64(note + i, Load64(kNote + i));
        atomics::Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kNotes, note);
    }

    // How long the two parts of the work took, for the tools of the console
    const uint32_t first = Load32(kFrameTimes + 12), second = Load32(kFrameTimes + 20), end = Load32(kFrameTimes + 68);
    const auto Tell = [&](uint32_t from, uint32_t text) {
        ctx.f1.f64 = ToReal(end - from);
        return Call(ctx, base, debugger_begin_part, 0u, text);
    };
    Tell(first, kFirstText);
    return Tell(second, kSecondText);
})

// Gives the graphics chip the table that makes the colors on the screen as bright as the player likes, if something about that has changed.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82195780, screen_update_brightness, {
    // {which way (a whole number), 2 numbers, how the screen is used (a whole number), 6 numbers}: as wanted, and as it was set last
    constexpr uint32_t kWanted = 0x827BB578, kBytes = 40;
    constexpr uint32_t kFormatBits = 63, kSmallFormat = 6, kSmallTable = 0, kLargeTable = 1536;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3088);
    const uint32_t use = Call(ctx, base, stored_settings_get_brightness);
    Store32(kWanted + 12, use);

    const auto SameNumbers = [&] {
        for (const uint32_t at : {4u, 8u, 28u, 32u, 36u, 16u, 20u, 24u})
            if (Real(kWanted + at) != Real(kBrightnessSet + at))
                return false;
        return true;
    };
    // Nothing has changed
    if (Load32(kWanted) == Load32(kBrightnessSet) && use == Load32(kBrightnessSet + 12) && SameNumbers())
        return use;
    Copy(kBrightnessSet, kWanted, kBytes);

    // The table looks different for each way in which the screen's picture stores its colors
    const uint32_t picture = Call(ctx, base, drawing_table_find_entry, kDrawTargetTable, 1u);
    if ((Load32(picture + 76) & kFormatBits) == kSmallFormat)
    {
        // Large pictures: a table with 16 bits for each color
        const uint32_t table = frame.Address(kSmallTable);
        Call(ctx, base, screen_make_brightness_table, kWanted, table);
        return Call(ctx, base, D3DDevice_SetGammaRamp, Load32(kDevice), 0u, table);
    }
    const uint32_t table = frame.Address(kLargeTable);
    Call(ctx, base, brightness_table_fill, kWanted, table);
    return Call(ctx, base, D3DDevice_SetPWLGamma, Load32(kDevice), 0u, table);
})

// Chooses how the graphics chip reads a texture between its points, and between its smaller copies.
//   In:  r3 the device; r4 which texture slot; r5 how many points it looks at, only for the ways 3 to 6; r6 the way, 0 to 7
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82195E88, texture_set_filter_mode, {
    constexpr uint32_t kPoint = 0, kLinear = 1, kAnisotropic = 4;  // the chip's own numbers
    constexpr uint32_t kSmooth = 0, kPoints = 1, kSmoothOneCopy = 2, kSharpAtAngles = 6, kCompare = 7;
    constexpr uint32_t kCopyFilterBits = 0x01800000, kCopyFilterShift = 23;
    const uint32_t device = ctx.r3.u32, slot = ctx.r4.u32, looksAt = ctx.r5.u32, way = ctx.r6.u32;
    const bool isSharp = way > kSmoothOneCopy && way <= kSharpAtAngles;
    const uint32_t larger = way == kPoints ? kPoint : kLinear;
    Call(ctx, base, device_set_min_filter, device, slot, isSharp ? kAnisotropic : larger);
    uint32_t result = Call(ctx, base, device_set_mag_filter, device, slot, larger);

    // Between the smaller copies of the texture: mix two of them, or take the nearest one
    const uint32_t copies = way == kSmooth || isSharp ? kLinear : kPoint;
    const uint32_t settings = device + 1164 + slot * 24;
    Store32(settings, (Load32(settings) & ~kCopyFilterBits) | copies << kCopyFilterShift);
    // And note that the chip has to be told about this slot
    const uint32_t shift = (slot + 32) & 127;
    Store64(device + 24, Load64(device + 24) | (shift < 64 ? uint64_t(1) << 63 >> shift : 0));

    if (isSharp)
        return Call(ctx, base, device_set_max_anisotropy, device, slot, looksAt - 2);
    if (way == kCompare)
    {
        // The chip compares what it reads (how far away the nearest thing is) with a number, for shadows
        Call(ctx, base, sub_825A5F08, device, slot, 1u);
        Call(ctx, base, sub_825A5E18, device, slot, 0u);
        result = Call(ctx, base, sub_825A5D48, device, slot, 0u);
    }
    return result;
})

// Chooses how what is drawn mixes with what is already in the picture.
//   In:  r3 the device; r4 the way, 0 to 12
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82196118, device_set_mixing, {
    // The chip's own numbers. "Old" is what is in the picture already, "alpha" how solid something is
    constexpr uint32_t kZeroTimes = 0, kOnce = 1, kNewColor = 4, kAlpha = 6, kOneLessAlpha = 7, kOldColor = 8, kOldAlpha = 10;
    constexpr uint32_t kAdd = 0, kLarger = 3, kUseMixColor = 0x000E0001;
    struct Mixing
    {
        uint32_t operation, newTimes, oldTimes;
    };
    static constexpr Mixing kWays[] = {
        {},                                 // 0: covers what is there
        {kAdd, kOnce, kOnce},               // 1: like light
        {kAdd, kOldColor, kZeroTimes},      // 2: like colored glass
        {kAdd, kAlpha, kOneLessAlpha},      // 3: as solid as its alpha says
        {kAdd, kOldColor, kNewColor},       // 4: colored glass, twice as strong
        {kAdd, kOnce, kOneLessAlpha},       // 5: as 3, with colors that were made darker by their alpha before
        {kLarger, kOnce, kOnce},            // 6: the brighter one counts
        {kAdd, kOnce, kOneLessAlpha},       // 7: the same as 5
        {kAdd, kOldAlpha, kOnce},           // 8: light, where the picture's alpha allows it
        {kAdd, kAlpha, kOnce},              // 9: light, as strong as its alpha says
        {kAdd, kOneLessAlpha, kAlpha},      // 10: as 3, the other way round
    };
    constexpr uint32_t kCovers = 0, kWithBlack = 11, kWithWhite = 12;
    const uint32_t device = ctx.r3.u32, way = ctx.r4.u32;
    if (way > kWithWhite)
        return device;
    if (way == kCovers)
        return Call(ctx, base, device_set_blend_enable, device, 0u);
    if (way == kWithBlack || way == kWithWhite)
    {
        // Mixes with one color that is the same everywhere
        Call(ctx, base, device_set_blend_color, Load32(kDevice), way == kWithBlack ? 0u : 0xFFFFFFFF);
        return Call(ctx, base, device_set_blend_control, Load32(kDevice), 0u, kUseMixColor);
    }
    Call(ctx, base, device_set_blend_enable, device, 1u);
    Call(ctx, base, device_set_blend_operation, device, kWays[way].operation);
    Call(ctx, base, device_set_source_blend, device, kWays[way].newTimes);
    return Call(ctx, base, device_set_destination_blend, device, kWays[way].oldTimes);
})

// In which direction does an AI character have to look, move or shoot for something that it wants to?
//   In:  r3 what it wants {+0 what kind of goal, -1 to 7, +4 which one, or a place or direction}; r4 the character; r5 what for: 0 its
//        body, 1 its body when it moves, 2 its eyes, 3 its weapon; r6 where a shot starts, or 0 = from its weapon; r7 where to put the
//        direction; r8 where to put 1 when the goal is a place, r9 where to put that place, or 0
//   Out: r3 (byte) = 1 if there is a direction
// (name unconfirmed)
H3_REPLACE_INT(821963B0, actor_get_direction_to_goal, {
    constexpr uint32_t kWalksAhead = 0, kProp = 1, kTarget = 2, kPlace = 3, kPlaceOnObject = 4, kDirection = 5, kHeard = 6, kObject = 7;
    constexpr uint32_t kForMoving = 1, kForEyes = 2, kForWeapon = 3, kLives = 4099, kVehicle = 7, kFlyer = 8, kStands = 4;
    const uint32_t goal = ctx.r3.u32, handle = ctx.r4.u32, purpose = ctx.r5.u32, shotStart = ctx.r6.u32, direction = ctx.r7.u32;
    const uint32_t isPlaceAt = ctx.r8.u32, placeAt = ctx.r9.u32;
    const bool forWeapon = purpose == kForWeapon;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t place = frame.Address(32), from = frame.Address(48), marker = frame.Address(64);
    const uint32_t actor = Actor(ctx, handle);
    const double zero = Real(kZero);

    // Where somebody's middle is, or the head: characters are looked in the eye, unless it is about shooting
    const auto FindObject = [&](uint32_t object) {
        const uint32_t data = Data(ctx, object);
        if ((ShiftBit(Load8(data + 154)) & kLives) == 0 || forWeapon)
            Call(ctx, base, object_get_aim_point, object, place);
        else if (Load32(data + 380) == kNone)
            Call(ctx, base, object_get_head_position, object, place);
        else
            Call(ctx, base, unit_get_eye_place, object, place);
    };
    // Where something was that the character only remembers. It looks at the right height then
    const auto FindRemembered = [&](uint32_t memory, uint32_t prop) {
        if (Load32(memory) == kNone)
            return false;
        Call(ctx, base, ai_point_get_world_position, memory + 76, place);
        if (!forWeapon)
            Call(ctx, base, object_get_point, Load32(prop + 16), 1u, place, 0u, 0u, 0u, place);
        return true;
    };
    // 1 and 2: the character sees it, or knows exactly where it is
    const auto IsKnownWell = [&](uint32_t prop) { return Byte(prop + 28) >= 1 && Byte(prop + 28) <= 2; };

    // First: a place, a direction, or nothing
    bool found = false, isPlace = false;
    switch (Load32(goal))
    {
    case kWalksAhead:
    {
        if ((Load32(actor + 1720) & 1) == 0)
            break;
        found = true;
        // Where the character is going
        Copy(direction, actor + 2056, 12);
        // Close to a corner of its path it already looks along the next part
        const uint32_t path = actor + 1836;
        const int32_t step = Byte(path + 63);
        const bool follows = Load8(path) != 0 && Load16(actor + 1828) == 1;
        if (!follows || Load32(actor + 904) != kNone || Load16(actor + 768) != kStands || step >= Byte(path + 62) - 1)
            break;
        const Vector way = ReadVector(actor + 2056);
        if (Single(std::sqrt(Sum(way.y, way.y, way.x, way.x, way.z, way.z))) < Real(kOne))
        {
            const uint32_t corner = path + uint32_t(step) * 28;
            Call(ctx, base, marker_points_vector, corner + 76, corner + 104, direction);
        }
        break;
    }
    case kProp:
    {
        const uint32_t which = Load32(goal + 4);
        if (which == kNone)
            break;
        const uint32_t prop = TlsElement(ctx, tls::kPropReferences, which, 60), memory = Call(ctx, base, prop_reference_position, prop);
        isPlace = found = true;
        if (IsKnownWell(prop))
            FindObject(Load32(prop + 16));
        else
            found = Byte(prop + 28) >= 1 && FindRemembered(memory, prop);
        break;
    }
    case kTarget:
    {
        if (Load32(actor + 1196) == kNone)
            break;
        const uint32_t prop = TlsElement(ctx, tls::kPropReferences, Load32(actor + 1196), 60), memory = Call(ctx, base, prop_reference_position,
            prop);
        isPlace = found = true;
        if (!IsKnownWell(prop))
        {
            found = FindRemembered(memory, prop);
            break;
        }
        if (!forWeapon)
        {
            const uint32_t object = Load32(prop + 16), data = Data(ctx, object);
            if ((ShiftBit(Load8(data + 154)) & kLives) != 0 && Load32(data + 380) != kNone)
                Call(ctx, base, unit_get_eye_place, object, place);
            else
                Copy(place, memory + 56, 12);
            break;
        }
        // A weapon aims at a certain spot of a large enemy. The character chooses it once
        constexpr uint32_t kHasChosen = 2;
        const uint32_t object = Call(ctx, base, prop_get_object, Load32(prop + 12));
        if ((Load16(actor + 1188) & kHasChosen) == 0)
        {
            Call(ctx, base, actor_choose_aim_point, handle, object);
            Store16(actor + 1188, Load16(actor + 1188) | kHasChosen);
        }
        const uint32_t spot = Load32(actor + 1200);
        if (spot != 0 && uint16_t(Call(ctx, base, object_markers_get, object, spot, marker, 1u, 0u)) != 0)
            Copy(place, marker + 96, 12);
        else
            Copy(place, memory + 16, 12);
        break;
    }
    case kPlace:
        Copy(place, goal + 4, 12);
        isPlace = found = true;
        break;
    case kPlaceOnObject:
        Call(ctx, base, ai_point_get_world_position, goal + 4, place);
        isPlace = found = true;
        break;
    case kDirection:
        Copy(direction, goal + 4, 12);
        found = true;
        break;
    case kHeard:
        if (Short(actor + 1220) <= 0)
            break;
        Copy(place, actor + 1244, 12);
        isPlace = found = true;
        break;
    case kObject:
    {
        const uint32_t object = Load32(goal + 4);
        if (object == Load32(actor + 20) || object == kNone)
            break;
        FindObject(object);
        isPlace = found = true;
        break;
    }
    default:
        break;
    }
    if (!found)
        return 0u;

    // Then: the direction from the character to that place
    uint32_t result = 1;
    if (forWeapon && isPlace)
    {
        // For a shot: from the weapon, or from where the caller says
        const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, handle);
        if (shotStart != 0)
            Copy(from, shotStart, 12);
        else
            Call(ctx, base, actor_get_shot_start, handle, ~Load32(actor + 1720) >> 13 & 1, from);
        result = 0;
        if (weapon != kNone)
        {
            // Shots that fall or take their time need another direction
            for (const uint32_t argument : {20u, 12u, 4u})
                Store32(frame.Address(argument), 0);
            result = Call(ctx, base, actor_aim_weapon, handle, weapon, 0u, from, place, 0u, direction);
        }
        if (!True(result))
        {
            WriteVector(direction, Difference(ReadVector(place), ReadVector(from)));
            // Give the direction a length of 1
            Call(ctx, base, vector3d_normalize, direction);
            result = ctx.f1.f64 > zero ? 1 : 0;
        }
    }
    else
    {
        if (isPlace)
            WriteVector(direction, Difference(ReadVector(place), ReadVector(purpose < kForEyes ? actor + 856 : actor + 844)));
        const uint32_t body = Load32(actor + 20);
        if (purpose == kForMoving && body != kNone)
        {
            const uint32_t data = Data(ctx, body), kind = Load32(data + uint32_t(Short(data + 358)));
            const Vector wanted = ReadVector(direction);
            if (kind == kVehicle || kind == kFlyer)
            {
                // Such a body can only turn around its own upright axis: take out what points along that axis
                const Vector up = ReadVector(data + 108);
                const Vector aside = {Single(wanted.z * up.y - Single(wanted.y * up.z)), Single(wanted.x * up.z - Single(up.x * wanted.z)),
                                      Single(up.x * wanted.y - Single(wanted.x * up.y))};
                WriteVector(direction, {Single(aside.y * up.z - Single(aside.z * up.y)), Single(aside.z * up.x - Single(aside.x * up.z)),
                                  Single(aside.x * up.y - Single(aside.y * up.x))});
            }
            else
            {
                StoreFloat(direction + 8, zero);  // on the ground
            }
        }
        Call(ctx, base, vector3d_normalize, direction);
        result = ctx.f1.f64 > zero ? 1 : 0;
    }
    if (True(result) && isPlace && isPlaceAt != 0 && placeAt != 0)
    {
        Store8(isPlaceAt, 1);
        Copy(placeAt, place, 12);
    }
    return result;
})

// The game goes to other parts of a level (a "zone set"): asks for what has to be loaded for them.
//   In:  r3 which set, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82199178, zone_set_request, {
    const uint32_t which = ctx.r3.u32, game = TlsSlot(ctx, kGame);
    GuestFrame frame(ctx, base, 32);
    // The sets are in the level's file, 36 bytes each {.., +12 which designers' zones it has, .., +20 which it must not have}
    const auto SetField = [&](uint32_t field) {
        return which == kNone ? 0 : Load32(Load32(Load32(kScenario) + 88) + which * 36 + field);
    };
    const uint32_t zonesNow = Load32(game + 4), stay = SetField(12) & zonesNow;
    if (stay == 0)
        return Call(ctx, base, zone_set_choose, which);

    // Some of what is there now is needed further on. {these zones, others}: as it is now, and without what the new set forbids
    const uint32_t others = Load32(game + 8), last = Load32(game + 12), always = Load32(kActiveZones);
    const uint32_t zones = frame.Address(0);
    Store32(zones, others);
    Store32(zones + 4, last);
    Store32(zones + 8, others & ~SetField(20));
    Store32(zones + 12, last);
    return Call(ctx, base, game_change_structure_bsps, which, zonesNow, stay, always | stay, zones, always);
})

// Goes on to the next place for a saved game, when saving in this one has failed five times in a short time.
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8219B440, game_save_try_next_place, {
    constexpr uint32_t kStarted = kSavedGames + 0x1F340, kFailures = kSavedGames + 0x1F344, kSeconds = 0x82026480;  // 8
    const uint32_t unchanged = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Is a saved game being written right now?
    if (Load8(kSavedGames + 2) != 0 && Load8(kSavedGames + 3) != 0)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        if (Single(Single(double(Load32(time + 12) - Load32(kStarted))) * Real(time + 8)) < Real(kSeconds))
        {
            // It failed again within 8 seconds
            const int32_t failures = int16_t(Load16(kFailures) + 1);
            Store16(kFailures, uint32_t(failures));
            if (failures < 5)
                return unchanged;
            // There are several places in turn; behind the last one comes the first
            const int32_t next = int32_t(Load32(kSavedGames + 8) + 1), places = int32_t(Load32(kSavedGames + 4));
            Store8(kSavedGames + 2, 1);
            Store8(kSavedGames + 3, 0);
            Store32(kSavedGames + 8, places == 0 ? uint32_t(next) : uint32_t(int64_t(next) % places));
            return unchanged;
        }
    }
    Store16(kFailures, 0);
    return unchanged;
})

// Writes the game as it is now into the file that holds the saved game of a level, for later.
//   In:  r3 the name of the level or the game
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219B970, game_save_to_file, {
    constexpr uint32_t kMemory = kSavedGames + 0x1F348, kBytes = 0x7E0000, kToWrite = 2, kWaitLong = 200, kMultiplayer = 2;
    constexpr uint32_t kIsBusy = 0x828A1F74;
    const uint32_t name = ctx.r3.u32, game = TlsSlot(ctx, kGame);
    GuestFrame frame(ctx, base, 464);
    const uint32_t file = frame.Address(16);

    // While the player plays, the game goes on; otherwise it may wait for the file
    uint32_t wait = 0;
    if (Byte(game + 20) == int32_t(kMultiplayer) || True(Call(ctx, base, game_is_playback)))
        wait = kWaitLong;
    else if (game != 0 && Load8(game + 0xF820) != 0 && Load8(game) == 0 && Load8(game + 1) != 0)
        Store8(Load32(kSimulation + 20) + 52, 1);  // there is a game to go on with
    Call(ctx, base, game_memory_before_saving, wait);

    // Make the file if there is none, and write the game's memory into it
    const uint32_t memory = Load32(kMemory);
    uint32_t written = 0;
    Call(ctx, base, folder_make_all, file);
    if (!True(Call(ctx, base, file_exists, file)))
        Call(ctx, base, file_create, file);
    if (True(Call(ctx, base, file_open, file, kToWrite, frame.Address(0))))
    {
        written = Call(ctx, base, file_write, file, kBytes, memory);
        Call(ctx, base, file_close, file);
    }
    uint32_t result = Call(ctx, base, game_state_change_tell_first, wait);

    // Somebody waited for this very game
    if (Load8(kMatchFileState + 1) == 0)
        return result;
    result = Call(ctx, base, game_strncmp, kMatchFileState + 12, name, 128u);
    if (result != 0)
        return result;
    if (True(written) && Load8(kIsBusy) == 0)
    {
        Store8(frame.Address(288), 0);
        Call(ctx, base, main_suspend_count_change, 1u);
        result = Call(ctx, base, main_suspend_count_change, 0u);
    }
    Store8(kMatchFileState + 1, 0);
    return result;
})

// Is this the start of a saved game that this version of the game can load?
//   In:  r3 its first part {+0 which map, +8 name, .., +264 version of the game, .., +304 settings}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8219BDA0, saved_game_is_valid, {
    constexpr uint32_t kMapNow = kSavedGames + 0x1F358;
    const uint32_t saved = ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    if (!True(Call(ctx, base, text_is_allowed_language, saved + 264)) || Load32(saved) != Load32(kMapNow) || Load8(saved + 8) == 0)
        return 0u;
    return True(Call(ctx, base, game_options_are_valid, saved + 304)) ? 1u : 0u;
})

// Does a saved game belong to the game that is played now?
//   In:  r3 the first part of one (see saved_game_is_valid), r4 of the other
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8219C018, saved_game_matches, {
    constexpr uint32_t kLevelChoice = 0xF940;
    const uint32_t now = ctx.r3.u32, saved = ctx.r4.u32;
    if (!True(Call(ctx, base, saved_game_is_valid, saved)))
        return 0u;
    // The same version of the game, the same level, difficulty and rules
    if (!SameText(now + 8, saved + 8) || Load32(now + 296) != Load32(saved + 296))
        return 0u;
    if (!True(Call(ctx, base, game_options_match, now + 304, saved + 304)))
        return 0u;
    return True(Call(ctx, base, level_choice_equal, now + kLevelChoice, saved + kLevelChoice)) ? 1u : 0u;
})

// Puts two placements of parts together: how something is placed that is fixed to something else (a hand to an arm).
//   In:  r3 the outer one {rotation of 4 numbers, +16 place, +28 how large}; r4 the inner one; r5 where to put the result, may be one of
//        them
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219D0C8, placement_multiply, {
    constexpr uint32_t kBytes = 32;
    const uint32_t result = ctx.r5.u32;
    uint32_t outer = ctx.r3.u32, inner = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Work with a copy of what the result will be written over
    const uint32_t copy = frame.Address(0);
    if (outer == result)
    {
        Copy(copy, outer, kBytes);
        outer = copy;
    }
    if (inner == result)
    {
        Copy(copy, inner, kBytes);
        inner = copy;
    }
    // Turn: both rotations one after the other. The place of the inner one is turned, too
    Call(ctx, base, quaternion_multiply, outer, inner, result);
    const uint32_t leftover = Call(ctx, base, quaternion_transform_vector, outer, inner + 16, result + 16);

    // Make it as large as the outer one says
    const double size = Real(outer + 28);
    if (size == Real(kOne))
    {
        StoreFloat(result + 28, Real(inner + 28));
    }
    else
    {
        // And move it to where the outer one is
        for (uint32_t axis = 16; axis < 28; axis += 4)
            StoreFloat(result + axis, Single(Real(result + axis) * size));
        StoreFloat(result + 28, Single(Real(inner + 28) * Real(outer + 28)));
    }
    for (uint32_t axis = 16; axis < 28; axis += 4)
        StoreFloat(result + axis, Single(Real(outer + axis) + Real(result + axis)));
    return leftover;
})

// How far apart are two pieces of lines, where they are closest?
//   In:  r3 where the first starts, r4 the way to its end; r5 where the second starts, r6 the way to its end
//   Out: f1 = the distance times itself
// (name unconfirmed)
H3_REPLACE_FLOAT(8219D4E0, segments_distance_squared, {
    const uint32_t firstAt = ctx.r3.u32, firstWayAt = ctx.r4.u32, secondAt = ctx.r5.u32, secondWayAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const Vector first = ReadVector(firstAt), firstWay = ReadVector(firstWayAt), second = ReadVector(secondAt), secondWay = ReadVector(secondWayAt);
    const Vector apart = Difference(second, first);
    const double zero = Real(kZero), one = Real(kOne), almostNothing = Real(kAlmostNothing);

    // Where both are closest, as a part of each way: 0 = at the start, 1 = at the end
    double onFirst = zero, onSecond = zero;
    // At a right angle to both. It has no length if both run in the same direction
    const Vector normal = Cross(firstWay, secondWay);
    const double size = Sum(normal.y, normal.y, normal.z, normal.z, normal.x, normal.x);
    if (!(std::fabs(size) < almostNothing))
    {
        // They have different directions. The endless lines are closest here:
        const double scale = Single(one / size);
        const Vector unit = {Single(normal.x * scale), Single(normal.y * scale), Single(normal.z * scale)};
        const Vector a = Cross(apart, secondWay), b = Cross(apart, firstWay);
        onFirst = Sum(a.y, unit.y, a.z, unit.z, a.x, unit.x);
        onSecond = Sum(b.y, unit.y, b.z, unit.z, b.x, unit.x);

        const bool outsideFirst = onFirst < zero || onFirst > one, outsideSecond = onSecond < zero || onSecond > one;
        if (outsideFirst || outsideSecond)
        {
            // That is beyond an end, so an end is the closest: look how far it is from the other line. The nearer one counts
            const uint32_t end = frame.Address(0);
            double nearest = Real(kLargest), other = nearest;
            if (outsideFirst)
            {
                WriteVector(end, Along(first, firstWay, onFirst < zero ? zero : one));
                Call(ctx, base, point_segment_distance_squared, end, secondAt, secondWayAt);
                nearest = ctx.f1.f64;
            }
            if (outsideSecond)
            {
                WriteVector(end, Along(second, secondWay, onSecond < zero ? zero : one));
                Call(ctx, base, point_segment_distance_squared, end, firstAt, firstWayAt);
                other = ctx.f1.f64;
            }
            return nearest > other ? other : nearest;
        }
    }
    else
    {
        // They run side by side. Take the middle of the part where both are
        const double same = Sum(firstWay.y, secondWay.y, firstWay.z, secondWay.z, firstWay.x, secondWay.x);
        const auto MiddleOn = [&](const Vector& way, bool backwards) {
            const double length = Sum(way.z, way.z, way.y, way.y, way.x, way.x);
            if (!(length > almostNothing))
                return zero;
            const double scale = Single(one / length);
            double start = Single(Sum(way.y, apart.y, way.z, apart.z, way.x, apart.x) * scale);
            if (backwards)
                start = ppc::Neg(start);
            const double finish = Single(scale * same + start);
            return Single(Single(ClampToUnit(finish) + ClampToUnit(start)) * Real(kHalf));
        };
        onFirst = MiddleOn(firstWay, false);
        onSecond = MiddleOn(secondWay, true);
    }
    // The two points, and how far apart they are
    const Vector between = Difference(Along(second, secondWay, onSecond), Along(first, firstWay, onFirst));
    return Sum(between.y, between.y, between.z, between.z, between.x, between.x);
})

// Adds something to the list of work on files, which another thread does (reading, writing, closing).
//   In:  r3 what to do; r4 the details, 288 bytes; r5 how urgent; r6 what to call afterwards; r7 where a 1 is put when it is done;
//        r8 (byte) not 0 = wait if the list is full
//   Out: r3 = a number for this piece of work, or -1 when the list is full
// (name unconfirmed)
H3_REPLACE_INT(8219EC48, file_work_add, {
    constexpr uint32_t kFree = 0x827CFF10 + 7804, kCounter = 0x827CFF10 + 7816;  // the unused entries; how many were asked for
    constexpr uint32_t kInside = kLocks + 2096, kLock = kLocks + 2100, kDetailsBytes = 288;
    const uint32_t work = ctx.r3.u32, details = ctx.r4.u32, urgent = ctx.r5.u32, after = ctx.r6.u32, doneAt = ctx.r7.u32;
    const bool mayWait = True(ctx.r8.u32);
    Store32(kCounter, Load32(kCounter) + 1);
    atomics::Barrier();
    atomics::Exchange(base, doneAt, 0);
    uint32_t entry = 0;
    while (true)
    {
        // Only one thread at a time may take an entry from the list
        Call(ctx, base, lock_take_and_wait, 0u);
        entry = Load32(kFree);
        if (entry != 0)
        {
            Store32(kFree, Load32(entry + 308));
            Store32(entry + 308, 0);
        }
        atomics::Add(base, kInside, uint32_t(-1));
        Call(ctx, base, mutant_release, Load32(kLock));
        if (entry != 0)
            break;
        if (!mayWait)
            return kNone;
        // Let the other threads get something done
        Call(ctx, base, main_idle);
        Call(ctx, base, SwitchToThread);
    }
    Call(ctx, base, memory_copy, entry + 8, details, kDetailsBytes);
    Store32(entry + 304, doneAt);
    Store32(entry, work);
    Store32(entry + 300, after);
    Store32(entry + 296, urgent);
    return Call(ctx, base, file_work_enqueue, entry);
})

// Closes the file in which a thread writes down what happens, after everything that is still waiting was written.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219F488, noted_events_close, {
    constexpr uint32_t kNotesSlot = 152, kLockNumber = 57, kIsDone = 0x82084F90;
    constexpr uint32_t kWritten = 0x5A00C, kIsOpen = 0x5A010, kClose = 9, kUrgent = 8, kAfterClosing = 0x821EFC68;
    GuestFrame frame(ctx, base, 352);
    const uint32_t hasLock = frame.Address(0), done = frame.Address(4), details = frame.Address(16);

    // A thread without notes of its own uses the shared ones, one thread at a time
    Store8(hasLock, 0);
    if (TlsSlot(ctx, tls::kPreferences) == 0)
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, kLockNumber);
        Store8(hasLock, 1);
        Store32(Load32(ctx.r13.u32) + kNotesSlot, kSharedGameState);
    }
    const auto WaitFor = [&](uint32_t signal) { Call(ctx, base, wait_until_done, signal, kIsDone, 0u, 0u, 0u, 0u); };
    const uint32_t file = Load32(TlsSlot(ctx, tls::kPreferences) + 4);
    if (file != 0 && file != kNone)
    {
        // What is being written, then what is still in memory
        WaitFor(TlsSlot(ctx, tls::kPreferences) + kWritten);
        Call(ctx, base, noted_events_write);
        WaitFor(TlsSlot(ctx, tls::kPreferences) + kWritten);

        const uint32_t toClose = Load32(TlsSlot(ctx, tls::kPreferences) + 4);
        Store32(done, 0);
        Call(ctx, base, memory_fill, details, 0u, 288u);
        Store32(details, toClose);
        Call(ctx, base, file_work_add, kClose, details, kUrgent, kAfterClosing, done, 1u);
        WaitFor(done);
        const uint32_t notes = TlsSlot(ctx, tls::kPreferences);
        Store8(kGameWasSaved, 1);
        Store8(notes + kIsOpen, 0);
    }
    return Call(ctx, base, stored_settings_release, hasLock);
})
