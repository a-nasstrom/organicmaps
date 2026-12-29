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

/// Why a download failed: the values of wearable::map_download::Failure, as DownloadFailure on Wear OS.
typedef NS_ENUM(NSInteger, MWMWatchDownloadFailure) {
  MWMWatchDownloadFailureNone = 0,
  MWMWatchDownloadFailureNoSpace = 1,
  MWMWatchDownloadFailureNoNetwork = 2,
  MWMWatchDownloadFailureNotOnServer = 3,
  MWMWatchDownloadFailureInterrupted = 4,
} NS_SWIFT_NAME(DownloadFailure);

/// The values of wearable::map_download's DownloadState, Known, MapRow and Tap, as on Wear OS.
/// The values of wearable::map_download::LaunchFile.
typedef NS_ENUM(NSInteger, MWMWatchLaunchFile) {
  MWMWatchLaunchFileAdopt = 0,
  MWMWatchLaunchFileLeave = 1,
  MWMWatchLaunchFileDelete = 2,
} NS_SWIFT_NAME(LaunchFile);

typedef NS_ENUM(NSInteger, MWMWatchDownloadState) {
  MWMWatchDownloadStateNone = 0,
  MWMWatchDownloadStateDownloading = 1,
  MWMWatchDownloadStateChecking = 2,
  MWMWatchDownloadStateFailed = 3,
  MWMWatchDownloadStateWaiting = 4,
} NS_SWIFT_NAME(DownloadState);

typedef NS_ENUM(NSInteger, MWMWatchKnown) {
  MWMWatchKnownNotYet = 0,
  MWMWatchKnownYes = 1,
  MWMWatchKnownNo = 2,
} NS_SWIFT_NAME(CatalogKnows);

typedef NS_ENUM(NSInteger, MWMWatchMapRow) {
  MWMWatchMapRowStored = 0,
  MWMWatchMapRowOutdated = 1,
  MWMWatchMapRowDamaged = 2,
  MWMWatchMapRowDamagedUnknown = 3,
  MWMWatchMapRowDownloading = 4,
  MWMWatchMapRowChecking = 5,
  MWMWatchMapRowFailed = 6,
  MWMWatchMapRowWaiting = 7,
} NS_SWIFT_NAME(MapRow);

typedef NS_ENUM(NSInteger, MWMWatchTap) {
  MWMWatchTapNone = 0,
  MWMWatchTapDownload = 1,
  MWMWatchTapCancel = 2,
  MWMWatchTapDismiss = 3,
  MWMWatchTapAskDelete = 4,
} NS_SWIFT_NAME(RowTap);

/// What a download brings (wearable::MapsCatalog::DownloadSet): the files by download id with their sizes, and what is
/// left to download of them, a kept partial file counted once.
NS_SWIFT_NAME(WatchDownloadSet)
NS_SWIFT_SENDABLE
@interface MWMWatchDownloadSet : NSObject
@property(nonatomic, readonly) NSArray<NSString *> * downloadIds;
@property(nonatomic, readonly) NSArray<NSNumber *> * sizes;
@property(nonatomic, readonly) int64_t restBytes;
- (instancetype)init NS_UNAVAILABLE;
@end

/// What the answer to a download request brings: the values of wearable::map_download::Answer.
typedef NS_ENUM(NSInteger, MWMWatchDownloadAnswer) {
  MWMWatchDownloadAnswerFails = 0,
  MWMWatchDownloadAnswerFromStart = 1,
  MWMWatchDownloadAnswerContinues = 2,
  MWMWatchDownloadAnswerRestart = 3,
} NS_SWIFT_NAME(DownloadAnswer);

/// The maps the watch can download by itself, from countries.json of the app's data version. Not
/// thread safe: use it from one queue; finding the map at a point loads the borders on the first call.
NS_SWIFT_NAME(WatchMapsCatalog)
NS_SWIFT_SENDABLE
@interface MWMWatchMapsCatalog : NSObject

@property(class, nonatomic, readonly) NSString * metaServerURL;
/// Download servers from the meta server's answer, or the built-in ones without it.
+ (NSArray<NSString *> *)serversFromMetaAnswer:(nullable NSData *)answer NS_SWIFT_NAME(servers(fromMetaAnswer:));

