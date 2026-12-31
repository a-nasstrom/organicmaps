#pragma once

#include "wearable/workout_metrics.hpp"

#include "routing/vehicle_mask.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace wearable
{
// The inputs of a workout as they come, appended to one file from its start to its saved summary: the file left at
// a launch is a workout that did not end, and replaying it through WorkoutSession gives the state it had. The same
// file is a field log and a test's fixture. Format: docs/wearables_review/12_journal_session_design.md §1.
// Little-endian, a versioned header, then records of `len u8, type u8, t u32, payload`. No checksums: a kill or a
// dead battery leaves a torn last record, which the reader drops.
namespace activity_journal
{
uint8_t constexpr kVersion = 1;
// Of record time between two writes to the disk: what a dead battery may lose at most.
uint32_t constexpr kFlushIntervalMs = 30'000;
// At most one pressure each this often: both watches give at least that, and 8 h of them are 288 KB.
uint32_t constexpr kPressureIntervalMs = 1000;

struct Header
{
  WorkoutKind m_kind = WorkoutKind::Walk;
  routing::VehicleType m_vehicle = routing::VehicleType::Pedestrian;
  bool m_autoPause = false;
  // Without a route.
  bool m_isFree = false;
  // A navigation on the approach to its route's start, which the workout does not count: the header alone, so that a
  // kill there keeps the outing (C7). A bit of the flags byte older versions leave 0.
  bool m_waitsForRoute = false;
  // Unix ms at t = 0.
  int64_t m_wallStartMs = 0;
  // 0: no laps by distance.
  double m_lapUnitMeters = 0;
  double m_distanceFilterMeters = 0;
  // The platform's name of what is followed, to take it again on a recovery; empty for a free workout.
  std::string m_routeId;

  bool operator==(Header const &) const = default;
};

// A position. The DEM height and slope are what the map tells there: the bridge fills them, as a test without maps
// cannot.
struct Fix
{
  double m_lat = 0;
  double m_lon = 0;
  std::optional<double> m_altitude;
  std::optional<double> m_horizontalAccuracy;
  std::optional<double> m_verticalAccuracy;
  // The GPS's (Doppler) speed, m/s, and its accuracy.
  std::optional<double> m_speed;
  std::optional<double> m_speedAccuracy;
  // Degrees from the north.
  std::optional<double> m_course;
  std::optional<double> m_demAltitude;

  bool operator==(Fix const &) const = default;
};

struct HeartRate
{
  double m_bpm = 0;
  bool operator==(HeartRate const &) const = default;
};

// The barometer's air pressure, and the air's temperature when the watch measures it; at most one each
// kPressureIntervalMs (WorkoutSession::OnPressure). The temperature follows the pressure only when known: older
// readers, which read the pressure alone, skip it.
struct Pressure
{
  double m_pascals = 0;
  std::optional<double> m_celsius;
  bool operator==(Pressure const &) const = default;
};

enum class UserAction : uint8_t
{
  ManualPause = 1,
  ManualResume,
  Lap,
  End,
};

// The power plan's distance filter from this time on, and whether the precise GPS rests (the user stands still, only
// coarse positions are asked for and none reaches the workout).
struct Plan
{
  double m_distanceFilterMeters = 0;
  bool m_isResting = false;
  bool operator==(Plan const &) const = default;
};

// The motion coprocessor's state from this time on: the user is still, or walks, runs, rides or drives; none once its
// updates stop. Older readers skip this record type.
struct Motion
{
  std::optional<bool> m_isStill;
  bool operator==(Motion const &) const = default;
};

// How far along the followed route's line the user has come, in meters from its start: a recovered navigation goes on
// from there, never back nor to a loop's finish near its start. Zero when a new line is followed, none when the outing
// goes on without one (WorkoutSession::OnArrival). Older readers skip this record type.
struct Progress
{
  std::optional<double> m_passedMeters;
  bool operator==(Progress const &) const = default;
};

// The moving time the screens showed up to here (WorkoutSession's latch), written when a stop told late is about to
// take seconds off the moving time: a replay (a recovery) shows what was shown, not less (finding R-1). Kept whole.
// Older readers skip this record type.
struct Shown
{
  double m_movingSeconds = 0;
  bool operator==(Shown const &) const = default;
};

// The terrain's height under a position (the maps' DEM), read for it by the watch a moment after the position came:
// the barometer's offset (review 8 P1-2). Taken only for the last position, which the coordinates name. Older readers
// skip this record type.
struct Terrain
{
  double m_lat = 0;
  double m_lon = 0;
  double m_meters = 0;
  bool operator==(Terrain const &) const = default;
};

// A place the user marked on the way ("I was here"), numbered from 1 within the outing. On the disk at once, as a
// user's action. Older readers skip this record type.
struct Mark
{
  double m_lat = 0;
  double m_lon = 0;
  int m_number = 0;
  // Dropped with no position known: it is where the next one is, the coordinates say nothing. Written only when so, a
  // byte older readers skip.
  bool m_isWaiting = false;
  bool operator==(Mark const &) const = default;
};

// This many positions came together, the ones just before this record among them: whether a watch delivers them so
// (PWR-19). Older readers skip this record type.
struct Batch
{
  int m_positions = 0;
  bool operator==(Batch const &) const = default;
};

// The wall time at a record time: written with each periodic flush and at a relaunch.
struct Anchor
{
  int64_t m_wallMs = 0;
  bool m_isRelaunch = false;
  bool operator==(Anchor const &) const = default;
};

struct Record
{
  using Data =
      std::variant<Fix, HeartRate, Pressure, UserAction, Plan, Anchor, Motion, Progress, Shown, Terrain, Mark, Batch>;

  // Milliseconds since the workout's start on the monotonic clock.
  uint32_t m_timeMs = 0;
  Data m_data;

  bool operator==(Record const &) const = default;
};

struct Contents
{
  Header m_header;
  std::vector<Record> m_records;
  // The end of the last whole record: a writer reopening the file truncates it there.
  uint64_t m_validBytes = 0;
  // Bytes after the last whole record: a kill while writing, expected, not a corruption.
  bool m_hasTornTail = false;
};

// None without a file, with a wrong magic, a greater version or a header cut short. Stops silently at the first
// incomplete or type 0 record; never throws on the records.
std::optional<Contents> Read(std::string const & path);
// The same over bytes in memory.
std::optional<Contents> Parse(std::vector<uint8_t> const & bytes);

// The record as it is written and read back: the values rounded to the format's units, saturated or unknown.
Record Quantize(Record const & record);

class Writer
{
public:
  // A new file with the header, on the disk at once. None when it cannot be written.
  static std::unique_ptr<Writer> Create(std::string const & path, Header const & header);
  // Appends to a file after its last whole record, cutting a torn tail. None when it cannot be opened.
  static std::unique_ptr<Writer> Reopen(std::string const & path, uint64_t validBytes);

  ~Writer();

  // Writes the record at once (the page cache outlives a killed process) and returns it as a reader will decode it.
  // A write that fails or is partial is cut back to the record's start and journaling stops: the file stays whole.
  Record Append(Record const & record);
  // A user's action (a mark too) or an anchor, or kFlushIntervalMs of record time since the last sync: the file is due
  // on the disk after this record. The caller writes an Anchor before a periodic sync.
  bool IsFlushDue(Record const & record) const;
  // Records wait for a sync for kFlushIntervalMs at the time.
  bool IsIntervalDue(uint32_t timeMs) const;
  // Syncs what was written to the disk (only a power loss needs it): on a thread of its own, not to hold up the
  // caller's, unless waiting for it.
  void Flush(bool waits = false);
  bool HasFailed() const { return m_hasFailed; }

private:
  Writer(int fd, uint64_t size);

  int m_fd;
  // The file's size: a failed write is cut back to it.
  uint64_t m_size;
  bool m_hasFailed = false;
  bool m_isSynced = true;
  // Synced on this thread since the last record: on the disk, no wait needed (the header's sync counts).
  bool m_isDurable = true;
  uint32_t m_lastAppendMs = 0;
  uint32_t m_lastFlushMs = 0;
};

std::string DebugPrint(Header const & header);
std::string DebugPrint(UserAction action);
std::string DebugPrint(Record const & record);
}  // namespace activity_journal
}  // namespace wearable
