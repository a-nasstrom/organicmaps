#import "MWMWatchMapsCatalog.h"

#include "wearable/maps_catalog.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

@implementation MWMWatchCatalogNode

- (instancetype)initWithNode:(wearable::MapsCatalog::Node const &)node
{
  self = [super init];
  if (self)
  {
    _nodeId = @(node.m_id.c_str());
    _name = @(node.m_name.c_str());
    _isMap = node.m_isMap;
    _sizeBytes = static_cast<int64_t>(node.m_sizeBytes);
    _mapsCount = node.m_mapsCount;
  }
  return self;
}

@end

@interface MWMWatchTerrainBlock ()
@property(nonatomic, readonly) wearable::MapsCatalog::TerrainBlock const & block;
@end

@implementation MWMWatchTerrainBlock
{
  wearable::MapsCatalog::TerrainBlock _block;
}

- (instancetype)initWithBlock:(wearable::MapsCatalog::TerrainBlock const &)block
{
  self = [super init];
  if (self)
  {
    _block = block;
    _blockId = @(block.m_id.c_str());
    _version = block.m_version;
    _sizeBytes = static_cast<int64_t>(block.m_sizeBytes);
    _fileUrl = @(wearable::MapsCatalog::GetTerrainFileUrl(block).c_str());
    _localPath = @(wearable::MapsCatalog::GetTerrainLocalPath(block).c_str());
  }
  return self;
}

- (wearable::MapsCatalog::TerrainBlock const &)block
{
  return _block;
}

@end

@implementation MWMWatchDownloadSet

- (instancetype)initWithSet:(wearable::MapsCatalog::DownloadSet const &)set
{
  self = [super init];
  if (self)
  {
    NSMutableArray<NSString *> * ids = [NSMutableArray arrayWithCapacity:set.m_files.size()];
    NSMutableArray<NSNumber *> * sizes = [NSMutableArray arrayWithCapacity:set.m_files.size()];
    for (auto const & file : set.m_files)
    {
      [ids addObject:@(file.m_downloadId.c_str())];
      [sizes addObject:@(static_cast<int64_t>(file.m_sizeBytes))];
    }
    _downloadIds = ids;
    _sizes = sizes;
    _restBytes = static_cast<int64_t>(set.m_restBytes);
  }
  return self;
}

@end

namespace
{
// Free bytes below 0 are unknown to the platform.
uint64_t FreeBytes(int64_t freeBytes)
{
  return freeBytes < 0 ? wearable::map_download::kUnknownFreeBytes : static_cast<uint64_t>(freeBytes);
}

NSArray<MWMWatchCatalogNode *> * ToNodes(std::vector<wearable::MapsCatalog::Node> const & nodes)
{
  NSMutableArray<MWMWatchCatalogNode *> * result = [NSMutableArray arrayWithCapacity:nodes.size()];
  for (auto const & node : nodes)
    [result addObject:[[MWMWatchCatalogNode alloc] initWithNode:node]];
  return result;
}
}  // namespace

@implementation MWMWatchMapsCatalog
{
  std::unique_ptr<wearable::MapsCatalog> _catalog;
}

+ (NSString *)metaServerURL
{
  return @(wearable::MapsCatalog::GetMetaServerUrl().c_str());
}

+ (NSArray<NSString *> *)serversFromMetaAnswer:(NSData *)answer
{
  std::string const json = answer ? std::string(static_cast<char const *>(answer.bytes), answer.length) : "";
  NSMutableArray<NSString *> * servers = [NSMutableArray array];
  for (auto const & server : wearable::MapsCatalog::GetServers(json))
    [servers addObject:@(server.c_str())];
  return servers;
}

+ (int64_t)missingBytes:(int64_t)bytes freeBytes:(int64_t)freeBytes
{
  return static_cast<int64_t>(wearable::map_download::GetMissingBytes(
      static_cast<uint64_t>(std::max<int64_t>(0, bytes)), FreeBytes(freeBytes)));
}

