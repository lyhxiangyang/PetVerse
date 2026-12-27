import AppKit
import Metal
import QuartzCore
import SpriteKit

private struct Clip: Decodable { let key: String; let frames: [Int]; let fps: Int }
private struct Manifest: Decodable {
    let points, pixels, columns: Int
    let atlas, sha256, interaction: String
    let actions: [Clip]
    func resolve(_ key: String) -> Clip {
        actions.first { $0.key == key } ?? actions.first { $0.key == "idle" }!
    }
}
private struct Options: Decodable {
    let scene: String
    let check, record: Bool
    let pack: Manifest
}
private func json(_ item: Any) -> String {
    String(decoding: try! JSONSerialization.data(withJSONObject: item), as: UTF8.self)
}
private func timestamp() -> Int64 { Int64(Date().timeIntervalSince1970 * 1000) }

// SKRenderer is driven by changed tiles only. No display link runs between updates.
private final class PetRenderer {
    let layer = CAMetalLayer()
    let manifest: Manifest
    private let sprite: SKSpriteNode
    private let renderer: SKRenderer
    private let queue: MTLCommandQueue
    private let frames: [SKTexture]
    private var captured: Set<Int> = []
    private let check: Bool

    init(manifest: Manifest, atlas: CGImage, check: Bool) {
        self.manifest = manifest
        self.check = check
        let device = MTLCreateSystemDefaultDevice()!
        queue = device.makeCommandQueue()!
        renderer = SKRenderer(device: device)
        let edge = CGFloat(manifest.points)
        let size = CGSize(width: edge, height: edge)
        layer.device = device
        layer.pixelFormat = .bgra8Unorm
        layer.framebufferOnly = !check
        layer.isOpaque = false
        layer.frame = CGRect(origin: .zero, size: size)
        layer.contentsScale = CGFloat(manifest.pixels) / edge
        layer.drawableSize = CGSize(width: manifest.pixels, height: manifest.pixels)
        layer.backgroundColor = NSColor.clear.cgColor
        layer.colorspace = CGColorSpace(name: CGColorSpace.sRGB)
        let sheet = SKTexture(cgImage: atlas)
        sheet.filteringMode = .nearest
        let n = manifest.columns
        let step = 1 / CGFloat(n)
        frames = (0..<(n * n)).map { i in
            // SpriteKit's texture coordinates have their origin at the lower left.
            let box = CGRect(x: CGFloat(i % n) * step, y: CGFloat(n - 1 - i / n) * step,
                             width: step, height: step)
            let frame = SKTexture(rect: box, in: sheet)
            frame.filteringMode = .nearest
            return frame
        }
        let scene = SKScene(size: size)
        scene.backgroundColor = .clear
        scene.scaleMode = .aspectFit
        sprite = SKSpriteNode(texture: frames[0], size: size)
        sprite.position = CGPoint(x: edge / 2, y: edge / 2)
        scene.addChild(sprite)
        renderer.scene = scene
    }

    func draw(_ tile: Int) -> Bool {
        guard let drawable = layer.nextDrawable(), let command = queue.makeCommandBuffer() else { return false }
        let texture = drawable.texture
        sprite.texture = frames[tile]
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0)
        renderer.update(atTime: CACurrentMediaTime())
        let viewport = CGRect(x: 0, y: 0, width: texture.width, height: texture.height)
        renderer.render(withViewport: viewport, commandBuffer: command, renderPassDescriptor: pass)

        // A blit from the actual drawable is enabled only in the verification run.
        var pixels: MTLBuffer?
        let stride = texture.width * 4
        if check && [0, 11, 16, 36, 46].contains(tile) && captured.insert(tile).inserted {
            let buffer = texture.device.makeBuffer(length: stride * texture.height, options: .storageModeShared)!
            let copy = command.makeBlitCommandEncoder()!
            copy.copy(from: texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                      sourceSize: MTLSize(width: texture.width, height: texture.height, depth: 1),
                      to: buffer, destinationOffset: 0, destinationBytesPerRow: stride,
                      destinationBytesPerImage: stride * texture.height)
            copy.endEncoding()
            pixels = buffer
        }
        command.present(drawable)
        command.commit()
        if let buffer = pixels {
            command.waitUntilCompleted()
            let info = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue
            let bitmap = CGContext(data: buffer.contents(), width: texture.width, height: texture.height,
                                   bitsPerComponent: 8, bytesPerRow: stride,
                                   space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: info)!
            let image = NSBitmapImageRep(cgImage: bitmap.makeImage()!)
            PetProof(Int32(tile), image.representation(using: .png, properties: [:])!.base64EncodedString())
        }
        return true
    }
}

