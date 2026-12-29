// What can be seen and how it is given to the graphics chip: camera shapes, balls and pictures against them, hidden parts of the level, how
// far things fade; pictures on screens in the level; and how texts are put together

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/pile_of_views.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82082F00, crt_data_block_get);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820BAAE8, matrix4x3_transform_plane);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(82145C50, graphics_resource_lock_all);
H3_GAME_FUNCTION(82145FB0, graphics_resource_unlock);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(82151D98, draw_set_two_texture_sources);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82152D40, texture_camera_get);
H3_GAME_FUNCTION(82153FB8, camera_prepare_view);
H3_GAME_FUNCTION(821545C0, matrix4x3_transform_points);
H3_GAME_FUNCTION(82154818, view_begin_collecting_rooms);
H3_GAME_FUNCTION(821570A8, render_get_projected_size);
H3_GAME_FUNCTION(82157A88, render_scratch_allocate);
H3_GAME_FUNCTION(8215D3A0, light_find_on_line);
H3_GAME_FUNCTION(8217A6C0, device_write_registers);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(82192F30, packed_counts_get);
H3_GAME_FUNCTION(8220FA18, movie_draw_picture);
H3_GAME_FUNCTION(822AFF48, index_ranges_to_bits);
H3_GAME_FUNCTION(822B4948, owner_entry_delete);
H3_GAME_FUNCTION(822B4A98, effect_scale_update);
H3_GAME_FUNCTION(822B4B50, particle_system_update_emitters);
H3_GAME_FUNCTION(822B4C38, effect_chains_update_flags);
H3_GAME_FUNCTION(82449280, player_view_initialize);
H3_GAME_FUNCTION(824504F8, device_set_depth_target);
H3_GAME_FUNCTION(824505B0, rasterizer_resolve_texture);
H3_GAME_FUNCTION(824664E8, texture_view_make);
H3_GAME_FUNCTION(82466E58, texture_view_render);
H3_GAME_FUNCTION(82467DF0, texture_view_add);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F820, isleadbyte);
H3_GAME_FUNCTION(82590D78, game_free);
H3_GAME_FUNCTION(82590DD8, crt_malloc);
H3_GAME_FUNCTION(82591FF8, crt_get_printf_count_output);
H3_GAME_FUNCTION(82593208, crt_write_letter);
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(825944F0, game_fileno);
H3_GAME_FUNCTION(82594798, game_wctomb_s);
H3_GAME_FUNCTION(82597C58, crt_write_letters);
H3_GAME_FUNCTION(825A0480, OutputDebugStringA);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_82677D10);
PPC_EXTERN_FUNC(sub_82678160);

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
    using h3::native::render::PopView;
    using h3::native::render::PushView;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using h3::native::CallIndirect;

    // How many players share the screen, for settings that depend on it: 1 in cutscenes
    int32_t PlayersOnScreen(PPCContext& ctx)
    {
        const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics);
        if ((cutscene != 0 && Load8(cutscene + 5) != 0) || Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) != 0)
            return 1;
        const int32_t players = Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180);
        return players <= 1 ? 1 : players >= 4 ? 4 : players;
    }

    // A number of a console vector's four, as the console multiplies them: each step is rounded
    float Number(uint32_t address) { return std::bit_cast<float>(Load32(address)); }

    // The address by which the processor reads a piece of the graphics chip's memory
    uint32_t ChipAddress(uint32_t address)
    {
        return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF) - 0x40000000;
    }
}

// Updates all effects that go on by some time: their size, their emitters and their chains. Those that have ended are deleted.
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214B590, effects_update_all, {
    enum { kIsUsed = 1, kHasEmitters = 2, kHasChains = 4 };
    ppc::FlushModeOff flushModeOff(ctx);
    const double passed = ctx.f1.f64;
    GuestFrame frame(ctx, base, 128 - 80);
    // {the list, which one now, ..}
    const uint32_t iterator = frame.Address(4);
    const auto Restart = [&]() {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, TlsSlot(ctx, tls::kContrailSystems));
    };
    // While time stands still nothing moves on
    if (passed > Real(kZero))
    {
        Restart();
        for (uint32_t effect = Call(ctx, base, data_iterator_next, iterator); effect != 0; effect = Call(ctx, base, data_iterator_next,
            iterator))
        {
            ctx.f1.f64 = passed;
            Call(ctx, base, effect_scale_update, effect);
            if ((Load16(effect + 28) & kHasEmitters) != 0)
            {
                ctx.f1.f64 = passed;
                Call(ctx, base, particle_system_update_emitters, effect, 0u, 0u);
            }
        }
    }
    // But what has ended goes away
    Restart();
    for (uint32_t effect = Call(ctx, base, data_iterator_next, iterator); effect != 0; effect = Call(ctx, base, data_iterator_next,
        iterator))
    {
        if ((Load16(effect + 28) & kHasChains) != 0)
        {
            ctx.f1.f64 = passed;
            Call(ctx, base, effect_chains_update_flags, effect);
        }
        if ((Load16(effect + 28) & (kIsUsed | kHasChains)) == 0)
            Call(ctx, base, owner_entry_delete, Load32(iterator + 4));
    }
    return ctx.r3.u32;
})

// Shares the graphics chip's threads between points and pixels, as it is best for a kind of drawing.
//   In:  r3 which kind: 0 as usual, 1 to 5
//   Out: r3 = the kind before
// (name unconfirmed)
H3_REPLACE_INT(8214C1F0, device_set_thread_kind, {
    const uint32_t kind = ctx.r3.u32, before = Load32(kShaderThreadMode);
    if (before == kind)
        return before;
    uint32_t points = Load32(kShaderThreads), pixels = Load32(kShaderThreads + 4);
    // The chip has 128 threads. Kinds 2 and 3 keep one of the two numbers in the settings
    switch (kind)
    {
    case 0: points = 0, pixels = 0; break;
    case 1: points = 48, pixels = 80; break;
    case 2: points = Load32(kShaderThreads + 8), pixels = 128 - points; break;
    case 3: pixels = Load32(kShaderThreads + 12), points = 128 - pixels; break;
    case 4: points = 112, pixels = 16; break;
    case 5: points = 75, pixels = 53; break;
    default: break;
    }
    // 0 and 0: the chip shares them itself
    Store32(kShaderThreads, points);
    Store32(kShaderThreads + 4, pixels);
    GuestFrame frame(ctx, base, 144 - 80);
    Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, points, pixels);
    Store32(kShaderThreadMode, kind);
    if (kind == 0)  // ask how many that are
        Call(ctx, base, packed_counts_get, Load32(kDevice), frame.Address(0), kShaderThreads, kShaderThreads + 4);
    return before;
})

// Somebody has finished writing to a piece of memory that the chip uses (see 82145FB0).
//   In:  r3 the resource {.., +24 its memory}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214D8D0, buffer_unlock, { return Call(ctx, base, graphics_resource_unlock, ctx.r3.u32, Load32(ctx.r3.u32 + 24), 0u); })

// Notes numbers that a shader uses, four in a row each; the chip gets them with the next drawing.
//   In:  r3 device {bits: which rows have changed, .., +1920 the rows}; r4 first row; r5 the numbers; r6 how many rows; r7 the bits (8
//        bytes) to add
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8214D9D0, device_set_constants, {
    const uint32_t device = ctx.r3.u32, to = (device + (ctx.r4.u32 + 120) * 16) & ~15u, from = ctx.r5.u32, rows = ctx.r6.u32;
    const uint64_t changed = ctx.r7.u64;
    for (uint32_t row = 0; row < rows;)
    {
        // Four rows are read before they are written
        const uint32_t count = rows - row > 3 ? 4 : 1;
        std::array<uint32_t, 16> values;
        for (uint32_t i = 0; i < count * 4; ++i)
            values[i] = Load32(from + row * 16 + i * 4);
        for (uint32_t i = 0; i < count * 4; ++i)
            Store32(to + row * 16 + i * 4, values[i]);
        row += count;
    }
    // Now the chip gets these rows before the next drawing
    Store64(device, Load64(device) | changed);
    return device;
})

