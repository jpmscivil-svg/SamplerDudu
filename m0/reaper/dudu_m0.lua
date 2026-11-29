-- Sampler Dudu M0 – THROWAWAY REAPER automation for experiments X-01b, X-02, X-03b, X-04c, X-05b, X-13, X-15 (in-REAPER part).
-- Runs inside an ISOLATED PORTABLE REAPER copy (its own resource folder). Started from Scripts\__startup.lua.
-- The job to run is read from <resource>\Scripts\dudu_job.txt (first line). Logs go to Documents\SamplerDudu-M0\logs.
local R = reaper
local WS = os.getenv("USERPROFILE") .. "\\Documents\\SamplerDudu-M0"
local LOGDIR = WS .. "\\logs"
local PROJ = WS .. "\\projects"
local JOB = (io.open(R.GetResourcePath() .. "\\Scripts\\dudu_job.txt") or { read = function() return "none" end, close = function() end })
local job = JOB:read("l") or "none"; if JOB.close then JOB:close() end
local logf = io.open(LOGDIR .. "\\reaper_" .. (job:gsub("[:,]", "_")) .. ".log", "a")
local function log(...) local t = { ... } for i = 1, #t do t[i] = tostring(t[i]) end
  logf:write(string.format("%.6f ", R.time_precise()), table.concat(t, " "), "\n"); logf:flush() end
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
local function cmdname(id) return R.kbd_getTextFromCmd(id, nil) end
local ACT = { NEW = 40023, UNDO = 40029, REDO = 40030, QUIT = 40004, RENDER = 42230 }
local BENCH = "VST3:DuduProbe Bench (DuduTest)"
local BENCHCC = "VST3:DuduProbe BenchCC (DuduTest)"
local COMPAT = "VST3:DuduProbe Compat (DuduTest)"

local function env_info()
  local _, mode = R.GetAudioDeviceInfo("MODE", ""); local _, bs = R.GetAudioDeviceInfo("BSIZE", ""); local _, sr = R.GetAudioDeviceInfo("SRATE", "")
  local _, devout = R.GetAudioDeviceInfo("IDENT_OUT", "")
  log("ENV reaper=" .. R.GetAppVersion(), "resource=" .. R.GetResourcePath(), "audioMode=" .. tostring(mode), "bsize=" .. tostring(bs), "srate=" .. tostring(sr), "out=" .. tostring(devout))
  for k, v in pairs(ACT) do log("ACTION", k, v, "=", cmdname(v)) end
end
local function mute_master() local m = R.GetMasterTrack(0); R.SetMediaTrackInfo_Value(m, "D_VOL", 0); R.SetMediaTrackInfo_Value(m, "B_MUTE", 1) end
local EMPTY = PROJ .. "\\_empty_template.rpp"
do local f = io.open(EMPTY, "w"); f:write('<REAPER_PROJECT 0.1 "7.86/x64" 0\n  SAMPLERATE 48000 0 0\n>\n'); f:close() end
local function new_project(sr)
  -- "noprompt:" opens without the save-changes dialog (a hidden modal would block unattended runs)
  R.Main_openProject("noprompt:" .. EMPTY); mute_master()
  if sr then R.GetSetProjectInfo(0, "PROJECT_SRATE", sr, true); R.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true) end
end
local function add_track_fx(name, fxname)
  local idx = R.CountTracks(0); R.InsertTrackAtIndex(idx, true); local tr = R.GetTrack(0, idx)
  R.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true)
  local fx = R.TrackFX_AddByName(tr, fxname, false, -1)
  log("ADDFX", name, fxname, "->", fx, "numParams=" .. (fx >= 0 and R.TrackFX_GetNumParams(tr, fx) or -1))
  return tr, fx
end
local function param_by_name(tr, fx, nm)
  for i = 0, R.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = R.TrackFX_GetParamName(tr, fx, i, ""); if n == nm then return i end end
end
local function set_param(tr, fx, nm, norm) local i = param_by_name(tr, fx, nm); if i then R.TrackFX_SetParamNormalized(tr, fx, i, norm) else log("WARN no param", nm) end end
local function midi_item(tr, len_s, fill)  -- fill(take) inserts events
  local item = R.CreateNewMIDIItemInProj(tr, 0, len_s, false); local take = R.GetActiveTake(item); fill(take); R.MIDI_Sort(take); return item, take
