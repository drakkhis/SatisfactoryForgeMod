#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

ARCHIVE_SRC="${SML_ROOT}/Saved/ArchivedPlugins/${MOD_NAME}"

echo "=== [1/4] Syncing offline Satisfactory Forge WebApp bundle ==="
"${REPO_ROOT}/tools/sync_webapp.sh"

echo "=== [2/4] Running C++20 unit tests & checks ==="
"${REPO_ROOT}/tools/run_tests.sh"

echo "=== [3/4] Packaging client-only ${MOD_NAME} for Windows (Win64 Shipping) ==="
UE_WINE_MSVC="${UE_WINE_MSVC}" \
WINE_MSVC_SHORT_PREFIX="${SML_ROOT}" \
WINE_MSVC_SHORT_DRIVE="s" \
"${UE_RUN_UAT}" \
  -ScriptsForProject="${UPROJECT}" \
  PackagePlugin \
  -project="${UPROJECT}" \
  -clientconfig=Shipping \
  -utf8output \
  -DLCName="${MOD_NAME}" \
  -build \
  -platform=Win64 \
  -nocompileeditor \
  -installed

echo "=== [4/4] Staging release archives to ${DIST_DIR} ==="
mkdir -p "${DIST_DIR}"
rm -f "${DIST_DIR}/${MOD_NAME}"*.zip "${DIST_DIR}/${MOD_NAME}"*.smod
cp -v "${ARCHIVE_SRC}/${MOD_NAME}"*.zip "${DIST_DIR}/"

MAIN_ZIP="${DIST_DIR}/${MOD_NAME}-Windows.zip"
if [[ ! -f "${MAIN_ZIP}" && -f "${DIST_DIR}/${MOD_NAME}.zip" ]]; then
  MAIN_ZIP="${DIST_DIR}/${MOD_NAME}.zip"
fi

if [[ -f "${MAIN_ZIP}" ]]; then
  echo "=== Stripping optional debug symbols (.pdb/.debug/.sym) ==="
  python3 - "${MAIN_ZIP}" <<'PY'
import sys, zipfile, pathlib
src = pathlib.Path(sys.argv[1])
tmp = src.with_suffix(".zip.tmp")
with zipfile.ZipFile(src, "r") as zin, zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_DEFLATED) as zout:
    for info in zin.infolist():
        low = info.filename.lower()
        if low.endswith((".pdb", ".debug", ".sym")):
            print(f"  stripped: {info.filename}")
            continue
        zout.writestr(info, zin.read(info.filename))
tmp.replace(src)
PY
  SEMVER="$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["SemVersion"])' "${PLUGIN_DIR}/${MOD_NAME}.uplugin")"
  cp -v "${MAIN_ZIP}" "${DIST_DIR}/${MOD_NAME}-${SEMVER}.smod"
fi
echo "Done. Archives staged in ${DIST_DIR}."
