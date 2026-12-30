#import "MWMWatchRouteDraft+Core.h"

#include "wearable/route_ends.hpp"

#include "geometry/mercator.hpp"

#include <optional>

// The Swift enums follow the core's by number.
#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchRouteEnd, wearable::RouteEnd, Start);
SAME_NUMBER(MWMWatchRouteEnd, wearable::RouteEnd, Finish);
SAME_NUMBER(MWMWatchRouteEnd, wearable::RouteEnd, Next);
SAME_NUMBER(MWMWatchRouteEnd, wearable::RouteEnd, LoopStart);
SAME_NUMBER(MWMWatchRouteEnd, wearable::RouteEnd, LoopTowards);
SAME_NUMBER(MWMWatchEndChoice, wearable::EndChoice, MyLocation);
SAME_NUMBER(MWMWatchEndChoice, wearable::EndChoice, OtherEnd);
SAME_NUMBER(MWMWatchEndChoice, wearable::EndChoice, OnMap);
SAME_NUMBER(MWMWatchEndChoice, wearable::EndChoice, Search);
SAME_NUMBER(MWMWatchEndChoice, wearable::EndChoice, Marks);
#undef SAME_NUMBER

namespace
{
m2::PointD ToMercator(CLLocationCoordinate2D coordinate)
{
  return mercator::FromLatLon(coordinate.latitude, coordinate.longitude);
}

std::optional<wearable::RoutePoint> ToCore(MWMWatchRoutePoint * point)
{
  if (!point)
    return {};
  return wearable::RoutePoint{ToMercator(point.coordinate), point.name.UTF8String};
}

MWMWatchRoutePoint * FromCore(std::optional<wearable::RoutePoint> const & point)
{
  if (!point)
    return nil;
  auto const latLon = mercator::ToLatLon(point->m_point);
  return [[MWMWatchRoutePoint alloc] initWithName:@(point->m_name.c_str())
                                       coordinate:CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon)];
}

MWMWatchRoutePoints * FromCore(wearable::RoutePoints const & route)
{
  NSMutableArray<MWMWatchRoutePoint *> * stops = [NSMutableArray array];
  for (auto const & stop : route.m_stops)
    [stops addObject:FromCore(std::optional(stop))];
  return [[MWMWatchRoutePoints alloc] initWithStart:FromCore(route.m_start)
                                              stops:stops
                                             finish:FromCore(route.m_finish)];
}
}  // namespace

@implementation MWMWatchRoutePoint

- (instancetype)initWithName:(NSString *)name coordinate:(CLLocationCoordinate2D)coordinate
{
  self = [super init];
  if (self)
  {
    _name = [name copy];
    _coordinate = coordinate;
  }
  return self;
}

@end

@implementation MWMWatchEndRow

- (instancetype)initWithRow:(wearable::EndRow const &)row
{
  self = [super init];
  if (self)
  {
    _choice = static_cast<MWMWatchEndChoice>(row.m_choice);
    _inUse = row.m_isInUse;
    _name = @(row.m_name.c_str());
    _letter = @(row.m_letter.c_str());
  }
  return self;
}

@end

@implementation MWMWatchRoutePoints

- (instancetype)initWithStart:(MWMWatchRoutePoint *)start
                        stops:(NSArray<MWMWatchRoutePoint *> *)stops
                       finish:(MWMWatchRoutePoint *)finish
{
  self = [super init];
  if (self)
  {
    _start = start;
    _stops = [stops copy];
    _finish = finish;
  }
  return self;
}

- (wearable::RoutePoints)points
{
  wearable::RoutePoints points{ToCore(_start), {}, ToCore(_finish)};
  for (MWMWatchRoutePoint * stop in _stops)
    points.m_stops.push_back(*ToCore(stop));
  return points;
}

- (NSArray<MWMWatchEndRow *> *)rowsOfEnd:(MWMWatchRouteEnd)end user:(MWMWatchRoutePoint *)user canLocate:(BOOL)canLocate
{
  NSMutableArray<MWMWatchEndRow *> * rows = [NSMutableArray array];
  for (auto const & row :
       wearable::GetEndRows(static_cast<wearable::RouteEnd>(end), [self points], ToCore(user), canLocate))
    [rows addObject:[[MWMWatchEndRow alloc] initWithRow:row]];
  return rows;
}

- (MWMWatchRoutePoints *)settingEnd:(MWMWatchRouteEnd)end
                                 to:(MWMWatchEndChoice)choice
                             picked:(MWMWatchRoutePoint *)picked
                               user:(MWMWatchRoutePoint *)user
{
  return FromCore(wearable::SetRouteEnd([self points], static_cast<wearable::RouteEnd>(end),
                                        static_cast<wearable::EndChoice>(choice), ToCore(picked), ToCore(user)));
}

- (MWMWatchRoutePoints *)reversedForUser:(MWMWatchRoutePoint *)user
{
  auto const route = wearable::GetReversed([self points], ToCore(user));
  return route ? FromCore(*route) : nil;
}

+ (BOOL)isSamePlace:(CLLocationCoordinate2D)a as:(CLLocationCoordinate2D)b
{
  return wearable::IsSamePlace(ToMercator(a), ToMercator(b));
}

@end
