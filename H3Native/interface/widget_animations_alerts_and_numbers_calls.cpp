// Functions for the parts of menus ("widgets"): their animations and corners, player pictures from files, alerts, the theater's lobby,
// numbers on the player's display, and the lists of data that a menu shows.
//
// A widget is {functions, .., +8 kind, +12 to +15 settings (one byte each), .., +28 what is inside it, .., +40 the next one, ..}.
// Its functions are called by their place in the list: 20 which line of a list it shows, 36 its definition, 40 its rectangle...
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(82095E28, player_message_find);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(82134408, output_user_get_prompt);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(82198168, usnzappendf);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486A48, screen_set_text_of_part);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A510, widget_update_inside);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248CC38, widget_mix_colors);
H3_GAME_FUNCTION(8248CE38, widget_move_between);
H3_GAME_FUNCTION(8248CF68, menu_animation_get_scale);
H3_GAME_FUNCTION(8248D128, widget_animation_apply_place);
H3_GAME_FUNCTION(8248D2E0, widget_animate_position);
H3_GAME_FUNCTION(8248D3C0, menu_animation_get_number_pair);
H3_GAME_FUNCTION(82491F68, picture_widget_drop);
H3_GAME_FUNCTION(82492608, picture_widget_get_size);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(824A1958, data_list_line_is_shown);
H3_GAME_FUNCTION(824A1F10, lobby_choose_thing);
H3_GAME_FUNCTION(824A6450, dynamic_picture_new);
H3_GAME_FUNCTION(824A6678, dynamic_picture_get);
H3_GAME_FUNCTION(824C0E18, alert_find_message);
H3_GAME_FUNCTION(824E34A0, widget_update_text_bounds);
H3_GAME_FUNCTION(824E4700, widget_quad_rotate);
H3_GAME_FUNCTION(824E4878, widget_quad_scale);
H3_GAME_FUNCTION(824EFFF8, dynamic_picture_forget);
H3_GAME_FUNCTION(824F0F90, lobby_screen_update);
H3_GAME_FUNCTION(824F2BC8, session_get_rules_if_lobby);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace names = h3::native::names;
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


    // An entry of the table of pictures {(2 bytes) its handle's upper half, .., +4 is it used, +8 state: 2 ready, +12 the picture}, or 0
    uint32_t PictureEntry(uint32_t handle)
    {
        const uint32_t table = Load32(kDynamicPictures), index = handle & 0xFFFF;
        if (handle == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        const int32_t salt = Short(entry);
        return salt != 0 && salt == int32_t(handle) >> 16 ? entry : 0;
    }

    // One of the menu's sources of data (they are at +404, their number at +532), by its name. 0 when there is none
    uint32_t SourceOf(uint32_t screen, uint32_t name)
    {
        for (int32_t i = 0; i < int32_t(Load32(screen + 532)); ++i)
            if (const uint32_t source = Load32(screen + 404 + uint32_t(i) * 4); Load32(source + 4) == name)
                return source;
        return 0;
    }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // The first entry of a list of data that is to be shown, from one on, forwards (1) or backwards (-1); NONE when there is none.
    // Function 108 tells how many entries the list has; at +264 is the number of conditions that leave some out
    uint32_t NextShown(PPCContext& ctx, uint8_t* base, uint32_t list, int32_t entry, int32_t step)
    {
        const int32_t count = int32_t(CallMethod(ctx, base, list, 108));
        if (int32_t(Load32(list + 264)) > 0)
            while (entry >= 0 && entry < count && !True(Call(ctx, base, data_list_line_is_shown, list, uint32_t(entry))))
                entry += step;
        return entry >= 0 && entry < count ? uint32_t(entry) : kNone;
    }
}

// Gives a widget's rectangle, as its definition has it.
//   In:  r3 the widget; r4 where to put it, 16 bytes
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8248B870, widget_get_defined_rectangle, {
    const uint32_t out = ctx.r4.u32;
    Copy(out, CallMethod(ctx, base, ctx.r3.u32, 36) + 16, 16);
    return out;
})

// Gives the four corners of a widget on the screen, with what its animations change: size, angle and place.
//   In:  r3 the widget {.., +80 what the animations give {.., +48 place, +60 size, +68 around which point, +80 sine and cosine, +88 around
//        which point}}; r4 where to put the corners, {x, y} each; r5, r6 and r7 (bytes) 1 to use the place, the size, the angle
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8248B8D8, widget_get_corners, {
    const uint32_t widget = ctx.r3.u32, out = ctx.r4.u32, animated = widget + 80;
    const bool isMoved = True(ctx.r5.u32), isScaled = True(ctx.r6.u32), isTurned = True(ctx.r7.u32);
    GuestFrame frame(ctx, base, 64);
    // Its own box, from which the four corners follow
    const uint32_t box = frame.Address(0);  // {left, right, top, bottom}
    CallMethod(ctx, base, widget, 40, box);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Copy(out + i * 8, box + (i / 2) * 4, 4);
        Copy(out + i * 8 + 4, box + 8 + (i % 2) * 4, 4);
    }
    // Larger or smaller, then turned around a point, then moved
    if (isScaled)
        Call(ctx, base, widget_quad_scale, out, animated + 68, animated + 60);
    if (isTurned)
    {
        ctx.f1.f64 = Real(animated + 80);
        ctx.f2.f64 = Real(animated + 84);
        Call(ctx, base, widget_quad_rotate, out, animated + 88);
    }
    if (!isMoved)
        return out;
    const double right = Real(animated + 48), down = Real(animated + 52);
    for (uint32_t corner = out; corner != out + 32; corner += 8)
    {
        StoreFloat(corner, Single(Real(corner) + right));
        StoreFloat(corner + 4, Single(Real(corner + 4) + down));
    }
    return out;
})

