// Getting into a seat at once, the page of a screenshot, the places that games need on a changed map, and the fast part of unpacking.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/motor_names.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820D9170, unit_choose_seat_side);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821D2928, map_variant_get_scenario_settings);
H3_GAME_FUNCTION(821D3140, map_variant_give_flags_to_all_teams);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822225E8, picture_list_begin_deleting);
H3_GAME_FUNCTION(822226F8, picture_list_begin_renaming);
H3_GAME_FUNCTION(82222A98, picture_list_update);
H3_GAME_FUNCTION(82275610, player_note_steal_vehicle);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(82314DB0, unpack_write_out);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82325260, unit_may_enter_seat);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(823291B0, unit_may_hold_weapon);
H3_GAME_FUNCTION(8232E0E0, vehicle_close_for_seat);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82356178, unit_get_combat_or_armored_mode);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(8235CDA0, item_put_away);
H3_GAME_FUNCTION(8237E8B0, unit_put_weapon_down);
H3_GAME_FUNCTION(8237EAB0, unit_change_seat_animation_for_weapon);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824B7C78, page_wait_window_update);
H3_GAME_FUNCTION(824B7FD8, screenshot_menu_page_copy_name);
H3_GAME_FUNCTION(824B80D8, screenshot_menu_page_copy_description);
H3_GAME_FUNCTION(82519360, actor_vehicle_changed);
H3_GAME_FUNCTION(82519570, ai_player_enters_vehicle);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace atomics = h3::native::cseries::atomics;

    // ---- sitting down ----

    // Has a character do something: {what, +4 (byte) and +5 (byte) belong to it, ..}, 52 bytes
    uint32_t DoAction(PPCContext& ctx, uint8_t* base, uint32_t who, uint32_t at, uint32_t action, uint32_t first, uint32_t second)
    {
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(at + i, 0);
        Store32(at, action);
        Store8(at + 4, first);
        Store8(at + 5, second);
        return Call(ctx, base, object_submit_action, who, at);
    }

    // Has someone who sits down put the weapons away. seat: its entry in the vehicle's tag; action: room for an action
    void PutWeaponsAway(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t data, uint32_t seat, uint32_t action)
    {
        constexpr uint32_t kHands = 602, kWanted = 606, kWeapons = 608, kWeaponBits = 428, kHowKept = 353, kOnItsBack = 3;
        constexpr uint32_t kIsHeavy = 1 << 13, kIsDroppedInSeats = 1 << 3, kSeatHidesWeapons = 1 << 30;
        const uint32_t dataNow = Data(ctx, unit), hand = Signed8(Load8(dataNow + kHands));
        const uint32_t weapon = hand != kNone ? Load32(dataNow + kWeapons + hand * 4) : kNone;
        bool keepsWeapon = false;
        if (weapon != kNone)
        {
            const auto WeaponIs = [&](uint32_t bit) { return (Load32(TagData(Load32(Data(ctx, weapon))) + kWeaponBits) & bit) != 0; };
            const bool isHeavy = WeaponIs(kIsHeavy);
            if (!isHeavy && True(Call(ctx, base, unit_may_hold_weapon, unit, kNone, weapon)))
                keepsWeapon = true;
            else if (isHeavy || WeaponIs(kIsDroppedInSeats))
                DoAction(ctx, base, unit, action, actions::kPrimaryWeaponDrop, 1, 0);
            else
                Call(ctx, base, unit_put_weapon_down, unit, 1u);
        }
        // The other weapons
        if (!keepsWeapon || (Load32(seat) & kSeatHidesWeapons) != 0)
        {
            const uint32_t wanted = Signed8(Load8(data + kWanted));
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t other = i != wanted ? Load32(data + kWeapons + i * 4) : kNone;
                if (other != kNone && Load8(Data(ctx, other) + kHowKept) == kOnItsBack)
                    Call(ctx, base, item_put_away, other);
            }
        }
        if (!keepsWeapon)
            Call(ctx, base, unit_change_seat_animation_for_weapon, unit, 1u);
    }

    // From now on nothing pushes the character
    void StopPush(const PPCContext& ctx, uint32_t unit)
    {
        constexpr uint32_t kBits = 372, kPush = 704, kPushIsNew = 0x4000000, kNoPush = 0x8203AA90;
        const uint32_t data = Data(ctx, unit);
        Store32(data + kBits, Load32(data + kBits) | kPushIsNew);
        Copy(data + kPush, kNoPush, 12);
    }

    // ---- the page of a screenshot ----

    constexpr uint32_t kUser = 6792, kKeyboard = 6796, kName = 6800, kDescription = 6832, kStep = 7088, kPictures = 7092, kPicture = 7096,
        kSince = 7100;
    enum : uint32_t { kNothing = 0, kAskToDelete = 1, kDelete = 2, kIsDeleting = 3, kAskForName = 4, kNameIsWritten = 5, kStoreName = 6,
                      kAskForDescription = 7, kDescriptionIsWritten = 8, kStoreDescription = 9, kIsStoring = 10 };

    // The keyboard page is a task of its own: {its functions, .., +6 (2 bytes) how far it is, +8 for which user, +12 which keys there are, +16
    // what was written, .., +1680 how many letters}
    bool IsBusy(uint32_t keyboard)
    {
        const uint32_t state = Load16(keyboard + 6);
        return state >= 1 && state <= 3;
    }

    // Goes on with a step that takes a while. From now on the page waits
    void BeginWaiting(uint32_t screen, uint32_t step)
    {
        const uint32_t now = Load32(kMenuTime);
        atomics::Barrier();
        Store32(screen + kSince, now);
        Store32(screen + kStep, step);
    }

    // What the user shall write
    struct Question
    {
        uint32_t title;       // the name of the title's text; that of the explanation follows it
        PPCFunc* copyOld;     // the function that copies what stands there now into the page
        uint32_t old;         // and where that is in the page
        uint32_t letters;     // how many letters there is room for
        uint32_t line;        // which line of the original program shows it
        uint32_t next;        // how the page goes on
    };

    // Shows the keyboard page. titleRoom and textRoom: room for its texts
    void ShowKeyboard(PPCContext& ctx, uint8_t* base, uint32_t screen, const Question& question, uint32_t titleRoom, uint32_t textRoom)
    {
        constexpr uint32_t kMessageIsShown = kMenuMessages + 204, kKeys = 16384;
        const auto Keyboard = [&] { return Load32(screen + kKeyboard); };
        if (IsBusy(Keyboard()) || Load8(kMessageIsShown) != 0)
            return;
        const auto GetText = [&](uint32_t name, uint32_t room) {
            return True(CallMethod(ctx, base, screen, 124, name, room));
        };
        Store16(titleRoom, 0);
        Store16(textRoom, 0);
        if (!GetText(question.title, titleRoom) || !GetText(question.title + 1, textRoom))
            return;
        // What it is called now stands there at the beginning
        Call(ctx, base, *question.copyOld, screen);
        Store32(Keyboard() + 8, Load32(screen + kUser));
        Call(ctx, base, keyboard_task_set_text, Keyboard(), screen + question.old);
        Call(ctx, base, keyboard_task_set_title, Keyboard(), titleRoom);
        Call(ctx, base, keyboard_task_set_description, Keyboard(), textRoom);
        Store32(Keyboard() + 1680, question.letters);
        Store32(Keyboard() + 12, kKeys);
        if (True(Call(ctx, base, shared_places_add, Keyboard())))
            Store32(screen + kStep, question.next);
    }

    // Has the user written something? Take: gets the keyboard page, and gives whether the text is good. Then the page goes on with the next step
    template <class Take>
    void EndKeyboard(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t next, Take&& take)
    {
        constexpr uint32_t kIsWritten = 4, kUsers = 4;
        const uint32_t keyboard = Load32(screen + kKeyboard);
        if (Load32(keyboard + 8) >= kUsers || IsBusy(keyboard))
            return;
        const bool isGood = Load16(keyboard + 6) == kIsWritten && take(keyboard);
        Store32(screen + kStep, isGood ? next : kNothing);
        // The keyboard page is free again
        const uint32_t keyboardNow = Load32(screen + kKeyboard);
        CallMethod(ctx, base, keyboardNow, 28);
        Store32(Load32(screen + kKeyboard) + 8, kNone);
    }

    // Stores another name or description, and shows a window until that is done
    void BeginStoring(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t name, uint32_t description)
    {
        constexpr uint32_t kTitle = menu::kUpdatingMetadataTitle, kText = menu::kUpdatingMetadataMessage, kWindowSize = 72;
        if (!True(Call(ctx, base, picture_list_begin_renaming, Load32(screen + kPictures), Load32(screen + kPicture), name, description)))
            return;
        if (const uint32_t memory = Call(ctx, base, menu_memory_allocate, kWindowSize); memory != 0)
        {
            const uint32_t place = Call(ctx, base, screen_get_window, screen);
            const uint32_t window = Call(ctx, base, wait_window_request_construct, memory, Load32(screen + kUser), place, kTitle, kText);
            if (window != 0)
            {
                Store32(window + 48, Load32(screen + 200));
                Call(ctx, base, menu_message_post, window);
            }
        }
        BeginWaiting(screen, kIsStoring);
    }

    // ---- what games need on a map ----

    // The changed map, and one thing in it
    constexpr uint32_t kLevelCount = 250, kCount = 252, kThings = 304, kThingSize = 84, kFirst = 54084;
    constexpr uint32_t kSides = 62, kTeam = 63, kKind = 66;
    enum { kIsTakenAway = 0x20, kIsUsed = 0x3FF, kForAlikeMaps = 4, kForOtherMaps = 8, kNoTeam = 8 };
    enum { kForBoth = 0, kOnlyAlike = 1, kOnlyOther = 2 };  // what the level says about one of its things

    struct Things
    {
        uint32_t map;
        int32_t first = int16_t(Load16(map + kFirst)), levelCount = int16_t(Load16(map + kLevelCount)), count = int16_t(Load16(map + kCount));

        int32_t Begin() const { return std::min(first, levelCount); }
        int32_t End() const { return std::max(levelCount, count); }
        uint32_t At(int32_t number) const { return map + kThings + uint32_t(number) * kThingSize; }
        // One of the level's that is still there, or one that was added
        bool IsThere(int32_t number, uint32_t kind) const
        {
            const uint32_t thing = At(number), bits = Load16(thing);
            return Load8(thing + kKind) == kind && (number < levelCount ? (bits & kIsTakenAway) == 0 : (bits & kIsUsed) != 0);
        }
    };

    // It is there again, and its settings count
    void Restore(uint32_t thing) { Store16(thing, (Load16(thing) & 0xFFD6) | 9); }

    // Is there one of a kind? Otherwise the first one that was taken away comes back
    void KeepOne(const Things& things, uint32_t kind)
    {
        for (int32_t i = things.Begin(); i < things.End(); ++i)
            if (things.IsThere(i, kind))
                return;
        for (int32_t i = things.first; i < things.levelCount; ++i)
            if (const uint32_t thing = things.At(i); Load8(thing + kKind) == kind && (Load16(thing) & kIsTakenAway) != 0)
            {
                Restore(thing);
                return;
            }
    }

    // Is there one of a kind both for maps that are alike for both teams and for other ones? Otherwise the level's own take that role
    void KeepOneForEach(PPCContext& ctx, uint8_t* base, const Things& things, uint32_t kind)
    {
        uint32_t alike = 0, other = 0;
        for (int32_t i = things.Begin(); i < things.End(); ++i)
            if (things.IsThere(i, kind))
            {
                const uint32_t sides = Load8(things.At(i) + kSides);
                alike += (sides & kForAlikeMaps) != 0;
                other += (sides & kForOtherMaps) != 0;
            }
        for (int32_t i = things.first; i < things.levelCount && (alike == 0 || other == 0); ++i)
        {
            const uint32_t thing = things.At(i);
            if (Load8(thing + kKind) != kind)
                continue;
            const uint32_t settings = Call(ctx, base, map_variant_get_scenario_settings, things.map, uint32_t(i));
            if (settings == 0)
                continue;
            const uint32_t use = Load32(settings);
            if (use != kForBoth && !(use == kOnlyOther && other == 0) && !(use == kOnlyAlike && alike == 0))
                continue;
            Restore(thing);
            Store8(thing + kTeam, kNoTeam);
            uint32_t sides = Load8(thing + kSides) | kForAlikeMaps | kForOtherMaps;
            if (use == kOnlyOther)
                sides &= ~uint32_t(kForAlikeMaps);
            else if (use == kOnlyAlike)
                sides &= ~uint32_t(kForOtherMaps);
            Store8(thing + kSides, sides);
            alike += use != kOnlyOther;
            other += use != kOnlyAlike;
        }
    }

    // ---- unpacking ----

    // Takes the packed data bit by bit, and writes what comes out into the window
    struct WindowUnpacker
    {
        static constexpr uint32_t kNext = 6148, kLeft = 6152, kWindow = 6184, kPlace = 38952, kWindowSize = 32768;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t stream;
        uint64_t bits = Load64(stream);
        int32_t count = int32_t(Load32(stream + 8));  // how many bits there are, less 32
        uint32_t next = Load32(stream + kNext), left = Load32(stream + kLeft), place = Load32(stream + kPlace);

        void NoteAll() const
        {
            Store32(stream + kPlace, place);
            Store32(stream + kNext, next);
            Store32(stream + kLeft, left);
        }
        void ReadAgain()
        {
            place = Load32(stream + kPlace);
            next = Load32(stream + kNext);
            left = Load32(stream + kLeft);
        }

        // Leaves out some bits, and takes 32 more when there are less than 32
        void Skip(uint32_t length)
        {
            bits = (length & 64) != 0 ? 0 : bits >> (length & 63);
            count -= int32_t(length);
            if (count >= 0)
                return;
            uint32_t more = 0;
            if (int32_t(left) >= 4)
            {
                more = ByteSwap(Load32(next));
                next += 4;
                left -= 4;
            }
            else
            {
                // Near the end of what is there: one byte after another, which waits for more data
                NoteAll();
                for (uint32_t i = 0; i < 4; ++i)
                    more |= Call(ctx, base, bitstream_read_byte, stream) << (i * 8);
                ReadAgain();
            }
            count += 32;
            bits |= (count & 64) != 0 ? 0 : uint64_t(more) << (count & 63);
        }

        // Finds the code at the begin of some bits. Gives {upper half: how many bits it has, lower half: its number}
        uint32_t ReadCode(uint32_t table, uint32_t tree, uint32_t now, uint32_t later) const
        {
            uint32_t entry = Load32(stream + table + (now & 0xFF) * 4);
            // Below 0: the code is longer. Each further bit says left or right in the tree
            for (; int32_t(entry) < 0; later >>= 1)
                entry = Load32(stream + tree + ((later & 1) - entry - 1) * 4);
            return entry;
        }

        // Some codes are followed by a number of a few bits
        uint32_t ReadExtra(uint32_t length)
        {
            constexpr uint32_t kBitMasks = 0x8202A5E8;
            const uint32_t value = Load32(kBitMasks + length * 4) & uint32_t(bits);
            Skip(length);
            return value;
        }

        void Write(uint32_t byte) const { Store8(stream + kWindow + place, byte); }
        // Goes to the next place. When the window is full, it goes out
        void Advance()
        {
            if (++place != kWindowSize)
                return;
            NoteAll();
            Call(ctx, base, unpack_write_out, stream);
            ReadAgain();
        }

        // Repeats something from before
        void Repeat(int32_t bytes, uint32_t distance)
        {
            if (int32_t(distance) > int32_t(place) || int32_t(uint32_t(bytes) + place) >= int32_t(kWindowSize))
            {
                // Over an end of the window: one by one
                for (; bytes > 0; --bytes)
                {
                    Write(Load8(stream + kWindow + ((place - distance) & (kWindowSize - 1))));
                    Advance();
                }
                return;
            }
            const uint32_t to = stream + kWindow + place, from = to - distance;
            place += uint32_t(bytes);
            if (bytes <= int32_t(distance))
                Call(ctx, base, memory_copy_fast, to, from, uint32_t(bytes));
            else if (distance == 1)
                Call(ctx, base, large_memset, to, uint32_t(Load8(from)), uint32_t(bytes));  // the same byte again and again
            else
                // Both overlap, and this repeats what it has just written: that is meant to be so
                for (int32_t i = 0; i < bytes; ++i)
                    Store8(to + uint32_t(i), Load8(from + uint32_t(i)));
        }
    };
}

