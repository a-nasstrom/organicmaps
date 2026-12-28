#include "tools/terrain_generator/geometry_encoder.hpp"

#include "coding/bit_streams.hpp"
#include "coding/writer.hpp"

#include <algorithm>
#include <bit>
#include <queue>
#include <unordered_map>

namespace terrain_generator
{
using namespace terrain::impl;

namespace
{
uint32_t constexpr kNone = std::numeric_limits<uint32_t>::max();

uint32_t Zigzag(int64_t value)
{
  return bits::ZigZagEncode(static_cast<int32_t>(value));
}

// The order of the triangles and of their vertices mirrors terrain::impl::DecodeChains.
class ChainEncoder
{
public:
  ChainEncoder(FeatureMesh const & mesh, m2::PointU const & maxLattice, terrain::Altitude minAltitude)
    : m_mesh(mesh)
    , m_maxLattice(maxLattice)
    , m_minAltitude(minAltitude)
    , m_visited(mesh.m_triangles.size() / 3)
    , m_slots(mesh.m_lattice.size(), kNone)
  {
    m_edges.reserve(mesh.m_triangles.size());
    for (uint32_t e = 0; e < mesh.m_triangles.size(); ++e)
    {
      uint32_t const next = e % 3 == 2 ? e - 2 : e + 1;
      CHECK(m_edges.emplace(Key(mesh.m_triangles[e], mesh.m_triangles[next]), e / 3).second, ("Bad orientation", e));
    }
  }

  std::vector<Token> Encode()
  {
    // One chain covers a whole connected part.
    for (uint32_t t = 0; t < m_visited.size(); ++t)
      if (!m_visited[t])
        EncodeChain(FindRoot(t));
    return std::move(m_tokens);
  }

private:
  struct Step
  {
    uint32_t m_triangle, m_u, m_v, m_pred;
  };

  static uint64_t Key(uint32_t u, uint32_t v) { return (uint64_t{u} << 32) | v; }

  uint32_t Neighbor(uint32_t u, uint32_t v) const
  {
    auto const it = m_edges.find(Key(v, u));
    return it == m_edges.end() ? kNone : it->second;
  }

  // An edge of the connected part which has no triangle across it.
  uint32_t FindRoot(uint32_t triangle) const
  {
    std::vector<uint32_t> queue = {triangle};
    std::vector<bool> seen(m_visited.size());
    seen[triangle] = true;
    for (size_t i = 0; i < queue.size(); ++i)
    {
      for (uint32_t k = 0; k < 3; ++k)
      {
        uint32_t const e = 3 * queue[i] + k;
        uint32_t const nb = Neighbor(m_mesh.m_triangles[e], m_mesh.m_triangles[k == 2 ? e - 2 : e + 1]);
        if (nb == kNone)
          return e;
        if (!seen[nb])
        {
          seen[nb] = true;
          queue.push_back(nb);
        }
      }
    }
    CHECK(false, ("A closed surface"));
    return kNone;
  }

  void Push(int64_t value, uint8_t kind) { m_tokens.push_back({static_cast<uint32_t>(value), kind}); }

  uint8_t VisitChildren(uint32_t a, uint32_t b, uint32_t c)
  {
    uint8_t tree = 0;
    uint32_t const first = Neighbor(b, c);
    if (first != kNone && !m_visited[first])
    {
      m_visited[first] = true;
      tree |= 1;
    }
    uint32_t const second = Neighbor(c, a);
    if (second != kNone && !m_visited[second])
    {
      m_visited[second] = true;
      tree |= 2;
      m_stack.push_back({second, a, c, b});
    }
    if (tree & 1)
      m_stack.push_back({first, c, b, a});
    return tree;
  }

  void EncodeChain(uint32_t rootEdge)
  {
    uint32_t const root = rootEdge / 3, k = rootEdge % 3;
    uint32_t const a = m_mesh.m_triangles[rootEdge];
    uint32_t const b = m_mesh.m_triangles[3 * root + (k + 1) % 3];
    uint32_t const c = m_mesh.m_triangles[3 * root + (k + 2) % 3];
    m_visited[root] = true;
    uint8_t const rootTree = VisitChildren(a, b, c);

    auto const & lattice = m_mesh.m_lattice;
    auto const & altitudes = m_mesh.m_altitudes;
    Push(lattice[a].x, Token::kRoot);
    Push(lattice[a].y, Token::kRoot);
    for (auto const [from, to] : {std::pair{a, b}, {b, c}})
    {
      Push(Zigzag(int64_t{lattice[to].x} - lattice[from].x), Token::kRoot);
      Push(Zigzag(int64_t{lattice[to].y} - lattice[from].y), Token::kRoot);
    }
    Push(rootTree, Token::kTreeBits);
    Push(altitudes[a] - m_minAltitude, Token::kRoot);
    Push(Zigzag(altitudes[b] - altitudes[a]), Token::kRoot);
    Push(Zigzag(altitudes[c] - altitudes[b]), Token::kRoot);
    for (uint32_t const v : {a, b, c})
      m_slots[v] = m_slotsCount++;

    while (!m_stack.empty())
    {
      Step const step = m_stack.back();
      m_stack.pop_back();
      auto const * vertices = &m_mesh.m_triangles[3 * step.m_triangle];
      uint32_t const w =
          *std::find_if(vertices, vertices + 3, [&](uint32_t v) { return v != step.m_u && v != step.m_v; });
      uint8_t const tree = VisitChildren(step.m_u, step.m_v, w);
      if (m_slots[w] != kNone)
      {
        Push(kKnownVertexToken | tree, kEventContext);
        Push(m_slotsCount - 1 - m_slots[w], kBackrefContext);
        continue;
      }
      auto const p = PredictLattice(lattice[step.m_u], lattice[step.m_v], lattice[step.m_pred], m_maxLattice);
      Push(tree, kEventContext);
      Push(Zigzag(int64_t{lattice[w].x} - p.x), kDxContext);
      Push(Zigzag(int64_t{lattice[w].y} - p.y), kDyContext);
      Push(Zigzag(altitudes[w] - (altitudes[step.m_u] + altitudes[step.m_v] - altitudes[step.m_pred])), kDzContext);
      m_slots[w] = m_slotsCount++;
    }
  }

