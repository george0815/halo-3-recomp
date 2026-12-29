// Functions for choosing where to save, for long file work in the background, small parts of the C++ library, and sound effects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209F8F0, mapped_bytes_set);
H3_GAME_FUNCTION(8209F9D0, model_section_iterator_next);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(821A7D48, visibility_clear_marks);
H3_GAME_FUNCTION(821AC700, atomic_set_bit);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821E4F80, write_buffer_flush);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82284FF0, content_catalogue_close);
H3_GAME_FUNCTION(82285260, content_catalogue_load);
H3_GAME_FUNCTION(82285770, content_catalogue_give_entries_back);
H3_GAME_FUNCTION(82299A18, solid_things_make_from_shape);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822F5008, smooth_way_get_time);
H3_GAME_FUNCTION(822F5CC0, storage_choice_read);
H3_GAME_FUNCTION(822F5E40, storage_get_facts);
H3_GAME_FUNCTION(822F6348, content_entry_flush);
H3_GAME_FUNCTION(822F6640, content_entry_close);
H3_GAME_FUNCTION(822F7DE0, sound_effect_start);
H3_GAME_FUNCTION(822F83A8, string_free);
H3_GAME_FUNCTION(822F8418, string_assign_part);
H3_GAME_FUNCTION(822F86D8, string_erase);
H3_GAME_FUNCTION(822F87B0, string_make_room);
H3_GAME_FUNCTION(822FEEC0, film_writer_write_head);
H3_GAME_FUNCTION(822FF2E8, film_writer_end_chunk);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(825826A8, XMemAlloc);
H3_GAME_FUNCTION(82582740, XMemFree);
PPC_EXTERN_FUNC(sub_82582760);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
PPC_EXTERN_FUNC(sub_8258D7C0);
H3_GAME_FUNCTION(8258DBC0, library_throw_out_of_range);
H3_GAME_FUNCTION(82590BE0, memory_move_checked);
H3_GAME_FUNCTION(82590CA0, memory_copy_checked);
PPC_EXTERN_FUNC(sub_826BFE20);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kThree = 0x820242D4;  // 3 (the highest speed)
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kSmallPart = 0x8202B10C;  // 0.15
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kSelectorTaskName = 0x82042344;  // the text "XShowDeviceSelectorUI"
    constexpr uint32_t kEnumerateTaskName = 0x820423D0;  // the text "XContentCreateEnumerator"
    constexpr uint32_t kCreateTaskName = 0x820423EC;  // the text "XContentCreateEx"
    constexpr uint32_t kDeleteTaskName = 0x82042400;  // the text "XContentDelete"
    constexpr uint32_t kFlushTaskName = 0x82042410;  // the text "XContentFlush"
    constexpr uint32_t kCloseTaskName = 0x82042420;  // the text "XContentClose"
    constexpr uint32_t kUnknownTaskName = 0x82042430;  // the text "<unknown content item task type>"
    constexpr uint32_t kEqualizerCode1 = 0x82042528;  // the text "Q10,EQ1M"
    constexpr uint32_t kEqualizerCode4 = 0x82042534;  // the text "Q10,EQ4M"
    constexpr uint32_t kLowPassCode = 0x82042540;  // the text "L360,L3M6"
    constexpr uint32_t kExceptionFunctions = 0x8204254C;  // the functions of the library's class for errors
    constexpr uint32_t kMeterFunctions = 0x82042580;  // the functions of a small sound effect
    constexpr uint32_t kEffectFunctions = 0x820425CC;  // the functions of another sound effect

    // The library's texts (std::string) {.., +4 the letters themselves, if there are at most 15 and the 0 behind them, or where they are,
    // .., +20 how many letters, +24 for how many there is room}
    constexpr uint32_t kTextLength = 20, kTextRoom = 24;

    // Where do the letters of a text lie?
    uint32_t LettersOf(uint32_t text)
    {
        return Load32(text + kTextRoom) >= 16 ? Load32(text + 4) : text + 4;
    }

    // Notes how many letters a text has now, and puts the 0 behind the last one
    void SetLength(uint32_t text, uint32_t length)
    {
        Store32(text + kTextLength, length);
        Store8(LettersOf(text) + length, 0);
    }
}

