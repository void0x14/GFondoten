// TIFF 6.0 §2. Preserve existing value offsets, including MakerNote and thumbnail.
typedef struct{unsigned tag,type,count,value;} Tag;
static unsigned rebuild(Tiff t,unsigned old,unsigned pos,Tag *add,unsigned count){
 unsigned n=old?u16(t,t.p+old):0;
 if(pos+6+12*(n+count)>65527)return 0;
 U *dst=t.p+pos+2;
 unsigned used=0;
 for(unsigned j=0;j<n;j++){
 U *src=t.p+old+2+12*j;unsigned key=u16(t,src);bool keep=true;
 for(unsigned k=0;k<count;k++)if(key==add[k].tag)keep=false;
 if(keep){memcpy(dst+12*used,src,12);used++;}
 }
 for(unsigned k=0;k<count;k++){
 Tag a=add[k];unsigned j=used;
 while(j&&u16(t,dst+12*(j-1))>a.tag){memmove(dst+12*j,dst+12*(j-1),12);j--;}
 U *p=dst+12*j;w16(t,p,a.tag);w16(t,p+2,a.type);w32(t,p+4,a.count);w32(t,p+8,a.value);used++;
 }
 w16(t,dst-2,used);w32(t,dst+used*12,old?u32(t,t.p+old+2+n*12):0);
 return pos+6+12*used;
}
static unsigned exif(Tiff t,Meta m){
 if(!t.len){memcpy(t.p,"II*\0\0\0\0\0",8);t.len=8;}
 unsigned root=u32(t,t.p+4),ex=child(t,root,0x8769),pos=(t.len+1)&~1u;
 if(pos+64>65527||!valid(t,ex))return 0;
 memset(t.p+t.len,0,pos-t.len+64);
 memcpy(t.p+pos,m.date,20);memcpy(t.p+pos+20,*m.zone?m.zone:"+00:00",7);
 Tag fields[]={{0x9003,2,20,pos},{0x9011,2,7,pos+20},{0x9004,2,20,pos},{0x9012,2,7,pos+20}};
 unsigned sub=pos+28;
 pos=rebuild(t,ex,sub,fields,entry(t,ex,0x9004)?2:4);if(!pos)return 0;
 Tag main[3]={{0x8769,4,1,sub}};unsigned count=1;
 if(!entry(t,root,0x132))main[count++]=(Tag){0x132,2,20,sub-28};
 unsigned g=child(t,root,0x8825);
 if((m.lat||m.lon)&&!coordinates(t,g)){
 if(!valid(t,g)||pos+56>65527)return 0;
 unsigned shift=t.big?24:0;
 Tag fields[]={{0,1,4,t.big?0x02030000:0x00000302},
 {1,2,2,(unsigned)(m.lat<0?'S':'N')<<shift},{2,5,3,pos},
 {3,2,2,(unsigned)(m.lon<0?'W':'E')<<shift},{4,5,3,pos+24},
 {5,1,1,(unsigned)(m.alt<0)<<shift},{6,5,1,pos+48}};
 for(int i=0;i<2;i++){
 double angle=__builtin_fabs(i?m.lon:m.lat);
 uint64_t units=(uint64_t)(angle*36000000000.0+0.5);
 U *p=t.p+pos+i*24;w32(t,p,units/36000000000ULL);w32(t,p+4,1);
 w32(t,p+8,units/600000000%60);w32(t,p+12,1);
 w32(t,p+16,units%600000000);w32(t,p+20,10000000);
 }
 w32(t,t.p+pos+48,(unsigned)(__builtin_fabs(m.alt)*1000+0.5));w32(t,t.p+pos+52,1000);
 main[count++]=(Tag){0x8825,4,1,pos+56};
 pos=rebuild(t,g,pos+56,fields,7);if(!pos)return 0;
 }
 w32(t,t.p+4,pos);
 return rebuild(t,root,pos,main,count);
}
static _Thread_local U window[32768],readback[32768];

static bool block(int f,Bits pos,const U *p,Bits len){
 while(len){
  Bits z=len>B(sizeof readback)?B(sizeof readback):len;
  Bits sent=0;
  while(sent<z){
   ssize_t n=pwrite(f,p+N(sent),N(z-sent),N(pos+sent));
   if(n<0&&errno==EINTR)continue;
   need(n>0);
   sent+=B(n);
  }
  need(rd(f,readback,pos,z)&&equal(p,readback,z));
  pos+=z;p+=N(z);len-=z;
 }
 return true;
}

