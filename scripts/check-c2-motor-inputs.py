import csv
import sys
from collections import defaultdict


def validate(impulse_path, timing_path):
    with open(impulse_path, newline="") as stream:
        groups = defaultdict(list)
        for row in csv.DictReader(stream):
            groups[int(row["seed"]), row.pop("world")].append(row)
    with open(timing_path, newline="") as stream:
        timing = {int(row["seed"]): row for row in csv.DictReader(stream)}

    seeds = (900008, 901008, 901014)
    worlds = ("W0", "W1", "W2")
    assert set(groups) == {(seed, world) for seed in seeds for world in worlds}
    for seed in seeds:
        assert groups[seed, "W0"] == groups[seed, "W2"], seed
        for world in worlds:
            batches = defaultdict(list)
            for row in groups[seed, world]:
                assert row["candidate"] == timing[seed]["candidate"]
                key = (row["target"], int(row["time"]),
                       int(row["event_index"]) - int(row["batch_position"]))
                batches[key].append(row)
            fired = defaultdict(list)
            for (target, time, _), batch in batches.items():
                assert [int(r["batch_position"]) for r in batch] == list(range(len(batch)))
                assert all(int(r["batch_size"]) == len(batch) for r in batch)
                assert {int(r["net_input"]) for r in batch} == {
                    sum(int(r["applied_weight"]) for r in batch)
                }
                assert len({r["fired"] for r in batch}) == 1
                if batch[0]["fired"] == "1":
                    fired[target].append(str(time))
            for target, suffix in (("candidate_receiver", "receiver"),
                                   ("motor_a", "motor_a"), ("motor_b", "motor_b")):
                assert ";".join(fired[target]) == timing[seed][f"{world.lower()}_{suffix}"]
        winner = "motor_a" if seed == 901014 else "motor_b"
        decisive = [r for r in groups[seed, "W1"]
                    if r["target"] == winner and r["fired"] == "1"]
        assert len(decisive) == 1, seed
        r = decisive[0]
        assert (r["batch_size"], r["applied_weight"], r["membrane_before"],
                r["threshold"], r["margin"], r["refractory"]) == ("1", "2", "0", "2", "0", "0")
        assert r["synapse"] == ("6" if seed == 901014 else "8")
    print("C.2 motor inputs: three matched W0/W2 controls, three W1 outcomes verified")


if __name__ == "__main__":
    validate(*sys.argv[1:])