// Moves a point a bit closer to where it should be, as if a spring were pulling it. There is a longest and a shortest distance, and a
// highest speed.
//   In:  r3 settings: bits 1 and 2: how close it may come; +4 the highest speed, 0 for none
//        r4 point: where it is now (three numbers)
//        r5 oldDirection: the direction so far; used if the point doesn't move
//        r7 goal: where it should be
//        r8 force: another pull (three numbers)
//        r10 newPoint: gets the new place
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822F4D98, point_follow_smoothly, {
    constexpr uint32_t kComesNear = 1 << 0, kComesNearer = 1 << 1;  // bits of the settings
    struct Vector { double x, y, z; };
    const uint32_t settings = ctx.r3.u32, point = ctx.r4.u32, oldDirection = ctx.r5.u32, goal = ctx.r7.u32, force = ctx.r8.u32;
    const uint32_t newPoint = ctx.r10.u32;
    // The last four arguments lie on the stack: where the results go
    const uint32_t newDirection = Load32(ctx.r1.u32 + 84), stepLengthAt = Load32(ctx.r1.u32 + 92), stepsAt = Load32(ctx.r1.u32 + 100);
    const uint32_t wasLimitedAt = Load32(ctx.r1.u32 + 108);
    const double wantedDistance = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const double zero = Real(kZero), almostNothing = Real(kAlmostNothing2);
    const auto VectorAt = [&](uint32_t at) { return Vector{Real(at), Real(at + 4), Real(at + 8)}; };
    const auto Scale = [](const Vector& v, double by) { return Vector{Single(v.x * by), Single(v.y * by), Single(v.z * by)}; };
    const auto Add = [](const Vector& a, const Vector& b) { return Vector{Single(a.x + b.x), Single(a.y + b.y), Single(a.z + b.z)}; };
    const auto Squares = [](const Vector& v) { return Single(v.x * v.x + Single(v.z * v.z + Single(v.y * v.y))); };
    const auto StoreVector = [&](uint32_t at, const Vector& v) {
        StoreFloat(at, v.x);
        StoreFloat(at + 4, v.y);
        StoreFloat(at + 8, v.z);
    };
    // How many steps of the game it takes to go so far
    const auto Steps = [&](double distance) {
        ctx.f1.f64 = distance;
        Call(ctx, base, smooth_way_get_time, settings);
        return ctx.f1.f64;
    };

    // How far is it to the goal? It stops at some distance before that
    const Vector from = VectorAt(point), to = VectorAt(goal), pushed = VectorAt(force);
    Vector pull = {Single(to.x - from.x), Single(to.y - from.y), Single(to.z - from.z)};
    const double distance = Single(std::sqrt(Squares(pull)));
    double pullDistance = almostNothing;
    if (distance > almostNothing)
    {
        const uint32_t bits = Load32(settings);
        const double tenth = Real(kTenth);
        const double margin = (bits & kComesNear) != 0 ? Real(kSmallPart) : tenth;
        const double nearer = (bits & kComesNearer) != 0 && (bits & kComesNear) == 0 ? tenth : zero;
        double keep = Single(wantedDistance - nearer);
        if (keep < zero)
            keep = zero;
        const double left = Single(distance - Single(keep + margin));
        if (left > almostNothing)
            pullDistance = left;
        pull = Scale(pull, Single(pullDistance / distance));
    }

    // The other pull works for as long as the way takes, but not longer than three steps. It moves the point by at most half a unit
    const double steps = Steps(pullDistance), three = Real(kThree);
    const double seconds = Single(Real(TlsSlot(ctx, kGameTime) + 8) * (!(steps > three) ? steps : three));
    Vector other = Scale(pushed, seconds);
    if (const double squared = Squares(other); squared > Real(kQuarter))
        other = Scale(other, Single(Real(kHalf) / Single(std::sqrt(squared))));

    // Both together. Not faster than allowed
    const uint32_t direction = frame.Address(0), place = frame.Address(16);
    Vector move = Add(other, pull);
    StoreVector(direction, move);
    double length = Single(std::sqrt(Squares(move)));
    if (!(length > almostNothing))
        length = almostNothing;
    const double wantedSteps = Steps(length), highest = Real(settings + 4);
    const bool isLimited = highest != zero && length > highest;
    if (isLimited)
    {
        move = Scale(move, Single(highest / length));
        StoreVector(direction, move);
        length = highest;
    }
    StoreVector(place, Add(from, move));
    // The direction of the step, or the old one without a step
    Call(ctx, base, vector3d_normalize, direction);
    const uint32_t directionFrom = ctx.f1.f64 == zero ? oldDirection : direction;
    const uint32_t x = Load32(directionFrom), y = Load32(directionFrom + 4), z = Load32(directionFrom + 8);

    // Give everything back
    Copy(newPoint, place, 12);
    StoreFloat(stepLengthAt, length);
    Store32(newDirection, x);
    Store32(newDirection + 4, y);
    StoreFloat(stepsAt, wantedSteps);
    Store32(newDirection + 8, z);
    Store8(wasLimitedAt, isLimited);
    return 0;
})

// Gives the name of this kind of background work, for messages.
//   Out: r3 = the text
H3_REPLACE_INT(822F5A00, storage_selector_get_name, {
    return kSelectorTaskName;
})

// The choice of a storage device is over: look at what was chosen.
//   In:  r3 task: the background work
//   Out: r3 = a leftover
H3_REPLACE_INT(822F5AB0, storage_selector_finish, {
    const uint32_t task = ctx.r3.u32;
    return Call(ctx, base, storage_choice_read, Load32(task + 8));
})

// The player has answered the question about the storage device: either show the choice again, or go on without a device.
//   In:  r3 question: the question {.., +8 the choice {bits: 1 runs, 2 shall run again, +4 the device, +8 the controller}, +12 the
//          controller}
//        r5 screen: which screen has sent the answer
//        r6 button: which button was pressed
//   Out: r3 = a leftover
H3_REPLACE_INT(822F5AB8, storage_question_answered, {
    const uint32_t question = ctx.r3.u32, screen = ctx.r5.u32, button = ctx.r6.u32, choice = Load32(question + 8);
    constexpr uint32_t kThisQuestion = 1627, kChooseAgain = 1223;
    constexpr uint32_t kNoDevice = 0xCACACACA;  // this program's mark for "nothing there"
    constexpr uint32_t kRuns = 1, kRunsAgain = 2, kHasStorage = 8;
    constexpr uint32_t kUserBytes = 2512, kUsers = 4, kRequestBytes = 76;
    GuestFrame frame(ctx, base, 16);
    if (screen != kThisQuestion || button != kChooseAgain)
    {
        // Go on without one: the user has no storage device
        if (const uint32_t controller = Load32(choice + 8); controller < kUsers)
        {
            const uint32_t user = kConsoleUsers + controller * kUserBytes;
            Store16(user, Load16(user) & ~kHasStorage);
        }
        const uint32_t bits = Load32(choice);
        Store32(choice + 4, kNoDevice);
        Store32(choice, bits & ~kRuns);
        return question;
    }
    const uint32_t bits = Load32(choice);
    Store32(choice + 4, kNoDevice);
    Store32(choice, (bits & ~(kRuns | kRunsAgain)) | kRunsAgain);
    // Show the message "no storage device chosen", with a way back to the choice
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, kRequestBytes);
    if (memory == 0)
        return 0;
    const uint32_t request = Call(ctx, base, question_request_construct, memory, Load32(question + 12), 4u, menu::kTopMost,
        menu::kControllerNoStorageDeviceChosen, menu::kControllerNoStorageDeviceChosen);
    return request != 0 ? Call(ctx, base, menu_message_post, request) : 0;
})

