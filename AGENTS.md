# SatisfactoryForge — Workspace Rules & Overhaul Modding Context

**Satisfactory Forge** (`SatisfactoryForge`, asset prefix `SF_`) is a total progression and visual overhaul mod for **Satisfactory `1.2+`** built on **Satisfactory Mod Loader (`SML ^3.12.1`)** and **Unreal Engine `5.6.1-CSS`** (`C++20` + cooked UE5 assets).

- **Theme:** In-game Codex Factory Planner, Flow Simulator & Schematic Layout
- **Workspace Root:** `/mnt/Workspace/Antigravity/SatisfactoryForgeMod`
- **Plugin Root:** `/mnt/Workspace/Antigravity/SatisfactoryForgeMod/SatisfactoryForge`
- **Shared SML Starter Project:** `/mnt/Workspace/Antigravity/SatisfactorySpaceElevatorMOD/tools/SatisfactoryModLoader` (symlinked at `tools/reference/sml`; plugin symlinked at `Mods/SatisfactoryForge`)
  - Never alter sibling mod symlinks or SML/FactoryGame core headers inside the shared Starter Project.

## Strict Coding & Asset Invariants

1. **Always Inspect Local Headers & UE5 SCS First:** Read headers under `tools/reference/sml/Source/FactoryGame/Public/` and `tools/reference/sml/Mods/SML/Source/SML/Public/`, and probe Blueprint SCS parent components (`RootComponent` vs `FGColoredInstanceMeshProxy`) via headless `UnrealEditor-Cmd -DisablePlugins=LaserPointer` before modeling or coding.
2. **Keep `SatisfactoryForge/Content/` Strictly Pure:** Only valid Unreal `.uasset` / `.umap` files may reside under `SatisfactoryForge/Content/`. Never place `.gitkeep`, `.md`, `.png`, `.fbx`, or `.json` there.
3. **SML Hooking & `AccessTransformers.ini` Safety:**
   - Guard all runtime hooks with `if (!WITH_EDITOR && !GIsEditor && !IsRunningCommandlet())`.
   - Terminate `SUBSCRIBE_UOBJECT_METHOD(...);` and `UNSUBSCRIBE_UOBJECT_METHOD(...);` with a trailing semicolon.
   - **Never hook secondary-base `UINTERFACE` `_Implementation` methods** (non-zero Win64 `ThisAdjustment` adjustor thunk crash — e.g. `IFGSignificanceInterface`).
   - In `SatisfactoryForge/Config/AccessTransformers.ini`, strip the `U`/`A`/`F` prefix in `Class="..."` and keep the full C++ class name in `FriendClass="..."`.
4. **Factory Tick Thread Safety:** Never mutate `UObject` state, Game Thread `TMap`s, replicated arrays, or Slate widgets inside `Factory_CollectInput_Implementation` or production ticks; push to a lock-free MPSC `TQueue` and drain on the Game Thread.
5. **UE 5.6 `CloseDisregardForGC` CDO Rooting:** Register every post-startup `LoadObject`/`LoadClass` asset held by a native CDO with `FSatisfactoryForgeModule::KeepAssetAlive(...)`.
6. **Dedicated Server Portability & Collision Parity:** Keep StaticMesh, SCS, `AbstractInstance`, factory leg, and UCX collider overrides active on Dedicated Server too; guard materials, MIDs, VFX, SFX, UI, and icons behind `#if !UE_SERVER` and `!IsRunningDedicatedServer()`. Never call editor-only `UStaticMesh::SetMaterial()` at runtime.
7. **5-`ShaderMapHash` & Zero-Crash Belt/Glass Rules:** Reuse the shared opaque PBR anti-tiling graph (`1` hash) + `1` emissive shader + `<= 3` translucent fluid/glass shaders (`RM_NONE` + `TLM_VOLUMETRIC_*`, never `TLM_SURFACE`). Never duplicate `MM_ConveyorBelt` into a custom `BLEND_Masked` master material. Recess matte-black `M_SF_PortVoid` planes/discs inside all conveyor/pipe ports and set `bSuppressDecoratorFogPlanes = true`.
8. **Pure-C++20 Core Tests & Verification Gate:** Keep `*Core.h` headers UE-free so `./tools/run_tests.sh` compiles with `g++ -std=c++20 -Wall -Wextra -Werror`. Always run `./tools/run_tests.sh`, `./tools/build_editor.sh`, `./tools/package_release.sh`, cooked 4-format shader audit, `./tools/deploy_local.sh`, and `./tools/check_env.sh` before playtesting.

## Global Plugin Skills to Activate
Use the bundled skills from **`satisfactory-overhaul-kit`** alongside global `blender-model-visual-polish`, `ficsit-cli`, `local-voice-studio`, and `stable-audio-sfx`:
- `satisfactory-overhaul-bootstrap`
- `satisfactory-sml-cpp-architecture`
- `satisfactory-visual-overhaul`
- `satisfactory-machine-concept-to-ingame`
- `satisfactory-mesh-icon-qa`
- `satisfactory-audio-narrative-ui`
- `satisfactory-progression-content`