// Writes groups of registers that have changed into the chip's commands. Neighbors go together.
//   In:  r3 device {.., +48 where the next command goes, +52 where the room ends}; r4 a bit for each group of 16 registers (8 bytes,
//        highest first); r5 the number of the first register; r6 the values
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214EEA0, device_write_register_groups, {
    constexpr uint32_t kNothing = 0x80000000, kGroup = 16;  // a command that does nothing
    const uint32_t device = ctx.r3.u32;
    uint64_t groups = ctx.r4.u64;
    uint32_t first = ctx.r5.u32, values = ctx.r6.u32 - 4, place = Load32(device + 48), result = device;
    do
    {
        // Go to the next group that has changed
        const uint32_t skipped = uint32_t(std::countl_zero(groups));
        values += skipped * kGroup * 4;
        first += skipped * kGroup;
        groups <<= skipped & 63;
        // How many groups that have changed follow each other?
        const uint32_t together = uint32_t(std::countl_one(groups)), count = together * kGroup;
        if (place + (count + 3) * 4 < Load32(device + 52))
        {
            // The values have to begin at a multiple of 16: fill up first
            const uint32_t fill = (place & 15) == 4 ? 1 : (place & 15) == 0 ? 2 : (place & 15) == 12 ? 3 : 0;
            for (uint32_t i = 0; i < fill; ++i)
                Store32(place += 4, kNothing);
            // A command: how many registers less 1, and the first one. Then come the values
            Store32(place += 4, (count - 1) << 16 | first);
            Copy((place + 4) & ~15u, (values + 4) & ~15u, count * 4);
            place += count * 4;
        }
        else
        {
            // No room: this function makes some
            place = result = Call(ctx, base, device_write_registers, device, place, first, values, count, kGroup);
        }
        values += count * 4;
        first += count;
        groups = together > 63 ? 0 : groups << together;
    } while (groups != 0);
    Store32(device + 48, place);
    return result;
})

// Finds the place of one entry in the first list that is of the wanted kind.
//   In:  r3 {.., +20 how many lists, +24 the lists, 24 bytes each {(2 bytes) kind, .., +8 its entries, 36 bytes each}}; r4 isn't used; r5
//        which entry
//   Out: r3 = its second number's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82150D38, lists_find_entry, {
    const uint32_t lists = Load32(ctx.r3.u32 + 24), which = ctx.r5.u32;
    const int32_t count = int32_t(Load32(ctx.r3.u32 + 20));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t list = lists + uint32_t(i) * 24;
        // Only kind 0
        if (Load16(list) != 0)
            continue;
        const uint32_t entry = list != 0 ? Load32(list + 8) + which * 36 : 0;
        return entry != 0 ? entry + 4 : 0u;
    }
    return 0u;
})

// Chooses the settings for how much is drawn, by how many players share the screen: the level's own, the game's, or built-in ones.
//   In:  nothing
//   Out: r3 = where the settings are
// (name unconfirmed)
H3_REPLACE_INT(82150EB8, detail_settings_choose, {
    constexpr uint32_t kBuiltIn = 0x82737548, kUsesBuiltIn = 0x828C4713, kBytes = 56;
    const int32_t players = PlayersOnScreen(ctx);
    // One row of 56 bytes for each number of players
    uint32_t settings = kBuiltIn + uint32_t(players - 1) * kBytes;
    if (Load8(kUsesBuiltIn) == 0)
    {
        // The level's own settings, or those of the game
        uint32_t tag = Load32(Load32(kScenario) + 1804);
        if (tag == kNone)
        {
            const uint32_t shared = Load32(Load32(kGameGlobalsTag) + 1272), definition = shared != kNone ? TagData(shared) : 0;
            tag = Load32(definition + 116);
        }
        // {how many, the settings}
        if (tag != kNone && players <= int32_t(Load32(TagData(tag))))
            settings = Load32(TagData(tag) + 4) + uint32_t(players - 1) * kBytes;
    }
    return Call(ctx, base, memory_copy, kGraphicsChoices, settings, kBytes);
})

// Draws the pictures that are shown on screens inside the level, each with a camera of its own: a small part of the finished picture, and
// up to one camera that a script has placed.
//   In:  r3 the player's view {.., +4 its camera, .., +140 its matrices}; r4 which list for drawing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821528D0, view_draw_textures, {
    constexpr uint32_t kPoolBytes = 40;
    constexpr uint32_t kSmallView = 0x82049F90, kTextureView = 0x82049FFC;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 12240 - 80);
    // Most threads of the chip for the pixels (3), as in device_set_thread_kind
    if (Load32(kShaderThreadMode) != 3)
    {
        const uint32_t pixels = Load32(kShaderThreads + 12), points = 128 - pixels;
        Store32(kShaderThreads, points);
        Store32(kShaderThreads + 4, pixels);
        Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, points, pixels);
        Store32(kShaderThreadMode, 3);
    }

    for (uint32_t which = 1; which <= 3; ++which)
    {
        // A texture to draw into {.., +12 its picture, .., +24 .., .., +36 its depth}
        uint32_t texture = Load32(kViewTextureNumbers + which * 4);
        const auto Texture = [&]() { return Load32(Load32(kViewTextureList) + 68) + (texture & 0xFFFF) * kPoolBytes; };
        const uint32_t screens = TlsSlot(ctx, tls::kTextureCamera);
        if (Load8(screens) != 0 && Load8(screens + 1) != 0 && which == 1)
        {
            if (texture == kNone)
                texture = Call(ctx, base, texture_view_add, 1u, 384u, 384u, kNone, Load32(kPictureNumber));
            if (texture == kNone)
                continue;
            // The first kind: a small part of the finished picture. {x, y, height, width} of the window
            const uint32_t data = Texture(), small = frame.Address(544), window = frame.Address(0);
            Store16(window, 0);
            Store16(window + 2, 0);
            Store32(small, kSmallView);
            Store16(window + 6, Load32(kScreenWidth));
            Store16(window + 4, Load32(kScreenWidth + 4));
            PushView(ctx, base, small);
            const uint64_t edges = Load64(window);
            Call(ctx, base, draw_set_two_texture_sources, Whole{edges}, Whole{edges});
            Call(ctx, base, device_set_camera, view + 4, view + 140);
            // Draw into the texture, and into no other picture
            Call(ctx, base, device_set_render_target_entrance, Load32(kDevice), 0u, Load32(data + 24));
            Call(ctx, base, device_set_depth_target, Load32(data + 36));
            for (uint32_t i = 1; i <= 3; ++i)
                Call(ctx, base, render_target_choose, i, 0u);
            Call(ctx, base, movie_draw_picture, window);
            // Copy the result from the drawing memory of the chip into the texture
            const uint32_t picture = frame.Address(8);
            Store32(picture, Load32(data + 12));
            Call(ctx, base, rasterizer_resolve_texture, picture, 0u);
            PopView(ctx, base);
            continue;
        }

        // The script's camera {place, forward, up, .., +136 and +140 how wide, +144 and +146 (2 bytes) the picture's size, +148 a name}
        const uint32_t placed = frame.Address(128);
        if (!True(Call(ctx, base, texture_camera_get, which, placed)) || (Load32(kScreenTextureIsUsed) & 2) != 0)
            continue;
        texture = Load32(kViewTextureNumbers + which * 4);
        if (texture == kNone)
            texture = Call(ctx, base, texture_view_add, which, uint32_t(Short(placed + 144)), uint32_t(Short(placed + 146)), kNone,
                Load32(kPictureNumber));
        if (texture == kNone)
            continue;
        // In the way in which players' cameras are kept {place, .., +40 forward, +52 up, +64 how wide, .., +104 and +108 shape}
        const uint32_t camera = frame.Address(16), own = frame.Address(1216);
        Copy(camera + 64, placed + 140, 4);
        Copy(camera + 104, placed + 136, 4);
        StoreFloat(camera + 108, Real(kOne));
        Copy(camera, placed, 12);
        Copy(camera + 40, placed + 12, 12);
        Copy(camera + 52, placed + 24, 12);
        const uint32_t data = Texture();
        Call(ctx, base, player_view_initialize, own);
        Store32(own, kTextureView);
        // Which pictures it draws into
        Copy(own + 10720, data + 12, 12);
        Store32(own + 10732, kNone);
        Copy(own + 10736, data + 24, 16);
        Store32(own + 10752, 3);
        Store32(own + 10756, (Load8(TlsSlot(ctx, tls::kTextureCamera) + 2) != 0 ? 0x200u : 0u) | 188);
        Store32(own + 10760, kNone);
        Store32(own + 10764, 0);
        Store32(own + 10768, 0);
        // Draw the level once more, as seen by this camera. Meanwhile it is the view "now"
        Call(ctx, base, texture_view_make, own, camera);
        const uint32_t before = Load32(kViewNow);
        Store32(kViewNow, own);
        PushView(ctx, base, own);
        Call(ctx, base, texture_view_render, own, list);
        PopView(ctx, base);
        Store32(kViewNow, before);
        // Only one of them in each picture
        Store32(kScreenTextureIsUsed, Load32(kScreenTextureIsUsed) | 2);
    }
    return ctx.r3.u32;
})

