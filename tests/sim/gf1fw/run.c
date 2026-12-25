/* Works through the steps of tests/gf1/fwsim.py and writes what they give to standard output. */
typedef unsigned char u8; typedef unsigned u32;
struct regs { u32 d0, d1, a0, a1; u8 *code; u32 stack[20]; };
void enter(struct regs *), back(void), put(const void *, u32);
extern u8 spy[], spy_at[], spy_stack[], spy_value[], spy_ret[], spy_end[];
extern u32 log_at; extern const u32 steps[];
enum { END, CALL, POKE, PEEK, SPY, LOG };
static u32 log[9 * 16384];
static void bytes(u8 *to, const u8 *from, u32 n) { while (n--) *to++ = *from++; }
static void word(u8 *to, u32 v) { bytes(to, (u8 *)&v, 4); }
static void call(const u32 *s) {  /* address, register list | frame << 8, d0, d1, a0, a1, number of stack words, stack words */
  static u8 code[16]; static struct regs r;
  r.d0 = s[2]; r.d1 = s[3]; r.a0 = s[4]; r.a1 = s[5]; r.code = code;
  for (u32 i = 0; i < 20; i++) r.stack[i] = i < s[6] ? s[7 + i] : 0;
  code[0] = 0xdd; word(code + 1, s[0] - (u32)code); code[5] = s[1]; code[6] = s[1] >> 8;      /* call address,[regs],frame */
  code[7] = 0xdc; word(code + 8, (u32)back - (u32)(code + 7));                                /* jmp back */
  enter(&r); put(&r.d0, 4); put(&r.a0, 4);
}
static void watch(const u32 *s) {  /* address, register list | frame << 8, value */
  static u8 copies[512][128]; static u32 used; u8 *c = copies[used++], *f = (u8 *)s[0]; const u32 frame = s[1] >> 8;
  bytes(c, spy, spy_end - spy);
  word(c + (spy_at - spy) + 2, s[0]); word(c + (spy_value - spy) + 2, s[2]);
  for (u32 i = 0; i < 4; i++) c[spy_stack - spy + 5 * i + 1] = frame + 4 + 4 * i;
  c[spy_ret - spy + 1] = s[1]; c[spy_ret - spy + 2] = frame;
  f[0] = 0xdc; word(f + 1, (u32)c - (u32)f);                                                  /* jmp c */
}
int main(void) {
  const u32 *s = steps; log_at = (u32)log;
  for (;;) switch (*s++) {
  default: return 0;
  case CALL: call(s); s += 7 + s[6]; break;
  case POKE: bytes((u8 *)s[0], (const u8 *)(s + 2), s[1]); s += 2 + (s[1] + 3) / 4; break;
  case PEEK: put((void *)s[0], s[1]); s += 2; break;
  case SPY: watch(s); s += 3; break;
  case LOG: { const u32 n = (log_at - (u32)log) / 4; put(&n, 4); put(log, n * 4); log_at = (u32)log; break; }
  }
}
