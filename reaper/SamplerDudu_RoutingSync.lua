-- Sampler Dudu – REAPER companion script 1.0 (spec 13 §9, WS-D). Optional: the plugin works fully without it.
--
-- What it does: for each Sampler Dudu instance, creates one track per plugin output in use (named and coloured after the
-- pad or bus feeding it) with a send from the instrument, inside the instrument's folder, and verifies existing ones.
--
-- Two phases:  plan (reads only) -> preview (every action marked [NEW] or [CHANGES EXISTING]) -> apply (approved
-- actions only, ONE undo step). Run it again at any time: it is idempotent and only reports what it finds.
--
-- Never modified unless listed as [CHANGES EXISTING] and approved: existing tracks, sends (user and hardware), FX,
-- volume, pan, names, colours, automation, pin mappings, folder structure. User changes are reported, never undone.
-- Matching is by tag ("instance | instrument-track GUID | channel" in track ext data), never by name. A copied
-- instrument track (same plugin instance id, new track) is a new instance and never adopts the original's outputs.
-- The result is a time-stamped verification record in project ext state – never a permanent "confirmed" (the plugin
-- keeps showing "DAW routing: unknown").
--
-- Install: Actions > Show action list > New action > Load ReaScript..., pick this file. Select instrument tracks (or
-- none = every track with Sampler Dudu) and run it.
local M = { VERSION = "1.0" }
local R = reaper
local TAG, ITAG = "P_EXT:SamplerDudu_out", "P_EXT:SamplerDudu_inst"

function M.setApi(api) R = api end   -- tests inject a mock REAPER API

-- ------------------------------------------------------------------------------------------------ helpers
local B64 = {}
do local s = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'; for i = 1, 64 do B64[s:byte(i)] = i - 1 end end
function M.b64decode(data)
  local out, n, acc, bits = {}, 0, 0, 0
  for i = 1, #data do
    local v = B64[data:byte(i)]
    if v then
      acc = (acc << 6) | v; bits = bits + 6
      if bits >= 8 then bits = bits - 8; n = n + 1; out[n] = string.char((acc >> bits) & 0xff) end
    end
  end
  return table.concat(out)
end

