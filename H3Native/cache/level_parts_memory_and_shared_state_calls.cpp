// Functions for the parts of a level that are loaded, for the memory of saved states, for sound memory, and for some geometry.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820F6988, physics_shapes_prepare);
H3_GAME_FUNCTION(821109A0, objects_remove_forge_parts);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82199360, game_change_structure_bsps);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219C418, packed_state_release);
H3_GAME_FUNCTION(8219C4F0, packed_state_pack);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(8219ED90, async_work_function);
H3_GAME_FUNCTION(8219F340, game_options_clear);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821A1B68, tag_iterator_next);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821B4130, zones_collect_needed_data);
H3_GAME_FUNCTION(821B6400, thread_start);
H3_GAME_FUNCTION(821B6EF0, stream_set_no_level);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFC48, language_pack_read);
H3_GAME_FUNCTION(821C0238, physics_model_prepare_shapes);
H3_GAME_FUNCTION(821C15C0, collision_model_reset_materials);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821D5ED8, saved_state_device_dispose);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821D6B10, state_lists_dispose_one);
H3_GAME_FUNCTION(821D6D48, restricted_region_unlock);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821EBE20, data_pack);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(821F0EC0, font_cache_initialize);
H3_GAME_FUNCTION(821F1E08, font_files_initialize);
H3_GAME_FUNCTION(82262EB0, triangle_shape_initialize);
H3_GAME_FUNCTION(822DE828, crate_shapes_connect);
H3_GAME_FUNCTION(822DF710, shapes_connect_all);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(82589E70, SetThreadPriority);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E3B0, GlobalMemoryStatus);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(825A32A8, XGSetPixelShaderHeader);
H3_GAME_FUNCTION(825A32E0, XGSetVertexShaderHeader);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // The parts of the program that want to know when pieces of the level come or go: 92 entries of 48 bytes with functions. These are the one
    // that is told what will be needed, and the one that is told what goes away
    constexpr uint32_t kTellWhatWillCome = 0x82039814, kTellWhatGoes = 0x8203981C, kListeners = 92, kListenerSize = 48;

    // The state of the game: its size, and what is added to it (always nothing)
    constexpr uint32_t kStateSize = 0x8294A4BC, kStateExtraSize = 0x828E3DA4;
    constexpr uint32_t kHeaderPages = 0x10000;  // the beginning of a stored state, which is never packed

    // 0.0001: anything smaller counts as nothing
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001

    using namespace h3::native::cseries::vectors;

    // One thread alone may not write into what all threads can see: the one of the network (3)
    bool CanChangeSharedState(const PPCContext& ctx) { return Load32(kThreadsRun) != 0 && TlsSlot(ctx, tls::kThreadIndex) != 3; }
}

// Notes which level is being loaded, and takes all parts of the old one out.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82199618, level_loading_begin_without_parts, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t loader = Load32(kDataLoader);
    const uint32_t loaderState = Load32(loader + 570904);
    Store8(loader + 570909, 1);
    // Copy the path of the level's file: either the one that is given, or that of a copy on the hard disk
    if (loaderState == 3)
    {
        Call(ctx, base, memory_copy, loader + 0x2B104, loader + 84, 260u);
    }
    else
    {
        Store32(loader + 176648, kNone);
        const uint32_t mapSlot = Load32(kLevelCopyInUse);
        if (!(int32_t(mapSlot) < 0 || int32_t(mapSlot) >= 15))
            Call(ctx, base, memory_copy, loader + 0x2B20C, mapSlot * 0x3010 + kLevelCopyPaths, 256u);
    }
    // Change to "no parts at all"
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    const uint32_t partsNow = Load32(TlsSlot(ctx, kGame) + 4);
    Store32(frame.Address(0), Load32(TlsSlot(ctx, kGame) + 8));
    Store32(frame.Address(4), Load32(TlsSlot(ctx, kGame) + 12));
    Call(ctx, base, game_change_structure_bsps, kNone, partsNow, 0u, 0u, frame.Address(0), 0u);
    return Call(ctx, base, stream_set_no_level);
})

// Tells all parts of the program that other pieces of the level will be loaded: first what will be needed, then what goes away.
//   In:  r3 change: which zones and which cinematics are loaded, one bit each: before (+0, +4) and after (+8, +12)
//        r4 always: 1: also when nothing changes
// (name unconfirmed)
H3_REPLACE_INT(82199730, game_zones_will_change, {
    const uint32_t change = ctx.r3.u32, always = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2592);
    const auto IsOther = [&] { return Load32(change + 4) != Load32(change + 12) || Load32(change) != Load32(change + 8); };
    if (!IsOther() && !True(always))
        return change;
    const uint32_t held = frame.Address(0), before = frame.Address(8), gone = frame.Address(16), after = frame.Address(24),
        needed = frame.Address(32);
    Store32(held, Call(ctx, base, resource_loader_hold_for_thread));
    // Which data do the pieces need that stay? One bit for each piece of data
    Call(ctx, base, zones_collect_needed_data, Load32(kDataLoader), Load32(kActiveParts), Load32(kActiveZones), Load32(change + 8) & Load32(change),
        Load32(change + 4) & Load32(change + 12), needed);
    Copy(before, change, 8);
    Copy(after, change + 8, 8);
    for (uint32_t i = 0; i < kListeners; ++i)
        if (const uint32_t function = Load32(kTellWhatWillCome + i * kListenerSize); function != 0)
            CallIndirect(ctx, base, function, before, after, needed);
    Call(ctx, base, objects_remove_forge_parts);
    if (IsOther())
    {
        // What was there before but isn't after. Now in the opposite order, and the physics has to stand still meanwhile
        Store32(gone + 4, Load32(change + 4) & ~Load32(change + 12));
        Store32(gone, Load32(change) & ~Load32(change + 8));
        Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
        for (uint32_t i = kListeners; i-- > 0;)
            if (const uint32_t function = Load32(kTellWhatGoes + i * kListenerSize); function != 0)
                CallIndirect(ctx, base, function, gone);
        Call(ctx, base, objects_remove_forge_parts);
        Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
        // The game's own notes about them
        Store32(TlsSlot(ctx, kGame) + 8, 0);
        Store32(TlsSlot(ctx, kGame) + 12, 0);
    }
    return Call(ctx, base, thread_scratch_release, held);
})

