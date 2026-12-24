import AppKit

// Documentation-only: render real presentation views with simulated states.
// No AppDelegate, USB transport, registry discovery, or hardware operation runs.
@main enum RenderDocumentation {
    static func save(_ view: NSView, appearance: NSAppearance, to url: URL) throws {
        view.layoutSubtreeIfNeeded()
        let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
        appearance.performAsCurrentDrawingAppearance { view.cacheDisplay(in: view.bounds, to: bitmap) }
        try bitmap.representation(using: .png, properties: [:])!.write(to: url)
    }
    static func main() throws {
        _ = NSApplication.shared
        let destination = URL(fileURLWithPath: CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "docs/assets", isDirectory: true)
        try FileManager.default.createDirectory(at: destination, withIntermediateDirectories: true)
        for theme in ["dark", "light"] {
            let appearance = NSAppearance(named: theme == "dark" ? .darkAqua : .aqua)!
            for index in 1...7 {
                let host = NSView(frame: NSRect(x: 0, y: 0, width: 840, height: 740))
                host.appearance = appearance
                let view = GuidedUpdaterView(frame: host.bounds)
                host.addSubview(view)
                NSLayoutConstraint.activate([
                    view.leadingAnchor.constraint(equalTo: host.leadingAnchor),
                    view.trailingAnchor.constraint(equalTo: host.trailingAnchor),
                    view.topAnchor.constraint(equalTo: host.topAnchor),
                    view.bottomAnchor.constraint(equalTo: host.bottomAnchor)
                ])
                let beta = FirmwareCatalog.beta03
                let files = [beta] + FirmwareCatalog.entries.filter { ["hub-06a4", "pd-1902"].contains($0.id) }
                view.setFirmware(index == 1 ? FirmwareCatalog.placeholder : beta, loaded: index == 1 ? [] : files)
                view.setConnections(index == 1 ? [] : ["Spectrum monitor"], selectedIndex: index == 1 ? nil : 0)
                view.setBackupHint(connected: index != 1, unique: false, available: false)
                view.restoreButton.isEnabled = false
                view.findButton.isHidden = index != 1
                view.recoveryButton.isHidden = index != 7
                let verified = "The selected vendor firmware passed write and readback verification."
                if index > 1 { view.appendLog(.init(text: "Firmware integrity checks passed", tone: .success)) }
                if index >= 4 {
                    view.appendLog(.init(text: "Installed scaler firmware validated", tone: .success))
                    view.appendLog(.init(text: "Backup saved and integrity verified", tone: .success))
                }
                if index == 5 || index == 6 {
                    view.appendLog(.init(text: "Programming and full erase-span readback succeeded", tone: .success))
                }
                switch index {
                case 1:
                    view.importButton.isHidden = true
                    view.present(GuidedPresentation(step: 1, title: "Select your monitor & firmware", message: "Match the model to the label on your monitor, then choose your firmware. A USB installer loads both components so you can update them separately.", primaryTitle: "Choose Firmware File…", primaryEnabled: true))
                case 2:
                    view.present(GuidedPresentation(step: 2, title: "Monitor connected", message: "Check the model and firmware on the left. You’ll confirm before anything is written.", primaryTitle: "Continue to Install", primaryEnabled: true))
                case 3: view.present(.ready(beta, enabled: true))
                case 4:
                    view.appendLog(.init(text: "Writing firmware · 38%", tone: .information))
                    view.present(GuidedPresentation(step: 3, title: "Installing V108 Beta 3", message: "Keep monitor power and USB connected. The picture can go black during maintenance. Wait for the app to finish before disconnecting anything.", activity: "Installing the selected firmware · 38% of this step", primaryTitle: "Please Wait…", running: true, progress: 38))
                case 5:
                    view.present(.restart(title: "V108 Beta 3 installed", result: verified, scaler: true, beta03: true, enabled: true))
                case 6:
                    view.present(.complete(title: "V108 Beta 3 installed", result: verified, hasChoices: true))
                default:
                    view.appendLog(.init(text: "Post-program full-span verification failed.", tone: .error))
                    view.present(GuidedPresentation(step: 3, title: "Verification failed", message: "See Diagnostics for details. The written data could not be confirmed. Keep the backup and log. Review recovery guidance before retrying.\n\nMaintenance ended. Unplug monitor DC power for 10 seconds, then reconnect before continuing.", primaryTitle: "I’ve Finished the Power Cycle", primaryEnabled: true))
                }
                if index == 5 || index == 7 {
                    for control in [view.importButton, view.modelPopup, view.firmwarePopup, view.refreshButton] as [NSControl] { control.isEnabled = false }
                }
                host.layoutSubtreeIfNeeded()
                if index == 4 { RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.4)) }
                view.applyColors()
                host.layoutSubtreeIfNeeded()
                let names = ["01-select", "02-connected", "03-ready", "04-installing", "05-finish", "06-complete", "07-error"]
                try save(view, appearance: appearance, to: destination.appendingPathComponent("\(names[index-1])-\(theme).png"))
            }
        }
        let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 256, pixelsHigh: 256, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: bitmap)
        SpectrumBrand.draw(in: NSRect(x: 0, y: 0, width: 256, height: 256))
        NSGraphicsContext.restoreGraphicsState()
        try bitmap.representation(using: .png, properties: [:])!.write(to: destination.appendingPathComponent("logo.png"))
        print("14 light/dark UI images and original logo rendered with simulated data. No monitor operations.")
    }
}