// Shows the console's own window in which a player chooses where to save.
//   In:  r3 the choice: +8 the controller, +12 the background work
//   Out: r3 = a leftover
H3_REPLACE_INT(822F5BB8, c_storage_device_show_selector, {
    constexpr uint32_t kUserSize = 2512, kNoDevice = 0xCACACACA, kSpaceNeeded = 0xA00000;  // 10 MB
    constexpr uint32_t kIsSignedIn = 1 << 3 | 1 << 4, kWindowIsOpen = 24;
    const uint32_t choice = ctx.r3.u32, work = choice + 12;
    GuestFrame frame(ctx, base, 32);
    // The work is waiting or running already
    if (const int32_t state = Short(choice + 18); state >= 1 && state <= 3)
        return work;
    // Begin with an empty result {+0 bits, +4 the storage}, then what the work needs to know {+20 the result, +24 who, +28, +32, +36}
    const uint32_t controller = Load32(choice + 8);
    Store32(choice, Load32(choice) & ~1u);
    Store32(choice + 4, kNoDevice);
    Store32(choice + 24, controller);
    Store32(choice + 32, choice + 4);
    Store32(choice + 20, choice);
    Store32(choice + 28, kSpaceNeeded);
    Store8(choice + 36, (Load16(kConsoleUsers + controller * kUserSize) & kIsSignedIn) != 0 ? 1 : 0);
    // Start the work, and note that the window is open
    const uint32_t wasStarted = Call(ctx, base, shared_places_add, work);
    if (!True(wasStarted))
        return wasStarted;
    const uint32_t user = kConsoleUsers + Load32(choice + 8) * kUserSize;
    Store16(user, uint32_t(Load16(user)) | kWindowIsOpen);
    return wasStarted;
})

// Looks at the result after the player has chosen a storage device. A device of a kind that mustn't be used is refused with a message.
//   In:  r3 choice: {+0 bits: 1 there is a device, +4 the device, +8 the controller of the user}
//   Out: r3 = a leftover
H3_REPLACE_INT(822F5CC0, storage_choice_read, {
    const uint32_t choice = ctx.r3.u32;
    constexpr uint32_t kThereIsADevice = 1, kNoDevice = 0xCACACACA, kHardDisk = 1, kMostLetters = 128;
    constexpr uint32_t kUserSize = 2512, kHasDevice = 8, kFilesOfUser = 672;
    GuestFrame frame(ctx, base, 448);
    const uint32_t kindAt = frame.Address(0), name = frame.Address(160), plainName = frame.Address(32);
    Store32(kindAt, kNone);
    // What kind of device is it, how much room does it have (+8, +16), what is it called?
    uint32_t isUsable = Call(ctx, base, storage_get_facts, Load32(choice + 4), kindAt, frame.Address(8), frame.Address(16), name);
    // A test version of the game may be allowed to use only hard disks: tell the user, and forget the device
    if (Load8(kIsTestVersion) != 0 && Load32(kindAt) != kHardDisk)
    {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kAlphaSupportsHardDriveStorageOnly, 0u, 0u, Load32(choice + 8), 0u, 1u);
        const uint32_t userBits = kConsoleUsers + Load32(choice + 8) * kUserSize;
        Store16(userBits, Load16(userBits) & ~kHasDevice);
        Store32(choice + 4, kNoDevice);
        Store32(choice, Load32(choice) & ~kThereIsADevice);
        isUsable = 0;
    }
    // Note whether there is one
    Store32(choice, True(isUsable) ? Load32(choice) | kThereIsADevice : Load32(choice) & ~kThereIsADevice);
    if (!True(isUsable))
        return isUsable;
    // Copy the name of the device; letters that are not plain English become question marks. (Whoever read this copy has been taken out)
    for (uint32_t i = 0; i < kMostLetters; ++i)
    {
        const uint32_t letter = Load16(name + i * 2);
        const bool isLastPlace = i + 1 == kMostLetters;
        Store8(plainName + i, isLastPlace ? 0 : letter <= 127 ? letter : uint32_t('?'));
        if (letter == 0)
            break;
    }
    // The files of the user must be looked up again there
    return Call(ctx, base, content_catalogue_close, Load32(choice + 8) * kFilesOfUser + kStoredFiles);
})

// Gives the name of this kind of background work, for messages.
//   Out: r3 = the text
H3_REPLACE_INT(822F6F88, content_enumerate_get_name, {
    return kEnumerateTaskName;
})

// Gives the name of a kind of work with saved things: create, delete, flush or close.
//   In:  r3 task: the background work: +8 its kind
//   Out: r3 = the text
H3_REPLACE_INT(822F6F98, content_task_get_name, {
    const uint32_t task = ctx.r3.u32;
    enum { kCreate = 0, kDelete = 1, kFlush = 2, kClose = 3 };
    // The names are only for messages about what goes on
    switch (Load32(task + 8))
    {
    case kCreate:
        return kCreateTaskName;
    case kDelete:
        return kDeleteTaskName;
    case kFlush:
        return kFlushTaskName;
    case kClose:
        return kCloseTaskName;
    default:
        return kUnknownTaskName;
    }
})

