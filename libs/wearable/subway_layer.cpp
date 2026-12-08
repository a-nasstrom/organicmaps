#include "wearable/subway_layer.hpp"

#include "transit/transit_graph_data.hpp"
#include "transit/transit_types.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_utils.hpp"

#include "platform/platform.hpp"

#include "coding/reader.hpp"
#include "coding/string_utf8_multilang.hpp"

#include "base/logging.hpp"
#include "base/string_utils.hpp"

#include "defines.hpp"

#include <algorithm>
#include <set>
#include <unordered_map>

namespace wearable
{
namespace
{
using namespace routing::transit;

// Only rail lines, as the phone's layer: buses and trams of the section are not drawn.
bool IsSubwayLayerLine(Line const & line)
{
  auto const & type = line.GetType();
  return type == "subway" || type == "train" || type == "light_rail" || type == "monorail";
}

// The phone's line colors by name, light and dark (data/transit_colors.txt).
struct TransitColors
{
  std::unordered_map<std::string, std::pair<cpu_render::ColorArgb, cpu_render::ColorArgb>> m_colors;

  TransitColors()
  {
    std::string json;
    try
    {
      ReaderPtr<Reader>(GetPlatform().GetReader("transit_colors.txt")).ReadAsString(json);
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("Cannot read transit colors", e.Msg()));
      return;
    }
    // A flat object of objects: "name": { "clear": "RRGGBB", "night": "RRGGBB", ... }.
    auto const readHex = [&](size_t from, size_t to, std::string_view key) -> std::optional<cpu_render::ColorArgb>
    {
      auto const keyAt = json.find(std::string("\"") + std::string(key) + "\"", from);
      if (keyAt == std::string::npos || keyAt > to)
        return {};
      auto const open = json.find('"', json.find(':', keyAt) + 1);
      auto const close = json.find('"', open + 1);
      uint32_t rgb = 0;
      if (!strings::to_uint(json.substr(open + 1, close - open - 1), rgb, 16))
        return {};
      return 0xFF000000 | rgb;
    };
    size_t pos = json.find("\"colors\"");
    pos = json.find('{', pos == std::string::npos ? 0 : pos);
    while (pos != std::string::npos)
    {
      auto const nameOpen = json.find('"', pos + 1);
      if (nameOpen == std::string::npos)
        break;
      auto const nameClose = json.find('"', nameOpen + 1);
      auto const bodyOpen = json.find('{', nameClose);
      auto const bodyClose = json.find('}', bodyOpen);
      if (bodyOpen == std::string::npos || bodyClose == std::string::npos)
        break;
      auto const clear = readHex(bodyOpen, bodyClose, "clear");
      auto const night = readHex(bodyOpen, bodyClose, "night");
      if (clear && night)
        m_colors[json.substr(nameOpen + 1, nameClose - nameOpen - 1)] = {*clear, *night};
      pos = bodyClose;
    }
  }

  cpu_render::ColorArgb Get(std::string const & name, bool isDark) const
  {
    auto it = m_colors.find(name);
    if (it == m_colors.end())
      it = m_colors.find("default");
    if (it == m_colors.end())
      return isDark ? 0xFF474747 : 0xFF231F20;
    return isDark ? it->second.second : it->second.first;
  }
};

TransitColors const & Colors()
{
  static TransitColors const colors;
  return colors;
}

// Dots are lines of no length with round caps.
void AddDot(m2::PointF const & center, float diameter, cpu_render::ColorArgb color, cpu_render::DisplayList & list)
{
  cpu_render::LinePrimitive dot;
  dot.m_points = {center, {center.x + 0.01f, center.y}};
  dot.m_style.m_color = color;
  dot.m_style.m_width = diameter;
  list.m_geometry.emplace_back(std::move(dot));
}
}  // namespace

SubwayLayer::SubwayLayer(DataSource const & dataSource, std::string const & lang)
  : m_dataSource(dataSource)
  , m_lang(StringUtf8Multilang::GetLangIndex(lang))
{}

