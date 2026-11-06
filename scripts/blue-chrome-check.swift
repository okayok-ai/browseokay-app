// Blue-chrome pixel check for Browseokay UI acceptance.
//
// Samples the top chrome band of an agent-controlled screenshot and decides
// whether it is visibly blue (ego reference: full blue gradient + white dots).
// Optionally compares the same band against an ego reference screenshot;
// passing either the absolute "bluish" test or the reference-delta test is OK.
//
// Usage:
//   swift blue-chrome-check.swift --shot FILE [--ref FILE] [--json]
//        [--min-blue-frac 0.45] [--min-blue-bias 12] [--max-ref-delta 45]
//        [--band 0.015,0.10,0.06,0.94]
//
// Exit code: 0 = PASS, 1 = FAIL, 2 = usage/load error.

import CoreGraphics
import Foundation
import ImageIO

struct Options {
  var shot = ""
  var ref = ""
  var json = false
  var minBlueFrac = 0.45
  var minBlueBias = 12.0
  var maxRefDelta = 45.0
  var y0 = 0.015
  var y1 = 0.10
  var x0 = 0.06
  var x1 = 0.94
}

func die(_ message: String) -> Never {
  FileHandle.standardError.write((message + "\n").data(using: .utf8)!)
  exit(2)
}

func parseOptions() -> Options {
  var o = Options()
  var args = Array(CommandLine.arguments.dropFirst())
  var i = 0
  func value(_ name: String) -> String {
    guard i + 1 < args.count else { die("missing value for \(name)") }
    i += 1
    return args[i]
  }
  while i < args.count {
    switch args[i] {
    case "--shot": o.shot = value("--shot")
    case "--ref": o.ref = value("--ref")
    case "--json": o.json = true
    case "--min-blue-frac": o.minBlueFrac = Double(value("--min-blue-frac")) ?? o.minBlueFrac
    case "--min-blue-bias": o.minBlueBias = Double(value("--min-blue-bias")) ?? o.minBlueBias
    case "--max-ref-delta": o.maxRefDelta = Double(value("--max-ref-delta")) ?? o.maxRefDelta
    case "--band":
      let raw = value("--band").split(separator: ",").map { Double($0) ?? 0 }
      if raw.count == 4 {
        o.y0 = raw[0]; o.y1 = raw[1]; o.x0 = raw[2]; o.x1 = raw[3]
      }
    case "-h", "--help":
      print("usage: blue-chrome-check.swift --shot FILE [--ref FILE] [--json] [--band y0,y1,x0,x1]")
      exit(0)
    default:
      die("unknown argument: \(args[i])")
    }
    i += 1
  }
  if o.shot.isEmpty { die("--shot is required") }
  return o
}

struct Pixels {
  let width: Int
  let height: Int
  let data: [UInt8]  // RGBA8, row 0 = top of image
}

func loadImage(_ path: String) -> Pixels {
  guard let source = CGImageSourceCreateWithURL(URL(fileURLWithPath: path) as CFURL, nil),
        let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else {
    die("cannot decode image: \(path)")
  }
  let width = image.width
  let height = image.height
  let colorSpace = CGColorSpaceCreateDeviceRGB()
  let bytesPerRow = width * 4
  var buffer = [UInt8](repeating: 0, count: width * height * 4)
  let bitmapInfo = CGImageAlphaInfo.premultipliedLast.rawValue
  guard let ctx = CGContext(
    data: &buffer, width: width, height: height, bitsPerComponent: 8,
    bytesPerRow: bytesPerRow, space: colorSpace, bitmapInfo: bitmapInfo) else {
    die("cannot create bitmap context for: \(path)")
  }
  // Flip vertically so buffer row 0 is the top row of the image.
  ctx.translateBy(x: 0, y: CGFloat(height))
  ctx.scaleBy(x: 1, y: -1)
  ctx.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
  return Pixels(width: width, height: height, data: buffer)
}

struct BandStats {
  let pixels: Int
  let meanR: Double
  let meanG: Double
  let meanB: Double
  let blueFrac: Double   // B > R+10 && B > G+6
  let strongBlueFrac: Double  // B > R+30 && B > G+15
}

