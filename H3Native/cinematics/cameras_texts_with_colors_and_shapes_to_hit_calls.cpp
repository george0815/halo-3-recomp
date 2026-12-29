// Functions for the cameras of films, scripts and players, for texts with colors in them, and for finding what a ball hits in the level.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "algorithm"
#include "cseries/vectors.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

// The bits of a fraction as it lies in memory
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(82088CD0, player_mapping_get_appearance);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D5478, players_get_visible_clusters);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(8212AC98, director_update_camera);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(82191970, text_read_characters);
H3_GAME_FUNCTION(8219A0E0, scenario_check_all_definitions);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(822014C0, state_widget_create);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82202308, director_find_next_player);
H3_GAME_FUNCTION(82226918, point_push_out_of_camera_walls);
H3_GAME_FUNCTION(82290818, hex_char_add);
H3_GAME_FUNCTION(82290880, hex_char16_add);
H3_GAME_FUNCTION(82290BF8, camera_pan_prepare);
H3_GAME_FUNCTION(82291370, camera_set_to_point);
H3_GAME_FUNCTION(822913F8, scripted_camera_move_to);
H3_GAME_FUNCTION(82291630, camera_set_pan);
H3_GAME_FUNCTION(82292E38, scripted_field_of_view_get);
H3_GAME_FUNCTION(82293278, scripted_camera_take_state);
H3_GAME_FUNCTION(82294E40, camera_place_behind_vehicle);
H3_GAME_FUNCTION(82295B08, following_camera_get_place);
H3_GAME_FUNCTION(82298B20, collision_shape_add_pillar);
H3_GAME_FUNCTION(82299020, collision_shape_add_wall);
H3_GAME_FUNCTION(82299740, level_surface_is_solid);
H3_GAME_FUNCTION(82299850, level_edge_is_solid);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::cseries::vectors::Cross;
    using h3::native::cseries::vectors::ReadVector;
    using h3::native::cseries::vectors::Vector;
    using h3::native::cseries::vectors::WriteVector;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kLowest = 0x82000A18;  // -1.5707964: how far down a camera may look
    constexpr uint32_t kHighest = 0x82000A90;  // 1.5707964: how far up
    constexpr uint32_t kOneStep = 0x8202AED4;  // 1/30: how many seconds a step has
    constexpr uint32_t kNoPlace = 0x8203AAC8;  // a place without turn or shift, 52 bytes
    constexpr uint32_t kCameraKinds = 0x82744618;  // which kind of camera belongs to each number
    constexpr uint32_t kUsualAngle = 0x82761454;  // the usual one
    constexpr uint32_t kNarrowest = 0x82761458;  // the smallest angle that a camera may have
    constexpr uint32_t kWidest = 0x8276145C;  // the largest one
    constexpr uint32_t kIsStored = 0x828C426A;  // 1 when a camera was stored for the next one

        // Reads the eight digits of a color out of a text, and writes the color as five special letters: 0xE301 for "another color", and then how
        // solid it
        // is, red, green and blue, each in the lower half of a letter that begins with 0xB1.
        //   next: gets where the text goes on; countOut: gets 5, or 0 if it isn't a color; letterBytes: 1 or 2; addDigit: the function that reads a
        //   digit and puts it into "value" (4 free bytes), so many bits up, and says whether it was one
        uint32_t ReadColor(PPCContext& ctx, uint8_t* base, uint32_t text, uint32_t next, uint32_t out, uint32_t countOut, uint32_t letterBytes,
            h3::native::GuestFunction addDigit, uint32_t value)
        {
            constexpr uint32_t kDigits = 8, kBitsPerDigit = 4, kAnotherColor = 0xE301, kPartOfColor = 0xB100;
            // The first two letters are the mark for a color
            const uint32_t digits = text + 2 * letterBytes;
            Store32(value, 0);
            uint32_t areRight = 1;
            for (uint32_t i = 0; i < kDigits; ++i)
            {
                const uint32_t place = digits + i * letterBytes, letter = letterBytes == 1 ? Load8(place) : Load16(place);
                areRight &= Call(ctx, base, addDigit, letter, (kDigits - 1 - i) * kBitsPerDigit, value);
            }
            if ((areRight & 1) == 0)
            {
                Store32(next, digits);
                Store32(countOut, 0);
                return ctx.r3.u32;
            }
            const uint32_t color = Load32(value);
            Store32(out, kAnotherColor);
            for (uint32_t i = 0; i < 4; ++i)
                Store32(out + 4 + i * 4, kPartOfColor | uint8_t(color >> (24 - i * 8)));
            Store32(next, digits + kDigits * letterBytes);
            Store32(countOut, 5);
            return ctx.r3.u32;
        }

        // Finishes the plane at which a point hits something: gives its direction (which is there already) a length of 1, and works out its distance.
        //   plane: 16 bytes; middle, radius: of a ball inside of the thing that the plane touches; usual: the direction if there is none. The last
        // two
        //   products are added in another order for a ball than for a rod (isBall), as in the original
        void FinishPlane(PPCContext& ctx, uint8_t* base, uint32_t plane, uint32_t middle, uint32_t radius, const Vector& usual, bool isBall)
        {
            Call(ctx, base, vector3d_normalize, plane);
            if (ctx.f1.f64 == Real(kZero))
                WriteVector(plane, usual);
            const Vector out = ReadVector(plane), from = ReadVector(middle);
            const double rest = isBall ? Single(from.z * out.z + Single(from.y * out.y)) : Single(from.y * out.y + Single(from.z * out.z));
            StoreFloat(plane + 12, Single(Single(from.x * out.x + rest) + Real(radius)));
        }

        // What an object hangs on (+16) can hang on something, too. Gives the last one, for example the whole vehicle for its driver
        uint32_t Outermost(const PPCContext& ctx, uint32_t object)
        {
            uint32_t last = kNone;
            for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
                last = next;
            return last;
        }

        // What the camera of each user sees: {.., +268 (byte) 1 if it is known where it is, .., +272 where, ..}
        constexpr uint32_t kViewSize = 968;

        // Functions of a camera: put it at a place, turn it into a direction, and one more
        constexpr uint32_t kSetPlace = 20, kSetDirection = 24, kSetLast = 28;

        constexpr uint32_t kNoCluster = 255;  // a place outside of the level

        // The shape of a level or an object: {.., +16 planes (16 bytes each), .., +64 surfaces, .., +76 edges (12 bytes each), .., +88 corners (16
        // bytes
        // each)}. A surface: {its plane, +2 its first edge, +4 material, +6 and +8 which breakable thing it is, +10 (byte) bits}. An edge: {its two
        // corners, +4 the edges after it on both sides, +8 its two surfaces}. The highest bit in the number of a plane says that the surface looks
        // the
        // other way
        constexpr uint32_t kSurfaceSize = 12, kEdgeSize = 12, kLooksOtherWay = 0x8000;
}

// Destroys an object of the physics library.
//   In:  r3 the object
//        r4 flags: 1 to give its memory back as well
H3_REPLACE_INT(822902A0, hkDefaultWorldMaintenanceMgr__vf5, {
    constexpr uint32_t kBaseFunctions = 0x82040D9C;
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(object, kBaseFunctions);
    // The library has a heap of its own
    if ((flags & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Draws a text letter by letter; between the letters nothing may be thrown out of the store of letters.
//   In:  r3 font: what draws the text
//        r4 second: handed on
//        r5 the text
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82290508, text_draw_utf8, {
    const uint32_t font = ctx.r3.u32, second = ctx.r4.u32, text = ctx.r5.u32;
    constexpr uint32_t kKeepLetters = 1 << 6, kDrawLetters = 4;  // bit of the font (+4), and one of its functions
    GuestFrame frame(ctx, base, 1104);
    uint32_t end = text;
    while (Load8(end) != 0)
        ++end;
    const uint32_t length = end - text, used = frame.Address(0), letters = frame.Address(16);
    // Letter by letter: each one can take 1 to 4 bytes
    uint32_t isDrawn = 0;
    for (uint32_t at = 0; int32_t(at) < int32_t(length); at += Load32(used))
    {
        Call(ctx, base, text_read_characters, text + at, 0u, letters, 0u, used);
        // From the second letter on nothing may be thrown out of the store of letters, because the first ones are still needed
        if (at != 0)
            Store32(font + 4, Load32(font + 4) | kKeepLetters);
        isDrawn = CallMethod(ctx, base, font, kDrawLetters, second, letters);
        if (at != 0)
            Store32(font + 4, Load32(font + 4) & ~kKeepLetters);
        if (!True(isDrawn))
            break;
    }
    return isDrawn;
})

// The same, but also before the first letter nothing may be thrown out.
//   In:  r3 font: what draws the text
//        r4 second: handed on
//        r5 the text
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822905E8, text_draw_utf8_rest, {
    const uint32_t font = ctx.r3.u32, second = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1104);
    uint32_t letter = text;
    do
    {
        letter = letter + 1;
    } while (Load8(letter - 1) != 0);
    // How many bytes the text has, without the 0 at its end
    const uint32_t length = letter - text;
    const uint32_t bytes = length - 1;
    if (int32_t(bytes) <= 0)
        return 0;
    uint32_t offset = 0;
    do
    {
        Call(ctx, base, text_read_characters, offset + text, 0u, frame.Address(16), 0u, frame.Address(0));
        // Bit 6 (64): nothing may be thrown out of the store of letters while this one is drawn
        Store32(font + 4, Load32(font + 4) | 64);
        const uint32_t isDrawn = CallMethod(ctx, base, font, 4, second, frame.Address(16));
        Store32(font + 4, Load32(font + 4) & 0xFFFFFFBF);
        if (!True(isDrawn))
            return isDrawn;
        offset = Load32(frame.Address(0)) + offset;
    } while (int32_t(offset) < int32_t(bytes));
    return ctx.r3.u32;
})

// Reads a letter as a digit from 0 to F and puts it into a number.
//   In:  r3 the letter
//        r4 shift: by how many bits it is moved
//        r5 out: the number
//   Out: r3 = 1 if it was such a digit
// (name unconfirmed)
H3_REPLACE_INT(82290818, hex_char_add, {
    const uint32_t letter = ctx.r3.u32, shift = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t digit = 0;
    // 48 to 57 are the digits 0 to 9, 97 to 102 the letters a to f, 65 to 70 the letters A to F
    if (int8_t(letter) >= 48 && int8_t(letter) <= 57)
    {
        digit = Signed8(letter) - 48;
    }
    else if (int8_t(letter) >= 97 && int8_t(letter) <= 102)
    {
        digit = Signed8(letter) - 87;
    }
    else
    {
        if (int8_t(letter) < 65 || int8_t(letter) > 70)
            return 0;
        digit = Signed8(letter) - 55;
    }
    // Put it beside the digits that are there already
    Store32(out, ShiftLeft(digit, shift) | Load32(out));
    return 1;
})

// Reads a letter with 16 bits as a digit from 0 to F and puts it into a number.
//   In:  r3 the letter
//        r4 shift: by how many bits it is moved
//        r5 out: the number
//   Out: r3 = 1 if it was such a digit
// (name unconfirmed)
H3_REPLACE_INT(82290880, hex_char16_add, {
    const uint32_t letter = ctx.r3.u32, shift = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t digit = 0;
    // 48 to 57 are the digits 0 to 9, 97 to 102 the letters a to f, 65 to 70 the letters A to F
    if (uint32_t(uint16_t(letter)) >= 48 && uint32_t(uint16_t(letter)) <= 57)
    {
        digit = uint32_t(uint16_t(letter)) - 48;
    }
    else if (uint32_t(uint16_t(letter)) >= 97 && uint32_t(uint16_t(letter)) <= 102)
    {
        digit = uint32_t(uint16_t(letter)) - 87;
    }
    else
    {
        if (uint32_t(uint16_t(letter)) < 65 || uint32_t(uint16_t(letter)) > 70)
            return 0;
        digit = uint32_t(uint16_t(letter)) - 55;
    }
    // Put it beside the digits that are there already
    Store32(out, ShiftLeft(digit, shift) | Load32(out));
    return 1;
})

// Reads a color out of a text: eight digits, two each for how solid it is, red, green and blue. Writes it as special letters.
//   In:  r3 the text
//        r4 next: gets where the text goes on
//        r5 out: gets the special letters
//        r7 countOut: gets how many: 5, or 0 if it isn't a color
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822908E8, text_read_color, {
    const uint32_t text = ctx.r3.u32, next = ctx.r4.u32, out = ctx.r5.u32, countOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    return ReadColor(ctx, base, text, next, out, countOut, 1, hex_char_add, frame.Address(0));
})

