// Was a message that is packed bit by bit (a "bitstream") read as it should be? The functions that read and write its bits are in bitstream.cpp,
// where its parts are listed, too.

#pragma once

#include "objects/object_reads.h"

#include <cstdint>

namespace h3::native::cseries::bit_streams
{
    // Was more read than there is? Then some of the numbers that were read have no meaning
    inline bool EndedTooEarly(uint32_t stream)
    {
        return int32_t(objects::Load32(stream + 24)) > int32_t(objects::Load32(stream + 8) * 8);
    }

    // The same, or the message was written with extra checks for tests (+20), which this game can't read. Such a message is thrown away
    inline bool IsBroken(uint32_t stream) { return objects::Load8(stream + 20) != 0 || EndedTooEarly(stream); }
}
