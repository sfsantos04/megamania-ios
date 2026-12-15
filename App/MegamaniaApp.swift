import SwiftUI
import SpriteKit

@main
struct MegamaniaApp: App {
    var body: some Scene {
        WindowGroup {
            GameView()
        }
    }
}

struct GameView: View {
    var body: some View {
        SpriteView(scene: GameScene.shared, options: [.ignoresSiblingOrder])
            .ignoresSafeArea()
            .background(Color.black)
    }
}