// Gives the line after another one in a list.
//   In:  r3 the line's widget; r4 (byte) 1: only a line that shows something
//   Out: r3 = the next line's widget, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C1E8, widget_get_next_line, {
    const bool isUsedOnly = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    const uint32_t next = Call(ctx, base, widget_find_child_by_type_second_list, ctx.r3.u32, widgets::kLine);
    if (next != 0 && isUsedOnly && CallMethod(ctx, base, next, 20) == kNone)
        return 0;
    return next;
})

// Works out what an animation gives a widget at a moment: color, place, size, angle, and two more. Each of them has its own list of
// moments ("keys"); the values between two of them are mixed.
//   In:  r3 for which kind of screen; r5 when it began and r6 the present time, in milliseconds; r7 the animation: the tags of its
//        seven lists; r8 where to put what it gives; r9 a scale for the places; ninth argument (byte) 1: on top of what is there
//        already; tenth where to put (byte) 1 when it is over
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248C2C8, widget_animation_evaluate, {
    enum Part : uint32_t { kColor, kPlace, kSize, kAngle, kPicturePlace, kNumbers, kFrame, kParts };
    // For each part: where its tag is in the animation, and the size of one key {when, values...}
    static constexpr uint32_t kTagPlaces[kParts] = { 20, 36, 68, 52, 84, 100, 116 };
    static constexpr uint32_t kKeySizes[kParts] = { 32, 28, 36, 32, 24, 20, 20 };
    constexpr uint32_t kShortest = 0x8319A560, kSixtieth = 0x820585D8, kForever = 0x7FFFFFFF;  // (kShortest is filled at the first use)
    enum Flag : uint32_t { kLoops = 1, kBackAndForth = 2 };
    const uint32_t kind = ctx.r3.u32, start = ctx.r5.u32, now = ctx.r6.u32, animation = ctx.r7.u32, out = ctx.r8.u32, scale = ctx.r9.u32;
    const uint32_t isAdded = Load8(ctx.r1.u32 + 87), overAt = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 192);
    uint32_t result = kind;
    bool isAnything = false;
    for (uint32_t part = 0; animation != 0 && part < kParts; ++part)
    {
        // Is there a list for this part?
        const uint32_t tag = Load32(animation + kTagPlaces[part]), keys = tag != kNone ? TagOf(tag) : 0, size = kKeySizes[part];
        if (keys == 0)
            continue;
        const int32_t count = int32_t(Load32(keys + 4));
        // One moment of the list: {when, its values}
        const auto Key = [&](int32_t i) { return i >= 0 && i < count ? Load32(keys + 8) + uint32_t(i) * size : 0; };

        // It takes until its last key. Shorter than a sixtieth of a second doesn't count
        const int32_t duration = count > 1 ? int32_t(Load32(Load32(keys + 8) + uint32_t(count - 1) * size)) : int32_t(kForever);
        result = uint32_t(duration);
        if ((Load32(kShortest + 4) & 1) == 0)
        {
            Copy(kShortest, kSixtieth, 4);
            Store32(kShortest + 4, Load32(kShortest + 4) | 1);
        }
        if (!(Single(double(duration)) > Real(kShortest)))
            continue;

        // How often has it played, and where is it now?
        const int32_t elapsed = int32_t(now - start), times = duration > 0 ? elapsed / duration : 0;
        const uint32_t flags = Load32(keys);
        const bool isOnce = (flags & (kLoops | kBackAndForth)) == 0, isTurning = (flags & kLoops) == 0 && (flags & kBackAndForth) != 0;
        const bool isBackwards = isTurning && (times & 1) != 0, isOver = isOnce && times >= 1;
        const int32_t position = isOver ? duration : elapsed - duration * times;

        // Between which two keys is that?
        int32_t from = 0, to = 0;
        // On the way back: the same from the end
        if (count > 1 && isBackwards)
        {
            from = count - 1;
            for (to = from - 1; to > 0 && position > duration - int32_t(Load32(Key(to))); --to)
                --from;
        }
        // Over since long: stay at the last moment
        else if (count > 1 && isOnce && times > 1)
            from = to = count - 1;
        else if (count > 1)
            for (to = 1; to < count - 1 && position > int32_t(Load32(Key(to))); ++to)
                ++from;
        const uint32_t before = Key(from), after = Key(to);
        if (before == 0 || after == 0)
            continue;
        const int32_t begin = int32_t(Load32(before)), distance = int32_t(Load32(after)) - begin, span = distance < 0 ? -distance : distance;
        // How far between the two, from 0 to 1. A curve can make the way there smoother
        const double done = span > 0 ? std::fabs(Single(Single(double(position - begin)) / Single(double(span)))) : Real(kZero);

        const uint32_t curve = keys + 16;
        ctx.f1.f64 = done;
        // Each part has its own function that mixes the two moments
        switch (part)
        {
            case kColor: result = Call(ctx, base, widget_mix_colors, out, 0u, isAdded, before, after, curve); break;
            case kPlace: result = Call(ctx, base, widget_move_between, out, 0u, isAdded, scale, before, after, curve); break;
            case kSize: result = Call(ctx, base, menu_animation_get_scale, kind, out, 0u, isAdded, before, after, curve); break;
            case kAngle: result = Call(ctx, base, widget_animation_apply_place, kind, out, 0u, isAdded, before, after, curve); break;
            case kPicturePlace: result = Call(ctx, base, widget_animate_position, out, 0u, isAdded, before, after, curve); break;
            case kNumbers: result = Call(ctx, base, menu_animation_get_number_pair, out, 0u, isAdded, before, after, curve); break;
            default:
            {
                // Which picture of a row is shown: 0 to 10, not mixed
                const int32_t value = Short(before + 4);
                Store32(out + 108, uint32_t(value <= 0 ? 0 : value >= 10 ? 10 : value));
                break;
            }
        }
        // It is over when one of its parts is over
        Store8(overAt, Load8(overAt) | (isOver ? 1 : 0));
        isAnything = true;
    }
    // An animation without any part is over at once
    if (!isAnything)
        Store8(overAt, 1);
    return result;
})

