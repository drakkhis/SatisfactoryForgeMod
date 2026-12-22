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

python3 - "${ZIP_CANDIDATE}" "${SATISSWAP_PROFILE_DIR}/${MOD_NAME}" "${GAME_ROOT}/FactoryGame/Mods/${MOD_NAME}" <<'PY'
import sys, zipfile, pathlib, shutil
zip_path = pathlib.Path(sys.argv[1])
targets = [pathlib.Path(p) for p in sys.argv[2:]]
for dst in targets:
    if not dst.parent.exists():
        continue
    if dst.exists():
        shutil.rmtree(dst)
    dst.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path, "r") as z:
        z.extractall(dst)
    print(f"Deployed {zip_path.name} -> {dst}")
PY
echo "Deployed ${MOD_NAME} cleanly for local playtesting."
