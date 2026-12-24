import Foundation

// Recovery stays separate from the normal install action. A failure can
// return to review, but cannot transition directly into a write.
enum FailedOperation {
    case fileImport, discovery, install, restore, comparison
}

enum RecoveryAction: Equatable {
    case acknowledgeCycle, chooseFile, refresh, reviewInstall, reviewBackups, retryComparison, reviewSelection

    static func next(for operation: FailedOperation, needsCycle: Bool, canCompare: Bool) -> Self {
        if needsCycle { return .acknowledgeCycle }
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
        case .reviewBackups: return "Review Saved Backups"
        case .retryComparison: return "Retry Comparison"
        case .reviewSelection: return "Review Selection"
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
            evidence = "A standard scaler update has been reported on one ES07D03. Other units may differ."
        } else {
            evidence = "Tested offline. A physical scaler update on this model has yet to be confirmed."
        }
        let operation = restoring ? "restore the saved scaler backup" : "install this component"
        return "\(model)\(connection)\n\(firmware)\n\n\(evidence)\n\nThe updater will check compatibility, save a verified backup, then \(operation) and verify it. Keep power and USB connected until it finishes. A power loss can prevent startup. Automatic recovery is unknown."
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

    static let recoveryMessage = "Keep power and USB connected if possible. Save the log and private snapshot, and read the recovery guide before restarting. If the monitor starts again and still shows V107, choose Factory V107… again to finish the update. Restore cannot use this snapshot."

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
                return "Both reads of the update slot (FW2) returned only 0xFF. It may be unused or unreadable. If this is an ES07D03 and Information shows V107, install V108 Beta 3 with the Factory V107… option."
            }
            if line.hasPrefix("FW2 read check failed.") {
                return "Both reads returned only 0xFF and the scaler signature check failed. Check the direct USB connection."
            }
            if line.hasPrefix("Current FW2 validation failed:") {
                return "The update slot (FW2) contains data that failed validation. If a Factory V107 update was interrupted, choose Factory V107… again to finish it. Otherwise keep the diagnostic log."
            }
        }
        return nil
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
        if reported("Erasing ") || reported("Checking erase ") || reported("Programming ") || output.contains("did not erase completely") || output.contains("blank check failed") {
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
