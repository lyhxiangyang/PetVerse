// Build-time only. Compose the bundled portrait at each Mac icon density.
import AppKit

let portraitURL = URL(fileURLWithPath: CommandLine.arguments[1])
let destination = URL(fileURLWithPath: CommandLine.arguments[2])
guard let portrait = NSImage(contentsOf: portraitURL) else { exit(1) }
try FileManager.default.createDirectory(at: destination, withIntermediateDirectories: true)

for size in [16, 32, 128, 256, 512] {
    for scale in 1...2 {
        let pixels = size * scale
        let filename = "icon_\(size)x\(size)" + (scale == 1 ? "" : "@2x") + ".png"
        guard let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: pixels, pixelsHigh: pixels,
                                           bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                           colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
              let graphics = NSGraphicsContext(bitmapImageRep: bitmap) else { exit(1) }
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = graphics
        let cg = graphics.cgContext
        let factor = CGFloat(pixels) / 1024
        cg.scaleBy(x: factor, y: factor)
        let icon = NSBezierPath(roundedRect: CGRect(x: 100, y: 100, width: 824, height: 824),
                                xRadius: 186, yRadius: 186)
        cg.saveGState()
        cg.setShadow(offset: CGSize(width: 0, height: -18), blur: 30,
                     color: NSColor.black.withAlphaComponent(0.28).cgColor)
        NSColor.white.setFill()
        icon.fill()
        cg.restoreGState()
        icon.addClip()
        let cream = NSColor(srgbRed: 1, green: 0.96, blue: 0.84, alpha: 1)
        let lilac = NSColor(srgbRed: 0.66, green: 0.54, blue: 0.93, alpha: 1)
        NSGradient(starting: lilac, ending: cream)?.draw(in: icon, angle: 85)
        let side: CGFloat = size <= 32 ? 1190 : 1050
        portrait.draw(in: CGRect(x: 512 - side * 0.52, y: 884 - side, width: side, height: side),
                      from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: false,
                      hints: [.interpolation: NSImageInterpolation.high.rawValue])
        NSColor.white.withAlphaComponent(0.55).setStroke()
        icon.lineWidth = 12
        icon.stroke()
        NSGraphicsContext.restoreGraphicsState()
        guard let png = bitmap.representation(using: .png, properties: [:]) else { exit(1) }
        try png.write(to: destination.appendingPathComponent(filename))
    }
}