// Puts a character into a seat of a vehicle at once: it is attached there and puts the weapons away that it can't use there; the
// vehicle, the AI and the player hear about it. Who sat there is thrown out if that is wanted.
//   In:  r3 unit: who gets in
//        r4 vehicle
//        r5 seat: which seat
//        r6 usesUsualAnimation: (byte) 1: don't choose the animation for the side from which it comes
//        r7 fifth: isn't used
//        r8 isAtOnceAt: 0, or gets a byte: 1 if there is no animation for that side, so that it is in the seat at once
//        r9 always: (byte) 1: don't ask whether it may, and throw out who sits there
//   Out: r3 = 1 if it sits, else 0
H3_REPLACE_INT(82356830, unit_sit_down, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kParent = 16, kKind = 154, kSeat = 582, kWay = 1218, kBits = 372, kActor = 364, kPlayer = 380;
    constexpr uint32_t kSeatSize = 228, kChanged = 0x8000, kEverySlot = 15;
    enum { kBiped = 0, kVehicle = 1 };               // types of objects
    enum { kHangs = 4, kClings = 5 };                // ways to move
    constexpr uint32_t kTurnsPlayer = 1 << 2;        // a bit of a seat
    constexpr uint32_t kNeverCloses = 1 << 30;       // a bit of a vehicle
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, isAtOnceAt = ctx.r8.u32;
    const bool usesUsualAnimation = True(ctx.r6.u32), always = True(ctx.r9.u32);
    GuestFrame frame(ctx, base, 640 - 80);
    const uint32_t quaternion = frame.Address(16), ejection = frame.Address(32), joined = frame.Address(96), drop = frame.Address(160);
    const uint32_t inverse = frame.Address(224), marker = frame.Address(288);
    const auto End = [&](uint32_t sits, bool isAtOnce) {
        if (isAtOnceAt != 0)
            Store8(isAtOnceAt, isAtOnce ? 1 : 0);
        return sits;
    };
    const auto TypeOf = [&] { return Load8(ObjectEntry(ctx, unit) + 3); };

    // Only if it may, and isn't attached to something else
    if (!always && !True(Call(ctx, base, unit_may_enter_seat, unit, vehicle, seat, 0u, 0u, 0u)))
        return End(0, false);
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + kParent) != kNone)
        return End(0, false);

    // It ends what it does at the moment
    if (Load8(data + kKind) == 0 && Load8(data + kWay) == kHangs)
        Call(ctx, base, unit_begin_moving_animation, unit, Call(ctx, base, unit_get_combat_or_armored_mode, unit), names::kCurrent, names::kCurrent,
            names::kIdle);
    if (TypeOf() == kBiped)
        if (const uint32_t way = Load8(Data(ctx, unit) + kWay); way == kHangs || way == kClings)
            Call(ctx, base, unit_begin_usual_movement, unit);
    Call(ctx, base, motor_stop_slots, unit, kEverySlot, 0u);
    const uint32_t side = usesUsualAnimation ? kNone : Call(ctx, base, unit_choose_seat_side, unit, vehicle, seat, 0u, 0u);
    // The seat: {bits, +4 the name of its animations, +8 that of its marker, ..}
    const uint32_t vehicleData = Data(ctx, vehicle), type = TypeOf();
    const uint32_t seatEntry = Load32(TagData(Load32(vehicleData)) + 676) + Signed16(seat) * kSeatSize;
    Call(ctx, base, unit_begin_plain_task, unit, uint32_t(actions::kSecondaryWeaponDrop));

    // How it is turned, as seen from the seat. Then it belongs to the vehicle
    const uint32_t dataHere = Data(ctx, unit), body = dataHere + SignedShort(dataHere + 316);
    Call(ctx, base, object_markers_get, vehicle, Load32(seatEntry + 8), marker, 1u, 0u);
    Call(ctx, base, matrix4x3_inverse, marker + 56, inverse);
    Call(ctx, base, matrix4x3_multiply, inverse, body, joined);
    Call(ctx, base, object_attach_to_marker, vehicle, Load32(seatEntry + 8), unit, 0u);
    Store16(data + kSeat, seat);
    Call(ctx, base, object_changed, unit, kChanged);
    Call(ctx, base, unit_find_driver_and_gunner, vehicle);
    if (type != kVehicle)
    {
        Call(ctx, base, unit_begin_plain_task, unit, uint32_t(actions::kSecondaryWeaponDrop));
        PutWeaponsAway(ctx, base, unit, data, seatEntry, drop);
        // The animation for getting in from this side
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, unit_request_animation, unit, Load32(seatEntry + 4), names::kCurrent, names::kCurrent, side != kNone ? side : names::kIdle,
            0u, 2u, 29u);
    }

    // It begins where it was: {how it is turned, 4 numbers, +16 the place}
    const uint32_t root = data + SignedShort(data + 308);
    Call(ctx, base, matrix3x3_to_quaternion, joined + 4, quaternion);
    Copy(root + 16, joined + 40, 12);
    Copy(root, quaternion, 16);
    if (side == kNone)
    {
        // Without an animation there is no crossover to the new place either
        const uint32_t dataNow = Data(ctx, unit), crossover = dataNow + SignedShort(dataNow + 336);
        StoreFloat(crossover + 104, Real(kZero));
        Store16(crossover + 114, 0);
        StoreFloat(crossover + 108, Real(kZero));
        Call(ctx, base, object_wake, unit);
        StopPush(ctx, unit);
    }
    Call(ctx, base, object_place_with_children, unit);

    // Tell everybody
    Call(ctx, base, player_note_steal_vehicle, unit, vehicle);
    Call(ctx, base, unit_stop_zoom, unit, 0u);
    StopPush(ctx, unit);
    const uint32_t actor = Load32(data + kActor);
    Store8(data + 682, 0);
    if (actor != kNone)
        Call(ctx, base, actor_vehicle_changed, actor, Load32(data + kParent), uint32_t(Load16(data + kSeat)));
    if (const uint32_t player = Load32(data + kPlayer); player != kNone)
        Call(ctx, base, ai_player_enters_vehicle, player, Load32(data + kParent), uint32_t(Load16(data + kSeat)));
    if (const uint32_t player = Load32(data + kPlayer); player != kNone && (Load32(seatEntry) & kTurnsPlayer) != 0)
        Call(ctx, base, player_set_facing, player, vehicleData + 400);
    uint32_t sits = 1;
    if (always)
        if (const uint32_t other = Call(ctx, base, unit_rider_in_seat, vehicle, seat); other != unit && other != kNone)
            sits = DoAction(ctx, base, other, ejection, actions::kVehicleEjection, 0, 1);
    if (True(sits) && (Load32(vehicleData + kBits) & kNeverCloses) == 0)
        Call(ctx, base, vehicle_close_for_seat, Load32(data + kParent), SignedShort(data + kSeat), 0u, 0u, 1u);
    return End(sits, side == kNone);
})

