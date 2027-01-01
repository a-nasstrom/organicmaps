#include "wearable/route_draft.hpp"

#include "wearable/pick_point.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_composition.hpp"
#include "wearable/side_panel.hpp"

#include "platform/distance.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace wearable
{
namespace
{
std::string GetLetter(size_t index)
{
  return GetStopLetter(index, false /* isStartMarked */);
}

std::string Format(double meters)
{
  return platform::Distance::CreateFormatted(meters).ToString();
}
}  // namespace

RouteDraft::RouteDraft(Point const & start) : m_points({start}) {}

bool RouteDraft::SetUser(m2::PointD const & user)
{
  if (m_user)
  {
    if (mercator::DistanceOnEarth(*m_user, user) <= RouteBuilder::kApproachMeters)
      return false;
    // Faster than it is found, it would never be.
    auto const way = GetShownWay();
    if (way.m_first != 0 && !GetLeg(way.m_points[0], way.m_points[1]).m_leg)
      return false;
  }
  m_user = user;
  m_canLocate = true;
  UpdateLegs();
  return true;
}

void RouteDraft::SetCanLocate(bool canLocate)
{
  m_canLocate = canLocate;
  if (!canLocate)
  {
    m_user.reset();
    StopWaiting();
  }
  UpdateLegs();
}

void RouteDraft::SetStartsAtUser(bool startsAtUser)
{
  m_startsAtUser = startsAtUser;
  m_chosen.reset();
  StopWaiting();
  UpdateLegs();
}

void RouteDraft::Tap(m2::PointD const & finger, double radius, Point const & target)
{
  StopWaiting();
  if (!m_pin)
  {
    auto const nearest = std::ranges::min_element(
        m_points, {}, [&finger](Point const & point) { return point.m_point.SquaredLength(finger); });
    if (nearest != m_points.end() && nearest->m_point.Length(finger) <= radius)
    {
      auto const index = static_cast<size_t>(nearest - m_points.begin());
      m_chosen = m_chosen == index ? std::nullopt : std::optional(index);
      return;
    }
  }
  Put(target);
}

void RouteDraft::Put(Point const & target)
{
  if (!CanPut())
    return;
  size_t const index = m_pin ? m_pin->m_index : m_chosen.value_or(m_points.size());
  m_chosen.reset();
  StopWaiting();
  m_pin = {index, target};
  UpdateLegs();
}

void RouteDraft::Accept()
{
  if (!m_pin)
    return;
  if (m_pin->m_index == m_points.size())
    m_points.push_back(std::move(m_pin->m_point));
  else
    m_points[m_pin->m_index] = std::move(m_pin->m_point);
  m_pin.reset();
  UpdateLegs();
}

void RouteDraft::Remove()
{
  if (!m_chosen)
    return;
  m_points.erase(m_points.begin() + static_cast<ptrdiff_t>(*m_chosen));
  m_chosen.reset();
  UpdateLegs();
}

RouteDraft::Cross RouteDraft::GetCross() const
{
  if (m_pin || m_chosen || IsWaiting())
    return Cross::Back;
  return m_points.size() > 1 ? Cross::Ask : Cross::End;
}

void RouteDraft::Back()
{
  StopWaiting();
  m_pin.reset();
  m_chosen.reset();
  UpdateLegs();
}

std::vector<RouteDraft::Point> RouteDraft::GetRoute(bool isRound) const
{
  auto points = m_points;
  if (isRound && !points.empty())
    points.push_back(points.front());
  return points;
}

void RouteDraft::WaitForUser(bool isRound)
{
  // Of "back here" the first point is still chosen.
  m_pin.reset();
  m_chosen.reset();
  m_awaitedRound = isRound;
  UpdateLegs();
}

std::optional<bool> RouteDraft::TakeAwaited()
{
  if (!m_user)
    return {};
  return std::exchange(m_awaitedRound, {});
}

RoutePoints RouteDraft::MakeRoute(bool isRound, bool isFromFirstPoint)
{
  StopWaiting();
  m_isMadeWithoutUser = isFromFirstPoint && StartsAtUser();
  RoutePoints route;
  route.m_stops = GetRoute(isRound);
  if (route.m_stops.empty())
    return route;
  route.m_finish = std::move(route.m_stops.back());
  route.m_stops.pop_back();
  if ((isFromFirstPoint || !StartsAtUser()) && !route.m_stops.empty())
  {
    route.m_start = std::move(route.m_stops.front());
    route.m_stops.erase(route.m_stops.begin());
  }
  return route;
}

void RouteDraft::SetRoute(RoutePoints const & route)
{
  StopWaiting();
  auto points = route.m_stops;
  if (route.m_start)
    points.insert(points.begin(), *route.m_start);
  if (route.m_finish)
    points.push_back(*route.m_finish);

  auto const isSame = [](Point const & a, Point const & b)
  { return a.m_point.EqualDxDy(b.m_point, mercator::kPointEqualityEps); };
  // One of the points at its start for want of a position is not the user's choice, another place is.
  bool const startsAtUser =
      !route.m_start ||
      (m_isMadeWithoutUser && std::ranges::any_of(m_points, [&](auto const & p) { return isSame(p, *route.m_start); }));
  if (startsAtUser == StartsAtUser() &&
      (std::ranges::equal(points, GetRoute(false), isSame) || std::ranges::equal(points, GetRoute(true), isSame)))
    return;

  // The legs are known by the very points, and the platforms' coordinates are not quite the same.
  for (auto & point : points)
  {
    auto const known = std::ranges::find_if(m_points, [&](Point const & other) { return isSame(point, other); });
    if (known != m_points.end())
      point = *known;
  }
  m_points = std::move(points);
  m_pin.reset();
  m_chosen.reset();
  // Without the location access it starts at the first point whatever is chosen.
  if (startsAtUser != StartsAtUser())
    m_startsAtUser = startsAtUser;
  UpdateLegs();
}

std::vector<RouteDraft::Mark> RouteDraft::GetMarks() const
{
  std::vector<Mark> marks;
  for (size_t i = 0; i < m_points.size(); ++i)
    if (!m_pin || m_pin->m_index != i)
      marks.push_back({m_points[i].m_point, GetLetter(i), m_chosen == i});
  return marks;
}

std::optional<RouteDraft::Mark> RouteDraft::GetPin() const
{
  if (!m_pin)
    return {};
  return Mark{m_pin->m_point.m_point, GetLetter(m_pin->m_index)};
}

std::vector<DraftLine> RouteDraft::GetLines() const
{
  // From the first point to the second by the coordinates: the same edge both ways.
  std::set<std::pair<m2::PointD, m2::PointD>> edges;
  auto const add = [&edges](std::vector<DraftLine> & lines, std::vector<m2::PointD> const & points, bool isDashed)
  {
    bool goesOn = false;
    for (size_t i = 1; i < points.size(); ++i)
    {
      auto const & from = points[i - 1];
      auto const & to = points[i];
      if (from == to)
        continue;
      bool const isNew = edges.emplace(std::min(from, to), std::max(from, to)).second;
      if (isNew && !goesOn)
        lines.push_back({{from}, isDashed});
      if (isNew)
        lines.back().m_points.push_back(to);
      goesOn = isNew;
    }
  };

  // The solid ones first: they take the stretches gone twice.
  std::vector<DraftLine> solid;
  std::vector<std::vector<m2::PointD>> toDash;
  auto const way = GetShownWay();
  auto const & points = way.m_points;
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const & leg = GetLeg(points[i - 1], points[i]).m_leg;
    if (leg && leg->m_result == LegResult::NoWay)
      continue;
    if (!leg || leg->m_result != LegResult::Found)
    {
      toDash.push_back({points[i - 1], points[i]});
      continue;
    }
    if (IsOfPin(way, i - 1))
    {
      toDash.push_back(leg->m_line);
      continue;
    }
    auto const & line = leg->m_line;
    size_t begin = 0;
    auto const addSolid = [&](size_t end)
    { add(solid, {line.begin() + static_cast<ptrdiff_t>(begin), line.begin() + static_cast<ptrdiff_t>(end)}, false); };
    for (uint32_t const segment : leg->m_ground)
    {
      ASSERT_LESS(segment + 1, line.size(), ());
      addSolid(segment + 1);
      toDash.push_back({line[segment], line[segment + 1]});
      begin = segment + 1;
    }
    if (begin < line.size())
      addSolid(line.size());
  }

  std::vector<DraftLine> lines;
  for (auto const & line : toDash)
    add(lines, line, true);
  std::ranges::move(solid, std::back_inserter(lines));
  return lines;
}

