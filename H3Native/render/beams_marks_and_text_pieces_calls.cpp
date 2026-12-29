// Numbers for the graphics chip about beams and particles, marks on the motion tracker, colors for a player's display, and texts that are
// taken apart and drawn piece by piece.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082F10, crt_flush_buffer);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(82145528, particle_system_get_particle);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821896F8, video_size_is_expected);
H3_GAME_FUNCTION(82189790, screen_get_all_areas);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189A68, text_parse_all);
H3_GAME_FUNCTION(8218E800, rectangle2d_scale);
H3_GAME_FUNCTION(82190048, screen_draw_colored_picture);
H3_GAME_FUNCTION(821AC628, keyed_handler_find);
H3_GAME_FUNCTION(822402A0, screen_get_letterbox);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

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

    using h3::native::CallIndirect;

    using namespace h3::native::cseries::vectors;

    // Has the graphics chip use numbers in the shader that draws next.
    //   shader: {+0 what it is, +4 the list of its places for numbers, 12 bytes each}; place: address of one of them; numbers: 4 at a time
    uint32_t SetNumbers(PPCContext& ctx, uint8_t* base, uint32_t shader, uint32_t place, uint32_t numbers)
    {
        return Call(ctx, base, shader_set_numbers, shader, place, numbers);
    }

    // Reads a color from the look of the display that is in use.
    //   settings: see kDisplaySettings; field: which color, in bytes from the start of a look (520 bytes)
    //   Gives 0 when there are no looks at all
    uint32_t LookColor(uint32_t settings, uint32_t field)
    {
        const int32_t count = int32_t(Load32(settings));
        const int32_t wanted = int32_t(Load32(kDisplayLook));
        if (count <= 0)
            return 0;
        // A number that is too high or too low means the last or the first one
        const int32_t look = std::min(std::max(wanted, 0), count - 1);
        return Load32(Load32(settings + 4) + uint32_t(look) * 520 + field);
    }
    // The first of the two colors of a part of the display. Each of the 4 kinds has its own; others have none (0)
    uint32_t KindColor(uint32_t settings, uint32_t kind)
    {
        return kind > 3 ? 0 : LookColor(settings, 64 + kind * 4);
    }

    // How wide and high an area of the screen is: {top, left, bottom, right}, 16 bits each
    bool HasRoom(uint32_t area)
    {
        return Short(area + 6) - Short(area + 2) > 0 && Short(area + 4) - Short(area) > 0;
    }
}

// Gives the graphics chip what it needs to know about one visible ray of light before it is drawn.
//   In:  r3 the ray {.., +4 which one}; r4 the shader (see SetNumbers); r5 values {.., +12 ten numbers that may count instead of the usual}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821822D0, light_volume_set_numbers, {
    constexpr uint32_t kChangeable = 10;
    const uint32_t which = Load32(ctx.r3.u32 + 4), shader = ctx.r4.u32, values = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);

    // From the ray to the system that it is a part of, and on to the settings in the level's files
    const uint32_t ray = TlsElement(ctx, tls::kLightVolumesSecond, which, 52);
    const uint32_t system = TlsElement(ctx, tls::kLightVolumes, Load32(ray + 16), 44);
    const uint32_t owner = TlsElement(ctx, tls::kLightVolumeSystems, Load32(system + 8), 44);
    const uint32_t settings = Load32(TagData(Load32(owner + 16)) + 4) + Load32(ray + 12) * 380;

    // The chip takes numbers in groups of four, so each has its own group
    const auto Group = [&](uint32_t i) { return frame.Address(16 + i * 16); };
    StoreFloat(Group(0), Single(double(Load16(settings + 68))));
    StoreFloat(Group(1), Real(settings + 72));
    StoreFloat(Group(2), Real(ray + 28));
    StoreFloat(Group(3), Single(Real(ray + 24) * Real(ray + 32)));
    StoreFloat(Group(4), Single(Real(kOne) / Real(ray + 32)));
    StoreFloat(Group(5), Real(ray + 36));
    Copy(Group(6), system + 20, 12);  // where it is
    Copy(Group(7), system + 32, 12);  // where it points
    StoreFloat(Group(8), Real(kZero));
    Call(ctx, base, memory_fill, Group(9), 0u, 144u);

    // Ten more are 0, unless the settings say with a bit that the one from the values counts
    for (uint32_t i = 0; i < kChangeable; ++i)
        if ((Load32(settings + 336) >> i & 1) != 0)
            StoreFloat(Group(8 + i), Real(values + 12 + i * 4));
    return SetNumbers(ctx, base, shader, Load32(shader + 4) + 12, Group(0));
})

