import argparse
import glob
import os
import re
import shutil
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_qcopy as qc

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAKSRC = os.path.join(ROOT, "modwork", "s2coop", "paksrc")
REPLAY = ("QuestReplay_ClientOnly", "SceneReplay_ClientOnly", "WorldReplay_ClientOnly", "ExtraReplay_ClientOnly", qc.DIR_C)
DIR = "CopyEnd_HostOnly"
TYPES = ("PlayPostProcess", "ShowFadeScreen", "PlayEffect")
IND = qc.IND


def alts(lines):
    lb = qc.sub_block(lines, "Launchers")
    if not lb:
        return []
    base = len(lb[0]) - len(lb[0].lstrip(" \t"))
    body = lb[1:-1]
    out, cur, depth = [], None, 0
    for ln in body:
        s = ln.strip()
        if cur is None:
            if re.match(r"^\[\d+\]\s*:\s*struct\.begin", s):
                cur, depth = [ln], 1
            continue
        cur.append(ln)
        if re.search(r"struct\.begin", s):
            depth += 1
        elif s == "struct.end":
            depth -= 1
            if depth == 0:
                out.append((cur, base))
                cur = None
    return out


def excluding(alt):
    for ln in alt[1:]:
        m = re.match(r"^\s*Excluding\s*=\s*(\S+)\s*$", ln)
        if m:
            return m.group(1).lower() == "true"
    return False


def copied(paksrc):
    have = set()
    for d in REPLAY:
        for p in glob.glob(os.path.join(paksrc, d, "**", "*.cfg"), recursive=True):
            with open(p, encoding="utf-8-sig", errors="replace") as f:
                for name, _, _ in qc.blocks(f.read()):
                    if name.endswith("_S2C"):
                        have.add(name[:-4])
    return have


def end_observer(name, lines, ex):
    node = ["%s_S2QK : struct.begin" % name, "%sSID = %s_S2QK" % (IND, name)]
    v = qc.child(lines, "NodePrototypeVersion")
    if v is not None:
        node.append("%sNodePrototypeVersion = %s" % (IND, v))
    node += ["%sQuestSID = %s" % (IND, qc.child(lines, "QuestSID")), "%sNodeType = EQuestNodeType::ConsoleCommand" % IND, "%sRepeatable = true" % IND]
    b = qc.child(lines, "BrokenGameDataFilter")
    if b is not None:
        node.append("%sBrokenGameDataFilter = %s" % (IND, b))
    node.append("%sLaunchers : struct.begin" % IND)
    for i, (alt, base) in enumerate(ex):
        for j, ln in enumerate(alt):
            t = ln[base:] if len(ln) >= base else ln.lstrip()
            if j == 0:
                t = re.sub(r"\[\d+\]", "[%d]" % i, t, count=1)
            t = re.sub(r"^(\s*)Excluding\s*=\s*\S+\s*$", r"\1Excluding = false", t)
            node.append(IND + t)
    node += ["%sstruct.end" % IND, "%sConsoleCommand = s2q K %s" % (IND, name), "struct.end"]
    return "\n".join(node)


def build(gd, paksrc):
    have = copied(paksrc)
    taken = set()
    for d in os.listdir(paksrc):
        if d == DIR or not os.path.isdir(os.path.join(paksrc, d)):
            continue
        for p in glob.glob(os.path.join(paksrc, d, "**", "*.cfg"), recursive=True):
            with open(p, encoding="utf-8-sig", errors="replace") as f:
                for name, _, _ in qc.blocks(f.read()):
                    taken.add(name)
    files = sorted(glob.glob(os.path.join(gd, "**", "*.cfg"), recursive=True))
    if not files:
        sys.exit("no GameData quest nodes under " + gd)
    per, rows, skip = defaultdict(list), [], Counter()
    for p in files:
        with open(p, encoding="utf-8-sig", errors="replace") as f:
            text = f.read()
        for name, head, lines in qc.blocks(text):
            if name not in have:
                continue
            ex = [a for a in alts(lines) if excluding(a[0])]
            if not ex:
                continue
            t = (qc.child(lines, "NodeType") or "").split("::")[-1]
            if t not in TYPES:
                skip["%s: fora da familia de efeitos de tela" % t] += 1
                continue
            if "{" in head:
                skip["patch header"] += 1
                continue
            if not qc.TOKEN.match(name):
                skip["SID nao e token de console"] += 1
                continue
            if name + "_S2QK" in taken:
                skip["SID ja usado"] += 1
                continue
            per[os.path.basename(p)].append(end_observer(name, lines, ex))
            rows.append((name, t, qc.child(lines, "QuestSID")))
    return per, rows, skip, len(have)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--gd", default=qc.GD)
    ap.add_argument("--paksrc", default=PAKSRC)
    a = ap.parse_args()
    per, rows, skip, nhave = build(a.gd, a.paksrc)
    out = os.path.join(a.paksrc, DIR)
    shutil.rmtree(out, ignore_errors=True)
    qn = os.path.join(out, "QuestNodePrototypes")
    os.makedirs(qn)
    for fn, nodes in sorted(per.items()):
        with open(os.path.join(qn, "zzzzzz_S2QK_%s" % fn), "w", encoding="utf-8", newline="\r\n") as f:
            f.write("// NOLA copy end observer, HOST ONLY (gen_qend.py from %s). No stock node is changed.\n" % fn + "\n".join(nodes) + "\n")
    print("client copies %d, copies with an Excluding launcher %d, files %d, out %s" % (nhave, len(rows), len(per), out))
    for k, n in sorted(Counter(r[1] for r in rows).items()):
        print("  made %-34s %d" % (k, n))
    for k in sorted(skip):
        print("  skip %-50s %d" % (k, skip[k]))


if __name__ == "__main__":
    main()
