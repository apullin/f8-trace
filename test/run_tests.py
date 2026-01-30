#!/usr/bin/env python3

import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
BIN_CANDIDATES = [
    ROOT / "build" / "f8-trace",
    ROOT / "f8-trace",
]


def find_binary() -> Path:
    for path in BIN_CANDIDATES:
        if path.exists() and os.access(path, os.X_OK):
            return path
    return None


def run(cmd, cwd=None):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)


def write_bytes(path: Path, data: bytes):
    path.write_bytes(data)


def parse_summary(stdout: str):
    line = stdout.strip().splitlines()[-1]
    return json.loads(line)


def parse_traces(stdout: str):
    lines = stdout.strip().splitlines()
    return [json.loads(l) for l in lines]


def parse_dump_byte(stderr: str, addr: int, count: int):
    hex_addr = f"{addr:04X}"
    for line in stderr.splitlines():
        marker = f"{hex_addr}:"
        if marker in line:
            after = line.split(marker, 1)[1]
            if "|" in after:
                after = after.split("|", 1)[0]
            parts = [p for p in after.strip().split() if re.fullmatch(r"[0-9A-Fa-f]{2}", p)]
            if len(parts) >= count:
                return [int(p, 16) for p in parts[:count]]
    return None


PASSED = 0
FAILED = 0


def check(name, condition, detail=""):
    global PASSED, FAILED
    if condition:
        PASSED += 1
    else:
        FAILED += 1
        msg = f"FAIL: {name}"
        if detail:
            msg += f" -- {detail}"
        print(msg, file=sys.stderr)


# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------


