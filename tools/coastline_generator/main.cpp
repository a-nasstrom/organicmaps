#include "tools/coastline_generator/coastline_builder.hpp"

#include "indexer/classificator_loader.hpp"

#include "platform/platform.hpp"

#include "base/exception.hpp"
#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include <cstdlib>
#include <iostream>

#include <gflags/gflags.h>

DEFINE_string(resources, "", "Directory with the classificator, data/ of the repository.");
DEFINE_string(output, "", "Directory for latest_coasts.geom and latest_coasts.rawgeom.");
DEFINE_uint64(threads_count, 0, "0 is for all the cores.");

int main(int argc, char ** argv)
{
  gflags::SetUsageMessage("Builds the sea from a shapefile of the coastline, the .shp comes to the standard input.");
  gflags::ParseCommandLineFlags(&argc, &argv, true);
  if (FLAGS_output.empty() || FLAGS_resources.empty())
  {
    LOG(LERROR, ("Set --output and --resources"));
    return EXIT_FAILURE;
  }

  auto & platform = GetPlatform();
  platform.SetResourceDir(base::AddSlashIfNeeded(FLAGS_resources));
  classificator::Load();

  try
  {
    std::ios::sync_with_stdio(false);
    auto lines = coastline_generator::ReadShapefile(std::cin);
    LOG(LINFO, ("Lines:", lines.size()));
    auto rings = coastline_generator::JoinToRings(std::move(lines));
    LOG(LINFO, ("Rings:", rings.size()));
    coastline_generator::BuildSea(std::move(rings), FLAGS_threads_count ? FLAGS_threads_count : platform.CpuCores(),
                                  base::JoinPath(FLAGS_output, "latest_coasts.geom"),
                                  base::JoinPath(FLAGS_output, "latest_coasts.rawgeom"));
  }
  catch (RootException const & e)
  {
    LOG(LERROR, ("The sea is not built:", e.Msg()));
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
