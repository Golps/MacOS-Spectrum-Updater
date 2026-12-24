# Architecture and update routes

[← README](../README.md) · [Detailed implementation notes](../ARCHITECTURE.txt)

## Layers

```mermaid
flowchart TD
    UI[Native Swift AppKit interface] --> Import[Exact vendor-package importer]
    UI --> Backup[Private backup manager]
    UI --> CLI[Bundled C engine]
    Import --> Catalog[Known release and model catalog]
    CLI --> Scaler[MStar scaler ISP]
    CLI --> USB[VIA shared-SPI backend]
    Scaler --> FW2[Scaler FW2 and included secondary payloads]
    USB --> Hub[VL822Q7 hub payload and headers]
    USB --> PD[VL103 PD partition]
```

## Interface and orchestration

`App.swift` manages selection, private import snapshots, registry-only discovery, confirmation, process output, and the four-step workflow. `GuidedUI.swift` is a pure presentation view that can be tested/rendered without device access. `UpdateLog.swift` buffers partial process lines and produces sanitized semantic events.

Periodic discovery doesn't redraw an unchanged connection. Presentation updates are idempotent. There is no outer page scroll view; only the diagnostics log scrolls. New log messages preserve the reader's scroll position unless they are already following the bottom.

## Importer and catalog

`FirmwareCatalog.swift` identifies exact firmware hashes and permitted models. `VendorImport.swift` recognizes pinned original ZIPs and USB installers. ZIP extraction uses the system reader with bounded output and a private snapshot. USB EXEs are never executed: pinned raw LZMA2 streams are framed as XZ for Apple's Compression decoder, then extracted payload hashes are checked.

The catalog isn't a generic “any BIN” input. Target authorization and installed-image compatibility are separate checks. Shared images establish compatibility, not an independently verified physical label.

## Scaler engine

`protocol.c` implements the MStar ISP sequence with strict transfer lengths and bounded setup handling. `image.c` validates image structure, outer/application CRC32, staged main-build CRC16, and component CRC16 values. `files.c` handles hashes and durable/exclusive backup files.

Supported scaler flash is Macronix C22017/C22018 and Winbond EF4017/EF4018, with a fixed FW2 update window at `0x400000–0x800000` on both chip sizes. Factory FW1 is preserved. Normal installs cover the rounded image span and verify it; smaller images retain the flash tail beyond it. A scaler restore covers all FW2 from a validated backup. Both read every protection register first and never change one.

Included secondary components travel as unchanged bytes in the stock scaler container. The monitor applies the relevant components after restart. This is why a scaler package can include an HDMI/bridge update without a standalone raw-HDMI backend.

### Write order

The boot loader starts FW2 only when a CRC-32 over the number of bytes in its length word, at `0x410020`, comes out zero. An erased length word shortens that CRC to the first three bytes of FW2, and three zero bytes would pass. Erasing a block takes it through all zeros.

`write_blocks` therefore works in this order:

1. If the first three bytes of FW2 are already zero, erase block 0.
2. Erase block 1, write the length page at `0x410000` and read it back.
3. Erase the other blocks, program every remaining page and verify the whole span.

