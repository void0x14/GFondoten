static bool split;
static atomic_int moved;
static char album_root[PATH_MAX];

static void select_root(const char *src){
 const char *end=src;
 while((end=strchr(end+1,'/'))!=NULL){
  const char *part=end+1;
  size_t len=strcspn(part,"/");
  if((len==strlen("Google Fotoğraflar")&&!memcmp(part,"Google Fotoğraflar",len))||
     (len==strlen("Google Photos")&&!memcmp(part,"Google Photos",len))){
   size_t n=(size_t)(part-src)+len;
   memcpy(album_root,src,n);album_root[n]=0;return;
  }
 }
 if(!strcmp(src,"/Google Fotoğraflar")||!strcmp(src,"/Google Photos"))strcpy(album_root,src);
}

static int metadata_dir(int d,bool create){
 char path[PATH_MAX],ref[64],root[PATH_MAX];
 snprintf(ref,sizeof ref,"/proc/self/fd/%d",d);
 ssize_t n=readlink(ref,path,sizeof path-1);
 if(n<0||n>=(ssize_t)sizeof path-1)return -1;
 path[n]=0;
 size_t len=strlen(album_root);
 if(!len||strncmp(path,album_root,len)||(path[len]&&path[len]!='/')){errno=ENOENT;return -1;}
 if(snprintf(root,sizeof root,"%s JSON",album_root)>=(int)sizeof root){errno=ENAMETOOLONG;return -1;}
 if(create&&mkdir(root,0700)&&errno!=EEXIST)return -1;
 int base=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
 if(base<0)return -1;
 char *rest=path+len,*part;
 while((part=strsep(&rest,"/"))!=NULL){
  if(!*part)continue;
  if(create&&mkdirat(base,part,0700)&&errno!=EEXIST){close(base);return -1;}
  int next=openat(base,part,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
  close(base);if(next<0)return -1;
  base=next;
 }
 return base;
}

// A fresh directory stream avoids skipping media during the metadata pass.
static void separate(DIR *dir){
 int d=dirfd(dir),dest=-1;
 rewinddir(dir);
 for(;;){
  errno=0;struct dirent *e=readdir(dir);
  if(!e){if(errno)errors++;break;}
  const char *name=e->d_name;
  if(!ends(name,".json"))continue;
  if(dest<0){dest=metadata_dir(d,true);if(dest<0){perror("JSON dizini");errors++;return;}}
  struct stat st;
  if(fstatat(d,name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISREG(st.st_mode)||
     renameat2(d,name,dest,name,RENAME_NOREPLACE)){
   fprintf(stderr,"Taşınamadı: %s\n",name);errors++;
  }else moved++;
 }
 if(dest>=0){
  if(fsync(dest)||fsync(d))errors++;
  close(dest);
 }
}
