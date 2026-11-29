# X-18 (GPT finding 5): reference / collected / monolith portability with the prototype resolver. Throwaway.
# Simulates: project relocation, deleted originals, a "different account" (different root, originals unreadable),
# and complete removal of the library app + DB. Uses the X-17 canonical hash for identity.
import os, shutil, json, zipfile, hashlib, numpy as np, soundfile as sf, stat, tempfile, importlib.util
spec = importlib.util.spec_from_file_location("fp", "x17_canonical_fingerprint.py")
src = open("x17_canonical_fingerprint.py").read(); ns = {}; exec(src.split("ref = canonical")[0].replace('D = "fp4"', 'D = "fp4"'), ns); canonical = ns["canonical"]
root = tempfile.mkdtemp(prefix="dudu_port_")
lib = os.path.join(root, "UserA", "Samples"); proj = os.path.join(root, "UserA", "Projects", "Song1"); os.makedirs(lib); os.makedirs(proj)
libdb = os.path.join(root, "UserA", "SampleLibraryDudu", "library.sqlite"); os.makedirs(os.path.dirname(libdb)); open(libdb, "w").write("fake db")
rng = np.random.default_rng(2); paths = []
for i in range(6):
    p = os.path.join(lib, f"kit_{i}.wav"); sf.write(p, (rng.standard_normal((4410, 2))*0.1).astype(np.float32), 44100, subtype="PCM_24"); paths.append(p)
def make_kit(paths, base):
    return {"schema": "dudu.kit", "schemaVersion": 1, "samples": {f"s{i}": {"path": p, "relPath": os.path.relpath(p, base), "pcm": canonical(p)[1]} for i, p in enumerate(paths)}}
def resolve(kit, kitdir, search=()):
    res = {}
    for sid, s in kit["samples"].items():
        cands = [s["path"], os.path.normpath(os.path.join(kitdir, s["relPath"]))]
        for d in search:
            for r, _, fs in os.walk(d):
                cands += [os.path.join(r, f) for f in fs]
        hit = None
        for c in cands:
            try:
                if os.path.isfile(c) and os.access(c, os.R_OK) and canonical(c)[1] == s["pcm"]: hit = c; break
            except Exception: pass
        res[sid] = hit
    return res
def collect(kit, dest):
    os.makedirs(os.path.join(dest, "Samples"), exist_ok=True); k2 = json.loads(json.dumps(kit))
    for sid, s in k2["samples"].items():
        nd = os.path.join(dest, "Samples", sid + "_" + os.path.basename(s["path"])); shutil.copy2(s["path"], nd); s["path"] = nd; s["relPath"] = os.path.relpath(nd, dest)
    json.dump(k2, open(os.path.join(dest, "kit.dudukit.json"), "w")); return k2
def monolith(kit, zpath):
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_STORED) as z:
        k2 = json.loads(json.dumps(kit))
        for sid, s in k2["samples"].items():
            arc = f"samples/{sid}.wav"; z.write(s["path"], arc); s["relPath"] = arc
        z.writestr("kit.json", json.dumps(k2))
def open_monolith(zpath, cache):
    with zipfile.ZipFile(zpath) as z:
        k = json.loads(z.read("kit.json")); out = os.path.join(cache, hashlib.sha256(open(zpath, "rb").read()).hexdigest()[:12]); os.makedirs(out, exist_ok=True)
        for sid, s in k["samples"].items():
            target = os.path.join(out, sid + ".wav")             # generated name, never the archive's path
            with z.open(s["relPath"]) as fsrc, open(target, "wb") as fdst: shutil.copyfileobj(fsrc, fdst)
            s["path"] = target; s["relPath"] = os.path.relpath(target, out)
    return k, out
def report(name, res): ok = sum(v is not None for v in res.values()); print(f"  {name:70s} resolved {ok}/{len(res)}")
kit = make_kit(paths, proj)
print("reference kit"); report("original location", resolve(kit, proj))
collected = collect(kit, os.path.join(proj, "Collected")); mono = os.path.join(proj, "kit.dudukit"); monolith(kit, mono)
# 1. relocate the whole project folder
newproj = os.path.join(root, "Moved", "Song1"); shutil.copytree(proj, newproj)
print("after copying the project folder elsewhere")
report("reference kit (originals still present)", resolve(kit, newproj))
report("collected kit (opened from new location)", resolve(json.load(open(os.path.join(newproj, "Collected", "kit.dudukit.json"))), os.path.join(newproj, "Collected")))
# 2. delete the original samples and remove the library app + DB
shutil.rmtree(lib); shutil.rmtree(os.path.dirname(libdb))
print("after deleting original samples and removing Sample Library Dudu + DB")
report("reference kit (expected: missing, settings kept, user prompted)", resolve(kit, newproj))
report("collected kit", resolve(json.load(open(os.path.join(newproj, "Collected", "kit.dudukit.json"))), os.path.join(newproj, "Collected")))
k, out = open_monolith(os.path.join(newproj, "kit.dudukit"), os.path.join(root, "UserB", "AppData", "SamplerDudu", "cache"))
report("monolith opened into a second 'account' cache (different root)", resolve(k, out))
# 3. 'different account' simulation: original collected folder unreadable (permissions removed), monolith still works
cdir = os.path.join(newproj, "Collected", "Samples"); [os.chmod(os.path.join(cdir, f), 0) for f in os.listdir(cdir)]
report("collected kit with sample files unreadable (as another account; root bypasses chmod in this VM)", resolve(json.load(open(os.path.join(newproj, "Collected", "kit.dudukit.json"))), os.path.join(newproj, "Collected")))
# 4. resolving the reference kit by searching a user folder after the samples were restored somewhere else under new names
restore = os.path.join(root, "UserB", "Restored"); os.makedirs(restore)
for i, p in enumerate(json.load(open(os.path.join(newproj, "Collected", "kit.dudukit.json")))["samples"].values()):
    os.chmod(p["path"], 0o644); shutil.copy(p["path"], os.path.join(restore, f"renamed_{i}.flac.wav"))
report("reference kit found by hash in a search folder (renamed files)", resolve(kit, newproj, search=[restore]))
print("os.geteuid() =", os.geteuid(), "(0 = root: file permission test is NOT meaningful here)")
shutil.rmtree(root, ignore_errors=True)
