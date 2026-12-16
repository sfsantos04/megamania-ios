import AVFoundation
import Foundation

/// Toca os sons do Megamania (gerados por scripts/make_sounds.py a partir das
/// rotinas de audio do ROM). Pools de AVAudioPlayer para sobrepor efeitos.
final class Sfx {
    static let shared = Sfx()
    private let names = ["fire", "kill", "death", "wave_start", "bonus"]
    private var players: [String: [AVAudioPlayer]] = [:]
    private var cursor: [String: Int] = [:]

    private init() {
        try? AVAudioSession.sharedInstance().setCategory(.ambient, options: [.mixWithOthers])
        try? AVAudioSession.sharedInstance().setActive(true)
        for n in names {
            guard let url = Bundle.main.url(forResource: n, withExtension: "wav") else { continue }
            var arr: [AVAudioPlayer] = []
            for _ in 0..<3 {
                if let p = try? AVAudioPlayer(contentsOf: url) {
                    p.prepareToPlay()
                    arr.append(p)
                }
            }
            if !arr.isEmpty { players[n] = arr }
        }
    }

    func play(_ name: String, volume: Float = 0.8) {
        guard let arr = players[name], !arr.isEmpty else { return }
        let i = cursor[name] ?? 0
        let p = arr[i % arr.count]
        cursor[name] = (i + 1) % arr.count
        p.stop()
        p.currentTime = 0
        p.volume = volume
        p.play()
    }
}
