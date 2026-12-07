import SwiftUI

func L(_ key: String) -> String {
  NSLocalizedString(key, comment: "")
}

struct RootScreen: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    NavigationStack(path: $app.path) {
      MapScreen()
        .navigationDestination(for: Screen.self) { screen in
          switch screen {
          case .menu: MenuScreen()
          case .maps: MapsScreen()
          case .phoneMaps: PhoneMapsScreen()
          case .bookmarks: BookmarksScreen()
          case .collection(let id): CollectionScreen(id: id)
          case .bookmark(let id, let index): BookmarkScreen(collectionId: id, index: index)
          case .track(let id, let index): TrackScreen(collectionId: id, index: index)
          case .phoneBookmarks: PhoneBookmarksScreen()
          case .trails: TrailsScreen()
          case .download(let id): DownloadScreen(parentId: id)
          case .trail(let index): TrailScreen(index: index)
          case .routeOverview: RouteOverviewScreen()
          case .layers: LayersScreen()
          case .settings: SettingsScreen()
          case .routeOptions: RouteOptionsScreen()
          case .importTracks: PhoneBookmarksScreen(isImport: true)
          }
        }
    }
  }
}

struct MapScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var model: MapModel
  @EnvironmentObject private var phone: PhoneLink
  @EnvironmentObject private var navigator: Navigator
  @State private var lastDrag: CGSize = .zero

  var body: some View {
    GeometryReader { geometry in
      ZStack {
        if let frame = model.frame {
          Image(decorative: frame, scale: model.scale)
        } else {
          ProgressView()
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
      }
      .frame(width: geometry.size.width, height: geometry.size.height)
      .contentShape(Rectangle())
      .gesture(
        DragGesture(minimumDistance: 2)
          .onChanged { value in
            model.drag(by: CGSize(width: value.translation.width - lastDrag.width,
                                  height: value.translation.height - lastDrag.height))
            lastDrag = value.translation
          }
          .onEnded { _ in
            lastDrag = .zero
            model.saveState()
          }
      )
      // As on the phone: a double tap zooms in, a tap selects an object, a long tap any point.
      .gesture(
        SpatialTapGesture(count: 2)
          .onEnded { _ in model.zoomIn() }
          .exclusively(before: SpatialTapGesture().onEnded { value in
            Task { await app.select(atScreenPoint: value.location, anyPoint: false) }
          })
      )
      .simultaneousGesture(
        LongPressGesture(minimumDuration: 0.5)
          .sequenced(before: DragGesture(minimumDistance: 0))
          .onEnded { value in
            if case .second(true, let drag?) = value {
              Task { await app.select(atScreenPoint: drag.location, anyPoint: true) }
            }
          }
      )
      .focusable()
      .digitalCrownRotation($model.zoom, from: MWMWatchMap.minZoom, through: MWMWatchMap.maxZoom, by: 0.1,
                            sensitivity: .medium, isContinuous: false, isHapticFeedbackEnabled: true)
      .onAppear { model.setScreenSize(geometry.size) }
      .onChange(of: geometry.size) { _, size in model.setScreenSize(size) }
    }
    .ignoresSafeArea()
    .overlay {
      if !model.hasMaps {
        NoMapsHint()
      }
    }
    .overlay(alignment: .trailing) {
      if model.showsZoomButtons {
        VStack(spacing: 6) {
          Button(action: model.zoomIn) {
            Image(systemName: "plus")
          }
          Button(action: model.zoomOut) {
            Image(systemName: "minus")
          }
        }
        .buttonStyle(.bordered)
        .frame(width: 44)
        .padding(.trailing, 4)
      }
    }
    .overlay(alignment: .top) {
      Group {
        if navigator.isRerouting {
          StatusPanel(text: L("watch_rerouting"), systemImage: nil, color: .orange)
        } else if let details = navigationDetails, let distance = details.distanceToRoute {
          // Off the route the next turn is not the one to take: the way back instead.
          StatusPanel(text: "\(L("watch_off_route")) · \(distance.formatted)",
                      systemImage: "exclamationmark.triangle.fill", color: .red)
        } else if let details = navigationDetails, details.distanceToTurn != nil {
          TurnPanel(details: details)
        }
      }
      // Below the menu button and the clock.
      .padding(.horizontal, 4)
      .padding(.top, 54)
      .ignoresSafeArea()
    }
    .overlay {
      if navigator.phase == .building {
        PlanningPanel()
      }
    }
    .overlay(alignment: .bottom) {
      if app.trailPreview != nil, navigator.phase == .idle {
        TrailPreviewCard()
          .padding(.horizontal, 6)
      }
    }
    .sheet(item: $navigator.arrival) { arrival in
      ArrivalScreen(arrival: arrival)
    }
    .toolbar {
      ToolbarItem(placement: .topBarLeading) {
        Button {
          app.path.append(.menu)
        } label: {
          Image(systemName: "list.bullet")
        }
      }
      ToolbarItemGroup(placement: .bottomBar) {
        switch navigator.phase {
        case .building:
          ProgressView()
          Spacer()
          Button(role: .cancel, action: navigator.cancel) {
            Image(systemName: "xmark")
          }
        case .preview:
          RoutePreview()
        case .idle where app.trailPreview != nil:
          TrailPreviewButtons()
        case .navigating, .idle:
          if let details = navigationDetails {
            RemainingView(details: details)
          } else {
            Spacer()
          }
          Button(action: model.showMyPosition) {
            Image(systemName: model.isFollowing ? "location.fill" : "location")
          }
        }
      }
    }
    .sheet(item: $app.selection) { place in
      PlaceScreen(place: place)
    }
    .alert(navigator.errorKey.map(L) ?? "", isPresented: isShowingError) {
      Button(L("ok")) {}
    }
  }

  /// Of the route on the watch, or of the phone's navigation.
  private var navigationDetails: WatchNavigationDetails? {
    navigator.phase == .idle ? phone.details : navigator.details
  }

  private var isShowingError: Binding<Bool> {
    Binding(get: { navigator.errorKey != nil }, set: { isShown in
      if !isShown {
        navigator.errorKey = nil
      }
    })
  }
}

