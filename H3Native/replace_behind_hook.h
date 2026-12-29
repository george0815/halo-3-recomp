// Natives for functions of the game that a hook is wrapped around.
//
// Some functions of the game do more in our version than on the console: a hook in H3Recomp/hooks/ stands in their place,
// does something of its own (for 60 pictures per second, for the mouse, ..), and calls the original in between. So
// H3_REPLACE_INT can't be used for them: the place is already taken. H3_REPLACE_BEHIND_HOOK_INT makes a native that the
// hook calls in place of the original:
//
//     // The native, in H3Native
//     H3_REPLACE_BEHIND_HOOK_INT(82088640, the_name, { ... })
//
//     // The hook, in H3Recomp/hooks
//     PPC_EXTERN_FUNC(h3_game_sub_82088640);
//     PPC_FUNC(sub_82088640)
//     {
//         ...
//         h3_game_sub_82088640(ctx, base);   // was: __imp__sub_82088640(ctx, base)
//         ...
//     }
//
// Everything else is as with the other natives: the switches (H3_ORIGINAL, H3_CHECK_NATIVE), the checks, the comments.
// Other functions still call sub_82088640, so that they get the hook as well.

//
// Include "replace.h" in front of this file.

#pragma once

// (The twin test has its own versions of these, in its own replace.h)
#ifndef H3_REPLACE_BEHIND_HOOK_INT

#include "replace.h"

#define H3_REPLACE_BEHIND_HOOK_IMPL(address, name, kind, ...)                                                      \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(h3_game_sub_##address)                                                                                \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));             \
        ::h3::native::kind(ctx, base, __imp__sub_##address, #name, checker, [&](PPCContext & ctx) __VA_ARGS__);    \
    }

#define H3_REPLACE_BEHIND_HOOK_INT(address, name, ...)                                                             \
    H3_REPLACE_BEHIND_HOOK_IMPL(address, name, ReplaceInt, -> std::optional<uint32_t> __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_INT64(address, name, ...)                                                           \
    H3_REPLACE_BEHIND_HOOK_IMPL(address, name, ReplaceInt64, -> std::optional<uint64_t> __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_FLOAT(address, name, ...)                                                           \
    H3_REPLACE_BEHIND_HOOK_IMPL(address, name, ReplaceFloat, -> std::optional<float> __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_DOUBLE(address, name, ...)                                                          \
    H3_REPLACE_BEHIND_HOOK_IMPL(address, name, ReplaceDouble, -> std::optional<double> __VA_ARGS__)

// The same for the older kind of native, which hands over what it wants to store
#define H3_REPLACE_BEHIND_HOOK_STORES(address, name, ...)                                                          \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(h3_game_sub_##address)                                                                                \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));             \
        ::h3::native::ReplaceStores(ctx, base, __imp__sub_##address, #name, checker,                               \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<uint32_t> __VA_ARGS__);                                                           \
    }

#endif

// (In the twin test there are no hooks)
#ifndef H3_REPLACE_BEHIND_HOOK_STORES
#define H3_REPLACE_BEHIND_HOOK_STORES(address, name, ...) H3_REPLACE_STORES(address, name, __VA_ARGS__)
#endif