// Loads more zones and cinematics of the level, or lets go of some. The parts of the level itself stay as they are.
//   In:  r3 change: {zones to take away, zones to add, cinematics to take away, cinematics to add}, one bit for each zone or cinematic
//   Out: r3 = what the change leaves
// (name unconfirmed)
H3_REPLACE_INT(821999E8, zone_set_add_and_remove, {
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t settings = frame.Address(0), parts = Load32(TlsSlot(ctx, kGame) + 4);
    const uint32_t zones = Load32(kActiveZonesExtra), newZones = (zones & ~Load32(change)) | Load32(change + 4);
    const uint32_t cinematics = Load32(kActiveCinematics), newCinematics = (cinematics & ~Load32(change + 8)) | Load32(change + 12);
    // {zones and cinematics before, zones and cinematics after}
    Store32(settings + 4, cinematics);
    Store32(settings, zones);
    Store32(settings + 12, newCinematics);
    Store32(settings + 8, newZones);
    return Call(ctx, base, game_change_structure_bsps, Load32(kZoneSet), parts, parts, Load32(kActiveZones) | parts, settings,
        Load32(kActiveCinematicsExtra) | newCinematics);
})

// Loads the texts of the console's language, if they aren't loaded yet, and lets go of those of another one.
//   Out: r3 = 1 if they are there
// (name unconfirmed)
H3_REPLACE_INT(82199B30, language_pack_load, {
    GuestFrame frame(ctx, base, 48);
    // The tag with the game's settings has the texts for each language {where they begin, the letters, .., +64 1 when they are loaded}
    constexpr uint32_t kPacks = 444, kPackSize = 68, kIsLoaded = 64;
    const uint32_t globals = Load32(kGameGlobalsTag);
    // Ask the console once which language it has
    if (Load32(kConsoleLanguage) == kNone)
        Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
    const uint32_t language = Load32(kConsoleLanguage), oldLanguage = Load32(kLoadedLanguage);
    if (oldLanguage != kNone)
    {
        // Forget the texts that were loaded before
        if (const uint32_t globalsNow = Load32(kGameGlobalsTag); globalsNow != 0)
        {
            const uint32_t oldPack = globalsNow + kPacks + oldLanguage * kPackSize;
            if (Load32(oldPack + kIsLoaded) != 0)
            {
                Store32(oldPack, 0);
                Store32(oldPack + 4, 0);
                Store32(oldPack + kIsLoaded, 0);
            }
        }
        Store32(kLoadedLanguage, kNone);
    }
    if (language == kNone)
        return 1;
    if (!True(Call(ctx, base, language_pack_read, globals + kPacks + language * kPackSize)))
        return 0;
    Store32(kLoadedLanguage, language);
    return 1;
})

// Goes through all tags of a level that is played again without loading it, and prepares those for the graphics chip and the physics library
// again that were changed: shapes and shaders.
// (name unconfirmed)
H3_REPLACE_INT(82199C08, level_reset_loaded_tags, {
    GuestFrame frame(ctx, base, 160);
    // The kinds of tags, as four letters
    constexpr uint32_t kVehicle = 0x76656869, kCharacter = 0x62697064, kCreature = 0x63726561;             // vehi bipd crea
    constexpr uint32_t kCollision = 0x636F6C6C, kPhysics = 0x70686D6F;                                    // coll phmo
    constexpr uint32_t kLevelPart = 0x73627370, kLevelDesign = 0x73646474;                                // sbsp sddt
    constexpr uint32_t kVertexShader = 0x76747368, kPixelShader = 0x7069786C;                             // vtsh pixl
    constexpr uint32_t kSharedVertexShaders = 0x676C7673, kSharedPixelShaders = 0x676C7073;               // glvs glps
    // Tells the graphics library again where shaders lie: {how many, the list: 80 bytes each {.., +76 the shader {.., +16 its code}}}
    const auto Register = [&](uint32_t list, auto function) {
        const uint32_t count = Load32(list);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (const uint32_t shader = Load32(Load32(list + 4) + i * 80 + 76); shader != 0)
                Call(ctx, base, function, shader, Load32(shader + 16));
    };
    const uint32_t search = frame.Address(0);
    Store32(search + 12, 0);
    Store32(search + 16, kNone);
    uint32_t tag = Call(ctx, base, tag_iterator_next, search);
    for (; tag != kNone; tag = Call(ctx, base, tag_iterator_next, search))
    {
        // {(2 bytes) which kind, .., +4 the data} for each tag. The table of the kinds has 16 bytes for each
        const uint32_t place = Load32(kTagAddresses) + uint16_t(tag) * 8, kind = SignedShort(place);
        switch (Load32(Load32(Load32(kTagTable) + 4) + kind * 16))
        {
        case kVehicle: Call(ctx, base, crate_shapes_connect, TagData(tag) + 904); break;
        case kCharacter: Call(ctx, base, shapes_connect_all, TagData(tag) + 908); break;
        case kCreature: Call(ctx, base, shapes_connect_all, TagData(tag) + 272); break;
        case kCollision: Call(ctx, base, collision_model_reset_materials, tag); break;
        case kPhysics: Call(ctx, base, physics_model_prepare_shapes, tag); break;
        case kLevelPart:
        {
            const uint32_t data = TagData(tag);
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(data + 180)); ++i)
                Call(ctx, base, triangle_shape_initialize, Load32(data + 184) + i * 220 + 72, tag);
            Call(ctx, base, physics_shapes_prepare, data + 648);
            Call(ctx, base, physics_shapes_prepare, data + 688);
            break;
        }
        case kLevelDesign:
        {
            const uint32_t data = TagData(tag);
            Call(ctx, base, physics_shapes_prepare, data + 4);
            Call(ctx, base, physics_shapes_prepare, data + 28);
            break;
        }
        case kVertexShader: Register(TagData(tag) + 20, XGSetVertexShaderHeader); break;
        case kPixelShader: Register(TagData(tag) + 20, XGSetPixelShaderHeader); break;
        case kSharedVertexShaders: Register(TagData(tag) + 16, XGSetVertexShaderHeader); break;
        case kSharedPixelShaders: Register(TagData(tag) + 16, XGSetPixelShaderHeader); break;
        default: break;
        }
    }
    return tag;
})

