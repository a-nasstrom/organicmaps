import CoreLocation
import SwiftUI

/// A place selected on the map, as the phone's place page without editing. At once: its name, kind,
/// distance, height and whether it is open now, and the phone's buttons "Route from", "Save" (or "Add
/// stop" while there is a route) and "Route to". "Details" shows the rest: the week, its phone and other
/// details, its descriptions, its coordinates and sharing it.
struct PlaceScreen: View {
  @Environment(\.palette) private var palette
  @Environment(\.defaultMinListRowHeight) private var rowHeight
  let place: SelectedPlace
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var library: WatchLibrary
  /// Nil while loading, and for a point without an object of the map.
  @State private var info: WatchPlaceInfo?
  @State private var coordinateFormat = 0
  @State private var showsDetails = false

  private var title: String {
    if let info, !info.title.isEmpty {
      return info.title
    }
    return place.name ?? String(format: "%.5f, %.5f", place.coordinate.latitude, place.coordinate.longitude)
  }

  var body: some View {
    List {
      Section {
        header
      }
      Section {
        actions
          .buttonsRow()
      }
      Section {
        Button {
          withAnimation { showsDetails.toggle() }
        } label: {
          HStack {
            MarqueeText(text: L("details"))
            Spacer()
            Image(systemName: showsDetails ? "chevron.up" : "chevron.down")
              .font(.footnote)
              .foregroundStyle(.secondary)
          }
        }
      }
      if showsDetails {
        if let info, !info.openingHours.isEmpty {
          OpeningHoursSection(openingHours: info.openingHours)
        }
        if let info {
          details(of: info)
          descriptions(of: info)
        }
        Section {
          coordinates
          if let url = URL(string: MWMWatchMap.shareURL(at: place.coordinate, zoom: model.zoom, name: place.name ?? "")) {
            let subject = place.name.map { String(format: L("share_place_subject"), $0) } ?? L("share_place_subject_default")
            ShareLink(item: url, subject: Text(subject), message: Text(subject)) {
              MarqueeLabel(L("share"), systemImage: "square.and.arrow.up")
            }
          }
        }
      }
    }
    // As between the buttons: all four in sight on 40 mm.
    .listSectionSpacing(6)
    .task(id: place.id) {
      if let object = place.place {
        info = await model.info(of: object)
      }
    }
  }

  private var header: some View {
    VStack(alignment: .leading, spacing: 2) {
      MarqueeText(text: title)
        .font(.headline)
      if let info, !info.secondaryTitle.isEmpty {
        MarqueeText(text: info.secondaryTitle)
          .font(.footnote)
      }
      // In one line as the phone's subtitle, to keep the buttons in sight.
      let facts = [info.flatMap { $0.types.isEmpty ? nil : $0.types }, distance,
                   elevation.map { "▲ " + Measurement.altitude(Int($0.rounded())) }].compactMap { $0 }
      if !facts.isEmpty {
        MarqueeText(text: facts.joined(separator: " • "))
          .font(.footnote)
          .foregroundStyle(.secondary)
      }
      if let info, !info.openingHours.isEmpty {
        OpeningHoursStatusLine(openingHours: info.openingHours)
      }
    }
  }

  /// The phone's buttons under its place page.
  private var actions: some View {
    let latitude = place.coordinate.latitude, longitude = place.coordinate.longitude
    let isSaved = library.isSaved(latitude, longitude)
    let save = actionButton(L(isSaved ? "delete" : "save"), isSaved ? .saved : .save) {
      if isSaved {
        library.unsave(latitude, longitude)
      } else {
        library.save(name: title, latitude: latitude, longitude: longitude)
      }
    }
    // Adding the next points of the route: the place is a favorite or the next point, nothing else.
    if isAppending {
      return AnyView(actionRows {
        save
        actionButton(L("route_add_destination"), .addNext, tint: palette.action) {
          app.selection = nil
          app.appendDestination(name: title, latitude: latitude, longitude: longitude)
        }
      })
    }
    // A place does not change the route being followed.
    if !navigator.canChangeRoute {
      return AnyView(actionRows { save })
    }
    return AnyView(actionRows {
      actionButton(L("p2p_from_here"), .start) {
        app.selection = nil
        app.route(from: title, latitude: latitude, longitude: longitude)
      }
      if navigator.canAddStop {
        actionButton(L("placepage_add_stop"), .addPoint) {
          app.selection = nil
          app.addStop(name: title, latitude: latitude, longitude: longitude)
        }
      } else {
        save
      }
      // A planned route grows by the next point after its finish, as the phone's "Add destination".
      if navigator.canAppendDestination {
        actionButton(L("route_add_destination"), .addNext) {
          app.selection = nil
          app.appendDestination(name: title, latitude: latitude, longitude: longitude)
        }
      }
      if app.offersDirection {
        actionButton(L("watch_direction"), .direction) {
          app.showDirection(to: title, latitude: latitude, longitude: longitude)
        }
      }
      actionButton(L("p2p_to_here"), .finish, tint: palette.action) {
        app.selection = nil
        app.route(to: title, latitude: latitude, longitude: longitude)
      }
    })
  }

