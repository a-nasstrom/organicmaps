#pragma once

#include "wearable/guidance.hpp"
#include "wearable/other_ways.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_ahead.hpp"
#include "wearable/route_aside.hpp"
#include "wearable/route_builder.hpp"
#include "wearable/route_draft.hpp"
#include "wearable/route_generator.hpp"
#include "wearable/voice_notices.hpp"

#include "routing/routing_callbacks.hpp"
#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include "indexer/feature_decl.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wear
{
// The ways of travel of the watch apps (MWMWatchRouteType), RouteType.code in Kotlin: the ruler is straight lines
// timed as a walk. Kept in settings, journals and files: 2 was the car and 3 public transport, gone from the watches.
enum class RouteType : int32_t
{
  Pedestrian = 0,
  Bicycle = 1,
  Ruler = 4,
};

routing::VehicleType ToVehicle(RouteType type);

// As LoopRequest in Kotlin has it: the climb and the surface by their places in the core's, the side negative for any,
// NaN without a point to go towards.
wearable::LoopRequest ToLoopRequest(RouteType type, ms::LatLon const & start, double lengthMeters, int climb,
                                    int surface, int side, ms::LatLon const & towards);

// What MWMWatchRouter does on watchOS: builds a route through the points with wearable::RouteBuilder, the
// approach to its start from the user, keeps it in a wearable::Guidance with the user's pace for its time and
// guides along it. One thread builds and updates (the app's router thread); Cancel, GetSeconds and the voice's fixed
// texts from any.
class WearRouter
{
public:
  explicit WearRouter(DataSource & dataSource);

  void SetCountries(std::vector<std::string> countries) { m_builder.SetCountries(std::move(countries)); }
  // The kept paces and rests (wearable::ToKeptText) on foot and by bicycle; empty for none yet.
  void SetPaces(std::string const & foot, std::string const & bicycle);

  std::string GetPace(bool bicycle) const
  {
    std::lock_guard lock(m_guidanceMutex);
    return wearable::ToKeptText(bicycle ? m_bicyclePace : m_footPace, bicycle ? m_bicycleRests : m_footRests);
  }

  // Through the checkpoints: the start, the stops, the finish. With a user position, the approach from it. The
  // route kept before stays when none is built: the guidance goes on along it. isGoingOn: the user goes on the way they
  // go, a stop skipped, and is not turned around where the way on is about as short. knownRoads: of a recovered outing
  // (GetKnownRoads as it was kept), empty for a route planned; on the way those of the route kept hold.
  routing::RouterResultCode Build(RouteType type, std::vector<m2::PointD> checkpoints,
                                  std::optional<m2::PointD> const & user, bool isGoingOn = false,
                                  std::string knownRoads = {});
  // Along a trail of the map data (its map's name and the relation's number there), from the tapped entry when given,
  // in its direction or reversed; along a track from its first point. Both with the approach from the user.
  // Far from its start and much nearer one of its lines (wearable::ChooseTrailEntry, ChooseTrackEntry), entered at
  // the nearest point, unless `fromStart` or an entry is given (EntersAtNearest tells it).
  routing::RouterResultCode FollowTrail(RouteType type, std::string const & map, uint32_t relation,
                                        m2::PointD const & user, std::optional<m2::PointD> const & entry,
                                        bool isReversed, bool fromStart = false);
  // Without an approach, the track is entered from the user straight at its first point: a recovered navigation's
  // line from where it goes on (wearable::GetResumeLine), with no way back to a start behind (C0-1).
  routing::RouterResultCode FollowTrack(RouteType type, std::vector<m2::PointD> const & track, m2::PointD const & user,
                                        bool hasApproach, bool fromStart = false);
  // Along a way back (wearable::GetWayBack's line and breaks), always from its first point
  // (wearable::RouteBuilder::BuildWayBack): one track, its breaks over the map's roads and paths.
  routing::RouterResultCode FollowWayBack(RouteType type, std::vector<m2::PointD> const & line,
                                          std::vector<size_t> const & breaks, m2::PointD const & user);
  // Off the way in a break (State::m_rebuilds with m_isInBreak): a new way over it; the kept one stays when none is
  // found.
  routing::RouterResultCode RebuildWayBack(m2::PointD const & user);
  // The breaks of the way back kept, to be drawn as an approach; empty for any other route.
  std::vector<wearable::RouteBreak> GetBreaks() const;
  // The segments of the route kept over the ground (wearable::GetGroundSegments).
  std::vector<uint32_t> GetGround() const;
  // The trail or track kept was entered at its nearest point, not its start.
  bool EntersAtNearest() const { return m_entersAtNearest; }
  void Cancel() { m_builder.Cancel(); }
  // A new approach from where the user is, the route kept.
  routing::RouterResultCode BuildApproach(m2::PointD const & user);
  void Clear();
  // As MWMWatchRouter's: another way than the route kept (wearable::OtherWays), looked for as long as the route itself
  // is built; false when there is no other good one or by Cancel.
  bool MayHaveOtherWays() const { return m_guidance && m_otherWays.MayHaveWays(); }
  bool FindOtherWay();
  // See FoundWays in Kotlin.
  std::vector<uint8_t> GetOtherWays() const;
  // It becomes the route, and that one takes its place.
  void ChooseOtherWay(size_t index);
  // Those the route kept is another way than (wearable::Guidance::GetKnownRoads); empty for a usual one.
  std::string GetKnownRoads() const;
  void ClearOtherWays();
  // Another route is built in place of the one planned, kept meanwhile (wearable::RouteAside); once it is there, the
  // kept one goes; without it the kept one is followed again.
  void PutAside();
  void DropAside();
  void TakeBack();

  // The guidance at a position, see NavigationState.read in Kotlin for the layout; empty without a route.
  std::vector<uint8_t> Update(location::GpsInfo const & info);

  // A locale of data/sound-strings.
  void SetVoiceLocale(std::string const & locale) { m_voice.SetLocale(locale); }
  std::string GetRecalculatingText() const { return m_voice.GetRecalculatingText(); }
  std::string GetArrivedText() const { return m_voice.GetArrivedText(); }

  // What lies ahead on the route, see AheadPoint.readAll in Kotlin; `language` names the objects.
  std::vector<uint8_t> FindAhead(std::vector<wearable::AheadMark> const & marks, std::vector<m2::PointD> const & stops,
                                 std::string const & language);
  // At the user's pace between two distances of the route.
  double GetSeconds(double fromMeters, double toMeters) const;
  // From the user to a place this far along the route (wearable::Guidance::GetWayTo); none without a route.
  std::optional<wearable::Guidance::Way> GetWayTo(double routeMeters) const;
  // The workout's outing so far, before each position (wearable::RestRatio::GetOuting): the rests the arrival counts,
  // learned for the way of travel.
  void SetOuting(wearable::RestRatio::Outing const & outing);
  // The arrival with the rests now, the outing set first (wearable::Guidance::GetArrivalSeconds): each second while the
  // workout is paused, as no position comes then; 0 without a route. From any thread.
  double GetArrivalSeconds(wearable::RestRatio::Outing const & outing);

  // The route kept by the last build, see WriteRoute in WearRouterJni.cpp; empty without one.
  std::vector<uint8_t> GetRouteData() const;
  std::vector<std::string> FindMissingMaps(std::vector<m2::PointD> const & checkpoints)
  {
    return m_builder.FindMissingMaps(checkpoints);
  }
  std::vector<std::string> FindMissingMapsAlong(std::vector<m2::PointD> const & line)
  {
    return m_builder.FindMissingMapsAlong(line);
  }

  // The surfaces and the ways a recorded track went along, see Composition.read in Kotlin.
  std::vector<uint8_t> GetTrackComposition(std::vector<m2::PointD> const & track) const;
  // A workout's counted way: its stretches each scaled to its length (wearable::GetWayComposition).
  std::vector<uint8_t> GetWayComposition(std::vector<std::vector<m2::PointD>> const & stretches) const;

  // See Trail.readAll and TrailShape.read in Kotlin for the layouts.
  std::vector<uint8_t> FindTrails(m2::PointD const & center, double radiusMeters);
  std::vector<uint8_t> GetTrail(std::string const & map, uint32_t relation, std::optional<m2::PointD> const & entry);
  // "To here" of the trail; none when it cannot be read.
  std::optional<wearable::TrailPoint> GetTrailPoint(std::string const & map, uint32_t relation,
                                                    m2::PointD const & user);
  // See Loop.readAll in Kotlin.
  std::vector<uint8_t> FindLoops(wearable::LoopRequest const & request, std::function<void(double)> const & onProgress);

  // Under the approach and the route.
  std::vector<std::string> FindMissingMapsAlongRoute();

  // A leg of a route by points, by itself: the route kept stays; none when cancelled.
  std::optional<wearable::RouteDraft::Leg> FindDraftLeg(RouteType type, m2::PointD const & from, m2::PointD const & to)
  {
    auto const vehicle = type == RouteType::Ruler ? std::nullopt : std::optional(ToVehicle(type));
    return wearable::FindDraftLeg(m_builder, vehicle, from, to);
  }

private:
  void KeepRoute(std::shared_ptr<routing::Route> route, RouteType type);
  // At the user's pace on its grades, learned on earlier routes; none without heights or for the ruler.
  std::optional<wearable::PersonalPace> MakePace(routing::Route const & route, RouteType type);
  // Under the guidance's lock, for the rests.
  wearable::Guidance MakeGuidance(std::shared_ptr<routing::Route> route, std::optional<wearable::PersonalPace> pace,
                                  RouteType type) const;
  // A track or a trail is followed, not built again off it.
  void KeepTrack(std::shared_ptr<routing::Route> route, std::shared_ptr<routing::Route> approach, RouteType type);
  void KeepWayBack(std::shared_ptr<routing::Route> route, std::vector<wearable::RouteBreak> breaks, RouteType type);
  std::optional<FeatureID> GetRelation(std::string const & map, uint32_t relation) const;
  wearable::PersonalPace::Bands * GetPaceBands(RouteType type);
  wearable::RestRatio * GetRests(RouteType type);
  wearable::RestRatio const * GetRests(RouteType type) const;

  DataSource & m_dataSource;
  wearable::RouteBuilder m_builder;
  // The route planned while another is built, with its way of travel.
  struct Planned
  {
    wearable::Guidance m_guidance;
    RouteType m_type;
    bool m_followsTrack;
    wearable::OtherWays m_otherWays;
  };
  wearable::RouteAside<Planned> m_aside;
  // The guidance's pace is read from the main thread while the router's one learns it.
  mutable std::mutex m_guidanceMutex;
  std::optional<wearable::Guidance> m_guidance;
  // Changed under the guidance's lock.
  wearable::OtherWays m_otherWays;
  wearable::VoiceNotices m_voice;
  RouteType m_type = RouteType::Pedestrian;
  bool m_followsTrack = false;
  bool m_entersAtNearest = false;
  wearable::PersonalPace::Bands m_footPace;
  wearable::PersonalPace::Bands m_bicyclePace;
  // The rests on foot and by bicycle, under the guidance's lock.
  wearable::RestRatio m_footRests;
  wearable::RestRatio m_bicycleRests;
};
}  // namespace wear
