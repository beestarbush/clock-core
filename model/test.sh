#!/bin/sh
set -eu

here="$(cd "$(dirname "$0")" && pwd)"
build_dir="$(mktemp -d "${TMPDIR:-/tmp}/bee-clock-model.XXXXXX")"
cleanup() {
    rm -f "$build_dir/clock-model-tests"
    rmdir "$build_dir"
}
trap cleanup EXIT

"${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -Werror \
    -I"$here" \
    "$here/Applications.cpp" \
    "$here/Model.cpp" \
    "$here/tests/ModelTests.cpp" \
    -o "$build_dir/clock-model-tests"
"$build_dir/clock-model-tests"
