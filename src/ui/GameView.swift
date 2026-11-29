import AppKit
import SwiftPalBridge

final class GameView: NSView {
    private enum Key: UInt32 {
        case up = 1
        case down = 2
        case left = 4
        case right = 8
        case search = 16
        case menu = 32
    }

    private let host: GameHost
    private let audio: AudioOutput
    private var pixels: [UInt32]
    private var timer: Timer?
    private let width = Int(GameHost.screenWidth())
    private let height = Int(GameHost.screenHeight())

    init(host: GameHost) {
        self.host = host
        audio = AudioOutput(host: host)
        pixels = [UInt32](repeating: 0xff00_0000, count: Int(GameHost.screenWidth() * GameHost.screenHeight()))
        super.init(frame: NSRect(x: 0, y: 0, width: 640, height: 400))
        wantsLayer = true
        layer?.backgroundColor = NSColor.black.cgColor
        layer?.magnificationFilter = .nearest
        layer?.contentsGravity = .resizeAspect
        let timer = Timer(timeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in
            self?.refresh()
        }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
    }

    required init?(coder: NSCoder) {
        nil
    }

    override var acceptsFirstResponder: Bool { true }

    func shutdown() {
        timer?.invalidate()
        audio.stop()
    }

    private func refresh() {
        if host.finished() {
            timer?.invalidate()
            NSApp.terminate(nil)
            return
        }
        let changed = pixels.withUnsafeMutableBufferPointer { buffer in
            host.copyFrame(buffer.baseAddress)
        }
        guard changed else {
            return
        }
        let data = pixels.withUnsafeBufferPointer { Data(buffer: $0) }
        guard let provider = CGDataProvider(data: data as CFData),
              let image = CGImage(
                width: width,
                height: height,
                bitsPerComponent: 8,
                bitsPerPixel: 32,
                bytesPerRow: width * 4,
                space: CGColorSpaceCreateDeviceRGB(),
                bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
                provider: provider,
                decode: nil,
                shouldInterpolate: false,
                intent: .defaultIntent)
        else {
            return
        }
        layer?.contents = image
    }

    private func key(for event: NSEvent) -> Key? {
        switch event.keyCode {
        case 126: return .up
        case 125: return .down
        case 123: return .left
        case 124: return .right
        case 36, 49, 76: return .search
        case 53: return .menu
        default: return nil
        }
    }

    override func keyDown(with event: NSEvent) {
        guard let key = key(for: event) else {
            super.keyDown(with: event)
            return
        }
        if !event.isARepeat {
            host.keyDown(key.rawValue)
        }
    }

    override func keyUp(with event: NSEvent) {
        guard let key = key(for: event) else {
            super.keyUp(with: event)
            return
        }
        host.keyUp(key.rawValue)
    }
}