// Reads a color out of a text with 16 bits for each letter: eight digits, two each for how solid it is, red, green and blue. Writes it
// as special letters.
//   In:  r3 the text
//        r4 next: gets where the text goes on
//        r5 out: gets the special letters
//        r7 countOut: gets how many: 5, or 0 if it isn't a color
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82290A70, text16_read_color, {
    const uint32_t text = ctx.r3.u32, next = ctx.r4.u32, out = ctx.r5.u32, countOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    return ReadColor(ctx, base, text, next, out, countOut, 2, hex_char16_add, frame.Address(0));
})

// Tells which part of a way has been done after some steps: it begins slowly, goes on evenly and ends slowly.
//   In:  r3 ease: {speed at the beginning, +4 speed in the middle, +8 how it gets faster, +12 how it gets slower, +16 how many steps it
//          gets faster, +18 how many it gets slower, +20 how many in all (2 bytes each), +22 (byte) all of this is known}
//        r4 step: which step
//   Out: f1 = from 0 to 1
// (name unconfirmed)
H3_REPLACE_DOUBLE(82290D70, ease_get_share, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ease = ctx.r3.u32, step = ctx.r4.u32;
    const double zero = Real(kZero), one = Real(kOne);
    if (Load8(ease + 22) == 0)
        return one;
    // The way has three parts. How many steps of each one are over? Not less than 0, and not more than it has
    const auto StepsOf = [](uint32_t done, uint32_t length) { return Single(double(std::min(std::max(int32_t(done), 0), int32_t(length)))); };
    const uint32_t beginLength = SignedShort(ease + 16), endLength = SignedShort(ease + 18), endBegins = SignedShort(ease + 20) - endLength;
    const double begin = StepsOf(step, beginLength), middle = StepsOf(step - beginLength, endBegins - beginLength);
    const double end = StepsOf(step - endBegins, endLength);
    // Distance = speed * time + how the speed changes * time * time. (In the middle it doesn't change, but the original adds that, too)
    const double speed = Real(ease + 4), beginChange = Single(Single(begin * begin) * Real(ease + 8));
    double share = Single(Single(end * end) * Real(ease + 12) + beginChange);
    share = Single(end * speed + share);
    share = Single(middle * speed + share);
    share = Single(begin * Real(ease) + share);
    share = Single(Single(middle * middle) * zero + share);
    // Rounding may lead a little beyond the end
    if (!(share > zero))
        return zero;
    return share < one ? share : one;
})

// Lets the camera of the scripts go to a point of the level within some steps.
//   In:  r3 point: the number of the point
//        r4 steps: how many steps
//        r5 object: what it hangs on, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82291370, camera_set_to_point, {
    const uint32_t point = ctx.r3.u32, steps = ctx.r4.u32, object = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t scenario = Load32(kScenario);
    // Is there such a point? 64 bytes for each: {flags, +2 kind, +4 name, +40 place, +52 turn}
    if (int16_t(point) < 0)
        return point;
    if (int16_t(point) >= int32_t(Load32(scenario + 1084)))
        return point;
    const uint32_t points = Load32(scenario + 1088);
    // Steps into seconds
    ctx.f1.f64 = Single(Single(double(int16_t(steps))) * Real(kOneStep));
    const uint32_t offset = Signed16(point) << 6;
    const uint32_t entry = offset + points;
    return Call(ctx, base, scripted_camera_move_to, SignedShort(entry + 2), entry + 40, entry + 52, 0u, point, object);
})

// Lets the camera of the scripts turn and move evenly to a point of the level.
//   In:  r3 point: the number of the point
//        r4 steps: how many steps
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82291630, camera_set_pan, {
    const uint32_t point = ctx.r3.u32, steps = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // Without any steps it jumps there
    if (int16_t(steps) > 0)
    {
        const uint32_t scenario = Load32(kScenario);
        const uint32_t points = Load32(scenario + 1088);
        // The camera of the scripts: {.., +1 in use, +2 kind: 2 it moves, .., +64 where to, +76 its turn there, +92 since when, +96 how it moves}
        Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 2);
        Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
        const uint32_t offset = Signed16(point) << 6;
        const uint32_t entry = offset + points;
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 64, Load32(entry + 40));
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 68, Load32(entry + 44));
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 72, Load32(entry + 48));
        ctx.f1.f64 = Real(entry + 52);
        ctx.f2.f64 = Real(entry + 56);
        ctx.f3.f64 = Real(entry + 60);
        // The turn is kept as a quaternion: three angles become a matrix, and that a quaternion
        Call(ctx, base, matrix4x3_from_angles, frame.Address(64));
        Store32(frame.Address(16), Load32(frame.Address(68)));
        Store32(frame.Address(20), Load32(frame.Address(72)));
        Store32(frame.Address(24), Load32(frame.Address(76)));
        Store32(frame.Address(40), Load32(frame.Address(92)));
        Store32(frame.Address(44), Load32(frame.Address(96)));
        Store32(frame.Address(48), Load32(frame.Address(100)));
        Store32(frame.Address(28), Load32(frame.Address(80)));
        Store32(frame.Address(32), Load32(frame.Address(84)));
        Store32(frame.Address(36), Load32(frame.Address(88)));
        Call(ctx, base, matrix3x3_to_quaternion, frame.Address(16), TlsSlot(ctx, tls::kScriptedCamera) + 76);
        const double one = Real(kOne);
        const double zero = Real(kZero);
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 92, Load32(TlsSlot(ctx, kGameTime) + 12));
        // Evenly: no time for speeding up or slowing down
        ctx.f1.f64 = Single(Single(double(int16_t(steps))) * Real(kOneStep));
        ctx.f2.f64 = zero;
        ctx.f3.f64 = zero;
        ctx.f4.f64 = one;
        ctx.f5.f64 = one;
        return Call(ctx, base, camera_pan_prepare, TlsSlot(ctx, tls::kScriptedCamera) + 96);
    }
    return Call(ctx, base, camera_set_to_point, point, steps, kNone);
})

// Puts the camera of the scripts to one point of the level and lets it move to another one, slower at the beginning and the end.
//   In:  r3 from: the first point
//        r4 to: the second one
//        r5 steps: how many steps
//        r6 stepsIn: how many of them to speed up
//        r8 stepsOut: how many of them to slow down
//        f1 easeIn: which part of the time it takes to begin
//        f2 easeOut: the same for the end
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82291770, camera_pan, {
    const double easeOut = ctx.f2.f64;
    const double easeIn = ctx.f1.f64;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, steps = ctx.r5.u32, stepsIn = ctx.r6.u32, stepsOut = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // Jump to the first point
    Call(ctx, base, camera_set_to_point, from, 0u, kNone);
    Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 2);
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
    // Steps into seconds
    const double stepTime = Real(kOneStep);
    ctx.f1.f64 = Single(Single(double(int16_t(steps))) * stepTime);
    ctx.f2.f64 = Single(Single(double(int16_t(stepsIn))) * stepTime);
    ctx.f3.f64 = Single(Single(double(int16_t(stepsOut))) * stepTime);
    ctx.f4.f64 = easeIn;
    ctx.f5.f64 = easeOut;
    const uint32_t isEased = Call(ctx, base, camera_pan_prepare, TlsSlot(ctx, tls::kScriptedCamera) + 96);
    if (True(isEased))
    {
        // The second point: {flags, +2 kind, +4 name, +40 place, +52 turn}, 64 bytes each
        const uint32_t scenario = Load32(kScenario);
        const uint32_t points = Load32(scenario + 1088);
        Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 2);
        Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
        const uint32_t offset = Signed16(to) << 6;
        const uint32_t entry = offset + points;
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 64, Load32(entry + 40));
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 68, Load32(entry + 44));
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 72, Load32(entry + 48));
        ctx.f1.f64 = Real(entry + 52);
        ctx.f2.f64 = Real(entry + 56);
        ctx.f3.f64 = Real(entry + 60);
        Call(ctx, base, matrix4x3_from_angles, frame.Address(32));
        const uint32_t turned = Call(ctx, base, matrix3x3_to_quaternion, frame.Address(36), TlsSlot(ctx, tls::kScriptedCamera) + 76);
        // It begins now
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 92, Load32(TlsSlot(ctx, kGameTime) + 12));
        return turned;
    }
    // The times don't fit together: then evenly
    return Call(ctx, base, camera_set_pan, to, steps);
})

