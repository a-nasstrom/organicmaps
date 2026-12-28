#pragma once

#include "terrain/terrain_serdes.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace terrain_generator
{
// The write side of terrain/terrain_serdes.hpp: DFS chains of one feature geometry and the entropy tables of a scale.
struct Token
{
  // A value of a chain root, two raw tree bits or a context of terrain::impl::TokenContext.
  static uint8_t constexpr kRoot = terrain::impl::kContextCount;
  static uint8_t constexpr kTreeBits = kRoot + 1;

  uint32_t m_value;
  uint8_t m_kind;
};

struct FeatureMesh
{
  std::vector<m2::PointU> m_lattice;
  std::vector<terrain::Altitude> m_altitudes;
  std::vector<uint32_t> m_triangles;  // CCW triples of vertices, every edge has one direction at most once.
};

std::vector<Token> EncodeChains(FeatureMesh const & mesh, m2::PointU const & maxLattice, terrain::Altitude minAltitude);

class TokenCoder
{
public:
  void Count(std::vector<Token> const & tokens);
  // Call it after all the Count() calls and before the Write*() ones.
  void Build();

  template <typename Sink>
  void WriteTables(Sink & sink) const
  {
    for (size_t ctx = 0; ctx < m_counts.size(); ++ctx)
    {
      auto const & counts = m_counts[ctx];
      WriteToSink(sink,
                  static_cast<uint8_t>(std::count_if(counts.begin(), counts.end(), [](auto c) { return c != 0; })));
      for (size_t symbol = 0; symbol < counts.size(); ++symbol)
      {
        if (counts[symbol] == 0)
          continue;
        WriteToSink(sink, static_cast<uint8_t>(symbol));
        WriteToSink(sink, m_lengths[ctx][symbol]);
      }
    }
  }

  void Write(size_t trianglesCount, std::vector<Token> const & tokens, std::vector<uint8_t> & buffer) const;

private:
  template <typename T>
  using PerSymbol = std::array<std::array<T, terrain::impl::kTokenAlphabet>, terrain::impl::kContextCount>;

  PerSymbol<uint64_t> m_counts = {};
  PerSymbol<uint8_t> m_lengths = {};
  PerSymbol<terrain::impl::TokenCode> m_codes = {};
};
}  // namespace terrain_generator
