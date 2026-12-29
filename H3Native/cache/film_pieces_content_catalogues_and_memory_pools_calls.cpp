// Functions for cutting pieces out of films, for the lists of stored files of each user, for pools of memory, and for the sound of the
// console.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(820A6598, file_writer_put);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820ED968, animation_channel_set_animation);
H3_GAME_FUNCTION(821015F0, block_heap_take);
H3_GAME_FUNCTION(82102A20, animation_record_pick_next_all);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(82137FE8, sound_channel_try_release);
H3_GAME_FUNCTION(82139C80, voice_set_effect_values);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(8219BCB0, saved_game_make_code);
H3_GAME_FUNCTION(8219C388, big_buffer_get);
H3_GAME_FUNCTION(8219C418, packed_state_release);
H3_GAME_FUNCTION(8219C4F0, packed_state_pack);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EE928, stream_get_place);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(822281D0, stored_work_is_running);
H3_GAME_FUNCTION(8227EC20, film_write_state_of_game);
H3_GAME_FUNCTION(82281DB0, wide_text_get_length_16);
H3_GAME_FUNCTION(82282500, film_find_player_of_user);
H3_GAME_FUNCTION(82282838, content_catalogue_ready);
H3_GAME_FUNCTION(82283730, stored_file_list_construct);
H3_GAME_FUNCTION(822838B8, saved_file_list_close);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(82283F88, stored_file_name_is_free);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284858, content_file_get_kind);
H3_GAME_FUNCTION(822848E0, content_file_get_name);
H3_GAME_FUNCTION(82285110, content_catalogue_let_others_go);
H3_GAME_FUNCTION(822856E0, content_file_check_head);
H3_GAME_FUNCTION(82285958, text16_trim_end_256);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(82285C70, memory_pool_new);
H3_GAME_FUNCTION(82285CD8, memory_pool_dispose);
H3_GAME_FUNCTION(82285D30, memory_pool_initialize);
H3_GAME_FUNCTION(82285DD0, heap_allocate);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(82286710, resource_cache_initialize);
H3_GAME_FUNCTION(8228DC28, timed_events_update);
H3_GAME_FUNCTION(8228DF00, loudspeaker_find_recent);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(82294150, film_camera_next_player);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822F5BB8, c_storage_device_show_selector);
H3_GAME_FUNCTION(822F6640, content_entry_close);
H3_GAME_FUNCTION(822F77D8, memory_kinds_sum_up);
H3_GAME_FUNCTION(822F9118, sound_effect_construct_with_table);
H3_GAME_FUNCTION(822FA260, sound_channel_state_reset);
H3_GAME_FUNCTION(822FC740, animation_graph_find_keyed_entry);
H3_GAME_FUNCTION(822FD4F8, blank_record_84_begin);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826C0738, XAudioCreateSubmixVoice);
PPC_EXTERN_FUNC(sub_826BFE20);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kLoudspeakerCount = 0x827F1A08;  // how many of them there are

        // The users of this console: 2,512 bytes each {(2 bytes) bits, ..}
        constexpr uint32_t kUsers = 4, kUserSize = 2512;

        // The letters that count as empty ones
        constexpr uint32_t kSpace = 32, kTab = 9, kNewLine = 10, kLineEnd = 13;

        // Copies a text with letters of 2 bytes, but not more than "most" of them, with the 0 at its end
        void CopyWideText(uint32_t out, uint32_t text, uint32_t most)
        {
            for (uint32_t i = 0; i < most; ++i)
            {
                const uint32_t letter = Load16(text + i * 2);
                Store16(out + i * 2, letter);
                if (letter == 0)
                    break;
            }
            // If it was too long, it is cut off here
            Store16(out + (most - 1) * 2, 0);
        }

        // Takes empty letters away from the end of a text; gives its new length. (Like the original this forgets the tabs, and doesn't stop at the
        // beginning of a text that has nothing else)
        uint32_t TrimEnd(uint32_t text, uint32_t length, uint32_t most)
        {
            for (; int32_t(length) < int32_t(most); --length)
            {
                const uint32_t last = text + length * 2 - 2, letter = Load16(last);
                if (letter != kSpace && letter != kLineEnd && letter != kNewLine)
                    break;
                Store16(last, 0);
            }
            return length;
        }
}

// Stores the state of the game at the beginning of a piece of a film, if one is being cut.
//   In:  r3 step: the tick in which the piece begins
//        r4 state: the state of the game
//        r5 stateBytes: how large it is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822814F8, film_clip_store_begin, {
    constexpr uint32_t kClipHasFailed = 0x8279360C;
    const uint32_t step = ctx.r3.u32, state = ctx.r4.u32, stateBytes = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // State 1: a piece begins here. 2: its first state is stored
    if (Load32(kClipState) != 1)
        return 0;
    Call(ctx, base, saved_game_make_code, 0u, 0u);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(0), 0);
    // Pack the state of the game, so that the piece can be played from here on, and write it into the film
    const uint32_t isTaken = Call(ctx, base, big_buffer_get, kPackedState);
    uint32_t isDone = 0;
    if (True(isTaken))
    {
        const uint32_t isPacked = Call(ctx, base, packed_state_pack, kPackedState, 0u, state, stateBytes, frame.Address(4),
            frame.Address(0));
        if (True(isPacked))
        {
            const uint32_t isWritten = Call(ctx, base, film_write_state_of_game, kClipFilm, step, Load32(frame.Address(4)),
                Load32(frame.Address(0)));
            if (True(isWritten))
                isDone = 1;
        }
        Call(ctx, base, packed_state_release, kPackedState);
    }
    // Note that it didn't work, so that the player gets a message
    if (!True(isDone))
    {
        Store8(kClipHasFailed, 1);
        if (!True(isDone))
            return 0;
    }
    Store32(kClipState, 2);
    return 1;
})

// Notes which camera shows the film, whom it follows, and where it is, so that this can be stored.
//   In:  r3 out: gets the state of the camera, 36 bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82281700, film_note_camera, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kNoteSize = 36;
    constexpr uint32_t kCameraSize = 352, kViewSize = 968;  // of each user
    constexpr uint32_t kFollows = 1;                         // the director's answer: the camera follows somebody
    constexpr uint32_t kGetKind = 0, kGetTarget = 12;        // functions of a camera
    constexpr uint32_t kFlies = 2, kOutOfEyes = 3;           // kinds of cameras
    constexpr uint32_t kUnits = 4099;                        // characters, vehicles and creatures
    enum Note : uint32_t { kFromInside = 1, kFromOutside = 2 };
    GuestFrame frame(ctx, base, 64);
    // The first user with a player at this console
    uint32_t user = 0;
    while (user < kUsers && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
        ++user;
    // Begin with an empty note {how it is seen, +4 which player, +8 where the camera is, +20 where it looks to, +32 (byte) a bit of a flying camera}
    SetToZero(out, kNoteSize);
    if (user >= kUsers)
        return out;
    // Does their camera follow somebody?
    const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * kCameraSize;
    if (CallMethod(ctx, base, director, 0, 0u, 0u, 0u, 0u, 0u, 0u, 9u) != kFollows)
        return ctx.r3.u32;
    const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + user * kCameraSize + 4;
    const uint32_t kind = CallMethod(ctx, base, camera, kGetKind), target = CallMethod(ctx, base, camera, kGetTarget);
    // Which player is that?
    uint32_t player = kNone, left = target;
    if (target != kNone)
    {
        const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, target, kUnits);
        if (const uint32_t owner = unit != 0 ? Load32(unit + 380) : kNone; owner != kNone)
            player = owner & 0xFFFF;
        left = unit;
    }
    Store32(out + 4, player);
    if (kind == kOutOfEyes)
    {
        Store32(out, kFromInside);
        return left;
    }
    // From outside: then the place of the camera counts, too
    Store32(out, kFromOutside);
    const uint32_t view = TlsSlot(ctx, tls::kObservers) + user * kViewSize;
    Copy(out + 8, view + 272, 12);
    Copy(out + 20, view + 312, 12);
    if (kind == kFlies)
        Store8(out + 32, Load32(camera + 48) & 1);
    return left;
})

// Ends the work that runs for a piece of a film.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82281890, film_clip_end_task, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t task = Load32(kClipTask);
    if (task == 0)
        return 0;
    const uint32_t done = Call(ctx, base, system_task_cancel, task);
    Store32(kClipTask, 0);
    return done;
})

