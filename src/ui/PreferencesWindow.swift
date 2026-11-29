import AppKit

enum ResourceInstaller {
    static func choose(window: NSWindow?, completion: @escaping (Bool) -> Void) {
        let panel = NSOpenPanel()
        panel.message = "Choose the folder that holds the PAL98 game files (Data.mkf, Word.dat, M.msg)."
        panel.prompt = "Use Folder"
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        let handle: (NSApplication.ModalResponse) -> Void = { response in
            guard response == .OK, let url = panel.url else {
                completion(false)
                return
            }
            guard let source = Preferences.gameDirectory(within: url) else {
                let alert = NSAlert()
                alert.messageText = "No game files in that folder"
                alert.informativeText = "\(url.path) does not contain Data.mkf, Word.dat and M.msg."
                alert.addButton(withTitle: "Choose Again…")
                alert.addButton(withTitle: "Cancel")
                if alert.runModal() == .alertFirstButtonReturn {
                    choose(window: window, completion: completion)
                } else {
                    completion(false)
                }
                return
            }
            install(from: source, completion: completion)
        }
        if let window {
            panel.beginSheetModal(for: window, completionHandler: handle)
        } else {
            handle(panel.runModal())
        }
    }

    private static func install(from source: URL, completion: @escaping (Bool) -> Void) {
        let progress = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 360, height: 90), styleMask: [.titled], backing: .buffered,
            defer: false)
        progress.title = "Swift Pal"
        let label = NSTextField(labelWithString: "Copying the game files into Swift Pal's container…")
        let indicator = NSProgressIndicator()
        indicator.style = .bar
        indicator.isIndeterminate = true
        indicator.startAnimation(nil)
        let stack = NSStackView(views: [label, indicator])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.edgeInsets = NSEdgeInsets(top: 20, left: 20, bottom: 20, right: 20)
        indicator.widthAnchor.constraint(equalTo: stack.widthAnchor, constant: -40).isActive = true
        progress.contentView = stack
        progress.center()
        progress.makeKeyAndOrderFront(nil)
        let accessing = source.startAccessingSecurityScopedResource()
        DispatchQueue.global(qos: .userInitiated).async {
            let result = Result { try Preferences.installResources(from: source) }
            DispatchQueue.main.async {
                if accessing {
                    source.stopAccessingSecurityScopedResource()
                }
                progress.orderOut(nil)
                switch result {
                case .success:
                    completion(true)
                case .failure(let error):
                    let alert = NSAlert(error: error)
                    alert.messageText = "The game files could not be copied"
                    alert.runModal()
                    completion(false)
                }
            }
        }
    }
}

final class PreferencesWindow: NSObject {
    private let window: NSWindow
    private let resourceField = NSTextField(labelWithString: "")
    private let saveField = NSTextField(labelWithString: "")
    private let defaultSaveButton = NSButton()

    override init() {
        window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 560, height: 170), styleMask: [.titled, .closable],
            backing: .buffered, defer: false)
        super.init()
        window.title = "Settings"
        window.isReleasedWhenClosed = false

        for field in [resourceField, saveField] {
            field.lineBreakMode = .byTruncatingMiddle
            field.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
            field.textColor = .secondaryLabelColor
        }
        let chooseResources = NSButton(title: "Choose…", target: self, action: #selector(chooseResources(_:)))
        let chooseSave = NSButton(title: "Choose…", target: self, action: #selector(chooseSaveDirectory(_:)))
        defaultSaveButton.title = "Use Default"
        defaultSaveButton.bezelStyle = .rounded
        defaultSaveButton.target = self
        defaultSaveButton.action = #selector(useDefaultSaveDirectory(_:))

        let grid = NSGridView(views: [
            [NSTextField(labelWithString: "Game resources:"), resourceField, chooseResources, NSGridCell.emptyContentView],
            [NSTextField(labelWithString: "Saved progress:"), saveField, chooseSave, defaultSaveButton],
        ])
        grid.rowSpacing = 12
        grid.columnSpacing = 8
        grid.column(at: 0).xPlacement = .trailing
        grid.column(at: 1).width = 300
        grid.rowAlignment = .firstBaseline
        let note = NSTextField(labelWithString: "Changes take effect the next time Swift Pal starts.")
        note.textColor = .secondaryLabelColor
        let stack = NSStackView(views: [grid, note])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 16
        stack.translatesAutoresizingMaskIntoConstraints = false
        let content = NSView()
        content.addSubview(stack)
        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: content.leadingAnchor, constant: 20),
            stack.trailingAnchor.constraint(equalTo: content.trailingAnchor, constant: -20),
            stack.topAnchor.constraint(equalTo: content.topAnchor, constant: 20),
            stack.bottomAnchor.constraint(equalTo: content.bottomAnchor, constant: -20),
        ])
        window.contentView = content
        window.setContentSize(content.fittingSize)
        refresh()
    }

    func show() {
        refresh()
        if !window.isVisible {
            window.center()
        }
        window.makeKeyAndOrderFront(nil)
    }

    private func refresh() {
        resourceField.stringValue = Preferences.resourceSource ?? Preferences.containerGameDirectory.path
        resourceField.toolTip = "Copied to \(Preferences.containerGameDirectory.path)"
        let custom = Preferences.customSaveDirectory
        saveField.stringValue = (custom ?? Preferences.defaultSaveDirectory).path
        saveField.toolTip = saveField.stringValue
        defaultSaveButton.isEnabled = custom != nil
    }

    @objc private func chooseResources(_ sender: Any?) {
        ResourceInstaller.choose(window: window) { [weak self] installed in
            self?.refresh()
            if installed {
                self?.offerRestart()
            }
        }
    }

    @objc private func chooseSaveDirectory(_ sender: Any?) {
        let panel = NSOpenPanel()
        panel.message = "Choose where Swift Pal keeps saved progress."
        panel.prompt = "Use Folder"
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.showsHiddenFiles = true
        panel.directoryURL = Preferences.customSaveDirectory ?? Preferences.defaultSaveDirectory
        panel.beginSheetModal(for: window) { [weak self] response in
            guard response == .OK, let url = panel.url else {
                return
            }
            do {
                try Preferences.setSaveDirectory(url)
            } catch {
                NSAlert(error: error).runModal()
                return
            }
            self?.refresh()
            self?.offerRestart()
        }
    }

    @objc private func useDefaultSaveDirectory(_ sender: Any?) {
        try? Preferences.setSaveDirectory(nil)
        refresh()
        offerRestart()
    }

    private func offerRestart() {
        let alert = NSAlert()
        alert.messageText = "Restart Swift Pal now?"
        alert.informativeText = "The new setting is used after Swift Pal restarts. Unsaved progress is lost."
        alert.addButton(withTitle: "Restart")
        alert.addButton(withTitle: "Later")
        alert.beginSheetModal(for: window) { response in
            guard response == .alertFirstButtonReturn else {
                return
            }
            let configuration = NSWorkspace.OpenConfiguration()
            configuration.createsNewApplicationInstance = true
            NSWorkspace.shared.openApplication(at: Bundle.main.bundleURL, configuration: configuration) { _, _ in
                DispatchQueue.main.async {
                    NSApp.terminate(nil)
                }
            }
        }
    }
}
