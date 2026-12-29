// Functions for menus and the picture: glow, the loading screen, the menu's character and its light, player profiles, buttons, and memory
// for menus.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(82152520, matrix4x4_multiply_matrix4x3);
H3_GAME_FUNCTION(821761E8, light_find_main_direction);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(821799D0, shader_set_ambient_light_or_test);
H3_GAME_FUNCTION(8217A270, device_set_light_vectors);
H3_GAME_FUNCTION(82185600, screen_combine_pictures);
H3_GAME_FUNCTION(82185B38, picture_measure_brightness);
H3_GAME_FUNCTION(82186058, screen_draw_two_steps);
H3_GAME_FUNCTION(821EC210, data_make_without_entries);
H3_GAME_FUNCTION(82217E98, campaign_scoring_is_allowed);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82283800, content_catalogue_clear);
H3_GAME_FUNCTION(82285DD0, heap_allocate);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B2E38, countdown_set_for_user);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0D58, network_player_get_data);
H3_GAME_FUNCTION(82450C40, loading_ring_smooth);
H3_GAME_FUNCTION(8246B7D8, session_get_countdown_seconds);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(8246FF20, user_can_play_online);
H3_GAME_FUNCTION(82473418, first_person_get_markers);
H3_GAME_FUNCTION(8247AB18, list_of_four_get_place);
H3_GAME_FUNCTION(8247BCF8, user_choose_player_number);
H3_GAME_FUNCTION(8247EC30, menus_take_button);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(824A3F58, list_limit_line);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Whole;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace atomics = h3::native::cseries::atomics;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // For each controller, who plays with it: {(2 bytes) settings, +2 (2 bytes) their number in the network game, ..}
    constexpr uint32_t kProfileSize = 2512;
    constexpr uint32_t kGameTicks = 12;                            // in the game's time: ticks since the map began
    constexpr uint32_t kUnits = 4099;                              // the kinds of objects that are characters or vehicles, one bit each

    // Is a map loaded and running?
    bool GameIsRunning(PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Is a player of a network game alive, or dead for no more than a second?
//   In:  r3 which of the 16 players
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824229B0, network_player_is_alive_or_just_died, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, network_player_is_flagged, which)))
        return 0;
    const uint32_t player = Call(ctx, base, network_player_get_data, which);  // {.., +40 character, +44 dead character, ..}
    if (player == 0)
        return 0;
    if (Load32(player + 40) != kNone)
        return 1;
    const uint32_t body = Load32(player + 44);
    if (body == kNone)
        return 0;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, body, kUnits);
    if (unit == 0)
        return 0;
    const uint32_t time = TlsSlot(ctx, kGameTime);  // {.., +8 seconds in a tick, +12 ticks}
    const double seconds = Single(double(int32_t(Load32(time + kGameTicks) - Load32(unit + 908))) * Real(time + 8));
    return seconds > Real(kOne) ? 0 : 1;
})

