// Functions that start and end the menus and the four users, change the kind of lobby, describe a player's looks, and put letters on the
// screen.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82190190, vertices_scale);
H3_GAME_FUNCTION(82192020, menu_corners_draw);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219F340, game_options_clear);
H3_GAME_FUNCTION(8219F8A0, shared_state_set_next_game);
H3_GAME_FUNCTION(821AC700, atomic_set_bit);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82282A38, content_catalogue_check_all);
H3_GAME_FUNCTION(82283800, content_catalogue_clear);
H3_GAME_FUNCTION(822838B8, saved_file_list_close);
H3_GAME_FUNCTION(82285CD8, memory_pool_dispose);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(823A2D58, session_open);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B0B80, session_set_player_limit);
H3_GAME_FUNCTION(823B0E20, other_session_get_membership);
H3_GAME_FUNCTION(823B0ED8, session_is_led_by_this_console);
H3_GAME_FUNCTION(823B10E0, lobby_choose_difficulty_value);
H3_GAME_FUNCTION(823B2060, session_get_privacy);
H3_GAME_FUNCTION(823B2C80, own_report_get);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823B5930, number_choice_set_or_ask);
H3_GAME_FUNCTION(823C00D0, user_is_friend);
H3_GAME_FUNCTION(823CD980, session_set_who_may_join);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(82402888, online_map_list_has);
H3_GAME_FUNCTION(8246AC20, letters_place_and_draw);
H3_GAME_FUNCTION(8246DC78, lobby_set_name);
H3_GAME_FUNCTION(8246EDF0, console_messages_choose_place);
H3_GAME_FUNCTION(8246F290, text_lists_load);
H3_GAME_FUNCTION(8246F610, users_initialize);
H3_GAME_FUNCTION(8246F830, users_dispose);
H3_GAME_FUNCTION(8246FDE8, user_get_name);
H3_GAME_FUNCTION(82470E68, user_forget_state);
H3_GAME_FUNCTION(82470F68, campaign_progress_update);
H3_GAME_FUNCTION(8247D3C0, profile_get_looks);
H3_GAME_FUNCTION(82482250, menus_remove);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(82494650, player_messages_connect);
H3_GAME_FUNCTION(824A2D18, lobby_get_choices);
H3_GAME_FUNCTION(824A4F20, profile_work_initialize);
H3_GAME_FUNCTION(824A5018, profile_work_dispose);
H3_GAME_FUNCTION(824A6330, dynamic_pictures_delete_all);
H3_GAME_FUNCTION(824E36E0, user_name_fill_ins_add);
H3_GAME_FUNCTION(824E38D8, user_name_fill_ins_forget);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A0408, XNotifyCreateListener);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__XCustomRegisterDynamicActions);  // the console's own
PPC_EXTERN_FUNC(__imp__XCustomUnregisterDynamicActions);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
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
    constexpr uint32_t kHalfPixel = 0x82000AA8;  // -0.0: moves the letters by half a pixel
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kNeededVersion = 0x8279E200;  // the version that another game must have at least
    constexpr uint32_t kChangeCounts = 0x82F28598;  // how often each user asked for a change, 392 bytes each
    // the picture with the letters: {is there, width, height, letters in a line, first letter, last letter, size, .., +28, +32 the size
    // of the whole picture}
    constexpr uint32_t kStatusPlugin = 0x83142B30;  // the console's list of further status lines
    constexpr uint32_t kLevelMenuMemory = 0x8315FB74;  // the menus' memory for the main menu
    constexpr uint32_t kLevelMenuMemorySize = 0x8315FB78;  // how large it is
    constexpr uint32_t kScaleIsKnown = 0x8319A507;  // 1 = the next numbers are worked out already
    constexpr uint32_t kPartPerPointX = 0x8319B028;  // 1 divided by the width of the screen
    constexpr uint32_t kPartPerPointY = 0x8319B02C;  // 1 divided by the height of the screen
}

