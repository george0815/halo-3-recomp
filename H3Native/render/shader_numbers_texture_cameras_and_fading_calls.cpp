// Work for the graphics chip: giving memory back, sending lists of commands, numbers for the shaders, particles and light volumes. Also the camera of
// pictures inside of the game, the lights of a view, and how much an object fades.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82082F10, crt_flush_buffer);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820E9B88, unit_get_function_value);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(82147F20, device_wait_for_ring_room);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(82150D38, lists_find_entry);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(82153B90, view_get_detail_scale);
H3_GAME_FUNCTION(82154960, view_begin_object);
H3_GAME_FUNCTION(82154B00, visible_rooms_find);
H3_GAME_FUNCTION(82156478, view_collect_fixed_things);
H3_GAME_FUNCTION(82158D60, visible_objects_collect);
H3_GAME_FUNCTION(82159B10, object_get_fading_at_distance);
H3_GAME_FUNCTION(8216B9C8, memory_make_visible_to_chip);
H3_GAME_FUNCTION(8216CD78, device_get_activity);
H3_GAME_FUNCTION(82176760, shader_patch_vertex_reads);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(82222E78, view_collect_rooms_around);
H3_GAME_FUNCTION(822B11D8, camera_collect_rooms_behind_doors);
H3_GAME_FUNCTION(82334280, light_detail_update);
H3_GAME_FUNCTION(82460F78, render_geometry_set_stream);
H3_GAME_FUNCTION(82473780, unit_find_first_person_animation);
H3_GAME_FUNCTION(825932B0, invalid_parameter);
PPC_EXTERN_FUNC(sub_825A2968);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // Memory has another address for the graphics chip than for the processor
    uint32_t ToGraphicsAddress(uint32_t address) { return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF); }

    // The particles' and light volumes' numbers for the shaders: {address, +4 (short) first place, +6 (byte) how many numbers, +8 (byte) kind}. The
    // list belongs to the shader; how many numbers there really are is known only here
    void GiveToShader(PPCContext& ctx, uint8_t* base, uint32_t shader, uint32_t which, uint32_t howMany, uint32_t values, uint32_t note)
    {
        constexpr uint32_t kNoteSize = 12;
        Copy(note, Load32(shader + 4) + which * kNoteSize, kNoteSize);
        Store8(note + 6, howMany);
        Call(ctx, base, shader_set_numbers, shader, note, values);
    }

    // The definition of an emitter of particles: {.., +5 bits, .., the curves}. Particle system {.., +10 effect part, +12 effect tag, +16 effect
    // event}
    uint32_t ParticleEmitterDefinition(const PPCContext& ctx, uint32_t particles)
    {
        constexpr uint32_t kSystemSize = 88, kEventSize = 68, kPartSize = 92, kEmitterSize = 752;
        const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(particles + 4), kSystemSize);
        const uint32_t event = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * kEventSize;
        const uint32_t part = Load32(event + 60) + Load16(system + 10) * kPartSize;
        return Load32(part + 80) + Load32(particles + 8) * kEmitterSize;
    }
}

// Gives memory of points back after the processor wrote there (it was locked for this). When the last one gives it back, what was changed is written
// from the processor's cache to the memory, so that the graphics chip sees it.
//   In:  r3 the buffer {bits and how often it is locked, .., +20 first and last changed piece of 128 bytes, +24 address}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82145FA0, vertex_buffer_unlock_memory, {
    constexpr int32_t kOneLock = 256;
    constexpr uint32_t kLocks = 0xF00, kNotesChanges = 0x200000, kNothingChanged = 0xFFFF0000, kDirectMemory = 0xC0000000;
    const uint32_t buffer = ctx.r3.u32;
    // (The lowest two bits of the address say what kind of memory it is)
    uint32_t address = Load32(buffer + 24) & ~3u;
    GuestFrame frame(ctx, base, 48);
    const uint32_t before = atomics::Add(base, buffer, -kOneLock) + kOneLock;
    // The last one, and something was changed?
    if ((before & kLocks) == kOneLock)
        if (const uint32_t changed = Load32(buffer + 20); changed != kNothingChanged)
        {
            const bool isCached = (Load32(buffer) & kNotesChanges) != 0;
            Store32(buffer + 20, kNothingChanged);
            // Memory that was written without the cache has another address for the chip
            if (!isCached)
                address = ToGraphicsAddress(address) + kDirectMemory;
            Call(ctx, base, memory_make_visible_to_chip, address + ((changed >> 16) << 7), address + ((changed & 0xFFFF) << 7));
        }
    // The chip may not see anything later than this before it
    atomics::Barrier();
    return ctx.r3.u32;
})