SubwayLayer::Scheme const & SubwayLayer::GetScheme(MwmSet::MwmId const & id, bool isDark)
{
  auto & scheme = m_schemes[{id, isDark}];
  if (scheme)
    return *scheme;
  scheme = std::make_unique<Scheme>();
  auto const handle = m_dataSource.GetMwmHandleById(id);
  if (!handle.IsAlive() || !handle.GetValue()->m_cont.IsExist(TRANSIT_FILE_TAG))
    return *scheme;

  GraphData graph;
  auto reader = handle.GetValue()->m_cont.GetReader(TRANSIT_FILE_TAG);
  graph.DeserializeForRendering(*reader.GetPtr());

  std::map<StopId, Stop const *> stops;
  for (auto const & stop : graph.GetStops())
    stops[stop.GetId()] = &stop;
  std::map<StopId, Transfer const *> transfers;
  for (auto const & transfer : graph.GetTransfers())
    transfers[transfer.GetId()] = &transfer;
  std::map<ShapeId, std::vector<m2::PointD> const *> shapes;
  for (auto const & shape : graph.GetShapes())
    shapes[shape.GetId()] = &shape.GetPolyline();

  // As drape: shapes between transfers are keyed by the transfers' ids.
  auto const shapeEnd = [&](Stop const & stop)
  { return stop.GetTransferId() != kInvalidTransferId ? stop.GetTransferId() : stop.GetId(); };

  std::set<StopId> railStops;
  std::map<StopId, std::set<LineId>> stopLines;
  for (auto const & line : graph.GetLines())
  {
    if (!IsSubwayLayerLine(line))
      continue;
    auto const color = Colors().Get(line.GetColor(), isDark);
    for (auto const & range : line.GetStopIds())
    {
      Line drawn;
      drawn.m_color = color;
      for (size_t i = 0; i < range.size(); ++i)
      {
        auto const it = stops.find(range[i]);
        if (it == stops.end())
          continue;
        Stop const & stop = *it->second;
        railStops.insert(stop.GetId());
        stopLines[stop.GetId()].insert(line.GetId());
        if (i == 0 || drawn.m_points.empty())
        {
          drawn.m_points.push_back(stop.GetPoint());
          continue;
        }
        auto const prev = stops.find(range[i - 1]);
        std::vector<m2::PointD> part;
        if (prev != stops.end())
        {
          ShapeId const forward(shapeEnd(*prev->second), shapeEnd(stop));
          if (auto const s = shapes.find(forward); s != shapes.end())
            part = *s->second;
          else if (auto const back = shapes.find(ShapeId(forward.GetStop2Id(), forward.GetStop1Id()));
                   back != shapes.end())
            part.assign(back->second->rbegin(), back->second->rend());
        }
        if (part.empty())
          part = {drawn.m_points.back(), stop.GetPoint()};
        drawn.m_points.insert(drawn.m_points.end(), part.begin() + (part.front() == drawn.m_points.back() ? 1 : 0),
                              part.end());
      }
      if (drawn.m_points.size() > 1)
        scheme->m_lines.push_back(std::move(drawn));
    }
  }

  // A station per transfer, as the phone draws one mark for the stops of a hub.
  FeaturesLoaderGuard guard(m_dataSource, id);
  auto const nameOf = [&](Stop const & stop) -> std::pair<std::string, FeatureID>
  {
    if (stop.GetFeatureId() == kInvalidFeatureId)
      return {};
    auto feature = guard.GetFeatureByIndex(stop.GetFeatureId());
    if (!feature)
      return {};
    feature::NameParamsOut names;
    feature->GetReadableName(true /* allowTranslit */, m_lang, names);
    return {std::string(names.primary), feature->GetID()};
  };
  std::set<StopId> doneTransfers;
  for (StopId const stopId : railStops)
  {
    Stop const & stop = *stops.at(stopId);
    Station station;
    station.m_point = stop.GetPoint();
    std::tie(station.m_name, station.m_featureId) = nameOf(stop);
    station.m_isTransfer = stopLines[stopId].size() > 1;
    if (auto const transfer = transfers.find(stop.GetTransferId()); transfer != transfers.end())
    {
      if (!doneTransfers.insert(transfer->first).second)
        continue;
      station.m_point = transfer->second->GetPoint();
      std::set<LineId> lines;
      for (StopId const other : transfer->second->GetStopIds())
      {
        lines.insert(stopLines[other].begin(), stopLines[other].end());
        if (station.m_name.empty())
          if (auto const it = stops.find(other); it != stops.end())
            std::tie(station.m_name, station.m_featureId) = nameOf(*it->second);
      }
      station.m_isTransfer = lines.size() > 1;
    }
    scheme->m_stations.push_back(std::move(station));
  }
  LOG(LINFO, ("Subway scheme of", id, scheme->m_lines.size(), "lines,", scheme->m_stations.size(), "stations"));
  return *scheme;
}

