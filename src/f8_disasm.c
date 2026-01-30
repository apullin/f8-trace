// ---------------------------------------------------------------------------
// F8 Trace - Disassembler
// ---------------------------------------------------------------------------

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "f8_cpu.h"

// ---------------------------------------------------------------------------
// disasm_printf helper - advances a buffer pointer as we snprintf into it
// ---------------------------------------------------------------------------
static char *disasm_out = NULL;
static size_t disasm_len = 0;

static void disasm_printf(const char *fmt, ...) {
    if (!disasm_out || disasm_len == 0) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int written = vsnprintf(disasm_out, disasm_len, fmt, ap);
    va_end(ap);
    if (written < 0) {
        return;
    }
    size_t w = (size_t)written;
    if (w >= disasm_len) {
        disasm_out += disasm_len - 1;
        disasm_len = 1;
    } else {
        disasm_out += w;
        disasm_len -= w;
    }
}

#define printf(...) disasm_printf(__VA_ARGS__)

// ---------------------------------------------------------------------------
// Prefix-dependent register name helpers
// ---------------------------------------------------------------------------

// %a : 8-bit accumulator name
static const char *acc8_name(int prefix) {
    if (prefix & PREF_ALT1)
        return "xh";
    if (prefix & PREF_ALT2)
        return "yl";
    if (prefix & PREF_ALT3)
        return "zl";
    if (prefix & PREF_ALT4)
        return "yh";
    if (prefix & PREF_ALT5)
        return "zh";
    return "xl";
}

// %A : 16-bit accumulator name
static const char *acc16_name(int prefix) {
    if (prefix & (PREF_ALT2 | PREF_ALT4))
        return "z";
    if (prefix & PREF_ALT3)
        return "x";
    return "y";
}

// %R : 16-bit register that acc8 is part of
static const char *rop16_name(int prefix) {
    if (prefix & PREF_ALT2)
        return "y";
    if (prefix & (PREF_ALT3 | PREF_ALT5))
        return "z";
    return "x";
}

// %L : lower half of 16-bit accumulator
static const char *acc16l_name(int prefix) {
    if (prefix & (PREF_ALT2 | PREF_ALT4))
        return "zl";
    if (prefix & PREF_ALT3)
        return "xl";
    return "yl";
}

// %H : upper half of 16-bit accumulator
static const char *acc16h_name(int prefix) {
    if (prefix & (PREF_ALT2 | PREF_ALT4))
        return "zh";
    if (prefix & PREF_ALT3)
        return "xh";
    return "yh";
}

// ---------------------------------------------------------------------------
// F8Disassemble
// ---------------------------------------------------------------------------

