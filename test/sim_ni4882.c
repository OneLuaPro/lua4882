/*
  Simulated NI-488.2 driver for the tests of lua4882. It is linked instead of
  ni4882.obj, so that the tests need neither the driver nor a GPIB interface.

  Board 0 (primary address 0) has instruments at these addresses:

  pad  1  sends back what was written to it, with END at the last byte
  pad  2  like 1, but never sends END: reading ends with a timeout
  pad  3  like 1, but the end is an EOS byte that does not set END
  pad  4  reading fails with EDVR and a system error code as count
  pad 30, sad 96 and 97: only found by FindLstn()

  Board 1 has no devices, other boards do not exist. Ibsta(), Iberr() and Ibcnt()
  are missing on purpose: they are not safe in programs with several threads.
*/

#include <stdlib.h>
#include <string.h>

#include <ni4882.h>

#define FIRST_UD 32
#define NUM_DEVICES 5

#ifdef _MSC_VER
#define THREAD_LOCAL __declspec(thread)
#else
#define THREAD_LOCAL __thread
#endif

static THREAD_LOCAL unsigned int threadSta, threadErr, threadCnt;

static struct {
  char *data;		// message to be read
  size_t len, pos;
} device[NUM_DEVICES];	// index: primary address

//------------------------------------------------------------------------------
unsigned int NI488CC ThreadIbsta(void) { return threadSta; }
unsigned int NI488CC ThreadIberr(void) { return threadErr; }
unsigned int NI488CC ThreadIbcnt(void) { return threadCnt; }

static unsigned int done(unsigned int sta, size_t cnt) {
  threadSta = CMPL | sta;
  threadErr = 0;
  threadCnt = (unsigned int)cnt;
  return threadSta;
}

static unsigned int fail(unsigned int err, size_t cnt) {
  threadSta = CMPL | ERR | (err == EABO ? TIMO : 0);
  threadErr = err;
  threadCnt = (unsigned int)cnt;
  return threadSta;
}

static int padOf(int ud) {
  // Returns 0 if ud is not the descriptor of a device
  return ud > FIRST_UD && ud < FIRST_UD + NUM_DEVICES ? ud - FIRST_UD : 0;
}

static unsigned int check(int ud) {
  return padOf(ud) || ud == 0 || ud == 1 ? done(0,0) : fail(EHDL,0);
}

//------------------------------------------------------------------------------
int NI488CC ibdev(int board, int pad, int sad, int tmo, int eot, int eos) {
  (void)sad; (void)tmo; (void)eot; (void)eos;
  if (board != 0 && board != 1) fail(ENEB,0);
  else if (pad < 1 || pad >= NUM_DEVICES) fail(EARG,0);
  else {
    done(0,0);
    return FIRST_UD + pad;
  }
  return -1;
}

int NI488CC ibfindA(const char *name) {
  if (strcmp(name,"GPIB0") == 0) {
    done(0,0);
    return 0;
  }
  fail(EDVR,0xE0140035);	// unknown name, as the real driver
  return -1;
}

unsigned int NI488CC ibwrt(int ud, const void *buf, size_t cnt) {
  int pad = padOf(ud);
  if (!pad) return fail(EHDL,0);
  free(device[pad].data);
  device[pad].data = malloc(cnt + 1);
  if (device[pad].data == NULL) abort();
  memcpy(device[pad].data,buf,cnt);
  device[pad].len = cnt;
  device[pad].pos = 0;
  return done(0,cnt);
}

unsigned int NI488CC ibrd(int ud, void *buf, size_t cnt) {
  int pad = padOf(ud);
  if (!pad) return fail(EHDL,0);
  if (pad == 4) return fail(EDVR,0xE1060071);
  size_t rest = device[pad].len - device[pad].pos;
  size_t n = cnt < rest ? cnt : rest;
  if (n > 0) memcpy(buf,device[pad].data + device[pad].pos,n);
  device[pad].pos += n;
  if (rest == 0 || (pad == 2 && n < cnt)) return fail(EABO,n);
  return done(pad == 1 && n == rest ? END : 0,n);
}

unsigned int NI488CC ibask(int ud, int option, int *value) {
  if (check(ud) & ERR) return threadSta;
  if (option == IbaSerialNumber) *value = (int)0x81234567;
  else if (option == IbaPAD) *value = padOf(ud);
  else *value = option;
  return threadSta;
}

unsigned int NI488CC ibrsp(int ud, char *spr) {
  *spr = (char)0xC1;
  return check(ud);
}

unsigned int NI488CC ibconfig(int ud, int option, int v) {
  (void)option; (void)v;
  return check(ud);
}

unsigned int NI488CC ibonl(int ud, int v) {
  (void)v;
  return check(ud);
}

unsigned int NI488CC ibwait(int ud, int mask) {
  (void)mask;
  return check(ud);
}

unsigned int NI488CC ibclr(int ud) { return check(ud); }
unsigned int NI488CC ibloc(int ud) { return check(ud); }
unsigned int NI488CC ibtrg(int ud) { return check(ud); }

//------------------------------------------------------------------------------
void NI488CC SendIFC(int board) {
  if (board == 0 || board == 1) done(CIC,0);
  else fail(ENEB,0);
}

void NI488CC FindLstn(int board, const Addr4882_t *list, Addr4882_t *found,
		      size_t limit) {
  size_t n = 0;
  if (board == 1) {
    fail(EBUS,0);
    return;
  }
  for (; *list != NOADDR; list++) {
    int pad = GetPAD(*list);
    if (pad == 0 || n + 2 > limit) {
      // the board itself must not be asked
      fail(EARG,0);
      return;
    }
    if (pad < NUM_DEVICES) found[n++] = *list;
    if (pad == 30) {
      found[n++] = MakeAddr(30,96);
      found[n++] = MakeAddr(30,97);
    }
  }
  done(CIC,n);
}
