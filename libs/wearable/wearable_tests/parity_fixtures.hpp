#pragma once

#include "wearable/activity_journal.hpp"
#include "wearable/workout_session.hpp"

#include <optional>
#include <string>
#include <vector>

// The parity harness (docs/WEARABLES_PLAN_C.md, 3B): recorded outings as journal fixtures, each with what replaying it
// must give. The core replays a fixture to its expectation (parity_tests.cpp); each watch's bridge replays the same
// file through its own code to the same values (wear_bridge_tests.cpp, watch_bridge_tests.mm). A field log is the same
// file: README.md in this folder tells how one becomes a fixture.
namespace parity
{
// The fixtures, in data/test_data/wearable/parity: <name>.journal, <name>.expected, and for the Wear OS bridge
// <name>.wear (what its JNI functions return, read by the Kotlin test as the app reads them).
std::vector<std::string> const & FixtureNames();
// A fixture's file as the tests read it, by its extension (".journal", ".expected", ".wear").
std::string FixturePath(std::string const & name, std::string const & extension);
// Where a regeneration writes it: the repository's data folder, the tests run from the repository's root.
std::string WritablePath(std::string const & name, std::string const & extension);
// Set to write the fixtures anew from today's core instead of checking them.
bool IsRegenerating();

// Runs the fixture's outing live through the core into a journal at `path` (the GPS simulator's positions, the
// heart, the power plan, the motion, the user's pauses and laps, a kill and a recovery); a field log is copied.
void Generate(std::string const & name, std::string const & path);

// One line of an expectation: a key and its values, a value "none" for one not known; a text for route_id.
struct Line
{
  std::string m_key;
  std::vector<std::optional<double>> m_values;
  std::string m_text;
};
using Lines = std::vector<Line>;

std::string ToText(Lines const & lines);
Lines Parse(std::string const & text);
std::string ReadFile(std::string const & path);
void WriteFile(std::string const & path, std::string const & text);

// What replaying the journal gives, as the core tells it: the header, the snapshot at the end, the summary, the
// pauses, the laps, the samples, the way, the events, the progress; with the route of the fixture, the guidance's
// notices along it as well.
Lines Describe(std::string const & name, wearable::activity_journal::Contents const & contents);
// The same lines from a session and its events, as a bridge's values are compared with.
Lines DescribeSession(wearable::WorkoutSession const & session,
                      std::vector<wearable::WorkoutSession::Event> const & events);

// The lines with this key, in order.
Lines Select(Lines const & lines, std::string const & key);
// Equal within the numbers' noise (1e-6 relative); the first difference as text, empty when equal.
std::string Compare(Lines const & expected, Lines const & actual);
}  // namespace parity
