import SpriteKit
import UIKit
import AVFoundation

/// Cena do jogo: desenha o campo TIA 160x192 com sprites neon (arte do ROM) e
/// roda o nucleo C (core/mm.c) a 60 Hz fixos.
final class GameScene: SKScene {

    static let shared: GameScene = {
        let s = GameScene(size: CGSize(width: 393, height: 852))
        s.scaleMode = .resizeFill
        return s
    }()

    // estados do nucleo (core/mm.h: MM_PLAYING, MM_DYING, MM_GAMEOVER, MM_WAVE_INTRO)
    private let stPlaying: UInt8 = 0
    private let stDying: UInt8 = 1
    private let stGameOver: UInt8 = 2
    private let stIntro: UInt8 = 3

    private let names = ["HAMBURGERS", "COOKIES", "BUGS", "RADIAL TIRES", "DIAMONDS",
                         "STEAM IRONS", "BOW TIES", "SPACE DICE"]
    private let colors: [UIColor] = [
        UIColor(red: 1.00, green: 0.75, blue: 0.24, alpha: 1),
        UIColor(red: 0.24, green: 0.78, blue: 1.00, alpha: 1),
        UIColor(red: 0.59, green: 0.94, blue: 0.16, alpha: 1),
        UIColor(red: 1.00, green: 0.35, blue: 0.86, alpha: 1),
        UIColor(red: 0.67, green: 0.47, blue: 1.00, alpha: 1),
        UIColor(red: 0.43, green: 0.67, blue: 1.00, alpha: 1),
        UIColor(red: 1.00, green: 0.43, blue: 0.43, alpha: 1),
        UIColor(red: 1.00, green: 0.82, blue: 0.35, alpha: 1),
    ]
    // rows do frame 0 de cada inimigo e chunks visiveis nas ondas impares (do ROM)
    private let oddChunks: [[Int]] = [[0, 1, 2], [1, 2, -1], [0, 1, 2], [1, 2, 3],
                                      [0, 1, 2], [1, 2, -1], [0, 1, 2], [0, 1, 2]]
    private let maxEnemies = 18
    private let playerMin = 24
    private let playerMax = 132
    private let energyMax = 83.0

    private var game = MmGame()
    private var didStart = false
    private var built = false

    // layout
    private var S: CGFloat = 2.45
    private var fieldTopY: CGFloat = 0
    private var fieldBottomY: CGFloat = 0
    private var barRect = CGRect.zero

    // input
    private var touchX: CGFloat = 80
    private var touching = false
    private var touchIdle: TimeInterval = 0
    private var attract = true

    private var lastTime: TimeInterval = 0
    private var acc: TimeInterval = 0

    // nodes
    private let bgNode = SKSpriteNode()
    private let world = SKNode()
    private let titleLabel = SKLabelNode(fontNamed: "AvenirNext-Heavy")
    private let scoreCaption = SKLabelNode(fontNamed: "AvenirNext-DemiBold")
    private let scoreLabel = SKLabelNode(fontNamed: "AvenirNext-Bold")
    private let waveLabel = SKLabelNode(fontNamed: "AvenirNext-Bold")
    private let waveNameLabel = SKLabelNode(fontNamed: "AvenirNext-DemiBold")
    private let energyCaption = SKLabelNode(fontNamed: "AvenirNext-DemiBold")
    private let hintLabel = SKLabelNode(fontNamed: "AvenirNext-DemiBold")
    private let introBig = SKLabelNode(fontNamed: "AvenirNext-Heavy")
    private let introSub = SKLabelNode(fontNamed: "AvenirNext-DemiBold")
    private let overBig = SKLabelNode(fontNamed: "AvenirNext-Heavy")
    private let overSub = SKLabelNode(fontNamed: "AvenirNext-DemiBold")

    private var enemyNodes: [SKSpriteNode] = []
    private var enemyNodesB: [SKSpriteNode] = []   // copia do inimigo que atravessa a borda (wrap)
    private var shipNode = SKSpriteNode(texture: SKTexture(imageNamed: "Ship"))
    private var livesNodes: [SKSpriteNode] = []
    private var barBG = SKShapeNode()
    private var barFill = SKShapeNode()
    private var barCap = SKShapeNode()
    private var missileNode = SKShapeNode()
    private var emNodes: [SKShapeNode] = []
    private var flashNode = SKSpriteNode(color: .white, size: CGSize(width: 10, height: 10))
    private var titlePanel = SKShapeNode()
    private var barFrame = SKShapeNode()
    private var flameA = SKShapeNode()
    private var flameB = SKShapeNode()
    private var lastState: UInt8 = 255
    private var resetRect = CGRect.zero
    private var resetLabel = SKLabelNode(fontNamed: "AvenirNext-Bold")
    private var enemyFlames: [SKShapeNode] = []