/// The rules of downloads, the same as on Wear OS (wearable::map_download); safe from any thread. Free bytes below 0
/// are unknown: the downloads go on, guarded by their check once per percent.
/// The bytes to free so that downloads of `bytes` fit with the core's reserve; 0 when they fit.
+ (int64_t)missingBytes:(int64_t)bytes freeBytes:(int64_t)freeBytes NS_SWIFT_NAME(missingBytes(_:free:));
/// At the start of each attempt and once per percent: whether the download's own rest still fits.
+ (BOOL)stillFits:(int64_t)remainingBytes freeBytes:(int64_t)freeBytes NS_SWIFT_NAME(stillFits(_:free:));
/// The name a file the system finished waits under until it is checked and installed, also across launches
/// (wearable::map_download::GetFinishedName).
+ (NSString *)finishedNameOf:(NSString *)downloadId NS_SWIFT_NAME(finishedName(of:));
/// The download id of a finished file's name; nil for another file.
+ (nullable NSString *)downloadIdOfFinished:(NSString *)name NS_SWIFT_NAME(downloadId(ofFinished:));
/// What a launch does with a file of the downloads folder, once the session reported its tasks: their download ids,
/// and those this run took already.
+ (MWMWatchLaunchFile)launchFileNamed:(NSString *)name
                                tasks:(NSSet<NSString *> *)taskIds
                                taken:(NSSet<NSString *> *)takenIds NS_SWIFT_NAME(launchFile(named:tasks:taken:));
/// Whether `written` crossed a percent of `total` since `writtenBefore`.
+ (BOOL)isNewPercent:(int64_t)writtenBefore
             written:(int64_t)written
               total:(int64_t)total NS_SWIFT_NAME(isNewPercent(_:written:total:));
/// One attempt on one server: the HTTP status of the answer (0 without one), a full disk, a network unreachable or
/// broken off.
+ (MWMWatchDownloadFailure)failureWithHTTPStatus:(NSInteger)status
                                         offline:(BOOL)isOffline
                                    missingBytes:(int64_t)missingBytes
    NS_SWIFT_NAME(failure(httpStatus:offline:missingBytes:));
/// Whether the answer brings the file: whole, or its rest to a request for a range (a resumed download).
+ (MWMWatchDownloadAnswer)answerWithHTTPStatus:(NSInteger)status
                                         range:(BOOL)isRange NS_SWIFT_NAME(answer(httpStatus:range:));
+ (BOOL)triesNextServer:(MWMWatchDownloadFailure)failure NS_SWIFT_NAME(triesNextServer(_:));
+ (MWMWatchDownloadFailure)combine:(MWMWatchDownloadFailure)previous
                       withAttempt:(MWMWatchDownloadFailure)attempt NS_SWIFT_NAME(combine(_:_:));
+ (BOOL)canRetry:(MWMWatchDownloadFailure)failure NS_SWIFT_NAME(canRetry(_:));
/// Whether a failed download keeps its partial file to be continued.
+ (BOOL)keepsPartial:(MWMWatchDownloadFailure)failure NS_SWIFT_NAME(keepsPartial(_:));
/// A download going on: being checked, waiting for a network it may use, or downloading.
+ (MWMWatchDownloadState)activeStateChecking:(BOOL)isChecking
                                  hasNetwork:(BOOL)hasNetwork NS_SWIFT_NAME(activeState(checking:hasNetwork:));
/// Whether a download without a byte for so long waits for its network.
+ (BOOL)isSilentAfter:(NSTimeInterval)seconds NS_SWIFT_NAME(isSilent(after:));
/// The string key of what a waiting download waits for.
+ (NSString *)waitingKeyWithMobileData:(BOOL)allowsMobileData NS_SWIFT_NAME(waitingKey(allowsMobileData:));
/// The row of a map on the watch and what a tap on it does.
+ (MWMWatchMapRow)localMapRowDamaged:(BOOL)isDamaged
                               known:(MWMWatchKnown)known
                            outdated:(BOOL)isOutdated
                            download:(MWMWatchDownloadState)download
    NS_SWIFT_NAME(localMapRow(damaged:known:outdated:download:));
