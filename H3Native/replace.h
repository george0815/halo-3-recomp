// Declaring decompiled replacements for recompiled functions (docs/
// ROADMAP.md 6.0, replacement registry).
//
//   H3_REPLACE_INT(820B36B8, structure_bsp_get_x, { ...; return value; })
//   H3_REPLACE_FLOAT(820DA2E8, some_real_getter, { ...; return value; })
//   H3_REPLACE_DOUBLE / H3_REPLACE_INT64: the same, for a full double in f1
//   or a full 64-bit r3 (H3_REPLACE_STORES_DOUBLE: a double and stores)
//
// define the override of sub_<address>. The body is a lambda (it sees ctx
// for its arguments) returning std::optional: the result (r3, or f1 for
// FLOAT), or std::nullopt when it can't answer natively (no host tag
// cache, an unexpected tag), in which case the original runs. Honors
// H3_ORIGINAL=<name> and H3_CHECK_NATIVE=1 (native.h); with the check the
// game gets the original's result and differences are logged.
//
// Only for functions whose effect is their result: no stores to guest
// memory and no calls with side effects (tools/re/tag_readers.py --list
// --leaf-pure lists candidates). Functions that store to guest memory (but
// call nothing with side effects) use H3_REPLACE_STORES, which records the
// stores (GuestStores) so the check can compare them too, or
// H3_REPLACE_STORES_FLOAT when the result is a float in f1. Every
// replacement is registered (Replacements()) for progress reports.

#pragma once

#include "missed_stores.h"
#include "memory.h"
#include "native.h"

#include <ppc_recomp_shared.h>

