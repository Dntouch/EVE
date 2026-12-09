"""Check that the 047 phase-1 mask reached the intended input, not a proxy."""
import csv
import sys
from collections import defaultdict
from pathlib import Path


def load(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def check(results, archive):
    old = load(archive / "trace.csv")
    trace = load(results / "c2-matched-motor.csv")
    assert [r for r in trace if int(r["world"]) < 6] == old
    planned = {(r["seed"], r["candidate"]): r for r in load(archive / "summary.csv")}
    assert len(planned) == 6
    grouped = defaultdict(list)
    for r in trace:
        assert None not in r and None not in r.values() and r["feedback"] != "1", r
        grouped[r["seed"], r["candidate"], int(r["world"])].append(r)
    outcome = load(results / "c2-motor-mask-outcome.csv")
    outcomes = {(r["seed"], r["candidate"], int(r["world"])): r for r in outcome}
    expected = {(*k, w) for k in planned for w in range(8)}
    assert len(outcome) == len(expected) and set(outcomes) == set(grouped) == expected
    print("seed,candidate,masked_input,sham_margin,masked_margin,"
          "sham_response,masked_response,mask_explored,masked_action,correct_changed")
    for (seed, candidate), details in sorted(planned.items()):
        group = lambda w: grouped[seed, candidate, w]
        result = lambda w: outcomes[seed, candidate, w]
        def omit_world(rows):
            return [{k: v for k, v in r.items() if k != "world"} for r in rows]
        assert omit_world(group(2)) == omit_world(group(6))
        assert result(6)["sham_trace_verified"] == "1"
        assert omit_world([r for r in group(6) if r["episode_phase"] == "0"]) == omit_world(
            [r for r in group(7) if r["episode_phase"] == "0"])
        second = details["second_input"]
        def second_impulse(world):
            matches = [r for r in group(world) if r["kind"] == "input"
                       and r["episode_phase"] == "1" and r["synapse"] == second]
            assert len(matches) == 1
            return matches[0]
        sham, mask = second_impulse(6), second_impulse(7)
        assert [r["weight"] for r in (sham, mask)] == ["1", "0"]
        assert [r["membrane_before"] for r in (sham, mask)] == ["1", "1"]
        assert [r["threshold"] for r in (sham, mask)] == ["2", "2"]
        assert [r["refractory"] for r in (sham, mask)] == ["0", "0"]
        assert [r["batch_size"] for r in (sham, mask)] == ["1", "1"]
        assert [r["decision_membrane"] for r in (sham, mask)] == ["2", "1"]
        assert [r["fired"] for r in (sham, mask)] == ["1", "0"]
        a, b = result(6), result(7)
        def motors(w):
            return "".join(m.upper() for m in "ab" if w[f"response_{m}"] == "1")
        print(f'{seed},{candidate},{second},0,-1,{motors(a)},{motors(b)},'
              f'{b["explored"]},{b["action"]},{int(a["correct"] != b["correct"])}')
        assert motors(a) == details["phase1_motor_at_1"] and a["explored"] == "0"
        assert motors(b) == "" and b["explored"] == "1"
        assert (b["exploration_a"], b["exploration_b"], b["action"]) == ("1", "1", "double")
        assert a["correct"] == b["correct"]


if __name__ == "__main__":
    check(*(Path(x) for x in sys.argv[1:]))
