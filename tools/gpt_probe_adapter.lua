-- Runs GPT's probe file UNCHANGED. Its embedded mock (a copy of the v0.2.1 mock) lacks two functions of the real REAPER
-- API that script 1.2 uses: DeleteTrack and RemoveTrackSend (to undo a half-made output) and GetProjExtState (to read the
-- verification record back). This adapter adds exactly those three to the probe's mock (found through the upvalue P of
-- its CountTracks), each behaving as in REAPER, and nothing else.
-- usage: lua5.4 probe_adapter.lua <probe.lua> <repo root>
local probe, root = arg[1], arg[2] or "."
SAMPLERDUDU_ROUTING_AS_MODULE = true
package.path = root .. "/reaper/?.lua;" .. package.path
local S = require("SamplerDudu_RoutingSync")
local orig = S.setApi
S.setApi = function(api)
  if not api.DeleteTrack then
    local P; for i = 1, 20 do local n, v = debug.getupvalue(api.CountTracks, i); if n == "P" then P = v end; if n == nil then break end end
    assert(P, "probe mock not recognised")
    api.DeleteTrack = function(t) for i, x in ipairs(P.tracks) do if x == t then table.remove(P.tracks, i); return end end end
    api.RemoveTrackSend = function(t, _, s) if t.sends[s + 1] == nil then return false end; table.remove(t.sends, s + 1); return true end
  end
  if not api.GetProjExtState then
    local P; for i = 1, 20 do local n, v = debug.getupvalue(api.CountTracks, i); if n == "P" then P = v end; if n == nil then break end end
    api.GetProjExtState = function(_, sec, k) local v = P.ext[sec .. "/" .. k]; return v and #v or 0, v or "" end
  end
  return orig(api)
end
arg = { [1] = root }
dofile(probe)
