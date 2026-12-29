#include "wearable/wearable_tests/route_draft_cases.hpp"

#include "testing/testing.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <functional>
#include <iomanip>
#include <sstream>
#include <utility>

namespace route_draft_cases
{
namespace
{
class Core : public Target
{
public:
  void Start(ms::LatLon const & place, std::string const & name) override
  {
    m_draft.emplace(RouteDraft::Point{mercator::FromLatLon(place), name});
  }
  bool SetUser(ms::LatLon const & user) override { return m_draft->SetUser(mercator::FromLatLon(user)); }
  void SetCanLocate(bool canLocate) override { m_draft->SetCanLocate(canLocate); }
  void SetStartsAtUser(bool startsAtUser) override { m_draft->SetStartsAtUser(startsAtUser); }
  void Tap(ms::LatLon const & finger, double radiusMeters, ms::LatLon const & place, std::string const & name) override
  {
    auto const reach = mercator::RectByCenterLatLonAndSizeInMeters(finger.m_lat, finger.m_lon, radiusMeters).SizeX();
    m_draft->Tap(mercator::FromLatLon(finger), reach / 2, {mercator::FromLatLon(place), name});
  }
  void Put(ms::LatLon const & place, std::string const & name) override
  {
    m_draft->Put({mercator::FromLatLon(place), name});
  }
  void Accept() override { m_draft->Accept(); }
  void Remove() override { m_draft->Remove(); }
  void Back() override { m_draft->Back(); }
  bool SetLeg(uint32_t id, RouteDraft::Leg && leg) override { return m_draft->SetLeg(id, std::move(leg)); }
  void ForgetLegs() override { m_draft->ForgetLegs(); }
  void WaitForUser(bool isRound) override { m_draft->WaitForUser(isRound); }
  void StopWaiting() override { m_draft->StopWaiting(); }
  std::optional<bool> TakeAwaited() override { return m_draft->TakeAwaited(); }
  std::vector<Mark> MakeRoute(bool isRound, bool isFromFirstPoint) override
  {
    auto const route = m_draft->MakeRoute(isRound, isFromFirstPoint);
    std::vector<Mark> marks;
    auto const add = [&marks](RouteDraft::Point const & point)
    { marks.push_back({mercator::ToLatLon(point.m_point), point.m_name}); };
    if (route.m_start)
      add(*route.m_start);
    std::ranges::for_each(route.m_stops, add);
    add(*route.m_finish);
    return marks;
  }

  bool CanPut() override { return m_draft->CanPut(); }
  bool IsEmpty() override { return m_draft->IsEmpty(); }
  bool StartsAtUser() override { return m_draft->StartsAtUser(); }
  bool AsksForStart() override { return m_draft->AsksForStart(); }
  bool IsWaiting() override { return m_draft->IsWaiting(); }
  bool IsRoundAwaited() override { return m_draft->IsRoundAwaited(); }
  RouteDraft::Cross GetCross() override { return m_draft->GetCross(); }
  RouteDraft::Card GetCard() override { return m_draft->GetCard(); }
  std::vector<Mark> GetMarks() override
  {
    std::vector<Mark> marks;
    for (auto const & mark : m_draft->GetMarks())
      marks.push_back(ToMark(mark));
    return marks;
  }
  std::optional<Mark> GetPin() override
  {
    auto const pin = m_draft->GetPin();
    return pin ? std::optional(ToMark(*pin)) : std::nullopt;
  }
  std::vector<Line> GetLines() override
  {
    std::vector<Line> lines;
    for (auto const & line : m_draft->GetLines())
      lines.push_back({ToLatLons(line.m_points), line.m_isDashed});
    return lines;
  }
  std::vector<ms::LatLon> GetOutline() override { return ToLatLons(m_draft->GetOutline()); }
  std::vector<Mark> GetRoute(bool isRound) override
  {
    std::vector<Mark> route;
    for (auto const & point : m_draft->GetRoute(isRound))
      route.push_back({mercator::ToLatLon(point.m_point), point.m_name});
    return route;
  }
  std::optional<Leg> GetLegToFind() override
  {
    auto const leg = m_draft->GetLegToFind();
    if (!leg)
      return {};
    return Leg{leg->m_id, mercator::ToLatLon(leg->m_from), mercator::ToLatLon(leg->m_to)};
  }
  bool IsAwaited(uint32_t id) override { return m_draft->IsAwaited(id); }

private:
  static Mark ToMark(RouteDraft::Mark const & mark)
  {
    return {mercator::ToLatLon(mark.m_point), mark.m_letter, mark.m_isChosen};
  }
  static std::vector<ms::LatLon> ToLatLons(std::vector<m2::PointD> const & points)
  {
    std::vector<ms::LatLon> result;
    for (auto const & point : points)
      result.push_back(mercator::ToLatLon(point));
    return result;
  }