// Gives the graphics chip the tables of numbers that belong to the kind of particle that is drawn next.
//   In:  r3 the particles {.., +4 which system}; r4 the shader (see SetNumbers)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82182718, particle_set_tables, {
    constexpr uint32_t kHasModel = 0x8000;
    const uint32_t shader = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The place for the numbers, with another count than usual: {+0, +4 (16 bits) where, +6 (byte) how many, +8 (byte) for corners or
    // points}
    const uint32_t place = frame.Address(0);

    const uint32_t particle = Call(ctx, base, particle_system_get_particle, TlsElement(ctx, tls::kParticleSystems, Load32(ctx.r3.u32 + 4), 88));
    SetNumbers(ctx, base, shader, Load32(shader + 4) + 24, Load32(particle + 384));

    // As many as this kind of particle has
    Copy(place, Load32(shader + 4) + 12, 12);
    Store8(place + 6, Load32(particle + 392));
    const uint32_t result = SetNumbers(ctx, base, shader, place, Load32(particle + 396));
    if ((Load32(particle + 16) & kHasModel) == 0)
        return result;

    // Particles with a shape of their own, such as a cartridge case: also the numbers of that shape
    const uint32_t model = TagData(Load32(particle + 364));
    Copy(place, Load32(shader + 4), 12);
    Store8(place + 6, Load32(model + 132));
    return SetNumbers(ctx, base, shader, place, Load32(model + 136));
})

// Gives the graphics chip what it needs to know about a group of particles before it draws them.
//   In:  r3 the group {.., +4 which system, +8 which place on the screen or view, +12 who throws them out}; r4 the shader (see SetNumbers);
//        r5 a number that is passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82182818, particle_set_numbers, {
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.017453292
    const uint32_t group = ctx.r3.u32, shader = ctx.r4.u32, passed = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);

    // The system, and its settings: a list in a list in the settings of the effect
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(group + 4), 88);
    const uint32_t thrower = TlsElement(ctx, tls::kParticleEmitters, Load32(group + 12), 144);
    const uint32_t event = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
    const uint32_t settings = Load32(event + 60) + Load16(system + 10) * 92;
    const uint32_t perView = Load32(settings + 80) + Load32(group + 8) * 752;
    const uint32_t particle = TagData(Load32(settings + 16));
    const uint32_t effect = TlsElement(ctx, tls::kParticleLocations, Load32(thrower + 20), 96);
    const uint32_t time = TlsSlot(ctx, kGameTime);

    // The chip takes numbers in groups of four, so each has its own group
    const auto Group = [&](uint32_t i) { return frame.Address(16 + i * 16); };
    const auto Whole32 = [&](uint32_t value) { return Single(double(value)); };
    StoreFloat(Group(0), Whole32(Load32(particle)));
    StoreFloat(Group(1), Whole32(Load32(particle + 16)));
    StoreFloat(Group(2), Whole32(Load32(particle + 252)));
    StoreFloat(Group(3), Whole32(Load32(effect + 4) & 1));
    StoreFloat(Group(4), Real(particle + 36));
    Store64(Group(5), Load64(perView + 16));
    // The time in the game, in seconds: ticks times how long one takes
    StoreFloat(Group(6), Single(ToReal(Load32(time + 12)) * Real(time + 8)));
    StoreFloat(Group(8), Whole32(passed));
    StoreFloat(Group(7), Single(double(Load16(particle + 20))));
    // The last group: how far away they fade out, and from which angles on they can be seen
    const uint32_t fading = Group(9);
    const double one = Real(kOne), degree = Real(kDegree);
    StoreFloat(fading, Single(one / Real(settings + 40)));
    StoreFloat(fading + 4, Real((Load16(settings + 34) >> 11 & 1) != 0 ? settings + 48 : settings + 44));
    StoreFloat(fading + 8, Single(one / Single(Real(particle + 40) * degree)));
    StoreFloat(fading + 12, Single(Real(particle + 44) * degree));
    return SetNumbers(ctx, base, shader, Load32(shader + 4) + 36, Group(0));
})