// Draws up to 256 letters on the screen: each one becomes a rectangle with a part of the picture that has all letters.
//   In:  r3 drawer: the settings of the text
//        r4 x, r5 y: where: to the right and down
//        r8 the color
//        r9 the text
//        r10 length: how many letters
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246A7F0, letters_draw, {
    const uint32_t drawer = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, color = ctx.r8.u32, text = ctx.r9.u32, length = ctx.r10.u32;
    constexpr uint32_t kMostLetters = 256, kMostInLine = 1024, kCorners = 4, kCornerBytes = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(ctx.r1.u32 + 20, drawer);  // (in the part of the caller's stack where a function can keep its arguments)
    GuestFrame frame(ctx, base, 61760);
    // The picture with the letters {(byte) 1 = loaded, .., +4 a letter's width, +8 its height, +12 letters in a line, +16 the first letter, +20 the
    // last one, +24 how much larger they are on the screen, +28 the picture's width, +32 its height}
    const uint32_t picture = Load32(kTextPicture);
    if (Load8(picture) == 0 || Load32(kGraphicsDevice) == 0)
        return drawer;
    const uint32_t letterWidth = Load32(picture + 4), letterHeight = Load32(picture + 8), wholeWidth = Load32(picture + 28),
        wholeHeight = Load32(picture + 32);
    const double scale = Real(picture + 24), one = Real(kOne);
    // The original keeps whole numbers of 64 bits on its stack each time that it needs them as real numbers; they stay there
    const auto Keep = [&](uint32_t at, uint32_t number) { Store64(frame.Address(at), uint64_t(int64_t(int32_t(number)))); };
    const auto Whole = [&](uint32_t at, double number) {
        Store32(frame.Address(at), ToWhole(number));
        return Load32(frame.Address(at));
    };
    Keep(8, letterWidth);
    Keep(16, letterHeight);
    Keep(24, wholeWidth);
    Keep(0, wholeHeight);
    // How large a letter is on the screen
    const uint32_t drawnWidth = Whole(0, Single(ToReal(letterWidth) * scale)), drawnHeight = Whole(0, Single(ToReal(letterHeight) * scale));
    Keep(8, drawnWidth);
    Keep(8, drawnHeight);
    const uint32_t count = std::min(length, kMostLetters);
    if (count == 0)
        return frame.Address(0);
    const uint32_t firstLetter = Load32(picture + 16), lastLetter = Load32(picture + 20), lettersInLine = Load32(picture + 12);
    Keep(32, y);
    Keep(8, x);
    const uint32_t shadowMove = Whole(0, scale);
    Keep(16, letterWidth);
    Keep(24, letterHeight);
    const bool hasShadow = Load8(kTextHasShadow) != 0;

    // Each letter has four corners {x, y, and where in the picture as a part of 1, +16 color}
    const uint32_t corners = frame.Address(112);
    uint32_t cornerCount = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t column = i % kMostInLine, line = i / kMostInLine, corner = corners + cornerCount * kCornerBytes;
        // A letter that isn't in the picture is drawn as a space. In which line and column of the picture is it?
        const uint32_t letter = Load8(text + i);
        const bool isThere = int8_t(letter) >= int32_t(firstLetter) && int8_t(letter) <= int32_t(lastLetter);
        const uint32_t which = Signed8(isThere ? letter : ' ') - firstLetter;
        const uint32_t pictureLine = Divide(which, lettersInLine), pictureColumn = which - pictureLine * lettersInLine;
        Keep(32, column);
        Keep(80, line);
        Keep(40, pictureLine);
        Keep(64, pictureColumn);
        // The rectangle on the screen
        const double width = ToReal(drawnWidth), height = ToReal(drawnHeight);
        const uint32_t left = Whole(0, Single(ToReal(column) * width + ToReal(x))), top = Whole(24, Single(ToReal(line) * height + ToReal(y)));
        Keep(96, left);
        Keep(48, top);
        const uint32_t right = Whole(8, Single(ToReal(left) + width)), bottom = Whole(16, Single(ToReal(top) + height));
        Keep(56, bottom);
        Keep(72, right);
        // The part of the picture
        const double partX = Single(ToReal(letterWidth) * Single(one / ToReal(wholeWidth)));
        const double partY = Single(ToReal(letterHeight) * Single(one / ToReal(wholeHeight)));
        const double fromLeft = Single(ToReal(pictureColumn) * partX), fromRight = Single(fromLeft + partX);
        const double fromTop = Single(ToReal(pictureLine) * partY), fromBottom = Single(fromTop + partY);
        const auto PutCorner = [&](uint32_t which, uint32_t cornerX, uint32_t cornerY, double pictureX, double pictureY) {
            const uint32_t to = corner + which * kCornerBytes;
            StoreFloat(to, ToReal(cornerX));
            StoreFloat(to + 4, ToReal(cornerY));
            StoreFloat(to + 8, pictureX);
            StoreFloat(to + 12, pictureY);
            Store32(to + 16, color);
        };
        PutCorner(0, left, top, fromLeft, fromTop);
        PutCorner(1, left, bottom, fromLeft, fromBottom);
        PutCorner(2, right, bottom, fromRight, fromBottom);
        PutCorner(3, right, top, fromRight, fromTop);
        cornerCount += kCorners;
        if (!hasShadow)
            continue;
        // The letter moves four corners on, and the first four become its shadow, so that the letter lies over it. The shadow is a little
        // lower and to the right, and nearly black, but as transparent as the letter
        Call(ctx, base, memory_copy, corner + kCorners * kCornerBytes, corner, kCorners * kCornerBytes);
        Keep(88, shadowMove);
        for (uint32_t which = 0; which < kCorners; ++which)
        {
            const uint32_t to = corner + which * kCornerBytes;
            StoreFloat(to, Single(ToReal(shadowMove) + Real(to)));
            StoreFloat(to + 4, Single(Real(to + 4) + ToReal(shadowMove)));
            Store32(to + 16, (color & 0xFF000000) | 0x010101);
        }
        cornerCount += kCorners;
    }
    // Draw all of them at once
    return Call(ctx, base, letters_place_and_draw, corners, cornerCount);
})