// Finds what a light sees, to draw its shadows.
//   In:  r3 the light's camera; r4 (2 bytes) the room where it is; r5 the shape of the view; r6 and r7 passed on; r8 (byte) 1 when only
//        what doesn't move counts
//   Out: r3 = the light's list of visible things
// (name unconfirmed)
H3_REPLACE_INT(82153F38, light_find_visible, {
    constexpr uint32_t kFarthest = 0x82001040, kOnlyLevel = 0x100;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t camera = ctx.r3.u32, room = ctx.r4.u32, shape = ctx.r5.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    const uint32_t onlyLevel = ctx.r8.u32 & 0xFF;
    GuestFrame frame(ctx, base, 720 - 80);
    // What the camera of the light sees
    const uint32_t prepared = frame.Address(32);
    Call(ctx, base, camera_prepare_view, camera, shape, room, prepared);
    Store32(frame.Address(20), second);
    Store32(frame.Address(12), first);
    Store16(frame.Address(6), room);
    ctx.f1.f64 = Real(kFarthest);
    // Begin in its room, and go through all openings that it sees
    return Call(ctx, base, view_begin_collecting_rooms, kViewNotesPlace, 0u, onlyLevel != 0 ? kOnlyLevel : 0u, prepared, 1u,
        frame.Address(128), 0u, 0u);
})

namespace
{
    // The state of a text that is being put together
    enum PrintFlags
    {
        kPlus = 0x1, kSpace = 0x2, kLeft = 0x4, kZeros = 0x8, kLong = 0x10, kShort = 0x20, kSigned = 0x40, kAlternate = 0x80,
        kNegative = 0x100, kOctalZero = 0x200, kWide = 0x800, kLongLong = 0x1000, k64Bits = 0x8000
    };
}

