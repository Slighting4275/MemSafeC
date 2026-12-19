/* Private snapshot tree. Input is one relative path per line. Publish
 * only after re-reading each open descriptor and checking path identity. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#define ensure(c) do{if(!(c)){fprintf(stderr,"snapshot failed at %d\n",__LINE__);exit(1);}}while(0)
static void copy(FILE *index,const char *root,const char *path){
    ensure(*path&&*path!='/'&&!strstr(path,"..")&&!strchr(path,'\t'));
    char dst[4096];
    int n=snprintf(dst,sizeof dst,"%s/%s",root,path);
    ensure(n>0&&(size_t)n<sizeof dst);
    for(char *s=dst+strlen(root)+1;*s;s++)if(*s=='/'){
        *s=0;ensure(!mkdir(dst,0700)||errno==EEXIST);*s='/';
    }
    struct stat before,after;
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    ensure(fd>=0&&!fstat(fd,&before)&&S_ISREG(before.st_mode));
    FILE *src=fdopen(fd,"rb"),*out=fopen(dst,"w+bx");
    ensure(src&&out);
    unsigned char buf[65536],other[65536];
    size_t got;
    while((got=fread(buf,1,sizeof buf,src)))ensure(fwrite(buf,1,got,out)==got);
    ensure(!ferror(src)&&ftello(out)==before.st_size&&!fflush(out));
    ensure(!fseeko(out,0,SEEK_SET)&&!fseeko(src,0,SEEK_SET));
    while((got=fread(buf,1,sizeof buf,src)))
        ensure(fread(other,1,got,out)==got&&!memcmp(buf,other,got));
    ensure(!ferror(src)&&fgetc(out)==EOF&&!ferror(out)&&!stat(path,&after));
    ensure(before.st_dev==after.st_dev&&before.st_ino==after.st_ino&&before.st_size==after.st_size&&
        before.st_ctim.tv_sec==after.st_ctim.tv_sec&&before.st_ctim.tv_nsec==after.st_ctim.tv_nsec);
    ensure(!fchmod(fileno(out),before.st_mode&0555)&&!fclose(out)&&!fclose(src));
    ensure(fprintf(index,"%o\t%ld\t%s\n",before.st_mode&0777,(long)before.st_size,path)>0);
}
static void publish(const char *dst){
    char pending[4096];
    int n=snprintf(pending,sizeof pending,"%s.tmp.%ld",dst,(long)getpid());
    ensure(n>0&&(size_t)n<sizeof pending);
    FILE *f=fopen(pending,"wx");ensure(f);
    ensure(fprintf(f,"%ld\n",(long)getpid())>0&&!fclose(f)&&!rename(pending,dst));
}
static void concurrent(char *root){
    char path[256],original[256];
    snprintf(path,sizeof path,"%s/current",root);
    snprintf(original,sizeof original,"%s/%s",root,path);
    publish(path);
    FILE *index=tmpfile();ensure(index);
    copy(index,root,path);
    pid_t child=fork();ensure(child>=0);
    if(!child){for(unsigned i=0;i<32;i++)publish(path);_exit(0);}
    for(unsigned i=0;i<128;i++){
        FILE *in=fopen(original,"r");long id;
        ensure(in&&fscanf(in,"%ld",&id)==1&&id==getpid()&&!fclose(in));
    }
    int status;
    ensure(waitpid(child,&status,0)==child&&WIFEXITED(status)&&!WEXITSTATUS(status));
    FILE *a=fopen(original,"r"),*b=fopen(path,"r");long x,y;
    ensure(a&&b&&fscanf(a,"%ld",&x)==1&&fscanf(b,"%ld",&y)==1&&x==getpid()&&y==child);
    ensure(!fclose(a)&&!fclose(b)&&!fclose(index));
    puts("PASS detached evidence after 32 concurrent replacements");
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    if(!strcmp(argv[1],"--test")){
        char root[]="build/snapshot.XXXXXX";
        ensure(mkdtemp(root));concurrent(root);return 0;
    }
    char dir[2048],meta[2100],path[2048];
    int n=snprintf(dir,sizeof dir,"%s.XXXXXX",argv[1]);
    ensure(n>0&&(size_t)n<sizeof dir&&mkdtemp(dir));
    snprintf(meta,sizeof meta,"%s/SNAPSHOT.tsv",dir);
    FILE *index=fopen(meta,"wx");ensure(index);
    unsigned count=0;
    while(fgets(path,sizeof path,stdin)){
        char *e=strchr(path,'\n');ensure(e);*e=0;
        copy(index,dir,path);count++;
    }
    ensure(count&&!ferror(stdin)&&!fclose(index)&&!chmod(meta,0400));
    puts(dir);
}