// Goes on with what the page of a screenshot does, once per frame: deleting it, or asking for another name or description with the
// keyboard page, and storing that.
//   In:  r3 screen: the page {.., +64 the window, .., +200 who asked for it, .., +6792 the user, +6796 the keyboard page, +6800 the
//          name, 16 letters, +6832 the description, 128 letters, .., +7088 what goes on, +7092 the user's screenshots, +7096 which one,
//          +7100 since when it waits}
//   Out: r3 is a leftover
H3_REPLACE_INT(824B7560, screenshot_menu_page_update, {
    constexpr Question kAskName = {menu::kScreenshotTitleKeyboardName, screenshot_menu_page_copy_name, kName, 16, 165, kNameIsWritten};
    constexpr Question kAskDescription = {menu::kScreenshotDescriptionKeyboardName, screenshot_menu_page_copy_description, kDescription, 128, 251,
        kDescriptionIsWritten};
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 8848 - 80);
    // What every page does, then the list of pictures
    Call(ctx, base, screen_update_and_check_user, screen);
    Call(ctx, base, picture_list_update, Load32(screen + kPictures));
    // What goes on now: after each step the next number is stored, and the next frame goes on from there
    switch (Load32(screen + kStep))
    {
    // Asks with a small window whether the picture shall really be deleted
    case kAskToDelete:
    {
        constexpr uint32_t kWindowSize = 76;
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, kWindowSize);
        if (memory == 0)
            break;
        const uint32_t kindOfMenu = Load32(screen + 64), place = Call(ctx, base, screen_get_window, screen);
        const uint32_t window = Call(ctx, base, question_request_construct, memory, Load32(screen + kUser), place, kindOfMenu,
            questions::kConfirmSavedGameDelete, kindOfMenu);
        if (window == 0)
            break;
        // The question knows whom to ask, and nothing goes on until the answer comes
        Store32(window + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, window);
        Store32(screen + kStep, kNothing);
        break;
    }
    case kDelete:
        if (True(Call(ctx, base, picture_list_begin_deleting, Load32(screen + kPictures), Load32(screen + kPicture))))
            BeginWaiting(screen, kIsDeleting);
        break;
    case kAskForName:
        ShowKeyboard(ctx, base, screen, kAskName, frame.Address(528), frame.Address(4624));
        break;
    // The keyboard page is ready: take the name, clean it of what a file can't have in its name, and give it to the file
    case kNameIsWritten:
        EndKeyboard(ctx, base, screen, kStoreName, [&](uint32_t) {
            constexpr uint32_t kFilesSize = 672, kKindOfFile = 14, kNameSize = 16;
            const uint32_t files = kStoredFiles + Call(ctx, base, widget_get_first_controller, screen) * kFilesSize,
                name = frame.Address(16);
            Call(ctx, base, wide_string_copy_256, name, Load32(screen + kKeyboard) + 16);
            Call(ctx, base, file_name_clean, name);
            if (!True(Call(ctx, base, allocation_is_live, files)))
                return false;
            if (!True(Call(ctx, base, stored_file_rename, files, Load32(Load32(screen + kKeyboard) + 8), name, kKindOfFile)))
                return false;
            Call(ctx, base, ustrncpy, screen + kName, name, kNameSize);
            return true;
        });
        break;
    // Write the new name or description into the file on the disk
    case kStoreName:
        BeginStoring(ctx, base, screen, screen + kName, 0);
        break;
    case kAskForDescription:
        ShowKeyboard(ctx, base, screen, kAskDescription, frame.Address(2576), frame.Address(6672));
        break;
    // The same for the description, letter by letter until its end. The last place always stays empty
    case kDescriptionIsWritten:
        EndKeyboard(ctx, base, screen, kStoreDescription, [&](uint32_t keyboard) {
            constexpr uint32_t kLetters = 128;
            for (uint32_t i = 0; i < kLetters; ++i)
            {
                const uint32_t letter = Load16(keyboard + 16 + i * 2);
                Store16(screen + kDescription + i * 2, letter);
                if (letter == 0)
                    break;
            }
            Store16(screen + kDescription + (kLetters - 1) * 2, 0);
            return true;
        });
        break;
    case kStoreDescription:
        BeginStoring(ctx, base, screen, 0, screen + kDescription);
        break;
    case kIsDeleting:
    case kIsStoring:
    {
        // As long as the list of pictures is busy, a window says so. Then the page closes
        constexpr uint32_t kListIsBusy = 36012;
        const uint32_t waits = frame.Address(0);
        Store8(waits, 0);
        Call(ctx, base, page_wait_window_update, screen, Load32(Load32(screen + kPictures) + kListIsBusy) != 0 ? 1u : 0u, waits);
        if (Load8(waits) != 0)
            break;
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        Store32(screen + kStep, kNothing);
        break;
    }
    default:
        break;
    }
    return ctx.r3.u32;
})