// Gives the shaders of water the camera's matrix in a form that gives places in a picture (0 to 1 instead of -1 to 1), and the way back.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244A030, water_set_camera_constants, {
    constexpr uint32_t kPlace = kPlayerViews + 10416, kProjection = kPlayerViews + 10536;
    constexpr uint32_t kMinusHalf = 0x820254E4, kHalfDouble = 0x82000CE0, kRowSize = 16;
    constexpr uint32_t kMatrixRegister = 32, kBackRegister = 29;
    GuestFrame frame(ctx, base, 160);
    const uint32_t back = frame.Address(0), matrix = frame.Address(48);
    Call(ctx, base, matrix4x4_multiply_matrix4x3, kPlace, kProjection, matrix);

    // The first two rows give x and y in the picture. y goes down there, up in space
    const double add = std::bit_cast<double>(Load64(kHalfDouble));
    double rows[3][4];
    for (uint32_t row = 0; row < 3; ++row)
        for (uint32_t k = 0; k < 4; ++k)
        {
            const uint32_t at = matrix + row * kRowSize + k * 4;
            double value = Real(at);
            if (row < 2)
            {
                value = Single(value * Real(row == 0 ? kHalf : kMinusHalf));
                if (k == 3)
                    value = Single(value + add);
                StoreFloat(at, value);
            }
            rows[row][k] = value;
        }

    // The way back: each column divided by its squared length, and what the fourth numbers moved
    for (uint32_t k = 0; k < 3; ++k)
    {
        const double x = rows[0][k], y = rows[1][k], z = rows[2][k];
        const double squared = k == 0 ? Single(x * x + Single(z * z + Single(y * y))) : Single(z * z + Single(y * y + Single(x * x)));
        const double moved = k == 0 ? Single(rows[0][3] * x + Single(rows[2][3] * z + Single(rows[1][3] * y)))
                                    : Single(rows[2][3] * z + Single(rows[1][3] * y + Single(rows[0][3] * x)));
        const double scale = Single(Real(kOne) / squared);
        const uint32_t to = back + k * kRowSize;
        StoreFloat(to, Single(scale * x));
        StoreFloat(to + 4, Single(scale * y));
        StoreFloat(to + 8, Single(scale * z));
        StoreFloat(to + 12, -Single(moved * scale));
    }
    // Give both to the shaders. (The last number says which constants have changed)
    Call(ctx, base, device_set_constants, Load32(kDevice), kMatrixRegister, matrix, 3u, Whole{1ull << 55});
    return Call(ctx, base, device_set_constants, Load32(kDevice), kBackRegister, back, 3u, Whole{1ull << 56});
})

// Moves the ring of the loading screen on: from how much is left and the time so far it guesses when loading ends, and fills the ring at a
// speed that changes only little by little.
//   In:  f1 left: how much is left to load
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82450F48, loading_ring_update, {
    // {.., +1 (byte) has begun, .., +12 when, +16 last time, +20 how much was left then, +24 is left now, .., +32 how full the ring is,
    //  +36 as it is drawn, +40 seconds so far, +44 speed, +48 seconds since the last time, .., +368 for each part of the ring when it was
    //  filled}
    constexpr uint32_t kFilledAt = kLoadingPicture + 368, kPartCount = 2048;
    constexpr uint32_t kFirstSpeed = 0x8203AA48, kMilliseconds = 0x8203AA78, kLeastTime = 0x82033BC0, kLeastDone = 0x82022DBC;
    constexpr uint32_t kSpeedChange = 0x82022838, kSlowest = 0x82000AC4, kFastest = 0x82000B5C, kOnePart = 0x820586D8, kTwo = 0x820242D8;
    const double left = ctx.f1.f64;
    GuestFrame frame(ctx, base, 48);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    double elapsed = Real(kZero), passed = Real(kZero), full = Real(kZero), speed;
    // The first time: an empty ring, and a usual speed
    if (Load8(kLoadingPicture + 1) == 0)
    {
        StoreFloat(kLoadingPicture + 20, left);
        Store32(kLoadingPicture + 12, now);
        speed = Real(kFirstSpeed);
        StoreFloat(kLoadingPicture + 44, speed);
        Store8(kLoadingPicture + 1, 1);
    }
    else
    {
        full = Real(kLoadingPicture + 32);
        elapsed = Single(Single(double(now - Load32(kLoadingPicture + 12))) * Real(kMilliseconds));
        passed = Single(elapsed - Real(kLoadingPicture + 40));
        speed = Real(kLoadingPicture + 44);
    }
    const double begin = Real(kLoadingPicture + 20);
    StoreFloat(kLoadingPicture + 24, left);
    if (!(elapsed < Real(kLeastTime)))
    {
        // How long all of it takes if it goes on like this, and which speed fills the ring just then
        double done = Single(begin - left);
        if (done < Real(kLeastDone))
            done = Real(kLeastDone);
        const double total = Single(Single(begin / done) * elapsed);
        const double wished = total < Real(kAlmostNothing) ? Real(kOne) : Single(Single(1.0 - full) / Single(total - elapsed));
        const double change = Single(speed * Real(kSpeedChange));
        // Go a small step to that speed
        if (speed < wished)
        {
            speed = Single(speed + change);
            if (speed > wished)
                speed = wished;
        }
        else
        {
            speed = Single(speed - change);
            if (!(speed > wished))
                speed = wished;
        }
        StoreFloat(kLoadingPicture + 44, speed);
    }
    // Never too slow, and never too fast
    if (speed > Real(kSlowest))
    {
        if (speed >= Real(kFastest))
            speed = Real(kFastest);
    }
    else
        speed = Real(kSlowest);
    StoreFloat(kLoadingPicture + 44, speed);
    const double fuller = Single(speed * passed + full);
    StoreFloat(kLoadingPicture + 32, fuller);
    ctx.f1.f64 = fuller;
    const uint32_t result = Call(ctx, base, loading_ring_smooth);
    StoreFloat(kLoadingPicture + 36, ctx.f1.f64);

    // Note the time for the parts that were filled now. The ring fills from both ends
    for (uint32_t i = 0; i < kPartCount; ++i)
    {
        double place = Single(double(i) * Real(kOnePart));
        if (place > Real(kHalf))
            place = Single(Real(kOne) - place);
        place = Single(place * Real(kTwo));
        if (!(place < full) && place < Real(kLoadingPicture + 32))
            StoreFloat(kFilledAt + i * 4, elapsed);
    }
    StoreFloat(kLoadingPicture + 40, elapsed);
    StoreFloat(kLoadingPicture + 48, passed);
    Store32(kLoadingPicture + 16, now);
    return result;
})