// Called when the console has done its work with a saved thing: notes that it is open now, or closed.
//   In:  r3 task: the background work: +8 its kind, +12 the saved thing
//        r4 errorCode: 0, or what went wrong; 1392 means that the file is damaged
//   Out: r3 = a leftover
H3_REPLACE_INT(822F71D8, content_task_success, {
    const uint32_t task = ctx.r3.u32, errorCode = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Load32(task + 8);
    // Only work of the kinds "create" (0) and "close" (3) changes the marks of the saved thing
    if (kind != 0)
    {
        if (kind != 3)
            return task;
        // Closed: it isn't open any more (bit 2 off)
        return Call(ctx, base, atomic_set_bit, Load32(task + 12) + 4, 2u, 0u);
    }
    // Created: the work is over (bit 0) and it is open (bit 2)
    Call(ctx, base, atomic_set_bit, Load32(task + 12) + 4, 0u, 1u);
    const uint32_t wasNoted = Call(ctx, base, atomic_set_bit, Load32(task + 12) + 4, 2u, 1u);
    if (errorCode != 1392)
        return wasNoted;
    // Bit 1: damaged
    return Call(ctx, base, atomic_set_bit, Load32(task + 12) + 4, 1u, 1u);
})

// Called when the console couldn't work on a saved thing by itself: writing it out and closing it are done once more, and waited for.
//   In:  r3 task: the background work: +8 its kind, +12 the saved thing
//   Out: r3 = a leftover
H3_REPLACE_INT(822F7258, content_task_failure, {
    const uint32_t task = ctx.r3.u32;
    const uint32_t savedThing = Load32(task + 12);
    if (savedThing == 0)
        return 0;
    const uint32_t kind = Load32(task + 8);
    // Creating and deleting need nothing more
    if (kind == 0 || kind == 1)
        return savedThing;
    if (kind == 2)
        return Call(ctx, base, content_entry_flush, savedThing);
    return Call(ctx, base, content_entry_close, savedThing, 1u);
})

// A list of saved things has been read. There are two lists: after the first one, the second one is read; after both, the catalogue is
// filled.
//   In:  r3 task: the background work: +20 which list, +32 and +36 how many are in each
//        r4 count: how many were found
//   Out: r3 = a leftover
H3_REPLACE_INT(822F75E8, content_enumerate_task_success, {
    const uint32_t task = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t listNumber = Load32(task + 20);
    // Note how many this list has
    if (listNumber >= 1)
        Store32(task + 36, count);
    else
        Store32(task + 32, count);
    uint32_t left = 0;
    uint32_t isDone = 0;
    // Go on with the second list, if there is room for more (150 at most)
    if (int32_t(listNumber) < 1 && int32_t(Load32(task + 36) + Load32(task + 32)) < 151)
    {
        Store32(task + 20, Load32(task + 20) + 1);
        // Get ready once more
        CallMethod(ctx, base, task, 28);
        // Close what the first list was read with
        const uint32_t enumerator = Load32(task + 8);
        if (enumerator != 0 && enumerator != kNone)
        {
            Call(ctx, base, CloseHandle, enumerator);
            Store32(task + 8, 0);
        }
        // Begin the work again, now for the second list
        const uint32_t wasStarted = Call(ctx, base, shared_places_add, task);
        if (True(wasStarted))
            Store16(task + 4, uint32_t(Load16(task + 4)) | 2);
        else
            isDone = 1;
        left = wasStarted;
    }
    else
    {
        left = task;
        isDone = 1;
    }
    // Both are there: fill the catalogue
    if (True(isDone))
    {
        const uint32_t memory = Load32(task + 28);
        if (memory != 0)
        {
            left = Call(ctx, base, content_catalogue_load, Load32(task + 12), memory, Load32(task + 32),
                Load32(task + 36));
        }
        // All of it is used up
        Store32(task + 28, 0);
        Store32(task + 32, 0);
        Store32(task + 36, 0);
    }
    return left;
})

// Reading the list of saved things has failed.
//   In:  r3 task: the background work: +12 the controller
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(822F76E0, content_enumerate_task_failure, {
    const uint32_t task = ctx.r3.u32;
    return Call(ctx, base, content_catalogue_give_entries_back, Load32(task + 12));
})

// C++ library: prepares an error object.
//   In:  r3 exception: the object
H3_REPLACE_INT(822F7990, exception_construct, {
    const uint32_t exception = ctx.r3.u32;
    Store32(exception, kExceptionFunctions);
    return ctx.r3.u32;
})

// C++ library: ends an error object.
//   In:  r3 exception: the object
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822F79A0, exception_destruct, {
    const uint32_t exception = ctx.r3.u32;
    return Call(ctx, base, sub_8258D7C0, exception);
})

// C++ library: ends an error object, and gives its memory back if wanted.
//   In:  r3 exception: the object
//        r4 bits: bit 1: give the memory back
H3_REPLACE_INT(822F79A8, exception_delete, {
    const uint32_t exception = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Which functions belong to it: only those of the most basic kind now
    Store32(exception, kExceptionFunctions);
    if ((bits & 1) != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, exception);
    }
    return exception;
})

// Allocates memory for sounds.
//   In:  r3 size: how many bytes
//   Out: r3 = the memory, or 0
H3_REPLACE_INT(822F7B10, sound_memory_allocate, {
    const uint32_t size = ctx.r3.u32;
    return Call(ctx, base, XMemAlloc, size, 0x20824000u);
})

