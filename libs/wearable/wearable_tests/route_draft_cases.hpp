#pragma once

#include "wearable/route_draft.hpp"

#include "geometry/latlon.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// A route by points made through a bridge as through the core: one scenario of touches and legs, after each of them all
// a watch can ask. The bridges are driven in watch_bridge_tests.mm and wear_bridge_tests.cpp.
namespace route_draft_cases
{
using wearable::RouteDraft;

struct Mark
{
  ms::LatLon m_place;
  std::string m_letter;
  bool m_isChosen = false;
};

struct Line
{
  std::vector<ms::LatLon> m_points;
  bool m_isDashed = false;
};

struct Leg
{
  uint32_t m_id = 0;
  ms::LatLon m_from;
  ms::LatLon m_to;
};

class Target
{
public:
  virtual ~Target() = default;

  virtual void Start(ms::LatLon const & place, std::string const & name) = 0;
  virtual bool SetUser(ms::LatLon const & user) = 0;
  virtual void SetCanLocate(bool canLocate) = 0;
  virtual void SetStartsAtUser(bool startsAtUser) = 0;
  virtual void Tap(ms::LatLon const & finger, double radiusMeters, ms::LatLon const & place,
                   std::string const & name) = 0;
  virtual void Put(ms::LatLon const & place, std::string const & name) = 0;
  virtual void Accept() = 0;
  virtual void Remove() = 0;
  virtual void Back() = 0;
  virtual bool SetLeg(uint32_t id, RouteDraft::Leg && leg) = 0;
  virtual void ForgetLegs() = 0;
  virtual void WaitForUser(bool isRound) = 0;
  virtual void StopWaiting() = 0;
  virtual std::optional<bool> TakeAwaited() = 0;
  // The start, if it is a chosen one, the stops and the finish, by their names in the mark's letter.
  virtual std::vector<Mark> MakeRoute(bool isRound, bool isFromFirstPoint) = 0;

  virtual bool CanPut() = 0;
  virtual bool IsEmpty() = 0;
  virtual bool StartsAtUser() = 0;
  virtual bool AsksForStart() = 0;
  virtual bool IsWaiting() = 0;
  virtual bool IsRoundAwaited() = 0;
  virtual RouteDraft::Cross GetCross() = 0;
  virtual RouteDraft::Card GetCard() = 0;
  virtual std::vector<Mark> GetMarks() = 0;
  virtual std::optional<Mark> GetPin() = 0;
  virtual std::vector<Line> GetLines() = 0;
  virtual std::vector<ms::LatLon> GetOutline() = 0;
  // By their names in the mark's letter.
  virtual std::vector<Mark> GetRoute(bool isRound) = 0;
  virtual std::optional<Leg> GetLegToFind() = 0;
  virtual bool IsAwaited(uint32_t id) = 0;
};

// The target tells the same as the core all along the scenario.
void TestScenario(Target & target);
}  // namespace route_draft_cases