// Looks for an entry with three numbers in a table of 256 places.
//   In:  r3 the table {.. entries of 32 bytes with the numbers at +24, +28 and +32; from +8196 (16 bits each) how many entries belong to
//        each starting place, from +8708 (16 bits each) to which starting place the entry in a place belongs}; r4, r5, r6 the numbers
//   Out: r3 = the entry's place, or -1
// (name unconfirmed)
H3_REPLACE_INT(82183848, three_number_table_find, {
    constexpr int32_t kPlaces = 256;
    const uint32_t table = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    // The three numbers together say where to start
    const int32_t mixed = int32_t(first * 3307 + third * 337 + second * 3);
    const int32_t home = int32_t(mixed < 0 ? 0u - uint32_t(mixed) : uint32_t(mixed)) % kPlaces;
    int32_t left = Short(table + uint32_t(home + 4098) * 2);

    // An entry whose place was taken is in one of the next, so go on until all that began here were seen
    int32_t place = home;
    for (int32_t tries = 0; left > 0; ++tries)
    {
        if (Short(table + uint32_t(place + 4354) * 2) == home)
        {
            --left;
            const uint32_t entry = table + uint32_t(place) * 32;
            if (Load32(entry + 24) == first && Load32(entry + 28) == second && Load32(entry + 32) == third)
                return uint32_t(place);
        }
        place = (place + 1) % kPlaces;
        if (tries > kPlaces)
            break;  // a damaged table: don't go around forever
    }
    return kNone;
})

// Draws a rectangle that fills the whole picture, with a part of another picture on it.
//   In:  r3 how wide the picture is, r4 how high, both in points; r5 the part of the other picture {left, right, top, bottom}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821859B8, picture_draw_part_on_all, {
    constexpr uint32_t kMinusOne = 0x82000D48, kPlusOne = 0x82000C88;  // with double precision
    constexpr uint32_t kCornerBytes = 20, kThreeCorners = 8, kNoDepth = 0, kDepth = 2;
    const int32_t wide = int32_t(ctx.r3.u32), high = int32_t(ctx.r4.u32);
    const uint32_t part = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double left = Real(part), right = Real(part + 4), top = Real(part + 8), bottom = Real(part + 12);

    // The screen goes from -1 to 1 in both directions. The chip draws from the middle of a point, hence the move by half a point
    const double aside = Single(std::bit_cast<double>(Load64(kMinusOne)) / double(wide));
    const double down = Single(std::bit_cast<double>(Load64(kPlusOne)) / double(high));
    const double one = Real(kOne);
    const uint32_t corners = frame.Address(16);
    const auto SetCorner = [&](uint32_t which, double x, double y, double pictureX, double pictureY) {
        const uint32_t corner = corners + which * kCornerBytes;
        StoreFloat(corner, x);
        StoreFloat(corner + 4, y);
        StoreFloat(corner + 8, pictureX);
        StoreFloat(corner + 12, pictureY);
        Store32(corner + 16, 0xFFFFFFFF);  // white
    };
    // Three corners are enough for a rectangle, the chip adds the fourth
    SetCorner(0, Single(aside - one), Single(down + one), left, top);
    SetCorner(1, Single(aside + one), Single(down + one), right, top);
    SetCorner(2, Single(aside - one), Single(down - one), left, bottom);

    // In front of everything: without looking at how far away what is there already is
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kNoDepth);
    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kDevice), kThreeCorners, 3u, corners, kCornerBytes);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kDepth);
})

