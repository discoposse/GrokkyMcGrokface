#!/usr/bin/env bash
# Builds and runs the firmware unit tests on this computer (needs g++ or clang++).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
cxx=${CXX:-$(command -v g++ || command -v clang++)}
"$cxx" -std=c++17 -Wall -o /tmp/grokface_timing_test "$here/timing_test.cpp" && /tmp/grokface_timing_test
"$cxx" -std=c++17 -Wall -o /tmp/grokface_buzz_test "$here/buzz_test.cpp" && /tmp/grokface_buzz_test
