#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#define REQUIRE(x) do {if(!(x)){fprintf(stderr,"test setup failed at %d\n",__LINE__);exit(2);}}while(0)
static char row[256][1024];
static bool event(size_t i){return row[i][1]==' '&&strchr("BSPMERTXCHUF",row[i][0]);}
static int check(const char *exe,const char *path){
    FILE *why=tmpfile();REQUIRE(why);
    REQUIRE(!fflush(stdout));pid_t pid=fork();REQUIRE(pid>=0);
    if(!pid){
        if(!freopen("/dev/null","w",stdout)||dup2(fileno(why),STDERR_FILENO)<0) _exit(125);
        execl(exe,exe,path,(char *)nullptr);_exit(126);
    }
    int s;REQUIRE(waitpid(pid,&s,0)==pid&&WIFEXITED(s)&&WEXITSTATUS(s)<=1);
    if(WEXITSTATUS(s)){
        size_t index,expected,actual;
        REQUIRE(!fseek(why,0,SEEK_SET));
        REQUIRE(fscanf(why,"GD32 row %zu expected after %zu events, found after %zu",
                        &index,&expected,&actual)==3);
        REQUIRE(expected+1==actual||actual+1==expected);
        printf("observation %zu expected %zu observed %zu\n",index,expected,actual);
    }
    REQUIRE(!fclose(why));
    return WEXITSTATUS(s);
}
int main(int argc,char **argv){
    REQUIRE(argc==2);
    const char *good="build/gd33/word.cert";
    REQUIRE(check(argv[1],good)==0);
    FILE *f=fopen(good,"r");REQUIRE(f);
    size_t n=0,total=0,passed=0;
    while(n<256&&fgets(row[n],sizeof row[0],f)){REQUIRE(strchr(row[n],'\n'));n++;}
    REQUIRE(n==152&&feof(f)&&!ferror(f)&&!fclose(f));

    for(size_t i=1;i<n;i++){
        if(event(i-1)==event(i))continue;
        char path[]="build/swap-XXXXXX";int fd=mkstemp(path);REQUIRE(fd>=0);
        FILE *out=fdopen(fd,"w");REQUIRE(out);
        for(size_t k=0;k<n;k++)REQUIRE(fputs(row[k==i?i-1:k==i-1?i:k],out)>=0);
        REQUIRE(!fclose(out));total++;
        if(check(argv[1],path)==1)passed++;
        else printf("accepted rows %zu and %zu\n",i,i+1);
        REQUIRE(!unlink(path));

    }
    REQUIRE(total==17);
    /* Change both the observed dependency and the occurrence of widget.
       The chronology failure must survive the additional mutation. */
    char path[]="build/combined-XXXXXX";
    int fd=mkstemp(path);REQUIRE(fd>=0);
    FILE *out=fdopen(fd,"w");REQUIRE(out);
    REQUIRE(!strcmp(row[45],"R 3 1 1 16 0 17 2 16 widget\n"));
    for(size_t k=0;k<n;k++)
        REQUIRE(fputs(k==44?"R 3 1 1 16 0 16 2 16 widget\n":row[k==45?44:k],out)>=0);
    REQUIRE(!fclose(out));
    int combined=check(argv[1],path);
    REQUIRE(!unlink(path));
    printf("%zu rejected of %zu adjacent cross-stream swaps\n",passed,total);
    return passed!=total||!combined;
}
