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
local M = { VERSION = "1.3.2" }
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
-- folder structure from I_FOLDERDEPTH (v1.1, GPT-BETA-14)
local function depth_of(tr) return math.floor(R.GetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH")) end
-- last track of `tr`'s folder subtree (tr itself if it is not a folder parent)
local function subtree_end(tr)
  local i = idx_of(tr); if depth_of(tr) <= 0 then return tr end
  local level = 0
  for j = i, R.CountTracks(0) - 1 do local t = R.GetTrack(0, j); level = level + depth_of(t); if level <= 0 then return t end end
  return R.GetTrack(0, R.CountTracks(0) - 1)
end
local function is_descendant(parent, tr)
  local pi, ti = idx_of(parent), idx_of(tr); if ti <= pi then return false end
  local level = 0
  for j = pi, ti - 1 do level = level + depth_of(R.GetTrack(0, j)); if level <= 0 then return false end end
  return true
end
-- expected output-pin mapping of plugin pin `pin` (0-based): its own track channel; REAPER returns (low32, high32)
-- v1.2 (GPT-V021-01): every modifying call is checked by reading the value back
local function setNum(tr, k, v) local ok = R.SetMediaTrackInfo_Value(tr, k, v); return ok ~= false and R.GetMediaTrackInfo_Value(tr, k) == v end
local function setStr(tr, k, v)
  local ok = R.GetSetMediaTrackInfo_String(tr, k, v, true); local _, back = R.GetSetMediaTrackInfo_String(tr, k, "", false)
  return ok ~= false and back == v
end
local function depthSum() local n = 0; for i = 0, R.CountTracks(0) - 1 do n = n + depth_of(R.GetTrack(0, i)) end; return n end
local function pin_expected(pin) if pin < 32 then return 1 << pin, 0 end; return 0, 1 << (pin - 32) end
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
  local function act(kind, changesExisting, text, fn, prereq) p.actions[#p.actions + 1] = { kind = kind, changesExisting = changesExisting, text = text, fn = fn, prereq = prereq } end
  local function find(text) p.findings[#p.findings + 1] = text end

  local others = duduFx(track)
  if #others > 1 then find(string.format("%d Sampler Dudu instances on this track share its channels: their outputs mix on the same channels. Put each instance on its own track.", #others)) end

  -- instrument track identity: duplicate / copied instrument detection
  local _, itag = R.GetSetMediaTrackInfo_String(track, ITAG, "", false)
  if itag ~= "" and itag ~= key then
    if itag:match("^(.-)|") == m.instance then find("This instrument track is a copy of another Sampler Dudu track (same plugin instance, different track): it gets its own outputs; the original's outputs are not adopted.")
    else find("The instrument tag belonged to another instance (" .. itag .. "); it will be re-tagged.") end
  end
  if itag ~= key then act("required", itag ~= "", "Tag the instrument track (" .. name_of(track) .. ") as " .. key, function()
    if not setStr(track, ITAG, key) then return false, "the instrument track's tag could not be set (a copied track would not be recognised)" end
    return true end) end

  -- channel count: only ever increased, only as far as needed
  local need = 2; for _, o in ipairs(m.outs) do need = math.max(need, o.ch + 1) end
  local nch = R.GetMediaTrackInfo_Value(track, "I_NCHAN")
  if nch < need then act("required", true, string.format("Instrument track channels %d -> %d (needed for the outputs in use)", nch, need),
    function(state)
      if setNum(track, "I_NCHAN", need) then return true end
      state.blocked = string.format("the instrument track's channels could not be raised to %d", need)   -- outputs would carry nothing
      return false, state.blocked
    end, true) end   -- v1.3 (GPT-V022-02): a prerequisite - if it is not approved, no output is created
  -- parent send must carry only the main pair once aux outputs exist, or aux audio is heard twice
  local mainNch = R.GetMediaTrackInfo_Value(track, "C_MAINSEND_NCH")   -- 0 = all channels
  if #m.outs > 0 and (mainNch == 0 or mainNch > 2) and R.GetMediaTrackInfo_Value(track, "B_MAINSEND") == 1 then
    act("required", true, string.format("Instrument parent send: channels %s -> 1-2 only (otherwise the outputs are heard twice)", mainNch == 0 and "all" or tostring(mainNch)),
      function()
        if setNum(track, "C_MAINSEND_NCH", 2) then return true end
        return false, "the instrument's parent send could not be limited to channels 1-2 (outputs may be heard twice)"
      end)
  end
  -- user pin remaps: report only. v1.1 (GPT-BETA-04): BOTH pins of every pair in use, both halves of the channel mask
  p.verify = { ok = 0, mismatch = 0, created = 0, unused = 0, missing = 0, pins = 0, feedback = 0, userModified = 0, duplicates = 0 }
  p.verify.channelsShort = nch < need and 1 or 0
  for pin = 0, need - 1 do
    -- run 4 (real API): REAPER returns the 32-bit masks as SIGNED integers (pin 32 -> -2147483648); compare unsigned
    local lo, hi = R.TrackFX_GetPinMappings(track, fx, 1, pin)
    lo, hi = math.tointeger(lo or 0) & 0xFFFFFFFF, math.tointeger(hi or 0) & 0xFFFFFFFF
    local elo, ehi = pin_expected(pin)
    if lo ~= elo or hi ~= ehi then
      p.verify.pins = p.verify.pins + 1
      find(string.format("Plugin output pin %d is mapped to track channel mask 0x%x (expected 0x%x): a user remap, left as is; that channel may not land where the tracks expect.", pin + 1, (hi << 32) | lo, (ehi << 32) | elo))
    end
  end

  -- managed tracks of THIS instance + track; duplicates
  local existing, dups = {}, {}
  for i = 0, R.CountTracks(0) - 1 do
    local tr = R.GetTrack(0, i); local _, tag = R.GetSetMediaTrackInfo_String(tr, TAG, "", false)
    local k, ch = tag:match("^(.-|.-)|(%d+)$")
    if k == key then ch = tonumber(ch); if existing[ch] then dups[ch] = (dups[ch] or 1) + 1 else existing[ch] = tr end end
  end
  -- v1.3 (GPT-V022-02): a duplicated output track is never verified (it may carry the output a second time)
  for ch, n in pairs(dups) do p.verify.duplicates = p.verify.duplicates + 1; find(string.format("Output ch %d has %d tagged tracks (a duplicated output track?) – left alone, NOT verified: remove the copy or its tag.", ch, n)) end

  -- v1.1 (GPT-BETA-14): output tracks must never be inside the instrument's own folder (their parent send would feed
  -- the instrument's folder again: feedback), and a track that is a folder parent of the instrument receives it twice.
  for ch, t in pairs(existing) do
    if is_descendant(track, t) then
      p.verify.feedback = p.verify.feedback + 1
      find(string.format("Output ch %d-%d: track \"%s\" is inside the instrument's own folder - a send to it would create a feedback loop. Not used; move it out of the folder.", ch, ch + 1, name_of(t)))
      existing[ch] = nil; p.skipCh = p.skipCh or {}; p.skipCh[ch] = true
    elseif is_descendant(t, track) then
      find(string.format("Output ch %d-%d: track \"%s\" is a folder containing the instrument - it hears the instrument twice (parent send + output send). Left as is.", ch, ch + 1, name_of(t)))
    end
  end
  local subEnd = subtree_end(track)            -- new tracks go after the instrument's own folder, never inside it
  local anchor, keep = subEnd, (subEnd ~= track) and -1 or 0
  for _, t in pairs(existing) do if idx_of(t) > idx_of(anchor) then anchor = t; keep = 0 end end
  local pending = {}
  for _, o in ipairs(m.outs) do
    local tr = existing[o.ch]
    if p.skipCh and p.skipCh[o.ch] then p.verify.mismatch = p.verify.mismatch + 1
    elseif not tr then pending[#pending + 1] = o
    else
      local s = sends_to(track, tr)
      if #s == 0 then p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d-%d: track \"%s\" exists but has no send from the instrument (removed by you?) – not recreated.", o.ch, o.ch + 1, name_of(tr)))
      else
        -- v1.2 (GPT-V021-02): "verified" = exactly one send, the right channels, not muted, the mode and MIDI setting
        -- this script makes. Anything else the user changed is KEPT and reported as "changed by you", but the output is
        -- not counted as verified (a muted send carries no audio; a MIDI-enabled send feeds MIDI to the output track).
        local si = s[1]
        local chanOk = R.GetTrackSendInfo_Value(track, 0, si, "I_SRCCHAN") == o.ch - 1 and R.GetTrackSendInfo_Value(track, 0, si, "I_DSTCHAN") == 0
        local user = {}
        if R.GetTrackSendInfo_Value(track, 0, si, "B_MUTE") ~= 0 then user[#user + 1] = "muted" end
        if R.GetTrackSendInfo_Value(track, 0, si, "I_SENDMODE") ~= 3 then user[#user + 1] = "mode" end
        if R.GetTrackSendInfo_Value(track, 0, si, "I_MIDIFLAGS") ~= 31 then user[#user + 1] = "MIDI sent" end
        local volNote = math.abs(R.GetTrackSendInfo_Value(track, 0, si, "D_VOL") - 1) > 1e-6
        if #s > 1 then
          p.verify.mismatch = p.verify.mismatch + 1
          find(string.format("Output ch %d-%d: %d sends to \"%s\" (the output is heard more than once) – left as is, NOT verified.", o.ch, o.ch + 1, #s, name_of(tr)))
        elseif not chanOk then
          p.verify.mismatch = p.verify.mismatch + 1; find(string.format("Output ch %d-%d: the send to \"%s\" uses other channels – left as is.", o.ch, o.ch + 1, name_of(tr)))
        elseif #user > 0 then
          p.verify.userModified = p.verify.userModified + 1
          find(string.format("Output ch %d-%d: send to \"%s\" changed by you (%s) – kept, NOT verified.", o.ch, o.ch + 1, name_of(tr), table.concat(user, ", ")))
        else p.verify.ok = p.verify.ok + 1 end
        if volNote then find(string.format("Output ch %d-%d: send volume changed by you – kept.", o.ch, o.ch + 1)) end
      end
      local nm = name_of(tr)
      if nm:find(" %(unused%)$") then act("optional", true, "Remove \"(unused)\" from \"" .. nm .. "\" (output in use again)",
        function() if setStr(tr, "P_NAME", (nm:gsub(" %(unused%)$", ""))) then return true end; return false, "could not rename \"" .. nm .. "\"" end) end
      existing[o.ch] = nil
    end
  end
  if #pending > 0 then
    local depth = R.GetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH")
    if depth < keep then
      act("required", true, string.format("Folder end moves from \"%s\" to the last new output track (keeps the new tracks in the same folder; if not approved they go after the folder)", name_of(anchor)),
        function(state) state.moveFolderEnd = true end)
    end
    for _, o in ipairs(pending) do
      p.verify.missing = p.verify.missing + 1
      act("required", false, string.format("Create track \"%s\" + send from instrument ch %d-%d", o.name, o.ch, o.ch + 1), function(state)
        -- v1.1 (GPT-BETA-03): every REAPER call is checked and the result read back; a refused step is a failure,
        -- never a "created" output, and nothing is written to a track this run did not create.
        local what = string.format("output ch %d-%d (\"%s\")", o.ch, o.ch + 1, o.name)
        -- v1.2 (GPT-V021-01): checked step by step; a step that fails undoes this output's earlier steps (only things
        -- this run just made: the new track, a folder closure moved onto it, its send) and stops what depends on it
        if state.blocked then return false, what .. ": not attempted - " .. state.blocked end
        local anchor = state.anchor
        local at = idx_of(anchor) + 1; local d = R.GetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH")
        local n0 = R.CountTracks(0)
        R.InsertTrackAtIndex(at, true); local tr = R.GetTrack(0, at)
        local t0 = ""; if tr then local _, t = R.GetSetMediaTrackInfo_String(tr, TAG, "", false); t0 = t or "" end
        if R.CountTracks(0) ~= n0 + 1 or not tr or t0 ~= "" or tr == anchor then
          state.blocked = "REAPER did not insert a track"; return false, what .. ": REAPER did not insert the track"
        end
        local moved = false
        local function rollback(why)
          local okAll = true
          if moved then okAll = setNum(tr, "I_FOLDERDEPTH", 0) and setNum(anchor, "I_FOLDERDEPTH", d) end
          local n1 = R.CountTracks(0); R.DeleteTrack(tr); okAll = okAll and R.CountTracks(0) == n1 - 1
          if not okAll then
            state.blocked = "an earlier step could not be undone"
            return false, what .. ": " .. why .. " - AND it could not be undone: check the folder of \"" .. name_of(anchor) .. "\" and remove the empty new track"
          end
          return false, what .. ": " .. why .. " (undone)"
        end
        if not setStr(tr, TAG, key .. "|" .. o.ch) then state.blocked = "a new track could not be tagged"; return rollback("the new track could not be tagged") end
        if d < state.keep and state.moveFolderEnd then
          if not setNum(anchor, "I_FOLDERDEPTH", state.keep) then
            setNum(anchor, "I_FOLDERDEPTH", d); state.blocked = "the folder end could not be moved"; return rollback("the folder end could not be moved")
          end
          moved = true
          if not setNum(tr, "I_FOLDERDEPTH", d - state.keep) then state.blocked = "the folder end could not be moved"; return rollback("the folder end could not be moved") end
        end
        local s = R.CreateTrackSend(track, tr)
        if s == nil or s < 0 or R.GetTrackNumSends(track, 0) <= s or R.GetTrackSendInfo_Value(track, 0, s, "P_DESTTRACK") ~= tr then
          return rollback("REAPER refused the send")
        end
        for _, kv in ipairs({ { "I_SRCCHAN", o.ch - 1 }, { "I_DSTCHAN", 0 }, { "I_SENDMODE", 3 }, { "I_MIDIFLAGS", 31 } }) do
          local ok = R.SetTrackSendInfo_Value(track, 0, s, kv[1], kv[2])
          if ok == false or R.GetTrackSendInfo_Value(track, 0, s, kv[1]) ~= kv[2] then
            local ns = R.GetTrackNumSends(track, 0); R.RemoveTrackSend(track, 0, s)
            if R.GetTrackNumSends(track, 0) ~= ns - 1 then state.blocked = "an earlier step could not be undone"; return false, what .. ": the send's " .. kv[1] .. " could not be set and the send could not be removed - check the sends of \"" .. name_of(track) .. "\"" end
            return rollback("the send's " .. kv[1] .. " could not be set")
          end
        end
        state.anchor = tr; state.keep = 0
        -- name and colour: cosmetic, the routing is complete; a refusal is still reported (and the output not verified)
        local cosmetic = {}
        if not setStr(tr, "P_NAME", o.name) then cosmetic[#cosmetic + 1] = "name" end
        if not setNum(tr, "I_CUSTOMCOLOR", hexcol(o.color)) then cosmetic[#cosmetic + 1] = "colour" end
        if #cosmetic > 0 then return false, what .. ": created and routed, but its " .. table.concat(cosmetic, " and ") .. " could not be set" end
        return true
      end)
    end
  end
  for _, tr in pairs(existing) do
    p.verify.unused = p.verify.unused + 1
    local nm = name_of(tr)
    if not nm:find("%(unused%)") then act("optional", true, "Label \"" .. nm .. "\" as (unused) – nothing in the plugin feeds it now", function()
      if setStr(tr, "P_NAME", nm .. " (unused)") then return true end; return false, "could not rename \"" .. nm .. "\"" end) end
  end
  p.anchor, p.keep = anchor, keep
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

-- v1.3 (GPT-V022-02): final read-only inspection of the actual configuration of one instrument track. Returns the
-- counts and whether every output in use is verified. It only reads (it builds a fresh plan and never runs its actions).
function M.inspect(track)
  local fxs = duduFx(track)
  if #fxs == 0 then return { ok = 0, mismatch = 0, userModified = 0, pins = 0, feedback = 0, unused = 0, findings = 1, open = { "no Sampler Dudu on the track" } }, false end
  local q = M.plan(track, fxs[1])
  if q.error then return { ok = 0, mismatch = 0, userModified = 0, pins = 0, feedback = 0, unused = 0, findings = 1, open = { q.error } }, false end
  local v = q.verify; local open = {}
  for _, a in ipairs(q.actions) do if a.kind == "required" then open[#open + 1] = a.text end end
  local good = #open == 0 and v.missing == 0 and v.mismatch == 0 and v.userModified == 0 and v.pins == 0 and v.feedback == 0
    and v.duplicates == 0 and v.channelsShort == 0 and v.ok == #q.outs
  return { ok = v.ok, mismatch = v.mismatch + v.duplicates, userModified = v.userModified, pins = v.pins, feedback = v.feedback,
           unused = v.unused, findings = #q.findings, open = open }, good
end

-- approve(action) -> bool. Default: required actions only.
function M.apply(p, approve)
  if p.error then return { error = p.error } end
  approve = approve or function(a) return a.kind == "required" end
  local state = { anchor = p.anchor, keep = p.keep or 0, created = 0 }
  local depth0 = depthSum()
  local done, skipped, failures, createSkipped = 0, 0, {}, 0
  for _, a in ipairs(p.actions) do
    if approve(a) then
      local ok, why = a.fn(state)
      if ok == false then failures[#failures + 1] = why or a.text
      else done = done + 1; if a.text:find("^Create track") then state.created = state.created + 1 end end
    else
      skipped = skipped + 1; if a.text:find("^Create track") then createSkipped = createSkipped + 1 end
      if a.prereq then state.blocked = state.blocked or ("not approved: " .. a.text) end
    end
  end
  if depthSum() ~= depth0 then failures[#failures + 1] = string.format("the folder structure changed unexpectedly (folder depth total %d -> %d): check the folders around \"%s\"", depth0, depthSum(), name_of(p.track)) end
  -- v1.3 (GPT-V022-02): verification is a final READ-ONLY inspection of what is actually in the project now (the same
  -- reading the plan does: tags, channels, parent send, pins, folders, every send's channels/mode/MIDI/mute, duplicates),
  -- never derived from what this run intended to do. It changes nothing.
  local v, inspected = M.inspect(p.track)
  local verified = inspected and #failures == 0
  local function makeRecord()
    return string.format('{"time":"%s","instance":"%s","verified":%s,"ok":%d,"mismatches":%d,"userModified":%d,"pinRemaps":%d,"feedback":%d,"created":%d,"failed":%d,"notCreated":%d,"unused":%d,"findings":%d,"script":"%s"}',
      os.date("!%Y-%m-%dT%H:%M:%SZ"), p.instance, verified and "true" or "false", v.ok, v.mismatch, v.userModified, v.pins, v.feedback, state.created, #failures, createSkipped, v.unused, v.findings, M.VERSION)
  end
  local record = makeRecord()
  -- GPT-V021-01: the record write is checked too (read back); if it cannot be stored, the run is not verified and says so
  local key = "verify_" .. p.instance .. "_" .. p.guid
  local wrote = R.SetProjExtState(0, "SamplerDudu", key, record)
  local _, back = R.GetProjExtState(0, "SamplerDudu", key)
  if wrote == 0 or back ~= record then
    failures[#failures + 1] = "the verification record could not be stored in the project (the next run cannot compare with it)"
    verified = false; record = makeRecord()
  end
  return { done = done, skipped = skipped, record = record, verified = verified, failed = #failures, failures = failures, created = state.created, open = v.open }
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
  local T = "Sampler Dudu routing " .. M.VERSION
  -- v1.3 (GPT-V022-01): every message about the result comes from the result itself (the final read-only inspection and
  -- the stored record), also when nothing is changed or the user declines
  local function report(res, intro)
    local L, allOk = {}, true
    for i, r in ipairs(res) do
      if r.error then allOk = false; L[#L + 1] = "Not synced: " .. r.error
      else
        allOk = allOk and r.verified
        L[#L + 1] = string.format("\"%s\": %d output track%s created, %d failed - routing %s", name_of(plans[i].track), r.created, r.created == 1 and "" or "s", r.failed, r.verified and "verified" or "NOT verified")
        for _, f in ipairs(r.failures) do L[#L + 1] = "   FAILED: " .. f end
        for _, o in ipairs(r.open or {}) do L[#L + 1] = "   still to do: " .. o end
      end
    end
    local tail = allOk and "\n\nEverything matches." or "\n\nRouting NOT verified (see above and the notes). Run the script again after fixing the problems; it never deletes or overwrites your routing."
    R.ShowMessageBox((intro and (intro .. "\n\n") or "") .. table.concat(L, "\n") .. tail, T, 0)
  end
  if not anyRequired and not anyOptional then
    report(M.applyAll(plans, function() return false end), body .. "\n\nNothing to change.")
    return
  end
  local applyReq = anyRequired and R.ShowMessageBox(body .. "\n\nApply the required actions listed above? (one undo step)", T, 4) == 6
  local applyOpt = anyOptional and R.ShowMessageBox("Also apply the optional \"(unused)\" label changes?", T, 4) == 6
  if not applyReq and not applyOpt then report(M.applyAll(plans, function() return false end), "Nothing was changed."); return end
  report(M.applyAll(plans, function(a) return (a.kind == "required" and applyReq) or (a.kind == "optional" and applyOpt) end))
end

if reaper and not SAMPLERDUDU_ROUTING_AS_MODULE then M.main() end
return M
