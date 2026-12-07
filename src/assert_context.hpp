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

#ifndef NVKGUI_ASSERT_CONTEXT_HPP
#define NVKGUI_ASSERT_CONTEXT_HPP

// What a crash report needs about the last failed ImGui assertion. A failed
// IM_ASSERT ends its context before the script sees the error, so the state
// is recorded at the throw and kept process-wide for GetLastAssertion.
namespace AssertContext {
  // From Error::throwAssertionFailure, while the failing context is current:
  // the expression, ImGui's frame/window/table state and the native call
  // stack as module+offset pairs. Never throws.
  void capture(const char *expression) noexcept;

  // From API::handleError: the error text the script receives
  // ("NvkGui_BeginTable: Assertion failed: ..."), so the script can tell the
  // record belongs to its own error. Never throws.
  void attachError(const char *error) noexcept;

  // The last record as "key value" lines, or an empty string.
  const char *last() noexcept;

  void clear() noexcept;
}

#endif