end
local function ppq(take, t) return R.MIDI_GetPPQPosFromProjTime(take, t) end
local function save(name) local p = PROJ .. "\\" .. name; local t0 = R.time_precise(); R.Main_SaveProjectEx(0, p, 0); return R.time_precise() - t0, p end
local function fsize(p) local f = io.open(p, "rb"); if not f then return -1 end local s = f:seek("end"); f:close(); return s end
local function render(fname, srate)
  R.GetSetProjectInfo_String(0, "RENDER_FILE", WS .. "\\renders", true)
  R.GetSetProjectInfo_String(0, "RENDER_PATTERN", fname .. "_" .. os.date("%H%M%S"), true)   -- unique: no overwrite prompt
  R.GetSetProjectInfo_String(0, "RENDER_FORMAT", "ZXZhdxgAAQ==", true)   -- WAV 24-bit
  R.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true)                   -- entire project
  R.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)                     -- master mix
  R.GetSetProjectInfo(0, "RENDER_SRATE", srate or 48000, true)
  R.GetSetProjectInfo(0, "RENDER_CHANNELS", 2, true)
  -- run-1 bug: master was muted for monitoring safety, so master-mix renders were silent. Unmute for the
  -- (offline, full-speed) render only, then mute again. Offline render does not play to the audio device.
  local m = R.GetMasterTrack(0); R.SetMediaTrackInfo_Value(m, "B_MUTE", 0); R.SetMediaTrackInfo_Value(m, "D_VOL", 1)
  R.GetSetProjectInfo(0, "RENDER_STARTPOS", 0, true)
  local t0 = R.time_precise(); R.Main_OnCommand(ACT.RENDER, 0); local dt = R.time_precise() - t0
  mute_master()
  log("RENDER", fname, "seconds=" .. string.format("%.3f", dt)); return dt
end

-- cooperative waiting while REAPER keeps running (playback needs the main loop)
local co
local function wait(sec) local t = R.time_precise() + sec; while R.time_precise() < t do coroutine.yield() end end
local function finish()
  log("JOB DONE", job); R.Main_SaveProjectEx(0, PROJ .. "\\_last_" .. (job:gsub("[:,]", "_")) .. ".rpp", 0)
  local f = io.open(R.GetResourcePath() .. "\\Scripts\\dudu_job.txt", "w"); f:write("none\n"); f:close()
  logf:close()
  R.Main_openProject("noprompt:" .. EMPTY)   -- leave a clean project so Quit cannot raise a hidden save prompt
  R.Main_OnCommand(ACT.QUIT, 0)
end

local jobs = {}
X02NAME = nil

-- X-01b: state size vs save / undo / redo / open
function jobs.x01b()
  env_info()
  for _, kb in ipairs({ 0, 64, 512, 4096 }) do
    for rep = 1, 3 do
      new_project(48000)
      local trs = {}
      for i = 1, 8 do local tr, fx = add_track_fx("probe" .. i, BENCH); set_param(tr, fx, "StateKB", kb / 4096); trs[i] = { tr, fx } end
      local ts, p = save(string.format("x01b_%dkb_r%d.rpp", kb, rep))
      -- undo point that includes FX state, then undo/redo
      local tr, fx = trs[1][1], trs[1][2]
      local t0 = R.time_precise(); R.Undo_BeginBlock2(0); set_param(tr, fx, "Level", 0.3 + 0.1 * rep); R.Undo_EndBlock2(0, "probe param", 2); local tu = R.time_precise() - t0
      t0 = R.time_precise(); R.Main_OnCommand(ACT.UNDO, 0); local tundo = R.time_precise() - t0
      t0 = R.time_precise(); R.Main_OnCommand(ACT.REDO, 0); local tredo = R.time_precise() - t0
      local ts2 = save(string.format("x01b_%dkb_r%d.rpp", kb, rep))
      t0 = R.time_precise(); R.Main_openProject("noprompt:" .. p); local topen = R.time_precise() - t0
      log(string.format("X01B kb=%d rep=%d instances=8 save_s=%.4f save2_s=%.4f undopoint_s=%.4f undo_s=%.4f redo_s=%.4f open_s=%.4f rpp_bytes=%d",
        kb, rep, ts, ts2, tu, tundo, tredo, topen, fsize(p)))
      coroutine.yield()
    end
  end
end