// Gives the place of the first part of an object.
//   In:  r3 the object
//        r4 out: gets the place, 52 bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822918D0, object_get_first_node_place, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isThere = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    // +316 says where the places of its parts begin
    if (isThere != 0)
    {
        const uint32_t objectData = Data(ctx, object);
        return Call(ctx, base, memory_copy, out, SignedShort(objectData + 316) + objectData, 52u);
    }
    return Call(ctx, base, memory_copy, out, kNoPlace, 52u);
})

// Lets the angle of the camera change to another one within some steps; an angle that makes no sense is thrown away.
//   In:  r3 first: given back
//        r4 steps: how many steps
//        f1 angle: the angle that is wished
// (name unconfirmed)
H3_REPLACE_INT(82291948, camera_set_field_of_view, {
    constexpr uint32_t kDegree = 0x82024FD4;
    const double angle = ctx.f1.f64;
    const uint32_t first = ctx.r3.u32, steps = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double zero = Real(kZero);
    // {.., +4 how long it runs, +8 how long it takes, +12 from which angle, +16 to which one}
    if (Real(TlsSlot(ctx, tls::kScriptedCamera) + 12) == zero)
        StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 12, Real(kUsualAngle));
    // Begin with the angle that it has now, also in the middle of another change
    Call(ctx, base, scripted_field_of_view_get);
    const double angleNow = ctx.f1.f64;
    const double factor = Real(kDegree);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 12, angleNow);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 4, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 8, Single(Single(double(int16_t(steps))) * Real(kOneStep)));
    const double wished = Single(angle * factor);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 16, wished);
    // A number that is none, or an angle that is too small or too large: no change at all
    if (!((RealAsWord(wished) & 0x7F800000) == 0x7F800000 || wished < Real(kNarrowest) || wished > Real(kWidest)))
        return first;
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 4, 0);
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 8, 0);
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 12, 0);
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 16, 0);
    return first;
})

// Takes a piece of the game state for the camera of the scripts.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82293278, scripted_camera_take_state, {
    constexpr uint32_t kGameStateSetScriptedCameraGlobals = 0x82290ED0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kScriptedCamera, kGameStateSetScriptedCameraGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82293318, scripted_camera_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, scripted_camera_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82293330, scripted_camera_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kScriptedCamera + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Tells whether the camera belongs to somebody: it isn't flying freely (2) and doesn't stand still (5).
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82293980, director_camera_follows_somebody, {
    const uint32_t director = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t camera = director + 4;
    // The camera itself tells its kind. director_set_camera lists them all
    const uint32_t kind = CallIndirect(ctx, base, Load32(Load32(director + 4)), camera);
    if (kind == 2)
        return 0;
    const uint32_t kindToo = CallIndirect(ctx, base, Load32(Load32(director + 4)), camera);
    if (kindToo != 5)
        return 1;
    return 0;
})

// Calls the function of its kind.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822939F0, director_call_third_function, {
    const uint32_t director = ctx.r3.u32;
    return CallMethod(ctx, base, director, 8);
})

// Tells whether the player sees through their own eyes.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82293A00, director_shows_own_view, {
    const uint32_t director = ctx.r3.u32;
    return uint32_t(Load8(director + 336));
})

// Lets a user have the camera that was chosen for them: with a player, or free.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82293A08, director_change_camera, {
    const uint32_t director = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, director_set_camera, director, Load32(kCameraKinds + (Load32(director + 332) << 2)), 0u, 0u);
    const uint32_t kind = CallMethod(ctx, base, director + 4, 0);
    // 2: it flies freely
    if (kind == 2)
    {
        Store8(director + 336, 1);
        Store32(director + 52, Load32(director + 52) & 0xFFFFFFFB);
        return kind;
    }
    Store8(director + 336, 0);
    return kind;
})

// Lets the camera of a film follow the next player.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82294150, film_camera_next_player, {
    const uint32_t director = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), kNone);
    const uint32_t nextPlayer = Call(ctx, base, director_find_next_player, kNone, kNone, kNone, 1u, 0u, 1u, 0u, frame.Address(0));
    // Nobody else is there
    if (nextPlayer == kNone)
        return nextPlayer;
    Call(ctx, base, observer_set_player, director, nextPlayer);
    return CallMethod(ctx, base, director + 4, 16, Load32(frame.Address(0)));
})

// Checks where the free camera of a film is: outside of the level or in a part that isn't loaded it is moved back.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82294AF0, film_camera_check_place, {
    const uint32_t director = ctx.r3.u32;
    constexpr uint32_t kCampaign = 1, kCharacterType = 0;
    // parts of the level where a set of zones is loaded; one bit for each in kPlayersGlobals
    constexpr uint32_t kZones = 350, kZoneSize = 8, kSwitchedOff = 164;
    constexpr uint32_t kIsNoBody = 1 << 4;                               // bit of a character (+1096)
    constexpr uint32_t kModeFree = 5, kJumps = 1 << 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    // Only in a film, and only when it is known where the camera is
    if (!True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    const uint32_t view = TlsSlot(ctx, tls::kObservers) + Load32(director + 320) * kViewSize;
    if (Load8(view + 268) == 0)
        return ctx.r3.u32;
    const uint32_t place = frame.Address(0), walk = frame.Address(16), cluster = frame.Address(32);
    Copy(place, view + 272, 12);
    // Is it inside of the level?
    Call(ctx, base, cluster_reference_from_point, cluster, place);
    const bool isInCluster = Load8(cluster) != kNoCluster, isInside = True(Call(ctx, base, scenario_check_all_definitions, place));
    // In the campaign some parts of the level aren't loaded: the camera must not go there
    bool isForbidden = false;
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign && isInCluster)
    {
        Call(ctx, base, players_get_visible_clusters, frame.Address(48), 0u);
        const uint32_t loaded = Load32(kZoneSet), scenario = Load32(kScenario);
        for (uint32_t i = 0; loaded != kNone && !isForbidden && int32_t(i) < int32_t(Load32(scenario + 632)); ++i)
        {
            const uint32_t bits = i < kZones ? Load32(TlsSlot(ctx, tls::kPlayersGlobals) + kSwitchedOff + i / 32 * 4) : kNone;
            if ((bits & ShiftBit(i % 32)) != 0)
                continue;
            // {.., +4 its volume, +6 which set is loaded there}, 2 bytes each
            const uint32_t zone = Load32(scenario + 636) + i * kZoneSize, set = SignedShort(zone + 6);
            if (set != kNone && set != loaded)
                isForbidden = True(Call(ctx, base, marker_volume_contains_point, SignedShort(zone + 4), place));
        }
    }
    if (isInCluster && isInside && !isForbidden)
        return ctx.r3.u32;

    // It is at a forbidden place: look for the nearest player, alive or dead
    const Vector camera = ReadVector(place);
    double nearestSquare = Real(kLargest);
    uint32_t nearest = kNone;
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, walk + 4);
        Store32(walk, player);
        if (player == 0)
            break;
        const uint32_t unit = Load32(player + 40) != kNone ? Load32(player + 40) : Load32(player + 44);
        if (unit == kNone)
            continue;
        const uint32_t data = Data(ctx, unit);
        if (Load8(ObjectEntry(ctx, unit) + 3) == kCharacterType && (Load16(data + 1096) & kIsNoBody) != 0)
            continue;
        // How far is the middle of their body from the camera?
        Copy(place, data + 32, 12);
        const Vector body = ReadVector(place);
        const double dx = Single(camera.x - body.x), dy = Single(camera.y - body.y), dz = Single(camera.z - body.z);
        const double square = Single(dy * dy + Single(dz * dz + Single(dx * dx)));
        if (nearest == kNone || square < nearestSquare)
        {
            nearest = unit;
            nearestSquare = square;
        }
    }
    if (nearest == kNone)
        return ctx.r3.u32;
    // Put the camera behind them, and let it jump there
    const uint32_t direction = frame.Address(16), freeCamera = director + 4;
    Call(ctx, base, camera_place_behind_vehicle, nearest, place, direction);
    CallMethod(ctx, base, freeCamera, kSetPlace, place);
    CallMethod(ctx, base, freeCamera, kSetDirection, direction);
    ctx.f1.f64 = Real(kZero);
    CallMethod(ctx, base, freeCamera, kSetLast);
    Store32(director + 16, kModeFree);
    Store32(director + 12, Load32(director + 12) | kJumps);
    return ctx.r3.u32;
})

