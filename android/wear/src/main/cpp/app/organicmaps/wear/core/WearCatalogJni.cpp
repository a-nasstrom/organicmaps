#include "app/organicmaps/wear/core/WearCatalog.hpp"

#include "geometry/mercator.hpp"

#include <jni.h>

#include <cstdint>
#include <cstring>
#include <optional>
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
}  // extern "C"
