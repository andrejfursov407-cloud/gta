# GTA Lipetsk — Unreal Engine 5.5 migration preview

**Status: source prototype, not a finished replacement for the existing game.** The Unreal editor and compiler were unavailable in the development environment; its C++ module and Windows executable have not been built or launched. No screenshots of Unreal gameplay exist yet. The original, tested Raylib game remains unchanged in `upgrade-city-navigation`.

## What has been transferred

- Exact deterministic **city layout from the previous source**: 48 road nodes, 59 segments, 289 city buildings, 1500 tree positions, three fictional fuel stations, original monument and spawn coordinates. `Tools/export_layout.py` regenerates `CityLayout.generated.inl` directly from the original C++; no copyrighted assets from a commercial GTA game are included.
- Unreal-native C++ project, actors, third-person pawn and camera, instanced basic static meshes for roads, pavements, buildings, facade windows, trees, street fixtures and stations. Placeholder character and vehicle geometry still needs artists' models/materials. Unreal Engine alone does not provide photorealistic assets.
- Prototype controls for walking, entering parked vehicles, driving, fuel consumption and refueling. Shared, tested portable C++ municipal models (`city_tools.hpp`, `city_economy.hpp`, `city_services.hpp`, `city_roadworks.hpp`) control budget, wages, petrol prices and shortage, utility funding/repair, emergency-service capacity indicators, fictional civic-event decisions and road repair state. A closed road restricts civilian driving, and the graph can calculate an alternative route.
- Keyboard-driven Unreal HUD and municipal panels. Local MP3 directory is wired to Unreal Media Framework on Windows; decoder and actual playback **require engine testing**. Music is not supplied, downloaded, or uploaded.

## Controls (prototype)

WASD, mouse, Space — movement/camera/jump. F — enter/exit parked car, U — refuel near a station. M — show/clear a route to a fixed city point. L — open/close mayor interface, Tab — section, 1–9 and `[`/`]` — menu actions/selection. F4, F5, F6, F9 — local radio. The on-screen prompts show the available actions.

## Laptop profile

The default Windows project selects D3D11/SM5, 1280×720 windowed, 30 FPS, 65% internal render resolution (about 832×468), no Lumen, Nanite, virtual shadow maps, expensive screen-space effects, motion blur or dynamic shadows. World rendering uses instanced geometry, reduced facade detail, approximately one-third of the trees, eight parked cars and low texture quality. This is a conservative **configuration**, not measured 30 FPS or a guarantee of compatibility. A discrete GPU that supports DirectX 11 feature level 11_0 / SM5 remains necessary. An Intel HD Graphics 3000 has DirectX 10.1 only and cannot be made compatible with UE5 by decreasing graphics settings. The actual target laptop has a Core i3-2330M, 8 GB RAM, Intel HD Graphics 3000 and AMD Radeon HD 7400M with 512 MB dedicated video memory (read-only hardware inspection). Select the AMD GPU; the Intel cannot run the D3D11 renderer. The Radeon is legacy hardware and may fail to start or run too slowly even on the lowest profile. This is far below Epic's recommended 32 GB RAM and 8 GB graphics memory for development. Do not install the editor if available disk space is insufficient. The previous Raylib edition is the safer option for old hardware. The `-HighVisuals` flag increases runtime geometry density and shadows; it is not intended for the old laptop.

## Build and first verification

1. On a suitable computer, install Unreal Engine 5.5 and Visual Studio 2022 C++ game-development components through the official Epic/Microsoft installers. Accept the applicable licenses personally. No engine distribution is checked into this repository.
2. Open `Unreal/GTA_Lipetsk.uproject`; generate project files if requested, build the Editor target. Alternatively run `powershell -ExecutionPolicy Bypass -File Unreal/BuildUnreal.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.5'` (use an existing installation path).
3. Open the project and press Play: a C++ actor generates the city in the default engine entry level. Verify the player appears at the original spawn, the camera, movement, collision, car entry/exit, fuel, road closure/route, all three panels and the media backend. For a permanent authored level and production packaging, save and select a project map after testing. `BuildUnreal.ps1 -Package` provides a starting packaging command; it has not been run here.
4. After a successful package and smoke test, `RunLow.bat` can launch the packaged EXE in the low configuration; `RunLaptopUltraLow.bat` selects AMD, 800×450, 60% internal render resolution (~480×270), 30 FPS and a 128 MB texture streaming pool. Copy your own MP3s into `radio` beside the actual executable (or in the project folder for editor play). The OS Media Foundation backend must support your files.

## Verification available without Unreal

From repository root: `python3 Unreal/Tools/export_layout.py`, then `g++ -std=c++17 -O2 -Wall -Wextra -Werror Unreal/Tools/check_port.cpp -o /tmp/lipetsk-port-check && /tmp/lipetsk-port-check`. This checks the actual extracted road graph/layout, detour and municipal simulation only, not the Unreal module, render, physical car, MP3 or measured performance. The source project is ready for its first engine build/debug pass.

## Not yet ported

The complete original game's moving traffic/pedestrian AI, police missions and wanted system, full emergency dispatch/response actors, detailed vehicle physics, phone/contacts/camera, audio effects, menus, save/restore and the original full UI still require native Unreal implementation and tests. The original Raylib source remains alongside this prototype. No full AAA visuals, measured laptop performance, or Unreal screenshots are claimed.

Official references: [Epic UE requirements](https://dev.epicgames.com/documentation/unreal-engine/hardware-and-software-specifications-for-unreal-engine), [Intel graphics API support](https://www.intel.com/content/www/us/en/support/articles/000005524/processors.html).