-- X-02: run with variant A installed, then (files swapped by the operator) B, then C
function jobs.x02_make()
  env_info(); new_project(48000)
  local tr, fx = add_track_fx("compat", COMPAT)
  for i = 0, R.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = R.TrackFX_GetParamName(tr, fx, i, ""); log("PARAM", i, n) end
  local ip5 = param_by_name(tr, fx, "p05"); local ip7 = param_by_name(tr, fx, "p07")
  local env = R.GetFXEnvelope(tr, fx, ip5, true)
  R.InsertEnvelopePoint(env, 0.0, 0.1, 0, 0, false, true); R.InsertEnvelopePoint(env, 3.0, 0.9, 0, 0, false, true); R.Envelope_SortPoints(env)
  R.TrackFX_SetParamNormalized(tr, fx, ip7, 0.77)
  local fxType, inP, outP = R.TrackFX_GetIOSize(tr, fx); log("IOSIZE in=" .. inP, "out=" .. outP)
  R.SetMediaTrackInfo_Value(tr, "I_NCHAN", 4)
  midi_item(tr, 4, function(t) R.MIDI_InsertNote(t, false, false, ppq(t, 0.5), ppq(t, 1.0), 0, 36, 100, true) end)
  local _, p = save(X02NAME or "x02_project.rpp"); log("SAVED", p)
end
function jobs.x02_check()
  env_info(); R.Main_openProject("noprompt:" .. PROJ .. "\\" .. (X02NAME or "x02_project.rpp")); log("OPENED", X02NAME or "x02_project.rpp")
  local tr = R.GetTrack(0, 0); local fx = 0
  local _, fxname = R.TrackFX_GetFXName(tr, fx, ""); log("FX", fxname, "numParams=" .. R.TrackFX_GetNumParams(tr, fx))
  for i = 0, R.TrackFX_GetNumParams(tr, fx) - 1 do local _, n = R.TrackFX_GetParamName(tr, fx, i, ""); log("PARAM", i, n, string.format("%.3f", R.TrackFX_GetParamNormalized(tr, fx, i))) end
  for e = 0, R.CountTrackEnvelopes(tr) - 1 do
    local env = R.GetTrackEnvelope(tr, e); local _, en = R.GetEnvelopeName(env, ""); local _, fi, pi = R.Envelope_GetParentTrack(env)
    local _, pn = R.TrackFX_GetParamName(tr, fi, pi, "")
    log("ENVELOPE", en, "fx=" .. tostring(fi), "paramIndex=" .. tostring(pi), "paramNameNow=" .. tostring(pn), "points=" .. R.CountEnvelopePoints(env))
  end
  local fxType, inP, outP = R.TrackFX_GetIOSize(tr, fx); log("IOSIZE type=" .. tostring(fxType), "in=" .. inP, "out=" .. outP, "trackNCH=" .. R.GetMediaTrackInfo_Value(tr, "I_NCHAN"))
  for pin = 0, outP - 1 do local lo, hi = R.TrackFX_GetPinMappings(tr, fx, 1, pin); log("OUTPIN", pin, string.format("lo=0x%x hi=0x%x", lo, hi)) end
  R.OnPlayButton(); wait(3.5); R.OnStopButton()
end

-- X-03b: which MIDI reaches the plugin with JUCE CC emulation off vs on; host-side CC->parameter link
function jobs.x03b()
  env_info(); new_project(48000)
  local fill = function(t)
    for k = 0, 7 do R.MIDI_InsertNote(t, false, false, ppq(t, 0.25 * k), ppq(t, 0.25 * k + 0.1), 9, 36 + k, 100, true) end
    R.MIDI_InsertCC(t, false, false, ppq(t, 0.30), 0xB0, 9, 1, 64)     -- CC1
    R.MIDI_InsertCC(t, false, false, ppq(t, 0.40), 0xB0, 9, 64, 127)   -- sustain
    R.MIDI_InsertCC(t, false, false, ppq(t, 0.50), 0xB0, 9, 20, 127)   -- candidate "RR reset" CC
    R.MIDI_InsertCC(t, false, false, ppq(t, 0.60), 0xE0, 9, 0, 80)     -- pitch bend
    R.MIDI_InsertCC(t, false, false, ppq(t, 0.70), 0xD0, 9, 90, 0)     -- channel pressure
  end
  local a, fa = add_track_fx("emu_off", BENCH); midi_item(a, 3, fill)
  local b, fb = add_track_fx("emu_on", BENCHCC); midi_item(b, 3, fill)
  log("PARAMCOUNT emu_off=" .. R.TrackFX_GetNumParams(a, fa), "emu_on=" .. R.TrackFX_GetNumParams(b, fb))
  -- host-side mapping: link CC 20 on the track's MIDI to the 'Level' parameter of the emu_off instance
  local il = param_by_name(a, fa, "Level")
  local ok1 = R.TrackFX_SetNamedConfigParm(a, fa, "param." .. il .. ".plink.active", "1")
  local ok2 = R.TrackFX_SetNamedConfigParm(a, fa, "param." .. il .. ".plink.effect", "-100")
  local ok3 = R.TrackFX_SetNamedConfigParm(a, fa, "param." .. il .. ".plink.midi_msg", "176")
  local ok4 = R.TrackFX_SetNamedConfigParm(a, fa, "param." .. il .. ".plink.midi_msg2", "20")
  local ok5 = R.TrackFX_SetNamedConfigParm(a, fa, "param." .. il .. ".plink.midi_chan", "10")
  log("PLINK set", ok1, ok2, ok3, ok4, ok5)
  R.OnPlayButton(); wait(3.0); R.OnStopButton(); wait(0.5)
  log("LEVEL after play", string.format("%.3f", R.TrackFX_GetParamNormalized(a, fa, il)))
  render("x03b_render", 48000)
