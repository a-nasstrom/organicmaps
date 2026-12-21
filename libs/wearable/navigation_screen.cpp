#include "wearable/navigation_screen.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>

namespace wearable::screen
{
double GetCloseTurnMeters(bool isBicycle)
{
  return isBicycle ? kCloseTurnBicycleMeters : kCloseTurnWalkMeters;
}

bool IsTurnPanelDue(double metersToTurn, bool isBicycle, double secondsSinceTold)
{
  if (secondsSinceTold >= 0 && secondsSinceTold < kTurnToldSeconds)
    return true;
  return metersToTurn <= GetCloseTurnMeters(isBicycle);
}

bool MayNoticeOverTurn(double metersToTurn)
{
  return metersToTurn < 0 || metersToTurn > kNoticeTurnMeters;
}

namespace
{
double Area(m2::RectD const & r)
{
  return r.IsEmptyInterior() ? 0 : r.SizeX() * r.SizeY();
}

// Empty when its sides cross.
m2::RectD MakeRect(double left, double top, double right, double bottom)
{
  return left < right && top < bottom ? m2::RectD(left, top, right, bottom) : m2::RectD();
}

}  // namespace

m2::RectD GetFreeArea(m2::RectD const & screen, bool isRound, std::vector<m2::RectD> const & controls,
                      double pxPerPoint)
{
  double const margin = kMarkMarginPoints * pxPerPoint;
  // A round screen from the square inside its circle: the buttons along the rim then cut little of it.
  m2::PointD const center = screen.Center();
  double const half = isRound ? (std::min(screen.SizeX(), screen.SizeY()) / 2 - margin) / std::sqrt(2.0) : 0;
  m2::RectD free = isRound ? MakeRect(center.x - half, center.y - half, center.x + half, center.y + half)
                           : MakeRect(screen.minX() + margin, screen.minY() + margin, screen.maxX() - margin,
                                      screen.maxY() - margin);
  if (Area(free) == 0)
    return m2::RectD(center, center);
  // The large ones first: a bar along an edge takes that edge, a button beside it then cuts what is left.
  std::vector<m2::RectD> sorted = controls;
  std::sort(sorted.begin(), sorted.end(), [](auto const & a, auto const & b) { return Area(a) > Area(b); });
  for (auto control : sorted)
  {
    control.Inflate(margin, margin);
    // Clipped to what is left, so that each side cut away lies within it.
    if (!control.Intersect(free) || Area(control) == 0)
      continue;
    m2::RectD best;
    for (auto const & candidate : {MakeRect(free.minX(), control.maxY(), free.maxX(), free.maxY()),
                                   MakeRect(free.minX(), free.minY(), free.maxX(), control.minY()),
                                   MakeRect(control.maxX(), free.minY(), free.maxX(), free.maxY()),
                                   MakeRect(free.minX(), free.minY(), control.minX(), free.maxY())})
      if (Area(candidate) > Area(best))
        best = candidate;
    // A control over the whole of it leaves it as it is: better a mark under a button than none shown.
    if (Area(best) > 0)
      free = best;
  }
  return free;
}

Camera FitIntoFreeArea(ms::LatLon const & southWest, ms::LatLon const & northEast, m2::RectD const & freeArea,
                       m2::RectD const & screen, double tileSizePx)
{
  m2::RectD const rect(mercator::FromLatLon(southWest), mercator::FromLatLon(northEast));
  m2::RectD const & free = Area(freeArea) > 0 ? freeArea : screen;
  double zoom = kFitMaxZoom;
  if (rect.SizeX() > 0)
    zoom = std::min(zoom, std::log2(free.SizeX() * mercator::Bounds::kRangeX / (tileSizePx * rect.SizeX())));
  if (rect.SizeY() > 0)
    zoom = std::min(zoom, std::log2(free.SizeY() * mercator::Bounds::kRangeX / (tileSizePx * rect.SizeY())));
  zoom = std::max(zoom, 0.0);
  double const pxPerUnit = tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
  // The area's middle at the free area's middle: the screen's middle, where the camera is, that far from it (the
  // screen's y goes down, mercator's up).
  m2::PointD const middle = rect.Center();
  m2::PointD const center(middle.x + (screen.Center().x - free.Center().x) / pxPerUnit,
                          middle.y + (free.Center().y - screen.Center().y) / pxPerUnit);
  return {mercator::ToLatLon(center), zoom};
}

m2::PointD GetMoveIntoFreeArea(m2::PointD const & point, m2::RectD const & freeArea)
{
  if (freeArea.IsPointInside(point))
    return m2::PointD::Zero();
  return freeArea.Center() - point;
}
}  // namespace wearable::screen