// Is a place inside of one of the level's safe zones? Outside of them players die in a game with others.
//   In:  r3 which: the place
//   Out: r3 = 1 if so, and also when the level has no such zones
// (name unconfirmed)
H3_REPLACE_INT(8219A0E0, scenario_check_all_definitions, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t level = Load32(kScenario);
    if (int32_t(Load32(level + 1176)) <= 0)
        return 1;
    // 2 bytes for each: the number of a box in the level
    uint32_t isInside = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + 1176)); ++i)
        if (const uint32_t box = SignedShort(Load32(level + 1180) + i * 2); box != kNone)
            isInside |= uint8_t(Call(ctx, base, marker_volume_contains_point, box, which));
    return isInside;
})

// Asks the console how much memory is free and how much it has.
//   In:  r3 out: gets {free, all, 0, 0}
//   Out: r3 = what the console answered
H3_REPLACE_INT(8219A310, console_get_free_memory, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // {its own size, how much is used in percent, all, free, ..}
    constexpr uint32_t kAnswerSize = 32;
    const uint32_t answer = frame.Address(0);
    SetToZero(answer, kAnswerSize);
    // The console wants to know how large the place for its answer is
    Store32(answer, kAnswerSize);
    const uint32_t last = Call(ctx, base, GlobalMemoryStatus, answer);
    const uint32_t all = Load32(answer + 8), free = Load32(answer + 12);
    // Hand on only the two numbers that are of interest
    SetToZero(out, 16);
    Store32(out, free);
    Store32(out + 4, all);
    return last;
})

// Puts a text behind another one, but never writes past the end of the memory.
//   In:  r3 the text
//        r4 more: what to add
//        r5 size: how large the text's memory is
//   Out: r3 = where the new part begins
H3_REPLACE_INT(8219A6C0, text_append, {
    const uint32_t text = ctx.r3.u32, more = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Where does the text end now?
    uint32_t length = 0;
    while (length < size && Load8(text + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, text + length, more, size - length);
    // It ends at the end of the memory in any case
    Store8(text + size - 1, 0);
    return text + length;
})

// A store's function that gives memory back; the store itself is of no use here.
//   In:  r3 first: given back
//        r4 the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(8219A7C0, store_give_back, {
    const uint32_t first = ctx.r3.u32, memory = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (memory == 0)
        return first;
    const uint32_t store = Call(ctx, base, library_global_get);
    return Call(ctx, base, RtlFreeHeap, store, 0u, memory);
})

// A store's function that takes memory; the store itself is of no use here.
//   In:  r4 size: how many bytes
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(8219A800, store_take, {
    const uint32_t size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t store = Call(ctx, base, library_global_get);
    return Call(ctx, base, RtlAllocateHeap, store, 0u, size);
})

// Rounds a size up to a multiple of 4.
//   In:  r4 the size
//   Out: r3 = the rounded one
H3_REPLACE_INT(8219A8E0, round_up_to_four, {
    const uint32_t size = ctx.r4.u32;
    return (size + 3) & 0xFFFFFFFC;
})

// Takes the memory for the whole state of the game (16 MB in one piece), so that it can be saved and loaded at once. Its start is at
// another address each time the program runs.
//   Out: r3 = where the state begins in it
// (name unconfirmed)
H3_REPLACE_INT(8219A978, game_state_memory_take, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kRoom = 0xFF0000, kSize = 0xFE0000, kSavedSize = 0x7E0000;
    const uint32_t chanceAt = frame.Address(0);
    Store32(kStateExtraSize, 0);
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, kRoom, 0u);
    // A random number moves the beginning by up to 64 KB, in steps of 128 bytes
    Call(ctx, base, random_bytes_make, 4u, chanceAt);
    const uint32_t begin = ((Load32(chanceAt) << 7) & 0xFF80) + memory, extra = Load32(kStateExtraSize);
    // Note where everything is: all of it, the state, and the part that a saved game contains
    Store8(kStateMemoryIsThere, 1);
    Store32(kStateMemory, memory);
    Store32(kStateMemorySize, kRoom);
    Store32(kStateSize, kSize);
    Store32(kSavedGameSize, kSavedSize);
    Store32(kSavedGameMemory, begin);
    Store32(kGameMemory, begin);
    // Nothing of an earlier game may be left
    Call(ctx, base, memory_fill, begin, 0u, extra + kSize);
    return begin;
})