// Gives memory for sounds back.
//   In:  r3 the memory
//        r6 fourth
//        r7 fifth
//        r8 sixth
//   Out: r3 = a leftover
H3_REPLACE_INT(822F7B20, sound_memory_free, {
    const uint32_t memory = ctx.r3.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    // (0x20824000 marks memory of the sound part)
    return Call(ctx, base, XMemFree, memory, 0x20824000u, 0u, fourth, fifth, sixth);
})

// Changes the size of memory for sounds: allocates new memory and copies what fits.
//   In:  r3 memory: the old memory, or 0
//        r4 size: how many bytes are needed
//   Out: r3 = the new memory
H3_REPLACE_INT(822F7B30, sound_memory_resize, {
    const uint32_t memory = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t newMemory = Call(ctx, base, XMemAlloc, size, 0x20824000u);
    if (memory == 0)
        return newMemory;
    // How big was the old one? Copy the smaller of the two sizes
    const uint32_t oldSize = Call(ctx, base, sub_82582760, memory, 0x20824000u);
    const uint32_t copied = int32_t(size) <= int32_t(oldSize) ? size : oldSize;
    Call(ctx, base, memory_copy_fast, newMemory, memory, copied);
    Call(ctx, base, XMemFree, memory, 0x20824000u);
    return newMemory;
})

// Tells what a sound effect needs: one channel.
//   In:  r4 info: where the answer goes
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F8048, sound_effect_get_info_one, {
    const uint32_t info = ctx.r4.u32;
    Store8(info, 1);
    Store16(info + 2, 1);
    return 0;
})

// Gives the settings of a sound effect.
//   In:  r3 the effect
//        r4 settingsAt: gets them
//   Out: r3 = 0: all is well
H3_REPLACE_INT(822F81B0, sound_effect_get_settings, {
    const uint32_t effect = ctx.r3.u32, settingsAt = ctx.r4.u32;
    Store32(settingsAt, Load32(effect + 4));
    return 0;
})

// Tells how much memory this sound effect needs.
//   In:  r4 sizeAt: gets the size
//   Out: r3 = 0: all is well
H3_REPLACE_INT(822F81C0, sound_effect_get_size_64, {
    const uint32_t sizeAt = ctx.r4.u32;
    Store32(sizeAt, 64);
    return 0;
})

// Creates a sound effect that lets only low tones through.
//   In:  r3 effectKind: the kind of effect
//        r4 allocator: who gives the memory
//        r5 effectAt: gets the effect, or 0
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F81D0, sound_effect_create_low_pass, {
    const uint32_t effectKind = ctx.r3.u32, allocator = ctx.r4.u32, effectAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The one who gives the memory is an object; its sixth function (+20) allocates
    const uint32_t memory = CallMethod(ctx, base, allocator, 20, 64u);
    if (memory != 0)
    {
        // Hand over the little program that does the work, and how big its settings are
        const uint32_t effect = Call(ctx, base, sound_effect_start, memory, Load32(effectKind + 4), kLowPassCode, 5u, 0u, 6u);
        Store32(effectAt, effect);
        return 0;
    }
    Store32(effectAt, 0);
    return 0;
})

// Creates a sound effect that makes some tones louder or quieter, for one channel.
//   In:  r3 effectKind: the kind of effect
//        r4 allocator: who gives the memory
//        r5 effectAt: gets the effect, or 0
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F8258, sound_effect_create_equalizer_1, {
    const uint32_t effectKind = ctx.r3.u32, allocator = ctx.r4.u32, effectAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The one who gives the memory is an object; its sixth function (+20) allocates
    const uint32_t memory = CallMethod(ctx, base, allocator, 20, 64u);
    if (memory != 0)
    {
        // Hand over the little program that does the work, and how big its settings are
        const uint32_t effect = Call(ctx, base, sound_effect_start, memory, Load32(effectKind + 4), kEqualizerCode1, 102u, 0u, 1u);
        Store32(effectAt, effect);
        return 0;
    }
    Store32(effectAt, 0);
    return 0;
})

// Creates a sound effect that makes some tones louder or quieter, in four ranges.
//   In:  r3 effectKind: the kind of effect
//        r4 allocator: who gives the memory
//        r5 effectAt: gets the effect, or 0
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F82E0, sound_effect_create_equalizer_4, {
    const uint32_t effectKind = ctx.r3.u32, allocator = ctx.r4.u32, effectAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The one who gives the memory is an object; its sixth function (+20) allocates
    const uint32_t memory = CallMethod(ctx, base, allocator, 20, 64u);
    if (memory != 0)
    {
        // Hand over the little program that does the work, and how big its settings are
        const uint32_t effect = Call(ctx, base, sound_effect_start, memory, Load32(effectKind + 4), kEqualizerCode4, 102u, 0u, 1u);
        Store32(effectAt, effect);
        return 0;
    }
    Store32(effectAt, 0);
    return 0;
})

// C++ library: one user less for a shared object. The last one frees its text.
//   In:  r3 the object: +8 how many users
//   Out: r3 = how many users are left
// (name unconfirmed)
H3_REPLACE_INT(822F8368, locale_part_release, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t users = Load32(object + 8);
    const uint32_t usersLeft = users - 1;
    Store32(object + 8, usersLeft);
    // Somebody still uses it
    if (usersLeft != 0)
        return usersLeft;
    Call(ctx, base, string_free, object + 20);
    return 0;
})

