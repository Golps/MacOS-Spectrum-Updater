# Validation evidence and current limits

[← README](../README.md)

## 1.0.3 build 18

The command-line group of the write-session tests now has 58 cases. The new ones cover `replace-unlisted`: complete firmware outside the catalog is refused by the normal install, the repair and the custom route, and replaced only by its own command. Known firmware, a foreign boot loader, a wrong model and an incomplete factory copy stop it before any erase. A USB dropout in the middle resumes.

The stand-in for Beta 2 is a Beta 3 image with one changed header byte. We have no copy of the real Beta 2. If its layout differs from the seven known releases, the app treats the slot as damaged and offers the repair instead.

The 30-minute estimate comes from a published read speed. No update with this app has been timed. None of this has run on a monitor.

## 1.0.2 build 17

### Interrupted writes, repair and custom firmware

[test_write_session.c](../tests/test_write_session.c) runs the real write engine and command line against a simulated monitor whose flash changes during an erase, whose USB can drop out and whose power can fail.

| Group | Cases | What is checked |
| --- | ---: | --- |
| Power loss | 66 | Eight starting states of the slot. Power fails inside erases, after erases and at sampled points between page writes. The simulated loader must never start an incomplete image, and a repair must finish afterwards. |
| USB loss | 137 | Dropouts, replugs, a monitor restart during the write, refused access and a monitor that never returns. |
| Command line | 45 | The custom firmware rules, `install-custom`, `repair`, the guided power cycle and repeated writes. |

We also broke the engine on purpose in ten ways, one at a time: wrong erase order, a released processor after a failed write, a skipped backup comparison, a skipped factory check and others. The tests failed each time.

The image tests hash the boot loader in all seven vendor releases. All seven are identical, `5386154b866963e0f354c37605709d186f5c7eae9432401b1ac63eb80f43885b`, so the write order applies to all four models. That the factory copy in every monitor uses this loader is an assumption. It was only reported for V107.

The simulator models an erase as all zeros and then all ones. Real chips can stop at any mix of bits. None of this has run on a monitor.

### Factory V107

The new [memory-only first-update tests](../tests/test_first_update.c) run the CLI and scaler engine against a simulated registry and flash. They reject a synthetic factory image with the production pin, then substitute its digest in the test translation unit only. The macOS suite requires an original, hash-pinned Beta03 target. It checks authorization, dual reads, snapshot and receipt persistence, reconnect identity and timing, register changes, no erase, first-page order, failed transfers, complete readback and cleanup.

Tests also simulate changed snapshot or receipt contents, unexpected permissions and a register restore that acknowledged the command without restoring the original value. An uncertain first update cannot lead directly to a restart or another write from the app.

The tests also finish a first update with a placeholder serial, a C22018 chip, a hub reset before the planned unplug, a slot left partway through a write and an incomplete length page. They reject a slot with one missing bit that only an erase could restore. Cancel requests during the power-cycle wait stop before any write, and later ones are ignored. After each of the injected transfer failures, the remaining flash contents still qualify for a second run.

Outside the new path, tests reject a different stock D03 target and an unknown target before reaching USB. The first-update tests reject a high or ambiguous initial access register, a lost bit immediately before write enable, and unexpected changes during the planned power cycle.

The transfer-level campaign covers every request from the final JEDEC check through readback of the length page and first payload page. At each request it injects a hard error, a short reply, a lost acknowledgement after the device processed the request and a persistent disconnect. It checks for no subsequent write enable or programming, no erase, confinement to the intended two pages and a cleanup attempt.

The factory length is interpreted as the full package size including the CRC. The owner's actual V107 bytes are unavailable. A different layout, loader, digest or unsupported chip blocks this path. No new physical validation is claimed.

## 1.0.1 build 16