// Makes the glow around bright things: keeps only the bright parts of the picture, makes them small and blurred, and puts three sizes of
// them together.
//   In:  r3 the picture
//        r4 settings: {.., +284 how strong, .., +304, +316 and +328 the colors of the three sizes}
//        r5: the number of the first helper picture
//   Out: r3 = the picture with the result, or 0
// (name unconfirmed)
H3_REPLACE_INT(82456778, picture_make_glow, {
    constexpr uint32_t kAddProgram = 66, kLastProgram = 10;
    enum Step : uint32_t { kNoGlow = 0, kMiddleDone = 2, kSmallDone = 5, kSmallAdded = 6, kWhole = 7 };
    const uint32_t picture = ctx.r3.u32, settings = ctx.r4.u32, middle = ctx.r5.u32 + 34, small = ctx.r5.u32 + 38;
    GuestFrame frame(ctx, base, 112);
    const uint32_t bright = Call(ctx, base, picture_measure_brightness, picture, settings, middle, small);
    // They only want to look at the bright parts
    if (Load8(kRenderSettings + 40) != 0 && bright != 0)
        return bright;
    const double strength = Real(Load32(kRenderSettings + 20) != kNoGlow ? settings + 284 : kZero), one = Real(kOne);
    // The makers could look at each step alone: +40 (byte) is that wished, +20 after which step
    const auto StopsAfter = [](uint32_t step) { return Load8(kRenderSettings + 40) != 0 && Load32(kRenderSettings + 20) == step; };
    const auto SetColor = [&](uint32_t colorAt) {
        ctx.f1.f64 = Single(Real(colorAt) * strength);
        ctx.f2.f64 = Single(Real(colorAt + 4) * strength);
        ctx.f3.f64 = Single(Real(colorAt + 8) * strength);
        ctx.f4.f64 = one;
    };
    // Blurs a picture, in its present color or in another one, and makes it ready to be read
    const auto Finish = [&](uint32_t which) { Call(ctx, base, surface_copy_to_memory, which, 0u, 0u, 0u, 0u); };
    const auto Blur = [&](uint32_t which) {
        ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = one;
        Call(ctx, base, screen_draw_two_steps, which, which);
        Finish(which);
    };
    // Adds one picture to another one, in a color
    const auto Add = [&](uint32_t program, uint32_t to, uint32_t what, uint32_t colorAt) {
        Store32(frame.Address(20), 0);
        SetColor(colorAt);
        Call(ctx, base, screen_combine_pictures, program, to, what, to, 2u, 1u);
        Finish(to);
    };

    // From small to large: the small one, the middle one with it, and all of it
    SetColor(settings + 304);
    Call(ctx, base, screen_draw_two_steps, small, small);
    Finish(small);
    if (StopsAfter(kSmallDone))
        return small;
    Add(kAddProgram, middle, small, settings + 316);
    if (StopsAfter(kSmallAdded))
        return middle;
    Blur(middle);
    if (StopsAfter(kMiddleDone))
        return middle;
    Add(kLastProgram, picture, middle, settings + 328);
    Blur(picture);
    const int32_t step = int32_t(Load32(kRenderSettings + 20));
    return Load8(kRenderSettings + 40) != 0 && step > 1 && step != int32_t(kWhole) ? picture : bright;
})

