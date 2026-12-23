/* PVRTC1 2/4 bpp decoder -> RGBA8.  usage: pvrtc <bpp> <w> <h> <in> <out.rgba> */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef struct { int r,g,b,a; } C4;
static uint32_t *words; static int bw,bh,BW,BH,bpp;
static int tw(int x,int y){ /* morton, y in low bit, extra high bits of larger dim */
  int r=0,s=0,m=(bw<bh?bw:bh); for(int b=1;b<m;b<<=1){ if(y&b) r|=1<<s; s++; if(x&b) r|=1<<s; s++; }
  if(bw>bh){ r|=(x/m)<<s; } else if(bh>bw){ r|=(y/m)<<s; } return r; }
static uint32_t modw(int x,int y){ x=(x+bw)%bw; y=(y+bh)%bh; return words[tw(x,y)*2]; }
static uint32_t colw(int x,int y){ x=(x+bw)%bw; y=(y+bh)%bh; return words[tw(x,y)*2+1]; }
static C4 colA(uint32_t c){ C4 o; if(c&0x8000){o.r=(c>>10)&31;o.g=(c>>5)&31;o.b=(c&0x1e)|((c&0x1e)>>4);o.a=15;}
  else{o.a=(c>>11)&0xe;o.r=((c>>7)&0x1e)|((c>>11)&1);o.g=((c>>3)&0x1e)|((c>>7)&1);o.b=((c<<1)&0x1c)|((c>>2)&3);} return o; }
static C4 colB(uint32_t c){ C4 o; if(c&0x80000000u){o.r=(c>>26)&31;o.g=(c>>21)&31;o.b=(c>>16)&31;o.a=15;}
  else{o.a=(c>>27)&0xe;o.r=((c>>23)&0x1e)|((c>>27)&1);o.g=((c>>19)&0x1e)|((c>>23)&1);o.b=((c>>15)&0x1e)|((c>>19)&1);} return o; }
/* per-pixel modulation value (0..8) and punch flag for pixel (px,py) */
static int rawmod(int px,int py,int *pt){ /* returns value 0..8 for stored pixels; -1-mode for interpolated */
  int bx=(px%(BW*bw)+BW*bw)%(BW*bw)/BW, by=(py%(BH*bh)+BH*bh)%(BH*bh)/BH; int x=((px%BW)+BW)%BW, y=((py%BH)+BH)%BH;
  uint32_t m=modw(bx,by), c=colw(bx,by); int mode=c&1; *pt=0;
  if(bpp==4){ int v=(m>>(2*(y*4+x)))&3; if(!mode){ static const int t[4]={0,3,5,8}; return t[v]; } else { static const int t[4]={0,4,4,8}; if(v==2)*pt=1; return t[v]; } }
  if(!mode){ return ((m>>(y*8+x))&1)?8:0; }
  { int imode=1; if(m&1){ imode=(m&(1u<<20))?3:2; if(m&(1u<<21)) m|=(1u<<20); else m&=~(1u<<20); }
    if(m&2) m|=1; else m&=~1u;
    if(((x^y)&1)==0){ int idx=(y*8+x)/2; static const int t[4]={0,3,5,8}; return t[(m>>(2*idx))&3]; }
    return -imode; }
}
static int modval(int px,int py,int *pt){ int v=rawmod(px,py,pt); if(v>=0) return v; int d;
  int a,b,c,e; switch(-v){ case 1: a=rawmod(px,py-1,&d);b=rawmod(px,py+1,&d);c=rawmod(px-1,py,&d);e=rawmod(px+1,py,&d); return (a+b+c+e+2)/4;
  case 2: a=rawmod(px-1,py,&d);b=rawmod(px+1,py,&d); return (a+b+1)/2; default: a=rawmod(px,py-1,&d);b=rawmod(px,py+1,&d); return (a+b+1)/2; } }
int main(int argc,char**argv){
  bpp=atoi(argv[1]); int w=atoi(argv[2]),h=atoi(argv[3]); BW=bpp==4?4:8; BH=4;
  bw=w/BW; if(bw<2)bw=2; bh=h/BH; if(bh<2)bh=2;
  FILE*f=fopen(argv[4],"rb"); words=malloc(bw*bh*8); fread(words,8,bw*bh,f); fclose(f);
  uint8_t *o=malloc(w*h*4);
  for(int py=0;py<h;py++) for(int px=0;px<w;px++){
    /* block whose centre is top-left of the 2x2 group */
    int gx=(px-BW/2), gy=(py-BH/2); int bx0=(gx>=0?gx/BW:(gx-BW+1)/BW), by0=(gy>=0?gy/BH:(gy-BH+1)/BH);
    int fx=gx-bx0*BW, fy=gy-by0*BH; /* 0..BW-1 */
    C4 A[4],B[4]; for(int i=0;i<4;i++){ uint32_t c=colw(bx0+(i&1),by0+(i>>1)); A[i]=colA(c); B[i]=colB(c); }
    float wx=fx/(float)BW, wy=fy/(float)BH; float W[4]={(1-wx)*(1-wy),wx*(1-wy),(1-wx)*wy,wx*wy};
    float ca[4]={0},cb[4]={0};
    for(int i=0;i<4;i++){ ca[0]+=W[i]*A[i].r; ca[1]+=W[i]*A[i].g; ca[2]+=W[i]*A[i].b; ca[3]+=W[i]*A[i].a;
                          cb[0]+=W[i]*B[i].r; cb[1]+=W[i]*B[i].g; cb[2]+=W[i]*B[i].b; cb[3]+=W[i]*B[i].a; }
    int pt; int m=modval(px,py,&pt); uint8_t *q=o+(py*w+px)*4;
    for(int k=0;k<3;k++){ float v=(ca[k]*(8-m)+cb[k]*m)/8; q[k]=(uint8_t)(v*255/31+0.5f); }
    float a=(ca[3]*(8-m)+cb[3]*m)/8; q[3]=pt?0:(uint8_t)(a*255/15+0.5f);
  }
  f=fopen(argv[5],"wb"); fwrite(o,4,w*h,f); fclose(f); return 0;
}
