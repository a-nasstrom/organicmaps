#include "kml/serdes.hpp"
#include "kml/type_utils.hpp"
#include "kml/types.hpp"

#include "ge0/url_generator.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"
#include "geometry/simplification.hpp"

#include "base/logging.hpp"

#include <jni.h>

#include <string>
#include <vector>

// The bookmarks and tracks of a list the phone sent as KML, and the link to share a place (LibraryNative.kt).
namespace library_jni
{
// Points of a track closer than this to the simplified line are dropped, as the phone sends them to the Apple Watch.
double constexpr kSimplificationMeters = 1;

class Writer
{
public:
  template <typename T>
  void Raw(T value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    m_bytes.insert(m_bytes.end(), p, p + sizeof(T));
  }

  void String(std::string const & s)
  {
    Raw(static_cast<int32_t>(s.size()));
    m_bytes.insert(m_bytes.end(), s.begin(), s.end());
  }

  std::vector<uint8_t> const & Bytes() const { return m_bytes; }

private:
  std::vector<uint8_t> m_bytes;
};

uint32_t ToArgb(kml::ColorData const & color)
{
  if (kml::IsCustomBookmarkColor(color))
    return dp::Color(color.m_rgba).GetARGB();
  auto const predefined =
      color.m_predefinedColor == kml::PredefinedColor::None ? kml::PredefinedColor::Red : color.m_predefinedColor;
  return kml::ColorFromPredefinedColor(predefined).GetARGB();
}

// The name the phone shows: the user's own, else the object's.
std::string NameOf(kml::BookmarkData const & bookmark)
{
  auto name = kml::GetDefaultStr(bookmark.m_customName);
  return name.empty() ? kml::GetDefaultStr(bookmark.m_name) : name;
}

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

void WriteTrack(Writer & w, kml::TrackData const & track)
{
  std::vector<std::vector<m2::PointD>> parts;
  for (auto const & line : track.m_geometry.m_lines)
  {
    std::vector<m2::PointD> points;
    points.reserve(line.size());
    for (auto const & point : line)
      points.push_back(point.GetPoint());
    if (points.size() > 1)
      parts.push_back(Simplify(points));
  }
  w.String(kml::GetDefaultStr(track.m_name));
  w.Raw(static_cast<int32_t>(track.m_layers.empty() ? 0xFFFF9800 : ToArgb(track.m_layers.front().m_color)));
  w.Raw(static_cast<int32_t>(parts.size()));
  for (auto const & part : parts)
  {
    w.Raw(static_cast<int32_t>(part.size()));
    for (auto const & point : part)
    {
      auto const latLon = mercator::ToLatLon(point);
      w.Raw(static_cast<float>(latLon.m_lat));
      w.Raw(static_cast<float>(latLon.m_lon));
    }
  }
}
}  // namespace library_jni

extern "C"
{
// See Collection.read in Kotlin for the layout; empty when the text is not KML.
JNIEXPORT jbyteArray JNICALL Java_app_organicmaps_wear_core_LibraryNative_nativeReadKml(JNIEnv * env, jclass,
                                                                                        jbyteArray kmlText)
{
  std::vector<char> text(env->GetArrayLength(kmlText));
  env->GetByteArrayRegion(kmlText, 0, static_cast<jsize>(text.size()), reinterpret_cast<jbyte *>(text.data()));
  kml::FileData data;
  try
  {
    kml::DeserializerKml(data).Deserialize(MemReader(text.data(), text.size()));
  }
  catch (kml::DeserializerKml::DeserializeException const & e)
  {
    LOG(LWARNING, ("A list that is not KML:", e.Msg()));
    return env->NewByteArray(0);
  }

  library_jni::Writer w;
  w.String(kml::GetDefaultStr(data.m_categoryData.m_name));
  w.Raw(static_cast<int32_t>(data.m_bookmarksData.size()));
  for (auto const & bookmark : data.m_bookmarksData)
  {
    auto const latLon = mercator::ToLatLon(bookmark.m_point);
    w.String(library_jni::NameOf(bookmark));
    w.Raw(latLon.m_lat);
    w.Raw(latLon.m_lon);
    w.Raw(static_cast<int32_t>(library_jni::ToArgb(bookmark.m_color)));
  }
  int32_t tracks = 0;
  for (auto const & track : data.m_tracksData)
    tracks += track.m_geometry.HasLines() ? 1 : 0;
  w.Raw(tracks);
  for (auto const & track : data.m_tracksData)
    if (track.m_geometry.HasLines())
      library_jni::WriteTrack(w, track);

  auto const & bytes = w.Bytes();
  auto const result = env->NewByteArray(static_cast<jsize>(bytes.size()));
  env->SetByteArrayRegion(result, 0, static_cast<jsize>(bytes.size()), reinterpret_cast<jbyte const *>(bytes.data()));
  return result;
}

// The phone's link to a place, as its Share: it opens in Organic Maps or in a browser.
JNIEXPORT jstring JNICALL Java_app_organicmaps_wear_core_LibraryNative_nativeShareUrl(JNIEnv * env, jclass, jdouble lat,
                                                                                      jdouble lon, jdouble zoom,
                                                                                      jstring name)
{
  char const * chars = env->GetStringUTFChars(name, nullptr);
  std::string const text(chars);
  env->ReleaseStringUTFChars(name, chars);
  return env->NewStringUTF(ge0::GenerateHttpShowMapUrl(lat, lon, zoom, text).c_str());
}
}  // extern "C"
