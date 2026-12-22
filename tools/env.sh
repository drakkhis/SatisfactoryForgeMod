#!/usr/bin/env bash
# Shared environment variables for SatisfactoryForge scripts.

if [[ -n "${BASH_SOURCE[0]:-}" ]]; then
  _TOOLS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
else
  _TOOLS_DIR="$(cd "$(dirname "$0")" && pwd)"
fi

export REPO_ROOT="$(cd "${_TOOLS_DIR}/.." && pwd)"
export MOD_NAME="${MOD_NAME:-SatisfactoryForge}"
export MOD_PREFIX="${MOD_PREFIX:-SF}"
export UE_ROOT="${UE_ROOT:-/mnt/Workspace/UnrealEngineCSS}"
export SML_ROOT="${SML_ROOT:-/mnt/Workspace/Antigravity/SatisfactorySpaceElevatorMOD/tools/SatisfactoryModLoader}"
export UPROJECT="${UPROJECT:-${SML_ROOT}/FactoryGame.uproject}"
export GAME_ROOT="${GAME_ROOT:-/mnt/Games/SteamLibrary/steamapps/common/Satisfactory}"
export SERVER_ROOT="${SERVER_ROOT:-/mnt/Games/SatisfactoryDedicatedServer}"
export SATISSWAP_PROFILE_DIR="${SATISSWAP_PROFILE_DIR:-/home/drakkhis/.local/share/SatisSwap/profiles/FanyisFactory Testing}"
export UE_WINE_MSVC="${UE_WINE_MSVC:-/home/drakkhis/.local/share/msvc-wine}"
export BLENDER_BIN="${BLENDER_BIN:-/usr/bin/blender}"
export COMFYUI_ROOT="${COMFYUI_ROOT:-/mnt/Workspace/Comfy-Desktop}"
export PYTHON_BIN="${PYTHON_BIN:-${REPO_ROOT}/.venv/bin/python}"
export UE_EDITOR_CMD="${UE_EDITOR_CMD:-${UE_ROOT}/Engine/Binaries/Linux/UnrealEditor-Cmd}"
export UE_BUILD_SH="${UE_BUILD_SH:-${UE_ROOT}/Engine/Build/BatchFiles/Linux/Build.sh}"
export UE_RUN_UAT="${UE_RUN_UAT:-${UE_ROOT}/Engine/Build/BatchFiles/RunUAT.sh}"
export PLUGIN_DIR="${REPO_ROOT}/${MOD_NAME}"
export DIST_DIR="${REPO_ROOT}/dist"
export BUILD_DIR="${REPO_ROOT}/build"