// C++ library: empties a text (std::string). If it was longer than 15 letters, its memory is given back.
//   In:  r3 the text: +4 the letters or where they are, +20 how many, +24 for how many there is room
//   Out: r3 = a leftover
H3_REPLACE_INT(822F83A8, string_free, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t left = text;
    // Up to 15 letters lie in the object itself; more have memory of their own
    if (Load32(text + 24) >= 16)
    {
        const uint32_t letters = Load32(text + 4);
        if (letters != 0)
        {
            const uint32_t library = Call(ctx, base, library_global_get);
            left = Call(ctx, base, RtlFreeHeap, library, 0u, letters);
        }
    }
    // Empty, with room for 15 letters
    Store32(text + 20, 0);
    Store32(text + 24, 15);
    Store8(text + 4, 0);
    return left;
})

// C++ library: makes a text equal to a part of another text.
//   In:  r3 the text
//        r4 other: the other text
//        r5 start: the first letter of the part
//        r6 wanted: how many letters at most
//   Out: r3 = a leftover
H3_REPLACE_INT(822F8418, string_assign_part, {
    const uint32_t text = ctx.r3.u32, other = ctx.r4.u32, start = ctx.r5.u32, wanted = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // The part begins behind the end: an error
    if (Load32(other + kTextLength) < start)
        Call(ctx, base, library_throw_out_of_range);
    // Not more letters than there are
    const uint32_t count = std::min(wanted, Load32(other + kTextLength) - start);
    // A part of itself: cut off the end and the beginning
    if (text == other)
    {
        Call(ctx, base, string_erase, text, count + start, kNone);
        Call(ctx, base, string_erase, text, 0u, start);
        return text;
    }
    if (!True(Call(ctx, base, string_make_room, text, count, 0u)))
        return text;
    Call(ctx, base, memory_copy_checked, LettersOf(text), Load32(text + kTextRoom), LettersOf(other) + start, count);
    SetLength(text, count);
    return text;
})

// C++ library: makes a text equal to some letters.
//   In:  r3 the text
//        r4 the letters
//        r5 count: how many
//   Out: r3 = a leftover
H3_REPLACE_INT(822F85B0, string_assign, {
    const uint32_t text = ctx.r3.u32, letters = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The letters are a part of this very text: only cut it to that part
    const uint32_t begin = LettersOf(text);
    if (letters >= begin && letters < Load32(text + kTextLength) + begin)
        return Call(ctx, base, string_assign_part, text, text, letters - begin, count);
    if (!True(Call(ctx, base, string_make_room, text, count, 0u)))
        return text;
    Call(ctx, base, memory_copy_checked, LettersOf(text), Load32(text + kTextRoom), letters, count);
    SetLength(text, count);
    return text;
})

// C++ library: removes some letters from a text.
//   In:  r3 the text
//        r4 start: the first letter to remove
//        r5 wanted: how many at most
//   Out: r3 = a leftover
H3_REPLACE_INT(822F86D8, string_erase, {
    const uint32_t text = ctx.r3.u32, start = ctx.r4.u32, wanted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The part begins behind the end: an error
    if (Load32(text + kTextLength) < start)
        Call(ctx, base, library_throw_out_of_range);
    // Not more letters than there are
    const uint32_t available = Load32(text + kTextLength) - start, count = std::min(wanted, available);
    if (count == 0)
        return text;
    // Move the letters behind the part to where it began
    const uint32_t part = LettersOf(text) + start;
    Call(ctx, base, memory_move_checked, part, Load32(text + kTextRoom) - start, part + count, available - count);
    SetLength(text, Load32(text + kTextLength) - count);
    return text;
})

// Tells what this sound effect needs, depending on its kind.
//   In:  r3 the effect: +20 its kind
//        r4 info: where the answer goes
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F8D70, sound_meter_get_info, {
    const uint32_t effect = ctx.r3.u32, info = ctx.r4.u32;
    const uint32_t kind = Load32(effect + 20);
    // How many inputs it needs: 2 for kind 0, 1 for kind 1, 2 for the others
    if (kind == 0)
    {
        Store8(info, 2);
        Store16(info + 2, 0);
        return 0;
    }
    Store16(info + 2, 0);
    Store8(info, ((kind - 1) != 0 ? 1u : 0u) + 1);
    return 0;
})

// Changes the setting of a sound effect while no sound is being worked on.
//   In:  r3 the effect: +12 the setting
//        r4 number: which setting; only 0 is known
//        r6 valueAt: where the new value is
//   Out: r3 = 0 if all is well, or an error number
H3_REPLACE_INT(822F8E28, sound_effect_set_value, {
    const uint32_t effect = ctx.r3.u32, number = ctx.r4.u32, valueAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Keep the thread that makes the sound out (0x10001), and let it in again at the end (0x10003)
    Call(ctx, base, sub_826BFE20, 0x10001u);
    if (True(number))
    {
        Call(ctx, base, sub_826BFE20, 0x10003u);
        // (the system's number for "failed")
        return 0x80004005;
    }
    Store32(effect + 12, Load32(valueAt));
    Call(ctx, base, sub_826BFE20, 0x10003u);
    return 0;
})

// Tells how much memory this sound effect needs.
//   In:  r4 sizeAt: gets the size
//   Out: r3 = 0: all is well
H3_REPLACE_INT(822F8E88, sound_effect_get_size_24, {
    const uint32_t sizeAt = ctx.r4.u32;
    Store32(sizeAt, 24);
    return 0;
})

