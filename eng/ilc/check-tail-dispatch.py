"""Inspect the optimized TailDispatch ELF object before linking."""
import argparse
import re
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("obj", type=Path)
parser.add_argument("--objdump", default="llvm-objdump")
parser.add_argument("--expect-unguarded-gvm", action="store_true",
                    help="negative control with cooperative polls, before explicit GVM lookup checks")
args = parser.parse_args()
output = subprocess.check_output(
    [args.objdump, "-dr", "--no-show-raw-insn", str(args.obj)],
    text=True, encoding="utf-8", errors="replace")

functions = {}
prefix = "TailDispatch_Program__"
body = None
for line in output.splitlines():
    if match := re.match(r"^[0-9a-f]+ <(.+)>:$", line):
        name = match[1]
        body = functions.setdefault(name[len(prefix):], {}) if name.startswith(prefix) else None
        continue
    if body is None:
        continue
    if "R_X86_64_" in line:
        body[pc][2].append(line.split()[-1].split("-")[0])
    elif match := re.match(r"^\s*([0-9a-f]+):\s+(\w+)\s*(.*)$", line):
        pc = int(match[1], 16)
        body[pc] = [match[2], match[3], []]


def direct_target(operands):
    target = re.match(r"0x([0-9a-f]+)", operands)
    return int(target[1], 16) if target else None


def inspect_tail(name):
    body = functions.get(name)
    if not body:
        raise SystemExit(f"Missing method {name}")
    order = list(body)
    indirect = set()
    polls = set()
    backedges = []
    edges = {pc: set() for pc in order}
    for i, (pc, (op, operands, refs)) in enumerate(body.items()):
        if "RhpGcPoll" in refs:
            if not op.startswith("call"):
                raise SystemExit(f"{name}: poll is not a call")
            polls.add(pc)
        if i + 1 < len(order) and not op.startswith(("ret", "jmp", "ud2", "int3")):
            edges[pc].add(order[i + 1])
        if op.startswith("j"):
            target = direct_target(operands)
            if target in body:
                edges[pc].add(target)
                if target <= pc:
                    backedges.append((pc, target))
            elif op.startswith("jmp") and operands.startswith("*"):
                indirect.add(pc)
            else:
                raise SystemExit(f"{name}: unexpected jump {operands}")

    def unpolled_path(start, end):
        seen, pending = set(), [start]
        while pending:
            pc = pending.pop()
            if pc in seen or pc in polls:
                continue
            if pc == end:
                return True
            seen.add(pc)
            pending.extend(edges[pc])
        return False

    if not polls or (name == "TailSelf" and not backedges) or (name == "TailIndirect" and not indirect):
        raise SystemExit(f"{name}: no optimized tailcall or no polls")
    if any(unpolled_path(target, pc) for pc, target in backedges):
        raise SystemExit(f"{name}: a backward branch can repeat without polling")
    if any(unpolled_path(order[0], pc) for pc in indirect):
        raise SystemExit(f"{name}: indirect tailcall can skip its poll")
    print(f"{name}: polls={len(polls)}, backedges={len(backedges)}, indirect jumps={len(indirect)}")


for name in ("TailSelf", "TailIndirect"):
    inspect_tail(name)

for dispatch in ("ThroughInterface", "ThroughClass"):
    for context in ("Int32", "System___Canon"):
        name = f"{dispatch}<{context}>"
        body = functions.get(name, {})
        lookups = [pc for pc, (op, _, refs) in body.items()
                   if op.startswith("call") and "RhpDispatchResolve" in refs]
        if len(lookups) != 1:
            raise SystemExit(f"{name}: expected one generic virtual lookup")
        guards = []
        for pc, (op, operands, _) in body.items():
            if pc >= lookups[0] or op not in ("jbe", "je"):
                continue
            target = body.get(direct_target(operands))
            if target and target[0].startswith("call") and "__ThrowNullReferenceException>" in target[1]:
                guards.append(pc)
        if bool(guards) == args.expect_unguarded_gvm:
            raise SystemExit(f"{name}: unexpected pre-lookup null-check status")
        print(f"{name}: pre-lookup null guards={len(guards)}")