    // MARK: - setup

    override func didMove(to view: SKView) {
        view.isMultipleTouchEnabled = false
        buildIfNeeded()
        if !didStart {
            didStart = true
            mm_init(&game)
        }
    }

    override func didChangeSize(_ oldSize: CGSize) {
        if built && size.width > 0 && size.height > 0 {
            layout()
            refreshBackground()
        }
    }

    override func update(_ currentTime: TimeInterval) {
        buildIfNeeded()
        if lastTime == 0 { lastTime = currentTime }
        var dt = currentTime - lastTime
        lastTime = currentTime
        if dt < 0 { dt = 0 }
        if dt > 0.25 { dt = 0.25 }
        acc += dt
        let step = 1.0 / 60.0
        var guardCount = 0
        while acc >= step && guardCount < 5 {
            acc -= step
            stepGame()
            guardCount += 1
        }
        render()
    }

    private func buildIfNeeded() {
        if built { return }
        built = true
        removeAllChildren()
        backgroundColor = SKColor(red: 0.02, green: 0.01, blue: 0.06, alpha: 1)
        bgNode.zPosition = -10
        addChild(bgNode)
        addChild(world)
        layout()
        refreshBackground()
    }

    private func refreshBackground() {
        bgNode.texture = makeBackgroundTexture()
        bgNode.size = size
        bgNode.position = CGPoint(x: size.width / 2, y: size.height / 2)
    }

