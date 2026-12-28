#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace feature
{
class TypesHolder;
}  // namespace feature

namespace cpu_render
{
// What a hiker or a cyclist looks for on the way.
enum class OutdoorPlace : uint8_t
{
  Water,
  Toilets,
  Shelter,
  Hut,
  Viewpoint,
  Peak,
};

std::string DebugPrint(OutdoorPlace place);

// By the map's types; none for anything else, as a shelter at a bus stop or a platform: it is the stop's, not one on
// the way.
std::optional<OutdoorPlace> GetOutdoorPlace(feature::TypesHolder const & types);

// A mountain pass or a saddle: the map names it on the way, the places ahead do not list it.
bool IsPass(feature::TypesHolder const & types);

// A path, a footway or a track through fields and woods, dashed on the map; no street and no cycleway.
bool IsPath(feature::TypesHolder const & types);
}  // namespace cpu_render
