"""Audit episode-end evidence without interpreting it as an internal event trace."""
import csv
import sys
from pathlib import Path


def load(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


root = Path(sys.argv[1])
registered = load(root / "manifest.csv")
growth = load(root / "prospective-connections.csv")
seeds = {r["seed"] for r in registered}
assert len(seeds) == 16 and {r["seed"] for r in growth} == seeds
assert len(growth) == len({(r["seed"], r["synapse"]) for r in growth}) == 215
output = csv.writer(sys.stdout, lineterminator="\n")
output.writerow(("seed", "grown", "observed_weight1", "observed_threshold2",
                 "lost_weight1_at_final", "final_weight1"))
for r in registered:
    group = [a for a in growth if a["seed"] == r["seed"]]
    weak = [a for a in group if int(a["first_weight_one_episode"]) >= 0]
    output.writerow((r["seed"], len(group), len(weak),
                     sum(int(a["first_threshold_episode"]) >= 0 for a in group),
                     sum(int(a["final_weight"]) == 0 for a in weak),
                     sum(int(a["final_weight"]) == 1 for a in group)))
