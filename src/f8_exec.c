// ---------------------------------------------------------------------------
// F8 Trace - Instruction execution engine
// ---------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "f8_cpu.h"

// ---------------------------------------------------------------------------
// Parity table (from uCsim glob.cc) - 1 = even parity, 0 = odd parity
// Used by TST/TSTW to set O flag
// ---------------------------------------------------------------------------

static const UINT8 ptab[256] = {
    1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1,
    0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0,
    0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0,
    1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1,
    0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1,
    1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
};

// ---------------------------------------------------------------------------
// Allowed prefixes table (from uCsim glob.cc)
// Each entry is a bitmask of allowed PREF_* flags for that opcode.
// After prefix detection, prefixes &= allowed_prefs[opcode] strips invalid ones.
// ---------------------------------------------------------------------------

#define PN 0x00                                                                    // none
#define PS PREF_SWAP                                                               // swap only
#define PA (PREF_SWAP | PREF_ALT1 | PREF_ALT2 | PREF_ALT3 | PREF_ALT4 | PREF_ALT5) // any
#define PW (PREF_ALT2 | PREF_ALT3)                                                 // acc16 selection
#define P6 (PREF_ALT2 | PREF_ALT3 | PREF_ALT4)                                     // 3 alt variants
#define PD (PREF_ALT1 | PREF_ALT2 | PREF_ALT3 | PREF_ALT4 | PREF_ALT5)             // all except swap
#define P2 (PREF_SWAP | P6)                                                        // swap + 3 alt

static const UINT8 allowed_prefs[256] = {
    /*          _0 _1 _2 _3   _4 _5 _6 _7   _8 _9 _a _b   _c _d _e _f */
    /* 0_ */ PN, PA, PA, PA, PA, PA, PA, PA, PN, PA, PA, PA, PA, PA, PA, PA,
    /* 1_ */ PD, PA, PA, PA, PA, PA, PA, PA, PD, PA, PA, PA, PA, PA, PA, PA,
    /* 2_ */ PD, PA, PA, PA, PA, PA, PA, PA, PD, PA, PA, PA, PA, PA, PA, PA,
    /* 3_ */ PD, PA, PA, PA, PA, PA, PA, PA, PD, PA, PA, PA, PA, PA, PA, PA,
    /* 4_ */ PN, PN, PD, PN, PN, PN, PD, PN, PN, PN, PD, PN, PN, PN, PD, PN,
    /* 5_ */ PN, PN, PD, PN, PN, PN, PD, PN, PN, PN, PD, PN, PN, PN, PD, PN,
    /* 6_ */ PN, PN, PD, PN, PN, PW, PN, PW, PN, PN, PN, PN, PN, PN, PN, PN,
    /* 7_ */ PA, PA, PA, PA, PD, PA, PA, PA, PD, PA, PA, PA, PD, PA, PA, PA,
    /* 8_ */ PD, PD, PD, PD, PD, PD, PA, PA, PA, PA, PA, PD, PD, PD, PD, PD,
    /* 9_ */ PN, PD, PD, P6, PN, PD, PD, PD, PD, PD, PD, PN, 0,  0,  0,  0,
    /* a_ */ PN, PN, PN, PW, PN, PN, PN, PW, PN, PN, PN, PW, PN, PN, PN, PW,
    /* b_ */ PN, PN, PN, PW, P6, P6, P6, P6, P6, P6, PN, PN, PN, PN, PN, PN,
    /* c_ */ P6, P6, P6, P6, P6, P6, P6, P6, P6, P6, P6, P6, P6, PD, PW, PN,
    /* d_ */ PA, PN, PN, PN, PN, PN, PW, PN, PS, PN, PN, PW, PN, PS, PD, PS,
    /* e_ */ P6, P6, P6, P6, P6, P6, PN, PN, PN, P6, PN, P6, PN, PN, PD, PD,
    /* f_ */ PD, PA, PA, PA, PW, PW, P6, PN, P6, PN, P6, P6, PD, PA, PA, PA,
};

#undef PN
#undef PS
#undef PA
#undef PW
#undef P6
#undef PD
#undef P2

// ---------------------------------------------------------------------------
// Fetch helpers
// ---------------------------------------------------------------------------

static inline UINT8 fetch8(F8State *s) {
    return s->memory[s->pc++];
}

static inline UINT16 fetch16(F8State *s) {
    UINT16 lo = s->memory[s->pc++];
    UINT16 hi = s->memory[s->pc++];
    return lo | (hi << 8);
}

// ---------------------------------------------------------------------------
// Memory helpers
// ---------------------------------------------------------------------------

static inline UINT16 mem_read16(F8State *s, UINT16 addr) {
    return (UINT16)s->memory[addr] | ((UINT16)s->memory[(UINT16)(addr + 1)] << 8);
}

static inline void mem_write16(F8State *s, UINT16 addr, UINT16 val) {
    s->memory[addr] = (UINT8)(val & 0xFF);
    s->memory[(UINT16)(addr + 1)] = (UINT8)(val >> 8);
}

// ---------------------------------------------------------------------------
// Push/pop helpers (from uCsim f8.cc)
// push2: high byte at --sp, then low byte at --sp
// pop2: low byte at sp++, then high byte at sp++
// ---------------------------------------------------------------------------

static inline void push1(F8State *s, UINT8 val) {
    s->memory[--s->sp] = val;
}

static inline UINT8 pop1(F8State *s) {
    return s->memory[s->sp++];
}

static inline void push2(F8State *s, UINT16 val) {
    s->memory[--s->sp] = (UINT8)(val >> 8);
    s->memory[--s->sp] = (UINT8)(val & 0xFF);
}

static inline UINT16 pop2(F8State *s) {
    UINT16 lo = s->memory[s->sp++];
    UINT16 hi = s->memory[s->sp++];
    return lo | (hi << 8);
}

// ---------------------------------------------------------------------------
// Accumulator/register selection based on prefix
// ---------------------------------------------------------------------------

static UINT8 *get_acc8(F8State *s, int prefix) {
    if (prefix & PREF_ALT1)
        return &s->xh;
    if (prefix & PREF_ALT2)
        return &s->yl;
    if (prefix & PREF_ALT3)
        return &s->zl;
    if (prefix & PREF_ALT4)
        return &s->yh;
    if (prefix & PREF_ALT5)
        return &s->zh;
    return &s->xl;
}

static UINT16 get_acc16(F8State *s, int prefix) {
    if (prefix & (PREF_ALT2 | PREF_ALT4))
        return F8_Z(s);
    if (prefix & PREF_ALT3)
        return F8_X(s);
    return F8_Y(s);
}

