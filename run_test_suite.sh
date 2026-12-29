#!/usr/bin/env bash
#
# Run the full trun self-test suite (trun testing itself).
#
# Usage:
#   ./run_test_suite.sh [build-dir]      # default build-dir: cmake-build-debug
#
# Expected: 0 failed and exit code 0, fork == sequential. Tests which fail on purpose are in the
# fixture libraries (src/testrunner/tests/fixtures), executed by the 'forkresults' module.
#
set -euo pipefail

BUILD_DIR="${1:-cmake-build-debug}"

# Shared-library suffix differs per platform.
case "$(uname -s)" in
    Darwin) LIB_EXT="dylib" ;;
    *)      LIB_EXT="so" ;;
esac

TRUN="${BUILD_DIR}/trun"
UTESTS="${BUILD_DIR}/lib/libtrun_utests.${LIB_EXT}"

if [[ ! -x "${TRUN}" ]]; then
    echo "error: ${TRUN} not found or not executable - build it first (e.g. 'ninja trun' in ${BUILD_DIR})" >&2
    exit 1
fi
if [[ ! -f "${UTESTS}" ]]; then
    echo "error: ${UTESTS} not found - build it first (e.g. 'ninja trun_utests' in ${BUILD_DIR})" >&2
    exit 1
fi

echo "==> Running self-test suite"
# The tests which run a nested trun expect to be in the build directory
cd "${BUILD_DIR}"
exec ./trun "lib/libtrun_utests.${LIB_EXT}"
