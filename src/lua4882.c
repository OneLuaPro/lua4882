/*
--------------------------------------------------------------------------------
MIT License

lua4882 - Copyright (c) 2024-2026 The OneLuaPro project authors.

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in 
the Software without restriction, including without limitation the rights to 
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all 
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

--------------------------------------------------------------------------------

National Instruments NI-488.2 API
Copyright (c) National Instruments 2001-2007. All Rights Reserved.
https://www.ni.com/en/about-ni/legal/software-license-agreement.html

--------------------------------------------------------------------------------
*/

#ifdef _WINDLL
#include <windows.h>
#define DLL __declspec(dllexport)
#else
#define DLL //empty
#endif

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#include <ni4882.h>

#include <stdio.h>

#define TRUE 1
#define FALSE 0
#define ASCIISTRING 0
#define CHARTABLE   1
#define BINTABLE    2
#define NUM_OPTIONS_IBCONFIG	26
#define READ_PORTION 20480	// bytes per call when reading until END
#define MAX_BLOCK_PREFIX 25	// bytes before the '#' of a data block
#define MAX_LISTENERS 1024	// more than 31 primary * 31 secondary addresses
#define LUA4882_VERSION "lua4882 1.3.0"

// Ibconfig() Ibask() options, taken from ni4882.h
const char optMnemonic[NUM_OPTIONS_IBCONFIG][18] = {
  "IbcPAD", "IbcSAD", "IbcTMO", "IbcEOT", "IbcPPC", "IbcREADDR", "IbcAUTOPOLL",
  "IbcSC", "IbcSRE", "IbcEOSrd", "IbcEOSwrt", "IbcEOScmp", "IbcEOSchar",
  "IbcPP2", "IbcTIMING", "IbcDMA", "IbcSendLLO", "IbcSPollTime", "IbcPPollTime",
  "IbcEndBitIsNormal", "IbcUnAddr", "IbcHSCableLength", "IbcIst", "IbcRsv",
  "IbcLON", "IbcEOS"};

const unsigned int optCode[NUM_OPTIONS_IBCONFIG] = {
  IbcPAD, IbcSAD, IbcTMO, IbcEOT, IbcPPC, IbcREADDR, IbcAUTOPOLL,
  IbcSC, IbcSRE, IbcEOSrd, IbcEOSwrt, IbcEOScmp, IbcEOSchar,
  IbcPP2, IbcTIMING, IbcDMA, IbcSendLLO, IbcSPollTime, IbcPPollTime,
  IbcEndBitIsNormal, IbcUnAddr, IbcHSCableLength, IbcIst, IbcRsv,
  IbcLON, IbcEOS};

#ifdef _WINDLL

//------------------------------------------------------------------------------
static const char* errorMnemonic(int err) {
  // Error messages corresponding to global variable iberr
  const char *msg;
  switch(err) {
  case EDVR:
    msg = "EDVR:System error";
    break;
  case ECIC:
    msg = "ECIC:Function requires GPIB board to be CIC";
    break;
  case ENOL:
    msg = "ENOL:Write function detected no Listeners";
    break;
  case EADR:
    msg = "EADR:Interface board not addressed correctly";
    break;
  case EARG:
    msg = "EARG:Invalid argument to function call";
    break;
  case ESAC:
    msg = "ESAC:Function requires GPIB board to be SAC";
    break;
  case EABO:
    msg = "EABO:I/O operation aborted";
    break;
  case ENEB:
    msg = "ENEB:Non-existent interface board";
    break;
  case EDMA:
    msg = "EDMA:Error performing DMA";
    break;
  case EOIP:
    msg = "EOIP:I/O operation started before previous operation completed";
    break;
  case ECAP:
    msg = "ECAP:No capability for intended operation";
    break;
  case EFSO:
    msg = "EFSO:File system operation error";
    break;
  case EBUS:
    msg = "EBUS:Command error during device call";
    break;
  case ESTB:
    msg = "ESTB:Serial poll status byte lost";
    break;
  case ESRQ:
    msg = "ESRQ:SRQ remains asserted";
    break;
  case ETAB:
    msg = "ETAB:The return buffer is full";
    break;
  case ELCK:
    msg = "ELCK:Address or board is locked";
    break;
  case EARM:
    msg = "EARM:The ibnotify Callback failed to rearm";
    break;
  case EHDL:
    msg = "EHDL:The input handle is invalid";
    break;
  case WCFG:
    msg = "WCFG:Configuration warning";
    break;
  case EWIP:
    msg = "EWIP:Wait already in progress on input ud";
    break;
  case ERST:
    msg = "ERST:The event notification was cancelled due to a reset of the interface";
    break;
  case EPWR:
    msg = "EPWR:The system or board has lost power or gone to standby";
    break;
  default:
    msg = "E???:Undocumented error code";
    break;
  }
  return msg;
}

