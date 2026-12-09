"""Join modulation receipts to evaluated candidates for the fixed 050 cohort."""
import csv
import sys
from collections import Counter, defaultdict
from pathlib import Path


def load(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


repo = Path(__file__).resolve().parents[1]
c2 = repo / "research/results/c2"
audit = Path(sys.argv[1]) if len(sys.argv) > 1 else c2 / "fresh-modulation-audit"
archive = load(c2 / "fresh-cohort/prospective-connections.csv")
manifest = load(c2 / "fresh-cohort/manifest.csv")
writes = load(c2 / "fresh-weight-events/writes.csv")
receipts = load(audit / "c2-fresh-w1-receipts.csv")
candidates = load(audit / "c2-fresh-positive-candidates.csv")
baselines = load(audit / "c2-fresh-baselines.csv")


def key(row):
    return row["seed"], row.get("candidate", row.get("synapse"))


def event(row):
    return int(row["episode"]), int(row["event_index"]), int(row["time"])


def candidate_event(row):
    return key(row), event(row), row["receiver"], row["effect"]


assert len(baselines) == len(manifest) == 16
assert [r["seed"] for r in baselines] == [r["seed"] for r in manifest]
assert {(r["neurons"], r["initial_edges"], r["firing_threshold"],
         r["plasticity_maximum_weight"]) for r in baselines} == {("32", "40", "2", "3")}
known_edges = {key(r): r for r in archive}
assert len(known_edges) == 215
changed_by_edge = defaultdict(list)
for row in writes:
    changed_by_edge[key(row)].append(row)
positive_candidates = Counter(
    (candidate_event(r), r["weight_before"], r["proposed_weight"],
     r["weight_after"], r["outcome"]) for r in candidates
)
assert positive_candidates == Counter(
    (candidate_event(r), r["weight_before"], r["proposed_weight"],
     r["weight_after"], r["outcome"]) for r in writes if r["modulation"] == "1"
)
assert all(r["local_polarity"] == "1" and r["weight_before"] == "0" for r in candidates)
assert len(candidates) == 13
observed = {candidate_event(r) for r in candidates}
assert len({(r["seed"], event(r)) for r in receipts}) == len(receipts) == 72
assert {key(r) for r in receipts} == changed_by_edge.keys()
timing = Counter()
for row in receipts:
    k = key(row)
    assert row["receiver"] == known_edges[k]["receiver"]
    assert row["effect"] == "excitatory"
    assert candidate_event(row) not in observed
    earlier = [r for r in changed_by_edge[k] if event(r) < event(row)]
    previous = max(earlier, key=event)
    assert previous["weight_after"] == "1"
    if row["episode"] != previous["episode"]:
        timing["later_episode"] += 1
    elif row["time"] == previous["time"]:
        timing["same_episode_and_time"] += 1
    else:
        timing["same_episode_later_time"] += 1
assert timing == {"same_episode_and_time": 52, "later_episode": 20}
print("16 × 40 initial edges; 8 of 215 grew to 1.")
print("72 positive receipts while at weight 1; zero candidate evaluations.")
print("52 at the time of the last strengthening, 20 in later episodes.")