end

-- X-04c: CPU – DuduProbe configs (realtime timing via probe log + offline render speed) vs RS5K
local function dense_pattern(t, len_s)
  local n = 0
  for step = 0, math.floor(len_s * 8) - 1 do             -- 32nd notes at 120 bpm (~8/s per pad group)
    for p = 0, 31, 3 do R.MIDI_InsertNote(t, false, false, ppq(t, step / 8 + p * 0.0005), ppq(t, step / 8 + 0.05), 0, 36 + p, 90 + (p % 30), true); n = n + 1 end
  end
  return n
end
function jobs.x04c()
  env_info()
  local interps = { "Linear", "Hermite", "Sinc8", "Sinc16" }
  for ii, nm in ipairs(interps) do
    for fxm = 0, 2 do
      new_project(48000)
      local tr, fx = add_track_fx("bench", BENCH); set_param(tr, fx, "Interp", (ii - 1) / 3); set_param(tr, fx, "PadFX", fxm / 2); set_param(tr, fx, "MultiOut", 1)
      R.SetMediaTrackInfo_Value(tr, "I_NCHAN", 34)
      local n; midi_item(tr, 20, function(t) n = dense_pattern(t, 20) end)
      log("X04C config interp=" .. nm, "padfx=" .. fxm, "notes=" .. n)
      R.OnPlayButton(); wait(8); R.OnStopButton(); wait(0.6)
      local dt = render(string.format("x04c_%s_fx%d", nm, fxm), 48000)
      log(string.format("X04C RESULT interp=%s padfx=%d render_s=%.3f realtime_factor=%.1f", nm, fxm, dt, 20 / dt))
    end
  end
  -- RS5K reference: 32 instances (one per pad) on one track, same MIDI, samples generated on disk
  for _, mode in ipairs({ "0", "4" }) do
    new_project(48000)
    local tr = select(1, add_track_fx("rs5k", "ReaSamplOmatic5000 (Cockos)")); R.TrackFX_Delete(tr, 0)
    for p = 0, 31 do
      local fx = R.TrackFX_AddByName(tr, "ReaSamplOmatic5000 (Cockos)", false, -1)
      R.TrackFX_SetNamedConfigParm(tr, fx, "FILE0", WS .. "\\samples\\pad" .. p .. ".wav"); R.TrackFX_SetNamedConfigParm(tr, fx, "DONE", "")
      R.TrackFX_SetNamedConfigParm(tr, fx, "RSMODE", mode)
      local ns = param_by_name(tr, fx, "Note range start"); local ne = param_by_name(tr, fx, "Note range end")
      if ns and ne then R.TrackFX_SetParamNormalized(tr, fx, ns, (36 + p) / 127); R.TrackFX_SetParamNormalized(tr, fx, ne, (36 + p) / 127) end
    end
    local ok, rsm = R.TrackFX_GetNamedConfigParm(tr, 0, "RSMODE"); log("RS5K instances=" .. R.TrackFX_GetCount(tr), "RSMODE=" .. tostring(rsm))
    local n; midi_item(tr, 20, function(t) n = dense_pattern(t, 20) end)
    R.OnPlayButton(); wait(8); R.OnStopButton(); wait(0.6)
    local dt = render("x04c_rs5k_mode" .. mode, 48000)
    log(string.format("X04C RESULT rs5k rsmode=%s render_s=%.3f realtime_factor=%.1f", mode, dt, 20 / dt))
  end
end

