#import "MWMWatchDataSource.h"
#import "LocaleTranslator.h"

#include <CoreApi/Framework.h>

#include "map/bookmark_manager.hpp"

#include "routing/turns_sound_settings.hpp"
#include "routing/turns_tts_text.hpp"

#include "storage/storage.hpp"

#include "platform/local_country_file.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/simplification.hpp"

#include "base/logging.hpp"

#include "defines.hpp"

#include <iterator>
#include <vector>

namespace
{
// Route and track points closer than this to the simplified line are dropped.
double constexpr kSimplificationMeters = 1;

std::vector<m2::PointD> Simplify(std::vector<m2::PointD> const & points)
{
  double const eps = mercator::MetersToMercator(kSimplificationMeters);
  std::vector<m2::PointD> simplified;
  SimplifyDP(points.begin(), points.end(), eps * eps, m2::SquaredDistanceFromSegmentToPoint(),
             [&](m2::PointD const & p) { simplified.push_back(p); });
  if (simplified.back() != points.back())
    simplified.push_back(points.back());
  return simplified;
}

template <class Points>
NSData * ToLatLonData(Points const & points)
{
  std::vector<float> latLons;
  latLons.reserve(points.size() * 2);
  for (m2::PointD const & point : points)
  {
    ms::LatLon const latLon = mercator::ToLatLon(point);
    latLons.push_back(static_cast<float>(latLon.m_lat));
    latLons.push_back(static_cast<float>(latLon.m_lon));
  }
  return [NSData dataWithBytes:latLons.data() length:latLons.size() * sizeof(float)];
}
}  // namespace

@implementation MWMWatchMapFile

- (instancetype)initWithId:(NSString *)mapId
                      name:(NSString *)name
                      path:(NSString *)path
                 sizeBytes:(int64_t)sizeBytes
                   version:(int64_t)version
{
  self = [super init];
  if (self)
  {
    _mapId = mapId;
    _name = name;
    _path = path;
    _sizeBytes = sizeBytes;
    _version = version;
  }
  return self;
}

@end

@implementation MWMWatchBookmarkCategoryInfo

- (instancetype)initWithId:(uint64_t)categoryId
                      name:(NSString *)name
            bookmarksCount:(NSInteger)bookmarksCount
               tracksCount:(NSInteger)tracksCount
{
  self = [super init];
  if (self)
  {
    _categoryId = categoryId;
    _name = name;
    _bookmarksCount = bookmarksCount;
    _tracksCount = tracksCount;
  }
  return self;
}

@end

@implementation MWMWatchBookmarkInfo

- (instancetype)initWithName:(NSString *)name latitude:(double)latitude longitude:(double)longitude argb:(uint32_t)argb
{
  self = [super init];
  if (self)
  {
    _name = name;
    _latitude = latitude;
    _longitude = longitude;
    _argb = argb;
  }
  return self;
}

@end

@implementation MWMWatchTrackInfo

- (instancetype)initWithName:(NSString *)name argb:(uint32_t)argb parts:(NSArray<NSData *> *)parts
{
  self = [super init];
  if (self)
  {
    _name = name;
    _argb = argb;
    _parts = parts;
  }
  return self;
}

@end

@implementation MWMWatchDataSource

+ (BOOL)hasRoute
{
  auto const & rm = GetFramework().GetRoutingManager();
  // A route that does not start at the user's position is RouteNoFollowing, which IsRouteBuilt() leaves out.
  return (rm.IsRouteBuilt() || rm.RoutingSession().IsNoFollowing()) && rm.IsRouteValid();
}

+ (NSData *)routePolyline
{
  if (!self.hasRoute)
    return nil;
  return ToLatLonData(Simplify(GetFramework().GetRoutingManager().GetRoutePolyline().GetPoints()));
}

+ (nullable MWMWatchMapFile *)mapFile:(platform::LocalCountryFile const &)file name:(std::string const &)name
{
  std::string path;
  if (file.GetDirectory().empty())
  {
    // Maps that come with the app, like World.
    try
    {
      path = GetPlatform().ReadPathForFile(file.GetCountryName() + DATA_FILE_EXTENSION);
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("No", file.GetCountryName(), e.Msg()));
      return nil;
    }
  }
  else
  {
    path = file.GetPath(MapFileType::Map);
  }
  uint64_t size = 0;
  Platform::GetFileSizeByFullPath(path, size);
  return [[MWMWatchMapFile alloc] initWithId:@(file.GetCountryName().c_str())
                                        name:@(name.c_str())
                                        path:@(path.c_str())
                                   sizeBytes:static_cast<int64_t>(size)
                                     version:file.GetVersion()];
}