// Sets the light for the character that a menu shows: the one that belongs to its model, or a usual one.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245C1F0, menu_character_set_light, {
    constexpr uint32_t kMenu = 0x82771558, kIsShown = kMenu + 62114, kCharacter = kMenu + 62116;  // (2 bytes); object
    constexpr uint32_t kUsualDirection = 0x8203AB18, kUsualColor = 0x8203AC94;
    GuestFrame frame(ctx, base, 80);
    const uint32_t shareAt = frame.Address(0), color = frame.Address(8), direction = frame.Address(24);

    // The light is kept in the render model of the character's model
    const auto FindLight = [&]() -> uint32_t {
        if (Load16(kIsShown) == 0 || Load32(kCharacter) == kNone)
            return 0;
        const uint32_t tag = Load32(Data(ctx, Load32(kCharacter)));
        const uint32_t model = tag != kNone ? Load32(TagOf(tag) + 64) : kNone;
        const uint32_t renderModel = model != kNone ? Load32(TagOf(model) + 12) : kNone;
        return renderModel != kNone ? TagOf(renderModel) : 0;
    };
    if (const uint32_t light = FindLight(); light != 0)
    {
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, shader_set_ambient_light_or_test, light + 244, light + 308, light + 372);
        Call(ctx, base, light_find_main_direction, light + 244, light + 308, light + 372, direction, color, shareAt);
        return Call(ctx, base, device_set_light_vectors, direction, color);
    }
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, shader_set_ambient_light_or_test, kUsualLight + 12, kUsualLight + 156, kUsualLight + 300);
    return Call(ctx, base, device_set_light_vectors, kUsualDirection, kUsualColor);
})

// Finds the first of the session's players who plays on a certain console: the one with the lowest number there.
//   In:  nothing
//   Out: r3 = which of the 16 players, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8246BA10, session_find_first_player_here, {
    constexpr uint32_t kPlayerCount = 16, kPlayerSize = 312, kGuest = 9;  // {.., +12 which console, .., +28 number, .., +96 (2 bytes) kind of player}
    GuestFrame frame(ctx, base, 64);
    const uint32_t playersAt = frame.Address(16), consoleAt = frame.Address(20), whichAt = frame.Address(24);
    Store32(frame.Address(4), whichAt);
    Store32(frame.Address(12), playersAt);
    Store32(consoleAt, kNone);
    Store32(playersAt, 0);
    Store32(whichAt, 0);
    // Ask for the players, which of the 16 there are, and which console is wanted
    if (!True(Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, consoleAt, 0u, 0u, 0u, 0u)))
        return kNone;
    const uint32_t players = Load32(playersAt), console = Load32(consoleAt), which = Load32(whichAt);
    uint32_t found = kNone, lowest = kNone;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = players + i * kPlayerSize;
        // Nobody there, or at another console
        if ((which >> i & 1) == 0 || Load32(player + 12) != console)
            continue;
        if (lowest != kNone && int32_t(Load32(player + 28)) >= int32_t(lowest))
            continue;
        // Not a guest
        if (const uint32_t kind = Load16(player + 96); (kind & 15) == kGuest && (kind & 0xC0) != 0)
            continue;
        lowest = Load32(player + 28);
        found = i;
    }
    return found;
})