-- X-13: bypass / offline / auto-bypass lifecycle
function jobs.x13()
  env_info(); new_project(48000)
  local tr, fx = add_track_fx("bypass", BENCH)
  midi_item(tr, 12, function(t) for k = 0, 119 do R.MIDI_InsertNote(t, false, false, ppq(t, k * 0.1), ppq(t, k * 0.1 + 0.08), 0, 36 + (k % 8), 100, true) end end)
  local function peak() return math.max(R.Track_GetPeakInfo(tr, 0), R.Track_GetPeakInfo(tr, 1)) end
  R.OnPlayButton(); wait(1.0); log("PHASE playing peak=" .. string.format("%.4f", peak()))
  R.TrackFX_SetEnabled(tr, fx, false); log("ACTION bypass"); wait(1.0); log("PHASE bypassed peak=" .. string.format("%.4f", peak()))
  R.TrackFX_SetEnabled(tr, fx, true); log("ACTION unbypass"); wait(1.0); log("PHASE unbypassed peak=" .. string.format("%.4f", peak()))
  R.TrackFX_SetOffline(tr, fx, true); log("ACTION offline"); wait(1.0); log("PHASE offline peak=" .. string.format("%.4f", peak()))
  R.TrackFX_SetOffline(tr, fx, false); log("ACTION online"); wait(1.0); log("PHASE online peak=" .. string.format("%.4f", peak()))
  local ok = R.TrackFX_SetNamedConfigParm(tr, fx, "force_auto_bypass", "1"); log("ACTION force_auto_bypass=1 ok=" .. tostring(ok)); wait(1.5)
  log("PHASE autobypass peak=" .. string.format("%.4f", peak()))
  R.OnStopButton(); wait(0.5)
  R.TrackFX_SetNamedConfigParm(tr, fx, "force_auto_bypass", "0")
  R.TrackFX_SetEnabled(tr, fx, false); render("x13_bypassed_render", 48000); R.TrackFX_SetEnabled(tr, fx, true)
end

-- X-15 in REAPER: reproducible selection under play, seek, loop, offline render at two sample rates
-- X-15sr: same MIDI rendered with the PROJECT at 44.1k and 96k (FX really run at that rate), for cross-rate key comparison
function jobs.x15sr()
  env_info()
  for _, sr in ipairs({ 44100, 96000, 48000 }) do
    new_project(sr)
    local tr, fx = add_track_fx("repro_sr" .. sr, BENCH); set_param(tr, fx, "RandomMode", 0)
    midi_item(tr, 8, function(t)
      for k = 0, 63 do local q = k * 0.25
        R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 0, 38, 100, true)
        if k % 8 == 4 then R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 0, 37, 110, true)
                           R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 1, 37, 90, true) end
        if k % 4 == 1 then R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5 + 0.0371), ppq(t, q * 0.5 + 0.08), 0, 40, 80, true) end -- off-grid
      end end)
    log("RUN x15sr project_srate=" .. sr, "srate_now=" .. R.GetSetProjectInfo(0, "PROJECT_SRATE", 0, false))
    render("x15sr_" .. sr, sr)
  end
end
function jobs.x15()
  env_info(); new_project(48000)
  local tr, fx = add_track_fx("repro", BENCH); set_param(tr, fx, "RandomMode", 0)
  midi_item(tr, 8, function(t)
    for k = 0, 63 do local q = k * 0.25
      R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 0, 38, 100, true)            -- pad 2 hats-like
      if k % 8 == 4 then R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 0, 37, 110, true)
                         R.MIDI_InsertNote(t, false, false, ppq(t, q * 0.5), ppq(t, q * 0.5 + 0.05), 1, 37, 90, true) end -- same pad twice, same tick
    end end)
  log("RUN realtime_full"); R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(8.3); R.OnStopButton(); wait(0.5)
  log("RUN realtime_seek"); R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(1.0); R.SetEditCurPos(4.0, false, true); wait(4.2); R.OnStopButton(); wait(0.5)
  log("RUN realtime_loop"); R.GetSet_LoopTimeRange(true, true, 0, 2, false); R.GetSetRepeat(1); R.SetEditCurPos(0, false, false); R.OnPlayButton(); wait(6.3); R.OnStopButton(); R.GetSetRepeat(0); wait(0.5)
  log("RUN render48"); render("x15_r48", 48000)
  log("RUN render44"); render("x15_r44", 44100)
end

