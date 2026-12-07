/* nvk_GUI (ReaImGui fork)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef NVKGUI_WINDOW_RESCUE_HPP
#define NVKGUI_WINDOW_RESCUE_HPP

// Host-independent so tests can compile it on its own: no ImGui, no platform.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace WindowRescue {

struct Rect { double x, y, w, h; };

// One display, in the coordinates SetNextWindowPos takes: its whole area and
// the part windows may use (without menu bar, Dock or taskbar).
struct Monitor { Rect main, work; double scale; };

// One side, from `pos` to `pos + size`, as ImGui will hold it: in floats.
// Both ends must be finite there and distinct, or a corrupted value (huge,
// overflowing, or so far out that the size rounds away) would reach
// SetNextWindowPos as something else than what was judged.
inline bool validSpan(const double pos, const double size)
{
  constexpr double floatMax {std::numeric_limits<float>::max()};
  const double end {pos + size};
  if(!std::isfinite(pos) || !std::isfinite(size) || !std::isfinite(end) ||
     size <= 0 || std::abs(pos) > floatMax || size > floatMax ||
     std::abs(end) > floatMax)
    return false;
  const float start {static_cast<float>(pos)};
  const float finish {start + static_cast<float>(size)};
  return std::isfinite(finish) && finish > start;
}

inline bool valid(const Rect &r)
{
  return validSpan(r.x, r.w) && validSpan(r.y, r.h);
}

// Closer than this to a display counts as on it: frames, work areas and saved
// positions are rounded differently, and a window that might show a sliver is
// left alone.
constexpr double OVERLAP_MARGIN {1.0};

// Whether `a` may show any part of itself on display `b`, including a window
// that only touches its edge or misses it by less than OVERLAP_MARGIN.
inline bool overlaps(const Rect &a, const Rect &b)
{
  const double m {OVERLAP_MARGIN};
  return a.x <= b.x + b.w + m && b.x - m <= a.x + a.w &&
         a.y <= b.y + b.h + m && b.y - m <= a.y + a.h;
}

// Whether every display is usable as given. One that is not (no size, an
// unknown density, a work area outside its own display, as seen while
// displays are being added or removed) makes the whole set untrustworthy:
// with a display missing or misplaced, a window it shows could look lost.
inline bool trusted(const std::vector<Monitor> &monitors)
{
  if(monitors.empty())
    return false;
  constexpr double slack {1.0}; // rounding between frame and work area
  for(const Monitor &m : monitors) {
    if(!valid(m.main) || !valid(m.work) || !std::isfinite(m.scale) || m.scale <= 0)
      return false;
    if(m.work.x < m.main.x - slack || m.work.y < m.main.y - slack ||
       m.work.x + m.work.w > m.main.x + m.main.w + slack ||
       m.work.y + m.work.h > m.main.y + m.main.h + slack)
      return false;
  }
  return true;
}

// For a window about to be restored at `saved`: when no display shows any of
// it, where to put it instead. It is judged at the size it will open at, each
// side raised to its minimum, since the caller's size constraints apply on the
// same frame: a saved side shorter than its minimum may still reach a display. Each display is tested on its own; the
// bounding box of all of them is never used, since a window in a gap between
// displays is as lost as one far away.
//
// The destination is the work area of monitors[preferred] (the caller's
// choice: the display holding the host's main window, else the primary one).
// A side that fits keeps its saved length exactly (the caller's own size
// constraints still apply when the window opens); a side longer than the work
// area shrinks to it, never below its minimum. The window is centered at the
// size it will open at, starting at the work area's top or left edge when it
// cannot fit.
//
// Returns false, leaving `out` alone, when the saved rectangle or the
// displays are not trustworthy, or when any part of the window is on a
// display already.
inline bool rescue(const Rect &saved, const double minW, const double minH,
  const std::vector<Monitor> &monitors, size_t preferred, Rect *out)
{
  if(!out || !valid(saved) || !trusted(monitors))
    return false;
  if(!std::isfinite(minW) || !std::isfinite(minH) || minW < 0 || minH < 0)
    return false;
  const Rect opening {saved.x, saved.y,
                      std::max(saved.w, minW), std::max(saved.h, minH)};
  if(!valid(opening))
    return false;
  for(const Monitor &m : monitors) {
    if(overlaps(opening, m.main))
      return false;
  }
  if(preferred >= monitors.size())
    preferred = 0;
  const Rect &work {monitors[preferred].work};
  const double w {saved.w <= work.w ? saved.w : std::max(minW, work.w)},
               h {saved.h <= work.h ? saved.h : std::max(minH, work.h)};
  // Where it is centered from: the size after the minimum is applied.
  const double openW {std::max(minW, w)}, openH {std::max(minH, h)};
  const Rect placed {
    work.x + std::max(0.0, std::floor((work.w - openW) / 2)),
    work.y + std::max(0.0, std::floor((work.h - openH) / 2)),
    w, h,
  };
  if(!valid(placed))
    return false;
  *out = placed;
  return true;
}

}

#endif