static void set_acc16(F8State *s, int prefix, UINT16 val) {
    if (prefix & (PREF_ALT2 | PREF_ALT4)) {
        F8_SET_Z(s, val);
        return;
    }
    if (prefix & PREF_ALT3) {
        F8_SET_X(s, val);
        return;
    }
    F8_SET_Y(s, val);
}

static UINT16 get_rop16(F8State *s, int prefix) {
    if (prefix & (PREF_ALT2 | PREF_ALT4))
        return F8_Y(s);
    if (prefix & (PREF_ALT3 | PREF_ALT5))
        return F8_Z(s);
    return F8_X(s);
}

static void set_rop16(F8State *s, int prefix, UINT16 val) {
    if (prefix & (PREF_ALT2 | PREF_ALT4)) {
        F8_SET_Y(s, val);
        return;
    }
    if (prefix & (PREF_ALT3 | PREF_ALT5)) {
        F8_SET_Z(s, val);
        return;
    }
    F8_SET_X(s, val);
}

// ---------------------------------------------------------------------------
// 8-bit ALU helpers
// Sets all 5 flags: O, Z, N, C, H
// ---------------------------------------------------------------------------

static UINT8 alu_add8(F8State *s, UINT8 a, UINT8 b, UINT8 cin) {
    UINT16 r16 = (UINT16)a + b + cin;
    UINT8 r = (UINT8)r16;
    s->f &= ~FLAG_ALL;
    if (!r)
        s->f |= FLAG_Z;
    if (r & 0x80)
        s->f |= FLAG_N;
    if (r16 > 0xFF)
        s->f |= FLAG_C;
    if (((a & b & ~r) | (~a & ~b & r)) & 0x80)
        s->f |= FLAG_O;
    if (((a & 0xF) + (b & 0xF) + cin) > 0xF)
        s->f |= FLAG_H;
    return r;
}

// sub8: a + ~b + cin. For SUB: cin=1. For SBC: cin=carry_flag.
static UINT8 alu_sub8(F8State *s, UINT8 a, UINT8 b, UINT8 cin) {
    return alu_add8(s, a, (UINT8)(~b), cin);
}

// OR/AND/XOR: only Z and N flags
static UINT8 alu_or8(F8State *s, UINT8 a, UINT8 b) {
    UINT8 r = a | b;
    s->f = (s->f & ~FLAG_ZN) | (!r ? FLAG_Z : 0) | ((r & 0x80) ? FLAG_N : 0);
    return r;
}

static UINT8 alu_and8(F8State *s, UINT8 a, UINT8 b) {
    UINT8 r = a & b;
    s->f = (s->f & ~FLAG_ZN) | (!r ? FLAG_Z : 0) | ((r & 0x80) ? FLAG_N : 0);
    return r;
}

static UINT8 alu_xor8(F8State *s, UINT8 a, UINT8 b) {
    UINT8 r = a ^ b;
    s->f = (s->f & ~FLAG_ZN) | (!r ? FLAG_Z : 0) | ((r & 0x80) ? FLAG_N : 0);
    return r;
}

// ---------------------------------------------------------------------------
// 16-bit ALU helpers
// Sets C, Z, N, O (NOT H - preserves H)
// ---------------------------------------------------------------------------

static UINT16 alu_add16(F8State *s, UINT16 a, UINT16 b, UINT8 cin) {
    UINT32 r32 = (UINT32)a + b + cin;
    UINT16 r = (UINT16)r32;
    s->f &= FLAG_H; // clear all except H
    if (!r)
        s->f |= FLAG_Z;
    if (r & 0x8000)
        s->f |= FLAG_N;
    if (r32 > 0xFFFF)
        s->f |= FLAG_C;
    if (((a & b & ~r) | (~a & ~b & r)) & 0x8000)
        s->f |= FLAG_O;
    return r;
}

static UINT16 alu_sub16(F8State *s, UINT16 a, UINT16 b, UINT8 cin) {
    return alu_add16(s, a, (UINT16)(~b), cin);
}

static UINT16 alu_or16(F8State *s, UINT16 a, UINT16 b) {
    UINT16 r = a | b;
    s->f &= ~(FLAG_O | FLAG_Z | FLAG_N);
    if (!r)
        s->f |= FLAG_Z;
    if (r & 0x8000)
        s->f |= FLAG_N;
    return r;
}

static UINT16 alu_xor16(F8State *s, UINT16 a, UINT16 b) {
    UINT16 r = a ^ b;
    s->f &= ~(FLAG_O | FLAG_Z | FLAG_N);
    if (!r)
        s->f |= FLAG_Z;
    if (r & 0x8000)
        s->f |= FLAG_N;
    return r;
}

// ---------------------------------------------------------------------------
// 8-bit two-operand ALU dispatcher (opcodes 0x01-0x3F, excluding 0x00/0x08)
//
// row = opcode >> 3:
//   0=SUB, 1=SBC, 2=ADD, 3=ADC, 4=CP, 5=OR, 6=AND, 7=XOR
// col = opcode & 7:
//   0=#i8, 1=mm, 2=(n,sp), 3=(nn,z), 4=zl, 5=xh, 6=yl, 7=yh
// Note: SUB/SBC have no #i8 form (col 0 = TRAP/NOP)
// ---------------------------------------------------------------------------

static void exec_alu8(F8State *s, UINT8 *acc8, int row, int col, int prefix) {
    UINT8 src_val;
    UINT16 src_addr = 0;
    UINT8 *src_reg = NULL;
    int is_mem = 0;

    switch (col) {
    case 0:
        src_val = fetch8(s);
        break;
    case 1:
        src_addr = fetch16(s);
        src_val = s->memory[src_addr];
        is_mem = 1;
        break;
    case 2:
        src_addr = s->sp + fetch8(s);
        src_val = s->memory[src_addr];
        is_mem = 1;
        break;
    case 3:
        src_addr = (UINT16)(fetch16(s) + F8_Z(s));
        src_val = s->memory[src_addr];
        is_mem = 1;
        break;
    case 4:
        src_val = s->zl;
        src_reg = &s->zl;
        break;
    case 5:
        src_val = s->xh;
        src_reg = &s->xh;
        break;
    case 6:
        src_val = s->yl;
        src_reg = &s->yl;
        break;
    case 7:
        src_val = s->yh;
        src_reg = &s->yh;
        break;
    default:
        src_val = 0;
        break;
    }

    // Swap: exchange op1/op2 and destination
    UINT8 a, b;
    if (prefix & PREF_SWAP) {
        a = src_val;
        b = *acc8;
    } else {
        a = *acc8;
        b = src_val;
    }

    // Compute carry-in before ALU modifies flags
    UINT8 cin;
    UINT8 result;
    int store = 1;

    switch (row) {
    case 0: // SUB
        result = alu_sub8(s, a, b, 1);
        break;
    case 1: // SBC
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_sub8(s, a, b, cin);
        break;
    case 2: // ADD
        result = alu_add8(s, a, b, 0);
        break;
    case 3: // ADC
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_add8(s, a, b, cin);
        break;
    case 4: // CP (no store)
        (void)alu_sub8(s, a, b, 1);
        store = 0;
        break;
    case 5: // OR
        result = alu_or8(s, a, b);
        break;
    case 6: // AND
        result = alu_and8(s, a, b);
        break;
    case 7: // XOR
        result = alu_xor8(s, a, b);
        break;
    default:
        result = 0;
        break;
    }

    if (store) {
        if (prefix & PREF_SWAP) {
            if (is_mem)
                s->memory[src_addr] = result;
            else if (src_reg)
                *src_reg = result;
        } else {
            *acc8 = result;
        }
    }
}

