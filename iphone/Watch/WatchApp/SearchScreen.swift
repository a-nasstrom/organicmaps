import CoreLocation
import SwiftUI

/// As the phone's search: a query typed or dictated, the recent ones and the categories; a found place opens
/// its card on the map, with the route from or to it.
struct SearchScreen: View {
  @EnvironmentObject private var app: AppModel
  @State private var query = ""

  var body: some View {
    List {
      TextField(L("search"), text: $query)
        .onSubmit {
          let text = query.trimmingCharacters(in: .whitespaces)
          guard !text.isEmpty else { return }
          app.rememberSearch(text)
          app.path.append(.searchResults(text, isCategory: false))
          query = ""
        }
      if !app.searchHistory.isEmpty {
        Section(L("history")) {
          ForEach(app.searchHistory, id: \.self) { text in
            NavigationLink(value: Screen.searchResults(text, isCategory: false)) {
              MarqueeLabel(text, systemImage: "clock.arrow.circlepath")
            }
          }
        }
      }
      Section(L("categories")) {
        ForEach(WatchSearch.categoryKeys, id: \.self) { key in
          // As the phone: the category's name and a space is its query.
          NavigationLink(value: Screen.searchResults(L(key) + " ", isCategory: true)) {
            MarqueeLabel(L(key), systemImage: Self.symbol(of: key))
          }
        }
      }
    }
    .navigationTitle(L("search"))
  }

  /// In place of the phone's category icons.
  static func symbol(of key: String) -> String {
    switch key {
    case "category_eat": "fork.knife"
    case "category_hotel": "bed.double"
    case "category_food": "cart"
    case "category_tourism": "camera"
    case "category_wifi": "wifi"
    case "category_transport": "bus"
    case "category_fuel": "fuelpump"
    case "category_parking": "parkingsign"
    case "category_shopping": "bag"
    case "category_secondhand": "tshirt"
    case "category_atm": "banknote"
    case "category_nightlife": "wineglass"
    case "category_children": "figure.2.and.child.holdinghands"
    case "category_bank": "building.columns"
    case "category_entertainment": "theatermasks"
    case "category_water": "drop"
    case "category_hospital": "cross.case"
    case "category_pharmacy": "pills"
    case "category_recycling": "arrow.3.trianglepath"
    case "category_rv": "car.side"
    case "category_police": "shield"
    case "category_toilet": "toilet"
    case "category_shelter": "house.lodge"
    case "category_bicycle": "bicycle"
    case "category_post": "envelope"
    default: "magnifyingglass"
    }
  }
}

/// What was found, the nearest to the user first (to the map's center without a position); a tap shows the place on
/// the map with its card.
struct SearchResultsScreen: View {
  @Environment(\.palette) private var palette
  let query: String
  let isCategory: Bool
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @State private var results: [WatchFoundPlace] = []
  @State private var isFinished = false

  var body: some View {
    List {
      ForEach(Array(results.enumerated()), id: \.offset) { _, found in
        Button {
          app.show(found)
        } label: {
          row(found)
        }
      }
      if !isFinished {
        ProgressView()
          .frame(maxWidth: .infinity)
          .listRowBackground(Color.clear)
      } else if results.isEmpty {
        Text(L("search_not_found"))
          .foregroundStyle(.secondary)
          .listRowBackground(Color.clear)
      }
    }
    .navigationTitle(query.trimmingCharacters(in: .whitespaces))
    .task(id: query) {
      guard let search = app.search else {
        isFinished = true
        return
      }
      results = []
      isFinished = false
      search.search(query, isCategory: isCategory, center: model.center, position: model.myLocation) { found, finished in
        results = found
        isFinished = finished
      }
    }
    .onDisappear { app.search?.cancel() }
  }

  private func row(_ found: WatchFoundPlace) -> some View {
    VStack(alignment: .leading, spacing: 1) {
      MarqueeText(text: found.name.isEmpty ? found.type : found.name)
      // The kind and the address, as the phone's second line.
      let details = [found.name.isEmpty ? "" : found.type, found.address].filter { !$0.isEmpty }
      if !details.isEmpty {
        MarqueeText(text: details.joined(separator: " · "))
          .font(.footnote)
          .foregroundStyle(.secondary)
      }
      // As the phone's results: closed in red; open or unknown hours tell nothing.
      HStack(spacing: 6) {
        if let location = model.myLocation {
          let meters = location.distance(from: CLLocation(latitude: found.coordinate.latitude,
                                                          longitude: found.coordinate.longitude))
          Label(WatchDistance(value: meters, unit: .meters).formatted, systemImage: "location")
            .foregroundStyle(.secondary)
        }
        if found.isClosed {
          Text(L("closed"))
            .foregroundStyle(palette.danger)
            .lineLimit(1)
        }
      }
      .font(.footnote)
    }
  }
}
