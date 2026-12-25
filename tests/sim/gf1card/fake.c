/* The files are where test_gf1_card.py puts them in the image: length, then bytes; length 0 is no such file. */
typedef unsigned char u8; typedef unsigned u32;
struct file { u32 length; u8 data[]; };
#define CFG ((const struct file *)0x404F9000)
#define LKG ((const struct file *)0x404FB000)
u32 at[3], wanted, opened, closed, wrong;
u32 new_text(u32, u32), old_text(u32, u32);
static int same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
u32 fake_open(const char *path, const char *mode) {
  u32 n = same(path, "A:\\FILMFX.CFG") ? 1 : same(path, "A:\\FILMFX.LKG") ? 2 : 0;
  if (!n || !same(mode, "rb")) wrong++;
  if (!n || !(n == 1 ? CFG : LKG)->length) return 0;
  at[n] = 0; opened++;
  return n;
}
int fake_read(u8 *to, u32 n) {
  const struct file *f = n == 1 ? CFG : LKG; u32 got = 0;
  if (n < 1 || n > 2 || (u32)to != 0x740114B8 || wanted > 0x2200) { wrong++; return 0; }
  while (got < wanted && at[n] < f->length) to[got++] = f->data[at[n]++];
  return got;
}
int fake_close(u32 n) { if (n < 1 || n > 2) wrong++; closed++; return 0; }
u32 compare_texts(void) {  /* how many characters differ, over every text in every language, but the eleven film mode texts */
  u32 differ = 0;
  for (u32 language = 0; language < 23; language++) {
    *(volatile u32 *)0x74133778 = language;
    for (u32 id = 0; id < 0xD36; id++) {
      if (id >= 0x168 && id <= 0x172) continue;
      for (u32 i = 0; i < 256; i++) {
        u32 c = old_text(id, i);
        if (new_text(id, i) != c) differ++;
        if (c == 3) break;
      }
    }
  }
  return differ;
}
