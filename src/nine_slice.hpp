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

#ifndef NVKGUI_NINE_SLICE_HPP
#define NVKGUI_NINE_SLICE_HPP

namespace NineSlice {

// One column (or row) of a 9-slice: screen span [a, b] sampling texture
// coordinates [ua, ub].
struct Span { float a, b, ua, ub; };

// Splits [lo, hi] along one axis into up to three spans and returns how many.
// capLo/capHi are the edge slices' extents inside the rectangle; a negative cap
// skips that edge slice and its outer margin. The edge slices grow outward by
// margin and sample [0, uLo] and [uHi, 1]; the middle samples [uLo, uHi].
// When the caps together exceed the rectangle they shrink proportionally to
// meet, so the edge slices never overlap (a translucent tint would draw twice)
// and the middle slice is dropped.
inline int spans(const double lo, const double hi, const double margin,
  const double capLo, const double capHi, const double uLo, const double uHi,
  Span out[3])
{
  const bool hasLo {capLo >= 0.0}, hasHi {capHi >= 0.0};
  const double extent {hi > lo ? hi - lo : 0.0};
  double capA {hasLo ? capLo : 0.0}, capB {hasHi ? capHi : 0.0};
  const bool meet {capA + capB >= extent};
  if(meet && capA + capB > 0.0) {
    const double scale {extent / (capA + capB)};
    capA *= scale;
    capB *= scale;
  }

  const float mid0 {static_cast<float>(lo + capA)};
  // When the caps meet, share one edge exactly whatever float rounding gives.
  const float mid1 {meet ? mid0 : static_cast<float>(hi - capB)};

  int n {};
  if(hasLo)
    out[n++] = {static_cast<float>(lo - margin), mid0,
      0.f, static_cast<float>(uLo)};
  if(mid0 < mid1)
    out[n++] = {mid0, mid1, static_cast<float>(uLo), static_cast<float>(uHi)};
  if(hasHi)
    out[n++] = {mid1, static_cast<float>(hi + margin),
      static_cast<float>(uHi), 1.f};
  return n;
}

} // namespace NineSlice

#endif