// Writes a text with values filled in ("%d of %d") into memory of a limited size. A part of the C library, for letters of 16 bits.
//   In:  r3 the function that does the work; r4 the memory, or 0 to only count; r5 how many letters fit; r6 the text with the places for
//        the values; r7 the language, or 0; r8 the values
//   Out: r3 = how many letters were written, -1 when something was wrong, -2 when there was too little room
// (name unconfirmed)
H3_REPLACE_INT(821878D8, string16_print_to, {
    constexpr uint32_t kInvalid = 22, kWritesToText = 66;
    const uint32_t worker = ctx.r3.u32, text = ctx.r4.u32, count = ctx.r5.u32, format = ctx.r6.u32;
    const uint32_t language = ctx.r7.u32, values = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    if (format == 0 || (count != 0 && text == 0))
    {
        // Note what was wrong and tell the handler for such mistakes
        Store32(Call(ctx, base, crt_errno_address), kInvalid);
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return kNone;
    }

    // The memory looks like a file to the worker: {+0 where to write, +4 how many bytes are left, +8 the start, +12 what kind of file}
    const uint32_t file = frame.Address(0);
    Store32(file + 8, text);
    Store32(file, text);
    Store32(file + 12, kWritesToText);
    Store32(file + 4, count > 0x3FFFFFFF ? 0x7FFFFFFF : count * 2);
    const uint32_t written = CallIndirect(ctx, base, worker, file, format, language, values);
    if (text == 0)
        return written;

    // Writes one byte of the 0 at the end. When there is no room left, the C library's own function decides
    const auto PutZero = [&] {
        const uint32_t left = Load32(file + 4) - 1;
        Store32(file + 4, left);
        if (int32_t(left) < 0)
            return Call(ctx, base, crt_flush_buffer, 0u, file) != kNone;
        const uint32_t to = Load32(file);
        Store8(to, 0);
        Store32(file, to + 1);
        return true;
    };
    if (int32_t(written) >= 0 && PutZero() && PutZero())
        return written;

    // Something went wrong, or it was too long: the text ends where the memory does
    const int32_t left = int32_t(Load32(file + 4));
    Store16(text + count * 2 - 2, 0);
    return left < 0 ? uint32_t(-2) : uint32_t(-1);
})

// Sets up what draws a text: the usual font, white, on the whole screen, from the top left.
//   In:  r3 where {functions, bits, how, +12 the font, +16, +20, +24 which side, +28 color, +44 color of the shadow, +60 and +64 how large,
//        +72 eight distances, +104 to +171 areas and positions, +172 76 bytes, +248 an area}
//   Out: r3 = the same address
// (name unconfirmed)
H3_REPLACE_INT(82189498, text_drawer_prepare, {
    constexpr uint32_t kFunctions = 0x82040D9C, kColors = 0x8203AC90, kSmaller = 0x820254D0;  // 0.73
    const uint32_t drawer = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Store32(drawer, kFunctions);
    Store32(drawer + 4, 0);
    Store32(drawer + 8, 0);
    Store32(drawer + 12, Call(ctx, base, font_get, 0u));
    Store32(drawer + 20, 0);
    Store32(drawer + 16, kNone);
    Store32(drawer + 24, 1);
    Copy(drawer + 28, kColors, 16);
    Copy(drawer + 44, kColors + 32, 16);
    const double one = Real(kOne);
    StoreFloat(drawer + 60, one);

    // On an old television, letters have another size
    const uint32_t isSmall = Call(ctx, base, video_size_is_expected);
    double size = one;
    if (isSmall != 0)
    {
        const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get);
        if (shared == 0)
        {
            StoreFloat(frame.Address(0), one);
            StoreFloat(frame.Address(4), Real(kSmaller));
            size = Real(frame.Address(isSmall * 4));
        }
        else
        {
            // The settings of the menus have two sizes for it: the smaller one of the two
            const double first = Real(shared + isSmall * 8 + 180), second = Real(shared + (isSmall + 22) * 8);
            size = second > first ? first : second;
        }
    }
    StoreFloat(drawer + 64, size);

    // Nothing else is set yet
    Store16(drawer + 68, 0);
    Store16(drawer + 70, 0);
    for (uint32_t i = 72; i < 168; i += 4)
        Store32(drawer + i, 0);
    Store16(drawer + 168, 0);
    Store16(drawer + 170, 0);
    Call(ctx, base, memory_fill, drawer + 172, 0u, 76u);
    for (uint32_t i = 248; i < 256; i += 2)
        Store16(drawer + i, 0);

    // It may draw on all of the screen that a television shows for certain
    const uint32_t area = frame.Address(0);
    Call(ctx, base, screen_get_all_areas, 0u, 0u, frame.Address(8), area);
    Call(ctx, base, scissor_set_rectangle, drawer, area);
    Call(ctx, base, memory_fill, drawer + 172, 0u, 76u);
    return drawer;
})

