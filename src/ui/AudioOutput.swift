import AVFoundation
import SwiftPalBridge

final class AudioOutput {
    private let engine = AVAudioEngine()
    private var source: AVAudioSourceNode?

    init(host: GameHost) {
        let channels = Int(GameHost.audioChannels())
        guard let format = AVAudioFormat(standardFormatWithSampleRate: Double(GameHost.audioRate()),
                                         channels: AVAudioChannelCount(channels)) else {
            return
        }
        var scratch = [Float](repeating: 0, count: 16384 * channels)
        let node = AVAudioSourceNode(format: format) { _, _, frameCount, bufferList in
            let frames = Int(frameCount)
            if scratch.count < frames * channels {
                scratch = [Float](repeating: 0, count: frames * channels)
            }
            scratch.withUnsafeMutableBufferPointer { buffer in
                host.renderAudio(buffer.baseAddress, Int32(frames))
            }
            for (channel, buffer) in UnsafeMutableAudioBufferListPointer(bufferList).enumerated() {
                guard let data = buffer.mData?.assumingMemoryBound(to: Float.self) else {
                    continue
                }
                let c = min(channel, channels - 1)
                for i in 0..<frames {
                    data[i] = scratch[i * channels + c]
                }
            }
            return noErr
        }
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: format)
        source = node
        try? engine.start()
    }

    func stop() {
        engine.stop()
    }
}
