#include "tools/terrain_generator/raster_encoder.hpp"

#include "tools/terrain_generator/tin_builder.hpp"

#include "terrain/sz3_decoder.hpp"
#include "terrain/sz3_profile.hpp"

#include "coding/varint.hpp"
#include "coding/write_to_sink.hpp"
#include "coding/writer.hpp"

#include <algorithm>

#include <zlib.h>

namespace terrain_generator
{
using namespace terrain;

namespace
{
using Bytes = std::vector<uint8_t>;

Bytes Deflate(Bytes const & data)
{
  auto size = compressBound(static_cast<uLong>(data.size()));
  Bytes result(size);
  CHECK_EQUAL(compress2(result.data(), &size, data.data(), static_cast<uLong>(data.size()), Z_BEST_COMPRESSION), Z_OK,
              ());
  result.resize(size);
  return result;
}

Bytes MakeFrame(sz3::FrameLossless lossless, Bytes const & stream)
{
  Bytes frame;
  MemWriter<Bytes> writer(frame);
  WriteToSink(writer, static_cast<uint8_t>(lossless));
  if (lossless == sz3::FrameLossless::Deflate)
  {
    WriteVarUint(writer, static_cast<uint32_t>(stream.size()));
    auto const deflated = Deflate(stream);
    writer.Write(deflated.data(), deflated.size());
  }
  else
  {
    writer.Write(stream.data(), stream.size());
  }
  return frame;
}

Bytes EncodeFrame(std::vector<Altitude> const & heights, uint32_t nodesX, uint32_t nodesY, double maxError)
{
  Bytes best;
  for (auto const interpolation : {SZ3::INTERP_ALGO_LINEAR, SZ3::INTERP_ALGO_CUBIC})
  {
    for (uint8_t const direction : {0, 1})
    {
      auto config = sz3::MakeConfig(nodesX, nodesY);
      config.absErrorBound = maxError;
      config.interpAlgo = interpolation;
      config.interpDirection = direction;
      std::vector<float> values(heights.begin(), heights.end());
      Bytes stream(8 * values.size() + 4096);
      stream.resize(sz3::MakeCompressor(sz3::Quantizer(config.absErrorBound))
                        .compress(config, values.data(), stream.data(), stream.size()));
      for (auto const lossless : {sz3::FrameLossless::Bypass, sz3::FrameLossless::Deflate})
      {
        auto frame = MakeFrame(lossless, stream);
        if (best.empty() || frame.size() < best.size())
          best = std::move(frame);
      }
    }
  }
  return best;
}
}  // namespace

RasterPayload EncodeRaster(std::vector<Altitude> const & heights, uint32_t cellsX, uint32_t cellsY, uint32_t maxError)
{
  CHECK(maxError >= 1 && maxError <= 3, (maxError, "The perimeter corrections take 3 bits"));
  uint32_t const nodesX = cellsX + 1, nodesY = cellsY + 1;
  CHECK_EQUAL(heights.size(), size_t{nodesX} * nodesY, ());
  auto const [minimum, maximum] = std::minmax_element(heights.begin(), heights.end());

  Bytes best;
  std::vector<Altitude> decoded;
  HeightsView const view{heights.data(), nodesX, nodesX, nodesY};
  // A patch with the sea may need less error, down to none.
  for (uint32_t error = maxError;; --error)
  {
    best = EncodeFrame(heights, nodesX, nodesY, error + 0.49);
    decoded = DecodeSz3(best, nodesX, nodesY, *minimum, *maximum);
    bool isSeaFlat = true;
    for (size_t i = 0; i < heights.size(); ++i)
    {
      CHECK_LESS_OR_EQUAL(std::abs(decoded[i] - heights[i]), static_cast<int>(error), (i));
      isSeaFlat = isSeaFlat && (decoded[i] == 0 || !IsSea(view, i % nodesX, i / nodesX));
    }
    if (isSeaFlat)
      break;
  }

  RasterPerimeter const perimeter(cellsX, cellsY);
  std::vector<uint32_t> corrections;
  uint32_t previous = 0;
  for (uint32_t ordinal = 0; ordinal < perimeter.Size(); ++ordinal)
  {
    auto const node = perimeter(ordinal);
    int32_t const correction = heights[node] - decoded[node];
    if (correction == 0)
      continue;
    corrections.push_back(((ordinal - previous) << 3) | bits::ZigZagEncode(correction));
    previous = ordinal;
  }
  Bytes border;
  MemWriter<Bytes> borderWriter(border);
  WriteVarUint(borderWriter, static_cast<uint32_t>(corrections.size()));
  for (uint32_t const correction : corrections)
    WriteVarUint(borderWriter, correction);
  auto const deflated = Deflate(border);
  bool const deflate = deflated.size() < border.size();

  RasterPayload result{deflate ? RasterCodec::Sz3ZlibBorder : RasterCodec::Sz3, {}};
  MemWriter<Bytes> writer(result.m_bytes);
  WriteVarUint(writer, static_cast<uint32_t>(best.size()));
  writer.Write(best.data(), best.size());
  auto const & last = deflate ? deflated : border;
  writer.Write(last.data(), last.size());
  return result;
}
}  // namespace terrain_generator