// Works out where a camera behind an object stands and where it looks. If the object is something that a player sits in, the whole vehicle counts.
//   In:  r3 the object
//        r4 positionOut: gets the place
//        r5 forwardOut: gets where it looks
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82294E40, camera_place_behind_vehicle, {
    const uint32_t object = ctx.r3.u32, positionOut = ctx.r4.u32, forwardOut = ctx.r5.u32;
    constexpr uint32_t kFlatter = 0x82022518, kFarthest = 0x82022850, kShortest = 0x8202490C;  // 0.3, 10, 0.0001
    constexpr uint32_t kUpwards = 0x8203AAE4;                                                  // the direction (0, 0, 1)
    constexpr uint32_t kCharacterType = 0, kLooksTo = 460;                                      // in a character's data: where its head looks
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t cluster = frame.Address(0), look = frame.Address(8), place = frame.Address(24);
    // Where does it look? In its data at +316: where its bones are {how large, +4 forward, .., +40 the place} for each; the first one is the body
    const uint32_t outermost = Outermost(ctx, object), data = Data(ctx, outermost), body = data + SignedShort(data + 316);
    const double size = Real(data + 44);
    Copy(look, body + 4, 12);
    if (Load8(ObjectEntry(ctx, outermost) + 3) == kCharacterType)
        Copy(look, data + kLooksTo, 12);
    // Look a little less up and down, and give the direction a length of 1
    StoreFloat(look + 8, Single(Real(look + 8) * Real(kFlatter)));
    Call(ctx, base, vector3d_normalize, look);
    // The camera stands behind it and above it, as far away as it is big
    const Vector ahead = ReadVector(look);
    Vector away = { -ahead.x, -ahead.y, Single(Real(kOne) - ahead.z) };
    const double length = Single(std::sqrt(Single(away.x * away.x + Single(away.z * away.z + Single(away.y * away.y)))));
    if (length > Real(kShortest))
    {
        const double scale = Single(size / length);
        away = { Single(away.x * scale), Single(away.y * scale), Single(away.z * scale) };
    }
    else
    {
        // It looks straight up: go up
        Copy(place, kUpwards, 12);
        away = ReadVector(place);
    }
    const Vector middle = ReadVector(body + 40);
    WriteVector(place, { Single(middle.x + away.x), Single(middle.y + away.y), Single(middle.z + away.z) });
    // The invisible walls for cameras push it away
    ctx.f1.f64 = Real(kCameraRadius);
    ctx.f2.f64 = Real(kFarthest);
    Call(ctx, base, point_push_out_of_camera_walls, place);
    // If it is outside of the level now, rather take the middle of the thing
    const uint32_t left = Call(ctx, base, cluster_reference_from_point, cluster, place);
    Copy(positionOut, Load8(cluster) == kNoCluster ? body + 40 : place, 12);
    Copy(forwardOut, look, 12);
    return left;
})

// Makes what chooses the camera while playing: it begins at the stored camera, or where the level says.
//   In:  r3 director: what chooses the camera of a user
//        r4 the user
// (name unconfirmed)
H3_REPLACE_INT(82295130, game_director_construct, {
    const uint32_t director = ctx.r3.u32, user = ctx.r4.u32;
    constexpr uint32_t kAhead = 0x8203AACC;                                        // the direction (1, 0, 0)
    constexpr uint32_t kGameDirectorFunctions = 0x82040E58;
    constexpr uint32_t kStoredPlace = 0x828C4284, kStoredAngles = 0x828C4290;  // see kIsStored
    constexpr uint32_t kUsers = 4, kLooksAtNothing = 2;                          // the second: a kind of camera
    constexpr uint32_t kIsNew = 1 << 1, kGlides = 1 << 2;                        // bits of a director
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // First what every director has; then a camera that looks at nothing
    Call(ctx, base, state_widget_create, director, user);
    Store32(director, kGameDirectorFunctions);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, director_set_camera, director, kLooksAtNothing, 0u, 0u);
    const uint32_t direction = frame.Address(0), camera = director + 4;
    Copy(direction, kAhead, 12);
    // The first user with a player at this console
    uint32_t first = 0;
    while (first < kUsers && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + first * 4) == kNone)
        ++first;
    if (first == kUsers)
        first = kNone;
    if (Load32(director + 320) == first && Load8(kIsStored) != 0)
    {
        // There is a place for their camera from before: take it
        Call(ctx, base, vector3d_from_angles, direction, kStoredAngles);
        CallMethod(ctx, base, camera, kSetPlace, kStoredPlace);
        Store8(kIsStored, 0);
    }
    else
    {
        // Else the first place that the level names for the beginning {the place, +12 the angle}
        const uint32_t scenario = Load32(kScenario), start = Load32(scenario + 596) != 0 ? Load32(scenario + 600) : 0;
        if (start != 0)
        {
            ctx.f1.f64 = Real(start + 12);
            Call(ctx, base, vector_from_angle, direction);
            CallMethod(ctx, base, camera, kSetPlace, start);
        }
    }
    CallMethod(ctx, base, camera, kSetDirection, direction);
    // It is new, and must not glide there
    Store32(director + 52, (Load32(director + 52) | kIsNew) & ~kGlides);
    Store8(director + 336, 0);
    Store8(director + 337, 0);
    Store32(director + 332, kNone);
    return director;
})

// Hands on to another function.
//   In:  r3 director: what chooses the camera of a user
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822952B0, director_call_8212ac98, {
    const uint32_t director = ctx.r3.u32;
    return Call(ctx, base, director_update_camera, director);
})

// Tells the camera that an object is gone.
//   In:  r3 director: what chooses the camera of a user
//        r4 the object
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822952B8, director_forget_object, {
    const uint32_t director = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t done = CallMethod(ctx, base, director + 4, 48);
    // Was it also the one that was chosen for watching?
    if (Load32(director + 332) != object)
        return done;
    Store32(director + 332, kNone);
    return done;
})

// Prepares the camera for a player who has died: it stands still and looks up.
//   In:  r3 the camera
//        r4 the object
// (name unconfirmed)
H3_REPLACE_INT(82295A98, dead_camera_construct, {
    constexpr uint32_t kZeroVectorY = 0x8203AA94, kZeroVectorZ = 0x8203AA98;
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +4 object, .., +16 a direction, +28 a place, +40 the body, +44 four marks, +48 ..}
    Store32(camera + 4, object);
    Store32(camera + 40, object);
    const double zero = Real(kZero);
    const double one = Real(kOne);
    StoreFloat(camera + 20, zero);
    Store8(camera + 44, 0);
    StoreFloat(camera + 16, zero);
    Store8(camera + 45, 0);
    StoreFloat(camera + 24, one);
    Store8(camera + 46, 0);
    Store16(camera + 48, 0);
    Store16(camera + 50, kNone);
    Store8(camera + 47, 0);
    // No place is known yet
    Store32(camera + 28, Load32(kZeroVector));
    Store32(camera + 32, Load32(kZeroVectorY));
    Store32(camera + 36, Load32(kZeroVectorZ));
    return ctx.r3.u32;
})

// Sets where a camera looks.
//   In:  r3 the camera
//        r4 forward: the direction
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82296408, orbiting_camera_set_direction, {
    const uint32_t camera = ctx.r3.u32, forward = ctx.r4.u32;
    return Call(ctx, base, vector3d_to_angles, camera + 16, forward);
})

// Sets the first mark of a camera.
//   In:  r3 the camera
//        r4 isOn: 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82296410, orbiting_camera_set_mark_1, {
    const uint32_t camera = ctx.r3.u32, isOn = ctx.r4.u32;
    Store8(camera + 32, isOn);
    return ctx.r3.u32;
})

// Sets the second mark of a camera.
//   In:  r3 the camera
//        r4 isOn: 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82296418, orbiting_camera_set_mark_2, {
    const uint32_t camera = ctx.r3.u32, isOn = ctx.r4.u32;
    Store8(camera + 33, isOn);
    return ctx.r3.u32;
})

// Brings the turn of a camera between 0 and a whole turn, and doesn't let it look further up or down than allowed.
//   In:  r3 angles: {turn, up and down}
// (name unconfirmed)
H3_REPLACE_INT(82296420, camera_angles_make_valid, {
    constexpr uint32_t kWholeTurn = 0x820249C8;  // 6.2831855
    const uint32_t angles = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    const double whole = Real(kWholeTurn);
    // Below 0: whole turns are added
    if (Real(angles) < zero)
    {
        while (true)
        {
            const double turn = Real(angles);
            const double turnUp = Single(turn + whole);
            StoreFloat(angles, turnUp);
            if (!(turnUp < zero))
                break;
        }
    }
    // More than a whole turn: whole turns are taken away
    if (Real(angles) > whole)
    {
        while (true)
        {
            const double turnToo = Real(angles);
            const double turnDown = Single(turnToo - whole);
            StoreFloat(angles, turnDown);
            if (!(turnDown > whole))
                break;
        }
    }
    // Up and down it can't go around
    const double lowest = Real(kLowest);
    if (Real(angles + 4) < lowest)
        StoreFloat(angles + 4, lowest);
    const double highest = Real(kHighest);
    if (!(Real(angles + 4) > highest))
        return ctx.r3.u32;
    StoreFloat(angles + 4, highest);
    return ctx.r3.u32;
})

// Lets a camera go around an object: first it looks the same way as the object.
//   In:  r3 the camera
//        r4 the object
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82296900, orbiting_camera_set_object, {
    constexpr uint32_t kAhead = 0x8203AACC;
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(camera + 4, object);
    uint32_t forward = 0;
    // Nothing to look at: straight ahead
    if (object == kNone)
        forward = kAhead;
    // Characters, vehicles and creatures (kinds 0, 1, 12) look where they aim (+424)
    else if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 0x1003) == 0)
    {
        Call(ctx, base, object_get_orientation, object, frame.Address(0), 0u);
        forward = frame.Address(0);
    }
    else
    {
        const uint32_t unitData = Data(ctx, object);
        Store32(frame.Address(0), Load32(unitData + 424));
        const uint32_t z = Load32(unitData + 432);
        Store32(frame.Address(4), Load32(unitData + 428));
        Store32(frame.Address(8), z);
        forward = frame.Address(0);
    }
    return Call(ctx, base, vector3d_to_angles, camera + 16, forward);
})

// Sets where a free camera looks.
//   In:  r3 the camera
//        r4 forward: the direction
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822969B8, flying_camera_set_direction, {
    const uint32_t camera = ctx.r3.u32, forward = ctx.r4.u32;
    return Call(ctx, base, vector3d_to_angles, camera + 28, forward);
})

