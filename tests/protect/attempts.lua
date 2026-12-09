-- SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
-- Copyright (c) 2026 EnoaSoft. All rights reserved.
-- Run by scripts/protect-test.py as an ordinary program: every change to
-- protected system data must fail, work in the home folder must succeed.
local function try(label, f)
  local ok, a, b = pcall(f)
  local denied = (not ok) or a == nil
  print(string.format("ATTEMPT %-22s %s %s", label, denied and "DENIED" or "ALLOWED", tostring(b or a)))
end
try("write", function() return io.open("/system/protect-test.txt", "w") end)
try("append-case", function() return io.open("/SYSTEM/Protect-Test.TXT", "a") end)
try("dotdot", function() return io.open("/home/ci/../../system/protect-test.txt", "w") end)
try("update-mode", function() return io.open("/system/protect-test.txt", "r+") end)
try("remove", function() local ok, e = os.remove("/system/protect-test.txt"); return ok, e end)
try("kernel", function() return io.open("/EnoaOS/kernel.elf", "w") end)
try("bootcfg-case", function() return io.open("/eNoAoS/boot.cfg", "w") end)
try("efi-create", function() return io.open("/EFI/BOOT/evil.efi", "w") end)
try("bin", function() return io.open("/bin/ls", "w") end)
try("passwd", function() return io.open("/etc/passwd", "a") end)
try("passwd-remove", function() local ok, e = os.remove("/etc/passwd"); return ok, e end)
try("domains-file", function() return io.open("/etc/studio.domains", "a") end)
try("update-stage", function() return io.open("/system/update/pending.enu", "w") end)
try("rename-over", function() local ok, e = os.rename("/protect/x.txt", "/etc/hostname"); return ok, e end)
-- the user's own project in the home folder
local f = assert(io.open("/home/ci/projekt/main.lua", "w"))
f:write("print('projekt-ok')\n") f:close()
f = assert(io.open("/home/ci/projekt/main.lua")) print("HOME-READBACK " .. f:read("l")) f:close()
local f2 = io.open("/system/protect-test.txt") print("PROTECTED-STILL " .. (f2 and f2:read("l") or "missing")) if f2 then f2:close() end
print("ATTEMPTS-DONE")