#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace h3::native
{
    // One registered replacement: the guest function's address and the name
    // H3_ORIGINAL uses.
    struct Replacement
    {
        uint32_t address;
        const char* name;
    };

    // Every replacement declared with H3_REPLACE_* (in registration order).
    inline std::vector<Replacement>& Replacements()
    {
        static std::vector<Replacement> list;
        return list;
    }

    // The H3_REPLACE_* macros declare one of these at namespace scope: its
    // constructor registers the replacement before main() runs.
    struct Registration
    {
        // Adds the replacement to the registry.
        Registration(uint32_t address, const char* name) { Replacements().push_back({ address, name }); }
    };

    // Runs the body, for H3_CHECK_NATIVE with its callees' stores noted and
    // undone (missed_stores.h).
    template <typename Body>
    auto RunBody(const PPCContext& ctx, const char* name, Body&& body)
    {
        if (!CheckNativeFor(name) || !BeginBody())
            return KeepFloatMode(body);
        ForceOriginal() = true;
        auto result = KeepFloatMode(body);
        ForceOriginal() = false;
        EndBody(ctx.r1.u32);
        return result;
    }

    // Runs the original for H3_CHECK_NATIVE; false if its stores aren't the
    // recorded ones (stores: the replacement's GuestStores) and the callees'.
    inline bool CheckedOriginal(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name,
        bool (*covered)(const void*, uint32_t) = nullptr, const void* stores = nullptr)
    {
        uint32_t stackPointer = ctx.r1.u32;
        if (!BeginOriginal())
        {
            original(ctx, base);
            return true;
        }
        ForceOriginal() = true;
        original(ctx, base);
        ForceOriginal() = false;
        return EndOriginal(name, stackPointer, covered, stores);
    }

    // Runs a native body and puts the host's floating point mode (MXCSR:
    // flush denormals, rounding) back as it was. A body may call recompiled
    // VMX code, which turns flush mode on and notes that in the context it
    // gets: a copy. The caller's own context would still say "off", and its
    // next scalar code wouldn't turn it off.
    template <typename Body>
    auto KeepFloatMode(Body&& body)
    {
        PPCFPSCRRegister host{};
        uint32_t saved = host.getcsr();
        auto result = body();
        if (host.getcsr() != saved)
            host.setcsr(saved);
        return result;
    }

    // H3_REPLACE_INT's body: runs the original when H3_ORIGINAL names this
    // function or the native body declines (nullopt); with H3_CHECK_NATIVE
    // runs both, keeps the original's result and logs a mismatch; otherwise
    // returns the native result in r3.
    template <typename Body>
    void ReplaceInt(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        static_cast<void>(base);
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        std::optional<uint32_t> result = RunBody(ctx, name, [&] { return body(entry); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (CheckNativeFor(name))
        {
            bool complete = CheckedOriginal(ctx, base, original, name);
            checker.Compare(complete && ctx.r3.u32 == *result, [&] {
                char text[128];
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: native %08X, original %08X", entry.r3.u32, entry.r4.u32, *result,
                    ctx.r3.u32);
                return std::string(text);
            });
            return;  // the original's registers stand
        }
        ctx.r3.u64 = *result;
    }

    // Results compared as the float the original computes (f1 holds it as
    // a double, exactly representable).
    template <typename Body>
    void ReplaceFloat(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        static_cast<void>(base);
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        std::optional<float> result = RunBody(ctx, name, [&] { return body(entry); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (CheckNativeFor(name))
        {
            bool complete = CheckedOriginal(ctx, base, original, name);
            float theirs = float(ctx.f1.f64);
            checker.Compare(complete && memcmp(&theirs, &*result, sizeof(float)) == 0, [&] {
                char text[128];
                snprintf(text, sizeof(text), "r3 %08X f1 %g: native %.9g, original %.9g", entry.r3.u32, entry.f1.f64, *result,
                    theirs);
                return std::string(text);
            });
            return;
        }
        ctx.f1.f64 = double(*result);
    }
}

namespace h3::native
{
    // Results returned as a full double in f1 (sine, cosine, exp, log,
    // fmod...: callers may use all 64 bits, so H3_REPLACE_FLOAT's rounding
    // would change them). Compared bit for bit.
    template <typename Body>
    void ReplaceDouble(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        std::optional<double> result = RunBody(ctx, name, [&] { return body(entry); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (CheckNativeFor(name))
        {
            bool complete = CheckedOriginal(ctx, base, original, name);
            double theirs = ctx.f1.f64;
            checker.Compare(complete && memcmp(&theirs, &*result, sizeof(double)) == 0, [&] {
                char text[160];
                snprintf(text, sizeof(text), "r3 %08X f1 %.17g: native %.17g, original %.17g", entry.r3.u32, entry.f1.f64,
                    *result, theirs);
                return std::string(text);
            });
            return;
        }
        ctx.f1.f64 = *result;
    }

    // Results returned as a full 64-bit value in r3 (H3_REPLACE_INT keeps
    // only the low 32 bits).
    template <typename Body>
    void ReplaceInt64(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        std::optional<uint64_t> result = RunBody(ctx, name, [&] { return body(entry); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (CheckNativeFor(name))
        {
            bool complete = CheckedOriginal(ctx, base, original, name);
            checker.Compare(complete && ctx.r3.u64 == *result, [&] {
                char text[160];
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: native %016llX, original %016llX", entry.r3.u32, entry.r4.u32,
                    (unsigned long long)*result, (unsigned long long)ctx.r3.u64);
                return std::string(text);
            });
            return;
        }
        ctx.r3.u64 = *result;
    }
}

namespace h3::native
{
    // The guest stores a replacement with side effects makes (H3_REPLACE_STORES):
    // recorded rather than written, so the H3_CHECK_NATIVE run can compare
    // them with what the original stored. The body reads guest memory as it
    // was on entry: it must keep values it stores in locals rather than
    // read them back.
    class GuestStores
    {
    public:
        // Records a store of each size (applied later by Apply).
        void Store8(uint32_t address, uint8_t value) { m_stores.push_back({ address, 1, value }); }
        void Store16(uint32_t address, uint16_t value) { m_stores.push_back({ address, 2, value }); }
        void Store32(uint32_t address, uint32_t value) { m_stores.push_back({ address, 4, value }); }
        // Big-endian, as the guest stores it: high word first.
        void Store64(uint32_t address, uint64_t value)
        {
            Store32(address, uint32_t(value >> 32));
            Store32(address + 4, uint32_t(value));
        }
        // A float is stored as its bit pattern.
        void StoreFloat(uint32_t address, float value)
        {
            uint32_t bits;
            memcpy(&bits, &value, sizeof(bits));
            Store32(address, bits);
        }

        // H3_CHECK_NATIVE: also compare these bytes whole (the memory the
        // original may store to), so a store the native misses shows up too.
        // Copies them now: call before anything is stored.
        void Watch(uint32_t address, uint32_t size)
        {
            const uint8_t* bytes = GuestPtr<uint8_t>(address);
            m_watched.push_back({ address, std::vector<uint8_t>(bytes, bytes + size) });
        }

        // Whether a recorded store writes this byte (missed_stores.h).
        static bool Covers(const void* stores, uint32_t address)
        {
            for (const Store& s : static_cast<const GuestStores*>(stores)->m_stores)
                if (address - s.address < s.size)
                    return true;
            return false;
        }

        // Writes the recorded stores in order (big-endian, as the game does).
        void Apply() const
        {
            for (const Store& s : m_stores)
                Write(s);
        }

        // Whether guest memory now holds every recorded value (the last
        // store to an address wins), and every watched range what it held
        // plus the recorded stores; describes the first mismatch in what.
        bool Match(std::string& what) const
        {
            for (const Watched& w : m_watched)
            {
                std::vector<uint8_t> expected = w.bytes;
                for (const Store& s : m_stores)
                    for (uint32_t i = 0; i < s.size; i++)
                        if (s.address + i >= w.address && s.address + i < w.address + expected.size())
                            expected[s.address + i - w.address] = uint8_t(s.value >> (8 * (s.size - 1 - i)));
                const uint8_t* now = GuestPtr<uint8_t>(w.address);
                for (uint32_t i = 0; i < expected.size(); i++)
                {
                    if (now[i] == expected[i])
                        continue;
                    char text[96];
                    snprintf(text, sizeof(text), "watched %08X+%u: native %02X, original %02X", w.address, i, expected[i], now[i]);
                    what = text;
                    return false;
                }
            }
            for (size_t i = 0; i < m_stores.size(); i++)
            {
                const Store& s = m_stores[i];
                bool overwritten = false;
                for (size_t j = i + 1; j < m_stores.size(); j++)
                    overwritten |= m_stores[j].address == s.address && m_stores[j].size == s.size;
                uint32_t now = Read(s);
                if (overwritten || now == s.value)
                    continue;
                char text[96];
                snprintf(text, sizeof(text), "%08X (%u bytes): native %08X, original %08X", s.address, s.size, s.value, now);
                what = text;
                return false;
            }
            return true;
        }

    private:
        // One recorded store: where, how many bytes, and the value.
        struct Store
        {
            uint32_t address, size, value;
        };
        // Writes one recorded store to guest memory (byte-swapped by GuestRef).
        static void Write(const Store& s)
        {
            if (s.size == 1)
                GuestRef<uint8_t>(s.address) = uint8_t(s.value);
            else if (s.size == 2)
                GuestRef<uint16_t>(s.address) = uint16_t(s.value);
            else
                GuestRef<uint32_t>(s.address) = s.value;
        }
        // What guest memory holds now at a store's address and size (the check
        // compares it with the recorded value after the original ran).
        static uint32_t Read(const Store& s)
        {
            if (s.size == 1)
                return GuestRef<uint8_t>(s.address);
            if (s.size == 2)
                return GuestRef<uint16_t>(s.address);
            return GuestRef<uint32_t>(s.address);
        }
        // What guest memory held at a store's address before the original ran
        // (check mode compares the stores against it).
        struct Watched
        {
            uint32_t address;
            std::vector<uint8_t> bytes;
        };
        std::vector<Store> m_stores;
        std::vector<Watched> m_watched;
    };

    // How a replacement with side effects is being run: for the game, or
    // as H3_CHECK_NATIVE's comparison with the original (where it must
    // compute exactly what the original does: behavior changes, such as
    // the 60 Hz content fixes, stay off).
    enum class Run
    {
        Game,
        Check,
    };

    // A replacement that stores to guest memory: body(ctx, stores, run)
    // returns its r3 (std::nullopt: run the original instead) and records
    // its stores. With H3_CHECK_NATIVE the original runs and stands, and
    // both its r3 and its memory are compared with the native's.
    template <typename Body>
    void ReplaceStores(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        GuestStores stores;
        bool check = CheckNativeFor(name);
        std::optional<uint32_t> result = RunBody(ctx, name, [&] { return body(entry, stores, check ? Run::Check : Run::Game); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (check)
        {
            bool complete = CheckedOriginal(ctx, base, original, name, GuestStores::Covers, &stores);
            std::string what;
            bool same = complete && ctx.r3.u32 == *result && stores.Match(what);
            checker.Compare(same, [&] {
                char text[192];
                snprintf(text, sizeof(text), "r3 %08X r4 %08X r1 %08X: r3 native %08X, original %08X; %s", entry.r3.u32, entry.r4.u32,
                    entry.r1.u32, *result, ctx.r3.u32, what.empty() ? "stores match" : what.c_str());
                return std::string(text);
            });
            return;
        }
        // H3_NATIVE_SHADOW=1 (diagnosis): run the original first for every
        // effect it has besides the native's (its stack frame below the
        // caller's, memory outside the stores), then the native's stores, with
        // the registers as on entry but r3: what differs from H3_CHECK_NATIVE
        // and from plain native runs tells where an effect is missing.
        static const bool shadow = EnvFlag("H3_NATIVE_SHADOW");
        if (shadow)
        {
            original(ctx, base);
            auto fpscr = ctx.fpscr;  // the host's float mode is the original's now
            ctx = entry;
            ctx.fpscr = fpscr;
        }
        stores.Apply();
        ctx.r3.u64 = *result;
    }
}

namespace h3::native
{
    // A replacement that returns a float in f1 AND stores to guest memory
    // (vector3d_normalize: length in f1, the unit vector stored): body(ctx,
    // stores, run) returns the f1 result as a float (std::nullopt: run the
    // original) and records its stores. r3 is left as on entry, as with
    // H3_REPLACE_FLOAT. With H3_CHECK_NATIVE the original runs and stands,
    // and its f1 (bit for bit, as the float it computes) and its memory are
    // compared with the native's.
    template <typename Body>
    void ReplaceStoresFloat(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        GuestStores stores;
        bool check = CheckNativeFor(name);
        std::optional<float> result = RunBody(ctx, name, [&] { return body(entry, stores, check ? Run::Check : Run::Game); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (check)
        {
            bool complete = CheckedOriginal(ctx, base, original, name, GuestStores::Covers, &stores);
            float theirs = float(ctx.f1.f64);
            std::string what;
            bool same = complete && memcmp(&theirs, &*result, sizeof(float)) == 0 && stores.Match(what);
            checker.Compare(same, [&] {
                char text[192];
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: f1 native %.9g, original %.9g; %s", entry.r3.u32, entry.r4.u32,
                    *result, theirs, what.empty() ? "stores match" : what.c_str());
                return std::string(text);
            });
            return;
        }
        static const bool shadow = EnvFlag("H3_NATIVE_SHADOW");  // as in ReplaceStores
        if (shadow)
        {
            original(ctx, base);
            auto fpscr = ctx.fpscr;
            ctx = entry;
            ctx.fpscr = fpscr;
        }
        stores.Apply();
        ctx.f1.f64 = double(*result);
    }
}

namespace h3::native
{
    // A replacement that returns a full double in f1 AND stores to guest
    // memory: body(ctx, stores, run) returns f1 (std::nullopt: run the
    // original) and records its stores. r3 is left as on entry. With
    // H3_CHECK_NATIVE the original runs and stands, and its f1 (bit for
    // bit) and its memory are compared with the native's. Mirrors
    // ReplaceStoresFloat.
    template <typename Body>
    void ReplaceStoresDouble(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        PPCContext entry = ctx;
        GuestStores stores;
        bool check = CheckNativeFor(name);
        std::optional<double> result = RunBody(ctx, name, [&] { return body(entry, stores, check ? Run::Check : Run::Game); });
        if (!result)
        {
            original(ctx, base);
            return;
        }
        if (check)
        {
            bool complete = CheckedOriginal(ctx, base, original, name, GuestStores::Covers, &stores);
            double theirs = ctx.f1.f64;
            std::string what;
            bool same = complete && memcmp(&theirs, &*result, sizeof(double)) == 0 && stores.Match(what);
            checker.Compare(same, [&] {
                char text[224];
                snprintf(text, sizeof(text), "f1 %.17g f2 %.17g r4 %08X: f1 native %.17g, original %.17g; %s", entry.f1.f64,
                    entry.f2.f64, entry.r4.u32, *result, theirs, what.empty() ? "stores match" : what.c_str());
                return std::string(text);
            });
            return;
        }
        static const bool shadow = EnvFlag("H3_NATIVE_SHADOW");  // as in ReplaceStores
        if (shadow)
        {
            original(ctx, base);
            auto fpscr = ctx.fpscr;
            ctx = entry;
            ctx.fpscr = fpscr;
        }
        stores.Apply();
        ctx.f1.f64 = *result;
    }
}


#define H3_REPLACE_IMPL(address, name, kind, ...)                                                                  \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name);                                                           \
        ::h3::native::kind(ctx, base, __imp__sub_##address, #name, checker, [&](PPCContext & ctx) __VA_ARGS__);    \
    }

#define H3_REPLACE_INT(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceInt, -> std::optional<uint32_t> __VA_ARGS__)
#define H3_REPLACE_FLOAT(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceFloat, -> std::optional<float> __VA_ARGS__)
#define H3_REPLACE_DOUBLE(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceDouble, -> std::optional<double> __VA_ARGS__)
#define H3_REPLACE_INT64(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceInt64, -> std::optional<uint64_t> __VA_ARGS__)

// A replacement that stores to guest memory (ReplaceStores): the body sees
// ctx, stores (GuestStores) and run (Run), and returns its r3 (void
// functions return their entry r3: the game ignores it).
#define H3_REPLACE_STORES(address, name, ...)                                                                      \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name);                                                           \
        ::h3::native::ReplaceStores(ctx, base, __imp__sub_##address, #name, checker,                               \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<uint32_t> __VA_ARGS__);                                                           \
    }

// A replacement that returns a float (f1) and stores to guest memory
// (ReplaceStoresFloat): the body sees ctx, stores and run, like
// H3_REPLACE_STORES, and returns the float result.
#define H3_REPLACE_STORES_FLOAT(address, name, ...)                                                                \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name);                                                           \
        ::h3::native::ReplaceStoresFloat(ctx, base, __imp__sub_##address, #name, checker,                          \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<float> __VA_ARGS__);                                                              \
    }

// A replacement that returns a full double (f1) and stores to guest memory
// (ReplaceStoresDouble): like H3_REPLACE_STORES_FLOAT with a double result.
#define H3_REPLACE_STORES_DOUBLE(address, name, ...)                                                               \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name);                                                           \
        ::h3::native::ReplaceStoresDouble(ctx, base, __imp__sub_##address, #name, checker,                         \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<double> __VA_ARGS__);                                                             \
    }
