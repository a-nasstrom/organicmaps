#include "wearable/route_draft.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/route_composition.hpp"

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
  return std::string(1, static_cast<char>('A' + index));
}

std::string Format(double meters)
{
  return platform::Distance::CreateFormatted(meters).ToString();
}
}  // namespace

RouteDraft::RouteDraft(Point const & start) : m_points({start}) {}

void RouteDraft::Tap(m2::PointD const & finger, double radius, Point const & target)
{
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
  if (m_pin || m_chosen)
    return Cross::Back;
  return m_points.size() > 1 ? Cross::Ask : Cross::End;
}

void RouteDraft::Back()
{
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
  auto const points = GetShownPoints();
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
    if (IsOfPin(i - 1))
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
  auto outline = GetShownPoints();
  for (auto const & line : GetLines())
    outline.insert(outline.end(), line.m_points.begin(), line.m_points.end());
  return outline;
}

std::optional<RouteDraft::LegToFind> RouteDraft::GetLegToFind() const
{
  auto const points = GetShownPoints();
  for (bool const isOfPin : {true, false})
  {
    for (size_t i = 1; i < points.size(); ++i)
    {
      if (IsOfPin(i - 1) != isOfPin)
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
  auto const points = GetShownPoints();
  for (size_t i = 1; i < points.size(); ++i)
    if (auto const & leg = GetLeg(points[i - 1], points[i]); leg.m_id == id)
      return !leg.m_leg;
  return false;
}

bool RouteDraft::SetLeg(uint32_t id, Leg && leg)
{
  if (!IsAwaited(id))
    return false;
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
  bool const hasWay = !FindLeg(LegResult::NoWay);
  Card card;
  if (m_chosen)
  {
    card.m_letter = GetLetter(*m_chosen);
    bool const canGoBack = *m_chosen == 0 && m_points.size() > 1;
    card.m_button = canGoBack ? Card::Button::BackOrRemove : Card::Button::Remove;
    card.m_isEnabled = !canGoBack || hasWay;
    return card;
  }

  auto const points = GetShownPoints();
  if (points.size() < 2)
  {
    // The first one alone, moved or not: the next is wanted.
    card.m_letter = GetLetter(m_pin ? 0 : 1);
    card.m_button = m_pin ? Card::Button::Accept : Card::Button::Search;
    return card;
  }

  auto const length = GetLength(points);
  card.m_title = Card::Title::Length;
  card.m_length = (length.m_isExact ? "" : "≈ ") + Format(length.m_meters);
  card.m_button = m_pin ? Card::Button::Accept : Card::Button::Build;
  card.m_isEnabled = hasWay;
  if (auto const index = FindLeg(LegResult::NoWay))
  {
    card.m_details = Card::Details::NoWay;
    card.m_letter = GetLetter(m_pin ? m_pin->m_index : *index);
    return card;
  }
  if (!m_pin)
  {
    card.m_details = Card::Details::Text;
    card.m_text = GetLetter(0) + "–" + GetLetter(m_points.size() - 1);
    return card;
  }
  card.m_letter = GetLetter(m_pin->m_index);
  if (auto const index = FindLeg(LegResult::NoMap))
  {
    card.m_details = Card::Details::NoMap;
    card.m_text = GetLeg(points[*index - 1], points[*index]).m_leg->m_mapId;
    return card;
  }
  // How much longer the route becomes, of a point moved maybe shorter.
  auto const ofPin = [index = m_pin->m_index](std::vector<m2::PointD> const & points)
  {
    size_t const begin = std::max<size_t>(index, 1) - 1;
    size_t const end = std::min(index + 2, points.size());
    return std::vector(points.begin() + static_cast<ptrdiff_t>(begin), points.begin() + static_cast<ptrdiff_t>(end));
  };
  auto const after = GetLength(ofPin(points));
  auto const before = GetLength(ofPin(GetAcceptedPoints()));
  double const added = after.m_meters - before.m_meters;
  card.m_details = Card::Details::Text;
  card.m_text = card.m_letter + " · " + (after.m_isExact && before.m_isExact ? "" : "≈ ") + (added < 0 ? "−" : "+") +
                Format(std::fabs(added));
  return card;
}

std::vector<m2::PointD> RouteDraft::GetAcceptedPoints() const
{
  std::vector<m2::PointD> points;
  points.reserve(m_points.size() + 1);
  for (auto const & point : m_points)
    points.push_back(point.m_point);
  return points;
}

std::vector<m2::PointD> RouteDraft::GetShownPoints() const
{
  auto points = GetAcceptedPoints();
  if (m_pin)
  {
    points.resize(std::max(points.size(), m_pin->m_index + 1));
    points[m_pin->m_index] = m_pin->m_point.m_point;
  }
  return points;
}

RouteDraft::KeptLeg const & RouteDraft::GetLeg(m2::PointD const & from, m2::PointD const & to) const
{
  auto const it =
      std::ranges::find_if(m_legs, [&](KeptLeg const & leg) { return leg.m_from == from && leg.m_to == to; });
  CHECK(it != m_legs.end(), (from, to));
  return *it;
}

bool RouteDraft::IsOfPin(size_t from) const
{
  return m_pin && (m_pin->m_index == from || m_pin->m_index == from + 1);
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

std::optional<size_t> RouteDraft::FindLeg(LegResult result) const
{
  auto const points = GetShownPoints();
  for (size_t i = 1; i < points.size(); ++i)
  {
    if (m_pin && !IsOfPin(i - 1))
      continue;
    auto const & leg = GetLeg(points[i - 1], points[i]).m_leg;
    if (leg && leg->m_result == result)
      return i;
  }
  return {};
}

void RouteDraft::UpdateLegs()
{
  std::vector<KeptLeg> legs;
  auto const has = [](std::vector<KeptLeg> const & legs, m2::PointD const & from, m2::PointD const & to)
  { return std::ranges::find_if(legs, [&](KeptLeg const & leg) { return leg.m_from == from && leg.m_to == to; }); };
  for (auto const & points : {GetShownPoints(), GetAcceptedPoints()})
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
  case RouteDraft::Card::Button::BackOrRemove: return "BackOrRemove";
  }
  UNREACHABLE();
}

std::string DebugPrint(RouteDraft::Card const & card)
{
  using enum RouteDraft::Card::Details;
  std::string const title = card.m_title == RouteDraft::Card::Title::Point ? "Point " + card.m_letter : card.m_length;
  std::string details = DebugPrint(card.m_details);
  if (card.m_details == Text)
    details = card.m_text;
  else if (card.m_details != TapMap)
    details += " " + card.m_letter + (card.m_details == NoMap ? " " + card.m_text : "");
  return title + " | " + details + " | " + DebugPrint(card.m_button) + (card.m_isEnabled ? "" : " off");
}
}  // namespace wearable
