# Changes

## 0.2 (04.12.2026)

### Launcher, language, icons

- **JALauncher 2.0, rewritten with MUI.**
  - A *Version* cycle chooses MiniGL (`jasp`) or Vulkan (`jasp_vk`).
  - The *Profile* cycle (PiStorm / WinUAE) fills in the graphics settings.
  - A *For WinUAE (Vulkan)* group holds antialiasing, anisotropic filtering,
    bloom and shadow volumes. It can be used only with the WinUAE profile and
    the Vulkan version.
  - Resolutions now go up to 1280x720 and 1920x1080.
- **800x600 by default** in both versions (MiniGL used 640x480): on the A1200
  it costs only 0.5 to 1 fps.
- **Vulkan fullscreen on the A1200.** `jasp_vk` no longer has to run in a
  window there.
- **Language in the game's own menu.** It is chosen in *Setup > Options >
  Text*, where Turkish shows as "Türkçe". The launcher removes the old
  `se_language` line from `amiga.cfg`, which used to undo the choice.
- **Icons.** New GlowIcons for the drawer, JALauncher, `jasp` and `jasp_vk`;
  each shows a lightsaber in a blade colour of its own.
- **Turkish.** Subtitles, objectives, briefings and in-game text, and the
  Turkish letters in the fonts (`zz_turkish.pk3`).
  - The pk3 contains nothing of the game. Its text files hold only the
    translations; the game loads the English text from the user's own
    `assets` files first.
  - The letters come as patches (`.trpatch`): the game builds them, when it
    loads a font, from pixels of the user's copy of that font. Hashes check
    that the font is the one the patch was made for.

### Vulkan (`jasp_vk`)

- **Same defaults in WinUAE as on the A1200.** MSAA, anisotropic filtering,
  bloom and stencil are off, and shadow volumes are not switched on by
  themselves. With these on, WinUAE fights took 48 to 63 ms a frame; now they
  take 10 to 14 ms.
- **Fewer and cheaper calls per frame:**
  - the render pass begins only when it is needed, and the full-screen clear
    goes into it;
  - push constants are compared word by word, and indexes are converted
    through a local pointer;
  - a branch-free fast path copies client vertexes;
  - clears in the middle of a pass are drawn as a quad instead of with
    `vkCmdClearAttachments`.
- **Fixed the A1200 lock-up** caused by a texture slot outside its table.
- Counters for binds, push constants and buffer switches (`r_amigaspeeds`).

### Speed (both versions)

- **Character skinning and bones:**
  - a faster skinning loop and `RB_SurfaceTriangles` copy;
  - bone unsquash without matrix products;
  - `G2_TransformBone` common path without loops or extra calls;
  - Ghoul2 surface lookups by index.
- **Lighting:** faster diffuse and specular lighting under Emu68, and
  vertex-lit colours without the float clamp.
- **Collision and AI:**
  - faster `CM_TraceThroughBrush`;
  - cached `CM_PointLeafnum`;
  - model lookups, point contents and entity clipping;
  - `R_MarkFragments` tests whole surfaces by their bounds first;
  - faster saber fights (marks and traces).
- **Maths:** `sinf`, `cosf` and `floorf` on the FPU.
- **Sound:** cheaper output clipping and MP3 window conversion.

### Release package

- The package contains only `jasp` (MiniGL); `jasp_vk` will follow in a
  later release. Without `jasp_vk`, JALauncher disables its Version cycle.
- `LICENSE.txt` (GPL-2) and the source code on
  <https://github.com/Sdursun/Jedi_Academy>.

### Fixes

- The player no longer stands frozen after a level change.

### Frame rates and the limit

On the A1200 the game now runs at about 20 to 22 fps at 640x480 and 800x600
in both versions. The README has the tables for the A1200 and for WinUAE.
Further gains are not possible without faster hardware: the 68k code
(emulated by Emu68 on the Pi's CPU) and the V3D GPU are the limit.

## 0.1

- First AmigaOS 3.x port of Jedi Academy SP (OpenJK), with MiniGL and Vulkan
  builds.
