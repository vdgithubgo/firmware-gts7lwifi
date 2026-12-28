#!/usr/bin/env python3
"""Static consistency check: gts7lwifi PlatformMemoryMapLib vs T870 truth.

Truth sources (device extraction 2026-12-22):
  s7-fdt.dtb  live FDT: /memory segments + /reserved-memory reg ranges
  iomem.txt   /proc/iomem: System RAM + reserved subranges (advisory:
              includes kernel runtime allocations, not only firmware)

Hard failures (exit 1):
  - overlapping AddMem descriptors
  - Conv/BsData descriptor overlapping an FDT reserved-memory reg range
  - AddMem descriptor extending outside the /memory DRAM segments
Advisory (printed, not fatal):
  - DRAM gaps not covered by any descriptor
  - Conv overlapping iomem 'reserved' (kernel runtime carveouts)
  - FDT reserved ranges not covered by a Reserv descriptor
"""
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
LIB_C = HERE.parent / "Platform/Samsung/sm8250/Library/gts7lwifi/PlatformMemoryMapLib/PlatformMemoryMapLib.c"
EXTRACT = Path.home() / "workspace/tmp/unixnu-eval/s7-extract"
FDT = EXTRACT / "s7-fdt.dtb"
IOMEM = EXTRACT / "iomem.txt"


def parse_lib(path):
    text = path.read_text()
    rows = []
    pat = re.compile(
        r'\{"([^"]+)",\s*(0x[0-9A-Fa-f]+|\d+),\s*(0x[0-9A-Fa-f]+|\d+),'
        r'\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),')
    for m in pat.finditer(text):
        name, base, size, hob, _t, _c, memtype = m.groups()
        if name == "Terminator":
            continue
        rows.append(dict(name=name, base=int(base, 0), size=int(size, 0),
                         hob=hob, memtype=memtype))
    return rows


def parse_fdt(path):
    d = path.read_bytes()
    (magic, _tot, off_struct, off_str, _rsv, _ver, _compat, _cpu,
     _szs, sz_struct) = struct.unpack(">10I", d[:40])
    assert magic == 0xD00DFEED

    def cstr(o):
        e = d.index(b"\0", off_str + o)
        return d[off_str + o:e].decode()

    path_stack, props, nodes = [], {}, []
    p, end = off_struct, off_struct + sz_struct
    while p < end:
        tok, = struct.unpack(">I", d[p:p + 4])
        p += 4
        if tok == 1:
            e = d.index(b"\0", p)
            path_stack.append(d[p:e].decode())
            p = (e + 4) & ~3
            props = {}
        elif tok == 2:
            nodes.append(("/".join(path_stack), dict(props)))
            path_stack.pop()
        elif tok == 3:
            ln, noff = struct.unpack(">II", d[p:p + 8])
            p += 8
            props[cstr(noff)] = d[p:p + ln]
            p = (p + ln + 3) & ~3
        elif tok == 9:
            break
    memory, reserved = [], []
    for name, pr in nodes:
        reg = pr.get("reg")
        if not reg or len(reg) % 16:
            continue
        cells = [(struct.unpack(">Q", reg[i:i + 8])[0],
                  struct.unpack(">Q", reg[i + 8:i + 16])[0])
                 for i in range(0, len(reg), 16)]
        if name == "/memory":
            memory = cells
        elif name.startswith("/reserved-memory/"):
            for base, size in cells:
                if size:
                    reserved.append((name.split("/")[-1], base, size))
    return memory, reserved


def parse_iomem(path):
    ram, res = [], []
    for line in path.read_text().splitlines():
        m = re.match(r"(\s*)([0-9a-f]+)-([0-9a-f]+) : (.+)", line)
        if not m:
            continue
        lo, hi, label = int(m.group(2), 16), int(m.group(3), 16), m.group(4)
        if label == "System RAM":
            ram.append((lo, hi + 1))
        elif label == "reserved":
            res.append((lo, hi + 1))
    return ram, res


def overlaps(a_lo, a_hi, b_lo, b_hi):
    return a_lo < b_hi and b_lo < a_hi


def main():
    rows = parse_lib(LIB_C)
    memory, fdt_res = parse_fdt(FDT)
    _ram, iomem_res = parse_iomem(IOMEM)
    dram = [r for r in rows if r["hob"] == "AddMem"]
    conv = [r for r in dram if r["memtype"] in ("Conv", "BsData")]
    reserv = [r for r in dram if r["memtype"] == "Reserv"]
    fails, notes = [], []

    print(f"descriptors: {len(rows)} total, {len(dram)} AddMem "
          f"({len(conv)} Conv/BsData, {len(reserv)} Reserv)")
    print("DRAM /memory:", ", ".join(f"{b:#x}+{s:#x}" for b, s in memory))
    print(f"FDT reserved-memory ranges: {len(fdt_res)}")

    for i, a in enumerate(dram):
        for b in dram[i + 1:]:
            if overlaps(a["base"], a["base"] + a["size"],
                        b["base"], b["base"] + b["size"]):
                fails.append(f"overlap: {a['name']} vs {b['name']}")

    for r in dram:
        if not any(b <= r["base"] and r["base"] + r["size"] <= b + s
                   for b, s in memory):
            fails.append(f"outside DRAM: {r['name']} "
                         f"{r['base']:#x}+{r['size']:#x}")

    for r in conv:
        for name, base, size in fdt_res:
            if overlaps(r["base"], r["base"] + r["size"], base, base + size):
                fails.append(
                    f"Conv {r['name']} {r['base']:#x}+{r['size']:#x} "
                    f"overlaps FDT reserved {name} {base:#x}+{size:#x}")

    for name, base, size in fdt_res:
        covered = any(r["base"] <= base and base + size <= r["base"] + r["size"]
                      for r in reserv)
        if not covered:
            notes.append(f"FDT reserved not fully inside a Reserv entry: "
                         f"{name} {base:#x}+{size:#x}")

    covered = sorted((r["base"], r["base"] + r["size"]) for r in dram)
    for b, s in memory:
        cur = b
        for lo, hi in covered:
            if hi <= cur or lo >= b + s:
                continue
            if lo > cur:
                notes.append(f"DRAM gap uncovered: {cur:#x}..{lo:#x}")
            cur = max(cur, hi)
        if cur < b + s:
            notes.append(f"DRAM gap uncovered: {cur:#x}..{b + s:#x}")

    for r in conv:
        for lo, hi in iomem_res:
            if overlaps(r["base"], r["base"] + r["size"], lo, hi):
                notes.append(
                    f"advisory: Conv {r['name']} overlaps iomem reserved "
                    f"{lo:#x}..{hi:#x} (kernel runtime carveout?)")

    fb = 2560 * 1600 * 4
    print(f"FB 2560x1600x4 = {fb:#x} bytes; cont_splash = 0x2300000; "
          f"fits: {fb <= 0x2300000} (stride/orientation unverified)")

    for n in notes:
        print("NOTE:", n)
    if fails:
        for f in fails:
            print("FAIL:", f)
        print(f"RESULT: FAIL ({len(fails)} hard failures)")
        return 1
    print("RESULT: PASS (no hard failures)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
