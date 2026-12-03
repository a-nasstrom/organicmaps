import SwiftUI

struct MapScreen: View {
  @StateObject private var model = MapModel()
  @State private var lastDrag: CGSize = .zero

  var body: some View {
    GeometryReader { geometry in
      ZStack(alignment: .bottomTrailing) {
        if let frame = model.frame {
          Image(decorative: frame, scale: model.scale)
        } else {
          ProgressView()
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        if !model.hasMaps {
          // TODO: localize together with the rest of the watch UI.
          Text("No maps on the watch")
            .font(.footnote)
            .padding(6)
            .background(.black.opacity(0.6), in: RoundedRectangle(cornerRadius: 8))
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        Button(action: model.showMyPosition) {
          Image(systemName: model.isFollowing ? "location.fill" : "location")
        }
        .frame(width: 36, height: 36)
        .background(.black.opacity(0.5), in: Circle())
        .buttonStyle(.plain)
        .padding(8)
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
      .onTapGesture(count: 2, perform: model.zoomIn)
      .focusable()
      .digitalCrownRotation($model.zoom, from: MWMWatchMap.minZoom, through: MWMWatchMap.maxZoom, by: 0.1,
                            sensitivity: .medium, isContinuous: false, isHapticFeedbackEnabled: true)
      .onAppear { model.setScreenSize(geometry.size) }
      .onChange(of: geometry.size) { _, size in model.setScreenSize(size) }
    }
    .ignoresSafeArea()
  }
}