// Gives the text that a text widget of its own kind keeps in itself.
//   In:  r3 the widget
//   Out: r3 = the text's address
// (name unconfirmed)
H3_REPLACE_INT(8248D530, text_widget_get_own_text, { return ctx.r3.u32 + 296; })

// Gives the part of a larger thing that begins 92 bytes into it.
//   In:  r3 the thing
//   Out: r3 = the part's address
// (name unconfirmed)
H3_REPLACE_INT(8248DBE8, widget_get_part_at_92, { return ctx.r3.u32 + 92; })

// Gives the picture that a widget has read from a file, such as a player's own picture or a screenshot, once it is ready.
//   In:  r3 the widget {.., +288 the picture's handle}
//   Out: r3 = the picture, or 0
// (name unconfirmed)
H3_REPLACE_INT(82492028, file_picture_get, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t picture = Call(ctx, base, dynamic_picture_get, kDynamicPictures, Load32(ctx.r3.u32 + 288));
    return picture != 0 && Load8(picture + 68) != 0 ? picture + 12 : 0;
})

// Updates a widget that shows a picture from a file. When it should show another file, it starts to read that, on another thread; when that
// is done, the new picture fades in.
//   In:  r3 the widget {.., +288 the picture's handle, +292 memory, +296, +300 the number of the work on files, +304 is it done, +308 1
//        when it isn't wanted any more, +312 did it go well, +316 the file, +588 (byte), +592, +596 the wanted file's name, +852 the
//        present one's}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82492118, file_picture_update, {
    constexpr uint32_t kNameSize = 256, kFileSize = 0xC000, kReadPicture = 5, kUrgent = 9, kWhenRead = 0x82492960, kFadeIn = 30, kLock = 20;
    const uint32_t widget = ctx.r3.u32, wanted = widget + 596, present = widget + 852;
    GuestFrame frame(ctx, base, 352);
    uint32_t result = Call(ctx, base, widget_update_inside, widget, ctx.r4.u32);

    if (Load32(widget + 300) != kNone)
    {
        // It is being read. Is that done?
        if (Load32(widget + 304) == 0)
            return result;
        h3::native::cseries::atomics::Barrier();
        if (Load32(widget + 312) == 0)
            result = Call(ctx, base, picture_widget_drop, widget);
        else if (result = Load32(widget + 292); result != 0)
        {
            Call(ctx, base, menu_memory_free, result);
            Store32(widget + 292, 0);
            Store32(widget + 296, 0);
            result = Call(ctx, base, widget_start_animation, widget, kFadeIn, kNone, 1u);
        }
        Store32(widget + 300, kNone);
        return result;
    }

    if (result = Call(ctx, base, game_strncmp, wanted, present, kNameSize); result == 0)
        return result;
    // Another file: forget the old one first
    Call(ctx, base, picture_widget_drop, widget);
    result = Call(ctx, base, csstrncpy, present, wanted, kNameSize);
    if (Load8(present) == 0)
        return result;
    const uint32_t job = frame.Address(16), widthAt = frame.Address(0), heightAt = frame.Address(4);
    if (result = Call(ctx, base, picture_widget_get_size, widget, widthAt, heightAt); !True(result))
        return result;
    bool isStarted = false;
    const uint32_t handle = Call(ctx, base, dynamic_picture_new, kDynamicPictures, Load32(widthAt), Load32(heightAt), Load8(widget + 588));
    Store32(widget + 288, handle);
    if (handle == kNone)
        Store8(present, 0);  // no room for it: try again next time
    else
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, kFileSize);
        Store32(widget + 292, memory);
        if (memory != 0)
        {
            Store32(job, 0);
            Store32(job + 4, Call(ctx, base, file_reference_make, widget + 316, present, 0u));
            Store32(job + 8, 0);
            Store32(job + 12, Load32(widget + 292));
            Store32(job + 16, kFileSize);
            Store32(job + 20, Load32(widget + 288));
            Store32(job + 28, widget + 308);
            Store32(job + 32, widget + 312);
            h3::native::cseries::atomics::Exchange(base, widget + 312, 0);
            Store8(job + 36, 0);
            Store32(job + 24, Load32(widget + 592));
            h3::native::cseries::atomics::Exchange(base, widget + 308, 0);
            const uint32_t work = Call(ctx, base, file_work_add, kReadPicture, job, kUrgent, kWhenRead, widget + 304, 1u);
            Store32(widget + 300, work);
            result = work;
            isStarted = work != kNone;
        }
    }
    if (isStarted)
        return result;

    // It couldn't be started: give the picture back
    if (const uint32_t picture = Load32(widget + 288); picture != kNone)
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, kLock);
        if (const uint32_t entry = PictureEntry(picture); entry != 0)
            Call(ctx, base, dynamic_picture_forget, entry + 12);
        // Now the other threads may use it again
        Call(ctx, base, lock_release, kLock);
        Store32(widget + 288, kNone);
    }
    return Call(ctx, base, picture_widget_drop, widget);
})

