<p align="center">
  <img src="ps4/sce_sys/icon0.png" alt="WoWPS" width="160">
</p>

<h1 align="center">WoWPS</h1>
<p align="center"><em>World of Warcraft, running natively on PlayStation 4.</em></p>
<p align="center">
  <img alt="Release" src="https://img.shields.io/badge/release-2.12-blue">
  <img alt="Platform" src="https://img.shields.io/badge/platform-PS4%20homebrew-003791">
  <img alt="Client" src="https://img.shields.io/badge/client-WotLK%203.3.5a%20build%2012340-c8a04a">
  <img alt="Renderer" src="https://img.shields.io/badge/renderer-Vulkan%201.0%20over%20GNM-a41e22">
</p>

> \[!IMPORTANT]
> Supply your own legally obtained \*\*WotLK 3.3.5a, build 12340\*\* client data.
> Original Blizzard MPQ/DBC files are not included. WoWPS is not affiliated with or endorsed by Blizzard Entertainment.

## About

WoWPS is a native C++ client built for a homebrew-enabled PS4 with the OpenOrbis toolchain. It is not a stream of the PC game and does not run the Windows client in an emulator. Its Vulkan 1.0 implementation uses GNM and VideoOut on the console.

The world, characters, sounds and original FrameXML interface are read from your client archives. **Connected play** uses an external compatible AzerothCore, TrinityCore or MaNGOS server. **Standalone play** runs a separate, bounded local world simulation, either alone or with other consoles on the LAN. Local features must not be confused with the much wider server-side content available on an external realm.

**WotLK is the only playable edition in 3.0.** Single Player and LAN share a local world simulation. External realms run their own quests, encounters and server scripts. Local play covers a subset of those features.

## Install or update

1. **Back up your saves before updating.** Copy the entire `/data/wow_ps/saves/local_realm/` directory, including identity and backup files. Keep a copy of your settings and action bars too.
2. Install the **WoWPS 3.0** PKG on your PS4.
3. Copy your WotLK client’s `Data` folder to `/data/wow_ps/gamefiles/wotlk/`. Keep the MPQ files and language folders together.
4. Launch WoWPS, select **WotLK** with the left stick or D-pad and press **Cross (×)**.

Your MPQs should be directly inside `/data/wow_ps/gamefiles/wotlk/Data/` or its language folder. WoWPS also checks the legacy path `/data/wow_ps/Data/` if it finds no archives in the new location.

## Choose a play mode

| Mode | How to start |
| --- | --- |
| **Single Player** | Create or select a local character, then choose **Enter World**. |
| **Host LAN** | Name the realm and enter the world with your character. Keep the host console in the game. |
| **Join LAN** | Connect to the host’s local network and select the realm by name. |
| **External Realm** | Enter the server’s IP address or DNS name and authentication port, usually `3724`. The PS4 also needs access to the world server listed by the realm. |

Use the **same WoWPS build and matching game data** on every LAN console. If you roll back to an older build, restore the backup you made before updating.

<details>
<summary>Version and realm compatibility</summary>

| WoWPS 3.0 | Value |
| --- | --- |
| PS4 title ID | `WOWE00001` |
| Package version (`APP_VER`) | `03.00` |
| Local save format | `109` |
| LAN protocol | `276` |

External realms must support WotLK build 12340. Compatibility varies across AzerothCore, TrinityCore and MaNGOS configurations. Battlegrounds and arenas remain unverified on PS4.

</details>

## Controller

With the original interface active, the focused panel determines which action a button performs.

| Input | Action |
| --- | --- |
| Left stick / right stick | Move / look around. In cursor mode, the right stick moves the pointer. |
| **L3** / **R3** | Toggle autorun / switch between camera and cursor modes. |
| **L1** / **R1** | Cycle through action buttons. |
| **L2** / **R2** | Cycle through menu and bag icons. |
| **D-pad** | Navigate menus and panels. |
| **Cross (×)** | Jump or swim up in the world. In the interface, confirm a selection or pick up and place an item or spell. |
| **Square (□)** | Use the selected action, talk, attack or loot. In local play, release your spirit or reclaim your body near your corpse. |
| **Triangle (△)** | In local play, select a nearby target or clear your current target. |
| **Circle (○)** | Cancel a pickup, go back or close the active panel. |
| **Touchpad** | Open the world map. |
| **OPTIONS** | Open or close the in-game menu. |

In the local **Character** panel, press **Triangle** for mounts or **Square** for companion pets. The lists show what your character has learned.

To type with the **on-screen keyboard**, select a key with the D-pad and press **Cross**. **Square** deletes a character, **R1** changes pages, **Triangle** changes case, **R2** finishes and **Circle** cancels.

Choose **Exit Game** to return to the WotLK title screen. Press **OPTIONS** there to return to the edition selector. Press **OPTIONS** again to close WoWPS.

## Graphics

Open **Video → WoWPS → Lighting** to adjust fog, light shafts and bloom. For sun and moon rays, enable shadows, turn off **Multisampling** and **FSR 3**, then set **Volumetric quality** to **Low** or **High**. For lower GPU load, start at 720p with **Low** volumetric quality. A 60 FPS cap does not guarantee a sustained 60 FPS.

## Troubleshooting

- **Missing Game Files or Incomplete Game Files** — Check for a nested `Data/Data/` folder, unreadable MPQs or a missing language folder.
- **LAN realm missing** — Make sure the host has entered the world and all consoles are on the same network with matching builds and game data.
- **Login succeeds but the world won’t load** — Check that the world server address advertised by the realm is reachable from the PS4.

When reporting a problem, include the play mode, character level, location and steps to reproduce it. Collect `boot.log`, `wowps.log` and `vulkan_icd.log` from `/data/wow_ps/wowps/logs/` before restarting. If you already restarted, check the corresponding `_previous.log` files.

## Build from source

On Linux, install the OpenOrbis PS4 Toolchain, Clang, LLD, CMake 3.20 or newer, Ninja and Python 3. The repository includes precompiled shaders. Install glslang if you want to rebuild them.

From the repository root, set the toolchain path and run the [PS4 build script](tools/ps4/build_ps4_pkg.sh).

```bash
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis-PS4-Toolchain
bash tools/ps4/build_ps4_pkg.sh --jobs 1
```

The script writes the PKG to `build-ps4/pkg/`. [BUILD_VERSION](BUILD_VERSION) defines the package version.

## Credits and licenses

WoWPS builds on **WoWee** by **Kelsi Davis and contributors**. The PS4 port uses **OpenOrbis**, **OpenGNM**, **opengnm-psbc** and **vulkan-ps4**. Thanks to **AzerothCore**, **TrinityCore**, **MaNGOS** and **wowdev.wiki** for their work on game systems, protocols and file formats.

The [project license](LICENSE) restricts commercial game use. See the [third-party notices](THIRD_PARTY_NOTICES.md), [local data credits](assets/local_realm/NOTICE.txt) and [PS4 renderer notices](ps4/third_party/ps4_vulkan/NOTICE.md) for the terms that apply to those components.

WoWPS is an independent project. Blizzard Entertainment does not sponsor or endorse it. World of Warcraft is a trademark of Blizzard Entertainment.