+ (NSString *)finishedNameOf:(NSString *)downloadId
{
  return @(wearable::map_download::GetFinishedName(downloadId.UTF8String).c_str());
}

+ (NSString *)downloadIdOfFinished:(NSString *)name
{
  auto const id = wearable::map_download::GetFinishedDownloadId(name.UTF8String);
  return id ? @(id->c_str()) : nil;
}

+ (MWMWatchLaunchFile)launchFileNamed:(NSString *)name
                                tasks:(NSSet<NSString *> *)taskIds
                                taken:(NSSet<NSString *> *)takenIds
{
  auto const toSet = [](NSSet<NSString *> * ids)
  {
    std::set<std::string> result;
    for (NSString * id in ids)
      result.insert(id.UTF8String);
    return result;
  };
  return static_cast<MWMWatchLaunchFile>(
      wearable::map_download::GetLaunchFile(name.UTF8String, toSet(taskIds), toSet(takenIds)));
}

+ (BOOL)stillFits:(int64_t)remainingBytes freeBytes:(int64_t)freeBytes
{
  return wearable::map_download::StillFits(static_cast<uint64_t>(std::max<int64_t>(0, remainingBytes)),
                                           FreeBytes(freeBytes));
}

+ (BOOL)isNewPercent:(int64_t)writtenBefore written:(int64_t)written total:(int64_t)total
{
  return wearable::map_download::IsNewPercent(static_cast<uint64_t>(std::max<int64_t>(0, writtenBefore)),
                                              static_cast<uint64_t>(std::max<int64_t>(0, written)),
                                              static_cast<uint64_t>(std::max<int64_t>(0, total)));
}

+ (MWMWatchDownloadFailure)failureWithHTTPStatus:(NSInteger)status
                                         offline:(BOOL)isOffline
                                    missingBytes:(int64_t)missingBytes
{
  return static_cast<MWMWatchDownloadFailure>(wearable::map_download::GetFailure(
      static_cast<int>(status), isOffline, static_cast<uint64_t>(std::max<int64_t>(0, missingBytes))));
}

+ (MWMWatchDownloadAnswer)answerWithHTTPStatus:(NSInteger)status range:(BOOL)isRange
{
  return static_cast<MWMWatchDownloadAnswer>(wearable::map_download::GetAnswer(static_cast<int>(status), isRange));
}

+ (BOOL)triesNextServer:(MWMWatchDownloadFailure)failure
{
  return wearable::map_download::TriesNextServer(static_cast<wearable::map_download::Failure>(failure));
}

+ (MWMWatchDownloadFailure)combine:(MWMWatchDownloadFailure)previous withAttempt:(MWMWatchDownloadFailure)attempt
{
  using wearable::map_download::Failure;
  return static_cast<MWMWatchDownloadFailure>(
      wearable::map_download::Combine(static_cast<Failure>(previous), static_cast<Failure>(attempt)));
}

+ (BOOL)canRetry:(MWMWatchDownloadFailure)failure
{
  return wearable::map_download::CanRetry(static_cast<wearable::map_download::Failure>(failure));
}

+ (BOOL)keepsPartial:(MWMWatchDownloadFailure)failure
{
  return wearable::map_download::KeepsPartial(static_cast<wearable::map_download::Failure>(failure));
}

+ (MWMWatchMapRow)localMapRowDamaged:(BOOL)isDamaged
                               known:(MWMWatchKnown)known
                            outdated:(BOOL)isOutdated
                            download:(MWMWatchDownloadState)download
{
  using namespace wearable::map_download;
  return static_cast<MWMWatchMapRow>(
      GetLocalMapRow(isDamaged, static_cast<Known>(known), isOutdated, static_cast<DownloadState>(download)));
}

