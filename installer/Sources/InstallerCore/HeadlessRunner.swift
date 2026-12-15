// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors

import Foundation

/// `<PREFIX>_NO_UI=1`: the same model and session without a window (docs/release-and-installer.md section 2.6).
/// It prints `state:`, `step:`, `done:`, `error:`, `failed:`, `progress:` and `log:` lines, one per event.
/// Exit codes: 0 done, 2 the probe said no, 3 failed and rolled back, 4 stopped and rolled back.
public enum HeadlessRunner {
    public static func isRequested(config: PortConfig, env: [String: String]) -> Bool {
        env[config.prefix + "_NO_UI"] == "1"
    }

    /// The player's own home folder (the passwd entry, not $HOME).
    public static func systemHome() -> String {
        getpwuid(getuid()).flatMap { $0.pointee.pw_dir.map { String(cString: $0) } } ?? NSHomeDirectory()
    }

    public static func run(config: PortConfig, resources: URL, env: [String: String], home: URL,
                           extraEnvironment: [String: String] = [:], realHome: String = systemHome(),
                           out: (String) -> Void) -> Int32 {
        func v(_ key: String) -> String? { env[config.prefix + "_" + key].flatMap { $0.isEmpty ? nil : $0 } }
        // the overrides live in the session, so the defaults, a legacy install and a recorded install all follow them
        let session = InstallerSession(config: config, resources: resources, home: home, extraEnvironment: extraEnvironment,
                                       overrides: TargetOverrides(installDir: v("INSTALL_DIR"), dataDir: v("DATA_DIR")))
        let targets = session.defaultTargets()
        // a test HOME must not reach the real /Applications through the default app folder
        if PathGuard.normalize(home.path) != PathGuard.normalize(realHome),
           PathGuard.normalize(targets.app).hasPrefix("/Applications/") {
            out("error: this run uses another HOME, but the app would go to /Applications. Set \(config.prefix)_INSTALL_DIR.")
            return 2
        }
        var model = InstallerModel(config: config, targets: targets)
        var shown: InstallerModel.Screen?
        func report() {
            if model.screen != shown { shown = model.screen; out("state: \(model.screen)") }
        }
        let action = v("ACTION") ?? "install"
        let existing = session.existingInstall()
        model.start(existing: action == "install" ? .none : existing)
        if let m = model.existing, PathGuard.normalize(home.path) != PathGuard.normalize(realHome),
           PathGuard.normalize(m.targets.app).hasPrefix("/Applications/") {
            out("error: the recorded app is in /Applications, but this run uses another HOME. Set \(config.prefix)_INSTALL_DIR.")
            return 2
        }
        report()

        if action == "remove" {
            guard let m = model.existing else { out("error: nothing is installed"); return 3 }
            model.askRemove(); model.removeSaves = v("DELETE_SAVES") == "1"; model.confirmRemove(); report()
            let left = session.remove(m, deleteSaves: model.removeSaves)
            model.removeFinished(leftovers: left); report()
            for l in left { out("kept: \(l)") }
            return 0
        }

        if action == "install" {
            if existing != .none { out("error: \(config.title) is already installed. Use \(config.prefix)_ACTION=rebuild or remove."); return 2 }
            guard let source = v("IMPORT_ISO") else { out("error: \(config.prefix)_IMPORT_ISO is not set"); return 2 }
            let probe = session.probe(source: source)
            model.chose(source: source, probe: probe); report()
            out("probe: \(probe.verdict.rawValue) \(probe.message)")
            guard model.proceed() else { return 2 }
            report()
        } else if action == "rebuild" {
            guard model.existing != nil else { out("error: nothing is installed"); return 3 }
        } else { out("error: unknown action \(action)"); return 2 }

        guard model.beginInstall() else { return 2 }
        report()
        let stopAfter = v("STOP_AFTER")
        let request = InstallRequest(mode: model.mode,
                                     source: model.source, probe: model.probe, targets: model.targets)
        var outcome = RunOutcome.success
        outcome = session.install(request) { event in
            switch event {
            case .line(let line):
                model.apply(line)
                switch line {
                case .step(let id): out("step: \(id)")
                case .done(let id):
                    out("done: \(id)")
                    if id == stopAfter { model.askStop(); model.confirmStop(); session.requestStop() }
                case .error(let m): out("error: \(m)")
                case .progress(let n, let text):
                    // what the window shows: the step's own percent and text, its elapsed time, the overall percent
                    let step = model.steps.first { $0.state == .running }?.id ?? "-"
                    let elapsed = model.stepElapsed().map { InstallerModel.clock($0) } ?? "-"
                    out("progress: \(step) \(n)% overall \(Int(model.overall * 100))% elapsed \(elapsed) \(text ?? "")")
                case .log(let text): out("log: \(text)")
                default: break
                }
            case .ended(let o):
                if case .failed(let m) = o { out("failed: \(m)") }
                model.runEnded(o)
            case .rollbackFinished: model.rollbackFinished()
            }
            report()
        }
        switch outcome {
        case .success: return 0
        case .failed: return 3
        case .stopped: return 4
        }
    }
}