// Changes the corners of letters from pixels to the range of the screen, and draws them.
//   In:  r3 the corners, 20 bytes each
//        r4 count: how many
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246AC20, letters_place_and_draw, {
    const uint32_t corners = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kScaleOfLetters = 0x8319B020, kCornerSize = 20;
    const double one = Real(kOne);
    // Only the first time: find out how large the screen is
    if (Load8(kScaleIsKnown) == 0)
    {
        // The picture that is drawn now knows its place on the screen {top, left, bottom, right}, 16 bits each
        const uint32_t view = Load32(kViewNow), place = frame.Address(0);
        uint32_t top = 0, left = 0, bottom = 0, right = 0;
        if (view == 0)
        {
            bottom = Load32(vars::kScreenHeight);
            right = Load32(vars::kScreenWidth);
        }
        else
        {
            Store64(place, Load64(view + 52));
            top = Load16(place);
            left = Load16(place + 2);
            bottom = Load16(place + 4);
            right = Load16(place + 6);
        }
        Call(ctx, base, screen_update_aspect_scale);
        const int32_t width = int16_t(right) - int16_t(left), height = int16_t(bottom) - int16_t(top);
        Store64(frame.Address(0), uint64_t(int64_t(width)));
        Store64(frame.Address(8), uint64_t(int64_t(height)));
        Store64(kScaleOfLetters, Load64(kPictureScale));
        Store8(kScaleIsKnown, 1);
        StoreFloat(kPartPerPointX, Single(one / ToReal(uint32_t(width))));
        StoreFloat(kPartPerPointY, Single(one / ToReal(uint32_t(height))));
    }
    const double partX = Real(kPartPerPointX), partY = Real(kPartPerPointY);  // of the whole width or height, for each pixel
    Call(ctx, base, vertices_scale, corners, count, kScaleOfLetters);
    const double two = Real(kTwo), smallMove = Real(kHalfPixel), noMove = Real(kZero), half = Real(kHalf);
    const double moveX = Real(kPictureMoveX), zoomX = Real(kPictureZoomX), moveY = Real(kPictureMoveY), zoomY = Real(kPictureZoomY);
    for (int32_t i = int32_t(count) - 1; i >= 0; --i)
    {
        // From 0 to the width in pixels becomes -1 to 1; down is the negative direction
        const uint32_t corner = corners + uint32_t(i) * kCornerSize;
        const double x = Single(Single(Real(corner) * zoomX + moveX) - half), y = Single(Single(zoomY * Real(corner + 4) + moveY) - half);
        StoreFloat(corner, Single(Single(x * Single(partX * two) - one) + Single(partX * smallMove)));
        StoreFloat(corner + 4, Single(Single(partY * noMove) - Single(y * Single(partY * two) - one)));
    }
    // Four corners make one letter
    return Call(ctx, base, menu_corners_draw, corners, uint32_t(int32_t(count) / 4));
})

// Leaves all game sessions and opens a new one, which gets the name of the first user who has one.
//   In:  r3 kind: which kind
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8246B1E0, lobby_open_new, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, network_leave_all_sessions);
    // Then a new session of this kind
    const uint32_t isOpen = Call(ctx, base, session_open, kind);
    if (!True(isOpen))
        return isOpen;
    uint32_t user = 0;
    // The name of the lobby is that of its leader.
    do
    {
        // The first of the four users with a name gives the lobby its name.
        const uint32_t name = Call(ctx, base, user_get_name, user);
        if (name != 0)
        {
            const uint32_t length = Call(ctx, base, ustrlen, name);
            if (length != 0)
            {
                Call(ctx, base, lobby_set_name, name, name);
                return isOpen;
            }
        }
        user = NextUser(user);
    } while (user != kNone);
    return isOpen;
})

// Tells whether a game that was found can be joined: the version must fit, there must be room, and the leader must allow it.
//   In:  r3 game: what is known about the game: {.., +4 kind, +8, +12 versions, +16 state, .., +32 who may join, .., +162 .. +168 open
//          places, .., +316 how many players, .., +392 the players, 280 bytes each}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246B3B8, found_game_can_be_joined, {
    const uint32_t game = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kHalo3 = 5, kIsOpen = 1, kPlayerSize = 280, kUserSize = 72;
    constexpr int32_t kThisVersion = 11855, kMostPlayers = 16;
    enum : uint32_t { kEverybody = 0, kFriends = 1, kInvited = 2, kNobody = 3 };  // who may join
    if (game == 0)
        return 0;
    // Is it a session of this game, neither older than what is needed, nor newer than this game?
    if (Load32(game + 4) != kHalo3 || int32_t(Load32(game + 8)) < int32_t(Load32(kNeededVersion)) || int32_t(Load32(game + 12)) > kThisVersion)
        return 0;
    // Is there room? The places are given in four groups
    const uint32_t places = Load16(game + 162) + SignedShort(game + 164) + SignedShort(game + 166) + SignedShort(game + 168);
    if (Short(game + 316) >= std::min(int32_t(int16_t(places)), kMostPlayers) || Load32(game + 16) != kIsOpen)
        return 0;
    if (Load16(game + 170) == 1 && Load16(game + 172) != 2)
        return 0;
    const uint32_t whoMayJoin = Load32(game + 32);
    if (whoMayJoin != kFriends)
        return whoMayJoin == kInvited || whoMayJoin == kNobody ? 0 : 1;
    // Only friends of a player who is there: is anybody who plays on this console a friend of one of them?
    bool hasFriend = false;
    for (uint32_t i = 0; int32_t(i) < Short(game + 316); ++i)
    {
        // {the account, 8 bytes, .., +9 (byte) 1 if it is known}
        const uint32_t player = game + 392 + i * kPlayerSize;
        const uint64_t account = Load64(player);
        for (uint32_t user = 0; user < 4 && Load8(player + 9) != 0; ++user)
            if (Load8(kSignedInPlayers + user * kUserSize) != 0 && True(Call(ctx, base, user_is_friend, user, h3::native::Whole{ account })))
            {
                hasFriend = true;
                break;
            }
    }
    return hasFriend ? 1 : 0;
})

// Tells whether a player belongs to the game session of this console.
//   In:  r3 the player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246C2F8, session_has_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Asks for the members of the session: a bit for each player
    if (player == kNone)
        return 0;
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(4), frame.Address(16));
    const uint32_t isKnown = Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    if (True(isKnown))
        return 15 < player || (ShiftBit(player) & Load32(frame.Address(16))) == 0 ? 0 : 1;
    return 0;
})

