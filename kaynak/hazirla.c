#define _GNU_SOURCE
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <linux/falloc.h>
#include <signal.h>
#include <pthread.h>
#include <stdatomic.h>
typedef unsigned char U;
typedef uint64_t Bits;
#define B(n) ((Bits)(n)<<3)
#define N(b) ((b)>>3)
#define need(x) do{if(!(x)){fprintf(stderr,"HATA %s (%d) %s\n",file,__LINE__,#x);return false;}}while(0)
static _Thread_local const char *file;
static atomic_int unresolved,changed,total,matched,edited,orphans,errors,gps,done,missing,existing,different;
static bool audit;
static bool ends(const char *s,const char *t){return strlen(s)>=strlen(t)&&!strcasecmp(s+strlen(s)-strlen(t),t);}
// The last partial octet is compared most significant bit first.
static inline bool equal(const U *a,const U *b,Bits bits){
 unsigned ok;
 __asm__ volatile(
  "xor %[ok],%[ok]\n\t"
  "1: cmp $1024,%[n]; jb 2f\n\t"
  "vmovdqu 0(%[x]),%%ymm0; vmovdqu 32(%[x]),%%ymm1\n\t"
  "vmovdqu 64(%[x]),%%ymm2; vmovdqu 96(%[x]),%%ymm3\n\t"
  "vpxor 0(%[y]),%%ymm0,%%ymm0; vpxor 32(%[y]),%%ymm1,%%ymm1\n\t"
  "vpxor 64(%[y]),%%ymm2,%%ymm2; vpxor 96(%[y]),%%ymm3,%%ymm3\n\t"
  "vpor %%ymm0,%%ymm1,%%ymm1; vpor %%ymm2,%%ymm3,%%ymm3\n\t"
  "vpor %%ymm1,%%ymm3,%%ymm3; vptest %%ymm3,%%ymm3; jnz 5f\n\t"
  "add $128,%[x]; add $128,%[y]; sub $1024,%[n]; jmp 1b\n\t"
  "2: mov %[n],%%rcx; shr $3,%%rcx; jz 3f\n\t"
  "repe cmpsb; jne 5f\n\t"
  "3: and $7,%[n]; jz 4f\n\t"
  "mov $8,%%ecx; sub %k[n],%%ecx\n\t"
  "mov (%[x]),%%al; xor (%[y]),%%al; shr %%cl,%%al; jnz 5f\n\t"
  "4: inc %[ok]\n\t"
  "5: nop"
  : [ok]"=&r"(ok),[x]"+&S"(a),[y]"+&D"(b),[n]"+&r"(bits)
  :: "rax","rcx","cc","memory","ymm0","ymm1","ymm2","ymm3");
 return ok;
}
static inline uint32_t be(const U *p){uint32_t v;__asm__("movbe %1,%0":"=r"(v):"m"(*(const U(*)[4])p));return v;}
static inline void put(U *p,uint32_t v){__asm__("movbe %1,%0":"=m"(*(U(*)[4])p):"r"(v));}
static inline uint32_t le(const U *p){uint32_t x;memcpy(&x,p,4);return x;}
static bool rd(int fd,U *p,Bits pos,Bits len){return !(pos%8||len%8)&&pread(fd,p,N(len),N(pos))==(ssize_t)N(len);}
typedef struct{bool found,has,fix;char zone[8];time_t t;char date[32];double lat,lon,alt;} Meta;
static char *field(char *s,const char *name){
 char *p=s?strstr(s,name):NULL;
 if(!p)return NULL;
 p+=strlen(name);p+=strspn(p," \t\r\n");if(*p++!=':')return NULL;return p+strspn(p," \t\r\n");
}
static _Thread_local int json_dir=-1;
static int open_json(int d,const char *path){
 int f=openat(d,path,O_RDONLY|O_NOFOLLOW);
 if(f<0&&errno==ENOENT&&json_dir>=0)
  f=openat(json_dir,path,O_RDONLY|O_NOFOLLOW);
 return f;
}
static bool side(int d,const char *name,Meta *m){
 char path[512],title[512],json[32768],num[32]="";
 strcpy(title,name);
 for(int i=0;i<3;i++){
 if(i==1){
 char *dot=strrchr(title,'.'),*l=strrchr(title,'(');
 if(!dot||!l||dot<=l+2||dot[-1]!=')'||dot-l>=32||strspn(l+1,"0123456789")!=(size_t)(dot-l-2))continue;
 memcpy(num,l,dot-l);memmove(l,dot,strlen(dot)+1);
 }
 if(i==2){
 strcpy(title,name);num[0]=0;char *dot=strrchr(title,'.');if(!dot)continue;
 *dot=0;int k=ends(title,"-düzenlendi")?strlen("-düzenlendi"):ends(title,"-edited")?7:0;
 if(!k)continue;
 *dot=46;memmove(dot-k,dot,strlen(dot)+1);
 }
 snprintf(path,sizeof path,"%s.supplemental-metadata%s.json",title,num);
 int f=open_json(d,path);
 if(f<0){snprintf(path,sizeof path,"%s%s.json",title,num);f=open_json(d,path);}
 if(f<0)continue;
 ssize_t n=read(f,json,sizeof json);close(f);need(n>0&&(size_t)n<sizeof json);json[n]=0;
 char *a=field(json,"\"title\""),*t=field(field(json,"\"photoTakenTime\""),"\"timestamp\"");
 need(a&&*a=='"'&&!strncmp(a+1,title,strlen(title))&&a[1+strlen(title)]=='"');
 need(t&&*t=='"');char *end;m->t=strtoll(t+1,&end,10);need(end>t+1&&*end=='"'&&m->t>=-2082844800LL&&m->t<253402300800LL);
 struct tm tm;need(gmtime_r(&m->t,&tm)&&strftime(m->date,32,"%Y:%m:%d %H:%M:%S",&tm)==19);
 char *g=field(json,"\"geoData\"");
 if(g){char *x=field(g,"\"latitude\""),*y=field(g,"\"longitude\""),*z=field(g,"\"altitude\"");need(x&&y&&z);
 m->lat=strtod(x,NULL);m->lon=strtod(y,NULL);m->alt=strtod(z,NULL);
 need(m->lat>=-90&&m->lat<=90&&m->lon>=-180&&m->lon<=180&&m->alt>=-100000&&m->alt<=100000);
 if(m->lat||m->lon)gps++;}
 if(i==2)edited++;
 m->found=true;matched++;return true;
 }
 return true;
}
static void checkjson(int d,const char *name){
 char base[512];strcpy(base,name);char *p=strstr(base,".supplemental-metadata");
 if(!p)p=base+strlen(base)-5;
 char *num=strstr(base,".supplemental-metadata")?p+strlen(".supplemental-metadata"):p;
 if(strstr(base,".supplemental-metadata")&&*num=='('){
 char *last=strrchr(num,')');if(!last)return;last[1]=0;*p=0;char *dot=strrchr(base,'.');if(!dot)return;
 char tmp[512];snprintf(tmp,sizeof tmp,"%s%s",num,dot);strcpy(dot,tmp);
 }else *p=0;
 if(faccessat(d,base,F_OK,0)){orphans++;printf("MEDYA? %s\n",base);}
}
#include "ayrim.h"
static bool process(int d,const char *name,int f,Bits size,Meta m);
static void walk(int d);
typedef struct {int d;} Job;
static _Thread_local bool worker;
static void *run(void *arg){
 Job j=*(Job*)arg;worker=true;walk(j.d);return NULL;
}
static void walk(int d){
pthread_t thread;Job task;bool running=false;
 DIR *dir=fdopendir(d);if(!dir){errors++;return;}
 int prev=json_dir;json_dir=metadata_dir(d,false);
 if(!split&&json_dir>=0){
  DIR *other=fdopendir(dup(json_dir));
  if(other){
   struct dirent *j;
   while((j=readdir(other)))if(ends(j->d_name,".json"))checkjson(d,j->d_name);
   closedir(other);
  }else errors++;
 }
 struct dirent *e;
 while((e=readdir(dir))){
 char *name=e->d_name;if(!strcmp(name,".")||!strcmp(name,".."))continue;
 struct stat st;if(fstatat(d,name,&st,AT_SYMLINK_NOFOLLOW)){errors++;continue;}
 if(S_ISDIR(st.st_mode)){
 int sub=openat(d,name,O_DIRECTORY|O_NOFOLLOW|O_RDONLY);
 if(sub<0){errors++;continue;}
 if(!worker&&!running){task=(Job){sub};pthread_attr_t attr;pthread_attr_init(&attr);pthread_attr_setstacksize(&attr,524288);running=!pthread_create(&thread,&attr,run,&task);pthread_attr_destroy(&attr);if(running)continue;}
 bool was=worker;worker=true;walk(sub);worker=was;if(running){pthread_join(thread,NULL);running=false;}continue;}
 if(!S_ISREG(st.st_mode)){errors++;continue;}
 if(ends(name,".json")){if(!split)checkjson(d,name);continue;}
 if(split)continue;
 total++;file=name;Meta m={0};int f=openat(d,name,O_RDONLY|O_NOFOLLOW);
 if(f<0||!side(d,name,&m)||!process(d,name,f,B(st.st_size),m))errors++;
 if(f>=0)close(f);
 }
 if(running){pthread_join(thread,NULL);}
 if(json_dir>=0)close(json_dir);
 json_dir=prev;
 if(!audit&&*album_root)separate(dir);
 closedir(dir);
}
int main(int argc,char **argv){
 audit=argc==3&&!strcmp(argv[1],"--kontrol");
 split=argc==3&&!strcmp(argv[1],"--ayir");
 if(!audit&&!split&&(argc!=2||argv[1][0]==45)){fprintf(stderr,"Kullanım: %s [--kontrol | --ayir] dizin\n",argv[0]);return 2;}
 char src[PATH_MAX];if(!realpath(argv[argc-1],src)||!strcmp(src,"/"))return 2;
 int d=open(src,O_DIRECTORY|O_RDONLY);if(d<0)return 2;
 select_root(src);
 if(split&&!*album_root){close(d);return 2;}
 walk(d);
if(!audit)fprintf(stderr,"Taşınan JSON=%d hata=%d\n",moved,errors);
 if(split)return errors?1:0;
 fprintf(stderr,"medya=%d eşleşen=%d düzenlenmiş=%d GPS=%d medyasız=%d tarih_yok=%d tarih_var=%d farklı=%d yazılan=%d hata=%d\n",total,matched,edited,gps,orphans,missing,existing,different,done,errors);
 fprintf(stderr,"değişen=%d tarihsiz=%d\n",changed,unresolved);return errors?1:unresolved?3:0;
}
#include "media.h"
#include "write.h"
