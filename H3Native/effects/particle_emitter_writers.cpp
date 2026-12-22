// Effects over the whole picture (a shake, a blur after an explosion) that get older.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    // What a function that is called here in the original leaves on the stack
    uint32_t InnerFrame(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t bytes)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }
}

// Lets all effects over the picture get older, moves those that belong to an object, and deletes those that are
// over.
//   In:  f1 how much time has passed
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(82116680, screen_effects_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, array = objects::TlsSlot(ctx, kEmitters);
    uint64_t r31 = ctx.r31.u64;
    double seconds = ctx.f1.f64, zero = real(kRealZero);
    if (std::isnan(seconds))
        return std::nullopt;
    // What the original function leaves on the stack
    Store64(memory, sp - 64, ctx.f30.u64);
    Store64(memory, sp - 56, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 27, 144);
    for (uint32_t handle = cseries::DataNextHandle(array, kNone); handle != kNone;)
    {
        // The next one has to be known first: this one may be deleted
        uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * 44, next = cseries::DataNextHandle(array, handle);
        uint32_t definition = RawTagAddress(memory.Load32(element + 4));
        double age = Single(real(element + 8) + seconds);
        if (std::isnan(age))
            return std::nullopt;
        memory.Store32(element + 8, SingleBits(age));
        // Is a part of it still going on? One without an end always is
        bool keep = false;
        for (int32_t i = 0; i < int32_t(memory.Load32(definition)) && !keep; i++)
        {
            double life = real(memory.Load32(definition + 4) + uint32_t(i) * 132 + 32);
            keep = !(life > zero) || !(age > life);
        }
        if (keep)
        {
            InnerFrame(memory, frame, 0x82116800, 96);
            // It belongs to an object. Does that still exist?
            if (memory.Load8(element + 2) == 1)
            {
                uint32_t object = memory.Load32(element + 24);
                keep = Call(ctx, base, sub_820AC748, object, kNone) != 0;
                if (keep)
                {
                    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
                    uint32_t data = memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
                    // Then move it to where the object's node is now
                    uint32_t node = data + uint32_t(int32_t(int16_t(memory.Load16(data + 316))))
                        + uint32_t(int32_t(int16_t(memory.Load16(element + 28))) * 52);
                    GuestFrame buffer(ctx, base, 16);
                    Call(ctx, base, sub_820ADE58, node, element + 32, buffer.Address(0));
                    for (uint32_t i = 0; i < 12; i += 4)
                        memory.Store32(element + 12 + i, objects::Load32(buffer.Address(i)));
                }
            }
        }
        // It is over
        if (!keep && !cseries::DatumDeleteCall(memory, frame, 0x82116818, kEmitters, handle, r31, array, handle))
            return std::nullopt;
        r31 = array;
        Store64(memory, frame - 8, r31);  // data_next_index's only save
        handle = next;
    }
    return kNone;
})