// Gives the memory of the game state back and forgets all that belongs to it.
//   Out: r3 = the address of the cleared notes about the game
// (name unconfirmed)
H3_REPLACE_INT(8219AFB8, game_state_memory_release, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kSavedGamesSize = 0x1F388, kForPackedState = 5;
    // Four parts of the state could be protected against writing; and the drawing has lists in it
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, restricted_region_unlock, i);
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, state_lists_dispose_one, i);
    const uint32_t giveBack = Load32(Load32(kMainMemory) + 4);
    Store32(kStateMemory, 0);
    Store32(kStateMemorySize, 0);
    Store32(kSavedGameMemory, 0);
    Store32(kStateSize, 0);
    Store8(kStateMemoryIsThere, 0);
    // The memory itself
    CallIndirect(ctx, base, giveBack, kMainMemory, Load32(kGameMemoryPhysical));
    // And the packed copy, if there is one
    if (const uint32_t copy = Load32(kPackedStateData); copy != 0)
        Call(ctx, base, big_memory_release, kForPackedState, copy);
    Store32(kPackedStoreUser, 0);
    Store32(kPackedStateData, 0);
    Store32(kPackedStateRoom, 0);
    Store32(kGameMemoryPhysical, 0);
    Store32(kGameMemorySize, 0);
    Store32(kPackedStateSize, 0);
    Store8(kPackedState, 0);
    Store8(kPackedStateIsSent, 0);
    Store32(kPackedStateStep, 0);
    Call(ctx, base, saved_state_device_dispose);
    Call(ctx, base, memory_fill, kSavedGames, 0u, kSavedGamesSize);
    return kSavedGames;
})

// Prepares the head of the game's state for a new level: the sum of its parts, the level, the version of the game, a sum over the console's own
// numbers, and how the game was set up.
//   Out: r3 = what the copying leaves
// (name unconfirmed)
H3_REPLACE_INT(8219B110, game_state_begin_for_new_map, {
    GuestFrame frame(ctx, base, 48);
    // Places next to kSavedGames: three marks, a number, and what is noted behind them. And others that belong to the state
    constexpr uint32_t kFirstMark = 0x828C4A51, kSecondMark = 0x828C4A52, kThirdMark = 0x828C4A53, kNumber = 0x828C4A58, kNotes = 0x828C4A60;
    constexpr uint32_t kNotesSize = 0x1F330, kLastSaved = 0x828E3DAC;
    constexpr uint32_t kLevelPath = 0x82946110, kConsoleNumbers = 0x829462B8;
    constexpr uint32_t kProgramVersion = 0x8203ADC8;  // the text "11855.07.08.20.2317.halo3_ship"
    // The head: {the sum, .., +8 the level, 256 letters, +264 the version, 32 letters, +296 the console's sum, .., +304 the options, ..}
    constexpr uint32_t kHeadSize = 0xF998, kLevel = 8, kVersion = 264, kConsoleSum = 296, kOptions = 304, kOptionsSize = 0xF810;
    constexpr uint32_t kReadWrite = 4;
    Call(ctx, base, XPhysicalProtect, Load32(kStateMemory), Load32(kStateMemorySize), kReadWrite);
    Store8(kFirstMark, 1);
    Store8(kSecondMark, 0);
    Store8(kThirdMark, 0);
    Store32(kNumber, 0);
    Call(ctx, base, memory_fill, kNotes, 0u, kNotesSize);
    // An empty head, with six numbers at its end that aren't understood
    const uint32_t head = Load32(kGameStateHeader);
    Store32(kLastSaved, kNone);
    Call(ctx, base, memory_fill, head, 0u, kHeadSize);
    const uint32_t headNow = Load32(kGameStateHeader);
    Store32(headNow + 63808, 1);
    Store32(headNow + 63812, kNone);
    Store32(headNow + 63816, 0);
    Store32(headNow + 63824, 0);
    Store32(headNow + 63828, 0);
    Store32(headNow + 63832, 0);
    Store32(Load32(kGameStateHeader), Load32(kGameStateSum));
    // The texts
    const uint32_t levelAt = Load32(kGameStateHeader) + kLevel;
    Call(ctx, base, csstrncpy, levelAt, kLevelPath, 256u);
    Store8(levelAt + 255, 0);
    const uint32_t versionAt = Load32(kGameStateHeader) + kVersion;
    Call(ctx, base, csstrncpy, versionAt, kProgramVersion, 32u);
    Store8(versionAt + 31, 0);
    // Only the same console may read a stored state later
    const uint32_t sum = Call(ctx, base, crc_checksum_buffer, kNone, kConsoleNumbers, 20u);
    Store32(Load32(kGameStateHeader) + kConsoleSum, sum);
    const uint32_t last = Call(ctx, base, memory_copy, Load32(kGameStateHeader) + kOptions, TlsSlot(ctx, kGame) + 16, kOptionsSize);
    Store8(kGameWasLoaded, 0);
    return last;
})

// Checks whether a saved game can be loaded: its version and its level must be known, and the other choices must be possible ones.
//   In:  r3 the head of the saved game {.., +304 the options of the game: {the kind of game, .., +20 the language, .., +28 the campaign, +32 the
//          level, .., +316 (2 bytes) the difficulty, +318 (2 bytes) where the level begins, +320 (2 bytes) how points are counted}}
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8219BBC0, saved_state_header_is_usable, {
    constexpr uint32_t kOptions = 304, kCampaign = 1, kLanguages = 12, kDifficulties = 4, kBeginnings = 4, kWaysToCount = 3;
    const uint32_t options = ctx.r3.u32 + kOptions;
    GuestFrame frame(ctx, base, 32);
    const bool isKnownLevel = int16_t(Call(ctx, base, campaign_get_index_of_level, Load32(options + 28), Load32(options + 32))) != -1;
    const auto IsBelow = [&](uint32_t at, uint32_t end) { return SignedShort(options + at) < end; };
    return isKnownLevel && Load32(options) == kCampaign && Load32(options + 20) < kLanguages && IsBelow(316, kDifficulties)
        && IsBelow(318, kBeginnings) && IsBelow(320, kWaysToCount) ? 1 : 0;
})

