"""Verify the paired C.2 study against the original episode archive."""
import csv
import contextlib
import io
import runpy
from collections import Counter
from pathlib import Path

root = Path(__file__).resolve().parents[1]
c2 = root / "research/results/c2"
run = c2 / "balanced-explorer-schedule"


def rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


with contextlib.redirect_stdout(io.StringIO()):
    archive = runpy.run_path(str(root / "scripts/check-c2-fresh-feedback-outcomes.py"))
manifest = archive["manifest"]
training = {(r["seed"], r["arm"], int(r["episode"])): r
            for r in rows(run / "training.csv")}
probes = {(r["seed"], r["arm"], int(r["episodes_trained"]), r["cue"]): r
          for r in rows(run / "probes.csv")}
seeds = {(r["seed"], r["arm"]): r for r in rows(run / "seeds.csv")}
assert len(manifest) == 16 and len(training) == 512 and len(probes) == 192 and len(seeds) == 32


def motors(row, prefix):
    return {motor for motor in ("A", "B") if row[f"{prefix}_{motor.lower()}"] == "1"}


def cohort(seed):
    return "aligned" if int(seed) % 2 == int(manifest[seed]["inverse"]) else "opposed"


original_growth = archive["rows"]("fresh-cohort/prospective-connections.csv")
for seed in sorted(manifest):
    for episode in range(16):
        target, early, later, explored, status = archive["outcome"]((seed, episode))
        row = training[seed, "archive", episode]
        assert row["target"] == target
        assert motors(row, "early") == set(early) - {"-"}
        assert motors(row, "exploration" if explored else "response") == set(later) - {"-"}
        assert row["explored"] == str(int(explored))
        assert row["correct"] == str(int(status == "correct"))
        assert row["feedback"] == ("1" if status == "correct" else "-1")
    for start in range(0, 16, 4):
        for cue in (0, 1):
            assigned = {training[seed, "balanced", start + cue + offset]["assigned_explorer"]
                        for offset in (0, 2)}
            assert assigned == {"A", "B"}
    for cue in ("Q", "R"):
        lhs, rhs = [probes[seed, arm, 0, cue] for arm in ("archive", "balanced")]
        assert {k: v for k, v in lhs.items() if k != "arm"} == {
            k: v for k, v in rhs.items() if k != "arm"}
    grown = [r for r in original_growth if r["seed"] == seed]
    baseline = seeds[seed, "archive"]
    assert int(baseline["grown"]) == len(grown)
    assert int(baseline["ever_reached_one"]) == sum(int(r["first_weight_one_episode"]) >= 0 for r in grown)
    assert int(baseline["ever_reached_two"]) == sum(int(r["first_threshold_episode"]) >= 0 for r in grown)

print("group,arm,actual_explorers,target_side_explorers,training_correct,training_correct_unassisted,"
      "probe0_correct,probe8_correct,probe16_correct,grown,ever_reached_one,ever_reached_two")
for group in ("all", "aligned", "opposed"):
    chosen = [seed for seed in sorted(manifest) if group == "all" or cohort(seed) == group]
    for arm in ("archive", "balanced"):
        rr = [training[seed, arm, ep] for seed in chosen for ep in range(16)]
        output = [sum(r["explored"] == "1" for r in rr),
                  sum(r["explored"] == "1" and r["target"] == r["assigned_explorer"] for r in rr),
                  sum(r["correct"] == "1" for r in rr),
                  sum(r["correct"] == "1" and r["explored"] == "0" for r in rr)]
        for n in (0, 8, 16):
            output.append(sum(probes[seed, arm, n, cue]["correct"] == "1"
                              for seed in chosen for cue in ("Q", "R")))
        for key in ("grown", "ever_reached_one", "ever_reached_two"):
            output.append(sum(int(seeds[seed, arm][key]) for seed in chosen))
        print(group, arm, *output, sep=",")
    for n in (8, 16):
        pairs = Counter((probes[seed, "archive", n, cue]["correct"],
                         probes[seed, "balanced", n, cue]["correct"])
                        for seed in chosen for cue in ("Q", "R"))
        print(f"# {group} endpoint {n}: {dict(sorted(pairs.items()))}")