def test_trap(bin_path: Path):
    """TRAP (opcode 0x00) should halt immediately."""
    program = bytes([0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "trap.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        check("trap: exit code", res.returncode == 0, f"rc={res.returncode}")
        s = parse_summary(res.stdout)
        check("trap: halt reason", s["halt"] == "trap", f"halt={s['halt']}")
        check("trap: steps", s["steps"] == 1, f"steps={s['steps']}")
        check("trap: pc", s["pc"] == "4001", f"pc={s['pc']}")


def test_nop(bin_path: Path):
    """NOP (0x08) then TRAP."""
    program = bytes([0x08, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "nop.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("nop: steps", s["steps"] == 2, f"steps={s['steps']}")
        check("nop: halt", s["halt"] == "trap")


def test_ld_imm8(bin_path: Path):
    """ld xl, #0x42 then TRAP. xl should be 0x42."""
    # 0x80 = ld acc8, #i8
    program = bytes([0x80, 0x42, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "ld.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("ld_imm8: xl", s["r"][0] == "42", f"r={s['r']}")
        check("ld_imm8: xh unchanged", s["r"][1] == "00")


def test_ldw_imm16(bin_path: Path):
    """ldw y, #0x1234 then TRAP. Y should be 0x1234 (yl=0x34, yh=0x12)."""
    # 0xC0 = ldw acc16, #i16 (little-endian)
    program = bytes([0xC0, 0x34, 0x12, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "ldw.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        # r = [xl, xh, yl, yh, zl, zh]
        check("ldw_imm16: yl", s["r"][2] == "34", f"yl={s['r'][2]}")
        check("ldw_imm16: yh", s["r"][3] == "12", f"yh={s['r'][3]}")


def test_sub_reg(bin_path: Path):
    """ld xl,#5; ldw y,#3; sub xl,yl -> xl=2, flags: C=1 H=1."""
    program = bytes([
        0x80, 0x05,             # ld xl, #5
        0xC0, 0x03, 0x00,       # ldw y, #3 (yl=3)
        0x06,                   # sub xl, yl
        0x00,                   # trap
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "sub.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("sub_reg: xl", s["r"][0] == "02", f"xl={s['r'][0]}")
        # C=0x08, H=0x10 => f=0x18
        check("sub_reg: flags", s["f"] == "18", f"f={s['f']}")


def test_push_pop(bin_path: Path):
    """pushw #0x1234; popw y -> Y=0x1234, SP restored."""
    program = bytes([
        0xE8, 0x34, 0x12,       # pushw #0x1234
        0xE9,                   # popw y
        0x00,                   # trap
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "pushpop.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("push_pop: yl", s["r"][2] == "34", f"yl={s['r'][2]}")
        check("push_pop: yh", s["r"][3] == "12", f"yh={s['r'][3]}")
        check("push_pop: sp restored", s["sp"] == "3FFF", f"sp={s['sp']}")


def test_branch_taken(bin_path: Path):
    """ld xl,#0; sub xl,zl (zl=0, result=0, Z=1); jrz -> should branch."""
    # jrz with displacement that skips over a trap to reach a second ld
    program = bytes([
        0x80, 0x00,             # ld xl, #0
        0x04,                   # sub xl, zl (0-0=0, Z=1, C=1)
        # PC is now at 0x4003, opcode 0xD2 (jrz) at 0x4003
        0xD2, 0x05,             # jrz target (target = 0x4003 + 5 = 0x4008)
        0x80, 0xFF,             # ld xl, #0xFF (should be skipped)
        0x00,                   # trap (should be skipped)
        0x80, 0x42,             # ld xl, #0x42 (target: 0x4008)
        0x00,                   # trap
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "branch.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("branch_taken: xl", s["r"][0] == "42", f"xl={s['r'][0]}")


def test_branch_not_taken(bin_path: Path):
    """jrnz when Z=1 should NOT branch."""
    program = bytes([
        0x80, 0x00,             # ld xl, #0
        0x04,                   # sub xl, zl (0-0=0, Z=1)
        0xD3, 0x05,             # jrnz (not taken since Z=1)
        0x80, 0x42,             # ld xl, #0x42 (executed)
        0x00,                   # trap
        0x80, 0xFF,             # ld xl, #0xFF (not reached)
        0x00,                   # trap
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "nobranch.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("branch_not_taken: xl", s["r"][0] == "42", f"xl={s['r'][0]}")


def test_infinite_loop(bin_path: Path):
    """jr $ (self-loop) should be detected as infinite loop."""
    # jr with displacement 0 = self-loop (f8 convention: relative to opcode addr)
    program = bytes([0xD0, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "loop.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", str(prog_path)])
        s = parse_summary(res.stdout)
        check("infinite_loop: halt", s["halt"] == "loop", f"halt={s['halt']}")
        check("infinite_loop: steps", s["steps"] == 1, f"steps={s['steps']}")


def test_stop_at(bin_path: Path):
    """Stop at a specific address."""
    program = bytes([0x08, 0x08, 0x08, 0x00])  # NOP NOP NOP TRAP
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "stop.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", "-s", "0x4002", str(prog_path)])
        s = parse_summary(res.stdout)
        check("stop_at: halt", s["halt"] == "stop", f"halt={s['halt']}")
        check("stop_at: pc", s["pc"] == "4002", f"pc={s['pc']}")
        check("stop_at: steps", s["steps"] == 2, f"steps={s['steps']}")


def test_max_steps(bin_path: Path):
    """Max steps limit triggers correctly."""
    # NOP loop that never halts
    program = bytes([0xD0, 0x00])  # jr $ (self-loop) - but that gives "loop" not "max"
    # Instead, use a forward-backward pair that doesn't self-loop at a single address
    # 4000: D0 02  jr +2 -> 4002
    # 4002: D0 FE  jr -2 -> 4000
    program = bytes([0xD0, 0x02, 0xD0, 0xFE])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "maxsteps.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", "-n", "10", str(prog_path)])
        s = parse_summary(res.stdout)
        check("max_steps: halt", s["halt"] == "max", f"halt={s['halt']}")
        check("max_steps: steps", s["steps"] == 10, f"steps={s['steps']}")


def test_memory_dump(bin_path: Path):
    """Memory dump output format matches expected hex+ASCII."""
    program = bytes([0x80, 0x42, 0x00])  # ld xl, #0x42; trap
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "dump.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-S", "-d", "0x4000:3", str(prog_path)])
        check("memory_dump: exit code", res.returncode == 0)
        dump = parse_dump_byte(res.stderr, 0x4000, 3)
        check("memory_dump: bytes", dump == [0x80, 0x42, 0x00], f"dump={dump}")


def test_trace_output(bin_path: Path):
    """Full trace mode outputs per-instruction JSON lines."""
    program = bytes([0x80, 0x42, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "trace.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-q", str(prog_path)])
        traces = parse_traces(res.stdout)
        check("trace_output: count", len(traces) == 2, f"got {len(traces)} lines")
        check("trace_output: step0", traces[0]["step"] == 0)
        check("trace_output: step1", traces[1]["step"] == 1)
        check("trace_output: has op", "op" in traces[0])
        check("trace_output: has asm", "asm" in traces[0])
        check("trace_output: has r", "r" in traces[0] and len(traces[0]["r"]) == 6)


def test_tracepoint(bin_path: Path):
    """Tracepoints in summary mode output only at matched PC values."""
    # NOP NOP NOP TRAP at addresses 4000, 4001, 4002, 4003
    program = bytes([0x08, 0x08, 0x08, 0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "tp.bin"
        write_bytes(prog_path, program)
        res = run([
            str(bin_path), "-S", "-q",
            "-t", "0x4001",
            str(prog_path),
        ])
        check("tracepoint: exit code", res.returncode == 0, f"rc={res.returncode}")
        lines = res.stdout.strip().splitlines()
        # Should have tracepoint trace line(s) + summary line
        check("tracepoint: has output", len(lines) >= 2, f"lines={len(lines)}")
        # First line should be the tracepoint hit at 0x4001
        tp_line = json.loads(lines[0])
        check("tracepoint: hit pc", tp_line["pc"] == "4001", f"pc={tp_line['pc']}")
        # Last line is summary
        summary = json.loads(lines[-1])
        check("tracepoint: summary halt", summary["halt"] == "trap")


def test_tracepoint_requires_summary(bin_path: Path):
    """Tracepoints without -S should error."""
    program = bytes([0x00])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "tp_err.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-t", "0x4000", str(prog_path)])
        check("tp_requires_summary: error exit", res.returncode != 0, f"rc={res.returncode}")


def test_inc_dec(bin_path: Path):
    """inc/dec acc8 operations."""
    program = bytes([
        0x80, 0xFE,             # ld xl, #0xFE
        0x52,                   # inc xl (acc mode)
        0x52,                   # inc xl -> 0x00 (overflow, C=1, Z=1)
        0x56,                   # dec xl -> 0xFF
        0x00,                   # trap
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "incdec.bin"
        write_bytes(prog_path, program)
        res = run([str(bin_path), "-q", str(prog_path)])
        traces = parse_traces(res.stdout)
        # r[] shows registers AFTER execution; f shows flags BEFORE execution
        # step 0: ld xl, #0xFE -> xl=0xFE
        # step 1: inc xl (0xFE->0xFF) -> xl=0xFF
        t1 = traces[1]
        check("inc: xl=FF", t1["r"][0] == "FF", f"xl={t1['r'][0]}")
        # step 2: inc xl (0xFF->0x00, overflow) -> xl=0x00
        t2 = traces[2]
        check("inc_overflow: xl=00", t2["r"][0] == "00", f"xl={t2['r'][0]}")
        # Flags from step 2 (C=0x08, Z=0x02 => 0x0A) show in step 3's pre-exec f
        t3 = traces[3]
        check("inc_overflow: CZ flags", t3["f"] == "0A", f"f={t3['f']}")
        # step 3: dec xl (0x00->0xFF)
        check("dec: xl=FF", t3["r"][0] == "FF", f"xl={t3['r'][0]}")


def test_irq_dispatch(bin_path: Path):
    """IRQ dispatch pushes PC, jumps to 0x4004, sets int_active."""
    # Main code: nop nop nop trap
    # ISR at 0x4004: ld xl, #0xAA; reti
    program = bytes([
        0x08, 0x08, 0x08, 0x00,     # 4000: nop nop nop trap
        0x80, 0xAA, 0xBB,           # 4004: ld xl,#0xAA; reti
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "irq.bin"
        write_bytes(prog_path, program)
        # Fire IRQ at step 1 (after first nop)
        res = run([str(bin_path), "-q", "--irq=0@1", str(prog_path)])
        check("irq_dispatch: exit code", res.returncode == 0, f"rc={res.returncode}")
        traces = parse_traces(res.stdout)
        # step 0: nop at 4000
        check("irq_dispatch: step0 pc", traces[0]["pc"] == "4000")
        # step 1: IRQ dispatched -> ISR at 4004
        check("irq_dispatch: step1 pc", traces[1]["pc"] == "4004", f"pc={traces[1]['pc']}")
        check("irq_dispatch: step1 sp", traces[1]["sp"] == "3FFD", f"sp={traces[1]['sp']}")
        # step 2: reti at 4006
        check("irq_dispatch: step2 reti", traces[2]["op"] == "reti")
        # step 3: back to nop at 4001
        check("irq_dispatch: step3 resume", traces[3]["pc"] == "4001", f"pc={traces[3]['pc']}")
        check("irq_dispatch: step3 sp", traces[3]["sp"] == "3FFF", f"sp={traces[3]['sp']}")
        # xl should be 0xAA from the ISR
        check("irq_dispatch: xl from ISR", traces[1]["r"][0] == "AA", f"xl={traces[1]['r'][0]}")


def test_irq_reti_round_trip(bin_path: Path):
    """Full round-trip: main code -> ISR -> reti -> resume -> trap."""
    program = bytes([
        0x80, 0x42, 0x08, 0x00,     # 4000: ld xl,#0x42; nop; trap
        0x80, 0xBB, 0xBB,           # 4004: ld xl,#0xBB; reti
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "irq_rt.bin"
        write_bytes(prog_path, program)
        # Fire IRQ at step 1 (after ld xl,#0x42, before nop)
        res = run([str(bin_path), "-S", "--irq=0@1", str(prog_path)])
        s = parse_summary(res.stdout)
        check("irq_reti_rt: halt", s["halt"] == "trap")
        # xl should be 0xBB (ISR overwrites the 0x42 from main)
        check("irq_reti_rt: xl", s["r"][0] == "BB", f"xl={s['r'][0]}")
        # SP should be restored after reti
        check("irq_reti_rt: sp", s["sp"] == "3FFF", f"sp={s['sp']}")


def test_irq_masked(bin_path: Path):
    """Second IRQ at same step is masked when int_active is set."""
    # ISR: just reti (minimal)
    program = bytes([
        0x08, 0x08, 0x08, 0x00,     # 4000: nop nop nop trap
        0xBB,                        # 4004: reti
    ])
    with tempfile.TemporaryDirectory() as tmpdir:
        prog_path = Path(tmpdir) / "irq_mask.bin"
        write_bytes(prog_path, program)
        # Fire two IRQs at step 1 -- second should be masked
        res = run([str(bin_path), "-S", "--irq=0@1", "--irq=1@1", str(prog_path)])
        s = parse_summary(res.stdout)
        check("irq_masked: halt", s["halt"] == "trap")
        # SP should be restored (only one dispatch happened)
        check("irq_masked: sp", s["sp"] == "3FFF", f"sp={s['sp']}")
        # Should complete normally (trap at 4003)
        check("irq_masked: pc", s["pc"] == "4004", f"pc={s['pc']}")


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------


def main():
    bin_path = find_binary()
    if not bin_path:
        print("Error: f8-trace binary not found. Build with cmake first.", file=sys.stderr)
        return 1

    test_trap(bin_path)
    test_nop(bin_path)
    test_ld_imm8(bin_path)
    test_ldw_imm16(bin_path)
    test_sub_reg(bin_path)
    test_push_pop(bin_path)
    test_branch_taken(bin_path)
    test_branch_not_taken(bin_path)
    test_infinite_loop(bin_path)
    test_stop_at(bin_path)
    test_max_steps(bin_path)
    test_memory_dump(bin_path)
    test_trace_output(bin_path)
    test_tracepoint(bin_path)
    test_tracepoint_requires_summary(bin_path)
    test_inc_dec(bin_path)
    test_irq_dispatch(bin_path)
    test_irq_reti_round_trip(bin_path)
    test_irq_masked(bin_path)

    global PASSED, FAILED
    total = PASSED + FAILED
    print(f"{PASSED}/{total} checks passed.")
    if FAILED > 0:
        print(f"{FAILED} checks FAILED.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
