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
        print("Failure actions, power-cycle gates and comparison identity checks passed.")
    }
}
