#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

ZIP_CANDIDATE="${DIST_DIR}/${MOD_NAME}-LinuxServer.zip"
if [[ ! -f "${ZIP_CANDIDATE}" ]]; then
  echo "ERROR: ${ZIP_CANDIDATE} not found. Run ./tools/package_release.sh first." >&2
  exit 1
fi
if [[ ! -d "${SERVER_ROOT}/FactoryGame" ]]; then
  echo "ERROR: Dedicated server root not found at ${SERVER_ROOT}/FactoryGame." >&2
  exit 1
fi

mkdir -p "${SERVER_ROOT}/FactoryGame/Mods"
rm -rf "${SERVER_ROOT}/FactoryGame/Mods/${MOD_NAME}"
mkdir -p "${SERVER_ROOT}/FactoryGame/Mods/${MOD_NAME}"
unzip -q -o "${ZIP_CANDIDATE}" -d "${SERVER_ROOT}/FactoryGame/Mods/${MOD_NAME}"
echo "Deployed ${MOD_NAME} LinuxServer cleanly to ${SERVER_ROOT}."
