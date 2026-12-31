import SwiftUI
import WidgetKit

private extension WidgetContent {
  /// The sign of what goes on, as in the app.
  var symbol: String {
    switch self {
    case .rest: "map"
    case .recording(let isRide): isRide ? "bicycle" : "figure.walk"
    case .route(let route): route.isPaused ? "pause.fill" : "flag.fill"
    }
  }
}

/// The app's dark look (libs/wearable/look.cpp), as the tile of Wear OS.
private enum Shade {
  static let good = Color(red: 0x30 / 255, green: 0xD1 / 255, blue: 0x58 / 255)
  static let goodSurface = Color(red: 0x24 / 255, green: 0x8A / 255, blue: 0x3D / 255)
  static let panel = Color(red: 0x1C / 255, green: 0x1C / 255, blue: 0x1E / 255)
  static let button = Color(red: 0x48 / 255, green: 0x48 / 255, blue: 0x4A / 255)
}

struct CardView: View {
  let content: WidgetContent

  var body: some View {
    Group {
      switch content {
      case .rest: StartButtons()
      case .recording:
        row(title: "", text: Text("watch_workout").font(Self.wordFont), told: Text("watch_workout")) {
          RoundSign(symbol: content.symbol, color: Shade.goodSurface)
        }
      case .route(let route):
        row(title: route.name, text: route.isPaused ? Text("watch_paused").font(Self.wordFont)
          : Text(verbatim: route.words.long).font(.system(.title2, design: .rounded).weight(.semibold)),
          told: route.told) {
            DoneRing(done: route.done, symbol: content.symbol)
          }
      }
    }
    .widgetURL(WidgetLink.map.url)
    .containerBackground(Shade.panel, for: .widget)
  }

  private static let wordFont = Font.headline

  private func row(title: String, text: Text, told: Text, @ViewBuilder sign: () -> some View) -> some View {
    HStack(spacing: 8) {
      sign()
        .aspectRatio(1, contentMode: .fit)
        .frame(width: 40)
        .accessibilityHidden(true)
      VStack(alignment: .leading, spacing: 0) {
        if !title.isEmpty {
          Text(verbatim: title)
            .font(.subheadline)
            .foregroundStyle(.secondary)
            .minimumScaleFactor(0.8)
            .privacySensitive()
        }
        text
          .minimumScaleFactor(0.6)
          .accessibilityLabel(told)
      }
      .lineLimit(1)
      Spacer(minLength: 0)
    }
  }
}

private extension WidgetContent.Route {
  var told: Text {
    isPaused ? Text("watch_paused") : Text("watch_arrival") + Text(verbatim: ": " + words.long)
  }
}

private struct StartButtons: View {
  var body: some View {
    if #available(watchOS 11.0, *) {
      AccessoryWidgetGroup("watch_menu_start") {
        ForEach(StartButton.all) { button in
          Link(destination: button.link.url) { button }
        }
      }
      .accessoryWidgetGroupStyle(.circular)
    } else {
      // One tap for all of it: it opens the map.
      VStack(alignment: .leading, spacing: 2) {
        Text("watch_menu_start")
          .font(.headline)
        HStack {
          ForEach(StartButton.all) { $0.clipShape(Circle()) }
        }
      }
    }
  }
}

private struct StartButton: View, Identifiable {
  static let all = [
    StartButton(link: .walk, symbol: "figure.walk", name: "watch_workout_walk", color: Shade.goodSurface),
    StartButton(link: .ride, symbol: "bicycle", name: "routing_options_cycling", color: Shade.goodSurface),
    StartButton(link: .map, symbol: "map", name: "map", color: Shade.button),
  ]

  let link: WidgetLink
  let symbol: String
  let name: LocalizedStringKey
  let color: Color

  var id: WidgetLink { link }

  var body: some View {
    RoundSign(symbol: symbol, color: color)
      .accessibilityLabel(name)
  }
}

/// White on its color; where the face gives the colors, the system's plate.
private struct RoundSign: View {
  let symbol: String
  let color: Color
  @Environment(\.widgetRenderingMode) private var mode
  /// Clear of the rim, the wide bicycle too.
  private static let signShare = 0.52

