"""Join the four later C.2 windows to actual eligibility removals."""
import csv
import sys
from collections import Counter, defaultdict
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"
audit = Path(sys.argv[1]) if len(sys.argv) > 1 else c2 / "fresh-trace-audit"


def read(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def key(row):
    return tuple(row[k] for k in ("seed", "episode", "event_index", "time", "receiver", "candidate"))


def trace(row, generation):
    return row["seed"], row["receiver"], row[generation]


receipts = read(c2 / "fresh-modulation-audit/c2-fresh-w1-receipts.csv")
snapshots = read(audit / "c2-fresh-trace-snapshots.csv")
removed = read(audit / "c2-fresh-trace-removals.csv")
writes = read(c2 / "fresh-weight-events/writes.csv")
positive_writes = defaultdict(list)
for row in writes:
    positive_writes[row["seed"], row["candidate"]].append(row)
assert len(receipts) == len(snapshots) == 72
assert list(map(key, snapshots)) == list(map(key, receipts))
removals = {trace(row, "generation"): row for row in removed}
assert len(removals) == len(removed) == 638
assert Counter(row["reason"] for row in removed) == {"consumed": 638}
windows = defaultdict(list)
for s in snapshots:
    prior = [r for r in positive_writes[s["seed"], s["candidate"]]
             if int(r["event_index"]) < int(s["event_index"])]
    last = max(prior, key=lambda r: int(r["event_index"]))
    assert last["weight_after"] == "1"
    if last["episode"] != s["episode"]:
        windows[tuple(s[k] for k in ("seed", "episode", "time", "receiver", "candidate"))].append((s, last))
assert len(windows) == 4 and len({k[0] for k in windows}) == 3
assert Counter(s["record_count"] for s in snapshots) == {"0": 68, "1": 4}
for entries in windows.values():
    assert len(entries) == 5
    first, last = entries[0]
    assert first["record_count"] == "1" and first["feedback_origin"] == "0"
    assert first["generation"] != last["eligibility_generation"]
    assert first["includes_candidate"] == "0"
    assert int(first["time"]) < int(first["expires_at"])
    assert last["time"] == last["eligibility_created_at"]
    assert first["time"] == last["eligibility_expires_at"]
    old = removals[trace(last, "eligibility_generation")]
    assert (old["reason"], old["event_index"], old["time"]) == (
        "consumed", last["event_index"], last["time"])
    current = removals[trace(first, "generation")]
    assert (current["reason"], current["event_index"], current["time"]) == (
        "consumed", first["event_index"], first["time"])
    assert all(r["record_count"] == "0" for r, _ in entries[1:])
assert sum(len(rows) for rows in windows.values()) == 20
print("Four late windows in three seeds: original trace already consumed; fresh trace omits the edge.")
print("The first contact consumed the new generation; the other 16 late contacts saw no trace.")