// Sends lists of commands to the graphics chip: for each, a jump to the list is written into the ring that the chip reads all the time. Tools that
// record what the chip does are told about them, too.
//   In:  r3 the device {.., +0x2ABD bits, +0x2AC8 place in the ring, .., +0x3A20 the ring, +0x3A24 its size - 1, .., +0x540C recorder, +0x5498
//        function to tell}; r4 the lists, 8 bytes each {length and 8 other bits, address}; r5 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147D38, device_send_command_lists, {
    enum : uint32_t { kPlaceInRing = 0x2AC8, kRing = 0x3A20, kRingMask = 0x3A24, kRecorder = 0x540C, kTeller = 0x5498 };
    enum : uint32_t { kList = 24, kEnd = 28 };  // functions of the recorder
    constexpr uint32_t kOnlyRecords = 0x2, kJump = 0xC0013F00, kWordsPerJump = 3, kChipsPlaceInRing = 0x7FC80714;
    const uint32_t device = ctx.r3.u32, lists = ctx.r4.u32, count = ctx.r5.u32;
    const uint32_t mask = Load32(device + kRingMask), ring = Load32(device + kRing);
    GuestFrame frame(ctx, base, 96);
    // Two windows show the same memory; the processor sees it at another address
    const auto ToProcessorAddress = [](uint32_t address) { return address + (address < 0x20000000 ? 0xC0000000 : 0xBF000000); };
    const auto RecordEnd = [&](uint32_t recorder) { CallMethod(ctx, base, recorder, kEnd); };
    const auto RecordList = [&](uint32_t recorder, uint32_t address, uint32_t length) {
        CallMethod(ctx, base, recorder, kList, ToProcessorAddress(address), length, 1u);
    };

    if ((Load8(device + 0x2ABD) & kOnlyRecords) != 0)
    {
        if (Load32(device + kRecorder) == 0)
            return ctx.r3.u32;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t list = lists + i * 8;
            RecordList(Load32(device + kRecorder), Load32(list + 4), Load32(list) & 0xFFFFFF);
            RecordEnd(Load32(device + kRecorder));
        }
        return ctx.r3.u32;
    }

    uint32_t place = Load32(device + kPlaceInRing);
    Call(ctx, base, device_wait_for_ring_room, device, place, count * kWordsPerJump);  // waits until there is room
    const auto Write = [&](uint32_t word) {
        Store32(ring + place * 4, word);
        place = (place + 1) & mask;
    };
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t list = lists + i * 8, length = Load32(list) & 0xFFFFFF, address = Load32(list + 4);
        if (const uint32_t recorder = Load32(device + kRecorder); recorder != 0)
            RecordList(recorder, address, length);
        if (const uint32_t teller = Load32(device + kTeller); teller != 0)
            CallIndirect(ctx, base, teller, 1u, ToProcessorAddress(address), length, 1u);
        Write(kJump);
        Write(address);
        Write(length);
    }

    // The commands must be in the memory before the chip is told how far it can read
    Store32(device + kPlaceInRing, place);
    atomics::Barrier();
    Store32(kChipsPlaceInRing, place);
    atomics::Barrier();
    const uint32_t recorder = Load32(device + kRecorder);
    ctx.r3.u64 = recorder;  // what the original leaves behind when nobody records
    if (recorder != 0)
        RecordEnd(recorder);
    if (const uint32_t teller = Load32(device + kTeller); teller != 0)
        CallIndirect(ctx, base, teller, 2u, 0u, place, 0u);
    return ctx.r3.u32;
})

// Finds the entry of a table that fits to how the picture is drawn now: smoothing of edges, how the screen is shared, which layer.
//   In:  r3 table {bits: what the entries depend on, .., +76 first entry, 172 bytes each}; r4 layer
//   Out: r3 = the address of the entry
// (name unconfirmed)
H3_REPLACE_INT(8214C918, drawing_table_find_entry, {
    enum : uint32_t { kBySmoothing = 0x1, kByScreen = 0x2, kByLayer = 0x8, kByPlayers = 0x20 };
    constexpr uint32_t kFirstLayer = 13, kEntrySize = 172, kIsWide = 0x1;  // layers 13 to 16 have own entries
    const uint32_t table = ctx.r3.u32, layer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t place = (Load32(table) & kBySmoothing) != 0 ? Load32(kSmoothingKind) : 0;

    if ((Load32(table) & kByScreen) != 0)
    {
        // Six entries for: whole screen with three layouts, two players, three, four
        uint32_t screen = Load32(kPieceLayout);
        if ((Call(ctx, base, device_get_activity, Load32(kGraphicsDevice)) & kIsWide) == 0 && (screen == 1 || screen == 2))
            screen = 0;
        // With more players each part of the screen is smaller
        switch (Load32(kTargetsShare))
        {
        case 1:
            screen = 3;
            break;
        case 2:
            screen = 4;
            break;
        case 3:
            screen = 5;
            break;
        default:
            break;
        }
        place = place * 6 + screen;
    }
    // In which way the numbers of this picture are stored: four entries
    if ((Load32(table) & kByLayer) != 0)
    {
        place *= 4;
        if (const uint32_t index = layer - kFirstLayer; index <= 3)
        {
            const uint32_t choice = Load32(kTargetFormats + (index & 1) * 4);
            place += Load8(kTargetsAreSplit) != 0 && choice == 2 ? 3 : choice;
        }
    }
    // How many share the screen: four entries
    if ((Load32(table) & kByPlayers) != 0)
        place = place * 4 + Load32(kTargetsShare);
    return Load32(table + 76) + place * kEntrySize;
})

