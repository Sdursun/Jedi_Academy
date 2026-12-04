# Jedi Academy for AmigaOS 3.x

**[Download release 0.2](https://github.com/Sdursun/Jedi_Academy/releases/tag/v0.2)**
(`JA_Pistorm_0.2.lha`) · [Türkçe](code/amigaos/BENIOKU.md) ·
[Changes](code/amigaos/CHANGES.md) ·
[Report a bug](https://github.com/Sdursun/Jedi_Academy/issues)

![Korriban, MiniGL, 1280x720](code/amigaos/screenshots/korriban.jpg)

This is an AmigaOS 3.x port of the single player game of Star Wars Jedi Knight:
Jedi Academy (OpenJK). It runs on two kinds of machine:

- an **A1200 with PiStorm/Emu68**, using the Raspberry Pi's V3D GPU;
- **WinUAE with QuarkTex NG**, using the PC's graphics card.

A Turkish version of this file is in [BENIOKU.md](code/amigaos/BENIOKU.md).

There are two executables:

| File | Graphics | Needs |
|---|---|---|
| `jasp` | MiniGL (OpenGL 1.x) | MiniGLV3D (PiStorm3D) on the A1200, QuarkTex NG `minigl.library` in WinUAE |
| `jasp_vk` | Vulkan | VulkanV3D on the A1200 (`vulkan.library` and a running `v3dvk-server`), QuarkTex NG Vulkan in WinUAE |

`jasp` is the main version. `jasp_vk` is the same game with a Vulkan renderer.

**The 0.2 package contains only `jasp` (MiniGL).** `jasp_vk` will come in a
later release; what this file says about Vulkan is for that release. Without
`jasp_vk`, JALauncher's *Version* cycle is disabled and it runs MiniGL.

## Screenshots

| | |
|---|---|
| ![A fight on Yavin, MiniGL, 800x600](code/amigaos/screenshots/fight.jpg) | ![Turkish subtitles, MiniGL, 800x600](code/amigaos/screenshots/turkish.jpg) |
| A fight on Yavin (MiniGL, 800x600) | Turkish subtitles (MiniGL, 800x600) |
| ![JALauncher](code/amigaos/screenshots/jalauncher.png) | |
| JALauncher, the MUI settings window | |

## Requirements

- AmigaOS 3.x.
- A 68040 or 68060 with an FPU, or Emu68. The game is built for the 68040 and
  its FPU.
- Plenty of Fast RAM. It was tested with PiStorm/Emu68 and with 512 MB of Z3
  RAM in WinUAE.
- AHI for sound. The game uses AHI's default mode, set in Prefs/AHI.
- MUI 3.8 or newer (`muimaster.library` 19+) for JALauncher.
- The game data from your own copy of Jedi Academy: `assets0.pk3` to
  `assets3.pk3` from `GameData/base`. They are not included.

## Installation

1. Copy the `JA_Pistorm` drawer to the Amiga, for example to `Games:`.
2. Put `assets0.pk3` to `assets3.pk3` into its `base/` drawer.
3. If the copy lost the executable bit, run `Protect jasp +e` and
   `Protect jasp_vk +e`.
4. Start the game in one of three ways:
   - the **JALauncher** icon opens the settings window, and Start runs the
     selected version;
   - the `jasp` or `jasp_vk` icon starts the game directly;
   - from the Shell, run `Stack 4000000`, then `jasp` or `jasp_vk`.

The drawer, JALauncher, `jasp` and `jasp_vk` all have icons. Each icon shows a
lightsaber: blue for the launcher and `jasp`, green for `jasp_vk`.

## JALauncher 2.0

The settings window was rewritten with MUI for 0.2. It writes its settings to
`base/amiga.cfg`. The game reads that file at every start, so these settings
win over changes made in the game's menus.

The window has four groups:

- **Start:**
  - **Version** picks what Start runs: *MiniGL (jasp)* or *Vulkan (jasp_vk)*.
  - **Profile** is *PiStorm (A1200)* or *WinUAE*. It fills in the graphics
    settings suited to that machine.
- **Graphics:** resolution (640x480 up to 1920x1080; 800x600 by default in
  both versions, only 0.5 to 1 fps slower than 640x480 on the A1200), shadows, texture filter,
  detail textures, sky clouds, grass and dynamic lights.
- **For WinUAE (Vulkan):** the Vulkan extras that are off by default because
  the A1200 cannot afford them: antialiasing, anisotropic filtering, bloom and
  shadow volumes.
  - The group can be used only when the WinUAE profile and the Vulkan version
    are both selected.
  - Otherwise these settings are saved as off.
  - With shadow volumes ticked and Shadows set to *Blob*, shadows are drawn as
    volumes (`cg_shadows 2`).
- **Game:** subtitles.

Buttons: **Start** saves the settings and runs the selected version, **Save**
only saves, and **Cancel** quits without saving.

The language is no longer set in JALauncher. Choose it in the game's own menu:
*Setup > Options > Text*. The choice is saved, so it stays for later starts.
JALauncher removes any old `se_language` line it finds in `amiga.cfg`; if that
line stayed, it would undo the menu choice at every start.

## Turkish

`base/zz_turkish.pk3` holds the Turkish subtitles, objectives, briefings and
in-game text. To use it, choose "Türkçe" in *Setup > Options > Text*.

- **Text.** Its files hold only the translations. The game first loads the
  English text from your own `assets` files, then puts the Turkish text over
  it. Lines that are not translated stay English.
- **Letters.** Small patches (`.trpatch`) add Ğ İ Ş ğ ı ş to the fonts. They
  do not contain the game's fonts. When the game loads a font, it builds the
  new letters itself from pixels of the letters in your copy of that font.
  A patch applies only to the font it was made for, which the game checks
  with hashes of the font's files.

The package contains no text, images or fonts of the game.

## Settings

### MiniGL (`jasp`)

The recommended settings are in `base/amiga.cfg`: multitexture, compiled
vertex arrays, full size textures, lightmaps and blob shadows.

MiniGL has no stencil buffer, so shadow volumes (`cg_shadows 2`) are not
available.

### Vulkan (`jasp_vk`)

- Runs fullscreen on the A1200 and in WinUAE. It needs a current VulkanV3D:
  `vulkan.library` starts the server (`LIBS:v3dvk-server`) by itself.
- Since 0.2, WinUAE starts with the same settings as the A1200: MSAA,
  anisotropic filtering, bloom and stencil are off. Both machines show the
  same picture and give the 68k the same work.

The extras can be switched on in JALauncher's *For WinUAE (Vulkan)* group, or
with the cvars below. Each one needs a
`vid_restart`, and each lowers the frame rate in WinUAE.

| Cvar | Values | Effect |
|---|---|---|
| `r_vkmsaa` | 0, 2, 4 | antialiasing |
| `r_vkaniso` | 0, 2..16 | anisotropic filtering |
| `r_vkbloom` | 0, 1 | bright parts glow |
| `r_vkstencil` | 0, 1 | a stencil buffer, so `cg_shadows 2` draws shadow volumes. These cost the 68k up to 40 ms a frame in fights. |
| `r_vkgamma` | 0, 1 | the game's gamma, applied in a last pass |

The first start builds the GPU pipelines and saves them in
`jasp_vk.pipelines`, so the first map loads more slowly than later ones.

## Frame rates

**How the numbers were measured:**

- Map `yavin1b`, real frame rate.
- Frames were counted between the second ticks of the log file's timestamps.
  This includes presenting the frame.
- The game's own `com_speeds` time is shown in parentheses. It leaves out
  presenting the frame.
- **Quiet:** the player stands still with no enemies near.
- **Fight:** 3 stormtroopers and 1 reborn attack the player.

### A1200 (PiStorm/Emu68, Raspberry Pi 4, V3D 4.2)

MiniGL was measured in fullscreen, Vulkan in a window (before 0.2 it ran
windowed only on the A1200; it now runs fullscreen too).

| Version | Resolution | Quiet | Fight |
|---|---|---|---|
| MiniGL `jasp` | 640x480 | **21.8 fps** (36.2 ms) | **20.0 fps** (40.4 ms) |
| MiniGL `jasp` | 800x600 | **21.3 fps** (37.5 ms) | **19.6 fps** (41.3 ms) |
| Vulkan `jasp_vk` | 640x480 | **21.5 fps** (35.8 ms) | **19.9 fps** (39.6 ms) |
| Vulkan `jasp_vk` | 800x600 | **20.6 fps** (38.0 ms) | **19.2 fps** (41.5 ms) |

### WinUAE with QuarkTex NG

- Setup: WinUAE 6.1 beta, 68060 with JIT, AMD Ryzen 9 7900, NVIDIA GeForce
  RTX 5070.
- Both versions ran fullscreen with grass on.
- Vulkan used the A1200 defaults: no MSAA, aniso, bloom or stencil.

| Resolution | MiniGL quiet | MiniGL fight | Vulkan quiet | Vulkan fight |
|---|---|---|---|---|
| 640x480 | **75 fps** (9.8 ms) | **59 fps** (12.5 ms) | **92 fps** (7.7 ms) | **73 fps** (10.6 ms) |
| 800x600 | **71 fps** (10.3 ms) | **61 fps** (12.5 ms) | **82 fps** (8.6 ms) | **70 fps** (10.8 ms) |
| 1024x768 | **70 fps** (10.5 ms) | **59 fps** (12.7 ms) | **80 fps** (8.6 ms) | **70 fps** (11.0 ms) |
| 1280x720 | **67 fps** (10.9 ms) | **58 fps** (13.2 ms) | **76 fps** (9.2 ms) | **60 fps** (12.6 ms) |
| 1920x1080 | **59 fps** (12.5 ms) | **53 fps** (14.6 ms) | **64 fps** (11.5 ms) | **55 fps** (14.2 ms) |

The WinUAE blocks were short (2 to 8 seconds), so these figures can vary by a
few fps.

## Why it does not get faster

Since 0.1 we have made every optimization the A1200 allows; [CHANGES.md](code/amigaos/CHANGES.md) lists
them. Our measurements show no further worthwhile gains from here. The limit
is now the hardware, not the code.

**CPU.** Most of an A1200 frame is spent in 68k code: game logic, AI, collision
traces, skeletons and skinning, sound and MP3 decoding. The Pi's ARM cores run
that code through Emu68. The Pi-side work of the graphics driver (MiniGL or
VulkanV3D) runs on the same CPU.

Every hot spot has been profiled and sped up. What remains is spread over dozens
of small pieces, each under 1% of the frame. Most of the last attempts gave no
measurable gain and were reverted.

**GPU.** The V3D draws a frame in about 23 ms, in parallel with the CPU. Going
from 640x480 to 800x600 costs only 0.5 to 1 fps. At higher resolutions the
V3D's fill rate sets the limit.

**Both versions hit the same wall.** The Vulkan driver uses a little less CPU
than MiniGL, but both versions stop at about 20 fps.

**In WinUAE**, the limit is the 68k emulation, that is the PC's CPU. The
graphics card is nearly idle even at 1080p. What drops with resolution is the
cost of presenting the frame.

On the A1200 the game therefore plays at about 20 fps at 640x480 and 800x600.
Going beyond that would need a faster CPU or GPU.

## Known limits

- MiniGL has blob shadows only, no shadow volumes.
- Amiga keyboards stop at F10, so the PC's F11 and F12 keys move to F7 and F8.
  The function keys are bound in `base/amiga.cfg`:
  - **F5** turns the frame counter on and off;
  - **F6** saves a screenshot to `base/screenshots`;
  - **F7** opens the save menu;
  - **F8** quick saves.
- Do not run two MiniGL programs at the same time.

## Building from source

The port's own files are in [code/amigaos](code/amigaos). It is built with
bebbo's m68k-amigaos-gcc in the `sacredbanana/amiga-compiler:m68k-amigaos`
Docker image:

```sh
code/amigaos/build.sh -j8              # jasp (MiniGL)
code/amigaos/build.sh VULKAN=1 -j8     # jasp_vk (Vulkan)
```

- The MiniGL build needs a MiniGL SDK (headers and `libminigl.a`). The
  `MINIGL` make variable points to it; by default it is `PiStorm3D/SDK`
  beside this repository.
- The Vulkan build needs a vulkan-sdk (`VULKAN_SDK`).

The rest of the tree is OpenJK; its own README is in
[README-OpenJK.md](README-OpenJK.md).

## License and source code

Jedi Academy's engine and game code were released by Raven Software and
Activision under the GNU General Public License version 2. This port is
based on OpenJK (<https://github.com/JACoders/OpenJK>) and is distributed
under the same license; the license text is in [LICENSE.txt](LICENSE.txt).

The complete source code of this port, with the build scripts, is on
<https://github.com/Sdursun/Jedi_Academy>.

This package contains no data of the original game: no levels, models,
textures, sounds, text or fonts. You need your own copy of Jedi Academy.
Star Wars and Jedi Academy are trademarks of Lucasfilm Ltd. This port is
not affiliated with or endorsed by Lucasfilm, Disney, Activision or Raven
Software.

## Feedback

Please report bugs, crashes and suggestions on the project's GitHub page:
<https://github.com/Sdursun/Jedi_Academy>. Open an issue there. Include
your machine (A1200 with PiStorm/Emu68, or WinUAE), the version (`jasp` or
`jasp_vk`) and the `base/qconsole.log` file, if there is one.
