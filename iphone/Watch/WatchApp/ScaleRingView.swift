import SwiftUI

/// The ring of scale (wearable::ScaleRing, as on Wear OS): around the followed position, or around the middle of the
/// seen map, for a while after each zoom by hand. Observed apart from the map's layer: it fades without redrawing it.
@MainActor
final class ScaleRing: ObservableObject {
  struct Drawing: Equatable {
    /// In points of the screen.
    let line: Path
    let text: String
    let textCenter: CGPoint
  }

  static let font = UIFont.systemFont(ofSize: 13, weight: .semibold)
  private static let step: TimeInterval = 1.0 / 60

  @Published private(set) var drawing: Drawing?
  @Published private(set) var opacity = 0.0

  /// A place's card lies over the map: no ring under it.
  var isCovered = false {
    didSet {
      if isCovered {
        hide()
      }
    }
  }

  /// The view waits for a frame zoomed out to and shows the last one: the ring's time begins with that frame.
  var isWaiting = false
  /// It is drawn with each move of the camera meanwhile.
  var isShown: Bool { !fader.isSettled }

  private let fader = WatchScaleRingFader()
  /// Of the ring shown, 0 for none.
  private var meters = 0.0
  private var text = ""
  private var textSize = CGSize.zero
  private var fading: Task<Void, Never>?

  /// The user zooms, now.
  func aim() {
    guard !isCovered else { return }
    fader.aim()
    opacity = fader.opacity
    guard fading == nil else { return }
    fading = Task { @MainActor [weak self] in
      var last = ProcessInfo.processInfo.systemUptime
      while !Task.isCancelled {
        try? await Task.sleep(for: .seconds(Self.step))
        guard let self, !Task.isCancelled else { return }
        let now = ProcessInfo.processInfo.systemUptime
        if !isWaiting {
          fader.step(seconds: now - last)
        }
        last = now
        // Set only when it changes: each set draws the ring anew.
        if opacity != fader.opacity {
          opacity = fader.opacity
        }
        if fader.isSettled {
          hide()
          return
        }
      }
    }
  }

  /// At once: the screen dimmed, the map hidden or covered.
  func hide() {
    guard fading != nil else { return }
    fading?.cancel()
    fading = nil
    fader.step(seconds: .infinity)
    opacity = 0
    drawing = nil
    meters = 0
  }

  /// The ring for the camera; `sidePx` is its room (WatchScaleRingRoom), `controls` lie over the map.
  func update(around center: CLLocationCoordinate2D, map: MWMWatchMap, camera: MapCamera, sizePx: CGSize,
              sidePx: CGFloat, controls: [NSNumber], scale: CGFloat) {
    let ring = WatchScaleRing(metersPerPx: map.metersPerPx(latitude: center.latitude, zoom: camera.zoom),
                              smallerSidePx: sidePx, shownMeters: meters)
    meters = ring.meters
    if ring.text != text {
      text = ring.text
      textSize = NSAttributedString(string: text, attributes: [.font: Self.font]).size()
    }
    let shape = map.scaleRing(meters: meters, around: center,
                              textSizePx: CGSize(width: textSize.width * scale, height: textSize.height * scale),
                              controls: controls, pxPerPoint: scale, center: camera.center, zoom: camera.zoom,
                              heading: camera.heading, centerOffsetPx: camera.centerOffsetPx, tilt: camera.tilt,
                              sizePx: sizePx)
    let toPoints = CGAffineTransform(scaleX: 1 / scale, y: 1 / scale)
    let next = Drawing(line: Path(shape.line).applying(toPoints), text: text,
                       textCenter: shape.textCenter.applying(toPoints))
    if next != drawing {
      drawing = next
    }
  }
}

/// The ring over the map and its labels, thin: the route is seen under it.
struct ScaleRingView: View {
  @Environment(\.palette) private var palette
  @ObservedObject var ring: ScaleRing

  var body: some View {
    ZStack {
      if let drawing = ring.drawing {
        drawing.line.stroke(palette.panel.opacity(0.6), lineWidth: 3)
        drawing.line.stroke(palette.primaryText, lineWidth: 1.5)
        HaloText(text: drawing.text, font: ScaleRing.font)
          .position(drawing.textCenter)
      }
    }
    .opacity(ring.opacity)
    .allowsHitTesting(false)
    .accessibilityHidden(true)
  }
}

/// With a halo as the map's labels have, 24 % of the font's size around the glyphs' outline.
struct HaloText: View {
  @Environment(\.palette) private var palette
  let text: String
  let font: UIFont

  var body: some View {
    let text = Text(text).font(Font(font as CTFont))
    let reach = font.pointSize * 0.12
    text
      .foregroundStyle(palette.primaryText)
      .background {
        ForEach(0 ..< 8) { index in
          let angle = Double(index) * .pi / 4
          text
            .foregroundStyle(palette.panel)
            .offset(x: reach * cos(angle), y: reach * sin(angle))
        }
      }
      .fixedSize()
  }
}
