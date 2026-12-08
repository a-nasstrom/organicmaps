#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// A map to download or a group of them.
NS_SWIFT_NAME(WatchCatalogNode)
NS_SWIFT_SENDABLE
@interface MWMWatchCatalogNode : NSObject
@property(nonatomic, readonly) NSString * nodeId;
@property(nonatomic, readonly) NSString * name;
/// A file to download, not a group.
@property(nonatomic, readonly) BOOL isMap;
@property(nonatomic, readonly) int64_t sizeBytes;
@property(nonatomic, readonly) NSInteger mapsCount;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A terrain file (.twm) for contour lines and hill shading, versioned apart from the maps.
NS_SWIFT_NAME(WatchTerrainBlock)
NS_SWIFT_SENDABLE
@interface MWMWatchTerrainBlock : NSObject
/// Like "N45E012".
@property(nonatomic, readonly) NSString * blockId;
@property(nonatomic, readonly) int64_t version;
@property(nonatomic, readonly) int64_t sizeBytes;
/// The file relative to a server, like "terrain/261104/N45E012.twm".
@property(nonatomic, readonly) NSString * fileUrl;
/// Where it is kept relative to the terrain directory, like "261104/N45E012.twm", as on the phone.
@property(nonatomic, readonly) NSString * localPath;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The maps the watch can download by itself, from countries.json of the app's data version. Not
/// thread safe: use it from one queue; finding the map at a point loads the borders on the first call.
NS_SWIFT_NAME(WatchMapsCatalog)
NS_SWIFT_SENDABLE
@interface MWMWatchMapsCatalog : NSObject

@property(class, nonatomic, readonly) NSString * metaServerURL;
/// Download servers from the meta server's answer, or the built-in ones without it.
+ (NSArray<NSString *> *)serversFromMetaAnswer:(nullable NSData *)answer NS_SWIFT_NAME(servers(fromMetaAnswer:));

- (instancetype)initWithLocale:(NSString *)locale NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// Like 261110.
@property(nonatomic, readonly) int64_t dataVersion;

/// Children of a group; nil is the root.
- (NSArray<MWMWatchCatalogNode *> *)childrenOf:(nullable NSString *)nodeId NS_SWIFT_NAME(children(of:));
- (NSArray<MWMWatchCatalogNode *> *)search:(NSString *)query maxCount:(NSInteger)maxCount;
- (nullable MWMWatchCatalogNode *)mapAt:(CLLocationCoordinate2D)coordinate NS_SWIFT_NAME(map(at:));
/// A map or a group of maps.
- (nullable MWMWatchCatalogNode *)nodeWithId:(NSString *)nodeId NS_SWIFT_NAME(node(id:));
/// The country of the map: its group under the root, or the map itself when it is a whole country.
- (nullable MWMWatchCatalogNode *)countryOf:(NSString *)mapId NS_SWIFT_NAME(country(of:));
/// The maps of a group, or the map itself.
- (NSArray<MWMWatchCatalogNode *> *)mapsIn:(NSString *)nodeId NS_SWIFT_NAME(maps(in:));
/// The borders of the map's region: rings of interleaved latitude and longitude 32-bit floats.
- (NSArray<NSData *> *)bordersOf:(NSString *)mapId NS_SWIFT_NAME(borders(of:));
- (nullable MWMWatchCatalogNode *)mapWithId:(NSString *)mapId NS_SWIFT_NAME(map(id:));

/// The file of the map relative to a server.
- (NSString *)fileUrlOf:(NSString *)mapId NS_SWIFT_NAME(fileUrl(of:));
/// Whether the file is the map of this data version: its size and hash. Reads the whole file.
- (BOOL)checkFile:(NSString *)path ofMap:(NSString *)mapId NS_SWIFT_NAME(check(file:map:));

/// The terrain blocks of a map, as the phone downloads them with it; empty for maps without terrain.
- (NSArray<MWMWatchTerrainBlock *> *)terrainBlocksOf:(NSString *)mapId NS_SWIFT_NAME(terrainBlocks(of:));
- (nullable MWMWatchTerrainBlock *)terrainBlockWithId:(NSString *)blockId NS_SWIFT_NAME(terrainBlock(id:));
/// Whether the file is the block: its size and hash. Reads the whole file.
- (BOOL)checkTerrainFile:(NSString *)path block:(MWMWatchTerrainBlock *)block NS_SWIFT_NAME(check(terrainFile:block:));

@end

NS_ASSUME_NONNULL_END
