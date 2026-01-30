# F8 Trace

Standalone f8 CPU simulator with per-instruction trace output.

## Purpose

This tool runs f8 machine code binaries and outputs a detailed trace of each instruction executed in NDJSON format. It's designed for testing compilers and assemblers targeting the f8 processor, particularly the LLVM f8 backend.

Unlike full system emulators (e.g., uCsim), this tool:
- Runs programs from any address (default ROM start: 0x4000)
- Uses flat 64K memory with no peripheral emulation
- Outputs machine-readable trace data (NDJSON)
- Supports scheduled interrupt injection for testing ISR code

Instruction semantics are derived from [uCsim](https://github.com/danieldrotos/ucsim)'s f8 simulator, the authoritative reference implementation by the f8 ISA designer.

## Building

```bash
mkdir build && cd build
cmake ..
make
```

Requires CMake 3.13+, a C11 compiler, and a C++17 compiler.

## Testing

```bash
python3 test/run_tests.py
```

## Usage

```
f8-trace [options] <binary.bin>

Memory Options:
  -l, --load=ADDR       Load address (hex, default: 0x4000)
  -e, --entry=ADDR      Entry point (hex, default: same as load)
  -p, --sp=ADDR         Initial stack pointer (hex, default: 0x3FFF)

Execution Options:
  -n, --max-steps=N     Max instructions (default: 1000000)
  -s, --stop-at=ADDR    Stop at address (hex, can repeat)
  --irq=BIT@STEP        Inject interrupt at step (can repeat)

Output Options:
  -o, --output=FILE     Output file (default: stdout)
  -q, --quiet           Only output trace, no status messages
  -S, --summary         Output only final state as JSON (no per-step trace)
  -d, --dump=START:LEN  Dump memory range at exit (hex, can repeat)

Tracepoint Options (require -S):
  -t, --tracepoint=ADDR       Trace only this address (hex, can repeat)
  -T, --tracepoint-file=FILE  Load tracepoint addresses from file
  --tracepoint-max=N          Stop after N total tracepoint hits
  --tracepoint-stop           Stop when all tracepoints hit at least once

Other:
  -h, --help            Show this help
```

Interrupt bits: `0` (T0 overflow), `1` (T0 compare).
On dispatch: pushes PC, jumps to `0x4004`. Use `reti` to return.
Masked if already in ISR (`int_active`).

Examples:
```bash
./f8-trace test.bin
./f8-trace -l 0x4000 -e 0x4000 -p 0x3FFF program.bin
./f8-trace -n 100 -o trace.ndjson test.bin
./f8-trace -S -s 0x4100 program.bin
```

## Output Format

Each line is a JSON object with values in hex:

```json
{"step":0,"pc":"4000","sp":"3FFF","f":"00","clk":0,"op":"ldw","asm":"ldw y,#0x1234","r":["00","00","34","12","00","00"]}
```

Fields:
- `step`: Instruction number (0-indexed)
- `pc`: Program counter before execution (hex)
- `sp`: Stack pointer before execution (hex)
- `f`: Flags register before execution (hex, layout: `---HCNZO`)
- `clk`: Clock cycles consumed so far (rough estimate)
- `op`: Instruction mnemonic
- `asm`: Full disassembly
- `r`: Register array after execution, in order `[xl, xh, yl, yh, zl, zh]`

## Summary Mode

The `-S, --summary` option runs silently and outputs a single JSON line with final CPU state:

```json
{"pc":"4010","sp":"3FFF","f":"08","clk":5,"steps":5,"halt":"trap","r":["02","00","03","00","00","00"]}
```

`halt` reasons: `trap`, `stop`, `loop`, `max`, `tracepoint-max`, `tracepoint-stop`.

## Tracepoints (Filtered Tracing)

Tracepoints provide selective tracing -- instead of tracing every instruction, only trace when PC matches a tracepoint address. This is useful for profiling specific functions without the overhead of full instruction tracing.

Tracepoints require `-S` mode. Without `-S`, all instructions are traced anyway.

Example:
```bash
./f8-trace -q -S -t 0x4000 -t 0x4100 --tracepoint-stop program.bin
```

Each tracepoint hit outputs a full trace line. The final line is the summary JSON. To measure cycles, compute `clk` deltas between entry/exit trace lines.

## Memory Dumps

The `-d, --dump=START:LEN` option dumps memory ranges at exit, useful for verifying program results without implementing I/O. Output goes to stderr in hex+ASCII format:

```
Memory dump 0x4000 - 0x401F (32 bytes):
  4000: 80 42 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |.B..............|
```

Multiple dump ranges can be specified by repeating the `-d` option.

## Interrupt Simulation

The `--irq=BIT@STEP` option injects an interrupt at a specific instruction step:
- `0`: T0 overflow
- `1`: T0 compare

On dispatch, the simulator:
1. Pushes the current PC onto the stack (SP -= 2)
2. Sets PC to `0x4004` (the F8 interrupt vector)
3. Sets the internal `int_active` flag

If `int_active` is already set (CPU is inside an ISR), the interrupt is masked and silently consumed. The `reti` instruction clears `int_active` and returns to the interrupted code.

Example:
```bash
# Inject T0 overflow interrupt at step 100
./f8-trace --irq=0@100 program.bin

# Inject two interrupts at different points
./f8-trace --irq=0@100 --irq=1@500 program.bin
```

Note: Interrupts are manually scheduled via CLI only. There is no automatic peripheral-driven interrupt generation (timer overflow, compare match, etc.) since peripheral register addresses are not yet defined.

## Termination Conditions

The simulator stops when:
1. Maximum steps reached (default 1M)
2. Stop address is reached (`-s` option)
3. TRAP instruction executed (opcode 0x00)
4. Infinite loop detected (PC unchanged after instruction)
5. Tracepoint max hits reached (`--tracepoint-max`)
6. All tracepoints hit at least once (`--tracepoint-stop`)

## Cycle Timing

The `clk` field currently counts 1 cycle per instruction (placeholder). An accurate per-opcode timing table is a future enhancement.

## F8 Architecture Summary

**Registers:**
- `PC` (16-bit): Program counter, resets to 0x4000
- `SP` (16-bit): Stack pointer, grows downward
- `X` (16-bit): General-purpose register pair (xl=low, xh=high)
- `Y` (16-bit): General-purpose register pair (yl=low, yh=high)
- `Z` (16-bit): General-purpose register pair (zl=low, zh=high)

**Default accumulators** (modified by prefix bytes):
- 8-bit accumulator: `xl`
- 16-bit accumulator: `Y`
- 16-bit register operand: `X`

**Flags register** (`f`, 8-bit, layout `---HCNZO`):
| Bit | Mask | Flag | Description |
|-----|------|------|-------------|
| 0   | 0x01 | O    | Overflow    |
| 1   | 0x02 | Z    | Zero        |
| 2   | 0x04 | N    | Negative    |
| 3   | 0x08 | C    | Carry       |
| 4   | 0x10 | H    | Half-carry  |

**Prefix bytes** modify which registers are used as accumulators:
| Prefix | Byte | acc8 | acc16 | rop16 |
|--------|------|------|-------|-------|
| (none) | --   | xl   | Y     | X     |
| ALT1   | 0x9D | xh   | Y     | X     |
| ALT2   | 0x9E | yl   | Z     | Y     |
| ALT3   | 0x9F | zl   | X     | Z     |
| ALT4   | 0x94 | yh   | Z     | Y     |
| ALT5   | 0xD8 | zh   | Y     | Z     |
| SWAPOP | 0x9C | --   | --    | --    |

**Memory map:**
- 0x0000-0x1FFF: Peripheral/reserved
- 0x2000-0x3FFF: RAM
- 0x4000-0xFFFF: ROM/Flash

**Subtraction convention:** ARM-style (carry=1 means no borrow).

**Branch displacement:** Relative to the opcode byte address (not the next instruction).

**Byte order:** Little-endian. Stack pushes high byte first (at --SP), then low byte (at --SP).

## Limitations

- No peripheral emulation (watchdog, timer, GPIO, interrupt controller)
- No memory-mapped I/O region handling (peripheral register addresses undefined)
- Cycle counts are placeholder (1 per instruction)
- Interrupts are CLI-scheduled only (no automatic timer/peripheral-driven generation)

## Acknowledgements

Instruction semantics are derived from the [uCsim](https://github.com/danieldrotos/ucsim) f8 simulator by Daniel Drotos, part of [SDCC](https://sdcc.sourceforge.net/). The f8 ISA was designed by Philipp Klaus Krause.

## License

GPL v2.