// Grow inside the original inode. Start at EOF so writes never clobber unread data.
static bool grow(int f,Bits size,Bits start,Bits delta){
 need(start<=size&&!(delta&7)&&delta<=UINT64_MAX-size);
 if(!delta)return true;
 need(fallocate(f,FALLOC_FL_KEEP_SIZE,N(size),N(delta))==0);
 while(size>start){
  Bits z=size-start>B(sizeof window)?B(sizeof window):size-start;
  size-=z;
  need(rd(f,window,size,z)&&block(f,size+delta,window,z));
 }
 return true;
}
static uint32_t crc(const U *p,Bits len){
 unsigned v=~0u;
 while(len){v^=*p++;for(int i=0;i<8;i++)v=(v>>1)^((0u-(v&1))&0xedb88320);len-=8;}
 return ~v;
}
static bool embed(int f,Bits size,Meta m,Tiff t,Bits at,Bits skip,Movie *v,U *h){
 need(at<=size&&skip<=size-at);
 if(v->count){
  uint64_t stamp=m.t+2082844800LL;
  U val[8];put(val,stamp>>32);put(val+4,stamp);
  for(int i=0;i<v->count;i++){
   Patch q=v->patch[i];
   need((q.width==64||(q.width==32&&stamp<=UINT32_MAX))&&q.pos<=size-q.width);
  }
  for(int i=0;i<v->count;i++){
   Patch q=v->patch[i];
   need(block(f,q.pos,val+8-N(q.width),q.width));
  }
  return true;
 }
 unsigned n=exif(t,m);need(n>0);
 if(h[0]==255){
  U prefix[]={255,225,(n+8)>>8,n+8,'E','x','i','f',0,0};
  Bits len=80+B(n);need(len>=skip);
  need(grow(f,size,at+skip,len-skip));
  return block(f,at,prefix,80)&&block(f,at+80,t.p,B(n));
 }
 if(!memcmp(h,"\211PNG",4)){
  need(size>=B(45)&&be(h+8)==13&&!memcmp(h+12,"IHDR",4));
  Bits p=at?at:B(33),len=B(n+12);need(len>=skip&&p>=B(33));
  memmove(t.p+8,t.p,n);put(t.p,n);memcpy(t.p+4,"eXIf",4);
  put(t.p+n+8,crc(t.p+4,B(n+4)));
  need(grow(f,size,p+skip,len-skip));
  return block(f,p,t.p,len);
 }
 need(size>=256&&!memcmp(h,"RIFF",4)&&B(le(h+4))+64==size&&!memcmp(h+8,"WEBP",4));
 U head[30]={0};memcpy(head,h,12);
 bool ext=!memcmp(h+12,"VP8X",4);
 if(ext){
  need(le(h+16)==10&&(!(h[20]&8)||skip));memcpy(head+12,h+12,18);
 }else{
  need(!skip&&!memcmp(h+12,"VP8 ",4)&&!memcmp(h+23,"\235\001*",3));
  memcpy(head+12,"VP8X\012",5);
  unsigned w=(h[26]+256*h[27])&16383,height=(h[28]+256*h[29])&16383;
  need(w&&height);w--;height--;memcpy(head+24,&w,3);memcpy(head+27,&height,3);
 }
 head[20]|=8;
 unsigned padded=n+(n&1);Bits len=64+B(padded),extra=ext?0:144;
 Bits p=at?at:size;need(len>=skip&&p>=(ext?240:96));
 Bits final=size+extra+len-skip;need(N(final)-8<=UINT32_MAX);
 unsigned riff=N(final)-8;memcpy(head+4,&riff,4);
 U chunk[8]="EXIF";memcpy(chunk+4,&n,4);t.p[n]=0;
 if(ext){need(grow(f,size,p+skip,len-skip));}
 else{
  need(fallocate(f,FALLOC_FL_KEEP_SIZE,N(size),N(extra+len))==0);
  need(grow(f,size,96,extra));
 }
 p+=extra;
 return block(f,p,chunk,64)&&block(f,p+64,t.p,B(padded))&&block(f,0,head,240);
}
static bool output(int d,const char *name,int src,Bits size,Meta m,Tiff t,Bits at,Bits skip,Movie *v,U *h){
 struct stat before,now;
 need(fstat(src,&before)==0&&S_ISREG(before.st_mode)&&before.st_nlink==1&&B(before.st_size)==size);
 int f=openat(d,name,O_RDWR|O_NOFOLLOW|O_NONBLOCK);
 need(f>=0);
 bool ok=flock(f,LOCK_EX|LOCK_NB)==0&&fstat(f,&now)==0&&
  now.st_dev==before.st_dev&&now.st_ino==before.st_ino&&now.st_nlink==1&&
  now.st_size==before.st_size&&now.st_ctim.tv_sec==before.st_ctim.tv_sec&&
  now.st_ctim.tv_nsec==before.st_ctim.tv_nsec;
 sigset_t set,prev;
 sigemptyset(&set);sigaddset(&set,SIGINT);sigaddset(&set,SIGTERM);sigaddset(&set,SIGHUP);
 if(ok&&pthread_sigmask(SIG_BLOCK,&set,&prev)==0){
  ok=embed(f,size,m,t,at,skip,v,h)&&fsync(f)==0;
  if(close(f))ok=false;
  pthread_sigmask(SIG_SETMASK,&prev,NULL);
 }else{close(f);ok=false;}
 need(ok);
 done++;changed++;return true;
}