// Tells whether a player belongs to the other game session, that of the found match.
//   In:  r3 the player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8246C3B8, other_session_has_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Asks for the members of the session: a bit for each player
    if (player == kNone)
        return 0;
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), frame.Address(16));
    const uint32_t isKnown = Call(ctx, base, other_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    if (True(isKnown))
        return 15 < player || (ShiftBit(player) & Load32(frame.Address(16))) == 0 ? 0 : 1;
    return 0;
})

// Prepares the menus when the game starts.
//   Out: r3 = nothing of use
H3_REPLACE_INT(8246E778, user_interface_initialize, {
    constexpr uint32_t kScreensName = 0x8204E3A0, kPicturesName = 0x82050800, kShownStart = 0x827BF89C, kStorageMessageUser = 0x827C1AC4;
    constexpr uint32_t kFillInBytes = 2048, kStatusLines = 111, kMostScreens = 32, kScreenBytes = 8, kMostPictures = 32, kPictureBytes = 148;
    constexpr uint32_t kPictureLock = 20, kMostMessages = 32, kMessageBytes = 1060, kPendingJoinBytes = 144, kIsReady = 3;  // (the last one: a bit)
    GuestFrame frame(ctx, base, 48);
    // Texts can have places for the names of the players; these fill them in
    Call(ctx, base, memory_fill, kFillInNames, 0u, kFillInBytes);
    Call(ctx, base, user_name_fill_ins_add);
    // Further lines in the status that friends see come from us
    const uint32_t plugin = Call(ctx, base, XNotifyCreateListener, kStatusLines);
    Store32(kStatusPlugin, plugin);
    Call(ctx, base, __imp__XCustomRegisterDynamicActions, plugin);
    // The table of the open screens {.., +41 (byte) 1 = it can be used, ..}
    const uint32_t screens = Call(ctx, base, data_make, kScreensName, kMostScreens, kScreenBytes, 0u, kMainMemory);
    Store32(kMenus, screens);
    Store8(screens + 41, 1);
    Call(ctx, base, piece_store_reset, screens);
    // The table of the pictures that are loaded while the game runs ("gui bitmap storage"). Other threads use it, too: it needs a lock
    Call(ctx, base, lock_take, kPictureLock);
    const uint32_t pictures = Call(ctx, base, data_make, kPicturesName, kMostPictures, kPictureBytes, 0u, kMainMemory);
    Store32(kDynamicPictures, pictures);
    Store8(pictures + 41, 1);
    Call(ctx, base, piece_store_reset, pictures);
    Call(ctx, base, lock_release, kPictureLock);
    for (uint32_t i = 0; i < kMostMessages; ++i)
        Store8(kPlayerMessages + i * kMessageBytes, 0);
    // These are read by other threads
    const auto Share = [&](uint32_t at, uint32_t value) {
        Barrier();
        Exchange(base, at, value);
    };
    Share(kMenuState, 0);
    Share(kResumingUser, kNone);
    Call(ctx, base, users_initialize);
    Share(kShownCampaign, kNone);
    Share(kShownMap, kNone);
    Share(kShownStart, kNone);
    Share(kMenuStartLock, 0);
    // Nothing is chosen, no message is shown, and nobody waits to join
    Store32(kMainMenuChoice, kNone);
    Store32(kStorageMessageUser, 0);
    Store8(kIsMusicMessageShown, 0);
    Call(ctx, base, memory_fill, kPendingJoin, 0u, kPendingJoinBytes);
    for (uint32_t at : { kNoticeUser, kNoticeSecond, kNoticeThird, kNoticeNumber, kPendingJoinProblem })
        Store32(at, kNone);
    return Call(ctx, base, atomic_set_bit, kMenuState, kIsReady, 1u);
})

// Takes the menus down when the game ends.
//   Out: r3 = nothing of use
H3_REPLACE_INT(8246E980, user_interface_dispose, {
    GuestFrame frame(ctx, base, 16);
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t otherSession = Load32(kMatchSessionNext);
        if (otherSession != 0 && Load32(otherSession + 424440) != 0)
        {
            Store32(otherSession + 426768, 1);
            // The lobby is closed first.
            Call(ctx, base, session_close, otherSession);
        }
    }
    // Begin with everything 0
    Call(ctx, base, memory_fill, kPendingJoin, 0u, 144u);
    Store32(kNoticeUser, kNone);
    Store32(kNoticeSecond, kNone);
    Store32(kNoticeThird, kNone);
    Store32(kNoticeNumber, kNone);
    Store32(kPendingJoinProblem, kNone);
    Call(ctx, base, users_dispose);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 20u);
    const uint32_t questions = Load32(kDynamicPictures);
    if (questions != 0)
    {
        // Give back the tables with the questions and the screens.
        Call(ctx, base, data_dispose, questions);
        Store32(kDynamicPictures, 0);
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, 20u);
    const uint32_t screens = Load32(kMenus);
    if (screens != 0)
    {
        Call(ctx, base, data_dispose, screens);
        Store32(kMenus, 0);
    }
    Call(ctx, base, __imp__XCustomUnregisterDynamicActions);
    const uint32_t plugin = Load32(kStatusPlugin);
    if (plugin != 0 && plugin != kNone)
    {
        Call(ctx, base, CloseHandle, plugin);
        Store32(kStatusPlugin, 0);
    }
    Call(ctx, base, user_name_fill_ins_forget);
    const uint32_t memory = Load32(kMenuMemory);
    if (memory == 0)
        return 0;
    const uint32_t answer = Call(ctx, base, memory_pool_dispose, memory);
    Store32(kMenuMemory, 0);
    return answer;
})

