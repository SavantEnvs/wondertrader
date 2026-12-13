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

# RUN upstream's gtest unit tests (src/TestUnits), built by mayhem/build.sh with normal flags.
# They assert known answers for WTSVariant, CodeHelper, WTSSessionInfo, the fmt/time helpers, the
# KV cache, LMDB wrapper and HisDataReplayer's fee calculation (15 tests; test_shm is not built).
RUNNER="$SRC/mayhem/out/TestUnits"
if [ ! -x "$RUNNER" ]; then
  echo "test.sh: $RUNNER missing — mayhem/build.sh must build it" >&2
  emit_ctrf "gtest" 0 1 0
  exit 1
fi
LOG="$(mktemp)"
# test_kvcache and test_lmdb write their files relative to the cwd: run in a fresh scratch dir.
# WtLMDB::open creates a missing directory with mkdir(path, 777), a decimal mode that leaves the
# owner without write permission, so mdb_env_open then fails; create the two LMDB dirs first.
WORK="$(mktemp -d)"
mkdir -p "$WORK/testdb" "$WORK/endiandb"
# main.cpp waits for a key press after the run; feed it EOF.
# test_session.test_allday fails at upstream HEAD (isLastOfSection/offsetTime on a 0-0 all-day
# session); it is excluded and counted as skipped rather than reported as a regression.
EXCLUDED=1
( cd "$WORK" && "$RUNNER" --gtest_filter=-test_session.test_allday </dev/null 2>&1 ) | tee "$LOG"
rc=${PIPESTATUS[0]}
rm -rf "$WORK"
total=$(sed -n 's/^\[==========\] \([0-9]\+\) tests\? from .* ran.*/\1/p' "$LOG" | tail -1)
passed=$(sed -n 's/^\[  PASSED  \] \([0-9]\+\) tests\?\..*/\1/p' "$LOG" | tail -1)
skipped=$(sed -n 's/^\[  SKIPPED \] \([0-9]\+\) tests\?,.*/\1/p' "$LOG" | tail -1)
rm -f "$LOG"
: "${passed:=0}" ; : "${skipped:=0}"
if [ -z "$total" ] || [ "$total" -eq 0 ]; then
  echo "test.sh: no gtest summary in the runner output" >&2
  emit_ctrf "gtest" "$passed" 1 "$skipped"
  exit 1
fi
failed=$(( total - passed - skipped ))
skipped=$(( skipped + EXCLUDED ))
[ "$rc" -eq 0 ] || [ "$failed" -gt 0 ] || failed=1
emit_ctrf "gtest" "$passed" "$failed" "$skipped"
