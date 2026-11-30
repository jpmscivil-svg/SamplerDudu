-- Sampler Dudu M1 – REAPER job harness (promoted from m0/reaper/dudu_m0.lua). Runs ONLY inside Joao's isolated portable
-- test REAPER (Documents\SamplerDudu-M0\Reaper). Started by Scripts\__startup.lua when Scripts\dudu_job.txt names a job.
-- Uses the TEST identity "Sampler Dudu Test" (autoload kit, sub-block timing, stats log) and checks the product
-- identity "Sampler Dudu" only for scanning, parameters and I/O. Logs: Documents\SamplerDudu-M0\logs.
local R = reaper
local WS = os.getenv("USERPROFILE") .. "\\Documents\\SamplerDudu-M0"
local M1 = WS .. "\\m1"
local LOGDIR = WS .. "\\logs"
local PROJ = WS .. "\\projects"
local JOB = (io.open(R.GetResourcePath() .. "\\Scripts\\dudu_job.txt") or { read = function() return "none" end, close = function() end })
local job = JOB:read("l") or "none"; if JOB.close then JOB:close() end
local logf = io.open(LOGDIR .. "\\reaper_m1_" .. (job:gsub("[:,]", "_")) .. ".log", "a")
local function log(...) local t = { ... } for i = 1, #t do t[i] = tostring(t[i]) end
  logf:write(os.date("%Y-%m-%dT%H:%M:%S "), string.format("%.3f ", R.time_precise()), table.concat(t, " "), "\n"); logf:flush() end
-- ISOLATION GUARD: refuse to do anything unless running from the dedicated portable test REAPER.
do
  local expect = (WS .. "\\Reaper"):lower()
  local res = R.GetResourcePath():lower(); local ini = R.get_ini_file():lower()
  logf:write("ISOLATION resource=" .. res .. " ini=" .. ini .. "\n"); logf:flush()
  if res ~= expect or ini ~= expect .. "\\reaper.ini" then
    logf:write("ISOLATION FAIL – aborting without any change\n"); logf:close(); R.Main_OnCommand(40004, 0); return
  end
  logf:write("ISOLATION OK\n"); logf:flush()
end
local ACT = { QUIT = 40004, RENDER = 42230 }
local TEST = "VST3:Sampler Dudu Test (DuduTest)"
local PROD = "VST3:Sampler Dudu (Dudu)"

local function copyfile(a, b) local f = io.open(a, "rb"); local d = f:read("a"); f:close(); f = io.open(b, "wb"); f:write(d); f:close() end
local function writefile(p, s) local f = io.open(p, "w"); f:write(s); f:close() end
local function autoload(kitname) os.remove(M1 .. "\\autoload.dudukitz"); copyfile(M1 .. "\\kits\\" .. kitname .. ".dudukit", M1 .. "\\autoload.dudukit"); log("AUTOLOAD", kitname) end
-- run 4: a portable kit (.dudukitz) instead (the .dudukit autoload file wins, so it is removed)
local function autoloadZ(kitname) os.remove(M1 .. "\\autoload.dudukit"); copyfile(M1 .. "\\kits\\" .. kitname .. ".dudukitz", M1 .. "\\autoload.dudukitz"); log("AUTOLOADZ", kitname) end
local function bench(sub) writefile(M1 .. "\\bench.txt", "sub=" .. sub .. "\n"); log("BENCH sub=" .. sub) end
local function env_info()
  local _, mode = R.GetAudioDeviceInfo("MODE", ""); local _, bs = R.GetAudioDeviceInfo("BSIZE", ""); local _, sr = R.GetAudioDeviceInfo("SRATE", "")
  log("ENV reaper=" .. R.GetAppVersion(), "resource=" .. R.GetResourcePath(), "audioMode=" .. tostring(mode), "bsize=" .. tostring(bs), "srate=" .. tostring(sr))
end
local function mute_master() local m = R.GetMasterTrack(0); R.SetMediaTrackInfo_Value(m, "D_VOL", 0); R.SetMediaTrackInfo_Value(m, "B_MUTE", 1) end
local EMPTY = PROJ .. "\\_empty_template.rpp"
do local f = io.open(EMPTY, "w"); f:write('<REAPER_PROJECT 0.1 "7.86/x64" 0\n  SAMPLERATE 48000 0 0\n>\n'); f:close() end
local function new_project(sr)
  R.Main_openProject("noprompt:" .. EMPTY); mute_master()
  if sr then R.GetSetProjectInfo(0, "PROJECT_SRATE", sr, true); R.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true) end
end
local function add_track_fx(name, fxname, nch)
  local idx = R.CountTracks(0); R.InsertTrackAtIndex(idx, true); local tr = R.GetTrack(0, idx)
  R.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true)
  if nch then R.SetMediaTrackInfo_Value(tr, "I_NCHAN", nch) end
  local fx = R.TrackFX_AddByName(tr, fxname, false, -1)
  log("ADDFX", name, fxname, "->", fx, "numParams=" .. (fx >= 0 and R.TrackFX_GetNumParams(tr, fx) or -1))
  return tr, fx
end
local function param_by_name(tr, fx, nm)
  for i = 0, R.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = R.TrackFX_GetParamName(tr, fx, i, ""); if n == nm then return i end end
end
local function midi_item(tr, len_s, fill)
  local item = R.CreateNewMIDIItemInProj(tr, 0, len_s, false); local take = R.GetActiveTake(item); fill(take); R.MIDI_Sort(take); return item, take
end
local function ppq(take, t) return R.MIDI_GetPPQPosFromProjTime(take, t) end
local function note(take, t, len, n, vel) R.MIDI_InsertNote(take, false, false, ppq(take, t), ppq(take, t + len), 0, n, vel, true) end
local function save(name) local p = PROJ .. "\\" .. name; R.Main_SaveProjectEx(0, p, 0); return p end
local function render(fname, srate)
  R.GetSetProjectInfo_String(0, "RENDER_FILE", WS .. "\\renders", true)
  R.GetSetProjectInfo_String(0, "RENDER_PATTERN", fname, true)
  R.GetSetProjectInfo_String(0, "RENDER_FORMAT", "ZXZhdxgAAQ==", true)   -- WAV 24-bit
  R.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true); R.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)
  R.GetSetProjectInfo(0, "RENDER_SRATE", srate or 48000, true); R.GetSetProjectInfo(0, "RENDER_CHANNELS", 2, true)
  os.remove(WS .. "\\renders\\" .. fname .. ".wav")   -- fixed names: remove a previous file so no overwrite prompt appears
  local m = R.GetMasterTrack(0); R.SetMediaTrackInfo_Value(m, "B_MUTE", 0); R.SetMediaTrackInfo_Value(m, "D_VOL", 1)
  local t0 = R.time_precise(); R.Main_OnCommand(ACT.RENDER, 0); local dt = R.time_precise() - t0
  mute_master()
  log("RENDER", fname, "srate=" .. (srate or 48000), string.format("seconds=%.3f", dt)); return dt