// Starts the countdown to a game, or makes it one second shorter if it runs already. (Whoever presses the button in the lobby again and
// again gets there faster.)
//   In:  r3 profile: which user at this console
//        r4 seconds: how long the countdown is
//        r5 last: it isn't made shorter than this
//   Out: r3 = 1 when it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(8246D590, countdown_start_or_shorten, {
    enum State : uint32_t { kIsReady = 5, kCountdownRuns = 6 };
    const uint32_t profile = ctx.r3.u32, seconds = ctx.r4.u32;
    const int32_t last = int32_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 48);
    const uint32_t numberAt = frame.Address(4);
    const uint32_t state = Call(ctx, base, lobby_get_start_status, numberAt, 0u);
    const uint32_t player = uint32_t(Short(kConsoleUsers + 2 + profile * kProfileSize));
    // The user isn't in this session
    if (player == kNone)
        return 0;
    // Only the host can start it
    if (state == kIsReady)
        return True(Call(ctx, base, network_session_is_host)) && True(Call(ctx, base, countdown_set_for_user, 1u, seconds, 0u, player)) ? 1
            : 0;
    if (state != kCountdownRuns)
        return 0;
    Store32(numberAt, 0);
    const int32_t present = int32_t(Call(ctx, base, session_get_countdown_seconds)), number = present > 0 ? present : 0;
    return number > last && True(Call(ctx, base, countdown_set_for_user, 1u, uint32_t(number - 1), 0u, player)) ? 1 : 0;
})

// Is a controller's player signed in to Xbox Live, and is that used in this session?
//   In:  r3 which controller
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82470030, profile_is_online, {
    constexpr uint32_t kIsOnline = 64;
    enum Class : uint32_t { kSystemLink = 1 };
    const uint32_t profile = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, network_session_get_class) == kSystemLink || !True(Call(ctx, base, user_can_play_online, profile)))
        return 0;
    return (Load16(kConsoleUsers + profile * kProfileSize) & kIsOnline) != 0 ? 1 : 0;
})

// Tells the menus that a button was pressed.
//   In:  r3 which controller; r4 (byte) the button, 0 to 15
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82470D70, menus_press_button, {
    constexpr uint32_t kPressed = 13, kStrength = 255, kNothing = 255;
    static constexpr uint8_t kMeaning[16] = {6, 7, kNothing, kNothing, kNothing, kNothing, 12, 13, 14, 15, 0, 1, 2, 3, 5, 4};  // what menus call it
    const uint32_t controller = ctx.r3.u32, button = ctx.r4.u32 & 0xFF;
    const uint32_t meaning = button < 16 ? kMeaning[button] : kNothing;
    if (meaning == kNothing)
        return controller;
    GuestFrame frame(ctx, base, 32);
    const uint32_t event = frame.Address(0);  // {kind, +4 controller, +8 meaning, +12 (2 bytes) how strong}
    Store32(event + 4, controller);
    Store32(event, kPressed);
    Store32(event + 8, meaning);
    Store16(event + 12, kStrength);
    return Call(ctx, base, menus_take_button, kMenus, event);
})

