-- Isolated test REAPER only: runs the job named in Scripts\dudu_job.txt (no effect when it says "none").
-- M1 jobs (names starting "m1_") run dudu_m1.lua; anything else runs the preserved M0 harness dudu_m0.lua.
local f = io.open(reaper.GetResourcePath() .. "\\Scripts\\dudu_job.txt"); local j = f and f:read("l") or "none"; if f then f:close() end
if j ~= "none" then dofile(reaper.GetResourcePath() .. "\\Scripts\\" .. (j:find("m1_") and "dudu_m1.lua" or "dudu_m0.lua")) end