std::vector<m2::PointD> RouteDraft::GetOutline() const
{
  auto outline = GetShownWay().m_points;
  for (auto const & line : GetLines())
    outline.insert(outline.end(), line.m_points.begin(), line.m_points.end());
  return outline;
}

std::optional<RouteDraft::LegToFind> RouteDraft::GetLegToFind() const
{
  auto const way = GetShownWay();
  auto const & points = way.m_points;
  for (bool const isOfPin : {true, false})
  {
    for (size_t i = 1; i < points.size(); ++i)
    {
      if (IsOfPin(way, i - 1) != isOfPin)
        continue;
      auto const & leg = GetLeg(points[i - 1], points[i]);
      if (!leg.m_leg)
        return LegToFind{leg.m_id, leg.m_from, leg.m_to};
    }
  }
  return {};
}

bool RouteDraft::IsAwaited(uint32_t id) const
{
  auto const points = GetShownWay().m_points;
  for (size_t i = 1; i < points.size(); ++i)
    if (auto const & leg = GetLeg(points[i - 1], points[i]); leg.m_id == id)
      return !leg.m_leg;
  return false;
}

bool RouteDraft::SetLeg(uint32_t id, Leg && leg)
{
  if (!IsAwaited(id))
    return false;
  // No position helps then: the card tells it.
  if (leg.m_result == LegResult::NoWay)
    StopWaiting();
  std::ranges::find(m_legs, id, &KeptLeg::m_id)->m_leg = std::move(leg);
  return true;
}

