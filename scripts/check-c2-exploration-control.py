"""Audit the fixed-state C.2 factorial and its exact no-op controls."""
import csv
import sys
from itertools import product


with open(sys.argv[1], newline="") as stream:
    rows = list(csv.DictReader(stream))
record = {(int(r["target"]), int(r["second"]), int(r["exploration_allowed"]),
           r["arm"]): r for r in rows}
assert len(rows) == len(record) == 36
assert set(record) == set(product((0, 1), (0, 1, 2), (0, 1),
                                  ("untouched", "sham", "mask")))

def values(row):
    return {k: v for k, v in row.items() if k != "arm"}

for target, weight, explore in product((0, 1), (0, 1, 2), (0, 1)):
    untouched, sham, mask = (record[target, weight, explore, arm]
                              for arm in ("untouched", "sham", "mask"))
    assert values(untouched) == values(sham)
    if weight == 0:
        assert values(mask) == values(sham)
    for r in (sham, mask):
        assert (r["applications"], r["before"], r["threshold"], r["refractory"],
                r["early_a"], r["early_b"]) == ("1", "1", "2", "0", "0", "0")
    assert (sham["applied"], sham["decision"]) == (str(weight), str(1 + weight))
    assert (mask["applied"], mask["decision"]) == ("0", "1")
    assert (mask["response_a"], mask["response_b"]) == ("0", "0")
    assert (sham["response_a"], sham["response_b"]) == (
        str(int(weight != 0 and target == 0)), str(int(weight != 0 and target == 1)))
    assert (sham["explored"], mask["explored"]) == (str(explore if weight == 0 else 0), str(explore))
    assert (mask["exploration_a"], mask["exploration_b"]) == (str(explore), "0")
    assert mask["correct"] == str(int(explore == 1 and target == 0))
print("36 arms; no-ops exact; early effect independent of exploration; later A only when enabled.")