// Closes the page that says that a piece is being saved.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82281A78, film_clip_close_page, {
    constexpr uint32_t kPageIsOpen = 0x82793950;
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kPageIsOpen) == 0)
        return first;
    // Look for it among all pages, by its name
    const uint32_t page = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kInProgressMini);
    uint32_t out = page;
    // Function 192 closes it
    if (page != 0)
        out = CallMethod(ctx, base, page, 192, 0u, 1u);
    Store8(kPageIsOpen, 0);
    return out;
})

// Fills the file up with zeros to a multiple of 4096 bytes.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82281B00, film_clip_fill_block, {
    GuestFrame frame(ctx, base, 80);
    uint32_t isDone = 0;
    // Is the file of the piece open?
    if (Load32(kClipFileState) == 1)
    {
        // How long is it, and how much is missing to the next multiple?
        const uint32_t size = Call(ctx, base, stream_get_place, kClipFile);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(8), 0);
        isDone = 1;
        const uint32_t padded = size + 4095;
        const uint32_t missing = (padded & 0xFFFFF000) - size;
        const uint32_t words = missing >> 2;
        // First 4 bytes at a time, then single ones. After each step: did everything arrive?
        for (uint32_t word = 0; int32_t(word) < int32_t(words); ++word)
        {
            Call(ctx, base, file_writer_put, kClipFile, frame.Address(8), 4u, frame.Address(4));
            if (Load32(frame.Address(4)) != 4)
            {
                isDone = 0;
                break;
            }
        }
        Store8(frame.Address(0), 0);
        for (uint32_t byte = 0; int32_t(byte) < int32_t(missing & 3); ++byte)
        {
            Call(ctx, base, file_writer_put, kClipFile, frame.Address(0), 1u, frame.Address(4));
            if (Load32(frame.Address(4)) != 1)
                return 0;
        }
    }
    return isDone;
})

// Copies a text of up to 16 letters, and puts a 0 at its end.
//   In:  r3 out: where to put it
//        r4 the text
// (name unconfirmed)
H3_REPLACE_INT(82281BE8, text16_copy_16, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32;
    CopyWideText(out, text, 16);
    return out;
})

// Takes the empty letters at the beginning and at the end of a text away.
//   In:  r3 the text, up to 16 letters
//   Out: r3 = how long it is now
// (name unconfirmed)
H3_REPLACE_INT(82281C60, text16_trim_16, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kMost = 16;
    GuestFrame frame(ctx, base, 32);
    // How many empty letters does it begin with? Move the rest to the beginning
    const uint32_t length = Call(ctx, base, wide_text_get_length_16, text);
    uint32_t first = 0;
    for (; int32_t(first) < int32_t(length); ++first)
        if (const uint32_t letter = Load16(text + first * 2); letter != kSpace && letter != kTab && letter != kLineEnd && letter != kNewLine)
            break;
    if (first != 0)
    {
        const uint32_t bytes = (length - first) * 2;
        Call(ctx, base, memory_move, text, text + first * 2, bytes);
        Store16(text + bytes, 0);
    }
    return TrimEnd(text, Call(ctx, base, wide_text_get_length_16, text), kMost);
})

// Copies a text of up to 128 letters, and puts a 0 at its end.
//   In:  r3 out: where to put it
//        r4 the text
// (name unconfirmed)
H3_REPLACE_INT(82281D38, text16_copy_128, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32;
    CopyWideText(out, text, 128);
    return out;
})

// Points the camera of a film at the player whom it follows.
//   In:  r3 the camera
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82282348, film_camera_update_target, {
    const uint32_t camera = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wished = Load32(camera + 320);
    Store32(frame.Address(0), Load32(camera + 324));
    const uint32_t isFound = Call(ctx, base, film_find_player_of_user, wished, frame.Address(0));
    const uint32_t player = Load32(frame.Address(0));
    uint32_t out = isFound;
    // Follow their character, or the body of their last life if they are dead
    if (player != kNone)
    {
        const uint32_t entry = TlsElement(ctx, kPlayers, player, 880);
        const uint32_t unit = Load32(entry + 40);
        const uint32_t target = unit == kNone ? Load32(entry + 44) : unit;
        Call(ctx, base, observer_set_player, camera, player);
        out = CallMethod(ctx, base, camera + 4, 16, target);
    }
    // +341: look for another one if there is nothing to see. Function 12 tells what the camera looks at
    if (Load8(camera + 341) == 0)
        return out;
    const uint32_t object = CallMethod(ctx, base, camera + 4, 12);
    if (object != kNone)
        return object;
    return Call(ctx, base, film_camera_next_player, camera);
})

// Prepares the lists of stored files for four users, and the works for signing in.
//   Out: r3 = where the lists are
// (name unconfirmed)
H3_REPLACE_INT(82282898, stored_files_construct, {
    constexpr uint32_t kWorkFunctions = 0x82042380, kSignInWorkResult = 0x82F03A68, kWork1 = 0x82F03A80, kWork1Mark = 0x82F03A84,
        kWork1User = 0x82F03A88,
        kWork1Functions = 0x82F03A8C, kWork1Result = 0x82F03A90, kWork1State = 0x82F03A92, kWork2 = 0x82F03AA8, kWork2Mark = 0x82F03AAC,
            kWork2User = 0x82F03AB0,
        kWork2Functions = 0x82F03AB4, kWork2Result = 0x82F03AB8, kWork2State = 0x82F03ABA, kWork3 = 0x82F03AD0, kWork3Mark = 0x82F03AD4,
            kWork3User = 0x82F03AD8, kWork3Functions = 0x82F03ADC, kWork3Result = 0x82F03AE0, kWork3State = 0x82F03AE2;
    GuestFrame frame(ctx, base, 32);
    // 672 bytes for each list
    uint32_t store = kStoredFiles;
    uint32_t usersLeft = 3;
    do
    {
        Call(ctx, base, stored_file_list_construct, store);
        store = store + 672;
        usersLeft = usersLeft - 1;
    } while (int32_t(usersLeft) >= 0);
    // Then the four works for signing in, 40 bytes each: {.., a number that marks it, the user, .., the state: 0 is nothing to do}
    Store32(kSignInWork, 0);
    Store32(kSignInWorkMark, 0xCACACACA);
    Store32(kSignInWorkUser, kNone);
    Store16(kSignInWorkResult, 0);
    Store16(kSignInWorkState, 0);
    Store32(kSignInWorkFunctions, kWorkFunctions);
    // The one for the second user
    Store32(kWork1, 0);
    Store32(kWork1Mark, 0xCACACACA);
    Store32(kWork1User, kNone);
    Store16(kWork1Result, 0);
    Store16(kWork1State, 0);
    Store32(kWork1Functions, kWorkFunctions);
    // .. for the third
    Store32(kWork2, 0);
    Store32(kWork2Mark, 0xCACACACA);
    Store32(kWork2User, kNone);
    Store16(kWork2Result, 0);
    Store16(kWork2State, 0);
    Store32(kWork2Functions, kWorkFunctions);
    // .. and for the fourth
    Store32(kWork3, 0);
    Store32(kWork3Mark, 0xCACACACA);
    Store32(kWork3User, kNone);
    Store16(kWork3Result, 0);
    Store16(kWork3State, 0);
    Store32(kWork3Functions, kWorkFunctions);
    return kStoredFilesAreReady;
})

// Ends the works of a list of stored files, and closes what is open.
//   In:  r3 store: the list of stored files
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82282970, stored_file_works_destroy, {
    constexpr uint32_t kSimplerWorkFunctions = 0x8203E204;
    const uint32_t store = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Two works: +616 looks for files, +592 does something with one file. In the states 1 to 3 they go on
    const uint32_t state1 = Load16(store + 622);
    Store32(store + 616, kSimplerWorkFunctions);
    if (int16_t(state1) == 1 || int16_t(state1) == 2 || int16_t(state1) == 3)
    {
        const uint32_t work1 = store + 616;
        Call(ctx, base, system_task_cancel, work1);
    }
    const uint32_t state2 = Load16(store + 598);
    Store32(store + 592, kSimplerWorkFunctions);
    if (int16_t(state2) == 1 || int16_t(state2) == 2 || int16_t(state2) == 3)
    {
        const uint32_t work2 = store + 592;
        Call(ctx, base, system_task_cancel, work2);
    }
    // The file that is open
    return Call(ctx, base, content_entry_close, store + 16, 1u);
})

