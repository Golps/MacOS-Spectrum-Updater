import Foundation

// Recovery stays separate from the normal install action. A failure can
// return to review, but cannot transition directly into a write.
enum FailedOperation {
    case fileImport, discovery, install, restore, comparison
}

enum RecoveryAction: Equatable {
    case acknowledgeCycle, chooseFile, refresh, reviewInstall, reviewRepair, reviewBackups, retryComparison, reviewSelection

    static func next(for operation: FailedOperation, needsCycle: Bool, canCompare: Bool,
                     slot: UpdateSlot = .usable, canRepair: Bool = false) -> Self {
        if needsCycle { return .acknowledgeCycle }
        if slot != .usable && (operation == .install || operation == .restore) {
            return !canRepair ? .chooseFile : slot == .unlisted ? .reviewInstall : .reviewRepair
        }
        switch operation {
        case .fileImport: return .chooseFile
        case .discovery: return .refresh
        case .install: return .reviewInstall
        case .restore: return .reviewBackups
        case .comparison: return canCompare ? .retryComparison : .reviewSelection
        }
    }

    var title: String {
        switch self {
        case .acknowledgeCycle: return "I’ve Finished the Power Cycle"
        case .chooseFile: return "Choose Another File…"
        case .refresh: return "Refresh Connection"
        case .reviewInstall: return "Review Installation"
        case .reviewRepair: return "Review Repair"
        case .reviewBackups: return "Review Saved Backups"
        case .retryComparison: return "Retry Comparison"
        case .reviewSelection: return "Review Selection"
        }
    }
}

// What the engine reported about the monitor's update slot (FW2). Only a slot
// without complete firmware can be repaired. A complete release the catalog
// does not know can be replaced instead. The engine checks either claim again.
enum UpdateSlot: Equatable {
    case usable, blank, damaged, incomplete, unlisted

    var needsRepair: Bool { self != .usable && self != .unlisted }

    static func after(_ output: String) -> Self {
        for line in output.split(separator: "\n").reversed() {
            if line.hasPrefix("FW2 is incomplete.") { return .incomplete }
            if line.hasPrefix("FW2 appears blank.") { return .blank }
            if line.hasPrefix("Current FW2 validation failed:") { return .damaged }
            if line.hasPrefix("FW2 holds complete firmware outside the catalog,") { return .unlisted }
        }
        return .usable
    }

    func review(model: String, port: String?, release: FirmwareRelease) -> String {
        let reason: String
        switch self {
        case .usable, .unlisted: reason = ""
        case .blank: reason = "The update slot is empty. That can be normal on a monitor that was never updated."
        case .damaged: reason = "The update slot holds incomplete or unknown data. An interrupted update can cause this."
        case .incomplete: reason = "The last update did not finish."
        }
        let connection = port.map { " · USB port \($0)" } ?? ""
        return "\(model)\(connection)\n\(release.selectionTitle)\n\n\(reason) The updater checks that the monitor’s factory firmware is complete, saves the slot for diagnosis, then writes and verifies this firmware. Restore cannot use the saved slot.\n\nTested in simulation only. \(UpdateTime.scaler) Keep power and USB connected until it finishes. A power loss can prevent startup."
    }
}

enum UnlistedFirmware {
    static func warning(model: String, port: String?, release: FirmwareRelease) -> String {
        let connection = port.map { " · USB port \($0)" } ?? ""
        return "\(model)\(connection)\n\(release.selectionTitle)\n\nThe monitor runs complete firmware that this app doesn’t know, such as Beta 2. It can’t tell which model that firmware is for, so check the label on the monitor once more.\n\nThe updater checks that the factory firmware is complete, saves a verified backup, then writes and verifies this firmware. Restore cannot use the backup, so you can’t go back to the firmware you have now.\n\nTested in simulation only. \(UpdateTime.scaler) Keep power and USB connected until it finishes. A power loss can prevent startup."
    }
    // An attempt that stopped before writing leaves the slot as it was.
    static func remains(_ output: String) -> Bool {
        UpdateSlot.after(output) == .usable && !output.contains("does not hold unlisted firmware") && !output.contains("readback succeeded.")
    }
}

