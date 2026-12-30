#include "wearable/map_labels.hpp"

#include "wearable/navigation_screen.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/road_shields_parser.hpp"
#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/rect_intersect.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace wearable
{
using namespace cpu_render;

namespace
{
// A way farther than this is not the one the user is on, with the GPS's error between buildings (our choice).
double constexpr kWayMeters = 25;
// Another way must be nearer than the last one by this to take its place.
double constexpr kHoldMeters = 5;
// Less from a way without a name: it often goes beside its street all along.
double constexpr kHoldNamelessMeters = 1;
// The position is on the route for its error this near to the route's line.
double constexpr kOnRouteMeters = 30;
// Off the route only this far from it: between the two a position may be a stray one.
double constexpr kOffRouteMeters = 60;
// The way is looked for again after this much of moving.
double constexpr kStepMeters = 3;

// The places told ahead on a route (our choice: the reference's map has two or three marks on it).
size_t constexpr kPlacesAhead = 3;
// The user is looked for on the route this far back and ahead of the last place on it, before the rest of the route.
double constexpr kProgressBackMeters = 50;
double constexpr kProgressAheadMeters = 200;

// Narrower than this many of its text's sizes, a name goes to the other side of the position.
float constexpr kMinNameWidth = 4.5f;

// The label of another way is tried this often along it.
double constexpr kOtherWayLabelStepPoints = 4;
// Between two of them, of a label's height.
double constexpr kOtherWayLabelGap = 0.5;

// The point of the line nearest to the point, and the meters to it.
std::pair<m2::PointD, double> GetNearest(std::vector<m2::PointD> const & line, m2::PointD const & point)
{
  m2::PointD nearest = line.front();
  double best = nearest.SquaredLength(point);
  for (size_t i = 0; i + 1 < line.size(); ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(line[i], line[i + 1]).ClosestPointTo(point);
    if (double const d = closest.SquaredLength(point); d < best)
    {
      best = d;
      nearest = closest;
    }
  }
  return {nearest, mercator::DistanceOnEarth(nearest, point)};
}

// A sidewalk and a crossing are of their street, whose name is told.
class IsSidewalkChecker : public ftypes::BaseCheckerEx
{
  IsSidewalkChecker() : BaseCheckerEx({{"highway", "footway", "sidewalk"}, {"highway", "footway", "crossing"}}) {}

public:
  DECLARE_CHECKER_INSTANCE(IsSidewalkChecker);
};
}  // namespace

bool IsNamedWay(feature::TypesHolder const & types)
{
  return ftypes::IsWayChecker::Instance()(types) && !IsSidewalkChecker::Instance()(types);
}

std::string GetWayName(FeatureType & way, int8_t lang)
{
  feature::NameParamsOut names;
  way.GetReadableName(false /* allowTranslit */, lang, names);
  if (!names.primary.empty())
    return std::string(names.primary);
  auto const numbers = ftypes::GetRoadShieldsNames(way);
  return numbers.empty() ? std::string() : numbers.front();
}

std::optional<OverlayForm> GetLabelForm(OverlayKind kind, bool isOuting)
{
  if (!isOuting)
    return OverlayForm::Plain;
  switch (kind)
  {
  case OverlayKind::Place:
  case OverlayKind::Peak:
  case OverlayKind::SavedPlace: return OverlayForm::Capsule;
  case OverlayKind::Water:
  case OverlayKind::Shelter:
  case OverlayKind::Toilets:
  case OverlayKind::Mark: return OverlayForm::Badge;
  // As the map shows it: with its height a capsule is too wide to be whole on a small round screen.
  case OverlayKind::Pass:
  case OverlayKind::ContourHeight:
  case OverlayKind::RoutePoint: return OverlayForm::Plain;
  // The followed way's name is told under the position (MakeWayCapsule), not along the way.
  case OverlayKind::Way:
  case OverlayKind::HouseNumber:
  case OverlayKind::Other: return {};
  case OverlayKind::Count: break;
  }
  UNREACHABLE();
}

AheadKind GetPlaceKind(OverlayKind kind)
{
  switch (kind)
  {
  case OverlayKind::Water: return AheadKind::Water;
  case OverlayKind::Toilets: return AheadKind::Toilets;
  case OverlayKind::Shelter: return AheadKind::Shelter;
  default: UNREACHABLE();
  }
}

std::string GetPlaceIcon(OverlayKind kind, std::string const & symbol)
{
  // From afar the map's are small, without the circle.
  if (auto const size = symbol.rfind('-'); size != std::string::npos)
    return symbol.substr(0, size) + "-m";
  switch (kind)
  {
  case OverlayKind::Water: return "drinking-water-m";
  case OverlayKind::Toilets: return "toilets-m";
  case OverlayKind::Shelter: return "shelter-m";
  default: UNREACHABLE();
  }
}

std::string FitText(std::string const & text, float fontSize, float maxWidth, TextMeasurer const & measurer)
{
  if (maxWidth <= 0 || measurer.Measure(text, fontSize).x <= maxWidth)
    return text;
  auto const chars = strings::MakeUniString(text);
  auto const cut = [&](size_t count)
  {
    auto end = chars.begin() + count;
    while (end != chars.begin() && *(end - 1) == ' ')
      --end;
    return strings::ToUtf8(strings::UniString(chars.begin(), end)) + "…";
  };
  // The most characters that fit: [fits, tooMany).
  size_t fits = 0, tooMany = chars.size();
  while (fits + 1 < tooMany)
  {
    size_t const middle = (fits + tooMany) / 2;
    (measurer.Measure(cut(middle), fontSize).x <= maxWidth ? fits : tooMany) = middle;
  }
  return cut(fits);
}

void DressForOuting(std::vector<Overlay> & overlays, OutingStyle const & style, TextMeasurer const & measurer)
{
  std::erase_if(overlays, [](Overlay const & overlay) { return !GetLabelForm(overlay.m_kind, true /* isOuting */); });
  auto const & look = GetLook(style.m_view);
  for (auto & overlay : overlays)
  {
    auto const form = *GetLabelForm(overlay.m_kind, true /* isOuting */);
    // As they are: the route's points have their form already.
    if (form == OverlayForm::Plain)
      continue;
    overlay.m_form = form;
    if (IsPlaceBadge(overlay.m_kind))
    {
      overlay.m_symbol = GetPlaceIcon(overlay.m_kind, overlay.m_symbol);
      continue;
    }
    bool const isCapsule = overlay.m_form == OverlayForm::Capsule;
    overlay.m_fillColor = isCapsule ? look.m_capsule : look.m_badge;
    overlay.m_textStyle = {style.m_fontSize, isCapsule ? look.m_capsuleText : look.m_badgeSymbol, 0 /* haloColor */};
    overlay.m_isDot = !isCapsule && HasDotBadges(style.m_view);
    // Under the dot of a saved place; at the point itself for the map's: their icons are not drawn.
    if (overlay.m_kind != OverlayKind::SavedPlace)
      overlay.m_textOffsetY = 0;
    if (!isCapsule)
      continue;
    // The height is never cut, the name is.
    std::string const height =
        overlay.m_text.empty() || overlay.m_elevation.empty() ? overlay.m_elevation : " " + overlay.m_elevation;
    float maxWidth = style.m_maxCapsuleWidthPx;
    if (maxWidth > 0 && !height.empty())
      maxWidth = std::max(maxWidth - measurer.Measure(height, style.m_fontSize).x, style.m_fontSize);
    overlay.m_capsuleText = FitText(overlay.m_text, style.m_fontSize, maxWidth, measurer) + height;
  }
}

std::optional<PlacedCapsule> PlaceWayName(std::string const & name, m2::PointF const & position, Outing const & outing,
                                          View view, double fontScale, TextMeasurer const & measurer)
{
  m2::PointD const size(outing.m_screenPx);
  double const panel = outing.m_freeWidthPx > 0 ? size.x - outing.m_freeWidthPx : 0;
  double const font = screen::kWayNameFont * size.y;
  double const gap = screen::kWayNameGap * font;
  auto const getSpan = [&](double y, double halfHeight)
  {
    auto const span = screen::GetFreeSpan(size, outing.m_isRoundScreen, panel, y - halfHeight, y + halfHeight);
    return m2::PointD(span.x + gap, span.y - gap);
  };
  if (auto const span = getSpan(position.y, 0); position.x < span.x || position.x > span.y)
    return {};

  auto const & look = GetLook(view);
  TextStyle const style{static_cast<float>(font * fontScale), look.m_capsuleText, 0 /* haloColor */};
  auto const make = [&](std::string const & text)
  { return MakeCapsule(measurer, text, style, look.m_capsule, {0, 0}); };
  double const halfHeight = screen::kWayNameHeight * style.m_fontSize / 2;
  for (double const offset : {screen::kWayNameOffset * size.y, -screen::kWayNameOffset * size.y})
  {
    auto const span = getSpan(position.y + offset, halfHeight + gap);
    double const free = span.y - span.x;
    auto capsule = make(name);
    if (double const over = capsule.m_rect.SizeX() - free; over > 0)
    {
      if (free < kMinNameWidth * style.m_fontSize)
        continue;
      double const width = measurer.Measure(name, style.m_fontSize).x - over;
      capsule = make(FitText(name, style.m_fontSize, static_cast<float>(width), measurer));
    }
    double const half = capsule.m_rect.SizeX() / 2;
    // The cut text may be a rounding wider than asked.
    double const x = half * 2 < free ? std::clamp<double>(position.x, span.x + half, span.y - half) : span.x + free / 2;
    m2::PointF const center(static_cast<float>(x - position.x), static_cast<float>(offset));
    capsule.m_text.m_center = center;
    capsule.m_rect.Offset(center);
    return capsule;
  }
  return {};
}

namespace
{
m2::RectD GetLabelRect(m2::PointD const & center, OtherWayLabel const & label)
{
  return {center - label.m_size / 2, center + label.m_size / 2};
}

// Where the label may stand, the best first.
std::vector<m2::PointD> GetOtherWayLabelPlaces(OtherWayLabel const & label, screen::Screen const & screen,
                                               double panelPx, std::optional<m2::PointD> const & position,
                                               std::vector<m2::RectD> const & taken)
{
  double const step = kOtherWayLabelStepPoints * screen.m_pxPerPoint;
  // Each place along the parts, and whether the label may stand there.
  struct Place
  {
    m2::PointD m_point;
    bool m_isClear = false;
    bool m_isOffLines = false;
  };
  std::vector<Place> places;
  for (auto const & part : label.m_ownParts)
  {
    // Parts are not one stretch.
    places.emplace_back();
    double next = 0;
    double done = 0;
    for (size_t i = 1; i < part.size(); ++i)
    {
      double const length = part[i - 1].Length(part[i]);
      for (; next < done + length; next += step)
      {
        auto & place = places.emplace_back();
        place.m_point = part[i - 1] + (part[i] - part[i - 1]) * ((next - done) / length);
        m2::RectD const rect = GetLabelRect(place.m_point, label);
        // The apps ask it again of what they draw: a pixel for the rounding on the way there.
        place.m_isClear = screen::IsNameShown(m2::Inflate(rect, 1.0, 1.0), screen, panelPx, position) &&
                          IsClear(rect, screen) &&
                          std::ranges::none_of(taken, [&](m2::RectD const & r) { return r.IsIntersect(rect); });
        place.m_isOffLines = place.m_isClear && std::ranges::none_of(label.m_lines, [&](auto const & line)
        {
          for (size_t j = 1; j < line.size(); ++j)
            if (m2::PointD a = line[j - 1], b = line[j]; m2::Intersect(rect, a, b))
              return true;
          return false;
        });
      }
      done += length;
    }
  }

  std::vector<m2::PointD> best;
  for (bool const isOffLines : {true, false})
  {
    auto const isGood = [&](Place const & place) { return place.m_isClear && place.m_isOffLines == isOffLines; };
    size_t longest = 0;
    size_t middle = 0;
    size_t count = 0;
    std::vector<size_t> good;
    for (size_t i = 0; i < places.size(); ++i)
    {
      if (!isGood(places[i]))
      {
        count = 0;
        continue;
      }
      good.push_back(i);
      if (++count > longest)
      {
        longest = count;
        middle = i - (count - 1) / 2;
      }
    }
    std::ranges::stable_sort(good, {}, [&](size_t i) { return i > middle ? i - middle : middle - i; });
    for (size_t const i : good)
      best.push_back(places[i].m_point);
  }
  return best;
}
}  // namespace

std::vector<std::optional<m2::PointD>> PlaceOtherWayLabels(std::vector<OtherWayLabel> const & labels,
                                                           screen::Screen const & screen, double panelPx,
                                                           std::optional<m2::PointD> const & position,
                                                           std::vector<m2::RectD> const & taken)
{
  ASSERT_LESS_OR_EQUAL(labels.size(), 2, ());
  std::vector<std::vector<m2::PointD>> places;
  std::vector<std::optional<m2::PointD>> placed;
  for (auto const & label : labels)
  {
    auto const & best = places.emplace_back(GetOtherWayLabelPlaces(label, screen, panelPx, position, taken));
    placed.push_back(best.empty() ? std::nullopt : std::optional(best.front()));
  }
  if (labels.size() < 2 || places[0].empty() || places[1].empty())
    return placed;

  for (double const gap : {kOtherWayLabelGap * labels[0].m_size.y, 0.0})
  {
    // Both step aside alike.
    for (size_t steps = 0; steps < places[0].size() + places[1].size() - 1; ++steps)
    {
      for (size_t i = steps - std::min(steps, places[1].size() - 1); i <= std::min(steps, places[0].size() - 1); ++i)
      {
        auto const & first = places[0][i];
        auto const & second = places[1][steps - i];
        if (!m2::Inflate(GetLabelRect(first, labels[0]), gap, gap).IsIntersect(GetLabelRect(second, labels[1])))
          return {first, second};
      }
    }
  }
  return {placed[0], std::nullopt};
}

bool PlacesAhead::Update(std::vector<m2::PointD> const & route, uint64_t routeNumber,
                         std::optional<m2::PointD> const & position)
{
  if (route.size() < 2)
  {
    bool const wasPicked = m_route.IsValid() && std::find(m_picked.begin(), m_picked.end(), false) != m_picked.end();
    Reset();
    return wasPicked;
  }
  bool const isNew = !m_route.IsValid() || m_routeNumber != routeNumber;
  if (isNew)
  {
    m_route = routing::FollowedPolyline(route.begin(), route.end());
    m_routeNumber = routeNumber;
    m_position.reset();
    m_isOnRoute = true;
  }
  bool const isStep = position && (!m_position || mercator::DistanceOnEarth(*m_position, *position) >= kStepMeters);
  if (isStep)
  {
    m_position = position;
    ++m_searches;
    // Near the last place first: a route may come back along the same way. Then ahead, and from the start: a stray
    // position may have been taken for the way back beside.
    double const done = m_route.GetDistanceFromStartMeters();
    auto const rect = mercator::RectByCenterXYAndSizeInMeters(*position, kOnRouteMeters);
    bool isFound = m_route.UpdateTrackMatchingProjection({.m_positionRect = rect,
                                                          .m_minProgressM = std::max(done - kProgressBackMeters, 0.0),
                                                          .m_maxProgressM = done + kProgressAheadMeters,
                                                          .m_toleranceM = kStepMeters}) ||
                   m_route.UpdateProjection(rect).IsValid();
    if (!isFound)
    {
      auto const last = m_route.GetCurrentIter();
      m_route.SetCurrentIter(m_route.Begin());
      isFound = m_route.UpdateProjection(rect).IsValid();
      if (!isFound)
        m_route.SetCurrentIter(last);
    }
    m_isOnRoute = isFound || (m_isOnRoute && GetNearest(route, *position).second <= kOffRouteMeters);
  }
  return (isNew || isStep) && Choose() != m_picked;
}

void PlacesAhead::Reset()
{
  m_route = {};
  m_position.reset();
  m_isOnRoute = true;
  m_places.clear();
  m_picked.clear();
}

std::vector<bool> PlacesAhead::Choose() const
{
  if (!m_route.IsValid() || !m_isOnRoute)
    return std::vector<bool>(m_places.size(), true);
  return route_ahead::PickNext(m_route, m_places, kPlacesAhead);
}

std::vector<bool> const & PlacesAhead::Pick(std::vector<route_ahead::Place> && places)
{
  m_places = std::move(places);
  m_picked = Choose();
  return m_picked;
}

bool IsPlaceBadge(OverlayKind kind)
{
  return kind != OverlayKind::Mark && GetLabelForm(kind, true /* isOuting */) == OverlayForm::Badge;
}

std::optional<std::string> FollowedWay::Choose(std::vector<Way> const & ways, std::optional<std::string> const & last)
{
  auto const nearest =
      std::min_element(ways.begin(), ways.end(), [](Way const & l, Way const & r) { return l.m_meters < r.m_meters; });
  if (nearest == ways.end() || nearest->m_meters > kWayMeters)
    return {};
  if (!last)
    return nearest->m_name;
  double const hold = last->empty() ? kHoldNamelessMeters : kHoldMeters;
  bool const holds = std::any_of(ways.begin(), ways.end(), [&](Way const & way)
  { return way.m_name == *last && way.m_meters <= nearest->m_meters + hold; });
  return holds ? last : nearest->m_name;
}

void FollowedWay::Update(DataSource & dataSource, m2::PointD const & position, std::vector<m2::PointD> const & route,
                         uint64_t routeNumber, int8_t lang)
{
  if (m_position && m_routeNumber == routeNumber && mercator::DistanceOnEarth(*m_position, position) < kStepMeters)
    return;
  m_position = position;
  m_routeNumber = routeNumber;

  m2::PointD point = position;
  m_isOnRoute = false;
  if (!route.empty())
  {
    if (auto const [onRoute, meters] = GetNearest(route, position); meters <= kOnRouteMeters)
    {
      point = onRoute;
      m_isOnRoute = true;
    }
  }

  std::vector<Way> ways;
  dataSource.ForEachInRect([&](FeatureType & feature)
  {
    if (feature.GetGeomType() != feature::GeomType::Line)
      return;
    if (!IsNamedWay(feature::TypesHolder(feature)))
      return;
    std::vector<m2::PointD> line;
    feature.ForEachPoint([&](m2::PointD const & p) { line.push_back(p); }, FeatureType::BEST_GEOMETRY);
    if (double const meters = GetNearest(line, point).second; meters <= kWayMeters)
      ways.push_back({GetWayName(feature, lang), meters});
  }, mercator::RectByCenterXYAndSizeInMeters(point, kWayMeters), scales::GetUpperScale());

  m_name = Choose(ways, m_name);
}

void FollowedWay::Reset()
{
  m_name.reset();
  m_position.reset();
  m_isOnRoute = false;
}
}  // namespace wearable
