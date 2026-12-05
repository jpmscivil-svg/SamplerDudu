#!/usr/bin/env python3
"""C2: write tests/data/compat_releases/MANIFEST.json (per release: the commit SHA and the sha256 of every file).

usage: python3 tools/compat_releases/make_manifest.py [<compat_releases dir>] [--check]
--check: do not write; exit 1 if the committed manifest differs from the files."""
import hashlib, json, os, sys

RELEASES = {
    "v0.1.1": "05dfa4507ff7c9de25922f0b523b8afe065cfa60",
    "v0.1.2": "33a732531ae744ae11eb7ee91380002ce811e7d9",
    "v0.2.0": "4101f668064f0e9adb675f9dd088620d063e5e0b",
    "v0.2.1": "e78b88cdedb50194ceac4fbc9b6d439cce50a2b0",
    "v0.2.2": "c5b73472bcfc16f0be97b9a3474f39f616efc35f",
    "v0.2.3": "e9c86a32fe0b9ef4edaa6174dea13d482ae868ac",
}

args = [a for a in sys.argv[1:] if a != "--check"]
check = "--check" in sys.argv[1:]
root = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests", "data", "compat_releases")
root = os.path.abspath(root)

manifest = {"format": "dudu.compat-releases.manifest", "releases": {}}
for rel, commit in RELEASES.items():
    d = os.path.join(root, rel)
    if not os.path.isdir(d):
        sys.exit(f"missing {d}")
    files = {}
    for base, dirs, names in os.walk(d):
        dirs.sort()
        for n in sorted(names):
            p = os.path.join(base, n)
            files[os.path.relpath(p, d).replace(os.sep, "/")] = hashlib.sha256(open(p, "rb").read()).hexdigest()
    manifest["releases"][rel] = {"commit": commit, "files": dict(sorted(files.items()))}

text = json.dumps(manifest, indent=1, ensure_ascii=True) + "\n"
out = os.path.join(root, "MANIFEST.json")
if check:
    same = os.path.exists(out) and open(out, "rb").read() == text.encode()
    print("MANIFEST.json " + ("matches" if same else "DIFFERS"))
    sys.exit(0 if same else 1)
with open(out, "w", newline="\n") as f:
    f.write(text)
print(f"wrote {out}")