The [offline suite](https://github.com/Golps/MacOS-Spectrum-Updater/actions/runs/48906630461) and [macOS build and UI checks](https://github.com/Golps/MacOS-Spectrum-Updater/actions/runs/48906630458) passed for the application source used in this build. The tests include 776 guided UI checks across two window widths in light and dark modes, installation and restore confirmation text, failure handling, comparison identity, 29 scaler CLI scenarios and 17 USB CLI scenarios. The [gallery](SCREENSHOTS.md) shows simulated data. These checks do not establish physical monitor compatibility.

## Archived software validation

These results describe the packaged 1.0 build 15 source and prior unchanged protocol implementations. They were produced with offline simulators, test fixtures, stubbed CLI transports, and offscreen views. No monitor operation was performed to produce this publication package.

| Area | Recorded result | Evidence |
| --- | --- | --- |
| MStar scaler protocol | 21,058,882 assertions | [protocol-tests.json](validation/protocol-tests.json) |
| VIA USB/SPI protocol and planner | 1,536,900 assertions | [usb-protocol-tests.json](validation/usb-protocol-tests.json) |
| Scaler CLI automatic model authorization | 22 scenarios, 215 assertions | [auto-model-tests.json](validation/auto-model-tests.json) |
| USB CLI orchestration | 15 scenarios, 128 assertions | [usb-cli-tests.json](validation/usb-cli-tests.json) |
| Original vendor package import | 9 ZIPs, 38 assertions | [vendor-import-tests.json](validation/vendor-import-tests.json) |
| Supported model/profile rules | 16 checks | [model-profile-tests.txt](validation/model-profile-tests.txt) |
| Private backup/receipt behavior | 19 assertions | [managed-backup-tests.json](validation/managed-backup-tests.json) |
| Visible log formatter | 13 assertions | [update-log-tests.json](validation/update-log-tests.json) |
| Stock scaler image validation | 7 original scaler containers | [image-tests.json](validation/image-tests.json) |
| Fixed-page light/dark UI and step progression | 524 checks in the packaged build | [release-checks.json](validation/release-checks.json) |

Assertion counts include repeated low-level checks and fault-injection loops; they are not counts of physical devices or independent real-world update sessions.

The new documentation renderer and release archive are checked separately during repository preparation. The stored release evidence is retained as the original sanitized snapshot rather than presented as newly rerun hardware testing.

## Failure handling covered offline

- Corrupt/truncated files, wrong hashes, unknown releases, and incompatible target models.
- Installed-image authorization before write.
- Unsupported silicon/flash geometry and protected SPI state.
- Failed/short setup and transport operations, bounded busy waits, and readback mismatches.
- Dirty erase results, corrupt programming, stale backup comparisons, and invalid shared headers/layout.
- Writes outside a component's permitted range.
- Component entry-chunk/header commit ordering.
- Backup/receipt collisions and durability before writes.
- Partial log lines, path omission, semantic success/error display, stable scrolling, theme contrast, fixed-page fit, and current-step-only emphasis.

CLI tests replace native USB transports with memory-only stubs. ASan/UBSan applies to the relevant C protocol/CLI suites. The UI harness does not launch AppDelegate or discover a monitor.

## What has been physically observed

| Route / unit | Current evidence |
| --- | --- |
| ES07D03 scaler | User-reported successful physical flash with an earlier build, before build 17 changed the write order |
| ES07DC9 scaler and PD | One Beta 3 update and one PD 19.02 update [reported by mxfh](https://github.com/mxfh/spectrum-one-macos-firmware) with another Mac tool, on EF4018 scaler flash and EF3012 hub flash |
| ES07E30, ES07D02 scaler | Exact stock images/profile logic validated offline; real update sessions not yet documented |
| VIA hub/PD | Native backend implemented and offline tests passed; real macOS access/update behavior not yet tested |
| Power-loss factory fallback | Not certified by these tests |
| Custom firmware | Accepted offline by the rules above. niklas389 runs modified Beta 3 builds on two ES07D03 with a Linux tool. Not tried with this app |

A prior D03 update does not establish coverage for every revision or original factory image. A final flash readback does not prove boot success, application of secondary components, calibration, wake timing, or improved HDR/refresh transitions.

## Blank FW2 and interrupted updates

On December 22, 2026, [@ad-walker reported](https://github.com/Golps/MacOS-Spectrum-Updater/issues/3) a working ES07D03 on factory V107 with an all-`0xFF` FW2 read. A different tool completed the update. The owner reported a picture at 120 Hz and a missing USB hub at the last check. The hardware revision and JEDEC ID are unknown. The prevalence of empty slots is unknown. The separate first-update path remains unverified on hardware.

The [write-order proposal](https://github.com/Golps/MacOS-Spectrum-Updater/issues/4) motivated [a separate arithmetic test](../tests/test_fw2_selection.py). The [Beta03 firmware map](https://github.com/niklas389/dough_es07d03_firmware/blob/a809b6c63982c8419deeb0a2c2afc6dc1f65b622/docs/firmware-map.md#L52-L62) and [flash reference](https://github.com/niklas389/dough_es07d03_firmware/blob/a809b6c63982c8419deeb0a2c2afc6dc1f65b622/docs/flash-reference.md#L115-L132) describe a package CRC followed by a separate application CRC. A [December 18 analysis](https://github.com/niklas389/dough_es07d03_firmware/blob/75b2a20be87cccb6cc5ec57431bfe3a549706c52/docs/firmware-map.md#L79-L96) places both loader stages in factory flash. Comparison with the exact FW1 loader matters even when the target package is known.

The [pinned Beta03 check on macOS](https://github.com/Golps/MacOS-Spectrum-Updater/actions/runs/51449071868/job/158985643380) verified the first 64 KiB SHA256 as `5386154b866963e0f354c37605709d186f5c7eae9432401b1ac63eb80f43885b`. Our [partial AEON R2 decoder](../tests/test_beta03_loader.py) found a word load at `0x202D` with displacement `0x20`, the addition of four at `0x2033`, a call to `0x54CB` at `0x2042` and the conditional branch at `0x2048`. Stage two loads header fields with displacements `0`, `0x0C` and `0x14`. These are observations of the stock package. No factory image was supplied or distributed.

A [second macOS run](https://github.com/Golps/MacOS-Spectrum-Updater/actions/runs/51451127539/job/158992567769) confirmed formation of `0x400000 + 0x10000 + 0x20`, the initial FW2 base store and a zero-base store on the nonzero helper branch. The application comparison at `0x100059B` branches to `0x10007C1` on mismatch. None of the 1,344,629 ordered payload cuts after the length-page write gave a passing CRC for an incomplete Beta03 image. This model excludes arbitrary torn bits and DMA behavior.

If the loader adds four to the word at `0x410020` with 32-bit wraparound, `0xFFFFFFFF` requests three bytes from `0x400000`. With the reported CRC, three erased bytes yield `0x48647D00` and three zero bytes yield zero. Run `python3 tests/test_fw2_selection.py` for synthetic checks. Add `--beta03` after preparing the pinned fixtures to check the complete package, application CRC, and the zeroed first block with the original length page in place. The test prints a SHA256 of the first 64 KiB for comparison without sharing firmware.

The arithmetic test also checks every ordered target-byte prefix after the length page is complete, using the same initially erased slot. It compares the fast scan with full recomputation on small inputs. With 33, 34 or 35 bytes of the length page committed, the modeled request runs outside FW2. These cases remain unresolved. Real chips can program bits out of order, so passing this test cannot establish power-loss safety.

A torn length of `0xFFFFFFFC` would wrap to zero. The arithmetic cannot tell us whether the chip enters a zeroed state during erase, how the DMA engine handles zero or oversized requests, or what happens if the later CRC fails. Skipping an unnecessary erase and checking the length page immediately could reduce exposure to one scenario. A power cut can still interrupt that page before readback. A completed length page can also describe an incomplete image. The separate first update skips erase, checks each page, avoids duplicate programming and verifies all 8 MiB.

Earlier builds erased the first block while the prior length was still present, so a power cut could leave a slot the loader accepts. Build 17 restores the length page first in every scaler write. See [the write order](ARCHITECTURE.md#write-order). A signature recheck follows matching all-`0xFF` reads and never authorizes a write. The CLI and protocol tests cover failed probes, inconsistent reads, partial data, a blocked enable register and cleanup. The write-session tests add a power cut halfway through an erase.

For release review, check the factory fingerprint, chip ID, access timing and cleanup on a recoverable ES07D03. Under uninterrupted power and USB, verify the resulting version, picture, hub and a clean restart. Treat recovery after power loss as unknown. Any future recovery claim would need separate evidence covering incomplete programming, DMA failures and later boot stages.

## Outstanding work

1. Run this app’s hub access, power-cycle prompts, repair and custom route on a real monitor.
2. Document hub and PD updates on compatible physical units, including backup/readback/restart outcomes.
3. Document scaler updates on each additional model/controller/flash profile.
4. Establish original firmware evidence before adding D01/DCA or other targets.
5. Investigate recovery behavior with model-specific evidence rather than simulator assumptions.
6. Obtain maintainer Developer ID signing/notarization if desired for future public packages.

Use the [hardware-validation issue template](https://github.com/Golps/MacOS-Spectrum-Updater/issues/new/choose) to contribute precise positive or negative results.
