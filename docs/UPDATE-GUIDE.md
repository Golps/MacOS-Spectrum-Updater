# Updating a Spectrum from macOS

[← README](../README.md) · [Compatibility](COMPATIBILITY.md) · [Troubleshooting](TROUBLESHOOTING.md)

This guide covers source version 1.0.3, build 18. A normal ES07D03 scaler update has been reported on hardware with an earlier build, before the write order changed. The Factory V107 option, repairs, replacing unlisted firmware, custom firmware, hub and PD updates, and other monitor models still need physical validation with this app.

## Before you begin

- A Mac running **macOS 13 or later**, Apple Silicon or Intel.
- A model listed in [Compatibility](COMPATIBILITY.md). Read the model on the physical monitor label; the USB product name is not its model.
- A known original vendor firmware package. A file with a familiar filename is not enough: the app accepts its exact bytes/hash. The exception is a [custom build](#custom-firmware) of V108 Beta 3.
- **MacBook lid open.** With the lid closed, macOS sleeps when the monitor goes dark. The app refuses to start.
- Stable monitor power and Mac power. For Factory V107, hub or PD updates, power the Mac independently of the monitor's PD port.
- A direct USB upstream **data** connection. A video-only HDMI/DisplayPort cable cannot carry the updater's USB commands.
- Time to leave the operation uninterrupted and complete the power-cycle instructions. Allow about 30 minutes for a scaler update. That is an estimate from a [published read speed](https://github.com/niklas389/dough_es07d03_firmware/blob/main/docs/flash-reference.md), not a measurement with this app.
- **A second screen if you can.** If the Spectrum is the Mac’s only screen, it can go black and hide the app. The app warns you first. Turn on the Mac’s sound and do not play it through the monitor. One chime means the app needs you. Three chimes mean the operation has ended. After a scaler update, unplug the monitor’s DC power for 10 seconds then and reconnect it.

**A power loss while writing can leave the monitor unable to start.** The design should leave the factory firmware in charge, but no monitor has confirmed that. Start only when the Mac and monitor can stay powered and the USB connection is stable. [Read the interruption guidance](RECOVERY.md#if-power-or-usb-is-lost).

For hub/PD, prefer USB-B for data and HDMI/DisplayPort for video, and disconnect USB storage and accessories downstream of the monitor. Keep the monitor's DC power connected throughout writing.

## 1. Download and open the app

Use the versioned macOS ZIP on [Releases](https://github.com/Golps/MacOS-Spectrum-Updater/releases/latest), extract it and open **Spectrum Updater.app**. The Factory V107 option, repair and custom firmware need 1.0.2 or later. To build it yourself, see [Building](BUILDING.md).

The binary is ad-hoc signed and is not notarized by Apple. If macOS prevents opening it, first try to open it normally, then check System Settings → Privacy & Security for **Open Anyway**. The exact prompt depends on the macOS version and quarantine state. Building from source is another option.

## 2. Select the monitor model and firmware

![Initial selection screen](assets/01-select-dark.png)

At startup, **Select monitor** is the only highlighted step.

1. Select the model printed on your monitor label.
2. Click **Choose Firmware File…**.
3. Select an original supported vendor ZIP, `.bin`, or USB installer `.exe`.
4. Check the recognized component and version. For example, **V108 Beta 3** is the release name and **D03.V108T** is its technical identifier.

ZIPs are unpacked automatically. Supported USB installers are parsed as data, never executed, and load both the USB hub and PD files. The app stores private temporary snapshots of imported firmware and checks them before use. Normal app termination removes those snapshots.

Importing a second component keeps the previously loaded components. A new file for the same component replaces that component's selection. When multiple components are loaded, choose the desired component from the firmware menu.

The app includes no firmware binaries and does not download them automatically. **Find Vendor Firmware** opens the list of downloads in your browser. [Supported releases and vendor links →](FIRMWARE.md)

## 3. Connect and review

![Connection review screen](assets/02-connected-dark.png)

Connect the monitor's USB upstream data cable directly to the Mac. In the monitor's OSD, set **Select USB hub source** to the upstream Type-B or Type-C connection being used.

Detection is automatic. The display connection appears as **Spectrum monitor**, even if macOS calls the internal device **USB Billboard Device**. If more than one connection is detected, select the intended one, or temporarily connect only the monitor being updated.

With compatible imported firmware, the indicator moves to **Connect**. Once the connection is detected, review the model and component on the left and click **Continue to Install**. This advances to **Install**; it does not flash firmware.

USB discovery reads the macOS registry. It does not enter ISP mode or read/modify flash. The installed scaler profile is checked later when you start the update. Detection by itself does not prove that the selected physical model is correct.

## 4. Start installation

![Ready to install screen](assets/03-ready-dark.png)

Click **Install** for the selected component and read the confirmation. For scaler firmware, the app first asks you to type the model from the monitor’s physical label. This is intentionally independent of the model selected in the app: some stock scaler images are shared by multiple physical models, so installed firmware alone cannot always identify the label uniquely. The following dialog shows the model, component, version and available physical test evidence. For a normal update, check these before choosing **Back Up and Install**. For an ES07D03 showing V107, read the [separate first-update requirements](#factory-v107-first-update) before confirming either option.

A normal installation follows these steps.

1. Acquires the shared operation lock and keeps the Mac and its display awake.
2. Checks the selected model against recognized installed scaler firmware. When the installed image is shared across model profiles and the target narrows compatibility, the engine also requires the matching physical-label confirmation before erase.
3. Identifies supported flash/controller geometry and, for hub/PD, the directly paired USB controller and shared-flash layout.
4. Reads the required flash contents twice and checks that they match.
5. Creates an exclusive, durable backup and receipt and verifies the backup.
6. Erases only the permitted region/sectors, programs the component, and performs readback verification. Blocks that do not verify are written again, up to three passes.
7. Ends the hardware session and tells you what to do next.

An unknown image, incompatible profile, unsupported chip/layout, protected SPI status, failed transfer, or failed backup check stops the operation. Rejected pre-write checks do not justify bypassing the model or geometry restrictions.

### Prompts you may see during a scaler update

| Prompt | What to do |
| --- | --- |
| **Unplug monitor DC power** | The running firmware refused flash access. Nothing has been written. Unplug only the DC cable and follow the next prompts, or choose **Cancel**. |
| **Reconnect the USB cable** | USB dropped out while writing. Leave monitor power on and plug USB back into the same port within 10 minutes. The update continues. |
| **Power cycle the monitor** | The monitor restarted during the write. Unplug DC for 10 seconds and reconnect it. The update continues. |

One chime plays when you need to act. Three play when the operation ends.

### Factory V107 first update

This is a **separate, simulation-tested route**. Only consider it if the physical label says **ES07D03**, Information shows **V107**, and you have the original **V108 Beta 3 (1169-E771)**. Normal installation and Restore will stop on a blank update slot. For a failed normal update, use [the repair](#repair-the-update-slot) instead. It can finish its own interrupted write.

Allow about 70 minutes. Reading the chip is slow: expect about 30 minutes before the unplug prompt and about 15 more after reconnecting before the first write. These are estimates from a [published read speed](https://github.com/niklas389/dough_es07d03_firmware/blob/main/docs/flash-reference.md) on Linux.

1. Use a separately powered Mac with an internal display or a second screen. Connect only one Spectrum, directly. Leave the data cable in place. The paired USB bridge is required. A placeholder serial is fine.
2. After typing the physical label, choose **Factory V107…**. Review the warning. **Cancel** is the default. **Check V107 and Install** authorizes the update to start after the planned restart if every check passes.
3. Keep power connected while two full reads are compared. The app checks the exact factory image, loader, update slot and chip. It saves a private 8 MiB snapshot and receipt in **Show Backups in Finder → Factory**. This is evidence for diagnosis. Restore cannot return the monitor to V107.
4. **Only when the app says “Unplug monitor DC power”**, remove that DC cable. Keep USB attached. Wait until the prompt changes to **Reconnect monitor DC now**. The app waits for at least ten seconds of absence. A sound plays when it is time to act. The app waits up to an hour for you to unplug, then up to 30 minutes for you to reconnect. **Cancel** works until power returns. If the monitor’s hub resets by itself, the app asks you to unplug again.
5. Reconnect DC once. Do not unplug anything again until verification and cleanup finish. The app checks the returning connection, requests access and rechecks the full chip against the saved snapshot. If the checks pass, it writes the length page first, checks every programmed page and verifies all 8 MiB.
6. If the app confirms successful verification and cleanup, follow the final power-cycle instructions. Confirm the Information screen, picture and USB hub. If anything fails, keep the log and private snapshot and read [Recovery](RECOVERY.md). Never upload a snapshot to an issue. If the monitor starts again and still shows V107, reopen the app and choose **Factory V107…** again to finish the update.

The owner who reported success used a separate tool. We have not verified a successful first update on physical hardware with this app. See [Validation](VALIDATION.md).

### Repair the update slot

The app offers this when the update slot is empty, damaged or left unfinished. An empty slot can be normal on a monitor that was never updated.

1. Load the vendor firmware for your model and choose **Install**. If the app already reported the problem, choose **Review Repair**.
2. Type the model from the label and choose **Repair Update Slot**.
3. The app checks that the monitor’s factory firmware is complete and, when it is a known release, that it belongs to the selected model. Then it saves the slot for diagnosis, writes it again and verifies it.

The repair stops before writing if the factory firmware is incomplete, because the monitor would have nothing to fall back on. The saved slot cannot be restored. This route has been tested in simulation only. On an ES07D03 whose Information screen shows V107, choose **Factory V107…** instead.

### Replace unlisted firmware

Some monitors run a vendor release that this app does not know, such as Beta 2 from the 2023 open beta. The normal installation stops before writing, because it cannot tell which model that firmware is for.

1. Complete the power cycle the app asks for, choose **Review Installation** and install again.
2. Type the model from the label and read the warning. **Cancel** is the default. Choose **Back Up and Replace** to continue.
3. The app checks that the installed firmware is complete and has the vendor’s boot loader. It also checks that the factory firmware is complete and, when it is a known release, that it belongs to the selected model. Then it saves a backup, writes the vendor firmware and verifies it.

**You can’t go back to the unlisted release with this app.** Restore accepts only listed releases, so the backup is kept as a record. We have no copy of Beta 2, so this route has been tested in simulation with a stand-in only.

### Custom firmware

Read [the risks in the README](../README.md#custom-firmware) first. Choose the custom `.bin` like any other firmware file. The app warns you when it loads the file. At installation you type the model from the label and then the word `CUSTOM`. A backup is saved first.

To go back to vendor firmware, choose the original vendor file and install it. This route has been tested in simulation only.

## 5. Read progress and diagnostics

![Installation progress example](assets/04-installing-dark.png)

The app reports operations such as reading, erasing, programming, and verifying. Percentages apply to the **current operation phase**, so a new phase starts its own progress range.

Diagnostics stay visible. Green checks indicate successful checks/results; red crosses indicate errors. Text markers preserve meaning without relying on color alone. File paths and raw command arguments are omitted from the visible log.

If you scroll up, new messages preserve your position. When you are already at the bottom, the log follows new messages. **Copy Log** copies the visible sanitized diagnostics. Review any diagnostic text before sharing it publicly.

Do not disconnect monitor DC power or USB during writing. The screen may go black during maintenance, and USB devices connected through the monitor may be unavailable. Let the app finish. Keeping the Mac awake does not protect against an unplugged cable, a crash, or a forced shutdown.

## 6. Complete the power cycle

![Finish and restart instructions](assets/05-finish-dark.png)

When instructed:

1. Unplug the monitor's **DC power cable** for at least **10 seconds**.
2. Reconnect power and allow the monitor to restart.
3. Keep USB connected.
4. If `Processing update` appears, let it finish, then perform another 10-second DC power cycle.
5. Click **I've Finished the Power Cycle** when you have completed the instructions.

The monitor's front power button is not a substitute for the instructed DC power cycle.

Some supported scaler packages contain trailing secondary components that produce `Processing update`; **V108 Beta 3 does not contain the trailing component**, so that stage is absent. The absence is expected for Beta 3.

## 7. Check the result

![Completed update](assets/06-complete-dark.png)

You can close the app after finishing the power cycle. To continue, choose another component or file directly on the left. No extra confirmation is needed to finish.

A successful app result confirms programming/readback, not that the monitor has finished booting the new firmware. Check the scaler version in the monitor's information screen after restart. USB firmware versions may be displayed separately, depending on its OSD firmware.

Comparison is offered only for the same monitor and a matching vendor file loaded in this session. After a backup-only restore, use the completed readback result and check the monitor after restart. Reconnecting a monitor without a unique serial can make comparison unavailable.

The app's optional **Compare Installed Firmware** command reads and compares the selected component. It enters maintenance; follow any cleanup/power-cycle instructions after comparison. It is not just an OSD lookup.

Test normal display, wake, input switching, and USB behavior for your own use. No particular release is promised to fix a symptom.

## 8. Update another component, if needed

Choose another loaded component from the firmware menu, review Connect again, continue to Install, and repeat. Use the latest appropriate scaler package first, then hub, then PD where those updates are needed and the hardware checks allow them.

Do not start another component until the preceding component's power cycle is complete. The app does not perform one unattended update of all components, and it checks for already-matching firmware rather than rewriting it unnecessarily.

## If the operation stops

![Verification error and recovery advice](assets/07-error-dark.png)

**Open Recovery Guide** opens the [recovery page](RECOVERY.md) in your browser. The **Help** menu links to every guide. **Show Backups in Finder** opens the local backup folder. The app can restore a matching scaler backup when it can uniquely identify the monitor. USB backups are retained for diagnosis. If your monitor lacks a unique serial, use a compatible vendor file to revert. After an unfinished scaler update, use [the repair](#repair-the-update-slot).

A failed operation offers an action specific to that step. Complete any required power cycle before returning to review. Retrying a comparison only reads firmware. To retry a write, review the selection and confirmation again.

Keep the complete result and identify whether it stopped **before** or **after** erase/programming began. Follow the app's cleanup and power-cycle instructions. Read [Troubleshooting](TROUBLESHOOTING.md) and [Recovery](RECOVERY.md) before retrying. Do not substitute another model's firmware or bypass an unsupported-chip error.

*All UI images on this page are offscreen renders of the real presentation code using simulated data.*
