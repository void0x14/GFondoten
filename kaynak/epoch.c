#define main program
#include "hazirla.c"
#undef main
#include <assert.h>
int main(int argc,char **argv){
 assert(argc==2);int f=open(argv[1],O_RDONLY);struct stat st;assert(f>=0&&!fstat(f,&st));
 file=argv[1];audit=true;Meta m={0};assert(process(-1,file,f,B(st.st_size),m));assert(unresolved==1);
}