// Finds a marked place on the arms or the weapon as a player sees them in front of the camera, for a character or what it holds.
//   In:  r3 the object; r4 the place's name; r5, r6 and r7 where to put its position, forward and up
//   Out: r3 = 1, or 0 when no player at this console sees through that character's eyes
// (name unconfirmed)
H3_REPLACE_INT(824735A0, first_person_find_place, {
    constexpr uint32_t kUserSize = 9264, kHandSize = 4540, kIsHidden = 2;  // for each controller two hands, from +48 on
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, position = ctx.r5.u32, forward = ctx.r6.u32, up = ctx.r7.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t found = frame.Address(0);  // {.., +60 forward, .., +84 up, +96 position}

    // The character is what everything else hangs on
    uint32_t holder = kNone;
    for (uint32_t each = object; each != kNone; each = Load32(Data(ctx, each) + 16))
        holder = each;
    if ((1u << (Load8(ObjectEntry(ctx, holder) + 3) & 31) & kUnits) == 0)
        return 0;
    const uint32_t player = Load32(Data(ctx, holder) + 380);
    uint32_t controller = kNone;
    for (;;)
    {
        if (player != kNone)
            controller = Call(ctx, base, player_next_user_get, player, controller);
        if (controller == kNone)
            return 0;
        const uint32_t hands = TlsSlot(ctx, tls::kFirstPersonWeapons) + controller * kUserSize;
        const uint32_t which = Load32(hands + 60) != object && Load32(hands + kHandSize + 60) == object ? 1 : 0;
        const uint32_t hand = hands + which * kHandSize;  // {.., +48 settings, .., +60 the weapon, ..}
        if ((Load32(hand + 48) & kIsHidden) == 0
            || (Call(ctx, base, first_person_get_markers, Load32(hand + 60), name, found, 1u) & 0xFFFF) == 0) continue;
        const uint32_t values[9] = {Load32(found + 96), Load32(found + 100), Load32(found + 104), Load32(found + 60), Load32(found + 64),
                                    Load32(found + 68), Load32(found + 84),  Load32(found + 88),  Load32(found + 92)};
        for (uint32_t k = 0; k < 3; ++k)
        {
            Store32(position + k * 4, values[k]);
            Store32(forward + k * 4, values[3 + k]);
            Store32(up + k * 4, values[6 + k]);
        }
        return 1;
    }
})

// Puts one more line on the list of points that a player of the campaign sees.
//   In:  r3 user: which player at this console
//        r4 kind: the line's kind (2 isn't shown)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A790, scoring_add_line, {
    constexpr uint32_t kDisplaySize = 10368, kLines = 8112, kLineSize = 36, kNotShown = 2;
    const uint32_t user = ctx.r3.u32;
    uint32_t kind = ctx.r4.u32;
    if (int32_t(user) >= 4)
        return user;
    GuestFrame frame(ctx, base, 32);
    uint32_t isAllowed = Call(ctx, base, campaign_scoring_is_allowed);
    // Only if points are counted in this game
    if (!True(isAllowed) || kind == kNotShown)
        return isAllowed;
    // The kind that isn't shown has no place in the list of texts, so the others move up
    if (int32_t(kind) > int32_t(kNotShown))
        --kind;
    isAllowed = Call(ctx, base, list_limit_line, Load32(kDisplaySettings), kind, frame.Address(0));
    if (!True(isAllowed))
        return isAllowed;
    // A free line, or the oldest: {(byte) in use, +4 its kind, +8 since when, .., +16 (byte), +20 and +24 0 at the beginning}
    const uint32_t lines = TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kLines;
    const uint32_t which = Call(ctx, base, list_of_four_get_place, lines), line = lines + which * kLineSize;
    Store8(line, 1);
    Store8(line + 16, 0);
    Store32(line + 4, kind);
    Copy(line + 20, kZero, 4);
    Copy(line + 24, kZero, 4);
    Store32(line + 8, Load32(TlsSlot(ctx, kGameTime) + kGameTicks));
    return which;
})