// Gives one of the numbers of a table with 64 bytes per row.
//   In:  r3 row; r4 for some kinds: which of several numbers; r5 which kind of number
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8214D200, drawing_kind_get_number, {
    constexpr uint32_t kRowSize = 64;
    const uint32_t row = kCornerDescriptions + ctx.r3.u32 * kRowSize, which = ctx.r4.u32, kind = ctx.r5.u32;
    switch (kind)
    {
    // The third group of four numbers
    case 3:
    case 13:
        return Load32(row + 32);
    // The last one
    case 4:
        return Load32(row + 48);
    // The second one
    case 14:
        return Load32(row + 16);
    // One of the first four, or of all 16
    case 6:
    case 7:
    case 8:
    case 12:
        return Load32(row + which * 4);
    // All others have only one
    default:
        return Load32(row);
    }
})

// Gives numbers to a shader.
//   In:  r3 the shader {what it is {.., +12 (byte) 0: for points, else for pixels}, ..}; r4 where they belong {.., +4 (short) first place, +6 (byte)
//        how many, +8 (byte) not 0: single numbers, else four at a time}; r5 the numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214D8E0, shader_set_numbers, {
    const uint32_t shader = ctx.r3.u32, note = ctx.r4.u32, numbers = ctx.r5.u32;
    const uint32_t count = Load8(note + 6);
    GuestFrame frame(ctx, base, 16);
    if (count == 0)
        return ctx.r3.u32;
    const uint32_t device = Load32(kGraphicsDevice), first = Load16(note + 4);
    const bool isForPixels = Load8(Load32(shader) + 12) != 0;
    if (Load8(note + 8) != 0)
        return Call(ctx, base, sub_825A2968, device, isForPixels ? 1u : 0u, first, numbers, (count + 3) & ~3u);

    // One bit (from the top) for every four places that change
    const uint32_t firstGroup = first >> 2, moreGroups = ((first + count - 1) >> 2) - firstGroup;
    const uint64_t groups = uint64_t(INT64_MIN >> (moreGroups < 64 ? moreGroups : 63));
    const uint32_t shift = firstGroup & 127;  // the console looks at seven bits when it shifts
    const h3::native::Whole changed{shift < 64 ? groups >> shift : 0};

    if (isForPixels)
        return Call(ctx, base, device_set_pixel_constants, device, first, numbers, count, changed);
    return Call(ctx, base, device_set_constants, device, first, numbers, count, changed);
})

// Gives a light volume's numbers to the shader that moves it.
//   In:  r3 the light volume {.., +4 its part of the effect, ..}; r4 the shader {.., +4 its list of numbers, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E468, light_volume_give_numbers, {
    constexpr uint32_t kVolumeSize = 52, kPartSize = 44, kSystemSize = 44, kDefinitionSize = 380;
    const uint32_t shader = ctx.r4.u32;
    // From the light volume to its part of the effect, to the effect, and from there to what the tag says about it
    const uint32_t volume = TlsElement(ctx, tls::kLightVolumesSecond, Load32(ctx.r3.u32 + 4), kVolumeSize);
    const uint32_t part = TlsElement(ctx, tls::kLightVolumes, Load32(volume + 16), kPartSize);
    const uint32_t system = TlsElement(ctx, tls::kLightVolumeSystems, Load32(part + 8), kSystemSize);
    const uint32_t definition = Load32(TagData(Load32(system + 16)) + 4) + Load32(volume + 12) * kDefinitionSize;
    GuestFrame frame(ctx, base, 48);
    // Its shape from the tag, as points that the shader can read
    Call(ctx, base, render_geometry_set_stream, shader, 3u, Load32(definition + 356), Load32(definition + 360));
    // Two lists of numbers from the tag: +371 and +347 (bytes) say how many, the words behind them where
    GiveToShader(ctx, base, shader, 4, Load8(definition + 368 + 3), Load32(definition + 372), frame.Address(0));
    GiveToShader(ctx, base, shader, 5, Load8(definition + 344 + 3), Load32(definition + 348), frame.Address(0));
    return ctx.r3.u32;
})

