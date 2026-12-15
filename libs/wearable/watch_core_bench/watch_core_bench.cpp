// Feasibility benchmark for the watch core (docs/WEARABLES.md, roadmap step 1).
// Loads classificator and drules, registers one .mwm, then for every tile of the map at several
// zooms reads all features, styles them with df::Stylist and decodes their geometry: the CPU work a
// tile renderer does before rasterization. Prints time per tile and the peak memory footprint.
//
// Usage: watch_core_bench <resources dir> <path to .mwm> [zooms, default 12,14,15,16,17]
//                         [minLat,minLon,maxLat,maxLon, default: data bounds of the .mwm]

#include "drape_frontend/stylist.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/map_style_reader.hpp"

#include "platform/local_country_file.hpp"
#include "platform/platform.hpp"

#include "coding/string_utf8_multilang.hpp"
#include "coding/transliteration.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/string_utils.hpp"
#include "base/timer.hpp"

#if defined(__APPLE__)
#include <mach/mach.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace
{
uint64_t PeakFootprintBytes()
{
#if defined(__APPLE__)
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
    return 0;
  return info.ledger_phys_footprint_peak;
#else
  // Peak resident set, the closest Linux measure: it also counts the clean pages of mapped .mwm files.
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line))
    if (line.starts_with("VmHWM:"))
      return std::stoull(line.substr(6)) * 1024;
  return 0;
#endif
}

double ToMb(uint64_t bytes)
{
  return bytes / (1024.0 * 1024.0);
}

struct TileStats
{
  size_t m_features = 0;
  size_t m_styled = 0;
  size_t m_points = 0;
  size_t m_triangles = 0;
};

TileStats ProcessTile(DataSource const & dataSource, m2::RectD const & rect, int zoom, int8_t lang)
{
  TileStats stats;
  dataSource.ForEachInRect([&](FeatureType & f)
  {
    ++stats.m_features;
    df::Stylist const stylist(f, static_cast<uint8_t>(zoom), lang, MapStyleDefaultLight);
    bool const hasRules = !stylist.m_lineRules.empty() || stylist.m_areaRule || stylist.m_symbolRule ||
                          stylist.m_captionRule || stylist.m_pathtextRule || stylist.m_shieldRule;
    if (!hasRules)
      return;
    ++stats.m_styled;
    if (stylist.m_areaRule)
      stats.m_triangles += f.GetTrgVerticesCount(zoom) / 3;
    else
      f.ForEachPoint([&](m2::PointD const &) { ++stats.m_points; }, zoom);
  }, rect, zoom);
  return stats;
}
}  // namespace

