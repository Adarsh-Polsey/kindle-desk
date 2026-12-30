// Kindle Desk. Opened from Applications, it shows the console in your browser and ends. With "keys", from the menu,
// it is "Typing on the Kindle": a small window that takes the keyboard while it is in front and passes every
// key to the Mac helper. It needs no permission, because it only sees keys meant for it. Opening it a
// second time, or clicking anywhere else, ends it.
import AppKit

if !CommandLine.arguments.contains("keys") {
    NSWorkspace.shared.open(URL(string: "http://localhost:9103")!)
    exit(0)
}

let helper = URL(string: "http://localhost:9103/kindle")!
let names: [UInt16: String] = [126: "up", 125: "down", 123: "left", 124: "right", 36: "enter", 76: "enter", 53: "esc", 51: "back",
                               116: "pgup", 121: "pgdn", 115: "home"]

final class Window: NSPanel {
    override var canBecomeKey: Bool { true }
}

final class App: NSObject, NSApplicationDelegate {
    let line = NSTextField(labelWithString: "Typing on the Kindle")
    let hint = NSTextField(labelWithString: "Control-Option-K or a click elsewhere stops it")
    var window: Window!
    var started = false // it has had the keyboard
    let queue: OperationQueue = { // one after another, so letters keep their order
        let q = OperationQueue()
        q.maxConcurrentOperationCount = 1
        return q
    }()

    func applicationDidFinishLaunching(_: Notification) {
        window = Window(contentRect: NSRect(x: 0, y: 0, width: 380, height: 66), styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        let back = NSVisualEffectView(frame: window.contentLayoutRect)
        back.material = .hudWindow
        back.state = .active
        back.wantsLayer = true
        back.layer?.cornerRadius = 16
        let icon = NSImageView(image: NSImage(systemSymbolName: "keyboard", accessibilityDescription: nil)!)
        icon.symbolConfiguration = .init(pointSize: 22, weight: .medium)
        icon.contentTintColor = .controlAccentColor
        line.font = .systemFont(ofSize: 14, weight: .semibold)
        hint.font = .systemFont(ofSize: 11.5)
        hint.textColor = .secondaryLabelColor
        icon.frame = NSRect(x: 18, y: 18, width: 34, height: 30)
        line.frame = NSRect(x: 66, y: 33, width: 300, height: 19)
        hint.frame = NSRect(x: 66, y: 15, width: 300, height: 16)
        [icon, line, hint].forEach(back.addSubview)
        window.contentView = back
        window.isOpaque = false
        window.backgroundColor = .clear
        window.level = .statusBar
        window.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        let mouse = NSEvent.mouseLocation
        let screen = (NSScreen.screens.first { $0.frame.contains(mouse) } ?? NSScreen.main!).visibleFrame
        window.setFrameOrigin(NSPoint(x: screen.midX - 190, y: screen.minY + 48))
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)

        NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .leftMouseDown]) { [weak self] event in
            guard let self else { return event }
            if event.type == .leftMouseDown, !self.started {
                NSApp.activate(ignoringOtherApps: true)
                self.window.makeKeyAndOrderFront(nil)
                self.showState()
                return nil
            }
            if event.type == .leftMouseDown || (event.modifierFlags.contains(.command) && "qw".contains(event.charactersIgnoringModifiers ?? "-")) {
                NSApp.terminate(nil)
                return nil
            }
            if event.modifierFlags.intersection([.command, .control, .option]).isEmpty { self.pass(event) }
            return nil
        }
        NotificationCenter.default.addObserver(forName: NSWindow.didResignKeyNotification, object: window, queue: .main) { [weak self] _ in
            if self?.started == true { NSApp.terminate(nil) }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { self.showState() }
    }

    // Opened again while it is on: that is the switch being turned off.
    func applicationShouldHandleReopen(_: NSApplication, hasVisibleWindows _: Bool) -> Bool {
        NSApp.terminate(nil)
        return false
    }

    // It says so when another app would not let go of the keyboard.
    func showState() {
        let on = window.isKeyWindow
        line.stringValue = on ? "Typing on the Kindle" : "Click here to type on the Kindle"
        hint.stringValue = on ? "Control-Option-K or a click elsewhere stops it" : "Another app has the keyboard"
        started = on
    }

    func pass(_ event: NSEvent) {
        let typed = event.characters ?? ""
        let plain = typed.count == 1 && typed.unicodeScalars.allSatisfy { (0x20...0x7e).contains($0.value) }
        guard let key = names[event.keyCode] ?? (plain ? typed : nil) else { return }
        var ask = URLRequest(url: helper, timeoutInterval: 4)
        ask.httpMethod = "POST"
        ask.setValue("http://localhost:9103", forHTTPHeaderField: "Origin")
        ask.httpBody = try? JSONSerialization.data(withJSONObject: ["do": "type", "key": key])
        queue.addOperation {
            let done = DispatchSemaphore(value: 0)
            var ok = false
            URLSession.shared.dataTask(with: ask) { _, answer, _ in
                ok = (answer as? HTTPURLResponse)?.statusCode == 204
                done.signal()
            }.resume()
            done.wait()
            let well = ok
            DispatchQueue.main.async {
                self.line.stringValue = well ? "Typing on the Kindle" : "The Kindle is not there"
                self.line.textColor = well ? .labelColor : .systemRed
            }
        }
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let delegate = App()
app.delegate = delegate
app.run()