+ (MWMWatchTap)localMapTapDamaged:(BOOL)isDamaged
                            known:(MWMWatchKnown)known
                         outdated:(BOOL)isOutdated
                         download:(MWMWatchDownloadState)download
                          failure:(MWMWatchDownloadFailure)failure
    NS_SWIFT_NAME(localMapTap(damaged:known:outdated:download:failure:));
/// A tap on a map of the catalog, or on a download's own row.
+ (MWMWatchTap)downloadTap:(MWMWatchDownloadState)download
                   failure:(MWMWatchDownloadFailure)failure
                    stored:(BOOL)isStored NS_SWIFT_NAME(downloadTap(_:failure:stored:));
+ (BOOL)offersUpdateAllWithCountryMaps:(BOOL)hasCountryMaps
                               updates:(BOOL)hasUpdates
                              updating:(BOOL)isUpdating NS_SWIFT_NAME(offersUpdateAll(countryMaps:updates:updating:));
/// The string key of the failure's text; the one for no space takes the bytes to free.
+ (NSString *)keyOfFailure:(MWMWatchDownloadFailure)failure NS_SWIFT_NAME(key(of:));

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
/// A map's localized name; for a file the catalog does not know, its words.
- (NSString *)nameOf:(NSString *)mapId NS_SWIFT_NAME(name(of:));

/// The file of the map relative to a server.
- (NSString *)fileUrlOf:(NSString *)mapId NS_SWIFT_NAME(fileUrl(of:));
/// Whether the file is the map of this data version: its size and hash. Reads the whole file.
- (BOOL)checkFile:(NSString *)path ofMap:(NSString *)mapId NS_SWIFT_NAME(check(file:map:));

/// The terrain blocks of a map, as the phone downloads them with it; empty for maps without terrain.
- (NSArray<MWMWatchTerrainBlock *> *)terrainBlocksOf:(NSString *)mapId NS_SWIFT_NAME(terrainBlocks(of:));
- (nullable MWMWatchTerrainBlock *)terrainBlockWithId:(NSString *)blockId NS_SWIFT_NAME(terrainBlock(id:));
/// What a download of maps or terrain blocks (none being downloaded) brings: those, the world maps with a country map,
/// the terrain of the maps not in the terrain directory. `present`: download ids usable on the watch or being
/// downloaded; `kept`: bytes of kept partial files by download id.
- (MWMWatchDownloadSet *)downloadSetOf:(NSArray<NSString *> *)downloadIds
                               present:(NSSet<NSString *> *)present
                                  kept:(NSDictionary<NSString *, NSNumber *> *)kept
                      terrainDirectory:(NSString *)terrainDirectory
    NS_SWIFT_NAME(downloadSet(of:present:kept:terrainDirectory:));
/// The size the row of a map or a group shows, on a map's card too (wearable::MapsCatalog::GetShownSize): what a
/// download of its maps not on the watch fetches and stores, the world maps and the terrain with it.
- (int64_t)shownSizeOf:(NSString *)nodeId
               present:(NSSet<NSString *> *)present
      terrainDirectory:(NSString *)terrainDirectory NS_SWIFT_NAME(shownSize(of:present:terrainDirectory:));
/// The name of a download's partial file (a map id, or "terrain/" and a block id): with the version and the size of the
/// file it is a part of. Empty for an unknown id.
- (NSString *)partialNameOf:(NSString *)downloadId NS_SWIFT_NAME(partialName(of:));
/// The download id of a partial file of this catalog's files; nil for a part of another version or size.
- (nullable NSString *)downloadIdOfPartial:(NSString *)name NS_SWIFT_NAME(downloadId(ofPartial:));
/// Whether the file is the block: its size and hash. Reads the whole file.
- (BOOL)checkTerrainFile:(NSString *)path block:(MWMWatchTerrainBlock *)block NS_SWIFT_NAME(check(terrainFile:block:));

@end

NS_ASSUME_NONNULL_END