private struct NoMapsHint: View {
  @EnvironmentObject private var app: AppModel

  var body: some View {
    Button {
      app.path = [.menu, .maps]
    } label: {
      Text(L("downloader_no_downloaded_maps_title"))
        .font(.footnote)
        .multilineTextAlignment(.center)
        .foregroundStyle(.white)
        .padding(10)
        .background(.black.opacity(0.75), in: RoundedRectangle(cornerRadius: 12))
    }
    .buttonStyle(.plain)
    .padding(.horizontal)
  }
}

extension WatchDistance {
  var formatted: String {
    let unit: UnitLength = switch self.unit {
    case .meters: .meters
    case .kilometers: .kilometers
    case .feet: .feet
    case .miles: .miles
    }
    // The phone sends rounded values in its units; the watch's own routes give exact meters.
    guard self.unit == .meters else {
      return Measurement(value: value, unit: unit)
        .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                                numberFormatStyle: .number.precision(.fractionLength(0 ... 1))))
    }
    let metric = !MapModel.isImperial
    let measurement = Measurement(value: value, unit: UnitLength.meters)
      .converted(to: metric ? (value < 1000 ? .meters : .kilometers) : (value < 1609 ? .feet : .miles))
    let isSmall = measurement.unit == .meters || measurement.unit == .feet
    let rounded = isSmall ? (measurement.value / 10).rounded() * 10 : (measurement.value * 10).rounded() / 10
    return Measurement(value: rounded, unit: measurement.unit)
      .formatted(.measurement(width: .abbreviated, usage: .asProvided,
                              numberFormatStyle: .number.precision(.fractionLength(isSmall ? 0 ... 0 : 0 ... 1))))
  }
}

extension WatchTurn {
  var systemImage: String {
    switch self {
    case .none, .straight, .startAtEndOfStreet: "arrow.up"
    case .right: "arrow.turn.up.right"
    case .sharpRight: "arrow.down.right"
    case .slightRight, .exitHighwayRight: "arrow.up.right"
    case .left: "arrow.turn.up.left"
    case .sharpLeft: "arrow.down.left"
    case .slightLeft, .exitHighwayLeft: "arrow.up.left"
    case .uTurnLeft: "arrow.uturn.down"
    case .uTurnRight: "arrow.uturn.down"
    case .enterRoundabout, .stayOnRoundabout, .leaveRoundabout: "arrow.triangle.2.circlepath"
    case .destination: "flag.checkered"
    }
  }
}