// Creates a small sound effect of kind 0.
//   In:  r3 effectKind: the kind of effect
//        r4 allocator: who gives the memory
//        r5 effectAt: gets the effect, or 0
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F8E98, sound_meter_create_kind_0, {
    const uint32_t effectKind = ctx.r3.u32, allocator = ctx.r4.u32, effectAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The one who gives the memory is an object; its sixth function (+20) allocates
    const uint32_t effect = CallMethod(ctx, base, allocator, 20, 24u);
    if (effect != 0)
    {
        const uint32_t settings = Load32(effectKind + 4);
        Store32(effect + 4, settings);
        // Fill it in: +20 the kind, +8 one user, +12 no setting yet
        Store32(effect + 20, 0);
        Store32(effect, kMeterFunctions);
        Store32(effect + 8, 1);
        Store32(effect + 12, kNone);
        Store32(effect + 16, settings);
        // Let it get ready
        CallMethod(ctx, base, effect, 28, effectKind, allocator);
        Store32(effectAt, effect);
        return 0;
    }
    CallIndirect(ctx, base, Load32(Load32(0) + 28), 0u, effectKind, allocator);
    Store32(effectAt, 0);
    return 0;
})

// Creates a small sound effect of kind 1.
//   In:  r3 effectKind: the kind of effect
//        r4 allocator: who gives the memory
//        r5 effectAt: gets the effect, or 0
//   Out: r3 = 0: all is well
// (name unconfirmed)
H3_REPLACE_INT(822F8F38, sound_meter_create_kind_1, {
    const uint32_t effectKind = ctx.r3.u32, allocator = ctx.r4.u32, effectAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The one who gives the memory is an object; its sixth function (+20) allocates
    const uint32_t effect = CallMethod(ctx, base, allocator, 20, 24u);
    if (effect != 0)
    {
        const uint32_t settings = Load32(effectKind + 4);
        Store32(effect + 4, settings);
        // Fill it in: +20 the kind, +8 one user, +12 no setting yet
        Store32(effect + 20, 1);
        Store32(effect, kMeterFunctions);
        Store32(effect + 8, 1);
        Store32(effect + 12, kNone);
        Store32(effect + 16, settings);
        // Let it get ready
        CallMethod(ctx, base, effect, 28, effectKind, allocator);
        Store32(effectAt, effect);
        return 0;
    }
    CallIndirect(ctx, base, Load32(Load32(0) + 28), 0u, effectKind, allocator);
    Store32(effectAt, 0);
    return 0;
})

// Sets all settings of a sound effect to 0. They are packed together without gaps: switches of one byte and numbers of four.
//   In:  r3 settings: the settings (53 bytes)
// (name unconfirmed)
H3_REPLACE_INT(822F9058, sound_mix_settings_clear, {
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    // Only the first switch is on
    Store8(settings, 1);
    Store8(settings + 5, 0);
    Store8(settings + 10, 0);
    Store8(settings + 31, 0);
    Store8(settings + 40, 0);
    // All numbers are 0. They don't begin at multiples of 4, so they are written as plain words
    Store32(settings + 1, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 6, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 11, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 15, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 19, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 23, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 27, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 32, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 36, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 41, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 45, std::bit_cast<uint32_t>(float(zero)));
    Store32(settings + 49, std::bit_cast<uint32_t>(float(zero)));
    return ctx.r3.u32;
})

// Prepares a sound effect object: only its list of functions.
//   In:  r3 the effect
H3_REPLACE_INT(822F9250, sound_effect_construct, {
    const uint32_t effect = ctx.r3.u32;
    Store32(effect, kEffectFunctions);
    return ctx.r3.u32;
})

// Copies the settings of a sound effect (53 bytes).
//   In:  r4 target: where to
//        r5 source: from where
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822F9EA0, sound_mix_settings_copy, {
    const uint32_t target = ctx.r4.u32, source = ctx.r5.u32;
    return Call(ctx, base, memory_copy_fast, target, source, 53u);
})

// One user less for a sound effect. The last one deletes it.
//   In:  r3 the effect: +4 how many users
//   Out: r3 = how many users are left
H3_REPLACE_INT(822F9EB0, sound_effect_release, {
    const uint32_t effect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t users = Load32(effect + 4);
    const uint32_t usersLeft = users - 1;
    Store32(effect + 4, usersLeft);
    // The function at +28 of its table destroys it (1: and gives the memory back)
    if (usersLeft == 0)
    {
        CallMethod(ctx, base, effect, 28, 1u);
        return 0;
    }
    return usersLeft;
})

// Tells what a sound effect needs.
//   In:  r4 info: where the answer goes
//   Out: r3 = 0, or an error number without a place for the answer
// (name unconfirmed)
H3_REPLACE_INT(822F9F08, sound_effect_get_info_zero, {
    const uint32_t info = ctx.r4.u32;
    if (info == 0)
        return 0x80070057;
    Store8(info, 1);
    Store16(info + 2, 0);
    return 0;
})

// Gives a number that belongs to a sound effect.
//   In:  r3 the effect
//        r4 numberAt: gets it
//   Out: r3 = 0, or an error number without a place for the answer
// (name unconfirmed)
H3_REPLACE_INT(822FA050, sound_effect_get_context, {
    const uint32_t effect = ctx.r3.u32, numberAt = ctx.r4.u32;
    if (numberAt != 0)
    {
        Store32(numberAt, Load32(effect + 8));
        return 0;
    }
    return 0x80070057;
})

