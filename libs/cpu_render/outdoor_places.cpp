#include "cpu_render/outdoor_places.hpp"

#include "indexer/classificator.hpp"
#include "indexer/feature_data.hpp"

#include "base/assert.hpp"
#include "base/stl_helpers.hpp"

#include <algorithm>
#include <map>
#include <string_view>
#include <vector>

namespace cpu_render
{
namespace
{
class Types
{
public:
  Types()
  {
    auto const & c = classif();
    auto const add = [&](std::vector<std::string_view> const & path, std::optional<OutdoorPlace> place)
    { m_places.emplace(c.GetTypeByPath(path), place); };
    add({"amenity", "drinking_water"}, OutdoorPlace::Water);
    add({"amenity", "water_point"}, OutdoorPlace::Water);
    add({"natural", "spring"}, OutdoorPlace::Water);
    add({"amenity", "toilets"}, OutdoorPlace::Toilets);
    add({"amenity", "shelter"}, OutdoorPlace::Shelter);
    add({"amenity", "shelter", "basic_hut"}, OutdoorPlace::Hut);
    add({"amenity", "shelter", "public_transport"}, {});
    add({"amenity", "shelter", "bomb_shelter"}, {});
    add({"highway", "bus_stop"}, {});
    add({"public_transport", "platform"}, {});
    add({"tourism", "alpine_hut"}, OutdoorPlace::Hut);
    add({"tourism", "wilderness_hut"}, OutdoorPlace::Hut);
    add({"tourism", "viewpoint"}, OutdoorPlace::Viewpoint);
    add({"natural", "peak"}, OutdoorPlace::Peak);
    add({"natural", "volcano"}, OutdoorPlace::Peak);
  }

  std::optional<OutdoorPlace> Get(feature::TypesHolder const & types) const
  {
    std::optional<OutdoorPlace> place;
    for (uint32_t const type : types)
    {
      // The exact type first (a basic hut is a hut), then its two levels (amenity-shelter).
      uint32_t truncated = type;
      ftype::TruncValue(truncated, 2);
      for (uint32_t const t : {type, truncated})
      {
        if (auto const it = m_places.find(t); it != m_places.end())
        {
          if (!it->second)
            return {};
          if (!place)
            place = it->second;
          break;
        }
      }
    }
    return place;
  }

private:
  // None for the types that make an object no outdoor place whatever its others.
  std::map<uint32_t, std::optional<OutdoorPlace>> m_places;
};
}  // namespace

std::string DebugPrint(OutdoorPlace place)
{
  switch (place)
  {
  case OutdoorPlace::Water: return "Water";
  case OutdoorPlace::Toilets: return "Toilets";
  case OutdoorPlace::Shelter: return "Shelter";
  case OutdoorPlace::Hut: return "Hut";
  case OutdoorPlace::Viewpoint: return "Viewpoint";
  case OutdoorPlace::Peak: return "Peak";
  }
  UNREACHABLE();
}

std::optional<OutdoorPlace> GetOutdoorPlace(feature::TypesHolder const & types)
{
  static Types const instance;
  return instance.Get(types);
}

bool IsPass(feature::TypesHolder const & types)
{
  static uint32_t const pass = classif().GetTypeByPath({"mountain_pass"});
  static uint32_t const saddle = classif().GetTypeByPath({"natural", "saddle"});
  return types.Has(pass) || types.Has(saddle);
}

bool IsPath(feature::TypesHolder const & types)
{
  static std::vector<uint32_t> const paths = []
  {
    std::vector<uint32_t> result;
    for (auto const * way : {"bridleway", "footway", "ladder", "path", "steps", "track"})
      result.push_back(classif().GetTypeByPath({"highway", way}));
    result.push_back(classif().GetTypeByPath({"piste:type", "hike"}));
    return result;
  }();
  return std::any_of(types.begin(), types.end(), [](uint32_t type)
  {
    ftype::TruncValue(type, 2);
    return base::IsExist(paths, type);
  });
}
}  // namespace cpu_render
