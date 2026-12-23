#include "wearable/map_labels.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/road_shields_parser.hpp"
#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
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
// The way is looked for again after this much of moving.
double constexpr kStepMeters = 3;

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

std::string GetWayName(FeatureType & way, int8_t lang)
{
  feature::NameParamsOut names;
  way.GetReadableName(false /* allowTranslit */, lang, names);
  if (!names.primary.empty())
    return std::string(names.primary);
  auto const numbers = ftypes::GetRoadShieldsNames(way);
  return numbers.empty() ? std::string() : numbers.front();
}
}  // namespace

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

AheadKind GetBadgeSymbol(OverlayKind kind)
{
  switch (kind)
  {
  case OverlayKind::Water: return AheadKind::Water;
  case OverlayKind::Toilets: return AheadKind::Toilets;
  case OverlayKind::Shelter: return AheadKind::Shelter;
  case OverlayKind::Mark: return AheadKind::Mark;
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
  for (auto & overlay : overlays)
  {
    overlay.m_form = *GetLabelForm(overlay.m_kind, true /* isOuting */);
    if (overlay.m_form == OverlayForm::Plain)
      continue;
    bool const isCapsule = overlay.m_form == OverlayForm::Capsule;
    overlay.m_fillColor = isCapsule ? style.m_look.m_capsule : style.m_look.m_badge;
    overlay.m_textStyle = {style.m_fontSize, isCapsule ? style.m_look.m_capsuleText : style.m_look.m_badgeSymbol,
                           0 /* haloColor */};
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

PlacedCapsule MakeWayCapsule(std::string const & name, m2::PointF const & center, OutingStyle const & style,
                             TextMeasurer const & measurer)
{
  TextStyle const text{style.m_fontSize, style.m_look.m_capsuleText, 0 /* haloColor */};
  return MakeCapsule(measurer, FitText(name, style.m_fontSize, style.m_maxCapsuleWidthPx, measurer), text,
                     style.m_look.m_capsule, center);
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

bool FollowedWay::Update(DataSource & dataSource, m2::PointD const & position, std::vector<m2::PointD> const & route,
                         int8_t lang)
{
  if (m_position && mercator::DistanceOnEarth(*m_position, position) < kStepMeters)
    return false;
  m_position = position;

  m2::PointD point = position;
  if (!route.empty())
    if (auto const [onRoute, meters] = GetNearest(route, position); meters <= kOnRouteMeters)
      point = onRoute;

  auto const & isWay = ftypes::IsWayChecker::Instance();
  auto const & isSidewalk = IsSidewalkChecker::Instance();
  std::vector<Way> ways;
  dataSource.ForEachInRect([&](FeatureType & feature)
  {
    if (feature.GetGeomType() != feature::GeomType::Line)
      return;
    feature::TypesHolder const types(feature);
    if (!isWay(types) || isSidewalk(types))
      return;
    std::vector<m2::PointD> line;
    feature.ForEachPoint([&](m2::PointD const & p) { line.push_back(p); }, FeatureType::BEST_GEOMETRY);
    if (double const meters = GetNearest(line, point).second; meters <= kWayMeters)
      ways.push_back({GetWayName(feature, lang), meters});
  }, mercator::RectByCenterXYAndSizeInMeters(point, kWayMeters), scales::GetUpperScale());

  std::string const before = GetName();
  m_name = Choose(ways, m_name);
  return GetName() != before;
}

bool FollowedWay::Reset()
{
  bool const changed = !GetName().empty();
  m_name.reset();
  m_position.reset();
  return changed;
}
}  // namespace wearable