+ (NSArray<MWMWatchMapFile *> *)mapFiles
{
  auto const & storage = GetFramework().GetStorage();
  NSMutableArray<MWMWatchMapFile *> * files = [NSMutableArray array];
  std::vector<storage::LocalFilePtr> maps;
  storage.GetLocalMaps(maps);
  for (auto const & map : maps)
  {
    if (!map || !map->OnDisk(MapFileType::Map))
      continue;
    if (MWMWatchMapFile * file = [self mapFile:*map name:storage.GetNodeLocalName(map->GetCountryName())])
      [files addObject:file];
  }

  // The World maps come with the app; downloaded copies, if any, are listed above.
  for (std::string const name : {WORLD_FILE_NAME, WORLD_COASTS_FILE_NAME})
  {
    if ([files indexOfObjectPassingTest:^BOOL(MWMWatchMapFile * file, NSUInteger, BOOL *) {
          return [file.mapId isEqualToString:@(name.c_str())];
        }] != NSNotFound)
      continue;
    if (MWMWatchMapFile * file = [self mapFile:platform::LocalCountryFile(std::string(), platform::CountryFile(name), 0)
                                          name:name])
      [files addObject:file];
  }
  return files;
}

+ (NSArray<MWMWatchBookmarkCategoryInfo *> *)bookmarkCategories
{
  auto const & bm = GetFramework().GetBookmarkManager();
  NSMutableArray<MWMWatchBookmarkCategoryInfo *> * categories = [NSMutableArray array];
  for (auto const groupId : bm.GetSortedBmGroupIdList())
  {
    auto const bookmarksCount = bm.GetUserMarkIds(groupId).size();
    auto const tracksCount = bm.GetTrackIds(groupId).size();
    if (bookmarksCount == 0 && tracksCount == 0)
      continue;
    [categories addObject:[[MWMWatchBookmarkCategoryInfo alloc] initWithId:groupId
                                                                      name:@(bm.GetCategoryName(groupId).c_str())
                                                            bookmarksCount:bookmarksCount
                                                               tracksCount:tracksCount]];
  }
  return categories;
}

+ (NSArray<MWMWatchBookmarkInfo *> *)bookmarksInCategory:(uint64_t)categoryId
{
  auto const & bm = GetFramework().GetBookmarkManager();
  NSMutableArray<MWMWatchBookmarkInfo *> * bookmarks = [NSMutableArray array];
  for (auto const markId : bm.GetUserMarkIds(categoryId))
  {
    auto const * bookmark = bm.GetBookmark(markId);
    if (!bookmark)
      continue;
    ms::LatLon const latLon = mercator::ToLatLon(bookmark->GetPivot());
    [bookmarks addObject:[[MWMWatchBookmarkInfo alloc] initWithName:@(bookmark->GetPreferredName().c_str())
                                                           latitude:latLon.m_lat
                                                          longitude:latLon.m_lon
                                                               argb:bookmark->GetColorForRendering().GetARGB()]];
  }
  return bookmarks;
}

+ (NSArray<MWMWatchTrackInfo *> *)tracksInCategory:(uint64_t)categoryId
{
  auto const & bm = GetFramework().GetBookmarkManager();
  NSMutableArray<MWMWatchTrackInfo *> * tracks = [NSMutableArray array];
  for (auto const trackId : bm.GetTrackIds(categoryId))
  {
    auto const * track = bm.GetTrack(trackId);
    if (!track)
      continue;
    NSMutableArray<NSData *> * parts = [NSMutableArray array];
    for (auto const & line : track->GetData().m_geometry.m_lines)
    {
      std::vector<m2::PointD> points;
      points.reserve(line.size());
      for (auto const & point : line)
        points.push_back(point.GetPoint());
      if (points.size() > 1)
        [parts addObject:ToLatLonData(Simplify(points))];
    }
    if (parts.count == 0)
      continue;
    [tracks addObject:[[MWMWatchTrackInfo alloc] initWithName:@(track->GetName().c_str())
                                                         argb:track->GetColor(0).GetARGB()
                                                        parts:parts]];
  }
  return tracks;
}

+ (NSString *)textOfTurn:(NSInteger)turn roundaboutExit:(NSInteger)exit
{
  using namespace routing::turns;
  static sound::GetTtsText const tts = []
  {
    sound::GetTtsText text;
    text.SetLocale(locale_translator::bcp47ToTwineLanguage(NSLocale.preferredLanguages.firstObject));
    return text;
  }();
  // MWMRouteTurnDirection has the core's numbers.
  auto const direction = static_cast<CarDirection>(turn);
  auto const exitNum = static_cast<uint8_t>(exit);
  auto const units = measurement_utils::GetMeasurementUnits();
  auto const text = [&](CarDirection direction, bool then)
  { return tts.GetTurnNotification({0 /* distanceUnits */, exitNum, then, direction, units}); };
  switch (direction)
  {
  // No words for these.
  case CarDirection::None:
  case CarDirection::StayOnRoundAbout:
  case CarDirection::StartAtEndOfStreet: return @"";
  case CarDirection::EnterRoundAbout:
    if (exit > 0)
      return @((text(direction, false) + " " + text(CarDirection::LeaveRoundAbout, true)).c_str());
    [[fallthrough]];
  default: return @(text(direction, false).c_str());
  }
}

@end
