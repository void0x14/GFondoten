#define main tool_main
#include "hazirla.c"
#undef main
#include <assert.h>
#include <sys/mman.h>
int main(void){
 size_t page=sysconf(_SC_PAGESIZE);
 U *p=mmap(NULL,4*page,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
 assert(p!=MAP_FAILED&&!mprotect(p+page,page,PROT_NONE)&&!mprotect(p+3*page,page,PROT_NONE));
 for(unsigned n=1;n<=4096;n++){
  U *x=p+page-(n+7)/8,*y=x+2*page;
  assert(equal(x,y,n));
  y[(n-1)/8]=0x80u>>((n-1)%8);
  assert(!equal(x,y,n)&&equal(x,y,n-1));
  y[(n-1)/8]=0;
 }
 return munmap(p,4*page);
}