//------------------------------------------------------------------------------
// State of the last NI-488.2 call in the calling thread
typedef struct {
  unsigned int sta;	// status bits
  unsigned int err;	// error code, valid if bit ERR is set in sta
  unsigned int cnt;	// number of bytes or, with EDVR, a system error code
} callState;

static callState getCallState(void) {
  // Ibsta(), Iberr() and Ibcnt() belong to the whole process, and calls in other
  // threads (Lanes) change them. Therefore use the copies of the calling thread.
  // Call this immediately after the NI-488.2 function: everything that allocates
  // memory in Lua may run a finalizer with other NI-488.2 calls.
  callState state;
  state.sta = ThreadIbsta();
  state.err = ThreadIberr();
  state.cnt = ThreadIbcnt();
  return state;
}

//------------------------------------------------------------------------------
static void pushErrmsg(lua_State *L, callState state) {
  // Pushes the error message on stack. With EDVR the count is an error code that
  // tells the exact reason.
  if (state.err == EDVR && state.cnt != 0) {
    char code[11];	// "0x" + 8 digits + '\0'
    snprintf(code,sizeof(code),"0x%08X",state.cnt);
    lua_pushfstring(L,"%s (%s)",errorMnemonic((int)state.err),code);
  }
  else {
    lua_pushstring(L,errorMnemonic((int)state.err));
  }
}

//------------------------------------------------------------------------------
static void pushIbsta(lua_State *L, unsigned int status){
  // Pushes content of Ibsta on stack (as table) as return value
  
  const char bitMnemonic[16][5] = {"DCAS","DTAS","LACS","TACS",
				   "ATN", "CIC", "REM", "LOK",
				   "CMPL","",    "",    "RQS",
				   "SRQI","END", "TIMO","ERR"};
  // build table
  lua_newtable(L);
  int top = lua_gettop(L);

  // push index/value-pairs on stack
  for (int i=0; i<16; i++) {
    // skip unused bits
    if (strcmp(bitMnemonic[i],"") == 0) continue;
    // push index
    lua_pushstring(L,bitMnemonic[i]);
    // push value
    lua_pushboolean(L,(status & (1 << i)) >> i);
    // assign table[index] = value
    lua_settable(L,top); // also pops processed index/value from stack
  }
}

//------------------------------------------------------------------------------
static int luaL_checkboolean(lua_State *L, int idx){
  // There is no luaL_checkboolean() in Lua. This is my lousy implementation.
  // https://www.lua.org/manual/5.4/manual.html#lua_toboolean
  if (lua_isboolean(L,idx)) {
    return lua_toboolean(L,idx);	// returns 0 or 1
  }
  else {
    return luaL_error(L,"bad argument in caller of luaL_checkboolean (boolean expected)");
  }
}

//------------------------------------------------------------------------------
static int lua4882_ibask(lua_State *L) {
  // Return information about software configuration parameters.
  // unsigned int ibask (int ud, int option, int *value)

  // Check number of arguments
  if (lua_gettop(L) != 2) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  const char *givenOptName = luaL_checkstring(L,2);
  int option = -1;	// init to impossible value
  if (strcmp(givenOptName,"IbaSerialNumber") == 0) {
    // the only option that can be read but not set
    option = IbaSerialNumber;
  }
  for (int i=0; option == -1 && i<NUM_OPTIONS_IBCONFIG; i++) {
    if (strcmp(optMnemonic[i],givenOptName) == 0) {
      // given option name is valid
      option = (int)optCode[i];
    }
  }
  if (option == -1) {
    // Given option not found.
    return luaL_error(L,"Unknown Ibask() option name.");
  }
  int optVal = 0;
  // Call C-function
  unsigned int status = ibask(descr,option,&optVal);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);				// nothing to return
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    if (option == IbaSerialNumber) {
      // All 32 bits belong to the number, it has no sign.
      lua_pushinteger(L,(lua_Integer)(unsigned int)optVal);
    }
    else {
      lua_pushinteger(L,optVal);		// Current option content
    }
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 3;
}

