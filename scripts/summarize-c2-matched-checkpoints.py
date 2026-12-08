"""Validate the matched diagnostic and keep original/replacement strata apart."""
import csv
import gzip
import sys
from collections import Counter, defaultdict
from pathlib import Path


def records(path):
    path = Path(path)
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", newline="") as stream:
        return list(csv.DictReader(stream))


def evaluate(rows):
    groups = defaultdict(dict)
    for r in rows:
        assert None not in r and None not in r.values(), "malformed output record"
        key = tuple(r[k] for k in (
            "population", "phase", "task", "assignment", "neurons", "seed",
            "original_synapse", "trajectory", "experience", "candidate", "candidate_kind"))
        assert r["world"] not in groups[key], f"duplicate world: {key}"
        groups[key][r["world"]] = r
    summary = defaultdict(Counter)
    all_states, eligible_states = defaultdict(set), defaultdict(set)
    for key, worlds in groups.items():
        trajectory, experience, _, kind = key[-4:]
        stratum = (trajectory, int(experience), kind)
        a = summary[stratum]
        state = key[:-2]
        all_states[stratum].add(state)
        a["considered"] += 1
        if set(worlds) == {"ineligible"}:
            assert worlds["ineligible"]["eligible"] == "0"
            continue
        required = ("baseline", "sham_2", "attenuate_1", "ablate_0")
        extra = {"alternatives_0", "attenuate_1_alternatives_0"}
        expected = set(required) | (extra if int(experience) == 128 and
            int(worlds["baseline"]["isolated_alternatives_before"]) else set())
        assert set(worlds) == expected, f"missing control: {key}"
        base, sham, atten, ablated = (worlds[k] for k in required)
        assert all(r["weight"] == "2" and r["eligible"] == "1"
                   and r["direct_before"] == "1" and r["valid"] == "1"
                   for r in worlds.values())
        assert base["direct_after"] == "1"
        assert all(base[k] == sham[k] for k in base if k != "world")
        assert base["sham_trace_equal"] == "1"
        a["eligible"] += 1
        eligible_states[stratum].add(state)
        if extra <= set(worlds):
            a["joint_control_tested"] += 1
            single_alt = worlds["alternatives_0"]
            double = worlds["attenuate_1_alternatives_0"]
            a["joint_only_action_changed"] += (
                atten["action"] == single_alt["action"] == base["action"]
                and double["action"] != base["action"])
            a["joint_only_receiver_changed"] += (
                atten["receiver_active"] == single_alt["receiver_active"] == base["receiver_active"]
                and double["receiver_active"] != base["receiver_active"])
        for label, r in (("2_to_1", atten), ("2_to_0", ablated)):
            for name, result in {
                "direct_lost": r["direct_after"] == "0",
                "action_changed": r["action"] != base["action"],
                "correctness_changed": r["correct"] != base["correct"],
                "receiver_changed": r["receiver_active"] != base["receiver_active"],
                "active_alternative_count_changed":
                    r["active_functional_alternatives"] != base["active_functional_alternatives"],
                "isolated_alternative_set_changed": r["isolated_alternative_set_changed"] == "1",
            }.items():
                a[f"{label}_{name}"] += int(result)
    for stratum, a in summary.items():
        a["seed_states_considered"] = len(all_states[stratum])
        a["seed_states_with_eligible"] = len(eligible_states[stratum])
    return summary


if __name__ == "__main__":
    summary = evaluate(records(sys.argv[1]))
    assert summary, "no checkpoints to evaluate"
    names = ("seed_states_considered", "seed_states_with_eligible", "considered", "eligible", "joint_control_tested", "joint_only_action_changed",
             "joint_only_receiver_changed", *(
        f"{label}_{what}" for label in ("2_to_1", "2_to_0") for what in (
            "direct_lost", "action_changed", "correctness_changed", "receiver_changed",
            "active_alternative_count_changed", "isolated_alternative_set_changed")))
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(("trajectory", "experience", "candidate_kind", *names))
    for (trajectory, experience, kind), values in sorted(summary.items()):
        output.writerow((trajectory, experience, kind, *(values[n] for n in names)))