// Makes sure that a shader for points fits to how the points are stored now. If not, its commands are changed, which can only be done when the
// graphics chip doesn't use them any more.
//   In:  r3 the device {.., +0x2A90 where the chip writes how far it is, +0x2A9C newest point of its work, .., +0x2E30 what is changed later, ..,
//        +0x30E8 how the points are stored, 16 bytes}; r4 the shader {.., +32 its commands, .., 416 bytes for each way to use it: +40 number of the
//        description it fits to, +48 what it fits to (16 bytes), +64 when the chip needed it last}; r5 description of the points {.., +32 which bits
//        count (16 bytes), +48 its number}; r6 way to use it
//   Out: r3 (bool) it fits now
// (name unconfirmed)
H3_REPLACE_INT(8214FAC8, vertex_shader_make_fit, {
    constexpr uint32_t kProgress = 0x2A90, kNewest = 0x2A9C, kStored = 0x30E8, kStoredBefore = 0x2E30, kLastNumber = 0x827C8FA8, kWaySize = 416;
    const uint32_t device = ctx.r3.u32, shader = ctx.r4.u32, description = ctx.r5.u32, way = ctx.r6.u32;
    const uint32_t state = shader + way * kWaySize, stored = device + kStored;
    GuestFrame frame(ctx, base, 48);
    const auto Differs = [&](uint32_t half) {
        return ((Load64(state + 48 + half) ^ Load64(stored + half)) & Load64(description + 32 + half)) != 0;
    };
    // Fits it to other points, or to other places of the values in a point?
    if (Load32(state + 40) != Load32(description + 48) || Differs(0) || Differs(8))
    {
        // The numbers go round, so how far both are behind the newest one is compared
        const uint32_t lastUse = Load32(state + 64), newest = Load32(device + kNewest);
        if (lastUse != 0 && newest - lastUse < newest - Load32(Load32(device + kProgress)))
            return 0;
        // Change the commands that read the points
        const uint32_t part = shader + Load32(shader + (way + 112) * 8);
        Call(ctx, base, shader_patch_vertex_reads, shader, Load32(part + 872) + Load32(shader + 32), description, stored, way);
        if (Load32(description + 48) == 0)
        {
            // A new number for the description. 0 and the highest one have another meaning
            uint32_t number = 0;
            do
                number = atomics::Add(base, kLastNumber, 1);
            while (number + 1 < 2);
            Store32(description + 48, number);
        }
        // Remember to what it fits now
        Store32(state + 40, Load32(description + 48));
        Store64(state + 48, Load64(stored));
        Store64(state + 56, Load64(stored + 8));
    }
    // The chip gets these words later, together with other changes
    const uint64_t first = Load64(stored), second = Load64(stored + 8);
    Store64(device + kStoredBefore, first);
    Store64(device + kStoredBefore + 8, second);
    return 1;
})

// Gives an emitter's numbers to the shader that moves its particles.
//   In:  r3 the particles {.., +4 the particle system, +8 which emitter of it, ..}; r4 the shader {.., +4 its list of numbers, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82150820, particle_emitter_give_numbers, {
    const uint32_t emitter = ParticleEmitterDefinition(ctx, ctx.r3.u32), shader = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, render_geometry_set_stream, shader, 2u, Load32(emitter + 728), Load32(emitter + 732));
    GiveToShader(ctx, base, shader, 3, Load8(emitter + 740 + 3), Load32(emitter + 744), frame.Address(0));
    GiveToShader(ctx, base, shader, 4, Load8(emitter + 716 + 3), Load32(emitter + 720), frame.Address(0));
    return ctx.r3.u32;
})

// Tells the shader that moves an emitter's particles how strongly three things act on them (the first together with the gravity of the level).
//   In:  r3 the particles {.., +4 the particle system, +8 which emitter of it, ..}; r4 the shader; r5 the state that the curves are asked with
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82150BB0, particle_emitter_give_forces, {
    constexpr uint32_t kStaysAsItIs = 0x2, kHasForces = 0x1;
    const uint32_t shader = ctx.r4.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +5 (byte) bits, .., +360 what moves the particles}
    const uint32_t emitter = ParticleEmitterDefinition(ctx, ctx.r3.u32), movement = emitter + 360;
    double fall = Real(kZero), slowing = fall, third = fall;
    if ((Load8(emitter + 5) & kStaysAsItIs) == 0 && (Load32(movement + 16) & kHasForces) != 0)
    {
        // Each has a curve, or stays at its usual strength
        const auto Strength = [&](uint32_t which, double usual) {
            const uint32_t curve = Call(ctx, base, lists_find_entry, movement, 0u, which);
            if (curve == 0)
                return usual;
            Call(ctx, base, effect_property_get, curve, state);
            return ctx.f1.f64;
        };
        const double one = Real(kOne);
        // Down with the gravity of the level, slower by the air, and one more
        const double fallStrength = Strength(0, one);
        fall = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * fallStrength);
        slowing = Strength(1, one);
        third = Strength(2, Real(kZero));
    }
    // Only the first of each four numbers is used
    const uint32_t numbers = frame.Address(0);
    StoreFloat(numbers, fall);
    StoreFloat(numbers + 16, slowing);
    StoreFloat(numbers + 32, third);
    Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + 60, numbers);
    return ctx.r3.u32;
})