// Puts a text together from a pattern such as "%s: %d" and writes it into a stream. This is a part of the C library's printf.
//   In:  r3 the stream {.., +12 bits: 0x40 it is only a piece of memory, ..}; r4 the pattern; r6 the values, 8 bytes each
//   Out: r3 = how many letters, or -1
// (name unconfirmed)
H3_REPLACE_INT(82151200, print_formatted, {
    constexpr uint32_t kNoHandle = 0x82721264;
    constexpr uint32_t kClasses = 0x82004028, kNoText = 0x820037A4, kNoWideText = 0x820037A8, kBufferSize = 512, kMostDigits = 163;
    const uint32_t stream = ctx.r3.u32;
    uint32_t pattern = ctx.r4.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 1328 - 80);
    const uint32_t countAt = frame.Address(0), lengthAt = frame.Address(4), prefix = frame.Address(8), buffer = frame.Address(64);
    Store32(countAt, 0);
    Store32(lengthAt, 0);
    // A wrong use: the library notes error 22 ("invalid argument")
    const auto Fail = [&]() {
        Store32(Call(ctx, base, crt_errno_address), 22);
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return kNone;
    };
    // Can anything be written there at all?
    if (stream == 0)
        return Fail();
    if ((Load32(stream + 12) & 0x40) == 0)
    {
        // A real file: it must be open for simple letters
        const auto File = [&]() { return Call(ctx, base, game_fileno, stream); };
        // Two bits of its entry matter. (The library asks for the file's number again each time)
        for (const uint32_t bits : {0xFEu, 1u})
        {
            uint32_t entry = kNoHandle;
            if (File() != kNone && File() != kNone - 1)
            {
                const uint32_t group = Load32(kLibraryFiles + uint32_t(int32_t(File()) >> 5) * 4);
                entry = group + (File() & 31) * 44;
            }
            if ((Load8(entry + 40) & bits) != 0)
                return Fail();
        }
    }
    if (pattern == 0)
        return Fail();
    // What goes to the two standard streams is only written for a debugger
    if (stream == Call(ctx, base, crt_data_block_get) + 32 || stream == Call(ctx, base, crt_data_block_get) + 64)
    {
        const uint32_t text = frame.Address(576);
        uint32_t length = Call(ctx, base, text_format_values, text, kBufferSize, pattern, values);
        if (length == kNone)
        {
            length = kBufferSize - 1;
            Store8(text + kBufferSize - 1, 0);
        }
        Call(ctx, base, OutputDebugStringA, text);
        return length;
    }

    const auto Count = [&]() { return int32_t(Load32(countAt)); };
    // The address of the next value; each takes 8 bytes
    const auto Next = [&]() {
        const uint32_t at = (values + 7) & ~7u;
        values = at + 8;
        return at;
    };
    // The same letter several times
    const auto Pad = [&](uint32_t letter, int32_t times) {
        while (times > 0)
        {
            --times;
            Call(ctx, base, crt_write_letter, letter, stream, countAt);
            if (Count() == -1)
                break;
        }
    };
    enum { kNormal, kPercent, kFlag, kWidth, kDot, kPrecision, kSize, kType, kInvalid };
    // Notes about the current "%...": what was read last, its bits, and the value as a text
    uint32_t state = kNormal, flags = 0, text = 0, length = 0, prefixLength = 0, borrowed = 0;
    int32_t count = 0, width = 0, precision = 0;
    bool noOutput = false, isWide = false;
    uint32_t isCapital = 0;

    for (uint32_t letter = Load8(pattern); int8_t(letter) != 0; letter = Load8(pattern))
    {
        ++pattern;
        if (count < 0)
            break;
        // What may follow what stands in a table
        int32_t sign = int8_t(letter);
        const uint32_t kind = sign >= 32 && sign <= 120 ? Load8(kClasses + uint32_t(sign - 32)) & 15 : 0;
        state = Load8(kClasses + kind * 9 + state) >> 4;
        if (state == kInvalid)
            return Fail();
        if (state == kSize)
        {
            // Letters that say how large the value is: I64, I32, h, l, ll, w
            if (letter == 'I')
            {
                const uint32_t next = Load8(pattern);
                if (next == '6' && Load8(pattern + 1) == '4')
                {
                    pattern += 2;
                    flags |= k64Bits;
                }
                else if (next == '3' && Load8(pattern + 1) == '2')
                {
                    pattern += 2;
                    flags &= ~uint32_t(k64Bits);
                }
                else if (next != 'd' && next != 'i' && next != 'o' && next != 'u' && next != 'x' && next != 'X')
                {
                    state = kNormal;  // just this letter
                }
            }
            else if (letter == 'h')
            {
                flags |= kShort;
            }
            else if (letter == 'l')
            {
                if (Load8(pattern) == 'l')
                {
                    ++pattern;
                    flags |= kLongLong;
                }
                else
                {
                    flags |= kLong;
                }
            }
            else if (letter == 'w')
            {
                flags |= kWide;
            }
        }

        switch (state)
        {
        case kNormal:
            isWide = false;
            if (Call(ctx, base, isleadbyte, letter) != 0)
            {
                // The first of two bytes that are one letter
                Call(ctx, base, crt_write_letter, letter, stream, countAt);
                letter = Load8(pattern);
                ++pattern;
                if (letter == 0)
                    return Fail();
            }
            Call(ctx, base, crt_write_letter, letter, stream, countAt);
            count = Count();
            continue;
        case kPercent:
            flags = 0;
            precision = -1;
            isCapital = 0;
            isWide = false;
            noOutput = false;
            width = 0;
            prefixLength = 0;
            continue;
        // Marks before the width: a space, #, +, - and 0
        case kFlag:
            if (letter == ' ')
                flags |= kSpace;
            else if (letter == '#')
                flags |= kAlternate;
            else if (letter == '+')
                flags |= kPlus;
            else if (letter == '-')
                flags |= kLeft;
            else if (letter == '0')
                flags |= kZeros;
            continue;
        // How wide at least; "*" takes the number from the values
        case kWidth:
            if (letter == '*')
            {
                width = int32_t(Load32(Next() + 4));
                if (width < 0)
                {
                    flags |= kLeft;
                    width = -width;
                }
            }
            else
            {
                width = width * 10 + sign - '0';
            }
            continue;
        case kDot:
            precision = 0;
            continue;
        // How many digits, or how many letters of a text at most
        case kPrecision:
            if (letter == '*')
                precision = std::max(int32_t(Load32(Next() + 4)), -1);
            else
                precision = precision * 10 + sign - '0';
            continue;
        case kType:
            break;
        default:
            continue;
        }

        // Now the value itself
        uint32_t numberBase = 0, capitals = 0;
        // The last letter says what kind of value it is
        switch (letter)
        {
        case 'C':
        case 'c':
        {
            if (letter == 'C' && (flags & (kWide | kShort | kLong)) == 0)
                flags |= kWide;
            const uint32_t at = Next();
            if ((flags & (kWide | kLong)) != 0)
            {
                if (Call(ctx, base, game_wctomb_s, lengthAt, buffer, kBufferSize, uint32_t(Load16(at + 6))) != 0)
                    noOutput = true;
            }
            else
            {
                Store32(lengthAt, 1);
                Store8(buffer, Load32(at + 4));
            }
            text = buffer;
            break;
        }
        case 'Z':
        {
            // The console's own kind of text {(2 bytes) how many bytes, .., +4 the letters}
            const uint32_t counted = Load32(Next() + 4);
            if (counted == 0 || Load32(counted + 4) == 0)
            {
                text = Load32(kNoText);
                uint32_t end = text;
                while (Load8(end) != 0)
                    ++end;
                length = end - text;
            }
            else
            {
                text = Load32(counted + 4);
                isWide = (flags & kWide) != 0;
                length = uint32_t(isWide ? Short(counted) / 2 : Short(counted));
            }
            Store32(lengthAt, length);
            break;
        }
        case 'S':
        case 's':
        {
            if (letter == 'S' && (flags & (kWide | kShort | kLong)) == 0)
                flags |= kWide;
            int32_t most = precision == -1 ? 0x7FFFFFFF : precision;
            text = Load32(Next() + 4);
            const bool inWords = (flags & (kWide | kLong)) != 0;
            if (text == 0)
                text = Load32(inWords ? kNoWideText : kNoText);
            const uint32_t bytes = inWords ? 2 : 1;
            if (inWords)
                isWide = true;
            uint32_t end = text;
            while (most != 0)
            {
                --most;
                if ((inWords ? uint32_t(Load16(end)) : uint32_t(Load8(end))) == 0)
                    break;
                end += bytes;
            }
            length = (end - text) / bytes;
            Store32(lengthAt, length);
            break;
        }
        case 'n':
        {
            // Not a value: tells how many letters there are until now
            const uint32_t to = Load32(Next() + 4);
            if (Call(ctx, base, crt_get_printf_count_output) == 0)
                return Fail();
            if ((flags & kShort) != 0)
                Store16(to, uint32_t(count));
            else
                Store32(to, uint32_t(count));
            noOutput = true;
            break;
        }
        case 'A':
        case 'E':
        case 'G':
            isCapital = 1;
            sign += 32;
            [[fallthrough]];
        case 'a':
        case 'e':
        case 'f':
        case 'g':
        {
            // A fraction: another part of the library makes the letters
            uint32_t size = kBufferSize;
            flags |= kSigned;
            text = buffer;
            if (precision < 0)
                precision = 6;
            else if (precision == 0 && sign == 'g')
                precision = 1;
            else if (precision > int32_t(kBufferSize))
                precision = kBufferSize;
            if (precision > int32_t(kMostDigits))
            {
                const uint32_t needed = uint32_t(precision) + 349;
                borrowed = Call(ctx, base, crt_malloc, needed);
                if (borrowed != 0)
                {
                    text = borrowed;
                    size = needed;
                }
                else
                {
                    precision = kMostDigits;
                }
            }
            const uint32_t number = frame.Address(48), at = Next();
            Store64(number, Load64(at));
            CallIndirect(ctx, base, Load32(kFractionFunctions + 24), number, text, size, uint32_t(sign), uint32_t(precision), isCapital,
                kLibraryLanguage);
            const bool isAlternate = (flags & kAlternate) != 0;
            // "#" keeps the point even without digits behind it; "%g" cuts off zeros at the end
            if (isAlternate && precision == 0)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 36), text, kLibraryLanguage);
            if (sign == 'g' && !isAlternate)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 32), text, kLibraryLanguage);
            if (Load8(text) == '-')
            {
                flags |= kNegative;
                ++text;
            }
            uint32_t end = text;
            while (Load8(end) != 0)
                ++end;
            length = end - text;
            Store32(lengthAt, length);
            break;
        }
        case 'd':
        case 'i':
            flags |= kSigned;
            numberBase = 10;
            break;
        case 'u':
            numberBase = 10;
            break;
        case 'p':
            precision = 8;
            [[fallthrough]];
        case 'X':
        case 'x':
            // From the letter after '9' to 'A' or 'a'
            capitals = letter == 'x' ? 39 : 7;
            numberBase = 16;
            if ((flags & kAlternate) != 0)
            {
                Store8(prefix + 1, capitals + 81);
                Store8(prefix, '0');
                prefixLength = 2;
            }
            break;
        case 'o':
            numberBase = 8;
            if ((flags & kAlternate) != 0)
                flags |= kOctalZero;
            break;
        default:
            break;
        }

        if (numberBase != 0)
        {
            // A whole number, from its last digit to the first
            const uint32_t at = Next();
            uint64_t number;
            if ((flags & (k64Bits | kLongLong)) != 0)
                number = Load64(at);
            else if ((flags & kShort) != 0)
                number = (flags & kSigned) != 0 ? uint64_t(int64_t(Short(at + 6))) : uint64_t(Load16(at + 6));
            else
                number = (flags & kSigned) != 0 ? uint64_t(int64_t(int32_t(Load32(at + 4)))) : uint64_t(Load32(at + 4));
            if ((flags & kSigned) != 0 && int64_t(number) < 0)
            {
                number = 0 - number;
                flags |= kNegative;
            }
            if ((flags & (k64Bits | kLongLong)) == 0)
                number &= 0xFFFFFFFF;
            if (precision < 0)
            {
                precision = 1;
            }
            else
            {
                flags &= ~uint32_t(kZeros);
                precision = std::min(precision, int32_t(kBufferSize));
            }
            if (number == 0)
                prefixLength = 0;
            const uint32_t last = buffer + kBufferSize - 1;
            uint32_t to = last;
            while (precision-- > 0 || number != 0)
            {
                uint32_t digit = uint32_t(number % numberBase) + '0';
                number /= numberBase;
                if (digit > '9')
                    digit += capitals;
                Store8(to--, digit);
            }
            length = last - to;
            text = to + 1;
            if ((flags & kOctalZero) != 0 && (length == 0 || Load8(text) != '0'))
            {
                Store8(--text, '0');
                ++length;
            }
            Store32(lengthAt, length);
        }

        // Write it: spaces, the sign or "0x", zeros, the letters, spaces
        if (!noOutput)
        {
            length = Load32(lengthAt);
            if ((flags & kSigned) != 0)
            {
                const uint32_t first = (flags & kNegative) != 0 ? '-' : (flags & kPlus) != 0 ? '+' : (flags & kSpace) != 0 ? ' ' : 0;
                if (first != 0)
                {
                    Store8(prefix, first);
                    prefixLength = 1;
                }
            }
            const int32_t padding = width - int32_t(length) - int32_t(prefixLength);
            if ((flags & (kLeft | kZeros)) == 0)
                Pad(' ', padding);
            Call(ctx, base, crt_write_letters, prefix, prefixLength, stream, countAt);
            if ((flags & kZeros) != 0 && (flags & kLeft) == 0)
                Pad('0', padding);
            if (isWide && int32_t(Load32(lengthAt)) > 0)
            {
                // One after the other, as each may need several bytes
                const uint32_t bytesAt = frame.Address(32), bytes = frame.Address(36);
                for (uint32_t left = Load32(lengthAt), from = text; left != 0; --left, from += 2)
                {
                    if (Call(ctx, base, game_wctomb_s, bytesAt, bytes, 6u, uint32_t(Load16(from))) != 0 || Load32(bytesAt) == 0)
                    {
                        Store32(countAt, kNone);
                        break;
                    }
                    Call(ctx, base, crt_write_letters, bytes, Load32(bytesAt), stream, countAt);
                }
            }
            else
            {
                Call(ctx, base, crt_write_letters, text, Load32(lengthAt), stream, countAt);
            }
            count = Count();
            if (count >= 0 && (flags & kLeft) != 0)
            {
                Pad(' ', padding);
                count = Count();
            }
        }
        if (borrowed != 0)
        {
            Call(ctx, base, game_free, borrowed);
            borrowed = 0;
        }
    }
    // The pattern must not end in the middle of something
    if (state != kNormal && state != kType)
        return Fail();
    return uint32_t(count);
})