// Tells whether a user's camera sees the user's own character: from behind it, when it sits in something, or when its weapon is one that
// is always shown from outside.
//   In:  r3 which user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8249B6D0, camera_shows_own_unit, {
    constexpr uint32_t kCameraSize = 352, kUnits = 4099, kFollowsUnit = 0, kThirdPerson = 3, kSeenFromOutside = 1u << 13;
    const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + ctx.r3.u32 * kCameraSize + 4;
    // What kind of camera is it? Only the first kind can be inside of the character
    if (CallMethod(ctx, base, camera, 0) != kFollowsUnit)
        return CallMethod(ctx, base, camera, 0) == kThirdPerson ? 1 : 0;
    const uint32_t unit = CallMethod(ctx, base, camera, 12);
    if (unit == kNone || Call(ctx, base, object_try_and_get_and_verify_type, unit, kUnits) == 0)
        return 1;

    // Is it in or on something else?
    uint32_t outermost = unit;
    while (Load32(Data(ctx, outermost) + 16) != kNone)
        outermost = Load32(Data(ctx, outermost) + 16);
    // Then look at the weapon in its hand (+602 which hand, -1 for none; the weapons are from +608 on)
    const uint32_t isInside = outermost != unit ? 1 : 0, data = Data(ctx, unit);
    const int32_t hand = int8_t(Load8(data + 602));
    if (hand == -1)
        return isInside;
    const uint32_t weapon = Load32(data + uint32_t(hand + 152) * 4);
    if (weapon == kNone)
        return isInside;
    // Some weapons are always shown from outside, such as a turret that was torn off
    return (Load32(TagOf(Load32(Data(ctx, weapon))) + 428) & kSeenFromOutside) != 0 ? 1 : isInside;
})

