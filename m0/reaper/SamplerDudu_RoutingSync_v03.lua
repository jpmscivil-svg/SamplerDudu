-- Sampler Dudu – REAPER routing sync – PROTOTYPE v0.3 (GPT-M0-02 / GPT-M0-03). Not product code.
-- Two phases:  local plan = M.plan(track)   -- reads only; returns actions + findings (nothing changes)
--              M.preview(plan) -> text       -- what would change, each action marked [NEW] or [CHANGES EXISTING]
--              M.apply(plan, approve)        -- runs only approved actions, in ONE undo block; approve(action) -> bool
-- Rules:
--   * Output tracks/sends are matched by tag "instance|instrumentTrackGUID|channel" (P_EXT), never by name.
--   * A duplicated/copied instrument (same plugin instance id, different track GUID) is a NEW instance: it never adopts
--     the original's outputs.
--   * Existing tracks, sends (including hardware and user sends), FX, volume, pan, names, colours, automation and pin
--     mappings are never modified, except by actions explicitly listed as [CHANGES EXISTING] and approved.
--   * The "(unused)" label is an optional action, off by default.
--   * The result is a time-stamped VERIFICATION record (ok / mismatches / unknown), never a permanent "confirmed".
--     It is stored in project ext state; there is no verified channel back into the plugin yet (GPT-M0-03).
local R = reaper
local M = {}
local TAG, ITAG = "P_EXT:SamplerDudu_out", "P_EXT:SamplerDudu_inst"

local b64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
local function b64decode(data)
  data = data:gsub('[^' .. b64 .. '=]', '')
  return (data:gsub('.', function(x)
    if x == '=' then return '' end
    local r, f = '', (b64:find(x) - 1)
    for i = 6, 1, -1 do r = r .. (f % 2 ^ i - f % 2 ^ (i - 1) > 0 and '1' or '0') end
    return r
  end):gsub('%d%d%d?%d?%d?%d?%d?%d?', function(x)
    if #x ~= 8 then return '' end
    local c = 0
    for i = 1, 8 do c = c + (x:sub(i, i) == '1' and 2 ^ (8 - i) or 0) end
    return string.char(c)
  end))
end
local function find_dudu(track)
  for fx = 0, R.TrackFX_GetCount(track) - 1 do local _, n = R.TrackFX_GetFXName(track, fx, "")
    if n:find("DuduProbe") or n:find("Sampler Dudu") then return fx end end
