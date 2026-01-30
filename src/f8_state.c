//----------------------------------------------------------------------------
// F8 Trace - State management
//----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "f8_cpu.h"

F8State *F8Init(void) {
    F8State *state = calloc(1, sizeof(F8State));
    if (!state) {
        return NULL;
    }
    state->memory = calloc(1, 0x10000); // 64K
    if (!state->memory) {
        free(state);
        return NULL;
    }
    return state;
}

void F8Free(F8State *state) {
    if (!state) {
        return;
    }
    free(state->memory);
    free(state);
}

void F8Reset(F8State *state, UINT16 pc, UINT16 sp) {
    if (!state) {
        return;
    }
    UINT8 *mem = state->memory;
    memset(state, 0, sizeof(*state));
    state->memory = mem;
    state->pc = pc;
    state->sp = sp;
}

UINT8 *F8GetMemory(F8State *state) {
    return state->memory;
}
