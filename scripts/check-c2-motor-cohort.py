"""Summarize paired motor outcomes without selecting on their score."""
import csv
import sys
from collections import Counter, defaultdict
from pathlib import Path


def check(path, manifest, controls):
    seeds, known = (set(p.read_text().split()) for p in (manifest, controls))
    groups = defaultdict(dict)
    with path.open(newline="") as stream:
        for r in csv.DictReader(stream):
            assert None not in r and None not in r.values(), r
            slot = groups[r["seed"], r["target"]]
            assert r["arm"] not in slot, r
            slot[r["arm"]] = r
    assert set(groups) == {(s, t) for s in seeds for t in ("0", "1")}
    counts = defaultdict(Counter)
    reproduced = set()
    for (seed, _), w in groups.items():
        cohort = "known" if seed in known else "other"
        c = counts[cohort]
        c["targets"] += 1
        if set(w) == {"ineligible"}:
            continue
        assert set(w) == {"baseline2", "weight1", "sham1", "mask1"}
        c["eligible"] += 1
        sham, mask = w["sham1"], w["mask1"]
        assert {k: v for k, v in sham.items() if k != "arm"} == {
            k: v for k, v in w["weight1"].items() if k != "arm"}
        if (sham["applications"], mask["applications"]) != ("1", "1"):
            c["delivery_not_unique"] += 1
            continue
        assert sham["applied"] == "1" and mask["applied"] == "0"
        assert sham["threshold"] == mask["threshold"]
        assert tuple(sham[k] for k in ("early_a", "early_b")) == tuple(
            mask[k] for k in ("early_a", "early_b"))
        c["verified"] += 1
        response = lambda r: int(r["response_a"]) + int(r["response_b"])
        before, after = response(sham), response(mask)
        c["sham_no_response"] += before == 0
        c["no_response_added"] += before == 0 and after > 0
        c["sham_single_response"] += before == 1
        c["timing_changed"] += (sham["response_a"], sham["response_b"]) != (
            mask["response_a"], mask["response_b"])
        timing_pattern = (before == 1 and after == 0 and sham["explored"] == "0"
                          and mask["explored"] == "1" and mask["exploration_a"] == "1"
                          and mask["exploration_b"] == "1")
        c["timing_pattern_048"] += timing_pattern
        c["sham_correct"] += sham["correct"] == "1"
        c["mask_correct"] += mask["correct"] == "1"
        c["score_changed"] += sham["correct"] != mask["correct"]
        if timing_pattern and seed in known:
            reproduced.add(seed)
    assert reproduced == known
    fields = ("targets", "eligible", "delivery_not_unique", "verified", "sham_no_response",
              "no_response_added", "sham_single_response", "timing_changed", "timing_pattern_048",
              "sham_correct", "mask_correct", "score_changed")
    print("cohort," + ",".join(fields))
    for k in ("known", "other"):
        print(k + "," + ",".join(str(counts[k][f]) for f in fields))


if __name__ == "__main__":
    check(*(Path(x) for x in sys.argv[1:]))