    private func nebulaBlob(_ cg: CGContext, _ x: CGFloat, _ y: CGFloat, _ r: CGFloat, _ col: UIColor) {
        let cols = [col.cgColor, col.withAlphaComponent(0).cgColor] as CFArray
        if let g = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: cols, locations: [0, 1]) {
            let c = CGPoint(x: x, y: y)
            cg.drawRadialGradient(g, startCenter: c, startRadius: 0, endCenter: c, endRadius: r,
                                  options: [.drawsAfterEndLocation])
        }
    }

    private func makeBackgroundTexture() -> SKTexture {
        let sz = size
        let W = sz.width, H = sz.height
        let renderer = UIGraphicsImageRenderer(size: sz)
        let img = renderer.image { ctx in
            let cg = ctx.cgContext
            // base: azul-noite escuro em cima, roxo profundo embaixo
            let c0 = UIColor(red: 0.008, green: 0.010, blue: 0.035, alpha: 1).cgColor
            let c1 = UIColor(red: 0.050, green: 0.022, blue: 0.105, alpha: 1).cgColor
            if let grad = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(),
                                     colors: [c0, c1] as CFArray, locations: [0, 1]) {
                cg.drawLinearGradient(grad, start: CGPoint(x: 0, y: 0), end: CGPoint(x: 0, y: H), options: [])
            }
            // faixa de nebulosa diagonal (esquerda-centro -> direita-topo)
            nebulaBlob(cg, W * 0.14, H * 0.58, W * 0.60, UIColor(red: 0.50, green: 0.16, blue: 0.62, alpha: 0.62))
            nebulaBlob(cg, W * 0.36, H * 0.50, W * 0.52, UIColor(red: 0.36, green: 0.16, blue: 0.74, alpha: 0.58))
            nebulaBlob(cg, W * 0.62, H * 0.42, W * 0.52, UIColor(red: 0.16, green: 0.34, blue: 0.82, alpha: 0.52))
            nebulaBlob(cg, W * 0.86, H * 0.44, W * 0.40, UIColor(red: 0.14, green: 0.52, blue: 0.86, alpha: 0.44))
            nebulaBlob(cg, W * 0.26, H * 0.60, W * 0.34, UIColor(red: 0.72, green: 0.24, blue: 0.56, alpha: 0.46))
            nebulaBlob(cg, W * 0.52, H * 0.34, W * 0.26, UIColor(red: 0.72, green: 0.62, blue: 1.00, alpha: 0.34))
            nebulaBlob(cg, W * 0.40, H * 0.50, W * 0.10, UIColor(red: 0.85, green: 0.75, blue: 1.00, alpha: 0.30))
            nebulaBlob(cg, W * 0.50, H * 0.86, W * 0.80, UIColor(red: 0.02, green: 0.01, blue: 0.05, alpha: 0.70))
            nebulaBlob(cg, W * 0.50, H * 0.02, W * 0.60, UIColor(red: 0.02, green: 0.01, blue: 0.05, alpha: 0.60))

            // poeira de estrelas (densa, deterministica)
            var seed: UInt64 = 0x9E3779B97F4A7C15
            func rnd() -> CGFloat {
                seed = seed &* 6364136223846793005 &+ 1442695040888963407
                return CGFloat((seed >> 33) % 100000) / 100000.0
            }
            for i in 0..<1400 {
                let x = rnd() * W, y = rnd() * H
                let a = 0.10 + rnd() * rnd() * 0.85
                let s: CGFloat = i % 31 == 0 ? 2.6 : (i % 7 == 0 ? 1.7 : 1.0)
                cg.setFillColor(UIColor(red: 0.85, green: 0.90, blue: 1.0, alpha: a).cgColor)
                cg.fillEllipse(in: CGRect(x: x, y: y, width: s, height: s))
            }
            // lua escura no alto a esquerda
            let moonC = CGPoint(x: W * 0.30, y: H * 0.285)
            let moonR = W * 0.034
            if let mg = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(),
                                   colors: [UIColor(red: 0.16, green: 0.14, blue: 0.26, alpha: 1).cgColor,
                                            UIColor(red: 0.05, green: 0.05, blue: 0.10, alpha: 1).cgColor] as CFArray,
                                   locations: [0, 1]) {
                cg.saveGState()
                cg.addEllipse(in: CGRect(x: moonC.x - moonR, y: moonC.y - moonR, width: moonR * 2, height: moonR * 2))
                cg.clip()
                cg.drawLinearGradient(mg, start: CGPoint(x: moonC.x - moonR, y: moonC.y - moonR),
                                      end: CGPoint(x: moonC.x + moonR, y: moonC.y + moonR), options: [])
                cg.restoreGState()
            }
            // planeta com anel a direita
            let pc = CGPoint(x: W * 0.86, y: H * 0.615)
            let pr = W * 0.042
            cg.saveGState()
            cg.translateBy(x: pc.x, y: pc.y)
            cg.rotate(by: -0.45)
            cg.setStrokeColor(UIColor(red: 0.55, green: 0.58, blue: 0.80, alpha: 0.55).cgColor)
            cg.setLineWidth(W * 0.008)
            cg.strokeEllipse(in: CGRect(x: -pr * 1.9, y: -pr * 0.55, width: pr * 3.8, height: pr * 1.1))
            cg.setFillColor(UIColor(red: 0.10, green: 0.09, blue: 0.18, alpha: 1).cgColor)
            cg.fillEllipse(in: CGRect(x: -pr, y: -pr, width: pr * 2, height: pr * 2))
            cg.setFillColor(UIColor(red: 0.18, green: 0.16, blue: 0.30, alpha: 0.9).cgColor)
            cg.fillEllipse(in: CGRect(x: -pr * 0.8, y: -pr * 0.9, width: pr * 1.3, height: pr * 1.3))
            cg.restoreGState()
            // vinheta
            if let vg = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(),
                                   colors: [UIColor(white: 0, alpha: 0).cgColor,
                                            UIColor(white: 0, alpha: 0.40).cgColor] as CFArray,
                                   locations: [0.55, 1]) {
                let c = CGPoint(x: W / 2, y: H / 2)
                cg.drawRadialGradient(vg, startCenter: c, startRadius: 0, endCenter: c, endRadius: max(W, H) * 0.75,
                                      options: [.drawsAfterEndLocation])
            }
        }
        return SKTexture(image: img)
    }

    private func chamferPath(_ r: CGRect, _ c: CGFloat) -> CGPath {
        let p = CGMutablePath()
        let k = min(c, min(r.width, r.height) / 2)
        p.move(to: CGPoint(x: r.minX + k, y: r.minY))
        p.addLine(to: CGPoint(x: r.maxX - k, y: r.minY))
        p.addLine(to: CGPoint(x: r.maxX, y: r.minY + k))
        p.addLine(to: CGPoint(x: r.maxX, y: r.maxY - k))
        p.addLine(to: CGPoint(x: r.maxX - k, y: r.maxY))
        p.addLine(to: CGPoint(x: r.minX + k, y: r.maxY))
        p.addLine(to: CGPoint(x: r.minX, y: r.maxY - k))
        p.addLine(to: CGPoint(x: r.minX, y: r.minY + k))
        p.closeSubpath()
        return p
    }

    private func layout() {
        S = size.width / 160.0
        let fieldH = 192.0 * S
        let leftover = max(0, size.height - fieldH)
        let topBand = leftover * 0.52
        fieldTopY = size.height - topBand
        fieldBottomY = fieldTopY - fieldH

        world.removeAllChildren()
        enemyNodes.removeAll()
        enemyNodesB.removeAll()
        livesNodes.removeAll()
        emNodes.removeAll()

        let topInset = size.height * 0.078          // Dynamic Island / notch
        let top = fieldTopY - topInset
        titleLabel.text = "M E G A M A N I A"
        titleLabel.fontSize = max(14, size.width * 0.044)
        titleLabel.fontColor = UIColor(red: 0.49, green: 0.98, blue: 1.0, alpha: 1)
        titleLabel.horizontalAlignmentMode = .center
        titleLabel.position = CGPoint(x: size.width / 2, y: top + topBand - 22)
        titlePanel.removeFromParent()
        let tw = max(190, size.width * 0.62)
        let th = max(28, size.width * 0.095)
        let prect = CGRect(x: size.width / 2 - tw / 2, y: titleLabel.position.y - th * 0.36,
                           width: tw, height: th)
        titlePanel = SKShapeNode(path: chamferPath(prect, th * 0.42))
        titlePanel.fillColor = SKColor(red: 0.03, green: 0.09, blue: 0.16, alpha: 0.72)
        titlePanel.strokeColor = SKColor(red: 0.36, green: 0.88, blue: 1.0, alpha: 0.95)
        titlePanel.lineWidth = 1.6
        titlePanel.glowWidth = 4
        titlePanel.zPosition = -1
        world.addChild(titlePanel)
        world.addChild(titleLabel)

        scoreCaption.text = "S C O R E"
        scoreCaption.fontSize = max(10, size.width * 0.026)
        scoreCaption.fontColor = UIColor(red: 0.47, green: 0.41, blue: 0.75, alpha: 1)
        scoreCaption.horizontalAlignmentMode = .left
        scoreCaption.position = CGPoint(x: 22, y: top + topBand - 62)
        world.addChild(scoreCaption)

        scoreLabel.text = "000000"
        scoreLabel.fontSize = max(30, size.width * 0.098)
        scoreLabel.fontColor = UIColor(white: 0.94, alpha: 1)
        scoreLabel.horizontalAlignmentMode = .left
        scoreLabel.verticalAlignmentMode = .center
        scoreLabel.position = CGPoint(x: 20, y: top + topBand - 96)
        world.addChild(scoreLabel)

        waveLabel.text = "WAVE 01"
        waveLabel.fontSize = max(18, size.width * 0.05)
        waveLabel.fontColor = UIColor(white: 0.94, alpha: 1)
        waveLabel.horizontalAlignmentMode = .right
        waveLabel.position = CGPoint(x: size.width - 22, y: top + topBand - 58)
        world.addChild(waveLabel)

        waveNameLabel.text = "HAMBURGERS"
        waveNameLabel.fontSize = max(11, size.width * 0.028)
        waveNameLabel.fontColor = colors[0]
        waveNameLabel.horizontalAlignmentMode = .right
        waveNameLabel.position = CGPoint(x: size.width - 22, y: top + topBand - 84)
        world.addChild(waveNameLabel)

        // energia
        let by = fieldBottomY - max(46, leftover * 0.13)
        energyCaption.text = "E N E R G Y"
        energyCaption.fontSize = max(11, size.width * 0.03)
        energyCaption.fontColor = UIColor(red: 0.59, green: 0.53, blue: 0.86, alpha: 1)
        energyCaption.horizontalAlignmentMode = .left
        energyCaption.position = CGPoint(x: 22, y: by)
        world.addChild(energyCaption)

        let bx0 = 22 + energyCaption.frame.width + 14
        let bx1 = size.width - 22
        barRect = CGRect(x: bx0, y: by - 2, width: bx1 - bx0, height: max(14, size.width * 0.05))
        barBG = SKShapeNode(rect: barRect, cornerRadius: barRect.height / 2)
        barBG.fillColor = SKColor(red: 0.10, green: 0.06, blue: 0.19, alpha: 1)
        barBG.strokeColor = .clear
        world.addChild(barBG)
        barFill = SKShapeNode(rect: CGRect(x: barRect.minX + 2, y: barRect.minY + 2, width: 1, height: barRect.height - 4),
                              cornerRadius: barRect.height / 2)
        barFill.fillColor = SKColor(red: 1.0, green: 0.78, blue: 0.24, alpha: 1)
        barFill.strokeColor = .clear
        barFill.glowWidth = 0
        world.addChild(barFill)
        barFrame = SKShapeNode(path: chamferPath(barRect.insetBy(dx: -4, dy: -4), barRect.height * 0.62))
        barFrame.fillColor = .clear
        barFrame.strokeColor = SKColor(red: 0.36, green: 0.86, blue: 1.0, alpha: 0.85)
        barFrame.lineWidth = 1.5
        barFrame.glowWidth = 3
        world.addChild(barFrame)
        barCap = SKShapeNode(rect: CGRect(x: 0, y: 0, width: barRect.height * 0.9, height: barRect.height - 4), cornerRadius: 3)
        barCap.fillColor = SKColor(red: 1.0, green: 0.24, blue: 0.24, alpha: 1)
        barCap.strokeColor = .clear
        world.addChild(barCap)

        // vidas
        for i in 0..<6 {
            let n = SKSpriteNode(texture: SKTexture(imageNamed: "Ship"))
            n.size = CGSize(width: 10 * S * 0.86, height: 15 * S * 0.72)
            n.anchorPoint = CGPoint(x: 0.5, y: 1)
            n.position = CGPoint(x: 22 + 10 * S * 0.86 * 0.5 + CGFloat(i) * 10 * S * 0.9,
                                 y: by - barRect.height * 0.5 - 10)
            n.alpha = 0
            world.addChild(n)
            livesNodes.append(n)
        }

        hintLabel.text = "A R R A S T E   P A R A   M O V E R"
        hintLabel.fontSize = max(9, size.width * 0.023)
        hintLabel.fontColor = UIColor(red: 0.43, green: 0.38, blue: 0.67, alpha: 1)
        hintLabel.horizontalAlignmentMode = .right
        hintLabel.position = CGPoint(x: size.width - 22, y: by - barRect.height * 0.5 - 22)
        world.addChild(hintLabel)

        // inimigos
        for _ in 0..<maxEnemies {
            let n = SKSpriteNode(texture: SKTexture(imageNamed: "Sprite_0_0"))
            n.anchorPoint = CGPoint(x: 0, y: 1)
            n.alpha = 0
            world.addChild(n)
            enemyNodes.append(n)
        }
        // copias para o wrap horizontal (inimigo saindo por um lado aparece no outro)
        for _ in 0..<maxEnemies {
            let n = SKSpriteNode(texture: SKTexture(imageNamed: "Sprite_0_0"))
            n.anchorPoint = CGPoint(x: 0, y: 1)
            n.alpha = 0
            world.addChild(n)
            enemyNodesB.append(n)
        }
        // nave
        shipNode.anchorPoint = CGPoint(x: 0, y: 1)
        shipNode.size = CGSize(width: 16 * S, height: 24 * S)
        world.addChild(shipNode)
        // misseis
        missileNode = SKShapeNode(rectOf: CGSize(width: max(2.5, 1.6 * S), height: 6 * S), cornerRadius: S)
        missileNode.fillColor = UIColor(red: 0.9, green: 1.0, blue: 1.0, alpha: 1)
        missileNode.strokeColor = UIColor(red: 0.75, green: 0.97, blue: 1.0, alpha: 1)
        missileNode.lineWidth = 1
        missileNode.glowWidth = 3
        missileNode.alpha = 0
        world.addChild(missileNode)
        for _ in 0..<2 {
            let n = SKShapeNode(rectOf: CGSize(width: max(2.5, 1.6 * S), height: 6 * S), cornerRadius: S)
            n.fillColor = UIColor(red: 1.0, green: 0.3, blue: 0.3, alpha: 1)
            n.strokeColor = UIColor(red: 1.0, green: 0.45, blue: 0.45, alpha: 1)
            n.lineWidth = 1
            n.glowWidth = 3
            n.alpha = 0
            world.addChild(n)
            emNodes.append(n)
        }
        // overlays
        let mid = CGPoint(x: size.width / 2, y: fieldBottomY + fieldH * 0.56)
        introBig.text = "WAVE 01"
        introBig.fontSize = max(28, size.width * 0.088)
        introBig.fontColor = .white
        introBig.horizontalAlignmentMode = .center
        introBig.position = mid
        introBig.alpha = 0
        world.addChild(introBig)
        introSub.text = "HAMBURGERS"
        introSub.fontSize = max(12, size.width * 0.034)
        introSub.fontColor = colors[0]
        introSub.horizontalAlignmentMode = .center
        introSub.position = CGPoint(x: mid.x, y: mid.y - size.width * 0.075)
        introSub.alpha = 0
        world.addChild(introSub)

        overBig.text = "GAME OVER"
        overBig.fontSize = max(28, size.width * 0.085)
        overBig.fontColor = UIColor(red: 1.0, green: 0.45, blue: 0.5, alpha: 1)
        overBig.horizontalAlignmentMode = .center
        overBig.position = mid
        overBig.alpha = 0
        world.addChild(overBig)
        overSub.text = "TOQUE PARA JOGAR DE NOVO"
        overSub.fontSize = max(11, size.width * 0.028)
        overSub.fontColor = UIColor(white: 0.8, alpha: 1)
        overSub.horizontalAlignmentMode = .center
        overSub.position = CGPoint(x: mid.x, y: mid.y - size.width * 0.075)
        overSub.alpha = 0
        world.addChild(overSub)

        for f in [flameA, flameB] {
            f.removeFromParent()
            f.path = CGPath(ellipseIn: CGRect(x: -1.7 * S, y: -4.2 * S, width: 3.4 * S, height: 8.4 * S), transform: nil)
            f.fillColor = SKColor(red: 0.55, green: 0.86, blue: 1.0, alpha: 0.95)
            f.strokeColor = SKColor(red: 0.72, green: 0.95, blue: 1.0, alpha: 0.9)
            f.lineWidth = 0.6
            f.glowWidth = 5
            f.blendMode = .add
            f.run(SKAction.repeatForever(SKAction.sequence([
                SKAction.scaleY(to: 1.25, duration: 0.07),
                SKAction.scaleY(to: 0.75, duration: 0.09)
            ])))
            world.addChild(f)
        }
        // botao RESET (canto superior direito, no nivel do painel do titulo)
        let rw: CGFloat = max(54, size.width * 0.15), rh: CGFloat = max(20, size.width * 0.056)
        resetRect = CGRect(x: 12, y: titleLabel.position.y - rh * 0.45, width: rw, height: rh)
        let rb = SKShapeNode(path: chamferPath(resetRect, rh * 0.42))
        rb.fillColor = SKColor(red: 0.05, green: 0.10, blue: 0.18, alpha: 0.85)
        rb.strokeColor = SKColor(red: 0.36, green: 0.88, blue: 1.0, alpha: 0.9)
        rb.lineWidth = 1.2
        rb.glowWidth = 3
        rb.zPosition = 6
        world.addChild(rb)
        resetLabel.removeFromParent()
        resetLabel.text = "RESET"
        resetLabel.fontSize = max(9, size.width * 0.026)
        resetLabel.fontColor = UIColor(red: 0.72, green: 0.95, blue: 1.0, alpha: 1)
        resetLabel.horizontalAlignmentMode = .center
        resetLabel.verticalAlignmentMode = .center
        resetLabel.position = CGPoint(x: resetRect.midX, y: resetRect.midY)
        resetLabel.name = "reset"
        resetLabel.zPosition = 6
        rb.name = "reset"
        world.addChild(resetLabel)

        // chamas curtas sob cada inimigo (como na arte de referencia)
        enemyFlames.removeAll()
        for _ in 0..<maxEnemies {
            let f = SKShapeNode(ellipseOf: CGSize(width: 4.0 * S, height: 7.0 * S))
            f.fillColor = SKColor(red: 0.55, green: 0.85, blue: 1.0, alpha: 0.95)
            f.strokeColor = SKColor(red: 0.8, green: 0.97, blue: 1.0, alpha: 0.9)
            f.lineWidth = 0.5
            f.glowWidth = 4
            f.blendMode = .add
            f.alpha = 0
            world.addChild(f)
            enemyFlames.append(f)
        }

        flashNode.alpha = 0
        flashNode.anchorPoint = CGPoint(x: 0, y: 1)
        flashNode.position = CGPoint(x: 0, y: size.height)
        flashNode.size = size
        world.addChild(flashNode)
    }

    // MARK: - loop

    private func stepGame() {
        if game.state == stGameOver {
            return
        }
        var tx: Int16 = game.playerX
        var firing: UInt8 = 0
        if attract {
            tx = autopilotTarget()
            firing = 1
        } else if touching {
            let clamped = min(CGFloat(playerMax), max(CGFloat(playerMin), touchX))
            tx = Int16(clamped)
            firing = 1
        }
        if touching {
            touchIdle = 0
        } else {
            touchIdle += 1.0 / 60.0
            if !attract && touchIdle > 4.0 && game.state == stPlaying {
                attract = true
            }
        }
        mm_update(&game, tx, firing)
    }

    private func autopilotTarget() -> Int16 {
        var bestX: Int16 = game.playerX
        var bestY: Int16 = -1
        for e in snapshot() {
            if e.y > bestY { bestY = e.y; bestX = e.x }
        }
        var t = Int(bestX) + 4
        if t < playerMin { t = playerMin }
        if t > playerMax { t = playerMax }
        return Int16(t)
    }

    private func snapshot() -> [MmEnemy] {
        var out: [MmEnemy] = []
        withUnsafeBytes(of: &game.enemies) { raw in
            let buf = raw.bindMemory(to: MmEnemy.self)
            for i in 0..<maxEnemies {
                let e = buf[i]
                if e.alive != 0 { out.append(e) }
            }
        }
        return out
    }

    private func fx(_ tx: CGFloat, _ ty: CGFloat) -> CGPoint {
        // (tx, ty) em unidades TIA (y para baixo, origem no topo-esquerda do campo)
        return CGPoint(x: tx * S, y: fieldTopY - ty * S)
    }

    private func render() {
        let alive = snapshot()
        let odd = (game.wave % 2) == 1
        let id = Int(game.attackWave)
        let wave = Int(game.wave)

        for i in 0..<maxEnemies {
            let n = enemyNodes[i]
            let nb = enemyNodesB[i]
            if i >= alive.count {
                n.alpha = 0
                nb.alpha = 0
                continue
            }
            let e = alive[i]
            let eid = Int(e.id)
            let eframes = max(1, Int(mm_sprite_frames(e.id)))
            let eframe = Int(game.animFrame) % eframes
            if odd && (wave % 2) == 1 {
                let chunks = oddChunks[eid]
                let chunk = chunks[min(2, Int(e.row))]
                if chunk < 0 { n.alpha = 0; continue }
                n.texture = SKTexture(imageNamed: "Chunk_\(eid)_\(eframe)_\(chunk)")
                n.size = CGSize(width: 8 * S, height: 4 * S)
            } else {
                let rows = Int(mm_sprite_rows(e.id, UInt8(eframe)))
                n.texture = SKTexture(imageNamed: "Sprite_\(eid)_\(eframe)")
                n.size = CGSize(width: 8 * S, height: CGFloat(rows) * S)
            }
            n.anchorPoint = CGPoint(x: 0, y: 1)
            n.position = fx(CGFloat(e.x), CGFloat(e.y))
            n.alpha = 1
            // wrap horizontal: se o sprite passa da borda direita, desenha a copia do outro lado
            if CGFloat(e.x) + 8.0 > 160.0 {
                nb.texture = n.texture
                nb.size = n.size
                nb.position = fx(CGFloat(e.x) - 160.0, CGFloat(e.y))
                nb.alpha = 1
            } else {
                nb.alpha = 0
            }
            let fl = enemyFlames[i]
            fl.position = fx(CGFloat(e.x) + 4.0, CGFloat(e.y) + CGFloat(e.h) + 0.6)
            fl.alpha = odd ? 0 : 0.95
        }
        for i in alive.count..<maxEnemies { enemyFlames[i].alpha = 0 }

        shipNode.position = fx(CGFloat(game.playerX) - 4, 140)
        shipNode.alpha = (game.state == stGameOver) ? 0.25 : 1
        let flameOn: CGFloat = (game.state == stGameOver || game.state == stIntro) ? 0 : 1
        flameA.position = fx(CGFloat(game.playerX) + 2.2, 158.6)
        flameB.position = fx(CGFloat(game.playerX) + 5.8, 158.6)
        flameA.alpha = flameOn
        flameB.alpha = flameOn

        if game.missileOn != 0 {
            missileNode.alpha = 1
            missileNode.position = fx(CGFloat(game.missileX) + 1, CGFloat(game.missileY) + 3)
        } else {
            missileNode.alpha = 0
        }
        let emOn = [game.emOn.0, game.emOn.1]
        let emX = [game.emX.0, game.emX.1]
        let emY = [game.emY.0, game.emY.1]
        for i in 0..<2 {
            let n = emNodes[i]
            if emOn[i] != 0 {
                n.alpha = 1
                n.position = fx(CGFloat(emX[i]) + 1, CGFloat(emY[i]) + 3)
            } else {
                n.alpha = 0
            }
        }

        scoreLabel.text = String(format: "%06d", Int(game.score))
        waveLabel.text = String(format: "WAVE %02d", wave + 1)
        waveNameLabel.text = names[max(0, min(7, id))]
        waveNameLabel.fontColor = colors[max(0, min(7, id))]

        let frac = CGFloat(min(Double(energyMax), max(0, Double(game.energy)))) / CGFloat(energyMax)
        let fillW = max(0, (barRect.width - 4) * frac)
        if fillW > 6 {
            barFill.path = CGPath(roundedRect: CGRect(x: barRect.minX + 2, y: barRect.minY + 2,
                                                      width: fillW, height: barRect.height - 4),
                                  cornerWidth: barRect.height / 2 - 2, cornerHeight: barRect.height / 2 - 2,
                                  transform: nil)
            barFill.alpha = 1
            barCap.alpha = 1
            barCap.position = CGPoint(x: barRect.minX + 2 + fillW - barRect.height * 0.9, y: barRect.minY + 2)
        } else {
            barFill.alpha = 0
            barCap.alpha = 0
        }

        for (i, n) in livesNodes.enumerated() {
            n.alpha = i < Int(game.lives) ? 1 : 0
        }

        let intro = game.state == stIntro
        introBig.alpha = intro ? 1 : 0
        introSub.alpha = intro ? 1 : 0
        if intro {
            introBig.text = String(format: "WAVE %02d", wave + 1)
            introSub.text = names[max(0, min(7, id))]
            introSub.fontColor = colors[max(0, min(7, id))]
        }
        let over = game.state == stGameOver
        overBig.alpha = over ? 1 : 0
        overSub.alpha = over ? 1 : 0

        if game.lastEvent & 1 != 0 {
            spark(at: fx(CGFloat(game.lastKillX), CGFloat(game.lastKillY)), id: Int(game.lastKillId))
            Sfx.shared.play("kill", volume: 0.85)
        }
        if game.lastEvent & 8 != 0 {
            Sfx.shared.play("fire", volume: 0.5)
        }
        if game.lastEvent & 4 != 0 {
            Sfx.shared.play("bonus", volume: 0.7)
        }
        if game.lastEvent & 2 != 0 {
            flashNode.removeAllActions()
            flashNode.alpha = 0.55
            flashNode.run(SKAction.fadeOut(withDuration: 0.35))
            Sfx.shared.play("death", volume: 0.9)
        }
        if game.lastEvent & 32 != 0 {
            Sfx.shared.play("wave_start", volume: 0.7)
        }
        if game.state == stIntro && lastState != stIntro && lastState != 255 {
            Sfx.shared.play("wave_start", volume: 0.6)
        }
        lastState = game.state
    }

    private func spark(at p: CGPoint, id: Int) {
        let col = colors[max(0, min(7, id))]
        let ring = SKShapeNode(circleOfRadius: 6)
        ring.strokeColor = col
        ring.fillColor = .clear
        ring.lineWidth = 2.5
        ring.position = p
        ring.glowWidth = 3
        world.addChild(ring)
        ring.run(SKAction.group([
            SKAction.scale(to: 4.2, duration: 0.32),
            SKAction.fadeOut(withDuration: 0.32)
        ]), completion: { ring.removeFromParent() })

        let core = SKShapeNode(circleOfRadius: 4.5)
        core.fillColor = UIColor(white: 1.0, alpha: 0.95)
        core.strokeColor = .clear
        core.glowWidth = 8
        core.position = p
        world.addChild(core)
        core.run(SKAction.sequence([SKAction.scale(to: 2.4, duration: 0.10), SKAction.fadeOut(withDuration: 0.12),
                                    SKAction.removeFromParent()]))
        for k in 0..<7 {
            let a = CGFloat(k) * (2 * CGFloat.pi / 7) + CGFloat.random(in: 0...0.6)
            let shard = SKShapeNode(rectOf: CGSize(width: 4.0 * S, height: 2.4 * S), cornerRadius: 1)
            shard.fillColor = k % 2 == 0 ? col : UIColor(white: 0.92, alpha: 1)
            shard.strokeColor = .clear
            shard.glowWidth = 1.5
            shard.position = p
            shard.zRotation = a
            world.addChild(shard)
            shard.run(SKAction.sequence([
                SKAction.group([
                    SKAction.move(by: CGVector(dx: cos(a) * CGFloat.random(in: 30...60) * S,
                                               dy: sin(a) * CGFloat.random(in: 30...60) * S), duration: 0.42),
                    SKAction.rotate(byAngle: CGFloat.random(in: -6...6), duration: 0.42),
                    SKAction.fadeOut(withDuration: 0.42)
                ]),
                SKAction.removeFromParent()
            ]))
        }
        for k in 0..<6 {
            let a = CGFloat(k) * (2 * CGFloat.pi / 6) + CGFloat.random(in: 0...0.5)
            let dot = SKShapeNode(circleOfRadius: 2.2)
            dot.fillColor = col
            dot.strokeColor = .clear
            dot.glowWidth = 2
            dot.position = p
            world.addChild(dot)
            dot.run(SKAction.sequence([
                SKAction.group([
                    SKAction.move(by: CGVector(dx: cos(a) * 34 * S, dy: sin(a) * 34 * S), duration: 0.34),
                    SKAction.fadeOut(withDuration: 0.34)
                ]),
                SKAction.removeFromParent()
            ]))
        }
    }

    // MARK: - input

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        handle(touches)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        handle(touches)
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        touching = false
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        touching = false
    }

    private func handle(_ touches: Set<UITouch>) {
        guard let t = touches.first else { return }
        let p = t.location(in: self)
        if resetRect.contains(p) {
            mm_init(&game)
            attract = true
            touching = false
            lastState = 255
            Sfx.shared.play("wave_start", volume: 0.6)
            return
        }
        if game.state == stGameOver {
            mm_init(&game)
            attract = true
            touching = false
            return
        }
        touching = true
        attract = false
        touchIdle = 0
        touchX = min(size.width, max(0, p.x)) / S
    }
}
