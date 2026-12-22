#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/env.sh"

WEBAPP_SRC="${FORGE_WEBAPP_SRC:-/mnt/Workspace/Antigravity/ModelerPlus}"
WEBAPP_DST="${PLUGIN_DIR}/Resources/WebApp"

if [[ ! -d "${WEBAPP_SRC}" ]]; then
  echo "ERROR: Satisfactory Forge web repo not found at ${WEBAPP_SRC}" >&2
  exit 1
fi

echo "=== Building offline in-game Satisfactory Forge bundle from ${WEBAPP_SRC} ==="
(cd "${WEBAPP_SRC}" && npm run build:smod)

rm -rf "${WEBAPP_DST}"
mkdir -p "${WEBAPP_DST}"
cp -a "${WEBAPP_SRC}/dist-mod/." "${WEBAPP_DST}/"

echo "Synced offline WebApp bundle to ${WEBAPP_DST} ($(du -sh "${WEBAPP_DST}" | cut -f1))."
