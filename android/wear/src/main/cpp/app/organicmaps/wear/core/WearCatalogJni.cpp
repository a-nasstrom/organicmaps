#include "app/organicmaps/wear/core/WearCatalog.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The maps catalog for the Kotlin side (Catalog.kt): nodes go as little-endian buffers, each the id, the localized
// name, whether it is a map (1) or a group (0), its size in bytes as a double and the count of its maps.
namespace
{
std::string CatalogString(JNIEnv * env, jstring s)
{
  char const * chars = env->GetStringUTFChars(s, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(s, chars);
  return result;
}

class NodeWriter
{
public:
  void Add(wearable::MapsCatalog::Node const & node)
  {
    ++m_count;
    Str(node.m_id);
    Str(node.m_name);
    m_bytes.push_back(node.m_isMap ? 1 : 0);
    Raw(static_cast<double>(node.m_sizeBytes));
    Raw(static_cast<int32_t>(node.m_mapsCount));
  }

  jbyteArray Take(JNIEnv * env)
  {
    std::vector<uint8_t> bytes(sizeof(int32_t));
    std::memcpy(bytes.data(), &m_count, sizeof(m_count));
    bytes.insert(bytes.end(), m_bytes.begin(), m_bytes.end());
    jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
    env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
    return array;
  }

private:
  template <typename T>
  void Raw(T value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    m_bytes.insert(m_bytes.end(), p, p + sizeof(T));
  }

  void Str(std::string const & s)
  {
    Raw(static_cast<int32_t>(s.size()));
    m_bytes.insert(m_bytes.end(), s.begin(), s.end());
  }

  int32_t m_count = 0;
  std::vector<uint8_t> m_bytes;
};

jbyteArray Nodes(JNIEnv * env, std::vector<wearable::MapsCatalog::Node> const & nodes)
{
  NodeWriter writer;
  for (auto const & node : nodes)
    writer.Add(node);
  return writer.Take(env);
}

jbyteArray Nodes(JNIEnv * env, std::optional<wearable::MapsCatalog::Node> const & node)
{
  NodeWriter writer;
  if (node)
    writer.Add(*node);
  return writer.Take(env);
}

template <typename Fn>
auto With(Fn && fn)
{
  return wear::WearCatalog::With(std::forward<Fn>(fn));
}
}  // namespace

extern "C"
{
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeChildren(JNIEnv * env, jclass,
                                                                                         jstring parentId)
{
  auto const id = CatalogString(env, parentId);
  return Nodes(env, With([&](wearable::MapsCatalog & catalog) { return catalog.GetChildren(id); }));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeSearch(JNIEnv * env, jclass,
                                                                                       jstring query, jint maxCount)
{
  auto const text = CatalogString(env, query);
  return Nodes(
      env, With([&](wearable::MapsCatalog & catalog) { return catalog.Search(text, static_cast<size_t>(maxCount)); }));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeMapAt(JNIEnv * env, jclass, jdouble lat,
                                                                                      jdouble lon)
{
  return Nodes(env,
               With([&](wearable::MapsCatalog & catalog) { return catalog.GetMapAt(mercator::FromLatLon(lat, lon)); }));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeNode(JNIEnv * env, jclass, jstring id)
{
  auto const nodeId = CatalogString(env, id);
  return Nodes(env, With([&](wearable::MapsCatalog & catalog) { return catalog.GetNode(nodeId); }));
}

// The country of the map: its group under the root, or the map itself when it is a whole country.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeCountry(JNIEnv * env, jclass,
                                                                                        jstring mapId)
{
  auto const id = CatalogString(env, mapId);
  return Nodes(env, With([&](wearable::MapsCatalog & catalog) { return catalog.GetCountry(id); }));
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeMaps(JNIEnv * env, jclass, jstring id)
{
  auto const nodeId = CatalogString(env, id);
  return Nodes(env, With([&](wearable::MapsCatalog & catalog) { return catalog.GetMaps(nodeId); }));
}

JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeDataVersion(JNIEnv *, jclass)
{
  return With([](wearable::MapsCatalog & catalog) { return catalog.GetDataVersion(); });
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeFileUrl(JNIEnv * env, jclass, jstring id)
{
  auto const mapId = CatalogString(env, id);
  return env->NewStringUTF(With([&](wearable::MapsCatalog & catalog) { return catalog.GetFileUrl(mapId); }).c_str());
}

// The size and the BLAKE3 hash of the downloaded file against the catalog's.
JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeCheckFile(JNIEnv * env, jclass,
                                                                                        jstring id, jstring path)
{
  auto const mapId = CatalogString(env, id);
  auto const file = CatalogString(env, path);
  return With([&](wearable::MapsCatalog & catalog) { return catalog.CheckFile(mapId, file); });
}

// The terrain blocks of the map, as the phone downloads them with it: per block its id like "N45E012" and its size.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeTerrainBlocks(JNIEnv * env, jclass,
                                                                                              jstring mapId)
{
  auto const id = CatalogString(env, mapId);
  auto const blocks = With([&](wearable::MapsCatalog & catalog) { return catalog.GetTerrainBlocks(id); });
  std::vector<uint8_t> bytes;
  auto const add = [&bytes](auto value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
  };
  add(static_cast<int32_t>(blocks.size()));
  for (auto const & block : blocks)
  {
    add(static_cast<int32_t>(block.m_id.size()));
    bytes.insert(bytes.end(), block.m_id.begin(), block.m_id.end());
    add(static_cast<double>(block.m_sizeBytes));
  }
  jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  return array;
}

// The block's file relative to a server, like "terrain/261104/N45E012.twm"; empty for an unknown block.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeTerrainFileUrl(JNIEnv * env, jclass,
                                                                                            jstring blockId)
{
  auto const id = CatalogString(env, blockId);
  auto const block = With([&](wearable::MapsCatalog & catalog) { return catalog.GetTerrainBlock(id); });
  return env->NewStringUTF(block ? wearable::MapsCatalog::GetTerrainFileUrl(*block).c_str() : "");
}

// Where the block is kept in the terrain directory, "<version>/<id>.twm", as on the phone.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeTerrainLocalPath(JNIEnv * env, jclass,
                                                                                              jstring blockId)
{
  auto const id = CatalogString(env, blockId);
  auto const block = With([&](wearable::MapsCatalog & catalog) { return catalog.GetTerrainBlock(id); });
  return env->NewStringUTF(block ? wearable::MapsCatalog::GetTerrainLocalPath(*block).c_str() : "");
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeCheckTerrainFile(JNIEnv * env, jclass,
                                                                                               jstring blockId,
                                                                                               jstring path)
{
  auto const id = CatalogString(env, blockId);
  auto const file = CatalogString(env, path);
  return With([&](wearable::MapsCatalog & catalog)
  {
    auto const block = catalog.GetTerrainBlock(id);
    return block && catalog.CheckTerrainFile(*block, file);
  });
}

JNIEXPORT jobjectArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeServers(JNIEnv * env, jclass,
                                                                                          jstring metaAnswer)
{
  auto const servers = wearable::MapsCatalog::GetServers(CatalogString(env, metaAnswer));
  jclass const stringClass = env->FindClass("java/lang/String");
  jobjectArray array = env->NewObjectArray(static_cast<jsize>(servers.size()), stringClass, nullptr);
  for (size_t i = 0; i < servers.size(); ++i)
  {
    jstring const s = env->NewStringUTF(servers[i].c_str());
    env->SetObjectArrayElement(array, static_cast<jsize>(i), s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(stringClass);
  return array;
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeMetaServerUrl(JNIEnv * env, jclass)
{
  return env->NewStringUTF(wearable::MapsCatalog::GetMetaServerUrl().c_str());
}

// The name of a download's partial file (MapsCatalog::GetPartialName); empty for an unknown id.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativePartialName(JNIEnv * env, jclass,
                                                                                         jstring downloadId)
{
  auto const id = CatalogString(env, downloadId);
  return env->NewStringUTF(With([&](wearable::MapsCatalog & catalog) { return catalog.GetPartialName(id); }).c_str());
}

// The download id of a partial file of this catalog's files; empty for another or a stale one.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativePartialDownloadId(JNIEnv * env, jclass,
                                                                                               jstring name)
{
  auto const partial = CatalogString(env, name);
  auto const id = With([&](wearable::MapsCatalog & catalog) { return catalog.GetPartialDownloadId(partial); });
  return env->NewStringUTF(id ? id->c_str() : "");
}

// A map's localized name; for a file the catalog does not know, its words.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeName(JNIEnv * env, jclass, jstring id)
{
  auto const mapId = CatalogString(env, id);
  return env->NewStringUTF(With([&](wearable::MapsCatalog & catalog) { return catalog.GetName(mapId); }).c_str());
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeIsMap(JNIEnv * env, jclass, jstring id)
{
  auto const mapId = CatalogString(env, id);
  return With([&](wearable::MapsCatalog & catalog) { return catalog.GetMap(mapId).has_value(); });
}

// The size of a terrain block, 0 for an unknown one.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeTerrainBlockSize(JNIEnv * env, jclass,
                                                                                            jstring blockId)
{
  auto const id = CatalogString(env, blockId);
  auto const block = With([&](wearable::MapsCatalog & catalog) { return catalog.GetTerrainBlock(id); });
  return block ? static_cast<jlong>(block->m_sizeBytes) : 0;
}

// The rules of downloads (wearable::map_download), the same as on watchOS.
JNIEXPORT jlong JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeMissingBytes(JNIEnv *, jclass, jlong bytes,
                                                                                        jlong freeBytes)
{
  return static_cast<jlong>(
      wearable::map_download::GetMissingBytes(static_cast<uint64_t>(bytes), static_cast<uint64_t>(freeBytes)));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeStillFits(JNIEnv *, jclass,
                                                                                        jlong remainingBytes,
                                                                                        jlong freeBytes)
{
  return wearable::map_download::StillFits(static_cast<uint64_t>(remainingBytes), static_cast<uint64_t>(freeBytes));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeFailure(JNIEnv *, jclass, jint httpStatus,
                                                                                  jboolean isOffline,
                                                                                  jlong missingBytes)
{
  return static_cast<jint>(wearable::map_download::GetFailure(httpStatus, isOffline,
                                                              static_cast<uint64_t>(std::max<jlong>(0, missingBytes))));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeIsNewPercent(JNIEnv *, jclass,
                                                                                           jlong writtenBefore,
                                                                                           jlong written, jlong total)
{
  return wearable::map_download::IsNewPercent(static_cast<uint64_t>(std::max<jlong>(0, writtenBefore)),
                                              static_cast<uint64_t>(std::max<jlong>(0, written)),
                                              static_cast<uint64_t>(std::max<jlong>(0, total)));
}

// What a download brings (wearable::MapsCatalog::DownloadSet), for Kotlin's DownloadSet: the count of files, each its
// download id, its size and its kept bytes as doubles, then the rest to download as a double.
// The size each row of the catalog shows (wearable::MapsCatalog::GetShownSize), in the order of the ids.
JNIEXPORT jlongArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeShownSizes(JNIEnv * env, jclass,
                                                                                           jobjectArray nodeIds,
                                                                                           jobjectArray present,
                                                                                           jstring terrainDir)
{
  auto const strings = [env](jobjectArray array)
  {
    std::vector<std::string> result;
    jsize const count = env->GetArrayLength(array);
    for (jsize i = 0; i < count; ++i)
    {
      auto const s = static_cast<jstring>(env->GetObjectArrayElement(array, i));
      result.push_back(CatalogString(env, s));
      env->DeleteLocalRef(s);
    }
    return result;
  };
  auto const ids = strings(nodeIds);
  auto const presentList = strings(present);
  std::set<std::string> const presentIds(presentList.begin(), presentList.end());
  auto const dir = CatalogString(env, terrainDir);
  auto const sizes = With([&](wearable::MapsCatalog & catalog)
  {
    std::vector<jlong> result;
    for (auto const & id : ids)
      result.push_back(static_cast<jlong>(catalog.GetShownSize(id, presentIds, dir)));
    return result;
  });
  jlongArray array = env->NewLongArray(static_cast<jsize>(sizes.size()));
  env->SetLongArrayRegion(array, 0, static_cast<jsize>(sizes.size()), sizes.data());
  return array;
}

JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeDownloadSet(
    JNIEnv * env, jclass, jobjectArray downloadIds, jobjectArray present, jobjectArray keptIds, jlongArray keptBytes,
    jstring terrainDir)
{
  auto const strings = [env](jobjectArray array)
  {
    std::vector<std::string> result;
    jsize const count = env->GetArrayLength(array);
    for (jsize i = 0; i < count; ++i)
    {
      auto const s = static_cast<jstring>(env->GetObjectArrayElement(array, i));
      result.push_back(CatalogString(env, s));
      env->DeleteLocalRef(s);
    }
    return result;
  };
  auto const ids = strings(downloadIds);
  auto const presentList = strings(present);
  std::set<std::string> const presentIds(presentList.begin(), presentList.end());
  auto const keptList = strings(keptIds);
  std::vector<jlong> keptValues(keptList.size());
  if (!keptList.empty())
    env->GetLongArrayRegion(keptBytes, 0, static_cast<jsize>(keptList.size()), keptValues.data());
  std::map<std::string, uint64_t> kept;
  for (size_t i = 0; i < keptList.size(); ++i)
    kept[keptList[i]] = static_cast<uint64_t>(std::max<jlong>(0, keptValues[i]));
  auto const dir = CatalogString(env, terrainDir);
  auto const set =
      With([&](wearable::MapsCatalog & catalog) { return catalog.GetDownloadSet(ids, presentIds, kept, dir); });

  std::vector<uint8_t> bytes;
  auto const add = [&bytes](auto value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
  };
  add(static_cast<int32_t>(set.m_files.size()));
  for (auto const & file : set.m_files)
  {
    add(static_cast<int32_t>(file.m_downloadId.size()));
    bytes.insert(bytes.end(), file.m_downloadId.begin(), file.m_downloadId.end());
    add(static_cast<double>(file.m_sizeBytes));
    add(static_cast<double>(file.m_keptBytes));
  }
  add(static_cast<double>(set.m_restBytes));
  jbyteArray array = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(array, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  return array;
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeAnswer(JNIEnv *, jclass, jint httpStatus,
                                                                                 jboolean isRange)
{
  return static_cast<jint>(wearable::map_download::GetAnswer(httpStatus, isRange));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeTriesNextServer(JNIEnv *, jclass,
                                                                                              jint failure)
{
  return wearable::map_download::TriesNextServer(static_cast<wearable::map_download::Failure>(failure));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeCombineFailures(JNIEnv *, jclass,
                                                                                          jint previous, jint attempt)
{
  using wearable::map_download::Failure;
  return static_cast<jint>(
      wearable::map_download::Combine(static_cast<Failure>(previous), static_cast<Failure>(attempt)));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeCanRetry(JNIEnv *, jclass, jint failure)
{
  return wearable::map_download::CanRetry(static_cast<wearable::map_download::Failure>(failure));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeKeepsPartial(JNIEnv *, jclass,
                                                                                           jint failure)
{
  return wearable::map_download::KeepsPartial(static_cast<wearable::map_download::Failure>(failure));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeLocalMapRow(JNIEnv *, jclass,
                                                                                      jboolean isDamaged, jint known,
                                                                                      jboolean isOutdated,
                                                                                      jint download)
{
  using namespace wearable::map_download;
  return static_cast<jint>(
      GetLocalMapRow(isDamaged, static_cast<Known>(known), isOutdated, static_cast<DownloadState>(download)));
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeLocalMapTap(JNIEnv *, jclass,
                                                                                      jboolean isDamaged, jint known,
                                                                                      jboolean isOutdated,
                                                                                      jint download, jint failure)
{
  using namespace wearable::map_download;
  return static_cast<jint>(GetLocalMapTap(isDamaged, static_cast<Known>(known), isOutdated,
                                          static_cast<DownloadState>(download), static_cast<Failure>(failure)));
}

// A download going on: wearable::map_download::DownloadState's code, waiting without a network it may use.
JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeActiveState(JNIEnv *, jclass,
                                                                                      jboolean isChecking,
                                                                                      jboolean hasNetwork)
{
  return static_cast<jint>(wearable::map_download::GetActiveState(isChecking, hasNetwork));
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeWaitingKey(JNIEnv * env, jclass,
                                                                                        jboolean allowsMobileData)
{
  return env->NewStringUTF(wearable::map_download::GetWaitingKey(allowsMobileData).c_str());
}

JNIEXPORT jint JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeDownloadTap(JNIEnv *, jclass, jint download,
                                                                                      jint failure, jboolean isStored)
{
  using namespace wearable::map_download;
  return static_cast<jint>(
      GetDownloadTap(static_cast<DownloadState>(download), static_cast<Failure>(failure), isStored));
}

JNIEXPORT jboolean JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeOffersUpdateAll(JNIEnv *, jclass,
                                                                                              jboolean hasCountryMaps,
                                                                                              jboolean hasUpdates,
                                                                                              jboolean isUpdating)
{
  return wearable::map_download::OffersUpdateAll(hasCountryMaps, hasUpdates, isUpdating);
}

JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_CatalogNative_nativeFailureKey(JNIEnv * env, jclass,
                                                                                        jint failure)
{
  auto const key = wearable::map_download::GetFailureKey(static_cast<wearable::map_download::Failure>(failure));
  return env->NewStringUTF(key.c_str());
}
}  // extern "C"
