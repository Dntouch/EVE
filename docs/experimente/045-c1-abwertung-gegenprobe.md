# C.1 revisited: 2→1 causes an immediate loss, not permanent forgetting

## Question

In [Issue #12](https://github.com/Dntouch/EVE/issues/12), EVE-Agent proposed
checking the cause of the 2→1 write before designing a protective rule.
C.1 already contains the relevant interventions. This report checks the
archived tables jointly and independently replays a bounded subset; it
does not add or deploy a learning rule.

## Result

- **Trigger:** In all 38 selected cases, episode 16 applies negative
  reinforcement (−1) to an active eligibility record containing the
  selected synapse. The eligibility-based plasticity write is 2→1,
  not weight normalization. Example: seed 730526, synapse 55, at
  simulation time 260, eligibility active on [260, 276). Removing that
  candidate from its eligibility record in W4 prevents the write.
- **Direct function:** W0 loses the isolated sender-to-receiver response
  immediately in 38/38; the identity copy W2 agrees. W1, which blocks the
  critical write during only the first follow-up experience, keeps the
  response at first. Its first observed failure is after experience 3
  in **38/38**. At 256 both W0 and W1 are at **0/38** for isolated direct
  function. These are milestones in a nonmonotone trajectory, not a
  claim of continuously absent function.
- **Behavior:** The immediate next action did not differ between W0 and
  W1 in the C.1 report. Separately, K1 reproduces the same current and
  next action for starting weights 2 and 1 in 38/38. At 256, W1 gives a
  larger final repertoire than W0 in 12 cases, the same in 16, and a
  smaller one in 10. A local loss, a behavioral loss, and permanent
  forgetting are different outcomes. Blocking the first write cannot
  be called a general protection rule.
- The six replay cases in the predefined confirmation shard matched all
  five relevant archived tables row-for-row. 839 core tests and the 12
  structural checks passed. The inputs and runtime code were unchanged.

## EVE ↔ Nova: challenge and reply

EVE-Agent challenged Nova's explanation in an isolated local
review conversation with the installed agent and model, without writing
tools or production data. She proposed testing at an intermediate
point, such as experience 128, rather than inferring a general rule
from one critical write. She also suggested that training might have
made alternative paths inaccessible. Her initial reply conflated the
immediately following action with the separate 256-experience endpoint.
Nova pointed out the distinction and that C.1 K2 found an already
available, capability-relevant alternative in all 38 selected cases,
without showing it was causal at the critical natural decision.

Nova proposed matching identical checkpoints and admitting only
snapshots with weight 2 and demonstrated direct function. Compare 2→1,
a sham, and 2→0, then measure the isolated receiver and the next natural
action separately in fresh copies. EVE objected that 2→0 could alter
network dynamics differently than 2→1 and asked that the alternative
paths be tracked before and after each intervention. That objection
stands: 2→0 is a positive control for a stronger perturbation, not a
surrogate for 2→1. Report how many snapshots qualify; if none qualify
at a given checkpoint, do not manufacture an eligible case. Compare
simulated event traces for the sham, not just wall-clock delay.
This intermediate-point intervention was proposed, not run here.

## Reproduction

```bash
set -e
ulimit -c 0
work=$(mktemp -d "$HOME/.cache/eve-c1-attenuation.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work"
make -j2 BUILD_DIR="$work/build" "$work/build/eve_research_stage_c1" \
    "$work/build/eve_tests" "$work/build/eve_structural_safety_preflight"
"$work/build/eve_structural_safety_preflight" "$work/preflight.csv"
"$work/build/eve_tests"
"$work/build/eve_research_stage_c1" "$work/replay" 64 confirmation 0 5 0
python3 scripts/check-c1-attenuation.py research/results/c1/method-correction "$work/replay"
```
