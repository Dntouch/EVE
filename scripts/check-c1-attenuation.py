"""Summarize C.1 negative feedback, direct function and action separately."""
import csv
import gzip
import sys
from collections import Counter
from pathlib import Path


def rows(root, name):
    path = root / name
    if path.exists():
        with path.open(newline="") as stream:
            return list(csv.DictReader(stream))
    with gzip.open(str(path) + ".gz", "rt", newline="") as stream:
        return list(csv.DictReader(stream))


def key(row):
    return row["seed"], row.get("selected_synapse") or row.get("synapse", "")


def check(root, replay=None):
    files = ("eligibility-modulation-analysis.csv", "causal-matrix.csv",
             "direct-function-timeline.csv", "long-term-assessment.csv",
             "additional-probes/k1-partial-attenuation.csv")
    work = {name: rows(root, name) for name in files}
    feedback, matrix, timeline, endings, k1 = (work[n] for n in files)
    keys = {key(r) for r in endings}
    assert len(keys) == len(endings) == 38
    critical = [r for r in feedback if r["selected_candidate"] == "1"
                and r["weight_before"] == "2" and r["weight_after"] == "1"]
    assert {key(r) for r in critical} == keys and len(critical) == len(keys)
    assert all(r["modulation"] == "-1" and r["episode"] == "16"
               and r["mechanism"] == "eligibility_modulation"
               and r["candidate"] in r["candidates"].split(";")
               and int(r["eligibility_created_at"]) <= int(r["time"])
               < int(r["eligibility_expires_at"]) for r in critical)
    indexed = {(key(r), r["variant"]): r for r in matrix}
    for k in keys:
        for world, weight, direct in (("W0", "1", "0"), ("W1", "2", "1"),
                                      ("W2", "1", "0"), ("W4", "2", "1")):
            r = indexed[k, world]
            assert (r["weight_before"], r["weight_after"],
                    r["target_fired_before"], r["target_fired_after"]) == (
                        "2", weight, "1", direct)
        natural, identity = indexed[k, "W0"], indexed[k, "W2"]
        assert {k: v for k, v in natural.items() if k not in ("variant", "intervention")} == {
            k: v for k, v in identity.items() if k not in ("variant", "intervention")}
    assert all(r["natural_target_function_256"] == r["omitted_target_function_256"] == "0"
               for r in endings)
    first_loss = {}
    for r in timeline:
        if r["variant"] == "W1_critical_write_omitted" and r["direct_functional"] == "0":
            k = key(r)
            first_loss[k] = min(first_loss.get(k, 257), int(r["experience"]))
    assert first_loss == dict.fromkeys(keys, 3)
    k1_index = {(key(r), r["variant"]): r for r in k1}
    def outcome(r):
        return r["action"], r["correct"], r["next_action"], r["next_correct"]
    assert all(outcome(k1_index[k, "K1.0"]) == outcome(k1_index[k, "K1.1"])
               for k in keys)
    directions = Counter(
        (int(r["omitted_repertoire_256"]) > int(r["natural_repertoire_256"])) -
        (int(r["omitted_repertoire_256"]) < int(r["natural_repertoire_256"]))
        for r in endings)
    print("C.1: 38 critical writes with negative feedback and live eligibility")
    print("C.1: W1 direct function survives step 1, first fails at step 3 in 38/38")
    print("C.1: W0 and W1 direct function at step 256: 0/38; K1 actions: 38/38 equal (2 vs 1)")
    print("C.1: final repertoire with W1 vs W0 (larger / equal / smaller): "
          f"{directions[1]} / {directions[0]} / {directions[-1]}")
    if replay:
        sample = {key(r) for r in rows(replay, "long-term-assessment.csv")}
        assert sample and sample <= keys
        def per_case(records):
            grouped = {}
            for r in records:
                if key(r) in sample:
                    grouped.setdefault(key(r), []).append(r)
            return grouped

        # The archive combines shards in a different global order. Preserve
        # row order within each case (including repeated and timed records).
        for name in files:
            assert per_case(work[name]) == per_case(rows(replay, name)), name
        print(f"C.1: {len(sample)} replay cases match all five reference tables")


if __name__ == "__main__":
    check(*(Path(x) for x in sys.argv[1:]))
