typedef unsigned char u8;typedef unsigned short u16;typedef unsigned u32;
static void outb(u8 v,u16 p){__asm__ volatile("outb %0,%1"::"a"(v),"d"(p));}
static u8 inb(u16 p){u8 v;__asm__ volatile("inb %1,%0":"=a"(v):"d"(p));return v;}
#define IX(n,p) static void n(u8 i,u8 v){outb(i,p);outb(v,p+1);}
IX(wab,0xfaa) IX(seq,0xca4) IX(gfx,0xcae) IX(crt,0xda4)
static u8 rseq(u8 i){outb(i,0xca4);return inb(0xca5);}
void body(void);
__attribute__((naked,section(".start"))) void _start(void){__asm__("jmp body");}
static const u8 si[19]={0,1,2,3,4,7,8,0xb,0xc,0xd,0xe,0xf,0x16,0x18,0x1b,0x1c,0x1d,0x1e,0x1f};
static const u8 sv[19]={1,1,0xf,0,0xe,0x13,0,0x6d,0x48,0x56,0x60,0x30,0x58,0x40,0x3e,0x23,0x3d,0x3b,0x20};
static const u8 cv[28]={0x5f,0x4f,0x50,0x84,0x53,0x9f,0x0b,0x3e,0,0x40,0,0,0,0,0,0,0xe5,0x87,0xdf,0xa0,0,0xe7,4,0xe3,0xff,0,0x90,0x22};
static const u8 gv[9]={0,0,0,0,0,0x40,5,0xf,0xff};
static const u8 av[21]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x41,0,0xf,0,0};
static void rs(void*d,u32 v,u32 n){__asm__ volatile("rep stosl":"+D"(d),"+c"(n):"a"(v):"memory");}
static void rm(void*d,const void*s,u32 n){__asm__ volatile("rep movsl":"+D"(d),"+S"(s),"+c"(n)::"memory");}
#define W 640
static void txt(int row,const char*p){volatile u16*v=(void*)(0xa0000+row*160);volatile u8*at=(void*)(0xa2000+row*160);while(*p){*v++=(u8)*p++;*at=0xe1;at+=2;}}
void body(void){ volatile u32*cnt=(void*)0x2f0000,*chk=(void*)0x2f0008;int pg=1;
 outb(0xe,0x68);outb(7,0x6a);outb(0x8f,0x6a);outb(6,0x6a);wab(2,0xf0);wab(3,3);outb(1,0xca3);
 gfx(0x33,0);gfx(0x31,4);gfx(0x31,0);seq(6,0x12);seq(0x12,0);
 for(int i=0;i<19;i++)seq(si[i],sv[i]);seq(0xf,(rseq(0xf)&0xdf)|0x20);
 outb(0xe3,0xca2);gfx(6,5);seq(0,3);crt(0x11,0x20);for(int i=0;i<28;i++)crt(i,cv[i]);for(int i=0;i<9;i++)gfx(i,gv[i]);
 inb(0xdaa);for(int i=0;i<21;i++){outb(i,0xca0);outb(av[i],0xca0);}inb(0xdaa);outb(0x20,0xca0);
 inb(0xca8);inb(0xca6);inb(0xca6);inb(0xca6);inb(0xca6);outb(0xe1,0xca6);outb(0xff,0xca6);
 gfx(9,0);gfx(0xa,0);gfx(0xb,0x21);seq(0x17,rseq(0x17)|0x44);seq(0x18,rseq(0x18)&0xbf);seq(1,1);
 volatile u16*f=(void*)0xf0000000u; u16*r=(void*)0x310000; if(pg){u32*pd=(void*)0x220000,*pt=(void*)0x221000,*q=(void*)0x230000;for(int i=0;i<1024;i++)pd[i]=0;for(int t=0;t<4;t++){pd[t]=(u32)(pt+t*1024)|7;for(int i=0;i<1024;i++)pt[t*1024+i]=((t*1024+i)<<12)|7;}pd[0xf0<<2]=(u32)q|7;for(int i=0;i<1024;i++)q[i]=(0xf0000000u+(i<<12))|7;__asm__ volatile("mov %0,%%cr3;mov %%cr0,%%eax;or $0x80000000,%%eax;mov %%eax,%%cr0;jmp 1f;1:"::"r"(pd):"eax");}
 f[5]=0x1234;f[6]=0x5678; *chk=f[5]|f[6]<<16;

 static const u32 rep[8]={0,4000,800,2400,4000,400000,600,1};
 static const char*const nm[8]={"VRAM SPEED TEST START","1 FILL DONE","2 XOR DONE","3 VRAM COPY DONE","4 RAM TO VRAM DONE","5 BITBLT DONE","6 MIXED SMALL DRAW DONE","END"};
 wab(3,2); for(int i=0;i<4000;i++)((volatile u8*)0xa0000)[i]=0; outb(0x0d,0x62); txt(0,nm[0]);
 for(int t=1;t<=6;t++){ *cnt=t; wab(3,3);
  for(u32 k=0;k<rep[t];k++){
  if(t==1){for(int y=0;y<300;y++)rs((void*)(f+y*W+100),k,200);}
  else if(t==2){for(int y=0;y<300;y++)for(int x=0;x<400;x++)f[y*W+100+x]^=(u16)k|1;}
  else if(t==3){for(int y=0;y<300;y++)rm((void*)(f+y*W+100),(void*)(f+(y+8)*W+108),200);}
  else if(t==4){for(int y=0;y<300;y++)rm((void*)(f+y*W+100),r+y*W,200);}
  else if(t==5){u32 w=800,h=300,d=100*2,s=(8*W+108)*2;{gfx(0x20,(w-1)&255);gfx(0x21,(w-1)>>8);gfx(0x22,(h-1)&255);gfx(0x23,(h-1)>>8);gfx(0x24,0);gfx(0x25,5);gfx(0x26,0);gfx(0x27,5);gfx(0x28,d);gfx(0x29,d>>8);gfx(0x2a,d>>16);gfx(0x2c,s);gfx(0x2d,s>>8);gfx(0x2e,s>>16);gfx(0x30,0);gfx(0x32,0xd);gfx(0x31,2);}}
  else for(int n=0;n<300;n++){u32 x0=(n*37)%600,y0=(n*53)%440;for(int y=0;y<16;y++)for(int x=0;x<8;x++)f[(y0+y)*W+x0+x]=(u16)(k+x);u32 w=32,h=16,d=((y0+8)*W+x0)*2,s=((y0+4)*W+x0+4)*2;{gfx(0x20,(w-1)&255);gfx(0x21,(w-1)>>8);gfx(0x22,(h-1)&255);gfx(0x23,(h-1)>>8);gfx(0x24,0);gfx(0x25,5);gfx(0x26,0);gfx(0x27,5);gfx(0x28,d);gfx(0x29,d>>8);gfx(0x2a,d>>16);gfx(0x2c,s);gfx(0x2d,s>>8);gfx(0x2e,s>>16);gfx(0x30,0);gfx(0x32,0xd);gfx(0x31,2);}}
  }
  wab(3,2); txt(t,nm[t]);
 }
 *cnt=7; txt(7,nm[7]); for(;;)__asm__("hlt");
}