// ---------------------------------------------------------------------------
// 8-bit shift/inc/dec/clr/tst dispatcher (opcodes 0x40-0x5F)
//
// group = (opcode - 0x40) >> 2:
//   0=SRL, 1=SLL, 2=RRC, 3=RLC, 4=INC, 5=DEC, 6=CLR, 7=TST
// mode = opcode & 3:
//   0=mm, 1=(n,sp), 2=acc, 3=(n,y)
// ---------------------------------------------------------------------------

static void exec_shift8(F8State *s, UINT8 *acc8, int group, int mode) {
    UINT8 val;
    UINT16 addr = 0;
    int is_mem = 0;

    switch (mode) {
    case 0:
        addr = fetch16(s);
        val = s->memory[addr];
        is_mem = 1;
        break;
    case 1:
        addr = (UINT16)(s->sp + fetch8(s));
        val = s->memory[addr];
        is_mem = 1;
        break;
    case 2:
        val = *acc8;
        break;
    case 3:
        addr = (UINT16)(F8_Y(s) + (INT8)fetch8(s));
        val = s->memory[addr];
        is_mem = 1;
        break;
    default:
        val = 0;
        break;
    }

    UINT8 result = val;

    switch (group) {
    case 0: { // SRL: 0->xxxxxxxx->C
        s->f &= ~FLAG_CZN;
        if (val & 1)
            s->f |= FLAG_C;
        result = val >> 1;
        if (!result)
            s->f |= FLAG_Z;
        break;
    }
    case 1: { // SLL: C<-xxxxxxxx<-0
        s->f &= ~FLAG_CZN;
        if (val & 0x80)
            s->f |= FLAG_C;
        result = (UINT8)(val << 1);
        if (!result)
            s->f |= FLAG_Z;
        if (result & 0x80)
            s->f |= FLAG_N;
        break;
    }
    case 2: { // RRC: C->xxxxxxxx->C (rotate right through carry)
        UINT8 oldc = (s->f & FLAG_C) ? 0x80 : 0;
        s->f &= ~FLAG_CZN;
        if (val & 1)
            s->f |= FLAG_C;
        result = (val >> 1) | oldc;
        if (!result)
            s->f |= FLAG_Z;
        if (result & 0x80)
            s->f |= FLAG_N;
        break;
    }
    case 3: { // RLC: C<-xxxxxxxx<-C (rotate left through carry)
        UINT8 oldc = (s->f & FLAG_C) ? 1 : 0;
        s->f &= ~FLAG_CZN;
        if (val & 0x80)
            s->f |= FLAG_C;
        result = (UINT8)(val << 1) | oldc;
        if (!result)
            s->f |= FLAG_Z;
        if (result & 0x80)
            s->f |= FLAG_N;
        break;
    }
    case 4: { // INC
        result = val + 1;
        s->f &= ~FLAG_CZN;
        if (!result)
            s->f |= FLAG_C | FLAG_Z;
        if (result & 0x80)
            s->f |= FLAG_N;
        break;
    }
    case 5: { // DEC
        result = val - 1;
        s->f &= ~FLAG_CZN;
        if (result != 0xFF)
            s->f |= FLAG_C;
        if (!result)
            s->f |= FLAG_Z;
        if (result & 0x80)
            s->f |= FLAG_N;
        break;
    }
    case 6: // CLR
        result = 0;
        break;
    case 7: // TST (don't modify value, just set flags)
        s->f &= ~FLAG_ALL_H;
        if (val & 0x80)
            s->f |= FLAG_N;
        if (!val)
            s->f |= FLAG_Z;
        s->f |= ptab[val]; // parity -> O flag
        return;            // no write-back
    }

    if (is_mem)
        s->memory[addr] = result;
    else
        *acc8 = result;
}

// ---------------------------------------------------------------------------
// 16-bit two-operand ALU dispatcher
// op_type: 0=ADDW, 1=ADCW, 2=SUBW, 3=SBCW, 4=ORW, 5=XORW
// mode: 0=#i16, 1=mm, 2=(n,sp), 3=register
//
// Swap behavior (from uCsim):
//   Memory: computation always acc16 OP mem. Swap only changes destination.
//   Register: swap changes to X OP acc16, stored in X.
// ---------------------------------------------------------------------------

static void exec_alu16_2op(F8State *s, int prefix, int op_type, int mode) {
    UINT16 a_val, b_val;
    UINT16 src_addr = 0;
    int is_mem = 0;
    int write_x = 0;

    if (mode == 3) {
        // Register mode
        if (prefix & PREF_SWAP) {
            a_val = F8_X(s);
            b_val = get_acc16(s, prefix);
            write_x = 1;
        } else {
            a_val = get_acc16(s, prefix);
            b_val = get_rop16(s, prefix);
        }
    } else {
        a_val = get_acc16(s, prefix);
        switch (mode) {
        case 0:
            b_val = fetch16(s);
            break;
        case 1:
            src_addr = fetch16(s);
            b_val = mem_read16(s, src_addr);
            is_mem = 1;
            break;
        case 2:
            src_addr = (UINT16)(s->sp + fetch8(s));
            b_val = mem_read16(s, src_addr);
            is_mem = 1;
            break;
        default:
            b_val = 0;
            break;
        }
    }

    UINT8 cin;
    UINT16 result;

    switch (op_type) {
    case 0:
        result = alu_add16(s, a_val, b_val, 0);
        break;
    case 1:
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_add16(s, a_val, b_val, cin);
        break;
    case 2:
        result = alu_sub16(s, a_val, b_val, 1);
        break;
    case 3:
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_sub16(s, a_val, b_val, cin);
        break;
    case 4:
        result = alu_or16(s, a_val, b_val);
        break;
    case 5:
        result = alu_xor16(s, a_val, b_val);
        break;
    default:
        result = 0;
        break;
    }

    if (write_x) {
        F8_SET_X(s, result);
    } else if ((prefix & PREF_SWAP) && is_mem) {
        mem_write16(s, src_addr, result);
    } else {
        set_acc16(s, prefix, result);
    }
}