void RouteDraft::ForgetLegs()
{
  m_legs.clear();
  UpdateLegs();
}

RouteDraft::Card RouteDraft::GetCard() const
{
  auto const way = GetShownWay();
  auto const noWay = FindLeg(way, LegResult::NoWay);
  auto const noMap = FindLeg(way, LegResult::NoMap);
  auto const & userLeg = GetUserLeg(way);
  bool const noUserWay = userLeg && userLeg->m_result == LegResult::NoWay;
  bool const noUserMap = userLeg && userLeg->m_result == LegResult::NoMap;
  Card card;
  if (m_chosen)
  {
    card.m_letter = GetLetter(*m_chosen);
    card.m_button = Card::Button::Remove;
    if (*m_chosen != 0)
      return card;
    if (m_canLocate)
      card.m_otherStart = m_startsAtUser ? Card::OtherStart::FirstPoint : Card::OtherStart::User;
    card.m_canGoBack = m_points.size() > 1;
    if (card.m_canGoBack || card.m_otherStart != Card::OtherStart::None)
      card.m_button = Card::Button::OfStart;
    card.m_isEnabled = !card.m_canGoBack || (!noWay && !noUserWay);
    return card;
  }

  if (m_points.size() == 1 && (!m_pin || way.m_points.size() == 1))
  {
    // The first one alone, moved or not: the next is wanted.
    card.m_letter = GetLetter(m_pin ? 0 : 1);
    card.m_button = m_pin ? Card::Button::Accept : Card::Button::Search;
    return card;
  }

  auto const length = GetLength(way.m_points);
  card.m_title = Card::Title::Length;
  card.m_length = (length.m_isExact ? "" : "≈ ") + Format(length.m_meters);
  card.m_button = m_pin ? Card::Button::Accept : IsWaiting() ? Card::Button::BuildFromFirstPoint : Card::Button::Build;
  card.m_isEnabled = !noWay;
  auto const setNoWay = [&card](size_t index)
  {
    card.m_details = Card::Details::NoWay;
    card.m_letter = GetLetter(index);
  };
  auto const setNoMap = [&card](size_t index, std::string const & mapId)
  {
    card.m_details = Card::Details::NoMap;
    card.m_letter = GetLetter(index);
    card.m_text = mapId;
  };
  if (noWay)
  {
    setNoWay(m_pin ? m_pin->m_index : *noWay - way.m_first);
    return card;
  }
  if (!m_pin)
  {
    // With another map missing the overview offers them all.
    if (noUserWay || (noUserMap && !noMap))
    {
      if (noUserWay)
        setNoWay(0);
      else
        setNoMap(0, userLeg->m_mapId);
      card.m_button = Card::Button::FromFirstPoint;
      return card;
    }
    card.m_details = Card::Details::Text;
    card.m_text = GetLetter(0) + "–" + GetLetter(m_points.size() - 1);
    card.m_isFromUser = StartsAtUser() && m_user;
    card.m_isLocating = IsWaiting() && !m_user;
    return card;
  }
  card.m_letter = GetLetter(m_pin->m_index);
  if (noMap)
  {
    setNoMap(m_pin->m_index, GetLeg(way.m_points[*noMap - 1], way.m_points[*noMap]).m_leg->m_mapId);
    return card;
  }
  // Told of the first point, its check works: the route can start there.
  if (m_pin->m_index == 0 && (noUserWay || noUserMap))
  {
    if (noUserWay)
      setNoWay(0);
    else
      setNoMap(0, userLeg->m_mapId);
    return card;
  }
  // How much longer the route becomes, of a point moved maybe shorter.
  auto const getOfPin = [this](Way const & way)
  {
    size_t const index = m_pin->m_index + way.m_first;
    size_t const begin = std::max<size_t>(index, 1) - 1;
    size_t const end = std::min(index + 2, way.m_points.size());
    return GetLength(
        {way.m_points.begin() + static_cast<ptrdiff_t>(begin), way.m_points.begin() + static_cast<ptrdiff_t>(end)});
  };
  auto const after = getOfPin(way);
  auto const before = getOfPin(GetAcceptedWay());
  double const added = after.m_meters - before.m_meters;
  card.m_details = Card::Details::Text;
  card.m_text = card.m_letter + " • " + (after.m_isExact && before.m_isExact ? "" : "≈ ") +
                screen::KeepSign((added < 0 ? "−" : "+") + Format(std::fabs(added)));
  return card;
}

