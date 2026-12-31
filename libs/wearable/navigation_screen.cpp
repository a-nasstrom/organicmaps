#include "wearable/navigation_screen.hpp"

#include "wearable/tilt.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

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

bool IsTurnNear(double metersToTurn)
{
  return metersToTurn >= 0 && metersToTurn < kNearTurnMeters;
}

bool MayTellPassing(PassingInput const & input)
{
  if (input.m_isTapped || input.m_isNoticeShown || input.m_isRouteLost || input.m_isTurnPanelDue)
    return false;
  double const roomMeters = input.m_isBicycle ? kPassingRoomBicycleMeters : kPassingRoomWalkMeters;
  return input.m_metersToTurn < 0 || input.m_metersToTurn > GetCloseTurnMeters(input.m_isBicycle) + roomMeters;
}

double GetTapDelay(TapRank asked, TapRank playing, double playingSecondsLeft)
{
  return playingSecondsLeft <= 0 || asked < playing ? 0 : playingSecondsLeft + kTapGapSeconds;
}

bool MayMapTapOpenCard(bool isOnOuting)
{
  return !isOnOuting;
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

// The square inside the circle of a round screen, the screen otherwise, less the inset.
m2::RectD Inner(Screen const & screen, double inset)
{
  m2::RectD const & r = screen.m_rect;
  if (!screen.m_isRound)
    return MakeRect(r.minX() + inset, r.minY() + inset, r.maxX() - inset, r.maxY() - inset);
  m2::PointD const center = r.Center();
  double const half = (std::min(r.SizeX(), r.SizeY()) / 2 - inset) / std::sqrt(2.0);
  return MakeRect(center.x - half, center.y - half, center.x + half, center.y + half);
}

double Margin(Screen const & screen)
{
  return kMarkMarginPoints * screen.m_pxPerPoint;
}

// Where a mark may be: inside the screen's inner area, its margin kept.
m2::RectD Allowed(Screen const & screen)
{
  return Inner(screen, Margin(screen));
}

// The controls as what a mark keeps off: their part inside the inner area (a rim button's part on the rim does not
// count), grown by the margin. A control of no size is none.
std::vector<m2::RectD> Obstacles(Screen const & screen)
{
  m2::RectD const inner = Inner(screen, 0);
  double const margin = Margin(screen);
  std::vector<m2::RectD> obstacles;
  for (auto control : screen.m_controls)
  {
    if (Area(control) == 0 || !control.Intersect(inner) || Area(control) == 0)
      continue;
    control.Inflate(margin, margin);
    obstacles.push_back(control);
  }
  return obstacles;
}

bool Overlaps(m2::RectD const & a, m2::RectD const & b)
{
  return a.minX() < b.maxX() && b.minX() < a.maxX() && a.minY() < b.maxY() && b.minY() < a.maxY();
}

// On an edge is clear of a control and inside the screen, whatever the rounding of the coordinates.
double constexpr kEpsPx = 1e-6;

bool IsStrictlyInside(m2::PointD const & p, m2::RectD const & r)
{
  return r.minX() + kEpsPx < p.x && p.x < r.maxX() - kEpsPx && r.minY() + kEpsPx < p.y && p.y < r.maxY() - kEpsPx;
}

bool IsClear(m2::PointD const & point, m2::RectD const & allowed, std::vector<m2::RectD> const & obstacles)
{
  if (!m2::Inflate(allowed, kEpsPx, kEpsPx).IsPointInside(point))
    return false;
  for (auto const & o : obstacles)
    if (IsStrictlyInside(point, o))
      return false;
  return true;
}

// The largest rectangle of the allowed area that overlaps no obstacle: its sides lie on the obstacles' and the area's
// edges, so these are all tried (a few controls: some tens of thousands of rectangles at most). Of two as large, the
// one nearer the middle.
m2::RectD LargestEmpty(m2::RectD const & allowed, std::vector<m2::RectD> const & grown)
{
  if (Area(allowed) == 0)
    return allowed;
  std::vector<m2::RectD> obstacles;
  for (auto o : grown)
    if (o.Intersect(allowed) && Area(o) > 0)
      obstacles.push_back(o);
  std::vector<double> xs = {allowed.minX(), allowed.maxX()};
  std::vector<double> ys = {allowed.minY(), allowed.maxY()};
  for (auto const & o : obstacles)
  {
    xs.insert(xs.end(), {o.minX(), o.maxX()});
    ys.insert(ys.end(), {o.minY(), o.maxY()});
  }
  for (auto * v : {&xs, &ys})
  {
    std::sort(v->begin(), v->end());
    v->erase(std::unique(v->begin(), v->end()), v->end());
  }
  m2::PointD const middle = allowed.Center();
  m2::RectD best;
  for (size_t x1 = 0; x1 < xs.size(); ++x1)
  {
    for (size_t x2 = x1 + 1; x2 < xs.size(); ++x2)
    {
      for (size_t y1 = 0; y1 < ys.size(); ++y1)
      {
        for (size_t y2 = y1 + 1; y2 < ys.size(); ++y2)
        {
          m2::RectD const r(xs[x1], ys[y1], xs[x2], ys[y2]);
          double const area = Area(r);
          if (area < Area(best) || (area == Area(best) && r.Center().Length(middle) >= best.Center().Length(middle)))
            continue;
          if (std::none_of(obstacles.begin(), obstacles.end(), [&](auto const & o) { return Overlaps(r, o); }))
            best = r;
        }
      }
    }
  }
  return best;
}

// The offsets from the middle to try, by how far: the middle first.
std::vector<double> Offsets(double slack)
{
  int constexpr kSteps = 4;
  std::vector<double> offsets = {0};
  for (int i = 1; i <= kSteps; ++i)
    offsets.insert(offsets.end(), {slack * i / kSteps, -slack * i / kSteps});
  return offsets;
}
}  // namespace

