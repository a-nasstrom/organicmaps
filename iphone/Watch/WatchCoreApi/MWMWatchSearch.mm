#import "MWMWatchSearch.h"

#import "MWMWatchMap+Core.h"

#include "wearable/place_search.hpp"

#include "geometry/mercator.hpp"

#include <memory>

namespace
{
// Around the map's center, as the phone's viewport: results there rank higher.
double constexpr kViewportMeters = 5000;
}  // namespace

@implementation MWMWatchFoundPlace

- (instancetype)initWithPlace:(wearable::FoundPlace const &)found
{
  self = [super init];
  if (self)
  {
    _name = @(found.m_name.c_str());
    _type = @(found.m_type.c_str());
    _address = @(found.m_address.c_str());
    _isClosed = found.m_isClosed;
    ms::LatLon const latLon = mercator::ToLatLon(found.m_point);
    _coordinate = CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
    if (found.m_featureId.IsValid())
      _place = [[MWMWatchPlace alloc] initWithName:found.m_name
                                          mercator:found.m_point
                                        distancePx:0
                                         featureId:found.m_featureId];
  }
  return self;
}

@end

@implementation MWMWatchSearch
{
  std::unique_ptr<wearable::PlaceSearch> _search;
  /// Results of an older search are dropped.
  NSUInteger _searchNumber;
}

+ (NSArray<NSString *> *)categoryKeys
{
  NSMutableArray<NSString *> * keys = [NSMutableArray array];
  for (auto const & key : wearable::PlaceSearch::GetCategoryKeys())
    [keys addObject:@(key.c_str())];
  return keys;
}

- (instancetype)initWithMap:(MWMWatchMap *)map languageTag:(NSString *)languageTag
{
  self = [super init];
  if (self)
    _search = std::make_unique<wearable::PlaceSearch>(map.framework.GetDataSource(), languageTag.UTF8String);
  return self;
}

- (void)mapsChanged
{
  _search->OnMapsChanged();
}

- (void)search:(NSString *)query
    isCategory:(BOOL)isCategory
        center:(CLLocationCoordinate2D)center
      position:(CLLocation *)position
    completion:(void (^)(NSArray<MWMWatchFoundPlace *> *, BOOL))completion
{
  NSUInteger const number = ++_searchNumber;
  std::optional<m2::PointD> point;
  if (position)
    point = mercator::FromLatLon(position.coordinate.latitude, position.coordinate.longitude);
  auto const viewport =
      mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(center.latitude, center.longitude), kViewportMeters);
  __weak MWMWatchSearch * weakSelf = self;
  _search->Search(query.UTF8String, isCategory, point, viewport,
                  [weakSelf, number, completion](std::vector<wearable::FoundPlace> results, bool finished)
  {
    NSMutableArray<MWMWatchFoundPlace *> * places = [NSMutableArray arrayWithCapacity:results.size()];
    for (auto const & result : results)
      [places addObject:[[MWMWatchFoundPlace alloc] initWithPlace:result]];
    dispatch_async(dispatch_get_main_queue(), ^{
      MWMWatchSearch * search = weakSelf;
      if (search && search->_searchNumber == number)
        completion(places, finished);
    });
  });
}

- (void)cancel
{
  ++_searchNumber;
  _search->Cancel();
}

@end
