#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

ZIP_CANDIDATE=""
for candidate in "${DIST_DIR}/${MOD_NAME}-Windows.zip" "${DIST_DIR}/${MOD_NAME}.zip"; do
  if [[ -f "${candidate}" ]]; then
    ZIP_CANDIDATE="${candidate}"
    break
  fi
done

if [[ -z "${ZIP_CANDIDATE}" ]]; then
  echo "ERROR: No packaged ${MOD_NAME} zip found in ${DIST_DIR}. Run ./tools/package_release.sh first." >&2
  exit 1
fi

deploy_zip() {
  local zip_path="$1"
  local dest_dir="$2"
  echo "=== Deploying ${zip_path} -> ${dest_dir} ==="
  rm -rf "${dest_dir}"
  mkdir -p "${dest_dir}"
  unzip -q -o "${zip_path}" -d "${dest_dir}"
}

deploy_zip "${ZIP_CANDIDATE}" "${SATISSWAP_PROFILE_DIR}/${MOD_NAME}"
if [[ -d "${GAME_ROOT}/FactoryGame/Mods" ]]; then
  deploy_zip "${ZIP_CANDIDATE}" "${GAME_ROOT}/FactoryGame/Mods/${MOD_NAME}"
fi
echo "Deployed ${MOD_NAME} cleanly for local playtesting."