bool FollowsControls(double secondsSinceFit, double secondsSinceShown)
{
  return secondsSinceFit >= 0 && secondsSinceFit < kControlsSettleSeconds && secondsSinceShown < kControlsMaxSeconds;
}

m2::RectD GetFreeArea(Screen const & screen)
{
  return LargestEmpty(Allowed(screen), Obstacles(screen));
}

bool IsClear(m2::PointD const & point, Screen const & screen)
{
  return IsClear(point, Allowed(screen), Obstacles(screen));
}

bool IsClear(m2::RectD const & rect, Screen const & screen)
{
  if (!screen.m_rect.IsRectInside(rect) ||
      std::ranges::any_of(screen.m_controls, [&](m2::RectD const & control) { return Overlaps(rect, control); }))
    return false;
  if (!screen.m_isRound)
    return true;
  // Its corner farthest from the middle.
  m2::PointD const center = screen.m_rect.Center();
  double const dx = std::max(rect.maxX() - center.x, center.x - rect.minX());
  double const dy = std::max(rect.maxY() - center.y, center.y - rect.minY());
  return std::hypot(dx, dy) <= std::min(screen.m_rect.SizeX(), screen.m_rect.SizeY()) / 2;
}

Camera FitOnScreen(ms::LatLon const & southWest, ms::LatLon const & northEast, std::vector<ms::LatLon> const & marks,
                   Screen const & screen, m2::RectD const & freeArea, double tileSizePx, double minZoom,
                   std::function<double(double zoom)> const & getTilt)
{
  m2::RectD rect(mercator::FromLatLon(southWest), mercator::FromLatLon(northEast));
  std::vector<m2::PointD> markPoints;
  for (auto const & mark : marks)
  {
    markPoints.push_back(mercator::FromLatLon(mark));
    rect.Add(markPoints.back());
  }
  m2::PointD const middle = rect.Center();
  m2::PointD const screenMiddle = screen.m_rect.Center();
  m2::RectD const allowed = Allowed(screen);
  auto const obstacles = Obstacles(screen);

  auto const zoomFor = [&](m2::RectD const & area)
  {
    double zoom = kFitMaxZoom;
    if (rect.SizeX() > 0)
      zoom = std::min(zoom, std::log2(area.SizeX() * mercator::Bounds::kRangeX / (tileSizePx * rect.SizeX())));
    if (rect.SizeY() > 0)
      zoom = std::min(zoom, std::log2(area.SizeY() * mercator::Bounds::kRangeX / (tileSizePx * rect.SizeY())));
    return std::max(zoom, minZoom);
  };
  // The area's middle at the point of the screen: the camera, at the screen's middle, that far from it (the screen's
  // y goes down, mercator's up).
  auto const camera = [&](m2::PointD const & at, double zoom)
  {
    double const pxPerUnit = tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
    m2::PointD const center(middle.x + (screenMiddle.x - at.x) / pxPerUnit,
                            middle.y + (at.y - screenMiddle.y) / pxPerUnit);
    return Camera{mercator::ToLatLon(center), zoom};
  };

  if (Area(allowed) == 0)
    return camera(screenMiddle, zoomFor(screen.m_rect));
  m2::RectD const free = Area(freeArea) > 0 ? freeArea : allowed;
  double const freeZoom = zoomFor(free);

  // The same leaned back, smaller by some steps until all of it is seen as on the flat map.
  auto const leaned = [&](m2::PointD const & at, double flatZoom)
  {
    for (double zoom = flatZoom; getTilt && zoom >= minZoom; zoom -= kFitZoomStep)
    {
      Tilt const tilt = MakeTilt(getTilt(zoom), screen.m_rect.SizeY());
      if (tilt.IsFlat())
        return camera(at, zoom);
      double const pxPerUnit = tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
      m2::PointD const ground = tilt.Unproject(at - screenMiddle);
      auto const project = [&](m2::PointD const & p)
      {
        m2::PointD const offset((p.x - middle.x) * pxPerUnit, (middle.y - p.y) * pxPerUnit);
        return screenMiddle + tilt.Project(ground + offset);
      };
      m2::RectD const whole = m2::Inflate(marks.empty() ? free : allowed, kEpsPx, kEpsPx);
      m2::PointD const corners[] = {rect.LeftTop(), rect.RightTop(), rect.LeftBottom(), rect.RightBottom()};
      if (std::ranges::all_of(corners, [&](auto const & p) { return whole.IsPointInside(project(p)); }) &&
          std::ranges::all_of(markPoints, [&](auto const & p) { return IsClear(project(p), allowed, obstacles); }))
        return camera(screenMiddle + ground, zoom);
    }
    return camera(at, flatZoom);
  };

  if (marks.empty())
    return leaned(free.Center(), freeZoom);
  // From the largest zoom down to the free area's: the first at which the area, moved within the screen, has its
  // marks clear; nearest the middle.
  for (double zoom = zoomFor(allowed); zoom > freeZoom; zoom -= kFitZoomStep)
  {
    double const pxPerUnit = tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
    double const slackX = std::max(0.0, (allowed.SizeX() - rect.SizeX() * pxPerUnit) / 2);
    double const slackY = std::max(0.0, (allowed.SizeY() - rect.SizeY() * pxPerUnit) / 2);
    std::vector<m2::PointD> ats;
    for (double const dx : Offsets(slackX))
      for (double const dy : Offsets(slackY))
        ats.emplace_back(allowed.Center().x + dx, allowed.Center().y + dy);
    std::stable_sort(ats.begin(), ats.end(), [&](auto const & a, auto const & b)
    { return a.Length(allowed.Center()) < b.Length(allowed.Center()); });
    for (auto const & at : ats)
    {
      bool const isClear = std::all_of(markPoints.begin(), markPoints.end(), [&](m2::PointD const & m)
      {
        m2::PointD const p(at.x + (m.x - middle.x) * pxPerUnit, at.y - (m.y - middle.y) * pxPerUnit);
        return IsClear(p, allowed, obstacles);
      });
      if (isClear)
        return leaned(at, zoom);
    }
  }
  // The whole area within the free one: its marks clear too.
  return leaned(free.Center(), freeZoom);
}