// Gives back the memory in which a state of the game was packed.
//   In:  r3 packed: the description of it: +0 1 if it is there, +12 the memory
H3_REPLACE_INT(8219C418, packed_state_release, {
    const uint32_t packed = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kForPackedState = 5;
    // Byte 0 says whether there is memory at all
    if (Load8(packed) == 0)
        return packed;
    // The memory first, then all that was noted about it
    const uint32_t last = Call(ctx, base, big_memory_release, kForPackedState, Load32(packed + 12));
    Store32(packed + 12, 0);
    Store32(packed + 16, 0);
    Store8(packed, 0);
    Store32(packed + 20, 0);
    Store32(packed + 24, 0);
    return last;
})

// Packs the present state of the game.
//   In:  r3 packed: where to put it
//        r5 level: how hard to pack
//        r6 memoryOut: gets where it is, or 0
//        r7 sizeOut: gets how large it is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8219C470, packed_state_pack_now, {
    const uint32_t packed = ctx.r3.u32, level = ctx.r5.u32, memoryOut = ctx.r6.u32, sizeOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSavedSize = 0x7E0000, kCanBeUsed = 3;
    const uint32_t state = Load32(kGameMemory);
    // The drawing and the physics must not change anything meanwhile
    Call(ctx, base, game_memory_before_saving, 0u);
    const uint32_t isDone = Call(ctx, base, packed_state_pack, packed, level, state, kSavedSize, memoryOut, sizeOut);
    Call(ctx, base, game_state_change_tell_first, 0u);
    // From now on somebody else may read it
    if (True(isDone))
        Store32(packed + 24, kCanBeUsed);
    return isDone;
})

// Packs a state of the game. The first 64 KB stay as they are, so that the header can be read at once.
//   In:  r3 packed: the description: +12 the memory, +16 how much there is, +20 how much is used, +24 0 for good or 4 for an error
//        r4 level: how hard to pack
//        r5 the state
//        r6 stateSize: how large it is
//        r7 memoryOut: gets where the packed state is
//        r8 sizeOut: gets how large it is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8219C4F0, packed_state_pack, {
    const uint32_t packed = ctx.r3.u32, level = ctx.r4.u32, state = ctx.r5.u32, stateSize = ctx.r6.u32, memoryOut = ctx.r7.u32;
    const uint32_t sizeOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kFast = 1, kSmallest = 9, kTooLarge = 4;
    const uint32_t sizeAt = frame.Address(0);
    // Nothing is ready yet. Then the head goes to the beginning as it is, so that it can be read without unpacking
    Store32(packed + 24, 0);
    Call(ctx, base, memory_fill, Load32(packed + 12), 0u, Load32(packed + 16));
    Call(ctx, base, memory_copy, Load32(packed + 12), state, kHeaderPages);
    // Pack everything into the rest. (The packed part begins with the head once more)
    if (!True(Call(ctx, base, data_pack, state, stateSize, Load32(packed + 12) + kHeaderPages, sizeAt, Load32(packed + 16) - kHeaderPages,
            level < 1 ? kFast : kSmallest, Load32(packed + 8), Load32(packed + 4))))
    {
        Store32(packed + 20, 0);
        Store32(packed + 24, kTooLarge);
        return 0;
    }
    // It fitted: note how large it is, and tell the caller where it is
    const uint32_t size = Load32(sizeAt) + kHeaderPages;
    Store32(packed + 20, size);
    Store32(memoryOut, Load32(packed + 12));
    Store32(sizeOut, size);
    return 1;
})

// Tells how much memory something wants: 4 MB, or nothing for the first kind.
//   In:  r4 which: 1 for the kind that needs nothing
//        r5 out: gets {how it is taken, how many bytes}
// (name unconfirmed)
H3_REPLACE_INT(8219C7C0, stream_memory_get_size_wanted, {
    const uint32_t which = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kNeedsNothing = 1, kFourMegabytes = 0x400000;
    const bool isNeeded = which != kNeedsNothing;
    // How it is taken: 0 not at all, 2 as one large piece
    Store32(out + 4, isNeeded ? kFourMegabytes : 0);
    Store32(out, isNeeded ? 2 : 0);
    return ctx.r3.u32;
})

// Gives back the memory of the packed state at the end of the program.
//   In:  r3 first: given back
// (name unconfirmed)
H3_REPLACE_INT(8219C7F0, packed_state_dispose, {
    const uint32_t first = ctx.r3.u32;
    if (Load8(kPackedState) == 0)
        return first;
    return Call(ctx, base, packed_state_release, kPackedState);
})

// Does nothing. It stands where a function is needed but there is nothing to do.
// (name unconfirmed)
H3_REPLACE_INT(8219C818, do_nothing_8219c818, {
    return ctx.r3.u32;
})

// Takes memory for the sounds; without the two texts that say what for.
//   In:  r4 size: how many bytes
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(8219C820, sound_memory_take_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t size = ctx.r4.u32;
    return Call(ctx, base, sound_memory_take, kPlace, 0u, size);
})

// Notes that no more memory for sounds may be taken.
// (name unconfirmed)
H3_REPLACE_INT(8219C838, sound_memory_lock, {
    Store8(kSoundMemoryIsLocked, 1);
    return ctx.r3.u32;
})

// Makes a table in the memory for sounds.
//   In:  r3 name: the table's name
//        r4 count: how many entries
//        r5 size: how large each is
//   Out: r3 = the table
// (name unconfirmed)
H3_REPLACE_INT(8219C8D0, sound_memory_make_table, {
    const uint32_t name = ctx.r3.u32, count = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t table = Call(ctx, base, sound_memory_take, name, 0u, ((uint32_t(int32_t(count + 31) >> 5) + 21) << 2) + count * size);
    Call(ctx, base, data_initialize, table, name, count, size, 0u, kCacheMemory);
    return table;
})