  FeatureMesh const & m_mesh;
  m2::PointU const m_maxLattice;
  terrain::Altitude const m_minAltitude;
  std::unordered_map<uint64_t, uint32_t> m_edges;
  std::vector<bool> m_visited;
  std::vector<Step> m_stack;
  uint32_t m_slotsCount = 0;
  std::vector<uint32_t> m_slots;  // The last emitted slot per vertex.
  std::vector<Token> m_tokens;
};

uint32_t GetSymbol(Token const & token)
{
  return token.m_kind == kEventContext ? token.m_value : static_cast<uint32_t>(std::bit_width(token.m_value));
}

// Huffman code lengths. Flattens the counts until the longest code fits the format.
std::array<uint8_t, kTokenAlphabet> GetLengths(std::array<uint64_t, kTokenAlphabet> counts)
{
  while (true)
  {
    using Node = std::pair<uint64_t, uint32_t>;
    std::priority_queue<Node, std::vector<Node>, std::greater<>> queue;
    std::vector<uint32_t> parents(kTokenAlphabet, kNone);
    for (uint32_t symbol = 0; symbol < kTokenAlphabet; ++symbol)
      if (counts[symbol] != 0)
        queue.emplace(counts[symbol], symbol);
    while (queue.size() > 1)
    {
      auto const [countA, a] = queue.top();
      queue.pop();
      auto const [countB, b] = queue.top();
      queue.pop();
      auto const parent = static_cast<uint32_t>(parents.size());
      parents[a] = parents[b] = parent;
      parents.push_back(kNone);
      queue.emplace(countA + countB, parent);
    }

    std::array<uint8_t, kTokenAlphabet> lengths = {};
    for (uint32_t symbol = 0; symbol < kTokenAlphabet; ++symbol)
      for (uint32_t node = parents[symbol]; node != kNone; node = parents[node])
        ++lengths[symbol];
    if (*std::max_element(lengths.begin(), lengths.end()) <= kFlatCodeBits)
      return lengths;
    for (auto & count : counts)
      count = (count + 1) / 2;
  }
}
}  // namespace

std::vector<Token> EncodeChains(FeatureMesh const & mesh, m2::PointU const & maxLattice, terrain::Altitude minAltitude)
{
  return ChainEncoder(mesh, maxLattice, minAltitude).Encode();
}

void TokenCoder::Count(std::vector<Token> const & tokens)
{
  for (auto const & token : tokens)
    if (token.m_kind < kContextCount)
      ++m_counts[token.m_kind][GetSymbol(token)];
}

void TokenCoder::Build()
{
  for (size_t ctx = 0; ctx < m_counts.size(); ++ctx)
  {
    m_lengths[ctx] = GetLengths(m_counts[ctx]);
    AssignCanonicalCodes(m_lengths[ctx], m_codes[ctx]);
  }
}

void TokenCoder::Write(size_t trianglesCount, std::vector<Token> const & tokens, std::vector<uint8_t> & buffer) const
{
  MemWriter<std::vector<uint8_t>> writer(buffer);
  writer.Seek(buffer.size());
  WriteVarUint(writer, static_cast<uint64_t>(trianglesCount));
  BitWriter<MemWriter<std::vector<uint8_t>>> out(writer);
  auto const writeMantissa = [&out](uint32_t value)
  {
    auto const width = static_cast<uint32_t>(std::bit_width(value));
    CHECK_LESS_OR_EQUAL(width, kMaxToken, ());
    if (width > 1)
      out.WriteAtMost32Bits(value & ((uint32_t{1} << (width - 1)) - 1), static_cast<uint8_t>(width - 1));
  };
  for (auto const & token : tokens)
  {
    if (token.m_kind == Token::kTreeBits)
    {
      out.Write(static_cast<uint8_t>(token.m_value), 2);
    }
    else if (token.m_kind == Token::kRoot)
    {
      out.Write(static_cast<uint8_t>(std::bit_width(token.m_value)), kRootWidthBits);
      writeMantissa(token.m_value);
    }
    else
    {
      auto const & code = m_codes[token.m_kind][GetSymbol(token)];
      out.WriteAtMost32Bits(code.m_bits, code.m_length);
      if (token.m_kind != kEventContext)
        writeMantissa(token.m_value);
    }
  }
}
}  // namespace terrain_generator
