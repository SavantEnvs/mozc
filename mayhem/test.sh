#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# mozc's own session scenario suite (data/test/session/scenario/*.txt, what upstream's
# session_handler_scenario_test runs): each script drives the IME engine with key events and
# asserts the resulting preedit / candidates / commit text via EXPECT_* commands.
# session_handler_main --test prints "[ PASSED ] <file>" only if every expectation held.
# --dictionary mock selects TestDataManager, the data set upstream's scenario test uses
# (TestDataEngineFactory in session_handler_scenario_test.cc); all scenarios run, none skipped.
# Upstream runs the 8 scenarios of kScenariosForExperimentParams with the mobile request set
# first (handler_->SetRequest(GetMobileRequest())); SET_MOBILE_REQUEST is the tool's same call
# (request_test_util::FillMobileRequest), so those run from a copy with that line prepended.
MOBILE_REQUEST=" mobile_apply_user_segment_history_rewriter mobile_delete_history mobile_preedit
  mobile_qwerty_transliteration_scenario mobile_revert_user_history_learning
  mobile_switch_composition_mode mobile_t13n_candidates mobile_zero_query"
MOBILE_REQUEST=" $(echo $MOBILE_REQUEST) "
BIN="$SRC/session_handler_main"
[ -x "$BIN" ] || { echo "missing $BIN (mayhem/build.sh should have built it)" >&2; emit_ctrf session-scenario 0 1; exit 1; }
cd "$SRC/src"
passed=0; failed=0; skipped=0
for s in data/test/session/scenario/*.txt; do
  prof=$(mktemp -d); mkdir "$prof/profile"; in=$s
  case "$MOBILE_REQUEST" in *" $(basename "$s" .txt) "*)
    in=$prof/$(basename "$s"); { printf 'SET_MOBILE_REQUEST\n'; cat "$s"; } > "$in";;
  esac
  out=$("$BIN" --test --dictionary mock --input "$in" --profile "$prof/profile" 2>/dev/null) || true
  rm -rf "$prof"
  if printf '%s\n' "$out" | grep -qxF "[ PASSED ] $in"; then
    passed=$((passed+1))
  else
    failed=$((failed+1)); echo "FAILED: $s"; printf '%s\n' "$out" | grep -A1 '^#' | head -6
  fi
done
cd "$SRC"
emit_ctrf session-scenario "$passed" "$failed" "$skipped"