// Gives a turn (a quaternion of four numbers) between two others: on the shortest way, and evenly fast.
//   In:  r3 first: the first turn
//        r4 second: the other one
//        r6 out: where to put the result
//        f1 share: how far from the first to the second, 0 to 1
// (name unconfirmed)
H3_REPLACE_INT(8219CE70, rotation_blend, {
    const double share = ctx.f1.f64;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kMinusOne = 0x82032938;
    const auto First = [&](uint32_t i) { return Real(first + i * 4); };
    const auto Second = [&](uint32_t i) { return Real(second + i * 4); };
    const double one = Real(kOne);
    // The cosine of the angle between them, from -1 to 1
    const double three = Single(First(0) * Second(0) + Single(Second(2) * First(2) + Single(Second(1) * First(1))));
    const double alike = Single(Second(3) * First(3) + three);
    const double cosine = alike > one ? one : alike < Real(kMinusOne) ? Real(kMinusOne) : alike;
    // The angle, and its sine
    ctx.f1.f64 = cosine;
    Call(ctx, base, game_acos);
    const double angle = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    double partFirst = 0, partSecond = 0;
    if (!(std::fabs(sine) < Real(kTiny)))
    {
        // Take of each as much as the angles say. A turn and its negative are the same turn: that gives the shorter way
        ctx.f1.f64 = Single(angle * share);
        Call(ctx, base, math_sine);
        const double sineSecond = Single(ctx.f1.f64);
        ctx.f1.f64 = Single(angle * Single(one - share));
        Call(ctx, base, math_sine);
        const double oneOverSine = Single(one / sine);
        partSecond = Single(sineSecond * oneOverSine);
        if (cosine < Real(kZero))
            partSecond = -partSecond;
        partFirst = Single(Single(ctx.f1.f64) * oneOverSine);
    }
    else
    {
        // They are the same or opposite: just take the nearer one of the two
        const double nothing = Real(kZero), rounded = ToReal(ToWhole(Single(share + Real(kHalf))));
        partSecond = rounded > nothing ? (rounded < one ? rounded : one) : nothing;
        partFirst = Single(one - partSecond);
    }
    // Mix them
    StoreFloat(out, Single(First(0) * partFirst + Single(Second(0) * partSecond)));
    for (uint32_t i = 1; i < 4; ++i)
        StoreFloat(out + i * 4, Single(Second(i) * partSecond + Single(First(i) * partFirst)));
    return first;
})

// Finds the point where three planes meet.
//   In:  r3 first: the first plane: its direction and its distance
//        r4 second: the second plane
//        r5 third: the third plane
//        r6 out: where to put the point
//   Out: r3 = 1, or 0 if two of them don't cross each other, or if all three meet in a line
// (name unconfirmed)
H3_REPLACE_INT(8219DD48, three_planes_get_point, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const Vector a = ReadVector(first), b = ReadVector(second), c = ReadVector(third);
    // How far the three directions are from lying in one plane; 0 means that there is no such point
    const Vector ab = Cross(a, b);
    const double volume = Single(c.y * ab.y + Single(c.x * ab.x + Single(c.z * ab.z)));
    if (std::fabs(volume) < Real(kTiny))
        return 0;
    // Add up for each plane: its distance times the cross product of the other two directions. Then divide
    const double distanceA = Real(first + 12), distanceB = Real(second + 12), distanceC = Real(third + 12);
    const Vector bc = Cross(b, c), ca = Cross(c, a);
    const double oneOverVolume = Single(Real(kOne) / volume);
    const auto Mix = [&](double partBc, double partCa, double partAb) {
        const double two = Single(partCa * distanceB + Single(partBc * distanceA));
        return Single(Single(partAb * distanceC + two) * oneOverVolume);
    };
    StoreFloat(out, Mix(bc.x, ca.x, ab.x));
    StoreFloat(out + 4, Mix(bc.y, ca.y, ab.y));
    StoreFloat(out + 8, Mix(bc.z, ca.z, ab.z));
    return 1;
})

// Finds the line where two planes meet.
//   In:  r3 first: the first plane: its direction and its distance
//        r4 second: the second plane
//        r5 point: where to put a point of the line
//        r6 direction: where to put the direction of the line
//   Out: r3 = 1, or 0 if the planes lie side by side
// (name unconfirmed)
H3_REPLACE_INT(8219DEC0, two_planes_get_line, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, point = ctx.r5.u32, direction = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The direction stands upright on both directions of the planes
    const Vector a = ReadVector(first), b = ReadVector(second), along = Cross(a, b);
    StoreFloat(direction, along.x);
    StoreFloat(direction + 4, along.y);
    StoreFloat(direction + 8, along.z);
    const double lengthSquared = Single(along.z * along.z + Single(along.x * along.x + Single(along.y * along.y)));
    // The planes must not be parallel
    if (std::fabs(lengthSquared) < Real(kTiny))
        return 0;
    // The point of the line that is nearest to the middle of the world
    const double distanceA = Real(first + 12), distanceB = Real(second + 12), oneOverLength = Single(Real(kOne) / lengthSquared);
    const Vector fromA = Cross(b, along), fromB = Cross(along, a);
    const auto Mix = [&](double partA, double partB) { return Single(Single(partB * distanceB + Single(partA * distanceA)) * oneOverLength); };
    StoreFloat(point, Mix(fromA.x, fromB.x));
    StoreFloat(point + 4, Mix(fromA.y, fromB.y));
    StoreFloat(point + 8, Mix(fromA.z, fromB.z));
    return 1;
})

