#import "MWMWatchRouteDraft+Core.h"

#include "wearable/pick_point.hpp"

#include "geometry/mercator.hpp"

#include <optional>
#include <utility>
#include <vector>

// The Swift enums follow the core's by number.
#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchDraftCross, wearable::RouteDraft::Cross, Back);
SAME_NUMBER(MWMWatchDraftCross, wearable::RouteDraft::Cross, Ask);
SAME_NUMBER(MWMWatchDraftCross, wearable::RouteDraft::Cross, End);
SAME_NUMBER(MWMWatchDraftTitle, wearable::RouteDraft::Card::Title, Point);
SAME_NUMBER(MWMWatchDraftTitle, wearable::RouteDraft::Card::Title, Length);
SAME_NUMBER(MWMWatchDraftDetails, wearable::RouteDraft::Card::Details, TapMap);
SAME_NUMBER(MWMWatchDraftDetails, wearable::RouteDraft::Card::Details, Text);
SAME_NUMBER(MWMWatchDraftDetails, wearable::RouteDraft::Card::Details, NoWay);
SAME_NUMBER(MWMWatchDraftDetails, wearable::RouteDraft::Card::Details, NoMap);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, Search);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, Accept);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, Build);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, Remove);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, OfStart);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, FromFirstPoint);
SAME_NUMBER(MWMWatchDraftButton, wearable::RouteDraft::Card::Button, BuildFromFirstPoint);
SAME_NUMBER(MWMWatchDraftOtherStart, wearable::RouteDraft::Card::OtherStart, None);
SAME_NUMBER(MWMWatchDraftOtherStart, wearable::RouteDraft::Card::OtherStart, User);
SAME_NUMBER(MWMWatchDraftOtherStart, wearable::RouteDraft::Card::OtherStart, FirstPoint);
#undef SAME_NUMBER

namespace
{
CLLocationCoordinate2D ToCoordinate(m2::PointD const & point)
{
  auto const latLon = mercator::ToLatLon(point);
  return CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
}

m2::PointD ToPoint(CLLocationCoordinate2D coordinate)
{
  return mercator::FromLatLon(coordinate.latitude, coordinate.longitude);
}

NSData * ToFloats(std::vector<m2::PointD> const & points)
{
  std::vector<float> latLons;
  latLons.reserve(points.size() * 2);
  for (auto const & point : points)
  {
    auto const latLon = mercator::ToLatLon(point);
    latLons.push_back(static_cast<float>(latLon.m_lat));
    latLons.push_back(static_cast<float>(latLon.m_lon));
  }
  return [NSData dataWithBytes:latLons.data() length:latLons.size() * sizeof(float)];
}
}  // namespace

@implementation MWMWatchDraftCard

- (instancetype)initWithCard:(wearable::RouteDraft::Card const &)card
{
  self = [super init];
  if (self)
  {
    _title = static_cast<MWMWatchDraftTitle>(card.m_title);
    _details = static_cast<MWMWatchDraftDetails>(card.m_details);
    _button = static_cast<MWMWatchDraftButton>(card.m_button);
    _enabled = card.m_isEnabled;
    _otherStart = static_cast<MWMWatchDraftOtherStart>(card.m_otherStart);
    _canGoBack = card.m_canGoBack;
    _fromUser = card.m_isFromUser;
    _locating = card.m_isLocating;
    _letter = @(card.m_letter.c_str());
    _length = @(card.m_length.c_str());
    _text = @(card.m_text.c_str());
  }
  return self;
}

@end

@implementation MWMWatchDraftMark

- (instancetype)initWithMark:(wearable::RouteDraft::Mark const &)mark
{
  self = [super init];
  if (self)
  {
    _coordinate = ToCoordinate(mark.m_point);
    _letter = @(mark.m_letter.c_str());
    _chosen = mark.m_isChosen;
  }
  return self;
}

@end

@implementation MWMWatchDraftLine

- (instancetype)initWithLine:(wearable::DraftLine const &)line
{
  self = [super init];
  if (self)
  {
    _latLons = ToFloats(line.m_points);
    _dashed = line.m_isDashed;
  }
  return self;
}

@end

@implementation MWMWatchDraftLegToFind

- (instancetype)initWithLeg:(wearable::RouteDraft::LegToFind const &)leg
{
  self = [super init];
  if (self)
  {
    _identifier = leg.m_id;
    _from = ToCoordinate(leg.m_from);
    _to = ToCoordinate(leg.m_to);
  }
  return self;
}

@end

@implementation MWMWatchDraftLeg
{
@public
  wearable::RouteDraft::Leg _leg;
}

- (instancetype)initWithLeg:(wearable::RouteDraft::Leg &&)leg
{
  self = [super init];
  if (self)
    _leg = std::move(leg);
  return self;
}

@end

@implementation MWMWatchRouteDraft
{
  std::optional<wearable::RouteDraft> _draft;
}

+ (NSTimeInterval)buttonGuardSeconds
{
  return wearable::RouteDraft::kButtonGuardSeconds;
}

+ (double)tapReachPoints
{
  return wearable::kPickSnapPoints;
}

- (instancetype)initWithStart:(CLLocationCoordinate2D)start name:(NSString *)name
{
  self = [super init];
  if (self)
    _draft.emplace(wearable::RouteDraft::Point{ToPoint(start), name.UTF8String});
  return self;
}

