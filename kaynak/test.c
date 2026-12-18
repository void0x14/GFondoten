#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
int main(void){
 char dir[]="/tmp/takeout-XXXXXX";
 extern char *mkdtemp(char*);
 assert(mkdtemp(dir));
 char path[512];
 snprintf(path,sizeof path,"%s/a(1).jpg",dir);
 unsigned char jpg[]={255,216,255,218,0,8,1,1,0,0,63,0,1,255,217};
 FILE *f=fopen(path,"wb");assert(f);fwrite(jpg,1,sizeof jpg,f);fclose(f);
 snprintf(path,sizeof path,"%s/a.jpg.supplemental-metadata(1).json",dir);
 f=fopen(path,"w");assert(f);fputs("{\"title\":\"a.jpg\",\"photoTakenTime\":{\"timestamp\":\"1609459200\"}}",f);fclose(f);
 if(!fork()){execl("./hazirla","hazirla",dir,NULL);_exit(127);}
 int s;wait(&s);assert(WIFEXITED(s)&&WEXITSTATUS(s)==0);
 snprintf(path,sizeof path,"%s-hazir/a(1).jpg",dir);f=fopen(path,"rb");assert(f);
 unsigned char b[4096];size_t n=fread(b,1,sizeof b,f);fclose(f);
 assert(n>sizeof jpg && memmem(b,n,"2021:01:01 00:00:00",19)&& !memcmp(b+n-sizeof jpg+2,jpg+2,sizeof jpg-2));
 unlink(path);snprintf(path,sizeof path,"%s-hazir",dir);rmdir(path);
 snprintf(path,sizeof path,"%s/a(1).jpg",dir);f=fopen(path,"rb");assert(f&&fread(b,1,sizeof b,f)==sizeof jpg&&!memcmp(b,jpg,sizeof jpg));fclose(f);unlink(path);
 snprintf(path,sizeof path,"%s/a.jpg.supplemental-metadata(1).json",dir);unlink(path);rmdir(dir);
}