//------------------------------------------------------------------------------
static int lua4882_ibclr(lua_State *L){
  // Clear a specific device.
  // unsigned int ibclr (int ud)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  // Call C-function
  unsigned int status = ibclr(descr);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibconfig(lua_State *L) {
  // Change the software configuration input.
  // unsigned int ibconfig (int ud, int option, int value)

  // Check number of arguments
  if (lua_gettop(L) != 3) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  const char *givenOptName = luaL_checkstring(L,2);
  int givenOptIdx = -1;	// init to impossible value
  for (int i=0; i<NUM_OPTIONS_IBCONFIG; i++) {
    if (strcmp(optMnemonic[i],givenOptName) == 0) {
      // given option name is valid
      givenOptIdx = i;
      break;	// done here
    }
  }
  if (givenOptIdx == -1) {
    // Given option not found.
    return luaL_error(L,"Unknown Ibconfig() option name.");
  }
  int optArg = luaL_checkinteger(L,3);
  // Call C-function
  unsigned int status = ibconfig(descr,optCode[givenOptIdx],optArg);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibdev(lua_State *L) {
  // Open and initialize a device descriptor.
  // int ibdev (int BdIndx, int pad, int sad, int tmo, int eot, int eos)

  // Check number of arguments
  if (lua_gettop(L) != 6) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  int pad   = (int)luaL_checkinteger(L,2);
  int sad   = (int)luaL_checkinteger(L,3);
  int tmo   = (int)luaL_checkinteger(L,4);
  int eot   = (int)luaL_checkinteger(L,5);
  int eos   = (int)luaL_checkinteger(L,6);
  // Call C-function
  int handle = ibdev(descr, pad, sad, tmo, eot, eos);
  callState result = getCallState();
  // Error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);		// no handle or descriptor
    pushErrmsg(L,result);	// errmsg
  }
  else {
    // OK
    lua_pushinteger(L,handle);	// device descriptor
    lua_pushnil(L);		// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibfind(lua_State *L) {
  // Open and initialize a board or a user-configured device descriptor.
  // int ibfind (const char *udname)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  const char *udName = luaL_checkstring(L,1);
  // Call C-function
  int handle = ibfind(udName);
  callState result = getCallState();
  // Error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);		// no handle or descriptor
    pushErrmsg(L,result);	// errmsg
  }
  else {
    // OK
    lua_pushinteger(L,handle);	// device descriptor
    lua_pushnil(L);		// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibloc(lua_State *L) {
  // Go to local: enable the front panel of the device again.
  // unsigned int ibloc (int ud)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  // Call C-function
  unsigned int status = ibloc(descr);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibonl(lua_State *L) {
  // Place the device or interface online or offline.
  // unsigned int ibonl (int ud, int v)

  // Check number of arguments
  if (lua_gettop(L) != 2) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  int state = luaL_checkboolean(L,2);
  // Call C-function
  unsigned int status = ibonl(descr,state);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}
  
//------------------------------------------------------------------------------
static callState readData(lua_State *L, int descr, int untilEnd, size_t count,
			  unsigned int *status) {
  // Reads count bytes or, with untilEnd, everything until the device signals the
  // end of the message. Pushes the received data on stack as string, with an
  // error the data received before.
  callState result;
  luaL_Buffer buffer;
  if (untilEnd) {
    size_t len;
    luaL_buffinit(L,&buffer);
    do {
      char *portion = luaL_prepbuffsize(&buffer,READ_PORTION);
      *status = ibrd(descr,portion,READ_PORTION);
      result = getCallState();
      // With other errors than EABO the count is not reliable (EDVR: system
      // error code).
      len = (result.sta & ERR) && result.err != EABO ?
	0 : min(result.cnt,READ_PORTION);
      luaL_addsize(&buffer,len);
      // A portion that is not full is the last one, too: the end was an EOS byte,
      // which does not set END if option IbcEndBitIsNormal is zero.
    } while (!(result.sta & (ERR | END)) && len == READ_PORTION);
  }
  else {
    char *data = luaL_buffinitsize(L,&buffer,count);
    *status = ibrd(descr,data,count);
    result = getCallState();
    if (!(result.sta & ERR) || result.err == EABO) {
      luaL_addsize(&buffer,min(result.cnt,count));
    }
  }
  luaL_pushresult(&buffer);
  return result;
}

//------------------------------------------------------------------------------
static int pushReadError(lua_State *L, callState result, unsigned int status,
			 int data) {
  // Pushes the results of a failed read operation. After a timeout or a device
  // clear (EABO) the data at stack index data is the 4th result.
  lua_pushnil(L);				// no received data
  pushIbsta(L,status);				// IBSTA table
  pushErrmsg(L,result);				// errmsg
  if (result.err != EABO) return 3;
  lua_pushvalue(L,data);
  return 4;
}

//------------------------------------------------------------------------------
static void stringToTable(lua_State *L, int output) {
  // Replaces the string on top of the stack by a table with 1-based indexing
  size_t len;
  const char *data = lua_tolstring(L,-1,&len);
  lua_newtable(L);
  for (size_t i = 0; i < len; i++) {
    if (output == BINTABLE) {
      // binary data, make sure that just the byte is pushed
      lua_pushinteger(L,((lua_Integer)data[i]) & 0xff);
    }
    else {
      // ASCII character
      lua_pushlstring(L,&(data[i]),1);
    }
    lua_rawseti(L,-2,(lua_Integer)i+1);	// also pops value from stack
  }
  lua_remove(L,-2);			// the string
}

//------------------------------------------------------------------------------
static int lua4882_ibrd(lua_State *L) {
  // Read data from a device. Operation terminates normally when count bytes have
  // been received or END is received. Without count (none or nil) everything is
  // read until END.
  // unsigned int ibrd (int ud, void *rdbuf, size_t count)
  //
  // Additional option for configuring read data to Lua:
  // No option   : Return data as normal ASCII-string
  // "charTable" : Return data as separate ASCII-chars in table with 1-based
  //               indexing. str="ABc" -> t[1]="A" t[2]="B" t[3]="c"
  // "binTable"  : Return data as separate binary numbers in table with 1-based
  //               indexing. str="ABc" -> t[1]=0x41 t[2]=0x42 t[3]=0x63
  //
  // After a timeout the data received until then is the 4th result, in the same
  // format.

  // Check number of arguments
  int nArgs = lua_gettop(L);
  if (nArgs < 1 || nArgs > 3) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  int untilEnd = lua_isnoneornil(L,2);
  lua_Integer count = untilEnd ? 0 : luaL_checkinteger(L,2);
  luaL_argcheck(L,count >= 0,2,"number of bytes must not be negative");
  int output = ASCIISTRING;
  if (nArgs == 3) {
    const char *txtOption = luaL_checkstring(L,3);
    if (strcmp(txtOption,"charTable") == 0) {
      output = CHARTABLE;
    }
    else if (strcmp(txtOption,"binTable") == 0) {
      output = BINTABLE;
    }
    else {
      return luaL_error(L,"Optional 3rd argument must be either \"charTable\" or \"binTable\".");
    }
  }
  // Call C-function
  unsigned int status;
  callState result = readData(L,descr,untilEnd,(size_t)count,&status);
  if (output != ASCIISTRING) stringToTable(L,output);
  int data = lua_gettop(L);
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    return pushReadError(L,result,status,data);
  }
  // OK
  lua_pushvalue(L,data);			// received data
  pushIbsta(L,status);				// IBSTA table
  lua_pushnil(L);				// no errmsg
  return 3;
}

//------------------------------------------------------------------------------
static const char *findBlock(const char *msg, size_t len, const char **data,
			     size_t *dataLen) {
  // Finds the data of an IEEE 488.2 block in a complete message:
  //   #<n><n digits: length><data>	definite length
  //   #0<data><newline>		indefinite length, until the end
  // Returns NULL or an error message.
  size_t prefix = 0;
  while (prefix < len && prefix <= MAX_BLOCK_PREFIX && msg[prefix] != '#') {
    prefix++;
  }
  if (prefix >= len || prefix > MAX_BLOCK_PREFIX) {
    return "No data block: the message has no '#' at its beginning";
  }
  const char *pos = msg + prefix + 1;
  const char *end = msg + len;
  if (pos == end || *pos < '0' || *pos > '9') {
    return "No data block: there is no digit after '#'";
  }
  int nDigits = *pos++ - '0';
  if (nDigits == 0) {
    // indefinite length, the newline at the end does not belong to the data
    if (end > pos && end[-1] == '\n') end--;
    *data = pos;
    *dataLen = (size_t)(end - pos);
    return NULL;
  }
  size_t declared = 0;
  for (int i = 0; i < nDigits; i++, pos++) {
    if (pos == end || *pos < '0' || *pos > '9') {
      return "No data block: the length after '#' is not a number";
    }
    declared = declared * 10 + (size_t)(*pos - '0');	// at most 999999999
  }
  if ((size_t)(end - pos) < declared) {
    return "Incomplete data block: fewer bytes received than announced";
  }
  *data = pos;
  *dataLen = declared;
  // only the end of the line may follow
  for (pos += declared; pos < end; pos++) {
    if (*pos != '\n' && *pos != '\r') {
      return "Unexpected data after the data block";
    }
  }
  return NULL;
}

//------------------------------------------------------------------------------
static int lua4882_readBlock(lua_State *L) {
  // Read a message until END and return the data of the IEEE 488.2 block in it,
  // without header and newline. If the message is no such block, it is the 4th
  // result.

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  // Call C-function
  unsigned int status;
  callState result = readData(L,descr,TRUE,0,&status);
  int message = lua_gettop(L);
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    return pushReadError(L,result,status,message);
  }
  size_t len, dataLen = 0;
  const char *data = NULL;
  const char *msg = lua_tolstring(L,message,&len);
  const char *errmsg = findBlock(msg,len,&data,&dataLen);
  if (errmsg != NULL) {
    lua_pushnil(L);				// no data
    pushIbsta(L,status);			// IBSTA table
    lua_pushstring(L,errmsg);			// errmsg
    lua_pushvalue(L,message);			// the message as received
    return 4;
  }
  // OK
  lua_pushlstring(L,data,dataLen);		// data of the block
  pushIbsta(L,status);				// IBSTA table
  lua_pushnil(L);				// no errmsg
  return 3;
}

//------------------------------------------------------------------------------
static int lua4882_sendIfc(lua_State *L) {
  // Reset the bus with interface clear, the board becomes Controller-In-Charge.
  // void SendIFC (int boardID)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int board = (int)luaL_checkinteger(L,1);
  // Call C-function
  SendIFC(board);
  callState result = getCallState();
  // Result and error handling
  pushIbsta(L,result.sta);			// IBSTA table
  if (result.sta & ERR) {
    pushErrmsg(L,result);			// errmsg
  }
  else {
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_findLstn(lua_State *L) {
  // Find all devices on the bus. Returns a table of {pad=...,sad=...}, which can
  // be used for ibdev().
  // void FindLstn (int boardID, const Addr4882_t *padlist, Addr4882_t *resultlist,
  //                size_t limit)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int board = (int)luaL_checkinteger(L,1);
  // Search at all primary addresses except that of the board itself
  int boardPad = 0;
  ibask(board,IbaPAD,&boardPad);
  callState result = getCallState();
  size_t nFound = 0;
  Addr4882_t found[MAX_LISTENERS];
  if (!(result.sta & ERR)) {
    Addr4882_t padList[32];
    int n = 0;
    for (int pad = 0; pad <= 30; pad++) {
      if (pad != boardPad) padList[n++] = MakeAddr(pad,NO_SAD);
    }
    padList[n] = NOADDR;
    // Call C-function
    FindLstn(board,padList,found,MAX_LISTENERS);
    result = getCallState();	// result.cnt: number of addresses found
    nFound = min(result.cnt,MAX_LISTENERS);
  }
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);				// no devices
    pushIbsta(L,result.sta);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
    return 3;
  }
  // OK
  lua_newtable(L);
  for (size_t i = 0; i < nFound; i++) {
    lua_newtable(L);
    lua_pushinteger(L,GetPAD(found[i]));
    lua_setfield(L,-2,"pad");
    lua_pushinteger(L,GetSAD(found[i]));
    lua_setfield(L,-2,"sad");
    lua_rawseti(L,-2,(lua_Integer)i+1);
  }
  pushIbsta(L,result.sta);			// IBSTA table
  lua_pushnil(L);				// no errmsg
  return 3;
}

//------------------------------------------------------------------------------
static int lua4882_ibrsp(lua_State *L){
  // Conduct a serial poll.
  // unsigned int ibrsp (int ud, char *spr)

  const char bitMnemonic[8][5] ={"bit0","bit1","bit2","bit3","bit4","bit5",
    "bit6","bit7"};
  
  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  // Call C-function
  char response = 0x0;
  unsigned int status = ibrsp(descr,&response);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);				// no response byte
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    // build response byte table
    lua_newtable(L);
    int top = lua_gettop(L);
    // push index/value-pairs on stack
    for (int i=0; i<8; i++) {
      // push index
      lua_pushstring(L,bitMnemonic[i]);
      // push value
      lua_pushboolean(L,(response & (1 << i)) >> i);
      // assign table[index] = value
      lua_settable(L,top); // also pops processed index/value from stack
    }
    // the whole byte as number
    lua_pushinteger(L,(unsigned char)response);
    lua_setfield(L,top,"value");
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 3;
}