- (BOOL)setUser:(CLLocationCoordinate2D)user
{
  return _draft->SetUser(ToPoint(user));
}

- (void)setCanLocate:(BOOL)canLocate
{
  _draft->SetCanLocate(canLocate);
}

- (BOOL)startsAtUser
{
  return _draft->StartsAtUser();
}

- (void)setStartsAtUser:(BOOL)startsAtUser
{
  _draft->SetStartsAtUser(startsAtUser);
}

- (void)tapAt:(CLLocationCoordinate2D)finger
    radiusMeters:(double)radiusMeters
           place:(CLLocationCoordinate2D)place
            name:(NSString *)name
{
  auto const reach =
      mercator::RectByCenterLatLonAndSizeInMeters(finger.latitude, finger.longitude, radiusMeters).SizeX() / 2;
  _draft->Tap(ToPoint(finger), reach, {ToPoint(place), name.UTF8String});
}

- (void)putAt:(CLLocationCoordinate2D)place name:(NSString *)name
{
  _draft->Put({ToPoint(place), name.UTF8String});
}

- (BOOL)canPut
{
  return _draft->CanPut();
}

- (void)accept
{
  _draft->Accept();
}

- (void)remove
{
  _draft->Remove();
}

- (BOOL)isEmpty
{
  return _draft->IsEmpty();
}

- (MWMWatchDraftCross)cross
{
  return static_cast<MWMWatchDraftCross>(_draft->GetCross());
}

- (void)back
{
  _draft->Back();
}

- (NSArray<MWMWatchRoutePoint *> *)routeRound:(BOOL)isRound
{
  NSMutableArray<MWMWatchRoutePoint *> * result = [NSMutableArray array];
  for (auto const & point : _draft->GetRoute(isRound))
    [result addObject:[[MWMWatchRoutePoint alloc] initWithName:@(point.m_name.c_str())
                                                    coordinate:ToCoordinate(point.m_point)]];
  return result;
}

- (BOOL)asksForStart
{
  return _draft->AsksForStart();
}

- (void)waitForUserRound:(BOOL)isRound
{
  _draft->WaitForUser(isRound);
}

- (void)stopWaiting
{
  _draft->StopWaiting();
}

- (BOOL)isWaiting
{
  return _draft->IsWaiting();
}

- (BOOL)isRoundAwaited
{
  return _draft->IsRoundAwaited();
}

- (NSNumber *)takeAwaited
{
  auto const isRound = _draft->TakeAwaited();
  return isRound ? @(*isRound) : nil;
}

- (MWMWatchRoutePoints *)makeRouteRound:(BOOL)isRound fromFirstPoint:(BOOL)isFromFirstPoint
{
  auto const toPoint = [](wearable::RouteDraft::Point const & point)
  { return [[MWMWatchRoutePoint alloc] initWithName:@(point.m_name.c_str()) coordinate:ToCoordinate(point.m_point)]; };
  auto const route = _draft->MakeRoute(isRound, isFromFirstPoint);
  NSMutableArray<MWMWatchRoutePoint *> * stops = [NSMutableArray array];
  for (auto const & stop : route.m_stops)
    [stops addObject:toPoint(stop)];
  return [[MWMWatchRoutePoints alloc] initWithStart:route.m_start ? toPoint(*route.m_start) : nil
                                              stops:stops
                                             finish:route.m_finish ? toPoint(*route.m_finish) : nil];
}

- (void)setRoute:(MWMWatchRoutePoints *)route
{
  _draft->SetRoute([route points]);
}

- (NSArray<MWMWatchDraftMark *> *)marks
{
  NSMutableArray<MWMWatchDraftMark *> * result = [NSMutableArray array];
  for (auto const & mark : _draft->GetMarks())
    [result addObject:[[MWMWatchDraftMark alloc] initWithMark:mark]];
  return result;
}

- (MWMWatchDraftMark *)pin
{
  auto const pin = _draft->GetPin();
  return pin ? [[MWMWatchDraftMark alloc] initWithMark:*pin] : nil;
}

- (NSArray<MWMWatchDraftLine *> *)lines
{
  NSMutableArray<MWMWatchDraftLine *> * result = [NSMutableArray array];
  for (auto const & line : _draft->GetLines())
    [result addObject:[[MWMWatchDraftLine alloc] initWithLine:line]];
  return result;
}

- (NSData *)outline
{
  return ToFloats(_draft->GetOutline());
}

- (MWMWatchDraftCard *)card
{
  return [[MWMWatchDraftCard alloc] initWithCard:_draft->GetCard()];
}

- (MWMWatchDraftLegToFind *)legToFind
{
  auto const leg = _draft->GetLegToFind();
  return leg ? [[MWMWatchDraftLegToFind alloc] initWithLeg:*leg] : nil;
}

- (BOOL)isAwaited:(uint32_t)legIdentifier
{
  return _draft->IsAwaited(legIdentifier);
}

- (BOOL)setLeg:(MWMWatchDraftLeg *)leg forIdentifier:(uint32_t)identifier
{
  return _draft->SetLeg(identifier, wearable::RouteDraft::Leg(leg->_leg));
}

- (void)forgetLegs
{
  _draft->ForgetLegs();
}

@end