  private var isAppending: Bool {
    navigator.isAppending && navigator.canAppendDestination && place.routePoint == nil
  }

  /// As wide as the cards; four are in two rows on 40 mm, where one row leaves each less than a finger needs.
  private func actionRows(@ViewBuilder _ buttons: () -> some View) -> some View {
    ButtonRows(spacing: 6, minWidth: 38, height: max(rowHeight, 46), heightInTwoRows: rowHeight) { buttons() }
  }

  private func actionButton(_ title: String, _ icon: RouteIcon, tint: Color = .primary,
                            action: @escaping () -> Void) -> some View {
    // Icons only, as large as they fit: the captions made them small.
    Button(action: action) {
      icon.image(size: 28)
        .foregroundStyle(tint)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }
    // The system's: its corners are the list's cards', larger on the larger watches.
    .buttonStyle(.bordered)
    .buttonBorderShape(.roundedRectangle)
    .tint(palette.primaryText.opacity(0.4))
    .accessibilityLabel(title)
  }

  /// The object's own height, the terrain's as on its card otherwise.
  private var elevation: Double? {
    info?.elevation?.doubleValue ?? (app.selection?.id == place.id ? app.selectionElevation : nil)
  }

  private var distance: String? {
    guard let location = model.myLocation else { return nil }
    let meters = location.distance(from: CLLocation(latitude: place.coordinate.latitude,
                                                    longitude: place.coordinate.longitude))
    return WatchDistance(value: meters, unit: .meters).formatted
  }

  /// The rows of the phone's place page that a watch can use: no links to open in a browser.
  @ViewBuilder
  private func details(of info: WatchPlaceInfo) -> some View {
    let hasDetails = !info.phones.isEmpty || !info.cuisines.isEmpty || !info.wheelchair.isEmpty
      || info.hasInternet != nil || info.hasAtm || !info.level.isEmpty || !info.operatorName.isEmpty
    if hasDetails {
      Section {
        ForEach(info.phones, id: \.self) { phone in
          // The watch calls through the phone, as from Contacts.
          let digits = phone.filter { $0.isNumber || $0 == "+" }
          if let url = URL(string: "tel:\(digits)") {
            Link(destination: url) {
              Label(phone, systemImage: "phone")
            }
          }
        }
        if !info.cuisines.isEmpty {
          Label(info.cuisines, systemImage: "fork.knife")
        }
        if !info.wheelchair.isEmpty {
          Label(info.wheelchair, systemImage: "figure.roll")
        }
        if let internet = info.hasInternet {
          MarqueeLabel(L(internet.boolValue ? "yes_available" : "no_available"), systemImage: "wifi")
        }
        if info.hasAtm {
          Label(NSLocalizedString("type.amenity.atm", tableName: "LocalizableTypes", comment: ""),
                systemImage: "banknote")
        }
        if !info.level.isEmpty {
          Label(info.level, systemImage: "stairs")
        }
        if !info.operatorName.isEmpty {
          Label(String(format: L("operator"), info.operatorName), systemImage: "building.2")
        }
      }
      .labelStyle(.row)
      .font(.footnote)
    }
  }

  @ViewBuilder
  private func descriptions(of info: WatchPlaceInfo) -> some View {
    if !info.placeDescription.isEmpty {
      Section {
        ExpandableText(text: info.placeDescription)
      }
    }
    let wiki = Self.plainText(fromHTML: info.wikiDescription)
    if !wiki.isEmpty {
      Section("Wikipedia") {
        ExpandableText(text: wiki)
      }
    }
  }