// Two 4 MiB reads at the published 9 KiB/s take 15 minutes. Writing and
// checking the package comes on top. No monitor has been timed.
enum UpdateTime {
    static let scaler = "Allow about 30 minutes."
    static let working = " A scaler update takes about 30 minutes. Three chimes mean it has ended."
    static let comparing = " Three chimes mean it has ended."
    static let onlyScreen = "This Mac has no other screen. The Spectrum can go black, and you won’t see this window until its power cycle. Turn the Mac’s sound on and don’t play it through the monitor. One chime means the app needs you, usually for the USB cable or a power cycle. Three chimes mean the update has ended: unplug the monitor’s DC power for 10 seconds, then reconnect it. Connect a second screen if you can."
}

// The guides live in the repository, so links stay right after a release.
enum HelpLink: String, CaseIterable {
    case firmware = "FIRMWARE.md#vendor-source-pages"
    case guide = "UPDATE-GUIDE.md"
    case troubleshooting = "TROUBLESHOOTING.md"
    case recovery = "RECOVERY.md"

    var title: String {
        switch self {
        case .firmware: return "Find Vendor Firmware"
        case .guide: return "Update Guide"
        case .troubleshooting: return "Troubleshooting"
        case .recovery: return "Recovery Guide"
        }
    }
    var url: URL { URL(string: "https://github.com/Golps/MacOS-Spectrum-Updater/blob/main/docs/" + rawValue)! }
}

enum CustomFirmware {
    static let word = "CUSTOM"
    static let importWarning = "This file isn’t from the monitor’s maker. The updater checked that it is a modified V108 Beta 3 with the original boot loader and secondary-chip data. It can’t check what the changes do.\n\nA bad build can leave the monitor without a picture. Installing vendor firmware again over USB may still work, but nobody can promise it. These monitors are no longer made."
    static let installWarning = "Only continue if you trust the person who built this file and can live with a monitor that may not start. To go back, choose the original vendor file and install it the same way.\n\nType \(word) to continue."
    static let completed = "The custom firmware passed write and readback verification. To go back, choose the original V108 Beta 3 file and install it."
    static func confirmed(_ entry: String) -> Bool { entry.trimmingCharacters(in: .whitespacesAndNewlines).uppercased() == word }
}

// Instructions the engine may print during any scaler write. The factory V107
// option has its own steps because it always needs the power cycle.
enum SessionPrompt: CaseIterable {
    case disconnect, hold, reconnect, cableLost, restart

    static func next(_ current: Self?, line: String) -> Self? {
        switch (current, line) {
        case (nil, "Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt."),
             (.hold, "Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt."): return .disconnect
        case (.disconnect, "Power cycle: keep monitor DC disconnected for 10 seconds."): return .hold
        case (.hold, "Power cycle: reconnect monitor DC now. Keep power and USB connected until finished."): return .reconnect
        case (.reconnect, "Monitor detected again. Keep power and USB connected."): return nil
        case (nil, "USB connection lost while writing. Keep monitor power connected. Reconnect USB to the same port. The update continues by itself."): return .cableLost
        case (.cableLost, "Flash access refused after the restart. Unplug monitor DC power for 10 seconds, then reconnect it. The update continues by itself."): return .restart
        case (.cableLost, "USB connection restored. Continuing the same write."), (.restart, "USB connection restored. Continuing the same write."): return nil
        default: return current
        }
    }

    var needsAttention: Bool { self != .hold }
    // The engine accepts a cancel request only before the first write.
    var canCancel: Bool { self == .disconnect || self == .hold || self == .reconnect }

    var title: String {
        switch self {
        case .disconnect: return "Unplug monitor DC power"
        case .hold: return "Leave monitor DC unplugged"
        case .reconnect: return "Reconnect monitor DC now"
        case .cableLost: return "Reconnect the USB cable"
        case .restart: return "Power cycle the monitor"
        }
    }
    var message: String {
        switch self {
        case .disconnect: return "The monitor refused flash access. It may allow it right after a power cycle. Leave USB attached. Unplug only the monitor’s DC cable and wait for the next instruction. Nothing has been written yet."
        case .hold: return "Leave USB attached. Wait for this screen to tell you to reconnect monitor power."
        case .reconnect: return "Reattach the monitor’s DC cable once. The update starts automatically if the same monitor passes all checks. Keep power and USB connected."
        case .cableLost: return "The USB connection dropped while writing. Keep monitor power connected and plug USB back into the same port within 10 minutes. The update continues by itself."
        case .restart: return "The monitor restarted and refused flash access. Leave USB attached. Unplug monitor DC power for 10 seconds, then reconnect it. The update continues by itself."
        }
    }
}

