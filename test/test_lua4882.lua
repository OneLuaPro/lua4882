-- Tests of lua4882 with the simulated driver in sim_ni4882.c.
-- Usage: lua test_lua4882.lua <folder of the lua4882.dll for the tests>

local folder = assert(arg[1], "folder of the module is missing")
package.cpath = folder .. "/?.dll;" .. folder .. "/?.so"
local gpib = require "lua4882"

local passed, failed = 0, 0

local function test(name, func)
  local ok, err = pcall(func)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
    print("FAILED: " .. name .. ": " .. tostring(err))
  end
end

local function same(actual, expected)
  if actual ~= expected then
    error(("%q expected, got %q"):format(tostring(expected), tostring(actual):sub(1, 200)), 2)
  end
end

local function open(pad)
  return assert(gpib.ibdev(0, pad, 0, 11, 1, 0))
end

local echo, noEnd, eos, broken = open(1), open(2), open(3), open(4)
local INVALID <const> = 99
local EHDL <const> = "EHDL:The input handle is invalid"

local bytes = {}
for i = 0, 255 do bytes[#bytes + 1] = string.char(i) end
local allBytes = table.concat(bytes)

-- answer of a device to a message
local function answer(device, message, ...)
  same(gpib.ibwrt(device, message), #message)
  return gpib.ibrd(device, ...)
end

test("version", function() same(gpib._VERSION, "lua4882 1.3.0") end)

test("open", function()
  local handle, err = gpib.ibdev(5, 1, 0, 11, 1, 0)
  same(handle, nil)
  same(err, "ENEB:Non-existent interface board")
  same(gpib.ibfind("GPIB0"), 0)
  same(select(2, gpib.ibfind("nothing")), "EDVR:System error (0xE0140035)")
end)

test("all byte values", function()
  same(answer(echo, allBytes, 1000), allBytes)
  same(answer(echo, allBytes), allBytes)
end)

test("read with count", function()
  local data, stat, err = answer(echo, "123456", 4)
  same(data, "1234")
  same(stat.END, false)
  same(err, nil)
  data, stat = gpib.ibrd(echo, 4)
  same(data, "56")
  same(stat.END, true)
  same(select("#", answer(echo, "1", 4)), 3)
end)

test("read until END", function()
  -- around the size of a portion and a multiple of it
  for _, size in ipairs { 1, 20479, 20480, 20481, 40960, 1000000 } do
    local message = allBytes:rep(size // 256 + 1):sub(1, size)
    local data, stat, err = answer(echo, message)
    same(#data, size)
    same(data == message, true)
    same(stat.END, true)
    same(err, nil)
  end
end)

test("read until EOS", function()
  same(answer(eos, "1.5\n"), "1.5\n")
  same(#answer(eos, ("x"):rep(30000)), 30000)
end)

test("tables", function()
  for _, count in ipairs { 10, false } do
    local t = answer(echo, "A\0\255", count or nil, "binTable")
    same(table.concat(t, ","), "65,0,255")
    t = answer(echo, "A\0\255", count or nil, "charTable")
    same(#t, 3)
    same(table.concat(t), "A\0\255")
  end
end)

test("timeout", function()
  for _, size in ipairs { 3, 50000 } do
    local message = ("x"):rep(size)
    for _, count in ipairs { 60000, false } do
      local data, stat, err, partial = answer(noEnd, message, count or nil)
      same(data, nil)
      same(stat.TIMO, true)
      same(err, "EABO:I/O operation aborted")
      same(partial, message)
    end
  end
  same(#select(4, answer(noEnd, "abc", nil, "binTable")), 3)
  same(select(4, gpib.ibrd(noEnd)), "")
end)

test("system error", function()
  for _, count in ipairs { 10, false } do
    local result = table.pack(gpib.ibrd(broken, count or nil))
    same(result.n, 3)
    same(result[1], nil)
    same(result[3], "EDVR:System error (0xE1060071)")
  end
end)

test("wrong arguments of ibrd", function()
  same(pcall(gpib.ibrd), false)
  same(pcall(gpib.ibrd, echo, 1, "charTable", 1), false)
  same(pcall(gpib.ibrd, echo, 1, "other"), false)
  local _, err = pcall(gpib.ibrd, echo, -1)
  same(err:find("must not be negative", 1, true) ~= nil, true)
end)

test("data blocks", function()
  local function block(message, expected)
    same(gpib.ibwrt(echo, message), #message)
    local data, stat, err = gpib.readBlock(echo)
    same(err, nil)
    same(data == expected, true)
    same(stat.END, true)
  end
  block("#15hello", "hello")
  block("#15hello\n", "hello")
  block("#15hello\r\n", "hello")
  block("#210##########\n", "##########")
  block("#13\n\n\n\n", "\n\n\n")
  block("#10\n", "")
  block(":CURVE #15hello\n", "hello")
  block("#0hello\n", "hello")
  block("#0hello", "hello")
  block("#0\n\n", "\n")
  block("#0", "")
  block("#9000000256" .. allBytes .. "\n", allBytes)
  local large = allBytes:rep(4000)
  block("#71024000" .. large .. "\n", large)
end)

test("no data blocks", function()
  local function noBlock(message, expected)
    same(gpib.ibwrt(echo, message), #message)
    local data, stat, err, received = gpib.readBlock(echo)
    same(data, nil)
    same(stat.ERR, false)
    same(err:find(expected, 1, true), 1)
    same(received, message)
  end
  noBlock("1.02,1.05\n", "No data block: the message")
  noBlock((" "):rep(26) .. "#15hello", "No data block: the message")
  noBlock("#", "No data block: there")
  noBlock("#x", "No data block: there")
  noBlock("#2", "No data block: the length")
  noBlock("#21", "No data block: the length")
  noBlock("#2-1x", "No data block: the length")
  noBlock("#15hell", "Incomplete data block")
  noBlock("#9999999999x", "Incomplete data block")
  noBlock("#15hello;#15hello\n", "Unexpected data")
end)

test("errors of readBlock", function()
  same(gpib.ibwrt(noEnd, "#15hel"), 6)
  local data, _, err, partial = gpib.readBlock(noEnd)
  same(data, nil)
  same(err, "EABO:I/O operation aborted")
  same(partial, "#15hel")
  same(select(3, gpib.readBlock(broken)), "EDVR:System error (0xE1060071)")
  same(select(3, gpib.readBlock(INVALID)), EHDL)
  same(pcall(gpib.readBlock), false)
end)

test("find devices", function()
  local stat, err = gpib.sendIfc(0)
  same(stat.CIC, true)
  same(err, nil)
  same(select(2, gpib.sendIfc(5)), "ENEB:Non-existent interface board")
  local devices
  devices, stat, err = gpib.findLstn(0)
  same(err, nil)
  same(stat.ERR, false)
  local list = {}
  for i, device in ipairs(devices) do list[i] = device.pad .. "/" .. device.sad end
  same(table.concat(list, " "), "1/0 2/0 3/0 4/0 30/96 30/97")
  devices, stat, err = gpib.findLstn(1)
  same(devices, nil)
  same(stat.ERR, true)
  same(err, "EBUS:Command error during device call")
  same(select(3, gpib.findLstn(5)), EHDL)
end)

test("serial poll", function()
  local byte, stat, err = gpib.ibrsp(echo)
  same(byte.value, 0xC1)
  same(byte.bit0, true)
  same(byte.bit1, false)
  same(byte.bit6, true)
  same(byte.bit7, true)
  same(stat.ERR, false)
  same(err, nil)
  same(select(3, gpib.ibrsp(INVALID)), EHDL)
end)

test("configuration", function()
  same(gpib.ibask(0, "IbaSerialNumber"), 0x81234567)
  same(gpib.ibask(echo, "IbcPAD"), 1)
  same(gpib.ibask(echo, "IbcTMO"), 3)
  same(select(3, gpib.ibask(INVALID, "IbcTMO")), EHDL)
  same(pcall(gpib.ibask, 0, "IbaNothing"), false)
  same(pcall(gpib.ibconfig, 0, "IbaSerialNumber", 1), false)
end)

test("functions without data", function()
  for name, args in pairs {
    ibclr = {}, ibloc = {}, ibtrg = {}, ibonl = { false }, ibwait = { "RQS" },
    ibconfig = { "IbcTMO", 13 },
  } do
    local stat, err = gpib[name](echo, table.unpack(args))
    same(stat.ERR, false)
    same(err, nil)
    stat, err = gpib[name](INVALID, table.unpack(args))
    same(stat.ERR, true)
    same(err, EHDL)
    same(pcall(gpib[name]), false)
  end
end)

test("driver calls in a finalizer", function()
  -- must not change the result of the call that is interrupted
  for _ = 1, 20000 do
    setmetatable({}, { __gc = function() gpib.ibclr(INVALID) end })
    local count, _, err = gpib.ibwrt(echo, "abc")
    same(count, 3)
    same(err, nil)
    same(gpib.ibrd(echo), "abc")
  end
end)

print(("%d tests, %d failed"):format(passed + failed, failed))
os.exit(failed == 0)