void SubwayLayer::AddTo(cpu_render::TileKey const & key, float visualScale, bool isDark, cpu_render::DisplayList & list)
{
  if (key.m_zoom < kMinZoom)
    return;
  m2::RectD const rect = cpu_render::GetTileRect(key);
  m2::RectD margin = rect;
  // Lines and dots across the tile's edge are drawn in both tiles.
  margin.Inflate(rect.SizeX() * 0.1, rect.SizeY() * 0.1);
  float const size = static_cast<float>(list.m_tileSizePx);
  auto const toTile = [&](m2::PointD const & p)
  {
    return m2::PointF(static_cast<float>((p.x - rect.minX()) / rect.SizeX() * size),
                      static_cast<float>((rect.maxY() - p.y) / rect.SizeY() * size));
  };

  std::vector<std::shared_ptr<MwmInfo>> infos;
  m_dataSource.GetMwmsInfo(infos);
  bool const showsStations = key.m_zoom >= kStationsMinZoom;
  bool const showsNames = key.m_zoom > kStationsMinZoom;
  float const lineWidth = (key.m_zoom >= 13 ? 3.5f : 2.5f) * visualScale;
  for (auto const & info : infos)
  {
    if (info->GetType() != MwmInfo::COUNTRY || !info->m_bordersRect.IsIntersect(rect))
      continue;
    Scheme const & scheme = GetScheme(MwmSet::MwmId(info), isDark);
    for (auto const & line : scheme.m_lines)
    {
      m2::RectD bounds;
      for (auto const & p : line.m_points)
        bounds.Add(p);
      if (!bounds.IsIntersect(margin))
        continue;
      cpu_render::LinePrimitive drawn;
      drawn.m_points.reserve(line.m_points.size());
      for (auto const & p : line.m_points)
        drawn.m_points.push_back(toTile(p));
      drawn.m_style.m_color = line.m_color;
      drawn.m_style.m_width = lineWidth;
      list.m_geometry.emplace_back(std::move(drawn));
    }
    if (!showsStations)
      continue;
    for (auto const & station : scheme.m_stations)
    {
      if (!margin.IsPointInside(station.m_point))
        continue;
      // As the phone's marks: white with a dark ring, the transfers larger.
      float const diameter = (station.m_isTransfer ? 9.0f : 6.5f) * visualScale;
      m2::PointF const center = toTile(station.m_point);
      AddDot(center, diameter + 2 * visualScale, isDark ? 0xFF9E9E9E : 0xFF231F20, list);
      AddDot(center, diameter, isDark ? 0xFF2B2B2B : 0xFFFFFFFF, list);
      if (!showsNames || station.m_name.empty() || !rect.IsPointInside(station.m_point))
        continue;
      cpu_render::Overlay name;
      name.m_position = center;
      name.m_text = station.m_name;
      name.m_textStyle.m_fontSize = 11 * visualScale;
      name.m_textStyle.m_color = isDark ? 0xFFDDDDDD : 0xFF231F20;
      name.m_textStyle.m_haloColor = isDark ? 0xFF000000 : 0xFFFFFFFF;
      name.m_textOffsetX = diameter / 2 + 2 * visualScale;
      // Over the map's own labels, as the phone's transit layer.
      name.m_priority = std::numeric_limits<int32_t>::max() / 2;
      name.m_featureId = station.m_featureId;
      list.m_overlays.push_back(std::move(name));
    }
  }
}
}  // namespace wearable
