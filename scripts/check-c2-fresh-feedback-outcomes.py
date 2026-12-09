"""Join natural C.2 weight-one capture and episode outcomes (no replay)."""
import csv
from collections import Counter, defaultdict
from pathlib import Path
import sys

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"


def rows(path):
    with (c2 / path).open(newline="") as stream:
        return list(csv.DictReader(stream))


def num(row, key):
    return int(row[key])


def event(row):
    return num(row, "event_index")


def trace(row):
    return row["seed"], row["receiver"], row["generation"]


def episode(row):
    return row["seed"], num(row, "episode")


formations = rows("fresh-trace-formation-audit/c2-fresh-trace-formations.csv")
removals = rows("fresh-trace-audit/c2-fresh-trace-removals.csv")
receipts = rows("fresh-modulation-audit/c2-fresh-w1-receipts.csv")
writes = rows("fresh-weight-events/writes.csv")
fires = defaultdict(list)
for row in rows("fresh-phase-audit/c2-fresh-phase-events.csv"):
    if row["kind"] == "fire":
        fires[episode(row)].append(row)
manifest = {r["seed"]: r for r in rows("fresh-cohort/manifest.csv")}
consumption = {trace(r): r for r in removals if r["reason"] == "consumed"}
by_edge = defaultdict(list)
for w in writes:
    assert w["changed"] == "1"
    by_edge[w["seed"], w["receiver"], w["candidate"]].append(w)

pairs = Counter()
negative = defaultdict(list)
for f in formations:
    for (seed, receiver, candidate), series in by_edge.items():
        if (seed, receiver) != (f["seed"], f["receiver"]):
            continue
        past = [w for w in series if event(w) < event(f)]
        if not past or max(past, key=event)["weight_after"] != "1":
            continue
        active = candidate in f["active_in_memory"].split(";")
        selected = candidate in f["selected"].split(";")
        assert active == selected
        pairs[selected] += 1
        if selected:
            use = consumption[trace(f)]
            match = [w for w in series if event(w) == event(use)]
            w, = match
            assert (w["weight_before"], w["weight_after"], w["modulation"]) == (
                "1", "0", "-1")
            negative[seed, event(use)].append((candidate, event(f), use))

assert pairs == {False: 14, True: 16}
assert len(negative) == 9
assert len({(seed, candidate) for (seed, _), group in negative.items()
            for candidate, _, _ in group}) == 6

positive = defaultdict(list)
for r in receipts:
    positive[episode(r)].append(r)

# Decode episode-level outcome from ordinary fires before modulation.
# B47: motors 6/7; exploration 2/3; feedback emitters 10–14.
# B511/C1: P(0) then Q(1) on even episodes or R(8) on odd ones.
def outcome(key):
    seed, ep = key
    ordered = sorted(fires[key], key=event)
    field = [r for r in ordered if 10 <= num(r, "neuron") <= 14]
    assert [num(r, "neuron") for r in field] == list(range(10, 15))
    before = [r for r in ordered if event(r) < event(field[0])]
    first = before[0]
    assert first["neuron"] == "0"
    stimulus, = [r for r in before if r["neuron"] == ("8" if ep % 2 else "1")]
    assert num(stimulus, "time") == num(first, "time") + 4
    explore = [r for r in before if r["neuron"] in {"2", "3"}]
    assert len(explore) <= 1
    if explore:
        assert num(explore[0], "neuron") == 2 + ((int(seed) + ep) & 1)
        assert event(explore[0]) > event(stimulus)
    early = [r["neuron"] for r in before if r["neuron"] in {"6", "7"}
             and event(r) < event(stimulus)]
    late = [r["neuron"] for r in before if r["neuron"] in {"6", "7"}
            and event(r) > event(stimulus)]
    if explore:
        assert all(event(r) > event(explore[0]) for r in before
                   if r["neuron"] in {"6", "7"} and event(r) > event(stimulus))
    target = "7" if bool(ep % 2) != bool(int(manifest[seed]["inverse"])) else "6"
    reason = ("early" if early else "double" if len(set(late)) > 1
              else "none" if not late else "wrong" if late[0] != target
              else "correct")
    to_motor = lambda seq: "".join("A" if n == "6" else "B" for n in seq) or "-"
    return "A" if target == "6" else "B", to_motor(early), to_motor(late), bool(explore), reason


receipt_events = {episode(group[0][2]) for group in negative.values()}
assert len(receipt_events) == 8
assert len(positive) == 16
assert not positive.keys() & receipt_events
assert sum(len(group) for group in positive.values()) == 72
assert sorted((id_, birth) for id_, birth, _ in negative["2720320", 612]) == [
    ("51", 570), ("51", 597)]

assert not any(row["weight_before"] == "1" for row in rows(
    "fresh-modulation-audit/c2-fresh-positive-candidates.csv"))

output = csv.writer(sys.stdout, lineterminator="\n")
output.writerow(("seed", "episode_zero_based", "local_polarity",
                 "target", "early_motor_fires", "later_motor_fires",
                 "explored", "outcome_reason", "unique_receipts",
                 "selected_weight_one_traces"))
for polarity in (1, -1):
    for key in sorted(positive if polarity == 1 else receipt_events):
        target, early, later, explored, reason = outcome(key)
        assert reason == ("correct" if polarity == 1 else "early")
        if polarity == 1:
            count = len({event(row) for row in positive[key]})
            selected = 0  # Verified by the complete positive-candidate audit (054).
        else:
            groups = [group for group in negative.values() if episode(group[0][2]) == key]
            count, selected = len(groups), sum(map(len, groups))
        output.writerow((*key, polarity, target, early, later, int(explored),
                         reason, count, selected))