RouteDraft::Way RouteDraft::GetAcceptedWay() const
{
  std::vector<m2::PointD> points;
  points.reserve(m_points.size() + 1);
  for (auto const & point : m_points)
    points.push_back(point.m_point);
  return MakeWay(std::move(points));
}

RouteDraft::Way RouteDraft::GetShownWay() const
{
  std::vector<m2::PointD> points;
  points.reserve(m_points.size() + 2);
  for (auto const & point : m_points)
    points.push_back(point.m_point);
  if (m_pin)
  {
    points.resize(std::max(points.size(), m_pin->m_index + 1));
    points[m_pin->m_index] = m_pin->m_point.m_point;
  }
  return MakeWay(std::move(points));
}

RouteDraft::Way RouteDraft::MakeWay(std::vector<m2::PointD> && points) const
{
  Way way{std::move(points)};
  if (!way.m_points.empty() && m_user && StartsAtUser())
  {
    way.m_points.insert(way.m_points.begin(), *m_user);
    way.m_first = 1;
  }
  return way;
}

RouteDraft::KeptLeg const & RouteDraft::GetLeg(m2::PointD const & from, m2::PointD const & to) const
{
  auto const it =
      std::ranges::find_if(m_legs, [&](KeptLeg const & leg) { return leg.m_from == from && leg.m_to == to; });
  CHECK(it != m_legs.end(), (from, to));
  return *it;
}

bool RouteDraft::IsOfPin(Way const & way, size_t from) const
{
  if (!m_pin)
    return false;
  size_t const index = m_pin->m_index + way.m_first;
  return index == from || index == from + 1;
}

RouteDraft::Length RouteDraft::GetLength(std::vector<m2::PointD> const & points) const
{
  Length length;
  for (size_t i = 1; i < points.size(); ++i)
  {
    auto const & leg = GetLeg(points[i - 1], points[i]).m_leg;
    bool const isFound = leg && leg->m_result == LegResult::Found;
    length.m_meters += isFound ? leg->m_meters : mercator::DistanceOnEarth(points[i - 1], points[i]);
    length.m_isExact = length.m_isExact && isFound;
  }
  return length;
}

std::optional<size_t> RouteDraft::FindLeg(Way const & way, LegResult result) const
{
  auto const & points = way.m_points;
  for (size_t i = way.m_first + 1; i < points.size(); ++i)
  {
    if (m_pin && !IsOfPin(way, i - 1))
      continue;
    auto const & leg = GetLeg(points[i - 1], points[i]).m_leg;
    if (leg && leg->m_result == result)
      return i;
  }
  return {};
}

std::optional<RouteDraft::Leg> const & RouteDraft::GetUserLeg(Way const & way) const
{
  static std::optional<Leg> const kNone;
  return way.m_first != 0 ? GetLeg(way.m_points[0], way.m_points[1]).m_leg : kNone;
}

void RouteDraft::UpdateLegs()
{
  std::vector<KeptLeg> legs;
  auto const has = [](std::vector<KeptLeg> const & legs, m2::PointD const & from, m2::PointD const & to)
  { return std::ranges::find_if(legs, [&](KeptLeg const & leg) { return leg.m_from == from && leg.m_to == to; }); };
  for (auto const & points : {GetShownWay().m_points, GetAcceptedWay().m_points})
  {
    for (size_t i = 1; i < points.size(); ++i)
    {
      auto const & from = points[i - 1];
      auto const & to = points[i];
      if (has(legs, from, to) != legs.end())
        continue;
      auto const kept = has(m_legs, from, to);
      if (kept != m_legs.end())
        legs.push_back(*kept);
      else
        legs.push_back({++m_lastId, from, to, {}});
    }
  }
  m_legs = std::move(legs);
}

