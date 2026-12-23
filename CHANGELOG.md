# Changelog

## 1.0.2 — build 17

- Add a separate, explicitly confirmed first update for the reported ES07D03 V107 factory image and stock V108 Beta 3. Save an 8 MiB diagnostic snapshot, check the returning monitor, skip erases, write the length page first and verify the whole chip. Hardware validation is pending.
- Accept placeholder USB serials and the 16 MiB C22018 chip in the first update. The full-chip comparison, single connection and matching USB route are still required.
- Finish a first update that stopped partway by running it again. It continues only when every existing byte fits stock Beta 3 without an erase.
- Wait up to an hour for the monitor to be unplugged, play a sound when action is needed and allow Cancel until power returns. A hub reset before the unplug repeats the prompt.
- Keep the Mac’s display awake during all maintenance, because a blanked output can put the scaler in standby and reset the monitor’s hub.
- Show the normal power-cycle step when a first update verified but its session cleanup failed.

- Explain the need for uninterrupted power and USB and the limits of recovery after an unexpected interruption.

- Explain matching all-`0xFF` scaler reads and recheck the scaler signature before reporting a possibly empty FW2 slot. Normal installation and restore stay blocked on blank slots.
- Include the original register value, attempt number and elapsed time in flash-access diagnostics.
- Add offline tests based on [@ad-walker’s V107 report](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3) and [loader research](https://github.com/Golps/MacOS-Spectrum-Updater/issues/4).

## 1.0.1 — build 16

- Apply the installed-model and stock-target policy to both scaler CLI modes and backup restoration.
- Verify USB flash cleanup and skip relocation of an exact active factory hub image.
- Route failed operations back to their own step and check monitor identity before comparison.
- Use supported macOS CI runners and link packaged guides to the build commit.
- Show readable release names, component details and testing status in the existing flow.
- Separate completion from installation and clarify recovery after interruptions.
- Open backups in Finder and explain when a saved scaler backup can be restored.
- Physical validation limits remain unchanged.

## 1.0 — build 15

### App and workflow

- Native universal macOS app for Apple Silicon and Intel; macOS 13+.
- Four explicit older IPS model profiles: ES07D03, ES07DC9, ES07E30, ES07D02.
- Stock vendor ZIP/BIN/USB-EXE import without bundled firmware or executing Windows installers.
- Independent scaler and VIA hub/PD routes, automatic private backups, and readback verification.
- Automatic registry-only USB discovery with a friendly Spectrum monitor label.
- Single-page layout, permanent diagnostics, readable light/dark styling, and original icon.
- Visible logs omit selected paths/commands, color success/error results, and preserve scroll position.
- Unchanged connection polls no longer redraw the controls.
- Step progression starts at Select monitor; Connect remains current until Continue to Install; only the current step is accented.

### Protocol and validation

- D03 C22017/C22018 geometry and corrected vendor ISP sequence retained.
- Explicit installed-image/model authorization and stock-only target policy.
- Separate VIA shared-SPI planning with preserved factory/other-component partitions and bounded failure handling.
- Offline scaler/VIA protocol, CLI, image, importer, backup, and UI evidence included.

### Known limits

- USB hub/PD physical updates and macOS paired-hub access remain unvalidated.
- Physical validation on DC9, E30, and D02 units is not yet documented.
- ES07D01, ES07DCA, OLED families, arbitrary images, and unknown installed firmware are excluded.
- Raw USB whole-chip automatic restoration is not implemented.
- The binary is ad-hoc signed and not Apple-notarized.
- This version installs stock firmware and includes no custom blackout/wake fix.