// Works out the shape of what can be seen through a window: its corners, the box around them, and the six planes that limit it.
//   In:  r3 the camera {.., +56 how to get from it into the world, .., +96 its place, +108 (byte) it has a nearest plane of its own at
//        +116, .., +136 how far it sees}; r4 (2 bytes) a room; r5 the window {left, right, down, up}, at a distance of 1; r6 where to put
//        it {six planes with 16 bytes each, +96 the room, .., +108 the window, .., +128 four corners, +176 the camera's place, +188 the
//        box, +212 the planes in another way, +308 from the camera to each corner}
//   Out: r3 = 1, or 0 when there is no window
// (name unconfirmed)
H3_REPLACE_INT(82154188, visible_shape_make, {
    constexpr uint32_t kEmptyBox = 0x827C5D34, kMinusOne = 0x82032938;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t camera = ctx.r3.u32, room = ctx.r4.u32, window = ctx.r5.u32, shape = ctx.r6.u32;
    if (!(Real(window) < Real(window + 4)) || !(Real(window + 8) < Real(window + 12)))
        return 0u;
    const uint32_t matrix = camera + 56, corners = shape + 128, place = shape + 176, box = shape + 188, planes = shape + 212;
    GuestFrame frame(ctx, base, 192 - 80);
    Copy(shape + 108, window, 16);
    Store16(shape + 96, room);

    // The four corners at the farthest distance, and then in the world
    const double far = Real(camera + 136), left = Single(Real(shape + 108) * far), right = Single(Real(shape + 112) * far);
    const double down = Single(Real(shape + 116) * far), up = Single(Real(shape + 120) * far);
    const double sides[4][2] = { { left, up }, { left, down }, { right, up }, { right, down } };
    for (uint32_t i = 0; i < 4; ++i)
    {
        StoreFloat(corners + i * 12, sides[i][0]);
        StoreFloat(corners + i * 12 + 4, sides[i][1]);
        StoreFloat(corners + i * 12 + 8, -Real(camera + 136));
    }
    Call(ctx, base, matrix4x3_transform_points, matrix, 4u, corners, corners);
    Copy(place, camera + 96, 12);
    // The box around the corners and the camera, which stands behind them
    Copy(box, kEmptyBox, 24);
    for (uint32_t i = 0; i < 5; ++i)
        Call(ctx, base, real_rectangle3d_enclose_point, box, corners + i * 12);

    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne);
    const auto Set = [&](uint32_t plane, double x, double y, double z) {
        StoreFloat(plane, x);
        StoreFloat(plane + 4, y);
        StoreFloat(plane + 8, z);
    };
    // Four planes through the camera, one for each side of the window
    const auto SetSide = [&](uint32_t which, double x, double y, double z) {
        const uint32_t plane = planes + which * 16;
        Set(plane, x, y, z);
        Call(ctx, base, vector3d_normalize, plane);
        StoreFloat(plane + 12, zero);
        Call(ctx, base, matrix4x3_transform_plane, matrix, plane, plane);
    };
    SetSide(0, minusOne, zero, -Real(shape + 108));
    SetSide(1, one, zero, Real(shape + 112));
    SetSide(2, zero, minusOne, -Real(shape + 116));
    SetSide(3, zero, one, Real(shape + 120));
    // The nearest and the farthest
    const uint32_t nearest = planes + 64, farthest = planes + 80;
    if (Load8(camera + 108) == 0)
    {
        Set(nearest, zero, zero, one);
        StoreFloat(nearest + 12, zero);
        Call(ctx, base, matrix4x3_transform_plane, matrix, nearest, nearest);
    }
    else
    {
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(nearest + i, -Real(camera + 116 + i));
    }
    Set(farthest, zero, zero, minusOne);
    StoreFloat(farthest + 12, Real(camera + 136));
    Call(ctx, base, matrix4x3_transform_plane, matrix, farthest, farthest);

    for (uint32_t i = 0; i < 4; ++i)
    {
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(shape + 308 + i * 12 + k, Single(Real(corners + i * 12 + k) - Real(place + k)));
    }

    // The planes once more, so that a place can be tested with one operation for four numbers: the last one is minus the distance from the
    // middle of the world
    for (uint32_t i = 0; i < 6; ++i)
    {
        const uint32_t plane = planes + i * 16, to = (shape + i * 16) & ~15u;
        const double x = Real(plane), y = Real(plane + 4), z = Real(plane + 8), distance = Real(plane + 12);
        const double fromZ = Single(Single(distance * z) * z), withX = Single(Single(distance * x) * x + fromZ);
        const double last = Single(-(Single(distance * y) * y + withX));
        Copy(to, plane, 12);
        StoreFloat(to + 12, last);
    }
    return 1u;
})

// Turns and moves places by a matrix.
//   In:  r3 the matrix {scale, forward, left, up, place}; r4 how many; r5 the places, 12 bytes each; r6 where to put them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821545C0, matrix4x3_transform_points, {
    const uint32_t matrix = ctx.r3.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    const int32_t count = int32_t(ctx.r4.u32);
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    std::array<float, 13> m;
    for (uint32_t i = 0; i < 13; ++i)
        m[i] = Number(matrix + i * 4);
    // The original does four at a time and then the rest, which starts below 0 if the count does
    const int32_t fours = count >> 2;
    for (int32_t i = std::min(fours, 0) * 4; i < count; ++i)
    {
        const uint32_t at = uint32_t(i) * 12;
        const float x = Number(from + at) * m[0], y = Number(from + at + 4) * m[0], z = Number(from + at + 8) * m[0];
        for (uint32_t k = 0; k < 3; ++k)
        {
            const float first = x * m[1 + k] + m[10 + k], second = y * m[4 + k] + first;
            Store32(to + at + k * 4, std::bit_cast<uint32_t>(z * m[7 + k] + second));
        }
    }
    // The original leaves in r3 where it put the third of the last four
    return fours > 0 ? to + uint32_t(fours) * 48 - 24 : matrix;
})