// Notes for all four users that their memory units have changed, so that the lists are made anew.
// (name unconfirmed)
H3_REPLACE_INT(82282C80, users_storage_has_changed, {
    GuestFrame frame(ctx, base, 32);
    uint32_t user = 0;
    do
    {
        // Bit 3: it is known what lies on their devices
        const uint32_t userOffset = user * 2512;
        Store16(kConsoleUsers + userOffset, SignedShort(kConsoleUsers + userOffset) & 0xFFFFFFF7);
        Call(ctx, base, saved_file_list_close, user * 672 + kStoredFiles);
        user = NextUser(user);
    } while (user != kNone);
    return ctx.r3.u32;
})

// Begins to check a user who is signed in without the network, if no other check runs.
//   In:  r3 the user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82282CE8, user_begin_sign_in_check, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t offset = user * 2512;
    const uint32_t controller = offset + kConsoleUsers;
    const uint32_t isThere = Call(ctx, base, user_is_signed_in, controller);
    uint32_t out = isThere;
    // Bit 2: they are signed in to the network, so nothing has to be checked
    if (True(isThere) && ((uint32_t(Load16(kConsoleUsers + offset)) >> 2) & 1) == 0)
    {
        const uint32_t isOnline = Call(ctx, base, user_is_online_guest, controller);
        out = isOnline;
        if (!True(isOnline))
        {
            // Is one of the four works going on? In the states 1 to 3 it is
            uint32_t isBusy = 0;
            uint32_t other = 0;
            do
            {
                const uint32_t state = SignedShort(kSignInWorkState + other * 40);
                if (state == 1 || state == 2 || state == 3)
                {
                    isBusy = 1;
                    break;
                }
                other = NextUser(other);
            } while (other != kNone);
            // The console's own menu can only be open once
            if (!True(isBusy) && Load8(kGuideIsOpen) == 0)
                return Call(ctx, base, c_storage_device_show_selector, user * 40 + kSignInWork);
        }
    }
    return out;
})

// Tells the lists of all users which levels are in use now, so that their files stay open.
//   In:  r3 isInUse: 1, or 0 for none
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82283548, stored_files_note_level, {
    const uint32_t isInUse = ctx.r3.u32;
    constexpr uint32_t kIsMissing = 1 << 2;                    // bit of a user: their profile isn't there, but they still count
    constexpr uint32_t kStoreSize = 672, kAccountSize = 392;  // what each user has: a store of files, and an account
    constexpr uint32_t kNoCampaign = kNone, kUsualCampaign = 1;
    GuestFrame frame(ctx, base, 128);
    // Two lists: which campaign, and which level. Collect the levels that are in use
    const uint32_t campaigns = frame.Address(16), levels = frame.Address(32);
    uint32_t count = 0;
    const auto Add = [&](uint32_t campaign, uint32_t level) {
        Store32(campaigns + count * 4, campaign);
        Store32(levels + count * 4, level);
        ++count;
    };
    if (True(isInUse))
    {
        // The one that runs
        if (True(Call(ctx, base, game_in_progress)))
            Add(Load32(TlsSlot(ctx, kGame) + 44), Load32(TlsSlot(ctx, kGame) + 48));
        // The one that is loaded {(2 bytes) its kind, 0 for a level of the campaign, .., +8 its number}
        if (const uint32_t scenario = Load32(kScenario); scenario != 0)
            Add(Load16(scenario) == 0 ? kUsualCampaign : kNoCampaign, Load32(scenario + 8));
        // And the one that comes next
        const uint32_t nextCampaign = frame.Address(0), nextLevel = frame.Address(4);
        Store32(nextCampaign, kNone);
        Store32(nextLevel, kNone);
        if (True(Call(ctx, base, network_session_get_map_ids, nextCampaign, nextLevel)))
            Add(Load32(nextCampaign), Load32(nextLevel));
    }
    // Tell it to the store of each user
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        const uint32_t user = kConsoleUsers + i * kUserSize;
        if (!True(Call(ctx, base, user_is_signed_in, user)) && (Load16(user) & kIsMissing) == 0)
            continue;
        // Guests have no files of their own. The upper half of an account's number: 9 in the lowest four bits for an account that can go online,
        // and bit 6 or 7 for a guest of it
        if (const uint32_t place = SignedShort(kUserPlayer + i * kUserSize); place < kUsers)
            if (const uint32_t account = Load16(kOwnUserAccounts + place * kAccountSize); (account & 0xF) == 9 && (account & 0xC0) != 0)
                continue;
        Call(ctx, base, content_catalogue_let_others_go, kStoredFiles + i * kStoreSize, campaigns, levels, count);
    }
    return ctx.r3.u32;
})

// Prepares the list of the stored files of a user: nothing is open.
//   In:  r3 store: the list of stored files
// (name unconfirmed)
H3_REPLACE_INT(82283730, stored_file_list_construct, {
    constexpr uint32_t kFileWorkFunctions = 0x82042480, kSearchWorkFunctions = 0x820424A4;
    const uint32_t store = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // {whose list, +4 the files, +8 how many, .., +16 the file that is open, ..}
    Store32(store + 4, 0);
    Store32(store, kNone);
    Store32(store + 8, 0);
    Store16(store + 16, 0);
    Store32(store + 20, 0);
    Store32(store + 24, kNone);
    Store32(store + 28, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, store + 32, 0u, 248u);
    Call(ctx, base, memory_fill, store + 280, 0u, 308u);
    // The work with one file (from +592 on)
    Store16(store + 596, 0);
    Store16(store + 598, 0);
    Store32(store + 600, kNone);
    Store32(store + 604, 0);
    Store32(store + 608, 0);
    Store32(store + 612, 0);
    Store32(store + 592, kFileWorkFunctions);
    // The work that looks for files (from +616 on)
    Store16(store + 620, 0);
    Store16(store + 622, 0);
    Store32(store + 616, kSearchWorkFunctions);
    // What it has found until now
    Store32(store + 624, 0);
    Store32(store + 628, 0);
    Store32(store + 632, kNone);
    Store32(store + 636, kNone);
    Store32(store + 640, 0xCACACACA);
    Store32(store + 644, 0);
    Store32(store + 648, 0);
    Store32(store + 652, 0);
    Store32(store + 656, kNone);
    Store32(store + 660, 0);
    Store32(store + 664, 0);
    return store;
})

// Gives a stored file a new name. An empty name isn't allowed; if it doesn't work, a message is shown.
//   In:  r3 store: the list of stored files
//        r4 controller: the user who sees the message
//        r5 name: the new name
//        r6 kind: the kind of file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82284128, stored_file_rename, {
    const uint32_t store = ctx.r3.u32, controller = ctx.r4.u32, name = ctx.r5.u32, kind = ctx.r6.u32;
    GuestFrame frame(ctx, base, 560);
    Call(ctx, base, wide_string_copy_256, frame.Address(0), name);
    Call(ctx, base, text16_trim_end_256, frame.Address(0));
    // Spaces at the end don't count
    const uint32_t letters = Call(ctx, base, ustrnlen_256, frame.Address(0));
    if (letters == 0)
    {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBlankName, 0u, 0u, controller, 0u, 1u);
        return 0;
    }
    const uint32_t isDone = Call(ctx, base, stored_file_name_is_free, store, frame.Address(0), kind);
    // Another file has this name already
    if (!True(isDone))
    {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameNameTaken, 0u, 0u, controller, 0u, 1u);
        return 0;
    }
    return 1;
})

// Ends the works of a list of stored files.
//   In:  r3 store: the list of stored files
//        r4 owner: only the works of this one, or 0 for all
//        r5 isAll: 1 to end the search too
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82284EF0, stored_file_works_end, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    const uint32_t store = ctx.r3.u32, owner = ctx.r4.u32, isAll = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(isAll))
    {
        const uint32_t state1 = SignedShort(store + 622);
        if (state1 == 1 || state1 == 2 || state1 == 3)
            Call(ctx, base, system_task_cancel, store + 616);
        // The console looks through a device at the moment: that can't be given up, so wait for it
        if (Load32(store + 656) != kNone)
        {
            Call(ctx, base, wait_until_done, store + 660, kNumberIsSet, 0u);
            Store32(store + 656, kNone);
        }
    }
    const uint32_t state2 = SignedShort(store + 598);
    // The states 1 to 3: the work with one file goes on
    if (!(state2 == 1 || state2 == 2 || state2 == 3))
        return store + 592;
    if (owner != 0 && owner != Load32(store + 604))
        return store + 592;
    const uint32_t workNow = store + 592;
    return Call(ctx, base, system_task_cancel, workNow);
})