  /// A tap shows the next format, as on the phone.
  private var coordinates: some View {
    let formats = WatchPlaceInfo.coordinateFormats(of: place.coordinate)
    return Button {
      coordinateFormat = (coordinateFormat + 1) % max(formats.count, 1)
    } label: {
      Label(formats.isEmpty ? "" : formats[coordinateFormat % formats.count], systemImage: "location")
        .labelStyle(.row)
        .font(.footnote)
    }
  }

  /// The watch has no HTML view: paragraphs and line breaks stay, the markup goes.
  static func plainText(fromHTML html: String) -> String {
    guard !html.isEmpty else { return "" }
    var text = html.replacingOccurrences(of: "<br\\s*/?>|</p>|</li>|</h\\d>", with: "\n",
                                         options: [.regularExpression, .caseInsensitive])
    text = text.replacingOccurrences(of: "<[^>]+>", with: "", options: .regularExpression)
    let entities = ["&nbsp;": " ", "&amp;": "&", "&quot;": "\"", "&#39;": "'", "&apos;": "'", "&lt;": "<", "&gt;": ">"]
    for (entity, character) in entities {
      text = text.replacingOccurrences(of: entity, with: character)
    }
    text = text.replacingOccurrences(of: "\n\\s*\n+", with: "\n", options: .regularExpression)
    return text.trimmingCharacters(in: .whitespacesAndNewlines)
  }
}

/// Whether it is open now and when that changes, in one line under the place's name.
private struct OpeningHoursStatusLine: View {
  @Environment(\.palette) private var palette
  let openingHours: String

  var body: some View {
    let now = Date()
    var nextChange: NSDate?
    let state = WatchPlaceInfo.openingState(of: openingHours, at: now, nextChange: &nextChange)
    if let status = OpeningHoursSection.status(state, next: nextChange as Date?, now: now) {
      (Text(status.state).foregroundStyle(status.isOpen ? palette.good : palette.danger)
        + Text(status.details.map { " • " + $0 } ?? "").foregroundStyle(.secondary))
        .font(.footnote)
        .lineLimit(2)
    }
  }
}

/// Whether it is open now and when that changes, in the phone's words; a tap shows the week.
private struct OpeningHoursSection: View {
  @Environment(\.palette) private var palette
  let openingHours: String
  @State private var showsWeek = true

  var body: some View {
    let now = Date()
    var nextChange: NSDate?
    let state = WatchPlaceInfo.openingState(of: openingHours, at: now, nextChange: &nextChange)
    Section {
      Button {
        showsWeek.toggle()
      } label: {
        HStack {
          Image(systemName: "clock")
          VStack(alignment: .leading, spacing: 1) {
            if let status = Self.status(state, next: nextChange as Date?, now: now) {
              Text(status.state)
                .foregroundStyle(status.isOpen ? palette.good : palette.danger)
              if let details = status.details {
                Text(details)
                  .font(.footnote)
                  .foregroundStyle(.secondary)
              }
            } else {
              // Hours that cannot be read now are shown as written, as on the phone.
              Text(openingHours)
                .font(.footnote)
            }
          }
          Spacer(minLength: 0)
          Image(systemName: showsWeek ? "chevron.up" : "chevron.down")
            .font(.footnote)
            .foregroundStyle(.secondary)
        }
      }
      if showsWeek {
        week
      }
    }
  }

  @ViewBuilder
  private var week: some View {
    let today = Calendar.current.component(.weekday, from: Date())
    if let rows = WatchPlaceInfo.weekSchedule(of: openingHours, today: today) {
      ForEach(Array(rows.enumerated()), id: \.offset) { index, row in
        HStack(alignment: .top) {
          Text(Self.days(row))
            .fontWeight(index == 0 ? .semibold : .regular)
          Spacer()
          Text(Self.hours(row))
            .multilineTextAlignment(.trailing)
            .foregroundStyle(row.allDay || !row.shiftMinutes.isEmpty ? .primary : .secondary)
        }
        .font(.footnote)
      }
    } else {
      Text(openingHours)
        .font(.footnote)
    }
  }

  /// "Mon" or "Mon-Thu".
  private static func days(_ row: WatchScheduleRow) -> String {
    let names = Calendar.current.shortStandaloneWeekdaySymbols
    let first = names[row.firstWeekday - 1]
    return row.firstWeekday == row.lastWeekday ? first : "\(first)-\(names[row.lastWeekday - 1])"
  }

