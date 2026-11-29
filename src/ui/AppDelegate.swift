import AppKit
import SwiftPalBridge

final class AppDelegate: NSObject, NSApplicationDelegate {
    private var window: NSWindow?
    private var host: GameHost?
    private var view: GameView?

    private var preferencesWindow: PreferencesWindow?

    func applicationDidFinishLaunching(_ notification: Notification) {
        installMenu()
        if Preferences.hasGameResources {
            startGame()
            return
        }
        let alert = NSAlert()
        alert.messageText = "Choose the PAL98 game files"
        alert.informativeText = "Swift Pal does not include the game. Choose the folder that holds your copy "
            + "(it contains Data.mkf, Word.dat and M.msg). Swift Pal keeps its own copy in its container."
        alert.addButton(withTitle: "Choose…")
        alert.addButton(withTitle: "Quit")
        NSApp.activate(ignoringOtherApps: true)
        guard alert.runModal() == .alertFirstButtonReturn else {
            NSApp.terminate(nil)
            return
        }
        ResourceInstaller.choose(window: nil) { [weak self] installed in
            if installed {
                self?.startGame()
            } else {
                NSApp.terminate(nil)
            }
        }
    }

    private func startGame() {
        let gameDirectory = Preferences.containerGameDirectory
        let saveDirectory = Preferences.saveDirectory()
        let plugins = Bundle.main.builtInPlugInsURL?.appendingPathComponent("nxmpeg", isDirectory: true).path
        let host = GameHost.open(gameDirectory.path, saveDirectory.path, plugins)
        guard host.isValid() else {
            var buffer = [CChar](repeating: 0, count: 512)
            _ = host.copyError(&buffer, buffer.count)
            fail("The game resources could not be loaded: \(String(cString: buffer))")
            return
        }
        TextPreparer.prepare(host)
        self.host = host

        let view = GameView(host: host)
        self.view = view
        let window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 800, height: 600),
            styleMask: [.titled, .closable, .miniaturizable, .resizable],
            backing: .buffered,
            defer: false)
        window.title = "Swift Pal"
        window.contentAspectRatio = NSSize(width: 800, height: 600)
        window.contentMinSize = NSSize(width: 320, height: 200)
        window.contentView = view
        window.center()
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(view)
        self.window = window
        NSApp.activate(ignoringOtherApps: true)
        host.start()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }

    func applicationWillTerminate(_ notification: Notification) {
        view?.shutdown()
        host?.stop()
    }

    private func fail(_ message: String) {
        let alert = NSAlert()
        alert.messageText = "Swift Pal"
        alert.informativeText = message
        alert.runModal()
        NSApp.terminate(nil)
    }

    private func installMenu() {
        let menu = NSMenu()
        let appItem = NSMenuItem()
        menu.addItem(appItem)
        let appMenu = NSMenu()
        let settings = appMenu.addItem(withTitle: "Settings…", action: #selector(showPreferences(_:)), keyEquivalent: ",")
        settings.target = self
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Quit Swift Pal", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = appMenu
        NSApp.mainMenu = menu
    }

    @objc private func showPreferences(_ sender: Any?) {
        let preferences = preferencesWindow ?? PreferencesWindow()
        preferencesWindow = preferences
        preferences.show()
    }
}
