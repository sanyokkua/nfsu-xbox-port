// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors

import AppKit
import InstallerCore
import UniformTypeIdentifiers

/// Glue between the screens and InstallerCore: runs the probe and the install on a background queue and
/// feeds what happens into the model on the main queue. Used from the main thread only.
final class AppState: ObservableObject {
    static var shared: AppState!

    @Published var model: InstallerModel
    @Published var probing = false
    @Published var dropTargeted = false  // SwiftUI's @State macro is not available with the Command Line Tools
    @Published var chooseError: String?
    @Published var removeSizes: [(label: String, bytes: Int64)] = []
    @Published var notice: String?
    @Published var freeBytes: Int64?
    @Published var showDetails = false   // "Show details" on the installing, done and failed screens

    let session: InstallerSession
    let config: PortConfig
    let changelog: String
    private var quitWhenStopped = false

    init(config: PortConfig, resources: URL, home: URL) {
        self.config = config
        session = InstallerSession(config: config, resources: resources, home: home)
        model = InstallerModel(config: config, targets: session.defaultTargets())
        changelog = (try? String(contentsOf: resources.appendingPathComponent("CHANGELOG.md"), encoding: .utf8)) ?? ""
        model.start(existing: session.existingInstall())
    }

    // MARK: choose

    func choose(_ url: URL) {
        chooseError = nil
        var isDir: ObjCBool = false
        FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir)
        if isDir.boolValue {
            if !config.accepts.folders { chooseError = "This installer needs a disc image, not a folder."; return }
        } else if !config.accepts.extensions.contains(url.pathExtension.lowercased()) {
            let list = config.accepts.extensions.map { ".\($0)" }.joined(separator: ", ")
            chooseError = "That kind of file cannot be used. Accepted: \(list)\(config.accepts.folders ? ", or a folder" : "")."
            return
        }
        probing = true
        DispatchQueue.global().async { [session] in
            let result = session.probe(source: url.path)
            DispatchQueue.main.async {
                self.probing = false
                self.model.chose(source: url.path, probe: result)
            }
        }
    }

    func openChoosePanel() {
        let panel = NSOpenPanel()
        panel.message = "Choose your disc image or game folder"
        panel.canChooseFiles = true
        panel.canChooseDirectories = config.accepts.folders
        panel.allowsMultipleSelection = false
        panel.allowedContentTypes = config.accepts.extensions.compactMap { UTType(filenameExtension: $0) }
        if panel.runModal() == .OK, let url = panel.url { choose(url) }
    }

    func handleDrop(_ providers: [NSItemProvider]) -> Bool {
        guard let p = providers.first(where: { $0.hasItemConformingToTypeIdentifier(UTType.fileURL.identifier) }) else { return false }
        p.loadItem(forTypeIdentifier: UTType.fileURL.identifier) { item, _ in
            guard let data = item as? Data, let url = URL(dataRepresentation: data, relativeTo: nil) else { return }
            DispatchQueue.main.async { self.choose(url) }
        }
        return true
    }

    // MARK: paths

    func refreshFree() { freeBytes = DiskInfo.freeBytes(at: model.targets.data) }

    func change(_ key: String) {
        let panel = NSOpenPanel()
        panel.canChooseFiles = false; panel.canChooseDirectories = true; panel.canCreateDirectories = true
        panel.message = "Choose a folder"
        guard panel.runModal() == .OK, let dir = panel.url else { return }
        let leaf: (String) -> String = { URL(fileURLWithPath: $0).lastPathComponent }
        var t = model.targets
        switch key {
        case "app": t.app = dir.appendingPathComponent(leaf(t.app)).path
        case "data": t.data = dir.appendingPathComponent(leaf(t.data)).path
        case "saves": t.saves = dir.appendingPathComponent(leaf(t.saves)).path
        default: t.logs = dir.appendingPathComponent(leaf(t.logs)).path
        }
        if let why = t.overlap() { notice = why; return }     // keep the earlier choice
        notice = nil
        model.targets = t
        refreshFree()
    }

    func reveal(_ path: String) {
        NSWorkspace.shared.activateFileViewerSelecting([DiskInfo.nearestExistingFolder(of: path)])
    }

    // MARK: install

    func install() {
        guard model.beginInstall() else { return }
        let request = InstallRequest(mode: model.mode, source: model.source, probe: model.probe, targets: model.targets)
        DispatchQueue.global().async { [session] in
            _ = session.install(request) { event in
                DispatchQueue.main.async { self.handle(event) }
            }
        }
    }

    private func handle(_ event: SessionEvent) {
        switch event {
        case .line(let l): model.apply(l)
        case .ended(let o):
            model.runEnded(o)
            if o == .success {
                if model.openAfter { play() }
            }
        case .rollbackFinished:
            model.rollbackFinished()
            if quitWhenStopped { NSApp.terminate(nil) }
        }
    }

    func confirmStop(thenQuit: Bool = false) {
        if thenQuit { quitWhenStopped = true }
        if model.confirmStop() { session.requestStop() }
    }

    /// Window close or Cmd+Q. True when the app may quit now.
    func mayQuit() -> Bool {
        switch model.closeRequested() {
        case .quit: return true
        case .askStop: quitWhenStopped = true; return false
        case .wait: quitWhenStopped = true; return false
        }
    }

    func dismissStopQuestion() { model.cancelStop(); quitWhenStopped = false }

    // MARK: after install

    var appURL: URL { URL(fileURLWithPath: model.targets.app) }

    func play() { NSWorkspace.shared.open(appURL) }

    func showLog() {
        if let p = session.logPath { NSWorkspace.shared.open(URL(fileURLWithPath: p)) }
        else { reveal(model.targets.logs) }
    }

    func copyDetails() {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(model.detailsText(), forType: .string)
        notice = "Details copied"
        DispatchQueue.main.asyncAfter(deadline: .now() + 2) { self.notice = nil }
    }

    // MARK: remove

    func askRemove() {
        guard let m = model.existing else { return }
        model.askRemove()
        removeSizes = []
        DispatchQueue.global().async {
            let sizes = [("The app", DiskInfo.sizeOf(m.targets.app)),
                         ("Game data and the build", DiskInfo.sizeOf(m.targets.data)),
                         ("Logs", DiskInfo.sizeOf(m.targets.logs)),
                         ("Saves and settings", DiskInfo.sizeOf(m.targets.saves))]
            DispatchQueue.main.async { self.removeSizes = sizes.map { (label: $0.0, bytes: $0.1) } }
        }
    }

    func confirmRemove() {
        guard let m = model.existing else { return }
        let deleteSaves = model.removeSaves
        model.confirmRemove()
        DispatchQueue.global().async { [session] in
            let left = session.remove(m, deleteSaves: deleteSaves)
            DispatchQueue.main.async { self.model.removeFinished(leftovers: left) }
        }
    }

    func startAgain() {
        model = InstallerModel(config: config, targets: session.defaultTargets())
        model.start(existing: session.existingInstall())
    }
}