// Looks for solid parts of an object's model near a point. Each part has an own place and turn, so the point is moved into the space of
// the part first.
//   In:  r3 model: the model {the material, +4 to +12 which parts, +16 where they are, 52 bytes each}
//        r4 the point
//        r8 kind: is noted with what is found
//        f1 radius: how near
//        f2, f3: how much the solid things rub, and how much they spring back
//   Out: r3 = 1 if something was found
H3_REPLACE_INT(822FA6A0, solid_things_collect_from_model, {
    const double radius = ctx.f1.f64, rubs = ctx.f2.f64, springs = ctx.f3.f64;
    const uint32_t model = ctx.r3.u32, point = ctx.r4.u32, kind = ctx.r8.u32;
    constexpr uint32_t kPlaceBytes = 52, kWhat = 6;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7424);
    // Go through the parts of the model that count {.., +20 which one, +24 its shape}
    const uint32_t local = frame.Address(16), inverse = frame.Address(32), parts = frame.Address(96), touched = frame.Address(128);
    Call(ctx, base, mapped_bytes_set, parts, Load32(model + 4), Load32(model + 8), Load32(model + 12));
    uint32_t wasFound = 0;
    while (True(Call(ctx, base, model_section_iterator_next, parts)))
    {
        // From the world into the space of the part: {how large, +4 forward, +16 left, +28 up, +40 where}
        const uint32_t part = Load32(parts + 20), place = Load32(model + 16) + (part & 0xFF) * kPlaceBytes;
        Call(ctx, base, matrix4x3_inverse, place, inverse);
        const uint32_t shape = Load32(parts + 24);
        // First the size, then the turn, then the place
        constexpr uint32_t kForward = 4, kLeft = 16, kUp = 28, kWhere = 40;
        const double scale = Real(inverse);
        const double x = Single(Real(point) * scale), y = Single(Real(point + 4) * scale), z = Single(Real(point + 8) * scale);
        const auto Along = [&](double way, uint32_t direction, uint32_t axis) { return way * Real(inverse + direction + axis); };
        // (The original adds up y before z for two of the axes)
        StoreFloat(local, Single(Single(Along(x, kForward, 0) + Single(Along(z, kUp, 0) + Single(Along(y, kLeft, 0)))) + Real(inverse + kWhere)));
        StoreFloat(local + 4,
            Single(Single(Along(x, kForward, 4) + Single(Along(y, kLeft, 4) + Single(Along(z, kUp, 4)))) + Real(inverse + kWhere + 4)));
        StoreFloat(local + 8,
            Single(Single(Along(x, kForward, 8) + Single(Along(z, kUp, 8) + Single(Along(y, kLeft, 8)))) + Real(inverse + kWhere + 8)));
        // What does it touch? The radius has to be scaled, too
        ctx.f1.f64 = Single(scale * radius);
        if (!True(Call(ctx, base, collision_tree_test, shape, kWhat, 0u, 0u, local, 0u, touched)))
            continue;
        // Make solid things from it (the last arguments: none, and the kind)
        Store32(frame.Address(12), kind);
        Store32(frame.Address(4), kNone);
        ctx.f1.f64 = rubs;
        ctx.f2.f64 = springs;
        Call(ctx, base, solid_things_make_from_shape, shape, touched, place, 0u, 0u, Load32(model), part, kNone);
        wasFound = 1;
    }
    return wasFound;
})

// Says whether an area of a match (a hill, a goal, a territory) is switched on. The bit for it is kept in the object that marks the area.
//   In:  r3 area: the area {.., +96 the object}
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822FE9B8, game_area_is_on, {
    const uint32_t object = Load32(ctx.r3.u32 + 96);
    constexpr uint32_t kIsOn = 1 << 8;
    GuestFrame frame(ctx, base, 16);
    if (object == kNone)
        return 0;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    // Only objects made for matches have such a part; +340 says where it lies in the object
    if (data == 0 || SignedShort(data + 340) == kNone)
        return 0;
    const uint32_t part = data + SignedShort(data + 340);
    return part != 0 && (Load16(part) & kIsOn) != 0 ? 1 : 0;
})

// Compares two objects that mark areas, to sort them: by their order in the match, then by their number on the map.
//   In:  r3 firstAt: where the first object is
//        r4 secondAt: where the second object is
//   Out: r3 = below 0, 0 or above 0: which one comes first
H3_REPLACE_INT(822FEA30, game_area_compare, {
    const uint32_t first = Data(ctx, Load32(ctx.r3.u32)), second = Data(ctx, Load32(ctx.r4.u32));
    // +340 says where the part for matches lies in the object {.., +12 (byte) the order that the maker of the map gave it}
    const auto Order = [](uint32_t data) { return Signed8(Load8(data + SignedShort(data + 340) + 12)); };
    if (const uint32_t difference = Order(first) - Order(second); difference != 0)
        return difference;
    if (const uint32_t difference = SignedShort(first + 22) - SignedShort(second + 22); difference != 0)
        return difference;
    return SignedShort(first + 24) - SignedShort(second + 24);
})

// Ends the recording of a film: writes what is left and closes the file.
//   In:  r3 writer: the film {.., +4 (byte) 1 = it is being recorded, .., +16 the file, .., +280 the file's handle, .., +288 what is not
//          written yet, .., +4400}
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(822FECF0, film_writer_close, {
    const uint32_t writer = ctx.r3.u32, file = Load32(writer + 280);
    GuestFrame frame(ctx, base, 32);
    bool isFine = true;
    if (file != 0 && file != kNone)
    {
        // Close the last piece of the film, write what is still in memory, then the head with the final numbers
        // (The original doesn't tell its caller when already the first of these goes wrong)
        if (True(Call(ctx, base, film_writer_end_chunk, writer)))
            isFine = True(Call(ctx, base, write_buffer_flush, writer + 288)) && True(Call(ctx, base, film_writer_write_head, writer, 0u));
        // Close the file in any case, also if something went wrong
        Call(ctx, base, visibility_clear_marks, writer + 4400);
        Call(ctx, base, file_close, writer + 16);
    }
    Store8(writer + 4, 0);
    return isFine ? 1 : 0;
})

// Says whether a film is being recorded.
//   In:  r3 writer: the film
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FEDB8, film_writer_is_open, {
    const uint32_t writer = ctx.r3.u32;
    return uint32_t(Load8(writer + 4));
})