// Prepares the menus for a new map.
//   Out: r3 = nothing of use
H3_REPLACE_INT(8246EAB8, user_interface_initialize_for_new_map, {
    constexpr uint32_t kMenuTimeSeen = 0x827BF88C, kMessageNext = 0x83142A6C, kMessageWhat = 0x83142A70, kMessageSecond = 0x83142A74,
        kMessageLast = 0x83142B1C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Tie the 16 places for messages together to a ring: each one knows the one in front of it and the one behind it
    for (uint32_t index = 0; index < 16; ++index)
    {
        const uint32_t before = index == 15 ? kMenuMessages : index * 12 + kMessageSecond;
        const uint32_t offset = index * 12;
        Store32(kMenuMessages + offset, before);
        const uint32_t after = index == 0 ? kMessageLast : offset + kMenuScript;
        Store32(kMessageNext + offset, after);
        Store32(kMessageWhat + offset, 0);
    }
    // The ring is empty: the first message and the first free place are the same
    Store32(kMenuMessagesFree, kMenuMessages);
    Store32(kMenuMessagesFirst, kMenuMessages);
    Call(ctx, base, player_messages_connect, kPlayerMessages);
    // Only the main menu needs its large memory of 10 MB.
    if (Load32(TlsSlot(ctx, kGame) + 16) == 3)
    {
        Store32(kLevelMenuMemorySize, 0xA00000);
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 0xA00000u);
        Store32(kLevelMenuMemory, memory);
    }
    // The picture isn't dark
    StoreFloat(kMenuFade, Real(kZero));
    Store8(kMenuFadeIsOn, 0);
    Store8(kMenuFadeEnds, 0);
    const uint32_t timeNow = Load32(kMenuTime);
    Barrier();
    Barrier();
    Exchange(base, kMenuTimeSeen, timeNow);
    Barrier();
    Exchange(base, kMenuStartLock, 0u);
    Call(ctx, base, text_lists_load);
    Call(ctx, base, console_messages_choose_place);
    // In a multiplayer game the files of the users belong to the map
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
        Call(ctx, base, online_map_list_has, kLevelUserFiles);
    Store8(kPendingJoinIsOn, 0);
    return Call(ctx, base, content_catalogue_check_all);
})

// Closes all menus of the old map.
H3_REPLACE_INT(8246EC40, user_interface_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kMenuValues[] = { 0x827BF8A0, 0x827BF8A4, 0x827BF8AC, 0x827BF8A8 }, kMenuNumber = 0x827BF8B0;
    constexpr uint32_t kWindows = 5, kWindowSize = 40, kTextListSize = 272, kMessage = 8, kEndTexts = 8;
    // Take each waiting message out of the ring, put its entry back to the free ones, and give the message back
    // {the next entry, +4 the one before, +8 the message, or 0 in the entry where the ring begins}
    for (uint32_t entry = Load32(kMenuMessagesFirst); Load32(entry + kMessage) != 0; entry = Load32(kMenuMessagesFirst))
    {
        const uint32_t message = Load32(entry + kMessage), before = Load32(entry + 4);
        Store32(kMenuMessagesFirst, Load32(entry));
        Store32(Load32(entry) + 4, before);
        Store32(before, Load32(entry));
        Store32(entry + kMessage, 0);
        const uint32_t nextFree = Load32(Load32(kMenuMessagesFree));
        Store32(nextFree + 4, entry);
        Store32(Load32(kMenuMessagesFree), entry);
        const uint32_t freeRing = Load32(kMenuMessagesFree);
        Store32(entry, nextFree);
        Store32(entry + 4, freeRing);
        CallMethod(ctx, base, message, 0, 0u);
        Call(ctx, base, menu_memory_free, message);
    }
    // Take the menus' lock if this thread doesn't have it yet
    const uint32_t hasTaken = frame.Address(0);
    Store8(hasTaken, 0);
    if (TlsSlot(ctx, tls::kFontCache) == 0)
    {
        Call(ctx, base, lock_take, 37u);
        Store8(hasTaken, 1);
        Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
    }
    Call(ctx, base, dynamic_pictures_delete_all, kDynamicPictures);
    // Remove all pages, window by window
    for (uint32_t window = 0; window < kWindows; ++window)
        for (;;)
        {
            const uint32_t count = Load32(kMenuScreenCounts + window * 4);
            Barrier();
            if (int32_t(count) <= 0)
                break;
            Call(ctx, base, menus_remove, kMenus, Load32(kMenuScreens + window * kWindowSize));
        }
    Store32(kMenuScript, kNone);
    Call(ctx, base, font_lock_release, hasTaken);
    for (uint32_t value : kMenuValues)
        Store32(value, 0);
    Store32(kMenuNumber, kNone);
    // Each list of texts is told that it ends
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kTextListCount)); ++i)
        CallMethod(ctx, base, kTextLists + i * kTextListSize, kEndTexts);
    Store32(kTextListCount, 0);
    return ctx.r3.u32;
})