  var body: some View {
    ZStack {
      if mode == .fullColor {
        Circle().fill(color)
      } else {
        AccessoryWidgetBackground()
          .clipShape(Circle())
      }
      GeometryReader { circle in
        Image(systemName: symbol)
          .resizable()
          .scaledToFit()
          .fontWeight(.medium)
          .frame(width: circle.size.width * Self.signShare, height: circle.size.height * Self.signShare)
          .position(x: circle.size.width / 2, y: circle.size.height / 2)
      }
      .foregroundStyle(.white)
      .widgetAccentable()
    }
  }
}

/// The way done around the sign.
private struct DoneRing: View {
  let done: Double
  let symbol: String

  var body: some View {
    Gauge(value: min(max(done, 0), 1)) {
      EmptyView()
    } currentValueLabel: {
      Image(systemName: symbol)
    }
    .gaugeStyle(.accessoryCircularCapacity)
    .tint(Shade.good)
    .widgetAccentable()
  }
}

struct MapView: View {
  let content: WidgetContent
  @Environment(\.widgetFamily) private var family
  @Environment(\.redactionReasons) private var redaction

  var body: some View {
    Group {
      switch family {
      case .accessoryInline: inline
      case .accessoryCorner: corner
      default: circle
      }
    }
    .widgetURL(WidgetLink.map.url)
    .containerBackground(.clear, for: .widget)
  }

  @ViewBuilder private var circle: some View {
    if case .route(let route) = content {
      // The words lie over the ring: a label of the gauge's own gets half of the room inside.
      Gauge(value: min(max(route.done, 0), 1)) {
        EmptyView()
      }
      .gaugeStyle(.accessoryCircularCapacity)
      .tint(Shade.good)
      .overlay {
        VStack(spacing: 1) {
          Image(systemName: content.symbol)
            .font(.system(size: route.isPaused ? 16 : 9, weight: .semibold))
          if !route.isPaused {
            Text(verbatim: route.words.short)
              .font(.system(size: 11, weight: .semibold, design: .rounded))
              .lineLimit(1)
              .minimumScaleFactor(0.6)
          }
        }
        .padding(.horizontal, 8)
      }
      .widgetAccentable()
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(route.told)
    } else {
      SignCircle(symbol: content.symbol, name: name)
    }
  }

  @ViewBuilder private var corner: some View {
    if case .route(let route) = content {
      // The arrival is at the line's end: as a curved text in the corner itself its top is cut off.
      Image(systemName: content.symbol)
        .font(.system(size: 16, weight: .semibold))
        .widgetAccentable()
        .widgetLabel {
          Gauge(value: min(max(route.done, 0), 1)) {
            EmptyView()
          } currentValueLabel: {
            EmptyView()
          } minimumValueLabel: {
            Text(verbatim: "")
          } maximumValueLabel: {
            Text(verbatim: route.isPaused ? "" : route.words.short)
          }
          .tint(Shade.good)
        }
        .accessibilityLabel(route.told)
    } else {
      SignCircle(symbol: content.symbol, name: name)
    }
  }

  private var inline: some View {
    Label {
      if case .route(let route) = content {
        let isNameShown = !route.name.isEmpty && !redaction.contains(.privacy)
        let text = route.isPaused ? Text("watch_paused") : Text(verbatim: route.words.short)
        isNameShown ? text + Text(verbatim: " • \(route.name)") : text
      } else {
        name
      }
    } icon: {
      Image(systemName: content.symbol)
    }
  }

  private var name: Text {
    content == .rest ? Text("map") : Text("watch_workout")
  }
}

struct RecordView: View {
  var body: some View {
    SignCircle(symbol: "record.circle", name: Text("start_track_recording"))
      .widgetURL(WidgetLink.record.url)
      .containerBackground(.clear, for: .widget)
  }
}

/// In a circle and in a corner alike.
private struct SignCircle: View {
  let symbol: String
  let name: Text

  var body: some View {
    ZStack {
      AccessoryWidgetBackground()
      Image(systemName: symbol)
        .font(.title2)
        .widgetAccentable()
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(name)
  }
}