// Cuts off the part of a flat shape that lies on the wrong side of a line.
//   In:  r3 how many corners; r4 the corners {x, y}; r5 the line {a, b, c}: x * a + y * b = c; r7 where to put the rest (at most 128
//        corners); f1 isn't used
//   Out: r3 = how many corners are left
// (name unconfirmed)
H3_REPLACE_INT(82155DF8, polygon_cut_by_line, {
    constexpr uint32_t kMinusAlmostNothing = 0x8273A1C4, kMost = 128;
    enum { kOutside = 0, kInside = 1 };  // and -1: on the line
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = int32_t(ctx.r3.u32);
    const uint32_t line = ctx.r5.u32, to = ctx.r7.u32;
    uint32_t corners = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1168 - 80);
    // Notes on which side each corner is. (When the corners are to be replaced, the copy of them lies at the same place, and gets
    // overwritten little by little)
    const uint32_t sides = frame.Address(0);
    if (corners == to)
    {
        Call(ctx, base, memory_copy, sides, corners, uint32_t(count) * 8);
        corners = sides;
    }
    const double most = Real(kAlmostNothing), least = Real(kMinusAlmostNothing);
    const int32_t eights = count >> 3, four = (count >> 2) & 1, together = int32_t(uint32_t(count) & ~3u);
    bool anyInside = false, anyOutside = false;
    const auto Note = [&](uint32_t which, bool isInside, bool isOutside) {
        anyInside |= isInside;
        anyOutside |= isOutside;
        Store32(sides + which * 4, isInside ? uint32_t(kInside) : isOutside ? uint32_t(kOutside) : kNone);
    };
    for (int32_t i = together; i < count; ++i)
    {
        const uint32_t corner = corners + uint32_t(i) * 8;
        const double sum = Single(Real(corner + 4) * Real(line + 4) + Single(Real(line) * Real(corner)));
        const double distance = Single(sum - Real(line + 8));
        Note(uint32_t(i), distance > most, !(distance > most) && distance < least);
    }
    // The others eight or four at a time, with single steps of rounding
    const float a = Number(line), b = Number(line + 4), c = Number(line + 8), limit = float(most);
    const auto NoteSeveral = [&](uint32_t i, uint32_t block) {
        std::array<float, 8> distances;
        for (uint32_t k = 0; k < block; ++k)
        {
            const uint32_t corner = ((corners + (i + k) / 2 * 16) & ~15u) + (k & 1) * 8;
            distances[k] = (Number(corner) * a + Number(corner + 4) * b) - c;
        }
        for (uint32_t k = 0; k < block; ++k)
            Note(i + k, distances[k] > limit, distances[k] < 0.0f - limit);
    };
    for (int32_t i = 0; i < eights; ++i)
        NoteSeveral(uint32_t(i) * 8, 8);
    if (four > 0)
        NoteSeveral(uint32_t(eights) * 8, 4);

    // Nothing to cut off: the shape stays as it is
    if (!anyOutside)
    {
        Call(ctx, base, memory_copy, to, corners, uint32_t(count) * 8);
        return uint32_t(int32_t(int16_t(count)));
    }
    // Nothing is left of it
    if (!anyInside)
        return 0u;

    // Along the edges: keep what is inside, and add a corner wherever an edge crosses the line
    uint32_t result = 0;
    int32_t before = count - 1;
    for (int32_t i = 0; i < count && result < kMost; before = i, ++i)
    {
        const uint32_t corner = corners + uint32_t(i) * 8, other = corners + uint32_t(before) * 8;
        const uint32_t side = Load32(sides + uint32_t(i) * 4), otherSide = Load32(sides + uint32_t(before) * 4);
        // Where the edge from the outer corner to the inner one meets the line
        const auto Cross = [&](uint32_t start, uint32_t end) {
            const double x = Real(start), y = Real(start + 4), stepX = Single(x - Real(end)), stepY = Single(y - Real(end + 4));
            const double across = Single(Real(line) * stepX + Single(Real(line + 4) * stepY));
            if (!(across < least) && !(across > most))
                return false;
            const double sum = start == corner ? Single(Real(line + 4) * y + Single(Real(line) * x))
                                               : Single(x * Real(line) + Single(y * Real(line + 4)));
            const double part = Single(Single(sum - Real(line + 8)) / across);
            StoreFloat(to + result * 8, Single(-(stepX * part - x)));
            StoreFloat(to + result * 8 + 4, Single(-(stepY * part - y)));
            ++result;
            return true;
        };
        // An outer corner goes; only the edge that comes from an inner one leaves a new corner
        if (side == kOutside)
        {
            if (otherSide == kInside)
                Cross(corner, other);
            continue;
        }
        if (side == kInside && otherSide == kOutside)
            Cross(other, corner);
        if (result < kMost)
        {
            Copy(to + result * 8, corner, 8);
            ++result;
        }
    }
    return uint32_t(int32_t(int16_t(result)));
})

namespace
{
    // How a ball lies to the six planes of what can be seen: 0 outside, 1 partly inside, 2 inside. Each plane points outward
    uint32_t TestBall(const std::array<float, 4>& middle, const std::array<std::array<float, 4>, 6>& planes, float radius)
    {
        std::array<float, 6> distances;
        for (size_t i = 0; i < 6; ++i)
        {
            const auto& plane = planes[i];
            distances[i] = (middle[3] * plane[3] + middle[2] * plane[2]) + (middle[1] * plane[1] + middle[0] * plane[0]);
        }
        for (float distance : distances)
            if (distance > radius)
                return 0;
        for (float distance : distances)
            if (!(-radius > distance))
                return 1;
        return 2;
    }
}

// Can a ball be seen?
//   In:  r3 the shape of what can be seen {six planes of 16 bytes}; r4 the ball's middle; f1 its radius
//   Out: r3 = 0 outside, 1 partly inside, 2 inside
// (name unconfirmed)
H3_REPLACE_INT(82156D30, visible_shape_test_ball, {
    const uint32_t shape = ctx.r3.u32 & ~15u, place = ctx.r4.u32;
    // Each plane is {a, b, c, d}: a * x + b * y + c * z + d tells how far away from it the middle is
    const std::array<float, 4> middle{ Number(place), Number(place + 4), Number(place + 8), Number(kOne) };
    std::array<std::array<float, 4>, 6> planes;
    for (uint32_t i = 0; i < 6; ++i)
        for (uint32_t k = 0; k < 4; ++k)
            planes[i][k] = Number(shape + i * 16 + k * 4);
    return TestBall(middle, planes, float(ctx.f1.f64));
})

// The same with everything in the console's wide registers.
//   In:  v1 the middle and 1; v2 the radius; v3 to v8 the planes
//   Out: r3 = 0 outside, 1 partly inside, 2 inside
// (name unconfirmed)
H3_REPLACE_INT(82156DE0, visible_shape_test_ball_wide, {
    // The first number is the last one here
    const auto Take = [](const auto& wide) { return std::array<float, 4>{ wide.f32[3], wide.f32[2], wide.f32[1], wide.f32[0] }; };
    const std::array<std::array<float, 4>, 6> planes{ Take(ctx.v3), Take(ctx.v4), Take(ctx.v5), Take(ctx.v6), Take(ctx.v7), Take(ctx.v8) };
    return TestBall(Take(ctx.v1), planes, ctx.v2.f32[3]);
})

namespace
{
    // The level's definition {.., +24 its parts, 108 bytes each {.., +12 their tag}}
    uint32_t PartTag(uint32_t part) { return Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12); }

    // Which of a shape's pieces does a number belong to? Pieces: {(2 bytes) which, .., +4 the first number, +6 how many}
    int32_t FindPiece(uint32_t pieces, uint32_t number)
    {
        const int32_t count = int32_t(Load32(pieces));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t piece = Load32(pieces + 4) + uint32_t(i) * 16, first = Load16(piece + 4);
            if (number < first || number >= first + Load16(piece + 6))
                continue;
            if (Short(piece) != -1)
                return Short(piece);
        }
        return -1;
    }

    // From 0 to 1. A number that isn't one (NaN) becomes 0
    double ToUnit(double value) { return !(value > Real(kZero)) ? Real(kZero) : value >= Real(kOne) ? Real(kOne) : value; }
}