At every step either the length word is right and the image fails its CRC, or the first bytes are not zero. The loader then keeps starting FW1. [ad-walker’s analysis](https://github.com/Golps/MacOS-Spectrum-Updater/issues/4) led to this order. Blocks that do not verify are erased and written again, up to three passes. If the image is still incomplete, `sp_finish` leaves the processor stopped instead of letting it run.

### Interruptions, repair and custom firmware

`write-session.c` owns the part between a saved backup and a verified write. `protocol.c` only knows one open USB session.

- **Flash access refused:** ask for a power cycle, open the same monitor again, compare FW2 with the saved copy, then write.
- **USB lost while writing:** wait up to 10 minutes for the same monitor on the same port, check the flash chip ID, compare block by block and write only what differs.

`repair` is a separate command for an FW2 slot without a valid image. It requires a complete FW1 image. When FW1 is a known release, it must fit the model on the label. The damaged slot is saved with a receipt marked `restorable: false`.

`replace-unlisted` writes stock firmware over a complete vendor container whose hash is not in the catalog. Its first block must be the common boot loader. FW1 must pass the same checks as for a repair, because the installed image cannot name its model. The label confirmation and its own acknowledgement are mandatory, and the full slot is backed up first.

`install-custom` takes a modified Beta 3 only. `image.c` pins the loader, the header without its application CRC, the component table and the component data to the vendor’s hashes, checks both CRCs and unpacks the main program. The ordinary install and restore commands never accept such a file. [Rules for custom builds](FIRMWARE-RESEARCH.md#building-firmware-this-app-accepts)

### First update from factory V107

`first-update.c` implements an opt-in operation with its own CLI verb. The ordinary flash, backup, restore and USB paths never fall through to it. Only the physical ES07D03 label, stock V108 Beta 3 target and a supported flash chip qualify. All of them use the same 8 MiB window, and nothing above it is read or written. The [owner's report](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3) did not identify the flash chip.

Before setup, compare two complete reads. Require the reported factory SHA256 over exactly `0x145774` bytes including the CRC, bounded application and package CRCs, a first 64 KiB identical to Beta03 and an FW2 slot that can become the target without an erase. A blank slot qualifies. So does a first update that stopped partway: every bit the target needs set must still be set, and everything past the target must be blank. Save an exclusive, synced 8 MiB snapshot and a receipt marked `restorable: false`. It stays outside the restore catalog. The factory hash is never a firmware target.

After a planned disconnect, require the same USB serial string, product, port, directly paired bridge, JEDEC ID, one new registry ID and ten seconds of observed absence. Many units report a placeholder serial, so the serial is a consistency check and not an identity. The snapshot comparison decides. A shorter absence repeats the prompt, because the hub can reset by itself. SIGTERM and SIGINT cancel only during this wait, while the USB device is closed. Keep the ordinary ISP entry waits, signature, JEDEC, register readback and zero-status check, then compare all 8 MiB with the snapshot. Require a real transition of the access bit and reject an all-ones read. Recheck the saved file and receipt after the planned cycle, verify access before each write-enable request and confirm the original access register at cleanup. A changed byte or missed access window stops the operation. Startup discovery remains passive.

Following [ad-walker’s proposal](https://github.com/Golps/MacOS-Spectrum-Updater/issues/4), this path has no erase. Check and program `0x410000` first, immediately verify all 256 bytes, skip that page in the remaining pass and check each other page before and after programming. Finish by comparing all 8 MiB including FW1 and the untouched tail. There is no automatic retry of a program operation. Running the first update again skips pages that already match and finishes the rest in the same order. Power-loss and boot recovery remain unknown.

## USB hub/PD engine

`vli.c` implements a separate vendor-control SPI protocol and pure flash planner. `vli-cli.c` adds model authorization, a read-only installed-scaler check, paired-hub opening, consistent shared-flash reads, backup receipt creation, programming, and final verification.

The selected `2109:8886` billboard must have the compatible immediate USB2 device ancestor `2109:2822`. `macos.c` uses normal IOKit access; no root helper, driver seizure, or kernel extension is added. macOS keeps its own driver on the hub, so an exclusive open is refused there. Control requests work without one, and the engine continues with them. Any other refusal stops the route.

Runtime silicon and flash checks are mandatory. The planner requires valid factory hub and current PD metadata, bounded payloads, and consistent linked headers. It rejects unknown/ambiguous layouts and protected SPI configurations.

| Shared-flash region | Role |
| --- | --- |
| `0x0000` | Factory/root hub header |
| `0x1000` | Update hub header |
| `0x1800` | Factory-header recovery copy |
| `0x2000` | Factory hub payload; updated payload is placed after its rounded span |
| `0x20000–0x28000` | Active PD partition |
| `0x30000` | Retained PD backup region |

If the active unlinked factory header and payload match the selected vendor image exactly, the hub plan is unchanged. A linked update must pass the independent update-header checks. After any attempt to enable SPI writes, bounded cleanup verifies idle status and a cleared write-enable latch before restoring controller registers. Cleanup failures are reported even when the original operation failed.

A hub update preserves factory payload and PD partitions, writes payload data first and the entry chunk last, then commits update/root-link headers. A PD update changes only its permitted partition and preserves adjacent hub/backup data. Before each erase, the sector is rechecked against the saved snapshot. A sector that does not verify is written again, up to three times. Programming/readback is bounded and final verification compares the complete SPI plan.

The component planner also rejects handcrafted plans that change forbidden bytes. No whole-chip erase or implicit SPI protection removal is implemented.

## Operations and backups

One shared lock covers app/CLI hardware operations. Host and display idle sleep are inhibited during maintenance. A blanked display can put the scaler in standby, which resets the monitor’s hub. The engine refuses to start with the MacBook lid closed, because macOS sleeps there without another display. Signal guarding reduces ordinary process interruption but cannot protect against power loss, forced termination, a host crash, or an unplugged cable.

Backup files are exclusively created, verified through their open inode, and durably synced with receipts before any erase. GUI restore eligibility additionally depends on integrity metadata and a unique device serial. Scaler and USB backups are separate; raw USB whole-chip restore is not exposed.

## Validation boundary

The tests demonstrate implementation behavior against image fixtures, memory-only USB/SPI models, injected failures, and offscreen UI states. They do not certify macOS hub-driver coexistence, physical controller behavior, model-specific secondary update behavior, or power-loss fallback. [Evidence and outstanding validation →](VALIDATION.md)
