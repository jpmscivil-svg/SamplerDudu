-- Isolated test REAPER only: runs the M0 job named in dudu_job.txt (no effect when it says "none").
local f = io.open(reaper.GetResourcePath() .. "\\Scripts\\dudu_job.txt"); local j = f and f:read("l") or "none"; if f then f:close() end
if j ~= "none" then dofile(reaper.GetResourcePath() .. "\\Scripts\\dudu_m0.lua") end
