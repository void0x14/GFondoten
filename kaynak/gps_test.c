#define main program
#include "hazirla.c"
#undef main
#include <assert.h>
int main(int argc,char **argv){
 assert(argc==2);int f=open(argv[1],O_RDONLY);struct stat st;assert(f>=0&&!fstat(f,&st));
 file=argv[1];U buf[70000];Tiff t={buf,0,false};Bits at,skip;assert(jpeg(f,B(st.st_size),buf,&t,&at,&skip));Meta m={.lat=10.125,.lon=-20.25,.alt=-12.345,.date="2020:01:01 00:00:00"};
 t.len=exif(t,m);assert(t.len);
 unsigned gps=child(t,u32(t,buf+4),0x8825);U *lat=entry(t,gps,2);assert(lat&&u32(t,buf+u32(t,lat+8)+4));assert(entry(t,gps,3)[8]=='W'&&entry(t,gps,5)[8]==1);
}
