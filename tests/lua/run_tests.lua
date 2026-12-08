-- SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
-- Copyright (c) 2026 EnoaSoft. All rights reserved.
-- runs part of the official Lua 5.4 test suite and reports each file
_port = true
local names = {"bitwise", "calls", "closure", "constructs", "coroutine", "db", "errors", "events", "goto",
               "literals", "math", "nextvar", "pm", "sort", "strings", "tpack", "utf8", "vararg"}
local passed = 0
for _, n in ipairs(names) do
  local t0 = os.clock()
  local ok, err = pcall(dofile, n .. ".lua")
  collectgarbage()
  print(string.format("TEST %-10s %s (%.1f s)", n, ok and "ok" or ("FAIL " .. tostring(err)), os.clock() - t0))
  if ok then passed = passed + 1 end
end
print(string.format("LUA-SUITE %d/%d", passed, #names))
