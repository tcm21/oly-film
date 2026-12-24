/* The changed exposure index against Panasonic's, for every shooting mode, film mode and My Color effect. Exit 0: a film mode
   in MODES gets 12 (no shift) outside scene modes and My Color, and everything else is as before. */
typedef unsigned char u8;
#define B(a) (*(volatile u8*)(a))
void old(void), new(void);
static int run(void (*f)(void)){ B(0x74283962)=77; f(); return B(0x74283962); }
int main(void){
  static const u8 shift[11]={12,12,12,13,12,11,12,12,9,12,12};
  unsigned n=0;
  for(int s=0;s<256;s++) for(int m=0;m<11;m++) for(int e=0;e<10;e++){
    int own = s==0xc||s==0x20||s==0x21||s==0x43||s==0x1e||s==0x30||s==0x44;
    B(0x74276bc8)=s; B(0x74276e4e)=m; B(0x74276e82)=e;
    int was=run(old), is=run(new);
    if(!own && was!=shift[m]) return 2;
    if(is!=(!own && (MODES>>m&1) ? 12 : was)) return 3;
    if(B(0x74276bc8)!=s||B(0x74276e4e)!=m||B(0x74276e82)!=e) return 4;
    n++; }
  return n==256u*11*10?0:5; }