int F8Disassemble(const UINT8 *codebuffer, int pc, char *out, size_t out_len) {
    const UINT8 *base = &codebuffer[pc];
    int pos = 0; // current read offset from base
    int prefix = 0;
    int prefix_bytes = 0;

    if (out && out_len > 0) {
        out[0] = '\0';
    }
    disasm_out = out;
    disasm_len = out_len;

    // Check for prefix byte
    UINT8 first = base[pos];
    switch (first) {
    case PREF_SWAPOP_BYTE:
        prefix = PREF_SWAP;
        prefix_bytes = 1;
        pos++;
        break;
    case PREF_ALT1_BYTE:
        prefix = PREF_ALT1;
        prefix_bytes = 1;
        pos++;
        break;
    case PREF_ALT2_BYTE:
        prefix = PREF_ALT2;
        prefix_bytes = 1;
        pos++;
        break;
    case PREF_ALT3_BYTE:
        prefix = PREF_ALT3;
        prefix_bytes = 1;
        pos++;
        break;
    case PREF_ALT4_BYTE:
        prefix = PREF_ALT4;
        prefix_bytes = 1;
        pos++;
        break;
    case PREF_ALT5_BYTE:
        prefix = PREF_ALT5;
        prefix_bytes = 1;
        pos++;
        break;
    default:
        break;
    }

    UINT8 op = base[pos];           // opcode byte
    const UINT8 *code = &base[pos]; // points to opcode, code[1] = first operand byte, etc.
    int opbytes = 1;                // default: just the opcode byte

    // Convenience names
    const char *a = acc8_name(prefix);
    const char *A = acc16_name(prefix);
    const char *R = rop16_name(prefix);
    const char *L = acc16l_name(prefix);
    const char *H = acc16h_name(prefix);

    // Helper macros for common operand patterns
    // i8: immediate byte = code[1]
    // i16: immediate 16-bit little-endian = code[1] | (code[2]<<8)
    // a16: 16-bit address little-endian = code[1] | (code[2]<<8)
    // nsp: (n, sp) unsigned byte offset = code[1]
    // nnz: (nn, z) 16-bit offset = code[1] | (code[2]<<8)
    // ny: (n, y) signed byte offset = code[1] (displayed as signed decimal)
    // rel: relative branch target = pc + prefix_bytes + 2 + (signed)code[1]

    switch (op) {

    // =====================================================================
    // TRAP / NOP
    // =====================================================================
    case 0x00:
        printf("trap");
        opbytes = 1;
        break;
    case 0x08:
        printf("nop");
        opbytes = 1;
        break;

    // =====================================================================
    // SUB %a, ...
    // =====================================================================
    case 0x01:
        printf("sub %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x02:
        printf("sub %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x03:
        printf("sub %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x04:
        printf("sub %s,zl", a);
        opbytes = 1;
        break;
    case 0x05:
        printf("sub %s,xh", a);
        opbytes = 1;
        break;
    case 0x06:
        printf("sub %s,yl", a);
        opbytes = 1;
        break;
    case 0x07:
        printf("sub %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // SBC %a, ...
    // =====================================================================
    case 0x09:
        printf("sbc %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x0a:
        printf("sbc %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x0b:
        printf("sbc %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x0c:
        printf("sbc %s,zl", a);
        opbytes = 1;
        break;
    case 0x0d:
        printf("sbc %s,xh", a);
        opbytes = 1;
        break;
    case 0x0e:
        printf("sbc %s,yl", a);
        opbytes = 1;
        break;
    case 0x0f:
        printf("sbc %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // ADD %a, ...
    // =====================================================================
    case 0x10:
        printf("add %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x11:
        printf("add %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x12:
        printf("add %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x13:
        printf("add %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x14:
        printf("add %s,zl", a);
        opbytes = 1;
        break;
    case 0x15:
        printf("add %s,xh", a);
        opbytes = 1;
        break;
    case 0x16:
        printf("add %s,yl", a);
        opbytes = 1;
        break;
    case 0x17:
        printf("add %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // ADC %a, ...
    // =====================================================================
    case 0x18:
        printf("adc %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x19:
        printf("adc %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x1a:
        printf("adc %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x1b:
        printf("adc %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x1c:
        printf("adc %s,zl", a);
        opbytes = 1;
        break;
    case 0x1d:
        printf("adc %s,xh", a);
        opbytes = 1;
        break;
    case 0x1e:
        printf("adc %s,yl", a);
        opbytes = 1;
        break;
    case 0x1f:
        printf("adc %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // CP %a, ...
    // =====================================================================
    case 0x20:
        printf("cp %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x21:
        printf("cp %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x22:
        printf("cp %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x23:
        printf("cp %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x24:
        printf("cp %s,zl", a);
        opbytes = 1;
        break;
    case 0x25:
        printf("cp %s,xh", a);
        opbytes = 1;
        break;
    case 0x26:
        printf("cp %s,yl", a);
        opbytes = 1;
        break;
    case 0x27:
        printf("cp %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // OR %a, ...
    // =====================================================================
    case 0x28:
        printf("or %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x29:
        printf("or %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x2a:
        printf("or %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x2b:
        printf("or %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x2c:
        printf("or %s,zl", a);
        opbytes = 1;
        break;
    case 0x2d:
        printf("or %s,xh", a);
        opbytes = 1;
        break;
    case 0x2e:
        printf("or %s,yl", a);
        opbytes = 1;
        break;
    case 0x2f:
        printf("or %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // AND %a, ...
    // =====================================================================
    case 0x30:
        printf("and %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x31:
        printf("and %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x32:
        printf("and %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x33:
        printf("and %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x34:
        printf("and %s,zl", a);
        opbytes = 1;
        break;
    case 0x35:
        printf("and %s,xh", a);
        opbytes = 1;
        break;
    case 0x36:
        printf("and %s,yl", a);
        opbytes = 1;
        break;
    case 0x37:
        printf("and %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // XOR %a, ...
    // =====================================================================
    case 0x38:
        printf("xor %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x39:
        printf("xor %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x3a:
        printf("xor %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x3b:
        printf("xor %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x3c:
        printf("xor %s,zl", a);
        opbytes = 1;
        break;
    case 0x3d:
        printf("xor %s,xh", a);
        opbytes = 1;
        break;
    case 0x3e:
        printf("xor %s,yl", a);
        opbytes = 1;
        break;
    case 0x3f:
        printf("xor %s,yh", a);
        opbytes = 1;
        break;

    // =====================================================================
    // SRL
    // =====================================================================
    case 0x40:
        printf("srl 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x41:
        printf("srl (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x42:
        printf("srl %s", a);
        opbytes = 1;
        break;
    case 0x43:
        printf("srl (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // SLL
    // =====================================================================
    case 0x44:
        printf("sll 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x45:
        printf("sll (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x46:
        printf("sll %s", a);
        opbytes = 1;
        break;
    case 0x47:
        printf("sll (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // RRC
    // =====================================================================
    case 0x48:
        printf("rrc 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x49:
        printf("rrc (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x4a:
        printf("rrc %s", a);
        opbytes = 1;
        break;
    case 0x4b:
        printf("rrc (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // RLC
    // =====================================================================
    case 0x4c:
        printf("rlc 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x4d:
        printf("rlc (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x4e:
        printf("rlc %s", a);
        opbytes = 1;
        break;
    case 0x4f:
        printf("rlc (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // INC (8-bit)
    // =====================================================================
    case 0x50:
        printf("inc 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x51:
        printf("inc (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x52:
        printf("inc %s", a);
        opbytes = 1;
        break;
    case 0x53:
        printf("inc (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // DEC (8-bit)
    // =====================================================================
    case 0x54:
        printf("dec 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x55:
        printf("dec (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x56:
        printf("dec %s", a);
        opbytes = 1;
        break;
    case 0x57:
        printf("dec (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // CLR (8-bit)
    // =====================================================================
    case 0x58:
        printf("clr 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x59:
        printf("clr (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x5a:
        printf("clr %s", a);
        opbytes = 1;
        break;
    case 0x5b:
        printf("clr (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // TST (8-bit)
    // =====================================================================
    case 0x5c:
        printf("tst 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x5d:
        printf("tst (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x5e:
        printf("tst %s", a);
        opbytes = 1;
        break;
    case 0x5f:
        printf("tst (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // PUSH (8-bit)
    // =====================================================================
    case 0x60:
        printf("push 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x61:
        printf("push (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0x62:
        printf("push %s", a);
        opbytes = 1;
        break;
    case 0x63:
        printf("push (%d,y)", (INT8)code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // JP / CALL
    // =====================================================================
    case 0x64:
        printf("jp #0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x65:
        printf("jp %s", A);
        opbytes = 1;
        break;
    case 0x66:
        printf("call #0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x67:
        printf("call %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // XCHB %a, addr, #bit
    // =====================================================================
    case 0x68:
        printf("xchb %s,0x%04x,#0", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x69:
        printf("xchb %s,0x%04x,#1", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6a:
        printf("xchb %s,0x%04x,#2", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6b:
        printf("xchb %s,0x%04x,#3", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6c:
        printf("xchb %s,0x%04x,#4", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6d:
        printf("xchb %s,0x%04x,#5", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6e:
        printf("xchb %s,0x%04x,#6", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x6f:
        printf("xchb %s,0x%04x,#7", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;

    // =====================================================================
    // LDW %A, sp
    // =====================================================================
    case 0x70:
        printf("ldw %s,sp", A);
        opbytes = 1;
        break;

    // =====================================================================
    // SUBW / SBCW (16-bit two-operand)
    // =====================================================================
    case 0x71:
        printf("subw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x72:
        printf("subw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0x73:
        printf("subw %s,%s", A, R);
        opbytes = 1;
        break;
    case 0x74:
        printf("ldw ((0x%02x,sp)),%s", code[1], A);
        opbytes = 2;
        break;
    case 0x75:
        printf("sbcw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x76:
        printf("sbcw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0x77:
        printf("sbcw %s,%s", A, R);
        opbytes = 1;
        break;

    // =====================================================================
    // ADDW / ADCW (16-bit two-operand)
    // =====================================================================
    case 0x78:
        printf("addw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x79:
        printf("addw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x7a:
        printf("addw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0x7b:
        printf("addw %s,%s", A, R);
        opbytes = 1;
        break;
    case 0x7c:
        printf("adcw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x7d:
        printf("adcw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x7e:
        printf("adcw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0x7f:
        printf("adcw %s,%s", A, R);
        opbytes = 1;
        break;

    // =====================================================================
    // LD (8-bit loads)
    // =====================================================================
    case 0x80:
        printf("ld %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x81:
        printf("ld %s,0x%04x", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x82:
        printf("ld %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x83:
        printf("ld %s,(0x%04x,z)", a, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0x84:
        printf("ld %s,(y)", a);
        opbytes = 1;
        break;
    case 0x85:
        printf("ld %s,(%d,y)", a, (INT8)code[1]);
        opbytes = 2;
        break;
    case 0x86:
        printf("ld %s,xh", a);
        opbytes = 1;
        break;
    case 0x87:
        printf("ld %s,yl", a);
        opbytes = 1;
        break;
    case 0x88:
        printf("ld %s,yh", a);
        opbytes = 1;
        break;
    case 0x89:
        printf("ld %s,zl", a);
        opbytes = 1;
        break;
    case 0x8a:
        printf("ld %s,zh", a);
        opbytes = 1;
        break;
    case 0x8b:
        printf("ld 0x%04x,%s", code[1] | (code[2] << 8), a);
        opbytes = 3;
        break;
    case 0x8c:
        printf("ld (0x%02x,sp),%s", code[1], a);
        opbytes = 2;
        break;
    case 0x8d:
        printf("ld (0x%04x,z),%s", code[1] | (code[2] << 8), a);
        opbytes = 3;
        break;
    case 0x8e:
        printf("ld (y),%s", a);
        opbytes = 1;
        break;
    case 0x8f:
        printf("ld (%d,y),%s", (INT8)code[1], a);
        opbytes = 2;
        break;

    // =====================================================================
    // PUSH #i8
    // =====================================================================
    case 0x90:
        printf("push #0x%02x", code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // XCH %a, (n, sp) / XCH %a, (y) / XCH %L, %H
    // =====================================================================
    case 0x91:
        printf("xch %s,(0x%02x,sp)", a, code[1]);
        opbytes = 2;
        break;
    case 0x92:
        printf("xch %s,(y)", a);
        opbytes = 1;
        break;
    case 0x93:
        printf("xch %s,%s", L, H);
        opbytes = 1;
        break;

    // =====================================================================
    // ROT / SRA / DAA / BOOL
    // =====================================================================
    case 0x95:
        printf("rot %s,#0x%02x", a, code[1]);
        opbytes = 2;
        break;
    case 0x96:
        printf("sra %s", a);
        opbytes = 1;
        break;
    case 0x97:
        printf("daa %s", a);
        opbytes = 1;
        break;
    case 0x98:
        printf("bool %s", a);
        opbytes = 1;
        break;

    // =====================================================================
    // POP %a
    // =====================================================================
    case 0x99:
        printf("pop %s", a);
        opbytes = 1;
        break;

    // =====================================================================
    // THRD %a
    // =====================================================================
    case 0x9a:
        printf("thrd %s", a);
        opbytes = 1;
        break;

    // =====================================================================
    // CAX (y), xh, yl
    // =====================================================================
    case 0x9b:
        printf("cax (y),xh,yl");
        opbytes = 1;
        break;

    // =====================================================================
    // CLRW (16-bit)
    // =====================================================================
    case 0xa0:
        printf("clrw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xa1:
        printf("clrw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xa2:
        printf("clrw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xa3:
        printf("clrw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // INCW (16-bit, one-operand)
    // =====================================================================
    case 0xa4:
        printf("incw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xa5:
        printf("incw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xa6:
        printf("incw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xa7:
        printf("incw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // ADCW (16-bit, one-operand: add carry)
    // =====================================================================
    case 0xa8:
        printf("adcw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xa9:
        printf("adcw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xaa:
        printf("adcw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xab:
        printf("adcw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // SBCW (16-bit, one-operand: sub carry)
    // =====================================================================
    case 0xac:
        printf("sbcw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xad:
        printf("sbcw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xae:
        printf("sbcw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xaf:
        printf("sbcw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // PUSHW (16-bit)
    // =====================================================================
    case 0xb0:
        printf("pushw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xb1:
        printf("pushw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xb2:
        printf("pushw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xb3:
        printf("pushw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // TSTW (16-bit, one-operand)
    // =====================================================================
    case 0xb4:
        printf("tstw 0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xb5:
        printf("tstw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xb6:
        printf("tstw (0x%04x,z)", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xb7:
        printf("tstw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // MSK (%A), %a, #i8
    // =====================================================================
    case 0xb8:
        printf("msk (%s),%s,#0x%02x", A, a, code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // MUL %A
    // =====================================================================
    case 0xb9:
        printf("mul %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // RET / RETI
    // =====================================================================
    case 0xba:
        printf("ret");
        opbytes = 1;
        break;
    case 0xbb:
        printf("reti");
        opbytes = 1;
        break;

    // =====================================================================
    // MAD x, ..., yl
    // =====================================================================
    case 0xbc:
        printf("mad x,0x%04x,yl", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xbd:
        printf("mad x,(0x%02x,sp),yl", code[1]);
        opbytes = 2;
        break;
    case 0xbe:
        printf("mad x,(0x%04x,z),yl", code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xbf:
        printf("mad x,(z),yl");
        opbytes = 1;
        break;

    // =====================================================================
    // LDW (16-bit loads)
    // =====================================================================
    case 0xc0:
        printf("ldw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xc1:
        printf("ldw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xc2:
        printf("ldw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0xc3:
        printf("ldw %s,(0x%04x,z)", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xc4:
        printf("ldw %s,(%d,y)", A, (INT8)code[1]);
        opbytes = 2;
        break;
    case 0xc5:
        printf("ldw %s,(%s)", A, A);
        opbytes = 1;
        break;
    case 0xc6:
        printf("ldw %s,x", A);
        opbytes = 1;
        break;
    case 0xc7: {
        INT8 d8 = (INT8)code[1];
        printf("ldw %s,#%+d", A, d8);
        opbytes = 2;
        break;
    }
    case 0xc8:
        printf("ldw 0x%04x,%s", code[1] | (code[2] << 8), A);
        opbytes = 3;
        break;
    case 0xc9:
        printf("ldw (0x%02x,sp),%s", code[1], A);
        opbytes = 2;
        break;
    case 0xca:
        printf("ldw (0x%04x,z),%s", code[1] | (code[2] << 8), A);
        opbytes = 3;
        break;
    case 0xcb:
        printf("ldw x,%s", A);
        opbytes = 1;
        break;
    case 0xcc:
        printf("ldw z,%s", A);
        opbytes = 1;
        break;
    case 0xcd:
        printf("ldw (%s),%s", A, R);
        opbytes = 1;
        break;
    case 0xce:
        printf("ldw (0x%02x,%s),%s", code[1], A, R);
        opbytes = 2;
        break;
    case 0xcf:
        printf("ldwi (%d,y),(z)", (INT8)code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // Branches (relative)
    // =====================================================================
    case 0xd0: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jr 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd1: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("dnjnz yh,0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd2: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrz 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd3: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrnz 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd4: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrc 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd5: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrnc 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd6: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrn 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd7: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrnn 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xd9: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrno 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xda: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrsge 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xdb: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrslt 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xdc:
        printf("ldw %s,z", A);
        opbytes = 1;
        break;
    case 0xdd: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrsle 0x%04x", target);
        opbytes = 2;
        break;
    }
    case 0xde:
        printf("ldw %s,(%s)", R, A);
        opbytes = 1;
        break;
    case 0xdf: {
        INT8 rel = (INT8)code[1];
        UINT16 target = (UINT16)(pc + prefix_bytes + rel);
        printf("jrle 0x%04x", target);
        opbytes = 2;
        break;
    }

    // =====================================================================
    // 16-bit shift/rotate operations
    // =====================================================================
    case 0xe0:
        printf("srlw %s", A);
        opbytes = 1;
        break;
    case 0xe1:
        printf("sllw %s", A);
        opbytes = 1;
        break;
    case 0xe2:
        printf("rrcw %s", A);
        opbytes = 1;
        break;
    case 0xe3:
        printf("rlcw %s", A);
        opbytes = 1;
        break;
    case 0xe4:
        printf("sraw %s", A);
        opbytes = 1;
        break;
    case 0xe5:
        printf("sllw %s,xl", A);
        opbytes = 1;
        break;
    case 0xe6:
        printf("rrcw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;
    case 0xe7:
        printf("rlcw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // PUSHW #i16
    // =====================================================================
    case 0xe8:
        printf("pushw #0x%04x", code[1] | (code[2] << 8));
        opbytes = 3;
        break;

    // =====================================================================
    // POPW %A
    // =====================================================================
    case 0xe9:
        printf("popw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // ADDW sp, #d / ADDW %A, #d
    // =====================================================================
    case 0xea: {
        INT8 d8 = (INT8)code[1];
        printf("addw sp,#%+d", d8);
        opbytes = 2;
        break;
    }
    case 0xeb: {
        INT8 d8 = (INT8)code[1];
        printf("addw %s,#%+d", A, d8);
        opbytes = 2;
        break;
    }

    // =====================================================================
    // XCH f, (n, sp)
    // =====================================================================
    case 0xec:
        printf("xch f,(0x%02x,sp)", code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // LDI (n, y), (z)
    // =====================================================================
    case 0xed:
        printf("ldi (%d,y),(z)", (INT8)code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // SEX / ZEX
    // =====================================================================
    case 0xee:
        printf("sex %s,%s", A, a);
        opbytes = 1;
        break;
    case 0xef:
        printf("zex %s,%s", A, a);
        opbytes = 1;
        break;

    // =====================================================================
    // ORW (16-bit two-operand)
    // =====================================================================
    case 0xf0:
        printf("orw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xf1:
        printf("orw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xf2:
        printf("orw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0xf3:
        printf("orw %s,%s", A, R);
        opbytes = 1;
        break;

    // =====================================================================
    // XCHW %R, (%A) / XCHW %A, (n, sp)
    // =====================================================================
    case 0xf4:
        printf("xchw %s,(%s)", R, A);
        opbytes = 1;
        break;
    case 0xf5:
        printf("xchw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break; // CORRECTED: length 2

    // =====================================================================
    // INCNW / DECW (n, sp)
    // =====================================================================
    case 0xf6:
        printf("incnw %s", A);
        opbytes = 1;
        break;
    case 0xf7:
        printf("decw (0x%02x,sp)", code[1]);
        opbytes = 2;
        break;

    // =====================================================================
    // CPW %A, #i16
    // =====================================================================
    case 0xf8:
        printf("cpw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;

    // =====================================================================
    // CAXW (y), z, x
    // =====================================================================
    case 0xf9:
        printf("caxw (y),z,x");
        opbytes = 1;
        break;

    // =====================================================================
    // NEG / BOOLW
    // =====================================================================
    case 0xfa:
        printf("neg %s", A);
        opbytes = 1;
        break;
    case 0xfb:
        printf("boolw %s", A);
        opbytes = 1;
        break;

    // =====================================================================
    // XORW (16-bit two-operand)
    // =====================================================================
    case 0xfc:
        printf("xorw %s,#0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xfd:
        printf("xorw %s,0x%04x", A, code[1] | (code[2] << 8));
        opbytes = 3;
        break;
    case 0xfe:
        printf("xorw %s,(0x%02x,sp)", A, code[1]);
        opbytes = 2;
        break;
    case 0xff:
        printf("xorw %s,%s", A, R);
        opbytes = 1;
        break;

    // =====================================================================
    // Unknown opcode
    // =====================================================================
    default:
        printf("???");
        opbytes = 1;
        break;
    }

    return prefix_bytes + opbytes;
}

#undef printf
