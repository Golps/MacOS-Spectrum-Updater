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