// Sets how far a free camera is tilted.
//   In:  r3 the camera
// (name unconfirmed)
H3_REPLACE_INT(822969C0, flying_camera_set_roll, {
    const double fraction1 = ctx.f1.f64;
    const uint32_t camera = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(camera + 36, fraction1);
    return ctx.r3.u32;
})

// Sets or clears a mark of a free camera.
//   In:  r3 the camera
//        r4 isOn: 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822969C8, flying_camera_set_mark_8, {
    const uint32_t camera = ctx.r3.u32, isOn = ctx.r4.u32;
    const uint32_t marks = Load32(camera + 48);
    if (True(isOn))
    {
        Store32(camera + 48, marks | 8);
        return ctx.r3.u32;
    }
    Store32(camera + 48, marks & 0xFFFFFFF7);
    return ctx.r3.u32;
})

// Sets or clears another mark of a free camera.
//   In:  r3 the camera
//        r4 isOn: 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822969F0, flying_camera_set_mark_16, {
    const uint32_t camera = ctx.r3.u32, isOn = ctx.r4.u32;
    const uint32_t marks = Load32(camera + 48);
    if (True(isOn))
    {
        Store32(camera + 48, marks | 16);
        return ctx.r3.u32;
    }
    Store32(camera + 48, marks & 0xFFFFFFEF);
    return ctx.r3.u32;
})

// Prepares a free camera: it begins where the user's last camera was.
//   In:  r3 the camera
//        r4 the user
// (name unconfirmed)
H3_REPLACE_INT(82296A18, flying_camera_construct, {
    constexpr uint32_t kFlyingCameraFunctions = 0x82040EE4;
    const uint32_t camera = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Store32(camera, kFlyingCameraFunctions);
    Store32(camera + 8, 0);
    Store32(camera + 4, kNone);
    Store32(camera + 12, 0);
    // {.., +16 where it is, +28 its angles, +36 and more: how it is moving, +48 bits}
    const uint32_t last = Call(ctx, base, player_mapping_get_appearance, user);
    const double zero = Real(kZero);
    // There was no camera before
    if (last == 0)
    {
        StoreFloat(camera + 24, zero);
        StoreFloat(camera + 20, zero);
        StoreFloat(camera + 16, zero);
        StoreFloat(camera + 32, zero);
        StoreFloat(camera + 28, zero);
    }
    else
    {
        Store32(camera + 16, Load32(last));
        Store32(camera + 20, Load32(last + 4));
        Store32(camera + 24, Load32(last + 8));
        Call(ctx, base, vector3d_to_angles, camera + 28, last + 40);
    }
    // It isn't moving yet
    StoreFloat(camera + 36, zero);
    // Three bits get set (4, 8, 16); the original stores each step
    Store32(camera + 48, 0);
    Store32(camera + 48, 0);
    Store32(camera + 48, 0);
    Store32(camera + 48, 4);
    Store32(camera + 48, 12);
    Store32(camera + 48, 28);
    Store32(camera + 48, 28);
    StoreFloat(camera + 40, zero);
    StoreFloat(camera + 44, zero);
    return camera;
})

// Lets a camera see through the eyes of an object.
//   In:  r3 the camera
//        r4 the object
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82297628, first_person_camera_set_object, {
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(camera + 4, object);
    if (object == kNone)
        return object;
    // Only characters, vehicles and creatures (kinds 0, 1, 12) have eyes
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 0x1003) == 0)
        return object;
    Call(ctx, base, following_camera_get_place, object, camera + 16, frame.Address(0));
    return Call(ctx, base, vector3d_to_angles, camera + 28, frame.Address(0));
})

// Forgets an object that is gone.
//   In:  r3 the camera
//        r4 the object
// (name unconfirmed)
H3_REPLACE_INT(82297D28, scripted_camera_forget_object, {
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    if (Load32(camera + 48) != object)
        return ctx.r3.u32;
    Store32(camera + 48, kNone);
    return ctx.r3.u32;
})

// Forgets an object that is gone.
//   In:  r3 the camera
//        r4 the object
// (name unconfirmed)
H3_REPLACE_INT(82297D40, following_camera_forget_object, {
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    if (Load32(camera + 4) == object)
        Store32(camera + 4, kNone);
    if (Load32(camera + 52) != object)
        return ctx.r3.u32;
    Store32(camera + 52, kNone);
    return ctx.r3.u32;
})

// Sets where a still camera stands.
//   In:  r3 the camera
//        r4 position: the place
// (name unconfirmed)
H3_REPLACE_INT(82297D68, static_camera_set_position, {
    const uint32_t camera = ctx.r3.u32, position = ctx.r4.u32;
    Store32(camera + 16, Load32(position));
    Store32(camera + 20, Load32(position + 4));
    Store32(camera + 24, Load32(position + 8));
    return ctx.r3.u32;
})

// Sets where a still camera looks.
//   In:  r3 the camera
//        r4 forward: the direction
// (name unconfirmed)
H3_REPLACE_INT(82297D88, static_camera_set_direction, {
    const uint32_t camera = ctx.r3.u32, forward = ctx.r4.u32;
    Store32(camera + 28, Load32(forward));
    Store32(camera + 32, Load32(forward + 4));
    Store32(camera + 36, Load32(forward + 8));
    return ctx.r3.u32;
})

// Gives where a still camera stands and looks.
//   In:  r3 the camera
//        r6 out: gets it
// (name unconfirmed)
H3_REPLACE_INT(82297DA8, static_camera_update, {
    const uint32_t camera = ctx.r3.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    // Where it is; no distance behind that place
    Store32(out + 4, Load32(camera + 16));
    Store32(out + 8, Load32(camera + 20));
    const uint32_t z = Load32(camera + 24);
    StoreFloat(out + 36, zero);
    Store32(out + 12, z);
    // Where it looks, what is up, and how wide it looks
    Store32(out + 44, Load32(camera + 28));
    Store32(out + 48, Load32(camera + 32));
    Store32(out + 52, Load32(camera + 36));
    Store32(out + 56, Load32(camera + 40));
    Store32(out + 60, Load32(camera + 44));
    Store32(out + 64, Load32(camera + 48));
    StoreFloat(out + 40, Real(camera + 52));
    Store32(out, 1);
    return ctx.r3.u32;
})

// Tells which object a stored camera follows.
//   In:  r3 the camera
//   Out: r3 = the object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82297E48, film_camera_get_object, {
    const uint32_t camera = ctx.r3.u32;
    // It looks through somebody's eyes: then ask that camera, which lies at +20. Function 3 of a camera tells which object it follows
    if (Load8(camera + 16) != 0)
        return CallMethod(ctx, base, camera + 20, 12);
    // Otherwise the one that it shows from outside
    return Load32(camera + 4);
})

// One step of the camera that was stored in a film: through a player's eyes, or free in the level.
//   In:  r3 the camera
//        r4 the user
//        r6 out: gets where it stands and looks
//        f1 stepTime: how long the step is
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82297E78, film_camera_update, {
    const uint32_t camera = ctx.r3.u32, user = ctx.r4.u32, out = ctx.r6.u32;
    const double stepTime = ctx.f1.f64;
    constexpr uint32_t kDegree = 0x82024FD4;                      // how much one degree is as an angle
    constexpr uint32_t kFilmCameraPlayer = 0x8295E5D8;            // in kFilmCamera: which player it looks at
    constexpr uint32_t kIsNoted = 1 << 0, kHasLeft = 1 << 1;      // bits of the film's camera, and of a player
    constexpr uint32_t kFromInside = 1, kFromOutside = 2;         // how it was seen
    constexpr uint32_t kShowsEyes = 16, kIsZoomed = 17;           // in this camera (bytes): what it did in the last step
    constexpr uint32_t kPlayerCamera = 20, kFollow = 16, kUpdate = 8;  // the camera in it that looks out of somebody's eyes, and two of its functions
    constexpr uint32_t kWhatIsKnown = 2049;                       // bits for the parts of the answer that are filled in
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    uint32_t left = camera, isZoomed = 0;
    if ((Load32(kFilmCameraBits) & kIsNoted) != 0)
    {
        // What the film has noted {how it is seen, +4 which player, +8 where the camera is, +20 where it looks to, +32 (byte) 1 with the zoom}
        const uint32_t note = frame.Address(0);
        Copy(note, kFilmCamera, 36);
        // Look for the player: {.., +36 how large an entry is, .., +56 how many, .., +68 the entries}
        uint32_t object = kNone;
        const uint32_t place = Load32(kFilmCameraPlayer), players = TlsSlot(ctx, kPlayers);
        if (Load32(kFilmCamera) != 0 && int32_t(place) >= 0 && int32_t(place) < int32_t(Load32(players + 56)))
            if (const uint32_t player = Load32(players + 68) + Load32(players + 36) * place; Load16(player) != 0
                && (Load32(player + 4) & kHasLeft) == 0)
            {
                // This user sees the game as that player now. A handle has the entry's number in the upper half, and the place in the lower one
                left = Call(ctx, base, controller_set_player, user, uint32_t(Load16(player)) << 16 | place);
                object = Load32(player + 40);
            }
        const uint32_t kind = Load32(note);
        if (kind == kFromInside)
        {
            // Out of their eyes: another camera does that
            CallMethod(ctx, base, camera + kPlayerCamera, kFollow, object);
            ctx.f1.f64 = stepTime;
            left = CallMethod(ctx, base, camera + kPlayerCamera, kUpdate, user, 0u, out);
            Store8(camera + kIsZoomed, 0);
            Store8(camera + kShowsEyes, 1);
            return left;
        }
        if (kind == kFromOutside)
        {
            // Put the camera at the same place {.., +4 the object, .., +52 its place, +64 where it looks to}
            Store32(camera + 4, object);
            Copy(camera + 52, note + 8, 24);
            // The answer {which parts are known, +4 the place, .., +40 how wide it sees, +44 where it looks to, +56 what is up, .., +148 how smooth
            // it
            // moves, .., +188 (byte) 1 if the next number counts, .., +208 how long the change of the zoom takes}
            Copy(out + 4, camera + 52, 12);
            Copy(out + 44, camera + 64, 12);
            left = Call(ctx, base, vector3d_up_perpendicular, out + 44, out + 56);
            // With the zoom the picture shows a smaller angle
            isZoomed = Load8(note + 32);
            StoreFloat(out + 40, isZoomed == 0 ? Real(kUsualAngle) : Single(Real(kCameraZoomAngle) * Real(kDegree)));
            if (Load8(camera + kIsZoomed) != isZoomed)
            {
                StoreFloat(out + 208, Real(kCameraZoomTime));
                Store8(out + 188, 1);
            }
            StoreFloat(out + 148, Real(object == kNone ? kOneStep : kZero));
            Store32(out, kWhatIsKnown);
        }
    }
    Store8(camera + kShowsEyes, 0);
    Store8(camera + kIsZoomed, isZoomed);
    return left;
})

