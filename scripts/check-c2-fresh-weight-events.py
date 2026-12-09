"""Reconstruct ordered event weights of the 050 cohort."""
import csv
import sys
from collections import Counter
from pathlib import Path


def load(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


archived, replayed, log = map(Path, sys.argv[1:])
key = lambda r: (r["seed"], r["synapse"])
archive = {key(r): r for r in load(archived)}
replay = {key(r): r for r in load(replayed)}
assert archive == replay and len(archive) == 215
assert len({s for s, _ in archive}) == 16
states = dict.fromkeys(archive, 0)
known = dict.fromkeys(archive, 0)
previous = {}
changed = Counter()
for r in load(log):
    k = (r["seed"], r["candidate"])
    a = archive[k]
    moment = int(r["episode"]), int(r["event_index"]), int(r["time"])
    assert int(a["creation_episode"]) <= moment[0] < 16
    assert (r["sender"], r["receiver"]) == (a["sender"], a["receiver"])
    assert k not in previous or previous[k] <= moment
    previous[k] = moment
    before, after = int(r["weight_before"]), int(r["weight_after"])
    assert r["changed"] == "1" and r["outcome"] == "changed"
    assert r["mechanism"] == "eligibility_modulation" and r["modulation"] != "0"
    assert before == states[k] and after != before
    states[k] = after
    known[k] = max(known[k], after)
    changed[before, after] += 1
assert all(states[k] == int(r["final_weight"]) for k, r in archive.items())
assert changed == {(0, 1): 13, (1, 0): 9}
assert sum(W == 1 for W in known.values()) == 8 and max(known.values()) == 1
print("Matched 215 terminal states. 13 writes 0→1, 9 writes 1→0, no threshold 2 event.")
