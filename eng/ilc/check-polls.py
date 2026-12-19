"""Check generated control flow, including all cycles, in the managed GC probe."""
import argparse
import re
import subprocess
from graphlib import CycleError, TopologicalSorter
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("obj", type=Path)
parser.add_argument("--objdump", default="llvm-objdump")
parser.add_argument("--expect-unpatched", action="store_true",
                    help="negative control using the unmodified upstream JIT")
args = parser.parse_args()
methods = ("Spin", "MultiEntry", "RecurA", "RecurB")
prefix = "GcStress_Program__"
output = subprocess.check_output(
    [args.objdump, "-dr", "--no-show-raw-insn", str(args.obj)],
    text=True, encoding="utf-8", errors="replace")
functions = {}
name = None
for line in output.splitlines():
    if m := re.match(r"^[0-9a-f]+ <(.+)>:$", line):
        name = m[1].removeprefix(prefix) if m[1].startswith(prefix) else None
        if name in methods:
            functions[name] = {}
        continue
    if name not in methods:
        continue
    if "R_X86_64_" in line:
        if re.search(r"\bRhpGcPoll\b", line):
            if not functions[name][address][0].startswith("call"):
                raise SystemExit(f"{name}: poll relocation without call")
            functions[name][address][2] = True
    elif m := re.match(r"^\s*([0-9a-f]+):\s+(\w+)\s*(.*)$", line):
        address = int(m[1], 16)
        functions[name][address] = [m[2], m[3], False]


def cyclic(graph):
    try:
        tuple(TopologicalSorter(graph).static_order())
        return False
    except CycleError:
        return True


for name in methods:
    insns = functions.get(name)
    if not insns:
        raise SystemExit(f"Missing generated method {name}")
    addresses = list(insns)
    polls = {pc for pc, (_, _, poll) in insns.items() if poll}
    calls = set()
    edges = {pc: set() for pc in addresses}
    for i, (pc, (op, operands, _)) in enumerate(insns.items()):
        if i + 1 < len(insns) and not op.startswith(("ret", "jmp", "ud2", "int3")):
            edges[pc].add(addresses[i + 1])
        if op.startswith("j"):
            target = re.match(r"0x([0-9a-f]+)", operands)
            if not target:
                raise SystemExit(f"{name}: cannot verify indirect jump {operands}")
            addr = int(target[1], 16)
            if addr in edges:
                edges[pc].add(addr)
        if op.startswith(("call", "jmp")) and re.search(r"<GcStress_Program__Recur[AB]>", operands):
            calls.add(pc)

    unpolled = {pc: targets - polls for pc, targets in edges.items() if pc not in polls}
    if name in ("Spin", "MultiEntry"):
        if not cyclic(edges):
            raise SystemExit(f"{name}: probe no longer contains a loop")
        unsafe = cyclic(unpolled)
    else:
        if not calls:
            raise SystemExit(f"{name}: probe no longer calls its recursive peer")
        seen, pending = set(), [addresses[0]]
        while pending:
            pc = pending.pop()
            if pc not in seen and pc not in polls:
                seen.add(pc)
                pending.extend(unpolled[pc])
        unsafe = bool(calls & seen)
    if unsafe != args.expect_unpatched:
        raise SystemExit(f"{name}: unexpected unpolled path status {unsafe}")
    print(f"{name}: poll calls={len(polls)}, unpolled cycle or recursion={unsafe}")
