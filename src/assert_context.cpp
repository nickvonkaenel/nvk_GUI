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

#include "assert_context.hpp"

#include <version.hpp>

#include <imgui/imgui_internal.h>

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

#ifdef _WIN32
#  include <windows.h>
#  include "win32_unicode.hpp"
#else
#  include <dlfcn.h>
#  include <execinfo.h>
#endif

// Frames past the capture itself. Deep enough to cross the ImGui call, the
// binding and the Lua interpreter's C frames into REAPER.
static constexpr int MAX_FRAMES {32};
// Window names are script-chosen labels; keep them short in a report.
static constexpr size_t MAX_NAME {64};

static std::string g_record;

static std::string_view moduleBasename(std::string_view path)
{
  const size_t slash {path.find_last_of("/\\")};
  return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

static std::string printable(std::string_view text, const size_t limit)
{
  std::string out;
  for(const char c : text.substr(0, limit))
    out += (c >= 0x20 && c < 0x7f) ? c : '?';
  return out;
}

template<typename... Args>
static void line(std::string &out, const char *fmt, Args... args)
{
  char buf[256];
  const int n {snprintf(buf, sizeof(buf), fmt, args...)};
  if(n > 0) {
    const size_t written {static_cast<size_t>(n)};
    out.append(buf, written < sizeof(buf) ? written : sizeof(buf) - 1);
  }
  out += '\n';
}

#if defined(_MSC_VER)
#  define NVKGUI_NOINLINE __declspec(noinline)
#else
#  define NVKGUI_NOINLINE __attribute__((noinline))
#endif

static void appendState(std::string &out)
{
  const ImGuiContext *g {ImGui::GetCurrentContext()};
  if(!g) {
    out += "state no context\n";
    return;
  }

  line(out, "frame %d in_frame %d", g->FrameCount, g->WithinFrameScope ? 1 : 0);
  if(const ImGuiWindow *window {g->CurrentWindow}) {
    out += "window " + printable(window->Name ? window->Name : "", MAX_NAME) + '\n';
    line(out, "window_stack %d id_stack %d",
      g->CurrentWindowStack.Size, window->IDStack.Size);
  }
  else
    line(out, "window none window_stack %d", g->CurrentWindowStack.Size);

  line(out, "tables_stacked %d tables_temp %d tables_pool %d tables_map %d",
    g->TablesTempDataStacked, g->TablesTempData.Size,
    g->Tables.GetBufSize(), g->Tables.GetMapSize());
  if(const ImGuiTable *table {g->CurrentTable}) {
    line(out, "table 0x%08X columns %d storage %d instance %d extra %d",
      table->ID, table->ColumnsCount, table->Columns.size(),
      table->InstanceCurrent, table->InstanceDataExtra.Size);
  }
  else
    out += "table none\n";
}

// Both appendStack and capture stay out of line, so skipping two frames starts
// the stack at Error::throwAssertionFailure.
#ifdef _WIN32
NVKGUI_NOINLINE static void appendStack(std::string &out)
{
  void *frames[MAX_FRAMES];
  // Skip this function and capture().
  const USHORT count {CaptureStackBackTrace(2, MAX_FRAMES, frames, nullptr)};
  for(USHORT i {}; i < count; ++i) {
    HMODULE module {};
    const auto address {reinterpret_cast<uintptr_t>(frames[i])};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(frames[i]), &module)) {
      line(out, "native ?+0x%llx", static_cast<unsigned long long>(address));
      continue;
    }
    wchar_t path[MAX_PATH] {};
    GetModuleFileNameW(module, path, MAX_PATH);
    const std::string name {printable(moduleBasename(narrow(path)), MAX_NAME)};
    line(out, "native %s+0x%llx", name.c_str(), static_cast<unsigned long long>(
      address - reinterpret_cast<uintptr_t>(module)));
  }
}
#else
NVKGUI_NOINLINE static void appendStack(std::string &out)
{
  void *frames[MAX_FRAMES + 2];
  const int count {backtrace(frames, MAX_FRAMES + 2)};
  for(int i {2}; i < count; ++i) { // skip this function and capture()
    const auto address {reinterpret_cast<uintptr_t>(frames[i])};
    Dl_info info {};
    if(!dladdr(frames[i], &info) || !info.dli_fname || !info.dli_fbase) {
      line(out, "native ?+0x%llx", static_cast<unsigned long long>(address));
      continue;
    }
    const std::string name {printable(moduleBasename(info.dli_fname), MAX_NAME)};
    line(out, "native %s+0x%llx", name.c_str(), static_cast<unsigned long long>(
      address - reinterpret_cast<uintptr_t>(info.dli_fbase)));
  }
}
#endif

NVKGUI_NOINLINE void AssertContext::capture(const char *expression) noexcept
try {
  std::string record;
  record += "nvk_GUI " REAIMGUI_VERSION "\n";
  line(record, "time %lld", static_cast<long long>(std::time(nullptr)));
  record += "assert " + printable(expression ? expression : "", 256) + '\n';
  appendState(record);
  appendStack(record);
  g_record = std::move(record);
}
catch(...) {
  g_record.clear();
}

void AssertContext::attachError(const char *error) noexcept
try {
  if(g_record.empty() || !error || g_record.find("\nerror ") != std::string::npos)
    return;
  // Second line, after the version, so a truncated record still names it.
  const size_t afterVersion {g_record.find('\n') + 1};
  g_record.insert(afterVersion, "error " + printable(error, 256) + '\n');
}
catch(...) {}

const char *AssertContext::last() noexcept
{
  return g_record.c_str();
}

void AssertContext::clear() noexcept
{
  g_record.clear();
}
