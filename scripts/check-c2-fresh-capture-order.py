"""Join the four C.2 formation windows through their first positive receipt."""
import csv
from pathlib import Path

c2 = Path(__file__).resolve().parents[1] / "research/results/c2"


def read(path):
    with (c2 / path).open(newline="") as stream:
        return list(csv.DictReader(stream))


def n(row):
    return int(row["event_index"])


def generation(row):
    return row["seed"], row["receiver"], row["generation"]


phases = read("fresh-phase-audit/c2-fresh-phase-events.csv")
formations = read("fresh-trace-formation-audit/c2-fresh-trace-formations.csv")
snapshots = read("fresh-trace-audit/c2-fresh-trace-snapshots.csv")
births = {generation(r): r for r in formations}
expected = {
    ("2720320", "51"): (528, 531, 550),
    ("2740320", "48"): (212, 216, 230),
    ("2745323", "48"): (212, 216, 229),
    ("2745323", "49"): (439, 443, 462),
}
observed = {}
for receipt in snapshots:
    if not receipt["generation"]:
        continue
    birth = births[generation(receipt)]
    between = [r for r in phases if r["seed"] == receipt["seed"]
               and n(birth) < n(r) < n(receipt)]
    arrivals = [r for r in between if r["kind"] == "impulse"
                and r["synapse"] == receipt["candidate"]]
    assert len(arrivals) == 1
    arrival, = arrivals
    assert receipt["time"] == birth["time"] == arrival["time"]
    assert receipt["receiver"] == birth["receiver"] == arrival["neuron"]
    assert not any(r["seed"] == receipt["seed"] and r["receiver"] == receipt["receiver"]
                   and n(birth) < n(r) < n(receipt) for r in formations)
    observed[receipt["seed"], receipt["candidate"]] = n(birth), n(arrival), n(receipt)
assert observed == expected
print("4/4: ordinary delivery after formation and before the first positive receipt.")