// Loads the lists of texts that the settings of the menus name.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246F290, text_lists_load, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kListFunctions = 0x82050578, kEndedListFunctions = 0x82050428;
    constexpr uint32_t kLists = 164, kLineSize = 16, kTextListSize = 272;
    // A list of texts {functions, +4 how far it is loaded, +8 its name, 256 letters, +264 a state, +268 its tag}
    constexpr uint32_t kNumber = 4, kName = 8, kState = 264, kTag = 268, kTakeCount = 4;
    const uint32_t settings = Call(ctx, base, user_interface_shared_globals_get);
    Store32(kTextListCount, 0);
    if (settings == 0)
        return 0;
    const uint32_t local = frame.Address(0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(settings + kLists)); ++i)
    {
        const uint32_t tag = Load32(Load32(settings + kLists + 4) + i * kLineSize + 12);
        if (tag == kNone)
            continue;
        // The original puts it together on the stack, and copies it
        Store32(local + kNumber, 0);
        Store32(local + kState, 0);
        Store32(local, kListFunctions);
        Store32(local + kTag, tag);
        const uint32_t definition = TagData(tag), list = kTextLists + Load32(kTextListCount) * kTextListSize;
        Store32(list + kNumber, 0);
        Copy(list + kName, local + kName, 256);
        Store32(list + kTag, tag);
        Store32(list + kState, 0);
        // Then the list itself is told how many texts there are
        const uint32_t textCount = Load32(definition);
        Store32(local, kEndedListFunctions);
        CallMethod(ctx, base, list, kTakeCount, textCount);
        Store32(kTextListCount, Load32(kTextListCount) + 1);
    }
    return ctx.r3.u32;
})

// Prepares the four users: their settings, their lists of saved files and their profiles.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246F610, users_initialize, {
    constexpr uint32_t kChosenMapNow = 0x828973C4, kChosenMapName = 0x828973C8, kUsersValue = 0x82897584, kUserNumbers = 0x831401FC,
        kUserProfiles = 0x83140BB0;
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kUserSettings, 0u, 184u);
    uint32_t user = 0;
    // All four users.
    do
    {
        Call(ctx, base, user_forget_state, user);
        user = NextUser(user);
    } while (user != kNone);
    Store8(kUsersValue, 0);
    // The lists of saved files belong to another thread as well.
    Call(ctx, base, __imp__RtlEnterCriticalSection, kCatalogueLock);
    Exchange(base, kCatalogueLockOwner, TlsSlot(ctx, tls::kThreadIndex));
    Add(base, kCatalogueLockDepth, 1);
    uint32_t listUser = 0;
    // One list of files for each user.
    do
    {
        Call(ctx, base, content_catalogue_clear, listUser * 672 + kStoredFiles, listUser);
        Store32(kSignInWorkUser + listUser * 40, listUser);
        listUser = NextUser(listUser);
    } while (listUser != kNone);
    Store8(kStoredFilesAreReady, 1);
    Add(base, kCatalogueLockDepth, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kCatalogueLock);
    uint32_t entryUser = 0;
    do
    {
        const uint32_t userOffset = entryUser * 2512;
        const uint32_t userEntry = userOffset + kConsoleUsers;
        // The number of the user, worked out from the address of the entry.
        const uint32_t distance = userEntry - kConsoleUsers;
        const uint32_t userNumber = uint32_t(int32_t(distance) / 2512);
        const uint32_t profileOffset = userNumber * 4176;
        const uint32_t profile = profileOffset + kUserRecords;
        // Each user knows its profile, and each profile its user
        Store32(kUserProfiles + userOffset, profile);
        Store32(kUserNumbers + userOffset, entryUser);
        Store32(kUserRecords + profileOffset, userNumber);
        // No controller belongs to a user yet (4 = none)
        Store32(kControllerUsers + (entryUser << 2), 4);
        entryUser = NextUser(entryUser);
    } while (entryUser != kNone);
    Store8(kUsersAreReady, 1);
    // No map is chosen
    Call(ctx, base, profile_work_initialize);
    Store32(kChosenMapRemembered, kNone);
    Store32(kChosenMapNow, kNone);
    Call(ctx, base, memory_fill, kChosenMapName, 0u, 260u);
    return kChosenMapName;
})

// Gives back what belongs to the four users: the lists of their stored files.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246F830, users_dispose, {
    constexpr uint32_t kUserBytes = 672, kFilesLock = 21;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, profile_work_dispose);
    // From here on, no other thread may change the lists
    Call(ctx, base, lock_take, kFilesLock);
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
        Call(ctx, base, saved_file_list_close, kStoredFiles + user * kUserBytes);
    Store8(kStoredFilesAreReady, 0);
    Add(base, kCatalogueLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kCatalogueLock);
})

// Notes that a user wants to change the team; the leader of the game session decides.
//   In:  r3 user: which user
//        r4 the team
// (name unconfirmed)
H3_REPLACE_INT(8246F8F8, user_ask_for_team, {
    constexpr uint32_t kTeamAskedInSession = 0x82F285E0;
    const uint32_t user = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = SignedShort(kUserPlayer + user * 2512);
    if (player != kNone)
    {
        uint32_t session = 0;
        uint32_t isThere = 0;
        // Is there a session?
        if (Load8(kLifeCycle) == 0)
            session = Load32(frame.Address(0));
        else
        {
            const uint32_t partySession = Load32(kPartySession);
            if (Load32(partySession + 424440) == 0)
                session = Load32(frame.Address(0));
            else
            {
                session = partySession;
                isThere = 1;
            }
        }
        if (True(isThere))
        {
            const uint32_t sessionState = Load32(session + 424440);
            // Only while the session is running: tell the leader which team it shall be.
            if (!(sessionState < 4 || sessionState >= 10))
            {
                const uint32_t offset = player * 392;
                const uint32_t changeCount = Load32(kChangeCounts + offset);
                const uint32_t sessionNumber = Load32(session + 16);
                // It is only noted here, with the number of the session; the leader gets it with the next message
                Store32(kOwnUserTeam + offset, team);
                Store32(kTeamAskedInSession + offset, sessionNumber);
                Store32(kChangeCounts + offset, changeCount + 1);
                return ctx.r3.u32;
            }
        }
    }
    return ctx.r3.u32;
})