// Looks after a changed map: does it have what each kind of game needs? Where something is missing, the thing that the level itself has
// takes its role again.
//   In:  r3 map: the changed map {.., +250 how many things the level has, +252 how many there are with the added ones, .., +304 the
//          things, 84 bytes each, .., +54084 which is the first for games}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(821D38F0, map_variant_give_places_to_all_games, {
    enum { kFlags = 0, kBombs = 6 };  // kinds of games
    enum { kBallPlace = 14, kHill = 18, kTerritory = 20, kGoalOfVip = 22, kGoalOfJuggernaut = 23 };  // kinds of things
    const uint32_t map = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Flags and bombs need something for each team
    Call(ctx, base, map_variant_give_flags_to_all_teams, map, uint32_t(kFlags));
    Call(ctx, base, map_variant_give_flags_to_all_teams, map, uint32_t(kBombs));
    const Things things{map};
    KeepOneForEach(ctx, base, things, kTerritory);
    KeepOne(things, kHill);
    KeepOne(things, kBallPlace);
    KeepOne(things, kGoalOfJuggernaut);
    KeepOneForEach(ctx, base, things, kGoalOfVip);
    return ctx.r3.u32;
})

// Unpacks one part of the data whose codes are ready, until its end. This one writes into a window of 32,768 bytes, which goes out each
// time it is full.
//   In:  r3 stream: the stream {64 bits that were already taken, +8 how many of them are left, less 32, .., +356 the codes, +1380 those
//          for distances, +3428 and +5732 the trees for the longer ones, .., +6148 the next byte, +6152 how many there are, .., +6184
//          the window, +38952 the place in it}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82315408, inflate_codes_into_window, {
    constexpr uint32_t kEnd = 256, kFirstWithExtra = 265;  // numbers of codes: up to 255 they stand for a byte, from 257 on for a length
    // For each length: how many more bits follow, and the shortest it can be; and the same for distances
    constexpr uint32_t kLengthBits = 0x8202A3E8, kLengthBase = 0x8202A468, kDistanceBits = 0x8202A4E8, kDistanceBase = 0x8202A568;
    // Where the codes are in the stream
    constexpr uint32_t kCodes = 356, kDistances = 1380, kCodesTree = 3428, kDistancesTree = 5732;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240 - 80);
    WindowUnpacker unpacker{ctx, base, stream};
    for (;;)
    {
        const uint32_t first = unpacker.ReadCode(kCodes, kCodesTree, uint32_t(unpacker.bits), uint32_t(unpacker.bits >> 8));
        uint32_t symbol = first & 0xFFFF, length = uint32_t(int32_t(first) >> 16);
        if (symbol < kEnd)
        {
            // A byte. Often the next code stands for one as well, and there are enough bits for both
            const uint32_t rest = (length & 64) != 0 ? 0 : uint32_t(unpacker.bits >> (length & 63));
            const uint32_t second = unpacker.ReadCode(kCodes, kCodesTree, rest, rest >> 8);
            unpacker.Write(symbol);
            length += uint32_t(int32_t(second) >> 16);
            symbol = second & 0xFFFF;
            unpacker.Advance();
            if (symbol < kEnd)
            {
                unpacker.Write(symbol);
                unpacker.Advance();
                unpacker.Skip(length);
                continue;
            }
        }
        unpacker.Skip(length);
        if (symbol == kEnd)
            break;

        // Something from before again: first how much, then from how far back
        uint32_t bytes = Load32(kLengthBase + (symbol - kEnd - 1) * 4);
        if (symbol >= kFirstWithExtra)
            bytes += unpacker.ReadExtra(Load32(kLengthBits + (symbol - kEnd - 1) * 4));
        const uint32_t code = unpacker.ReadCode(kDistances, kDistancesTree, uint32_t(unpacker.bits), uint32_t(unpacker.bits >> 8));
        unpacker.Skip(uint32_t(int32_t(code) >> 16));
        const uint32_t which = code & 0xFFFF, extra = unpacker.ReadExtra(Load32(kDistanceBits + which * 4));
        unpacker.Repeat(int32_t(bytes), Load32(kDistanceBase + which * 4) + extra);
    }
    unpacker.NoteAll();
    Store64(stream, unpacker.bits);
    Store32(stream + 8, uint32_t(unpacker.count));
    return ctx.r3.u32;
})
