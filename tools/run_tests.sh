#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

mkdir -p "${BUILD_DIR}"

echo "=== [1/2] Compiling & running standalone C++20 core tests ==="
g++ -std=c++20 -Wall -Wextra -Werror \
  -I "${PLUGIN_DIR}/Source/${MOD_NAME}/Public" \
  "${PLUGIN_DIR}/Tests/test_forge_core.cpp" \
  -o "${BUILD_DIR}/test_forge_core"
"${BUILD_DIR}/test_forge_core"

echo "=== [2/2] Checking Content/ purity ==="
if [[ -d "${PLUGIN_DIR}/Content" ]]; then
  STRAY_COUNT="$(find "${PLUGIN_DIR}/Content" -type f ! \( -name '*.uasset' -o -name '*.umap' \) | wc -l)"
  if [[ "${STRAY_COUNT}" -ne 0 ]]; then
    echo "ERROR: Found ${STRAY_COUNT} non-UE files inside ${PLUGIN_DIR}/Content/!" >&2
    find "${PLUGIN_DIR}/Content" -type f ! \( -name '*.uasset' -o -name '*.umap' \) >&2
    exit 1
  fi
fi
echo "All tests and content purity checks passed."