// ---------------------------------------------------------------------------
// 16-bit one-operand family (INCW/ADCW1/SBCW1)
// group: 0=INCW, 1=ADCW1, 2=SBCW1
// mode: 0=mm, 1=(n,sp), 2=(nn,z), 3=register
// ---------------------------------------------------------------------------

static void exec_incw_family(F8State *s, int prefix, int group, int mode) {
    UINT16 val;
    UINT16 addr = 0;
    int is_mem = 0;

    switch (mode) {
    case 0:
        addr = fetch16(s);
        val = mem_read16(s, addr);
        is_mem = 1;
        break;
    case 1:
        addr = (UINT16)(s->sp + fetch8(s));
        val = mem_read16(s, addr);
        is_mem = 1;
        break;
    case 2:
        addr = (UINT16)(fetch16(s) + F8_Z(s));
        val = mem_read16(s, addr);
        is_mem = 1;
        break;
    case 3:
        val = get_acc16(s, prefix);
        break;
    default:
        val = 0;
        break;
    }

    UINT8 cin;
    UINT16 result;

    switch (group) {
    case 0:
        result = alu_add16(s, val, 1, 0);
        break; // INCW
    case 1:
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_add16(s, val, 0, cin);
        break; // ADCW1
    case 2:
        cin = (s->f & FLAG_C) ? 1 : 0;
        result = alu_add16(s, val, 0xFFFF, cin);
        break; // SBCW1
    default:
        result = val;
        break;
    }

    if (is_mem)
        mem_write16(s, addr, result);
    else
        set_acc16(s, prefix, result);
}

// ---------------------------------------------------------------------------
// F8Step - Execute one instruction
// Returns 1 on halt (TRAP / invalid), 0 otherwise.
// ---------------------------------------------------------------------------

