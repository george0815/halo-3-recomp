// How to replace one of the game's functions. H3Native/README.md shows it step by step.
//
//   H3_REPLACE_INT(820B36B8, structure_bsp_get_x, { ...; return value; })
//
// The first is the function's address in the game, the second a name for it, and then comes the body. In there ctx
// has the registers with what the function was given. What it returns goes into r3. If it returns std::nullopt (no
// value), the original runs instead: do that when something can't be right, or when it isn't certain that the
// result would be the same.
//
// Which one to use:
//   H3_REPLACE_INT             the result is a whole number (r3)
//   H3_REPLACE_INT64           the same with 64 bits
//   H3_REPLACE_FLOAT           the result is a real number with 32 bits (f1)
//   H3_REPLACE_DOUBLE          the same with 64 bits
//   H3_REPLACE_STORES          the function changes the game's memory, too: the body notes that in "stores"
//   H3_REPLACE_STORES_FLOAT    both, with a real number
//   H3_REPLACE_STORES_DOUBLE   both, with one of 64 bits
//
// native.h has the switches for running the originals again, and for comparing both.

#pragma once

#include "game_function.h"
#include "missed_stores.h"
#include "memory.h"
#include "native.h"
#include "original_stack_room.h"

#include <ppc_recomp_shared.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace h3::native
{
    // One function of the game that we have replaced: its address, and the name that H3_ORIGINAL uses
    struct Replacement
    {
        uint32_t address;
        const char* name;
    };

    // All of them
    inline std::vector<Replacement>& Replacements()
    {
        static std::vector<Replacement> list;
        return list;
    }

    // Each H3_REPLACE_ makes one of these. It puts the function on the list before the program really begins
    struct Registration
    {
        // Puts it on the list
        Registration(uint32_t address, const char* name) { Replacements().push_back({ address, name }); }
    };

    // Runs our version. When it is checked, what the called functions store is noted and undone (missed_stores.h)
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

    // Runs the original for the check. False when it stores something else than we did
    inline bool CheckedOriginal(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name,
        bool (*covered)(const void*, uint32_t) = nullptr, const void* stores = nullptr)
    {
        // Without the check for missed stores there is nothing to compare: simply run it
        uint32_t stackPointer = ctx.r1.u32;
        if (!BeginOriginal())
        {
            original(ctx, base);
            return true;
        }
        // While the original runs, everything it calls has to be the original, too
        ForceOriginal() = true;
        original(ctx, base);
        ForceOriginal() = false;
        return EndOriginal(name, stackPointer, covered, stores);
    }

    // Runs our version, and puts the processor's settings for real numbers back as they were. It may call the
    // console's vector code, which changes them and notes that only in our copy of the registers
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

    // What H3_REPLACE_INT does. It runs the original when H3_ORIGINAL names this function, or when our version gives
    // no value. With H3_CHECK_NATIVE it runs both, says when they differ, and keeps the original's result. Otherwise
    // our result goes into r3
    template <typename Body>
    void ReplaceInt(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        static_cast<void>(base);
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        ReserveStackRoom(entry, checker.StackRoom());
        const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32;
        std::optional<uint32_t> result = RunBody(ctx, name, [&] { return body(entry); });
        // Our version can't do this one: run the original
        if (!result)
        {
            original(ctx, base);
            return;
        }
        // In check mode both run. The game goes on with what the original did, and we only compare
        if (CheckNativeFor(name))
        {
            bool complete = CheckedOriginal(ctx, base, original, name);
            checker.Compare(complete && ctx.r3.u32 == *result, [&] {
                char text[128];
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: native %08X, original %08X", r3, r4, *result,
                    ctx.r3.u32);
                return std::string(text);
            });
            return;  // the original's registers stand
        }
        ctx.r3.u64 = *result;
    }

    // The same for a real number with 32 bits. The registers have 64, but nothing is lost
    template <typename Body>
    void ReplaceFloat(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        static_cast<void>(base);
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        ReserveStackRoom(entry, checker.StackRoom());
        const uint32_t r3 = ctx.r3.u32;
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
                snprintf(text, sizeof(text), "r3 %08X f1 %g: native %.9g, original %.9g", r3, entry.f1.f64, *result,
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
    // The same for a real number with 64 bits. All of them count, so nothing may be rounded
    template <typename Body>
    void ReplaceDouble(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        ReserveStackRoom(entry, checker.StackRoom());
        const uint32_t r3 = ctx.r3.u32;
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
                snprintf(text, sizeof(text), "r3 %08X f1 %.17g: native %.17g, original %.17g", r3, entry.f1.f64,
                    *result, theirs);
                return std::string(text);
            });
            return;
        }
        ctx.f1.f64 = *result;
    }

    // The same for a whole number with 64 bits. (H3_REPLACE_INT only keeps the lower 32)
    template <typename Body>
    void ReplaceInt64(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        ReserveStackRoom(entry, checker.StackRoom());
        const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32;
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
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: native %016llX, original %016llX", r3, r4,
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
    // A list that has room for its first entries in itself, and only asks the system for memory when there are more.
    // Most functions store just a few values, and asking for memory at each call took more time than the rest
    template <typename Entry, size_t kInside>
    class ShortList
    {
    public:
        ShortList() {}
        ShortList(const ShortList&) = delete;
        ShortList& operator=(const ShortList&) = delete;

        void push_back(const Entry& entry)
        {
            // Full? Then move everything to a place that is twice as large
            if (m_count == m_room)
            {
                std::unique_ptr<Entry[]> larger(new Entry[m_room * 2]);
                memcpy(larger.get(), m_entries, m_count * sizeof(Entry));
                m_more = std::move(larger);
                m_entries = m_more.get();
                m_room *= 2;
            }
            m_entries[m_count++] = entry;
        }
        size_t size() const { return m_count; }
        const Entry& operator[](size_t index) const { return m_entries[index]; }
        const Entry* begin() const { return m_entries; }
        const Entry* end() const { return m_entries + m_count; }

    private:
        static_assert(std::is_trivially_copyable_v<Entry>);
        Entry m_inside[kInside];  // not filled in: only the first m_count of them mean something
        std::unique_ptr<Entry[]> m_more;
        Entry* m_entries = m_inside;
        size_t m_count = 0, m_room = kInside;
    };

    // What a replacement wants to store in the game's memory. It isn't written at once but noted, so that the
    // check (H3_CHECK_NATIVE) can compare it with what the original has stored. So the memory stays as it was
    // while our version runs: whoever needs a new value again has to keep it, or use a StoreOverlay
    class GuestStores
    {
    public:
        // Note a store of each size
        void Store8(uint32_t address, uint8_t value) { m_stores.push_back({ address, 1, value }); }
        void Store16(uint32_t address, uint16_t value) { m_stores.push_back({ address, 2, value }); }
        void Store32(uint32_t address, uint32_t value) { m_stores.push_back({ address, 4, value }); }
        // As the console does it: the upper half comes first
        void Store64(uint32_t address, uint64_t value)
        {
            Store32(address, uint32_t(value >> 32));
            Store32(address + 4, uint32_t(value));
        }
        // A real number is stored as its 32 bits
        void StoreFloat(uint32_t address, float value)
        {
            uint32_t bits;
            memcpy(&bits, &value, sizeof(bits));
            Store32(address, bits);
        }

        // For the check: also compare these bytes, which the original may store to. So a store that we have
        // forgotten shows up, too. It copies them now, so call it before anything is stored
        void Watch(uint32_t address, uint32_t size)
        {
            const uint8_t* bytes = GuestPtr<uint8_t>(address);
            m_watched.push_back({ address, std::vector<uint8_t>(bytes, bytes + size) });
        }

        // Whether one of our stores writes this byte (missed_stores.h)
        static bool Covers(const void* stores, uint32_t address)
        {
            for (const Store& s : static_cast<const GuestStores*>(stores)->m_stores)
                if (address - s.address < s.size)
                    return true;
            return false;
        }

        // Writes everything that was noted, in order; the highest byte first, as the console does
        void Apply() const
        {
            for (const Store& s : m_stores)
                Write(s);
        }

        // Whether the memory now holds all that we have noted (the last store counts), and whether everything
        // that is watched is as it was, except for that. The first difference goes into "what"
        bool Match(std::string& what) const
        {
            // First the watched memory: what should be in it now? What was there before, plus our own
            // stores
            for (const Watched& w : m_watched)
            {
                std::vector<uint8_t> expected = w.bytes;
                for (const Store& s : m_stores)
                    for (uint32_t i = 0; i < s.size; i++)
                        if (s.address + i >= w.address && s.address + i < w.address + expected.size())
                            expected[s.address + i - w.address] = uint8_t(s.value >> (8 * (s.size - 1 - i)));
                // Compare that with what is really there, byte by byte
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
            // Then each of our stores. One that was written over later doesn't count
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
        // One store: where, how many bytes, and the value
        struct Store
        {
            uint32_t address, size, value;
        };
        // Writes one of them into the game's memory, the highest byte first
        static void Write(const Store& s)
        {
            if (s.size == 1)
                GuestRef<uint8_t>(s.address) = uint8_t(s.value);
            else if (s.size == 2)
                GuestRef<uint16_t>(s.address) = uint16_t(s.value);
            else
                GuestRef<uint32_t>(s.address) = s.value;
        }
        // What the memory holds at that place now
        static uint32_t Read(const Store& s)
        {
            if (s.size == 1)
                return GuestRef<uint8_t>(s.address);
            if (s.size == 2)
                return GuestRef<uint16_t>(s.address);
            return GuestRef<uint32_t>(s.address);
        }
        // What the memory held before the original ran
        struct Watched
        {
            uint32_t address;
            std::vector<uint8_t> bytes;
        };
        ShortList<Store, 16> m_stores;
        std::vector<Watched> m_watched;
    };

    // Why one of our versions runs: for the game, or to be compared with the original. In the second case it has to
    // do exactly the same, without any repairs
    enum class Run
    {
        Game,
        Check,
    };

    // A replacement that stores something. The body returns r3 (no value: run the original instead), and notes
    // its stores. With H3_CHECK_NATIVE the original runs and counts; both its r3 and what it has stored are
    // compared with ours
    template <typename Body>
    void ReplaceStores(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32;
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
                snprintf(text, sizeof(text), "r3 %08X r4 %08X r1 %08X: r3 native %08X, original %08X; %s", r3, r4,
                    entry.r1.u32, *result, ctx.r3.u32, what.empty() ? "stores match" : what.c_str());
                return std::string(text);
            });
            return;
        }
        // H3_NATIVE_SHADOW=1, for finding faults: run the original first, and then our stores over it. If a film goes
        // right with this but wrong with our version alone, then our version has forgotten something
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
    // A replacement that gives a real number (32 bits) in f1 and also stores something, like vector3d_normalize. The
    // body returns f1 (no value: run the original instead), and notes its stores; r3 stays as it was. The check
    // compares f1 bit by bit, and what was stored
    template <typename Body>
    void ReplaceStoresFloat(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32;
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
                snprintf(text, sizeof(text), "r3 %08X r4 %08X: f1 native %.9g, original %.9g; %s", r3, r4,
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
    // The same with a real number of 64 bits in f1
    template <typename Body>
    void ReplaceStoresDouble(PPCContext& ctx, uint8_t* base, PPCFunc* original, const char* name, NativeCheck& checker, Body&& body)
    {
        if (UseOriginal(name))
        {
            original(ctx, base);
            return;
        }
        // The function may change its copy of the registers, so keep what it was given for the message below
        PPCContext entry = ctx;
        const uint32_t r4 = ctx.r4.u32;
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
                    entry.f2.f64, r4, *result, theirs, what.empty() ? "stores match" : what.c_str());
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
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));                                                           \
        ::h3::native::kind(ctx, base, __imp__sub_##address, #name, checker, [&](PPCContext & ctx) __VA_ARGS__);    \
    }

#define H3_REPLACE_INT(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceInt, -> std::optional<uint32_t> __VA_ARGS__)
#define H3_REPLACE_FLOAT(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceFloat, -> std::optional<float> __VA_ARGS__)
#define H3_REPLACE_DOUBLE(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceDouble, -> std::optional<double> __VA_ARGS__)
#define H3_REPLACE_INT64(address, name, ...) H3_REPLACE_IMPL(address, name, ReplaceInt64, -> std::optional<uint64_t> __VA_ARGS__)

// Replaces a function that changes the game's memory. The body gets ctx, stores (what to change) and run (why it
// runs), and returns r3. When the original returns nothing, return r3 as it came
#define H3_REPLACE_STORES(address, name, ...)                                                                      \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));                                                           \
        ::h3::native::ReplaceStores(ctx, base, __imp__sub_##address, #name, checker,                               \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<uint32_t> __VA_ARGS__);                                                           \
    }

// The same for one that also gives a real number with 32 bits
#define H3_REPLACE_STORES_FLOAT(address, name, ...)                                                                \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));                                                           \
        ::h3::native::ReplaceStoresFloat(ctx, base, __imp__sub_##address, #name, checker,                          \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<float> __VA_ARGS__);                                                              \
    }

// The same with 64 bits
#define H3_REPLACE_STORES_DOUBLE(address, name, ...)                                                               \
    PPC_FUNC_IMPL(__imp__sub_##address);                                                                           \
    static ::h3::native::Registration h3_registration_##address(0x##address, #name);                               \
    PPC_FUNC(sub_##address)                                                                                        \
    {                                                                                                              \
        static ::h3::native::NativeCheck checker(#name, ::h3::native::OriginalStackRoom(0x##address));                                                           \
        ::h3::native::ReplaceStoresDouble(ctx, base, __imp__sub_##address, #name, checker,                         \
            [&](PPCContext & ctx, ::h3::native::GuestStores & stores, ::h3::native::Run run)                       \
                -> std::optional<double> __VA_ARGS__);                                                             \
    }
