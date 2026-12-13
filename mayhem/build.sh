#!/usr/bin/env bash
#
# mayhem/build.sh — builds the wondertrader fuzz harnesses and the upstream gtest unit tests.
#
# Upstream's CMake (src/CMakeLists.txt) hardcodes prebuilt deps under /home/mydeps and builds ~50
# broker adapters linked against closed-source SDKs, so this compiles the libraries the harnesses
# reach directly from their sources: WTSUtils (config loader, vendored yaml-cpp + zstd), WTSTools
# (base data, hot rules, CSV reader, data factory, logger), WtDtHelper (the exported data-file
# C API) and WtDataStorage's backtest reader; the gtest suite also links WtBtCore and LMDB.
# Deps: boost + rapidjson from apt, spdlog 1.9.2 headers (upstream's documented version)
# cached in /opt/toolchains/deps by the Dockerfile. Objects go to mayhem/out (gitignored).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${SPDLOG_INC:=/opt/toolchains/deps/spdlog-1.9.2/src/include}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
OUT="$SRC/mayhem/out"
mkdir -p "$OUT/fuzz" "$OUT/test"

INCS="-I$SRC/src -I$SRC/src/WTSUtils/yamlcpp -I$SRC/mayhem/harnesses -I$SPDLOG_INC"
# -fsanitize=fuzzer-no-link only when a fuzzing engine is in use (SanCov on the project code).
FUZZ_NOLINK=""
case "$LIB_FUZZING_ENGINE" in *fuzzer*) FUZZ_NOLINK="-fsanitize=fuzzer-no-link" ;; esac
FCFLAGS="-O1 $SANITIZER_FLAGS $FUZZ_NOLINK $DEBUG_FLAGS -w"
FCXXFLAGS="$FCFLAGS -std=c++17 $INCS"