// Reads the next piece of a text: a letter, or a sign that stands for something else (such as the picture of a button).
//   In:  r3 where the text goes on; r4 the signs that have a meaning {the letter that they begin with, .. entries}, or 0; r5 where to put
//        the address after the piece; r6 where to put how many letters it had; r7 where to put the letter or what it stands for; r8 passed
//        on; r9 where to put how often the piece counts
//   Out: r3 = the same as in r7's place
// (name unconfirmed)
H3_REPLACE_INT(82189B28, text_read_piece, {
    const uint32_t text = ctx.r3.u32, signs = ctx.r4.u32, endAt = ctx.r5.u32, lengthAt = ctx.r6.u32, meaningAt = ctx.r7.u32;
    const uint32_t passed = ctx.r8.u32, timesAt = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t foundAt = frame.Address(0), nextAt = frame.Address(4), readerAt = frame.Address(8), times = frame.Address(12);
    const uint32_t letter = Load16(text);
    // As a rule a piece is one letter (2 bytes) and counts once
    Store32(nextAt, text + 2);
    Store32(times, 1);
    if (signs != 0 && Load16(signs) == letter)
    {
        // The letter after it says which sign it is. Some have a function that reads more
        Store8(foundAt, 0);
        Store32(readerAt, 0);
        const uint32_t meaning = Call(ctx, base, keyed_handler_find, uint32_t(Load16(text + 2)), signs, foundAt, 0u, readerAt);
        const uint32_t reader = Load32(readerAt);
        Store32(meaningAt, meaning);
        // Without a function of its own it is just the two letters
        if (reader == 0)
        {
            if (Load8(foundAt) != 0)
                Store32(nextAt, Load32(nextAt) + 2);
        }
        else
            CallIndirect(ctx, base, reader, text, nextAt, meaningAt, passed, times);
    }
    else
        Store32(meaningAt, letter);
    const uint32_t next = Load32(nextAt);
    // Tell where it goes on, how long it was and how often it counts
    Store32(endAt, next);
    Store32(lengthAt, uint32_t(int32_t(next - text) >> 1));
    Store32(timesAt, Load32(times));
    return Load32(meaningAt);
})

// Draws a text, however long it is: 256 pieces at a time.
//   In:  r3 what draws it {its functions, +4 bits, ..}; r4 passed on; r5 the text
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218B400, text_draw_all, {
    constexpr uint32_t kSigns = 0x820330B8, kPiecesAtOnce = 256, kGoesOn = 64;
    const uint32_t drawer = ctx.r3.u32, passed = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1104);
    const uint32_t readAt = frame.Address(0), pieces = frame.Address(16);
    const int32_t length = int32_t(Call(ctx, base, ustrlen, text));
    uint32_t result = 0;
    for (int32_t done = 0; done < length; done += int32_t(Load32(readAt)))
    {
        Call(ctx, base, text_parse_all, text + uint32_t(done) * 2, kSigns, pieces, kPiecesAtOnce, readAt);
        // Everything after the first part goes on where the last one stopped
        const bool goesOn = done != 0;
        if (goesOn)
            Store32(drawer + 4, Load32(drawer + 4) | kGoesOn);
        result = CallMethod(ctx, base, drawer, 4, passed, pieces);
        if (goesOn)
            Store32(drawer + 4, Load32(drawer + 4) & ~kGoesOn);
        if (!True(result))
            break;  // no room for more
    }
    return result;
})