// Writes the text or number that a part of the player's display shows, such as how many bullets are left.
//   In:  r3 {the user, .., +16 the part's definition {.., +60 (2 bytes) how it is written, .., +64 which text or number}}; r4 the present
//        numbers {.., +104 six floats}; r5 where to put it, 2 bytes per letter
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8249E138, chud_text_write, {
    enum Flag : uint32_t { kIsNumber = 0x1, kTwoDigits = 0x2, kThreeDigits = 0x4, kPlus = 0x8, kMeters = 0x10, kTwoPlaces = 0x20, kThreePlaces = 0x40,
                           kFivePlaces = 0x80, kSigned = 0x100, kTimes = 0x200, kBrackets = 0x400, kSeconds = 0x800, kHours = 0x1000,
                           kMoney = 0x2000, kMinus = 0x4000 };
    // Texts for numbers, as printf has them; what they say is behind them
    constexpr uint32_t kNoValueText = 0x82050368, kMoneyText = 0x8205036C /* %s%d */, kHoursText = 0x82050378 /* %02d:%02d:%02d */,
                       kMinutesText = 0x82050398 /* %02d:%02d */, kZeroText = 0x820503AC /* 0 */, kSecondsText = 0x820503B0 /* %d:%s%d */,
                       kTwoZerosText = 0x820503C0 /* 00%d */, kTwoPlacesText = 0x820503CC /* %.2f */, kThreePlacesText = 0x820503D8 /* %.3f */,
                       kFivePlacesText = 0x820503E4 /* %.5f */, kEmptyText = 0x82000A74, kNumberText = 0x82000C80 /* %d */,
                       kAllText = 0x82000F70 /* %s%s%s */, kOneZeroText = 0x8203E038 /* 0%d */, kMinusText = 0x82021308 /* - */;
    constexpr uint32_t kMinusHalf = 0x820254E4, kPerHour = 0x82058B04, kSixty = 0x82035AD0, kHourSeconds = 0x82035D9C, kPerMinute = 0x820586BC;
    constexpr uint32_t kDisplaySize = 10368;
    const uint32_t part = ctx.r3.u32, numbers = ctx.r4.u32, out = ctx.r5.u32, definition = Load32(part + 16);
    const uint32_t flags = Load16(definition + 60), which = Load32(definition + 64);

    if ((flags & kIsNumber) == 0)
    {
        // Texts that were put into the user's display before, or one from the prompts
        const uint32_t texts = TlsSlot(ctx, tls::kChudUserData) + Load32(part) * kDisplaySize + 3848;
        GuestFrame frame(ctx, base, 2656);
        // (the numbers are the game's names of the texts)
        switch (which)
        {
            case 966: Call(ctx, base, wide_string_copy_256, out, texts + 1208); break;
            case 967: Call(ctx, base, wide_string_copy_256, out, texts + 1144); break;
            case 968: Call(ctx, base, wide_string_copy_256, out, texts + 1080); break;
            case 969: Call(ctx, base, wide_string_copy_256, out, texts + 1040); break;
            case 970: Call(ctx, base, wide_string_copy_256, out, texts + 2); break;
            case 1195: Call(ctx, base, wide_string_copy_256, out, texts + 520); break;
            default: Call(ctx, base, output_user_get_prompt, Load32(part), which, out); break;
        }
        return 1;
    }

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2656);
    const uint32_t prefix = frame.Address(16), suffix = frame.Address(32), text = frame.Address(48), money = frame.Address(560);
    // Rounds down to a whole number
    const auto Down = [&](double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, game_floor);
        return ppc::Fctiwz(Single(ctx.f1.f64));
    };

    // What stands before and behind the number
    for (uint32_t i = 0; i < 16; i += 8)
    {
        Store64(prefix + i, 0);
        Store64(suffix + i, 0);
    }
    Store16(text, 0);
    uint32_t before = 0, behind = 0;
    // Behind it: "m" for meters, "x" for "times", or a bracket
    if ((flags & kMeters) != 0)
        Store16(suffix + 2 * behind++, 'm');
    if ((flags & kTimes) != 0)
        Store16(suffix + 2 * behind++, 'x');
    if ((flags & kBrackets) != 0)
    {
        Store16(prefix + 2 * before++, '[');
        Store16(suffix + 2 * behind, ']');
    }
    // In front of it: a sign
    if ((flags & kPlus) != 0)
        Store16(prefix + 2 * before++, '+');
    if ((flags & kMinus) != 0)
        Store16(prefix + 2 * before, '-');

    // Which of the six numbers?
    const double value = which - 960 <= 5 ? Real(numbers + 104 + (which - 960) * 4) : Real(kZero);
    // The largest number there is stands for "unknown"
    if (value == Real(kLargest))
    {
        Call(ctx, base, wide_text_print_256, out, kNoValueText);
        return 1;
    }
    // Money, with the word for it from the menus' texts
    if ((flags & kMoney) != 0)
    {
        Store16(money, 0);
        if (const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get); globals != 0 && Load32(globals + 28) != kNone)
            Call(ctx, base, text_list_read, Load32(globals + 28), names::kHaloCurrency, money);
        const int32_t amount = Down(value);
        Call(ctx, base, wide_text_print_256, out, kMoneyText, money, uint32_t(amount));
        return 1;
    }
    // A time: hours only if there are any
    if ((flags & kHours) != 0)
    {
        const int32_t hours = Down(Single(value * Real(kPerHour)));
        const double rest = -Single(Single(double(hours)) * Real(kHourSeconds) - value);
        const int32_t minutes = Down(Single(rest * Real(kPerMinute)));
        const int32_t seconds = ppc::Fctiwz(-Single(Single(double(minutes)) * Real(kSixty) - rest));
        if (hours == 0)
            Call(ctx, base, wide_text_print_256, out, kMinutesText, uint32_t(minutes), uint32_t(seconds));
        else
            Call(ctx, base, wide_text_print_256, out, kHoursText, uint32_t(hours), uint32_t(minutes), uint32_t(seconds));
        return 1;
    }
    if ((flags & kSeconds) != 0)
    {
        // Whole ones, and sixtieths
        const int32_t whole = Down(value), sixtieths = Down(Single(Single(value - Single(double(whole))) * Real(kSixty)));
        Call(ctx, base, wide_text_print_256, out, kSecondsText, uint32_t(whole), sixtieths > 9 ? kEmptyText : kZeroText,
            uint32_t(sixtieths));
        return 1;
    }

    // To the nearest whole number
    const auto Round = [&] { return ppc::Fctiwz(Single((value > Real(kZero) ? Real(kHalf) : Real(kMinusHalf)) + value)); };
    const auto Print = [&](uint32_t format, int32_t number) { Call(ctx, base, wide_text_print_256, text, format, uint32_t(number)); };
    const auto PrintReal = [&](uint32_t format) { Call(ctx, base, wide_text_print_256, text, format,
        h3::native::Whole{ std::bit_cast<uint64_t>(value) }); };
    // With its sign: the sign and the size are printed one after the other
    if ((flags & kSigned) != 0)
    {
        const int32_t number = Round(), size = number < 0 ? int32_t(0u - uint32_t(number)) : number;
        Print(kNumberText, size);
        Call(ctx, base, wide_text_print_256, out, number < 0 ? kMinusText : kEmptyText);
        Call(ctx, base, usnzappendf, out, kNumberText, uint32_t(size));
        return 1;
    }
    // Anything else: with two, three or five places behind the point, or as a whole number
    if ((flags & kTwoPlaces) == 0)
    {
        if ((flags & kThreePlaces) == 0)
        {
            if ((flags & kFivePlaces) == 0)
            {
                const int32_t number = Round();
                if ((flags & kTwoDigits) == 0)
                {
                    // With zeros in front up to two or three digits, and never more than 99 or 999
                    if ((flags & kThreeDigits) == 0)
                        Print(kNumberText, number);
                    else if (number <= -999)
                        Print(kTwoZerosText, -999);
                    else if (number >= 999)
                        Print(kNumberText, 999);
                    else
                        Print(number < 10 ? kTwoZerosText : number < 100 ? kOneZeroText : kNumberText, number);
                }
                else if (number <= -99)
                    Print(kOneZeroText, -99);
                else if (number >= 99)
                    Print(kNumberText, 99);
                else
                    Print(number >= 10 ? kNumberText : kOneZeroText, number);
            }
            else
                PrintReal(kFivePlacesText);
        }
        else
            PrintReal(kThreePlacesText);
    }
    else
        PrintReal(kTwoPlacesText);
    // All together
    Call(ctx, base, wide_text_print_256, out, kAllText, prefix, text, suffix);
    return 1;
})