// Gives an entry of the list of stored files.
//   In:  r3 store: the list of stored files
//        r4 index: the entry
//   Out: r3 = where it is, or 0
// (name unconfirmed)
H3_REPLACE_INT(82285448, stored_file_get_entry, {
    const uint32_t store = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isReady = Call(ctx, base, content_catalogue_ready, store);
    if (True(isReady))
        return Call(ctx, base, datum_try_and_get, Load32(store + 4), index);
    return 0;
})

// One step of checking all stored files of a user: opens one, looks at it, and closes it again.
//   In:  r3 check: {state, user, file}
//   Out: r3 = 1 if all have been checked
// (name unconfirmed)
H3_REPLACE_INT(82285818, stored_file_check_step, {
    const uint32_t check = ctx.r3.u32;
    constexpr uint32_t kStoreSize = 672;
    enum State : uint32_t { kOpenNext = 0, kLook = 1 };
    constexpr uint32_t kPlain = 0, kPlainToo = 2;  // two kinds of files without a head that could be checked
    GuestFrame frame(ctx, base, 288);
    const uint32_t store = kStoredFiles + Load32(check + 4) * kStoreSize;
    if (!True(Call(ctx, base, allocation_is_live, store)))
        return 1;
    // Something else is done with the files just now: try again later
    if (True(Call(ctx, base, stored_work_is_running, store)))
        return 0;
    const uint32_t file = Load32(check + 8), state = Load32(check);
    if (file == kNone)
        return 1;
    const auto GoOn = [&] { Store32(check + 8, Call(ctx, base, content_catalogue_next, store, Load32(check + 8))); };
    if (state == kOpenNext)
    {
        // Open the next file. If that isn't possible, go on to the one after it
        if (True(Call(ctx, base, content_file_open, store, file, 0u)))
            Store32(check, kLook);
        else
            GoOn();
    }
    else if (state == kLook)
    {
        // It is open: look at it, and close it again. (The original reads the name of a damaged file, but does nothing with it)
        if (const uint32_t kind = Call(ctx, base, content_file_get_kind, store, file); kind != kPlain && kind != kPlainToo)
            if (!True(Call(ctx, base, content_file_check_head, store, Load32(check + 8))))
                Call(ctx, base, content_file_get_name, store, Load32(check + 8), frame.Address(0), 128u);
        Call(ctx, base, content_file_let_go, store, Load32(check + 8), 0u);
        GoOn();
        Store32(check, kOpenNext);
    }
    return 0;
})

// Takes the empty letters at the end of a text away.
//   In:  r3 the text, up to 256 letters
//   Out: r3 = how long it is now
// (name unconfirmed)
H3_REPLACE_INT(82285958, text16_trim_end_256, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kMost = 256;
    GuestFrame frame(ctx, base, 16);
    return TrimEnd(text, Call(ctx, base, ustrnlen_256, text), kMost);
})

// Hands on to another function.
//   In:  r4 size: how many bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822859D0, pool_owner_call_822859e8, {
    const uint32_t size = ctx.r4.u32;
    return Call(ctx, base, shared_heap_allocate, size);
})

// Hands on to another function.
//   In:  r4 memory: the piece, or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822859E0, pool_owner_call_82285aa0, {
    const uint32_t memory = ctx.r4.u32;
    return Call(ctx, base, shared_heap_free, memory);
})

// Makes a pool of memory for the pictures or the sounds of a level, as large as the level needs it.
//   In:  r3 owner: whom it belongs to
//        r4 kind: which memory
//        r5 sizes: what the level needs
//   Out: r3 = the pool
// (name unconfirmed)
H3_REPLACE_INT(82285B20, resource_pool_make, {
    constexpr uint32_t kPoolName = 0x82040D0C;
    const uint32_t owner = ctx.r3.u32, kind = ctx.r4.u32, sizes = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_kinds_sum_up, sizes, frame.Address(0));
    uint32_t size = 0;
    // In the kinds of levels 1 and 6 (the menu is one of them) there must be room for both sums, otherwise for the larger one
    if (kind != 1 && kind != 6)
    {
        const uint32_t size1 = Load32(frame.Address(0));
        const uint32_t size2 = Load32(frame.Address(8));
        size = size1 <= size2 ? size2 : size1;
    }
    else
    {
        size = Load32(frame.Address(12)) + Load32(frame.Address(4));
    }
    const uint32_t pool = Call(ctx, base, memory_pool_new, kPoolName, size + 1024, 0u, owner + 4);
    Store32(owner + 12, pool);
    // It gives memory in the simplest way
    Store8(pool + 61, 1);
    return pool;
})

// Throws such a pool away.
//   In:  r3 owner: whom it belongs to
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82285BB8, resource_pool_dispose, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t done = Call(ctx, base, memory_pool_dispose, Load32(owner + 12));
    Store32(owner + 12, 0);
    return done;
})

// Takes a piece out of such a pool.
//   In:  r3 owner: whom it belongs to
//        r6 size: how large
//   Out: r3 = the piece, or 0
// (name unconfirmed)
H3_REPLACE_INT(82285BF0, resource_pool_allocate, {
    const uint32_t owner = ctx.r3.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t pool = Load32(owner + 12);
    if (pool == 0)
        return 0;
    // The pool counts from its own beginning
    const uint32_t offset = Call(ctx, base, heap_allocate, pool, 0u, size);
    if (offset != 0)
        return offset + pool;
    return 0;
})

// Gives a piece back to such a pool.
//   In:  r3 owner: whom it belongs to
//        r5 the piece, or 0
//   Out: r3 = the pool
// (name unconfirmed)
H3_REPLACE_INT(82285C58, resource_pool_free, {
    const uint32_t owner = ctx.r3.u32, piece = ctx.r5.u32;
    const uint32_t pool = Load32(owner + 12);
    const uint32_t offset = piece == 0 ? 0 : piece - pool;
    Call(ctx, base, offset_list_unlink, pool, offset);
    return pool;
})

// Makes a pool of memory whose pieces can be moved together.
//   In:  r3 name: its name
//        r4 size: how large
//        r5 alignment: each piece begins at a multiple of this
//        r6 allocator: where the memory comes from
//   Out: r3 = the pool, or 0
// (name unconfirmed)
H3_REPLACE_INT(82285C70, memory_pool_new, {
    const uint32_t name = ctx.r3.u32, size = ctx.r4.u32, alignment = ctx.r5.u32, allocator = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // 84 bytes more for the head
    const uint32_t pool = CallMethod(ctx, base, allocator, 0, size + 84, name);
    if (pool == 0)
        return 0;
    Call(ctx, base, memory_pool_initialize, pool, name, size, alignment, allocator);
    return pool;
})

// Throws a pool of memory away.
//   In:  r3 the pool
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82285CD8, memory_pool_dispose, {
    const uint32_t pool = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t allocator = Load32(pool + 36);
    Call(ctx, base, memory_fill, pool, 0u, 68u);
    return CallMethod(ctx, base, allocator, 4, pool);
})

// Prepares the head of a pool of memory: the mark "pool", its name, size, and no pieces.
//   In:  r3 the pool
//        r4 name: its name
//        r5 size: how large
//        r6 alignment: each piece begins at a multiple of this
//        r7 allocator: where the memory comes from
//   Out: r3 = where the name is
// (name unconfirmed)
H3_REPLACE_INT(82285D30, memory_pool_initialize, {
    const uint32_t pool = ctx.r3.u32, name = ctx.r4.u32, size = ctx.r5.u32, alignment = ctx.r6.u32, allocator = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // Begin with everything 0
    Call(ctx, base, memory_fill, pool, 0u, 68u);
    // {"pool", +4 the name, +36 where the memory comes from, +40 how large, +44 how much is free, +48 the first free place, ..}
    Store32(pool, 0x706F6F6C);
    const uint32_t nameOut = pool + 4;
    Call(ctx, base, csstrncpy, nameOut, name, 32u);
    Store8(pool + 35, 0);
    Store32(pool + 36, allocator);
    Store32(pool + 64, alignment);
    const uint32_t firstPiece = pool + 83;
    // The pieces begin behind the head, at a multiple of 16
    const uint32_t firstOffset = (firstPiece & 0xFFFFFFF0) == 0 ? 0 : (firstPiece & 0xFFFFFFF0) - pool;
    Store32(pool + 48, firstOffset);
    Store32(pool + 40, size);
    Store32(pool + 44, size);
    Store32(pool + 52, 0);
    Store32(pool + 56, 0);
    Store8(pool + 60, 0);
    Store8(pool + 61, 0);
    Store8(pool + 63, 0);
    return nameOut;
})

