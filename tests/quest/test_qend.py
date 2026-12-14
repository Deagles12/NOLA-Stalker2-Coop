import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
sys.path.insert(0, str(REPO / "tools"))
import gen_qcopy as qc
import gen_qend as ge

PAKSRC = REPO / "modwork" / "s2coop" / "paksrc"
EXE = HERE / "out" / "test_quest.exe"
FAILS = []


def check(ok, what):
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        FAILS.append(what)


def nodes(folder):
    out = {}
    for p in sorted((PAKSRC / folder).glob("**/*.cfg")):
        for name, _, lines in qc.blocks(p.read_text(encoding="utf-8-sig", errors="replace")):
            out[name] = lines
    return out


def stock(sid, fn):
    for name, _, lines in qc.blocks((Path(qc.GD) / fn).read_text(encoding="utf-8-sig", errors="replace")):
        if name == sid:
            return lines
    return None


def static_checks():
    # the public repo ships no pak sources: the paksrc checks run only where paksrc is
    if not PAKSRC.is_dir():
        print("SKIP: missing external dependency %s (pak source checks)" % PAKSRC)
        return
    # the game's extracted quest data is not in the repo (CI has none): only the checks that read it are skipped
    gd = Path(qc.GD).is_dir()
    if not gd:
        print("SKIP: missing external dependency %s (stock quest data checks)" % qc.GD)
    pp = stock("E11_MQ03_PlayPostProcess", "E11_MQ03.cfg") if gd else None
    if gd: check(pp is not None and any(ge.excluding(a[0]) for a in ge.alts(pp)), "stock E11_MQ03_PlayPostProcess is ended by an Excluding launcher (E11_MQ03_Teleport_Player_ToHimzavod)")
    end = nodes(ge.DIR)
    k = end.get("E11_MQ03_PlayPostProcess_S2QK")
    check(k is not None, "host end observer E11_MQ03_PlayPostProcess_S2QK is in paksrc/" + ge.DIR)
    if k:
        body = "\n".join(k)
        check("ConsoleCommand = s2q K E11_MQ03_PlayPostProcess" in body, "E11_MQ03_PlayPostProcess_S2QK runs s2q K E11_MQ03_PlayPostProcess")
        check("SID = E11_MQ03_Teleport_Player_ToHimzavod" in body and "Excluding = true" not in body and qc.child(k, "QuestSID") == "E11_MQ03",
              "E11_MQ03_PlayPostProcess_S2QK is launched in E11_MQ03 by the stock excluding source, as a normal launcher")
    if gd:
        per, rows, _, _ = ge.build(qc.GD, str(PAKSRC))
        want = {r[0] + "_S2QK" for r in rows}
        check(want == set(end), "every client copy of a screen effect node (%s) ended by an Excluding launcher has a host end observer: %d generated, %d in paksrc" % (",".join(ge.TYPES), len(want), len(end)))
    obs = nodes(qc.DIR_H)
    rep = nodes(qc.DIR_C)
    mv = obs.get("E11_MQ04_MoveInventory_Player_S2Q")
    check(mv is not None and "ConsoleCommand = s2q V E11_MQ04_MoveInventory_Player" in "\n".join(mv), "host observer E11_MQ04_MoveInventory_Player_S2Q runs s2q V (disarm relayed)")
    c = rep.get("E11_MQ04_MoveInventory_Player_S2C")
    check(c is not None and qc.child(c, "QuestSID") == "GDEQ_Global" and (qc.child(c, "MoveFrom") or "").upper() == qc.PLAYER,
          "client copy E11_MQ04_MoveInventory_Player_S2C moves the local player's inventory")
    muted = set()
    for ln in (REPO / "data" / "qmute_client.txt").read_text(encoding="utf-8").splitlines():
        f = ln.split("\t")
        if len(f) >= 2 and f[0] == "Q":
            muted.add(f[1])
    if not gd:
        return
    need = set()
    for p in sorted(Path(qc.GD).glob("*.cfg")):
        for name, head, lines in qc.blocks(p.read_text(encoding="utf-8-sig", errors="replace")):
            if qc.child(lines, "QuestSID") in muted and (qc.child(lines, "NodeType") or "").endswith("::MoveInventory") \
                    and (qc.child(lines, "MoveFrom") or "").upper() == qc.PLAYER and "{" not in head:
                need.add(name)
    miss = sorted(n for n in need if n + "_S2Q" not in obs or n + "_S2C" not in rep)
    check(need and not miss, "every MoveInventory from the player in a host-only quest (%d) has a host observer and a client copy; missing %s" % (len(need), miss[:5]))


def run_scen(lines):
    root = HERE / "out" / "work" / "qend"
    if root.exists():
        shutil.rmtree(root)
    (root / "B").mkdir(parents=True)
    for n in ("s2u_triggers.tsv",):
        shutil.copyfile(HERE / "lua_data" / n, root / "B" / n)
    (root / "B" / "s2c_skip.txt").write_text("", encoding="utf-8")
    sp = root / "scen.txt"
    sp.write_text("\n".join(lines) + "\n", encoding="utf-8")
    loot = root / "loot.txt"
    loot.write_text("", encoding="utf-8")
    r = subprocess.run([str(EXE), str(sp), str(root), str(REPO / "data"), str(loot)], capture_output=True, text=True)
    if r.returncode != 0:
        return "EXIT %d %s" % (r.returncode, r.stderr)
    return (root / "run.log").read_text(encoding="utf-8")


def cpp_checks():
    if not EXE.exists():
        print("SKIP: %s not built (run build_test.bat first)" % EXE)
        return
    out = run_scen(["role client", "flag qsync 1", "flag qnode 1", "apply W,E11_MQ03_PlayPostProcess", "apply K,E11_MQ03_PlayPostProcess"])
    check("STUB aa XStartQuestNodeBySID E11_MQ03_PlayPostProcess_S2C" in out and "STUB aa XExcludeQuestNodeBySID E11_MQ03_PlayPostProcess_S2C" in out,
          "client: W starts the copy, K from the host excludes it (XExcludeQuestNodeBySID <sid>_S2C: only exclusion clears a PlayPostProcess fade, live 2026-12-13)")
    check("STUB aa XEndQuestNodeBySID E11_MQ03_PlayPostProcess_S2C" not in out, "client: K does not fall back to XEndQuestNodeBySID when the exclude call works")
    out = run_scen(["role client", "flag qsync 1", "flag qnode 1", "flag qcopyend 0", "apply K,E11_MQ03_PlayPostProcess"])
    check("XEndQuestNodeBySID" not in out and "XExcludeQuestNodeBySID" not in out, "client: qcopyend=0 keeps the old behaviour (copy not ended)")
    out = run_scen(["role host", "flag qsync 1", "pawn 1", "t 2", "gs 100", "s2q K E11_MQ03_PlayPostProcess", "out"])
    check(",K,E11_MQ03_PlayPostProcess" in out and "invalida" not in out, "host: s2q K is a valid relay line, logged and sent in order")
    out = run_scen(["role host", "flag qsync 1", "flag qcopyend 0", "pawn 1", "t 2", "gs 100", "s2q K E11_MQ03_PlayPostProcess"])
    check(",K,E11_MQ03_PlayPostProcess" not in out, "host: qcopyend=0 sends no K")


static_checks()
cpp_checks()
print("%d failures" % len(FAILS))
sys.exit(1 if FAILS else 0)