private final class PetApp: NSObject, NSApplicationDelegate {
    var panel: NSPanel!
    private var renderer: PetRenderer!
    private var options: Options!
    private var current: Clip!
    private var base = "idle"
    private var timer: DispatchSourceTimer?
    private var began: Double = 0
    private var oneShot = false
    private var lastStep = -1
    private var events: [[Int64]] = []
    private var modes: [[Any]] = []
    private var failedFrames = 0

    func applicationDidFinishLaunching(_ note: Notification) {
        do {
            let assets = Bundle.main.resourceURL!.appendingPathComponent("frames")
            panel = NSPanel(contentRect: .zero,
                            styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
            panel.title = "星月龙猫 · SpriteKit"
            panel.isFloatingPanel = true
            panel.isReleasedWhenClosed = false
            let view = NSView(frame: .zero)
            panel.contentView = view
            let ok = PetInstall(Unmanaged.passUnretained(panel).toOpaque()) { code in
                (NSApplication.shared.delegate as? PetApp)?.handle(Int(code))
            }
            guard ok != 0 else { return }
            options = try JSONDecoder().decode(Options.self, from: Data(String(cString: PetOptions()).utf8))
            let manifest = options.pack
            let url = assets.appendingPathComponent(manifest.atlas)
            guard let source = CGImageSourceCreateWithURL(url as CFURL, nil),
                  let atlas = CGImageSourceCreateImageAtIndex(source, 0, nil),
                  atlas.width == manifest.pixels * manifest.columns, atlas.height == atlas.width
            else { PetError("Invalid texture atlas"); return }
            renderer = PetRenderer(manifest: manifest, atlas: atlas, check: options.check)
            view.layer = renderer.layer
            view.wantsLayer = true
            base = options.scene
            start(base)
            let sizePx = renderer.layer.drawableSize
            PetReady(json(["engine": "SpriteKit / SKRenderer / Metal",
                           "sha256": manifest.sha256, "pixels": [Int(sizePx.width), Int(sizePx.height)]]))
        } catch { PetError(String(describing: error)) }
    }

    func handle(_ code: Int) {
        switch code {
        case -1: start(options.pack.interaction, once: true)
        case -2: NSApp.terminate(nil)
        case -3:
            timer?.cancel()
            PetFinish(json(["frames": events, "modes": modes, "failed": failedFrames]))
        default:
            base = options.pack.actions.indices.contains(code) ? options.pack.actions[code].key : "idle"
            start(base)
        }
    }
    private func start(_ mode: String, once: Bool = false) {
        timer?.cancel()
        current = options.pack.resolve(mode)
        oneShot = once && current.fps > 0
        if options.record { modes.append([timestamp(), current.key]) }
        lastStep = -1
        let source = DispatchSource.makeTimerSource(queue: .main)
        source.setEventHandler { [weak self] in self?.tick() }
        source.resume()
        timer = source
        began = CACurrentMediaTime()
        tick()
    }
    private func tick() {
        let clip = current!
        let fps = Double(clip.fps)
        let step = Int((CACurrentMediaTime() - began) * fps)
        if oneShot && step >= clip.frames.count { start(base); return }
        if step != lastStep {
            let tile = clip.frames[step % clip.frames.count]
            if renderer.draw(tile) {
                lastStep = step
                if options.record { events.append([timestamp(), Int64(tile)]) }
            } else {
                failedFrames += 1
                timer?.schedule(deadline: .now() + .milliseconds(16))
                return
            }
        }
        if fps == 0 { timer?.cancel(); timer = nil; return }
        let delay = began + Double(step + 1) / fps - CACurrentMediaTime()
        timer?.schedule(deadline: .now() + max(delay, 0.0005), leeway: .milliseconds(1))
    }
}

let application = NSApplication.shared
private let delegate = PetApp()
application.setActivationPolicy(.accessory)
application.delegate = delegate
application.run()