# compile <compiler+flags> <outdir> <sources...>: one object per source, in parallel.
compile() {
  local cc="$1" outdir="$2"; shift 2
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
    src="{}"; obj="'"$outdir"'/$(echo "${src#'"$SRC"'/}" | tr / _).o"
    '"$cc"' -c "$src" -o "$obj"'
}

# 1) the project libraries, instrumented (ASan+UBSan+SanCov, DWARF 3).
LIBSRCS_CXX=( "$SRC"/src/WTSUtils/yamlcpp/*.cpp "$SRC"/src/WTSTools/*.cpp )
# The two sources that parse JSON with rapidjson (apt rapidjson-dev 1.1.0).
LIBSRCS_RAPIDJSON=( "$SRC"/src/WTSUtils/WTSCfgLoader.cpp "$SRC"/src/WtDtHelper/WtDtHelper.cpp )
LIBSRCS_C=( "$SRC"/src/WTSUtils/zstdlib/*.c )
rm -f "$OUT"/fuzz/*.o "$OUT"/libwt_fuzz.a
compile "$CXX $FCXXFLAGS" "$OUT/fuzz" "${LIBSRCS_CXX[@]}"
# The vendored zstd (third-party, src/WTSUtils/zstdlib) does `NULL + 1` arithmetic in
# ZSTD_compress on every compression (zstd_compress.c:1326), which UBSan's pointer-overflow
# check halts on, so every successful .dsb write would abort. Only that one check is relaxed,
# only on the zstd sources; ASan and the rest of UBSan stay on and halting.
ZSTD_RELAX=""   # (also used for rapidjson below)
case "$SANITIZER_FLAGS" in *undefined*) ZSTD_RELAX="-fno-sanitize=pointer-overflow" ;; esac
compile "$CC $FCFLAGS $ZSTD_RELAX" "$OUT/fuzz" "${LIBSRCS_C[@]}"
# rapidjson 1.1.0's internal::Stack::Reserve computes `stackTop_ + sizeof(T)` while the stack is
# still NULL (rapidjson/internal/stack.h:117) on every parse; same one-check relaxation, only on
# the two sources that include rapidjson.
compile "$CXX $FCXXFLAGS $ZSTD_RELAX" "$OUT/fuzz" "${LIBSRCS_RAPIDJSON[@]}"
ar rcs "$OUT/libwt_fuzz.a" "$OUT"/fuzz/*.o

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
LIBS="$OUT/libwt_fuzz.a -lboost_filesystem -lpthread -ldl"

# WtDataStorage's backtest reader (WtBtDtReader) and the file that holds its own proc_block_data
# (WtDataReader.cpp, which also includes rapidjson). Kept out of libwt_fuzz.a and linked as objects
# into fuzz_btdtreader only, because WtDtHelper.cpp defines a proc_block_data of the same name.
mkdir -p "$OUT/storage"; rm -f "$OUT"/storage/*.o
compile "$CXX $FCXXFLAGS $ZSTD_RELAX" "$OUT/storage" \
  "$SRC/src/WtDataStorage/WtBtDtReader.cpp" "$SRC/src/WtDataStorage/WtDataReader.cpp"

# 2) each harness twice: libFuzzer binary + run-once standalone reproducer.
HARNESSES="fuzz_cfg_json fuzz_cfg_yaml fuzz_dsb fuzz_resample_bars fuzz_btdtreader fuzz_csv_bars fuzz_basedata fuzz_hotmgr fuzz_codehelper"
for h in $HARNESSES; do
  EXTRA=""
  [ "$h" = fuzz_btdtreader ] && EXTRA="$(echo "$OUT"/storage/*.o)"
  $CXX $FCXXFLAGS -c "$SRC/mayhem/harnesses/$h.cpp" -o "$OUT/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" $EXTRA "$OUT/lsan_off.o" $LIBS -o "$SRC/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/$h.o" $EXTRA "$OUT/standalone_main.o" "$OUT/lsan_off.o" $LIBS -o "$SRC/$h-standalone"
done

# 3) upstream's gtest unit tests (src/TestUnits) with normal flags, in a separate object tree.
#    Upstream's CMakeLists globs every src/TestUnits/*.cpp and links WtBtCore, WTSTools, WTSUtils and
#    WtShareHelper; this builds all of them except test_shm.cpp, whose one test opens a hard-coded
#    Windows path (E:\deploy_uft\...) through WtShareHelper and cannot run here. test_object_pool.cpp
#    is compiled but its only TEST is commented out upstream. test_replayer_fee needs WtBtCore
#    (HisDataReplayer and its mockers), test_lmdb the bundled LMDB C sources.
TCXX="$CXX -O1 -std=c++17 -w $COVERAGE_FLAGS -I$SRC/src -I$SRC/src/WTSUtils/yamlcpp -I$SRC/src/TestUnits/gtest -I$SRC/src/TestUnits -I$SPDLOG_INC"
TCC="$CC -O1 -w $COVERAGE_FLAGS"
TESTSRCS=( "$SRC"/src/TestUnits/gtest/*.cc )
for f in "$SRC"/src/TestUnits/*.cpp; do
  [ "$(basename "$f")" = test_shm.cpp ] || TESTSRCS+=( "$f" )
done
TESTSRCS+=( "$SRC"/src/WtBtCore/*.cpp "$SRC"/src/WTSTools/*.cpp "$SRC"/src/WTSUtils/yamlcpp/*.cpp
            "$SRC"/src/WTSUtils/WTSCfgLoader.cpp )
rm -f "$OUT"/test/*.o
compile "$TCXX" "$OUT/test" "${TESTSRCS[@]}"
compile "$TCC" "$OUT/test" "$SRC"/src/WTSUtils/zstdlib/*.c "$SRC"/src/WTSUtils/lmdb/*.c
$CXX $COVERAGE_FLAGS "$OUT"/test/*.o -lboost_filesystem -lpthread -ldl -o "$OUT/TestUnits"
echo "build.sh: done"
