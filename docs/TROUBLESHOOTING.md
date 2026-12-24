# Troubleshooting

[← README](../README.md) · [Update guide](UPDATE-GUIDE.md) · [Recovery](RECOVERY.md)

## No monitor connection is detected

1. Confirm a USB **data** cable connects the monitor's upstream USB-B or USB-C port to the Mac. HDMI/DisplayPort video alone cannot carry the update protocol.
2. Match the monitor's **Select USB hub source** setting to that upstream port.
3. Use a direct connection rather than a dock, KVM, or external hub.
4. Try **Refresh Connection** after changing the connection.
5. With multiple monitors connected, disconnect the others to simplify selection.

Detection reads the macOS USB registry. It cannot prove compatibility with a listed model before installation's installed-firmware check.

## macOS shows USB Billboard Device

That is the internal USB controller's product name. The updater presents it as **Spectrum monitor** in the main workflow. Select the actual model from the monitor label; do not interpret the USB product string as a different Spectrum model.

## The app will not open

The release app is ad-hoc signed and is not Apple-notarized. After attempting to open it, check System Settings → Privacy & Security for **Open Anyway**, if offered. Do not disable system security globally. Confirm macOS 13 or later and download the app asset, not only the GitHub source archive. You can also build from source.

## The selected file is not recognized

The importer accepts a fixed catalog of original vendor files, ZIP packages, and USB installers. It validates exact size and SHA256; filenames alone are not trusted.

Possible causes include a different vendor release, an incomplete download, a repacked archive, or a renamed unrelated image. Get the original package and check [FIRMWARE.md](FIRMWARE.md). A supported extracted BIN can be accepted even when an unrecognized archive wrapper cannot.