// Prepares everything for a player who has just signed in with a controller: their id, and the list of what they have stored.
//   In:  r3 the controller's profile; r4 the player's id (8 bytes); r5 (byte) 1: signed in to Xbox Live too
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247BF18, profile_sign_in, {
    constexpr uint32_t kIdSize = 392, kIdCount = 4, kIsOld = 12;
    constexpr uint32_t kStoredSize = 672;
    constexpr uint32_t kSignIn = 0x8204E368, kInterface = 0x8203D538, kController = 0x8203CCB4, kContentItems = 0x82040CDC;
    constexpr uint32_t kXboxLive = 4;                 // a setting of the profile
    enum Setting : uint32_t { kKept4 = 4, kKept8 = 8 };  // settings of the stored things that stay as they are
    const uint32_t profile = ctx.r3.u32, id = ctx.r4.u32, isOnline = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t arguments = frame.Address(48);
    const uint32_t entry = kOwnUsers + uint32_t(int32_t(int16_t(Call(ctx, base, user_choose_player_number, profile)))) * kIdSize;
    for (uint32_t i = 0; i < kIdCount; ++i)
        if (Load32(kOwnUsers + i * kIdSize) == kIsOld)
            Store32(kOwnUsers + i * kIdSize, 0);
    Call(ctx, base, memory_fill, entry, 0u, kIdSize);
    Store32(entry, 1);
    Copy(entry + 4, id, 8);
    const uint32_t settings = Load16(profile);
    Store16(profile, True(isOnline) ? settings | kXboxLive : settings & ~kXboxLive);
    const uint32_t which = uint32_t(int32_t(profile - kConsoleUsers) / int32_t(kProfileSize));
    Call(ctx, base, user_send_looks, which);
    Store64(profile + 2480, 0);
    Call(ctx, base, argument_list_initialize, arguments, 0u, kSignIn, 2u, kInterface, kController);

    // Look again for what the player has stored
    const uint32_t stored = kStoredFiles + which * kStoredSize, before = Load32(stored + 664);
    Call(ctx, base, content_catalogue_clear, stored, which);
    const uint32_t job = Call(ctx, base, data_make_without_entries, kContentItems, 151u, 576u, 0u, kContentMemory);
    Store32(stored + 4, job);
    for (const uint32_t setting : {uint32_t(kKept4), uint32_t(kKept8)})
        Store32(stored + 664, (Load32(stored + 664) & ~setting) | (before & setting));
    return job;
})

// (name unconfirmed)
H3_REPLACE_INT(82482B68, menu_message_post, {
    constexpr uint32_t kFreePlace = kMenuMessages + 196;  // the next free place in the queue: {the one after, .., +8 the message}
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (GameIsRunning(ctx))
        if (const uint32_t place = Load32(kFreePlace); Load32(place + 8) == 0)
        {
            Store32(place + 8, part);
            Store32(kFreePlace, Load32(Load32(kFreePlace)));
            return part;
        }
    CallMethod(ctx, base, part, 0, 0u);  // clean up, but keep the memory
    return Call(ctx, base, menu_memory_free, part);
})

// Takes memory for a part of a menu. When there is none, tries once more.
//   In:  r3 the size
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82484E90, menu_memory_allocate, {
    constexpr uint32_t kIsFull = 0x8319A53D;                          // (byte) noted once
    constexpr uint32_t kLock = 19, kLockEntry = kLocks + kLock * 36;  // {.., +8 depth, +12 critical section}
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, lock_take, kLock);
    uint32_t memory = 0;
    bool isFound = false;
    for (uint32_t k = 0; k < 2 && !isFound; ++k)
    {
        const uint32_t heap = Load32(kMenuMemory);
        if (const uint32_t place = Call(ctx, base, heap_allocate, heap, 0u, size); place != 0)
        {
            memory = heap + place;
            isFound = true;
        }
    }
    if (!isFound && Load8(kIsFull) == 0)
        Store8(kIsFull, 1);
    atomics::Add(base, kLockEntry + 8, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockEntry + 12);
    return memory;
})
