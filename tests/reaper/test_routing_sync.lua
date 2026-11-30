-- Offline tests for reaper/SamplerDudu_RoutingSync.lua (WS-D, T-RS01..T-RS10) against a mock of the REAPER API.
-- Plugin states are real: tests/data/reaper/*.chunk are written by the core test kit.reaper_script_fixtures_….
-- usage: lua5.4 tests/reaper/test_routing_sync.lua <repo root>
local root = arg[1] or "."
SAMPLERDUDU_ROUTING_AS_MODULE = true
package.path = root .. "/reaper/?.lua;" .. package.path
local S = require("SamplerDudu_RoutingSync")

local function chunk(name) local f = assert(io.open(root .. "/tests/data/reaper/" .. name .. ".chunk")); local c = f:read("a"); f:close(); return c:gsub("%s+$", "") end

-- ------------------------------------------------------------------------------------------------ mock REAPER
local Mock = {}
function Mock.new()
  local P = { tracks = {}, ext = {}, undoDepth = 0, undoBlocks = 0, selected = {}, nextGuid = 1 }
  local api = {}
  local function trackIndex(tr) for i, t in ipairs(P.tracks) do if t == tr then return i end end end
  function P.addTrack(name, opts)
    opts = opts or {}
    local t = { name = name, ext = {}, guid = string.format("{GUID-%04d}", P.nextGuid), fx = opts.fx or {}, sends = {},
                vals = { I_NCHAN = 2, B_MAINSEND = 1, C_MAINSEND_NCH = 0, I_FOLDERDEPTH = opts.depth or 0, I_CUSTOMCOLOR = 0, D_VOL = 1, D_PAN = 0 } }
    P.nextGuid = P.nextGuid + 1
    P.tracks[#P.tracks + 1] = t
    return t
  end
  api.CountTracks = function() return #P.tracks end
  api.GetTrack = function(_, i) return P.tracks[i + 1] end
  api.CountSelectedTracks = function() return #P.selected end
  api.GetSelectedTrack = function(_, i) return P.selected[i + 1] end
  api.GetTrackGUID = function(t) return t.guid end
  -- v1.2 failure injection: P.refuse["<function>:<key>"] = true makes that REAPER call refuse (returns false, no change)
  P.refuse = {}
  local function refused(fn, k) return P.refuse[fn .. ":" .. tostring(k)] or P.refuse[fn .. ":*"] end
  api.InsertTrackAtIndex = function(i) if P.failInsert or refused("InsertTrackAtIndex", "*") then return end; local t = P.addTrack(""); table.remove(P.tracks); table.insert(P.tracks, i + 1, t) end
  api.DeleteTrack = function(t) assert(P.undoDepth > 0); if refused("DeleteTrack", "*") then return end; local i = trackIndex(t); if i then table.remove(P.tracks, i) end end
  api.GetMediaTrackInfo_Value = function(t, k) if k == "IP_TRACKNUMBER" then return trackIndex(t) end; return t.vals[k] or 0 end
  api.SetMediaTrackInfo_Value = function(t, k, v) assert(P.undoDepth > 0, "change outside an undo block: " .. k)
    if refused("SetMediaTrackInfo_Value", k) or (P.refuseOn and P.refuseOn(t, k, v)) then return false end; t.vals[k] = v; return true end
  api.GetSetMediaTrackInfo_String = function(t, k, v, set)
    if set then assert(P.undoDepth > 0, "change outside an undo block: " .. k); if refused("GetSetMediaTrackInfo_String", k:match("^P_EXT") and "P_EXT" or k) then return false, "" end end
    if k == "P_NAME" then if set then t.name = v end; return true, t.name end
    local key = k:match("^P_EXT:(.+)$"); assert(key, k)
    if set then t.ext[key] = v end
    return true, t.ext[key] or ""
  end
  api.TrackFX_GetCount = function(t) return #t.fx end
  api.TrackFX_GetFXName = function(t, i) return true, t.fx[i + 1].name end
  api.TrackFX_GetNamedConfigParm = function(t, i, k) assert(k == "vst_chunk"); local c = t.fx[i + 1].chunk; return c ~= nil, c end
  -- real API: returns (low32, high32) channel bitmasks of the pin (v0.2.1: the mock now models both halves)
  api.TrackFX_GetPinMappings = function(t, i, isOut, pin)
    local m = t.fx[i + 1].pins; if m and m[pin] then return m[pin][1], m[pin][2] or 0 end
    if pin < 32 then return 1 << pin, 0 end; return 0, 1 << (pin - 32)
  end
  -- strict like the real API (run 4 found a one-argument call the old mock accepted): the category is required
  api.GetTrackNumSends = function(t, cat) assert(cat == 0, "GetTrackNumSends needs category 0"); return #t.sends end
  api.GetTrackSendInfo_Value = function(t, cat, s, k) assert(cat == 0, "send category required"); local x = t.sends[s + 1]; if k == "P_DESTTRACK" then return x.dest end; return x[k] or 0 end
  api.SetTrackSendInfo_Value = function(t, cat, s, k, v) assert(cat == 0, "send category required"); assert(P.undoDepth > 0); local x = t.sends[s + 1]; if x == nil or (P.failSetSend and P.failSetSend[k]) or refused("SetTrackSendInfo_Value", k) then return false end; x[k] = v; return true end
  api.RemoveTrackSend = function(t, cat, s) assert(cat == 0, "send category required"); assert(P.undoDepth > 0); if refused("RemoveTrackSend", "*") then return false end; table.remove(t.sends, s + 1); return true end
  api.CreateTrackSend = function(src, dst) assert(P.undoDepth > 0); if P.failCreateSend or refused("CreateTrackSend", "*") then return -1 end
    src.sends[#src.sends + 1] = { dest = dst, I_SRCCHAN = 0, I_DSTCHAN = 0, I_SENDMODE = 0, I_MIDIFLAGS = 0, D_VOL = 1, B_MUTE = 0 }; return #src.sends - 1 end
  api.ColorToNative = function(r, g, b) return r | (g << 8) | (b << 16) end
  api.Undo_BeginBlock2 = function() P.undoDepth = P.undoDepth + 1 end
  api.Undo_EndBlock2 = function() P.undoDepth = P.undoDepth - 1; P.undoBlocks = P.undoBlocks + 1 end
  api.PreventUIRefresh = function() end
  api.TrackList_AdjustWindows = function() end
  api.GetProjExtState = function(_, sec, k) local v = P.ext[sec .. "/" .. k]; return v and #v or 0, v or "" end
  api.SetProjExtState = function(_, sec, k, v) assert(P.undoDepth > 0); if P.refuse["SetProjExtState:*"] then return 0 end; P.ext[sec .. "/" .. k] = v; return 1 end
  api.ShowConsoleMsg = function() end
  api.ShowMessageBox = function(msg, title, kind) P.lastBox = msg; return P.answer or 6 end
  P.api = api
  -- a full snapshot of everything a user may have set, for "never modified" checks
  function P.snapshot(only)
    local s = {}
    for _, t in ipairs(only or P.tracks) do
      local sends = {}
      for _, x in ipairs(t.sends) do sends[#sends + 1] = string.format("%s:%s:%s:%s:%s:%s:%s", x.dest.guid, x.I_SRCCHAN, x.I_DSTCHAN, x.I_SENDMODE, x.D_VOL, x.B_MUTE, tostring(x.I_MIDIFLAGS)) end
      local ext = {}; for k, v in pairs(t.ext) do ext[#ext + 1] = k .. "=" .. tostring(v) end; table.sort(ext); sends[#sends + 1] = table.concat(ext, ",")
      if t.fx[1] and t.fx[1].pins then for pin, m in pairs(t.fx[1].pins) do sends[#sends + 1] = "pin" .. pin .. "=" .. m[1] .. "/" .. (m[2] or 0) end end
      local vals = {}; for k, v in pairs(t.vals) do vals[#vals + 1] = k .. "=" .. tostring(v) end; table.sort(vals)
      local fx = {}; for _, f in ipairs(t.fx) do fx[#fx + 1] = f.name end
      s[t.guid] = t.name .. "|" .. table.concat(vals, ",") .. "|" .. table.concat(sends, ";") .. "|" .. table.concat(fx, ",")
    end
    return s
  end
  return P
end

-- ------------------------------------------------------------------------------------------------ test runner
local failures, cases = 0, 0
local function check(c, msg) if not c then failures = failures + 1; print("    FAIL " .. (msg or "")); end end
local function test(name, fn)
  cases = cases + 1; print("[ RUN  ] " .. name)
  local before = failures
  local ok, err = pcall(fn)
  if not ok then failures = failures + 1; print("    ERROR " .. tostring(err)) end
  print(string.format("[ %s ] %s", failures == before and " OK " or "FAIL", name))
end
local function setup(chunkName)
  local P = Mock.new(); S.setApi(P.api)
  local folder = P.addTrack("Drums", { depth = 1 })
  local inst = P.addTrack("Dudu Kit", { depth = -1, fx = { { name = "VST3i: Sampler Dudu (Dudu) (34 out)", chunk = chunk(chunkName) } } })
  local after = P.addTrack("Bass")
  return P, inst, folder, after
end
local function names(P) local t = {}; for _, tr in ipairs(P.tracks) do t[#t + 1] = tr.name end; return table.concat(t, " / ") end
local function planOne(P, tr) local ps = S.planAll({ tr }); return ps[1] end
local function countKind(p, kind, existing)
  local n = 0; for _, a in ipairs(p.actions) do if a.kind == kind and (existing == nil or a.changesExisting == existing) then n = n + 1 end end; return n
end

-- ------------------------------------------------------------------------------------------------ tests
test("RS00 manifest from real plugin state (quotes, bus colour, sources)", function()
  local P = Mock.new(); S.setApi(P.api)
  local t = P.addTrack("x", { fx = { { name = "Sampler Dudu", chunk = chunk("kitA") } } })
  local m = assert(S.manifest(t, 0))
  check(m.instance == "inst-A" and #m.outs == 3, "outs " .. #m.outs)
  check(m.outs[1].ch == 3 and m.outs[1].name == "Dudu 2 Kick", m.outs[1].name)
  check(m.outs[2].name == 'Dudu 3 Snare "Top"', m.outs[2].name)
  check(m.outs[3].name == "Dudu 4 Toms" and m.outs[3].color == "#9bc53d")
  local j = S.json('{"a":"\\u00e9\\n","b":[1,2.5,-3],"c":true,"d":null,"e":{}}')
  check(j.a == "é\n" and j.b[2] == 2.5 and j.b[3] == -3 and j.c == true and j.d == nil)
  check(S.json('{"a":') == nil and S.json('{"a":"x}') == nil, "malformed JSON rejected")
end)

test("RS01 fresh project: preview first, apply creates named/coloured output tracks in the folder, one undo step", function()
  local P, inst, folder, after = setup("kitA")
  local before = P.snapshot()
  local p = planOne(P, inst)
  local txt = S.preview(p)
  check(txt:find("%[NEW%] Create track \"Dudu 2 Kick\" %+ send from instrument ch 3%-4"), txt)
  check(txt:find("%[CHANGES EXISTING%] Instrument track channels 2 %-> 8"), txt)
  check(txt:find("%[CHANGES EXISTING%] Instrument parent send"), txt)
  check(txt:find("%[CHANGES EXISTING%] Folder end moves"), txt)
  -- planning changed nothing
  local same = true; for g, v in pairs(P.snapshot()) do same = same and before[g] == v end
  check(same and #P.tracks == 3, "plan must not change anything")
  local res = S.applyAll({ p })
  check(P.undoBlocks == 1 and P.undoDepth == 0, "one undo block")
  check(names(P) == 'Drums / Dudu Kit / Dudu 2 Kick / Dudu 3 Snare "Top" / Dudu 4 Toms / Bass', names(P))
  check(inst.vals.I_NCHAN == 8 and inst.vals.C_MAINSEND_NCH == 2)
  check(#inst.sends == 3 and inst.sends[1].I_SRCCHAN == 2 and inst.sends[3].I_SRCCHAN == 6 and inst.sends[1].I_SENDMODE == 3)
  check(P.tracks[5].vals.I_FOLDERDEPTH == -1 and inst.vals.I_FOLDERDEPTH == 0, "new tracks inside the folder")
  check(P.tracks[5].vals.I_CUSTOMCOLOR == (0x9b | (0xc5 << 8) | (0x3d << 16) | 0x1000000), "bus colour")
  check(res[1].record:find('"created":3'), res[1].record)
  check(P.ext["SamplerDudu/verify_inst-A_" .. inst.guid] ~= nil, "verification record stored")
end)

test("RS02 idempotent: a second run changes nothing and verifies every output", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  local snap = P.snapshot()
  local p2 = planOne(P, inst)
  check(#p2.actions == 0, "actions on second run: " .. #p2.actions .. "\n" .. S.preview(p2))
  check(p2.verify.ok == 3 and p2.verify.mismatch == 0)
  S.applyAll({ p2 })
  local same = true; for g, v in pairs(P.snapshot()) do same = same and snap[g] == v end
  check(same and #P.tracks == 6, "nothing changed")
end)

test("RS03 never overwrites user names, colours, volume, FX, sends, folder or pan; reports instead", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  local kick = P.tracks[3]
  kick.name = "BIG KICK"; kick.vals.I_CUSTOMCOLOR = 123; kick.vals.D_VOL = 0.5; kick.vals.D_PAN = -0.3; kick.fx = { { name = "ReaEQ" } }
  inst.sends[1].D_VOL = 0.7; inst.sends[1].B_MUTE = 1; inst.sends[2].I_SRCCHAN = 10   -- user tweaks
  local snap = P.snapshot()
  local p = planOne(P, inst)
  check(countKind(p, "required") == 0, S.preview(p))
  local txt = S.preview(p)
  check(txt:find("changed by you %(muted%)"), txt)                   -- v1.2 (GPT-V021-02): kept, but NOT verified
  check(txt:find("send volume changed by you"), txt)
  check(txt:find("uses other channels"), txt)
  check(p.verify.ok == 1 and p.verify.userModified == 1 and p.verify.mismatch == 1, "ok " .. p.verify.ok .. " user " .. p.verify.userModified .. " mismatch " .. p.verify.mismatch)
  S.applyAll({ p })
  local same = true; for g, v in pairs(P.snapshot()) do same = same and snap[g] == v end
  check(same, "user changes untouched")
  check(P.tracks[3].name == "BIG KICK")
end)

test("RS04 a copied instrument track gets its own outputs; the original keeps its own", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  local copy = P.addTrack("Dudu Kit (copy)", { fx = { { name = "Sampler Dudu", chunk = chunk("kitA") } } })
  copy.ext.SamplerDudu_inst = inst.ext.SamplerDudu_inst   -- REAPER copies track ext data with the track
  local origSnap = P.snapshot({ inst, P.tracks[3], P.tracks[4], P.tracks[5] })
  local p = planOne(P, copy)
  check(S.preview(p):find("is a copy of another Sampler Dudu track"), S.preview(p))
  check(countKind(p, "required", false) == 3, "three new outputs for the copy")
  S.applyAll({ p })
  local o2 = P.snapshot({ inst, P.tracks[3], P.tracks[4], P.tracks[5] })
  local same = true; for g, v in pairs(o2) do same = same and origSnap[g] == v end
  check(same, "original untouched")
  check(#copy.sends == 3 and copy.sends[1].dest ~= inst.sends[1].dest)
  check(#planOne(P, inst).actions == 0 and #planOne(P, copy).actions == 0, "both idempotent afterwards")
end)

test("RS05 user removed a send or an output track", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  table.remove(inst.sends, 1)                         -- send to "Dudu 2 Kick" removed by the user
  local p = planOne(P, inst)
  check(countKind(p, "required") == 0 and p.verify.mismatch == 1, S.preview(p))
  check(S.preview(p):find("has no send from the instrument"), S.preview(p))
  table.remove(P.tracks, 4)                           -- the snare output track deleted by the user: recreated (a NEW track)
  local p2 = planOne(P, inst)
  check(countKind(p2, "required", false) == 1 and S.preview(p2):find('Create track "Dudu 3 Snare'), S.preview(p2))
end)

test("RS06 several instances: one plan each, one undo step; two instances on one track are reported", function()
  local P, inst = setup("kitA")
  local b = P.addTrack("Perc", { fx = { { name = "Sampler Dudu", chunk = chunk("kitB") } } })
  P.selected = {}
  local plans = S.planAll()
  check(#plans == 2, "plans " .. #plans)
  S.applyAll(plans)
  check(P.undoBlocks == 1)
  check(#inst.sends == 3 and #b.sends == 1 and b.sends[1].I_SRCCHAN == 10)
  local tags = {}; for _, t in ipairs(P.tracks) do if t.ext.SamplerDudu_out then tags[t.ext.SamplerDudu_out:match("^(.-)|")] = true end end
  check(tags["inst-A"] and tags["inst-B"], "outputs tagged per instance")
  local both = P.addTrack("Two", { fx = { { name = "Sampler Dudu", chunk = chunk("kitA") }, { name = "Sampler Dudu", chunk = chunk("kitB") } } })
  local p = planOne(P, both)
  check(S.preview(p):find("2 Sampler Dudu instances on this track share its channels"), S.preview(p))
end)

test("RS07 hostile input: no plugin, no manifest, garbage, malformed manifest", function()
  local P = Mock.new(); S.setApi(P.api)
  local plain = P.addTrack("Guitar", { fx = { { name = "ReaComp" } } })
  check(#S.planAll({ plain }) == 0, "tracks without Sampler Dudu are ignored")
  local t1 = P.addTrack("a", { fx = { { name = "Sampler Dudu", chunk = "bm90IGEgZHVkdSBzdGF0ZQ==" } } })
  check(S.planAll({ t1 })[1].error:find("no routing manifest"))
  local t2 = P.addTrack("b", { fx = { { name = "Sampler Dudu", chunk = "" } } })
  check(S.planAll({ t2 })[1].error ~= nil)
  local bad = "DUDU-ROUTING-V1{\"instance\":\"x\",\"outs\":[{\"ch\":\"oops\"}]DUDU-END"
  local t3 = P.addTrack("c", { fx = { { name = "Sampler Dudu", chunk = (function(s) local b = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
      return ((s:gsub('.', function(x) local r, bb = '', x:byte(); for i = 8, 1, -1 do r = r .. (bb % 2 ^ i - bb % 2 ^ (i - 1) > 0 and '1' or '0') end; return r end) .. '0000'):gsub('%d%d%d?%d?%d?%d?', function(x)
        if #x < 6 then return '' end; local c = 0; for i = 1, 6 do c = c + (x:sub(i, i) == '1' and 2 ^ (6 - i) or 0) end; return b:sub(c + 1, c + 1) end) .. ({ '', '==', '=' })[#s % 3 + 1]) end)(bad) } } })
  local p3 = S.planAll({ t3 })[1]
  check(p3.error and p3.error:find("unreadable"), tostring(p3.error))
  check(S.preview(p3):find("Cannot sync"))
  check(S.apply(p3).error ~= nil, "apply refuses a plan with an error")
end)

test("RS08 output no longer used: optional (unused) label, off by default; cleared when used again", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  inst.fx[1].chunk = chunk("kitA_less")                 -- snare moved back to main in the plugin
  local p = planOne(P, inst)
  check(countKind(p, "required") == 0 and countKind(p, "optional") == 1 and p.verify.unused == 1, S.preview(p))
  S.applyAll({ p })                                     -- default approval: required only
  check(P.tracks[4].name == 'Dudu 3 Snare "Top"', "optional label not applied by default")
  S.applyAll({ planOne(P, inst) }, function() return true end)
  check(P.tracks[4].name == 'Dudu 3 Snare "Top" (unused)', P.tracks[4].name)
  inst.fx[1].chunk = chunk("kitA")
  local p3 = planOne(P, inst)
  check(S.preview(p3):find('Remove "%(unused%)"'), S.preview(p3))
end)

test("RS09 declined folder move: new tracks go after the folder; declined everything: nothing changes", function()
  local P, inst = setup("kitA")
  local snap = P.snapshot()
  S.applyAll({ planOne(P, inst) }, function() return false end)
  local same = true; for g, v in pairs(P.snapshot()) do same = same and snap[g] == v end
  check(same and #P.tracks == 3, "nothing applied")
  S.applyAll({ planOne(P, inst) }, function(a) return a.kind == "required" and not a.text:find("Folder end") end)
  check(inst.vals.I_FOLDERDEPTH == -1 and P.tracks[3].vals.I_FOLDERDEPTH == 0, "folder untouched")
end)

test("RS10 everything on main: nothing to create, no channel changes", function()
  local P, inst = setup("kitNone")
  local p = planOne(P, inst)
  check(#p.outs == 0 and countKind(p, "required", true) == 0, S.preview(p))
  S.applyAll({ p })
  check(#P.tracks == 3 and inst.vals.I_NCHAN == 2 and inst.vals.C_MAINSEND_NCH == 0)
end)

test("RS11 main(): preview shown, answered No changes nothing; Yes applies", function()
  local P, inst = setup("kitA")
  P.answer = 7
  S.main()
  -- v1.3: after "No" the result is still reported (nothing changed, NOT verified)
  check(#P.tracks == 3 and P.lastBox:find("Nothing was changed") and P.lastBox:find("NOT verified"), "No = nothing")
  P.answer = 6
  S.main()
  check(#P.tracks == 6)
  S.main()
  check(P.lastBox:find("Everything matches"), P.lastBox)
end)


-- ------------------------------------------------------------------------------------------------ v0.2.1 (GPT beta review)
test("RS12 GPT-BETA-02: unresolved mismatches are never reported as 'Everything matches'", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  table.remove(inst.sends, 1)                         -- the user removed a send: nothing to do, but routing is NOT verified
  P.answer = 6
  S.main()
  check(not P.lastBox:find("Everything matches"), P.lastBox)
  check(P.lastBox:find("NOT verified") ~= nil, P.lastBox)
  check(#inst.sends == 2, "nothing recreated or changed")
end)

test("RS13 GPT-BETA-03: refused operations are counted as failures, never as created", function()
  local P, inst = setup("kitA")
  P.failCreateSend = true
  local r = S.applyAll({ planOne(P, inst) })[1]
  check(r.record:find('"created":0'), r.record)
  check(r.record:find('"failed":3'), r.record)
  check(r.failed == 3 and #r.failures == 3, "failures listed")
  local P2, inst2 = setup("kitA")
  P2.failInsert = true                               -- REAPER refuses to insert the track
  local r2 = S.applyAll({ planOne(P2, inst2) })[1]
  check(r2.record:find('"created":0') and r2.record:find('"failed":3'), r2.record)
  check(#inst2.sends == 0, "no send to a track that was never created (or to a wrong one)")
  local P3, inst3 = setup("kitA")
  P3.failSetSend = { I_SRCCHAN = true }              -- send created but its channel cannot be set
  local r3 = S.applyAll({ planOne(P3, inst3) })[1]
  check(r3.record:find('"created":0') and r3.record:find('"failed":3'), r3.record)
  P3.failSetSend = nil
  local p = planOne(P3, inst3)                       -- v1.2: the half-made outputs were undone, so they are simply missing
  check(p.verify.missing == 3 and #inst3.sends == 0 and #P3.tracks == 3, "missing " .. p.verify.missing .. ", tracks " .. #P3.tracks)
end)

test("RS14 GPT-BETA-04: both pins of every output pair (and pins 33-34) are verified", function()
  for _, case in ipairs({ { pin = 3, map = { 0, 0 }, why = "right pin disconnected" },
                          { pin = 2, map = { 1 << 3, 0 }, why = "left pin moved to the right channel" },
                          { pin = 3, map = { 1 << 2, 0 }, why = "right pin moved to the left channel" },
                          { pin = 5, map = { (1 << 5) | (1 << 0), 0 }, why = "right pin also copied to main" } }) do
    local P, inst = setup("kitA")
    inst.fx[1].pins = { [case.pin] = case.map }
    local txt = S.preview(planOne(P, inst))
    check(txt:find(string.format("Plugin output pin %d is mapped", case.pin + 1)) ~= nil, case.why .. ": " .. txt)
  end
  local P, inst = setup("kitA")                       -- defaults (incl. pins 32/33 in the high word) are not reported
  check(not S.preview(planOne(P, inst)):find("Plugin output pin"), S.preview(planOne(P, inst)))
end)

local function isDescendant(P, parent, tr)       -- folder ancestry from I_FOLDERDEPTH
  local pi, ti; for i, t in ipairs(P.tracks) do if t == parent then pi = i end; if t == tr then ti = i end end
  if not pi or not ti or ti <= pi then return false end
  local level = 0
  for i = pi, ti - 1 do level = level + P.tracks[i].vals.I_FOLDERDEPTH; if level <= 0 then return false end end
  return true
end

test("RS15 GPT-BETA-14: no output track is created inside the instrument's own folder (feedback loop)", function()
  local P = Mock.new(); S.setApi(P.api)
  local inst = P.addTrack("Dudu Kit", { depth = 1, fx = { { name = "VST3i: Sampler Dudu (Dudu) (34 out)", chunk = chunk("kitA") } } })
  local child = P.addTrack("Room mic", { depth = -1 })
  local after = P.addTrack("Bass")
  local p = planOne(P, inst)
  S.applyAll({ p })
  local created = 0
  for _, tr in ipairs(P.tracks) do
    local _, tag = P.api.GetSetMediaTrackInfo_String(tr, "P_EXT:SamplerDudu_out", "", false)
    if tag ~= "" then created = created + 1; check(not isDescendant(P, inst, tr), "output track " .. tr.name .. " is inside the instrument's folder") end
  end
  check(created == 3 and #inst.sends == 3, "created " .. created)
  check(child.vals.I_FOLDERDEPTH == -1 and inst.vals.I_FOLDERDEPTH == 1, "user folder structure unchanged")
  -- an existing tagged output track that the user moved into the instrument's folder is reported, not used
  local P2 = Mock.new(); S.setApi(P2.api)
  local inst2 = P2.addTrack("Dudu Kit", { depth = 1, fx = { { name = "Sampler Dudu", chunk = chunk("kitA") } } })
  local ch = P2.addTrack("Dudu 2 Kick", { depth = -1 })
  P2.undoDepth = 1; P2.api.GetSetMediaTrackInfo_String(ch, "P_EXT:SamplerDudu_out", "", true); P2.undoDepth = 0
  S.applyAll({ planOne(P2, inst2) })                -- first run tags the instrument
  local key = inst2.ext.SamplerDudu_inst
  ch.ext.SamplerDudu_out = key .. "|3"
  local p2 = planOne(P2, inst2)
  check(S.preview(p2):find("feedback") ~= nil, S.preview(p2))
end)


-- ------------------------------------------------------------------------------------------------ v0.2.2 (GPT v0.2.1 review)
local function depthTotal(P) local n = 0; for _, t in ipairs(P.tracks) do n = n + t.vals.I_FOLDERDEPTH end; return n end
local function tagged(P) local n = {}; for _, t in ipairs(P.tracks) do if (t.ext.SamplerDudu_out or "") ~= "" then n[#n + 1] = t end end; return n end
-- every output track this script tagged has exactly one send from the instrument, with the full configuration
local function consistent(P, inst, allowEmptyLeftover)
  for _, t in ipairs(tagged(P)) do
    local n, good = 0, false
    for _, x in ipairs(inst.sends) do if x.dest == t then n = n + 1; good = x.I_DSTCHAN == 0 and x.I_SENDMODE == 3 and x.I_MIDIFLAGS == 31 and x.B_MUTE == 0 end end
    if n ~= 1 or not good then return false, "output track " .. t.name .. " has " .. n .. " sends / wrong setup" end
  end
  if not allowEmptyLeftover then
    for _, t in ipairs(P.tracks) do if t ~= inst and t.name == "" and (t.ext.SamplerDudu_out or "") == "" then return false, "an empty untagged track was left behind" end end
  end
  for _, x in ipairs(inst.sends) do if (x.dest.ext.SamplerDudu_out or "") == "" then return false, "a send to an untagged track" end end
  return true
end

test("RS16 GPT-V021-01: every modifying REAPER call (13) refused in turn - never verified, folders balanced, nothing half-made", function()
  local cases = {
    "SetMediaTrackInfo_Value:I_NCHAN", "SetMediaTrackInfo_Value:C_MAINSEND_NCH", "SetMediaTrackInfo_Value:I_FOLDERDEPTH",
    "SetMediaTrackInfo_Value:I_CUSTOMCOLOR", "GetSetMediaTrackInfo_String:P_NAME", "GetSetMediaTrackInfo_String:P_EXT",
    "InsertTrackAtIndex:*", "CreateTrackSend:*", "SetTrackSendInfo_Value:I_SRCCHAN", "SetTrackSendInfo_Value:I_DSTCHAN",
    "SetTrackSendInfo_Value:I_SENDMODE", "SetTrackSendInfo_Value:I_MIDIFLAGS", "SetProjExtState:*" }
  local undoAlso = { {}, { "DeleteTrack:*" }, { "RemoveTrackSend:*" }, { "DeleteTrack:*", "RemoveTrackSend:*" } }
  local runs = 0
  for _, c in ipairs(cases) do
    for _, extra in ipairs(undoAlso) do
      local P, inst = setup("kitA")
      local d0 = depthTotal(P)
      P.refuse[c] = true; for _, e in ipairs(extra) do P.refuse[e] = true end
      local r = S.applyAll({ planOne(P, inst) })[1]
      runs = runs + 1
      local where = c .. (#extra > 0 and (" + " .. table.concat(extra, " + ")) or "")
      check(not r.verified and r.failed >= 1, where .. ": verified " .. tostring(r.verified) .. " " .. r.record)
      check(r.record:find('"verified":false') ~= nil, where .. ": record " .. r.record)
      local undoRefused = #extra > 0
      local ok, why = consistent(P, inst)
      local reported = false; for _, f in ipairs(r.failures) do reported = reported or f:find("could not be undone") ~= nil end
      if not ok then check(undoRefused and reported, where .. ": inconsistent and not reported (" .. tostring(why) .. ")") end
      if depthTotal(P) ~= d0 then local f = false; for _, x in ipairs(r.failures) do f = f or x:find("folder") ~= nil end; check(f, where .. ": folder total changed silently") end
      -- refusals lifted: a rerun completes and verifies, unless an undo was refused (then it reports, never verifies wrongly)
      P.refuse = {}
      local r2 = S.applyAll({ planOne(P, inst) })[1]
      if not undoRefused then check(r2.verified and depthTotal(P) == d0, where .. ": rerun " .. r2.record) end
      -- after a REPORTED undo refusal an empty untagged track may remain (reported in the first run; it is not an
      -- output and gets no send); the outputs themselves must still be consistent when the rerun verifies
      if r2.verified then check(consistent(P, inst, undoRefused and reported), where .. ": verified but inconsistent") end
    end
  end
  check(runs == 52, "runs " .. runs)
end)

test("RS17 GPT-V021-02: user-changed sends (muted, MIDI on, mode, duplicate) are kept and never verified", function()
  for _, case in ipairs({ { f = function(x) x.B_MUTE = 1 end, word = "muted" }, { f = function(x) x.I_MIDIFLAGS = 0 end, word = "MIDI sent" },
                          { f = function(x) x.I_SENDMODE = 0 end, word = "mode" } }) do
    local P, inst = setup("kitA")
    S.applyAll({ planOne(P, inst) })
    case.f(inst.sends[1])
    local snap = P.snapshot()
    local p = planOne(P, inst)
    check(S.preview(p):find(case.word, 1, true) ~= nil, S.preview(p))
    local r = S.applyAll({ p })[1]
    check(not r.verified and r.record:find('"userModified":1'), case.word .. ": " .. r.record)
    local same = true; for g, v in pairs(P.snapshot()) do same = same and snap[g] == v end
    check(same and (case.word ~= "MIDI sent" or inst.sends[1].I_MIDIFLAGS == 0), case.word .. ": user's choice overwritten")
  end
  local P, inst = setup("kitA")                       -- a duplicated send: the output is heard twice
  S.applyAll({ planOne(P, inst) })
  local x = inst.sends[1]; inst.sends[#inst.sends + 1] = { dest = x.dest, I_SRCCHAN = x.I_SRCCHAN, I_DSTCHAN = 0, I_SENDMODE = 3, I_MIDIFLAGS = 31, D_VOL = 1, B_MUTE = 0 }
  local r = S.applyAll({ planOne(P, inst) })[1]
  check(not r.verified and r.record:find('"mismatches":1'), r.record)
end)

test("RS18 GPT-V021-02: the verification record is refreshed on every run, also when nothing is changed or the user declines", function()
  local P, inst = setup("kitA")
  S.applyAll({ planOne(P, inst) })
  local key; for k in pairs(P.ext) do if k:find("verify_") then key = k end end
  check(P.ext[key]:find('"verified":true'), P.ext[key])
  inst.sends[1].B_MUTE = 1                            -- nothing to change, but no longer verified
  P.answer = 6; S.main()
  check(P.ext[key]:find('"verified":false') and P.ext[key]:find('"userModified":1'), "nothing to change: " .. P.ext[key])
  inst.sends[1].B_MUTE = 0; table.remove(inst.sends, 2)
  P.answer = 7; S.main()                              -- declines the offered actions
  check(P.ext[key]:find('"verified":false') and P.ext[key]:find('"mismatches":1'), "declined: " .. P.ext[key])
  check(#inst.sends == 2, "nothing changed when declined")
end)

test("RS19 GPT probe 4 (as designed in 1.2): a refused MIDI flag undoes that output; the rerun builds it correctly", function()
  local P, inst = setup("kitA")
  P.failSetSend = { I_MIDIFLAGS = true }
  local r = S.applyAll({ planOne(P, inst) })[1]
  check(not r.verified and #inst.sends == 0 and #tagged(P) == 0, "first run: undone " .. r.record)
  P.failSetSend = nil
  local r2 = S.applyAll({ planOne(P, inst) })[1]
  local flags = {}; for _, x in ipairs(inst.sends) do flags[#flags + 1] = tostring(x.I_MIDIFLAGS) end
  print("   rerun: " .. r2.record .. "  MIDI flags of the sends: " .. table.concat(flags, ","))
  check(r2.verified and consistent(P, inst), "rerun")
end)

-- ------------------------------------------------------------------------------------------------ v0.2.2 (GPT corrective review)
-- GPT-V022-02: verification is a final read-only inspection of the actual project. Every condition below is applied to
-- a verified setup; a run that changes nothing must then (a) not verify, (b) change nothing at all, (c) store a record
-- that says so. The untouched setup verifies, and the inspection itself never modifies anything.
test("RS20 GPT-V022-02: final read-only inspection - every broken condition is caught, nothing is modified", function()
  local function recordOf(P) for k, v in pairs(P.ext) do if k:find("verify_") then return v end end end
  local conds = {
    { "instrument channels reduced", function(P, inst) inst.vals.I_NCHAN = 2 end },
    { "parent send carries all channels again", function(P, inst) inst.vals.C_MAINSEND_NCH = 0 end },
    { "send muted", function(P, inst) inst.sends[1].B_MUTE = 1 end },
    { "MIDI sent", function(P, inst) inst.sends[2].I_MIDIFLAGS = 0 end },
    { "send mode", function(P, inst) inst.sends[3].I_SENDMODE = 0 end },
    { "wrong source channels", function(P, inst) inst.sends[1].I_SRCCHAN = 7 end },
    { "wrong destination channels", function(P, inst) inst.sends[1].I_DSTCHAN = 2 end },
    { "second send to the same output", function(P, inst) local x = inst.sends[1]; inst.sends[#inst.sends + 1] = { dest = x.dest, I_SRCCHAN = x.I_SRCCHAN, I_DSTCHAN = 0, I_SENDMODE = 3, I_MIDIFLAGS = 31, D_VOL = 1, B_MUTE = 0 } end },
    { "duplicated tagged output track with a live send", function(P, inst)
        local x = inst.sends[1]; local d = P.addTrack("Copied"); d.ext.SamplerDudu_out = x.dest.ext.SamplerDudu_out
        inst.sends[#inst.sends + 1] = { dest = d, I_SRCCHAN = x.I_SRCCHAN, I_DSTCHAN = 0, I_SENDMODE = 3, I_MIDIFLAGS = 31, D_VOL = 1, B_MUTE = 0 } end },
    { "duplicated tagged output track without a send", function(P, inst) local d = P.addTrack("Copied"); d.ext.SamplerDudu_out = inst.sends[1].dest.ext.SamplerDudu_out end },
    { "pin remap (right pin disconnected)", function(P, inst) inst.fx[1].pins = { [3] = { 0, 0 } } end },
    { "send removed", function(P, inst) table.remove(inst.sends, 1) end },
    { "output track lost its tag", function(P, inst) inst.sends[1].dest.ext.SamplerDudu_out = nil end },
  }
  local P0, i0 = setup("kitA"); S.applyAll({ planOne(P0, i0) })
  check(S.inspect ~= nil, "no final inspection (M.inspect) in this script version")
  if S.inspect then
    local snap = P0.snapshot(); local v, good = S.inspect(i0)
    check(good and v.ok == 3, "untouched setup must verify")
    local same = true; for g, x in pairs(P0.snapshot()) do same = same and snap[g] == x end; check(same, "inspect modified the project")
  end
  for _, c in ipairs(conds) do
    local P, inst = setup("kitA"); S.applyAll({ planOne(P, inst) })
    check(recordOf(P):find('"verified":true') ~= nil, c[1] .. ": initial")
    c[2](P, inst)
    local before = P.snapshot()
    local r = S.applyAll({ planOne(P, inst) }, function() return false end)[1]
    local after = P.snapshot(); local unchanged = true
    for g, x in pairs(before) do unchanged = unchanged and after[g] == x end
    for g in pairs(after) do unchanged = unchanged and before[g] ~= nil end
    check(not r.verified, c[1] .. ": verified " .. r.record)
    check(recordOf(P):find('"verified":false') ~= nil, c[1] .. ": record " .. tostring(recordOf(P)))
    check(unchanged, c[1] .. ": the verification run changed the project")
    P.answer = 7; S.main()
    check(not P.lastBox:find("Everything matches"), c[1] .. ": message " .. P.lastBox)
  end
end)

-- GPT-V022-02 (creation side): a skipped prerequisite creates nothing; a send that REAPER creates muted is not verified
test("RS21 GPT-V022-02: skipped prerequisite blocks creation; a newly created muted send is not verified", function()
  local P, inst = setup("kitA")
  local r = S.applyAll({ planOne(P, inst) }, function(a) return a.kind == "required" and not a.text:find("Instrument track channels") end)[1]
  check(not r.verified and #inst.sends == 0 and #P.tracks == 3, "prerequisite skipped: " .. r.record)
  local P2, i2 = setup("kitA"); local create = P2.api.CreateTrackSend
  P2.api.CreateTrackSend = function(src, dst) local i = create(src, dst); src.sends[i + 1].B_MUTE = 1; return i end
  local r2 = S.applyAll({ planOne(P2, i2) })[1]
  check(not r2.verified and r2.record:find('"userModified":3') ~= nil, "created muted: " .. r2.record)
end)

-- GPT-V022-01: the final message always reflects the returned result (a refused record write is never "matches")
test("RS22 GPT-V022-01: nothing to change + record refused -> NOT verified in the message", function()
  local P, inst = setup("kitA"); S.applyAll({ planOne(P, inst) })
  P.refuse["SetProjExtState:*"] = true; P.answer = 6; S.main()
  check(not P.lastBox:find("Everything matches") and P.lastBox:find("NOT verified") and P.lastBox:find("record could not be stored"), P.lastBox)
  P.refuse = {}; S.main()
  check(P.lastBox:find("Everything matches") ~= nil, "after the refusal is gone: " .. P.lastBox)
end)

-- run 4 on the real API: REAPER returns pin masks as signed 32-bit integers. Pin 32 (bit 31) comes back negative and
-- must not be reported as a remap (kitTone uses all 17 outputs = pins 1-34)
test("RS23 real-API pin masks are signed: bit 31 / bit 63 are not remaps", function()
  local P, inst = setup("kitA")
  local get = P.api.TrackFX_GetPinMappings
  P.api.TrackFX_GetPinMappings = function(t, i, isOut, pin)
    local lo, hi = get(t, i, isOut, pin)
    if lo >= 0x80000000 then lo = lo - 0x100000000 end; if hi >= 0x80000000 then hi = hi - 0x100000000 end
    return lo, hi
  end
  -- every output in use, up to out 17 (pins 33-34): the manifest is widened for this test
  local manifest = S.manifest
  S.manifest = function(...) local m, e = manifest(...); if m then m.outs[#m.outs + 1] = { ch = 31, name = "Dudu 16", color = "ff808080" }; m.outs[#m.outs + 1] = { ch = 33, name = "Dudu 17", color = "ff808080" } end; return m, e end
  local ok, txt = pcall(function() return S.preview(planOne(P, inst)) end)
  S.manifest = manifest
  check(ok and not txt:find("Plugin output pin"), tostring(txt))
  -- a real remap is still caught with signed values
  inst.fx[1].pins = { [3] = { 0, 0 } }
  check(S.preview(planOne(P, inst)):find("Plugin output pin 4") ~= nil, "real remap missed")
end)

print(string.format("%d cases, %d failed", cases, failures))
os.exit(failures == 0 and 0 or 1)
