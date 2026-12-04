#import "MWMWatchMapsCatalog.h"

#include "wearable/maps_catalog.hpp"

#include "geometry/mercator.hpp"

#include <memory>
#include <string>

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

namespace
{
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

- (NSString *)fileUrlOf:(NSString *)mapId
{
  return @(_catalog->GetFileUrl(mapId.UTF8String).c_str());
}

- (BOOL)checkFile:(NSString *)path ofMap:(NSString *)mapId
{
  return _catalog->CheckFile(mapId.UTF8String, path.UTF8String);
}

@end
