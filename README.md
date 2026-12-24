<div align="center">

<img src="docs/assets/logo.png" width="104" alt="Spectrum Updater logo">

# Spectrum Updater for macOS

**Update the firmware of supported Eve and Dough Spectrum IPS monitors from a Mac.**

[Download](https://github.com/Golps/MacOS-Spectrum-Updater/releases/latest) · [Update guide](docs/UPDATE-GUIDE.md) · [Compatibility](docs/COMPATIBILITY.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) · [UI gallery](docs/SCREENSHOTS.md) · [Contribute](CONTRIBUTING.md)

![macOS 13+](https://img.shields.io/badge/macOS-13%2B-222222?logo=apple)
![Apple Silicon and Intel](https://img.shields.io/badge/architecture-Apple_Silicon_%26_Intel-007AFF)
![Source 1.0.3](https://img.shields.io/badge/source-1.0.3-007AFF)
![MIT license](https://img.shields.io/badge/license-MIT-28A745)

</div>

![Spectrum Updater in dark mode](docs/assets/03-ready-dark.png)

*Current UI rendered with simulated connection and update states. Screenshots illustrate the workflow; they are not evidence of a hardware update.*

## What it does

Spectrum Updater brings firmware selection, connection detection, backups, installation, readback verification, and diagnostics into one native macOS app. Import an original vendor package, select the model printed on your monitor, and follow the on-screen steps. No Windows virtual machine is required.

- **Stock scaler updates**, including the HDMI/bridge components contained in supported scaler packages.
- **Separate USB hub and USB-C Power Delivery routes**, using the shared VIA flash layout where compatible hardware is identified.
- **Original ZIP, BIN, and supported USB EXE imports.** Windows installers are unpacked as data and are never executed.
- **Automatic USB connection discovery.** The main screen identifies a Spectrum monitor rather than its internal USB Billboard Device.
- **Checks before writing:** exact release hashes, image integrity, compatible installed firmware, supported flash geometry, and component layout.
- **Durable backups before erase**, followed by readback verification of the written area. Blocks that do not verify are written again, up to three times.
- **Recovery built in:** an update can continue after a USB dropout, and an unfinished update can be repaired later.
- **Custom firmware, at your own risk:** modified builds of V108 Beta 3 install behind a warning and a typed confirmation.
- **One-page interface**, light/dark appearance, a single current-step indicator, and permanently visible diagnostics.
- **Readable logs:** success/error colors and text markers, no selected file paths, and no jumping to the bottom while you read older entries.
- **Universal app:** Apple Silicon and Intel, macOS 13 or later.

Firmware is **not bundled**. This repository distributes the updater and original source code, not Eve/Dough firmware binaries.

## Current validation status

| Route | Evidence |
| --- | --- |
| Normal scaler update, ES07D03 | One physical update reported with an earlier build of this app, before the write order changed |
| Scaler (Beta 3) and PD (19.02), ES07DC9 | One physical update of each [reported by mxfh](https://github.com/mxfh/spectrum-one-macos-firmware) with another Mac tool |
| V108 Beta 3 on a V107 ES07D03 | One physical update [reported by ad-walker](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3) with another tool |
| Factory V107 option, repair, replacing unlisted firmware, custom firmware, recovery after an interruption, hub and PD updates in this app | Simulation only |

Results from other tools show that the monitors accept these updates. They do not prove this app’s version of the same steps. A supported profile does not cover every unit, factory firmware or flash chip. Unknown hardware is rejected before erase, and installed firmware outside the list needs its own confirmation. See [validation and limitations](docs/VALIDATION.md).

No firmware is written or supplied by this project. Vendor updates do not claim to resolve blackouts, HDR/refresh-rate transitions or wake delays.

### Keep power and USB connected

**Start only if the monitor and Mac can stay powered throughout the update.** On a MacBook, keep the lid open. Follow the app’s instructions for any planned restart.

If the USB cable drops out during a scaler update, plug it back in and the update continues. If power is lost, the monitor is expected to start from its factory firmware, and the app can then repair the update slot. We tested this in simulation, not on a monitor, so treat a power cut as a risk of a monitor that does not start. [If an update is interrupted](docs/RECOVERY.md#if-power-or-usb-is-lost)

### First update from factory V107 on an ES07D03

A monitor can work from its factory firmware (FW1) while the update slot (FW2) appears empty. [@ad-walker](https://github.com/ad-walker) [reported this on one ES07D03 running V107](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3). An unreadable slot can look the same.

**The normal installer and Restore stop on blank FW2** and the app offers a repair instead. For a monitor on V107, use the option below. For any other factory version, see [Repair the update slot](docs/UPDATE-GUIDE.md#repair-the-update-slot).

**Version 1.0.2 adds a separate Factory V107… option.** It is limited to the ES07D03 label, a matching factory image and loader, an unused slot (or one left by its own interrupted write), a supported flash chip, a single USB connection, and the original V108 Beta 3 package. Allow about 70 minutes. The app saves a private snapshot and prompts for a planned power cycle before writing. It skips erases, writes and checks the length page first, then verifies the whole chip. Restart again only when the app confirms success and prompts you. Restore cannot use the snapshot.

**Tested in simulation only.** The owner used a different tool. We have no physical validation of this route in Spectrum Updater. [Read the requirements and prompts](docs/UPDATE-GUIDE.md#factory-v107-first-update) and [what can stop the update](docs/TROUBLESHOOTING.md#fw2-appears-blank).

## Supported IPS model profiles

| Model on the monitor label | Display | Accepted scaler releases |
| --- | --- | --- |
| **ES07D03** | 27-inch 4K 144 Hz, matte | V105, V106, V108, V108 Beta 3 |
| **ES07DC9** | 27-inch 4K 144 Hz, glossy | Glossy V101, shared V108 Beta 3 |
| **ES07E30** | 27-inch 4K 144 Hz, Gorilla Glass | V108, shared V108 Beta 3 |
| **ES07D02** | 27-inch QHD 280 Hz, matte | QHD V101, QHD Beta 1 |

Hub **06A4** and PD **0A.89.17.02 / 0A.89.19.02** are catalogued for these profiles, subject to the mandatory controller, installed-scaler, flash, and layout checks. Hardware testing for these routes is outstanding.

**Not supported:** ES07D01, ES07DCA, Spectrum Black OLED models, firmware files other than the listed releases and [modified V108 Beta 3 builds](#custom-firmware), and installed scaler firmware with an unknown boot loader. A complete vendor release that is not on the list, such as Beta 2, [can be replaced](docs/UPDATE-GUIDE.md#replace-unlisted-firmware) after an extra warning. The QHD IPS model here is **280 Hz**; Spectrum Black 240 Hz models belong to a different OLED family. [Full compatibility matrix and source references →](docs/COMPATIBILITY.md)

## Download and open

1. Open [Releases](https://github.com/Golps/MacOS-Spectrum-Updater/releases/latest).
2. Download the macOS ZIP from the release assets and extract it. The Factory V107 option, repair and custom firmware need 1.0.2 or later.
3. Move **Spectrum Updater.app** to Applications, if desired, and open it.
4. Obtain the original firmware package appropriate to your monitor. **Find Vendor Firmware** in the app opens the [vendor links and supported file list](docs/FIRMWARE.md).
5. Follow the [update guide](docs/UPDATE-GUIDE.md).

The published binary is **ad-hoc signed, not Apple-notarized**. macOS may ask you to approve it in System Settings → Privacy & Security → Open Anyway after an initial launch attempt. There is no need to disable system security globally. Alternatively, [build the app from source](docs/BUILDING.md).

## The standard four-step workflow

| Step | What you do | What the app does |
| --- | --- | --- |
| **1 · Select monitor** | Select the label model and import original vendor firmware. | Identifies the exact release and checks the imported image. |
| **2 · Connect** | Connect the USB upstream data cable, choose the connection if needed, then select **Continue to Install**. | Detects the connection and lets you review the selected model and file. |
| **3 · Install** | For a scaler update, type the model from the label when prompted. Confirm the selection and keep power and USB connected. | Checks the installed profile, saves a verified backup, installs, and verifies the written bytes. |
| **4 · Finish** | Perform the requested DC power cycle; let any secondary update finish. | Explains restart and version checks; allows another loaded component to be selected. |

Only the current step has an accent-colored progress line. Completed steps retain neutral check marks. USB detection by itself does not authorize a write or uniquely determine the physical model.

![Connected monitor and review step](docs/assets/02-connected-dark.png)

For hub/PD updates, prefer a **direct USB-B data cable** and HDMI/DisplayPort for video. Disconnect downstream USB storage/accessories and power the Mac independently. Update one component at a time and complete its power cycle before starting the next.

## Which components does it update?

| Component | Route | Important detail |
| --- | --- | --- |
| Scaler | MStar ISP, supported FW2 image | Factory FW1 is preserved. Known stock releases, or a modified V108 Beta 3 through the custom route. |
| Included HDMI/bridge payloads | Inside the scaler package | The monitor applies included secondary updates after restart; there is no separate raw-HDMI file workflow. |
| USB hub | Native VIA vendor-control SPI | Requires a directly paired VL822Q7 controller and recognized shared-flash layout. |
| USB-C / PD | Native VIA vendor-control SPI | Writes the VL103 PD partition while preserving the hub and PD backup region. |

A smaller package such as Beta 3 does not erase the entire tail left by a larger package. Beta 3 also omits the trailing component that causes the on-screen `Processing update` stage. These are expected package differences, not proof of an incomplete update. [Technical details →](docs/ARCHITECTURE.md)

## Custom firmware

Owners who build their own firmware can install it with this app on the ES07D03, ES07DC9 and ES07E30.

**A custom build can leave you with a monitor that does not start. These monitors are no longer made.** Install one only if you trust its author and accept that risk.

1. Choose the custom `.bin` with **Choose Firmware File…**. The app warns you before it loads the file.
2. Type the model from the monitor’s label, read the second warning and type `CUSTOM`.
3. The app saves a backup, installs the build and verifies it like any other update.

The app accepts only a complete V108 Beta 3 in which nothing but the main program and the standby controller code has changed. The boot loader, the header, the component table and the data for the monitor’s other chips must match the vendor’s, and both CRC32 values must be right. These checks protect the start-up path and the other chips. They cannot tell whether the changes themselves are safe.

To go back, choose the original vendor file and install it the same way. [niklas389/dough_es07d03_firmware](https://github.com/niklas389/dough_es07d03_firmware) documents the firmware and contains tools that make builds in this form. [Rules for custom builds](docs/FIRMWARE-RESEARCH.md#building-firmware-this-app-accepts)

## Backups and verification

Backups are saved privately on the Mac before any erase. The app verifies backup integrity and keeps a receipt linking it to the selected connection and operation. Successful readback means the intended bytes were written; the monitor still needs to restart and apply any included secondary update.

Matching scaler backups can be offered for restoration when the monitor exposes a unique serial number. Many units expose a placeholder serial, so those device-specific restores are unavailable. USB whole-chip backups are retained for recovery/diagnosis but are **not** automatically restored by this app. Choose a compatible original component file to revert where the current layout can still be recognized. [Backup and recovery guide →](docs/RECOVERY.md)

## Building and testing

Apple Command Line Tools are required. The app uses native macOS frameworks and the system ZIP reader; no Homebrew packages are needed to run it.

```sh
git clone https://github.com/Golps/MacOS-Spectrum-Updater.git
cd MacOS-Spectrum-Updater
sh build.sh
```

The app is created at `build/Spectrum Updater.app`.

```sh
# No firmware downloads or monitor access:
python3 tests/test_fw2_selection.py
sh test-catalog.sh
sh test-ui.sh

# Optional full offline protocol suite; downloads pinned vendor test fixtures:
python3 tools/fetch_test_fixtures.py
sh build.sh
sh test.sh
```

Tests use memory-only transports and offscreen views. They do not flash a connected monitor. Python 3.10+ is recommended for developer tools. [Build, tests, CI, and release packaging →](docs/BUILDING.md)

## Help improve Spectrum firmware

The project started with an interest in making the update process accessible on a Mac and understanding opportunities to improve the Spectrum experience. The hardware offers room for careful exploration of wake responsiveness, input transitions, link handling, and USB-C behavior.

We welcome **AI-assisted firmware research**, independent reverse engineering, better protocol documentation, test harnesses, and reproducible hardware findings. Bring your own AI tools, but pair proposed changes with traceable evidence, device compatibility checks, and a practical recovery plan. The app is the tool that puts firmware on the monitor. The firmware itself belongs in its own project.

Start with [the firmware research guide](docs/FIRMWARE-RESEARCH.md), open a [research proposal](https://github.com/Golps/MacOS-Spectrum-Updater/issues/new/choose), or read [CONTRIBUTING.md](CONTRIBUTING.md). Better results come from sharing reproducible measurements and explaining what changed, not just sharing a binary.

## Research references and acknowledgements

- [@ad-walker](https://github.com/ad-walker) reported the [empty update slot and the short flash-access window on factory V107](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3), analysed the boot loader and [proposed the safe write order](https://github.com/Golps/MacOS-Spectrum-Updater/issues/4). The Factory V107 option exists because of that report, and every scaler write now restores the length page first for the same reason.
- [@mxfh](https://github.com/mxfh) published [spectrum-one-macos-firmware](https://github.com/mxfh/spectrum-one-macos-firmware), with verified scaler and PD updates on a glossy ES07DC9. It showed that some monitors use a Winbond flash chip and how macOS allows access to the USB hub.
- [@niklas389](https://github.com/niklas389) published [dough-monitor-tools](https://github.com/niklas389/dough-monitor-tools) and [dough_es07d03_firmware](https://github.com/niklas389/dough_es07d03_firmware): the MStar flashing protocol, the firmware map and the build tools that the custom firmware rules follow.
- [fwupd VIA plugin](https://github.com/fwupd/fwupd/tree/main/plugins/vli): VIA USB control protocol, VL822 headers, and VL103 shared-SPI layout references.
- [innoextract](https://github.com/dscharrer/innoextract): Inno installer stream-format references.
- [XZ format](https://tukaani.org/xz/xz-file-format.txt): framing used by the native exact-package importer.
- [Dough firmware announcement](https://www.reddit.com/r/doughcommunity/comments/15etlh9/firmware/) and [Spectrum One specifications](https://files.bbystatic.com/sZx8dgseD2pOvZWD8uQA0g==/Specifcations): vendor model and release references.

Protocol facts informed independent implementations in this repository. Referencing another project does not imply its endorsement or redistribution of its code. See [PROTOCOL.txt](PROTOCOL.txt) and [research references](docs/REFERENCES.md).

## Project map

```text
src/                    Native Swift UI, importer, backups, and C flash engines
tests/                  Offline protocol, image, importer, backup, and UI tests
tools/                  Fixture download, UI screenshots, and release packaging
docs/                   Update guides, compatibility, recovery, and research
docs/assets/            Logo and UI images
docs/validation/        Sanitized evidence from the packaged build
.github/                CI and issue templates
Info.plist              App metadata
build.sh                Universal macOS build
LICENSE                 MIT license for original source code
```

Independent community project. Not affiliated with or endorsed by Eve, Dough, VIA, or the referenced upstream projects. Original source is [MIT licensed](LICENSE); vendor firmware remains governed by its respective rights and terms.
