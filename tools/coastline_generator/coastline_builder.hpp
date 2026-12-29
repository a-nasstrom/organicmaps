#pragma once

#include "geometry/point2d.hpp"

#include <istream>
#include <string>
#include <vector>

namespace coastline_generator
{
/// Points are in degrees: x is a longitude, y is a latitude.
using Line = std::vector<m2::PointD>;

/// Reads all the lines of a shapefile (.shp) from a stream, no seeks are needed.
std::vector<Line> ReadShapefile(std::istream & stream);

/// Joins the lines by their ends into closed rings, the first point is the last one, too. The land is to the right, as
/// osmcoastline writes it (in OpenStreetMap itself it is to the left).
/// The coast of OpenStreetMap is cut at the 180th meridian and around the South Pole: these gaps are closed along
/// the edge of the map. Throws on any other gap.
std::vector<Line> JoinToRings(std::vector<Line> && lines);

/// Writes the sea in the format of the coastline stage of the maps generator.
void BuildSea(std::vector<Line> && rings, size_t threadsCount, std::string const & geomPath,
              std::string const & rawGeomPath);
}  // namespace coastline_generator
