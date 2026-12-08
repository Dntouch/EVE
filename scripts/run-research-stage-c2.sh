#!/usr/bin/env bash
set -euo pipefail

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
output_dir="${root_dir}/research/results/c2"
work_dir="$(mktemp -d)"
preflight_result="${work_dir}/structural-safety-preflight.csv"
trap 'rm -rf "${work_dir}"' EXIT

make -C "${root_dir}" _build/eve_research_stage_c2 _build/eve_tests \
    _build/eve_structural_safety_preflight

# Architecture decision 0037 remains an independent, uncompensated gate.
"${root_dir}/_build/eve_structural_safety_preflight" "${preflight_result}"
test "$(awk -F, 'NR>1 && $3 != 1 {failed++} END {print failed+0}' \
    "${preflight_result}")" -eq 0

test_log="${work_dir}/regression-tests.log"
"${root_dir}/_build/eve_tests" > "${test_log}"
test "$(tail -n 1 "${test_log}")" = "839/839 tests passed"

first_dir="${work_dir}/first"
repeat_dir="${work_dir}/repeat"
"${root_dir}/_build/eve_research_stage_c2" "${first_dir}" 8 both
"${root_dir}/_build/eve_research_stage_c2" "${repeat_dir}" 8 both

while IFS= read -r -d '' first; do
    name="$(basename "${first}")"
    [[ "${name}" == "resources.csv" ]] && continue
    cmp -s "${first}" "${repeat_dir}/${name}"
done < <(find "${first_dir}" -maxdepth 1 -type f -print0 | sort -z)

rm -rf "${output_dir}"
mkdir -p "${output_dir}"
cp "${first_dir}"/* "${output_dir}/"
cp "${preflight_result}" "${output_dir}/structural-safety-preflight.csv"
printf 'tests,passed\n839,839\n' > "${output_dir}/regression-tests.csv"
printf 'scope,exact_repeat\nC2_all_result_files_except_resources,1\n' \
    > "${output_dir}/determinism.csv"

printf 'C.2 research run complete: %s\n' "${output_dir}"
