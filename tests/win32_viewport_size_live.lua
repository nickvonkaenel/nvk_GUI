-- Run in a Windows disposable REAPER with --result-timeout on a fractionally scaled display.
-- A WM_SIZE can ask for the client size again even though the user only clicked the window.
local r = reaper
if not r then
    print('win32_viewport_size_live: skipped (requires REAPER)')
    return
end
local resource = r.GetResourcePath():gsub('\\', '/')
if not r.file_exists(resource .. '/test-context') then
    print('win32_viewport_size_live: skipped (requires a disposable test host)')
    return
end
local receipt = dofile(resource .. '/../source/tests/live_result.lua').new()
if not r.GetOS():match('Win') then
    receipt.finish('skipped', 0, true, 'Windows viewport test')
    return
end
package.path = r.NvkGui_GetBuiltinPath() .. '/?.lua;' .. package.path
local ImGui = require('nvkgui')('0.10.0.3')
local title = 'Viewport size test ' .. tostring(r.time_precise())
local ctx = ImGui.CreateContext(title)
local width, height = 311, 115
local flags = ImGui.WindowFlags_NoTitleBar | ImGui.WindowFlags_NoSavedSettings
local frame = 0
local hwnd

local function draw()
    frame = frame + 1
    if frame == 1 then
        ImGui.SetNextWindowSize(ctx, width, height)
    end
    local _, pad = ImGui.GetStyleVar(ctx, ImGui.StyleVar_WindowPadding)
    ImGui.SetNextWindowContentSize(ctx, 0, height - 2 * pad)
    if ImGui.Begin(ctx, title, true, flags) then
        local w, h = ImGui.GetWindowSize(ctx)
        local scroll = ImGui.GetScrollMaxY(ctx)
        local scale = ImGui.GetWindowDpiScale(ctx)
        ImGui.End(ctx)
        if frame == 4 then
            if width * scale % 1 == 0 and height * scale % 1 == 0 then
                receipt.finish('skipped', 0, true, 'Window dimensions map to whole display pixels')
                return
            end
            hwnd = assert(r.NVK_Compat_Window_Find(title, true))
            assert(r.NVK_Compat_WindowMessage_Post(hwnd, '5', 0, 0, 0, 0), 'Could not post WM_SIZE')
        elseif frame == 8 then
            if w ~= width or h ~= height or scroll ~= 0 then
                receipt.finish('failed', 3, true, ('After WM_SIZE: requested %dx%d, measured %gx%g, scroll range %g')
                    :format(width, height, w, h, scroll))
                return
            end
            local ok, left, top, right, bottom = r.NVK_Compat_Window_GetRect(hwnd)
            assert(ok)
            assert(r.NVK_Compat_Window_SetPosition(hwnd, 0, 0, right - left, bottom - top - 24,
                '', 'NOMOVE NOZORDER NOACTIVATE'))
            assert(r.NVK_Compat_WindowMessage_Post(hwnd, '5', 0, 0, 0, 0))
        elseif frame >= 12 then
            local resized = w == width and h < height and scroll > 0
            receipt.finish(resized and 'passed' or 'failed', 6, true,
                ('After reducing the height: measured %gx%g, scroll range %g'):format(w, h, scroll))
            return
        end
    end
    r.defer(draw)
end
draw()
