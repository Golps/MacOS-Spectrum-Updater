import Foundation

@main enum UpdateWorkflowTests {
    static func main() {
        let cases: [(FailedOperation, RecoveryAction)] = [
            (.fileImport, .chooseFile), (.discovery, .refresh), (.install, .reviewInstall),
            (.restore, .reviewBackups), (.comparison, .retryComparison)
        ]
        for (operation, action) in cases {
            precondition(RecoveryAction.next(for: operation, needsCycle: false, canCompare: true) == action)
            precondition(RecoveryAction.next(for: operation, needsCycle: true, canCompare: true) == .acknowledgeCycle)
            precondition(RecoveryAction.next(for: operation, needsCycle: true, canCompare: false) == .acknowledgeCycle)
        }
        precondition(RecoveryAction.next(for: .comparison, needsCycle: false, canCompare: false) == .reviewSelection)
        for slot in [UpdateSlot.blank, .damaged, .incomplete] {
            for operation in [FailedOperation.install, .restore] {
                precondition(RecoveryAction.next(for: operation, needsCycle: true, canCompare: false, slot: slot, canRepair: true) == .acknowledgeCycle)
                precondition(RecoveryAction.next(for: operation, needsCycle: false, canCompare: false, slot: slot, canRepair: true) == .reviewRepair)
                precondition(RecoveryAction.next(for: operation, needsCycle: false, canCompare: false, slot: slot, canRepair: false) == .chooseFile)
            }
            precondition(RecoveryAction.next(for: .discovery, needsCycle: false, canCompare: false, slot: slot, canRepair: true) == .refresh)
            let review = slot.review(model: "ES07D03", port: "fixture-b", release: FirmwareCatalog.beta03)
            precondition(review.contains("ES07D03 · USB port fixture-b") && review.contains("simulation only") && review.contains("cannot use the saved slot"))
        }
        // Complete firmware outside the catalog returns to an ordinary install.
        precondition(RecoveryAction.next(for: .install, needsCycle: true, canCompare: false, slot: .unlisted, canRepair: true) == .acknowledgeCycle)
        precondition(RecoveryAction.next(for: .install, needsCycle: false, canCompare: false, slot: .unlisted, canRepair: true) == .reviewInstall)
        precondition(RecoveryAction.next(for: .install, needsCycle: false, canCompare: false, slot: .unlisted, canRepair: false) == .chooseFile)
        precondition(!UpdateSlot.unlisted.needsRepair && !UpdateSlot.usable.needsRepair && UpdateSlot.damaged.needsRepair)
        let outside = "FW2 holds complete firmware outside the catalog, SHA256 ab. The normal installation cannot match it to a model. Nothing erased."
        precondition(FailureNotice.explanation(outside).contains("Beta 2") && FailureNotice.describe(.install, output: outside).title == "Stopped before writing")
        let replace = UnlistedFirmware.warning(model: "ES07D03", port: "fixture-b", release: FirmwareCatalog.beta03)
        precondition(replace.contains("USB port fixture-b") && replace.contains("can’t go back") && replace.contains("simulation only"))
        precondition(UnlistedFirmware.remains("USB request failed. Nothing erased.") && !UnlistedFirmware.remains("FW2 is incomplete. After"))
        precondition(!UnlistedFirmware.remains("FW2 does not hold unlisted firmware with the stock boot loader."))
        precondition(!UnlistedFirmware.remains("Programming and full erase-span readback succeeded.\nSession cleanup errors: 1."))
        for link in HelpLink.allCases {
            let page = link.rawValue.split(separator: "#")[0]
            precondition(FileManager.default.fileExists(atPath: "docs/" + page), link.rawValue)
            precondition(link.url.scheme == "https" && !link.title.isEmpty)
        }

        let slots: [(String, UpdateSlot)] = [
            (outside, .unlisted),
            ("FW2 appears blank. Both 4 MiB reads returned only 0xFF. Nothing erased.", .blank),
            ("Current FW2 validation failed: Current FW2 footer invalid", .damaged),
            ("Programming 1/2\nUSB request failed\nFW2 is incomplete. After the power cycle", .incomplete),
            ("FW2 read check failed. Nothing erased.", .usable),
            ("FW2 holds a complete image and needs no repair.", .usable),
            ("Independent FW2 reads differ; nothing erased.", .usable)
        ]
        for (output, slot) in slots { precondition(UpdateSlot.after("Reading 1/2\n" + output + "\nISP session ended.") == slot) }

        // Ordinary writes may ask for a power cycle or for the cable.
        let unplug = "Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt."
        let lost = "USB connection lost while writing. Keep monitor power connected. Reconnect USB to the same port. The update continues by itself."
        let again = "Flash access refused after the restart. Unplug monitor DC power for 10 seconds, then reconnect it. The update continues by itself."
        let restored = "USB connection restored. Continuing the same write."
        func walk(_ steps: [(String, SessionPrompt?)]) {
            var prompt: SessionPrompt?
            for (line, next) in steps {
                prompt = SessionPrompt.next(prompt, line: line)
                precondition(prompt == next, line)
                prompt = SessionPrompt.next(prompt, line: "Reading 1/2")
                precondition(prompt == next)
            }
        }
        walk([(unplug, .disconnect), ("Power cycle: keep monitor DC disconnected for 10 seconds.", .hold), (unplug, .disconnect),
              ("Power cycle: keep monitor DC disconnected for 10 seconds.", .hold),
              ("Power cycle: reconnect monitor DC now. Keep power and USB connected until finished.", .reconnect),
              ("Monitor detected again. Keep power and USB connected.", nil), (lost, .cableLost), (restored, nil)])
        walk([(restored, nil), (again, nil), (lost, .cableLost), (again, .restart), (restored, nil), (lost, .cableLost)])
        precondition(SessionPrompt.allCases.filter(\.canCancel) == [.disconnect, .hold, .reconnect])
        precondition(SessionPrompt.allCases.filter { !$0.needsAttention } == [.hold])

        let custom = FirmwareCatalog.custom(sha256: String(repeating: "ab", count: 32))
        precondition(custom.isCustom && custom.component == .scaler && custom.canFlash && custom.models == FirmwareCatalog.beta03.models)
        precondition(!FirmwareCatalog.entries.contains { $0.isCustom } && !FactoryStep.offered(model: "ES07D03", release: custom))
        precondition(CustomFirmware.confirmed(" custom ") && !CustomFirmware.confirmed("") && !CustomFirmware.confirmed("ES07D03"))
        precondition(CustomFirmware.importWarning.contains("isn’t from the monitor’s maker") && CustomFirmware.installWarning.contains("Type CUSTOM"))

        func device(_ id: String, _ serial: String) -> MonitorConnection {
            MonitorConnection(registryID: id, locationID: "port", product: "Fixture", serial: serial)
        }
        let original = device("1", "UNIT-A")
        let target = ComparisonTarget(release: FirmwareCatalog.beta03, monitor: original, hadUniqueSerial: true)
        // A backup-only restore has no vendor snapshot to compare.
        precondition(!target.matches(original, uniqueSerial: true, hasSnapshot: false))
        precondition(!target.matches(nil, uniqueSerial: false, hasSnapshot: true))
        precondition(!target.matches(device("2", "UNIT-B"), uniqueSerial: true, hasSnapshot: true))
        precondition(!target.matches(original, uniqueSerial: false, hasSnapshot: true))
        precondition(target.matches(device("3", "UNIT-A"), uniqueSerial: true, hasSnapshot: true))
        let anonymous = ComparisonTarget(release: FirmwareCatalog.beta03, monitor: device("4", ""), hadUniqueSerial: false)
        precondition(anonymous.matches(device("4", ""), uniqueSerial: false, hasSnapshot: true))
        precondition(!anonymous.matches(device("5", ""), uniqueSerial: false, hasSnapshot: true))
        let d03 = UpdateReview.message(model: "ES07D03", port: nil, firmware: "Scaler · V108", component: .scaler)
        precondition(d03.contains("about 30 minutes"))
        precondition(d03.contains("one ES07D03") && !d03.contains("USB port"))
        precondition(d03.contains("A power loss can prevent startup") && d03.contains("Automatic recovery is unknown"))
        let hub = UpdateReview.message(model: "ES07D02", port: "fixture-b", firmware: "USB hub 06A4", component: .hub)
        precondition(!hub.contains("minutes"))
        precondition(hub.contains("ES07D02 · USB port fixture-b") && hub.contains("USB hub 06A4") && hub.contains("simulation only"))
        let restore = UpdateReview.message(model: "ES07E30", port: nil, firmware: "V108", component: .scaler, restoring: true)
        precondition(restore.contains("restore the saved scaler backup") && restore.contains("Tested offline"))
        let failures: [(FailedOperation, String, String)] = [
            (.install, "Unsupported. Nothing erased.", "Stopped before writing"),
            (.install, "Independent FW2 reads differ; nothing erased.", "Stopped before writing"),
            (.install, "Shared SPI changed since its backup. Nothing further erased.", "Update interrupted"),
            (.install, "USB programming and complete shared-SPI readback succeeded.\nUSB session cleanup errors: 1.", "Session cleanup failed"),
            (.install, "Shared-SPI programmed chunk failed readback.", "Verification failed"),
            (.restore, "Current FW2 validation failed", "Stopped before writing"),
            (.install, "Backup SHA256: hash\nUSB request failed.", "Update interrupted"),
            (.restore, "Erasing 1/4\nUSB failure", "Writing stopped"),
            (.install, "Programming 4/4\nPost-program full-span verification failed.", "Verification failed"),
            (.install, "Verifying 2/4\nUSB failure", "Verification failed"),
            (.install, "Programming and full erase-span readback succeeded.\nSession cleanup errors: 1.", "Session cleanup failed"),
            (.install, "Programming 1/4\nUSB request failed\nFW2 is incomplete. After the power cycle", "The update did not finish"),
            (.restore, "Verifying 1/4\nfailed readback\nFW2 is incomplete. After the power cycle", "The update did not finish"),
            (.install, "Backup SHA256: hash\nPower cycle cancelled. Nothing programmed.\nNo flash write started. Nothing erased.", "Stopped before writing"),
            (.install, "Backup SHA256: hash\nScaler setup register did not read back correctly.\nNo flash write started. Nothing erased.", "Stopped before writing"),
            (.comparison, "Installed FW2 differs from selected file.", "Comparison stopped")
        ]
        for (operation, output, expected) in failures {
            precondition(FailureNotice.describe(operation, output: output).title == expected)
        }
        let explanations = [
            ("Power cycle cancelled. Nothing programmed.", "wrote nothing"),
            ("The MacBook lid is closed. Open it. Nothing sent.", "Open the MacBook"),
            ("FW2 is incomplete. After the power cycle", "partly written"),
            ("FW2 holds a complete image and needs no repair.", "normal installation"),
            ("The factory copy (FW1) is not a complete image. Repair needs it", "nothing to fall back on"),
            ("The factory copy (FW1) belongs to another model than ES07D03.", "another model"),
            ("Something new.", "See Diagnostics")
        ]
        for (output, expected) in explanations { precondition(FailureNotice.explanation(output).contains(expected), output) }
        let fw2Cases = [
            ("FW2 appears blank. Both 4 MiB reads returned only 0xFF.", "never updated"),
            ("FW2 appears blank. Both 4 MiB reads returned only 0xFF.", "choose Factory V107…"),
            ("FW2 read check failed. Scaler signature recheck failed.", "signature check failed"),
            ("Current FW2 validation failed: Current FW2 footer invalid", "failed validation")
        ]
        for (prefix, explanation) in fw2Cases {
            let output = "Reading 4194304/4194304\n" + prefix + " No backup saved. Nothing erased.\nISP session ended."
            precondition(FailureNotice.fw2ReadExplanation(output)?.contains(explanation) == true)
            for operation in [FailedOperation.install, .restore] {
                let notice = FailureNotice.describe(operation, output: output)
                precondition(notice.title == "Stopped before writing")
                precondition(notice.advice.contains("No backup saved"))
                let cleanup = FailureNotice.describe(operation, output: output + "\nSession cleanup errors: 1.")
                precondition(cleanup.advice.contains("Cleanup failed"))
            }
        }
        precondition(FailureNotice.fw2ReadExplanation("Independent FW2 reads differ; nothing erased.") == nil)
        precondition(FailureNotice.fw2ReadExplanation("Image: /tmp/FW2 appears blank.bin") == nil)
        precondition(FailureNotice.fw2ReadExplanation("Automatic model identification could not recognize") == nil)
        for model in ["ES07D03", "ES07DC9", "ES07E30", "ES07D02", "unknown"] {
            for release in FirmwareCatalog.entries {
                let eligible = model == "ES07D03" && release.id == "beta03"
                precondition(FactoryStep.offered(model: model, release: release) == eligible)
            }
        }
        precondition(FactoryStep.warning.contains("Restore cannot") && FactoryStep.warning.contains("simulation only"))
        precondition(FactoryStep.warning.contains("starts the write automatically"))
        var factory = FactoryStep.reading
        let prompts: [(String, FactoryStep)] = [
            ("Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt.", .disconnect),
            ("Power cycle: keep monitor DC disconnected for 10 seconds.", .hold),
            ("Power cycle: reconnect monitor DC now. Keep power and USB connected until finished.", .reconnect),
            ("Monitor detected again. Keep power and USB connected.", .checking),
            ("Programming 0/1344628", .writing)
        ]
        factory.consume(prompts[2].0)
        precondition(factory == .reading)
        for (line, next) in prompts {
            factory.consume(line)
            precondition(factory == next && !factory.message.isEmpty && !factory.title.isEmpty)
        }
        factory.consume(prompts[0].0)
        precondition(factory == .writing)
        // A hub reset before the unplug asks again instead of moving on.
        var blinked = FactoryStep.hold
        blinked.consume(prompts[0].0)
        precondition(blinked == .disconnect && blinked.needsAttention)
        precondition(FactoryStep.allCases.filter(\.canCancel) == [.disconnect, .hold, .reconnect])
        precondition(FactoryStep.allCases.filter(\.needsAttention) == [.disconnect, .reconnect])
        let begun = "V107 preflight: checking\n"
        for (output, title) in [
            ("V107 stopped before programming. Nothing programmed.", "Stopped before writing"),
            ("Programming 0/1344628\nUSB request failed", "First update interrupted"),
            ("First-update length page failed readback.", "Verification failed"),
            ("V107 programming and full 8 MiB readback succeeded.\nSession cleanup errors: 1.", "Session cleanup failed")
        ] {
            precondition(FailureNotice.describe(.install, output: begun + output).title == title)
        }
        precondition(!FactoryStep.needsRecovery(begun + "V107 stopped before programming. Nothing programmed."))
        precondition(FactoryStep.needsRecovery(begun + "Programming 0/1344628\nUSB request failed"))
        precondition(FactoryStep.needsRecovery(begun + "Session cleanup errors: 1."))
        precondition(FactoryStep.needsRecovery(begun))
        precondition(!FactoryStep.needsRecovery("No bridge. Nothing sent."))
        let matched = begun + "V107 programming and full 8 MiB readback succeeded.\n"
        precondition(FactoryStep.verified(matched + "Session cleanup errors: 1."))
        precondition(!FactoryStep.verified(begun + "Programming 0/1344628\nSession cleanup errors: 1."))
        precondition(FactoryStep.recoveryMessage.contains("before restarting") && FactoryStep.recoveryMessage.contains("again to finish"))
        print("Factory V107 routing, power prompts and failure notices passed.")
        print("Confirmation and failure-phase checks passed.")
        print("Failure actions, power-cycle gates and comparison identity checks passed.")
    }
}