// Looks up one of the numbers that an entry of a list of data has under a name.
//   In:  r3 the list; r4 which entry; r5 the name; r6 where to put the number
//   Out: r3 = 1, or 0 when there is none with this name
// (name unconfirmed)
H3_REPLACE_INT(824A15D8, data_list_find_number, {
    const uint32_t name = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t entry = frame.Address(0);  // {.., +24 how many numbers, +28 the numbers {name, value}}
    if (!True(CallMethod(ctx, base, ctx.r3.u32, 40, ctx.r4.u32, entry, 40u)))
        return 0;
    const int32_t count = int32_t(Load32(entry + 24));
    const uint32_t numbers = Load32(entry + 28);
    for (int32_t i = 0; i < count; ++i)
        if (Load32(numbers + uint32_t(i) * 8) == name)
        {
            Store32(out, Load32(numbers + uint32_t(i) * 8 + 4));
            return 1;
        }
    return 0;
})

// Tells how many entries of a list of data are to be shown. A list can have conditions that leave some out.
//   In:  r3 the list {.., +264 how many conditions}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A16E8, data_list_get_shown_count, {
    const uint32_t list = ctx.r3.u32;
    const int32_t conditions = int32_t(Load32(list + 264)), count = int32_t(CallMethod(ctx, base, list, 108));
    // Without conditions all of them are shown
    if (conditions <= 0)
        return uint32_t(count);
    uint32_t shown = 0;
    if (count <= 0)
        return 0;
    for (int32_t i = 0;;)
    {
        if (True(Call(ctx, base, data_list_line_is_shown, list, uint32_t(i))))
            ++shown;
        if (++i >= int32_t(CallMethod(ctx, base, list, 108)))
            return shown;
    }
})

// Gives the first entry of a list of data that is to be shown.
//   In:  r3 the list
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824A1780, data_list_get_first, {
    const uint32_t list = ctx.r3.u32;
    return NextShown(ctx, base, list, 0, 1);
})

// Gives the entry after another one in a list of data, of those that are to be shown.
//   In:  r3 the list; r4 an entry's number
//   Out: r3 = the next one's, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824A1818, data_list_get_next, {
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32;
    return NextShown(ctx, base, list, int32_t(entry + 1), 1);
})

// Gives the entry before another one in a list of data, of those that are to be shown.
//   In:  r3 the list; r4 an entry's number
//   Out: r3 = the previous one's, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824A18B8, data_list_get_previous, {
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32;
    return NextShown(ctx, base, list, int32_t(entry - 1), -1);
})

