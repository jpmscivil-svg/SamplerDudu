#!/usr/bin/env python3
"""Mutation testing for Sampler Dudu (WS-Q: "test the tests"). Never touches the working tree or any branch:
the source is copied to a scratch folder, each mutant is applied there one at a time, the core test runner is rebuilt
incrementally and the mutant's targeted tests run (or the whole suite with --full). Killed = the tests fail.

usage: mutate.py <repo> <scratch-dir> [--mutants tools/mutants.json] [--full] [--juce <JUCE dir>] [--report out.md]
A mutant whose `find` text no longer exists is reported as STALE (the list needs updating), never silently skipped."""
import argparse, json, os, shutil, subprocess, sys, time

ap = argparse.ArgumentParser()
ap.add_argument("repo"); ap.add_argument("scratch")
ap.add_argument("--mutants", default=None); ap.add_argument("--full", action="store_true")
ap.add_argument("--juce", default=None); ap.add_argument("--report", default=None)
a = ap.parse_args()
repo = os.path.abspath(a.repo); scratch = os.path.abspath(a.scratch)
mutants = json.load(open(a.mutants or os.path.join(repo, "tools", "mutants.json")))
src = os.path.join(scratch, "src"); build = os.path.join(scratch, "build")
if os.path.realpath(src).startswith(os.path.realpath(repo)): sys.exit("scratch dir must be outside the repository")
shutil.rmtree(src, ignore_errors=True)
shutil.copytree(repo, src, ignore=shutil.ignore_patterns(".git", "build*", "JUCE", "out"))
juce = os.path.abspath(a.juce or os.path.join(repo, "JUCE"))
def sh(cmd, cwd, timeout=3600):
    p = subprocess.run(cmd, cwd=cwd, shell=True, capture_output=True, text=True, timeout=timeout)
    return p.returncode, p.stdout + p.stderr
rc, out = sh(f'cmake -G Ninja -S "{src}" -B "{build}" -DCMAKE_BUILD_TYPE=Release -DSD_BUILD_PLUGIN=OFF -DJUCE_DIR="{juce}"', scratch)
if rc: sys.exit("configure failed\n" + out[-3000:])
rc, out = sh("ninja sd_tests", build)
if rc: sys.exit("baseline build failed\n" + out[-3000:])
exe = os.path.join(build, "sd_tests_artefacts", "Release", "sd_tests")
rc, out = sh(f'"{exe}"', build)
if rc: sys.exit("baseline tests fail – mutation results would be meaningless\n" + out[-3000:])
rows = []; killed = survived = stale = 0
for m in mutants:
    f = os.path.join(src, m["file"]); orig = open(f).read()
    if orig.count(m["find"]) != 1:
        rows.append((m["id"], "STALE", m["why"], "find text matches %d times" % orig.count(m["find"]))); stale += 1; continue
    open(f, "w").write(orig.replace(m["find"], m["replace"]))
    t0 = time.time()
    try:
        rc, out = sh("ninja sd_tests", build)
        if rc: verdict, note = "KILLED", "does not compile"
        else:
            flt = "" if a.full or not m.get("filter") else f' --filter {m["filter"]}'
            rc, out = sh(f'"{exe}"{flt}', build, timeout=1800)
            failed = [l.strip() for l in out.splitlines() if l.startswith("[ FAIL ]")]
            verdict, note = ("KILLED", "; ".join(failed[:3])) if rc else ("SURVIVED", "tests" + flt + " passed")
    except subprocess.TimeoutExpired: verdict, note = "KILLED", "timeout (hang)"
    finally: open(f, "w").write(orig)
    killed += verdict == "KILLED"; survived += verdict == "SURVIVED"
    rows.append((m["id"], verdict, m["why"], note + " (%.0f s)" % (time.time() - t0)))
    print(f'{m["id"]} {verdict:8s} {m["why"]} – {note}', flush=True)
sh("ninja sd_tests", build)   # leave the scratch build clean
lines = ["# Mutation testing (core suite)", "", f"Mutants: {len(mutants)}; killed {killed}; survived {survived}; stale {stale}.", "",
         "| ID | Result | Property guarded | Detail |", "|---|---|---|---|"] + [f"| {r[0]} | {r[1]} | {r[2]} | {r[3]} |" for r in rows]
rep = "\n".join(lines) + "\n"
print(rep)
if a.report: open(a.report, "w").write(rep)
sys.exit(0 if stale == 0 else 2)
