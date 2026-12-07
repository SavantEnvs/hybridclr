#!/usr/bin/env bash
#
# mayhem/build.sh — build hybridclr's metadata-image fuzz harnesses and the test program.
#
# hybridclr has no build system of its own: Unity copies it into libil2cpp/ and the Editor compiles
# it with the generated runtime. Its raw image layer (RawImage / RawImageBase / PDBImage) needs only
# the libil2cpp headers, which the Dockerfile caches from il2cpp_plus (the hybridclr authors' Unity
# 2022 libil2cpp) under /opt/toolchains/deps, plus small shims in mayhem/shim for what Unity ships
# privately (baselib, the Editor-generated UnityVersion header, sparsehash config).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${IL2CPP_PLUS:=/opt/toolchains/deps/il2cpp_plus-051744b/src}"
: "${SPARSEHASH:=/opt/toolchains/deps/sparsehash-2.0.4/src}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
SHIM="$SRC/mayhem/shim"
INC=(-I"$SRC" -I"$SHIM" -I"$SHIM/baselib" -I"$SHIM/sparsehash" -I"$SHIM/anchor/dir"
     -I"$SPARSEHASH/src" -I"$IL2CPP_PLUS/libil2cpp")
CXXSTD=(-std=c++17 -w)
# The hybridclr sources the harnesses reach (the image parsers) and the libil2cpp allocator they use.
LIBSRC=(hybridclr/CommonDef.cpp hybridclr/metadata/RawImageBase.cpp hybridclr/metadata/RawImage.cpp
        hybridclr/metadata/PDBImage.cpp "$IL2CPP_PLUS/libil2cpp/utils/Memory.cpp"
        mayhem/harnesses/runtime_stubs.cpp)

OUT="$SRC/mayhem/out"            # gitignored (mayhem/.gitignore)
mkdir -p "$OUT/fuzz" "$OUT/standalone" "$OUT/test" "$SRC/mayhem/bin"

# compile <objdir> <flags...> -- <sources...>
compile() {
  local dir="$1"; shift
  local flags=()
  while [ "$1" != "--" ]; do flags+=("$1"); shift; done; shift
  local pids=() s o
  for s in "$@"; do
    o="$dir/$(basename "${s%.*}").o"
    $CXX "${CXXSTD[@]}" "${flags[@]}" "${INC[@]}" -c "$s" -o "$o" &
    pids+=($!)
    if [ "${#pids[@]}" -ge "$MAYHEM_JOBS" ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
  done
  for p in "${pids[@]}"; do wait "$p"; done
}

# 1) The project, instrumented: sanitizers + DWARF 3, plus SanCov for the libFuzzer build.
#    UBSan's `alignment` check is relaxed (only when sanitizers are on): the metadata structs
#    (TableStreamHeader, PEHeader...) are read by casting a pointer into the image, and ECMA-335 only
#    4-aligns streams, so the uint64_t `valid` mask of every real assembly is a misaligned load
#    (RawImageBase.cpp LoadTables) — reported on every input, and harmless on x86-64 and arm64.
FUZZ_FLAGS=($SANITIZER_FLAGS $DEBUG_FLAGS)
[ -z "$SANITIZER_FLAGS" ] || FUZZ_FLAGS+=(-fno-sanitize=alignment)
compile "$OUT/fuzz" "${FUZZ_FLAGS[@]}" -fsanitize=fuzzer-no-link -- "${LIBSRC[@]}"
compile "$OUT/standalone" "${FUZZ_FLAGS[@]}" -- "${LIBSRC[@]}"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 2) Each harness twice: libFuzzer binary, and the run-once standalone reproducer.
for h in fuzz_rawimage fuzz_pdbimage; do
  $CXX "${CXXSTD[@]}" "${FUZZ_FLAGS[@]}" $LIB_FUZZING_ENGINE "${INC[@]}" -I"$SRC/mayhem/harnesses" \
    "mayhem/harnesses/$h.cpp" "$OUT"/fuzz/*.o "$OUT/lsan_off.o" -lpthread -o "$SRC/mayhem/bin/$h"
  $CXX "${CXXSTD[@]}" "${FUZZ_FLAGS[@]}" "${INC[@]}" -I"$SRC/mayhem/harnesses" \
    "mayhem/harnesses/$h.cpp" "$OUT/standalone_main.o" "$OUT"/standalone/*.o "$OUT/lsan_off.o" -lpthread \
    -o "$SRC/mayhem/bin/$h-standalone"
done

# 3) The functional test program, with normal flags (no sanitizers): loads the committed .NET
#    assembly and portable PDB fixtures and checks the decoded metadata against known values.
compile "$OUT/test" -O1 $COVERAGE_FLAGS -- "${LIBSRC[@]}"
$CXX "${CXXSTD[@]}" -O1 $COVERAGE_FLAGS "${INC[@]}" -I"$SRC/mayhem/harnesses" mayhem/tests/image_test.cpp \
  "$OUT"/test/*.o -lpthread -o "$OUT/image_test"