-- X-05b: routing script safety (uses the prototype v0.2 in Scripts)
function jobs.x05b()
  env_info(); new_project(48000)
  local folder_idx = R.CountTracks(0); R.InsertTrackAtIndex(folder_idx, true); local userFolder = R.GetTrack(0, folder_idx)
  R.GetSetMediaTrackInfo_String(userFolder, "P_NAME", "USER DRUM FOLDER", true); R.SetMediaTrackInfo_Value(userFolder, "I_FOLDERDEPTH", 1)
  local tr, fx = add_track_fx("Kit", BENCH); R.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", -1)
  local decoy = R.GetTrack(0, R.CountTracks(0)); R.InsertTrackAtIndex(R.CountTracks(0), true); decoy = R.GetTrack(0, R.CountTracks(0) - 1)
  R.GetSetMediaTrackInfo_String(decoy, "P_NAME", "Probe Aux 1", true)   -- untagged user track with the same name as an output
  set_param(tr, fx, "MultiOut", 1); set_param(tr, fx, "UsedAux", 3 / 16)
  midi_item(tr, 4, function(t) for k = 0, 31 do R.MIDI_InsertNote(t, false, false, ppq(t, k * 0.125), ppq(t, k * 0.125 + 0.1), 0, 36 + (k % 16), 100, true) end end)
  local sync = dofile(R.GetResourcePath() .. "\\Scripts\\SamplerDudu_RoutingSync_v02.lua")
  local function snapshot(tag)
    for i = 0, R.CountTracks(0) - 1 do local t = R.GetTrack(0, i); local _, n = R.GetSetMediaTrackInfo_String(t, "P_NAME", "", false)
      local _, ext = R.GetSetMediaTrackInfo_String(t, "P_EXT:SamplerDudu_out", "", false)
      log(tag, "TRACK", i, n, "depth=" .. R.GetMediaTrackInfo_Value(t, "I_FOLDERDEPTH"), "vol=" .. string.format("%.3f", R.GetMediaTrackInfo_Value(t, "D_VOL")),
        "pan=" .. string.format("%.2f", R.GetMediaTrackInfo_Value(t, "D_PAN")), "fx=" .. R.TrackFX_GetCount(t), "nch=" .. R.GetMediaTrackInfo_Value(t, "I_NCHAN"),
        "sends=" .. R.GetTrackNumSends(t, 0), "recv=" .. R.GetTrackNumSends(t, -1), "tag=" .. ext)
    end
    for s = 0, R.GetTrackNumSends(tr, 0) - 1 do log(tag, "SEND", s, "src=" .. R.GetTrackSendInfo_Value(tr, 0, s, "I_SRCCHAN"), "mode=" .. R.GetTrackSendInfo_Value(tr, 0, s, "I_SENDMODE"), "vol=" .. string.format("%.3f", R.GetTrackSendInfo_Value(tr, 0, s, "D_VOL"))) end
  end
  snapshot("S0"); log("RUN1", sync(tr)); snapshot("S1")
  -- user edits on a managed output track and its send
  local out1; for i = 0, R.CountTracks(0) - 1 do local t = R.GetTrack(0, i); local _, ext = R.GetSetMediaTrackInfo_String(t, "P_EXT:SamplerDudu_out", "", false); if ext:find("|3$") then out1 = t end end
  if out1 then R.TrackFX_AddByName(out1, "ReaEQ (Cockos)", false, -1); R.SetMediaTrackInfo_Value(out1, "D_VOL", 0.5); R.SetMediaTrackInfo_Value(out1, "D_PAN", -0.4); R.GetSetMediaTrackInfo_String(out1, "P_NAME", "MY KICK BUS", true)
    local env = R.GetTrackEnvelopeByName(out1, "Volume"); log("USER edits applied to output track") end
  if R.GetTrackNumSends(tr, 0) > 0 then R.SetTrackSendInfo_Value(tr, 0, 0, "D_VOL", 0.7); R.SetTrackSendInfo_Value(tr, 0, 0, "I_SENDMODE", 0) end
  snapshot("S2"); log("RUN2 (same routing)", sync(tr)); snapshot("S3")
  set_param(tr, fx, "UsedAux", 5 / 16); log("RUN3 (5 outputs)", sync(tr)); snapshot("S4")
  set_param(tr, fx, "UsedAux", 2 / 16); log("RUN4 (2 outputs)", sync(tr)); snapshot("S5")
  local before = R.CountTracks(0); R.Main_OnCommand(ACT.UNDO, 0); log("UNDO tracks " .. before .. " -> " .. R.CountTracks(0)); snapshot("S6")
  R.OnPlayButton(); wait(2.0); for i = 0, R.CountTracks(0) - 1 do local t = R.GetTrack(0, i); log("PEAK", i, string.format("%.4f", math.max(R.Track_GetPeakInfo(t, 0), R.Track_GetPeakInfo(t, 1)))) end
  R.OnStopButton()
end

function jobs.env()
  env_info()
  local n = 0; local i = 0
  while true do local ok, name, ident = R.EnumInstalledFX(i); if not ok then break end
    if name:find("Dudu") or name:find("ReaSampl") or name:find("Battery") then log("INSTALLEDFX", name, ident) end; n = n + 1; i = i + 1 end
  log("INSTALLEDFX total=" .. n)
  for _, k in ipairs({ "vstpath64", "vstpath" }) do local ok, v = R.get_config_var_string(k); log("CONFIGVAR", k, tostring(ok), tostring(v)) end
  local tr, fx = add_track_fx("probe", BENCH); log("BENCH insert fx=" .. tostring(fx))
