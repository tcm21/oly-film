/* The changed black level code against Panasonic's, over every film mode, shooting mode and level, and the flag that makes the level 0.
   Exit 0: green and the other registers are always the same; red and blue move by the table's step, and only when they should. */
typedef unsigned char u8; typedef unsigned short u16; typedef short s16; typedef unsigned u32;
u8 set[256]; int old(void), new(void);
#define A(t,a) (*(volatile t*)(a))
#define REG(n) A(u16,0x9c001840+2*(n))
int main(void){
  static const u16 level[]={0x200,0x100,0x3ff,0};
  const s16 *t=(const s16*)TABLE; u32 n=0;
  if(TABLE&1) return 10;
  for(int m=0;m<256;m++) for(int s=0;s<256;s++) for(int f=0;f<2;f++) { const int k=(m+s)&3; {
    for(int i=0;i<256;i++) set[i]=(u8)(i*7+m);
    A(u16,set+0x1c)=level[k]; set[0x23]=f; A(u8,0x74276bc8)=s; A(u8,0x74276e4e)=m;
    for(int i=0;i<4;i++) REG(i)=0xdead; A(u16,0x9c001e94)=A(u16,0x9c001000)=0xdead;
    if(!old()) return 2;
    u16 r[4]; for(int i=0;i<4;i++) r[i]=REG(i); u16 x=A(u16,0x9c001e94), y=A(u16,0x9c001000);
    for(int i=0;i<4;i++) REG(i)=0xdead; A(u16,0x9c001e94)=A(u16,0x9c001000)=0xdead;
    if(!new()) return 3;
    if(A(u16,0x9c001e94)!=x||A(u16,0x9c001000)!=y) return 4;
    if(r[0]!=(f?0:level[k])||r[1]!=r[0]||r[2]!=r[0]||r[3]!=r[0]) return 5;
    const int on=m<9&&s!=0x44&&r[0];
    if(REG(0)!=r[0]||REG(3)!=r[3]) return 6;
    if(REG(2)!=(u16)(r[2]+(on?t[2*m]:0))) return 7;
    if(REG(1)!=(u16)(r[1]+(on?t[2*m+1]:0))) return 8; n++; } }
  return n==131072u?0:9; }