A custom `.bin` is accepted only as a complete V108 Beta 3 with an unchanged boot loader and unchanged data for the other chips. See [the rules](FIRMWARE-RESEARCH.md#building-firmware-this-app-accepts).

## The MacBook lid is closed

Open the lid and keep it open during the update. The monitor goes dark while it is updated. With the lid closed, macOS then has no display left and goes to sleep, which stops the update.

## Firmware does not match the selected model

Use the model on the physical label. Do not try another model to make the file pass. Shared release compatibility is explicit in the catalog; the app does not infer it from similar names.

If the monitor runs a complete release that the app does not know, such as Beta 2, the app offers to [replace it](UPDATE-GUIDE.md#replace-unlisted-firmware). If it still refuses, report the exact version shown on the monitor and the log instead of bypassing the check.

## The screen is black and I can’t see the app

This can happen when the Spectrum is the Mac’s only screen. Leave power and USB connected and wait. A scaler update takes about 30 minutes. One chime means the app needs you, usually to reconnect the USB cable or for a power cycle. After three chimes the operation has ended: unplug the monitor’s DC power for 10 seconds and reconnect it. If you hear nothing, connect another screen before you unplug anything.

## FW2 appears blank

A monitor may be running factory firmware in FW1 while FW2, the separate 4 MiB update slot, appears empty. [@ad-walker reported this on one ES07D03 with V107](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3) using a separate tool. A read fault can also return only `0xFF`.

Version 1.0.2 distinguishes these results. Version 1.0.1 may instead report an invalid FW2 footer or a profile mismatch.

| Result | What it means |
| --- | --- |
| FW2 appears blank | Both complete reads returned only `0xFF`. The scaler signature was readable before and after. The updater still cannot verify the contents or the model. |
| FW2 read check failed | Both reads returned only `0xFF` and the signature recheck failed. Check the direct USB data connection and selected upstream port after maintenance ends. |
| Independent FW2 reads differ | The snapshots disagree. The updater cannot use either as a backup. |
| Current FW2 validation failed | The slot contains data that failed the installed-image checks. A missing length alone cannot establish that the slot is empty. |

For a blank or invalid slot, the app offers [a repair](UPDATE-GUIDE.md#repair-the-update-slot) with the vendor firmware you loaded. The other two results point to a reading problem, so no repair is offered.

These checks stop ordinary scaler backup, installation and restore before flash setup. The app can retain a private log and pending record. It creates no new restorable image in these cases. An existing backup cannot override the installed-image check.

Wait for maintenance to finish and follow the displayed restart instructions. Keep the label model, firmware version, connection route and any JEDEC ID shown in Diagnostics. Use **Copy Log** and remove personal details before sharing. Keep raw flash dumps private.

### Factory V107 is unavailable or stops

Only a physical **ES07D03** with Information showing V107 and the original **V108 Beta 3** can use [the separate first-update review](UPDATE-GUIDE.md#factory-v107-first-update). Multiple devices, a different chip, an unrecognized factory image or FW2 data from anything other than this route’s own unfinished write prevent it. A placeholder serial does not. Do not change the selected model.

If the first update stopped while writing and the monitor starts again on V107, choose **Factory V107…** again. It keeps the pages that already match and writes the rest. Reopen the app first.

A power-cycle timeout, **Cancel** or a different USB route ends the operation before anything is written. Reconnecting before ten seconds repeats the unplug prompt. If it stopped while waiting, restore monitor power. If programming began or write status is uncertain, keep the private snapshot and log and follow [Recovery](RECOVERY.md). The snapshot cannot restore V107.

## Flash-access enable mismatch

This is a later step, after a verified backup. The updater requires the entire requested register value to read back correctly. Version 1.0.2 logs the original, requested and observed values, attempt number and milliseconds since the updater began ISP preflight. The clock starts after opening the USB bridge, so it cannot measure time since DC power or USB discovery.

One V107 owner reported different readings early and late in startup. The timing window and cause are unknown. The owner observed success about 0.2 seconds after USB detection. This is a single observation, not a deadline. The app retains its existing 200 ms and 50 ms entry waits. A narrower window can cause a safe stop. The factory route always asks for a DC cycle before programming. Every other scaler write asks for one only when the running firmware refuses flash access. The app logs time from detection of the returning bridge to successful setup. Never try to time a normal installation to power-on. Keep the setup readings and note changes in USB hub visibility after restart.

## Unsupported JEDEC chip or geometry

A chip may have a valid ID but no supported geometry/configuration profile. The operation stops before erase when this is detected. Document the reported ID and exact model; do not substitute a guessed flash size. Supported scaler chips are Macronix C22017/C22018 and Winbond EF4017/EF4018. A chip with write protection switched on is refused, and the app never changes those settings.

## Paired hub/controller/layout could not be validated

The hub/PD engine requires the selected billboard's direct compatible hub ancestor, VL822Q7 silicon, supported SPI, consistent headers, and valid PD identity/checksum. An unrelated hub, OS access denial, ambiguous legacy PD layout, SPI protection, or unsupported hardware causes rejection.

These routes still need physical validation. Passing offline tests is not a reason to force them through an unknown controller or layout.

## IOKit USB error or short transfer

The operation can stop when macOS denies access, the device disconnects, a command fails, or the returned length differs from what the protocol requires. Inspect the surrounding log to determine whether writing had begun.

Do not repeatedly retry a transfer failure mid-update or disconnect power while writes are still active. Follow the cleanup/power-cycle message after the process ends. If erase/programming occurred, preserve the backup and logs and follow [Recovery](RECOVERY.md).

## Processing update never appears

V108 Beta 3 contains 10 components and lacks the trailing secondary-update component. It normally does not show that on-screen stage. Larger supported packages, including V108, carry the trailing component and may show it after restart. The presence or absence of the message by itself is not a success/failure test.

## A flash dump differs from the firmware file at its tail

The updater erases only the rounded target image span, not all remaining FW2 bytes. Installing a smaller package over a larger one leaves data beyond that span in place, matching the observed vendor behavior. Compare the image's intended bytes and erase region; don't classify an expected retained tail as corruption.

## The app succeeds but the monitor still shows the old version

Finish the requested 10-second **DC power** cycle. If a secondary update appears, let it finish and power-cycle again. Programming/readback verifies flash bytes; it does not complete the monitor's restart for you. Different components may expose versions in different OSD fields.

The optional comparison re-enters maintenance and reads the selected component; it is not a passive version display. Follow cleanup instructions afterward.

## HDR/120 Hz transitions still go black, or wake remains slow

Vendor firmware does not fix these, and this project does not supply firmware that does. To research these behaviors, share reproducible measurements in a [firmware research proposal](FIRMWARE-RESEARCH.md), including source, input, modes, and timing.

## Backup restoration is unavailable

Many monitors expose a placeholder serial such as `0000000000000001`. A USB location is not a reliable device identity. The app therefore will not offer device-specific scaler backup restore for those units. Backups are still retained privately; use a recognized compatible vendor scaler file to revert when the current firmware remains readable/recognized.

USB backups are not offered as raw whole-chip automatic restore. See [Recovery](RECOVERY.md) for the limits.

## The log reports an error after a successful-looking write

Treat cleanup, receipt, or verification errors as errors. A completed programming phase is not the whole operation. Preserve the complete visible result and note whether final readback passed, whether the session ended, and what restart instructions appeared.

## The update did not finish

The update slot was only partly written. Power-cycle the monitor. It should start from its factory firmware. Then load the vendor firmware and choose **Review Repair**. [What to do after an interruption](RECOVERY.md#if-power-or-usb-is-lost)

## The menu or picture stays dead after a power cycle

[niklas389 found](https://github.com/niklas389/dough-monitor-tools#recovering-a-wedged-monitor) that turning the monitor off from some desktop apps, such as Twinkle Tray, can leave an ES07D03 stuck across power cycles. Installing the same firmware again did not help. Installing a different version did, for example V106 over Beta 3, and then going back. If USB still works, this app can do the same with two vendor files.

## Filing a useful issue

Include:

- App version/build, macOS version, and Apple Silicon/Intel.
- Monitor label model and current scaler version.
- Target component and exact firmware release.
- Cable route and monitor USB source setting.
- Whether the failure was import, detection, validation, backup, erase, programming, verification, or cleanup.
- The sanitized **Copy Log** output and steps to reproduce.

Review logs before posting. Remove serial numbers, private file paths, account names, and unrelated device information. Do not upload a raw flash dump, vendor binary, or private backup in a public issue.