// Describes a user for the other consoles: name, armor, colors, rank, and what the user may do.
//   In:  r3 user: which user
//        r4 nameAt: 0, or where to put the user's name
//        r5 descriptionAt: 0, or where to put the description, 272 bytes: {short name, 16 letters, +32 looks: armor and colors, 30 bytes, +74 .. +78
//          and +82 (bytes) marks, vote, rank and more, +83 (byte) how far the user is in the campaign, +88 country, +92 language, +96 and +100
//          what the user may do, +104 the risk of leaving, or -1, +108 (byte) 1 if the user may play}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246F9B8, user_describe, {
    const uint32_t user = ctx.r3.u32, nameAt = ctx.r4.u32, descriptionAt = ctx.r5.u32;
    constexpr uint32_t kUserFilesOwnRights = 0x83095A98;
    constexpr uint32_t kDescriptionSize = 272, kLooksSize = 30, kNameLetters = 16;
    GuestFrame frame(ctx, base, 96);
    const uint32_t userOffset = user * 2512, controller = SignedShort(kUserPlayer + userOffset);
    if (nameAt != 0)
        Call(ctx, base, controller_get_account_number, kConsoleUsers + userOffset, nameAt);
    if (descriptionAt == 0)
        return ctx.r3.u32;
    const uint32_t looks = descriptionAt + 32;
    const auto Clear = [&] {
        Call(ctx, base, memory_fill, descriptionAt, 0u, kDescriptionSize);
        Call(ctx, base, memory_fill, looks, 0u, kLooksSize);
        Store32(descriptionAt + 232, 0);
        Store8(descriptionAt + 75, 0);
        Store32(descriptionAt + 104, kNone);
    };
    // Ranks and points come from the internet, if they are there. (A user who isn't on the internet has none)
    Store32(frame.Address(0), 0);
    Clear();
    if (controller > 3 || !True(Call(ctx, base, own_report_get, controller, frame.Address(4), descriptionAt, frame.Address(0))))
        Clear();
    // The short name
    SetToZero(descriptionAt, kNameLetters * 2);
    for (uint32_t i = 0; i < kNameLetters; ++i)
    {
        const uint32_t letter = Load16(kUserName + userOffset + i * 2);
        Store16(descriptionAt + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(descriptionAt + (kNameLetters - 1) * 2, 0);
    // Armor and colors, language and country, and how far the user is in the campaign
    const uint32_t profile = kUserSettingsKept + userOffset;
    Call(ctx, base, profile_get_looks, profile, looks);
    Store32(descriptionAt + 92, Load32(kUserPlayerKind + userOffset));
    Store32(descriptionAt + 88, Load32(kUserCountry + userOffset));
    const uint32_t settingsOffset = user * 28;
    Store8(descriptionAt + 82, Load8(kUserMark + settingsOffset));
    Store8(descriptionAt + 83, Call(ctx, base, campaign_progress_update, profile));
    Store8(descriptionAt + 78, Load8(kUserRankSent + settingsOffset));
    Store32(descriptionAt + 84, Load32(kUserSettings + settingsOffset));
    Store8(descriptionAt + 75, kNone);
    Store8(descriptionAt + 74, Load16(kConsoleUsers + userOffset) & 1);
    // The vote, and whether the user wants to stay with the party
    Store8(descriptionAt + 76, Load8(kUserVote + settingsOffset));
    Store8(descriptionAt + 77, Load8(kUserWantsParty + settingsOffset));
    // What the user may do comes from the user's own file and from what holds for all, if that is known {bits: 1 it is known, 2 may play}
    const uint32_t rightsOffset = user * 4056, rightBits = Load8(kUserFilesUsers + rightsOffset);
    const bool isKnown = (rightBits & 1) != 0;
    Store32(descriptionAt + 96, isKnown ? Load32(kUserFilesOwnRights + rightsOffset) | Load32(kUserFilesRights) : 0);
    Store32(descriptionAt + 100, isKnown ? Load32(kUserFilesUserRights + rightsOffset) | Load32(kUserFilesRightsMore) : 0);
    Store32(descriptionAt + 104, isKnown ? Load32(kUserFilesUserRisk + rightsOffset) : 0);
    Store8(descriptionAt + 108, isKnown ? (rightBits >> 1) & 1 : 0);
    return ctx.r3.u32;
})

// Puts together the description of the next game from the present one, and hands it to all parts of the game.
//   In:  r3 first: a number for the description
//        r4 second: another one
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8246FE78, next_game_set_description, {
    const uint32_t number1 = ctx.r3.u32, number2 = ctx.r4.u32;
    GuestFrame frame(ctx, base, 180544);
    // Begin with an empty description {+0 it can be played, +4 and +8 numbers, +12 kind, +32 the rules, ..}
    Call(ctx, base, game_options_clear, frame.Address(32));
    Call(ctx, base, map_variant_construct, frame.Address(58688));
    Call(ctx, base, game_description_clear, frame.Address(117000));
    // Then take over all that holds now
    const uint32_t forReading = Call(ctx, base, game_state_get_for_reading);
    Call(ctx, base, memory_copy, frame.Address(0), forReading, 0x2C120u);
    const uint32_t kind = Load32(frame.Address(12));
    Store32(frame.Address(4), number1);
    Store32(frame.Address(8), number2);
    // Kinds 0 to 3 can be played
    Store8(frame.Address(0), (3 >= kind ? 1u : 0u));
    return Call(ctx, base, shared_state_set_next_game, frame.Address(0));
})