+ (MWMWatchTap)localMapTapDamaged:(BOOL)isDamaged
                            known:(MWMWatchKnown)known
                         outdated:(BOOL)isOutdated
                         download:(MWMWatchDownloadState)download
                          failure:(MWMWatchDownloadFailure)failure
{
  using namespace wearable::map_download;
  return static_cast<MWMWatchTap>(GetLocalMapTap(isDamaged, static_cast<Known>(known), isOutdated,
                                                 static_cast<DownloadState>(download), static_cast<Failure>(failure)));
}

+ (MWMWatchDownloadState)activeStateChecking:(BOOL)isChecking hasNetwork:(BOOL)hasNetwork
{
  return static_cast<MWMWatchDownloadState>(wearable::map_download::GetActiveState(isChecking, hasNetwork));
}

+ (BOOL)isSilentAfter:(NSTimeInterval)seconds
{
  return wearable::map_download::IsSilent(seconds);
}

+ (NSString *)waitingKeyWithMobileData:(BOOL)allowsMobileData
{
  return @(wearable::map_download::GetWaitingKey(allowsMobileData).c_str());
}

+ (MWMWatchTap)downloadTap:(MWMWatchDownloadState)download
                   failure:(MWMWatchDownloadFailure)failure
                    stored:(BOOL)isStored
{
  using namespace wearable::map_download;
  return static_cast<MWMWatchTap>(
      GetDownloadTap(static_cast<DownloadState>(download), static_cast<Failure>(failure), isStored));
}

+ (BOOL)offersUpdateAllWithCountryMaps:(BOOL)hasCountryMaps updates:(BOOL)hasUpdates updating:(BOOL)isUpdating
{
  return wearable::map_download::OffersUpdateAll(hasCountryMaps, hasUpdates, isUpdating);
}

+ (NSString *)keyOfFailure:(MWMWatchDownloadFailure)failure
{
  return @(wearable::map_download::GetFailureKey(static_cast<wearable::map_download::Failure>(failure)).c_str());
}

- (instancetype)initWithLocale:(NSString *)locale
{
  self = [super init];
  if (self)
    _catalog = std::make_unique<wearable::MapsCatalog>(locale.UTF8String);
  return self;
}

- (int64_t)dataVersion
{
  return _catalog->GetDataVersion();
}

- (NSArray<MWMWatchCatalogNode *> *)childrenOf:(NSString *)nodeId
{
  return ToNodes(_catalog->GetChildren(nodeId ? nodeId.UTF8String : ""));
}

- (NSArray<MWMWatchCatalogNode *> *)search:(NSString *)query maxCount:(NSInteger)maxCount
{
  return ToNodes(_catalog->Search(query.UTF8String, static_cast<size_t>(maxCount)));
}

- (MWMWatchCatalogNode *)mapAt:(CLLocationCoordinate2D)coordinate
{
  auto const node = _catalog->GetMapAt(mercator::FromLatLon(coordinate.latitude, coordinate.longitude));
  return node ? [[MWMWatchCatalogNode alloc] initWithNode:*node] : nil;
}

- (MWMWatchCatalogNode *)mapWithId:(NSString *)mapId
{
  auto const node = _catalog->GetMap(mapId.UTF8String);
  return node ? [[MWMWatchCatalogNode alloc] initWithNode:*node] : nil;
}

- (NSString *)nameOf:(NSString *)mapId
{
  return @(_catalog->GetName(mapId.UTF8String).c_str());
}

- (NSString *)fileUrlOf:(NSString *)mapId
{
  return @(_catalog->GetFileUrl(mapId.UTF8String).c_str());
}

- (BOOL)checkFile:(NSString *)path ofMap:(NSString *)mapId
{
  return _catalog->CheckFile(mapId.UTF8String, path.UTF8String);
}

- (nullable MWMWatchCatalogNode *)nodeWithId:(NSString *)nodeId
{
  auto const node = _catalog->GetNode(nodeId.UTF8String);
  return node ? [[MWMWatchCatalogNode alloc] initWithNode:*node] : nil;
}