  /// The shifts one per line, "All day", or "Closed".
  private static func hours(_ row: WatchScheduleRow) -> String {
    if row.allDay {
      return L("editor_time_allday")
    }
    let minutes = row.shiftMinutes.map(\.intValue)
    guard !minutes.isEmpty else { return L("closed") }
    return stride(from: 0, to: minutes.count - 1, by: 2)
      .map { "\(time(minutes[$0]))—\(time(minutes[$0 + 1]))" }
      .joined(separator: "\n")
  }

  private static func time(_ minutes: Int) -> String {
    var components = DateComponents()
    components.hour = minutes / 60 % 24
    components.minute = minutes % 60
    let date = Calendar.current.date(from: components) ?? Date()
    return date.formatted(date: .omitted, time: .shortened)
  }

  /// As the phone's place page: open or closed now, and when that changes when it is soon.
  static func status(_ state: WatchOpeningState, next: Date?,
                     now: Date) -> (state: String, isOpen: Bool, details: String?)? {
    switch state {
    case .allDay:
      return (L("twentyfour_seven"), true, nil)
    case .open:
      guard let next else { return (L("editor_time_open"), true, nil) }
      let minutes = Int(next.timeIntervalSince(now) / 60)
      let time = next.formatted(date: .omitted, time: .shortened)
      let details: String? = if minutes < 3 * 60 {
        String(format: L("closes_in"), interval(minutes)) + " • " + time
      } else if minutes < 24 * 60 {
        String(format: L("closes_at"), time)
      } else {
        nil
      }
      return (L("editor_time_open"), true, details)
    case .closed:
      guard let next else { return (L("closed_now"), false, nil) }
      let minutes = Int(next.timeIntervalSince(now) / 60)
      let time = next.formatted(date: .omitted, time: .shortened)
      let details: String? = if minutes < 3 * 60 {
        String(format: L("opens_in"), interval(minutes)) + " • " + time
      } else if Calendar.current.isDateInToday(next) {
        String(format: L("opens_at"), time)
      } else if minutes < 24 * 60 {
        String(format: L("opens_tomorrow_at"), time)
      } else if minutes < 7 * 24 * 60 {
        String(format: L("opens_dayoftheweek_at"), next.formatted(.dateTime.weekday(.wide)), time)
      } else {
        nil
      }
      return (L("closed_now"), false, details)
    default:
      return nil
    }
  }

  private static func interval(_ minutes: Int) -> String {
    let hours = minutes >= 60 ? "\(minutes / 60) \(L("hour")) " : ""
    return hours + "\(minutes % 60) \(L("minute"))"
  }
}

/// A few lines of a long text; a tap shows all of it.
private struct ExpandableText: View {
  let text: String
  @State private var isExpanded = false

  var body: some View {
    Text(text)
      .font(.footnote)
      .lineLimit(isExpanded ? nil : 5)
      .onTapGesture { isExpanded.toggle() }
  }
}