struct ComparisonTarget {
    let release: FirmwareRelease
    let monitor: MonitorConnection
    let hadUniqueSerial: Bool

    func matches(_ current: MonitorConnection?, uniqueSerial: Bool, hasSnapshot: Bool) -> Bool {
        guard hasSnapshot, let current, current.product == monitor.product,
              current.serial == monitor.serial else { return false }
        if hadUniqueSerial { return uniqueSerial }
        // A port or placeholder serial cannot identify a reconnected unit.
        return current.registryID == monitor.registryID
    }
}

enum UpdateReview {
    static func message(model: String, port: String?, firmware: String, component: UpdateComponent, restoring: Bool = false) -> String {
        let connection = port.map { " · USB port \($0)" } ?? ""
        let evidence: String
        if component != .scaler {
            evidence = "Tested in simulation only. Use direct USB-B with HDMI or DisplayPort, disconnect USB accessories and power the Mac independently."
        } else if model == "ES07D03" {
            evidence = "An earlier version of this updater completed a scaler update on one ES07D03. This version changes the write order and has not been confirmed on a monitor."
        } else {
            evidence = "Tested offline. A scaler update on this model with this app has yet to be confirmed."
        }
        let operation = restoring ? "restore the saved scaler backup" : "install this component"
        let time = component == .scaler ? " " + UpdateTime.scaler : ""
        return "\(model)\(connection)\n\(firmware)\n\n\(evidence)\n\nThe updater will check compatibility, save a verified backup, then \(operation) and verify it.\(time) Keep power and USB connected until it finishes. A power loss can prevent startup. Automatic recovery is unknown."
    }
}

// Only an explicit first installation can advance these prompts. The normal
// installer never reacts to a line asking to disconnect power.
enum FactoryStep: CaseIterable {
    case reading, disconnect, hold, reconnect, checking, writing

    static func offered(model: String, release: FirmwareRelease) -> Bool {
        model == "ES07D03" && release == FirmwareCatalog.beta03
    }

    // Only an explicit CLI stop marker proves a failed session did not start
    // programming. Missing output after preflight is an uncertain result.
    static func needsRecovery(_ output: String) -> Bool {
        let lines = output.split(separator: "\n")
        return lines.contains { $0.hasPrefix("V107 preflight:") } &&
               !lines.contains { $0 == "V107 stopped before programming. Nothing programmed." }
    }

    // The complete readback matched. A cleanup error after that point needs
    // the ordinary power cycle, not firmware recovery.
    static func verified(_ output: String) -> Bool {
        output.split(separator: "\n").contains { $0 == "V107 programming and full 8 MiB readback succeeded." }
    }

    static let recoveryMessage = "Keep power and USB connected if possible. Save the log and private snapshot, and read the recovery guide before restarting. If the monitor starts again and still shows V107, reopen this app and choose Factory V107… again to finish the update. Restore cannot use this snapshot."

    static let warning = """
    Use only if Information says V107 and the label says ES07D03. This first-update method has been tested in simulation only.

    You need a second screen or your Mac’s built-in display, independent Mac power, and one directly connected monitor. The updater checks the factory firmware and saves a private 8 MiB snapshot. Restore cannot use this snapshot.

    Allow about 70 minutes. Expect the unplug prompt after about 30. The app plays a sound when it needs you.

    Disconnect monitor DC only when prompted. Reconnecting starts the write automatically if every check passes. A power or USB interruption during writing can prevent startup. Recovery is unknown.
    """

    mutating func consume(_ line: String) {
        switch (self, line) {
        case (.reading, "Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt."): self = .disconnect
        // The monitor's hub can reset by itself, so the engine may ask again.
        case (.hold, "Power cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt."): self = .disconnect
        case (.disconnect, "Power cycle: keep monitor DC disconnected for 10 seconds."): self = .hold
        case (.hold, "Power cycle: reconnect monitor DC now. Keep power and USB connected until finished."): self = .reconnect
        case (.reconnect, "Monitor detected again. Keep power and USB connected."): self = .checking
        case (.checking, _) where line.hasPrefix("Programming "): self = .writing
        default: break
        }
    }

    // The user has to act, possibly long after the operation started.
    var needsAttention: Bool { self == .disconnect || self == .reconnect }

    // The engine accepts a cancel request only while it waits for the cycle.
    var canCancel: Bool { self == .disconnect || self == .hold || self == .reconnect }