// Turns the three parts of a place into small whole numbers, as they are sent over the network.
//   In:  r3 the place
//        r4 box: the lowest and the highest value for each part
//        r5 bits: how many bits
//        r6 out: where to put the three numbers
//   Out: r3 = the last number
// (name unconfirmed)
H3_REPLACE_INT(8219E068, point_pack, {
    const uint32_t place = ctx.r3.u32, box = ctx.r4.u32, bits = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    uint32_t last = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        // Keep it inside of the box
        const double part = Real(place + i * 4), low = Real(box + i * 8), high = Real(box + i * 8 + 4);
        // First the lower border, then the upper one
        const double atLeast = part > low ? part : low;
        ctx.f1.f64 = atLeast < high ? atLeast : high;
        ctx.f2.f64 = low;
        ctx.f3.f64 = high;
        // The number of the step in which it lies
        last = Call(ctx, base, real_quantize, 0u, 0u, 0u, bits, 0u, 0u);
        Store32(out + i * 4, last);
    }
    return last;
})

// Turns three small whole numbers from the network back into a place.
//   In:  r3 packed: the three numbers
//        r4 box: the lowest and the highest value for each part
//        r5 bits: how many bits
//        r6 out: where to put the place
// (name unconfirmed)
H3_REPLACE_INT(8219E0F0, point_unpack, {
    const uint32_t packed = ctx.r3.u32, box = ctx.r4.u32, bits = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 3; ++i)
    {
        // The answer comes in f1
        ctx.f1.f64 = Real(box + i * 8);
        ctx.f2.f64 = Real(box + i * 8 + 4);
        Call(ctx, base, real_dequantize, Load32(packed + i * 4), 0u, 0u, bits, 0u);
        StoreFloat(out + i * 4, ctx.f1.f64);
    }
    return ctx.r3.u32;
})

// Makes a box so large that another one fits in it, too.
//   In:  r3 the box: lowest and highest x, y and z
//        r4 other: the other box
H3_REPLACE_INT(8219E158, box_grow_by_box, {
    const uint32_t box = ctx.r3.u32, other = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 24; i += 8)
    {
        // The smaller one of the lowest values, and the larger one of the highest
        const double low = Real(box + i), otherLow = Real(other + i);
        StoreFloat(box + i, low > otherLow ? otherLow : low);
        const double high = Real(box + i + 4), otherHigh = Real(other + i + 4);
        StoreFloat(box + i + 4, high > otherHigh ? high : otherHigh);
    }
    return ctx.r3.u32;
})

// Prepares the list of work with files that another thread does: 25 places, all free, each linked with the next. And it starts that thread.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219EB80, async_work_initialize, {
    GuestFrame frame(ctx, base, 16);
    // A place: {.., +4 its number, or kNone, .., +308 the next one}
    constexpr uint32_t kTaskCount = 25, kTaskSize = 312, kNumber = 4, kNext = 308;
    // Memory in which the thread keeps what it has read: how much of it is used, where it is, and how large
    constexpr uint32_t kRoomUsed = 0x827E3620, kRoomAt = 0x827E3624, kRoomSize = 0x827E3628, kRoom = 0x827DB620;
    constexpr uint32_t kFileThread = 3, kFileThreadHandle = 0x828A1F14, kAboveNormal = 1;
    Call(ctx, base, memory_fill, kFileTasks, 0u, kTaskCount * kTaskSize);
    for (uint32_t i = 0; i < kTaskCount; ++i)
    {
        const uint32_t task = kFileTasks + i * kTaskSize;
        Store32(task + kNumber, kNone);
        // Behind the last one comes nothing
        Store32(task + kNext, i + 1 < kTaskCount ? task + kTaskSize : 0);
    }
    Store32(kFileTasksFree, kFileTasks);
    Store32(kRoomUsed, 0);
    Store32(kFileTasksFirst, 0);
    Store32(kRoomAt, kRoom);
    Store32(kRoomSize, 0x8000);
    Call(ctx, base, thread_start, kFileThread);
    return Call(ctx, base, SetThreadPriority, Load32(kFileThreadHandle), kAboveNormal);
})

// The code of the thread that works in the background.
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(8219ED68, async_thread_main, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, async_work_function);
    return 0;
})

// Clears what was agreed for the next game: options, map and film.
//   In:  r3 the data, with the options at +96
// (name unconfirmed)
H3_REPLACE_INT(8219F298, session_start_data_clear_first, {
    const uint32_t data = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_options_clear, data + 96);
    Call(ctx, base, map_variant_construct, data + 0xE580);
    Call(ctx, base, game_description_clear, data + 0x1C948);
    return data;
})

// The same as the function before, for data that is arranged in another way.
//   In:  r3 the data, with the options at +32
// (name unconfirmed)
H3_REPLACE_INT(8219F2F0, session_start_data_clear_second, {
    const uint32_t data = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, game_options_clear, data + 32);
    Call(ctx, base, map_variant_construct, data + 0xE540);
    Call(ctx, base, game_description_clear, data + 117000);
    return data;
})

// Clears the options of a game, its players and the rules.
//   In:  r3 the options
// (name unconfirmed)
H3_REPLACE_INT(8219F340, game_options_clear, {
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(options + 4, 0);
    const uint32_t players = options + 8;
    // Begin with everything 0
    Call(ctx, base, memory_fill, players, 0u, 608u);
    Call(ctx, base, memory_fill, players, 0u, 608u);
    Call(ctx, base, map_variant_construct, options + 888);
    return options;
})

// Sets a number in the copy of the session's state that all threads can see.
//   In:  r3 value: the number
//   Out: r3 = what the end of the writing leaves
// (name unconfirmed)
H3_REPLACE_INT(8219F818, shared_state_set_first_number, {
    const uint32_t value = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3)
        return value;
    // Only one thread at a time
    Call(ctx, base, shared_state_begin_reading, frame.Address(0));
    Store32(TlsSlot(ctx, tls::kPreferences) + 64, value);
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
    return Call(ctx, base, stored_settings_release, frame.Address(0));
})

