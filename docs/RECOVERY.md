# Backups, reverting, and recovery

[← README](../README.md) · [Troubleshooting](TROUBLESHOOTING.md)

## What is saved

Before a write, the engine reads the applicable flash contents twice, confirms consistent reads, saves an exclusive backup, durably syncs it and its receipt, and verifies the saved bytes before erase.

The app keeps its backups privately under:

```text
~/Library/Application Support/Spectrum Updater/Backups/
```

USB shared-flash backups use the separate `USB` subdirectory. Firmware import snapshots are temporary and are different from these retained backups. Replacing/removing the app release folder does not remove private backups.

Do not upload backups to this repository. A flash dump can contain calibration, device identity, board configuration, or other unit-specific data. Keep the original file and associated receipt/index records together.

## Scaler backup restoration

A scaler backup covers the complete 4 MiB FW2 window, not the whole scaler chip. Factory FW1 is outside that window and is preserved by normal update/restore operations.

The GUI offers only backups whose integrity and metadata match the selected monitor with a usable unique USB serial number. Placeholder serials are not adequate identification, and the USB port/location is not used as a substitute. Consequently, some units will have retained backups but no GUI restore choice.

The same installed-image and stock-target gates apply to CLI and GUI writes. Backups of custom firmware and of releases outside the list are kept as records only. To install a custom build again, choose its original file.

A restore is an actual maintenance/write operation. It performs profile checks, creates a new pre-restore backup, restores the FW2 contents, and verifies the written result. It needs stable power/data and the instructed power cycle.

## Reverting to a vendor release

When the monitor is still recognized and readable, select a supported original vendor file for the component you want to revert, review the model and connection, and install it through the ordinary workflow.

Only explicit release/model combinations are accepted. An older firmware filename does not imply that it is a compatible downgrade. Finish each component's power cycle before changing another component.

This is also the way back from custom firmware. The app recognizes an installed modified V108 Beta 3 and installs the vendor file over it.

## USB hub/PD backups

The engine backs up the entire supported shared USB SPI flash before writing a selected component. This preserves evidence and provides data for a reviewed recovery procedure.

**The app does not implement automatic restoration of an entire USB chip.** It does not offer a USB dump as a scaler restore. Where the shared layout is still valid and recognized, reinstalling a supported original hub or PD component is the intended normal route.

Factory/recovery partitions are preserved by the component planner, but power-loss fallback behavior is not certified on physical monitors by the offline tests. Do not describe the retained factory payload as a guarantee that a failed update will recover itself.

## Factory V107 snapshots

A first update saves an 8 MiB file under **Show Backups in Finder → Factory** with a separate receipt and log. It contains private device data and an empty or unfinished update slot. Restore cannot use it to reinstall V107. Never upload it, extract the factory firmware for installation or attempt a whole-chip rewrite. If the updater cannot rule out a partial write, it stops offering installation, restore and the normal restart prompt for that session. Keep power and USB connected if possible. Save the diagnostic log and private snapshot and seek qualified support before restarting.

If the monitor starts again and Information still shows V107, run **Factory V107…** again. It checks the factory image and the unfinished slot, writes the length page first if it is incomplete, and finishes the remaining pages without an erase. This has been tested in simulation only. It cannot help a monitor that no longer starts or connects over USB.

## If power or USB is lost

**During a scaler update**, two things limit the damage.

- **The boot loader checks the update slot.** All seven vendor releases, across the four models, contain the same loader. It starts the update slot (FW2) only when the slot’s checksum is right, and otherwise starts the factory copy (FW1). The updater never writes to the factory copy, and it writes in an order that keeps the checksum wrong until the last page is in place.
- **A failed update leaves the monitor’s processor stopped**, so it does not run half-written firmware. The screen stays black until you power-cycle the monitor.

After the power cycle the monitor should therefore start from its factory firmware, and the app can repair the slot. We confirmed this in simulation, with power cuts during erases and between page writes. **No monitor has confirmed it.** Real flash chips can behave differently when power fails in the middle of an operation.

### What to do

1. **The USB cable dropped out:** leave monitor power on and plug USB back into the same port. The app waits up to 10 minutes and continues the update.
2. **The monitor lost power while the app is running:** restore power and leave USB connected. The app finds the monitor and continues. If it asks for another power cycle, follow the prompt.
3. **The app closed or gave up:** power-cycle the monitor for 10 seconds, open the app, load the vendor firmware and choose Install. The app finds the unfinished slot and offers a [repair](UPDATE-GUIDE.md#repair-the-update-slot).
4. **The monitor does not start or does not appear over USB:** save the log and backups and look for help with that exact model. The remaining way is an SPI programmer connected to the flash chip, which means opening the case.

**During a USB hub or PD update**, a dropout stops the update. The factory hub firmware is kept, and an interrupted PD update can be finished by choosing the same PD file again. Whether the hub still appears over USB after an interruption is untested.

## If an operation fails

### Before erase/programming

A rejected image, model, chip, layout, or backup check prevents writing. Record the precise result and follow any session cleanup/power-cycle instructions. Resolve the identified cause rather than bypassing a validation check.

### After erase/programming has begun

Preserve the backup, receipt, and complete diagnostic result. Determine which component/phase failed and whether final readback succeeded. Let the running process finish its error handling before disconnecting anything, then follow its explicit cleanup/power-cycle instructions.

If the message says the update did not finish, power-cycle the monitor and use [the repair](UPDATE-GUIDE.md#repair-the-update-slot). Do not guess another model and do not rewrite the whole chip.

## Verification versus booting

A hash/readback success establishes byte integrity at the checked location. It does not prove successful boot, correct calibration, application of every secondary component, or improved display behavior. Complete the restart and confirm the component version/normal functionality afterward.

## Recovery research contributions

A useful recovery proposal explains the original layout, affected chip/partition, failure timing, preserved recovery data, and exact procedure used. Report what was observed on a real device versus inferred from code or a simulator. Read [FIRMWARE-RESEARCH.md](FIRMWARE-RESEARCH.md) before proposing new write routes.
