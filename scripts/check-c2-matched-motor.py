"""Validate the traced decision-path hypothesis on the six cases from 046."""
import csv
import gzip
import sys
from collections import defaultdict
from pathlib import Path


def cases(path):
    worlds = defaultdict(dict)
    with gzip.open(path, "rt", newline="") as stream:
        for r in csv.DictReader(stream):
            if (r["trajectory"], r["experience"], r["candidate_kind"], r["eligible"]) == (
                "W1", "128", "other_input", "1"
            ):
                worlds[r["seed"], r["candidate"]][r["world"]] = r["action"]
    return {k for k, w in worlds.items()
            if w["baseline"] != w["attenuate_1"] and w["baseline"] == w["ablate_0"]}


def check(trace, archive):
    rows = defaultdict(lambda: defaultdict(list))
    with trace.open(newline="") as stream:
        for r in csv.DictReader(stream):
            assert None not in r and None not in r.values(), r
            assert r["feedback"] != "1", r
            rows[r["seed"], r["candidate"]][int(r.pop("world"))].append(r)
    assert set(rows) == cases(archive) and len(rows) == 6
    print("seed,candidate,second_input,second_input_at_2_1_0,"
          "phase1_motor_at_1,phase2_motors_at_2_0")
    for (seed, candidate), w in sorted(rows.items()):
        assert w[0] == w[1], seed
        first = [next(r for r in w[v] if r["kind"] == "input"
                      and r["synapse"] == candidate and r["episode_phase"] == "0")
                 for v in (0, 2, 3)]
        assert [int(r["weight"]) for r in first] == [2, 1, 0]
        receiver = first[0]["neuron"]
        assert all(r["neuron"] == receiver for r in first)
        assert [r["fired"] for r in first] == ["1", "0", "0"]
        fires1 = [r for r in w[2] if r["kind"] in ("fire_A", "fire_B")
                  and r["episode_phase"] == "1"]
        assert len(fires1) == 1
        assert all(not [r for r in w[v] if r["kind"] in ("fire_A", "fire_B")
                        and r["episode_phase"] == "1"] for v in (0, 3))
        second = next(r for r in w[2] if r["neuron"] == receiver
                      and r["kind"] == "input" and r["episode_phase"] == "1"
                      and r["fired"] == "1")
        matched = [next(r for r in w[v] if r["kind"] == "input"
                        and r["synapse"] == second["synapse"] and r["episode_phase"] == "1")
                   for v in (0, 2, 3)]
        assert [tuple(int(r[name]) for name in
                      ("membrane_before", "weight", "decision_membrane", "threshold"))
                for r in matched] == [(0, 1, 1, 2), (1, 1, 2, 2), (0, 1, 1, 2)]
        relay = next(r for r in w[2] if r["kind"] == "fire_receiver"
                     and r["episode_phase"] == "1")
        motor = fires1[0]
        direct = next(r for r in w[2] if r["neuron"] == motor["neuron"]
                      and r["kind"] == "input" and r["sender"] == receiver
                      and r["episode_phase"] == "1" and r["fired"] == "1")
        assert int(second["event"]) < int(relay["event"]) < int(direct["event"]) < int(motor["event"])
        assert all({r["kind"][-1] for r in w[v] if r["kind"] in ("fire_A", "fire_B")
                    and r["episode_phase"] == "2"} == {"A", "B"} for v in (0, 3))
        assert not any(r["episode_phase"] == "2" for r in w[2])
        print(f'{seed},{candidate},{second["synapse"]},1;2;1,{motor["kind"][-1]},A+B;A+B')


if __name__ == "__main__":
    check(*(Path(x) for x in sys.argv[1:]))
