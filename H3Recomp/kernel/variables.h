// xboxkrnl data exports (variables like KeTimeStampBundle), created in guest
// memory on demand.

#pragma once

#include <cstdint>

namespace h3::kernel
{
    // Guest address of an xboxkrnl data export (KeTimeStampBundle,
    // VdHSIOCalibrationLock, ...) by ordinal, created on first use. 0 for
    // ordinals that aren't implemented. XenonRecomp only resolves function
    // imports; the module loader patches these into variable import slots.
    uint32_t KernelVariable(uint16_t ordinal);

    // Brings KeTimeStampBundle up to date now (H3_AUDIO_LOCKSTEP).
    void RefreshTimeStampBundle();
}
