#!/usr/bin/env bash
# mayhem/build.sh — build mozc's fuzz harnesses (ASan+UBSan+libFuzzer) and the functional
# test runner (normal flags). Re-runnable and air-gapped on re-run: Bazel resolves every
# external repository from the in-image repository cache / output base under
# /opt/toolchains/bazel, and the module lockfile is restored from there.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${BAZEL_ROOT:=/opt/toolchains/bazel}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC/src"

# The module lockfile is gitignored upstream; keep a copy in the in-image cache so a
# `git clean -ffdX`-ed, offline re-run resolves modules without the registry.
if [ ! -f MODULE.bazel.lock ] && [ -f "$BAZEL_ROOT/MODULE.bazel.lock" ]; then
  cp "$BAZEL_ROOT/MODULE.bazel.lock" MODULE.bazel.lock
fi

# Harness package (the Bazel workspace is src/, the layer lives in mayhem/).
mkdir -p mayhem_fuzz
cp -f "$SRC"/mayhem/fuzz/* mayhem_fuzz/
cp -f "$SRC"/mayhem/lsan_off.cc mayhem_fuzz/lsan_off.cc
cp -f "$STANDALONE_FUZZ_MAIN" mayhem_fuzz/standalone_main.c

BAZEL=(bazel --output_user_root="$BAZEL_ROOT/root" --max_idle_secs=30)
COMMON=(
  --config=oss_linux
  --strip=never
  --symlink_prefix=/
  --repository_cache="$BAZEL_ROOT/repo-cache"
  --spawn_strategy=local
  --check_visibility=false
  --repo_env=CC="$CC" --repo_env=CXX="$CXX"
  --jobs="$MAYHEM_JOBS"
  --noshow_progress
)

# 1) Functional test runner with the project's normal flags: -c dbg, the mode upstream CI tests
#    in (.github/workflows/linux.yaml), so DCHECKs are live in the oracle too.
TEST=(--compilation_mode=dbg)
"${BAZEL[@]}" build "${COMMON[@]}" "${TEST[@]}" ${COVERAGE_FLAGS:+$(for f in $COVERAGE_FLAGS; do printf -- '--copt=%s --linkopt=%s ' "$f" "$f"; done)} \
  //session:session_handler_main
EXECROOT=$("${BAZEL[@]}" info "${COMMON[@]}" execution_root 2>/dev/null)
OUT_TEST=$EXECROOT/$("${BAZEL[@]}" cquery "${COMMON[@]}" "${TEST[@]}" --output=files //session:session_handler_main 2>/dev/null)
install -m 755 "$OUT_TEST" "$SRC/session_handler_main"

# 2) Fuzz harnesses: whole project instrumented with SanitizerCoverage + the sanitizers,
#    in a separate output tree (platform_suffix) so the two builds don't evict each other.
#    opt mode for speed, but the auto-configured toolchain adds -DNDEBUG there: -UNDEBUG (a
#    --copt, so it comes after the toolchain's flags) keeps mozc's DCHECKs and debug-only
#    branches compiled in.
FUZZ=(--platform_suffix=fuzz --compilation_mode=opt --copt=-UNDEBUG --copt=-fsanitize=fuzzer-no-link --linkopt=-fsanitize-link-c++-runtime)
for f in $SANITIZER_FLAGS $DEBUG_FLAGS; do FUZZ+=("--copt=$f"); done
for f in $SANITIZER_FLAGS; do FUZZ+=("--linkopt=$f"); done
TARGETS=(session_interpreter_fuzzer user_dictionary_importer_fuzzer composer_table_fuzzer keymap_fuzzer lru_storage_fuzzer user_dictionary_fuzzer user_history_fuzzer)
LABELS=()
for t in "${TARGETS[@]}"; do LABELS+=("//mayhem_fuzz:$t" "//mayhem_fuzz:$t-standalone"); done
"${BAZEL[@]}" build "${COMMON[@]}" "${FUZZ[@]}" "${LABELS[@]}"
for l in "${LABELS[@]}"; do
  f=$EXECROOT/$("${BAZEL[@]}" cquery "${COMMON[@]}" "${FUZZ[@]}" --output=files "$l" 2>/dev/null)
  install -m 755 "$f" "$SRC/${l##*:}"
done

[ -f "$BAZEL_ROOT/MODULE.bazel.lock" ] || cp MODULE.bazel.lock "$BAZEL_ROOT/MODULE.bazel.lock"
echo "built: $SRC/session_handler_main ${TARGETS[*]/#/$SRC/}"
