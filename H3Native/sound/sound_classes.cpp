// The classes of sounds. Each sound belongs to one (footsteps, weapons, dialogue, music...), and the class says how loud
// its sounds are, how far they can be heard, how many can play at once, and how important they are.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kSoundClassBytes = 0x98;
}

// Gives where a class's definition is.
//   In:  r3 class
//   Out: r3 = its address in the game's memory
// (name unconfirmed)
H3_REPLACE_INT(820F8500, sound_class_get, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals || globals->globals.sound_globals.count <= 0)
        return std::nullopt;  // the original reads through a null element then
    // The game's globals name the tag with all classes
    uint32_t datum = globals->globals.sound_globals[0].sound_classes.datum;
    const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
    if (!classes)
        return std::nullopt;
    int32_t index = int16_t(ctx.r3.u32);
    // 0x98 bytes for each. Like the original, this doesn't check that there is such a class
    return classes->sound_classes.sound_classes.address + uint32_t(index * int32_t(kSoundClassBytes));
})

// Gives where the values are that say how a class's sounds echo: there is one set for air and one for under water.
//   In:  r3 class; r4 1 for under water
//   Out: r3 = their address in the game's memory
// (name unconfirmed)
H3_REPLACE_INT(8213BAB0, sound_class_get_reverb, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals || globals->globals.sound_globals.count <= 0)
        return std::nullopt;  // the original reads through a null element then
    // The game's globals name the tag with all classes
    uint32_t datum = globals->globals.sound_globals[0].sound_classes.datum;
    const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
    if (!classes)
        return std::nullopt;
    int32_t index = int16_t(ctx.r3.u32);
    uint32_t entry = classes->sound_classes.sound_classes.address + uint32_t(index * int32_t(kSoundClassBytes));
    // Two sets, one after the other
    return entry + ((ctx.r4.u32 & 0xFF) != 0 ? 0x20u : 0x10u);
})

// Gives how important a sound is. The nearer it is, the more it matters.
//   In:  r3 how far away; r4 class
//   Out: r3 = 0 to 8
// (name unconfirmed)
H3_REPLACE_INT(821A53C8, sound_class_get_promoted_priority, {
    constexpr uint16_t kDontPromoteByProximity = 1u << 13;
    constexpr int32_t kMaxPriority = 8;
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals || globals->globals.sound_globals.count <= 0)
        return std::nullopt;  // the original reads through a null element then
    // The game's globals name the tag with all classes
    uint32_t datum = globals->globals.sound_globals[0].sound_classes.datum;
    const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
    if (!classes)
        return std::nullopt;
    int32_t index = int16_t(ctx.r4.u32);
    const auto& block = classes->sound_classes.sound_classes;
    if (index < 0 || index >= block.count)
        return std::nullopt;
    const auto& soundClass = block[index];
    int32_t priority = soundClass.priority;
    // It can't get higher, or this class doesn't care how near it is
    if (priority >= kMaxPriority || (soundClass.flags & kDontPromoteByProximity))
        return uint32_t(priority);
    int32_t proximity = int32_t(ctx.r3.u32);
    // Very near: 2 more; near: 1 more
    if (proximity < 4)
        priority += 2;
    else if (proximity < 100)
        priority += 1;
    return uint32_t(priority > kMaxPriority ? kMaxPriority : priority);
})

// Whether there is such a class, and it makes sense.
//   In:  r3 class
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821FAE50, sound_class_is_valid, {
    constexpr uint32_t kClassNames = 0x82745F58;  // char*[54]
    constexpr uint32_t kLastClass = 53;
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& soundGlobals = globals->globals.sound_globals;
    // This map has no sound classes
    if (soundGlobals.storedCount == 0 || soundGlobals.address == 0)
        return 0u;
    if (soundGlobals.count <= 0)
        return std::nullopt;
    uint32_t datum = soundGlobals[0].sound_classes.datum;
    if (datum == 0xFFFFFFFFu)
        return 0u;
    uint32_t index = ctx.r3.u32;
    // The game knows 54 classes by name. Some of the names are empty: those aren't used any more
    if (index > kLastClass)
        return 0u;
    uint32_t name = h3::native::objects::Load32(kClassNames + index * 4);
    if (uint8_t(h3::GuestRef<uint8_t>(name)) == 0)
        return 0u;
    // The definition has the classes in the same order
    const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
    if (!classes)
        return std::nullopt;
    const auto& block = classes->sound_classes.sound_classes;
    if (int32_t(index) >= block.count)
        return std::nullopt;
    const auto& soundClass = block[index];
    // Its limits have to be possible ones, and its flag "valid" set
    return soundClass.max_sounds_per_tag_1_16 <= 16 && soundClass.max_sounds_per_object_1_16 <= 16 &&
                   (soundClass.internal_flags & 1)
               ? 1u
               : 0u;
})

#endif