//------------------------------------------------------------------------------
static int lua4882_ibtrg(lua_State *L){
  // Trigger selected device.
  // unsigned int ibtrg (int ud)

  // Check number of arguments
  if (lua_gettop(L) != 1) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  // Call C-function
  unsigned int status = ibtrg(descr);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibwait(lua_State *L) {
  // Wait for GPIB events.
  // unsigned int ibwait (int ud, int mask)

  int waitMaskValue = 0x0;
  const char maskMnemonic[15][5] = {"DCAS","DTAS","LACS","TACS","ATN","CIC",
    "REM","LOK","CMPL","","","RQS","SRQI","END","TIMO"};
  
  // Check number of arguments
  if (lua_gettop(L) != 2) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  if (lua_isinteger(L,2)) {
    // General purpose wait mask given as integer value
    // Usefull for calls to ibwai(descr,0) which does nothing more than updating IBSTA
    waitMaskValue = (int)luaL_checkinteger(L,2);
  }
  else if (lua_isstring(L,2)) {
    // Just one single wait mask given as string identifier
    const char *waitMaskName = luaL_checkstring(L,2);
    int bitIdx = -1;	// init to impossible value
    for (int i=0; i<15; i++) {
      // skip unused bit positions
      if (strcmp(maskMnemonic[i],"") == 0) continue;
      // check current wait mask name
      if (strcmp(maskMnemonic[i],waitMaskName) == 0) {
	// given wait mask is valid
	bitIdx = i;
	break;	// done here
      }
    }
    if (bitIdx == -1) {
      // Wait mask name not found.
      return luaL_argerror(L,2,"Unknown wait mask name.");
    }
    // Generate actual wait mask
    waitMaskValue = (1 << bitIdx);
  }
  else if (lua_istable(L,2)) {
    // A table of several wait masks given as string identifiers
    size_t len = lua_rawlen(L, 2);
    if (len == 0) {
      return luaL_error(L,"2nd argument is a table of length 0.");
    }
    // Traverse table (https://www.lua.org/manual/5.4/manual.html#lua_next)
    lua_pushnil(L);
    while(lua_next(L,2) != 0) {
      // Key at index -2 (useless here)
      int key = (int)luaL_checkinteger(L,-2);
      // Value (the wait mask) at index -1
      const char *waitMaskName = luaL_checkstring(L,-1);
      // Pop useless key for next cycle
      lua_pop(L,1);
      // Check validity of current wait mask
      int bitIdx = -1;	// init to impossible value
      for (int i=0; i<15; i++) {
	// skip unused bit positions
	if (strcmp(maskMnemonic[i],"") == 0) continue;
	// check current wait mask name
	if (strcmp(maskMnemonic[i],waitMaskName) == 0) {
	  // given wait mask is valid
	  bitIdx = i;
	  break;	// done here
	}
      }
      // Abort if necessary
      if (bitIdx == -1) {
	// Wait mask name not found.
	return luaL_argerror(L,2,"Unknown wait mask name in table.");
      }
      // Apply current wait mask to waitMaskValue
      waitMaskValue |= (1 << bitIdx);
    }
  }
  else {
    return luaL_argerror(L,2,"Argument must be either a string, an integer or a table.");
  }
  // Call C-function
  unsigned int status = ibwait(descr,waitMaskValue);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 2;
}

//------------------------------------------------------------------------------
static int lua4882_ibwrt(lua_State *L) {
  // Write data to a device from a user buffer.
  // unsigned int ibwrt (int ud, const void *wrtbuf, size_t count)

  // Check number of arguments
  if (lua_gettop(L) != 2) {
    // bailing out
    return luaL_error(L,"Wrong number of arguments.");
  }
  // Check arguments
  int descr = (int)luaL_checkinteger(L,1);
  size_t txLen;		// binary data may contain zero bytes, no strlen()
  const char *txData = luaL_checklstring(L,2,&txLen);
  // Call C-function
  unsigned int status = ibwrt(descr,txData,txLen);
  callState result = getCallState();
  // Result and error handling
  if (result.sta & ERR) {
    // failed
    lua_pushnil(L);				// no number of bytes sent
    pushIbsta(L,status);			// IBSTA table
    pushErrmsg(L,result);			// errmsg
  }
  else {
    // OK
    lua_pushinteger(L,(lua_Integer)result.cnt);	// Number of bytes sent
    pushIbsta(L,status);			// IBSTA table
    lua_pushnil(L);				// no errmsg
  }
  return 3;
}

#else
// FIXME - non-_WINDLL not yet implemented
#endif

//------------------------------------------------------------------------------
static const struct luaL_Reg lua4882_metamethods [] = {
  {"__call", lua4882_ibask},
  {"__call", lua4882_ibclr},
  {"__call", lua4882_ibconfig},
  {"__call", lua4882_ibdev},
  {"__call", lua4882_ibfind},
  {"__call", lua4882_ibonl},
  {"__call", lua4882_ibrd},
  {"__call", lua4882_ibrsp},
  {"__call", lua4882_ibtrg},
  {"__call", lua4882_ibwait},
  {"__call", lua4882_ibwrt},
  {NULL, NULL}
};

static const struct luaL_Reg lua4882_funcs [] = {
  {"ibask",    lua4882_ibask},
  {"ibclr",    lua4882_ibclr},
  {"ibconfig", lua4882_ibconfig},
  {"ibdev",    lua4882_ibdev},
  {"ibfind",   lua4882_ibfind},
  {"ibloc",    lua4882_ibloc},
  {"ibonl",    lua4882_ibonl},
  {"ibrd",     lua4882_ibrd},
  {"ibrsp",    lua4882_ibrsp},
  {"ibtrg",    lua4882_ibtrg},
  {"ibwait",   lua4882_ibwait},
  {"ibwrt",    lua4882_ibwrt},
  {"findLstn", lua4882_findLstn},
  {"sendIfc",  lua4882_sendIfc},
  {"readBlock", lua4882_readBlock},
  {NULL, NULL}
};

DLL int luaopen_lua4882(lua_State *L){
  luaL_newlib(L, lua4882_funcs);
  luaL_newlib(L, lua4882_metamethods);
  lua_setmetatable(L, -2);
  lua_pushliteral(L,LUA4882_VERSION);
  lua_setfield(L,-2,"_VERSION");
  return 1;
}
//------------------------------------------------------------------------------
