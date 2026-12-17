// The aging of particle emitters (docs/ROADMAP.md 6.4 simulation; address
// 8211), decompiled as H3_REPLACE_STORES (replace.h). Frames are recorded
// (cseries/call_frame.h), those of inlined functions too. Reads that follow a store go through a StoreOverlay. Names are
// guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kEmitters = 476;      // TLS: 44 bytes
    constexpr uint32_t kRealZero = 0x8202251C;

    // An inlined function's LR and back chain.
    uint32_t InnerFrame(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t bytes)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }
}

// particle_emitters_update(f1 seconds) -> NONE: each of TLS 476's elements
// (44 bytes) gets older (+8); once past the life (+32, above 0.0) of every
// one of its definition's 132-byte entries, or without its object (byte +2
// == 1: object +24, whose node s16 +28 places it at +12 from +32), it is
// deleted. Saves r27-r31, f30 / f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(82116680, particle_emitters_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, array = objects::TlsSlot(ctx, kEmitters);
    uint64_t r31 = ctx.r31.u64;
    double seconds = ctx.f1.f64, zero = real(kRealZero);
    if (std::isnan(seconds))
        return std::nullopt;
    Store64(memory, sp - 64, ctx.f30.u64);
    Store64(memory, sp - 56, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 27, 144);
    for (uint32_t handle = cseries::DataNextHandle(array, kNone); handle != kNone;)
    {
        uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * 44, next = cseries::DataNextHandle(array, handle);
        uint32_t definition = RawTagAddress(memory.Load32(element + 4));
        double age = Single(real(element + 8) + seconds);
        if (std::isnan(age))
            return std::nullopt;
        memory.Store32(element + 8, SingleBits(age));
        bool keep = false;
        for (int32_t i = 0; i < int32_t(memory.Load32(definition)) && !keep; i++)
        {
            double life = real(memory.Load32(definition + 4) + uint32_t(i) * 132 + 32);
            keep = !(life > zero) || !(age > life);
        }
        if (keep)
        {
            InnerFrame(memory, frame, 0x82116800, 96);
            if (memory.Load8(element + 2) == 1)
            {
                uint32_t object = memory.Load32(element + 24);
                keep = Call(ctx, base, sub_820AC748, object, kNone) != 0;
                if (keep)
                {
                    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
                    uint32_t data = memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
                    uint32_t node = data + uint32_t(int32_t(int16_t(memory.Load16(data + 316))))
                        + uint32_t(int32_t(int16_t(memory.Load16(element + 28))) * 52);
                    GuestFrame buffer(ctx, base, 16);
                    Call(ctx, base, sub_820ADE58, node, element + 32, buffer.Address(0));
                    for (uint32_t i = 0; i < 12; i += 4)
                        memory.Store32(element + 12 + i, objects::Load32(buffer.Address(i)));
                }
            }
        }
        if (!keep && !cseries::DatumDeleteCall(memory, frame, 0x82116818, kEmitters, handle, r31, array, handle))
            return std::nullopt;
        r31 = array;
        Store64(memory, frame - 8, r31);  // data_next_index's only save
        handle = next;
    }
    return kNone;
})