int F8Step(F8State *state, F8ExecStats *stats) {
    int prefix = 0;

    // --------------- Prefix loop ---------------
    UINT8 code = fetch8(state);
    while (code == PREF_SWAPOP_BYTE || code == PREF_ALT1_BYTE || code == PREF_ALT2_BYTE || code == PREF_ALT3_BYTE ||
           code == PREF_ALT4_BYTE || code == PREF_ALT5_BYTE) {
        switch (code) {
        case PREF_SWAPOP_BYTE:
            prefix |= PREF_SWAP;
            break;
        case PREF_ALT1_BYTE:
            prefix |= PREF_ALT1;
            break;
        case PREF_ALT2_BYTE:
            prefix |= PREF_ALT2;
            break;
        case PREF_ALT3_BYTE:
            prefix |= PREF_ALT3;
            break;
        case PREF_ALT4_BYTE:
            prefix |= PREF_ALT4;
            break;
        case PREF_ALT5_BYTE:
            prefix |= PREF_ALT5;
            break;
        }
        code = fetch8(state);
    }

    // Strip disallowed prefixes
    prefix &= allowed_prefs[code];

    // Select accumulators
    UINT8 *acc8 = get_acc8(state, prefix);

    // --------------- Instruction dispatch ---------------

    // 8-bit two-operand ALU: opcodes 0x01-0x3F (excluding 0x00=TRAP, 0x08=NOP)
    if (code >= 0x01 && code <= 0x3F && code != 0x08) {
        exec_alu8(state, acc8, code >> 3, code & 7, prefix);
        goto done;
    }

    // 8-bit shift/inc/dec/clr/tst: opcodes 0x40-0x5F
    if (code >= 0x40 && code <= 0x5F) {
        exec_shift8(state, acc8, (code - 0x40) >> 2, code & 3);
        goto done;
    }

    switch (code) {

    // ===================== TRAP / NOP =====================
    case 0x00: // TRAP
        state->halted = 1;
        goto done;

    case 0x08: // NOP
        break;

    // ===================== PUSH (8-bit) =====================
    case 0x60: {
        UINT16 a = fetch16(state);
        push1(state, state->memory[a]);
        break;
    }
    case 0x61: {
        UINT16 a = state->sp + fetch8(state);
        push1(state, state->memory[a]);
        break;
    }
    case 0x62:
        push1(state, *acc8);
        break;
    case 0x63: {
        UINT16 a = (UINT16)(F8_Y(state) + (INT8)fetch8(state));
        push1(state, state->memory[a]);
        break;
    }

    // ===================== JP / CALL =====================
    case 0x64: {
        UINT16 a = fetch16(state);
        state->pc = a;
        break;
    }
    case 0x65:
        state->pc = get_acc16(state, prefix);
        break;
    case 0x66: {
        UINT16 a = fetch16(state);
        push2(state, state->pc);
        state->pc = a;
        break;
    }
    case 0x67: {
        push2(state, state->pc);
        state->pc = get_acc16(state, prefix);
        break;
    }

    // ===================== XCHB =====================
    case 0x68:
    case 0x69:
    case 0x6a:
    case 0x6b:
    case 0x6c:
    case 0x6d:
    case 0x6e:
    case 0x6f: {
        int bit = code & 7;
        UINT8 mask = 1 << bit;
        UINT16 a = fetch16(state);
        UINT8 mval = state->memory[a];
        UINT8 mbit = mval & mask;
        mval &= ~mask;
        if (*acc8 & 1)
            mval |= mask;
        *acc8 = mbit ? 1 : 0;
        state->memory[a] = mval;
        state->f &= ~FLAG_Z;
        if (!mbit)
            state->f |= FLAG_Z;
        break;
    }

    // ===================== LDW %A, sp =====================
    case 0x70:
        if (prefix & PREF_SWAP)
            state->sp = get_acc16(state, prefix);
        else
            set_acc16(state, prefix, state->sp);
        break;

    // ===================== SUBW / SBCW (16-bit two-operand) =====================
    case 0x71:
        exec_alu16_2op(state, prefix, 2, 1);
        break;
    case 0x72:
        exec_alu16_2op(state, prefix, 2, 2);
        break;
    case 0x73:
        exec_alu16_2op(state, prefix, 2, 3);
        break;

    // ===================== LDW ((n,sp)), %A =====================
    case 0x74: {
        UINT8 n = fetch8(state);
        UINT16 pa = (UINT16)(state->sp + n);
        UINT16 a = mem_read16(state, pa);
        mem_write16(state, a, get_acc16(state, prefix));
        break;
    }

    case 0x75:
        exec_alu16_2op(state, prefix, 3, 1);
        break;
    case 0x76:
        exec_alu16_2op(state, prefix, 3, 2);
        break;
    case 0x77:
        exec_alu16_2op(state, prefix, 3, 3);
        break;

    // ===================== ADDW / ADCW (16-bit two-operand) =====================
    case 0x78:
        exec_alu16_2op(state, prefix, 0, 0);
        break;
    case 0x79:
        exec_alu16_2op(state, prefix, 0, 1);
        break;
    case 0x7a:
        exec_alu16_2op(state, prefix, 0, 2);
        break;
    case 0x7b:
        exec_alu16_2op(state, prefix, 0, 3);
        break;
    case 0x7c:
        exec_alu16_2op(state, prefix, 1, 0);
        break;
    case 0x7d:
        exec_alu16_2op(state, prefix, 1, 1);
        break;
    case 0x7e:
        exec_alu16_2op(state, prefix, 1, 2);
        break;
    case 0x7f:
        exec_alu16_2op(state, prefix, 1, 3);
        break;

    // ===================== LD (8-bit loads) =====================
    case 0x80:
        *acc8 = fetch8(state);
        break;   // ld a, #i8 (no flags)
    case 0x81: { // ld a, mm (sets Z,N)
        UINT16 a = fetch16(state);
        UINT8 v = state->memory[a];
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        *acc8 = v;
        break;
    }
    case 0x82: { // ld a, (n,sp) (sets Z,N)
        UINT16 a = state->sp + fetch8(state);
        UINT8 v = state->memory[a];
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        *acc8 = v;
        break;
    }
    case 0x83: { // ld a, (nn,z) (sets Z,N)
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        UINT8 v = state->memory[a];
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        *acc8 = v;
        break;
    }
    case 0x84: { // ld a, (y) (sets Z,N)
        UINT8 v = state->memory[F8_Y(state)];
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        *acc8 = v;
        break;
    }
    case 0x85: { // ld a, (n,y) (sets Z,N)
        UINT16 a = (UINT16)(F8_Y(state) + (INT8)fetch8(state));
        UINT8 v = state->memory[a];
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        *acc8 = v;
        break;
    }
    // ld a, reg (no flags, supports swap)
    case 0x86:
        if (prefix & PREF_SWAP)
            state->xh = *acc8;
        else
            *acc8 = state->xh;
        break;
    case 0x87:
        if (prefix & PREF_SWAP)
            state->yl = *acc8;
        else
            *acc8 = state->yl;
        break;
    case 0x88:
        if (prefix & PREF_SWAP)
            state->yh = *acc8;
        else
            *acc8 = state->yh;
        break;
    case 0x89:
        if (prefix & PREF_SWAP)
            state->zl = *acc8;
        else
            *acc8 = state->zl;
        break;
    case 0x8a:
        if (prefix & PREF_SWAP)
            state->zh = *acc8;
        else
            *acc8 = state->zh;
        break;
    // ld mem, a (no flags)
    case 0x8b: {
        UINT16 a = fetch16(state);
        state->memory[a] = *acc8;
        break;
    }
    case 0x8c: {
        UINT16 a = state->sp + fetch8(state);
        state->memory[a] = *acc8;
        break;
    }
    case 0x8d: {
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        state->memory[a] = *acc8;
        break;
    }
    case 0x8e:
        state->memory[F8_Y(state)] = *acc8;
        break;
    case 0x8f: {
        UINT16 a = (UINT16)(F8_Y(state) + (INT8)fetch8(state));
        state->memory[a] = *acc8;
        break;
    }

    // ===================== PUSH #i8 =====================
    case 0x90:
        push1(state, fetch8(state));
        break;

    // ===================== XCH =====================
    case 0x91: { // xch a, (n,sp)
        UINT16 a = state->sp + fetch8(state);
        UINT8 t = *acc8;
        *acc8 = state->memory[a];
        state->memory[a] = t;
        break;
    }
    case 0x92: { // xch a, (y)
        UINT16 a = F8_Y(state);
        UINT8 t = *acc8;
        *acc8 = state->memory[a];
        state->memory[a] = t;
        break;
    }
    case 0x93: { // xch %L, %H (swap halves of acc16)
        UINT16 v = get_acc16(state, prefix);
        UINT8 h = (UINT8)(v >> 8), l = (UINT8)v;
        set_acc16(state, prefix, ((UINT16)l << 8) | h);
        break;
    }

    // 0x94 = PREF_ALT4_BYTE (consumed in prefix loop)

    // ===================== ROT / SRA / DAA / BOOL =====================
    case 0x95: { // rot a, #n (rotate left by n bits, no carry)
        UINT8 n = fetch8(state);
        UINT8 v = *acc8;
        while (n--) {
            UINT8 hi = v & 0x80;
            v <<= 1;
            if (hi)
                v |= 1;
        }
        *acc8 = v;
        break;
    }
    case 0x96: { // sra a (arithmetic shift right, sign preserved)
        INT8 v = (INT8)*acc8;
        state->f &= ~FLAG_CZN;
        if (v & 1)
            state->f |= FLAG_C;
        v >>= 1;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x80)
            state->f |= FLAG_N;
        *acc8 = (UINT8)v;
        break;
    }
    case 0x97: { // daa a (decimal adjust)
        UINT8 v = *acc8;
        UINT8 corr = 0;
        if (((v & 0xF) > 9) || (state->f & FLAG_H))
            corr = 6;
        UINT8 hi = v >> 4;
        UINT8 c = (corr == 6) ? 9 : 10;
        if ((hi >= c) || (state->f & FLAG_C))
            corr |= 0x60;
        if (corr)
            *acc8 = v + corr;
        break;
    }
    case 0x98: { // bool a
        UINT8 v = *acc8;
        if (!v)
            state->f |= FLAG_Z;
        else
            state->f &= ~FLAG_Z;
        *acc8 = v ? 1 : 0;
        break;
    }

    // ===================== POP =====================
    case 0x99:
        *acc8 = pop1(state);
        break;

    // ===================== THRD =====================
    case 0x9a:
        *acc8 = 0;
        break; // single-threaded: always returns 0

    // ===================== CAX =====================
    case 0x9b: { // cax (y), xh, yl
        UINT8 my = state->memory[F8_Y(state)];
        if (my == state->xh) {
            state->memory[F8_Z(state)] = state->xl;
        } else {
            state->xh = my;
        }
        break;
    }

    // 0x9C-0x9F = prefix bytes (consumed in prefix loop)

    // ===================== CLRW =====================
    case 0xa0: {
        UINT16 a = fetch16(state);
        mem_write16(state, a, 0);
        break;
    }
    case 0xa1: {
        UINT16 a = state->sp + fetch8(state);
        mem_write16(state, a, 0);
        break;
    }
    case 0xa2: {
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        mem_write16(state, a, 0);
        break;
    }
    case 0xa3:
        set_acc16(state, prefix, 0);
        break;

    // ===================== INCW (one-operand) =====================
    case 0xa4:
        exec_incw_family(state, prefix, 0, 0);
        break;
    case 0xa5:
        exec_incw_family(state, prefix, 0, 1);
        break;
    case 0xa6:
        exec_incw_family(state, prefix, 0, 2);
        break;
    case 0xa7:
        exec_incw_family(state, prefix, 0, 3);
        break;

    // ===================== ADCW (one-operand: add carry) =====================
    case 0xa8:
        exec_incw_family(state, prefix, 1, 0);
        break;
    case 0xa9:
        exec_incw_family(state, prefix, 1, 1);
        break;
    case 0xaa:
        exec_incw_family(state, prefix, 1, 2);
        break;
    case 0xab:
        exec_incw_family(state, prefix, 1, 3);
        break;

    // ===================== SBCW (one-operand: sub carry) =====================
    case 0xac:
        exec_incw_family(state, prefix, 2, 0);
        break;
    case 0xad:
        exec_incw_family(state, prefix, 2, 1);
        break;
    case 0xae:
        exec_incw_family(state, prefix, 2, 2);
        break;
    case 0xaf:
        exec_incw_family(state, prefix, 2, 3);
        break;

    // ===================== PUSHW (16-bit) =====================
    case 0xb0: {
        UINT16 a = fetch16(state);
        push2(state, mem_read16(state, a));
        break;
    }
    case 0xb1: {
        UINT16 a = state->sp + fetch8(state);
        push2(state, mem_read16(state, a));
        break;
    }
    case 0xb2: {
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        push2(state, mem_read16(state, a));
        break;
    }
    case 0xb3:
        push2(state, get_acc16(state, prefix));
        break;

    // ===================== TSTW (16-bit) =====================
    case 0xb4:
    case 0xb5:
    case 0xb6:
    case 0xb7: {
        UINT16 val;
        switch (code & 3) {
        case 0: {
            UINT16 a = fetch16(state);
            val = mem_read16(state, a);
            break;
        }
        case 1: {
            UINT16 a = state->sp + fetch8(state);
            val = mem_read16(state, a);
            break;
        }
        case 2: {
            UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
            val = mem_read16(state, a);
            break;
        }
        case 3:
            val = get_acc16(state, prefix);
            break;
        default:
            val = 0;
            break;
        }
        state->f &= ~(FLAG_O | FLAG_Z | FLAG_N);
        state->f |= FLAG_C;
        if (!val)
            state->f |= FLAG_Z;
        if (val & 0x8000)
            state->f |= FLAG_N;
        state->f |= (ptab[val & 0xFF] ^ ptab[val >> 8]);
        break;
    }

    // ===================== MSK =====================
    case 0xb8: { // msk (A), a, #i8
        UINT16 a16 = get_acc16(state, prefix);
        UINT8 v = state->memory[a16];
        UINT8 imm = fetch8(state);
        state->f &= ~FLAG_Z;
        if (v & imm)
            state->f |= FLAG_Z; // note: uCsim sets Z if (v & i) != 0
        UINT8 r = (*acc8 & imm) | (v & ~imm);
        state->memory[a16] = r;
        break;
    }

    // ===================== MUL =====================
    case 0xb9: { // mul A (low * high)
        UINT16 av = get_acc16(state, prefix);
        UINT8 lo = (UINT8)av, hi = (UINT8)(av >> 8);
        UINT16 r = (UINT16)lo * hi;
        state->f &= ~FLAG_CZN;
        if (!r)
            state->f |= FLAG_Z;
        if (r & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, r);
        break;
    }

    // ===================== RET / RETI =====================
    case 0xba:
        state->pc = pop2(state);
        break;
    case 0xbb:
        state->pc = pop2(state);
        state->int_active = 0;
        break;

    // ===================== MAD =====================
    case 0xbc:
    case 0xbd:
    case 0xbe:
    case 0xbf: {
        // mad x, src, yl: x = src * yl + xh + carry
        UINT8 src;
        switch (code & 3) {
        case 0: {
            UINT16 a = fetch16(state);
            src = state->memory[a];
            break;
        }
        case 1: {
            UINT16 a = state->sp + fetch8(state);
            src = state->memory[a];
            break;
        }
        case 2: {
            UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
            src = state->memory[a];
            break;
        }
        case 3:
            src = state->memory[F8_Z(state)];
            break;
        default:
            src = 0;
            break;
        }
        UINT32 r = (UINT32)src * state->yl + state->xh;
        if (state->f & FLAG_C)
            r++;
        state->f &= ~FLAG_C;
        if (r > 0xFFFF)
            state->f |= FLAG_C;
        F8_SET_X(state, (UINT16)r);
        break;
    }

    // ===================== LDW (16-bit loads) =====================
    case 0xc0: { // ldw A, #i16 (sets Z,N)
        UINT16 v = fetch16(state);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc1: { // ldw A, mm (sets Z,N)
        UINT16 a = fetch16(state);
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc2: { // ldw A, (n,sp) (sets Z,N)
        UINT16 a = state->sp + fetch8(state);
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc3: { // ldw A, (nn,z) (sets Z,N)
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc4: { // ldw A, (n,y) (sets Z,N)
        UINT16 a = (UINT16)(F8_Y(state) + (INT8)fetch8(state));
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc5: { // ldw A, (A) (sets Z,N)
        UINT16 a = get_acc16(state, prefix);
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc6: // ldw A, x (no flags)
        set_acc16(state, prefix, F8_X(state));
        break;
    case 0xc7: { // ldw A, #d (sign-extended, sets Z,N)
        INT8 d = (INT8)fetch8(state);
        UINT16 v = (UINT16)(INT16)d;
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_acc16(state, prefix, v);
        break;
    }
    case 0xc8: {
        UINT16 a = fetch16(state);
        mem_write16(state, a, get_acc16(state, prefix));
        break;
    }
    case 0xc9: {
        UINT16 a = state->sp + fetch8(state);
        mem_write16(state, a, get_acc16(state, prefix));
        break;
    }
    case 0xca: {
        UINT16 a = (UINT16)(fetch16(state) + F8_Z(state));
        mem_write16(state, a, get_acc16(state, prefix));
        break;
    }
    case 0xcb:
        F8_SET_X(state, get_acc16(state, prefix));
        break; // ldw x, A
    case 0xcc:
        F8_SET_Z(state, get_acc16(state, prefix));
        break;   // ldw z, A
    case 0xcd: { // ldw (A), R
        UINT16 a = get_acc16(state, prefix);
        UINT16 r = get_rop16(state, prefix);
        mem_write16(state, a, r);
        break;
    }
    case 0xce: { // ldw (n,A), R
        UINT8 n = fetch8(state);
        UINT16 a = (UINT16)(get_acc16(state, prefix) + n);
        mem_write16(state, a, get_rop16(state, prefix));
        break;
    }
    case 0xcf: { // ldwi (n,y), (z) - load word indirect
        INT8 n = (INT8)fetch8(state);
        UINT16 dst = (UINT16)(F8_Y(state) + n);
        UINT16 v = mem_read16(state, F8_Z(state));
        UINT16 z = F8_Z(state);
        F8_SET_Z(state, (UINT16)(z + 2));
        mem_write16(state, dst, v);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        break;
    }

    // ===================== Branches =====================
    case 0xd0: { // jr (unconditional)
        INT8 d = (INT8)fetch8(state);
        state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd1: { // dnjnz yh
        INT8 d = (INT8)fetch8(state);
        UINT16 target = (UINT16)(state->pc - 2 + d);
        state->yh--;
        state->f &= ~FLAG_ZN;
        if (!state->yh)
            state->f |= FLAG_Z;
        if (state->yh & 0x80)
            state->f |= FLAG_N;
        if (state->yh)
            state->pc = target;
        break;
    }
    case 0xd2: { // jrz
        INT8 d = (INT8)fetch8(state);
        if (state->f & FLAG_Z)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd3: { // jrnz
        INT8 d = (INT8)fetch8(state);
        if (!(state->f & FLAG_Z))
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd4: { // jrc
        INT8 d = (INT8)fetch8(state);
        if (state->f & FLAG_C)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd5: { // jrnc
        INT8 d = (INT8)fetch8(state);
        if (!(state->f & FLAG_C))
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd6: { // jrn
        INT8 d = (INT8)fetch8(state);
        if (state->f & FLAG_N)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xd7: { // jrnn
        INT8 d = (INT8)fetch8(state);
        if (!(state->f & FLAG_N))
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }

        // 0xd8 = PREF_ALT5_BYTE (consumed in prefix loop)

    case 0xd9: { // jrno (swap: jro)
        INT8 d = (INT8)fetch8(state);
        int cond = (prefix & PREF_SWAP) ? !!(state->f & FLAG_O) : !(state->f & FLAG_O);
        if (cond)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xda: { // jrsge (N == O)
        INT8 d = (INT8)fetch8(state);
        int n = !!(state->f & FLAG_N), o = !!(state->f & FLAG_O);
        if (n == o)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }
    case 0xdb: { // jrslt (N != O)
        INT8 d = (INT8)fetch8(state);
        int n = !!(state->f & FLAG_N), o = !!(state->f & FLAG_O);
        if (n != o)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }

    // ===================== LDW A, z =====================
    case 0xdc:
        set_acc16(state, prefix, F8_Z(state));
        break;

    case 0xdd: { // jrsle (swap: jrsgt)
        INT8 d = (INT8)fetch8(state);
        int n = !!(state->f & FLAG_N), o = !!(state->f & FLAG_O);
        int z = !!(state->f & FLAG_Z);
        int slt = (n != o);
        int sle = (z || slt);
        int cond = (prefix & PREF_SWAP) ? !sle : sle; // swap: SGT = !SLE
        if (cond)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }

    // ===================== LDW R, (A) =====================
    case 0xde: {
        UINT16 a = get_acc16(state, prefix);
        UINT16 v = mem_read16(state, a);
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x8000) ? FLAG_N : 0);
        set_rop16(state, prefix, v);
        break;
    }

    case 0xdf: { // jrle (swap: jrgt)
        INT8 d = (INT8)fetch8(state);
        int c = !!(state->f & FLAG_C), z = !!(state->f & FLAG_Z);
        int le = (!c || z);
        int cond = (prefix & PREF_SWAP) ? !le : le; // swap: GT = !LE
        if (cond)
            state->pc = (UINT16)(state->pc - 2 + d);
        break;
    }

    // ===================== 16-bit shift/rotate =====================
    case 0xe0: { // srlw A
        UINT16 v = get_acc16(state, prefix);
        state->f &= ~(FLAG_C | FLAG_Z);
        if (v & 1)
            state->f |= FLAG_C;
        v >>= 1;
        if (!v)
            state->f |= FLAG_Z;
        set_acc16(state, prefix, v);
        break;
    }
    case 0xe1: { // sllw A
        UINT16 v = get_acc16(state, prefix);
        state->f &= ~FLAG_CZN;
        if (v & 0x8000)
            state->f |= FLAG_C;
        v <<= 1;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, v);
        break;
    }
    case 0xe2: { // rrcw A
        UINT16 v = get_acc16(state, prefix);
        UINT16 oldc = (state->f & FLAG_C) ? 0x8000 : 0;
        state->f &= ~FLAG_CZN;
        if (v & 1)
            state->f |= FLAG_C;
        v = (v >> 1) | oldc;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, v);
        break;
    }
    case 0xe3: { // rlcw A
        UINT16 v = get_acc16(state, prefix);
        UINT16 oldc = (state->f & FLAG_C) ? 1 : 0;
        state->f &= ~FLAG_CZN;
        if (v & 0x8000)
            state->f |= FLAG_C;
        v = (v << 1) | oldc;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, v);
        break;
    }
    case 0xe4: { // sraw A (arithmetic shift right, preserves sign)
        INT16 v = (INT16)get_acc16(state, prefix);
        state->f &= ~FLAG_CZN;
        if (v & 1)
            state->f |= FLAG_C;
        v >>= 1;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, (UINT16)v);
        break;
    }
    case 0xe5: { // sllw A, xl (shift left by xl bits)
        UINT32 v = get_acc16(state, prefix);
        state->f &= ~FLAG_ZN;
        v <<= *acc8;
        v &= 0xFFFF;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        set_acc16(state, prefix, (UINT16)v);
        break;
    }
    case 0xe6: { // rrcw (n,sp)
        UINT16 a = (UINT16)(state->sp + fetch8(state));
        UINT16 v = mem_read16(state, a);
        UINT16 oldc = (state->f & FLAG_C) ? 0x8000 : 0;
        state->f &= ~FLAG_CZN;
        if (v & 1)
            state->f |= FLAG_C;
        v = (v >> 1) | oldc;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        mem_write16(state, a, v);
        break;
    }
    case 0xe7: { // rlcw (n,sp)
        UINT16 a = (UINT16)(state->sp + fetch8(state));
        UINT16 v = mem_read16(state, a);
        UINT16 oldc = (state->f & FLAG_C) ? 1 : 0;
        state->f &= ~FLAG_CZN;
        if (v & 0x8000)
            state->f |= FLAG_C;
        v = (v << 1) | oldc;
        if (!v)
            state->f |= FLAG_Z;
        if (v & 0x8000)
            state->f |= FLAG_N;
        mem_write16(state, a, v);
        break;
    }

    // ===================== PUSHW #i16 =====================
    case 0xe8: {
        UINT8 lo = fetch8(state);
        UINT8 hi = fetch8(state);
        push2(state, ((UINT16)hi << 8) | lo);
        break;
    }

    // ===================== POPW =====================
    case 0xe9:
        set_acc16(state, prefix, pop2(state));
        break;

    // ===================== ADDW sp, #d / ADDW A, #d =====================
    case 0xea: { // addw sp, #d (no flags)
        INT8 d = (INT8)fetch8(state);
        state->sp = (UINT16)(state->sp + d);
        break;
    }
    case 0xeb: { // addw A, #d (sets flags via alu_add16)
        UINT8 raw = fetch8(state);
        UINT16 v = raw;
        if (v & 0x80)
            v |= 0xFF00; // sign extend
        UINT16 r = alu_add16(state, get_acc16(state, prefix), v, 0);
        set_acc16(state, prefix, r);
        break;
    }

    // ===================== XCH f, (n,sp) =====================
    case 0xec: {
        UINT16 a = (UINT16)(state->sp + fetch8(state));
        UINT8 t = state->f;
        state->f = state->memory[a];
        state->memory[a] = t;
        break;
    }

    // ===================== LDI (n,y), (z) =====================
    case 0xed: { // ldi (n,y), (z) - load byte indirect, Z++
        INT8 n = (INT8)fetch8(state);
        UINT16 dst = (UINT16)(F8_Y(state) + n);
        UINT8 v = state->memory[F8_Z(state)];
        UINT16 z = F8_Z(state);
        F8_SET_Z(state, (UINT16)(z + 1));
        state->memory[dst] = v;
        state->f = (state->f & ~FLAG_ZN) | (!v ? FLAG_Z : 0) | ((v & 0x80) ? FLAG_N : 0);
        break;
    }

    // ===================== SEX / ZEX =====================
    case 0xee: { // sex A, a (sign-extend acc8 into acc16)
        UINT16 v = *acc8;
        state->f &= ~FLAG_ZN;
        if (v & 0x80) {
            v |= 0xFF00;
            state->f |= FLAG_N;
        }
        if (!v)
            state->f |= FLAG_Z;
        set_acc16(state, prefix, v);
        break;
    }
    case 0xef: { // zex A, a (zero-extend acc8 into acc16)
        UINT16 v = *acc8;
        state->f &= ~FLAG_Z;
        if (!v)
            state->f |= FLAG_Z;
        set_acc16(state, prefix, v);
        break;
    }

    // ===================== ORW (16-bit two-operand) =====================
    case 0xf0:
        exec_alu16_2op(state, prefix, 4, 0);
        break;
    case 0xf1:
        exec_alu16_2op(state, prefix, 4, 1);
        break;
    case 0xf2:
        exec_alu16_2op(state, prefix, 4, 2);
        break;
    case 0xf3:
        exec_alu16_2op(state, prefix, 4, 3);
        break;

    // ===================== XCHW =====================
    case 0xf4: { // xchw R, (A)
        UINT16 a = get_acc16(state, prefix);
        UINT16 t = mem_read16(state, a);
        UINT16 rv = get_rop16(state, prefix);
        mem_write16(state, a, rv);
        set_rop16(state, prefix, t);
        break;
    }
    case 0xf5: { // xchw A, (n,sp)
        UINT16 a = (UINT16)(state->sp + fetch8(state));
        UINT16 t = mem_read16(state, a);
        UINT16 av = get_acc16(state, prefix);
        mem_write16(state, a, av);
        set_acc16(state, prefix, t);
        break;
    }

    // ===================== INCNW / DECW (n,sp) =====================
    case 0xf6: { // incnw A (no flags)
        UINT16 v = get_acc16(state, prefix);
        set_acc16(state, prefix, (UINT16)(v + 1));
        break;
    }
    case 0xf7: { // decw (n,sp)
        UINT16 a = (UINT16)(state->sp + fetch8(state));
        UINT16 v = mem_read16(state, a);
        UINT16 r = alu_sub16(state, v, 1, 1); // v - 1
        mem_write16(state, a, r);
        break;
    }

    // ===================== CPW =====================
    case 0xf8: { // cpw A, #i16
        UINT16 a = get_acc16(state, prefix);
        UINT16 b = fetch16(state);
        (void)alu_sub16(state, a, b, 1); // compare: don't store
        break;
    }

    // ===================== CAXW =====================
    case 0xf9: { // caxw (y), z, x
        UINT16 my = mem_read16(state, F8_Y(state));
        if (my == F8_Z(state)) {
            mem_write16(state, F8_Y(state), F8_X(state));
        } else {
            F8_SET_X(state, my);
        }
        break;
    }

    // ===================== NEG / BOOLW =====================
    case 0xfa: { // neg A (negate: ~A + 1)
        UINT16 a = get_acc16(state, prefix);
        UINT16 r = alu_add16(state, (UINT16)(~a), 1, 0);
        set_acc16(state, prefix, r);
        break;
    }
    case 0xfb: { // boolw A
        UINT16 v = get_acc16(state, prefix);
        UINT16 r = v ? 1 : 0;
        state->f &= ~FLAG_Z;
        if (!r)
            state->f |= FLAG_Z;
        set_acc16(state, prefix, r);
        break;
    }

    // ===================== XORW (16-bit two-operand) =====================
    case 0xfc:
        exec_alu16_2op(state, prefix, 5, 0);
        break;
    case 0xfd:
        exec_alu16_2op(state, prefix, 5, 1);
        break;
    case 0xfe:
        exec_alu16_2op(state, prefix, 5, 2);
        break;
    case 0xff:
        exec_alu16_2op(state, prefix, 5, 3);
        break;

    default:
        // Invalid/unhandled opcode - halt
        state->halted = 1;
        break;
    }

done:
    // Update execution stats
    if (stats) {
        stats->total_clocks++;
        if (!stats->min_sp_set || state->sp < stats->min_sp) {
            stats->min_sp = state->sp;
            stats->min_sp_set = true;
        }
    }

    return state->halted ? 1 : 0;
}

void F8DispatchIRQ(F8State *state) {
    push2(state, state->pc);
    state->pc = F8_IRQ_VECTOR;
    state->int_active = 1;
    state->halted = 0;
}
