#define main tool_main
#include "hazirla.c"
#undef main
#include <libexif/exif-data.h>
#include <libavformat/avformat.h>
#include <libavutil/parseutils.h>
#include <ftw.h>
static double coord(ExifData *d,int tag){ExifEntry *e=exif_content_get_entry(d->ifd[EXIF_IFD_GPS],tag);if(!e||e->size<24)return 999;double r=0;for(int j=2;j>=0;j--){ExifRational q=exif_get_rational(e->data+8*j,exif_data_get_byte_order(d));if(!q.denominator)return 999;r=r/60+(double)q.numerator/q.denominator;}return r;}
static int checked,exact,unknown,fail,video,webp,png,jpeg_count,locations;
static char *source;
static int visit(const char *path,const struct stat *st,int kind,struct FTW *info){
 (void)st;
 if(kind!=FTW_F)return 0;
 const char *name=path+info->base;file=name;
 char orig[PATH_MAX];snprintf(orig,sizeof orig,"%s%s",source,path+strlen(source)+6);orig[info->base-6]=0;
 int dir=open(orig,O_DIRECTORY|O_RDONLY);Meta m={0};
 if(dir<0||!side(dir,name,&m)){printf("source %s\n",name);fail++;return 0;}
 close(dir);
 unsigned char head[40];int fd=open(path,O_RDONLY);if(fd<0||!rd(fd,head,0,320)){fail++;return 0;}
 time_t t=0;bool offset=false,loc=false;
 if(!memcmp(head+4,"ftyp",4)){
 video++;
 AVFormatContext *ctx=NULL;int64_t us;
 if(avformat_open_input(&ctx,path,NULL,NULL)>=0){
 const AVDictionaryEntry *tag=av_dict_get(ctx->metadata,"creation_time",NULL,0);
 if(tag&&!av_parse_time(&us,tag->value,0)){t=us/1000000;offset=true;}
 loc=av_dict_get(ctx->metadata,"location",NULL,0)!=NULL;
if(loc&&(m.lat||m.lon)){double x=0,y=0;sscanf(av_dict_get(ctx->metadata,"location",NULL,0)->value,"%lf%lf",&x,&y);if(__builtin_fabs(x-m.lat)>0.0001||__builtin_fabs(y-m.lon)>0.0001)printf("VGPS_DIFF %s %.9f %.9f\n",name,x-m.lat,y-m.lon);}
 avformat_close_input(&ctx);
 }
 }else{
 ExifData *data=exif_data_new();exif_data_unset_option(data,EXIF_DATA_OPTION_IGNORE_UNKNOWN_TAGS);
 exif_data_unset_option(data,EXIF_DATA_OPTION_FOLLOW_SPECIFICATION);
 unsigned char raw[131072]="Exif\0";ssize_t n=0;
 if(head[0]==255){jpeg_count++;n=pread(fd,raw,sizeof raw,0);}
 else if(head[0]==137){png++;unsigned z=be(head+33);if(z<65530)n=pread(fd,raw+6,z,41)+6;}
 else if(!memcmp(head,"RIFF",4)){webp++;
 off_t p=12;unsigned char c[8];while(pread(fd,c,8,p)==8){unsigned z=le(c+4);if(!memcmp(c,"EXIF",4)&&z<65530){n=pread(fd,raw+6,z,p+8)+6;break;}p+=8+(long)z+(z&1);}
 }
 if(n>0)exif_data_load_data(data,raw,n);
 ExifEntry *dt=exif_content_get_entry(data->ifd[EXIF_IFD_EXIF],0x9003);
 ExifEntry *zone=exif_content_get_entry(data->ifd[EXIF_IFD_EXIF],0x9011);
 loc=exif_content_get_entry(data->ifd[EXIF_IFD_GPS],2)&&exif_content_get_entry(data->ifd[EXIF_IFD_GPS],4);
if(loc&&(m.lat||m.lon)&&(__builtin_fabs(coord(data,2)-__builtin_fabs(m.lat))>0.000001||__builtin_fabs(coord(data,4)-__builtin_fabs(m.lon))>0.000001))printf("GPS_DIFF %s delta %.9f %.9f\n",name,coord(data,2)-m.lat,coord(data,4)-m.lon);
 struct tm tm={0};
 if(dt&&dt->size>=20&&strptime((char*)dt->data,"%Y:%m:%d %H:%M:%S",&tm)){
 t=timegm(&tm);
 if(zone&&zone->size>=7){char *s=(char*)zone->data;t-=(s[0]=='-'?-1:1)*(atoi(s+1)*3600+atoi(s+4)*60);offset=true;}
 }
 exif_data_unref(data);
 }
 close(fd);checked++;
if(t){int yr=gmtime(&t)->tm_year+1900;int y=atoi(path+strlen(source)+7);if(yr!=y)printf("YEAR %d %d %s\n",y,yr,name);}
 if(!t||(m.found&&(!offset||t!=m.t))){printf("date %s %ld %ld %d\n",name,t,m.t,offset);fail++;}
 else if(m.found)exact++;else unknown++;
 if(m.lat||m.lon){if(loc)locations++;else {printf("gps %s\n",name);fail++;}}
 return 0;
}
int main(int argc,char **argv){
 if(argc!=3)return 2;
 source=argv[1];if(nftw(argv[2],visit,8,FTW_PHYS))return 2;
 printf("checked=%d exact=%d embedded=%d GPS=%d JPEG=%d PNG=%d WebP=%d MP4=%d failures=%d\n",checked,exact,unknown,locations,jpeg_count,png,webp,video,fail);return !!fail;
}