// Puts the whole description of the next game into the copy that all threads can see.
//   In:  r3 the description, 180 KB
//   Out: r3 = what the end of the writing leaves
// (name unconfirmed)
H3_REPLACE_INT(8219F8A0, shared_state_set_next_game, {
    const uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3)
        return description;
    // Only one thread at a time
    Call(ctx, base, shared_state_begin_reading, frame.Address(0));
    Call(ctx, base, memory_copy, TlsSlot(ctx, tls::kPreferences) + 72, description, 0x2C120u);
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
    return Call(ctx, base, stored_settings_release, frame.Address(0));
})

// Changes what the player has set up last in one of the lobbies, in the copy that all threads can see. It is kept on the disk.
//   In:  r3 part: {which lobby, +4 the new contents}
//   Out: r3 = what the end of the writing leaves
// (name unconfirmed)
H3_REPLACE_INT(8219F938, shared_state_set_part, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    enum Lobby : uint32_t { kCampaign = 0, kMatchmaking = 1, kMultiplayer = 2, kEditor = 3, kFilms = 4 };
    if (!CanChangeSharedState(ctx))
        return part;
    // Only one thread at a time
    const uint32_t held = frame.Address(0), contents = part + 4;
    Call(ctx, base, shared_state_begin_reading, held);
    switch (Load32(part))
    {
    case kCampaign: Call(ctx, base, memory_copy, TlsSlot(ctx, tls::kPreferences) + 72, contents, 28u); break;
    case kMatchmaking: CopyBytes(TlsSlot(ctx, tls::kPreferences) + 100, contents, 4); break;
    case kMultiplayer: Call(ctx, base, memory_copy, TlsSlot(ctx, tls::kPreferences) + 104, contents, 0xE518u); break;
    case kEditor: Call(ctx, base, memory_copy, TlsSlot(ctx, tls::kPreferences) + 0xE580, contents, 0xE1A8u); break;
    case kFilms: Call(ctx, base, memory_copy, TlsSlot(ctx, tls::kPreferences) + 0x1C728, contents, 0xFA40u); break;
    default: break;
    }
    // Byte 1 says that it has changed
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
    return Call(ctx, base, stored_settings_release, held);
})

// Reads where the lobby was open the last time on the internet, from the copy that all threads can see.
//   Out: r3 = 0 for everybody, 1 for friends, 2 for those who are invited; 0 when nothing can be read
// (name unconfirmed)
H3_REPLACE_INT(8219FAA0, shared_state_get_last_network_kind, {
    GuestFrame frame(ctx, base, 32);
    if (!CanChangeSharedState(ctx))
        return 0;
    const uint32_t held = frame.Address(0);
    Call(ctx, base, shared_state_begin_reading, held);
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kPreferences) + 180584);
    // A version of the game for tests has only the first one
    const bool isTestVersion = True(Call(ctx, base, test_version_lacks_campaign));
    Call(ctx, base, stored_settings_release, held);
    return isTestVersion ? 0 : kind;
})

// Notes where the lobby was open the last time on the internet, in the copy that all threads can see.
//   In:  r3 value: 0 for everybody, 1 for friends, 2 for those who are invited
//   Out: r3 = what the end of the writing leaves
// (name unconfirmed)
H3_REPLACE_INT(8219FB40, shared_state_set_last_network_kind, {
    const uint32_t value = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (!CanChangeSharedState(ctx))
        return value;
    const uint32_t held = frame.Address(0);
    Call(ctx, base, shared_state_begin_reading, held);
    Store32(TlsSlot(ctx, tls::kPreferences) + 180584, value);
    // Byte 1 says that it has changed
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
    return Call(ctx, base, stored_settings_release, held);
})

// Gives the settings that all threads can see their first values.
//   Out: r3 = the address of its last part
// (name unconfirmed)
H3_REPLACE_INT(8219FD78, shared_state_clear, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFriendsOnly = 1, kLastPart = 0x2D020;
    const auto At = [&](uint32_t offset) { return TlsSlot(ctx, tls::kPreferences) + offset; };
    Call(ctx, base, memory_fill, At(8), 0u, 0x2D000u);
    Store32(At(32), 34);
    Store32(At(36), kNone);
    Store32(At(40), kNone);
    Store32(At(52), 0);
    // Where the lobby is open, and two that aren't understood
    Store32(At(180584), kFriendsOnly);
    Store32(At(180592), 0);
    Store32(At(180588), 2);
    // Behind them lies a copy for the thread that writes them on the disk
    const uint32_t lastPart = At(kLastPart);
    Call(ctx, base, memory_fill, lastPart, 0u, 0x2C190u);
    Store8(At(1), 1);
    return lastPart;
})

// Changes to the simple letters that are built into the program. Used when the usual ones can't be loaded.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A01F0, font_set_emergency, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kHolderDone = 0x820010B0, kFontTableSize = 0x815C;
    const uint32_t holder = frame.Address(0);
    // Make the table of fonts, if there is none
    if (Load8(kFonts) == 0)
    {
        Call(ctx, base, memory_fill, kFonts, 0u, kFontTableSize);
        Store32(kFontLanguage, kNone);
        Call(ctx, base, font_cache_initialize);
        Call(ctx, base, font_files_initialize);
        Store8(kFonts, 1);
    }
    // Nobody may draw letters while they change
    Call(ctx, base, font_lock_holder_create, holder);
    Store8(kUsesEmergencyFont, 1);
    Store32(holder, kHolderDone);
    return Call(ctx, base, font_lock_release, holder + 4);
})