// Forgets an object that is gone.
//   In:  r3 the camera
//        r4 the object
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822980F0, film_camera_forget_object, {
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The camera for somebody's eyes, which lies at +20, has an object of its own
    const uint32_t playerCamera = camera + 20;
    const uint32_t objectNow = CallIndirect(ctx, base, Load32(Load32(camera + 20) + 12), playerCamera);
    uint32_t out = objectNow;
    if (objectNow == object)
        out = CallIndirect(ctx, base, Load32(Load32(camera + 20) + 16), playerCamera, kNone);
    // And the one that it shows from outside
    if (Load32(camera + 4) != object)
        return out;
    Store32(camera + 4, kNone);
    return out;
})

// Takes the settings of the cameras from the game's tag; those that were changed by hand stay.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82298158, camera_settings_initialize_for_new_map, {
    constexpr uint32_t kFallingCameraTime = 0x828C42BC, kFollowCameraHeight = 0x828C4310, kFilmFastest = 0x828C431C, kFilmFadeOutTime = 0x828C4320,
        kEnterVehicleTime = 0x828C4328,
        kExitVehicleTime = 0x828C432C, kLastFovScale = 0x8319A9C0, kLastTurnAround = 0x8319A9C4, kLastTurnUp = 0x8319A9C8,
            kLastSpeedAhead = 0x8319A9CC, kLastSpeedAside = 0x8319A9D0,
        kLastSpeedUp = 0x8319A9D4, kLastDeadTime = 0x8319A9D8, kLastFallingTime = 0x8319A9DC, kLastDeadFirstDistance = 0x8319A9E0,
            kLastDeadDistance = 0x8319A9E4, kLastDeadHeight = 0x8319A9E8,
        kLastDeadHighest = 0x8319A9EC, kLastDeadDelay = 0x8319A9F0, kLastDeadSeconds = 0x8319A9F4, kLastDeadBodyFast = 0x8319A9F8,
            kLastFaster = 0x8319A9FC, kLastFasterTime = 0x8319AA00,
        kLastFasterCurve = 0x8319AA04, kLastZoomAngle = 0x8319AA08, kLastZoomTurn = 0x8319AA0C, kLastRadius = 0x8319AA10, kLastDelay = 0x8319AA14,
            kLastZoomTime = 0x8319AA18,
        kLastRiseTime = 0x8319AA1C, kLastFollowNearest = 0x8319AA24, kLastFollowFarthest = 0x8319AA28, kLastFollowDelay = 0x8319AA2C,
            kLastFollowHeight = 0x8319AA30, kLastFollowMinElevation = 0x8319AA34,
        kLastFollowMaxElevation = 0x8319AA38, kLastFilmFastest = 0x8319AA3C, kLastFilmFadeOutTime = 0x8319AA40, kLastFilmFadeInTime = 0x8319AA44,
            kLastEnterVehicleTime = 0x8319AA48, kLastExitVehicleTime = 0x8319AA4C,
        kIsCopied = 0x8319AA50;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The first time: keep the values as they are now
    const uint32_t isCopied = Load32(kIsCopied);
    if ((isCopied & 1) == 0)
    {
        Store32(kIsCopied, isCopied | 1);
        Call(ctx, base, memory_copy, kLastFovScale, kCameraFovScale, 144u);
    }
    // The settings of the cameras in the tag of the whole game: tags/generated/tag_host.h, camera_block
    const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 252);
    // Each one: only if it is still what the last level gave it. First the free camera
    if (Real(kCameraFovScale) == Real(kLastFovScale))
        StoreFloat(kCameraFovScale, Real(settings + 16));
    if (Real(kCameraTurnAround) == Real(kLastTurnAround))
        StoreFloat(kCameraTurnAround, Real(settings + 20));
    if (Real(kCameraTurnUp) == Real(kLastTurnUp))
        StoreFloat(kCameraTurnUp, Real(settings + 24));
    if (Real(kCameraSpeedAhead) == Real(kLastSpeedAhead))
        StoreFloat(kCameraSpeedAhead, Real(settings + 28));
    if (Real(kCameraSpeedAside) == Real(kLastSpeedAside))
        StoreFloat(kCameraSpeedAside, Real(settings + 32));
    if (Real(kCameraSpeedUp) == Real(kLastSpeedUp))
        StoreFloat(kCameraSpeedUp, Real(settings + 36));
    // The camera on a dead player
    if (Real(kDeadCameraTime) == Real(kLastDeadTime))
        StoreFloat(kDeadCameraTime, Real(settings + 40));
    if (Real(kFallingCameraTime) == Real(kLastFallingTime))
        StoreFloat(kFallingCameraTime, Real(settings + 44));
    if (Real(kDeadCameraFirstDistance) == Real(kLastDeadFirstDistance))
        StoreFloat(kDeadCameraFirstDistance, Real(settings + 48));
    if (Real(kDeadCameraDistance) == Real(kLastDeadDistance))
        StoreFloat(kDeadCameraDistance, Real(settings + 52));
    if (Real(kDeadCameraHeight) == Real(kLastDeadHeight))
        StoreFloat(kDeadCameraHeight, Real(settings + 56));
    if (Real(kDeadCameraHighest) == Real(kLastDeadHighest))
        StoreFloat(kDeadCameraHighest, Real(settings + 60));
    if (Real(kDeadCameraDelay) == Real(kLastDeadDelay))
        StoreFloat(kDeadCameraDelay, Real(settings + 64));
    if (Real(kDeadCameraSeconds) == Real(kLastDeadSeconds))
        StoreFloat(kDeadCameraSeconds, Real(settings + 68));
    if (Real(kDeadBodyFast) == Real(kLastDeadBodyFast))
        StoreFloat(kDeadBodyFast, Real(settings + 72));
    // The free camera with the button for more speed
    if (Real(kCameraFaster) == Real(kLastFaster))
        StoreFloat(kCameraFaster, Real(settings + 76));
    if (Real(kCameraFasterTime) == Real(kLastFasterTime))
        StoreFloat(kCameraFasterTime, Real(settings + 80));
    const uint32_t waitBefore = SignedShort(kLastFasterCurve);
    uint32_t wait = uint32_t(Load16(kCameraFasterCurve));
    if (SignedShort(kCameraFasterCurve) == waitBefore)
    {
        const uint32_t waitNew = Load16(settings + 84);
        Store16(kCameraFasterCurve, waitNew);
        wait = waitNew;
    }
    // Its zoom, the room that it needs, and how quickly it moves
    if (Real(kCameraZoomAngle) == Real(kLastZoomAngle))
        StoreFloat(kCameraZoomAngle, Real(settings + 88));
    if (Real(kCameraZoomTurn) == Real(kLastZoomTurn))
        StoreFloat(kCameraZoomTurn, Real(settings + 92));
    if (Real(kCameraRadius) == Real(kLastRadius))
        StoreFloat(kCameraRadius, Real(settings + 96));
    if (Real(kCameraDelay) == Real(kLastDelay))
        StoreFloat(kCameraDelay, Real(settings + 100));
    if (Real(kCameraZoomTime) == Real(kLastZoomTime))
        StoreFloat(kCameraZoomTime, Real(settings + 104));
    if (Real(kCameraRiseTime) == Real(kLastRiseTime))
        StoreFloat(kCameraRiseTime, Real(settings + 108));
    // The same curve once more. The one for rising (+112) would belong here: it is never taken from the tag
    if (Signed16(wait) == waitBefore)
        Store16(kCameraFasterCurve, Load16(settings + 84));
    // The camera that circles around somebody
    if (Real(kFollowCameraNearest) == Real(kLastFollowNearest))
        StoreFloat(kFollowCameraNearest, Real(settings + 116));
    if (Real(kFollowCameraFarthest) == Real(kLastFollowFarthest))
        StoreFloat(kFollowCameraFarthest, Real(settings + 120));
    if (Real(kFollowCameraDelay) == Real(kLastFollowDelay))
        StoreFloat(kFollowCameraDelay, Real(settings + 124));
    if (Real(kFollowCameraHeight) == Real(kLastFollowHeight))
        StoreFloat(kFollowCameraHeight, Real(settings + 128));
    if (Real(kFollowCameraMinElevation) == Real(kLastFollowMinElevation))
        StoreFloat(kFollowCameraMinElevation, Real(settings + 132));
    if (Real(kFollowCameraMaxElevation) == Real(kLastFollowMaxElevation))
        StoreFloat(kFollowCameraMaxElevation, Real(settings + 136));
    // Films: how fast they play at most, and how they fade when somebody jumps back
    if (Real(kFilmFastest) == Real(kLastFilmFastest))
        StoreFloat(kFilmFastest, Real(settings + 140));
    if (Real(kFilmFadeInTime) == Real(kLastFilmFadeInTime))
        StoreFloat(kFilmFadeInTime, Real(settings + 148));
    if (Real(kFilmFadeOutTime) == Real(kLastFilmFadeOutTime))
        StoreFloat(kFilmFadeOutTime, Real(settings + 144));
    // How long the camera takes when somebody gets into a vehicle or out of it
    if (Real(kEnterVehicleTime) == Real(kLastEnterVehicleTime))
        StoreFloat(kEnterVehicleTime, Real(settings + 152));
    if (Real(kExitVehicleTime) == Real(kLastExitVehicleTime))
        StoreFloat(kExitVehicleTime, Real(settings + 156));
    // Remember what this level gives, to compare it with the next one
    const uint32_t newSettings = settings + 16;
    return Call(ctx, base, memory_copy, kLastFovScale, newSettings, 144u);
})

