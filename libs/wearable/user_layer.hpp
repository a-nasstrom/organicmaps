#pragma once

#include "wearable/guidance.hpp"
#include "wearable/look.hpp"
#include "wearable/route_draft.hpp"

#include "cpu_render/display_list.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wearable
{
// A track in mercator.
struct UserLine
{
  std::vector<m2::PointD> m_points;
  cpu_render::ColorArgb m_color = 0;
  // Selected: bold over a white casing, as a selected track on the phone.
  bool m_selected = false;
};

// How a mark looks on the map.
enum class MarkShape
{
  // A bookmark of the phone's lists, in its color.
  Dot,
  // A place the user saved on the watch with the heart.
  Heart,
  // The selected object: a translucent halo around its icon, the icon seen through.
  Halo,
  // The finish of a route being built, without its line yet: the route's own flag. Of a route point only.
  Finish,
  // Of a frame only: a disc without a sign, a letter comes over it.
  Plain,
};

std::string DebugPrint(MarkShape shape);

// A bookmark in mercator.
struct UserMark
{
  m2::PointD m_point;
  cpu_render::ColorArgb m_color = 0;
  std::string m_name;
  // A point of the route, as the phone draws them: larger, over the route, its short name (a number or a
  // letter) inside.
  bool m_routePoint = false;
  MarkShape m_shape = MarkShape::Dot;
  // Of a route point: larger, with a ring, what is done next is done with it.
  bool m_isChosen = false;
};

// Another way than the route, in mercator.
struct OtherWayLine
{
  std::vector<m2::PointD> m_points;
  // Not shared with the route and the other ways: its label stands on one of them, a tap there means it.
  std::vector<std::vector<m2::PointD>> m_ownParts;
  // How much longer it takes, as the watch writes it: "+9 min".
  std::string m_label;
};

// Tracks, bookmarks and the route of one frame in screen pixels, in draw order. Drawn over the map
// tiles; the labels go to the overlay placer before the map labels.
struct UserFrame
{
  struct Line
  {
    std::vector<m2::PointF> m_points;
    cpu_render::LineStyle m_style;
  };

  struct Mark
  {
    m2::PointF m_center;
    float m_radius = 0;
    float m_outlineWidth = 0;  // ring around the mark
    cpu_render::ColorArgb m_color = 0;
    cpu_render::ColorArgb m_outlineColor = 0xFFFFFFFF;
    MarkShape m_shape = MarkShape::Dot;
    // Of a point of the route, in the middle of the mark and of its outline's color.
    std::string m_letter;
    float m_letterSize = 0;
  };

  // A region filled with its outline, under the lines.
  struct Area
  {
    std::vector<std::vector<m2::PointF>> m_rings;
    cpu_render::ColorArgb m_fillColor = 0;
    cpu_render::LineStyle m_outline;
  };

  std::vector<Area> m_areas;
  std::vector<Line> m_lines;
  std::vector<Mark> m_marks;
  std::vector<cpu_render::Overlay> m_labels;
};

// The edge of the maps on the watch: the borders of their regions without those two of them share, as
// polylines. Neighbour maps' borders have the same points (packed_polygons.bin), so a shared border is
// dropped exactly.
std::vector<std::vector<m2::PointD>> GetRegionsOutline(std::vector<std::vector<m2::PointD>> const & rings);

// What the user put on the map: tracks and bookmarks from the phone and the route.
class UserLayer
{
public:
  // Where the names of bookmarks go, as the phone's setting.
  enum class NamePlacement
  {
    Bottom,
    Right,
    Hidden,
  };

  using ToScreenFn = std::function<m2::PointF(m2::PointD const &)>;

  explicit UserLayer(double visualScale) : m_visualScale(visualScale) {}

  void SetTracksAndBookmarks(std::vector<UserLine> && tracks, std::vector<UserMark> && bookmarks);
  // An empty polyline clears the route. Over the breaks of a way back it is drawn as an approach: there it is only the
  // map's proposal.
  // Its name if it has one, a trail's or a track's: told along it where the way has none.
  // `ground`: its segments off any way (GetGroundSegments), dashed in the route's color. A route has them or breaks.
  void SetRoute(std::vector<m2::PointD> && polyline, std::vector<RouteBreak> const & breaks = {},
                std::string const & name = {}, std::vector<uint32_t> const & ground = {});
  std::string const & GetRouteName() const { return m_routeName; }
  // An outing goes on: a saved place is its mark alone, without its name, but the route's destination and stops.
  void SetOuting(bool isOuting) { m_isOuting = isOuting; }
  // The marks dropped on the outing under way, in their order: badges over the map's, the later ones first. A mark is
  // saved with the heart too: until the outing ends its badge stands alone, without the heart and its name.
  void SetOutingMarks(std::vector<m2::PointD> && marks) { m_outingMarks = std::move(marks); }
  // The approach to the route's start (Guidance), drawn apart from the route: dashed in its own color, not
  // to be taken for the route. An empty polyline clears it.
  void SetApproach(std::vector<m2::PointD> && polyline) { m_approach = std::move(polyline); }
  // The other ways found beside the route (OtherWays), pale and under it. Empty: none.
  void SetOtherWays(std::vector<OtherWayLine> && ways) { m_otherWays = std::move(ways); }
  std::vector<OtherWayLine> const & GetOtherWays() const { return m_otherWays; }
  // The squares of the route's ends and of all the marks: a label of another way does not come over them.
  std::vector<m2::RectD> GetMarkRects(ToScreenFn const & toScreen) const;
  // The legs of a route by points (RouteDraft::GetLines), in the route's color. Empty lines clear them.
  void SetDraft(std::vector<DraftLine> && lines) { m_draft = std::move(lines); }
  // The regions of the maps on the watch, as rings: filled zoomed out, below the zoom of the country maps, to
  // see where the maps are; their outer edge dashed at every zoom, to see where they end.
  void SetRegions(std::vector<std::vector<m2::PointD>> && rings);
  std::vector<m2::PointD> const & GetRoute() const { return m_route; }
  // Another one for each route set, to know it as another without comparing the lines.
  uint64_t GetRouteNumber() const { return m_routeNumber; }
  // The object of the map selected now: the one under the halo.
  std::optional<m2::PointD> GetSelected() const;
  // Bounds of the route, or of tracks and bookmarks when there is no route; empty when both are empty.
  m2::RectD GetBounds() const;
  bool IsEmpty() const { return m_route.empty() && m_tracks.empty() && m_bookmarks.empty(); }

  // The colors of the route and of the approach, and its points as pictures or as plain marks; the light view's until
  // given.
  void SetView(View view)
  {
    m_look = GetLook(view);
    m_hasPlainMarks = HasPlainMarks(view);
  }
  void SetNamePlacement(NamePlacement placement) { m_namePlacement = placement; }
  // The names larger, as the phone's large font setting.
  void SetFontScale(double fontScale) { m_fontScale = fontScale; }

  // `zoom` of the frame, for the regions only drawn zoomed out.
  UserFrame Project(m2::RectF const & screen, ToScreenFn const & toScreen, double zoom = 17) const;

private:
  // The destination or a stop of the route.
  bool IsOnRoutePoint(m2::PointD const & point) const;
  void AddLine(std::vector<m2::PointD> const & points, cpu_render::LineStyle const & style, m2::RectD const & clipRect,
               ToScreenFn const & toScreen, UserFrame & frame) const;
  // Chevrons along a line of the route, pointing the way, as the navigation apps draw them: at a fixed spacing on
  // the screen from the line's start, so that they stay on their places as the map moves or turns.
  void AddRouteChevrons(std::vector<m2::PointD> const & points, m2::RectD const & clipRect, ToScreenFn const & toScreen,
                        UserFrame & frame) const;
  // Not along the route's ways: thinner than the route, dashed over its outline.
  void AddDashed(std::vector<m2::PointD> const & points, cpu_render::ColorArgb color, m2::RectD const & clipRect,
                 ToScreenFn const & toScreen, UserFrame & frame) const;

  double m_visualScale;
  Look m_look = GetLook(View::Light);
  bool m_hasPlainMarks = false;
  NamePlacement m_namePlacement = NamePlacement::Bottom;
  double m_fontScale = 1.0;
  std::vector<UserLine> m_tracks;
  std::vector<UserMark> m_bookmarks;
  std::vector<m2::PointD> m_outingMarks;
  std::vector<m2::PointD> m_route;
  uint64_t m_routeNumber = 0;
  std::string m_routeName;
  bool m_isOuting = false;
  // The same line cut at its breaks or its segments over the ground, which are between its parts.
  std::vector<std::vector<m2::PointD>> m_routeParts;
  std::vector<std::vector<m2::PointD>> m_breaks;
  std::vector<std::vector<m2::PointD>> m_ground;
  std::vector<m2::PointD> m_approach;
  std::vector<OtherWayLine> m_otherWays;
  std::vector<DraftLine> m_draft;
  std::vector<std::vector<m2::PointD>> m_regions;
  std::vector<std::vector<m2::PointD>> m_regionsOutline;
};
}  // namespace wearable