m2::PointD GetMoveClear(m2::PointD const & point, Screen const & screen, m2::RectD const & freeArea)
{
  m2::RectD const allowed = Allowed(screen);
  if (IsClear(point, allowed, Obstacles(screen)))
    return m2::PointD::Zero();
  return (Area(freeArea) > 0 ? freeArea.Center() : allowed.Center()) - point;
}

m2::PointD GetLeastMoveClear(m2::PointD const & point, Screen const & screen)
{
  m2::RectD const allowed = Allowed(screen);
  auto const obstacles = Obstacles(screen);
  // The nearest clear point is right across, or on an edge of what is in the way.
  std::vector<double> xs = {std::clamp(point.x, allowed.minX(), allowed.maxX())};
  std::vector<double> ys = {std::clamp(point.y, allowed.minY(), allowed.maxY())};
  for (auto const & o : obstacles)
  {
    xs.insert(xs.end(), {o.minX(), o.maxX()});
    ys.insert(ys.end(), {o.minY(), o.maxY()});
  }
  std::optional<m2::PointD> best;
  for (double const x : xs)
  {
    for (double const y : ys)
    {
      m2::PointD const candidate(x, y);
      if (IsClear(candidate, allowed, obstacles) &&
          (!best || candidate.SquaredLength(point) < best->SquaredLength(point)))
        best = candidate;
    }
  }
  return best ? *best - point : m2::PointD::Zero();
}

