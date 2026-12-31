import SwiftUI
import WidgetKit

@main
struct OutingWidgets: WidgetBundle {
  var body: some Widget {
    CardWidget()
  }
}

struct OutingEntry: TimelineEntry {
  var date: Date
  var content: WidgetContent
  /// For the Smart Stack.
  var relevance: TimelineEntryRelevance? {
    TimelineEntryRelevance(score: content == .rest ? 0 : 1)
  }
}

struct OutingProvider: TimelineProvider {
  /// What the lists of the widgets show.
  var sample = WidgetContent.rest

  func placeholder(in _: Context) -> OutingEntry {
    OutingEntry(date: .now, content: sample)
  }

  func getSnapshot(in context: Context, completion: @escaping (OutingEntry) -> Void) {
    completion(context.isPreview ? placeholder(in: context) : entries()[0])
  }

  func getTimeline(in _: Context, completion: @escaping (Timeline<OutingEntry>) -> Void) {
    // The app tells when there is a newer one.
    completion(Timeline(entries: entries(), policy: .never))
  }

  /// The hour the outing is told for: its card comes up in the Smart Stack by itself.
  @available(watchOS 11.0, *)
  func relevance() async -> WidgetRelevance<Void> {
    let state = WidgetState.load()
    guard state.content != .rest else { return WidgetRelevance([]) }
    let hour = DateInterval(start: state.writtenAt, duration: WidgetState.validSeconds)
    return WidgetRelevance([WidgetRelevanceAttribute(context: .date(from: hour.start, to: hour.end))])
  }

  private func entries() -> [OutingEntry] {
    WidgetState.load().timeline(from: .now).map { OutingEntry(date: $0.date, content: $0.content) }
  }
}

/// The outing, or the ways to begin one: for the Smart Stack and a wide place of a watch face.
struct CardWidget: Widget {
  var body: some WidgetConfiguration {
    StaticConfiguration(kind: WidgetKind.card, provider: OutingProvider()) { entry in
      CardView(content: entry.content)
    }
    .configurationDisplayName("watch_menu_start")
    .description(Text(verbatim: "Organic Maps"))
    .supportedFamilies([.accessoryRectangular])
  }
}