  std::optional<RouteDraft> m_draft;
};

// All a target tells now. Lines go to the watches in floats: to a meter.
std::string Tell(Target & target)
{
  std::ostringstream out;
  out << std::fixed << std::setprecision(4);
  auto const place = [&out](ms::LatLon const & p) { out << ' ' << p.m_lat << ',' << p.m_lon; };
  auto const mark = [&](Mark const & m)
  {
    place(m.m_place);
    out << ' ' << m.m_letter << (m.m_isChosen ? "!" : "");
  };

  out << DebugPrint(target.GetCard()) << "; cross " << DebugPrint(target.GetCross()) << "; can put " << target.CanPut()
      << "; empty " << target.IsEmpty() << "; from the user " << target.StartsAtUser()
      << (target.AsksForStart() ? ", asks" : "") << (target.IsWaiting() ? ", waits" : "")
      << (target.IsRoundAwaited() ? " for a round one" : "") << "; marks";
  for (auto const & m : target.GetMarks())
    mark(m);
  if (auto const pin = target.GetPin())
  {
    out << "; pin";
    mark(*pin);
  }
  for (auto const & line : target.GetLines())
  {
    out << (line.m_isDashed ? "; dashed" : "; line");
    for (auto const & p : line.m_points)
      place(p);
  }
  out << "; outline";
  for (auto const & p : target.GetOutline())
    place(p);
  for (bool const isRound : {false, true})
  {
    out << "; route";
    for (auto const & point : target.GetRoute(isRound))
      mark(point);
  }
  if (auto const leg = target.GetLegToFind())
  {
    out << "; leg " << leg->m_id << (target.IsAwaited(leg->m_id) ? "" : " not awaited");
    place(leg->m_from);
    place(leg->m_to);
  }
  return out.str();
}

ms::LatLon At(int east, int north = 0)
{
  return {46.6 + 0.001 * north, 14.3 + 0.001 * east};
}
}  // namespace

void TestScenario(Target & target)
{
  double constexpr kFingerMeters = 30;
  Core core;
  int step = 0;
  auto const both = [&](std::function<void(Target &)> const & touch)
  {
    touch(core);
    touch(target);
    TEST_EQUAL(Tell(target), Tell(core), (step));
    ++step;
  };
  auto const tap = [&](int east, int north = 0)
  {
    both([=](Target & t) { t.Tap(At(east, north), kFingerMeters, At(east, north), "Place " + std::to_string(east)); });
  };
  auto const accept = [&] { both([](Target & t) { t.Accept(); }); };
  auto const answer = [&](RouteDraft::Leg const & leg)
  {
    both([&leg](Target & t)
    {
      auto const asked = t.GetLegToFind();
      TEST(asked, ());
      TEST(t.SetLeg(asked->m_id, RouteDraft::Leg(leg)), ());
      TEST(!t.SetLeg(asked->m_id, RouteDraft::Leg(leg)), ("Once"));
    });
  };
  auto const line = [](int from, int to)
  { return std::vector<m2::PointD>{mercator::FromLatLon(At(from)), mercator::FromLatLon(At(to))}; };
  using enum RouteDraft::LegResult;

  both([](Target & t) { t.Start(At(0), "Дом"); });
  tap(2);
  answer({Found, 160, line(0, 2), {}, {}});
  accept();
  // By an object of the map beside the finger, without a name, and one that no way leads to.
  both([](Target & t) { t.Tap(At(5), kFingerMeters, At(5, 1), {}); });
  answer({NoWay});
  tap(6);
  answer({NoMap, 0, {}, {}, "Austria_Carinthia"});
  tap(4);
  answer({Found, 190, line(2, 4), {0}, {}});
  accept();
  both([](Target & t) { t.Put(At(8), "Found"); });
  answer({Failed});
  accept();
  both([](Target & t) { t.ForgetLegs(); });
  // A tapped point: let go, moved and put back, moved for good, removed.
  tap(2);
  both([](Target & t) { t.Back(); });
  tap(2);
  tap(3, 3);
  both([](Target & t) { t.Back(); });
  tap(0);
  tap(0, 2);
  accept();
  // From the user, once their position is known, then from the first point by its button, and back.
  auto const user = [&](int east, bool isNew)
  { both([=](Target & t) { TEST_EQUAL(t.SetUser(At(east)), isNew, (east)); }); };
  both([](Target & t) { t.SetCanLocate(true); });
  // The position waited for.
  auto const made = [&](bool isRound, bool isFromFirstPoint)
  {
    auto const tell = [=](Target & t)
    {
      std::string names;
      for (auto const & point : t.MakeRoute(isRound, isFromFirstPoint))
        names += point.m_letter + ";";
      return names;
    };
    auto const expected = tell(core);
    TEST_EQUAL(tell(target), expected, (step));
  };
  for (bool const isRound : {false, true})
  {
    both([=](Target & t)
    {
      t.WaitForUser(isRound);
      TEST(!t.TakeAwaited(), ());
    });
    both([](Target & t) { t.Back(); });
    both([=](Target & t) { t.WaitForUser(isRound); });
    both([](Target & t) { t.StopWaiting(); });
    both([=](Target & t) { t.WaitForUser(isRound); });
    made(isRound, true /* isFromFirstPoint */);
    both([](Target &) {});
  }
  both([](Target & t) { t.WaitForUser(true /* isRound */); });
  user(-2, true);
  both([](Target & t) { TEST_EQUAL(t.TakeAwaited(), std::optional(true), ()); });
  made(true /* isRound */, false /* isFromFirstPoint */);
  user(-2, false);
  answer({NoWay});
  both([](Target & t) { t.SetCanLocate(false); });
  user(-2, true);
  answer({Found, 170, line(-2, 0), {}, {}});
  user(-4, true);
  tap(0, 2);
  both([](Target & t) { t.SetStartsAtUser(false); });
  tap(0, 2);
  both([](Target & t) { t.SetStartsAtUser(true); });
  while (!core.IsEmpty())
  {
    both([](Target & t)
    {
      auto const first = t.GetMarks().front().m_place;
      t.Tap(first, kFingerMeters, first, {});
    });
    both([](Target & t) { t.Remove(); });
  }
}
}  // namespace route_draft_cases