std::optional<ZoomDial> GetZoomDial(Screen const & others, m2::PointD const & beside, double targetPx, double circlePx,
                                    std::optional<m2::PointD> const & position)
{
  m2::RectD const & r = others.m_rect;
  m2::PointD const middle = r.Center();
  double const gap = kZoomButtonsGapPoints * others.m_pxPerPoint;
  // From the screen's edge to the middle of a target, and of what is drawn in it.
  double const targetInset = targetPx / 2;
  double const circleInset = circlePx / 2 + gap;

  // The nth after "my position".
  auto const next = [&](int n) -> RoundButton
  {
    if (!others.m_isRound)
    {
      m2::PointD const target(beside.x, beside.y + n * targetPx);
      return {target, {r.maxX() - circleInset, target.y}};
    }
    double const radius = std::min(r.SizeX(), r.SizeY()) / 2;
    double const step = 2 * std::asin(targetPx / 2 / (radius - targetInset));
    // Clockwise from 12 o'clock.
    double const angle = std::atan2(beside.x - middle.x, middle.y - beside.y) + n * step;
    m2::PointD const outward(std::sin(angle), -std::cos(angle));
    return {middle + outward * (radius - targetInset), middle + outward * (radius - circleInset)};
  };
  auto const leftOf = [&](RoundButton const & button) -> RoundButton
  {
    m2::PointD const shift(-targetPx, 0);
    return {button.m_target + shift, button.m_circle + shift};
  };
  auto const hasRoom = [&](RoundButton const & button)
  {
    m2::PointD const half(targetPx / 2, targetPx / 2);
    // Pixels are rounded.
    if (!m2::Inflate(r, 1.0, 1.0).IsRectInside(m2::RectD(button.m_target - half, button.m_target + half)))
      return false;
    double const reach = circlePx / 2;
    if (position && position->Length(button.m_circle) < reach + kOwnMarkPoints * others.m_pxPerPoint)
      return false;
    m2::RectD const circle(button.m_circle - m2::PointD(reach, reach), button.m_circle + m2::PointD(reach, reach));
    return std::none_of(others.m_controls.begin(), others.m_controls.end(), [&](m2::RectD const & control)
    { return Area(control) > 0 && Overlaps(m2::Inflate(control, gap, gap), circle); });
  };

  RoundButton const main = next(1), in = next(2);
  if (!hasRoom(main) || !hasRoom(in))
    return {};
  for (auto const & out : {next(3), leftOf(in), leftOf(main)})
    if (hasRoom(out))
      return ZoomDial{main, in, out};
  return {};
}