// Writes a text with values into memory of a certain size.
//   In:  r3 the function that puts the text together; r4 where to write it, or 0; r5 how many letters fit; r6 pattern; r7 language settings; r8
//        values
//   Out: r3 = the length of the text; -2 it didn't fit; -1 another error
// (name unconfirmed)
H3_REPLACE_INT(821510E0, text_write_formatted, {
    constexpr uint32_t kInvalid = 22, kMost = 0x7FFFFFFF, kWritesToMemory = 66;
    const uint32_t write = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, pattern = ctx.r6.u32, language = ctx.r7.u32, values = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (pattern == 0 || (size != 0 && text == 0))
    {
        Store32(Call(ctx, base, crt_errno_address), kInvalid);  // the number of the last error
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return kNone;
    }
    // The text is written as if into a file {next letter, +4 how many still fit, +8 begin, +12 bits}
    const uint32_t file = frame.Address(0);
    Store32(file + 4, size > kMost ? kMost : size);
    Store32(file + 8, text);
    Store32(file, text);
    Store32(file + 12, kWritesToMemory);
    const int32_t length = int32_t(CallIndirect(ctx, base, write, file, pattern, language, values));
    if (text == 0)
        return uint32_t(length);
    if (length >= 0)
    {
        // The end of the text
        const int32_t left = int32_t(Load32(file + 4) - 1);
        Store32(file + 4, uint32_t(left));
        if (left >= 0)
        {
            Store8(Load32(file), 0);
            return uint32_t(length);
        }
        if (Call(ctx, base, crt_flush_buffer, 0u, file) != kNone)
            return uint32_t(length);
    }
    Store8(text + size - 1, 0);
    return int32_t(Load32(file + 4)) < 0 ? uint32_t(-2) : uint32_t(-1);
})

// Gives the camera whose picture is shown on a surface in the level (such as on a screen). A script says where it stands and at what it looks.
//   In:  r3 = 1 when this camera is wanted; r4 where to put it {place, +12 forward, +24 up, .., +136 and +140 angle of view, +144 and +146 (short)
//        size of the picture}
//   Out: r3 (bool) there is such a camera
// (name unconfirmed)
H3_REPLACE_INT(82152D40, texture_camera_get, {
    enum : uint32_t { kFromObject = 0, kFromPoint = 1 };                                                      // place and target
    enum : uint32_t { kToTarget = 0, kLikeMarker = 1, kLikeTargetsMarker = 2, kAsGiven = 3, kLikeObject = 4 };  // how it is turned
    enum : uint32_t { kGivenAngle = 0, kFitsTarget = 1 };                                                     // angle of view
    constexpr uint32_t kPictureSize = 384;
    constexpr uint32_t kQuarterTurn = 0x82000A90, kTwo = 0x820242D8, kLeastDistance = 0x820334A8, kUp = 0x8203AAE4;
    const uint32_t which = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    ppc::FlushModeOff flushModeOff(ctx);
    // {(bool) is on, (bool) .., +8 place from, +12 target from, +16 how it is turned, .., +24 angle from, +28 object, +32 marker, +40 more, +52 the
    // same for the target or a point, +64 forward, +76 up, +88 angle}
    const uint32_t camera = TlsSlot(ctx, tls::kTextureCamera);
    Store16(out + 144, kPictureSize);
    Store16(out + 146, kPictureSize);
    StoreFloat(out + 136, Real(camera + 88));
    if (which != 1)
    {
        StoreFloat(out + 140, Real(camera + 88));
        return 0;
    }
    uint32_t isOn = Load8(camera);
    const auto SwitchOff = [&] {
        Store8(camera, 0);
        Store8(camera + 1, 0);
        isOn = 0;
    };
    const auto SetPlace = [&](uint32_t from, uint32_t more) {
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(out + axis, Single(Real(from + axis) + Real(more + axis)));
    };
    const auto SetAxes = [&](uint32_t forward, uint32_t up) {
        Copy(out + 12, forward, 12);
        Copy(out + 24, up, 12);
    };
    if (isOn != 0)
    {
        // Where the camera stands. A marker: {.., +60 forward, .., +84 up, +96 place}
        const uint32_t marker = frame.Address(16), targetMarker = frame.Address(144), direction = frame.Address(0);
        uint32_t object = 0, target = 0, targetObject = 0;
        bool hasMarker = false, hasTargetMarker = false;
        if (Load32(camera + 8) == kFromObject)
        {
            const uint32_t handle = Load32(camera + 28);
            object = Call(ctx, base, object_try_and_get_and_verify_type, handle, kNone);
            if (object == 0)
                SwitchOff();
            else
            {
                hasMarker = uint16_t(Call(ctx, base, object_markers_get, handle, Load32(camera + 32), marker, 1u, 0u)) != 0;
                SetPlace(hasMarker ? marker + 96 : object + 32, camera + 40);
            }
        }
        else if (Load32(camera + 8) == kFromPoint)
            SetPlace(camera + 28, camera + 40);

        // At what it looks
        if (Load32(camera + 12) == kFromObject)
        {
            const uint32_t handle = Load32(camera + 52);
            targetObject = Call(ctx, base, object_try_and_get_and_verify_type, handle, kNone);
            if (targetObject == 0)
                SwitchOff();
            else
            {
                hasTargetMarker = uint16_t(Call(ctx, base, object_markers_get, handle, Load32(camera + 56), targetMarker, 1u, 0u)) != 0;
                target = hasTargetMarker ? targetMarker + 96 : targetObject + 32;
            }
        }
        else if (Load32(camera + 12) == kFromPoint)
            target = camera + 52;

        if (isOn != 0)
        {
            bool turnsToTarget = false;
            switch (Load32(camera + 16))
            {
            case kToTarget:
                turnsToTarget = true;
                break;
            case kLikeMarker:
                turnsToTarget = !hasMarker;
                if (hasMarker)
                    SetAxes(marker + 60, marker + 84);
                break;
            case kLikeTargetsMarker:
                turnsToTarget = !hasTargetMarker;
                if (hasTargetMarker)
                    SetAxes(targetMarker + 60, targetMarker + 84);
                break;
            case kAsGiven:
                SetAxes(camera + 64, camera + 76);
                break;
            case kLikeObject:
                turnsToTarget = object == 0;
                if (object != 0)
                    SetAxes(object + 96, object + 108);
                break;
            default:
                break;
            }
            if (turnsToTarget)
            {
                if (target != 0)
                    for (uint32_t axis = 0; axis < 12; axis += 4)
                        StoreFloat(out + 12 + axis, Single(Real(target + axis) - Real(out + axis)));
                Copy(direction, out + 12, 12);
                // Give the direction a length of 1
                Call(ctx, base, vector3d_normalize, direction);
                if (target == 0 || !True(Call(ctx, base, vector3d_is_unit, direction)))
                {
                    // No direction (it stands at its target): along the first axis
                    StoreFloat(direction, Real(kOne));
                    StoreFloat(direction + 4, Real(kZero));
                    StoreFloat(direction + 8, Real(kZero));
                }
                Call(ctx, base, basis_from_forward_with_up_fallback, direction, kUp, out + 12, frame.Address(128), out + 24);
            }

            if (const uint32_t angleFrom = Load32(camera + 24); angleFrom == kGivenAngle)
                StoreFloat(out + 136, Real(camera + 88));
            else if (angleFrom == kFitsTarget)
            {
                double angle = Real(kQuarterTurn);
                if (target != 0 && targetObject != 0)
                {
                    // So that the target fills the picture: from its size and how far away it is
                    ctx.f1.f64 = Single(Real(targetObject + 44) * Real(camera + 88));
                    const double x = Single(Real(out) - Real(targetObject + 32)), z = Single(Real(out + 8) - Real(targetObject + 40));
                    const double y = Single(Real(out + 4) - Real(targetObject + 36)), least = Real(kLeastDistance);
                    const double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
                    ctx.f2.f64 = distance > least ? distance : least;
                    Call(ctx, base, game_atan2);
                    angle = Single(Single(ctx.f1.f64) * Real(kTwo));
                }
                StoreFloat(out + 136, angle);
            }
        }
    }
    StoreFloat(out + 140, Real(out + 136));
    return isOn;
})