// Finds which triangles of a room can be seen, for one of the cameras: asks a tree of boxes, with the camera's planes or with a ball.
//   In:  r3 {the visible shapes {(2 bytes) how many, .., +3378 for each room 26 bytes: how many shapes, .., +14 the first one, .., +7232
//        the shapes, 368 bytes each}}; r4 the room's entry {(2 bytes) bits: 8 anything is seen, +2 (byte) part of the level, +3 (byte)
//        room, +6 (2 bytes) its number, .., +12 a bit for each triangle}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82157498, room_find_visible_triangles, {
    constexpr uint32_t kHowAsked = 0x2FC68, kBall = 0x2FC54, kIsOwn = 0x80000000, kRoom = 4096;
    constexpr uint32_t kSomethingSeen = 8, kIsNew = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t shapesAt = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 33184 - 80);
    // Two lists of the physics engine {the entries, how many, room for how many}, with room for 4096 in themselves
    const uint32_t ranges = frame.Address(16640 - 80), singles = frame.Address(240 - 80);
    for (uint32_t list : { ranges, singles })
    {
        Store32(list, list + 12);
        Store32(list + 4, 0);
        Store32(list + 8, kIsOwn | kRoom);
    }
    // {how many planes, the planes}
    const uint32_t question = frame.Address(32), planes = frame.Address(64);
    Store32(question, 6);
    Store32(question + 4, planes);

    const uint32_t shapes = Load32(shapesAt), part = uint32_t(Byte(entry + 2)), own = Load32(kPartModels + part * 4);
    const uint32_t ofRoom = shapes + uint32_t(Load16(entry + 6)) * 26 + 3378;
    const uint32_t room = Load32(TagData(PartTag(part)) + 184) + uint32_t(Load8(entry + 3)) * 220;
    const int32_t shape = Short(room + 156);
    // What the room is made of {first triangle, .., +12 how many}, and its tree {.., +12 the tree, .., +20 how many}
    const uint32_t triangles = Load32(own + 8) + uint32_t(shape) * 76;
    uint32_t isSeen = 0;
    const bool hasTree = int32_t(Load32(own + 64)) > shape &&
        int32_t(Load32(Load32(own + 68) + uint32_t(shape) * 32 + 20)) > int32_t(Load32(triangles + 12) * 2);
    if (hasTree)
    {
        // The tree's two pieces find their own data right behind themselves
        const uint32_t tree = Load32(Load32(own + 68) + uint32_t(shape) * 32 + 12);
        const uint32_t second = ((Load32(tree + 36) + 63) & ~15u) + tree;
        Store32(tree + 32, tree + 48);
        Store32(second + 32, second + 48);
        const uint32_t bits =
            int32_t(Load32(triangles + 12)) > 0 ? Call(ctx, base, render_scratch_allocate, Load32(triangles)) : uint32_t(0);
        if (int32_t(Load32(triangles + 12)) > 0)
            Store32(entry + 12, bits);
        if (bits != 0)
        {
            const uint32_t all = Load32(shapesAt), how = Load32(all + kHowAsked);
            const auto Collect = [&]() {
                return Call(ctx, base, index_ranges_to_bits, own, uint32_t(Short(room + 156)), Load32(entry + 12), Load32(triangles),
                    Load32(triangles + 12), ranges, singles);
            };
            if (how == 0)
            {
                // With each shape through which the camera sees into this room
                for (int32_t group = 0; group < Short(shapes); ++group)
                {
                    const uint32_t counts = ofRoom + 2 + uint32_t(group) * 2;
                    for (int32_t i = 0; i < Short(counts); ++i)
                    {
                        const uint32_t seen = shapes + uint32_t(Short(counts + 12) + i) * 368 + 7232;
                        for (uint32_t k = 0; k < 6; ++k)
                        {
                            Copy(planes + k * 16, seen + 212 + k * 16, 12);
                            StoreFloat(planes + k * 16 + 12, -Real(seen + 212 + k * 16 + 12));
                        }
                        Call(ctx, base, sub_82677D10, second, question, singles, ranges);
                    }
                    isSeen |= Collect() & 0xFF;
                }
            }
            else if (how == 1)
            {
                // With a ball around a light
                const uint32_t ball = frame.Address(48);
                Copy(ball, all + kBall, 16);
                Call(ctx, base, sub_82678160, second, ball, singles, ranges);
                isSeen = Collect();
            }
            else
            {
                // Everything
                const int32_t words = (int32_t(Load32(triangles)) + 31) >> 5;
                Call(ctx, base, memory_fill, bits, kNone, uint32_t(words) * 4);
                isSeen = 1;
            }
        }
    }
    Store16(entry, Load16(entry) & ~kIsNew);
    Store16(entry, (isSeen & 0xFF) != 0 ? Load16(entry) | kSomethingSeen : Load16(entry) & ~kSomethingSeen);

    // Lists that have become longer got memory
    for (uint32_t list : { singles, ranges })
    {
        const uint32_t size = Load32(list + 8);
        if ((size & kIsOwn) != 0)
            continue;
        const uint32_t allocator = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, allocator, Load32(list), size * 4, 21u);
    }
    return ctx.r3.u32;
})

// How strongly is an object still seen at a distance? Objects fade out before they aren't drawn anymore; their shadows, and what makes them
// shine, earlier.
//   In:  r3 the object; f1 how far away; r5 where to put three bytes: 255 fully there, 0 not at all
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82159B10, object_get_fading_at_distance, {
    constexpr uint32_t kStaysAlways = 1u << 19, kByKind = 0x82737510, kLeast = 0x8203AA78;
    constexpr uint32_t kPerRadius = 0x820397E8, kLast = 0x82042914, kFewPixels = 0x8202AF7C, kPerPixel = 0x82000B5C, kFull = 0x82000A2C;
    constexpr uint32_t kBegins = 0x820226CC, kTakes = 0x82022518;  // 0.7 and 0.3
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, out = ctx.r5.u32;
    const double distance = ctx.f1.f64;
    GuestFrame frame(ctx, base, 256 - 80);
    // Begin with "not seen at all"
    for (uint32_t i = 0; i < 3; ++i)
        Store8(out + i, 0);
    const uint32_t data = Data(ctx, object), kind = Load8(ObjectEntry(ctx, object) + 3);
    // Some things never fade
    if ((Load32(data + 4) & kStaysAlways) != 0)
    {
        for (uint32_t i = 0; i < 3; ++i)
            Store8(out + i, 255);
        return ctx.r3.u32;
    }
    // The distances stand with its model. A thing that is a part of another goes by the outermost one
    uint32_t model = Load32(TagData(Load32(data)) + 64);
    // (nothing that could be seen)
    if (model == kNone)
        return ctx.r3.u32;
    uint32_t distances = TagData(model) + 64, outermost = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        outermost = next;
    if (outermost != object)
    {
        model = Load32(TagData(Load32(Data(ctx, outermost))) + 64);
        if (model != kNone)
            distances = TagData(model) + 64;
    }
    const double zero = Real(kZero), one = Real(kOne);
    // {where it is gone, where it begins to fade, .., the shadow, what shines}
    double end = Real(distances), begin = Real(distances + 4), shining = Real(distances + 16);
    const double shadow = Real(distances + 12);

    // Nearer when much is on the screen
    if (begin > zero && Single(end - begin) > Real(kAlmostNothing))
    {
        // With several players on one screen some kinds fade earlier
        double detail = Real(kGraphicsChoices + 20);
        if (PlayersOnScreen(ctx) > 1)
            detail = Single(Real(kByKind + kind * 4) * detail);
        const double least = Real(kLeast);
        if (detail > least)
        {
            if (!(detail < one))
                detail = one;
        }
        else
            detail = least;
        end = Single(detail * end);
        shining = Single(shining * detail);
        begin = Single(detail * begin);
        if (!(shining < end))
            shining = end;
    }

    // The shadow
    const double radius = Real(data + 44), size = Single(radius * Real(kPerRadius)), shadowEnd = Single(shadow + size);
    const double away = Single(Real(kShadowDistanceScale) * distance);
    double shadowPart = one;
    if (away < shadowEnd)
    {
        if (away > shadow)
        {
            shadowPart = Single(one - Single(Single(away - shadow) / size));
            if (shadowPart > Real(kLast))
            {
                if (shadowPart >= one)
                    shadowPart = one;
            }
            else
                shadowPart = zero;
        }
    }
    else
        shadowPart = zero;

    // The object itself: between two distances, or by how small it is on the screen
    double part;
    if (end > zero && Single(end - begin) > Real(kAlmostNothing))
    {
        part = one;
        if (distance < end)
        {
            if (distance > begin)
                part = ToUnit(Single(one - Single(Single(distance - begin) / Single(end - begin))));
        }
        else
            part = zero;
    }
    else
    {
        ctx.f1.f64 = radius;
        Call(ctx, base, render_get_projected_size, Load32(kViewNow) + 468, data + 32);
        part = ToUnit(Single(Single(ctx.f1.f64 - Real(kFewPixels)) * Real(kPerPixel)));
    }

    // What shines
    const double shiningEnd = shining > zero ? shining : size;
    double shiningPart = one;
    if (shiningEnd > zero)
    {
        if (distance < shiningEnd)
        {
            if (distance > Single(shiningEnd * Real(kBegins)))
                shiningPart = ToUnit(Single(Single(shiningEnd - distance) / Single(shiningEnd * Real(kTakes))));
        }
        else
            shiningPart = zero;
    }
    const double full = Real(kFull);
    Store8(out, uint32_t(int64_t(Single(part * full))));
    Store8(out + 2, uint32_t(int64_t(Single(shadowPart * full))));
    Store8(out + 1, uint32_t(int64_t(Single(shiningPart * full))));
    return ctx.r3.u32;
})