/// The place selected on the map in a card over it, as the phone's place page preview: what it is, its
/// height and how far it is; a tap opens its details, the cross closes it. The buttons under it plan the
/// route (PlaceButtons).
struct PlaceCard: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var navigator: Navigator
  /// Of an outing, in the map's part: too narrow for the system's bar and for a cross beside the text, both are a row of
  /// buttons in the card.
  let isBesidePanel: Bool

  var body: some View {
    VStack(spacing: 4) {
      info
      if isBesidePanel {
        ButtonRows(spacing: 4, minWidth: 30, height: 32, heightInTwoRows: 27) {
          Button {
            app.selection = nil
          } label: {
            Image(systemName: "xmark")
          }
          .accessibilityLabel(L("close"))
          PlaceButtons(isInCard: true)
        }
        .font(.footnote.weight(.semibold))
        .buttonStyle(CardButtonStyle())
        .padding(.horizontal, 4)
      }
    }
    .padding(.vertical, 4)
    // Denser than the other cards: a label of the map, black on white, showed through its small second line.
    .background(palette.panel.opacity(0.95), in: RoundedRectangle(cornerRadius: 12))
  }

  @ViewBuilder private var info: some View {
    if let place = app.selection {
      HStack(spacing: 4) {
        Button {
          app.placeDetails = place
        } label: {
          HStack(spacing: 6) {
            if place.routePoint != nil {
              mark(of: place)
            }
            VStack(alignment: .leading, spacing: 0) {
              if app.isSelectionUnnamed {
                // The coordinates read at a glance, on two lines where one is short, rather than running.
                ViewThatFits(in: .horizontal) {
                  Text(app.selectionTitle)
                    .lineLimit(1)
                  Text(app.selectionTitle.replacingOccurrences(of: ", ", with: ",\n"))
                    // Lower beside the panel, for the point to be seen over the card on 40 mm.
                    .font((isBesidePanel ? Font.system(size: 11) : .footnote).weight(.semibold).monospacedDigit())
                    .lineLimit(2)
                    .minimumScaleFactor(0.8)
                }
                .font(.footnote.weight(.semibold).monospacedDigit())
              } else {
                // A long name runs along its line, rather than cut.
                MarqueeText(text: app.selectionTitle)
                  .font(.footnote.weight(.semibold))
              }
              if let facts {
                Marquee(fitScale: 0.7) { Text(facts) }
                  .font(.caption2)
                  .foregroundStyle(.secondary)
              }
            }
            Spacer(minLength: 0)
          }
          .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        if !isBesidePanel {
          Button {
            app.selection = nil
          } label: {
            Image(systemName: "xmark")
              .font(.footnote.weight(.semibold))
              .frame(width: 28, height: 28)
              .background(palette.primaryText.opacity(0.15), in: Circle())
          }
          .buttonStyle(.plain)
          .accessibilityLabel(L("close"))
        }
      }
      .padding(.leading, 8)
      .padding(.trailing, 4)
    }
  }

  /// The point's mark, as on the map: the start's A, a stop's letter, the finish's flag.
  @ViewBuilder
  private func mark(of place: SelectedPlace) -> some View {
    switch place.pointKind {
    case .finish:
      RouteIcon.finish.image(size: 20)
    case .start, .stop:
      let letter = place.pointKind == .start ? "A"
        : place.routePoint.flatMap { navigator.stops.firstIndex(of: $0) }.map(Navigator.letter(ofStop:)) ?? ""
      Text(letter)
        .font(.footnote.weight(.bold))
        .frame(width: 22, height: 22)
        .background(place.pointKind == .start ? Color.blue : Color.orange, in: Circle())
    }
  }

  /// As the phone's preview: the height above the sea and the distance from the user.
  private var facts: String? {
    guard let place = app.selection else { return nil }
    var facts = [String]()
    if let elevation = app.selectionElevation {
      facts.append("▲ " + Measurement.altitude(Int(elevation.rounded())))
    }
    if let location = model.myLocation {
      let meters = location.distance(from: CLLocation(latitude: place.coordinate.latitude,
                                                      longitude: place.coordinate.longitude))
      facts.append(WatchDistance(value: meters, unit: .meters).formatted)
    }
    return facts.isEmpty ? nil : facts.joined(separator: " · ")
  }
}

/// Buttons of one width: in a row while each has room for a finger, otherwise in two, a little lower.
struct ButtonRows: Layout {
  let spacing: CGFloat
  let minWidth: CGFloat
  let height: CGFloat
  let heightInTwoRows: CGFloat

  func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache _: inout ()) -> CGSize {
    let width = proposal.width ?? CGFloat(subviews.count) * (minWidth + spacing) - spacing
    let isOneRow = isOneRow(subviews.count, in: width), height = rowHeight(of: subviews, isOneRow: isOneRow)
    return CGSize(width: width, height: isOneRow ? height : 2 * height + spacing)
  }

  func placeSubviews(in bounds: CGRect, proposal _: ProposedViewSize, subviews: Subviews, cache _: inout ()) {
    let isOneRow = isOneRow(subviews.count, in: bounds.width)
    let columns = isOneRow ? subviews.count : (subviews.count + 1) / 2
    let height = rowHeight(of: subviews, isOneRow: isOneRow)
    for (index, subview) in subviews.enumerated() {
      // The second row of an odd number is of fewer, wider ones.
      let inRow = min(subviews.count - index / columns * columns, columns)
      let width = (bounds.width + spacing) / CGFloat(inRow) - spacing
      subview.place(at: CGPoint(x: bounds.minX + CGFloat(index % columns) * (width + spacing),
                                y: bounds.minY + CGFloat(index / columns) * (height + spacing)),
                    proposal: ProposedViewSize(width: width, height: height))
    }
  }

  /// The system's buttons may need a little more than asked, 45 on 40 mm.
  private func rowHeight(of subviews: Subviews, isOneRow: Bool) -> CGFloat {
    subviews.reduce(isOneRow ? height : heightInTwoRows) {
      max($0, $1.sizeThatFits(ProposedViewSize(width: minWidth, height: 0)).height)
    }
  }

  private func isOneRow(_ count: Int, in width: CGFloat) -> Bool {
    count < 2 || (width + spacing) / CGFloat(count) - spacing >= minWidth
  }
}

