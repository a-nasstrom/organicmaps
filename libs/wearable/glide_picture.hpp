#pragma once

#include "wearable/look.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/position_mark.hpp"

#include "geometry/point2d.hpp"

#include <optional>

namespace wearable
{
// What a glide of the map or of the position's mark shows at a moment (docs/WEARABLES_FEATURES.md, "Compass button and
// map orientation"). The means and the glides are stepped at the screen's rate, but while the wrist only trembles most
// steps move nothing by what can be seen: a picture is drawn again once it differs from the last drawn one, so that a
// slow movement adds up.
struct GlidePicture
{
  m2::PointD m_center{0, 0};  // mercator
  double m_zoom = 15;
  // Degrees, the direction at the top of the screen and the map's angle.
  double m_heading = 0;
  double m_tilt = 0;
  // Of the center, pixels from the middle of the screen.
  m2::PointD m_centerOffsetPx{0, 0};

  // Mercator; none without a mark.
  std::optional<m2::PointD> m_position;
  // Where the mark glides to: the distances told on the map are from there.
  std::optional<m2::PointD> m_latestPosition;
  PositionMark m_mark;
  // 0 without the circle.
  double m_accuracyMeters = 0;
  bool m_isDimmed = false;
};

struct GlideScreen
{
  m2::PointD m_sizePx{0, 0};
  bool m_isRound = false;
  double m_pxPerPoint = 1;
  double m_tileSizePx = 256;
};

// Half a pixel of the watch: less is told only by the shades of the edges, and what moves by more at each step is still
// drawn at each.
double constexpr kSeenShiftPx = 0.5;

// How far what is drawn moves on the screen from one picture to the other, pixels: the farthest of the map's points by
// the screen's edge, of the arrow's corners and of the circles' edges. Infinite when something comes, goes or is
// dimmed, and with another position to go to.
double GetShiftPx(GlidePicture const & from, GlidePicture const & to, GlideScreen const & screen);

// Whether the picture is to be drawn over the last drawn one. The last one of a glide is drawn anyway.
bool IsShiftSeen(GlidePicture const & drawn, GlidePicture const & next, GlideScreen const & screen);

// The position and the map's turn glide to where they go with these times, by both apps.
double constexpr kPositionGlideSeconds = 0.3;
double constexpr kMapTurnGlideSeconds = 0.12;
double constexpr kPositionThereMeters = 0.3;
double constexpr kMapTurnedDegrees = 0.5;

// What a glide goes by until any news: a reading of the compass, a position, a tap.
struct GlideAim
{
  MapTurn m_turn = MapTurn::NorthUp;
  bool m_isOuting = false;
  bool m_isFollowing = true;
  bool m_isMapTurned = false;
  // Where the map turns to, by TurnMap.
  double m_mapHeading = 0;
  // PositionHeading::GetWayCourse.
  double m_routeCourse = -1;
  View m_view = View::Light;
};

// How long a glide needs no steps after the one to `next` at the time, that is not seen: the frames ahead are gone
// through, and the pause ends a frame before the first one that shows something, turns the map or ends the glide. Any
// news ends it at once.
double GetGlidePause(GlidePicture const & drawn, GlidePicture const & next, PositionHeading heading,
                     PositionMarker marker, GlideAim const & aim, double seconds, GlideScreen const & screen);

// The mark after a pause, stepped as without it.
void StepMark(PositionMarker & marker, PositionHeading & heading, GlideAim const & aim, double fromSeconds,
              double toSeconds);
}  // namespace wearable
