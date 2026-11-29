# X-21 (GPT req 8): "different account" simulated by a separate OS user that cannot read the owner's sample folders.
import os, json, sys, importlib.util
sys.path.insert(0, "/home/claude/m0/exp"); from dudu_fp import canonical
kit = json.load(open(sys.argv[1])); base = sys.argv[2]
print("running as uid", os.geteuid())
for sid, s in kit["samples"].items():
    p = s["path"]; rel = os.path.normpath(os.path.join(base, s["relPath"]))
    def ok(c):
        try: return os.path.isfile(c) and os.access(c, os.R_OK) and canonical(c)[1] == s["pcm"]
        except Exception as e: return False
    print(f"  {sid}: absolute path readable={os.access(p, os.R_OK)} -> {'resolved' if ok(p) or ok(rel) else 'MISSING (reported, settings kept)'} via {'absolute' if ok(p) else ('relative' if ok(rel) else '-')}")