// Moves all pieces of a pool together, so that the free memory is in one place at the end.
//   In:  r3 the pool
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822860B0, memory_pool_compact, {
    const uint32_t pool = ctx.r3.u32;
    constexpr uint32_t kFirstMemory = 48, kFirst = 52, kLast = 56, kIsLocked = 60, kHasMarks = 63, kKind = 64;  // in the pool
    constexpr uint32_t kMarkSize = 16;  // some pools have a mark in front of each piece, to find out when somebody writes too far
    GuestFrame frame(ctx, base, 64);
    // Only if nothing in it is locked. All places in a pool are counted from its beginning; 0 means "none"
    if (Load8(pool + kIsLocked) != 0 || Load32(pool + kFirst) == 0)
        return ctx.r3.u32;
    const auto MarkSize = [&] { return Load8(pool + kHasMarks) != 0 ? kMarkSize : 0; };
    const auto PlaceOf = [&](uint32_t address) { return address != 0 ? address - pool : 0; };

    // Go from the first piece to the last one, and move each down to the end of the one before. A piece: {how many bytes, +4 whose it is, +8 the next
    // one, +12 the one before}
    uint32_t end = Load32(pool + kFirstMemory) != 0 ? pool + Load32(pool + kFirstMemory) : 0;
    uint32_t last = 0, piece = pool + Load32(pool + kFirst);
    do
    {
        uint32_t begin = piece - MarkSize();
        if (begin > end)
        {
            // There is a gap before it: move it down, and tell its owner
            Call(ctx, base, memory_move, end, begin, Load32(piece));
            begin = end;
            piece = begin + MarkSize();
            if (Load8(pool + kIsLocked) == 0)
                CallIndirect(ctx, base, Load32(kMovedFunctions + Load32(pool + kKind) * 4), Load32(piece + 4), PlaceOf(piece) + 16);
        }
        // Connect it with the one before
        Store32(piece + 12, PlaceOf(last));
        Store32(last != 0 ? last + 8 : pool + kFirst, piece - pool);
        last = piece;
        end = begin + Load32(piece);
        piece = pool + Load32(piece + 8);
    } while (Load32(last + 8) != 0 && piece != 0);
    Store32(last + 8, 0);
    Store32(pool + kLast, last - pool);
    return ctx.r3.u32;
})

// Gives a library memory for a number of things from a pool.
//   In:  r3 owner: {the pool}
//        r4 count: how many
//        r5 size: how large each is
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(82286540, library_memory_allocate, {
    const uint32_t owner = ctx.r3.u32, count = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t pool = Load32(owner);
    const uint32_t offset = Call(ctx, base, heap_allocate, pool, 0u, count * size);
    if (offset != 0)
        return offset + pool;
    // (Nothing left. The original gives back what lies on the stack by chance)
    return Load32(frame.Address(0));
})

// Takes memory back from a library.
//   In:  r3 owner: {the pool}
//        r4 piece: the memory, or 0
//   Out: r3 = the pool
// (name unconfirmed)
H3_REPLACE_INT(82286590, library_memory_free, {
    const uint32_t owner = ctx.r3.u32, piece = ctx.r4.u32;
    const uint32_t pool = Load32(owner);
    const uint32_t offset = piece == 0 ? 0 : piece - pool;
    Call(ctx, base, offset_list_unlink, pool, offset);
    return pool;
})

// Makes a store for pieces of a large memory: those that weren't used for the longest time are thrown out.
//   In:  r3 name: its name
//        r4 size: how large the memory is
//        r5 shift: its pages have 2 to this power bytes
//        r6 count: for how many pieces
//        r7 fifth: this and the rest are handed on
//        r8 sixth
//        r9 seventh
//        r10 eighth
//        r1 + 92 stackArgument92_: handed on
//        r1 + 84 stackArgument84_: handed on
//   Out: r3 = the store
// (name unconfirmed)
H3_REPLACE_INT(822865E0, resource_cache_new, {
    const uint32_t stackArgument92 = Load32(ctx.r1.u32 + 92);
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t fifth = ctx.r7.u32, sixth = ctx.r8.u32, seventh = ctx.r9.u32, eighth = ctx.r10.u32;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeFifth{ctx.r7.u64};
    const uint32_t count = ctx.r6.u32;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeCount_{ctx.r6.u64};
    const uint32_t name = ctx.r3.u32, size = ctx.r4.u32, shift = ctx.r5.u32;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeName{ctx.r3.u64};
    GuestFrame frame(ctx, base, 96);
    const uint32_t allocator = stackArgument84;
    const uint32_t functions = Load32(Load32(allocator));
    const uint32_t cache = CallIndirect(ctx, base, functions, allocator, (uint32_t(int32_t(count + 31) >> 5) + (count + 9) * 6) << 2,
        wholeName, wholeCount_, wholeFifth, functions);
    const uint32_t rounded = cache + 132;
    Call(ctx, base, data_initialize, rounded, name, count, 24u, 0u, kCacheMemory);
    Store8(cache + 173, 1);
    Call(ctx, base, piece_store_reset, rounded);
    Store32(frame.Address(4), stackArgument92);
    Call(ctx, base, resource_cache_initialize, cache, name, shift, fifth, sixth, seventh, eighth, allocator);
    Store32(cache + 56, size);
    Store32(cache + 112, rounded);
    const uint32_t words = Load32(cache + 56);
    const uint32_t limit = words != 0 && rounded != 0 ? DivideUnsigned(words, Load32(cache + 164)) << 3 : kNone;
    Store32(cache + 64, limit);
    FillWords(cache + 80, 0x7FFFFFFF, 8);
    return cache;
})

// Prepares the head of such a store: the mark "weee", its name, and what it calls when pieces come and go.
//   In:  r3 cache: the store
//        r4 name: its name
//        r5 shift: the size of its pages
//        r6 fourth: the functions that it calls
//        r7 fifth
//        r8 sixth
//        r9 seventh
//        r10 allocator: where its memory comes from
//        r1 + 84 stackArgument84_: handed on
// (name unconfirmed)
H3_REPLACE_INT(82286710, resource_cache_initialize, {
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t cache = ctx.r3.u32, name = ctx.r4.u32, shift = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32, allocator = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    // Begin with everything 0
    Call(ctx, base, memory_fill, cache, 0u, 132u);
    Store32(cache + 124, stackArgument84);
    Call(ctx, base, csstrncpy, cache, name, 32u);
    Store8(cache + 31, 0);
    Store32(cache + 32, fourth);
    Store32(cache + 36, fifth);
    Store32(cache + 40, sixth);
    Store32(cache + 44, seventh);
    Store32(cache + 56, 0);
    Store32(cache + 60, shift);
    Store32(cache + 64, kNone);
    // No table of pieces yet, and the mark "weee"
    Store32(cache + 112, 0);
    Store32(cache + 116, 0x77656565);
    // No first and no last piece
    Store32(cache + 72, kNone);
    Store32(cache + 76, kNone);
    Store32(cache + 68, 1);
    Store32(cache + 52, 0);
    Store32(cache + 120, allocator);
    return cache;
})

// Throws such a store away.
//   In:  r3 cache: the store
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822867B8, resource_cache_store_dispose, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t allocator = Load32(cache + 120);
    Call(ctx, base, data_dispose, Load32(cache + 112));
    return CallMethod(ctx, base, allocator, 4, cache);
})

