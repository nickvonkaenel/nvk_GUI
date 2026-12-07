-- Run inside a disposable-reaper session; never quits the host or changes a project.
local root = reaper.GetResourcePath()
assert(root:find('/out/disposable%-reaper/'), 'disposable host required')
local result = root .. '/gui-upgrade-result.txt'
local function write(text)
  local f = assert(io.open(result, 'w')); f:write(text); f:close()
end
package.path = reaper.NvkGui_GetBuiltinPath() .. '/?.lua;' .. package.path
local G = require('nvkgui')('0.10')
local contexts, fonts = {}, {}
for i=1,3 do
  contexts[i] = G.CreateContext('GUI upgrade ' .. i)
  fonts[i] = G.CreateFont('sans-serif', G.FontFlags_SystemFallback)
  G.Attach(contexts[i], fonts[i])
end
local stock = reaper.ImGui_CreateContext('Stock coexistence')
local lines = reaper.new_array({30,220,260,220,30,225,260,240})
local rects = reaper.new_array({30,255,90,265,100,255,170,265})
local frames, value, text = 0, 0.5, 'Wrapped text: one two three four five six seven eight nine ten.\nSecond line.'
local function loop()
  local ok, err = xpcall(function()
    frames = frames + 1
    for i,ctx in ipairs(contexts) do
      G.SetNextWindowPos(ctx, 40+(i-1)*340, 120, G.Cond_Once)
      G.SetNextWindowSize(ctx, 320, 430, G.Cond_Once)
      if G.Begin(ctx, 'GUI upgrade ' .. i) then
        G.PushFont(ctx, fonts[i], 14+i*2)
        G.Text(ctx, 'Fonts / fallback: café Ω Ж 日本語')
        G.Text(ctx, 'Frame ' .. frames)
        local changed; changed,value = G.SliderDouble(ctx, 'Value', value, 0, 1)
        changed,text = G.InputTextMultiline(ctx, '##wrapped', text, 285, 85,
          G.InputTextFlags_WordWrap | G.InputTextFlags_EscapeKeepsEdits)
        G.PopFont(ctx)
        local dl = G.GetWindowDrawList(ctx)
        local x,y = G.GetCursorScreenPos(ctx)
        G.DrawList_AddRectFilled(dl,x,y,x+120,y+40,0x3377AAFF,6)
        G.DrawList_AddRect(dl,x+135,y,x+270,y+40,0x44DDAAFF,6,0,2)
        local p = reaper.new_array({x,y+60,x+90,y+45,x+180,y+75,x+270,y+50})
        G.DrawList_AddPolyline(dl,p,0xFFAA44FF,G.DrawFlags_Closed,2)
        G.DrawList_AddLines(dl,lines,0xFFFFFFFF,1)
        G.DrawList_AddRectsFilled(dl,rects,0xAA88FFFF)
        G.DrawList_AddRectsFilledMultiColor(dl,rects,0xAA88FF40,0xAA88FF40,0xAA88FFFF,0xAA88FFFF)
        G.Dummy(ctx,270,90)
        G.End(ctx)
      end
      G.Present(ctx)
    end
    if reaper.ImGui_Begin(stock,'Stock coexistence') then
      reaper.ImGui_Text(stock,'Stock ReaImGui remains usable'); reaper.ImGui_End(stock)
    end
    if frames == 180 then write('PASS: 180 frames, 3 shared-atlas contexts, fallback glyphs, wrapped input, draw APIs, stock coexistence\n' .. G.GetVersion()) end
  end, debug.traceback)
  if not ok then write('FAIL\n' .. tostring(err)); return end
  local stop=io.open(root .. '/gui-upgrade-stop','r')
  if stop then stop:close(); return end
  if frames < 3600 then reaper.defer(loop) end
end
write('RUNNING\n')
reaper.defer(loop)