    var title: String {
        switch self {
        case .reading: return "Checking factory V107"
        case .disconnect: return "Unplug monitor DC power"
        case .hold: return "Leave monitor DC unplugged"
        case .reconnect: return "Reconnect monitor DC now"
        case .checking: return "Checking the monitor again"
        case .writing: return "Installing V108 Beta 3"
        }
    }
    var message: String {
        switch self {
        case .reading: return "Keep power and USB connected. The app checks two full reads and saves a private snapshot. This takes about 30 minutes. A sound plays when it’s time to unplug the monitor."
        case .disconnect: return "The snapshot is saved. Leave USB attached. Unplug only the monitor’s DC cable and wait for the next instruction. The app waits up to an hour."
        case .hold: return "Leave USB attached. Wait for this screen to tell you to reconnect monitor power."
        case .reconnect: return "Reattach the monitor’s DC cable once. Installation starts automatically if the same monitor passes all checks. Keep power and USB connected."
        case .checking: return "Keep power and USB connected. The app checks the monitor against the saved snapshot for about 15 minutes before the first write."
        case .writing: return "Keep power and USB connected until verification and cleanup finish. Allow about 25 minutes. The screen may go black."
        }
    }
}

// The CLI reports progress after individual operations. A missing progress
// line alone cannot prove that the first erase never started.
struct FailureNotice {
    let title: String
    let advice: String

    static func fw2ReadExplanation(_ output: String) -> String? {
        for line in output.split(separator: "\n") {
            if line.hasPrefix("FW2 appears blank.") {
                return "Both reads of the update slot (FW2) returned only 0xFF. That can be normal on a monitor that was never updated. Choose Review Repair to write it. If this is an ES07D03 and Information shows V107, choose Factory V107… there."
            }
            if line.hasPrefix("FW2 read check failed.") {
                return "Both reads returned only 0xFF and the scaler signature check failed. Check the direct USB connection."
            }
            if line.hasPrefix("Current FW2 validation failed:") {
                return "The update slot (FW2) contains data that failed validation. An interrupted update can cause this. Choose Review Repair to write it again. If a Factory V107 update was interrupted, choose Factory V107… there."
            }
        }
        return nil
    }

    static func explanation(_ output: String) -> String {
        if output.contains("Power cycle cancelled.") {
            return "You cancelled. This run wrote nothing. Reconnect monitor power if it is still unplugged."
        }
        if output.contains("The MacBook lid is closed.") {
            return "Open the MacBook and keep it open. With the lid closed, macOS sleeps when the monitor goes dark."
        }
        if output.contains("FW2 is incomplete.") {
            return "The update slot was only partly written."
        }
        if output.contains("FW2 holds complete firmware outside the catalog,") {
            return "The monitor runs complete firmware that this app doesn’t know, such as Beta 2. You can still replace it with the vendor firmware you chose. Install again and read the extra warning."
        }
        if output.contains("does not hold unlisted firmware") {
            return "The monitor’s firmware no longer needs the extra step. Use the normal installation."
        }
        if output.contains("needs no repair") {
            return "The update slot already holds complete firmware. Use the normal installation."
        }
        if output.contains("factory copy (FW1) is not a complete image") {
            return "The monitor’s factory firmware isn’t complete, so a failed write would leave nothing to fall back on. Keep the log and read the recovery guide."
        }
        if output.contains("factory copy (FW1) belongs to another model") {
            return "The monitor’s factory firmware belongs to another model. Check the model on the monitor label."
        }
        if output.contains("V107 reconnect stopped.") {
            return "The power cycle or USB identity check stopped. Reconnect monitor power if it is still unplugged."
        }
        if output.contains("FW2 contains data. First update") {
            return "This slot contains data that isn’t an unfinished Factory V107 update. The factory option cannot replace it. Keep the log."
        }
        if output.contains("Factory V107") || output.contains("factory loader differs") {
            return "The factory image did not match the reported V107 profile. Do not try another model."
        }
        if let explanation = fw2ReadExplanation(output) { return explanation }
        if output.contains("lacks a supported geometry profile") || output.contains("No validated flash geometry profile") || output.contains("has no supported 4-KiB profile") {
            return "This flash chip isn’t supported. Check Diagnostics for the chip ID. Don’t retry with another model."
        }
        if output.contains("Automatic model identification could not recognize") || output.contains("Connected scaler lacks required") || output.contains("selected IPS model catalog") || output.contains("Installed scaler is not a known compatible") {
            return "The installed firmware doesn’t match a known profile for this selection. Check the model on the monitor label."
        }
        if output.contains("Scaler setup register did not read back correctly") || output.contains("Flash-access enable mismatch") || output.contains("Flash-access enable did not read back correctly") {
            return "Programming mode did not start. Check the setup readings in Diagnostics."
        }
        if output.contains("no directly paired VIA") || output.contains("Cannot open VIA bridge") {
            return "The selected USB connection could not be opened for this update. Check the upstream data cable and monitor USB hub source. See the log for the connection result."
        }
        if output.contains("Backup creation failed") || output.contains("Backup write/synchronization failed") ||
            output.contains("backup receipt failed") || output.contains("Backup receipt failed") {
            return "Couldn’t save a verified backup. Check free space and access to the backup folder."
        }
        if output.contains("Independent FW2 reads differ") || output.contains("Independent shared-SPI reads differ") {
            return "Two reads of the monitor didn’t match. Check the direct USB connection."
        }
        return "See Diagnostics for details."
    }