// Puts a piece at a certain place of the store, if that is free.
//   In:  r3 cache: the store
//        r4 index: which entry it gets
//        r5 page: the place
//        r6 size: how many bytes
//   Out: r3 = the entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82286C78, resource_cache_add_at, {
    const uint32_t cache = ctx.r3.u32, handle = ctx.r4.u32, page = ctx.r5.u32, size = ctx.r6.u32;
    constexpr uint32_t kEntrySize = 24;
    GuestFrame frame(ctx, base, 48);
    // The store {.., +56 how many pages, +60 how large a page is (as a power of two), .., +72 the first piece in the memory, +76 the last one, ..,
    // +112 the table of the pieces}. Is the entry really a free one?
    const uint32_t table = Load32(cache + 112), index = handle & 0xFFFF;
    if (index >= Load32(table + 32) || int32_t(Load32(table + 32)) < 0 || Load16(Load32(table + 68) + index * Load32(table + 36)) != 0)
        return kNone;
    // How many pages does it need? A begun page counts as a whole one
    const uint32_t shift = Load32(cache + 60), rest = size & (ShiftBit(shift) - 1);
    const uint32_t pages = ShiftRight(size, shift) + (rest != 0 ? 1 : 0), end = page + pages, allPages = Load32(cache + 56);

    // Go from the first piece to the last one, and look for a gap at the wanted place. "before": the piece in front of the gap
    uint32_t before = kNone;
    if (const uint32_t first = Load32(cache + 72); first == kNone)
    {
        // The memory is empty: it only has to fit
        if (int32_t(page) < 0 || page >= allPages || end > allPages)
            return kNone;
    }
    else
    {
        uint32_t gapBegin = 0;
        for (uint32_t piece = first;;)
        {
            // {(2 bytes) its number, .., +4 how many pages, +8 the first page, +12 the next piece, +16 the one before}
            const uint32_t entry = Load32(table + 68) + (piece & 0xFFFF) * kEntrySize, next = Load32(entry + 12);
            const uint32_t begins = Load32(entry + 8), ends = begins + Load32(entry + 4);
            // It would lie on top of this piece: not possible
            if (int32_t(page) >= int32_t(begins) && int32_t(page) < int32_t(ends))
                return kNone;
            if (int32_t(end) > int32_t(begins) && int32_t(end) <= int32_t(ends))
                return kNone;
            // It fits in front of this piece
            if (int32_t(page) >= int32_t(gapBegin) && int32_t(page) < int32_t(begins) && int32_t(end) <= int32_t(begins))
            {
                before = Load32(entry + 16);
                break;
            }
            if (next == kNone)
            {
                // Or behind the last one
                if (ends > page || end > allPages)
                    return kNone;
                before = Load32(cache + 76);
                break;
            }
            gapBegin = ends;
            piece = next;
        }
    }
    // Put it into the gap {the piece before, .., +8 the first page, +12 how many}
    const uint32_t gap = frame.Address(0);
    Store32(gap, before);
    Store32(gap + 4, kNone);
    Store32(gap + 8, page);
    Store32(gap + 12, pages);
    return Call(ctx, base, block_heap_take, cache, handle, kNone, gap, pages);
})

// Empties a table: all its places go into the list of free ones.
//   In:  r3 the table
//   Out: r3 = where its memory begins
// (name unconfirmed)
H3_REPLACE_INT(82286F08, hash_table_clear, {
    const uint32_t table = ctx.r3.u32;
    constexpr uint32_t kHeadSize = 64, kEntryHead = 12;
    GuestFrame frame(ctx, base, 32);
    // {.., +32 how many lists, +36 how many entries, +40 how large the data of an entry is, .., +56 the entries, +60 the first free one}. Behind that
    // lie the beginnings of the lists (4 bytes each), and then the entries {.., +8 the next one, +12 the data}
    const uint32_t lists = table + kHeadSize, listBytes = Load32(table + 32) * 4;
    Call(ctx, base, memory_fill, lists, 0u, listBytes + Load32(table + 36) * (Load32(table + 40) + kEntryHead));
    const uint32_t size = Load32(table + 40) + kEntryHead, count = Load32(table + 36);
    Store32(table + 56, lists + listBytes);
    Store32(table + 60, 0);
    // Each free entry knows the next one
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t entry = Load32(table + 56) + i * size;
        Store32(entry + 8, Load32(table + 60));
        Store32(table + 60, entry);
    }
    return lists;
})

// Makes a step in the sound of the console that mixes a player's voice: six channels into the last step.
//   In:  r4 volume: handed on
//   Out: r3 = the step
// (name unconfirmed)
H3_REPLACE_INT(82288518, sound_make_mix_voice, {
    const uint32_t volume = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // Six channels, each with full loudness; only the fourth, the deep tones, is silent
    const double one = Real(kOne);
    const double zero = Real(kZero);
    const uint32_t channels = Load8(kSoundMixChannels);
    StoreFloat(frame.Address(20), one);
    StoreFloat(frame.Address(28), one);
    StoreFloat(frame.Address(36), one);
    StoreFloat(frame.Address(44), zero);
    Store8(frame.Address(72), 1);
    Store8(frame.Address(80), channels);
    const uint32_t main = Load32(kSoundMainVoice);
    StoreFloat(frame.Address(52), one);
    StoreFloat(frame.Address(60), one);
    // Which channel goes to which: {from, to, .., +4 how loud}, 8 bytes for each
    Store8(frame.Address(16), 0);
    Store8(frame.Address(17), 0);
    Store8(frame.Address(24), 0);
    Store32(frame.Address(84), kSoundMeters);
    Store32(frame.Address(96), main);
    Store8(frame.Address(25), 1);
    Store8(frame.Address(32), 0);
    Store8(frame.Address(40), 0);
    Store32(frame.Address(4), frame.Address(80));
    Store32(frame.Address(100), frame.Address(64));
    Store8(frame.Address(48), 0);
    Store8(frame.Address(56), 0);
    Store8(frame.Address(88), 1);
    Store32(frame.Address(76), frame.Address(4));
    Store8(frame.Address(64), 6);
    Store32(frame.Address(68), frame.Address(16));
    Store8(frame.Address(33), 2);
    Store8(frame.Address(41), 3);
    Store8(frame.Address(49), 4);
    Store8(frame.Address(57), 5);
    // Where it goes to: the main voice, which mixes everything
    Store32(frame.Address(92), frame.Address(96));
    // The description of the voice: 48,000 samples in a second
    Call(ctx, base, memory_fill, frame.Address(113), 0u, 27u);
    Store8(frame.Address(121), 6);
    Store8(frame.Address(112), 0);
    Store8(frame.Address(113), 1);
    Store8(frame.Address(122), 1);
    Store32(frame.Address(116), 48000);
    Store32(frame.Address(128), frame.Address(88));
    Store32(frame.Address(124), frame.Address(72));
    // Make it and set the loudness of its effects
    Call(ctx, base, XAudioCreateSubmixVoice, frame.Address(112), frame.Address(0));
    const uint32_t voice = Load32(frame.Address(0));
    Store32(frame.Address(144), volume);
    Call(ctx, base, voice_set_effect_values, voice, 0u, 0u, 2u, frame.Address(144));
    return Load32(frame.Address(0));
})

// Tells how much memory a sound effect needs.
//   In:  r3 settings: its settings
//        r4 out: gets the number
//   Out: r3 = 0, or a fault number
// (name unconfirmed)
H3_REPLACE_INT(82288660, sound_effect_get_size, {
    const uint32_t settings = ctx.r3.u32, out = ctx.r4.u32;
    if (settings == 0 || out == 0)
        return 0x80070057;
    Store32(out, 3352);
    return 0;
})

// Makes a sound effect in memory that its owner gives.
//   In:  r3 settings: its settings
//        r4 allocator: where the memory comes from
//        r5 out: gets the effect
//   Out: r3 = 0, or a fault number
// (name unconfirmed)
H3_REPLACE_INT(82288690, sound_effect_make, {
    const uint32_t settings = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // (The number says that something is missing)
    if (settings == 0 || allocator == 0 || out == 0)
        return 0x80070057;
    // Function 20 gives memory. The effect is made in it, and its function 32 takes the settings
    const uint32_t memory = CallMethod(ctx, base, allocator, 20, 3352u);
    if (memory != 0)
    {
        const uint32_t effect = Call(ctx, base, sound_effect_construct_with_table, memory);
        CallMethod(ctx, base, effect, 32, settings, allocator);
        Store32(out, effect);
        return 0;
    }
    CallIndirect(ctx, base, Load32(Load32(0) + 32), 0u, settings, allocator);
    Store32(out, 0);
    return 0;
})

