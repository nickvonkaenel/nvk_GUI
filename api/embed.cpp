/* nvk_GUI: hosting a context's window inside a native parent window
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

#include "helper.hpp"

#include "../src/embed.hpp"

// same specialization as in native_region.cpp
API_REGISTER_TYPE(void*, "void*");

API_SECTION("Embed",
R"(Windows hosted inside a native window owned by a native extension, such as
a plug-in's editor area in REAPER's FX window. The extension registers the
native parent under a key; the script docks a window into the key's dock node.
nvk_GUI only. Supported on macOS and Windows.)");

API_FUNC(0_10, int, GetEmbedDockID, (Context*,ctx) (const char*,key),
R"(The dock node hosting windows inside the native parent registered under this
key, or 0 while no parent is registered for it (or another context already
hosts it). Pass it to SetNextWindowDockID with Cond_Always before Begin every
frame: the window then fills the parent, without tab bar or title, and follows
its size. Stop asking (or dock elsewhere) once this returns 0; the window stays
docked and hidden for a short while before being undocked.)")
{
  FRAME_GUARD;
  return static_cast<int>(ctx->embeds().dockId(key));
}

API_FUNC_NATIVE(0_10, bool, RegisterEmbedParent,
(const char*,key) (void*,parentHwnd),
R"(Registers the native window (HWND, or NSView on macOS) hosting windows that
scripts dock into GetEmbedDockID(key). Registering the key again moves the
hosted window to the new parent. NULL unregisters the key and detaches any
hosted window before returning, so the parent may be destroyed right after.
Returns false for an empty key, and when registering on a platform without
embedding support (Linux).)")
{
  return EmbedRegistry::setParent(key, static_cast<HWND>(parentHwnd));
}

API_FUNC_NATIVE(0_10, bool, IsEmbedHosted, (const char*,key),
R"(Whether a script's window currently sits inside the parent registered under
this key.)")
{
  return EmbedRegistry::isHosted(key);
}