    static func describe(_ operation: FailedOperation, output: String) -> Self {
        switch operation {
        case .fileImport: return Self(title: "Check the firmware file", advice: "")
        case .discovery: return Self(title: "Check the USB connection", advice: "")
        case .comparison:
            return Self(title: "Comparison stopped", advice: "Comparison only reads firmware. Check the selected file and connection.")
        case .install, .restore: break
        }
        let lines = output.components(separatedBy: "\n")
        func reported(_ prefix: String) -> Bool { lines.contains { $0.hasPrefix(prefix) } }
        let cleanupFailed = output.contains("cleanup errors:") || output.contains("cleanup failed")
        if reported("FW2 is incomplete.") {
            return Self(title: "The update did not finish", advice: "Keep the log. The monitor should start from its factory firmware after the power cycle. Then repair the update slot.")
        }
        if reported("V107 stopped before programming.") {
            let detail = cleanupFailed ? "No flash write started. Session cleanup failed. Keep the log." : "No flash write started. Check Diagnostics before trying again."
            return Self(title: "Stopped before writing", advice: detail)
        }
        if reported("V107 preflight:") {
            if cleanupFailed && reported("V107 programming and full 8 MiB readback succeeded.") {
                return Self(title: "Session cleanup failed", advice: "Readback matched. Keep the private snapshot and log. Check the monitor after restart.")
            }
            if reported("Verifying ") || output.contains("failed readback") || output.contains("verification failed") {
                return Self(title: "Verification failed", advice: "Keep the private snapshot and log. Restore cannot use this snapshot. Do not retry automatically.")
            }
            return Self(title: "First update interrupted", advice: "The firmware may be incomplete. Keep the private snapshot and log. Review recovery guidance before retrying.")
        }
        if cleanupFailed && (reported("Programming and full erase-span readback succeeded.") ||
            reported("USB programming and complete shared-SPI readback succeeded.") ||
            reported("Requested firmware is already installed.")) {
            return Self(title: "Session cleanup failed", advice: "The firmware matched, but the session did not close cleanly. Keep the backup and log. Check the monitor after restart.")
        }
        if reported("Verifying ") || output.contains("verification failed") || output.contains("verification differs") || output.contains("readback differs") || output.contains("failed readback") {
            return Self(title: "Verification failed", advice: "The written data could not be confirmed. Keep the backup and log. Review recovery guidance before retrying.")
        }
        if reported("Erasing ") || reported("Programming ") || output.contains("did not erase completely") || output.contains("blank check failed") {
            return Self(title: "Writing stopped", advice: "Firmware may be incomplete. Keep the backup and log. Review recovery guidance before retrying.")
        }
        if fw2ReadExplanation(output) != nil {
            let advice = cleanupFailed ? "Nothing erased. Cleanup failed. Keep the log." : "No backup saved. Nothing erased."
            return Self(title: "Stopped before writing", advice: advice)
        }
        if output.localizedCaseInsensitiveContains("nothing erased.") || output.contains("Nothing sent.") ||
            reported("Current FW2 validation failed") || reported("Installed scaler is not a known compatible") ||
            reported("Cannot open VIA bridge") || reported("Selected VIA bridge is absent") ||
            reported("Backup creation failed") || reported("Backup write/synchronization failed") {
            return Self(title: "Stopped before writing", advice: "No firmware was erased. Resolve the issue before retrying.")
        }
        return Self(title: "Update interrupted", advice: "Write status is uncertain. Keep any backup and the log. Check recovery guidance before retrying.")
    }
}