// Makes the steps in the sound of the console that all effects go through.
// (name unconfirmed)
H3_REPLACE_INT(82288730, sound_make_effect_voices, {
    constexpr uint32_t kFirstVoiceIsReady = 0x827E3830, kSecondVoiceIsReady = 0x827E3831;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // The six channels of the voice, and where each goes to
    Store32(frame.Address(0), frame.Address(8));
    const double one = Real(kOne);
    const double zero = Real(kZero);
    StoreFloat(frame.Address(84), one);
    StoreFloat(frame.Address(92), one);
    StoreFloat(frame.Address(100), zero);
    StoreFloat(frame.Address(108), one);
    Store32(frame.Address(12), 0);
    Store8(frame.Address(8), 3);
    StoreFloat(frame.Address(116), one);
    Store8(frame.Address(104), 3);
    StoreFloat(frame.Address(124), one);
    Store8(frame.Address(105), 3);
    Store8(frame.Address(32), 1);
    Store32(frame.Address(36), frame.Address(0));
    Store8(frame.Address(80), 0);
    Store8(frame.Address(81), 0);
    Store8(frame.Address(112), 4);
    Store8(frame.Address(113), 4);
    Store8(frame.Address(88), 1);
    Store8(frame.Address(89), 1);
    Store8(frame.Address(96), 2);
    Store8(frame.Address(97), 2);
    Store8(frame.Address(120), 5);
    Store8(frame.Address(121), 5);
    Store8(frame.Address(40), 1);
    Store8(frame.Address(24), 6);
    // Two places to go to: the main voice, and the effects
    Store32(frame.Address(44), frame.Address(16));
    Store32(frame.Address(16), Load32(kSoundMainVoice));
    Store32(frame.Address(20), frame.Address(24));
    Store32(frame.Address(28), frame.Address(80));
    // The description of a voice: 48,000 samples in a second
    Call(ctx, base, memory_fill, frame.Address(49), 0u, 27u);
    Store8(frame.Address(48), 0);
    Store8(frame.Address(57), 6);
    Store8(frame.Address(49), 1);
    Store8(frame.Address(58), 2);
    Store32(frame.Address(60), frame.Address(32));
    Store32(frame.Address(52), 48000);
    Store32(frame.Address(64), frame.Address(40));
    // Make one voice after the other from it
    uint32_t voiceAt = kSoundEffectVoices;
    uint32_t lastResult = 0;
    do
    {
        const uint32_t made = Call(ctx, base, XAudioCreateSubmixVoice, frame.Address(48), voiceAt);
        voiceAt = voiceAt + 4;
        lastResult = made;
    } while (int32_t(voiceAt) < int32_t(kSoundEffectVoices + 2 * 4));
    // Both can be used now
    Store8(kFirstVoiceIsReady, 1);
    Store8(kSecondVoiceIsReady, 1);
    return lastResult;
})

// Stops a voice (one of the sounds that the hardware plays at once), waits until it is silent, and makes it free for the next sound.
//   In:  r4 index: which voice
//   Out: r3 = its entry
// (name unconfirmed)
H3_REPLACE_INT(82288BB8, sound_voice_stop_and_free, {
    const uint32_t index = ctx.r4.u32;
    constexpr uint32_t kSoundPlacesSound = 0x829DFD90;                    // in the list, too: the sound itself
    constexpr uint32_t kDoesWhat = 0xF000, kIsStopping = 1 << 12;         // the voice's number: the highest four bits say what it does, 0 for nothing
    constexpr uint32_t kWaiting = 7 << 3, kWaitingToo = 7 << 6;           // and two numbers with three bits each: how many pieces of the sound wait
    GuestFrame frame(ctx, base, 16);
    const uint32_t voice = kSoundPlaces + index * 32;
    const auto WaitUntilFree = [&] {
        while (!True(Call(ctx, base, sound_channel_try_release, voice, 1u)))
        {
        }
    };
    if ((Load16(voice) & kDoesWhat) != 0)
        WaitUntilFree();
    // Forget what was waiting
    for (const uint32_t bits : { kWaiting, kWaitingToo })
        if ((Load16(voice) & bits) != 0)
            Store16(voice, Load16(voice) & ~bits);
    // Has another thread begun something with it meanwhile?
    if ((Load16(voice) & kDoesWhat) == kIsStopping)
        WaitUntilFree();
    Call(ctx, base, sound_channel_state_reset, voice, Load32(kSoundPlacesSound + index * 32));
    return voice;
})

// Tells how a sound effect stands.
//   In:  r3 the effect
//        r4 out: gets the state
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8228A538, sound_effect_get_state, {
    const uint32_t effect = ctx.r3.u32, out = ctx.r4.u32;
    const uint32_t state = Load32(effect + 16);
    if (state == 0)
    {
        Store8(out, 2);
        // 1 if the state is 1, otherwise 2
        Store16(out + 2, 0);
        return 0;
    }
    Store16(out + 2, 0);
    Store8(out, ((state - 1) != 0 ? 1u : 0u) + 1);
    return 0;
})

// Isn't possible for this effect: gives a fault number.
//   Out: r3 = the fault number
// (name unconfirmed)
H3_REPLACE_INT(8228A588, sound_effect_refuse, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, sub_826BFE20, 0x10001u);
    Call(ctx, base, sub_826BFE20, 0x10003u);
    return 0x80004005;
})

// Tells how much memory a filter for the sound needs.
//   In:  r4 out: gets the number
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8228A5C8, sound_filter_get_size, {
    const uint32_t out = ctx.r4.u32;
    Store32(out, 20);
    return 0;
})

// Makes a filter for the sound, of the first kind.
//   In:  r3 settings: its settings
//        r4 allocator: where the memory comes from
//        r5 out: gets the filter
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8228A5D8, sound_filter_make_low, {
    constexpr uint32_t kFilterFunctions = 0x82040D7C;
    const uint32_t settings = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Function 20 gives memory: 20 bytes, {functions, how many channels, .., .., which kind}
    const uint32_t filter = CallMethod(ctx, base, allocator, 20, 20u);
    if (filter != 0)
    {
        const uint32_t channels = Load32(settings + 4);
        Store32(filter + 4, channels);
        Store32(filter + 16, 0);
        Store32(filter, kFilterFunctions);
        Store32(filter + 8, 1);
        Store32(filter + 12, channels);
        // Its function 28 takes the settings
        CallMethod(ctx, base, filter, 28, settings, allocator);
        Store32(out, filter);
        return 0;
    }
    CallIndirect(ctx, base, Load32(Load32(0) + 28), 0u, settings, allocator);
    Store32(out, 0);
    return 0;
})

// Makes a filter for the sound, of the second kind.
//   In:  r3 settings: its settings
//        r4 allocator: where the memory comes from
//        r5 out: gets the filter
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8228A670, sound_filter_make_high, {
    constexpr uint32_t kFilterFunctions = 0x82040D7C;
    const uint32_t settings = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Function 20 gives memory: 20 bytes, {functions, how many channels, .., .., which kind}
    const uint32_t filter = CallMethod(ctx, base, allocator, 20, 20u);
    if (filter != 0)
    {
        const uint32_t channels = Load32(settings + 4);
        Store32(filter + 4, channels);
        Store32(filter + 16, 1);
        Store32(filter, kFilterFunctions);
        Store32(filter + 8, 1);
        Store32(filter + 12, channels);
        // Its function 28 takes the settings
        CallMethod(ctx, base, filter, 28, settings, allocator);
        Store32(out, filter);
        return 0;
    }
    CallIndirect(ctx, base, Load32(Load32(0) + 28), 0u, settings, allocator);
    Store32(out, 0);
    return 0;
})

// Gives up a hold on a filter.
//   In:  r3 the filter
//   Out: r3 = how many still hold it
// (name unconfirmed)
H3_REPLACE_INT(8228A708, sound_filter_release, {
    const uint32_t filter = ctx.r3.u32;
    const uint32_t holders = Load32(filter + 8);
    const uint32_t left = holders - 1;
    Store32(filter + 8, left);
    return left;
})

// Sets the number for the sound's filter, if it has changed.
//   In:  f1 fraction1: handed on
//        r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228A720, sound_set_filter_level, {
    constexpr uint32_t kNearlyNothing = 0x8202490C;  // 0.0001
    const double fraction1 = ctx.f1.f64;
    const uint32_t first = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (std::fabs(Single(Real(kSoundFilterLevel) - fraction1)) < Real(kNearlyNothing))
        return first;
    // Hold the sound's thread off while the number changes
    Call(ctx, base, sub_826BFE20, 0x10001u);
    StoreFloat(kSoundFilterLevel, fraction1);
    return Call(ctx, base, sub_826BFE20, 0x10003u);
})

// Tells whether a ball touches the shape of the level or lies outside of all its parts.
//   In:  r4 position: its middle
//        f1 radius: how large the ball is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8228AAF0, level_ball_touches_shape, {
    const uint32_t position = ctx.r4.u32;
    const double radius = ctx.f1.f64;
    constexpr uint32_t kParts = 16, kPartSize = 108;  // a level has up to 16 parts
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7296);
    const uint32_t scenario = Load32(kScenario), loaded = Load32(kActiveParts);
    for (uint32_t part = 0; part < kParts; ++part)
    {
        // Only the parts that are loaded
        if ((loaded & ShiftBit(part)) == 0)
            continue;
        // Outside of the part there is solid ground
        if (Call(ctx, base, bsp3d_find_leaf, Call(ctx, base, structure_bsp_get_resources, part), 0u, position) == kNone)
            return 1;
        // Its triangles; every thread has its own list of them. Things of glass that are broken don't count
        const uint32_t structure = TagData(Load32(Load32(scenario + 24) + part * kPartSize + 12));
        const uint32_t shape = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + part) * 4), material = Load32(structure + 228);
        const uint32_t filter = Call(ctx, base, breakable_surface_set_get, part, kNone);
        ctx.f1.f64 = radius;
        if (True(Call(ctx, base, collision_tree_test, shape, 6u, material, filter, position, 0u, frame.Address(0))))
            return 1;
    }
    return 0;
})