// How many game ticks does a movement of the player's own hands or weapon take?
//   In:  r3 the character (an object) and r4 the movement, both passed to the search; f1 passed on; r5 until when: 0 the end, 1 its fourth kind of
//        event (if it has one before the end), 2 its first event of kind 0, 3 the same or the end
//   Out: r3 = the ticks, at least 1; 0 there is no such movement or time, -1 there is no such event
// (name unconfirmed)
H3_REPLACE_INT(821538E0, first_person_animation_get_ticks, {
    enum : uint32_t { kEnd = 0, kLateEvent = 1, kFirstEvent = 2, kFirstEventOrEnd = 3 };
    constexpr uint32_t kSecondsPerPicture = 0x8202AED4;  // 0.033333335: 30 pictures a second
    const uint32_t untilWhen = ctx.r5.u32 & 0xFFFF;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t animation = Call(ctx, base, unit_find_first_person_animation, ctx.r3.u32, ctx.r4.u32);
    if (animation == 0)
        return 0;
    // {.., +16 (short) how many pictures, .., +44 how many events, +48 events {(short) kind, (short) at which picture}}
    const auto FindEvent = [&](uint32_t kind) {
        const int32_t count = int32_t(Load32(animation + 44));
        const uint32_t events = Load32(animation + 48);
        for (int32_t i = 0; i < count; ++i)
            if (Load16(events + uint32_t(i) * 4) == kind)
                return int32_t(int16_t(Load16(events + uint32_t(i) * 4 + 2)));
        return -1;
    };
    // How many pictures until that moment?
    const int32_t all = int16_t(Load16(animation + 16));
    int32_t pictures = all;
    if (untilWhen == kLateEvent)
    {
        if (const int32_t event = FindEvent(4); event != -1 && all > event)
            pictures = event;
    }
    else if (untilWhen == kFirstEvent)
        pictures = FindEvent(0);
    else if (untilWhen == kFirstEventOrEnd)
    {
        if (const int32_t event = FindEvent(0); event > 0)
            pictures = event;
    }
    if (pictures == -1)
        return kNone;
    if (pictures <= 0)
        return 0;
    // From pictures to ticks
    const double perSecond = double(float(int16_t(Load16(TlsSlot(ctx, kGameTime) + 4))));
    const double ticks = Single(Single(perSecond * double(float(pictures))) * Real(kSecondsPerPicture) + Real(kHalf));
    const int32_t whole = int16_t(objects::TruncateToInt32(ticks));
    return uint32_t(int32_t(int16_t(whole > 1 ? whole : 1)));
})