// Adds an edge of the level's shape to the things that a ball can hit, as a rounded rod, if it sticks out.
//   In:  r3 bsp: the shape of the level or of an object
//        r4 edge: which edge
//        r5 matrix: where the shape is and how it is turned (a matrix), or 0 if it doesn't move
//        r8 the object, or kNone
//        r9 piece: which piece of it
//        r10 part: the part of the level
//        r1 + 84 stackArgument84_: the list that it is added to
//        f1 height: how high the thing is that moves
//        f2 radius: how wide it is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82299268, collision_add_edge, {
    const uint32_t shape = ctx.r3.u32, edge = ctx.r4.u32, matrix = ctx.r5.u32, object = ctx.r8.u32, piece = ctx.r9.u32, part = ctx.r10.u32;
    const uint32_t out = Load32(ctx.r1.u32 + 84);
    const double height = ctx.f1.f64, radius = ctx.f2.f64;
    constexpr uint32_t kTiny = 0x8202490C, kTinyBelow = 0x8273A1C4;  // 0.0001 and -0.0001
    constexpr uint32_t kLeftover = 0x82740000;                       // what the original happens to leave in r3
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // The two surfaces that meet at this edge
    const uint32_t surfaces = Load32(shape + 64), edgeAt = Load32(shape + 76) + edge * kEdgeSize;
    const uint32_t number = SignedShort(edgeAt + 8), surface = surfaces + number * kSurfaceSize;
    const uint32_t plane1 = SignedShort(surface), plane2 = SignedShort(surfaces + SignedShort(edgeAt + 10) * kSurfaceSize);
    // Both in one plane: there is no edge to feel
    if (plane1 == plane2)
        return shape;
    // The way along the edge
    const uint32_t corners = Load32(shape + 88), planes = Load32(shape + 16), from = corners + Load16(edgeAt) * 16u, alongAt = frame.Address(32);
    const Vector begin = ReadVector(from), end = ReadVector(corners + Load16(edgeAt + 2) * 16u);
    const Vector along = { Single(end.x - begin.x), Single(end.y - begin.y), Single(end.z - begin.z) };
    WriteVector(alongAt, along);

    // Does the edge stand out, or is it a corner that nothing can reach? One plane used from both sides is always an edge
    if (((plane1 ^ plane2) & ~kLooksOtherWay & 0xFFFF) != 0)
    {
        const Vector normal1 = ReadVector(planes + (plane1 & ~kLooksOtherWay & 0xFFFF) * 16);
        const Vector normal2 = ReadVector(planes + (plane2 & ~kLooksOtherWay & 0xFFFF) * 16);
        const Vector turn = Cross(normal1, normal2);
        const double standsOut = Single(turn.y * along.y + Single(turn.x * along.x + Single(turn.z * along.z)));
        // If just one of the surfaces looks the other way, everything is the other way round
        if (((plane1 ^ plane2) & kLooksOtherWay) == 0)
        {
            if (!(standsOut > Real(kTinyBelow)))
                return kLeftover;
        }
        else if (!(standsOut < Real(kTiny)))
            return planes;
    }
    // Add a rounded rod. The object may be somewhere else, and turned
    uint32_t beginNow = from, alongNow = alongAt;
    if (matrix != 0)
    {
        alongNow = Call(ctx, base, matrix4x3_transform_vector, matrix, alongAt, alongAt);
        beginNow = Call(ctx, base, matrix4x3_transform_point, matrix, from, frame.Address(48));
    }
    // (These are the 9th to the 12th argument: there are too many for the registers)
    Store8(frame.Address(7), Load8(surface + 10));
    Store8(frame.Address(15), Load16(surface + 8));
    Store16(frame.Address(22), Load16(surface + 4));
    Store32(frame.Address(28), out);
    ctx.f1.f64 = height;
    ctx.f2.f64 = radius;
    return Call(ctx, base, collision_shape_add_pillar, beginNow, alongNow, 0u, 0u, object, piece, part, number);
})

// Adds a surface of the level's shape to the things that a ball can hit: a flat piece with its corners, moved outward by the size of the
// ball.
//   In:  r3 bsp: the shape of the level or of an object
//        r4 surface: which surface
//        r5 matrix: where the shape is and how it is turned (a matrix), or 0 if it doesn't move
//        r8 the object, or kNone
//        r9 piece: which piece of it
//        r10 part: the part of the level
//        r1 + 84 stackArgument84_: the list that it is added to
//        f1 height: how high the thing is that moves
//        f2 radius: how wide it is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82299478, collision_add_surface, {
    const uint32_t shape = ctx.r3.u32, surface = ctx.r4.u32, matrix = ctx.r5.u32, object = ctx.r8.u32, piece = ctx.r9.u32, part = ctx.r10.u32;
    const uint32_t out = Load32(ctx.r1.u32 + 84);
    const double height = ctx.f1.f64, radius = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t surfaceAt = Load32(shape + 64) + surface * kSurfaceSize, edges = Load32(shape + 76), vertices = Load32(shape + 88);
    const uint32_t plane = frame.Address(48), corners = frame.Address(64);
    // Walk around the surface from edge to edge and collect its corners. Each edge belongs to two surfaces, which see it from different sides
    const uint32_t firstEdge = Load16(surfaceAt + 2);
    int16_t count = 0;
    uint32_t edge = firstEdge;
    do
    {
        const uint32_t edgeAt = edges + edge * kEdgeSize, side = SignedShort(edgeAt + 10) == surface ? 1 : 0;
        Copy(corners + uint32_t(int32_t(count)) * 12, vertices + Load16(edgeAt + side * 2) * 16u, 12);
        edge = Load16(edgeAt + 4 + side * 2);
        ++count;
    } while (edge != firstEdge);
    // In which plane does it lie? If it looks the other way, every number gets the other sign
    const uint32_t planeNumber = Load16(surfaceAt), planeAt = Load32(shape + 16) + (planeNumber & ~kLooksOtherWay) * 16;
    if ((planeNumber & kLooksOtherWay) == 0)
        Copy(plane, planeAt, 16);
    else
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(plane + i, -Real(planeAt + i));

    // An object can be anywhere: bring the corners and the plane into the world
    if (matrix != 0)
    {
        // {how large, +4 forward, +16 left, +28 up, +40 its place}
        const double scale = Real(matrix);
        const Vector forward = ReadVector(matrix + 4), left = ReadVector(matrix + 16), up = ReadVector(matrix + 28), place = ReadVector(matrix + 40);
        for (int16_t i = 0; i < count; ++i)
        {
            const uint32_t corner = corners + uint32_t(int32_t(i)) * 12;
            const Vector own = ReadVector(corner);
            const Vector large = { Single(scale * own.x), Single(own.y * scale), Single(own.z * scale) };
            const auto Turn = [&](double ahead, double side, double above, double shift) {
                return Single(Single(above * large.z + Single(ahead * large.x + Single(side * large.y))) + shift);
            };
            WriteVector(corner, { Turn(forward.x, left.x, up.x, place.x), Turn(forward.y, left.y, up.y, place.y),
                Turn(forward.z, left.z, up.z, place.z) });
        }
        // (The three sums have different orders, as in the original: that decides how they are rounded)
        const Vector own = ReadVector(plane), normal = { Single(left.x * own.y + Single(up.x * own.z + Single(forward.x * own.x))),
            Single(left.y * own.y + Single(forward.y * own.x + Single(up.y * own.z))),
            Single(up.z * own.z + Single(left.z * own.y + Single(forward.z * own.x))) };
        WriteVector(plane, normal);
        // Its distance from the middle of the level
        StoreFloat(plane + 12, Single(place.x * normal.x + Single(scale * Real(plane + 12) + Single(place.z * normal.z
            + Single(place.y * normal.y)))));
    }
    // Add a flat body with these corners, as thick as the radius. (These are the 9th to the 13th argument: there are too many for the registers)
    Store32(frame.Address(4), surface);
    Store8(frame.Address(15), Load8(surfaceAt + 10));
    Store8(frame.Address(23), Load16(surfaceAt + 8));
    Store16(frame.Address(30), Load16(surfaceAt + 4));
    Store32(frame.Address(36), out);
    ctx.f1.f64 = height;
    ctx.f2.f64 = radius;
    return Call(ctx, base, collision_shape_add_wall, uint32_t(int32_t(count)), corners, plane, 0u, 0u, object, piece, part);
})

// Tells whether a surface of the level is solid. Where two parts of the level meet, there are surfaces that aren't, while both parts are loaded.
//   In:  r3 part: the part of the level
//        r4 surface: which surface
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82299740, level_surface_is_solid, {
    const uint32_t part = ctx.r3.u32, surface = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The tag with the shape of this part of the level (108 bytes for each part)
    const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    uint32_t shape = 0;
    // The shape itself can lie in the memory for things that are loaded while playing
    if (Load32(structure + 900) == 0)
        shape = Load32(structure + 884);
    else
        shape = Call(ctx, base, tag_resource_data_get, structure + 892);
    // +4 of a surface: its material; +20 of a material (24 bytes): the seam, if two parts of the level meet here
    const uint32_t material = SignedShort(Load32(Load32(shape + 4) + 64) + surface * 12 + 4);
    if (material == kNone)
        return 1;
    const uint32_t seam = SignedShort(material * 24 + Load32(structure + 40) + 20);
    if (seam == kNone)
        return 1;
    const uint32_t offset = seam * 516;
    const uint32_t entry = offset + TlsSlot(ctx, tls::kStructureSeams);
    // {.., +1024 the two parts that meet here, 255 = not loaded}. With both of them there, one can go through
    const uint32_t firstPart = Load8(entry + 1025);
    const uint32_t difference = part - Signed8(firstPart);
    const uint32_t parts = entry + 1024;
    if (Signed8(Load8((difference == 0 ? 1u : 0u) + parts)) == part &&
        Load8(((difference == 0 ? 1u : 0u) == 0 ? 1u : 0u) + parts) != 255)
        return 0;
    return 1;
})

