#!/usr/bin/env python3
"""Compare pre-feedback W0, W1, W2 fire times without inferring route causality."""
import csv
import sys
from collections import Counter
from pathlib import Path


def times(row, variant, field):
    return tuple(int(t) for t in row[f"{variant}_{field}"].split(";") if t)


def summarize(timing_path, audit_path):
    with timing_path.open(newline="") as stream:
        timing = list(csv.DictReader(stream))
    with audit_path.open(newline="") as stream:
        audit = list(csv.DictReader(stream))
    identity_fields = ("phase", "task", "assignment", "seed", "candidate")

    def index(rows):
        result = {tuple(r[f] for f in identity_fields): r for r in rows}
        if len(result) != len(rows):
            raise ValueError("duplicate trial key")
        return result

    audited = index(audit)
    traced = index(timing)
    if traced.keys() != audited.keys():
        raise ValueError("timing coverage differs from C.2 audit")
    outcomes = Counter()
    for key, row in traced.items():
        w0, w1, w2 = (tuple(times(row, v, f) for f in ("receiver", "motor_a", "motor_b"))
                      for v in ("w0", "w1", "w2"))
        if w0 != w2:
            raise ValueError(f"W0/W2 identity failed: {key}")
        changed = row["behavior_changed"]
        if changed != audited[key]["behavior_causal"]:
            raise ValueError(f"action endpoint does not match audit: {key}")
        # C.2's episode-level receiver flag includes feedback, so keep it
        # separate from the pre-feedback timestamps.
        episode_receiver_changed = int(audited[key]["receiver_causal"])
        at = int(row["decision_time"])
        if at not in w0[0]:
            raise ValueError(f"selected decision not observed in W0: {key}")
        if w1[0] == w0[0]:
            receiver = "identical"
        elif at in w1[0]:
            receiver = "same_decision_time_other_changes"
        elif any(t > at for t in w1[0]):
            receiver = "decision_missing_later_fire"
        elif w1[0]:
            receiver = "decision_missing_only_earlier_fire"
        else:
            receiver = "no_receiver_fire"
        motor_time_changed = int(w0[1:] != w1[1:])
        earlier_impulse = int(int(row["earlier_candidate_impulses"]) != 0)
        outcomes[changed, receiver, motor_time_changed, earlier_impulse, episode_receiver_changed] += 1
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(("behavior_changed", "receiver_trace", "motor_time_changed",
                     "earlier_candidate_impulse", "episode_receiver_changed", "count"))
    for key, count in sorted(outcomes.items()):
        writer.writerow((*key, count))


if __name__ == "__main__":
    summarize(*map(Path, sys.argv[1:]))
