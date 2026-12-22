# Satisfactory Forge — In-Game Codex Mod

Client-only **Satisfactory 1.2+ (SML 3.12.1+)** mod that embeds [**Satisfactory Forge**](https://drakkhis.github.io/Satisfactory-Forge/) directly inside the in-game **Codex (`O`)** with live modpack recipe/icon export and native To-Do List integration.

## Features

- **In-Game Codex Integration:** Adds a **⚙ Factory Forge** toggle directly in the Codex header (`O`). No separate window required on Windows 10/11 (embedded Microsoft Edge WebView2) — plus a one-click **Pop Out (Browser)** button for multi-monitor setups.
- **Zero-Config Live Modpack Export:** Reads every unlocked & locked item, machine, recipe, alternate recipe, belt tier, pipe tier, and icon directly from your currently loaded Satisfactory save — works automatically with **Vanilla** and **any overhaul or content modpack** (FantisFactory, Refined Power, Satisfactory Plus, etc.).
- **Full Satisfactory Forge Engine Offline:** Bundles the full offline React + HiGHS LP/MIP flow solver, Auto-Expand Wizard (target output or maximize from dedicated resources), Recalculate Downstream, Schematic Floorplan Layout (Manifold / Load Balanced) with Total Build Cost, and Power/Ledger summaries.
- **Native To-Do List Push:** Send planned buildings directly to Satisfactory's in-game **To-Do List** (`UFGShoppingListComponent`) in one click.
- **Client-Only & Multiplayer Safe:** `RequiredOnRemote: false` — works on vanilla or modded Dedicated Servers without installing anything on the server.
- **Linux / Proton Support:** Automatically detects Wine/Proton and enables software-composited popup hosting (`--no-sandbox --disable-gpu-sandbox --disable-gpu --disable-gpu-compositing --disable-direct-composition`) when Edge WebView2 Runtime is installed in the Proton prefix, or falls back cleanly to **Open in Browser (Live Synced)**.

## Requirements

- **Satisfactory 1.2+** (`CL >= 520140`)
- **SML `^3.12.1`**
- **Windows 10/11:** Microsoft Edge WebView2 Runtime (preinstalled on modern Windows 10/11).
- **Linux / Steam Deck (Proton):** Optional — install Microsoft Edge WebView2 Runtime (`https://go.microsoft.com/fwlink/?linkid=2124701`) into prefix `526870` for embedded Codex rendering, or use the built-in **Pop Out (Browser)** button with zero extra setup.

## Console Commands

- `Forge.Open` — Toggle Satisfactory Forge inside the Codex
- `Forge.Status` — Print local bridge URL and WebView2 host status
- `Forge.Refresh` — Re-export live save recipes/items and reload

## Source & Web App

- **Web Planner:** https://drakkhis.github.io/Satisfactory-Forge/
- **Web Planner Source:** https://github.com/drakkhis/Satisfactory-Forge
- **In-Game Mod Source:** https://github.com/drakkhis/SatisfactoryForgeMod