// Finds the ground from which an object gets its light: looks along several lines, down and beside it, until one meets the level.
//   In:  r3 bits: 1 along nine lines that are always the same, 4 only at the middle itself; r4 the object; r5 passed on; r7 the object's
//        middle; r8 where to put what was met, 504 bytes; r10 (byte) 1: straight down and straight up only
//   Out: r3 = 0 when something was met, 3 when a line went through something that isn't loaded, else 2
// (name unconfirmed)
H3_REPLACE_INT(8215CEE8, object_find_lit_ground, {
    constexpr uint32_t kUsualLines = 0x820215B8, kBackward = 0x8203AA78, kMinusOne = 0x82032938;
    constexpr uint32_t kSmallest = 0x82022838, kShortest = 0x82022DB8, kDown = 0x82022850, kUpward = 0x82001FE0, kUpwardMore = 0x82000A3C;
    constexpr uint32_t kTwo = 0x820242D8, kTenth = 0x82022DBC, kALittle = 0x82000B68, kFoundBytes = 504, kWantsNearer = 0x200;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t bits = ctx.r3.u32, object = ctx.r4.u32, ignored = ctx.r5.u32, middle = ctx.r7.u32, out = ctx.r8.u32;
    const uint32_t onlyUpAndDown = ctx.r10.u32 & 0xFF;
    GuestFrame frame(ctx, base, 1104 - 80);
    // Up to nine lines: where they begin (counted from the middle), and how far they go
    const uint32_t starts = frame.Address(16), ownLines = frame.Address(208);
    uint32_t lines = 0, count = 0;
    bool hasStarts = false;
    if ((bits & 1) != 0)
    {
        lines = kUsualLines;
        count = 9;
    }
    else if ((bits & 4) != 0)
    {
        count = 1;  // one line, from address 0: it begins in the middle and has no length
    }
    else
    {
        const uint32_t data = Data(ctx, object), kind = Load8(ObjectEntry(ctx, object) + 3), forward = frame.Address(400), up = frame.Address(0);
        const bool isUpright = kind == 6 || kind == 0, isLying = kind == 0 && (Load32(data + 276) >> 2 & 1) != 0;
        Call(ctx, base, object_get_orientation, object, forward, up);
        // Small helpers: write a vector; a vector along the object's up; one a hundredth as long and turned around
        const auto Set = [&](uint32_t at, double x, double y, double z) {
            StoreFloat(at, x);
            StoreFloat(at + 4, y);
            StoreFloat(at + 8, z);
        };
        const auto Along = [&](uint32_t at, double length) {
            Set(at, Single(Real(up) * length), Single(Real(up + 4) * length), Single(Real(up + 8) * length));
        };
        const auto Shorten = [&](uint32_t at, uint32_t from) {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(at + i, Single(Real(from + i) * Real(kALittle)));
        };
        const double zero = Real(kZero), minusOne = Real(kMinusOne), radius = Real(data + 44);
        const double size = radius > Real(kSmallest) ? radius : Real(kSmallest);
        const double length = size > Real(kShortest) ? size : Real(kShortest);
        lines = ownLines;
        // Two lines from the middle: down and up
        if (onlyUpAndDown != 0)
        {
            const double far = Single(length * Real(kTwo));
            Set(starts, zero, zero, zero);
            Set(starts + 12, zero, zero, zero);
            Set(lines, Single(far * zero), Single(far * zero), Single(far * minusOne));
            Set(lines + 12, Single(far * zero), Single(far * zero), far);
            count = 2;
            hasStarts = true;
        }
        else if (isLying || isUpright)
        {
            // Straight down in the world, and along the object's own up: once from above it, and once from its middle
            const double down = Single(length * Real(kDown)), first = Single(length * Real(kUpward)), more = Single(length * Real(kUpwardMore));
            const uint32_t downLine = lines + (isLying ? 0 : 24), firstLine = lines + (isLying ? 12 : 0), moreLine = firstLine + 12;
            const uint32_t downStart = starts + (isLying ? 0 : 24), firstStart = starts + (isLying ? 12 : 0);
            Set(downStart, Single(size * zero), Single(size * zero), size);
            Set(downLine, Single(down * zero), Single(down * zero), Single(down * minusOne));
            Along(firstLine, first);
            Along(moreLine, more);
            // The middle one begins a little before the middle; the other above
            Shorten(starts + 12, isLying ? downLine : firstLine);
            if (isLying)
                Along(starts + 24, size);
            else
            {
                Shorten(firstStart, firstLine);
                Along(starts + 12, size);
            }
            count = 3;
            hasStarts = true;
        }
        else
        {
            const double down = Single(length * Real(kDown));
            Set(lines, Single(down * zero), Single(down * zero), Single(down * minusOne));
            count = 1;
            // It begins above the object by its size; for a large vehicle in some levels only a tenth of that
            double above = size;
            if (kind == 1 && size > Real(kTwo) && (Load16(Load32(kScenario) + 2) & kWantsNearer) != 0)
                above = Single(size * Real(kTenth));
            Set(starts, Single(above * zero), Single(above * zero), above);
            hasStarts = true;
        }
    }

    // Along one line after the other, until one meets something
    const uint32_t from = frame.Address(0), found = frame.Address(416);
    uint32_t result = 2;
    bool isMissing = false;
    for (uint32_t i = 0; i < count && result == 2; ++i)
    {
        const uint32_t line = lines + i * 12;
        for (uint32_t k = 0; k < 12; k += 4)
        {
            if (hasStarts)
                StoreFloat(from + k, Single(Real(middle + k) + Real(starts + i * 12 + k)));
            else  // a little before the middle
                StoreFloat(from + k, Single(-(Real(line + k) * Real(kBackward) - Real(middle + k))));
        }
        // Did this line meet the level?
        const uint32_t answer = Call(ctx, base, light_find_on_line, from, line, 0u, ignored, 1u, 1u, found);
        if (answer == 0)
        {
            result = 0;
            Call(ctx, base, memory_copy, out, found, kFoundBytes);
        }
        else if (answer == 3)
        {
            isMissing = true;
        }
    }
    return result == 0 ? 0u : isMissing ? 3u : result;
})

// Finds the material of a surface: which of the shape's pieces its triangle belongs to.
//   In:  r3 part of the level; r4 which of its things that stand in many places, or -1 for the level itself; r5 the surface
//   Out: r3 = the material, or -1
// (name unconfirmed)
H3_REPLACE_INT(8215E930, surface_find_material, {
    const uint32_t part = ctx.r3.u32, surface = ctx.r5.u32;
    const int32_t thing = int32_t(ctx.r4.u32);
    const uint32_t definition = TagData(PartTag(part));
    // A thing that stands in many places: its triangles belong to the pieces of its own model
    if (thing != -1)
    {
        const uint32_t kinds = Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + part * 12), own = Load32(kPartModels + part * 4);
        const uint32_t kind = kinds + uint32_t(Short(Load32(definition + 436) + uint32_t(thing) * 120 + 52)) * 184;
        if (int32_t(Load32(kind + 152)) <= 0)
            return kNone;
        // {(2 bytes) first triangle, (2 bytes) how many}
        const uint32_t range = Load32(kind + 156) + surface * 4, pieces = Load32(own + 8) + uint32_t(Load16(kind + 176)) * 76;
        for (uint32_t i = 0; i < Load16(range + 2); ++i)
        {
            const int32_t found = FindPiece(pieces, Load16(Load32(kind + 168) + (Load16(range) + i) * 4));
            if (found != -1)
                return uint32_t(found);
        }
        return kNone;
    }
    // The level itself
    if (int32_t(Load32(definition + 84)) <= 0)
        return kNone;
    const uint32_t range = Load32(definition + 88) + surface * 4;
    for (uint32_t i = 0; i < Load16(range + 2); ++i)
    {
        // A triangle {(2 bytes) its number, (2 bytes) the room that it is in}
        const uint32_t triangle = Load32(definition + 100) + (Load16(range) + i) * 4;
        const uint32_t room = Load32(definition + 184) + uint32_t(Load16(triangle + 2)) * 220;
        const uint32_t pieces = Load32(Load32(kPartModels + part * 4) + 8) + uint32_t(Short(room + 156)) * 76;
        const int32_t found = FindPiece(pieces, Load16(triangle));
        if (found != -1)
            return uint32_t(found);
    }
    return kNone;
})

// Gives the address by which a list of points can be read.
//   In:  r3 the list {.., +1 (byte) how large a point is, +2 (2 bytes) how many, +4 its memory}
//   Out: r3 = the address, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(8215EBE8, vertex_buffer_get_address, {
    constexpr uint32_t kOnlyReading = 17;  // slot
    const uint32_t list = ctx.r3.u32, points = Load16(list + 2);
    if (Load32(kDevice) == 0 || points == 0)
        return 0u;
    const uint32_t memory = Load32(list + 4);
    if (TlsSlot(ctx, tls::kDrawState) != 0)  // this thread draws: it can simply lock it
        return Call(ctx, base, graphics_resource_lock_all, memory, 0u, points * Load8(list + 1), kOnlyReading);
    return ChipAddress(Load32(memory + 24) & ~3u);
})
