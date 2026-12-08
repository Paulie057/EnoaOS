-- SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
-- Copyright (c) 2026 EnoaSoft. All rights reserved.
print("== zakladni")
print(1 + 2, 7 // 2, 7 / 2, 2^10, 10 % 3, -7 // 2, 3 | 5, 1 << 62)
print(string.format("%g %g %g %.3f %5.1f|%-5d|%x", 0.1, 1e20, 1/3, math.pi, 2.25, 42, 255))
print(string.format("%q", 1/3), string.format("%a", 1.5), 2^53, 2^63, math.maxinteger, math.mininteger)
print(tostring(1e15), tostring(1e16), 0.1 + 0.2, 100 / 2, 3 == 3.0, math.type(3), math.type(3.0))
print(tonumber("0x10"), tonumber("1e3"), tonumber("  12.5  "), tonumber("0x1p4"), tonumber("abc"), tonumber("z", 36))
print("== math")
for _, f in ipairs({"sin", "cos", "tan", "exp", "log", "sqrt", "asin", "acos", "atan"}) do
  io.write(f, "=", string.format("%.12g", math[f](0.5)), " ")
end
print()
print(string.format("%.15g %.15g %.15g %.15g", math.log(8, 2), math.log(1000, 10), 2^0.5, (-8)^(1/3)))
print(math.floor(-3.5), math.ceil(-3.5), math.fmod(7, 3), math.fmod(-7, 3), math.abs(-4), math.ult(1, -1), math.huge, -math.huge)
print("== retezce")
local s = "Ahoj, svete EnoaOS 0.8!"
print(s:upper(), #s, s:sub(7, 11), s:find("Enoa"), s:match("(%d+)%.(%d+)"))
print(("a,b,,c"):gsub(",", ";"), ("x"):rep(5, "-"), ("hello world"):gsub("o", {o = "0"}))
local words = {} for w in ("jedna dva tri ctyri"):gmatch("%a+") do words[#words + 1] = w end
table.sort(words) print(table.concat(words, " "))
print(utf8.len("příliš žluťoučký"), utf8.char(269, 345), #"č")
print(string.pack and string.unpack("<i4", string.pack("<i4", 123456)))
print("== tabulky, closures, coroutines")
local t = {} for i = 1, 1000 do t[i] = (i * 7919) % 1000 end
table.sort(t, function(a, b) return a > b end) print(t[1], t[500], t[1000], #t)
local function counter() local n = 0 return function() n = n + 1 return n end end
local c = counter() c() c() print("counter", c())
local co = coroutine.wrap(function(a) for i = 1, 3 do a = coroutine.yield(a * i) end return "konec" end)
print(co(10), co(20), co(30), co(40))
local mt = {__add = function(a, b) return a.v + b.v end, __tostring = function(x) return "V(" .. x.v .. ")" end}
local a, b = setmetatable({v = 2}, mt), setmetatable({v = 40}, mt)
print(a + b, tostring(a))
print(pcall(error, {code = 7}), select("#", pcall(error)), pcall(function() local x = nil; return x.y end))
print(select(2, xpcall(function() error("chyba") end, function(m) return "zachyceno: " .. m end)))
goto skip
print("tohle se nevypise")
::skip::
print("== soubory")
local f = assert(io.open("/lua-test/out.txt", "w"))
f:write("radek 1\n", 42, " ", 3.5, "\nradek 3\n") f:close()
for line in io.lines("/lua-test/out.txt") do io.write("[", line, "]") end print()
f = assert(io.open("/lua-test/out.txt", "r"))
print(f:read("l"), f:read("n"), f:read("n"), f:seek("cur"), f:seek("set", 2), f:read(3), f:seek("end"))
f:close()
f = assert(io.open("/lua-test/out.txt", "a")) f:write("pridano\n") f:close()
f = assert(io.open("/lua-test/out.txt")) local all = f:read("a") f:close() print(#all, select(2, all:gsub("\n", "")))
print(io.open("/neexistuje/x.txt"))
print(os.rename("/lua-test/out.txt", "/lua-test/out2.txt"), io.open("/lua-test/out.txt") == nil, os.remove("/lua-test/out2.txt"))
print(os.date("!%Y", 0), os.date("!%Y-%m-%d %H:%M:%S", 86400 * 365 + 3661), os.time({year = 2026, month = 12, day = 8, hour = 12}))
print(type(os.time()), os.time() > 1700000000, os.clock() >= 0, os.getenv("OS"), os.getenv("NIC"))
local m = require("modul") print(m.hello("EnoaOS"))
local tf = io.tmpfile() tf:write("tmp") tf:seek("set") print("tmpfile", tf:read("a")) tf:close()
print(collectgarbage("count") > 0, string.format("%5.2s|", "abc"))
local big = {} for i = 1, 200000 do big[i] = tostring(i) end print("velka tabulka", #big, big[123456])
print("LUA-TEST-HOTOVO")
