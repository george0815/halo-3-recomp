// Goes in front of every file with natives when it is compiled for the twin test: a call through a pointer goes to the test.
// (Calls of fixed functions need nothing: stand_ins.cpp, which prepare.py writes, has a sub_xxxxxxxx for each that calls the test)
#pragma once

#include <cstddef>
#include <cstdint>

struct PPCContext;
// arguments: how many the native gives
void twinIndirect(PPCContext& ctx, uint8_t* base, uint32_t target, int arguments);
#define PPC_CALL_INDIRECT_FUNC(x) twinIndirect(ctx, base, x, int(sizeof...(Args)))
