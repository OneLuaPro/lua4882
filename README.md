# lua4882
Access to National Instrument's NI-488.2 (GPIB) driver for [OneLuaPro](https://github.com/OneLuaPro).

## Summary

The following commands (mostly traditional NI-488.2 calls; listed in alphabetical order) are implemented.

| Function                  | Purpose                                                      |
| ------------------------- | ------------------------------------------------------------ |
| [`ibask`](#ibask)         | Return information about software configuration parameters.  |
| [`ibclr`](#ibclr)         | Clear a specific device.                                     |
| [`ibconfig`](#ibconfig)   | Change the software configuration input.                     |
| [`ibdev`](#ibdev)         | Open and initialize a GPIB device handle.                    |
| [`ibfind`](#ibfind)       | Open and initialize a board or a user-configured device  descriptor. |
| [`ibloc`](#ibloc)         | Return a device to local operation at its front panel.       |
| [`ibonl`](#ibonl)         | Place the device or controller interface online or offline.  |
| [`ibrd`](#ibrd)           | Read data from a device into a user buffer.                  |
| [`ibrsp`](#ibrsp)         | Conduct a serial poll.                                       |
| [`ibtrg`](#ibtrg)         | Trigger selected device.                                     |
| [`ibwait`](#ibwait)       | Wait for GPIB events.                                        |
| [`ibwrt`](#ibwrt)         | Write data to a device from a user buffer.                   |
| [`findLstn`](#findlstn)   | Find the devices on the bus.                                 |
| [`readBlock`](#readblock) | Read a block of measurement data (IEEE 488.2).               |
| [`sendIfc`](#sendifc)     | Reset the bus, the board becomes Controller-In-Charge.       |

Access these functions by requiring the Lua module `lua4882`:

```lua
local gpib = require "lua4882"
```

## Errors and Threads

Errors reported by the driver are not raised as Lua errors. All functions return an error message, or `nil` if there was no error. An error of the driver starts with the NI-488.2 error mnemonic, for example `ENEB:Non-existent interface board`. With `EDVR` the error code of the driver follows in parentheses, for example `EDVR:System error (0xE1060071)`. The help of NI-488.2 explains many of these codes under "Troubleshooting EDVR Error Conditions".

Results and errors belong to the thread that called the function. The functions can therefore be used in several threads (Lanes) at the same time.

## Function Reference

### ibask()

Purpose: Return information about software configuration parameters on board-level or device-level. This function is the complement to `ibconfig()`. Valid option identifiers are:

```bash
"IbcPAD", "IbcSAD", "IbcTMO", "IbcEOT", "IbcPPC", "IbcREADDR", "IbcAUTOPOLL",
"IbcSC", "IbcSRE", "IbcEOSrd", "IbcEOSwrt", "IbcEOScmp", "IbcEOSchar", "IbcPP2",
"IbcTIMING", "IbcDMA", "IbcSendLLO", "IbcSPollTime", "IbcPPollTime",
"IbcEndBitIsNormal", "IbcUnAddr", "IbcHSCableLength", "IbcIst", "IbcRsv",
"IbcLON", "IbcEOS"
```

`"IbaSerialNumber"` (board-level) can only be read. The detailed documentation on these options is available at:

- Board Configuration Options: https://documentation.help/NI-488.2/func77jn.html
- Device Configuration Options: https://documentation.help/NI-488.2/func9vcj.html

```lua
-- Example 1: Get Autopolling setting from controller board interface 0
local optval, stat, errmsg = gpib.ibask(0,"IbcAUTOPOLL")

-- Example 2: Get timeout setting from device with handle devHandle
local optval, stat, errmsg = gpib.ibask(devHandle,"IbcTMO")

-- Example 3: Get serial number of controller board interface 0
--            NI MAX shows it as hexadecimal number: ("%X"):format(optval)
local optval, stat, errmsg = gpib.ibask(0,"IbaSerialNumber")

-- On success:
optval = <OPTION_STATUS>	-- actual range of values dependent on option
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
optval = nil	-- no info available
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibclr()

Purpose: Clear a specific device.

```lua
-- Returns content of IBSTA as table and an error message
local stat, errmsg = gpib.ibclr(devHandle)	-- clears device devHandle

-- On success:
stat = <STATUS_TABLE>	-- see below
errmsg = nil
-- On failure:
handle = <STATUS_TABLE>	-- see below
errmsg = "Error code and detailed description"

-- Example with no GPIO-adapter attached, therefore ERR = true and errmsg != nil
-- Individual table element access via normal Lua means, e.g. stat["RQS"] or 
-- stat.RQS
for i,v in pairs(stat) do print(i,v) end
RQS     false
LACS    false
END     false
CMPL    false
TIMO    false
ERR     true
DTAS    false
TACS    false
LOK     false
REM     false
CIC     false
SRQI    false
DCAS    false
ATN     false

print(errmsg)
EHDL:The input handle is invalid
```

For the meaning of the status bits see https://documentation.help/NI-488.2/gpib2o8j.html.

### ibconfig()

Purpose: Change the software configuration input on board-level or device-level. This functions is the complement to `ibask()`. Valid option identifiers are:

```bash
"IbcPAD", "IbcSAD", "IbcTMO", "IbcEOT", "IbcPPC", "IbcREADDR", "IbcAUTOPOLL",
"IbcSC", "IbcSRE", "IbcEOSrd", "IbcEOSwrt", "IbcEOScmp", "IbcEOSchar", "IbcPP2",
"IbcTIMING", "IbcDMA", "IbcSendLLO", "IbcSPollTime", "IbcPPollTime",
"IbcEndBitIsNormal", "IbcUnAddr", "IbcHSCableLength", "IbcIst", "IbcRsv",
"IbcLON", "IbcEOS"
```

The detailed documentation on these options is available at:

- Board Configuration Options: https://documentation.help/NI-488.2/func77jn.html
- Device Configuration Options: https://documentation.help/NI-488.2/func9vcj.html

```lua
-- Example 1: Disable Autopolling on controller interface 0
local stat, errmsg = gpib.ibconfig(0,"IbcAUTOPOLL",0)

-- Example 2: Change timeout on device devHandle to 10s 
--            see timeout table in ibdev() below
local stat, errmsg = gpib.ibconfig(devHandle,"IbcTMO",13)

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibdev()

Purpose: Open and initialize a GPIB device handle. The handle is used for all device-level functions.

```lua
local boardIndex = 0    -- Commonly used index of bus controller
local primaryAddr = 1   -- Primary GPIB address of remote device
local secondaryAddr = 0 -- No secondary GPIB address of remote device
local timeout = 11      -- Timeout 1 s (see table below)
local eoiMode = 1       -- Asserts GPIB End-or-Identify (EOI) line at end of
                        -- transfer
local eosMode = 0       -- No end-of-string character

-- Returns device handle and error message
local handle, errmsg = gpib.ibdev(boardIndex, primaryAddr, secondaryAddr, timeout, eoiMode, eosMode)

-- On success:
handle = <DEVICE_HANDLE>
errmsg = nil	-- no error message
-- On failure:
handle = nil	-- no device handle
errmsg = "Error code and detailed description"

-- Interactive example (without an GPIB adapter installed)
Lua 5.4.7  Copyright (C) 1994-2024 Lua.org, PUC-Rio
> gpib=require "lua4882"
> gpib.ibdev(0,3,0,3,1,0)
nil     ENEB:Non-existent interface board
```

The following timeout index values may be used.

| Index   | 0    | 1     | 2     | 3      | 4      | 5    | 6    | 7     | 8     |
| ------- | ---- | ----- | ----- | ------ | ------ | ---- | ---- | ----- | ----- |
| Timeout | none | 10 µs | 30 µs | 100 µs | 300 µs | 1 ms | 3 ms | 10 ms | 30 ms |

| Index   | 9      | 10     | 11   | 12   | 13   | 14   | 15    | 16    | 17     |
| ------- | ------ | ------ | ---- | ---- | ---- | ---- | ----- | ----- | ------ |
| Timeout | 100 ms | 300 ms | 1 s  | 3 s  | 10 s | 30 s | 100 s | 300 s | 1000 s |

### ibfind()

Purpose: Open and initialize a board or a user-configured device descriptor. This command works on both board-level and device-level.

```lua
-- Returns device handle and error message
local handle, errmsg = gpib.ibfind("GPIB0")

-- On success:
handle = <DEVICE_HANDLE>
errmsg = nil	-- no error message
-- On failure:
handle = nil	-- no device handle
errmsg = "Error code and detailed description"
```

### ibloc()

Purpose: Return a device to local operation, so that it can be operated at its front panel again. The next device-level function puts it back into remote mode.

```lua
local stat, errmsg = gpib.ibloc(devHandle)

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibonl()

Purpose: Place the device or controller interface online or offline.

```lua
-- Example 1: Enable device devHandle
local stat, errmsg = gpib.ibonl(devHandle,true)

-- Example 2: Disable device devHandle
local stat, errmsg = gpib.ibonl(devHandle,false)

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibrd()

Purpose: Read data from a device into a user buffer (device-level only).

Data may be read as contiguous ASCII-string, as table of single ASCII-characters, or as table of raw binary data. Actual number of bytes read may be less than the specified value. This usually happens when the addressed device raises the `END` line during transmission, indicating that no more data is available for transmission.

Without a number of bytes (or with `nil`) `ibrd()` reads until the device signals the end of its message: `local data, stat, errmsg = gpib.ibrd(devHandle)`. This is the best choice if the length of the answer is not known. The data is read in portions of 20480 bytes, and the timeout applies to each portion.

If the read operation ends with the error `EABO`, usually after a timeout, `ibrd()` returns the data received until then as an additional fourth result, in the same format as `data`: `local data, stat, errmsg, partial = gpib.ibrd(devHandle,16)`. It is empty if nothing was received. With all other errors `partial` is `nil`.

```lua
-- Example 1: read 16 bytes from device devHandle as contiguous string
local data, stat, errmsg = gpib.ibrd(devHandle,16)
-- On success:
data = "<SOME_ASCII_STRING>"
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
data = nil
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"

-- Example 2: read 12 bytes from device devHandle as table of ASCII-characters
--            devData = "ABc" : data[1]="A" data[2]="B" data[3]="c"
local data, stat, errmsg = gpib.ibrd(devHandle,12,"charTable")
-- On success:
data = <TABLE_OF_CHARACTERS>	-- with Lua 1-based indexing
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
data = nil
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"

-- Example 3: read 8 bytes from device devHandle as table of numbers (raw data)
--            devData = "ABc" : data[1]=0x41 data[2]=0x42 data[3]=0x63
local data, stat, errmsg = gpib.ibrd(devHandle,8,"binTable")
-- On success:
data = <TABLE_OF_NUMBERS>	-- with Lua 1-based indexing
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
data = nil
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibrsp()

Purpose: Conduct a serial poll (device-level only).

The Serial Poll Response Byte (SPRB) is presented as a Lua table with boolean values and descriptive keys for easy bitwise access.

```lua
-- Conduct serial poll on device devHandle.
local sprByte, stat, errmsg = gpib.ibrsp(devHandle)

-- On success:
sprByte = <SPRB_TABLE>	-- see below
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
sprByte = nil	-- no SPRB data available
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"

-- Serial Poll Response Byte bitwise access (<VARNAME>.bit0 ... <VARNAME>.bit7)
if sprByte.bit6 == true then
    -- If bit 6 (hex 40) of the response is set, the device is requesting service.
    -- Usage of bit6 defined in IEEE 488 standard.
    ...
else
    -- No service requested by device.
    ...
end

-- The whole byte as number (0 ... 255)
print(sprByte.value)
```

### ibtrg()

Purpose: Trigger selected device (device-level only).

```lua
-- Trigger device devHandle
local stat, errmsg = gpib.ibtrg(devHandle)

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibwait()

Purpose: Wait for GPIB events on board-level or device-level. Valid wait mask identifiers are:

```bash
"DCAS", "DTAS", "LACS", "TACS", "ATN", "CIC", "REM", "LOK", "CMPL", "RQS",
"SRQI", "END", "TIMO"
```

`ibwait()` accepts wait mask identifiers given as a single string value, as a table of string values, or as an integer value. The latter is useful for providing no wait mask at all by specifying `0` as argument. In this case `ibwait()` returns immediately with the updated `IBSTA` status info.

For GPIB devices the only valid wait masks are `TIMO`, `END`, `RQS`, and `CMPL`. GPIB controllers accept all wait masks except for `RQS`. Detailed wait mask information is available at https://documentation.help/NI-488.2/func3kfo.html.

```lua
-- Example 1: Wait for device devHandle requesting service
local stat, errmsg = gpib.ibwait(devHandle,"RQS")

-- Example 2: Wait for device devHandle requesting service or for timeout
-- Notice that more than one wait mask may be handed over when put into a Lua table.
local stat, errmsg = gpib.ibwait(devHandle,{"RQS","TIMO"})

-- Example 3: Returns immediately with the updated IBSTA status table.
local stat, errmsg = gpib.ibwait(devHandle,0)

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### ibwrt()

Purpose: Write data to a device from a user buffer (device-level only). The data is a Lua string and may contain any bytes, including zeros.

```lua
-- Write SCPI reset command to device devHandle
local bytes, stat, errmsg = gpib.ibwrt(devHandle,"*RST\n")
-- assumes \n message terminator

-- On success:
bytes = 5	-- 5 bytes written
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
bytes = nil
handle = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

### findLstn()

Purpose: Find the devices on the bus of a board. All primary and secondary addresses are tested, except the primary address of the board itself. The board must be Controller-In-Charge, therefore call [`sendIfc()`](#sendifc) before.

```lua
assert(select(2, gpib.sendIfc(0)) == nil)
local devices, stat, errmsg = gpib.findLstn(0)	-- board 0

-- On success:
devices = {{pad=5,sad=0},{pad=9,sad=96}}	-- addresses, sad=0: no secondary address
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
devices = nil
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"

-- Ask all devices for their name
for _,address in ipairs(devices) do
    local devHandle = assert(gpib.ibdev(0,address.pad,address.sad,11,1,0))
    gpib.ibwrt(devHandle,"*IDN?\n")
    print(address.pad,address.sad,gpib.ibrd(devHandle))
    gpib.ibonl(devHandle,false)
end
```

### readBlock()

Purpose: Read a complete message with a data block according to IEEE 488.2 and return the data in it. Many oscilloscopes and multimeters send measured curves in this format.

- `#42000<data>`: definite length, `4` is the number of digits of the length, `2000` the number of data bytes.
- `#0<data>`: indefinite length, the data ends with the message.

The header and the newline at the end are removed. Up to 25 characters before the `#` are skipped, for example `CURVE `. The device should mark the end with `EOI`. Do not use an end-of-string character (`eosMode` in `ibdev()`), because it can also be part of the data.

```lua
gpib.ibwrt(devHandle,"CURVE?\n")
local data, stat, errmsg, message = gpib.readBlock(devHandle)

-- On success:
data = "<BINARY_DATA>"	-- string with the data of the block
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
data = nil
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
message = "<RECEIVED_DATA>"	-- after EABO, or if the message is no valid block

-- Convert the data into numbers, here 16 bit with the high byte first
local values = {}
for i = 1, #data // 2 do
    values[i] = string.unpack(">i2",data,2 * i - 1)
end
```

If the message is not a valid block, `stat.ERR` is `false` and `errmsg` begins with `No data block`, `Incomplete data block` or `Unexpected data`.

### sendIfc()

Purpose: Reset the bus with the signal "interface clear" (board-level). The board becomes Controller-In-Charge and all devices stop talking and listening. The settings of the devices do not change.

```lua
local stat, errmsg = gpib.sendIfc(0)	-- board 0

-- On success:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = nil	-- no error message
-- On failure:
stat = <STATUS_TABLE>	-- see description for ibclr()
errmsg = "Error code and detailed description"
```

## Tests

The tests need no GPIB interface, a simulated driver replaces that of NI. They are run in the build folder:

```bash
cmake -DLUA4882_TESTS=ON .
cmake --build . --config Release
ctest -C Release --output-on-failure
```

## License

See https://github.com/OneLuaPro/lua4882/blob/master/LICENSE.
