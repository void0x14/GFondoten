typedef struct {U *p; unsigned len; bool big;} Tiff;
static unsigned u16(Tiff t,const U *p){return t.big?p[0]*256u+p[1]:p[1]*256u+p[0];}
static unsigned u32(Tiff t,const U *p){return t.big?be(p):le(p);}
static void w16(Tiff t,U *p,unsigned x){p[t.big]=x;p[!t.big]=x>>8;}
static void w32(Tiff t,U *p,unsigned x){if(t.big)put(p,x);else memcpy(p,&x,4);}
static bool valid(Tiff t,unsigned off){return !off||(off>=8&&off<=t.len-6&&u16(t,t.p+off)<=(t.len-off-6)/12);}
static U *entry(Tiff t,unsigned off,unsigned tag){
 if(!off||!valid(t,off))return NULL;
 U *p=t.p+off;unsigned count=u16(t,p);
 for(unsigned i=0;i<count;i++)if(u16(t,p+2+12*i)==tag)return p+2+12*i;
 return NULL;
}
static unsigned child(Tiff t,unsigned off,unsigned tag){
 U *p=entry(t,off,tag);return p?u32(t,p+8):0;
}
static char *strtag(Tiff t,unsigned off,unsigned tag,unsigned len){
 U *p=entry(t,off,tag);if(!p||u16(t,p+2)!=2||u32(t,p+4)<len)return NULL;
 unsigned n=u32(t,p+8);if(n>t.len||len>t.len-n||t.p[n+len-1])return NULL;
 return (char*)t.p+n;
}
typedef struct{Bits pos;unsigned width;} Patch;
static bool coordinates(Tiff t,unsigned g){
 if(!g||!valid(t,g))return false;
 for(int tag=2;tag<=4;tag+=2){
 U *p=entry(t,g,tag);
 if(!p||u16(t,p+2)!=5||u32(t,p+4)!=3||t.len<24)return false;
 unsigned pos=u32(t,p+8);if(pos>t.len-24)return false;
 for(unsigned j=4;j<24;j+=8)if(!u32(t,t.p+pos+j))return false;
 }
 return true;
}
// Android single-recording description inside the MP4 udta metadata.
static time_t recorded(U *p,size_t n){
 const char marker[]="[{\"creationDate\":\"";
 U *q=memmem(p,n,marker,sizeof marker-1);
 if(!q||q<p+16||memcmp(q-12,"data",4)||be(q-8)!=1)return 0;
 unsigned len=be(q-16);
 if(len<64||len>n-(size_t)(q-p)+16||memcmp(q+len-18,"}]",2))return 0;
 char *s=(char*)q;s[len-17]=0;
 if(strstr(s,"},{")||!strstr(s,"\"videoIndex\":1,")||!strstr(s,"\"isRecord\":1,")||!strstr(s,"\"appRecord\":\"1\""))return 0;
 struct tm tm={0};char *start=s+sizeof marker-1;
 char *end=strptime(start,"%Y-%m-%dT%H:%M:%S%z",&tm);
 if(!end||end!=start+24||*end!='"'||tm.tm_year<70||tm.tm_year>139)return 0;
 long offset=tm.tm_gmtoff;
 return timegm(&tm)-offset;
}
typedef struct{Patch patch[128];int count;uint64_t stamp;time_t recorded;bool loc;} Movie;
static bool boxes(int f,Bits pos,Bits end,Movie *v,int level){
 need(level<6);
 while(pos<end){
 U h[32];need(end-pos>=64&&rd(f,h,pos,64));Bits len=B(be(h)),head=64;
 if(len==8){need(end-pos>=128&&rd(f,h+8,pos+64,64)&&be(h+8)<(1u<<29));len=((Bits)be(h+8)<<35)+B(be(h+12));head=128;}
 else if(!len)len=end-pos;
 need(len>=head&&len<=end-pos);
 char k[4];memcpy(k,h+4,4);
 if(!memcmp(k,"moov",4)||!memcmp(k,"trak",4)||!memcmp(k,"mdia",4)){
 need(boxes(f,pos+head,pos+len,v,level+1));
 }else if(!memcmp(k,"udta",4)&&level==1){U meta[8192];Bits z=len>B(sizeof meta)?B(sizeof meta):len;need(rd(f,meta,pos,z));v->recorded=recorded(meta,N(z));v->loc=memmem(meta,N(z),"\251xyz",4)||memmem(meta,N(z),"ISO6709",7);}
 else if(!memcmp(k,"mvhd",4)||!memcmp(k,"tkhd",4)||!memcmp(k,"mdhd",4)){
 need(len>=head+96&&rd(f,h,pos+head,96)&&h[0]<=1&&v->count<128);
 unsigned w=h[0]?64:32;need(len>=head+32+2*w);
 v->patch[v->count++]=(Patch){pos+head+32,w};
 if(!memcmp(k,"mvhd",4))v->stamp=w==64?((Bits)be(h+4)<<32)+be(h+8):be(h+4);
 }
 pos+=len;
 }
 return true;
}
static bool jpeg(int f,Bits size,U *buf,Tiff *t,Bits *at,Bits *skip){
 Bits pos=16;*at=16;
 while(pos+32<=size){
 U h[10];need(rd(f,h,pos,32)&&h[0]==255);
 if(h[1]==255){pos+=8;continue;}
 if(h[1]==218)return true;
 unsigned n=h[2]*256u+h[3];need(n>=2&&pos+B(n+2)<=size);
 if(h[1]==224&&pos==16)*at=pos+B(n+2);
 if(h[1]==225&&n>=16){
 need(rd(f,h+4,pos+32,48));
 if(!memcmp(h+4,"Exif\0\0",6)){
 need(!t->len);*at=pos;*skip=B(n+2);t->len=n-8;need(rd(f,buf,pos+80,B(t->len)));t->big=buf[0]=='M';
 need((!memcmp(buf,"II*\0",4)||!memcmp(buf,"MM\0*",4))&&valid(*t,u32(*t,buf+4)));
 }}
 pos+=B(n+2);
 }
 return false;
}
static bool output(int d,const char *name,int f,Bits size,Meta m,Tiff t,Bits at,Bits skip,Movie *v,U *h);
static uint32_t crc(const U *p,Bits len);
static bool chunks(int f,Bits size,bool png,Tiff *t,Bits *at,Bits *skip){
 Bits pos=png?64:96;
 bool pixels=false;
 while(pos<size){
  U q[8];need(size-pos>=64&&rd(f,q,pos,64));
  unsigned n=png?be(q):le(q+4);
  Bits len=64+B(n)+(png?32:B(n&1));
  need(len<=size-pos);
  if(png?!memcmp(q+4,"IDAT",4):(!memcmp(q,"VP8 ",4)||!memcmp(q,"VP8L",4)||!memcmp(q,"ANMF",4)))pixels=true;
  if(png?!memcmp(q+4,"eXIf",4):!memcmp(q,"EXIF",4)){
   need(!*skip&&n>=8&&n<=65533);
   *at=pos;*skip=len;
   if(png){
    memcpy(t->p,q+4,4);
    need(rd(f,t->p+4,pos+64,B(n)+32));
    need(crc(t->p,B(n)+32)==be(t->p+4+n));
    memmove(t->p,t->p+4,n);
   }else{
    need(rd(f,t->p,pos+64,B(n)));
    if(!memcmp(t->p,"Exif\0\0",6)){n-=6;memmove(t->p,t->p+6,n);}
   }
   need(n>=8&&n<=65527&&(!memcmp(t->p,"II*\0",4)||!memcmp(t->p,"MM\0*",4)));
   t->len=n;t->big=t->p[0]=='M';
   need(valid(*t,u32(*t,t->p+4)));
  }
  pos+=len;
 }
 return pixels;
}
static bool process(int d,const char *name,int f,Bits size,Meta m){
 U h[32]={0},buf[70000];need(size>=80&&rd(f,h,0,size<256?size:256));
 Tiff t={buf,0,false};Bits at=0,skip=0;Movie v={0};bool has=false,diff=false;
 bool jpg=h[0]==255&&h[1]==216,png=!memcmp(h,"\211PNG\r\n\032\n",8);
 bool web=!memcmp(h,"RIFF",4)&&!memcmp(h+8,"WEBP",4);
 if(jpg||png||web){
 if(jpg){need(jpeg(f,size,buf,&t,&at,&skip));}
 else {need(!web||B(le(h+4))+64==size);need(chunks(f,size,png,&t,&at,&skip));}
 if(t.len){
 unsigned root=u32(t,buf+4),ex=child(t,root,0x8769);
 need(valid(t,ex));char *date=strtag(t,ex,0x9003,20),*zone=strtag(t,ex,0x9011,7);
 if(date){
 struct tm tm={0};char *end=strptime(date,"%Y:%m:%d %H:%M:%S",&tm);
 if(end&&!*end&&tm.tm_year>0){
 time_t local=timegm(&tm);has=true;
 if(m.found){
 long delta=local-m.t;
if(!zone&&delta>=-43200&&delta<=50400&&delta%900==0){snprintf(m.zone,8,"%c%02d:%02d",delta<0?45:43,(int)labs(delta)/3600,(int)labs(delta)/60%60);memcpy(m.date,date,20);m.fix=true;}
 if(zone&&strlen(zone)==6&&(zone[0]=='+'||zone[0]=='-')&&zone[3]==':')
 diff=delta!=(zone[0]=='-'?-1:1)*(atoi(zone+1)*3600+atoi(zone+4)*60);
 else diff=!m.fix&&delta!=0;
 }
 }}}
 }else if(!memcmp(h+4,"ftyp",4)){
 need(boxes(f,0,size,&v,0)&&v.count);has=v.stamp!=0&&v.stamp!=2082844800ULL;
 if(!has&&!m.found&&v.recorded){m.t=v.recorded;m.fix=true;printf("Kayıt zamanı\t%s\n",name);}diff=m.found&&has&&v.stamp!=(Bits)(m.t+2082844800LL);
 }else need(!memcmp(h,"GIF89a",6));
if(m.found&&(m.lat||m.lon)&&!v.count&&(!t.len||!coordinates(t,child(t,u32(t,t.p+4),0x8825)))){if(has&&!diff&&!m.fix){unsigned sub=child(t,u32(t,t.p+4),0x8769);char *z=strtag(t,sub,0x9011,7);if(z){memcpy(m.zone,z,7);memcpy(m.date,strtag(t,sub,0x9003,20),20);}}m.fix=true;}
 if(has)existing++;else missing++;
 if(diff)different++;
 m.has=has;m.fix|=m.found&&(!has||diff);
 if(!has&&!m.found&&!m.fix){unresolved++;printf("Tarih eksik\t%s\n",name);return true;}
 if(audit&&m.fix)printf("Tarih yazılacak\t%s\n",name);
 if(audit)return true;
 if(!m.fix)return true;
 return output(d,name,f,size,m,t,at,skip,&v,h);
}