end

-- X-05c (GPT-M0-02/03): routing script v0.3 (plan / preview / apply) against a hostile project. Every pre-existing track is
-- snapshotted before and after; any change not announced as [CHANGES EXISTING] in the preview is a FAIL.
local function snap_track(tr)
  local t = {}
  local function g(k) return R.GetMediaTrackInfo_Value(tr, k) end
  local _, nm = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
  t.name = nm; t.vol = g("D_VOL"); t.pan = g("D_PAN"); t.mute = g("B_MUTE"); t.depth = g("I_FOLDERDEPTH"); t.nch = g("I_NCHAN")
  t.mainsend = g("B_MAINSEND"); t.mainsend_nch = g("C_MAINSEND_NCH"); t.fx = R.TrackFX_GetCount(tr); t.hw = R.GetTrackNumSends(tr, 1)
  t.sends = {}
  for s = 0, R.GetTrackNumSends(tr, 0) - 1 do
    local d = R.GetTrackSendInfo_Value(tr, 0, s, "P_DESTTRACK")
    t.sends[#t.sends + 1] = string.format("%s src=%d dst=%d mode=%d vol=%.3f mute=%d", R.GetTrackGUID(d), R.GetTrackSendInfo_Value(tr, 0, s, "I_SRCCHAN"),
      R.GetTrackSendInfo_Value(tr, 0, s, "I_DSTCHAN"), R.GetTrackSendInfo_Value(tr, 0, s, "I_SENDMODE"), R.GetTrackSendInfo_Value(tr, 0, s, "D_VOL"), R.GetTrackSendInfo_Value(tr, 0, s, "B_MUTE"))
  end
  for k = 0, 5 do local lo = R.TrackFX_GetCount(tr) > 0 and R.TrackFX_GetPinMappings(tr, 0, 1, k) or 0; t["pin" .. k] = lo end
  return t