- (nullable MWMWatchCatalogNode *)countryOf:(NSString *)mapId
{
  auto const node = _catalog->GetCountry(mapId.UTF8String);
  return node ? [[MWMWatchCatalogNode alloc] initWithNode:*node] : nil;
}

- (NSArray<MWMWatchCatalogNode *> *)mapsIn:(NSString *)nodeId
{
  NSMutableArray<MWMWatchCatalogNode *> * maps = [NSMutableArray array];
  for (auto const & node : _catalog->GetMaps(nodeId.UTF8String))
    [maps addObject:[[MWMWatchCatalogNode alloc] initWithNode:node]];
  return maps;
}

- (NSArray<NSData *> *)bordersOf:(NSString *)mapId
{
  NSMutableArray<NSData *> * rings = [NSMutableArray array];
  for (auto const & ring : _catalog->GetBorders(mapId.UTF8String))
  {
    std::vector<float> latLons;
    latLons.reserve(ring.size() * 2);
    for (auto const & point : ring)
    {
      auto const latLon = mercator::ToLatLon(point);
      latLons.push_back(static_cast<float>(latLon.m_lat));
      latLons.push_back(static_cast<float>(latLon.m_lon));
    }
    [rings addObject:[NSData dataWithBytes:latLons.data() length:latLons.size() * sizeof(float)]];
  }
  return rings;
}

- (NSArray<MWMWatchTerrainBlock *> *)terrainBlocksOf:(NSString *)mapId
{
  NSMutableArray<MWMWatchTerrainBlock *> * blocks = [NSMutableArray array];
  for (auto const & block : _catalog->GetTerrainBlocks(mapId.UTF8String))
    [blocks addObject:[[MWMWatchTerrainBlock alloc] initWithBlock:block]];
  return blocks;
}

- (MWMWatchTerrainBlock *)terrainBlockWithId:(NSString *)blockId
{
  auto const block = _catalog->GetTerrainBlock(blockId.UTF8String);
  return block ? [[MWMWatchTerrainBlock alloc] initWithBlock:*block] : nil;
}

- (MWMWatchDownloadSet *)downloadSetOf:(NSArray<NSString *> *)downloadIds
                               present:(NSSet<NSString *> *)present
                                  kept:(NSDictionary<NSString *, NSNumber *> *)kept
                      terrainDirectory:(NSString *)terrainDirectory
{
  std::vector<std::string> ids;
  for (NSString * id in downloadIds)
    ids.emplace_back(id.UTF8String);
  std::set<std::string> presentIds;
  for (NSString * id in present)
    presentIds.emplace(id.UTF8String);
  std::map<std::string, uint64_t> keptBytes;
  for (NSString * id in kept)
    keptBytes[id.UTF8String] = static_cast<uint64_t>(std::max<int64_t>(0, kept[id].longLongValue));
  return [[MWMWatchDownloadSet alloc]
      initWithSet:_catalog->GetDownloadSet(ids, presentIds, keptBytes, terrainDirectory.UTF8String)];
}

- (int64_t)shownSizeOf:(NSString *)nodeId
               present:(NSSet<NSString *> *)present
      terrainDirectory:(NSString *)terrainDirectory
{
  std::set<std::string> ids;
  for (NSString * id in present)
    ids.insert(id.UTF8String);
  return static_cast<int64_t>(_catalog->GetShownSize(nodeId.UTF8String, ids, terrainDirectory.UTF8String));
}

- (NSString *)partialNameOf:(NSString *)downloadId
{
  return @(_catalog->GetPartialName(downloadId.UTF8String).c_str());
}

- (NSString *)downloadIdOfPartial:(NSString *)name
{
  auto const id = _catalog->GetPartialDownloadId(name.UTF8String);
  return id ? @(id->c_str()) : nil;
}

- (BOOL)checkTerrainFile:(NSString *)path block:(MWMWatchTerrainBlock *)block
{
  return _catalog->CheckTerrainFile(block.block, path.UTF8String);
}

@end
