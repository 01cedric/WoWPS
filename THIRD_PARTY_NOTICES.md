# Third-party notices

Code and data that are not this project's and are not vendored under `extern/` (whose
notices stay with their sources) or `ps4/third_party/` (see its `NOTICE.md`).

## ConsolePortLK (optional, fetched - not part of this repository)

`tools/addons/fetch_consoleportlk.py` downloads ConsolePortLK at commit
`994793729ca4a5b97e87df7ce6b986ec2a370d55` from https://github.com/leoaviana/ConsolePortLK and
installs it into `addons/` (git-ignored), from where the PC build and the PS4 package stage it
with the other bundled addons. None of its files are committed here. Installed modules:
ConsolePort, ConsolePortBar, ConsolePortHelp, ConsolePortKeyboard, ConsolePortLoader,
ConsolePortUI_Loot, ConsolePortUI_Menu. ConsolePortAdvanced is not installed (it bundles
LibCompress under the GPLv2).

- **ConsolePortLK** - The Artistic License 2.0. Copyright (c) 2015 Sebastian Lindfors,
  Copyright (c) 2024-2025 Leandro Araujo Viana. The license text (`LICENSE.md`) is installed in
  every module directory; the package is distributed unmodified as the Standard Version.
- **ActionButton.lua, ButtonGlow.lua** (`ConsolePortBar/Libs/`) - BSD 3-clause license,
  Copyright (c) 2010-2016 and (c) 2015 Hendrik "nevcairiel" Leppkes. The notices are at the top
  of each file and are installed unmodified.
- **LibWoWQRCode** (`ConsolePort/Libs/LibWoWQRCode/`) - by Sebastian Lindfors; includes code
  from luaqrcode (https://github.com/speedata/luaqrcode), BSD 3-clause license, as its
  `README.md` states; installed unmodified.

The client's own bridge to the addon (`include/addons/consoleport_bridge.hpp`) uses the key
layout of WoWpadX (https://github.com/leoaviana/WoWpadX, MIT License, (c) 2026 leoaviana) as a
fact about which keys the PC mapper presses; no WoWpadX code is copied.


# Recast & Detour (vendored)

Copied unchanged from AzerothCore 4e80596 `deps/recastnavigation` (Recast and Detour only; zlib license, see
`License.txt`). AzerothCore's tree already carries the TrinityCore patch in `recastnavigation.diff` (64-bit polygon
references with 12/21/31 salt/tile/poly bits, 16-bit span heights, a byte-wide span area, `DT_SLOPE_TOO_STEEP`).

Used by `src/game/local_navmesh.cpp` to build navigation tiles at runtime from the player's own client data.