end
local function snap_all() local m = {}; for i = 0, R.CountTracks(0) - 1 do local tr = R.GetTrack(0, i); m[R.GetTrackGUID(tr)] = snap_track(tr) end; return m end
local function diff(a, b)
  local out = {}
  for guid, ta in pairs(a) do
    local tb = b[guid]
    if not tb then out[#out + 1] = guid .. " DELETED"
    else
      for k, v in pairs(ta) do
        if k == "sends" then
          -- compare as multisets (REAPER may list sends in destination-track order, so order is not meaningful)
          local cnt = {}
          for _, x in ipairs(ta.sends) do cnt[x] = (cnt[x] or 0) + 1 end
          for _, x in ipairs(tb.sends) do cnt[x] = (cnt[x] or 0) - 1 end
          for x, c in pairs(cnt) do
            if c > 0 then out[#out + 1] = ta.name .. ": send REMOVED/CHANGED " .. x elseif c < 0 then out[#out + 1] = ta.name .. ": send added " .. x end
          end
        elseif tb[k] ~= v then out[#out + 1] = string.format("%s: %s %s -> %s", ta.name, k, tostring(v), tostring(tb[k])) end
      end
    end
  end
  table.sort(out); return out
end
function jobs.x05c()
  env_info(); new_project(48000)
  local RS = dofile(R.GetResourcePath() .. "\\Scripts\\SamplerDudu_RoutingSync_v03.lua")
  local function mk(name, depth) local i = R.CountTracks(0); R.InsertTrackAtIndex(i, true); local tr = R.GetTrack(0, i); R.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true); R.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", depth); return tr end
  -- hostile project: nested folders, the kit closes BOTH folders, a user reverb bus with a user send, a hardware send,
  -- a decoy track with the same name as an output, and a track after everything
  local outer = mk("OUTER FOLDER", 1); local inner = mk("INNER FOLDER", 1)
  local kit = mk("Kit", -2); local fx = R.TrackFX_AddByName(kit, BENCH, false, -1)
  set_param(kit, fx, "MultiOut", 1); set_param(kit, fx, "UsedAux", 3 / 16)
  local verb = mk("USER REVERB", 0); local us = R.CreateTrackSend(kit, verb); R.SetTrackSendInfo_Value(kit, 0, us, "D_VOL", 0.3)
  R.CreateTrackSend(kit, nil)   -- hardware send
  mk("Probe Aux 1", 0); mk("LAST USER TRACK", 0)
  local function step(label, track, approve)
    local plan = RS.plan(track); local pv = RS.preview(plan)
    for line in pv:gmatch("[^\n]+") do log(label, "PREVIEW", line) end
    local before = snap_all(); local res = RS.apply(plan, approve); local after = snap_all()
    log(label, "APPLY done=" .. tostring(res.done), "skipped=" .. tostring(res.skipped), "record=" .. tostring(res.record))
    local announced = {}; for _, a in ipairs(plan.actions or {}) do if a.changesExisting and (approve or function(x) return x.kind == "required" end)(a) then announced[#announced + 1] = a.text end end
    for _, d in ipairs(diff(before, after)) do log(label, "CHANGED", d) end
    log(label, "ANNOUNCED_CHANGES " .. #announced, table.concat(announced, " || "))
    return plan
  end
  step("S1-first-run", kit)
  step("S2-rerun-no-change", kit)
  -- user edits an output track and its send, then re-run
  local o1 = R.GetTrack(0, 3); R.GetSetMediaTrackInfo_String(o1, "P_NAME", "MY KICK", true); R.SetMediaTrackInfo_Value(o1, "D_VOL", 0.5)
  R.SetTrackSendInfo_Value(kit, 0, 2, "I_SENDMODE", 0)
  step("S3-after-user-edits", kit)
  -- extra send to the same destination + user pin remap on output pin 3
  R.CreateTrackSend(kit, o1); R.TrackFX_SetPinMappings(kit, fx, 1, 2, 1 << 10, 0)
  step("S4-extra-send-and-pin-remap", kit)
  -- delete one created output track
  local victim; for i = 0, R.CountTracks(0) - 1 do local tr = R.GetTrack(0, i); local _, n = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false); if n == "Probe Aux 2" then victim = tr end end
  if victim then R.DeleteTrack(victim) end
  step("S5-output-track-deleted", kit)
  -- duplicate an output track (copies its tag) and duplicate the instrument track (copies the plugin instance id)
  R.SetOnlyTrackSelected(o1); R.Main_OnCommand(40062, 0)          -- Track: Duplicate tracks
  step("S6-duplicated-output-track", kit)
  R.SetOnlyTrackSelected(kit); R.Main_OnCommand(40062, 0)
  local dup = R.GetSelectedTrack(0, 0)
  log("S7 duplicate instrument", "guid=" .. R.GetTrackGUID(dup), "original=" .. R.GetTrackGUID(kit))
  step("S7-duplicated-instrument", dup)
  step("S8-original-after-duplicate", kit)
  -- reduce outputs and accept the optional "(unused)" labels this time
  set_param(kit, fx, "UsedAux", 1 / 16)
  step("S9-fewer-outputs-labels-approved", kit, function(a) return true end)
  local n0 = R.CountTracks(0); R.Main_OnCommand(ACT.UNDO, 0); log("UNDO tracks " .. n0 .. " -> " .. R.CountTracks(0))
  for i = 0, R.CountTracks(0) - 1 do local tr = R.GetTrack(0, i); local t = snap_track(tr); log("FINAL", i, t.name, "depth=" .. t.depth, "nch=" .. t.nch, "sends=" .. #t.sends, "hw=" .. t.hw) end
end

-- production re-test variants: make with the JUCE 9 build; check the JUCE 9 project AND the JUCE 7 project from run 1
function jobs.x02_make_prod() X02NAME = "x02_project_prod.rpp"; jobs.x02_make() end
function jobs.x02_check_both() X02NAME = "x02_project_prod.rpp"; jobs.x02_check(); X02NAME = "x02_project.rpp"; jobs.x02_check() end

function jobs.none() log("no job") end

co = coroutine.create(function()
  local list = job:match("^suite:(.+)$")
  if list then
    for name in list:gmatch("[^,]+") do
      logf:write("SUITE -> " .. name .. "\n"); logf:flush(); local main = logf
      logf = io.open(LOGDIR .. "\\reaper_" .. name .. ".log", "a"); log("START job=" .. name .. " (suite)")
      local ok, err = pcall(jobs[name] or jobs.none); if not ok then log("ERROR", err) end
      log("JOB DONE", name); R.Main_SaveProjectEx(0, PROJ .. "\\_last_" .. name .. ".rpp", 0); logf:close(); logf = main
      R.Main_openProject("noprompt:" .. EMPTY)
    end
  else
    local ok, err = pcall(jobs[job] or jobs.none); if not ok then log("ERROR", err) end
  end
  finish()
end)
local function step() if coroutine.status(co) ~= "dead" then local ok, err = coroutine.resume(co); if not ok then log("COROUTINE ERROR", err); finish() return end R.defer(step) end end
log("START job=" .. job); step()
