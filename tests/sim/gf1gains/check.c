/* The changed gain code against Panasonic's, over every film mode, adjustment, bracket and side. Exit 0: all agree. Where the
   table says 128 the gains must be the same to the bit, elsewhere the gain asked for, within rounding. */
typedef unsigned char u8; typedef short s16; typedef unsigned u32;
s16 R,B; int P; int old(void), new(void);
static u8 set[256], blk[16];
#define A(t,a) (*(volatile t*)(a))
int main(void){
  static const s16 g[][2]={{1024,1024},{1978,1441},{1328,2130},{600,4000}};
  A(u8*,0x7428749c)=set; A(u8*,0x742874a0)=blk; blk[0]=0x0b;
  const u8 *t=(const u8*)0x7bc7a006; u32 n=0;
  for(int m=0;m<=10;m++) for(P=0;P<2;P++) for(int k=0;k<9;k++) for(int s=0;s<3;s++){
    if(!P && (k||s)) continue;
    for(int ab=-10;ab<=10;ab++) for(int gm=-10;gm<=10;gm++) { const int q=(ab+gm+m+20)&3; {
      set[0x1e]=m; set[0xd]=k; A(s16,set+8)=ab; A(s16,set+10)=gm; A(u8,0x74275e3a)=s;
      R=g[q][0];B=g[q][1]; if(!old()) return 2; int r=R,b=B, x=A(u8,0x74275e3b), y=A(u8,0x74275e3c);
      A(u8,0x74275e3b)=77; A(u8,0x74275e3c)=77;
      R=g[q][0];B=g[q][1]; if(!new()) return 3;
      if(A(u8,0x74275e3b)!=x||A(u8,0x74275e3c)!=y) return 4;
      int tr=m<9?t[2*m]:128, tb=m<9?t[2*m+1]:128;
      if(tr==128 && R!=r) return 5; if(tb==128 && B!=b) return 6;
      /* what the clip at 4095 and the two roundings allow */
      int er=r*tr/128, eb=b*tb/128; if(er>4095)er=4095; if(eb>4095)eb=4095;
      int lim=q==3?48:24;
      if(r<4095 && (R>er+lim||R<er-lim)) return 7; if(b<4095 && (B>eb+lim||B<eb-lim)) return 8; n++; } } }
  return n==11u*28*441?0:9; }
