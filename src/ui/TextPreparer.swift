import AppKit
import CoreText
import SwiftPalBridge

enum TextPreparer {
    private static let encoding = String.Encoding(
        rawValue: CFStringConvertEncodingToNSStringEncoding(CFStringEncoding(CFStringEncodings.GB_18030_2000.rawValue)))

    static func prepare(_ host: GameHost) {
        var used = Set<UInt32>((0x20..<0x7f).map { UInt32($0) })
        var buffer = [UInt8](repeating: 0, count: 4096)

        func load(count: Int, copy: (Int, inout [UInt8]) -> Int, store: (Int, [UInt32]) -> Void) {
            for index in 0..<count {
                var length = copy(index, &buffer)
                if length > buffer.count {
                    buffer = [UInt8](repeating: 0, count: length)
                    length = copy(index, &buffer)
                }
                let codepoints = decode(Array(buffer[0..<min(length, buffer.count)]))
                used.formUnion(codepoints)
                store(index, codepoints)
            }
        }

        load(count: host.messageCount()) { index, bytes in
            bytes.withUnsafeMutableBufferPointer { host.copyMessage(index, $0.baseAddress, $0.count) }
        } store: { index, codepoints in
            codepoints.withUnsafeBufferPointer { host.setMessage(index, $0.baseAddress, $0.count) }
        }
        load(count: host.wordCount()) { index, bytes in
            bytes.withUnsafeMutableBufferPointer { host.copyWord(index, $0.baseAddress, $0.count) }
        } store: { index, codepoints in
            codepoints.withUnsafeBufferPointer { host.setWord(index, $0.baseAddress, $0.count) }
        }

        let rasterizer = GlyphRasterizer()
        for codepoint in used {
            guard let scalar = Unicode.Scalar(codepoint) else {
                continue
            }
            let (width, rows) = rasterizer.render(scalar)
            rows.withUnsafeBufferPointer { host.setGlyph(codepoint, Int32(width), $0.baseAddress) }
        }
    }

    static func decode(_ bytes: [UInt8]) -> [UInt32] {
        var trimmed = bytes
        while let last = trimmed.last, last == 0 {
            trimmed.removeLast()
        }
        if let text = String(bytes: trimmed, encoding: encoding) {
            return text.unicodeScalars.map { $0.value }
        }
        var result: [UInt32] = []
        var index = 0
        while index < trimmed.count {
            let byte = trimmed[index]
            if byte < 0x80 {
                result.append(UInt32(byte))
                index += 1
                continue
            }
            if index + 1 < trimmed.count, let text = String(bytes: trimmed[index...index + 1], encoding: encoding) {
                result.append(contentsOf: text.unicodeScalars.map { $0.value })
            }
            index += 2
        }
        return result
    }
}

private final class GlyphRasterizer {
    private let size = 16
    private let font: CTFont
    private let narrowFont: CTFont
    private let context: CGContext

    init() {
        font = CTFontCreateWithName("Hiragino Sans GB W3" as CFString, 15, nil)
        narrowFont = CTFontCreateWithName("Hiragino Sans GB W3" as CFString, 13, nil)
        context = CGContext(
            data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: size,
            space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)!
        context.setAllowsAntialiasing(true)
        context.setShouldSmoothFonts(false)
    }

    func render(_ scalar: Unicode.Scalar) -> (Int, [UInt16]) {
        let width = scalar.value < 0x80 ? 8 : 16
        context.setShouldAntialias(scalar.value >= 0x80)
        context.setFillColor(gray: 0, alpha: 1)
        context.fill(CGRect(x: 0, y: 0, width: size, height: size))
        let attributes: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): scalar.value < 0x80 ? narrowFont : font,
            NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: 1, alpha: 1),
        ]
        let line = CTLineCreateWithAttributedString(NSAttributedString(string: String(scalar), attributes: attributes))
        let advance = CGFloat(CTLineGetTypographicBounds(line, nil, nil, nil))
        let x = max(0, (CGFloat(width) - advance) / 2).rounded(.down)
        context.textPosition = CGPoint(x: x, y: 3)
        CTLineDraw(line, context)
        var rows = [UInt16](repeating: 0, count: size)
        guard let data = context.data?.assumingMemoryBound(to: UInt8.self) else {
            return (width, rows)
        }
        for row in 0..<size {
            var bits: UInt16 = 0
            for column in 0..<width where data[row * size + column] >= 102 {
                bits |= 0x8000 >> UInt16(column)
            }
            rows[row] = bits
        }
        return (width, rows)
    }
}