// Lets the voice of the game say something to a player: at once, or after what it says now. Each voice waits for its turn.
//   In:  r3 the sound
//        r4 delay: how long to wait
//        r5 event: what has happened
//        r6 mustWait: 1 to wait for the turn
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228DA88, loudspeaker_say, {
    const uint32_t sound = ctx.r3.u32, delay = ctx.r4.u32, event = ctx.r5.u32, mustWait = ctx.r6.u32;
    constexpr uint32_t kRemembered = 4;                              // how many sounds are remembered for each event
    constexpr uint32_t kAlwaysSaid = 20, kAlwaysSaidToo = 21;  // two messages about the match in general (event 0)
    constexpr uint32_t kEntrySize = 16, kMost = 5;                 // of the queue
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The last sounds of this event {.., +4 the sounds}: was it said just now? If not, remember it in the first free place
    const uint32_t recent = Call(ctx, base, loudspeaker_find_recent, event);
    bool mustSay = false;
    for (uint32_t i = 0; i < kRemembered; ++i)
    {
        const uint32_t place = recent + 4 + i * 4, old = Load32(place);
        if (old == sound)
            break;
        if (old != kNone)
            continue;
        Store32(place, sound);
        mustSay = true;
        break;
    }
    if (const uint32_t message = Load32(event + 4); Load32(event) == 0 && (message == kAlwaysSaid || message == kAlwaysSaidToo))
        mustSay = true;
    if (!mustSay || sound == kNone)
        return recent;

    if (!True(mustWait))
    {
        // It may be said at once
        ctx.f1.f64 = Real(kOne);
        return Call(ctx, base, sound_play_without_place, sound);
    }
    // It has to wait: at the end of the queue, if there is room for it
    uint32_t left = recent;
    if (int32_t(Load32(kLoudspeakerCount)) >= int32_t(kMost))
        left = Call(ctx, base, timed_events_update);
    const uint32_t count = Load32(kLoudspeakerCount);
    if (count >= kMost)
        return left;
    Store32(kLoudspeakerQueue + count * kEntrySize, sound);
    Store16(kLoudspeakerDelay + count * kEntrySize, delay);
    Store32(kLoudspeakerNotedAt + count * kEntrySize, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store32(kLoudspeakerCount, count + 1);
    return left;
})

// Prepares the voice of the game for a new level: it waits a bit before it says the first thing.
//   Out: r3 = where its state is
// (name unconfirmed)
H3_REPLACE_INT(8228DE08, loudspeaker_initialize_for_new_map, {
    constexpr uint32_t kTwoSeconds = 0x820242D8, kLinesSaidAt = 0x827F19BC;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kLoudspeakerQueue, 0u, 180u);
    const double seconds = Real(kTwoSeconds);
    Store32(kLoudspeakerCount, 1);
    Store32(kLoudspeakerQueue, kNone);
    Store8(kLoudspeakerWasSaid, 0);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    Store16(kLoudspeakerDelay, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
    Store32(kLoudspeakerNotedAt, Load32(TlsSlot(ctx, kGameTime) + 12));
    // The four kinds of lines were said long ago (1000 ticks before the beginning), so none has to wait
    uint32_t timeAt = kLinesSaidAt;
    do
    {
        Store32(timeAt, 0xFFFFFC18);
        timeAt = timeAt + 24;
    } while (int32_t(timeAt) < int32_t(kLinesSaidAt + 4 * 24));
    return kLoudspeakerQueue;
})

// Notes that the voice of the game has ended.
//   In:  r4 sound: which sound it was
// (name unconfirmed)
H3_REPLACE_INT(8228DED0, loudspeaker_sound_has_ended, {
    constexpr uint32_t kSpokenSound = 0x827F195C;
    const uint32_t sound = ctx.r4.u32;
    if (Load32(kSoundsAreStopped) != 0)
        return ctx.r3.u32;
    if (Load32(kSpokenSound) != sound)
        return ctx.r3.u32;
    Store8(kLoudspeakerWasSaid, 0);
    return ctx.r3.u32;
})

// Lets a device begin a movement, if its model has it.
//   In:  r3 the object
//        r4 second: handed on
//        r5 name: the name of the movement
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8228E6F8, device_start_animation, {
    const uint32_t object = ctx.r3.u32, second = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t graph = Load32(object + 124);
    if (graph == kNone)
        return 0;
    Call(ctx, base, animation_graph_find_keyed_entry, frame.Address(0), TagData(graph), name);
    if (Short(frame.Address(2)) < 0)
        return 0;
    // {the graph, +4 the name, +8 which animation, .., +12 how, +14 ..}
    Call(ctx, base, record44_reset, frame.Address(16));
    const uint32_t graphNow = Load32(object + 124);
    Store32(frame.Address(20), name);
    Store32(frame.Address(16), graphNow);
    Store32(frame.Address(24), Load32(frame.Address(0)));
    Store8(frame.Address(30), 1);
    Store16(frame.Address(28), 64);
    // There can be several with this name: choose one
    Call(ctx, base, animation_record_pick_next_all, object, frame.Address(16));
    return Call(ctx, base, weapon_animation_start, object, second, frame.Address(16));
})

// Prepares the movement that fits the feet of a figure to the ground.
//   In:  r3 unit: the figure
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82290098, biped_reset_ground_animation, {
    constexpr uint32_t kPartOffsets = 0x8279D48C, kPartSizes = 0x8279D490;
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Which of the three kinds of bodies is it, and where does it keep its animations?
    const uint32_t kind = Load32(unit + 116);
    if (kind > 2)
        return unit;
    const uint32_t offset = kind * 300;
    if ((offset + kMixingBoards) == 0)
        return unit;
    if (int32_t(Load32(kPartSizes + offset)) <= 0)
        return unit;
    const uint32_t partOffset = Load32(kPartOffsets + offset);
    const uint32_t part = partOffset + unit;
    const uint32_t partNow = part + 176;
    if (partNow == 0)
        return unit;
    // Look for the animation in its graph; 976 and 977 are numbers of names
    const uint32_t graph = Load32(unit + 124);
    Store32(frame.Address(20), 976);
    Store32(frame.Address(16), graph);
    Call(ctx, base, animation_graph_find_keyed_entry, frame.Address(0), TagData(graph), 977u);
    Store32(frame.Address(24), Load32(frame.Address(0)));
    Store16(frame.Address(28), 0);
    Store8(frame.Address(30), 0);
    // Forget what it played before
    Call(ctx, base, blank_record_84_begin, partNow);
    if (graph == kNone)
        return partNow;
    if (Short(frame.Address(2)) < 0)
        return partNow;
    const uint32_t graph_ = TagData(Load32(unit + 124));
    // The two animations for standing on uneven ground
    Call(ctx, base, animation_graph_find_keyed_entry, frame.Address(4), graph_, 1186u);
    Call(ctx, base, animation_graph_find_keyed_entry, frame.Address(0), graph_, 976u);
    // A channel that plays nothing yet
    Store32(part + 176, kNone);
    Store32(part + 180, kNone);
    Store16(part + 184, kNone);
    Store16(part + 186, kNone);
    Store16(part + 188, 0);
    Store8(part + 190, 0);
    SetToZero(part + 204, 36);
    Store32(part + 240, kNone);
    Store32(part + 244, kNone);
    const double zero = Real(kZero);
    StoreFloat(part + 248, zero);
    Store16(part + 260, 0);
    Store16(part + 262, 0);
    const double one = Real(kOne);
    Store16(part + 264, 0);
    Store8(part + 267, 0);
    Store8(part + 266, 0);
    Store16(part + 196, kNone);
    Store16(part + 198, kNone);
    Store16(part + 200, kNone);
    Store16(part + 202, kNone);
    StoreFloat(part + 252, zero);
    StoreFloat(part + 256, one);
    // Begin, and note both animations
    const uint32_t isBegun = Call(ctx, base, animation_channel_set_animation, partNow, frame.Address(16));
    if (!True(isBegun))
        return isBegun;
    const uint32_t second = Load32(frame.Address(4));
    Store32(part + 196, Load32(frame.Address(0)));
    Store32(part + 200, second);
    return isBegun;
})