// Looks up a picture that was made while the game runs, once it is ready.
//   In:  r3 the table of them; r4 the picture's handle
//   Out: r3 = the picture, or 0
// (name unconfirmed)
H3_REPLACE_INT(824A6678, dynamic_picture_get, {
    constexpr uint32_t kLock = 20, kReady = 2;
    const uint32_t tableAt = ctx.r3.u32, handle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    const uint32_t table = Load32(tableAt), index = handle & 0xFFFF;
    uint32_t picture = 0;
    if (handle != kNone && int32_t(index) < int32_t(Load32(table + 56)))
    {
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        const int32_t salt = Short(entry);
        if (salt != 0 && salt == int32_t(handle) >> 16 && int32_t(Load32(entry + 4)) > 0 && Load32(entry + 8) == kReady)
            picture = entry + 12;
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kLock);
    return picture;
})

// Updates the screen that shows a message over all others ("alert"): its title and text, its picture, and when it goes away by itself.
//   In:  r3 the screen {.., +204 since when, .., +6792 which message, see alert_find_message}; r4 the time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C0948, alert_screen_update, {
    // Names of the screen's parts and data
    constexpr uint32_t kSpinnerKind = 3, kIsBlocking = 249;
    constexpr uint32_t kFirst = 24, kNext = 28, kGetNumber = 44, kGetName = 52, kClose = 192;  // functions
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // {.., +1 (byte) it stays until something is done about it, .., +3 (byte) the game is busy, +4 its name, .., +12 which picture, ..,
    // +20 title and +24 text by their names, .., +32 and +544 the same as texts of their own}
    const uint32_t message = Call(ctx, base, alert_find_message, screen);
    // A text of its own, or 0 when that is empty
    const auto OwnText = [&](uint32_t text) { return int32_t(Call(ctx, base, ustrnlen_256, text)) > 0 ? text : 0; };
    bool isClosed = message == 0;
    if (message != 0)
    {
        uint32_t shownFor = Call(ctx, base, screen_get_constant, screen, menu::kGuiAlertDisplayTime);
        const uint32_t source = SourceOf(screen, menu::kGuiAlertDisplayTime), keys = Load32(screen + 228);
        const uint32_t icon = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kAlertIcon);
        const uint32_t spinner = Call(ctx, base, widget_find_child, screen, kSpinnerKind, menu::kCommonSpinner);

        // Title and text
        const uint32_t ownTitle = OwnText(message + 32), ownMessage = OwnText(message + 544);
        if (ownTitle != 0 && Call(ctx, base, ustrlen, ownTitle) != 0)
        {
            const uint32_t text = OwnText(message + 32);
            Call(ctx, base, screen_set_text_of_part, screen, names::kTitle, text);
        }
        else
            Call(ctx, base, widget_give_to_child, screen, names::kTitle, Load32(message + 20));
        if (ownMessage != 0 && Call(ctx, base, ustrlen, ownMessage) != 0)
        {
            const uint32_t text = OwnText(message + 544);
            Call(ctx, base, screen_set_text_of_part, screen, menu::kMessage, text);
        }
        else
            Call(ctx, base, widget_give_to_child, screen, menu::kMessage, Load32(message + 24));

        // Which buttons it explains
        if (keys != 0)
        {
            const uint32_t wanted = Load8(message + 1) == 0 ? Load32(screen + 324) : menu::kButtonKeyUnresolvedError;
            if (Load32(keys + 64) != wanted)
                Call(ctx, base, screen_change_shown_part, screen, 1u, wanted);
        }

        // A picture, or something that turns while the game is busy
        if (icon != 0)
        {
            Call(ctx, base, widget_set_visible, icon, Load8(message + 3) == 0 ? 1u : 0u);
            int32_t pictures = 0;
            if (const uint32_t bitmap = TagOf(Load32(icon + 264)); bitmap != 0)
                pictures = int16_t(Load32(bitmap + 84) != 0 ? Load32(Load32(bitmap + 88) + 52) : Load32(bitmap + 96));
            const int32_t wanted = int32_t(Load32(message + 12)), last = pictures - 1;
            Store32(icon + 204, uint32_t(wanted > last ? last : wanted));
        }
        if (spinner != 0)
            Call(ctx, base, widget_set_visible, spinner, Load8(message + 3));

        // Some messages have a time of their own
        if (source != 0)
        {
            const uint32_t valueAt = frame.Address(0), nameAt = frame.Address(4);
            for (uint32_t line = CallMethod(ctx, base, source, kFirst); line != kNone; line = CallMethod(ctx, base, source, kNext, line))
                if (True(CallMethod(ctx, base, source, kGetName, line, names::kName, nameAt)) && Load32(nameAt) == Load32(message + 4) &&
                    True(CallMethod(ctx, base, source, kGetNumber, line, names::kValue, valueAt)))
                    shownFor = Load32(valueAt);
        }
        if (shownFor != kNone && time - Load32(screen + 204) > shownFor && Load8(message + 1) == 0)
        {
            const uint32_t text = OwnText(screen + 6792 + 544);
            Call(ctx, base, player_message_remove, kPlayerMessages, Load32(screen + 6796), Load32(screen + 6820), text);
            isClosed = true;
        }
    }
    if (isClosed)
        CallMethod(ctx, base, screen, kClose, 1u, 1u);
    const uint32_t result = Call(ctx, base, screen_update_and_check_user, screen, time);
    if (Load32(screen + 64) == menu::kGuiAlertNonblocking)
        Store8(screen + kIsBlocking, 0);
    return result;
})

