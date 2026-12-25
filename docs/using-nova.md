# Using NOVA

[Home](../README.md) · [First-time installation](installation-first-time.md) · **Using NOVA** · [Features](features.md) · [Webcam](webcam.md) · [Languages](languages.md) · [Troubleshooting](troubleshooting.md)

This guide assumes your camera has already been prepared once (see the
[first-time installation](installation-first-time.md)). Everything below is just files on the SD card.

---

## What you need

- A GX80 / GX85 / GX7 Mark II that has been **prepared for NOVA** (once).
- The **NOVA release** for your camera ([Download](../README.md#download)).
- An **SD card**. Any card is fine for photos and normal video; for the higher bitrates use a **V60 or faster** card.
- A computer with an SD card reader.
- *Optional:* Python 3.8 or newer, for the `nova_card.py` helper that checks every file for you.

## Installing NOVA on the card

A NOVA release is one archive, `NOVA-<version>.zip` (for example `NOVA-1.0.0.zip`). Installing and updating work the
same way.

### The easy way: unpack by hand

1. Put the SD card in your computer.
2. Unpack **everything** in the archive to the **top level of the card** – not into a folder. Afterwards the card
   looks like this:

   ```
   DCIM\               your photos and videos (made by the camera)
   GX80LDR.BIN         NOVA loader (picks firmware 1.2 or 1.3)
   NOVA12.BIN          NOVA for firmware 1.2
   NOVA13.BIN          NOVA for firmware 1.3
   NOVALUTS.BIN        films and built-in LUTs
   NOVALANG.BIN        translations
   THEME2UI.BIN        menu theme
   THEMEDCW.BIN        menu theme
   NOVA-MANIFEST.json  list of files and checksums
   README.txt          short instructions
   LUTS\               your own LUTs (optional, you create this folder)
   NOVA.CFG            your settings (NOVA creates it)
   ```

3. Eject the card safely, put it in the camera and switch on.

### The careful way: `nova_card.py`

`nova_card.py` (in `tools/release/`) uses only standard Python. It checks the archive, backs up what is on the card,
copies the new files and reads every file back.

```
python nova_card.py verify  NOVA-1.0.0.zip
python nova_card.py install NOVA-1.0.0.zip E:\              (Windows: the card's drive letter)
python nova_card.py install NOVA-1.0.0.zip /Volumes/LUMIX   (macOS)
python nova_card.py install NOVA-1.0.0.zip /media/you/LUMIX (Linux)
```

| Command | What it does |
|---|---|
| `verify <zip>` | checks every file in the archive |
| `install <zip> <card>` | checks, backs up to `NOVA-backup/<date-time>/`, copies, reads back. Never touches `NOVA.CFG` or `LUTS` |
| `status <card>` | shows the installed version and whether every file is intact |
| `remove <card>` | moves NOVA's files to `NOVA-removed/<date-time>/`; photos, videos and `LUTS` stay (`--keep-settings` keeps `NOVA.CFG`) |

For safety it only writes to a folder that contains `DCIM` (a camera card). On a brand-new card, take one photo
first. `--dry-run` shows what would happen; `--force` skips the card check.

## First start

1. Put the card in and switch on. The camera starts as usual.
2. A small chip shows **"NOVA ●●○ starting"** and then **"✓ NOVA ready"** for about two seconds, then fades away.
   (You can change this in *Interface > Start-up indicator*: Off, LED, Screen, LED + Screen.)

<p>
  <img src="images/screens/startup-starting.png" alt="Live view with the NOVA starting chip" width="45%">
  <img src="images/screens/startup-sequence.png" alt="The four stages of the start-up chip" width="30%">
</p>

## Opening the menus

| You want to… | Do this |
|---|---|
| open **NOVA's menu** | **hold MENU/SET** (or DISP. / Fn1: *Interface > Open NOVA with*) |
| open the **S9-style menu** | short **MENU/SET** press, when *Interface > Menu style* = *Lumix S9* |
| open the **camera's normal menu** | short **MENU/SET** press, when *Menu style* = *NOVA* (the default) |
| peek at the picture while adjusting | **DISP.** inside NOVA's menu |
| close | half-press the shutter, or the **×** in the corner |

**Touch:** tap a row, drag to scroll, swipe in from the left edge to go back. Numbers open a sheet with large
− / + buttons and a slider (hold − or + to repeat).

<p>
  <img src="images/screens/home.png" alt="NOVA home screen" width="45%">
  <img src="images/screens/adjust-sheet.png" alt="Adjust sheet with large buttons" width="45%">
</p>

### NOVA's menu at a glance

| Tile | What is inside |
|---|---|
| **Film** (left) | the film shelf, fine-tune, grain, tone tuner, colour mixer |
| **Live LUT** | Real-Time LUTs: built-in and your own `.cube` files |
| **Video** | 29:59 limit, hidden qualities, 4K bitrate, open gate, 4K 24p, Synchro Scan, audio |
| **Exposure & Focus** | EC in M, Auto ISO limits, minimum shutter speed, exposure offset, AF point scope |
| **Overlays** | frame guides, darkening outside the frame, safe area |
| **Interface** | language, menu style, start-up indicator, touch, night mode, NOVA Fn, camera menu theme |
| **Tools** | NOVA settings, reset, USB webcam, save / check camera settings |
| **About** | NOVA version, firmware, shutter count |

### The S9-style menu

Switch it on in *Interface > Menu style > Lumix S9*. Then a short MENU press opens one menu for **all camera
settings** (tabs Photo, Video, Custom, Setup, Playback), a **NOVA** tab and **My Menu**. Settings that need the
camera's own screen (for example Photo Style) open that screen and come back to the same row.

### Favorites for films and LUTs

- **Films:** in the film shelf, press **PLAY** for the detail screen, move to **Favorite** and press **SET**. Starred
  films appear on the **FAV** shelf tab.
- **Live LUTs:** highlight a LUT on the **Live LUT** screen and press **PLAY** to star/unstar it; with touch, tap
  **Favorite** in the preview panel. Starred LUTs appear in the **Favorites** section at the top of the list.
- **Quick selection:** from NOVA Home, press **PLAY** or tap **LUT favorites**. Use the dial or arrows to
  highlight a favorite and press **SET**, or tap its row. **DISP.** lets you cycle through just your favorites live.
  In Live LUT, press **Fn1** or tap **Favorites** / **All LUTs** to switch lists.
- Favorites are saved in `NOVA.CFG`.

### Switch a film, LUT or recipe on and off while previewing

On the film shelf press **DISP.** (*Try live*), or on the Live LUT or Recipes screen press **DISP.** (*Peek*), to
shrink the menu to the live strip with the picture visible. Use ◂ / ▸ to change the selection live, then press
**PLAY** — or tap the name in the strip — to switch the selected film, LUT or recipe off and on for comparison.
Leaving the strip with **DISP.** or a half-press re-applies the selected effect.

<p>
  <img src="images/screens/s9-photo.png" alt="S9-style menu, Photo tab" width="45%">
  <img src="images/screens/s9-mymenu.png" alt="My Menu" width="45%">
</p>

## Settings

NOVA **saves your settings automatically** to `NOVA.CFG` on the card, a couple of seconds after a change, once the
menu is closed. You never need to save by hand.

- **Keep settings when updating:** do nothing; releases never contain `NOVA.CFG`.
- **Same settings on another card:** copy `NOVA.CFG` over.
- **Reset everything:** *Tools > Reset NOVA settings* (it asks first), or delete `NOVA.CFG` on the computer.
- Files named `NOVA.RUN`, `NOVA.NEW` and `NOVACS01.BIN`, `NOVACS02.BIN`, … also belong to NOVA. Leave them.

### Recipes: named looks from the SD card

*Tools > Recipes* opens a read-only picker for up to eight **named looks** written by the NOVA Android exporter
([MINH-99](https://github.com/Minh9897/nova-mobile)) into `NOVAREC\R1.NVR` … `NOVAREC\R8.NVR` on the card. A recipe
replaces only the image look fields — film, variant and strength, Live LUT (built-in or `LUTS\<STEM>.CUB`), LUT base and
opacity, film WB and manual WB shift, stills grain level/type, tone tuner and the eight-band colour mixer — and leaves
exposure, native WB mode, video modes/bitrate, texture, frame guides, touch, language, favourites, Fn assignments and
My Menu alone, so omitted fields cannot reset unrelated camera settings.

- **Card layout:** one file per slot, absence = empty. The filename alone chooses **R1 … R8**. Custom LUTs go in the
  existing `LUTS\` folder with 8.3 names (for example `LUTS\WARM.CUB`). Recipe files are
  at most 512 bytes, LF only, with a final `crc32=` line; a damaged or missing asset is reported in the picker and is
  never applied as a partial look.
- **Preview and commit:** highlighting a valid slot previews it live; moving quickly ends on the newest selection.
  All eight slots fit on one screen. The dial and left/right arrows skip empty and broken slots when a usable look
  exists. Use up/down or tap a **CHECK** row to see what went wrong. **APPLIED** marks the original matching look;
  **Preview** is temporary. The **Apply** button appears only when the preview is ready.
  **DISP.** enters the peek strip: ◂ / ▸ step recipes live and **PLAY** switches between the preview and the original.
  Press **DISP.** again to return to the list. **SET** commits the displayed look and returns to shooting. **Back**,
  half-press, menu dismissal, card removal or a failed apply restore the original look. Uncommitted previews never
  leave an applied marker; a stills-grain hook is only installed after a committed recipe, not while browsing.
- **Recording / card safety:** the picker refuses entry or commit while recording, during an unsafe start, or when the
  filesystem is unavailable/busy. If recording starts during a preview, the preview is cancelled and the original look
  restored before capture.
- **Saving:** only a successful SET marks the normal `NOVA.CFG` autosave; it is written when the menu closes and the
  camera is safe to write. LUT opacity is saved as `lut_opacity` (older configs without it keep 100%), and a committed
  card LUT records only that LUT's selected base. If saving is deferred or fails, the look is applied in RAM but is not
  claimed as saved.
- **Fn button:** assign **Recipe picker** in *Interface > NOVA Fn* (last entry of the function list) to open the picker
  directly from shooting.

<p>
  <img src="images/screens/recipes-normal.png" alt="Recipes picker with valid slots and applied marker" width="49%">
  <img src="images/screens/recipes-empty.png" alt="Recipes picker explaining where to copy recipe files" width="49%">
</p>
<p>
  <img src="images/screens/recipes-error.png" alt="Recipes picker showing a damaged recipe diagnostic" width="49%">
</p>

The machine-readable catalog for the Android exporter (film keys, variant names, built-in LUT names, V-Log companion
rules and conflicts) is generated by `developer/gen/mkrecipe_catalog.py` from `src/looks.c` and the release
`NOVALUTS.BIN`; the current extraction is in `developer/docs/recipe-catalog.json`.

Video modes (open gate, 4K 24p, hidden quality, 4K bitrate) are re-applied at start-up only if the camera is set up
for them; otherwise they stay off and NOVA shows a note.

## Preset metadata in JPEG files

When a film, Live LUT, tone tuner, colour mixer or grain setting is active, NOVA writes the active preset into the
JPEG's XMP APP1 segment after the shot has finished (about 4 seconds after the last shot/burst on the card). It uses
the camera's unused Exif padding, so the image, file size and scan data are unchanged; RAW files are not modified.

Fields are in the `nova` XMP namespace (`https://github.com/Minh9897/nova/ns/1.0/`):
`nova:Film`, `nova:FilmVariant`, `nova:FilmStrength`, `nova:LUT`, `nova:LUTOpacity`, `nova:LUTBase`, `nova:Grain`,
`nova:Tone`, `nova:ColourMixer`, `nova:FilmActive`, `nova:LUTActive`. Use `exiftool -a -G1 -s photo.JPG` to see them.
Bursts queue up to 8 frames; if a card is removed or a frame is already gone, the metadata write is skipped safely.

## Updating

1. Download the new `NOVA-<version>.zip`.
2. **Drag its files onto the SD card** and let the computer replace the old ones (or run
   `nova_card.py install`).
3. Done. Your settings and your `LUTS` folder are kept. You never need the installer again for updates (it carries
   the NOVA release that was current when it was built, so a newer release is simply copied to the card).

## Turning NOVA off

- **For one start:** hold **DISP.** while switching on. Next time NOVA is back.
- **Completely:** take the card out, delete or rename `GX80LDR.BIN`, or run `python nova_card.py remove <card>`.
- **For good, with Panasonic's firmware back:** open the installer and choose **Remove NOVA**
  ([how](installation-first-time.md#removing-nova)).

NOVA itself never stores anything in the camera, so switching it off needs nothing more. Only the one-time
preparation changed the camera's firmware, and *Remove NOVA* undoes that.

## If a start goes wrong

If a start with NOVA does not finish (the camera froze, the battery was pulled), the **next start skips NOVA** so the
camera starts normally. The start after that tries NOVA again and says so in the chip. See
[Troubleshooting](troubleshooting.md).