end
local function manifest(track, fx)
  local ok, chunk = R.TrackFX_GetNamedConfigParm(track, fx, "vst_chunk"); if not ok then return nil, "vst_chunk not readable" end
  local raw = b64decode(chunk); local json = raw:match("DUDU%-ROUTING%-V1(.-)DUDU%-END")
  if not json then return nil, "no routing manifest in plugin state" end
  local m = { instance = json:match('"instance":"(.-)"'), outs = {} }
  for ch, nm, col in json:gmatch('{"ch":(%d+),"name":"(.-)","color":"(.-)"}') do m.outs[#m.outs + 1] = { ch = tonumber(ch), name = nm, color = col } end
  return m
end
local function idx_of(tr) return math.floor(R.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER")) - 1 end
local function name_of(tr) local _, n = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false); return n ~= "" and n or ("track " .. idx_of(tr) + 1) end
local function guid_of(tr) return R.GetTrackGUID(tr) end
local function hexcol(h) return R.ColorToNative(tonumber(h:sub(2, 3), 16), tonumber(h:sub(4, 5), 16), tonumber(h:sub(6, 7), 16)) | 0x1000000 end
local function sends_to(src, dst)
  local t = {}
  for s = 0, R.GetTrackNumSends(src, 0) - 1 do if R.GetTrackSendInfo_Value(src, 0, s, "P_DESTTRACK") == dst then t[#t + 1] = s end end
  return t
end

function M.plan(track)
  local p = { actions = {}, findings = {}, track = track }
  local fx = find_dudu(track); if not fx then p.error = "no Sampler Dudu on this track"; return p end
  local m, err = manifest(track, fx); if not m then p.error = err; return p end
  local guid = guid_of(track); p.instance, p.guid, p.outs = m.instance, guid, m.outs
  local key = m.instance .. "|" .. guid
  local function act(kind, changesExisting, text, fn) p.actions[#p.actions + 1] = { kind = kind, changesExisting = changesExisting, text = text, fn = fn } end
  local function find(text) p.findings[#p.findings + 1] = text end

  -- instrument track identity: duplicate / copied instrument detection
  local _, itag = R.GetSetMediaTrackInfo_String(track, ITAG, "", false)
  if itag ~= "" and itag ~= key then
    if itag:match("^(.-)|") == m.instance then find("This instrument track is a copy of another Sampler Dudu track (same plugin instance, different track): it gets its own outputs; the original's outputs are not adopted.")
    else find("Instrument tag belongs to another instance (" .. itag .. "); it will be re-tagged.") end
  end
  if itag ~= key then act("required", itag ~= "", "Tag the instrument track as " .. key, function() R.GetSetMediaTrackInfo_String(track, ITAG, key, true) end) end

  -- channel count: only ever increased, and only as far as needed
  local need = 2; for _, o in ipairs(m.outs) do need = math.max(need, o.ch + 1) end; if need % 2 == 1 then need = need + 1 end
  local nch = R.GetMediaTrackInfo_Value(track, "I_NCHAN")
  if nch < need then act("required", true, string.format("Instrument track channels %d -> %d (needed for the outputs in use)", nch, need),
    function() R.SetMediaTrackInfo_Value(track, "I_NCHAN", need) end) end
  -- parent/master send must carry only the main pair once aux channels exist, or the aux audio is heard twice
  local mainNch = R.GetMediaTrackInfo_Value(track, "C_MAINSEND_NCH")   -- 0 = all channels
  if #m.outs > 0 and (mainNch == 0 or mainNch > 2) and R.GetMediaTrackInfo_Value(track, "B_MAINSEND") == 1 then
    act("required", true, string.format("Instrument parent send: channels %s -> 1-2 only (otherwise outputs are heard twice)", mainNch == 0 and "all" or tostring(mainNch)),
      function() R.SetMediaTrackInfo_Value(track, "C_MAINSEND_NCH", 2) end)
  end
  -- pin mappings changed by the user? (report only)
  for k = 0, math.floor(need / 2) - 1 do
    local lo = R.TrackFX_GetPinMappings(track, fx, 1, 2 * k)
    if lo ~= nil and lo ~= (1 << (2 * k)) then find(string.format("Plugin output pin %d is mapped to track channel mask 0x%x (default 0x%x): user remap, left as is; outputs may not land where the tracks expect.", 2 * k + 1, lo, 1 << (2 * k))) end
  end

  -- existing managed tracks for THIS instance+track; detect duplicates
  local existing, dups = {}, {}
  for i = 0, R.CountTracks(0) - 1 do local tr = R.GetTrack(0, i); local _, tag = R.GetSetMediaTrackInfo_String(tr, TAG, "", false)
    local k, ch = tag:match("^(.-|.-)|(%d+)$")
    if k == key then ch = tonumber(ch); if existing[ch] then dups[ch] = (dups[ch] or 1) + 1 else existing[ch] = tr end end
  end
  for ch, n in pairs(dups) do find(string.format("Output ch %d has %d tagged tracks (a duplicated output track?) – the first is used, the others are left alone.", ch, n)) end

  -- anchor for new tracks: after the instrument or its last managed output
  local anchor = track; for _, t in pairs(existing) do if idx_of(t) > idx_of(anchor) then anchor = t end end
  p.verify = { ok = 0, mismatch = 0, created = 0, unused = 0 }
  local pending = {}
  for _, o in ipairs(m.outs) do
    local tr = existing[o.ch]
    if not tr then pending[#pending + 1] = o
    else
      local s = sends_to(track, tr)
      if #s == 0 then p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d: track \"%s\" exists but has no send from the instrument (removed by the user?) – not recreated.", o.ch, name_of(tr)))
      else
        local good = false
        for _, si in ipairs(s) do
          if R.GetTrackSendInfo_Value(track, 0, si, "I_SRCCHAN") == o.ch - 1 and R.GetTrackSendInfo_Value(track, 0, si, "I_DSTCHAN") == 0 then good = true end
        end
        if #s > 1 then find(string.format("Output ch %d: %d sends to \"%s\" – left as is.", o.ch, #s, name_of(tr))) end
        if good then p.verify.ok = p.verify.ok + 1
        else p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d: send to \"%s\" uses different channels – left as is.", o.ch, name_of(tr))) end
        local si = s[1]
        local userFields = {}
        if R.GetTrackSendInfo_Value(track, 0, si, "I_SENDMODE") ~= 3 then userFields[#userFields + 1] = "mode" end
        if math.abs(R.GetTrackSendInfo_Value(track, 0, si, "D_VOL") - 1) > 1e-6 then userFields[#userFields + 1] = "volume" end
        if R.GetTrackSendInfo_Value(track, 0, si, "B_MUTE") ~= 0 then userFields[#userFields + 1] = "mute" end
        if #userFields > 0 then find(string.format("Output ch %d: send %s changed by the user – kept.", o.ch, table.concat(userFields, ", "))) end
      end
      local nm = name_of(tr)
      if nm:find(" %(unused%)$") then act("optional", true, "Remove \"(unused)\" from \"" .. nm .. "\" (output in use again)",
        function() R.GetSetMediaTrackInfo_String(tr, "P_NAME", (nm:gsub(" %(unused%)$", "")), true) end) end
      existing[o.ch] = nil
    end
  end
  -- creation of missing outputs (new tracks and new sends only)
  if #pending > 0 then
    local depth = R.GetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH")
    if depth < 0 then
      act("required", true, string.format("Folder end moves from \"%s\" to the last new output track (keeps the new tracks inside the same folder; if not approved they go after the folder)", name_of(anchor)),
        function(state) state.moveFolderEnd = true end)
    end
    for _, o in ipairs(pending) do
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
  for ch, tr in pairs(existing) do
    p.verify.unused = p.verify.unused + 1
    local nm = name_of(tr)
    if not nm:find("%(unused%)") then act("optional", true, "Label \"" .. nm .. "\" as (unused) – its output is no longer used", function()
      R.GetSetMediaTrackInfo_String(tr, "P_NAME", nm .. " (unused)", true) end) end
  end
  p.anchor = anchor
  return p
end

function M.preview(p)
  if p.error then return "Cannot sync: " .. p.error end
  local L = { string.format("Sampler Dudu routing – instance %s, %d outputs in use", p.instance, #p.outs) }
  if #p.actions == 0 then L[#L + 1] = "No changes needed." end
  for i, a in ipairs(p.actions) do
    L[#L + 1] = string.format("%2d. %s %s%s", i, a.changesExisting and "[CHANGES EXISTING]" or "[NEW]", a.text, a.kind == "optional" and "  (optional, off by default)" or "")
  end
  for _, f in ipairs(p.findings) do L[#L + 1] = "   note: " .. f end
  return table.concat(L, "\n")
end

-- approve(action) -> true/false. Default: all required actions, no optional ones.
function M.apply(p, approve)
  if p.error then return { error = p.error } end
  approve = approve or function(a) return a.kind == "required" end
  local state = { anchor = p.anchor, created = 0 }
  local done, skipped = 0, 0
  R.Undo_BeginBlock2(0); R.PreventUIRefresh(1)
  for _, a in ipairs(p.actions) do
    if approve(a) then a.fn(state); done = done + 1 else skipped = skipped + 1 end
  end
  local v = p.verify
  local record = string.format('{"time":"%s","instance":"%s","ok":%d,"mismatches":%d,"created":%d,"unused":%d,"findings":%d}',
    os.date("!%Y-%m-%dT%H:%M:%SZ"), p.instance, v.ok, v.mismatch, state.created, v.unused, #p.findings)
  R.SetProjExtState(0, "SamplerDudu", "verify_" .. p.instance .. "_" .. p.guid, record)
  R.PreventUIRefresh(-1); R.TrackList_AdjustWindows(false); R.Undo_EndBlock2(0, "Sampler Dudu: sync output tracks", -1)
  return { done = done, skipped = skipped, record = record }
end

return M
