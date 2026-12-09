"""Reconstruct the last fire, receipt and phase reset in each C.2 window."""
import csv
import sys
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"
phase = Path(sys.argv[1]) if len(sys.argv) > 1 else (
    c2 / "fresh-phase-audit/c2-fresh-phase-events.csv"
)


def read(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def n(row):
    return int(row["event_index"])


def generation(row):
    return row["seed"], row["receiver"], row["generation"]


events = read(phase)
writes = read(c2 / "fresh-weight-events/writes.csv")
births = {generation(r): r for r in read(
    c2 / "fresh-trace-formation-audit/c2-fresh-trace-formations.csv"
)}
windows = [r for r in read(c2 / "fresh-trace-audit/c2-fresh-trace-snapshots.csv")
           if r["generation"]]
assert len(windows) == 4 and len({r["seed"] for r in windows}) == 3
assert len(events) == 5902
expected = {
    ("2720320", "51"): (447, 448, 490, 503, 528),
    ("2740320", "48"): (139, 140, 175, 189, 212),
    ("2745323", "48"): (138, 139, 175, 187, 212),
    ("2745323", "49"): (362, 363, 400, 416, 439),
}
for w in windows:
    edge = w["candidate"]
    start = births[generation(w)]
    prior = [r for r in events if r["seed"] == w["seed"] and n(r) < n(start)]
    fire = max((r for r in prior if r["kind"] == "fire" and edge in r["outgoing"].split(";")), key=n)
    impulse = max((r for r in prior if r["kind"] == "impulse" and r["synapse"] == edge), key=n)
    reset = max((r for r in prior if r["kind"].endswith("_reset") and r["neuron"] == w["receiver"]), key=n)
    updates = [r for r in writes if r["seed"] == w["seed"] and r["candidate"] == edge and n(r) < n(start)]
    promotion = max(updates, key=n)
    assert (promotion["weight_before"], promotion["weight_after"]) == ("0", "1")
    weight_at_last_input = [r for r in updates if n(r) < n(impulse)]
    assert not weight_at_last_input or max(weight_at_last_input, key=n)["weight_after"] == "0"
    assert (fire["neuron"], fire["time"], impulse["neuron"]) == (impulse["sender"], impulse["time"], w["receiver"])
    assert reset["kind"] == "post_fire_reset"
    assert n(fire) < n(impulse) < n(reset) < n(promotion) < n(start)
    assert (n(fire), n(impulse), n(reset), n(promotion), n(start)) == expected[w["seed"], edge]
print("4/4: last delivery at weight 0, then target phase reset, then 0→1; no further delivery before formation.")