// Updates all lights of the level that can be seen in a view: how much of each is drawn, from how far away it is.
//   In:  r3 the view
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82153AC8, view_update_lights, {
    constexpr uint32_t kTwo = 0x820242D8;  // tables; the second: {.., +12 a bit for each light}
    const uint32_t view = ctx.r3.u32;
    const int32_t count = int32_t(Load32(TlsSlot(ctx, tls::kLights) + 56));
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where the camera is, and how large things look from there
    const uint32_t matrix = frame.Address(0);
    Call(ctx, base, matrix4x3_from_current_view, matrix);
    Call(ctx, base, view_get_detail_scale);
    const double scale = Single(ctx.f1.f64 * Real(kTwo));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t index = uint32_t(i);
        // Only lights that can be seen somewhere
        if ((Load32(TlsSlot(ctx, tls::kLightGlobals) + 12 + (index >> 5) * 4) & 1u << (index & 31)) == 0)
            continue;
        const uint32_t lights = TlsSlot(ctx, tls::kLights);
        // The light's handle: its number, and above it the mark that the table has for it
        const uint32_t handle = uint32_t(Load16(Load32(lights + 68) + index * Load32(lights + 36))) << 16 | index;
        ctx.f1.f64 = scale;
        Call(ctx, base, light_detail_update, handle, view, matrix);
    }
    return ctx.r3.u32;
})

// Begins a view: finds out how the visible parts of the level are searched, empties its lists, and collects the rooms that can be seen.
//   In:  r3 the view {its big notes, ..}; r4 to r8 and r10 passed on (r6 the camera, r7 the picture's shape); f1 passed on; the ninth value (short) a
//        room, the tenth and eleventh are passed on
//   Out: r3 = the view
// (name unconfirmed)
H3_REPLACE_INT(82154818, view_begin_collecting_rooms, {
    enum : uint32_t { kByRooms = 0, kEverything = 1, kOneRoom = 2 };
    constexpr uint32_t kNumbers = 0x2FC70, kLists = 0x2FE70, kGroups = 16, kNumbersSize = 32, kListSize = 256;
    const uint32_t view = ctx.r3.u32, camera = ctx.r6.u32, shape = ctx.r7.u32;
    // Three arguments lie on the caller's stack
    const uint32_t room = Load16(ctx.r1.u32 + 86), tenth = Load32(ctx.r1.u32 + 92), eleventh = Load32(ctx.r1.u32 + 100);
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(20), eleventh);
    Store32(frame.Address(12), tenth);
    // Which way fits here: by rooms, everything, or only one room
    const uint32_t way = Call(ctx, base, view_begin_object, view, ctx.r5.u32, ctx.r4.u32, camera, shape, room, ctx.r10.u32, ctx.r8.u32);
    // Empty the 16 groups of things to draw: 0 of each, and no first one
    for (uint32_t group = 0; group < kGroups; ++group)
    {
        for (uint32_t i = 0; i < kNumbersSize; i += 4)
            Store32(Load32(view) + kNumbers + group * kNumbersSize + i, 0);
        for (uint32_t i = 0; i < kListSize; ++i)
            Store8(Load32(view) + kLists + group * kListSize + i, 0xFF);
    }
    const uint32_t notes = Load32(view);
    // Collect the rooms
    if (way == kByRooms)
        Call(ctx, base, visible_rooms_find, shape, camera, uint32_t(Load16(notes + 0x2FC40)), Load32(notes + 0x2FC64) == 0 ? 1u : 0u, notes,
            Load32(notes + 0x2FC4C) >> 8 & 1);
    else if (way == kEverything)
        Call(ctx, base, view_collect_rooms_around, view);
    else if (way == kOneRoom)
        Call(ctx, base, camera_collect_rooms_behind_doors, camera, room, notes);
    // And then what is in them: the level's own things, and the objects
    Call(ctx, base, view_collect_fixed_things, view);
    Call(ctx, base, visible_objects_collect, view);
    return view;
})

