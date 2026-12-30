#include "app/organicmaps/wear/core/WearRouter.hpp"

#include "app/organicmaps/wear/core/Bytes.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/map_matching.hpp"
#include "wearable/place_search.hpp"
#include "wearable/route_composition.hpp"
#include "wearable/workout_analysis.hpp"

#include "routing/route.hpp"

#include "platform/measurement_utils.hpp"

#include "indexer/data_source.hpp"

#include "coding/string_utf8_multilang.hpp"

#include "geometry/mercator.hpp"
#include "geometry/point_with_altitude.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace wear
{
namespace
{
// MWMWatchRouter: the chart's points, and the finer profile the pace is learned on.
size_t constexpr kRouteChartPoints = 120;
size_t constexpr kRoutePacePoints = 1000;

// The turns of the watch apps (WatchTurn in WatchProtocol.swift, Turn in Navigation.kt), in their order.
enum class WatchTurn : int32_t
{
  None,
  Straight,
  Right,
  SharpRight,
  SlightRight,
  Left,
  SharpLeft,
  SlightLeft,
  UTurnLeft,
  UTurnRight,
  EnterRoundabout,
  LeaveRoundabout,
  StayOnRoundabout,
  StartAtEndOfStreet,
  Destination,
  ExitHighwayLeft,
  ExitHighwayRight,
};

WatchTurn ToWatchTurn(routing::turns::CarDirection turn)
{
  using routing::turns::CarDirection;
  switch (turn)
  {
  case CarDirection::None:
  case CarDirection::Count: return WatchTurn::None;
  case CarDirection::GoStraight: return WatchTurn::Straight;
  case CarDirection::TurnRight: return WatchTurn::Right;
  case CarDirection::TurnSharpRight: return WatchTurn::SharpRight;
  case CarDirection::TurnSlightRight: return WatchTurn::SlightRight;
  case CarDirection::TurnLeft: return WatchTurn::Left;
  case CarDirection::TurnSharpLeft: return WatchTurn::SharpLeft;
  case CarDirection::TurnSlightLeft: return WatchTurn::SlightLeft;
  case CarDirection::UTurnLeft: return WatchTurn::UTurnLeft;
  case CarDirection::UTurnRight: return WatchTurn::UTurnRight;
  case CarDirection::EnterRoundAbout: return WatchTurn::EnterRoundabout;
  case CarDirection::LeaveRoundAbout: return WatchTurn::LeaveRoundabout;
  case CarDirection::StayOnRoundAbout: return WatchTurn::StayOnRoundabout;
  case CarDirection::StartAtEndOfStreet: return WatchTurn::StartAtEndOfStreet;
  case CarDirection::ReachedYourDestination: return WatchTurn::Destination;
  case CarDirection::ExitHighwayToLeft: return WatchTurn::ExitHighwayLeft;
  case CarDirection::ExitHighwayToRight: return WatchTurn::ExitHighwayRight;
  }
  return WatchTurn::None;
}

WatchTurn ToWatchTurn(routing::turns::PedestrianDirection turn)
{
  using routing::turns::PedestrianDirection;
  switch (turn)
  {
  case PedestrianDirection::None:
  case PedestrianDirection::Count: return WatchTurn::None;
  case PedestrianDirection::GoStraight: return WatchTurn::Straight;
  case PedestrianDirection::TurnRight: return WatchTurn::Right;
  case PedestrianDirection::TurnLeft: return WatchTurn::Left;
  case PedestrianDirection::ReachedYourDestination: return WatchTurn::Destination;
  }
  return WatchTurn::None;
}

// The one of the two that is set (RouteFollower::State).
WatchTurn ToWatchTurn(routing::turns::CarDirection turn, routing::turns::PedestrianDirection pedestrianTurn)
{
  return turn == routing::turns::CarDirection::None ? ToWatchTurn(pedestrianTurn) : ToWatchTurn(turn);
}
}  // namespace

routing::VehicleType ToVehicle(RouteType type)
{
  switch (type)
  {
  case RouteType::Pedestrian: return routing::VehicleType::Pedestrian;
  case RouteType::Bicycle: return routing::VehicleType::Bicycle;
  // Its distance and time are a walk's, as on the phone.
  case RouteType::Ruler: return routing::VehicleType::Pedestrian;
  }
  return routing::VehicleType::Pedestrian;
}

WearRouter::WearRouter(DataSource & dataSource) : m_dataSource(dataSource), m_builder(dataSource) {}

void WearRouter::Clear()
{
  std::lock_guard lock(m_guidanceMutex);
  m_guidance.reset();
  m_otherWays.Reset();
  m_aside.Drop();
}

void WearRouter::PutAside()
{
  std::lock_guard lock(m_guidanceMutex);
  m_otherWays.Clear();
  if (m_guidance)
    m_aside.Put(Planned{std::move(*m_guidance), m_type, m_followsTrack, m_otherWays});
  m_guidance.reset();
  m_otherWays.Reset();
}

void WearRouter::DropAside()
{
  m_aside.Drop();
}

void WearRouter::TakeBack()
{
  auto planned = m_aside.TakeBack();
  if (!planned)
    return;
  std::lock_guard lock(m_guidanceMutex);
  m_guidance.emplace(std::move(planned->m_guidance));
  m_type = planned->m_type;
  m_followsTrack = planned->m_followsTrack;
  m_otherWays = std::move(planned->m_otherWays);
}

void WearRouter::SetPaces(std::string const & foot, std::string const & bicycle)
{
  std::lock_guard lock(m_guidanceMutex);
  auto const read = [](std::string const & text, wearable::PersonalPace::Bands & bands, wearable::RestRatio & rests)
  {
    auto kept = wearable::FromKeptText(text);
    bands = kept ? kept->first : wearable::PersonalPace::Bands();
    rests = kept ? kept->second : wearable::RestRatio();
  };
  read(foot, m_footPace, m_footRests);
  read(bicycle, m_bicyclePace, m_bicycleRests);
}

routing::RouterResultCode WearRouter::Build(RouteType type, std::vector<m2::PointD> checkpoints,
                                            std::optional<m2::PointD> const & user, bool isGoingOn,
                                            std::string knownRoads)
{
  std::optional<double> course;
  if (m_guidance)
  {
    course = isGoingOn ? m_guidance->GetLastCourse() : m_guidance->GetOffRouteCourse();
    // A route planned finds none: the one before it is cleared or put aside.
    knownRoads = m_guidance->GetKnownRoads();
  }
  std::shared_ptr<routing::Route> route;
  auto const code = type == RouteType::Ruler
                      ? m_builder.BuildRuler(checkpoints, route)
                      : m_builder.Build(ToVehicle(type), checkpoints, route,
                                        wearable::RouteBuilder::kBuildTimeoutSeconds, course, knownRoads);
  if (!route)
    return code;
  KeepRoute(std::move(route), type);
  if (type != RouteType::Ruler)
  {
    std::lock_guard lock(m_guidanceMutex);
    m_otherWays.SetRoute(ToVehicle(type), std::move(checkpoints));
    m_guidance->SetKnownRoads(std::move(knownRoads));
  }
  // From a chosen start, the way there from the user, guided before the route.
  if (user)
    BuildApproach(*user);
  return code;
}

namespace
{
void WriteComposition(ByteWriter & w, wearable::RouteComposition const & composition)
{
  double const total = composition.GetTotalMeters();
  double const other = composition.m_wayMeters[static_cast<size_t>(wearable::RouteComposition::Way::Other)];
  // A track's or the ruler's lines go along no roads the maps know.
  bool const hasComposition = total > 0 && other <= total * 0.9;
  w.Raw(static_cast<uint8_t>(hasComposition ? 1 : 0));
  if (!hasComposition)
    return;
  w.Raw(static_cast<int32_t>(composition.m_surfaceMeters.size()));
  for (double const meters : composition.m_surfaceMeters)
    w.Raw(meters);
  w.Raw(static_cast<int32_t>(composition.m_wayMeters.size()));
  for (double const meters : composition.m_wayMeters)
    w.Raw(meters);
}

void WriteElevation(ByteWriter & w, wearable::ElevationProfile const & profile)
{
  w.Raw(static_cast<int32_t>(profile.m_altitudes.size()));
  for (size_t i = 0; i < profile.m_altitudes.size(); ++i)
  {
    w.Raw(static_cast<float>(profile.m_distancesMeters[i]));
    w.Raw(static_cast<float>(profile.m_altitudes[i]));
    w.Raw(static_cast<float>(profile.m_cumAscentMeters[i]));
  }
  double const length = profile.m_distancesMeters.empty() ? 0 : profile.m_distancesMeters.back();
  w.Raw(static_cast<double>(profile.m_ascentMeters));
  w.Raw(static_cast<double>(profile.m_descentMeters));
  w.Raw(static_cast<int32_t>(profile.m_minAltitude));
  w.Raw(static_cast<int32_t>(profile.m_maxAltitude));
  w.Raw(static_cast<int32_t>(wearable::GetHikingGrade(length, profile.m_ascentMeters)));
  w.Raw(static_cast<int32_t>(wearable::GetCyclingGrade(length, profile.m_ascentMeters)));
}

// WatchTrailKind of the watch apps: on foot, hiking, by bicycle, by mountain bike.
int32_t ToTrailKind(feature::RouteRelationBase::Type type)
{
  using Type = feature::RouteRelationBase::Type;
  switch (type)
  {
  case Type::Foot: return 0;
  case Type::Bicycle: return 2;
  case Type::MTB: return 3;
  default: return 1;
  }
}
}  // namespace

std::optional<FeatureID> WearRouter::GetRelation(std::string const & map, uint32_t relation) const
{
  auto const id = m_dataSource.GetMwmIdByCountryFile(platform::CountryFile(map));
  if (!id.IsAlive())
    return {};
  return FeatureID(id, relation);
}

void WearRouter::KeepTrack(std::shared_ptr<routing::Route> route, std::shared_ptr<routing::Route> approach,
                           RouteType type)
{
  if (!route)
    return;
  KeepRoute(std::move(route), type);
  m_followsTrack = true;
  std::lock_guard lock(m_guidanceMutex);
  m_guidance->SetApproach(std::move(approach));
}

routing::RouterResultCode WearRouter::FollowTrail(RouteType type, std::string const & map, uint32_t relation,
                                                  m2::PointD const & user, std::optional<m2::PointD> const & entry,
                                                  bool isReversed, bool fromStart)
{
  auto const id = GetRelation(map, relation);
  if (!id)
    return routing::RouterResultCode::RouteNotFound;
  std::shared_ptr<routing::Route> route, approach;
  if (entry)
  {
    auto const code = m_builder.BuildTrailRoute(ToVehicle(type), user, *id, entry, isReversed, route, &approach);
    KeepTrack(std::move(route), std::move(approach), type);
    return code;
  }
  // Where it is entered, chosen before any approach is built (wearable::ChooseTrailEntry), as
  // MWMWatchRouter.followTrail.
  auto lines = m_builder.BuildTrail(*id);
  std::erase_if(lines, [](auto const & line) { return line.size() < 2; });
  if (lines.empty())
    return routing::RouterResultCode::RouteNotFound;
  auto const line = wearable::ChooseTrailEntry(std::move(lines), user, fromStart, isReversed);
  auto const code = m_builder.BuildTrackWithApproach(ToVehicle(type), user, line.m_track, route, approach);
  KeepTrack(std::move(route), std::move(approach), type);
  m_entersAtNearest = line.m_entersAtNearest && code == routing::RouterResultCode::NoError;
  return code;
}

routing::RouterResultCode WearRouter::FollowTrack(RouteType type, std::vector<m2::PointD> const & track,
                                                  m2::PointD const & user, bool hasApproach, bool fromStart)
{
  kml::TrackGeometry line;
  line.reserve(track.size());
  for (auto const & point : track)
    line.emplace_back(point, geometry::kInvalidAltitude);
  std::shared_ptr<routing::Route> route, approach;
  if (!hasApproach)
  {
    auto const code = m_builder.BuildTrack(ToVehicle(type), user, line, route);
    KeepTrack(std::move(route), std::move(approach), type);
    return code;
  }
  // Where it is entered, chosen before the approach is built (wearable::ChooseTrackEntry); not for a recovered line
  // (no approach).
  auto const chosen = wearable::ChooseTrackEntry(line, user, fromStart);
  auto const code = m_builder.BuildTrackWithApproach(ToVehicle(type), user, chosen.m_track, route, approach);
  KeepTrack(std::move(route), std::move(approach), type);
  m_entersAtNearest = chosen.m_entersAtNearest && code == routing::RouterResultCode::NoError;
  return code;
}

void WearRouter::KeepWayBack(std::shared_ptr<routing::Route> route, std::vector<wearable::RouteBreak> breaks,
                             RouteType type)
{
  if (!route)
    return;
  KeepTrack(std::move(route), nullptr, type);
  std::lock_guard lock(m_guidanceMutex);
  m_guidance->SetBreaks(std::move(breaks));
}

routing::RouterResultCode WearRouter::FollowWayBack(RouteType type, std::vector<m2::PointD> const & line,
                                                    std::vector<size_t> const & breaks, m2::PointD const & user)
{
  std::shared_ptr<routing::Route> route;
  std::vector<wearable::RouteBreak> routeBreaks;
  auto const code = m_builder.BuildWayBack(ToVehicle(type), user, line, breaks, route, routeBreaks);
  KeepWayBack(std::move(route), std::move(routeBreaks), type);
  return code;
}

routing::RouterResultCode WearRouter::RebuildWayBack(m2::PointD const & user)
{
  if (!m_guidance)
    return routing::RouterResultCode::InternalError;
  std::shared_ptr<routing::Route> route;
  std::vector<wearable::RouteBreak> routeBreaks;
  auto const code = m_builder.RebuildWayBack(ToVehicle(m_type), user, *m_guidance, route, routeBreaks);
  KeepWayBack(std::move(route), std::move(routeBreaks), m_type);
  return code;
}

std::vector<wearable::RouteBreak> WearRouter::GetBreaks() const
{
  std::lock_guard lock(m_guidanceMutex);
  return m_guidance ? m_guidance->GetBreaks() : std::vector<wearable::RouteBreak>();
}

std::vector<uint32_t> WearRouter::GetGround() const
{
  std::lock_guard lock(m_guidanceMutex);
  return m_guidance ? wearable::GetGroundSegments(m_guidance->GetRoute()) : std::vector<uint32_t>();
}

std::vector<uint8_t> WearRouter::FindTrails(m2::PointD const & center, double radiusMeters)
{
  // A list to scroll on a watch.
  size_t constexpr kMaxTrails = 30;
  ByteWriter w;
  auto const trails = m_builder.FindTrails(center, radiusMeters, kMaxTrails);
  w.Raw(static_cast<int32_t>(trails.size()));
  for (auto const & trail : trails)
  {
    w.String(trail.m_relation.GetMwmName());
    w.Raw(static_cast<int32_t>(trail.m_relation.m_index));
    w.String(trail.m_name);
    w.Raw(ToTrailKind(trail.m_type));
    w.Raw(trail.m_color);
    w.Raw(trail.m_distanceMeters);
  }
  return w.Take();
}

std::vector<uint8_t> WearRouter::GetTrail(std::string const & map, uint32_t relation,
                                          std::optional<m2::PointD> const & entry)
{
  ByteWriter w;
  auto const id = GetRelation(map, relation);
  if (!id)
    return w.Take();
  auto const lines = m_builder.BuildTrail(*id);
  w.Raw(static_cast<int32_t>(lines.size()));
  for (auto const & line : lines)
  {
    std::vector<m2::PointD> points;
    points.reserve(line.size());
    for (auto const & point : line)
      points.push_back(point.GetPoint());
    w.LatLons(points);
  }
  // The heights are of the longest line, as it is followed without an entry.
  auto const longest =
      std::max_element(lines.begin(), lines.end(), [](auto const & l, auto const & r) { return l.size() < r.size(); });
  WriteElevation(w, longest == lines.end() ? wearable::ElevationProfile()
                                           : wearable::MakeElevationProfile(*longest, kRouteChartPoints));
  w.Raw(entry && longest != lines.end() ? wearable::GetDistanceAlong(*longest, *entry) : -1.0);
  return w.Take();
}

std::optional<wearable::TrailPoint> WearRouter::GetTrailPoint(std::string const & map, uint32_t relation,
                                                              m2::PointD const & user)
{
  auto const id = GetRelation(map, relation);
  if (!id)
    return {};
  return wearable::GetNearestTrailPoint(m_builder.BuildTrail(*id), user);
}

wearable::LoopRequest ToLoopRequest(RouteType type, ms::LatLon const & start, double lengthMeters, int climb,
                                    int surface, int side, ms::LatLon const & towards)
{
  wearable::LoopRequest request;
  request.m_type = ToVehicle(type);
  request.m_start = mercator::FromLatLon(start);
  request.m_lengthMeters = lengthMeters;
  request.m_climb = static_cast<wearable::LoopClimb>(climb);
  request.m_surface = static_cast<wearable::LoopSurface>(surface);
  if (side >= 0)
    request.m_side = side;
  if (!std::isnan(towards.m_lat))
    request.m_towards = mercator::FromLatLon(towards);
  return request;
}

std::vector<uint8_t> WearRouter::FindLoops(wearable::LoopRequest const & request,
                                           std::function<void(double)> const & onProgress)
{
  size_t constexpr kMaxLoops = 3;
  auto const loops = wearable::LoopGenerator(m_builder).Generate(request, kMaxLoops, onProgress);
  ByteWriter w;
  w.Raw(static_cast<int32_t>(loops.size()));
  for (auto const & loop : loops)
  {
    w.LatLons(loop.m_waypoints);
    for (size_t i = 0; i < loop.m_waypoints.size(); ++i)
    {
      // The road taken there, or what is around the point.
      auto const & name = loop.m_waypointNames[i];
      w.String(name.empty() ? wearable::GetNameNear(m_dataSource, loop.m_waypoints[i]) : name);
    }
    w.Raw(loop.m_lengthMeters);
    w.Raw(static_cast<double>(loop.m_ascentMeters));
    w.Raw(static_cast<int32_t>(loop.m_grade));
    w.LatLons(loop.m_outline);
  }
  return w.Take();
}

routing::RouterResultCode WearRouter::BuildApproach(m2::PointD const & user)
{
  if (!m_guidance)
    return routing::RouterResultCode::InternalError;
  std::shared_ptr<routing::Route> approach;
  auto const code =
      m_builder.BuildApproach(ToVehicle(m_type), user, m_guidance->GetRoute().GetPoly().GetPoints().front(), approach,
                              m_guidance->GetOffRouteCourse());
  std::lock_guard lock(m_guidanceMutex);
  m_guidance->OnApproachBuilt(code, std::move(approach));
  return code;
}

std::vector<uint8_t> WearRouter::Update(location::GpsInfo const & info)
{
  ByteWriter w;
  if (!m_guidance)
    return w.Take();
  std::unique_lock lock(m_guidanceMutex);
  auto state = m_guidance->Update(info);
  // The pace learned is kept for the next routes of the way of travel.
  if (auto const * pace = m_guidance->GetPace())
    if (auto * bands = GetPaceBands(m_type))
      *bands = pace->GetBands();
  lock.unlock();
  if (state.m_rebuilds)
    state.m_hasMapHere = m_builder.HasMapAt(mercator::FromLatLon(info.m_latitude, info.m_longitude));

  bool const onRoute = state.m_onRoute || state.m_isWander;
  bool const flags[] = {onRoute,          state.m_finished,        state.m_stopReached,    state.m_wrongWay,
                        state.m_snapped,  state.m_isOffRouteShown, state.m_onApproach,     state.m_routeStarted,
                        state.m_rebuilds, state.m_isBrief,         state.m_isTurnPanelDue, state.m_hasMapHere,
                        state.m_isInBreak};
  int32_t mask = 0;
  for (size_t i = 0; i < std::size(flags); ++i)
    mask |= flags[i] ? 1 << i : 0;
  w.Raw(mask);
  w.Raw(static_cast<int32_t>(state.m_notice));
  w.Raw(ToWatchTurn(state.m_turn, state.m_pedestrianTurn));
  w.Raw(ToWatchTurn(state.m_thenTurn, state.m_thenPedestrianTurn));
  w.Raw(static_cast<int32_t>(state.m_exitNum));
  w.Raw(state.m_distanceToTurnMeters);
  w.Raw(state.m_leftMeters);
  w.Raw(state.m_leftSeconds);
  w.Raw(state.m_distanceToEndMeters);
  w.Raw(state.m_completion);
  auto const shown = mercator::ToLatLon(state.m_shownPoint);
  w.Raw(shown.m_lat);
  w.Raw(shown.m_lon);
  w.Raw(state.m_routeBearing);
  w.Raw(state.m_rejoinDistanceMeters);
  w.Raw(state.m_rejoinBearing);
  w.Raw(state.m_metersToRouteShown.value_or(std::numeric_limits<double>::quiet_NaN()));
  w.Raw(state.m_metersToStop.value_or(std::numeric_limits<double>::quiet_NaN()));
  w.String(state.m_nextStreet);
  m_voice.SetUnits(measurement_utils::GetMeasurementUnits());
  w.String(m_voice.GetText(state, m_followsTrack));
  w.Raw(state.m_arrivalSeconds);
  return w.Take();
}

std::vector<uint8_t> WearRouter::FindAhead(std::vector<wearable::AheadMark> const & marks,
                                           std::vector<m2::PointD> const & stops, std::string const & language)
{
  ByteWriter w;
  if (!m_guidance)
    return w.Take();
  int8_t lang = StringUtf8Multilang::GetLangIndex(language);
  if (lang == StringUtf8Multilang::kUnsupportedLanguageCode)
    lang = StringUtf8Multilang::kDefaultCode;
  auto const points =
      wearable::route_ahead::FindAhead(m_dataSource, m_guidance->GetRoute().GetPoly().GetPoints(), marks, stops, lang);
  w.Raw(static_cast<int32_t>(points.size()));
  for (auto const & point : points)
  {
    w.Raw(static_cast<int32_t>(point.m_kind));
    w.String(point.m_name);
    auto const latLon = mercator::ToLatLon(point.m_point);
    w.Raw(latLon.m_lat);
    w.Raw(latLon.m_lon);
    w.Raw(point.m_routeMeters);
  }
  return w.Take();
}

double WearRouter::GetSeconds(double fromMeters, double toMeters) const
{
  std::lock_guard lock(m_guidanceMutex);
  return m_guidance ? m_guidance->GetSeconds(fromMeters, toMeters) : 0;
}

std::optional<wearable::Guidance::Way> WearRouter::GetWayTo(double routeMeters) const
{
  std::lock_guard lock(m_guidanceMutex);
  if (!m_guidance)
    return {};
  return m_guidance->GetWayTo(routeMeters);
}

void WearRouter::SetOuting(wearable::RestRatio::Outing const & outing)
{
  std::lock_guard lock(m_guidanceMutex);
  auto * rests = GetRests(m_type);
  if (!rests)
    return;
  rests->SetOuting(outing);
  if (!m_guidance)
    return;
  m_guidance->SetRestRatio(rests->Get());
  m_guidance->SetDoneMeters(outing.m_doneMeters);
}

double WearRouter::GetArrivalSeconds(wearable::RestRatio::Outing const & outing)
{
  SetOuting(outing);
  std::lock_guard lock(m_guidanceMutex);
  return m_guidance ? m_guidance->GetArrivalSeconds() : 0;
}

wearable::RestRatio * WearRouter::GetRests(RouteType type)
{
  return const_cast<wearable::RestRatio *>(std::as_const(*this).GetRests(type));
}

wearable::RestRatio const * WearRouter::GetRests(RouteType type) const
{
  switch (type)
  {
  case RouteType::Pedestrian: return &m_footRests;
  case RouteType::Bicycle: return &m_bicycleRests;
  default: return nullptr;
  }
}

wearable::PersonalPace::Bands * WearRouter::GetPaceBands(RouteType type)
{
  switch (type)
  {
  case RouteType::Pedestrian: return &m_footPace;
  case RouteType::Bicycle: return &m_bicyclePace;
  default: return nullptr;
  }
}

void WearRouter::KeepRoute(std::shared_ptr<routing::Route> route, RouteType type)
{
  auto pace = MakePace(*route, type);
  std::lock_guard lock(m_guidanceMutex);
  m_guidance.emplace(MakeGuidance(std::move(route), std::move(pace), type));
  m_otherWays.Reset();
  m_type = type;
  m_followsTrack = false;
  m_entersAtNearest = false;
}

std::optional<wearable::PersonalPace> WearRouter::MakePace(routing::Route const & route, RouteType type)
{
  auto const * bands = GetPaceBands(type);
  if (!bands)
    return {};
  // On a profile finer than the chart's, straight over bridges and through tunnels as it.
  auto const profile = wearable::MakeElevationProfile(route, kRoutePacePoints, m_builder.GetBridgesAndTunnels(route));
  if (profile.IsEmpty())
    return {};
  std::vector<double> const altitudes(profile.m_altitudes.begin(), profile.m_altitudes.end());
  std::vector<double> seconds;
  seconds.reserve(profile.m_distancesMeters.size());
  for (double const distance : profile.m_distancesMeters)
    seconds.push_back(wearable::route_ahead::GetTimeAt(route, distance));
  std::optional<wearable::PersonalPace> pace(std::in_place);
  pace->SetRoute(profile.m_distancesMeters, altitudes, seconds);
  pace->SetBands(*bands);
  return pace;
}

wearable::Guidance WearRouter::MakeGuidance(std::shared_ptr<routing::Route> route,
                                            std::optional<wearable::PersonalPace> pace, RouteType type) const
{
  wearable::Guidance guidance(std::move(route), ToVehicle(type));
  if (pace)
    guidance.SetPace(std::move(*pace));
  auto const * rests = GetRests(type);
  guidance.SetRestRatio(rests ? rests->Get() : 0);
  return guidance;
}

bool WearRouter::FindOtherWay()
{
  if (!m_guidance)
    return false;
  auto route = m_otherWays.Find(m_builder, *m_guidance);
  if (!route)
    return false;
  auto pace = MakePace(*route, m_type);
  std::lock_guard lock(m_guidanceMutex);
  m_otherWays.Add(MakeGuidance(std::move(route), std::move(pace), m_type));
  return true;
}

std::vector<uint8_t> WearRouter::GetOtherWays() const
{
  ByteWriter w;
  auto const ways = m_guidance ? m_otherWays.GetShown(*m_guidance) : std::vector<wearable::OtherWays::Shown>();
  w.Raw(static_cast<int32_t>(ways.size()));
  for (auto const & way : ways)
  {
    w.LatLons(way.m_line);
    w.Raw(static_cast<int32_t>(way.m_ownParts.size()));
    for (auto const & part : way.m_ownParts)
      w.LatLons(part);
    w.Raw(static_cast<int32_t>(way.m_moreMinutes));
  }
  return w.Take();
}

void WearRouter::ChooseOtherWay(size_t index)
{
  std::lock_guard lock(m_guidanceMutex);
  if (m_guidance)
    m_otherWays.Choose(index, *m_guidance);
}

std::string WearRouter::GetKnownRoads() const
{
  std::lock_guard lock(m_guidanceMutex);
  return m_guidance ? m_guidance->GetKnownRoads() : std::string();
}

void WearRouter::ClearOtherWays()
{
  std::lock_guard lock(m_guidanceMutex);
  m_otherWays.Clear();
}

std::vector<std::string> WearRouter::FindMissingMapsAlongRoute()
{
  if (!m_guidance)
    return {};
  std::vector<m2::PointD> line;
  if (auto const * approach = m_guidance->GetApproach())
    line = approach->GetPoly().GetPoints();
  auto const & route = m_guidance->GetRoute().GetPoly().GetPoints();
  line.insert(line.end(), route.begin(), route.end());
  return m_builder.FindMissingMapsAlong(line);
}

// The route's line, its distance and time at the user's pace; the approach's line, distance and time; the
// elevation (points, ascent, descent, lowest and highest, hiking and cycling grades); the surfaces and ways in
// meters, none for lines along no roads the maps know; the route's and the approach's time with the user's rests.
std::vector<uint8_t> WearRouter::GetRouteData() const
{
  ByteWriter w;
  if (!m_guidance)
    return w.Take();
  auto const & route = m_guidance->GetRoute();
  w.LatLons(route.GetPoly().GetPoints());
  double const total = route.GetTotalDistanceMeters();
  w.Raw(total);
  w.Raw(m_guidance->GetSeconds(0, total));

  auto const * approach = m_guidance->GetApproach();
  w.LatLons(approach ? approach->GetPoly().GetPoints() : std::vector<m2::PointD>());
  w.Raw(approach ? approach->GetTotalDistanceMeters() : 0.0);
  w.Raw(approach ? approach->GetTotalTimeSec() : 0.0);

  // Straight over bridges and through tunnels, not along the terrain under or over them.
  auto const profile = wearable::MakeElevationProfile(route, kRouteChartPoints, m_builder.GetBridgesAndTunnels(route));
  WriteElevation(w, profile);

  auto const composition = m_builder.GetComposition(route);
  WriteComposition(w, composition);
  w.Raw(m_guidance->GetPlannedArrivalSeconds());
  return w.Take();
}

std::vector<uint8_t> WearRouter::GetTrackComposition(std::vector<m2::PointD> const & track) const
{
  ByteWriter w;
  WriteComposition(w, wearable::GetTrackComposition(track, m_dataSource));
  return w.Take();
}

std::vector<uint8_t> WearRouter::GetWayComposition(std::vector<std::vector<m2::PointD>> const & stretches) const
{
  ByteWriter w;
  WriteComposition(w, wearable::GetWayComposition(stretches, m_dataSource));
  return w.Take();
}
}  // namespace wear
