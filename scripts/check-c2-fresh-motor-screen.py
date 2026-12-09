"""Audit coverage of the predeclared 16 seeds and separate missing checkpoints."""
import csv
import sys
from pathlib import Path


def rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def check(result, manifest):
    registered = rows(manifest)
    seeds = [r["seed"] for r in registered]
    assert len(set(seeds)) == len(seeds) == 16
    for r in registered:
        assert int(r["seed"]) == (2700000 + 10000 * int(r["task_index"])
                                 + 5000 * int(r["inverse"])
                                 + 10 * int(r["neurons"]) + int(r["sample"]))
    prospective = rows(result / "prospective-connections.csv")
    assert {r["seed"] for r in prospective} == set(seeds)
    assert len({(r["seed"], r["synapse"]) for r in prospective}) == len(prospective)
    screen = result / "c2-fresh-motor-screen.csv"
    if not screen.is_file():  # compact published archive
        screen = result / "screen.csv"
    candidates = rows(screen)
    assert {r["seed"] for r in candidates} <= set(seeds)
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(("seed", "grown", "threshold_at_episode16", "w1_checkpoint", "pairs_screened"))
    for seed in seeds:
        growth = [r for r in prospective if r["seed"] == seed]
        pairs = [r for r in candidates if r["seed"] == seed]
        output.writerow((seed, len(growth), sum(int(r["final_weight"]) >= 2 for r in growth),
                         int(bool(pairs)), len(pairs)))


if __name__ == "__main__":
    check(*(Path(x) for x in sys.argv[1:]))