/// A round button of the card beside the panel; they share its rows.
private struct CardButtonStyle: ButtonStyle {
  @Environment(\.palette) private var palette

  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .background(palette.primaryText.opacity(configuration.isPressed ? 0.3 : 0.15), in: Capsule())
      .contentShape(Capsule())
  }
}

/// The phone's place page buttons under the card, in its order: "Route from", "Save" ("Add stop" when there
/// is a route, and "Add destination" while it is planned), the direction there while no route is planned, "Route to";
/// only "Add destination" while the next points are added from the route's overview; "Remove stop" for a point of the
/// route. As the bar spreads them: one in the middle, two at the sides, three at the sides and in the middle, four
/// evenly; the route's way on (finish, next point) last.
struct PlaceButtons: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var library: WatchLibrary
  /// Of an outing: in the card, no bar.
  var isInCard = false

  var body: some View {
    if let place = app.selection {
      let title = app.selectionTitle
      let latitude = place.coordinate.latitude, longitude = place.coordinate.longitude
      if navigator.isAppending, navigator.canAppendDestination, place.routePoint == nil {
        // Adding the next points of the route: a favorite, or the next point; the card's cross closes it.
        saveButton(title: title, latitude: latitude, longitude: longitude)
        Spacer()
        Button {
          app.appendDestination(name: title, latitude: latitude, longitude: longitude)
        } label: {
          RouteIcon.addNext.image(size: 24)
            .modifier(RoleColor(role: \.action))
        }
        .accessibilityLabel(L("route_add_destination"))
      } else if place.routePoint != nil {
        // In the middle of the bar; the card's rows spread their buttons themselves.
        if !isInCard { Spacer() }
        Button(role: .destructive, action: app.removeSelectedRoutePoint) {
          RouteIcon.remove.image(size: 22)
        }
        .accessibilityLabel(L("placepage_remove_stop"))
        if !isInCard { Spacer() }
      } else if !navigator.canChangeRoute {
        // A place does not change the route being followed: it can only be saved.
        saveButton(title: title, latitude: latitude, longitude: longitude)
      } else {
        // An outing goes from where the user is.
        if !isInCard {
          Button {
            app.route(from: title, latitude: latitude, longitude: longitude)
          } label: {
            RouteIcon.start.image(size: 24)
          }
          .accessibilityLabel(L("p2p_from_here"))
        }
        if navigator.canAddStop {
          Button {
            app.addStop(name: title, latitude: latitude, longitude: longitude)
          } label: {
            RouteIcon.addPoint.image(size: 22)
          }
          .accessibilityLabel(L("placepage_add_stop"))
        } else {
          saveButton(title: title, latitude: latitude, longitude: longitude)
        }
        // A planned route grows by the next point after its finish, as the phone's "Add destination".
        if navigator.canAppendDestination {
          Button {
            app.appendDestination(name: title, latitude: latitude, longitude: longitude)
          } label: {
            RouteIcon.addNext.image(size: 24)
          }
          .accessibilityLabel(L("route_add_destination"))
        }
        if app.offersDirection {
          Button {
            app.showDirection(to: title, latitude: latitude, longitude: longitude)
          } label: {
            RouteIcon.direction.image(size: 22)
          }
          .accessibilityLabel(L("watch_direction"))
        }
        Button {
          app.route(to: title, latitude: latitude, longitude: longitude)
        } label: {
          // The buttons are alike, their icons colored: the finish's flag in blue.
          RouteIcon.finish.image(size: 24)
            .modifier(RoleColor(role: \.action))
        }
        .accessibilityLabel(L("p2p_to_here"))
        .mainAction(app.path.isEmpty)
      }
    }
  }

  private func saveButton(title: String, latitude: Double, longitude: Double) -> some View {
    let isSaved = library.isSaved(latitude, longitude)
    return Button {
      if isSaved {
        library.unsave(latitude, longitude)
      } else {
        library.save(name: title, latitude: latitude, longitude: longitude)
      }
    } label: {
      (isSaved ? RouteIcon.saved : RouteIcon.save).image(size: 22)
    }
    .accessibilityLabel(L(isSaved ? "delete" : "save"))
  }
}

