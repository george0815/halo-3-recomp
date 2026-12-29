// The twin test's own version of H3Native/replace.h. In the game, H3_REPLACE_INT puts the native in the place of the original.
// Here both have to exist side by side, so each native becomes a function of its own that is put on a list (Natives() in twin.h).
//
// Everything else of the real file is still needed (GuestStores, Run, ..), so it is included first, and then only the macros
// are made anew.
#pragma once

#include "../../../H3Native/replace.h"

#include "../../../H3Native/replace_behind_hook.h"

#include <cstdint>
#include <optional>

namespace twin
{
    // What a native gives back: a whole number (4 or 8 bytes) in r3, or a fraction in f1
    enum Kind
    {
        kInt,
        kInt64,
        kFloat,
        kDouble,
    };

    using Body = void (*)(PPCContext& ctx, uint8_t* base);

    struct Native
    {
        uint32_t address;
        const char* name;
        Body body;
        int kind;
        const char* file;
    };

    // Each native has one of these. It puts the native on the list before the program really begins
    struct Registration
    {
        Registration(uint32_t address, const char* name, Body body, int kind, const char* file);
    };

    // A native that gives no value (std::nullopt) wants the original to run instead: then there is nothing to compare
    void FellBack();

    // Put the native's result where the original has it
    inline void Give(PPCContext& ctx, std::optional<uint32_t> result)
    {
        if (result)
            ctx.r3.u64 = *result;
        else
            FellBack();
    }
    inline void Give64(PPCContext& ctx, std::optional<uint64_t> result)
    {
        if (result)
            ctx.r3.u64 = *result;
        else
            FellBack();
    }
    inline void GiveFraction(PPCContext& ctx, std::optional<double> result)
    {
        if (result)
            ctx.f1.f64 = *result;
        else
            FellBack();
    }
}

#undef H3_REPLACE_INT
#undef H3_REPLACE_INT64
#undef H3_REPLACE_FLOAT
#undef H3_REPLACE_DOUBLE
#undef H3_REPLACE_STORES
#undef H3_REPLACE_STORES_FLOAT
#undef H3_REPLACE_STORES_DOUBLE
#undef H3_REPLACE_BEHIND_HOOK_INT
#undef H3_REPLACE_BEHIND_HOOK_INT64
#undef H3_REPLACE_BEHIND_HOOK_FLOAT
#undef H3_REPLACE_BEHIND_HOOK_DOUBLE
#undef H3_REPLACE_BEHIND_HOOK_STORES

#define TWIN_REGISTER(address, name, kind)                                                                          \
    static ::twin::Registration twin_registration_##address(                                                        \
        0x##address, #name, [](PPCContext& c, uint8_t* b) { twin_##address(c, b); }, ::twin::kind, __FILE__);

#define TWIN_REPLACE(address, name, kind, give, type, ...)                                                          \
    PPC_EXTERN_FUNC(sub_##address);                                                                                 \
    static void twin_##address(PPCContext& __restrict ctx, uint8_t* base)                                           \
    {                                                                                                               \
        auto body = [&](PPCContext & ctx) -> std::optional<type> __VA_ARGS__;                                       \
        ::twin::give(ctx, body(ctx));                                                                               \
    }                                                                                                               \
    TWIN_REGISTER(address, name, kind)

#define H3_REPLACE_INT(address, name, ...) TWIN_REPLACE(address, name, kInt, Give, uint32_t, __VA_ARGS__)
#define H3_REPLACE_INT64(address, name, ...) TWIN_REPLACE(address, name, kInt64, Give64, uint64_t, __VA_ARGS__)
#define H3_REPLACE_FLOAT(address, name, ...) TWIN_REPLACE(address, name, kFloat, GiveFraction, float, __VA_ARGS__)
#define H3_REPLACE_DOUBLE(address, name, ...) TWIN_REPLACE(address, name, kDouble, GiveFraction, double, __VA_ARGS__)

// Natives of the older kind note what they want to store in a list. Here it is stored when they have finished
#define TWIN_REPLACE_STORES(address, name, kind, give, type, ...)                                                   \
    PPC_EXTERN_FUNC(sub_##address);                                                                                 \
    static void twin_##address(PPCContext& __restrict ctx, uint8_t* base)                                           \
    {                                                                                                               \
        PPCContext entry = ctx;                                                                                     \
        ::h3::native::GuestStores noted;                                                                            \
        auto body = [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                \
            -> std::optional<type> __VA_ARGS__;                                                                     \
        const std::optional<type> result = body(entry, noted, ::h3::native::Run::Check);                            \
        if (result)                                                                                                 \
            noted.Apply();                                                                                          \
        ::twin::give(ctx, result);                                                                                  \
    }                                                                                                               \
    TWIN_REGISTER(address, name, kind)

#define H3_REPLACE_STORES(address, name, ...) TWIN_REPLACE_STORES(address, name, kInt, Give, uint32_t, __VA_ARGS__)
#define H3_REPLACE_STORES_FLOAT(address, name, ...)                                                                 \
    TWIN_REPLACE_STORES(address, name, kFloat, GiveFraction, float, __VA_ARGS__)
#define H3_REPLACE_STORES_DOUBLE(address, name, ...)                                                                \
    TWIN_REPLACE_STORES(address, name, kDouble, GiveFraction, double, __VA_ARGS__)

// Natives behind a hook: only the native itself is compared, without the hook
#define H3_REPLACE_BEHIND_HOOK_INT(address, name, ...) H3_REPLACE_INT(address, name, __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_INT64(address, name, ...) H3_REPLACE_INT64(address, name, __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_FLOAT(address, name, ...) H3_REPLACE_FLOAT(address, name, __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_DOUBLE(address, name, ...) H3_REPLACE_DOUBLE(address, name, __VA_ARGS__)
#define H3_REPLACE_BEHIND_HOOK_STORES(address, name, ...) H3_REPLACE_STORES(address, name, __VA_ARGS__)

// A few files replace a function of the game with one of their own that does something else on purpose (PPC_FUNC(sub_82087AF0) in
// tags/tags.cpp, which reads tables of ours). They can't be compared. They only must not get in the way of the stand-ins
#undef PPC_EXTERN_FUNC
#undef PPC_FUNC_IMPL
#define PPC_EXTERN_FUNC(x) extern void x(PPCContext& __restrict ctx, uint8_t* base)
#define PPC_FUNC_IMPL(x) extern "C" void x(PPCContext& __restrict ctx, uint8_t* base)
#undef PPC_FUNC
#define PPC_FUNC(x) static void twin_not_tested_##x(PPCContext& __restrict ctx, uint8_t* base)