bool MayAutoZoom(double secondsSinceZoom)
{
  return secondsSinceZoom >= kAutoZoomWaitSeconds;
}

m2::PointD GetFreeSpan(m2::PointD const & sizePx, bool isRound, double panelPx, double top, double bottom)
{
  m2::PointD const middle = sizePx / 2;
  double const far = std::max(std::abs(top - middle.y), std::abs(bottom - middle.y)) / middle.y;
  if (far >= 1)
    return {middle.x, middle.x - 1};
  double const reach = isRound ? middle.x * std::sqrt(1 - far * far) : middle.x;
  return {std::max(panelPx, middle.x - reach), middle.x + reach};
}

bool IsNameWhole(m2::PointD const & sizePx, bool isRound, double panelPx, double clockPx, m2::RectD const & capsule)
{
  double const gap = kWayNameGap * kWayNameFont * sizePx.y;
  if (capsule.minY() < clockPx + gap)
    return false;
  auto const span = GetFreeSpan(sizePx, isRound, panelPx, capsule.minY() - gap, capsule.maxY() + gap);
  return capsule.minX() >= span.x + gap && capsule.maxX() <= span.y - gap;
}

bool IsNameClearOf(m2::PointD const & position, double radiusPx, m2::RectD const & capsule)
{
  m2::PointD const nearest(std::clamp(position.x, capsule.minX(), capsule.maxX()),
                           std::clamp(position.y, capsule.minY(), capsule.maxY()));
  return position.SquaredLength(nearest) >= radiusPx * radiusPx;
}

bool IsNameShown(m2::RectD const & capsule, Screen const & screen, double panelPx,
                 std::optional<m2::PointD> const & position)
{
  m2::PointD const size(screen.m_rect.SizeX(), screen.m_rect.SizeY());
  double clockPx = 0;
  for (auto const & control : screen.m_controls)
    if (control.minY() <= 0 && control.SizeX() >= size.x)
      clockPx = std::max(clockPx, control.maxY());
  return IsNameWhole(size, screen.m_isRound, panelPx, clockPx, capsule) &&
         (!position || IsNameClearOf(*position, kPositionReachPoints * screen.m_pxPerPoint, capsule));
}

bool IsPositionLow(bool isOuting, bool isFollowing, bool isMapTurned)
{
  return isOuting && isFollowing && isMapTurned;
}

m2::PointD GetFollowedAnchor(m2::PointD const & sizePx, bool isRound, double panelWidth, bool isLow, bool isOverCard)
{
  ASSERT_GREATER_OR_EQUAL(panelWidth, 0, ());
  ASSERT_LESS(panelWidth, 1, ());
  // On whole pixels from the screen's middle: between them the tiles of a north-up map are drawn soft.
  auto const at = [&sizePx](double across, double down) -> m2::PointD
  {
    return {0.5 + std::round((across - 0.5) * sizePx.x) / sizePx.x,
            0.5 + std::floor((down - 0.5) * sizePx.y) / sizePx.y};
  };
  double const across = 0.5 + panelWidth / 2;
  if (isOverCard)
    return at(across, kOverCardHeight);
  if (!isLow)
    return at(across, 0.5);
  if (!isRound)
    return at(across, kAheadHeight);
  // The lowest height at which the rim still leaves the name its room: GetFreeSpan the other way round.
  double const font = kWayNameFont * sizePx.y;
  double const room = (kWayNameRoom + 2 * kWayNameGap) * font / sizePx.x;
  double const reach = std::max(room / 2, room + panelWidth - 0.5);
  double const bottom = 0.5 + std::sqrt(std::max(0.25 - reach * reach, 0.0));
  double const name = bottom - (kWayNameGap + kWayNameHeight / 2) * kWayNameFont;
  return at(across, std::clamp(name - kWayNameOffset, 0.5, kAheadHeight));
}