std::optional<RouteDraft::Leg> FindDraftLeg(RouteBuilder & builder, std::optional<routing::VehicleType> type,
                                            m2::PointD const & from, m2::PointD const & to)
{
  using enum RouteDraft::LegResult;
  // Two points at one place, or straight from one to the other.
  if (from == to || !type)
    return RouteDraft::Leg{Found, mercator::DistanceOnEarth(from, to), {from, to}, {}, {}};

  std::shared_ptr<routing::Route> route;
  switch (builder.Build(*type, from, to, route))
  {
  case routing::RouterResultCode::NoError:
  case routing::RouterResultCode::HasWarnings:
    return RouteDraft::Leg{
        Found, route->GetTotalDistanceMeters(), route->GetPoly().GetPoints(), GetGroundSegments(*route), {}};
  case routing::RouterResultCode::Cancelled: return {};
  case routing::RouterResultCode::NeedMoreMaps:
  {
    auto const missing = builder.FindMissingMaps({from, to});
    return RouteDraft::Leg{NoMap, 0, {}, {}, missing.empty() ? std::string() : missing.front()};
  }
  case routing::RouterResultCode::StartPointNotFound:
  case routing::RouterResultCode::EndPointNotFound:
  case routing::RouterResultCode::RouteNotFound: return RouteDraft::Leg{NoWay};
  default: return RouteDraft::Leg{Failed};
  }
}

std::string DebugPrint(RouteDraft::Cross cross)
{
  switch (cross)
  {
  case RouteDraft::Cross::Back: return "Back";
  case RouteDraft::Cross::Ask: return "Ask";
  case RouteDraft::Cross::End: return "End";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::LegResult result)
{
  switch (result)
  {
  case RouteDraft::LegResult::Found: return "Found";
  case RouteDraft::LegResult::NoWay: return "NoWay";
  case RouteDraft::LegResult::NoMap: return "NoMap";
  case RouteDraft::LegResult::Failed: return "Failed";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card::Title title)
{
  switch (title)
  {
  case RouteDraft::Card::Title::Point: return "Point";
  case RouteDraft::Card::Title::Length: return "Length";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card::Details details)
{
  switch (details)
  {
  case RouteDraft::Card::Details::TapMap: return "TapMap";
  case RouteDraft::Card::Details::Text: return "Text";
  case RouteDraft::Card::Details::NoWay: return "NoWay";
  case RouteDraft::Card::Details::NoMap: return "NoMap";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card::Button button)
{
  switch (button)
  {
  case RouteDraft::Card::Button::Search: return "Search";
  case RouteDraft::Card::Button::Accept: return "Accept";
  case RouteDraft::Card::Button::Build: return "Build";
  case RouteDraft::Card::Button::Remove: return "Remove";
  case RouteDraft::Card::Button::OfStart: return "OfStart";
  case RouteDraft::Card::Button::FromFirstPoint: return "FromFirstPoint";
  case RouteDraft::Card::Button::BuildFromFirstPoint: return "BuildFromFirstPoint";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card::OtherStart start)
{
  switch (start)
  {
  case RouteDraft::Card::OtherStart::None: return "None";
  case RouteDraft::Card::OtherStart::User: return "User";
  case RouteDraft::Card::OtherStart::FirstPoint: return "FirstPoint";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card const & card)
{
  using enum RouteDraft::Card::Details;
  std::string const title = card.m_title == RouteDraft::Card::Title::Point ? "Point " + card.m_letter : card.m_length;
  std::string details = DebugPrint(card.m_details);
  if (card.m_details == Text)
    details = (card.m_isLocating ? "locating • " : card.m_isFromUser ? "from me • " : "") + card.m_text;
  else if (card.m_details != TapMap)
    details += " " + card.m_letter + (card.m_details == NoMap ? " " + card.m_text : "");
  std::string button = DebugPrint(card.m_button);
  if (card.m_otherStart != RouteDraft::Card::OtherStart::None)
    button += " " + DebugPrint(card.m_otherStart);
  if (card.m_canGoBack)
    button += " Back";
  return title + " | " + details + " | " + button + (card.m_isEnabled ? "" : " off");
}
}  // namespace wearable
