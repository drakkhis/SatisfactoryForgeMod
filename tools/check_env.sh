#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

FAIL=0
pass() { echo "  [PASS] $*"; }
fail() { echo "  [FAIL] $*"; FAIL=1; }

echo "=== ${MOD_NAME} Environment & Purity Verification ==="

[[ -x "${UE_BUILD_SH}" ]] && pass "UE Build.sh" || fail "Missing ${UE_BUILD_SH}"
[[ -x "${UE_RUN_UAT}" ]] && pass "UE RunUAT.sh" || fail "Missing ${UE_RUN_UAT}"
[[ -x "${UE_EDITOR_CMD}" ]] && pass "UnrealEditor-Cmd" || fail "Missing ${UE_EDITOR_CMD}"
[[ -f "${UPROJECT}" ]] && pass "SML FactoryGame.uproject" || fail "Missing ${UPROJECT}"
[[ -d "${UE_WINE_MSVC}" ]] && pass "msvc-wine" || fail "Missing ${UE_WINE_MSVC}"
[[ -f "${GAME_ROOT}/CommunityResources/Docs/en-US.json" ]] && pass "Satisfactory Docs/en-US.json" || fail "Missing Docs/en-US.json"
[[ -x "${BLENDER_BIN}" ]] && pass "Blender: ${BLENDER_BIN}" || fail "Missing ${BLENDER_BIN}"

if [[ -L "${SML_ROOT}/Mods/${MOD_NAME}" ]] && [[ "$(readlink -f "${SML_ROOT}/Mods/${MOD_NAME}")" == "$(readlink -f "${PLUGIN_DIR}")" ]]; then
  pass "SML Mods/${MOD_NAME} symlink -> ${PLUGIN_DIR}"
else
  fail "Missing or mismatched SML symlink: ${SML_ROOT}/Mods/${MOD_NAME}"
fi

STRAY="$(find "${PLUGIN_DIR}/Content" -type f ! \( -name '*.uasset' -o -name '*.umap' \) | wc -l)"
[[ "${STRAY}" -eq 0 ]] && pass "${MOD_NAME}/Content/ strictly pure (.uasset/.umap only)" || fail "${STRAY} stray files in ${MOD_NAME}/Content/"

if [[ "${FAIL}" -eq 0 ]]; then
  echo "ALL CHECKS PASSED."
else
  echo "ENVIRONMENT CHECK FAILED." >&2
  exit 1
fi