end
local co
local function wait(sec) local t = R.time_precise() + sec; while R.time_precise() < t do coroutine.yield() end end
local function close_project() R.Main_openProject("noprompt:" .. EMPTY); wait(0.5) end   -- destroys instances: they write FINAL stats

local jobs = {}

-- Scan + identity: product and test bundles load; parameter list, I/O
function jobs.m1_scan()
  env_info(); new_project(48000)
  for _, id in ipairs({ PROD, TEST }) do
    local tr, fx = add_track_fx("scan", id, 34)
    if fx >= 0 then
      local n = R.TrackFX_GetNumParams(tr, fx)
      for _, i in ipairs({ 0, 1, 2, 3, 4, 5, n - 4, n - 3, n - 2, n - 1 }) do local _, nm = R.TrackFX_GetParamName(tr, fx, i, ""); log("PARAM", i, nm) end
      local _, inP, outP = R.TrackFX_GetIOSize(tr, fx); log("IOSIZE", id, "in=" .. inP, "out=" .. outP)
      local _, ident = R.TrackFX_GetNamedConfigParm(tr, fx, "fx_ident"); log("IDENT", id, tostring(ident))
    end
  end
  close_project()
end

-- T-ID-1: automation and values follow parameter IDs through save/reopen (real 64-pad parameter set)
function jobs.m1_tid()
  env_info(); autoload("kitA"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("tid", TEST, 34)
  local p5 = param_by_name(tr, fx, "Pad 5 Level"); local p7 = param_by_name(tr, fx, "Pad 7 Tune"); local p3 = param_by_name(tr, fx, "Pad 3 Pan")
  log("INDEX Pad5Level=" .. tostring(p5), "Pad7Tune=" .. tostring(p7), "Pad3Pan=" .. tostring(p3))
  local e5 = R.GetFXEnvelope(tr, fx, p5, true); R.InsertEnvelopePoint(e5, 0.0, 0.2, 0, 0, false, true); R.InsertEnvelopePoint(e5, 3.0, 0.8, 0, 0, false, true); R.Envelope_SortPoints(e5)
  local e7 = R.GetFXEnvelope(tr, fx, p7, true); R.InsertEnvelopePoint(e7, 0.0, 0.5, 0, 0, false, true); R.InsertEnvelopePoint(e7, 3.0, 0.75, 0, 0, false, true); R.Envelope_SortPoints(e7)
  R.TrackFX_SetParamNormalized(tr, fx, p3, 0.25)
  midi_item(tr, 4, function(t) for k = 0, 15 do note(t, 0.2 * k, 0.1, 36 + k, 100) end end)
  local p = save("m1_tid.rpp"); log("SAVED", p)
  for line in io.lines(p) do if line:find("PARMENV") or line:find("<VST") then log("RPP", line) end end
  close_project()
  R.Main_openProject("noprompt:" .. p); log("REOPENED", p)
  tr = R.GetTrack(0, 0); fx = 0
  for e = 0, R.CountTrackEnvelopes(tr) - 1 do
    local env = R.GetTrackEnvelope(tr, e); local _, en = R.GetEnvelopeName(env, ""); local _, fi, pi = R.Envelope_GetParentTrack(env)
    local _, pn = R.TrackFX_GetParamName(tr, fi, pi, "")
    log("ENVELOPE", en, "paramIndex=" .. tostring(pi), "paramNameNow=" .. tostring(pn), "points=" .. R.CountEnvelopePoints(env))
  end
  local _, pn3 = R.TrackFX_GetParamName(tr, fx, p3, ""); log("VALUE", pn3, string.format("%.3f", R.TrackFX_GetParamNormalized(tr, fx, p3)))
  close_project()
end

-- Recall: render, save, change the autoload kit, reopen, render again (state must win; synchronous load before rendering)
function jobs.m1_recall()
  env_info(); autoload("kitA"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("recall", TEST, 34)
  R.TrackFX_SetParamNormalized(tr, fx, param_by_name(tr, fx, "Pad 1 Level"), 0.6)
  R.TrackFX_SetParamNormalized(tr, fx, param_by_name(tr, fx, "Pad 3 Tune"), 0.55)
  midi_item(tr, 8, function(t) for k = 0, 79 do note(t, 0.1 * k, 0.08, 36 + (k * 5) % 16, 60 + (k * 7) % 60) end end)
  render("m1_recall_A", 48000)
  local p = save("m1_recall.rpp"); log("SAVED", p)
  close_project()
  autoload("kitB")   -- a fresh instance would load kitB; the project state must override it
  R.Main_openProject("noprompt:" .. p); log("REOPENED", p)
  render("m1_recall_B", 48000)
  close_project()
  autoload("kitA")
end

-- T-DISC (REAPER): ordinary playback, seeks, loop wraps, stop/start, bypass while playing, bypass while stopped (live
-- input via the virtual keyboard on an armed, monitored track), offline render
function jobs.m1_disc()
  env_info(); autoload("kitA"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("disc", TEST, 34)
  midi_item(tr, 40, function(t) for k = 0, 399 do note(t, 0.1 * k, 0.07, 36 + k % 16, 90) end end)
  local function A(s) log("ACTION", s) end
  R.SetEditCurPos(0, false, false); R.OnPlayButton(); A("play"); wait(3.0)
  A("ordinary_end")
  R.SetEditCurPos(10, false, true); A("seek1"); wait(2.0)
  R.SetEditCurPos(20, false, true); A("seek2"); wait(2.0)
  R.GetSet_LoopTimeRange(true, true, 25, 27, false); R.GetSetRepeat(1)
  R.SetEditCurPos(25, false, true); A("seek3_into_loop"); wait(5.2); A("loop_end")
  R.GetSetRepeat(0)
  R.OnStopButton(); A("stop1"); wait(1.0)
  R.SetEditCurPos(5, false, false); R.OnPlayButton(); A("start2"); wait(2.0)
  R.OnStopButton(); A("stop2"); wait(0.5)
  R.OnPlayButton(); A("start3"); wait(2.0)
  R.TrackFX_SetEnabled(tr, fx, false); A("bypass_playing"); wait(1.0)
  R.TrackFX_SetEnabled(tr, fx, true); A("unbypass_playing"); wait(2.0)
  R.OnStopButton(); A("stop3"); wait(1.0)
  R.SetMediaTrackInfo_Value(tr, "I_RECINPUT", 4096 + (62 << 5)); R.SetMediaTrackInfo_Value(tr, "I_RECMON", 1); R.SetMediaTrackInfo_Value(tr, "I_RECARM", 1)
  A("armed_vkb"); wait(0.5)
  R.StuffMIDIMessage(0, 0x90, 36, 100); A("live_note_on"); wait(0.4); R.StuffMIDIMessage(0, 0x80, 36, 0); wait(0.3)
  R.StuffMIDIMessage(0, 0x90, 41, 100); A("live_note_on_gate"); wait(0.2)
  R.TrackFX_SetEnabled(tr, fx, false); A("bypass_stopped"); wait(1.0)
  R.TrackFX_SetEnabled(tr, fx, true); A("unbypass_stopped"); wait(0.5)
  R.StuffMIDIMessage(0, 0x80, 41, 0); R.StuffMIDIMessage(0, 0x90, 38, 100); A("live_note_after"); wait(0.5)
  R.SetMediaTrackInfo_Value(tr, "I_RECARM", 0); R.SetMediaTrackInfo_Value(tr, "I_RECMON", 0)
  render("m1_disc_render", 48000); A("rendered")
  wait(0.5); close_project()
end

-- T-PERF-1 / CPU per 64-sample call: 32 pads, 64 voices, 44.1 kHz samples at 48 kHz (sinc path), High and Draft;
-- then 8 s real-time playback at the device block size (separate measurement: process time vs period while playing)
local function dense(t, len)
  for step = 0, math.floor(len * 8) - 1 do for p = 0, 31, 2 do note(t, step / 8 + p * 0.0005, 0.05, 36 + p, 90 + (p % 30)) end end
end
function jobs.m1_perf()
  env_info(); bench(64)
  for _, k in ipairs({ "kitP", "kitPdraft" }) do
    autoload(k); new_project(48000)
    local tr = add_track_fx("perf_" .. k, TEST, 34)
    midi_item(tr, 20, function(t) dense(t, 20) end)
    render("m1_perf_" .. k, 48000)
    close_project()
  end
  -- real-time playback at the device block size, editor closed then open (B-07: audio-thread cost with the UI open)
  bench(0); autoload("kitP")
  for _, show in ipairs({ false, true }) do
    new_project(48000)
    local tr, fx = add_track_fx(show and "perf_rt_editor" or "perf_rt", TEST, 34)
    midi_item(tr, 20, function(t) dense(t, 20) end)
    if show then R.TrackFX_Show(tr, fx, 3) end
    R.SetEditCurPos(0, false, false); R.OnPlayButton(); log("ACTION realtime_play editor=" .. tostring(show)); wait(8.0); R.OnStopButton(); log("ACTION realtime_stop"); wait(0.5)
    if show then R.TrackFX_Show(tr, fx, 2) end
    close_project()
  end
  -- B-01: idle cost with a 64-pad kit loaded, transport running, no notes
  autoload("kitF"); new_project(48000)
  local tri = add_track_fx("idle", TEST, 34); midi_item(tri, 20, function(t) end)
  R.SetEditCurPos(0, false, false); R.OnPlayButton(); log("ACTION idle_play"); wait(5.0); R.OnStopButton(); wait(0.5)
  close_project()
  -- B-02: render time, Sampler Dudu (bench off) vs 32 RS5K instances, same MIDI and samples (M0 X-04c method)
  autoload("kitP"); new_project(48000)
  local trd = add_track_fx("b02_dudu", TEST, 34); midi_item(trd, 20, function(t) dense(t, 20) end)
  local dd = render("m1_b02_dudu", 48000); log(string.format("B02 RESULT dudu render_s=%.3f realtime_factor=%.1f", dd, 20 / dd))
  close_project()
  new_project(48000)
  local trr = select(1, add_track_fx("b02_rs5k", "ReaSamplOmatic5000 (Cockos)")); R.TrackFX_Delete(trr, 0)
  for p = 0, 31 do
    local fx = R.TrackFX_AddByName(trr, "ReaSamplOmatic5000 (Cockos)", false, -1)
    R.TrackFX_SetNamedConfigParm(trr, fx, "FILE0", M1 .. string.format("\\samples\\long%02d.wav", p)); R.TrackFX_SetNamedConfigParm(trr, fx, "DONE", "")
    local ns = param_by_name(trr, fx, "Note range start"); local ne = param_by_name(trr, fx, "Note range end")
    if ns and ne then R.TrackFX_SetParamNormalized(trr, fx, ns, (36 + p) / 127); R.TrackFX_SetParamNormalized(trr, fx, ne, (36 + p) / 127) end
  end
  log("RS5K instances=" .. R.TrackFX_GetCount(trr))
  midi_item(trr, 20, function(t) dense(t, 20) end)
  local dr = render("m1_b02_rs5k", 48000); log(string.format("B02 RESULT rs5k render_s=%.3f realtime_factor=%.1f", dr, 20 / dr))
  close_project()
end

-- T-FADE (REAPER): steal bursts (64 pads retriggered together every 50 ms), 1 and 4 instances, 64- and 128-sample
-- pieces, project rates 44.1 / 48 / 96 kHz
local function bursts(t, len) for b = 0, math.floor(len / 0.05) - 1 do for p = 0, 63 do note(t, b * 0.05, 0.03, p, 100) end end end
function jobs.m1_fade()
  env_info(); autoload("kitF")
  for _, cfg in ipairs({ { 64, 1, 48000 }, { 64, 4, 48000 }, { 128, 4, 48000 }, { 64, 1, 44100 }, { 64, 1, 96000 } }) do
    bench(cfg[1]); new_project(cfg[3])
    for i = 1, cfg[2] do local tr = add_track_fx("fade" .. i, TEST, 34); midi_item(tr, 10, function(t) bursts(t, 10) end) end
    render(string.format("m1_fade_sub%d_x%d_%d", cfg[1], cfg[2], cfg[3]), cfg[3])
    close_project()
  end
  bench(0); autoload("kitA")
end

-- T-RAND-1 (REAPER): reproducible random and round robin, renders at 48 kHz (twice), 44.1 kHz and 96 kHz
function jobs.m1_rand()
  env_info(); autoload("kitR"); bench(0)
  local times = {}; local t = 0.2
  for k = 1, 96 do t = t + (50 + (k * 37) % 450) / 1000; times[k] = t end
  for _, sr in ipairs({ 48000, 48000, 44100, 96000 }) do
    new_project(sr)
    local tr = add_track_fx("rand", TEST, 34)
    midi_item(tr, times[#times] + 1, function(tk) for k = 1, #times do note(tk, times[k], 0.02, 36, 100); note(tk, times[k], 0.02, 37, 100) end end)
    render(string.format("m1_rand_%d_%s", sr, os.date("%H%M%S")), sr)
    close_project(); wait(1.1)
  end
  local f = io.open(LOGDIR .. "\\m1_rand_times.txt", "w"); for k = 1, #times do f:write(string.format("%.3f\n", times[k])) end; f:close()
  autoload("kitA")
end

-- X-14 / N-1: portable standalone probe built with the production toolchain (marker file -> data\ beside the exe)
function jobs.m1_x14()
  local dir = WS .. "\\portable_app_prod"
  local exe = dir .. "\\DuduPortableProbe.exe"
  os.remove(dir .. "\\portable_probe_log.txt")
  log("X14 launching", exe)
  local r = R.ExecProcess('"' .. exe .. '"', -1); log("X14 ExecProcess", tostring(r))
  local t = R.time_precise() + 10
  while R.time_precise() < t do
    local f = io.open(dir .. "\\portable_probe_log.txt"); if f then local d = f:read("a"); f:close(); if #d > 0 then for l in d:gmatch("[^\n]+") do log("X14", l) end break end end
    coroutine.yield()
  end
  local k = R.ExecProcess('taskkill /IM DuduPortableProbe.exe /F', 5000); log("X14 taskkill", tostring(k))
  local f = io.open(dir .. "\\data\\settings.json"); log("X14 data/settings.json exists=" .. tostring(f ~= nil)); if f then log("X14 settings", f:read("a")); f:close() end
end

-- v0.1.1 T-TRANS (GPT-M1-07/08): what REAPER does at seek / stop / start / bypass and at loop wraps, with the test
-- identity's transport diagnostics (TRANSPORT lines in the plugin log: every reset with the level it cut, every wrap,
-- the blocks reaching the loop end). Sustained 60 Hz + 6 s cymbal tail make any cut measurable. Then 120 loop wraps:
-- four loop lengths x four tempi, loop start not on a block boundary; REAPER's own wrap count (play position going
-- back, polled ~30 Hz) is logged per segment so the analysis can compare it with the wraps the plugin identified.
function jobs.m1_trans()
  env_info(); autoload("kitT"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("trans", TEST, 34)
  midi_item(tr, 60, function(t)
    note(t, 0.10, 9.5, 36, 110); note(t, 0.10, 5.5, 37, 110)
    note(t, 5.10, 4.5, 36, 110); note(t, 5.10, 4.5, 37, 110)
    note(t, 20.013, 0.02, 38, 100)   -- round robin at every loop pass (selection history must reset each pass)
  end)
  local function A(s) log("ACTION", s) end
  R.SetEditCurPos(0, false, false); R.OnPlayButton(); A("play"); wait(1.5)
  R.SetEditCurPos(5.0, false, true); A("seek_playing"); wait(1.5)
  R.OnStopButton(); A("stop"); wait(0.6)
  R.OnPlayButton(); A("start"); wait(1.5)
  R.TrackFX_SetEnabled(tr, fx, false); A("bypass_playing"); wait(0.5)
  R.TrackFX_SetEnabled(tr, fx, true); A("unbypass_playing"); wait(1.0)
  R.OnStopButton(); A("stop2"); wait(0.6)
  local total = 0
  for _, c in ipairs({ { 0.5, 120, 30 }, { 0.37, 173.3, 30 }, { 1.13, 90, 20 }, { 0.2347, 140, 40 } }) do
    local len, bpm, n = c[1], c[2], c[3]
    R.SetCurrentBPM(0, bpm, false)
    R.GetSet_LoopTimeRange(true, true, 20.0, 20.0 + len, false); R.GetSetRepeat(1)
    R.SetEditCurPos(20.0, false, false)
    R.OnPlayButton(); A(string.format("loop_start len=%.4f bpm=%.1f target=%d", len, bpm, n))
    local wraps, last = 0, R.GetPlayPosition2()
    local stopAt = R.time_precise() + len * n + 0.6 * len
    while R.time_precise() < stopAt do
      local p = R.GetPlayPosition2(); if p < last - 0.5 * len then wraps = wraps + 1 end; last = p
      coroutine.yield()
    end
    R.OnStopButton(); total = total + wraps
    A(string.format("loop_end len=%.4f bpm=%.1f reaperWraps=%d", len, bpm, wraps)); wait(0.6)
  end
  R.GetSetRepeat(0); A("loops_done reaperWrapsTotal=" .. total)
  wait(2.5)   -- let the plugin write its last TRANSPORT lines (20 Hz drain) and a STATS line
  close_project()
end

-- v0.1.1 GPT-M1-11: audio-thread cost vs message-thread costs (essential maintenance, editor refresh), editor closed and
-- open, stopped and playing. The plugin log's STATS lines (every 2 s) carry cumulative maint*/editor* counters.
function jobs.m1_cpu11()
  env_info(); autoload("kitA"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("cpu11", TEST, 34)
  midi_item(tr, 60, function(t) for step = 0, 479 do note(t, step / 8, 0.05, 36 + step % 16, 100) end end)
  local function phase(name, sec) log("ACTION phase_begin", name); wait(sec); log("ACTION phase_end", name) end
  wait(2.5); phase("stopped_editor_closed", 8.5)
  R.TrackFX_Show(tr, fx, 3); wait(1.0); phase("stopped_editor_open", 8.5)
  R.TrackFX_Show(tr, fx, 2); wait(1.0)
  R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(1.0); phase("playing_editor_closed", 8.5)
  R.TrackFX_Show(tr, fx, 3); wait(1.0); phase("playing_editor_open", 8.5)
  R.TrackFX_Show(tr, fx, 2); R.OnStopButton(); wait(2.5)
  close_project()
end

-- v0.1.2 T-P01 (GPT-V011-05): projects SAVED BY v0.1.0 in REAPER run 1 (copied unchanged into v012_stage\compat) are
-- opened by this version under the same identity: recall render compared offline with run 1's v0.1.0 render
-- m1_recall_A.wav; automation envelopes must still be bound to Pad 5 Level / Pad 7 Tune; Pad 3 Pan value kept.
function jobs.m1_upgrade()
  env_info(); autoload("kitB"); bench(0)   -- a fresh instance would load kitB: the v0.1.0 project state must override it
  for _, nm in ipairs({ "m1_v010_recall.rpp", "m1_v010_tid.rpp" }) do copyfile(WS .. "\\v012_stage\\compat\\" .. nm, PROJ .. "\\" .. nm) end
  R.Main_openProject("noprompt:" .. PROJ .. "\\m1_v010_recall.rpp"); log("OPENED v0.1.0 project m1_v010_recall.rpp")
  render("m1_v010_recall_in_v012", 48000)
  close_project()
  R.Main_openProject("noprompt:" .. PROJ .. "\\m1_v010_tid.rpp"); log("OPENED v0.1.0 project m1_v010_tid.rpp")
  local tr = R.GetTrack(0, 0)
  for e = 0, R.CountTrackEnvelopes(tr) - 1 do
    local env = R.GetTrackEnvelope(tr, e); local _, en = R.GetEnvelopeName(env, ""); local _, fi, pi = R.Envelope_GetParentTrack(env)
    local _, pn = R.TrackFX_GetParamName(tr, fi, pi, "")
    log("UPGRADE_ENVELOPE", en, "paramIndex=" .. tostring(pi), "paramNameNow=" .. tostring(pn), "points=" .. R.CountEnvelopePoints(env))
  end
  local p3 = param_by_name(tr, 0, "Pad 3 Pan"); local _, pn3 = R.TrackFX_GetParamName(tr, 0, p3, "")
  log("UPGRADE_VALUE", pn3, string.format("%.3f", R.TrackFX_GetParamNormalized(tr, 0, p3)))
  close_project(); autoload("kitA")
end

-- v0.1.2 T-LOOP-2 (GPT-V011-08): short and non-block-aligned loops, a tempo ramp, loop points changed while playing,
-- transport jumps inside a running loop. Run twice by the launcher: REAPER defaults, then with "Flush FX when looping"
-- (reaper.ini loopstopfx=1, restored afterwards). REAPER's wrap count polled per segment for comparison.
local function loopSegment(len, start, n, label)
  R.GetSet_LoopTimeRange(true, true, start, start + len, false); R.GetSetRepeat(1)
  R.SetEditCurPos(start, false, false); R.OnPlayButton()
  log("ACTION", string.format("loop2_start %s len=%.4f start=%.4f", label, len, start))
  local wraps, last = 0, nil
  local stopAt = R.time_precise() + len * n + 0.6 * len
  while R.time_precise() < stopAt do
    local pp = R.GetPlayPosition2(); if last and pp < last - 0.5 * len then wraps = wraps + 1 end; last = pp
    coroutine.yield()
  end
  R.OnStopButton(); log("ACTION", string.format("loop2_end %s reaperWraps=%d", label, wraps)); wait(0.5)
  return wraps
end
function jobs.m1_loop2()
  env_info(); autoload("kitT"); bench(0); new_project(48000)
  local _, loopflush = R.get_config_var_string("loopstopfx"); log("PREF loopstopfx=" .. tostring(loopflush))
  local tr = add_track_fx("loop2", TEST, 34)
  midi_item(tr, 60, function(t) for k = 0, 2000 do note(t, 20.0 + k * 0.0371, 0.01, 38, 100) end end)   -- round-robin hits
  R.SetCurrentBPM(0, 120, false)
  loopSegment(0.0517, 20.0031, 60, "short")          -- 2482 samples: shorter than 5 render blocks, not aligned
  loopSegment(0.1113, 20.0177, 40, "short2")
  -- tempo ramp across the loop (linear 90 -> 170 bpm)
  R.SetTempoTimeSigMarker(0, -1, 19.0, -1, -1, 90, 0, 0, true); R.SetTempoTimeSigMarker(0, -1, 22.0, -1, -1, 170, 0, 0, false); R.UpdateTimeline()
  loopSegment(0.7333, 20.2, 15, "tempo_ramp")
  for i = R.CountTempoTimeSigMarkers(0) - 1, 0, -1 do R.DeleteTempoTimeSigMarker(0, i) end; R.SetCurrentBPM(0, 120, false); R.UpdateTimeline()
  -- loop points changed while playing, and jumps inside the running loop
  R.GetSet_LoopTimeRange(true, true, 20.0, 20.5, false); R.GetSetRepeat(1); R.SetEditCurPos(20.0, false, false); R.OnPlayButton()
  log("ACTION loop2_start moving len=0.5000 start=20.0000")
  wait(1.6); R.GetSet_LoopTimeRange(true, true, 20.1, 20.43, false); log("ACTION loop2_points_changed 20.1-20.43")
  wait(1.6); R.SetEditCurPos(20.25, false, true); log("ACTION loop2_jump_inside 20.25")
  wait(1.2); R.SetEditCurPos(20.12, false, true); log("ACTION loop2_jump_inside 20.12")
  wait(1.2); R.OnStopButton(); log("ACTION loop2_end moving"); wait(0.5)
  R.GetSetRepeat(0)
  wait(2.5); close_project()
end

-- ================================================================================================ beta (run 3)
-- b_script: the companion script 1.0 against the REAL REAPER API (its offline tests use a mock). The script is loaded
-- as a module from the workspace copy; every decision it takes is logged.
local function trackNames() local t = {}; for i = 0, R.CountTracks(0) - 1 do local _, n = R.GetSetMediaTrackInfo_String(R.GetTrack(0, i), "P_NAME", "", false); t[#t + 1] = n end; return table.concat(t, " | ") end
function jobs.b_script()
  env_info(); autoload("kitBeta"); bench(0); new_project(48000)
  SAMPLERDUDU_ROUTING_AS_MODULE = true
  local S = dofile(WS .. "\\beta\\SamplerDudu_RoutingSync.lua"); S.setApi(R)
  local tr = add_track_fx("Beta kit", TEST, 2); wait(1.5)
  local plans = S.planAll({ tr })
  log("RS_PLAN", #plans, plans[1] and (plans[1].error or ("outs=" .. #plans[1].outs .. " actions=" .. #plans[1].actions)) or "none")
  for line in (S.preview(plans[1]) .. "\n"):gmatch("(.-)\n") do log("RS_PREVIEW", line) end
  local nBefore = R.CountTracks(0)
  S.applyAll(plans)
  log("RS_APPLIED tracks=" .. R.CountTracks(0), "nchan=" .. R.GetMediaTrackInfo_Value(tr, "I_NCHAN"), "mainsendNch=" .. R.GetMediaTrackInfo_Value(tr, "C_MAINSEND_NCH"), "names=" .. trackNames())
  for s = 0, R.GetTrackNumSends(tr, 0) - 1 do
    local d = R.GetTrackSendInfo_Value(tr, 0, s, "P_DESTTRACK"); local _, dn = R.GetSetMediaTrackInfo_String(d, "P_NAME", "", false)
    log("RS_SEND", s, "src=" .. R.GetTrackSendInfo_Value(tr, 0, s, "I_SRCCHAN"), "dst=" .. R.GetTrackSendInfo_Value(tr, 0, s, "I_DSTCHAN"), "mode=" .. R.GetTrackSendInfo_Value(tr, 0, s, "I_SENDMODE"), "to=" .. dn)
  end
  R.Main_OnCommand(40029, 0); wait(0.3); log("RS_UNDO tracks=" .. R.CountTracks(0), "expect=" .. nBefore, "names=" .. trackNames())
  R.Main_OnCommand(40030, 0); wait(0.3); log("RS_REDO tracks=" .. R.CountTracks(0), "names=" .. trackNames())
  local p2 = S.planAll({ tr })[1]; log("RS_SECOND_RUN actions=" .. #p2.actions, "ok=" .. p2.verify.ok, "mismatch=" .. p2.verify.mismatch)
  -- user changes: rename an output track, change a send volume: must be reported, never changed back
  local out1 = R.GetTrack(0, 1); R.GetSetMediaTrackInfo_String(out1, "P_NAME", "MY KICKS", true); R.SetTrackSendInfo_Value(tr, 0, 0, "D_VOL", 0.5)
  local p3 = S.planAll({ tr })[1]; S.applyAll({ p3 })
  local _, n1 = R.GetSetMediaTrackInfo_String(out1, "P_NAME", "", false)
  log("RS_USER_CHANGES actions=" .. #p3.actions, "nameAfter=" .. n1, "sendVol=" .. R.GetTrackSendInfo_Value(tr, 0, 0, "D_VOL"), "findings=" .. #p3.findings)
  for _, f in ipairs(p3.findings) do log("RS_FINDING", f) end
  -- copied instrument track (REAPER's own Duplicate tracks)
  R.SetOnlyTrackSelected(tr); R.Main_OnCommand(40062, 0); wait(1.0)
  local copy = R.GetSelectedTrack(0, 0)
  local pc = S.planAll({ copy })[1]
  log("RS_COPY sameTrack=" .. tostring(copy == tr), "actions=" .. #pc.actions)
  for _, f in ipairs(pc.findings) do log("RS_COPY_FINDING", f) end
  S.applyAll({ pc }); log("RS_COPY_APPLIED tracks=" .. R.CountTracks(0), "names=" .. trackNames())
  local _, rec = R.GetProjExtState(0, "SamplerDudu", "verify_" .. plans[1].instance .. "_" .. plans[1].guid); log("RS_RECORD", rec)
  midi_item(tr, 6, function(t) for k = 0, 23 do note(t, 0.2 + k * 0.24, 0.1, 36 + k % 8, 100) end end)
  render("b_script_mix", 48000)
  save("b_script.rpp"); wait(1.0); close_project()
end

-- b_state: schema v2 state through a saved project: buses, chains, filter, macro + automated cutoff/macro values
function jobs.b_state()
  env_info(); autoload("kitBeta"); bench(0); new_project(48000)
  local tr, fx = add_track_fx("Beta state", TEST, 34); wait(1.5)
  local pc, pm = param_by_name(tr, fx, "Pad 6 Cutoff"), param_by_name(tr, fx, "Macro 1")
  log("B_STATE params numParams=" .. R.TrackFX_GetNumParams(tr, fx), "cutoffIdx=" .. tostring(pc), "macroIdx=" .. tostring(pm))
  if pc then R.TrackFX_SetParamNormalized(tr, fx, pc, 0.4) end
  if pm then R.TrackFX_SetParamNormalized(tr, fx, pm, 0.7) end
  midi_item(tr, 8, function(t) for k = 0, 31 do note(t, 0.1 + k * 0.24, 0.2, 36 + k % 8, 90) end end)
  render("b_state_before", 48000)
  local p = save("b_state.rpp"); close_project()
  autoload("kitB")                      -- a fresh instance would load kitB: the saved state must win
  R.Main_openProject("noprompt:" .. p); wait(1.5)
  local tr2 = R.GetTrack(0, 0)
  log("B_STATE reopened cutoff=" .. string.format("%.4f", pc and R.TrackFX_GetParamNormalized(tr2, 0, pc) or -1), "macro=" .. string.format("%.4f", pm and R.TrackFX_GetParamNormalized(tr2, 0, pm) or -1))
  render("b_state_after", 48000)
  close_project(); autoload("kitA")
end

-- b_cc: does REAPER deliver CC 120 (all sound off) / CC 123 (all notes off) to the VST3 (JUCE CC emulation off)?
-- Rendered: a long one-shot then CC120 at 2.0 s on ch 1; a gate pad held then CC123 at 5.0 s. Analysis reads the levels.
function jobs.b_cc()
  env_info(); autoload("kitT"); bench(0); new_project(48000)
  local tr = add_track_fx("cc", TEST, 2); wait(1.0)
  midi_item(tr, 8, function(t)
    note(t, 1.0, 3.0, 36, 110)                                                        -- sus60 one-shot (long)
    R.MIDI_InsertCC(t, false, false, ppq(t, 2.0), 0xB0, 0, 120, 0)                   -- all sound off
    note(t, 4.0, 3.0, 36, 110)
    R.MIDI_InsertCC(t, false, false, ppq(t, 5.0), 0xB0, 0, 123, 0)                   -- all notes off (one-shot keeps ringing)
  end)
  render("b_cc", 48000)
  close_project()
end

-- m1_driver (GPT-M0-11 / GPT-M1-13, approved by Joao 30 Nov 2026): live playback on the studio ASIO driver at small
-- buffers. Counts REAPER audio underruns (GetUnderrunTime changes, polled every defer tick) per scenario, logs the
-- block size / rate the driver actually granted. Master at -30 dB (the plugin's work is unchanged).
local function waitXrun(sec)
  local n, last = 0, R.GetUnderrunTime(); local t = R.time_precise() + sec
  while R.time_precise() < t do coroutine.yield(); local a = R.GetUnderrunTime(); if a ~= last then n = n + 1; last = a end end
  return n
end
function jobs.m1_driver()
  env_info(); bench(0)
  -- never block on a dialog: only play when the driver is really running
  wait(2.0)
  local running = R.Audio_IsRunning() == 1
  if not running then log("DEVICE not running after start – trying Audio_Init once"); R.Audio_Init(); wait(3.0); running = R.Audio_IsRunning() == 1 end
  local _, mode = R.GetAudioDeviceInfo("MODE", ""); local _, ident = R.GetAudioDeviceInfo("IDENT_OUT", "")
  local _, bs0 = R.GetAudioDeviceInfo("BSIZE", ""); local _, sr0 = R.GetAudioDeviceInfo("SRATE", "")
  log("DEVICE running=" .. tostring(running) .. " mode=" .. tostring(mode) .. " out=" .. tostring(ident) .. " bsize=" .. tostring(bs0) .. " srate=" .. tostring(sr0))
  if not running then log("DEVICE NOT OPEN – nothing measured in this pass"); return end
  local function quiet() R.SetMediaTrackInfo_Value(R.GetMasterTrack(0), "D_VOL", 10 ^ (-30 / 20)) end
  new_project(48000); quiet(); R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(1.0)
  log("XRUN scenario=driver_only seconds=20 underruns=" .. waitXrun(20)); R.OnStopButton(); wait(0.5); close_project()
  local scen = {
    { "kitP", "dense64", function(t) dense(t, 30) end, false },
    { "kitBeta", "beta_chains", function(t) for k = 0, 239 do note(t, k * 0.125, 0.1, 36 + k % 8, 100) end end, false },
    { "kitP", "bursts64", function(t) bursts(t, 30) end, false },
    { "kitP", "dense64_editor_open", function(t) dense(t, 30) end, true },
  }
  for _, sc in ipairs(scen) do
    autoload(sc[1]); new_project(48000); quiet()
    local tr, fx = add_track_fx(sc[2], TEST, 34); midi_item(tr, 30, sc[3]); wait(1.0)
    if sc[4] then R.TrackFX_Show(tr, fx, 3) end
    R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(1.0)
    local _, bs = R.GetAudioDeviceInfo("BSIZE", ""); local _, sr = R.GetAudioDeviceInfo("SRATE", "")
    log("XRUN scenario=" .. sc[2] .. " seconds=25 bsize=" .. bs .. " srate=" .. sr .. " underruns=" .. waitXrun(25))
    R.OnStopButton(); wait(0.5)
    if sc[4] then R.TrackFX_Show(tr, fx, 2) end
    close_project()
  end
  autoload("kitA")
end


-- ================================================================================================ run 4 (v0.2.3)
-- Render stems of the given tracks (each track's own output) into renders\<prefix>_<track name>.wav
local function render_stems(prefix, tracks, len)
  R.Main_OnCommand(40297, 0)                                                     -- unselect all tracks
  for _, tr in ipairs(tracks) do R.SetTrackSelected(tr, true) end
  R.GetSetProjectInfo_String(0, "RENDER_FILE", WS .. "\\renders", true)
  R.GetSetProjectInfo_String(0, "RENDER_PATTERN", prefix .. "_$track", true)
  R.GetSetProjectInfo_String(0, "RENDER_FORMAT", "ZXZhdxgAAQ==", true)
  R.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true); R.GetSetProjectInfo(0, "RENDER_SETTINGS", 3, true)   -- master mix + selected tracks (stems)
  R.GetSetProjectInfo(0, "RENDER_SRATE", 48000, true); R.GetSetProjectInfo(0, "RENDER_CHANNELS", 2, true)
  for _, tr in ipairs(tracks) do local _, n = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false); os.remove(WS .. "\\renders\\" .. prefix .. "_" .. n .. ".wav") end
  os.remove(WS .. "\\renders\\" .. prefix .. "_.wav"); os.remove(WS .. "\\renders\\" .. prefix .. "_Master.wav")
  local m = R.GetMasterTrack(0); R.SetMediaTrackInfo_Value(m, "B_MUTE", 0); R.SetMediaTrackInfo_Value(m, "D_VOL", 1)
  R.Main_OnCommand(ACT.RENDER, 0); mute_master()
  R.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)
  log("RENDER_STEMS", prefix, "tracks=" .. #tracks)
end
local function routing()
  SAMPLERDUDU_ROUTING_AS_MODULE = true
  local S = dofile(WS .. "\\beta\\SamplerDudu_RoutingSync.lua"); S.setApi(R); log("RS_VERSION", S.VERSION); return S
end
local function allTracks() local t = {}; for i = 0, R.CountTracks(0) - 1 do t[#t + 1] = R.GetTrack(0, i) end; return t end
local function rec(S, p) local _, r = R.GetProjExtState(0, "SamplerDudu", "verify_" .. p.instance .. "_" .. p.guid); return r end

-- r4_tones (T-RS02): kitTone = pad i plays a sine of 300 + 150*i Hz on output i (main + 16 auxes). The routing script
-- 1.3 builds the output tracks; every track's stem and the master mix are rendered. Analysis: each output track holds
-- exactly its pad's tone, the instrument track only pad 1's, and the master holds every tone once (no doubling).
function jobs.r4_tones()
  env_info(); autoload("kitTone"); bench(0); new_project(48000)
  local S = routing()
  local tr = add_track_fx("Tone kit", TEST, 2); wait(1.5)
  local plans = S.planAll({ tr }); local r = S.applyAll(plans)[1]
  log("R4_TONES applied verified=" .. tostring(r.verified), "created=" .. r.created, "failed=" .. r.failed, "record=" .. r.record)
  for _, f in ipairs(r.failures) do log("R4_TONES failure", f) end
  for _, f in ipairs(plans[1].findings) do log("R4_TONES finding", f) end
  for pin = 0, 33 do local lo, hi = R.TrackFX_GetPinMappings(tr, 0, 1, pin); log("R4_TONES pin", pin, tostring(lo), tostring(hi)) end
  midi_item(tr, 3, function(t) for i = 0, 16 do note(t, 0.5, 2.0, 36 + i, 100) end end)
  render_stems("r4_tone", allTracks(), 3)
  save("r4_tones.rpp"); close_project()
end

-- r4_script: script 1.3 on the real REAPER API. Verified after apply and after an idempotent rerun; then real user
-- changes made with REAPER's own functions - each must leave the routing untouched and NOT verified.
function jobs.r4_script()
  env_info(); autoload("kitBeta"); bench(0)
  local S = routing()
  local changes = {
    { "none", function(tr) end },
    { "send muted", function(tr) R.SetTrackSendInfo_Value(tr, 0, 0, "B_MUTE", 1) end },
    { "MIDI sent", function(tr) R.SetTrackSendInfo_Value(tr, 0, 1, "I_MIDIFLAGS", 0) end },
    { "send mode pre-fx", function(tr) R.SetTrackSendInfo_Value(tr, 0, 0, "I_SENDMODE", 1) end },
    { "instrument channels reduced", function(tr) R.SetMediaTrackInfo_Value(tr, "I_NCHAN", 2) end },
    { "parent send all channels", function(tr) R.SetMediaTrackInfo_Value(tr, "C_MAINSEND_NCH", 0) end },
    { "output track duplicated (REAPER action)", function(tr) R.SetOnlyTrackSelected(R.GetTrack(0, 1)); R.Main_OnCommand(40062, 0) end },
    { "send removed", function(tr) R.RemoveTrackSend(tr, 0, 0) end },
    { "pin remap (right pin of out 2 off)", function(tr) R.TrackFX_SetPinMappings(tr, 0, 1, 3, 0, 0) end },
  }
  for _, c in ipairs(changes) do
    new_project(48000)
    local tr = add_track_fx("Beta kit", TEST, 2); wait(1.5)
    local p = S.planAll({ tr })[1]; local r = S.applyAll({ p })[1]
    local p2 = S.planAll({ tr })[1]; local r2 = S.applyAll({ p2 })[1]
    log("R4_SCRIPT case=" .. c[1], "apply_verified=" .. tostring(r.verified), "rerun_actions=" .. #p2.actions, "rerun_verified=" .. tostring(r2.verified))
    c[2](tr); wait(0.3)
    local before = {}; for _, t in ipairs(allTracks()) do before[#before + 1] = R.GetTrackGUID(t) .. ":" .. R.GetTrackNumSends(t, 0) .. ":" .. R.GetMediaTrackInfo_Value(t, "I_NCHAN") end
    local nb = R.CountTracks(0)
    local p3 = S.planAll({ tr })[1]; local r3 = S.applyAll({ p3 }, function() return false end)[1]   -- verification only
    local after = {}; for _, t in ipairs(allTracks()) do after[#after + 1] = R.GetTrackGUID(t) .. ":" .. R.GetTrackNumSends(t, 0) .. ":" .. R.GetMediaTrackInfo_Value(t, "I_NCHAN") end
    log("R4_SCRIPT case=" .. c[1], "verify_only_verified=" .. tostring(r3.verified), "unchanged=" .. tostring(table.concat(before, ",") == table.concat(after, ",") and nb == R.CountTracks(0)),
        "record=" .. tostring(rec(S, p3)))
    for _, f in ipairs(p3.findings) do log("R4_SCRIPT finding", f) end
    for _, o in ipairs(r3.open or {}) do log("R4_SCRIPT open", o) end
    close_project()
  end
  -- folder-parent instrument (GPT-BETA-14): outputs after the folder, never inside it
  new_project(48000)
  local tr = add_track_fx("Folder parent kit", TEST, 2); wait(1.5)
  local child = (function() R.InsertTrackAtIndex(1, true); return R.GetTrack(0, 1) end)()
  R.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", 1); R.SetMediaTrackInfo_Value(child, "I_FOLDERDEPTH", -1)
  local r = S.applyAll(S.planAll({ tr }))[1]
  log("R4_SCRIPT folder_parent verified=" .. tostring(r.verified), "names=" .. trackNames())
  for i = 0, R.CountTracks(0) - 1 do log("R4_SCRIPT folder_parent track", i, R.GetMediaTrackInfo_Value(R.GetTrack(0, i), "I_FOLDERDEPTH")) end
  close_project()
end

-- r4_stop: "Stop all sounds" (test hook: MIDI ch 16 note 0 vel 127) with every output in use, buses and chains (kitTone +
-- kitBeta). Analysis: every stem and the master are silent from 2.0 s + one block + 5 ms.
function jobs.r4_stop()
  env_info(); bench(0)
  for _, k in ipairs({ "kitTone", "kitBeta" }) do
    autoload(k); new_project(48000)
    local S = routing()
    local tr = add_track_fx("Stop " .. k, TEST, 2); wait(1.5)
    S.applyAll(S.planAll({ tr }))
    midi_item(tr, 4, function(t)
      for i = 0, 16 do note(t, 0.5, 3.0, 36 + i, 110) end
      R.MIDI_InsertNote(t, false, false, ppq(t, 2.0), ppq(t, 2.05), 15, 0, 127, true)   -- test hook: ch 16 note 0 vel 127
    end)
    render_stems("r4_stop_" .. k, allTracks(), 4)
    close_project()
  end
end

-- r4_recall: project recall of a portable kit, also after the monolith cache was cleared (provenance inside REAPER),
-- with automated level/pan/macro. Analysis: renders before/after are identical (null test).
function jobs.r4_recall()
  env_info(); bench(0); autoloadZ("kitBetaZ"); new_project(48000)
  local tr, fx = add_track_fx("Recall", TEST, 34); wait(2.0)
  local function env(name, pts)
    local i = param_by_name(tr, fx, name); if not i then log("R4_RECALL no param", name); return end
    local e = R.GetFXEnvelope(tr, fx, i, true)
    for _, pt in ipairs(pts) do R.InsertEnvelopePoint(e, pt[1], pt[2], 0, 0, false, true) end
    R.Envelope_SortPoints(e); log("R4_RECALL envelope", name, #pts)
  end
  env("Pad 1 Level", { { 0, 0.9 }, { 2, 0.5 }, { 4, 0.95 } })
  env("Pad 3 Pan", { { 0, 0.0 }, { 4, 1.0 } })
  env("Macro 1", { { 0, 0.1 }, { 4, 0.9 } })
  midi_item(tr, 5, function(t) for k = 0, 39 do note(t, 0.1 + k * 0.12, 0.1, 36 + k % 8, 100) end end)
  render("r4_recall_before", 48000)
  render("r4_recall_before_again", 48000)                                         -- automation is deterministic
  local p = save("r4_recall.rpp"); close_project()
  -- a fresh instance would load kitB (.dudukit autoload wins); the portable kit itself stays where the project points
  copyfile(M1 .. "\\kits\\kitB.dudukit", M1 .. "\\autoload.dudukit"); log("AUTOLOAD kitB (portable kit kept)")
  R.Main_openProject("noprompt:" .. p); wait(2.5); render("r4_recall_after", 48000); close_project()
  os.execute('rmdir /s /q "' .. M1 .. '\\userdata\\Monolith cache"')               -- isolated test folder only
  log("R4_RECALL cache cleared exists=" .. tostring(R.file_exists(M1 .. "\\userdata\\Monolith cache\\.") ))
  R.Main_openProject("noprompt:" .. p); wait(3.0); render("r4_recall_after_cache_cleared", 48000); close_project()
  autoload("kitA")
end

function jobs.none() log("no job") end

local function finish()
  log("JOB DONE", job)
  local f = io.open(R.GetResourcePath() .. "\\Scripts\\dudu_job.txt", "w"); f:write("none\n"); f:close()
  logf:close()
  R.Main_openProject("noprompt:" .. EMPTY)
  R.Main_OnCommand(ACT.QUIT, 0)
end
co = coroutine.create(function()
  local list = job:match("^suite:(.+)$")
  local names = {}
  if list then for name in list:gmatch("[^,]+") do names[#names + 1] = name end else names[1] = job end
  for _, name in ipairs(names) do
    log("START job=" .. name)
    local ok, err = pcall(jobs[name] or jobs.none); if not ok then log("ERROR", name, err) end
    log("END job=" .. name)
    R.Main_openProject("noprompt:" .. EMPTY)
  end
  finish()
end)
local function step() if coroutine.status(co) ~= "dead" then local ok, err = coroutine.resume(co); if not ok then log("COROUTINE ERROR", err); finish() return end R.defer(step) end end
log("START " .. job); step()
