#pragma once

#include "types.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Flag bit positions (matches uCsim f8 implementation)
// ============================================================================

#define FLAG_O 0x01
#define FLAG_Z 0x02
#define FLAG_N 0x04
#define FLAG_C 0x08
#define FLAG_H 0x10

#define F8_IRQ_VECTOR 0x4004

#define FLAG_ALL (FLAG_O | FLAG_Z | FLAG_N | FLAG_C | FLAG_H)
#define FLAG_ALL_H (FLAG_O | FLAG_Z | FLAG_N | FLAG_C) // all except H
#define FLAG_CZN (FLAG_C | FLAG_Z | FLAG_N)
#define FLAG_ZN (FLAG_Z | FLAG_N)
#define FLAG_OZN (FLAG_O | FLAG_Z | FLAG_N)
#define FLAG_CZ (FLAG_C | FLAG_Z)

// ============================================================================
// Prefix byte values (from uCsim decode.h)
// ============================================================================

#define PREF_SWAPOP_BYTE 0x9C
#define PREF_ALT1_BYTE 0x9D
#define PREF_ALT2_BYTE 0x9E
#define PREF_ALT3_BYTE 0x9F
#define PREF_ALT4_BYTE 0x94
#define PREF_ALT5_BYTE 0xD8

// Prefix flags (internal bitmask representation)
#define PREF_SWAP 0x01
#define PREF_ALT1 0x02
#define PREF_ALT2 0x04
#define PREF_ALT3 0x08
#define PREF_ALT4 0x10
#define PREF_ALT5 0x20

// ============================================================================
// CPU state
// ============================================================================

typedef struct F8State {
    UINT16 pc;
    UINT16 sp;
    UINT8 xl, xh; // X register pair (xl = low byte)
    UINT8 yl, yh; // Y register pair (yl = low byte)
    UINT8 zl, zh; // Z register pair (zl = low byte)
    UINT8 f;      // Flags byte: ---HCNZO
    UINT8 halted;
    UINT8 int_active;
    UINT8 *memory; // 64K flat address space
} F8State;

// ============================================================================
// Execution statistics
// ============================================================================

typedef struct F8ExecStats {
    UINT64 total_clocks;
    UINT16 min_sp;
    bool min_sp_set;
} F8ExecStats;

// ============================================================================
// Register access macros (16-bit composed from byte pairs, little-endian)
// ============================================================================

#define F8_X(s) ((UINT16)((s)->xh) << 8 | (s)->xl)
#define F8_Y(s) ((UINT16)((s)->yh) << 8 | (s)->yl)
#define F8_Z(s) ((UINT16)((s)->zh) << 8 | (s)->zl)

#define F8_SET_X(s, v)                                                                                                 \
    do {                                                                                                               \
        (s)->xl = (UINT8)((v) & 0xFF);                                                                                 \
        (s)->xh = (UINT8)((v) >> 8);                                                                                   \
    } while (0)
#define F8_SET_Y(s, v)                                                                                                 \
    do {                                                                                                               \
        (s)->yl = (UINT8)((v) & 0xFF);                                                                                 \
        (s)->yh = (UINT8)((v) >> 8);                                                                                   \
    } while (0)
#define F8_SET_Z(s, v)                                                                                                 \
    do {                                                                                                               \
        (s)->zl = (UINT8)((v) & 0xFF);                                                                                 \
        (s)->zh = (UINT8)((v) >> 8);                                                                                   \
    } while (0)

// ============================================================================
// API
// ============================================================================

// State management
F8State *F8Init(void);
void F8Free(F8State *state);
void F8Reset(F8State *state, UINT16 pc, UINT16 sp);

// Execute one instruction. Returns 1 on halt (TRAP), 0 otherwise.
int F8Step(F8State *state, F8ExecStats *stats);

// Dispatch interrupt: push PC, jump to vector, set int_active.
void F8DispatchIRQ(F8State *state);

// Disassemble instruction at pc into out buffer. Returns instruction length.
// Handles prefix detection internally.
int F8Disassemble(const UINT8 *codebuffer, int pc, char *out, size_t out_len);

// Memory accessors
UINT8 *F8GetMemory(F8State *state);

#ifdef __cplusplus
}
#endif
