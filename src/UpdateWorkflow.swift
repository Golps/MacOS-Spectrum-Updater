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
            evidence = "A scaler update has been reported on one ES07D03. Other units may differ."
        } else {
            evidence = "Tested offline. A physical scaler update on this model has yet to be confirmed."
        }
        let operation = restoring ? "restore the saved scaler backup" : "install this component"
        return "\(model)\(connection)\n\(firmware)\n\n\(evidence)\n\nThe updater will check compatibility, save a verified backup, then \(operation) and verify it. Keep monitor power and USB connected until it finishes."
    }
}

// The CLI reports progress after individual operations. A missing progress
// line alone cannot prove that the first erase never started.
struct FailureNotice {
    let title: String
    let advice: String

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
        if output.localizedCaseInsensitiveContains("nothing erased.") || output.contains("Nothing sent.") ||
            reported("Current FW2 validation failed") || reported("Installed scaler is not a known compatible") ||
            reported("Cannot open VIA bridge") || reported("Selected VIA bridge is absent") ||
            reported("Backup creation failed") || reported("Backup write/synchronization failed") {
            return Self(title: "Stopped before writing", advice: "No firmware was erased. Resolve the issue before retrying.")
        }
        return Self(title: "Update interrupted", advice: "Write status is uncertain. Keep any backup and the log. Check recovery guidance before retrying.")
    }
}