// Finds the message that an alert's screen shows, in the list of those that wait.
//   In:  r3 the screen {.., +6792 (byte) it has one, +6796 its name, .., +6820 for which user, .., +7336 a text of its own}
//   Out: r3 = the message, or 0 when it is gone
// (name unconfirmed)
H3_REPLACE_INT(824C0E18, alert_find_message, {
    const uint32_t screen = ctx.r3.u32, text = screen + 6792 + 544;
    if (Load8(screen + 6792) == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const bool hasText = int32_t(Call(ctx, base, ustrnlen_256, text)) > 0;
    return Call(ctx, base, player_message_find, kPlayerMessages, Load32(screen + 6820), Load32(screen + 6796), hasText ? text : 0);
})

// Updates the lobby of the theater: shows which film was chosen, with a picture of its map and of its kind of game, or that there is none.
// When there is none yet, the first of the recent films is chosen.
//   In:  r3 the lobby's screen {.., +6800 (byte) that was done already}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C6E58, theater_lobby_update, {
    // Names of the screen's parts and data
    constexpr uint32_t kTheaterLobby = 2, kInvalid = 6;
    constexpr uint32_t kIsBusy = 16, kFirst = 24, kGetEntry = 68;  // functions
    const uint32_t screen = ctx.r3.u32, recentFilms = SourceOf(screen, menu::kRecentFilms);
    GuestFrame frame(ctx, base, 48);
    uint32_t result = Call(ctx, base, lobby_screen_update, screen, ctx.r4.u32);
    const auto Show = [&](uint32_t kind, uint32_t name, uint32_t isShown) {
        const uint32_t part = result = Call(ctx, base, widget_find_child, screen, kind, name);
        if (part != 0)
            result = Call(ctx, base, widget_set_visible, part, isShown);
        return part;
    };
    // Hide everything first
    Show(widgets::kPicture, menu::kGametypeImage, 0);
    Show(widgets::kPicture, menu::kDifficultyImage, 0);
    Show(widgets::kPicture, menu::kMapImage, 0);
    Show(widgets::kText, menu::kGameName, 0);
    Show(widgets::kText, menu::kTheaterNoFilm, 0);
    Show(widgets::kText, menu::kTheaterInvalidFilm, 0);

    // {what kind of game, +4 which mission, or NONE for a multiplayer game, ..}
    uint32_t film = 0;
    if (result = Call(ctx, base, session_is_active); True(result))
        if (result = Call(ctx, base, session_get_menu_state); result == kTheaterLobby)
            film = result = Call(ctx, base, active_session_get_film);
    if (film != 0)
    {
        // No film was chosen, or one that can't be played
        if (Load32(film) == 0)
            Show(widgets::kText, menu::kTheaterNoFilm, 1);
        else if (Load32(film) == kInvalid)
            Show(widgets::kText, menu::kTheaterInvalidFilm, 1);
        else
        {
            // A match: a picture of its kind of game. A mission: one of its difficulty
            if (Load32(film + 4) == kNone)
            {
                const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kGametypeImage);
                if (const uint32_t game = Call(ctx, base, session_get_rules_if_lobby); picture != 0 && game != 0)
                {
                    Call(ctx, base, widget_set_visible, picture, 1u);
                    Store32(picture + 204, Load32(game));
                }
            }
            else if (const uint32_t picture = Show(widgets::kPicture, menu::kDifficultyImage, 1); picture != 0)
                Store32(picture + 204, Call(ctx, base, lobby_get_difficulty));
            Show(widgets::kPicture, menu::kMapImage, 1);
            Show(widgets::kText, menu::kGameName, 1);
        }
    }

    // Choose a film by itself, once
    if (Load8(screen + 6800) != 0)
        return result;
    film = result = Call(ctx, base, active_session_get_film);
    if (film == 0 || Load32(film) == 0)
    {
        if (recentFilms == 0)
            return result;
        // (the list of the recent films is still being read)
        if (result = CallMethod(ctx, base, recentFilms, kIsBusy); True(result))
            return result;
        const uint32_t first = result = CallMethod(ctx, base, recentFilms, kFirst);
        if (first != kNone)
        {
            const uint32_t entry = result = CallMethod(ctx, base, recentFilms, kGetEntry, first);
            if (entry != 0)
            {
                const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
                result = Call(ctx, base, lobby_choose_thing, kLobbyChoices, controller, entry, 1u, kNone);
            }
        }
    }
    Store8(screen + 6800, 1);
    return result;
})

// Shows the present data in a widget with two texts, and measures them again.
//   In:  r3 the widget; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E1C80, text_pair_widget_refresh, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_refresh_inside, widget, ctx.r4.u32);
    return Call(ctx, base, widget_update_text_bounds, widget);
})
