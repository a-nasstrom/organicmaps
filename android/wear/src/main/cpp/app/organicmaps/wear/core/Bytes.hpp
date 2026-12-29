#pragma once

#include "geometry/mercator.hpp"
#include "geometry/point2d.hpp"

#include "base/assert.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace wear
{
// What goes to Kotlin and back as bytes. Android's ABIs are all little-endian, as Kotlin reads and writes them.
class ByteWriter
{
public:
  template <typename T>
  void Raw(T value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    m_bytes.insert(m_bytes.end(), p, p + sizeof(T));
  }

  // Count, then latitude and longitude as float pairs.
  void LatLons(std::vector<m2::PointD> const & points)
  {
    Raw(static_cast<int32_t>(points.size()));
    for (auto const & point : points)
    {
      ms::LatLon const latLon = mercator::ToLatLon(point);
      Raw(static_cast<float>(latLon.m_lat));
      Raw(static_cast<float>(latLon.m_lon));
    }
  }

  // Latitude and longitude as doubles.
  void Place(m2::PointD const & point)
  {
    ms::LatLon const latLon = mercator::ToLatLon(point);
    Raw(latLon.m_lat);
    Raw(latLon.m_lon);
  }

  // Its UTF-8 length, then the bytes.
  void String(std::string const & s)
  {
    Raw(static_cast<int32_t>(s.size()));
    m_bytes.insert(m_bytes.end(), s.begin(), s.end());
  }

  std::vector<uint8_t> Take() { return std::move(m_bytes); }

private:
  std::vector<uint8_t> m_bytes;
};

// The same written by Kotlin.
class ByteReader
{
public:
  explicit ByteReader(std::vector<uint8_t> bytes) : m_bytes(std::move(bytes)) {}

  bool IsEmpty() const { return m_at == m_bytes.size(); }

  template <typename T>
  T Raw()
  {
    T value{};
    std::memcpy(&value, Next(sizeof(T)), sizeof(T));
    return value;
  }

  std::vector<m2::PointD> LatLons()
  {
    std::vector<m2::PointD> points(static_cast<size_t>(Raw<int32_t>()));
    for (auto & point : points)
    {
      auto const lat = Raw<float>();
      auto const lon = Raw<float>();
      point = mercator::FromLatLon(lat, lon);
    }
    return points;
  }

  m2::PointD Place()
  {
    auto const lat = Raw<double>();
    auto const lon = Raw<double>();
    return mercator::FromLatLon(lat, lon);
  }

  std::string String()
  {
    auto const size = static_cast<size_t>(Raw<int32_t>());
    return {reinterpret_cast<char const *>(Next(size)), size};
  }

private:
  uint8_t const * Next(size_t size)
  {
    ASSERT_LESS_OR_EQUAL(m_at + size, m_bytes.size(), ());
    auto const * p = m_bytes.data() + m_at;
    m_at += size;
    return p;
  }

  std::vector<uint8_t> m_bytes;
  size_t m_at = 0;
};
}  // namespace wear