int main(int argc, char ** argv)
{
  if (argc < 3 || argc > 5)
  {
    std::fprintf(stderr, "Usage: %s <resources dir> <.mwm> [zooms, e.g. 12,14,17] [minLat,minLon,maxLat,maxLon]\n",
                 argv[0]);
    return 2;
  }
  std::vector<int> zooms = {12, 14, 15, 16, 17};
  if (argc >= 4)
  {
    zooms.clear();
    for (auto const & token : strings::Tokenize(argv[3], ","))
    {
      int zoom = 0;
      CHECK(strings::to_int(token, zoom), (token));
      zooms.push_back(zoom);
    }
  }
  base::ScopedLogLevelChanger const logLevel(LWARNING);

  std::string resources = argv[1];
  if (resources.back() != '/')
    resources += '/';
  GetPlatform().SetResourceDir(resources);
#if defined(__ANDROID__)
  // Android reads resources from the app's APK; plain files are found through the writable directory.
  GetPlatform().SetWritableDirForTests(resources);
#endif
  Transliteration::Instance().Init(resources);

  base::Timer timer;
  classificator::Load();
  GetStyleReader().SetCurrentStyle(MapStyleDefaultLight);
  classificator::EnsureStyleLoaded(MapStyleDefaultLight);
  double const loadStylesMs = timer.ElapsedSeconds() * 1000;
  uint64_t const afterStyles = PeakFootprintBytes();

  timer.Reset();
  FrozenDataSource dataSource;
  auto const [mwmId, regResult] = dataSource.RegisterMap(platform::LocalCountryFile::MakeTemporary(argv[2]));
  if (regResult != MwmSet::RegResult::Success)
  {
    std::fprintf(stderr, "Cannot register %s\n", argv[2]);
    return 1;
  }
  // Borders can be much larger than the data, so iterate tiles over the data bounds.
  m2::RectD mapRect = dataSource.GetMwmHandleById(mwmId).GetValue()->GetHeader().GetBounds();
  if (argc == 5)
  {
    std::vector<double> bbox;
    for (auto const & token : strings::Tokenize(argv[4], ","))
    {
      double value = 0;
      CHECK(strings::to_double(token, value), (token));
      bbox.push_back(value);
    }
    CHECK_EQUAL(bbox.size(), 4, ("Expected minLat,minLon,maxLat,maxLon"));
    mapRect = m2::RectD(mercator::FromLatLon(bbox[0], bbox[1]), mercator::FromLatLon(bbox[2], bbox[3]));
  }
  double const registerMs = timer.ElapsedSeconds() * 1000;

  int8_t const lang = StringUtf8Multilang::GetLangIndex("en");

  std::printf("styles_load_ms=%.1f register_ms=%.1f footprint_after_styles_mb=%.1f\n", loadStylesMs, registerMs,
              ToMb(afterStyles));
  // Only tiles with at least one feature count: empty tiles cost nothing and would hide the real numbers.
  std::printf("%5s %8s %8s %8s %8s %8s %12s %12s\n", "zoom", "tiles", "nonempty", "avg_ms", "p95_ms", "max_ms",
              "max_features", "max_points");

  for (int const zoom : zooms)
  {
    double const tileSize = mercator::Bounds::kRangeX / (1 << zoom);
    auto const toIndex = [&](double v, double min) { return static_cast<int>(std::floor((v - min) / tileSize)); };
    int const x0 = toIndex(mapRect.minX(), mercator::Bounds::kMinX);
    int const x1 = toIndex(mapRect.maxX(), mercator::Bounds::kMinX);
    int const y0 = toIndex(mapRect.minY(), mercator::Bounds::kMinY);
    int const y1 = toIndex(mapRect.maxY(), mercator::Bounds::kMinY);

    std::vector<double> times;
    size_t tiles = 0;
    size_t maxFeatures = 0;
    size_t maxPoints = 0;
    for (int x = x0; x <= x1; ++x)
    {
      for (int y = y0; y <= y1; ++y)
      {
        double const minX = mercator::Bounds::kMinX + x * tileSize;
        double const minY = mercator::Bounds::kMinY + y * tileSize;
        m2::RectD const rect(minX, minY, minX + tileSize, minY + tileSize);
        timer.Reset();
        TileStats const stats = ProcessTile(dataSource, rect, zoom, lang);
        double const ms = timer.ElapsedSeconds() * 1000;
        ++tiles;
        if (stats.m_features == 0)
          continue;
        times.push_back(ms);
        maxFeatures = std::max(maxFeatures, stats.m_features);
        maxPoints = std::max(maxPoints, stats.m_points + stats.m_triangles * 3);
      }
    }
    if (times.empty())
      continue;
    std::sort(times.begin(), times.end());
    double sum = 0;
    for (double const t : times)
      sum += t;
    std::printf("%5d %8zu %8zu %8.2f %8.2f %8.2f %12zu %12zu\n", zoom, tiles, times.size(), sum / times.size(),
                times[times.size() * 95 / 100], times.back(), maxFeatures, maxPoints);
  }

  std::printf("peak_footprint_mb=%.1f\n", ToMb(PeakFootprintBytes()));
  return 0;
}