func sampleBand(_ pixels: Pixels, y0: Double, y1: Double, x0: Double, x1: Double) -> BandStats {
  let top = max(0, Int(Double(pixels.height) * y0))
  let bottom = min(pixels.height, max(top + 1, Int(Double(pixels.height) * y1)))
  let left = max(0, Int(Double(pixels.width) * x0))
  let right = min(pixels.width, max(left + 1, Int(Double(pixels.width) * x1)))
  var count = 0
  var sumR = 0.0, sumG = 0.0, sumB = 0.0
  var blue = 0, strongBlue = 0
  for y in top..<bottom {
    for x in left..<right {
      let offset = (y * pixels.width + x) * 4
      let r = Double(pixels.data[offset])
      let g = Double(pixels.data[offset + 1])
      let b = Double(pixels.data[offset + 2])
      sumR += r; sumG += g; sumB += b
      if b > r + 10 && b > g + 6 { blue += 1 }
      if b > r + 30 && b > g + 15 { strongBlue += 1 }
      count += 1
    }
  }
  if count == 0 { return BandStats(pixels: 0, meanR: 0, meanG: 0, meanB: 0, blueFrac: 0, strongBlueFrac: 0) }
  return BandStats(
    pixels: count,
    meanR: sumR / Double(count),
    meanG: sumG / Double(count),
    meanB: sumB / Double(count),
    blueFrac: Double(blue) / Double(count),
    strongBlueFrac: Double(strongBlue) / Double(count))
}

func fmt(_ value: Double) -> String { return String(format: "%.1f", value) }

let options = parseOptions()
let shot = loadImage(options.shot)
let shotStats = sampleBand(shot, y0: options.y0, y1: options.y1, x0: options.x0, x1: options.x1)

var refStats: BandStats? = nil
var refDelta = -1.0
if !options.ref.isEmpty {
  let ref = loadImage(options.ref)
  refStats = sampleBand(ref, y0: options.y0, y1: options.y1, x0: options.x0, x1: options.x1)
  if let r = refStats {
    refDelta = max(abs(shotStats.meanR - r.meanR), max(abs(shotStats.meanG - r.meanG), abs(shotStats.meanB - r.meanB)))
  }
}

let blueBiasR = shotStats.meanB - shotStats.meanR
let blueBiasG = shotStats.meanB - shotStats.meanG
let localPass = shotStats.blueFrac >= options.minBlueFrac
  && blueBiasR >= options.minBlueBias
  && blueBiasG >= max(4.0, options.minBlueBias / 2.0)
let refPass = refStats != nil && refDelta >= 0 && refDelta <= options.maxRefDelta
let pass = localPass || refPass
let verdict = pass ? "PASS" : "FAIL"

var payload: [String: Any] = [
  "shot": options.shot,
  "ref": options.ref,
  "verdict": verdict,
  "size": "\(shot.width)x\(shot.height)",
  "band": ["y0": options.y0, "y1": options.y1, "x0": options.x0, "x1": options.x1],
  "mean": ["r": shotStats.meanR, "g": shotStats.meanG, "b": shotStats.meanB],
  "blue_frac": shotStats.blueFrac,
  "strong_blue_frac": shotStats.strongBlueFrac,
  "blue_bias_r": blueBiasR,
  "blue_bias_g": blueBiasG,
  "local_pass": localPass,
  "ref_pass": refPass,
  "ref_delta": refDelta,
  "thresholds": [
    "min_blue_frac": options.minBlueFrac,
    "min_blue_bias": options.minBlueBias,
    "max_ref_delta": options.maxRefDelta,
  ],
]

if options.json {
  let data = try! JSONSerialization.data(withJSONObject: payload, options: [.sortedKeys, .prettyPrinted])
  print(String(data: data, encoding: .utf8)!)
} else {
  print("blue-chrome-check: \(verdict)")
  print("  shot:        \(options.shot) (\(shot.width)x\(shot.height))")
  if let r = refStats {
    print("  ref:         \(options.ref) (mean rgb \(fmt(r.meanR)),\(fmt(r.meanG)),\(fmt(r.meanB)))")
  }
  print("  band:        y \(options.y0)-\(options.y1), x \(options.x0)-\(options.x1) (\(shotStats.pixels) px)")
  print("  mean rgb:    \(fmt(shotStats.meanR)),\(fmt(shotStats.meanG)),\(fmt(shotStats.meanB))")
  print("  blue bias:   B-R \(fmt(blueBiasR)), B-G \(fmt(blueBiasG))")
  print("  blue frac:   \(fmt(shotStats.blueFrac * 100))% (strong \(fmt(shotStats.strongBlueFrac * 100))%)")
  if refDelta >= 0 {
    print("  ref delta:   \(fmt(refDelta)) (threshold <= \(fmt(options.maxRefDelta)))")
  }
  print("  local pass:  \(localPass), ref pass: \(refPass)")
}
exit(pass ? 0 : 1)
