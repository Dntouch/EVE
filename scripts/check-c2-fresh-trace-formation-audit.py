"""Match C.2 receipt snapshots to the actual G3 formation decisions."""
import csv
import sys
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"
formations = Path(sys.argv[1]) if len(sys.argv) > 1 else (
    c2 / "fresh-trace-formation-audit/c2-fresh-trace-formations.csv"
)


def read(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def key(row):
    return row["seed"], row["receiver"], row["generation"]


def ids(row, field):
    return set(filter(None, row[field].split(";")))


births = read(formations)
by_generation = {key(r): r for r in births}
removed = read(c2 / "fresh-trace-audit/c2-fresh-trace-removals.csv")
assert len(births) == len(by_generation) == 638
assert {key(r) for r in removed} == by_generation.keys()
snapshots = read(c2 / "fresh-trace-audit/c2-fresh-trace-snapshots.csv")
windows = [r for r in snapshots if int(r["record_count"]) > 0]
assert len(windows) == 4 and len({r["seed"] for r in windows}) == 3
for window in windows:
    decision = by_generation[key(window)]
    assert decision["episode"] == window["episode"]
    assert decision["time"] == window["time"]
    assert int(decision["event_index"]) < int(window["event_index"])
    assert decision["feedback_origin"] == window["feedback_origin"] == "0"
    edge = window["candidate"]
    assert edge in ids(decision, "recent_memory")
    assert edge not in ids(decision, "active_in_memory")
    assert edge not in ids(decision, "trigger_inputs")
    assert edge not in ids(decision, "selected")
    assert len(ids(decision, "selected")) == 2 < int(decision["candidate_capacity"]) == 8
print("4/4: edge remembered in G3, inactive at formation, not displaced by capacity.")