// Works out how strongly an object is drawn. Things far away fade out, and so do objects that disappear or are camouflaged.
//   In:  r3 object; r4 its place; r6 its kind (0 a body, 1 a vehicle, ..); r7 (bool) can fade; r8 (bool) can be seen through; r9 where to put the
//        result
//        {three bytes, 0 to 255; the third is changed here}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82159710, object_get_fading, {
    constexpr uint32_t kGrowthBegin = 0x827C61E4, kTicksShare = 0x82022838;
    constexpr uint32_t kTwo = 0x820242D8, kEight = 0x82026480, kSixth = 0x82000B5C;
    constexpr uint32_t kRenderStateSize = 1228, kCameraSize = 352, kCamerasEnd = 1408, kGetTarget = 12;
    constexpr uint32_t kPeople = 0x1003, kBody = 0;  // kinds of objects; kPeople: one bit each

    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, kind = ctx.r6.u32, out = ctx.r9.u32;
    const bool canFade = (ctx.r7.u32 & 0xFF) != 0, seenThrough = (ctx.r8.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t levels = frame.Address(4), last = levels + 2;
    const double zero = Real(kZero), one = Real(kOne);
    const auto ToReal = [](uint32_t value) { return double(float(int32_t(value))); };
    const auto TicksSince = [&](uint32_t field) { return ToReal(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(Data(ctx, object) + field)); };
    const auto TickLength = [&] { return Real(TlsSlot(ctx, kGameTime) + 8); };
    const auto ToLevel = [](double value) { return uint32_t(objects::TruncateToInt32(value)) & 0xFF; };

    Store8(levels, 0);
    Store8(last, 0);
    Store8(levels + 1, 0);
    uint32_t level = 0;
    // Without a camera everything is drawn at full strength
    if (const uint32_t view = Load32(kViewNow); view == 0)
    {
        level = 255;
        Store8(levels + 1, level);
        Store8(levels, level);
        Store8(last, level);
    }
    else
    {
        // How far away it is. The camera's zoom makes that smaller
        const double y = Single(Real(place + 4) - Real(view + 8)), z = Single(Real(place + 8) - Real(view + 12));
        const double x = Single(Real(place) - Real(view + 4));
        double distance = Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) * Real(view + 48));
        if (canFade)
        {
            // An object that just appeared: its details come little by little
            const double age = Single(Single(TicksSince(168) * TickLength()) * Real(kTicksShare));
            const double grown = ClampToUnit(age);
            distance = Single(Single(grown * Real(kGrowthBegin) + Single(one - grown)) * distance);
        }
        ctx.f1.f64 = distance;
        Call(ctx, base, object_get_fading_at_distance, object, 0u, levels);
        // Three levels: 0 and 1 are for the details, the third one for the whole object
        if (seenThrough)
        {
            level = Load8(last);
            if (level != 0)
            {
                if (const uint32_t state = Call(ctx, base, object_get_render_state, object); state != kNone)
                {
                    // A number of its render state between 2 and 8 makes it stronger
                    const double two = Real(kTwo), eight = Real(kEight);
                    double strength = Real(TlsElement(ctx, tls::kObjectRenderStates, state, kRenderStateSize) + 1088);
                    if (strength > two)
                    {
                        if (!(strength < eight))
                            strength = eight;
                    }
                    else
                        strength = two;
                    level = ToLevel(Single(Single(Single(strength - two) * ToReal(level)) * Real(kSixth)));
                    Store8(last, level);
                }
            }
        }
        else
            Store8(last, 0);
    }

    if (seenThrough && canFade)
    {
        // What a camera follows stays. Everything else fades out two seconds after a certain time of the object
        bool isFollowed = false;
        for (uint32_t offset = 0; offset < kCamerasEnd && !isFollowed; offset += kCameraSize)
        {
            const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + offset + 4;
            isFollowed = CallMethod(ctx, base, camera, kGetTarget) == object;
        }
        if (!isFollowed)
        {
            const double left = Single(one - Single(TicksSince(908) * TickLength() - Real(kTwo)));
            level = ToLevel(Single(ToReal(level) * ClampToUnit(left)));
            Store8(last, level);
        }
    }
    if (kind == kBody)
    {
        // A body can be invisible (+856: how much, 0 to 1)
        if (const double hidden = Real(Data(ctx, object) + 856); !(hidden < zero) && !(hidden > one))
        {
            level = ToLevel(Single(Single(one - hidden) * ToReal(level)));
            Store8(last, level);
        }
    }
    // The looks of an object have a value for this, too, which changes little by little
    if (level != 0 && (ShiftBit(kind) & kPeople) != 0)
    {
        const uint32_t camouflage = frame.Address(8), isActive = frame.Address(0);
        StoreFloat(camouflage, zero);
        Store8(isActive, 0);
        if (True(Call(ctx, base, unit_get_function_value, object, names::kActiveCamouflage, kNone, camouflage, isActive, isActive + 1)))
            Store8(last, ToLevel(Single(Single(one - Real(camouflage)) * ToReal(level))));
    }
    Store32(out, Load32(levels));
    return ctx.r3.u32;
})