/// While one end of the route is chosen, the other is asked for, as the phone's planning shows its empty
/// point: "From" or "To"; and the next point while they are added from the route's overview. The point is
/// chosen on the map or found by the search; the cross ends it.
struct RoutePointHint: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    if let key {
      HStack(spacing: 6) {
        (key == "choose_start_location" ? RouteIcon.start : RouteIcon.finish).image(size: 20)
        MarqueeText(text: L(key))
          .font(.headline)
        Spacer(minLength: 0)
        hintButton("magnifyingglass") { app.path = [.search] }
          .accessibilityLabel(L("search"))
        hintButton("xmark") {
          if navigator.isAppending {
            navigator.isAppending = false
          } else {
            navigator.cancel()
          }
        }
        .accessibilityLabel(L("close"))
      }
      .padding(.horizontal, 10)
      .padding(.vertical, 6)
      .background(palette.panel.opacity(0.8), in: RoundedRectangle(cornerRadius: 14))
    }
  }

  private func hintButton(_ image: String, action: @escaping () -> Void) -> some View {
    Button(action: action) {
      Image(systemName: image)
        .font(.footnote.weight(.semibold))
        .frame(width: 26, height: 26)
        .background(palette.primaryText.opacity(0.15), in: Circle())
    }
    .buttonStyle(.plain)
  }

  private var key: String? {
    if navigator.waitingDestination != nil {
      return "choose_start_location"
    }
    // The points are added one after another, the route rebuilt after each.
    if navigator.isAppending, navigator.destination != nil {
      return "choose_destination"
    }
    if navigator.startPoint != nil, navigator.destination == nil, navigator.phase == .idle {
      return "choose_destination"
    }
    return nil
  }
}

/// The icons of the place buttons and the route's points: the phone's arrow from the point for the start,
/// the checkered flag the phone marks the finish with, the phone's point on the way and its bin in red, the heart
/// of a favorite place.
enum RouteIcon {
  case start
  case finish
  case addPoint
  /// The next point of the route, after its finish: it becomes the finish.
  case addNext
  /// In a straight line, without a route.
  case direction
  case remove
  case save
  case saved

  @ViewBuilder
  func image(size: CGFloat) -> some View {
    switch self {
    case .start: Self.asset("ic_route_from", size: size)
    case .finish: Self.symbol("flag.checkered", size: size * 0.85)
    case .addPoint: Self.asset("ic_add_route_point", size: size)
    // A new finish after the finish, the old one becoming a stop: the finish's flag with a plus.
    case .addNext:
      Self.symbol("flag.checkered", size: size * 0.8)
        .overlay(alignment: .bottomTrailing) {
          Image(systemName: "plus.circle.fill")
            .symbolRenderingMode(.palette)
            .foregroundStyle(.black, .white)
            .font(.system(size: size * 0.45, weight: .bold))
            .offset(x: size * 0.22, y: size * 0.18)
        }
    case .direction: Self.symbol("line.diagonal.arrow", size: size)
    // Red, as every removal: plainly not another way of the route.
    case .remove: Self.asset("ic_remove_route_point", size: size).modifier(RoleColor(role: \.danger))
    case .save: Self.symbol("heart", size: size * 0.85)
    case .saved: Self.symbol("heart.fill", size: size * 0.85).modifier(RoleColor(role: \.heart))
    }
  }

  private static func symbol(_ name: String, size: CGFloat) -> some View {
    Image(systemName: name)
      .font(.system(size: size))
  }

  private static func asset(_ name: String, size: CGFloat) -> some View {
    Image(name)
      .resizable()
      .scaledToFit()
      .frame(width: size, height: size)
  }
}

/// For the icons, which are not views themselves. Drawn as a picture: the glass of the system's bar makes the colors of
/// symbols pale, the blue as the sky and the red pink.
private struct RoleColor: ViewModifier {
  /// What an icon draws out of its frame, as a flag's plus: a picture ends with the frame.
  private static let margin: CGFloat = 6

  let role: WatchPalette.Role
  @Environment(\.palette) private var palette

  func body(content: Content) -> some View {
    content
      .foregroundStyle(palette[dynamicMember: role])
      .padding(Self.margin)
      .drawingGroup()
      .padding(-Self.margin)
  }
}
