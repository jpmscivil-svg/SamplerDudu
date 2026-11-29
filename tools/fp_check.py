"""CI check: the committed golden vectors (tests/data/fp) still match the Python reference implementation."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dudu_fp2_ref import fingerprint, FingerprintError
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "data", "fp")
man = json.load(open(os.path.join(D, "manifest.json")))
bad = 0
for name, exp in sorted(man.items()):
    try:
        r = fingerprint(os.path.join(D, name)); got = r["digest"]
    except FingerprintError:
        got = None
    ok = (got == exp.get("digest")) if "digest" in exp else got is None
    print(("PASS " if ok else "FAIL ") + name)
    bad += not ok
print(f"{len(man) - bad}/{len(man)} golden vectors reproduced by the Python reference")
sys.exit(1 if bad else 0)