// Works out the four corners of a mark on the motion tracker, or of a similar mark on the display.
//   In:  r4 where to put the corners, 24 bytes each {place of 3, color, place in the picture of 2}; r5 the mark {how far aside, how far
//        ahead, .., +12 (byte) which kind, +13 (byte) which size, +14 (byte) which picture}; r6 how visible, 0 to 255; r9 the middle {x,
//        y}; f1 and f2 make it larger or smaller; f3 how far apart marks are
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218C068, display_mark_corners, {
    constexpr uint32_t kPointsAway = 6, kKinds = 8, kTwo = 0x820242D8, kMinusTwo = 0x82000ABC;
    // Which color of the look (see LookColor) each kind of mark has
    static constexpr uint32_t kColorFields[kKinds] = {32, 36, 48, 40, 44, 56, 60, 52};
    const uint32_t corners = ctx.r4.u32, mark = ctx.r5.u32, visible = ctx.r6.u32, middle = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t settings = Load32(kDisplaySettings);
    const double size = Single(Real(settings + (Load8(mark + 13) + 38) * 4) * ctx.f1.f64);
    const double half = Single(size * ctx.f2.f64), apart = ctx.f3.f64, zero = Real(kZero);

    // Which part of the large picture with all marks belongs to it. Without such a picture: all of it
    double left = zero, right = Real(kOne), top = zero, bottom = Real(kOne);
    if (settings != 0 && Load32(settings + 188) != kNone)
    {
        const uint32_t part = Load32(Load32(TagData(Load32(settings + 188)) + 88) + Load8(mark + 14) * 64 + 56) + 8;
        left = Real(part);
        right = Real(part + 4);
        top = Real(part + 8);
        bottom = Real(part + 12);
    }

    const auto Corner = [&](uint32_t which) { return corners + which * 24; };
    // a times b, added to c. The console rounds once at the end
    const auto Plus = [](double c, double a, double b) { return Single(a * b + c); };
    const double x = Real(mark), y = Real(mark + 4), middleX = Real(middle), middleY = Real(middle + 4);
    if (Load8(mark + 12) == kPointsAway)
    {
        // This kind is turned so that it points away from the middle. From its place: half to one side, then ahead, to the other side, back
        const double minusHalf = ppc::Neg(half);
        const Vector away = {x, y, zero};
        const Vector aside = {y, ppc::Neg(x), Single(x * zero - Single(y * zero))};
        const auto Move = [&](const Vector& from, const Vector& way, double far) {
            return Vector{Plus(from.x, way.x, far), Plus(from.y, way.y, far), Plus(from.z, way.z, far)};
        };
        const double whole = Single(half * Real(kTwo)), wholeBack = Single(half * Real(kMinusTwo));
        const Vector place = {Plus(middleX, x, apart), Plus(middleY, y, apart), zero};
        const Vector second = Move(place, aside, minusHalf);
        const Vector third = Move(second, away, whole);
        const Vector fourth = Move(third, aside, whole);
        WriteVector(Corner(1), second);
        WriteVector(Corner(2), third);
        WriteVector(Corner(3), fourth);
        WriteVector(Corner(0), Move(fourth, away, wholeBack));
    }
    else
    {
        // The others stand upright
        const double placeX = Plus(middleX, x, apart), placeY = Plus(middleY, y, apart);
        WriteVector(Corner(0), {Single(placeX - half), Single(placeY - half), zero});
        WriteVector(Corner(1), {Single(placeX + half), Single(placeY - half), zero});
        WriteVector(Corner(2), {Single(placeX + half), Single(placeY + half), zero});
        WriteVector(Corner(3), {Single(placeX - half), Single(placeY + half), zero});
    }
    const auto SetPicturePlace = [&](uint32_t which, double across, double down) {
        StoreFloat(Corner(which) + 16, across);
        StoreFloat(Corner(which) + 20, down);
    };
    SetPicturePlace(0, left, top);
    SetPicturePlace(1, right, top);
    SetPicturePlace(2, right, bottom);
    SetPicturePlace(3, left, bottom);

    // For a kind that doesn't exist, the original takes whatever is on the stack; so do we
    const uint32_t kind = Load8(mark + 12);
    const uint32_t color = kind < kKinds ? LookColor(settings, kColorFields[kind]) : Load32(ctx.r1.u32 - 48);
    for (uint32_t i = 0; i < 4; ++i)
        Store32(Corner(i) + 12, color | visible << 24);
    return settings;
})

