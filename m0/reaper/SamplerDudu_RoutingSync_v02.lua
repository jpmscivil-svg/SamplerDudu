-- Sampler Dudu – REAPER routing sync – PROTOTYPE v0.2 (experiment X-05b). Returns a function sync(track) -> status string.
-- Changes from v0.1 (after GPT finding 6): never modifies an existing send, track name, colour, volume, pan, FX or automation;
-- only tracks it created (tagged P_EXT) are considered; mismatches are REPORTED, not fixed; folder end is preserved.
local R = reaper
local TAG = "P_EXT:SamplerDudu_out"
local ITAG = "P_EXT:SamplerDudu_inst"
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
  for fx = 0, R.TrackFX_GetCount(track) - 1 do local _, n = R.TrackFX_GetFXName(track, fx, ""); if n:find("DuduProbe") or n:find("Sampler Dudu") then return fx end end
end
local function manifest(track, fx)
  local ok, chunk = R.TrackFX_GetNamedConfigParm(track, fx, "vst_chunk"); if not ok then return nil, "vst_chunk not readable" end
  local raw = b64decode(chunk); local json = raw:match("DUDU%-ROUTING%-V1(.-)DUDU%-END"); if not json then return nil, "no manifest (chunk " .. #raw .. " bytes)" end
  local m = { instance = json:match('"instance":"(.-)"'), outs = {} }
  for ch, nm, col in json:gmatch('{"ch":(%d+),"name":"(.-)","color":"(.-)"}') do m.outs[#m.outs + 1] = { ch = tonumber(ch), name = nm, color = col } end
  return m
end
local function idx_of(tr) return math.floor(R.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER")) - 1 end
local function managed(instance)
  local t = {}
  for i = 0, R.CountTracks(0) - 1 do local tr = R.GetTrack(0, i); local _, tag = R.GetSetMediaTrackInfo_String(tr, TAG, "", false)
    local inst, ch = tag:match("^(.-)|(%d+)$"); if inst == instance then t[tonumber(ch)] = tr end end
  return t
end
local function send_to(src, dst) for s = 0, R.GetTrackNumSends(src, 0) - 1 do if R.GetTrackSendInfo_Value(src, 0, s, "P_DESTTRACK") == dst then return s end end end
local function hexcol(h) return R.ColorToNative(tonumber(h:sub(2, 3), 16), tonumber(h:sub(4, 5), 16), tonumber(h:sub(6, 7), 16)) | 0x1000000 end

return function(track)
  local fx = find_dudu(track); if not fx then return "no Sampler Dudu on track" end
  local m, err = manifest(track, fx); if not m then return "ERROR " .. err end
  local report = {}
  R.Undo_BeginBlock2(0); R.PreventUIRefresh(1)
  local _, itag = R.GetSetMediaTrackInfo_String(track, ITAG, "", false)
  if itag == "" then                                      -- first run only: channel count + parent send of main pair
    if R.GetMediaTrackInfo_Value(track, "I_NCHAN") < 34 then R.SetMediaTrackInfo_Value(track, "I_NCHAN", 34) end
    R.SetMediaTrackInfo_Value(track, "C_MAINSEND_NCH", 2)
    R.GetSetMediaTrackInfo_String(track, ITAG, m.instance, true)
  end
  local existing = managed(m.instance)
  -- anchor = last of (instrument, managed tracks) in track order
  local anchor = track; for _, t in pairs(existing) do if idx_of(t) > idx_of(anchor) then anchor = t end end
  local created, kept, mism = 0, 0, 0
  for _, o in ipairs(m.outs) do
    local tr = existing[o.ch]
    if not tr then
      local at = idx_of(anchor) + 1; local depth = R.GetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH")
      R.InsertTrackAtIndex(at, true); tr = R.GetTrack(0, at)
      if depth < 0 then R.SetMediaTrackInfo_Value(anchor, "I_FOLDERDEPTH", 0); R.SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", depth) end -- keep folder end after us
      R.GetSetMediaTrackInfo_String(tr, TAG, m.instance .. "|" .. o.ch, true)
      R.GetSetMediaTrackInfo_String(tr, "P_NAME", o.name, true); R.SetMediaTrackInfo_Value(tr, "I_CUSTOMCOLOR", hexcol(o.color))
      local s = R.CreateTrackSend(track, tr)
      R.SetTrackSendInfo_Value(track, 0, s, "I_SRCCHAN", o.ch - 1); R.SetTrackSendInfo_Value(track, 0, s, "I_DSTCHAN", 0)
      R.SetTrackSendInfo_Value(track, 0, s, "I_SENDMODE", 3); R.SetTrackSendInfo_Value(track, 0, s, "I_MIDIFLAGS", 31)
      anchor = tr; created = created + 1
    else
      local s = send_to(track, tr)
      if not s then mism = mism + 1; report[#report + 1] = "output " .. o.ch .. ": send missing (not recreated – user may have removed it)"
      elseif R.GetTrackSendInfo_Value(track, 0, s, "I_SRCCHAN") ~= o.ch - 1 then mism = mism + 1; report[#report + 1] = "output " .. o.ch .. ": send source channel differs (left as is)"
      else kept = kept + 1 end
      local _, nm = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
      if nm:find(" %(unused%)$") then R.GetSetMediaTrackInfo_String(tr, "P_NAME", nm:gsub(" %(unused%)$", ""), true) end
    end
    existing[o.ch] = nil
  end
  local unused = 0
  for _, tr in pairs(existing) do local _, nm = R.GetSetMediaTrackInfo_String(tr, "P_NAME", "", false)
    if not nm:find("%(unused%)") then R.GetSetMediaTrackInfo_String(tr, "P_NAME", nm .. " (unused)", true) end; unused = unused + 1 end
  R.SetProjExtState(0, "SamplerDudu", "routing_" .. m.instance, os.date("!%Y-%m-%dT%H:%M:%SZ"))
  R.PreventUIRefresh(-1); R.TrackList_AdjustWindows(false); R.Undo_EndBlock2(0, "Sampler Dudu: sync output tracks", -1)
  return string.format("ok outputs=%d created=%d kept=%d mismatches=%d unused=%d %s", #m.outs, created, kept, mism, unused, table.concat(report, "; "))
end
