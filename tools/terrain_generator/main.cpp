#include "tools/terrain_generator/heights.hpp"
#include "tools/terrain_generator/sea_mask.hpp"
#include "tools/terrain_generator/twm_builder.hpp"

#include "indexer/classificator_loader.hpp"

#include "platform/platform.hpp"

#include "coding/file_writer.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"
#include "base/string_utils.hpp"
#include "base/timer.hpp"

#include <cstdlib>

#include <gflags/gflags.h>

DEFINE_string(heights, "", "Directory of the N46E014.SRTMGL1.hgt.zip tiles.");
DEFINE_string(depths, "", "Directory of the same tiles with the depths of the sea. Without it the sea is flat.");
DEFINE_string(block, "", "South-west corner of the block, like N45E013. It is the name of the file, too.");
DEFINE_int32(width, 1, "Width of the block in degrees.");
DEFINE_int32(height, 1, "Height of the block in degrees.");
DEFINE_int32(raster_error, 3, "Max error of the most detailed heights, 1-3 meters.");
DEFINE_string(output, "", "Directory for the .twm file.");
DEFINE_string(check, "", "Only compare this .twm file with the heights of the block.");
DEFINE_string(
    sea_masks, "",
    "Tiles like N45E013,N46E013: only write the sea of each to <output>/N45E013.sea, a byte for a node, rows from "
    "north to south.");
DEFINE_int32(margin, 0, "Nodes around a tile to write to its mask, too.");
DEFINE_string(coasts, "", "latest_coasts.geom of coastline_generator_tool, for the masks.");
DEFINE_string(resources, "", "data/ of the repository, for the masks.");

namespace
{
bool WriteSeaMasks()
{
  if (FLAGS_output.empty() || FLAGS_coasts.empty() || FLAGS_resources.empty())
    return false;

  std::vector<std::string_view> const names = strings::Tokenize(FLAGS_sea_masks, ",");
  std::vector<terrain::GridBlock> tiles(names.size());
  for (size_t i = 0; i < names.size(); ++i)
    if (!terrain::ParseBlockName(names[i], tiles[i].m_bottom, tiles[i].m_left))
      return false;

  GetPlatform().SetResourceDir(base::AddSlashIfNeeded(FLAGS_resources));
  classificator::Load();
  auto const masks = terrain_generator::BuildSeaMasks(FLAGS_coasts, tiles, FLAGS_margin);
  for (size_t i = 0; i < tiles.size(); ++i)
  {
    FileWriter writer(base::JoinPath(FLAGS_output, std::string(names[i]) + ".sea"));
    writer.Write(masks[i].m_data.data(), masks[i].m_data.size());
  }
  return true;
}
}  // namespace

int main(int argc, char ** argv)
{
  gflags::SetUsageMessage("Builds a terrain (.twm) file from heights and checks it.");
  gflags::ParseCommandLineFlags(&argc, &argv, true);

  if (!FLAGS_sea_masks.empty())
  {
    if (WriteSeaMasks())
      return EXIT_SUCCESS;
    LOG(LERROR, ("Set --output, --coasts, --resources and good names of --sea_masks"));
    return EXIT_FAILURE;
  }

  terrain::GridBlock block;
  block.m_width = FLAGS_width;
  block.m_height = FLAGS_height;
  if (!terrain::ParseBlockName(FLAGS_block, block.m_bottom, block.m_left) || !terrain::IsValidBlock(block) ||
      FLAGS_heights.empty() || (FLAGS_output.empty() == FLAGS_check.empty()))
  {
    LOG(LERROR, ("Set --heights, --block and one of --output, --check"));
    return EXIT_FAILURE;
  }

  base::Timer timer;
  auto heights = terrain_generator::LoadHeights(FLAGS_heights, block);
  if (!FLAGS_depths.empty())
    terrain_generator::AddDepths(FLAGS_depths, block, heights);
  LOG(LINFO, ("Heights are loaded in", timer.ElapsedSeconds()));
  std::string path = FLAGS_check;
  if (path.empty())
  {
    path = base::JoinPath(FLAGS_output, block.GetFileName());
    timer.Reset();
    terrain_generator::BuildTwm(heights, block, FLAGS_raster_error, path);
    LOG(LINFO, (path, "is built in", timer.ElapsedSeconds()));
  }
  if (!terrain_generator::CheckTwm(heights, block, path))
  {
    LOG(LERROR, ("The surface has holes or overlaps", path));
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