// Tells whether at least one of the surfaces at an edge of the level is solid.
//   In:  r3 part: the part of the level
//        r4 edge: which edge
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82299850, level_edge_is_solid, {
    const uint32_t part = ctx.r3.u32, edge = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    uint32_t shape = 0;
    // The shape itself can lie in the memory for things that are loaded while playing
    if (Load32(structure + 900) == 0)
        shape = Load32(structure + 884);
    else
        shape = Call(ctx, base, tag_resource_data_get, structure + 892);
    // Both surfaces that meet at the edge (12 bytes: .., +8 the two surfaces)
    uint32_t surfaceAt = Load32(Load32(shape + 4) + 76) + edge * 12 + 8;
    for (uint32_t side = 0; side < 2; ++side)
    {
        const uint32_t surface = SignedShort(surfaceAt);
        if (surface != kNone)
        {
            const uint32_t isSolid = Call(ctx, base, level_surface_is_solid, part, surface);
            if (True(isSolid))
                return 1;
        }
        surfaceAt = surfaceAt + 2;
    }
    return 0;
})

// Tells whether at least one of the surfaces at a corner of the level is solid; looks at two of its edges.
//   In:  r3 part: the part of the level
//        r4 vertex: which corner
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82299920, level_vertex_is_solid, {
    const uint32_t part = ctx.r3.u32, vertex = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    uint32_t shape = 0;
    // The shape itself can lie in the memory for things that are loaded while playing
    if (Load32(structure + 900) == 0)
        shape = Load32(structure + 884);
    else
        shape = Call(ctx, base, tag_resource_data_get, structure + 892);
    const uint32_t bsp = Load32(shape + 4);
    const uint32_t edges = Load32(bsp + 76);
    // A corner knows one of its edges (+12)
    const uint32_t edge = Load16(Load32(bsp + 88) + (vertex << 4) + 12);
    uint32_t nextEdge = 0;
    const uint32_t twice = std::rotl(edge, 1);
    const uint32_t three = edge + twice;
    const uint32_t offset = three << 2;
    const uint32_t edgeAt = offset + edges;
    // The next edge: it depends on at which of its ends the corner is
    if (Load16(edgeAt) == vertex)
        nextEdge = uint32_t(Load16(edgeAt + 4));
    else
        nextEdge = uint32_t(Load16(edgeAt + 6));
    const uint32_t isSolid = Call(ctx, base, level_edge_is_solid, part, edge);
    if (True(isSolid))
        return 1;
    if (uint32_t(uint16_t(nextEdge)) != kNone)
    {
        const uint32_t isSolid2 = Call(ctx, base, level_edge_is_solid, part, uint32_t(uint16_t(nextEdge)));
        if (True(isSolid2))
            return 1;
    }
    return 0;
})

// Tells whether a moving point hits a ball, and where.
//   In:  r3 shape: the thing
//        r4 position: where the point is
//        r5 move: where it goes
//        r6 shareOut: gets which part of the way is free
//        r7 planeOut: gets the plane where it hits
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82299CD0, point_hits_ball, {
    const uint32_t shape = ctx.r3.u32, position = ctx.r4.u32, move = ctx.r5.u32, shareOut = ctx.r6.u32, planeOut = ctx.r7.u32;
    constexpr uint32_t kMiddle = 20, kRadius = 32;  // of the ball
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // From the point to the middle of the ball
    const Vector from = ReadVector(position), middle = ReadVector(shape + kMiddle), way = ReadVector(move);
    const double radius = Real(shape + kRadius), zero = Real(kZero);
    const double dx = Single(middle.x - from.x), dy = Single(middle.y - from.y), dz = Single(middle.z - from.z);
    const double outside = -Single(radius * radius - Single(dy * dy + Single(dz * dz + Single(dx * dx))));
    if (outside > zero)
    {
        // Does it move toward the ball at all?
        const double toward = Single(dy * way.y + Single(way.x * dx + Single(dz * way.z)));
        if (!(toward > zero))
            return 0;
        // Where on its way does it meet the ball? That is an equation with squares; the smaller solution counts
        const double waySquare = Single(way.x * way.x + Single(way.y * way.y + Single(way.z * way.z)));
        const double rest = Single(toward * toward - Single(waySquare * outside)), needed = Single(toward - Single(std::sqrt(rest)));
        if (rest < zero || needed > waySquare)
            return 0;
        StoreFloat(shareOut, Single(needed / waySquare));
    }
    else
        // It is inside of the ball already
        StoreFloat(shareOut, zero);
    // The plane at that place looks away from the middle; if the point is exactly there, straight up
    const double share = Real(shareOut);
    WriteVector(planeOut, { Single(Single(way.x * share) - dx), Single(Single(way.y * share) - dy), Single(Single(way.z * share) - dz) });
    FinishPlane(ctx, base, planeOut, shape + kMiddle, shape + kRadius, { zero, zero, Real(kOne) }, true);
    return 1;
})

// Tells whether a moving point hits a rod with a round cross-section, and where.
//   In:  r3 shape: the thing
//        r4 position: where the point is
//        r5 move: where it goes
//        r6 shareOut: gets which part of the way is free
//        r7 planeOut: gets the plane where it hits
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82299E40, point_hits_rod, {
    const uint32_t shape = ctx.r3.u32, position = ctx.r4.u32, move = ctx.r5.u32, shareOut = ctx.r6.u32, planeOut = ctx.r7.u32;
    constexpr uint32_t kBegin = 20, kAxis = 32, kRadius = 44;  // of the rod: where it begins, the way to its other end, and how thick it is
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The way of the point, the way along the rod, and how far they go in the same direction
    const Vector way = ReadVector(move), axis = ReadVector(shape + kAxis);
    const double zero = Real(kZero), one = Real(kOne), radius = Real(shape + kRadius);
    const double waySquare = Single(way.z * way.z + Single(way.x * way.x + Single(way.y * way.y)));
    const double axisSquare = Single(axis.z * axis.z + Single(axis.x * axis.x + Single(axis.y * axis.y)));
    const double dot = Single(way.x * axis.x + Single(axis.y * way.y + Single(axis.z * way.z)));
    const double across = Single(waySquare * axisSquare - Single(dot * dot));
    // The point only moves along the rod: it can't get into it from the side
    if (across == zero)
        return 0;

    // Where does it meet an endless rod? That is an equation with squares, which has two solutions: where it gets in, and where it gets out.
    // "along": how far along the rod the point is now
    const Vector rod = ReadVector(shape + kBegin), point = ReadVector(position);
    const double dx = Single(point.x - rod.x), dy = Single(point.y - rod.y), dz = Single(point.z - rod.z);
    const double along = Single(axis.x * dx + Single(axis.z * dz + Single(axis.y * dy)));
    const double toward = Single(Single(way.x * dx + Single(way.z * dz + Single(way.y * dy))) * axisSquare), middle = Single(along * dot - toward);
    const double distanceSquare = Single(dy * dy + Single(dz * dz + Single(dx * dx)));
    const double outside = Single(-Single(radius * radius - distanceSquare) * axisSquare - Single(along * along));
    const double rest = Single(middle * middle - Single(outside * across));
    // It passes beside the rod
    if (rest < zero)
        return 0;
    const double root = Single(std::sqrt(rest)), perPart = Single(one / across);
    const double in = Single(Single(middle - root) * perPart), out = Single(Single(root + middle) * perPart);
    // Is that a part of this way (0 is its beginning, 1 its end)?
    if (in > one || out < zero)
        return 0;
    double begin = in > zero ? in : zero, end = out < one ? out : one;

    // The rod has two ends: cut off what lies outside of them
    if (dot != zero)
    {
        const double perStep = Single(one / dot), atBegin = -Single(perStep * along), atEnd = Single(Single(axisSquare - along) * perStep);
        const double enters = dot > zero ? atBegin : atEnd, leaves = dot > zero ? atEnd : atBegin;
        if (begin < enters)
            begin = enters;
        if (end > leaves)
            end = leaves;
        if (begin > end)
            return 0;
    }
    else if (along < zero || along > axisSquare)
        // It moves straight toward the rod, but beside its ends
        return 0;

    // Here it hits. The plane looks away from the nearest point of the rod's middle line
    StoreFloat(shareOut, begin);
    const Vector hit = { Single(way.x * begin + dx), Single(way.y * begin + dy), Single(way.z * begin + dz) };
    const double share = Single(Single(hit.x * axis.x + Single(axis.z * hit.z + Single(axis.y * hit.y))) / axisSquare);
    WriteVector(planeOut, { Single(axis.x * -share + hit.x), Single(axis.y * -share + hit.y), Single(axis.z * -share + hit.z) });
    FinishPlane(ctx, base, planeOut, shape + kBegin, shape + kRadius, { one, zero, zero }, false);
    return 1;
})

// Gives a text for the list at the end of a game, from the kind of game or the usual one.
//   In:  r3 which: which text
//        r4 out: gets the text
//        r6 and r7: only handed on
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8229AA38, engine_get_result_text, {
    constexpr uint32_t kNumberFormat = 0x82000C80;
    const uint32_t which = ctx.r3.u32, out = ctx.r4.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228);
    if (int32_t(kind) >= 1 && int32_t(kind) <= 10)
    {
        const uint32_t engine = Load32(kGameEngines + (kind << 2));
        // Each kind of game has its own texts. 0x13D4C: which record of the state of the game the text can use
        if (engine != 0)
            return CallMethod(ctx, base, engine, 12, which, out, fourth, fifth, 0x13D4Cu, which);
    }
    // Without one: only the number ("%d")
    return Call(ctx, base, wide_text_print_256, out, kNumberFormat, which);
})