double GetAskedZoom(double zoom, AskedView const & view, double secondsSinceZoom,
                    std::function<double(double zoom)> const & getTilt)
{
  if (!MayAutoZoom(secondsSinceZoom))
    return zoom;
  m2::PointD const & size = view.m_sizePx;
  auto const anchor =
      GetFollowedAnchor(size, view.m_isRound, view.m_panelWidth, false /* isLow */, true /* isOverCard */);
  m2::PointD const position(anchor.x * size.x, anchor.y * size.y);
  m2::PointD const way = mercator::FromLatLon(view.m_stop) - mercator::FromLatLon(view.m_position);
  // On the flat map turned as shown, y down.
  double const heading = math::DegToRad(view.m_heading);
  m2::PointD const turned(way.x * std::cos(heading) - way.y * std::sin(heading),
                          -way.x * std::sin(heading) - way.y * std::cos(heading));
  auto const isSeen = [&](double z, double spare)
  {
    Tilt const tilt = MakeTilt(getTilt ? getTilt(z) : 0, size.y);
    double const pxPerUnit = view.m_tileSizePx * std::exp2(z) / mercator::Bounds::kRangeX;
    m2::PointD const stop = position + tilt.Project(turned * (pxPerUnit * (1 + spare)));
    return stop.x > view.m_panelWidth * size.x && stop.x < size.x && stop.y > 0 && stop.y < view.m_cardTopPx &&
           (!view.m_isRound || stop.Length(size / 2) < size.x / 2);
  };
  double const last = zoom - kAskedZoomLevels;
  for (double z = zoom; z >= last; z -= kAutoZoomStep)
    if (isSeen(z, kAskedSpare))
      return z;
  return isSeen(last, kAskedLeastSpare) ? last : zoom;
}

double GetGuidedZoom(bool isBicycle, double speedMps)
{
  double const closest = isBicycle ? kGuidedZoomBicycle : kGuidedZoomWalk;
  double const doublings = std::log2(std::max(speedMps, kGuidedZoomBaseMps) / kGuidedZoomBaseMps);
  return std::max(closest - doublings, kGuidedZoomMin);
}

double GetAutoZoom(double zoom, bool isBicycle, double speedMps, double secondsSinceZoom)
{
  if (speedMps < 0 || !MayAutoZoom(secondsSinceZoom))
    return zoom;
  double const target = GetGuidedZoom(isBicycle, speedMps);
  if (std::abs(target - zoom) < kAutoZoomStep)
    return zoom;
  return std::round(target / kAutoZoomStep) * kAutoZoomStep;
}

double GlideZoom(double shown, double target, double seconds)
{
  double constexpr kSmoothingSeconds = 0.07;
  // A pixel at the edge of the largest screen.
  double constexpr kDoneLevels = 0.005;
  double const left = (shown - target) * std::exp(-seconds / kSmoothingSeconds);
  return std::abs(left) < kDoneLevels ? target : target + left;
}

double GetFrameZoom(double shown, double target, std::optional<double> const & last)
{
  double constexpr kMaxAhead = 1;
  if (target >= shown)
    return shown;
  // Not one gone to before, farther out than the target.
  bool const isAhead = last && *last >= target && *last < shown;
  if (isAhead && (*last == target || shown - *last > kMaxAhead / 2))
    return *last;
  return std::max(target, shown - kMaxAhead);
}

double GetDoubleTapZoom(double zoom, bool isRouteWhole)
{
  if (isRouteWhole)
    return std::max(kDoubleTapCloseZoom, zoom + 1);
  return zoom >= (kDoubleTapCloseZoom + kDoubleTapOverviewZoom) / 2 ? kDoubleTapOverviewZoom : kDoubleTapCloseZoom;
}
}  // namespace wearable::screen