// Opens the lobby in one of four ways, and gives it the name of the first user who has one.
//   In:  r3 choice: which way: 0 the host decides, 1 to 3
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82478E48, lobby_choose_level, {
    const uint32_t choice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kChoiceOfSession = 0x7924;  // in the party's session: the number that all share
    // The first of the four users with a name gives the lobby its name
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
        if (const uint32_t name = Call(ctx, base, user_get_name, user); name != 0 && Call(ctx, base, ustrlen, name) != 0)
        {
            Call(ctx, base, lobby_set_name, name, name);
            break;
        }
    if (choice >= 1 && choice <= 3)
        return Call(ctx, base, lobby_choose_difficulty_value, choice);
    if (choice != 0)
        return 0;
    Call(ctx, base, lobby_choose_difficulty_value, 1u);
    if (!True(Call(ctx, base, network_session_is_host)))
        return 0;
    // The leader sets the number 1 for the whole group
    const uint32_t number = frame.Address(0);
    Store32(number, 1);
    if (!True(Call(ctx, base, session_is_led_by_this_console)) || Load8(kLifeCycle) == 0)
        return 0;
    const uint32_t session = Load32(kPartySession);
    return Load32(session + 424440) != 0 ? Call(ctx, base, number_choice_set_or_ask, session + kChoiceOfSession, number) : 0;
})

// Changes where the lobby is open: only on this console, on the network, or on the internet, and who may join. A new session gets the
// settings of the old one.
//   In:  r3 choice: which kind, from 0 to 4
//   Out: r3 = 1 if it worked; otherwise a sound tells that it didn't
// (name unconfirmed)
H3_REPLACE_INT(82479300, lobby_set_network_kind, {
    const uint32_t choice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64144);
    constexpr uint32_t kStateOfSession = 424440, kNumberOfSession = 426736, kSystemSessionSize = 1592, kMostPlayers = 16;
    constexpr uint32_t kSettingsSize = 0xFA44;  // what is played, where, and by which rules
    // The class of the session (0 only this console, 1 the network, 2 the internet) and who may join, for each choice
    struct Choice { uint32_t sessionClass, whoMayJoin; };
    static constexpr Choice kChoices[] = { { 2, 0 }, { 2, 1 }, { 2, 2 }, { 1, 0 }, { 0, 0 } };
    const Choice wanted = choice < std::size(kChoices) ? kChoices[choice] : Choice{ kNone, 0 };
    const uint32_t settings = frame.Address(0);
    // The session of the group that plays together, or 0
    const auto Party = [&] { return Load8(kLifeCycle) != 0 && Load32(Load32(kPartySession) + kStateOfSession) != 0 ? Load32(kPartySession) : 0; };

    // Another class needs another session. Keep the settings, leave the old one, open the new one, and put the settings back
    const auto MoveToNewSession = [&](uint32_t mode) {
        const uint32_t playerLimit = Call(ctx, base, session_get_player_limit), forReading = Call(ctx, base, game_state_get_for_reading);
        Call(ctx, base, lobby_get_choices, mode, forReading, settings);
        Call(ctx, base, network_leave_all_sessions);
        const uint32_t isOpen = Call(ctx, base, session_open, wanted.sessionClass);
        if (!True(isOpen))
            return isOpen;
        if (playerLimit - 1 < kMostPlayers)
            Call(ctx, base, session_set_player_limit, playerLimit);
        Call(ctx, base, memory_copy, kLobbyMatchSettings, settings, kSettingsSize);
        Store8(kLobbyMatchSettingsUsed, 0);
        return isOpen;
    };
    // Nobody from other consoles any more: they leave, and the players of this console stay together
    const auto CloseToOthers = [&] {
        const uint32_t party = Party();
        if (party != 0 && Load32(party + 24) != 0)
        {
            const uint32_t flagsAt = kSystemSessionFlags + Load32(party + kNumberOfSession) * kSystemSessionSize;
            Store32(party + 24, 0);
            Store32(flagsAt, Load32(flagsAt) | 8);
            Call(ctx, base, session_become_only_host, party, 0u);
        }
        return party != 0 ? 1u : 0u;
    };

    uint32_t isDone = 0;
    // Only the leader can change it, and only while no match is running
    if (True(Call(ctx, base, session_is_active)) && True(Call(ctx, base, network_session_is_host)))
    {
        const uint32_t classNow = Call(ctx, base, network_session_get_class);
        uint32_t whoMayJoinNow = Call(ctx, base, session_get_privacy);
        isDone = 1;
        if (wanted.sessionClass != classNow)
        {
            // What do the players do in the lobby now?
            const uint32_t mode = Call(ctx, base, network_session_get_mode);
            Store32(settings, mode);
            if (mode == kNone)
                Call(ctx, base, network_leave_all_sessions);
            else
            {
                // States 2 and 3: others are there, too
                const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycleState) : 0;
                isDone = wanted.sessionClass == 0 && (state == 2 || state == 3) ? CloseToOthers() : MoveToNewSession(mode);
            }
            if (True(isDone))
                whoMayJoinNow = Call(ctx, base, session_get_privacy);
        }
        // Who may join is a setting of the session. It can only be changed while the session is running (states 4 to 9)
        if (True(isDone) && wanted.whoMayJoin != whoMayJoinNow)
        {
            const uint32_t party = Party(), state = party != 0 ? Load32(party + kStateOfSession) : 0;
            const bool canChange = state >= 4 && state < 10;
            if (canChange)
                Call(ctx, base, session_set_who_may_join, party, wanted.whoMayJoin, kNone, kNone, kNone);
            isDone &= canChange ? 1 : 0;
        }
    }
    // It didn't work: a sound tells so
    if (!True(isDone))
        Call(ctx, base, menu_play_sound, 0u, kNone);
    return isDone;
})
