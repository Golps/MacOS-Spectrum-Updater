import AppKit
import UniformTypeIdentifiers

final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
    private enum Stage { case checking, ready, working, powerCycle, finished, issue, factoryRecovery }
    private var window: NSWindow!
    private var ui: GuidedUpdaterView!
    private var process: Process?
    private var discoveryTimer: Timer?
    private var confirmationOpen = false
    private var stage: Stage = .checking
    private var release = FirmwareCatalog.placeholder
    private var selectedModel: String {
        let index = ui.modelPopup.indexOfSelectedItem
        return MonitorModel.supported.indices.contains(index) ? MonitorModel.supported[index].id : ""
    }
    private var checkedFiles: [String: URL] = [:]
    private var importedEntries: [FirmwareRelease] { (FirmwareCatalog.entries + [customRelease].compactMap { $0 }).filter { checkedFiles[$0.id] != nil } }
    private var customRelease: FirmwareRelease?
    private var firmwareErrors: [String: String] = [:]
    private var connections: [MonitorConnection] = []
    private var selectedID: String?
    private var connectionReviewed = false
    private var backups: [SavedBackup] = []
    private var problem = ""
    private var problemTitle = ""
    private var backupListUnavailable = false
    private var completedScaler = true
    private var completedBeta03 = false
    private var activity = ""
    private var progressValue: Double?
    private var progressBuffer = ""
    private var failedOperation: FailedOperation = .discovery
    private var failureNeedsCycle = false
    private var cyclePending: Bool { stage == .powerCycle || stage == .factoryRecovery || failureNeedsCycle }
    private var comparison: ComparisonTarget?
    private var comparisonRelease: FirmwareRelease? {
        guard let comparison, comparison.matches(selectedMonitor, uniqueSerial: uniqueSelectedSerial,
            hasSnapshot: checkedFiles[comparison.release.id] != nil) else { return nil }
        return comparison.release
    }
    private var recoveryAction: RecoveryAction {
        RecoveryAction.next(for: failedOperation, needsCycle: failureNeedsCycle, canCompare: comparisonRelease != nil,
                            slot: slot, canRepair: repairImage != nil)
    }
    // Vendor scaler firmware only. A repair is the way back, not an experiment.
    private var repairImage: FirmwareRelease? {
        release.component == .scaler && !release.isCustom && release.models.contains(selectedModel) && checkedFiles[release.id] != nil ? release : nil
    }
    private var repairing: Bool { slot.needsRepair && slotApplies }
    private var replacingUnlisted: Bool { slot == .unlisted && slotApplies }
    private var slotApplies: Bool {
        guard repairImage != nil, let owner = slotOwner, let monitor = selectedMonitor else { return false }
        return owner.serial == monitor.serial && owner.product == monitor.product
    }
    private var canCancel: Bool { factoryStep?.canCancel == true || prompt?.canCancel == true }
    private var completedTitle = "Installation completed"
    private var completedMessage = ""
    private var workingTitle = "Updating the monitor"
    private var workingNote = ""
    private var factoryStep: FactoryStep?
    private var prompt: SessionPrompt?
    private var slot: UpdateSlot = .usable
    private var slotOwner: MonitorConnection?

    private var selectedMonitor: MonitorConnection? {
        connections.first { $0.registryID == selectedID }
    }
    private var busy: Bool { process != nil || confirmationOpen || stage == .checking || stage == .working }
    private var uniqueSelectedSerial: Bool {
        guard let monitor = selectedMonitor, ManagedBackups.usableSerial(monitor.serial) else { return false }
        let normalized = monitor.serial.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        return connections.filter { $0.serial.trimmingCharacters(in: .whitespacesAndNewlines).lowercased() == normalized }.count == 1
    }

    func applicationWillTerminate(_ notification: Notification) {
        for url in checkedFiles.values { try? FileManager.default.removeItem(at: url.deletingLastPathComponent()) }
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        let menu = NSMenu()
        let root = NSMenuItem()
        let submenu = NSMenu()
        submenu.addItem(withTitle: "Quit Spectrum Updater", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        root.submenu = submenu
        menu.addItem(root)
        let help = NSMenuItem()
        let helpMenu = NSMenu(title: "Help")
        for (index, link) in HelpLink.allCases.enumerated() {
            let item = helpMenu.addItem(withTitle: link.title, action: #selector(openHelp(_:)), keyEquivalent: "")
            item.target = self
            item.tag = index
        }
        help.submenu = helpMenu
        menu.addItem(help)
        app.mainMenu = menu
        app.helpMenu = helpMenu

        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 840, height: 740), styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        window.title = "Spectrum Updater"
        window.delegate = self
        window.contentMinSize = NSSize(width: 800, height: 740)
        ui = GuidedUpdaterView(frame: NSRect(x: 0, y: 0, width: 840, height: 740))
        window.contentView!.addSubview(ui)
        NSLayoutConstraint.activate([
            ui.leadingAnchor.constraint(equalTo: window.contentView!.leadingAnchor),
            ui.trailingAnchor.constraint(equalTo: window.contentView!.trailingAnchor),
            ui.topAnchor.constraint(equalTo: window.contentView!.topAnchor),
            ui.bottomAnchor.constraint(equalTo: window.contentView!.bottomAnchor)
        ])
        ui.firmwarePopup.addItems(withTitles: FirmwareCatalog.entries.map(\.title))
        ui.importButton.target = self
        ui.importButton.action = #selector(importFirmware)
        ui.findButton.target = self
        ui.findButton.action = #selector(findFirmware)
        ui.recoveryButton.target = self
        ui.recoveryButton.action = #selector(openRecovery)
        ui.modelPopup.target = self
        ui.modelPopup.action = #selector(modelChanged)
        ui.firmwarePopup.target = self
        ui.firmwarePopup.action = #selector(firmwareChanged)
        ui.devicePopup.target = self
        ui.devicePopup.action = #selector(deviceChanged)
        ui.refreshButton.target = self
        ui.refreshButton.action = #selector(refreshConnection)
        ui.primaryButton.target = self
        ui.primaryButton.action = #selector(primaryAction)
        ui.showBackupsButton.target = self
        ui.showBackupsButton.action = #selector(showBackups)
        ui.restoreButton.target = self
        ui.restoreButton.action = #selector(restoreBackup)
        ui.compareButton.target = self
        ui.compareButton.action = #selector(compareInstalled)
        ui.copyButton.target = self
        ui.copyButton.action = #selector(copyDetails)
        render()
        window.center()
        window.makeKeyAndOrderFront(nil)
        app.activate(ignoringOtherApps: true)

        // Startup checks local resources and enumerates the OS USB registry.
        // It never enters ISP, opens a USB device, or reads monitor firmware.
        stage = .ready
        discoverConnections(quiet: false)
        render()
        discoveryTimer = Timer.scheduledTimer(withTimeInterval: 6, repeats: true) { [weak self] _ in
            guard let self, !self.busy else { return }
            self.discoverConnections(quiet: true)
        }
    }

    @objc private func openHelp(_ sender: NSMenuItem) {
        guard HelpLink.allCases.indices.contains(sender.tag) else { return }
        open(HelpLink.allCases[sender.tag])
    }
    @objc private func findFirmware() { open(.firmware) }
    @objc private func openRecovery() { open(.recovery) }
    private func open(_ link: HelpLink) {
        if !NSWorkspace.shared.open(link.url) {
            ui.appendLog(.init(text: "Couldn’t open your browser. The page is \(link.url.absoluteString)", tone: .error))
        }
    }

    @objc private func modelChanged() {
        guard !cyclePending, !busy else { return }
        comparison = nil
        connectionReviewed = false
        stage = .ready
        render()
    }

    @objc private func importFirmware() {
        guard !busy, !cyclePending else { return }
        let panel = NSOpenPanel()
        panel.title = "Choose a Spectrum firmware file"
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        panel.allowedContentTypes = ["bin", "zip", "exe"].compactMap { UTType(filenameExtension: $0) }
        guard panel.runModal() == .OK, let url = panel.url else { return }
        var snapshots: [(FirmwareRelease, URL)] = []
        do {
            let items = try VendorImport.load(url)
            for item in items {
                let folder = FileManager.default.temporaryDirectory.appendingPathComponent("SpectrumImport-" + UUID().uuidString, isDirectory: true)
                try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
                let snapshot = folder.appendingPathComponent(item.release.filename)
                snapshots.append((item.release, snapshot))
                try item.data.write(to: snapshot, options: .withoutOverwriting)
                _ = try FirmwareCatalog.validate(item.release, url: snapshot)
            }
            validateImports(snapshots, index: 0)
        } catch {
            for (_, snapshot) in snapshots { try? FileManager.default.removeItem(at: snapshot.deletingLastPathComponent()) }
            showProblem(error.localizedDescription, operation: .fileImport)
        }
    }

    private func validateImports(_ items: [(FirmwareRelease, URL)], index: Int) {
        guard index < items.count else {
            let custom = items.first { $0.0.isCustom }?.0
            if custom != nil && !acceptCustom() {
                for (_, unused) in items { try? FileManager.default.removeItem(at: unused.deletingLastPathComponent()) }
                render()
                return
            }
            // Commit the set together so a failed PD inspection cannot
            // replace only the hub from a two-component package.
            for (entry, snapshot) in items {
                for previous in importedEntries where previous.component == entry.component {
                    if let old = checkedFiles.removeValue(forKey: previous.id) {
                        try? FileManager.default.removeItem(at: old.deletingLastPathComponent())
                    }
                }
                checkedFiles[entry.id] = snapshot
            }
            if let custom { customRelease = custom }
            release = items[0].0
            comparison = nil
            connectionReviewed = false
            stage = .ready
            render()
            return
        }
        let (entry, snapshot) = items[index]
        run([entry.component == .scaler ? "inspect" : "inspect-usb", snapshot.path]) { status, output in
            do {
                _ = try FirmwareCatalog.confirmInspection(entry, exitStatus: status, output: output)
                self.validateImports(items, index: index + 1)
            } catch {
                for (_, unused) in items { try? FileManager.default.removeItem(at: unused.deletingLastPathComponent()) }
                self.showProblem(error.localizedDescription, operation: .fileImport)
            }
        }
    }

    private func checkedFirmware(_ entry: FirmwareRelease) throws -> URL {
        guard let url = checkedFiles[entry.id], entry.canFlash, entry.models.contains(selectedModel) else { throw FirmwareCatalogError.inspectionFailed }
        return try FirmwareCatalog.validate(entry, url: url)
    }

    @objc private func refreshConnection() {
        guard !busy else { return }
        discoverConnections(quiet: false)
    }

    private func discoverConnections(quiet: Bool, done: (() -> Void)? = nil) {
        guard process == nil, !confirmationOpen else { return }
        run(["devices"], showOutput: !quiet) { result, output in
            guard result == 0, let data = output.data(using: .utf8),
                  let rows = try? JSONSerialization.jsonObject(with: data) as? [[String: String]] else {
                if !quiet && !self.cyclePending {
                    self.showProblem("The USB connection list could not be read. Try Refresh Connection.", operation: .discovery, output: output)
                }
                done?()
                return
            }
            let previousConnections = self.connections
            let previousSelection = self.selectedID
            self.connections = rows.compactMap { row in
                guard let id = row["registry_id"] else { return nil }
                return MonitorConnection(registryID: id, locationID: row["location_id"] ?? "", product: row["product"] ?? "VIA USB bridge", serial: row["serial"] ?? "")
            }
            if self.connections.count == 1 { self.selectedID = self.connections[0].registryID }
            else if !self.connections.contains(where: { $0.registryID == self.selectedID }) { self.selectedID = nil }
            let changed = previousConnections != self.connections || previousSelection != self.selectedID
            if changed { self.connectionReviewed = false }
            if !quiet && self.stage == .issue && self.failedOperation == .discovery {
                self.stage = .ready
            }
            if changed || !quiet {
                self.updateBackupList()
                self.activity = ""
                self.render()
            }
            done?()
        }
    }

    @objc private func firmwareChanged() {
        guard !busy, !cyclePending else { return }
        let index = ui.firmwarePopup.indexOfSelectedItem
        guard importedEntries.indices.contains(index) else { return }
        comparison = nil
        release = importedEntries[index]
        connectionReviewed = false
        problem = ""
        stage = .ready
        render()
    }

    @objc private func deviceChanged() {
        guard !cyclePending, !busy else { return }
        let index = ui.devicePopup.indexOfSelectedItem - 1
        selectedID = connections.indices.contains(index) ? connections[index].registryID : nil
        connectionReviewed = false
        slot = .usable
        updateBackupList()
        render()
    }

    @objc private func showBackups() {
        guard !busy else { return }
        do {
            let folder = try ManagedBackups.directory()
            guard NSWorkspace.shared.open(folder) else { throw ManagedBackupError.storageUnavailable }
        } catch {
            ui.appendLog(.init(text: "Couldn’t open the backup folder in Finder. Check access to Application Support.", tone: .error))
        }
    }

    private func updateBackupList() {
        backupListUnavailable = false
        let previousID = backups.indices.contains(ui.backupPopup.indexOfSelectedItem) ? backups[ui.backupPopup.indexOfSelectedItem].id : nil
        do { backups = uniqueSelectedSerial ? try selectedMonitor.map { try ManagedBackups.list(for: $0) } ?? [] : [] }
        catch {
            backupListUnavailable = true
            backups = []
            ui.append("Saved backups: \(error.localizedDescription)\n")
        }
        ui.setBackupTitles(backups.map(\.displayTitle), canRestore: !backups.isEmpty)
        if let index = backups.firstIndex(where: { $0.id == previousID }) { ui.backupPopup.selectItem(at: index) }
    }

    @objc private func primaryAction() {
        if stage == .working, canCancel {
            // The engine honors this only while it waits for the power cycle.
            process?.terminate()
            return
        }
        guard !busy else { return }
        if stage == .factoryRecovery { showBackups(); return }
        if stage == .issue {
            switch recoveryAction {
            case .acknowledgeCycle:
                failureNeedsCycle = false
                discoverConnections(quiet: false)
            case .chooseFile: importFirmware()
            case .refresh: discoverConnections(quiet: false)
            case .retryComparison: compareInstalled()
            case .reviewBackups:
                stage = .ready
                updateBackupList()
                if !backups.isEmpty { window.makeFirstResponder(ui.backupPopup) }
            case .reviewInstall, .reviewRepair, .reviewSelection:
                stage = .ready
            }
            render()
            return
        }
        guard stage != .finished else { return }
        if stage == .powerCycle {
            // User acknowledgement, followed only by another passive registry check.
            stage = .finished
            discoverConnections(quiet: false)
            render()
        } else if checkedFiles[release.id] == nil || release.id == "none" || !release.models.contains(selectedModel) || !release.canFlash {
            importFirmware()
        } else if selectedMonitor == nil {
            discoverConnections(quiet: false)
        } else if !connectionReviewed {
            stage = .ready
            connectionReviewed = true
            render()
        } else { installSelected() }
    }

    private func confirm(title: String, message: String, button: String) -> Bool {
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: button)
        alert.addButton(withTitle: "Cancel")
        return alert.runModal() == .alertFirstButtonReturn
    }

    // The first button never proceeds, so Return cannot accept a warning.
    private func acceptWarning(title: String, message: String, button: String) -> Bool {
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let alert = NSAlert()
        alert.alertStyle = .critical
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: "Cancel")
        alert.addButton(withTitle: button)
        return alert.runModal() == .alertSecondButtonReturn
    }

    private func acceptCustom() -> Bool {
        acceptWarning(title: "This is custom firmware", message: CustomFirmware.importWarning, button: "Use Custom Firmware")
    }

    private func confirmCustom(_ review: String) -> Bool {
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let alert = NSAlert()
        alert.alertStyle = .critical
        alert.messageText = "Install custom firmware?"
        alert.informativeText = review + "\n\n" + CustomFirmware.installWarning
        let field = NSTextField(string: "")
        field.placeholderString = "Type \(CustomFirmware.word)"
        field.frame = NSRect(x: 0, y: 0, width: 260, height: 24)
        alert.accessoryView = field
        alert.addButton(withTitle: "Back Up and Install")
        alert.addButton(withTitle: "Cancel")
        while alert.runModal() == .alertFirstButtonReturn {
            if CustomFirmware.confirmed(field.stringValue) { return true }
            NSSound.beep()
        }
        return false
    }

    // With no other screen, black means the person cannot see an instruction.
    private func confirmScreen() -> Bool {
        let key = NSDeviceDescriptionKey("NSScreenNumber")
        let screens = NSScreen.screens
        let builtIn = screens.contains { screen in
            (screen.deviceDescription[key] as? NSNumber).map { CGDisplayIsBuiltin($0.uint32Value) != 0 } ?? false
        }
        guard screens.count < 2, !builtIn else { return true }
        return confirm(title: "Is the Spectrum your only screen?", message: UpdateTime.onlyScreen, button: "Continue")
    }

    private func confirmPhysicalModel() -> Bool {
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let alert = NSAlert()
        alert.messageText = "Confirm the monitor’s physical label"
        alert.informativeText = "Read the model printed on the monitor itself and type it exactly below. Do not copy the selection from the app. This extra check prevents a shared firmware image from being mistaken for a different physical model."
        let field = NSTextField(string: "")
        field.placeholderString = "Model printed on the monitor"
        field.frame = NSRect(x: 0, y: 0, width: 260, height: 24)
        alert.accessoryView = field
        alert.addButton(withTitle: "Confirm Model")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return false }
        let entered = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
        guard entered == selectedModel else {
            let mismatch = NSAlert()
            mismatch.alertStyle = .critical
            mismatch.messageText = "Model label does not match"
            mismatch.informativeText = "You selected \(selectedModel), but entered \(entered.isEmpty ? "nothing" : entered). Choose the model printed on the physical monitor before installing scaler firmware."
            mismatch.runModal()
            return false
        }
        return true
    }

    private enum InstallChoice { case normal, firstV107, cancel }

    private func reviewInstall(_ entry: FirmwareRelease, message: String) -> InstallChoice {
        guard FactoryStep.offered(model: selectedModel, release: entry) else {
            return confirm(title: "Install \(entry.displayVersion)?", message: message, button: "Back Up and Install") ? .normal : .cancel
        }
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let alert = NSAlert()
        alert.messageText = "Install \(entry.displayVersion)?"
        let eligible = connections.count == 1
        let first = eligible
            ? "Choose Factory V107… only if Information shows V107. Tested in simulation only. This option saves a diagnostic snapshot that Restore cannot use."
            : "The Factory V107 option needs exactly one connected monitor."
        alert.informativeText = message + "\n\n" + first
        alert.addButton(withTitle: "Back Up and Install")
        alert.addButton(withTitle: "Cancel")
        alert.addButton(withTitle: "Factory V107…").isEnabled = eligible
        let response = alert.runModal()
        if response == .alertFirstButtonReturn { return .normal }
        guard eligible, response == .alertThirdButtonReturn else { return .cancel }
        return confirmFactory()
    }

    private func confirmFactory() -> InstallChoice {
        let warning = NSAlert()
        warning.alertStyle = .critical
        warning.messageText = "First update from V107 to V108 Beta 3?"
        warning.informativeText = FactoryStep.warning
        warning.addButton(withTitle: "Cancel")
        warning.addButton(withTitle: "Check V107 and Install")
        return warning.runModal() == .alertSecondButtonReturn ? .firstV107 : .cancel
    }

    private func reviewRepair(_ entry: FirmwareRelease, message: String) -> InstallChoice {
        confirmationOpen = true
        render()
        defer { confirmationOpen = false; render() }
        let offersFactory = FactoryStep.offered(model: selectedModel, release: entry) && connections.count == 1 && slot != .incomplete
        let alert = NSAlert()
        alert.alertStyle = .critical
        alert.messageText = "Repair the update slot with \(entry.displayVersion)?"
        alert.informativeText = message + (offersFactory ? "\n\nIf Information shows V107, choose Factory V107… instead." : "")
        alert.addButton(withTitle: "Cancel")
        alert.addButton(withTitle: "Repair Update Slot")
        if offersFactory { alert.addButton(withTitle: "Factory V107…") }
        switch alert.runModal() {
        case .alertSecondButtonReturn: return .normal
        case .alertThirdButtonReturn: return confirmFactory()
        default: return .cancel
        }
    }

    // The slot has no firmware to back up or restore. The engine requires a
    // complete factory copy instead and saves the slot only as evidence.
    private func repairSlot(_ entry: FirmwareRelease, image: URL, monitor: MonitorConnection) throws {
        let snapshot = try ManagedBackups.factorySnapshot()
        let unique = uniqueSelectedSerial
        comparison = nil
        stage = .working
        workingTitle = "Repairing with \(entry.displayVersion)"
        workingNote = UpdateTime.working
        problem = ""
        progressValue = nil
        activity = "Checking the monitor and its factory firmware…"
        let args = ["repair", image.path, "--device", monitor.registryID,
                    "--auto-model", selectedModel, "--sha256", entry.sha256,
                    "--snapshot", snapshot.path, "--label-confirm", selectedModel,
                    "--acknowledge-no-restore"]
        run(args, maintenance: true) { result, output in
            do { try ManagedBackups.saveFactoryLog(output, snapshot: snapshot) }
            catch { self.ui.appendLog(.init(text: "Could not save the private session log. Use Copy Log.", tone: .error)) }
            if result == 0 {
                self.slot = .usable
                self.completedTitle = "\(entry.displayVersion) installed"
                self.completedMessage = "The update slot was written again and passed readback verification."
                self.completedScaler = true
                self.completedBeta03 = entry.id == FirmwareCatalog.beta03.id
                self.comparison = ComparisonTarget(release: entry, monitor: monitor, hadUniqueSerial: unique)
                self.stage = .powerCycle
                self.activity = ""
            } else {
                let before = self.slot
                self.showProblem(FailureNotice.explanation(output), operation: .install, output: output, maintenance: true)
                // A repair that stopped early leaves the slot as it was.
                if self.slot == .usable && !output.contains("needs no repair") { self.slot = before }
            }
            self.render()
        }
    }

    private func installFactory(_ entry: FirmwareRelease, image: URL, monitor: MonitorConnection) throws {
        guard FactoryStep.offered(model: selectedModel, release: entry),
              connections.count == 1, selectedMonitor == monitor else {
            throw ManagedBackupError.identityUnavailable
        }
        let snapshot = try ManagedBackups.factorySnapshot()
        let unique = uniqueSelectedSerial
        comparison = nil
        factoryStep = .reading
        stage = .working
        progressValue = nil
        activity = "Preparing a private factory snapshot…"
        let args = ["install-v107", image.path, "--device", monitor.registryID,
                    "--auto-model", selectedModel, "--sha256", entry.sha256,
                    "--snapshot", snapshot.path, "--label-confirm", selectedModel,
                    "--acknowledge-no-restore"]
        run(args, maintenance: true) { result, output in
            self.factoryStep = nil
            do { try ManagedBackups.saveFactoryLog(output, snapshot: snapshot) }
            catch { self.ui.appendLog(.init(text: "Could not save the private session log. Use Copy Log.", tone: .error)) }
            if result == 0 || FactoryStep.verified(output) {
                self.completedTitle = "\(entry.displayVersion) installed"
                self.completedMessage = result == 0
                    ? "The full 8 MiB readback matched. Keep the private snapshot. Restore cannot use it."
                    : "The full 8 MiB readback matched, but the monitor didn’t confirm leaving maintenance mode. This power cycle should clear that. Keep the log."
                self.slot = .usable
                self.completedScaler = true
                self.completedBeta03 = true
                self.comparison = ComparisonTarget(release: entry, monitor: monitor, hadUniqueSerial: unique)
                self.stage = .powerCycle
                self.activity = ""
            } else if FactoryStep.needsRecovery(output) {
                self.stage = .factoryRecovery
                self.problemTitle = FailureNotice.describe(.install, output: output).title
                self.activity = ""
                self.connectionReviewed = false
            } else {
                self.showProblem(FailureNotice.explanation(output), operation: .install, output: output, maintenance: true)
            }
            self.render()
        }
    }

    private func installSelected() {
        guard let monitor = selectedMonitor else { return }
        let entry = release
        do {
            let image = try checkedFirmware(entry)
            let review = UpdateReview.message(model: selectedModel, port: connections.count > 1 ? monitor.locationID : nil,
                                              firmware: entry.selectionTitle, component: entry.component)
            if entry.component == .scaler && (!confirmScreen() || !confirmPhysicalModel()) { return }
            let repair = repairing, unlisted = replacingUnlisted
            let choice: InstallChoice
            if repair {
                choice = reviewRepair(entry, message: slot.review(model: selectedModel, port: connections.count > 1 ? monitor.locationID : nil, release: entry))
            } else if unlisted {
                let warning = UnlistedFirmware.warning(model: selectedModel, port: connections.count > 1 ? monitor.locationID : nil, release: entry)
                choice = acceptWarning(title: "Replace unlisted firmware?", message: warning, button: "Back Up and Replace") ? .normal : .cancel
            } else if entry.isCustom {
                choice = confirmCustom(review) ? .normal : .cancel
            } else {
                choice = reviewInstall(entry, message: review)
            }
            switch choice {
            case .cancel: return
            case .firstV107:
                try installFactory(entry, image: image, monitor: monitor)
                return
            case .normal: break
            }
            if repair {
                try repairSlot(entry, image: image, monitor: monitor)
                return
            }
            let pending = try ManagedBackups.prepare(for: monitor, firmware: entry)
            stage = .working
            workingTitle = "Installing \(entry.displayVersion)"
            workingNote = entry.component == .scaler ? UpdateTime.working : UpdateTime.comparing
            problem = ""
            progressValue = nil
            activity = "Checking the monitor and preparing its backup…"
            completedTitle = "\(entry.displayVersion) installed"
            completedMessage = entry.isCustom ? CustomFirmware.completed : "The selected vendor firmware passed write and readback verification."
            var args = [unlisted ? "replace-unlisted" : entry.isCustom ? "install-custom" : entry.component == .scaler ? "flash" : "flash-usb", image.path, "--device", monitor.registryID, "--auto-model", selectedModel, "--sha256", entry.sha256, "--backup", pending.url.path]
            if entry.component == .scaler { args += ["--label-confirm", selectedModel] }
            if entry.isCustom { args.append("--acknowledge-custom") }
            if unlisted { args.append("--acknowledge-unlisted") }
            run(args, maintenance: true) { result, output in
                self.finishWrite(result: result, output: output, pending: pending, monitor: monitor, target: entry)
            }
        } catch {
            if error is FirmwareCatalogError, let old = checkedFiles.removeValue(forKey: entry.id) {
                try? FileManager.default.removeItem(at: old.deletingLastPathComponent())
            }
            showProblem(error.localizedDescription, operation: error is FirmwareCatalogError ? .fileImport : .install)
        }
    }

    private func finishWrite(result: Int32, output: String, pending: PendingBackup, monitor: MonitorConnection, target: FirmwareRelease?, restoring: Bool = false) {
        var backupIssue: String?
        do { _ = try ManagedBackups.complete(pending, for: monitor, firmware: restoring ? nil : target, processOutput: output) }
        catch { backupIssue = error.localizedDescription; ui.appendLog(.init(text: "Backup record error: " + error.localizedDescription + ". The private backup has been retained.", tone: .error)) }
        updateBackupList()
        if result == 0 {
            completedScaler = restoring || target?.component == .scaler
            completedBeta03 = target?.id == FirmwareCatalog.beta03.id || target?.isCustom == true
            if completedScaler { slot = .usable }
            comparison = target.map { ComparisonTarget(release: $0, monitor: monitor, hadUniqueSerial: uniqueSelectedSerial) }
            if restoring && comparisonRelease == nil {
                completedMessage += " Comparison needs a matching original vendor file loaded in this session."
            }
            if output.contains("Requested firmware is already installed.") {
                completedTitle = "Firmware already matches"
                completedMessage = "The selected firmware already matches. Backup verified. Nothing was erased."
            }
            if let backupIssue {
                completedMessage += " The monitor operation succeeded, but the saved-backup record needs attention: \(backupIssue) See the log for the backup result."
            }
            stage = .powerCycle
            activity = ""
            render()
        } else {
            comparison = nil
            let unlisted = slot == .unlisted
            showProblem(FailureNotice.explanation(output), operation: restoring ? .restore : .install, output: output, maintenance: true)
            if unlisted && UnlistedFirmware.remains(output) { slot = .unlisted }
            if let backupIssue { problem += "\n\nSaved-backup record: \(backupIssue)" }
            render()
        }
    }

    @objc private func restoreBackup() {
        guard !busy, !cyclePending, uniqueSelectedSerial, let monitor = selectedMonitor,
              backups.indices.contains(ui.backupPopup.indexOfSelectedItem) else { return }
        let saved = backups[ui.backupPopup.indexOfSelectedItem]
        do {
            let image = try ManagedBackups.validateForRestore(saved, monitor: monitor)
            guard confirmScreen(), confirmPhysicalModel() else { return }
            let review = UpdateReview.message(model: selectedModel, port: connections.count > 1 ? monitor.locationID : nil,
                                              firmware: "Scaler backup · \(saved.displayTitle)", component: .scaler, restoring: true)
            guard confirm(title: "Restore the saved firmware?", message: review + "\n\nThis backup matches the monitor’s USB serial.", button: "Back Up and Restore") else { return }
            let pending = try ManagedBackups.prepare(for: monitor, firmware: nil)
            stage = .working
            workingTitle = "Restoring the saved firmware"
            workingNote = UpdateTime.working
            problem = ""
            activity = "Checking the monitor and saved backup…"
            progressValue = nil
            completedTitle = "Saved firmware restored"
            completedMessage = "The saved complete firmware region passed write and readback checks. Try the monitor after its power cycle."
            let expected = FirmwareCatalog.entries.first { $0.sha256 == saved.sourceFirmwareSHA256 }
            run(["restore", image.path, "--device", monitor.registryID, "--auto-model", selectedModel, "--label-confirm", selectedModel, "--sha256", saved.sha256, "--backup", pending.url.path], maintenance: true) { result, output in
                self.finishWrite(result: result, output: output, pending: pending, monitor: monitor, target: expected, restoring: true)
            }
        } catch { showProblem(error.localizedDescription, operation: .restore) }
    }

    @objc private func compareInstalled() {
        guard !busy, !cyclePending,
              stage == .finished || (stage == .issue && recoveryAction == .retryComparison),
              let monitor = selectedMonitor, let entry = comparisonRelease else { return }
        do {
            let image = try checkedFirmware(entry)
            guard confirm(title: "Compare the installed firmware?", message: "The installation already included a readback check of this component. This optional additional comparison enters monitor maintenance mode, can interrupt the picture, and needs another 10-second DC power cycle when it finishes. It compares the installed bytes with \(entry.title).", button: "Compare Firmware") else { return }
            stage = .working
            workingTitle = "Comparing installed firmware"
            workingNote = UpdateTime.comparing
            activity = "Reading firmware for comparison…"
            progressValue = nil
            run([entry.component == .scaler ? "verify" : "verify-usb", image.path, "--device", monitor.registryID, "--auto-model", selectedModel], maintenance: true) { result, output in
                if result == 0 {
                    self.completedTitle = "\(entry.displayVersion) matches"
                    self.completedMessage = "The installed component matches the selected file."
                    self.stage = .powerCycle
                    self.activity = ""
                    self.render()
                } else {
                    self.showProblem(FailureNotice.explanation(output), operation: .comparison, output: output, maintenance: true)
                    self.render()
                }
            }
        } catch {
            comparison = nil
            showProblem(error.localizedDescription, operation: .fileImport)
        }
    }

    private func render() {
        guard ui != nil else { return }
        let imports = importedEntries
        ui.setFirmware(release, loaded: imports)
        ui.importButton.isHidden = release.id == "none" && stage == .ready
        let index = connections.firstIndex { $0.registryID == selectedID }
        ui.setConnections(connections.enumerated().map { ordinal, monitor in
            connections.count == 1 ? "Spectrum monitor" : "Spectrum monitor \(ordinal + 1) · USB port \(monitor.locationID)"
        }, selectedIndex: index)
        let valid = checkedFiles[release.id] != nil
        let compatible = release.models.contains(selectedModel)
        let canInstall = valid && release.canFlash && compatible && selectedMonitor != nil && !busy
        var presentation: GuidedPresentation
        switch stage {
        case .checking:
            presentation = GuidedPresentation(step: 1, title: "Checking the updater", message: "Looking for your monitor’s USB connection.", activity: activity, primaryTitle: "Checking…", running: true)
        case .working:
            let cancel = canCancel
            presentation = GuidedPresentation(step: 3, title: factoryStep?.title ?? prompt?.title ?? workingTitle, message: factoryStep?.message ?? prompt?.message ?? "Keep monitor power and USB connected. The picture can go black during maintenance. Wait for the app to finish before disconnecting anything." + workingNote, activity: activity, primaryTitle: cancel ? "Cancel" : "Please Wait…", primaryEnabled: cancel, running: true, progress: progressValue, cancellable: cancel)
        case .powerCycle:
            presentation = .restart(title: completedTitle, result: completedMessage, scaler: completedScaler, beta03: completedBeta03, enabled: process == nil)
        case .finished:
            presentation = .complete(title: completedTitle, result: completedMessage, hasChoices: imports.count > 1)
        case .factoryRecovery:
            presentation = GuidedPresentation(step: 3, title: problemTitle, message: FactoryStep.recoveryMessage,
                                              primaryTitle: "Show Backups in Finder", primaryEnabled: !busy)
        case .issue:
            let step = failedOperation == .fileImport ? 1 : failedOperation == .discovery ? 2 : 3
            let advice = failureNeedsCycle ? "\n\nMaintenance ended. Unplug monitor DC power for 10 seconds, then reconnect before continuing." : ""
            presentation = GuidedPresentation(step: step, title: problemTitle, message: problem + advice, primaryTitle: recoveryAction.title, primaryEnabled: !busy)
        case .ready:
            if release.id == "none" {
                presentation = GuidedPresentation(step: 1, title: "Select your monitor & firmware", message: "Match the model to the label on your monitor, then choose your firmware. A USB installer loads both components so you can update them separately.", primaryTitle: "Choose Firmware File…", primaryEnabled: !busy)
            } else if !compatible {
                presentation = GuidedPresentation(step: 1, title: "Firmware does not match this model", message: "This file supports: \(release.models.joined(separator: ", ")). Choose the correct model or a matching firmware file. OLED and unlisted model profiles are not supported.", primaryTitle: "Choose Another File…", primaryEnabled: !busy)
            } else if !release.canFlash {
                presentation = GuidedPresentation(step: 1, title: "\(release.component.rawValue) file recognized", message: "\(release.summary) This file cannot be sent through the scaler flash engine. Select a scaler package to install an update with this build.", primaryTitle: "Choose Another File…", primaryEnabled: !busy)
            } else if !valid {
                presentation = GuidedPresentation(step: 1, title: "Selected firmware could not be checked", message: "\(firmwareErrors[release.id] ?? "This firmware has not passed its offline checks.")\n\nChoose an original vendor firmware file. Saved-backup restoration remains available when a matching backup and connection are found.", primaryTitle: "Installation Unavailable")
            } else if selectedMonitor == nil {
                presentation = GuidedPresentation(step: 2, title: connections.count > 1 ? "Choose the monitor’s connection" : "Connect your Spectrum", message: "Connect the monitor’s USB data cable to this Mac. In the monitor settings, set “Select USB hub source” to the connected Type-B or Type-C port. Detection is automatic. The model is checked when you start installation.", primaryTitle: "Refresh Connection", primaryEnabled: !busy)
            } else if !connectionReviewed {
                presentation = GuidedPresentation(step: 2, title: "Monitor connected", message: "Check the model and firmware on the left. You’ll confirm before anything is written.", primaryTitle: "Continue to Install", primaryEnabled: !busy)
            } else if repairing {
                presentation = .repair(release, enabled: canInstall)
            } else {
                presentation = .ready(release, enabled: canInstall)
            }
        }
        ui.present(presentation)
        ui.firmwarePopup.isEnabled = !busy && !cyclePending
        ui.refreshButton.isEnabled = !busy && !cyclePending
        ui.devicePopup.isEnabled = !busy && !cyclePending
        ui.recoveryButton.isHidden = !(stage == .factoryRecovery || (stage == .issue && (failedOperation == .install || failedOperation == .restore)))
        ui.recoveryButton.isEnabled = !busy
        ui.findButton.isHidden = checkedFiles[release.id] != nil
        ui.importButton.isEnabled = !busy && !cyclePending
        ui.modelPopup.isEnabled = !busy && !cyclePending
        ui.restoreButton.isEnabled = !busy && !cyclePending && uniqueSelectedSerial && !backups.isEmpty
        ui.backupPopup.isEnabled = ui.restoreButton.isEnabled
        ui.compareButton.isHidden = stage != .finished || comparisonRelease == nil
        ui.compareButton.isEnabled = !busy && selectedMonitor != nil
        ui.showBackupsButton.isEnabled = !busy
        ui.setBackupHint(connected: selectedMonitor != nil, unique: uniqueSelectedSerial,
                         available: !backups.isEmpty, unavailable: backupListUnavailable)
    }

    private func run(_ args: [String], showOutput: Bool = true, maintenance: Bool = false, done: @escaping (Int32, String) -> Void) {
        guard process == nil else { return }
        guard let executable = Bundle.main.executableURL?.deletingLastPathComponent().appendingPathComponent("spectrum-updater") else {
            done(-1, "The updater engine is missing.")
            return
        }
        let p = Process()
        let pipe = Pipe()
        p.executableURL = executable
        p.arguments = args
        p.standardOutput = pipe
        p.standardError = pipe
        progressBuffer = ""
        prompt = nil
        if showOutput { ui.appendLog(UpdateLogFormatter.operation(args.first ?? "")) }
        process = p
        if args.first != "devices" { render() }
        do { try p.run() }
        catch {
            process = nil
            done(-1, "Could not start the updater engine: \(error.localizedDescription)")
            if args.first != "devices" { render() }
            return
        }
        DispatchQueue.global(qos: .userInitiated).async {
            var data = Data()
            var displayLog = UpdateLogFormatter()
            while true {
                let bytes = pipe.fileHandleForReading.availableData
                if bytes.isEmpty { break }
                data.append(bytes)
                let part = String(decoding: bytes, as: UTF8.self)
                let events = displayLog.ingest(part)
                DispatchQueue.main.async {
                    if showOutput { events.forEach(self.ui.appendLog) }
                    if maintenance { self.consumeProgress(part) }
                }
            }
            p.waitUntilExit()
            let output = String(decoding: data, as: UTF8.self)
            let finalEvents = displayLog.ingest("", finish: true)
            DispatchQueue.main.async {
                if showOutput {
                    finalEvents.forEach(self.ui.appendLog)
                    self.ui.appendLog(.init(text: p.terminationStatus == 0 ? "Operation completed successfully" : "Operation stopped with an error", tone: p.terminationStatus == 0 ? .success : .error))
                }
                self.process = nil
                if maintenance { self.alertUser(chimes: 3) }
                done(p.terminationStatus, output)
                if args.first != "devices" { self.render() }
            }
        }
    }

    // One chime asks for something now. Three mean the operation has ended.
    private func alertUser(chimes: Int = 1) {
        for index in 0..<chimes {
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.2 * Double(index)) {
                let sound = NSSound(named: "Glass")
                sound?.stop()
                sound?.play()
            }
        }
        NSApplication.shared.requestUserAttention(.criticalRequest)
    }

    private func consumeProgress(_ text: String) {
        progressBuffer += text
        while let end = progressBuffer.firstIndex(of: "\n") {
            let line = String(progressBuffer[..<end])
            progressBuffer.removeSubrange(...end)
            let previous = factoryStep, previousPrompt = prompt
            if factoryStep != nil { factoryStep?.consume(line) }
            else { prompt = SessionPrompt.next(prompt, line: line) }
            if previous != factoryStep || previousPrompt != prompt {
                progressValue = nil
                activity = ""
                if factoryStep?.needsAttention == true || prompt?.needsAttention == true { alertUser() }
            }
            let phases = [("Reading", "Reading and checking monitor firmware"), ("Rechecking", "Checking the reconnected monitor"), ("Erasing", "Preparing the active firmware area"), ("Comparing", "Checking what was already written"), ("Programming", "Installing the selected firmware"), ("Verifying", "Checking the written firmware")]
            if let phase = phases.first(where: { line.hasPrefix($0.0 + " ") }),
               let count = line.split(separator: " ").last {
                let values = count.split(separator: "/").compactMap { Double($0) }
                if values.count == 2, values[1] > 0 {
                    progressValue = 100 * values[0] / values[1]
                    activity = "\(phase.1) · \(Int(progressValue!))% of this step"
                }
            } else if line.hasPrefix("Backup SHA256:") {
                activity = "The complete backup is verified and saved. Preparing installation…"
                progressValue = nil
            } else if line.hasPrefix("Current FW2:") {
                activity = "Installed firmware matches the selected IPS profile. Saving its complete backup…"
            }
        }
        render()
    }

    private func showProblem(_ message: String, operation: FailedOperation, output: String = "", maintenance: Bool = false) {
        stage = .issue
        connectionReviewed = false
        failedOperation = operation
        if maintenance && (operation == .install || operation == .restore) && (release.component == .scaler || operation == .restore) {
            slot = UpdateSlot.after(output)
            slotOwner = selectedMonitor
        }
        failureNeedsCycle = maintenance && output.contains("ISP session ended.")
        let notice = FailureNotice.describe(operation, output: output)
        let preparation = !maintenance && (operation == .install || operation == .restore)
        problemTitle = preparation ? "Stopped before writing" : notice.title
        let detail = UpdateLogFormatter.safe(message)
        problem = [detail, preparation ? "" : notice.advice].filter { !$0.isEmpty }.joined(separator: " ")
        activity = ""
        ui.append("\n\(message)\n")
        if !output.isEmpty { ui.append("Operation stopped. See the log above for its result.\n") }
        render()
    }
    @objc private func copyDetails() {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(ui.log.string, forType: .string)
    }

    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        if process != nil || confirmationOpen {
            ui.append("An operation is running. Let it finish before quitting.\n")
            return .terminateCancel
        }
        return .terminateNow
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { process == nil && !confirmationOpen }
    func windowShouldClose(_ sender: NSWindow) -> Bool {
        if process != nil || confirmationOpen {
            ui.append("An operation is running. Let it finish before closing this window.\n")
            return false
        }
        return true
    }
}

@main
enum SpectrumApplication {
    static func main() {
        let delegate = AppDelegate()
        NSApplication.shared.delegate = delegate
        withExtendedLifetime(delegate) { NSApplication.shared.run() }
    }
}