-- minimal JSON parser (objects, arrays, strings with escapes, numbers, true/false/null)
function M.json(s)
  local pos = 1
  local function ws() pos = s:find("[^ \t\r\n]", pos) or #s + 1 end
  local val
  local function str()
    local out, i = {}, pos + 1
    while true do
      local c = s:sub(i, i)
      if c == "" then error("unterminated string") end
      if c == '"' then pos = i + 1; return table.concat(out) end
      if c == "\\" then
        local e = s:sub(i + 1, i + 1)
        local map = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }
        if map[e] then out[#out + 1] = map[e]; i = i + 2
        elseif e == "u" then
          local cp = tonumber(s:sub(i + 2, i + 5), 16) or 63; i = i + 6
          if cp >= 0xD800 and cp <= 0xDBFF and s:sub(i, i + 1) == "\\u" then
            local lo = tonumber(s:sub(i + 2, i + 5), 16) or 0; cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); i = i + 6
          end
          out[#out + 1] = utf8.char(cp)
        else error("bad escape") end
      else out[#out + 1] = c; i = i + 1 end
    end
  end
  function val()
    ws()
    local c = s:sub(pos, pos)
    if c == "{" then
      local o = {}; pos = pos + 1; ws()
      if s:sub(pos, pos) == "}" then pos = pos + 1; return o end
      while true do
        ws(); if s:sub(pos, pos) ~= '"' then error("key expected") end
        local k = str(); ws(); if s:sub(pos, pos) ~= ":" then error(": expected") end; pos = pos + 1
        o[k] = val(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == "}" then return o elseif d ~= "," then error(", or } expected") end
      end
    elseif c == "[" then
      local a = {}; pos = pos + 1; ws()
      if s:sub(pos, pos) == "]" then pos = pos + 1; return a end
      while true do
        a[#a + 1] = val(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == "]" then return a elseif d ~= "," then error(", or ] expected") end
      end
    elseif c == '"' then return str()
    elseif s:sub(pos, pos + 3) == "true" then pos = pos + 4; return true
    elseif s:sub(pos, pos + 4) == "false" then pos = pos + 5; return false
    elseif s:sub(pos, pos + 3) == "null" then pos = pos + 4; return nil
    else
      local num = s:match("^-?%d+%.?%d*[eE]?[-+]?%d*", pos); if not num or num == "" then error("value expected at " .. pos) end
      pos = pos + #num; return tonumber(num)
    end
  end
  local ok, res = pcall(val)
  if not ok then return nil, res end
  return res
end

local function isDudu(name) return name:find("Sampler Dudu", 1, true) ~= nil end
local function duduFx(track)
  local t = {}
  for fx = 0, R.TrackFX_GetCount(track) - 1 do local _, n = R.TrackFX_GetFXName(track, fx, ""); if isDudu(n) then t[#t + 1] = fx end end
  return t
end
function M.manifest(track, fx)
  local ok, chunk = R.TrackFX_GetNamedConfigParm(track, fx, "vst_chunk"); if not ok or not chunk or chunk == "" then return nil, "plugin state not readable" end
  local raw = M.b64decode(chunk)
  local js = raw:match("DUDU%-ROUTING%-V1(.-)DUDU%-END"); if not js then return nil, "no routing manifest in the plugin state (plugin too old?)" end
  local m, err = M.json(js); if type(m) ~= "table" then return nil, "routing manifest unreadable: " .. tostring(err) end
  if type(m.instance) ~= "string" or m.instance == "" or type(m.outs) ~= "table" then return nil, "routing manifest incomplete" end
  local outs = {}
  for _, o in ipairs(m.outs) do
    local ch = math.tointeger(o.ch)
    if ch and ch >= 3 and ch <= 33 and ch % 2 == 1 then outs[#outs + 1] = { ch = ch, name = tostring(o.name or ("Dudu out " .. ch)), color = tostring(o.color or "#808080") } end
  end
  table.sort(outs, function(a, b) return a.ch < b.ch end)
  return { instance = m.instance, outs = outs }
end
local function idx_of(tr) return math.floor(R.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER")) - 1 end
local function name_of(tr) local _, n = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false); return n ~= "" and n or ("track " .. idx_of(tr) + 1) end
local function hexcol(h)
  local r, g, b = tonumber(h:sub(2, 3), 16), tonumber(h:sub(4, 5), 16), tonumber(h:sub(6, 7), 16)
  if not (r and g and b) then r, g, b = 128, 128, 128 end
  return R.ColorToNative(r, g, b) | 0x1000000
end
local function sends_to(src, dst)
  local t = {}
  for s = 0, R.GetTrackNumSends(src, 0) - 1 do if R.GetTrackSendInfo_Value(src, 0, s, "P_DESTTRACK") == dst then t[#t + 1] = s end end
  return t
end

-- ------------------------------------------------------------------------------------------------ plan
-- One plan per Sampler Dudu instance (track + fx). Reads only.
function M.plan(track, fx)
  local p = { actions = {}, findings = {}, track = track }
  local m, err = M.manifest(track, fx); if not m then p.error = err; return p end
  local guid = R.GetTrackGUID(track); p.instance, p.guid, p.outs = m.instance, guid, m.outs
  local key = m.instance .. "|" .. guid
  local function act(kind, changesExisting, text, fn) p.actions[#p.actions + 1] = { kind = kind, changesExisting = changesExisting, text = text, fn = fn } end
  local function find(text) p.findings[#p.findings + 1] = text end

  local others = duduFx(track)
  if #others > 1 then find(string.format("%d Sampler Dudu instances on this track share its channels: their outputs mix on the same channels. Put each instance on its own track.", #others)) end

  -- instrument track identity: duplicate / copied instrument detection
  local _, itag = R.GetSetMediaTrackInfo_String(track, ITAG, "", false)
  if itag ~= "" and itag ~= key then
    if itag:match("^(.-)|") == m.instance then find("This instrument track is a copy of another Sampler Dudu track (same plugin instance, different track): it gets its own outputs; the original's outputs are not adopted.")
    else find("The instrument tag belonged to another instance (" .. itag .. "); it will be re-tagged.") end
  end
  if itag ~= key then act("required", itag ~= "", "Tag the instrument track (" .. name_of(track) .. ") as " .. key, function() R.GetSetMediaTrackInfo_String(track, ITAG, key, true) end) end

  -- channel count: only ever increased, only as far as needed
  local need = 2; for _, o in ipairs(m.outs) do need = math.max(need, o.ch + 1) end
  local nch = R.GetMediaTrackInfo_Value(track, "I_NCHAN")
  if nch < need then act("required", true, string.format("Instrument track channels %d -> %d (needed for the outputs in use)", nch, need),
    function() R.SetMediaTrackInfo_Value(track, "I_NCHAN", need) end) end
  -- parent send must carry only the main pair once aux outputs exist, or aux audio is heard twice
  local mainNch = R.GetMediaTrackInfo_Value(track, "C_MAINSEND_NCH")   -- 0 = all channels
  if #m.outs > 0 and (mainNch == 0 or mainNch > 2) and R.GetMediaTrackInfo_Value(track, "B_MAINSEND") == 1 then
    act("required", true, string.format("Instrument parent send: channels %s -> 1-2 only (otherwise the outputs are heard twice)", mainNch == 0 and "all" or tostring(mainNch)),
      function() R.SetMediaTrackInfo_Value(track, "C_MAINSEND_NCH", 2) end)
  end
  -- user pin remaps: report only
  for k = 0, math.floor(need / 2) - 1 do
    local lo = R.TrackFX_GetPinMappings(track, fx, 1, 2 * k)
    if lo ~= nil and lo ~= (1 << (2 * k)) then find(string.format("Plugin output pin %d is mapped to track channel mask 0x%x (default 0x%x): a user remap, left as is; outputs may not land where the tracks expect.", 2 * k + 1, lo, 1 << (2 * k))) end
  end

  -- managed tracks of THIS instance + track; duplicates
  local existing, dups = {}, {}
  for i = 0, R.CountTracks(0) - 1 do
    local tr = R.GetTrack(0, i); local _, tag = R.GetSetMediaTrackInfo_String(tr, TAG, "", false)
    local k, ch = tag:match("^(.-|.-)|(%d+)$")
    if k == key then ch = tonumber(ch); if existing[ch] then dups[ch] = (dups[ch] or 1) + 1 else existing[ch] = tr end end
  end
  for ch, n in pairs(dups) do find(string.format("Output ch %d has %d tagged tracks (a duplicated output track?) – the first is used, the others are left alone.", ch, n)) end

  local anchor = track; for _, t in pairs(existing) do if idx_of(t) > idx_of(anchor) then anchor = t end end
  p.verify = { ok = 0, mismatch = 0, created = 0, unused = 0, missing = 0 }
  local pending = {}
  for _, o in ipairs(m.outs) do
    local tr = existing[o.ch]
    if not tr then pending[#pending + 1] = o
    else
      local s = sends_to(track, tr)
      if #s == 0 then p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d-%d: track \"%s\" exists but has no send from the instrument (removed by you?) – not recreated.", o.ch, o.ch + 1, name_of(tr)))
      else
        local good = false
        for _, si in ipairs(s) do
          if R.GetTrackSendInfo_Value(track, 0, si, "I_SRCCHAN") == o.ch - 1 and R.GetTrackSendInfo_Value(track, 0, si, "I_DSTCHAN") == 0 then good = true end
        end
        if #s > 1 then find(string.format("Output ch %d-%d: %d sends to \"%s\" – left as is.", o.ch, o.ch + 1, #s, name_of(tr))) end
        if good then p.verify.ok = p.verify.ok + 1
        else p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d-%d: the send to \"%s\" uses other channels – left as is.", o.ch, o.ch + 1, name_of(tr))) end
        local si, userFields = s[1], {}
        if R.GetTrackSendInfo_Value(track, 0, si, "I_SENDMODE") ~= 3 then userFields[#userFields + 1] = "mode" end
        if math.abs(R.GetTrackSendInfo_Value(track, 0, si, "D_VOL") - 1) > 1e-6 then userFields[#userFields + 1] = "volume" end
        if R.GetTrackSendInfo_Value(track, 0, si, "B_MUTE") ~= 0 then userFields[#userFields + 1] = "mute" end
        if #userFields > 0 then find(string.format("Output ch %d-%d: send %s changed by you – kept.", o.ch, o.ch + 1, table.concat(userFields, ", "))) end
      end
      local nm = name_of(tr)
      if nm:find(" %(unused%)$") then act("optional", true, "Remove \"(unused)\" from \"" .. nm .. "\" (output in use again)",
        function() R.GetSetMediaTrackInfo_String(tr, "P_NAME", (nm:gsub(" %(unused%)$", "")), true) end) end
      existing[o.ch] = nil
    end
  end
  if #pending > 0 then
    local depth = R.GetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH")
    if depth < 0 then
      act("required", true, string.format("Folder end moves from \"%s\" to the last new output track (keeps the new tracks in the same folder; if not approved they go after the folder)", name_of(anchor)),
        function(state) state.moveFolderEnd = true end)
    end
    for _, o in ipairs(pending) do
      p.verify.missing = p.verify.missing + 1
      act("required", false, string.format("Create track \"%s\" + send from instrument ch %d-%d", o.name, o.ch, o.ch + 1), function(state)
        local at = idx_of(state.anchor) + 1; local d = R.GetMediaTrackInfo_Value(state.anchor, "I_FOLDERDEPTH")
        R.InsertTrackAtIndex(at, true); local tr = R.GetTrack(0, at)
        if d < 0 and state.moveFolderEnd then R.SetMediaTrackInfo_Value(state.anchor, "I_FOLDERDEPTH", 0); R.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", d) end
        R.GetSetMediaTrackInfo_String(tr, TAG, key .. "|" .. o.ch, true)
        R.GetSetMediaTrackInfo_String(tr, "P_NAME", o.name, true); R.SetMediaTrackInfo_Value(tr, "I_CUSTOMCOLOR", hexcol(o.color))
        local s = R.CreateTrackSend(track, tr)
        R.SetTrackSendInfo_Value(track, 0, s, "I_SRCCHAN", o.ch - 1); R.SetTrackSendInfo_Value(track, 0, s, "I_DSTCHAN", 0)
        R.SetTrackSendInfo_Value(track, 0, s, "I_SENDMODE", 3); R.SetTrackSendInfo_Value(track, 0, s, "I_MIDIFLAGS", 31)
        state.anchor = tr; state.created = state.created + 1
      end)
    end
  end
  for _, tr in pairs(existing) do
    p.verify.unused = p.verify.unused + 1
    local nm = name_of(tr)
    if not nm:find("%(unused%)") then act("optional", true, "Label \"" .. nm .. "\" as (unused) – nothing in the plugin feeds it now", function()
      R.GetSetMediaTrackInfo_String(tr, "P_NAME", nm .. " (unused)", true) end) end
  end
  p.anchor = anchor
  return p
end

-- every instance on the given tracks (default: selected tracks, or all tracks if none is selected)
function M.planAll(tracks)
  if not tracks then
    tracks = {}
    local n = R.CountSelectedTracks(0)
    if n > 0 then for i = 0, n - 1 do tracks[#tracks + 1] = R.GetSelectedTrack(0, i) end
    else for i = 0, R.CountTracks(0) - 1 do tracks[#tracks + 1] = R.GetTrack(0, i) end end
  end
  local plans = {}
  for _, tr in ipairs(tracks) do
    local fxs = duduFx(tr)
    if #fxs > 0 then plans[#plans + 1] = M.plan(tr, fxs[1]) end   -- one instance per track drives its outputs (others reported)
  end
  return plans
end

function M.preview(p)
  if p.error then return "Cannot sync \"" .. name_of(p.track) .. "\": " .. p.error end
  local L = { string.format("Sampler Dudu \"%s\" (instance %s): %d output%s in use", name_of(p.track), p.instance, #p.outs, #p.outs == 1 and "" or "s") }
  if #p.actions == 0 then L[#L + 1] = "   Nothing to change." end
  for i, a in ipairs(p.actions) do
    L[#L + 1] = string.format("%3d. %s %s%s", i, a.changesExisting and "[CHANGES EXISTING]" or "[NEW]", a.text, a.kind == "optional" and "  (optional, off by default)" or "")
  end
  for _, f in ipairs(p.findings) do L[#L + 1] = "   note: " .. f end
  return table.concat(L, "\n")
end

-- approve(action) -> bool. Default: required actions only.
function M.apply(p, approve)
  if p.error then return { error = p.error } end
  approve = approve or function(a) return a.kind == "required" end
  local state = { anchor = p.anchor, created = 0 }
  local done, skipped = 0, 0
  for _, a in ipairs(p.actions) do if approve(a) then a.fn(state); done = done + 1 else skipped = skipped + 1 end end
  local v = p.verify
  local record = string.format('{"time":"%s","instance":"%s","ok":%d,"mismatches":%d,"created":%d,"unused":%d,"findings":%d,"script":"%s"}',
    os.date("!%Y-%m-%dT%H:%M:%SZ"), p.instance, v.ok, v.mismatch, state.created, v.unused, #p.findings, M.VERSION)
  R.SetProjExtState(0, "SamplerDudu", "verify_" .. p.instance .. "_" .. p.guid, record)
  return { done = done, skipped = skipped, record = record }
end

-- all plans in ONE undo step
function M.applyAll(plans, approve)
  local results = {}
  R.Undo_BeginBlock2(0); R.PreventUIRefresh(1)
  for _, p in ipairs(plans) do results[#results + 1] = M.apply(p, approve) end
  R.PreventUIRefresh(-1); R.TrackList_AdjustWindows(false); R.Undo_EndBlock2(0, "Sampler Dudu: sync output tracks", -1)
  return results
end

function M.main()
  local plans = M.planAll()
  if #plans == 0 then R.ShowMessageBox("No Sampler Dudu found on the selected tracks (or in the project).", "Sampler Dudu routing " .. M.VERSION, 0); return end
  local text, anyRequired, anyOptional = {}, false, false
  for _, p in ipairs(plans) do
    text[#text + 1] = M.preview(p)
    for _, a in ipairs(p.actions) do anyRequired = anyRequired or a.kind == "required"; anyOptional = anyOptional or a.kind == "optional" end
  end
  local body = table.concat(text, "\n\n")
  R.ShowConsoleMsg("\n" .. body .. "\n")
  if not anyRequired and not anyOptional then R.ShowMessageBox(body .. "\n\nEverything matches. Nothing was changed.", "Sampler Dudu routing " .. M.VERSION, 0); return end
  local applyReq = anyRequired and R.ShowMessageBox(body .. "\n\nApply the required actions listed above? (one undo step)", "Sampler Dudu routing " .. M.VERSION, 4) == 6
  local applyOpt = anyOptional and R.ShowMessageBox("Also apply the optional \"(unused)\" label changes?", "Sampler Dudu routing " .. M.VERSION, 4) == 6
  if not applyReq and not applyOpt then return end
  M.applyAll(plans, function(a) return (a.kind == "required" and applyReq) or (a.kind == "optional" and applyOpt) end)
end

if reaper and not SAMPLERDUDU_ROUTING_AS_MODULE then M.main() end
return M