// Gives the color of a part of the display. While something is going on with it (it flashes, for example) it has another color.
//   In:  r3 the part {.., +12 which kind, 0 to 3, .., +100 what is going on, 1 to 4, or 0}
//   Out: r3 = the color, or 0
// (name unconfirmed)
H3_REPLACE_INT(8218CF40, display_part_color, {
    const uint32_t part = ctx.r3.u32, settings = Load32(kDisplaySettings), goingOn = Load32(part + 100) - 1;
    return goingOn > 3 ? KindColor(settings, Load32(part + 12)) : LookColor(settings, 100 + goingOn * 4);
})

// Gives the second color of a part of the display. Only one of the things that can be going on with it changes this color.
//   In:  r3 the part, as for display_part_color
//   Out: r3 = the color, or 0
// (name unconfirmed)
H3_REPLACE_INT(8218D280, display_part_second_color, {
    constexpr uint32_t kChangesBoth = 4;
    const uint32_t part = ctx.r3.u32, settings = Load32(kDisplaySettings);
    return Load32(part + 100) == kChangesBoth ? LookColor(settings, 112) : KindColor(settings, Load32(part + 12));
})

// Draws an area in one color, with the plain picture that the game has for such things.
//   In:  r3 the area {corners, 16 bits each}; r4 the color
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218FF60, screen_area_draw_color, {
    constexpr uint32_t kHow = 3;
    const uint32_t area = ctx.r3.u32, color = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t picture = frame.Address(0);
    Store32(picture, kNone);
    if (Load32(kGameGlobalsTag) == 0)
        return area;  // nothing is loaded yet

    // The list of pictures that are always there; the first is a plain one
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t pictures = Load32((tag == kNone ? 0 : TagData(tag)) + 4) + 4;
    if (pictures == 0)
        return area;
    const uint32_t plain = Load32(pictures + 12);
    const int32_t last = int32_t(Load32(TagData(plain) + 96) - 1);
    const uint32_t found = Call(ctx, base, bitmap_get_image_texture, plain, uint32_t(std::min(last, 0)), picture, frame.Address(4), 0u);
    if (!True(found))
        return found;
    Store32(picture, Load32(picture));
    return Call(ctx, base, screen_draw_colored_picture, area, color, picture, 0u, kHow);
})

// Makes the stripes at the edges of the screen black that the picture of the game doesn't reach (a wide picture on a narrow television).
//   In:  r3 (byte) not 0 = also clear what notes how far away things are
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82191118, screen_clear_stripes, {
    constexpr uint32_t kColor = 1, kColorAndDepth = 3;
    const bool depthToo = True(ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t first = frame.Address(0), second = frame.Address(8), scale = frame.Address(16);
    Call(ctx, base, screen_get_letterbox, scale, first, second);
    Call(ctx, base, screen_update_aspect_scale);

    // The stripes are in the measure of the menus; the picture has its own
    Store64(scale, Load64(kPictureScale));
    Call(ctx, base, rectangle2d_scale, first, scale);
    Call(ctx, base, rectangle2d_scale, second, scale);

    const uint32_t what = depthToo ? kColorAndDepth : kColor;
    const double zero = Real(kZero), one = Real(kOne);
    // Has the chip draw only in an area
    const auto SetArea = [&](uint32_t area) {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, render_set_view_part, area);
    };
    for (const uint32_t stripe : {first, second})
    {
        if (!HasRoom(stripe))
            continue;
        SetArea(stripe);
        Call(ctx, base, device_set_rectangle, stripe);
        ctx.f1.f64 = one;
        Call(ctx, base, picture_clear, what, 0u);
    }

    // Back to the whole screen
    SetArea(kDrawnArea + 8);
    return Call(ctx, base, device_set_rectangle, kDrawnArea);
})
