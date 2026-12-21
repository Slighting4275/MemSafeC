#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
static int test(const char *exe,int wanted){
    FILE *tmp=tmpfile();
    if(!tmp)return 2;
    pid_t pid=fork();
    if(pid<0)return 2;
    if(!pid){
        if(dup2(fileno(tmp),STDOUT_FILENO)<0)_exit(125);
        execl(exe,exe,(char *)nullptr);
        _exit(126);
    }
    int s;
    if(waitpid(pid,&s,0)!=pid||!WIFEXITED(s))return 2;
    if(WEXITSTATUS(s)==wanted&&wanted!=0){
        fclose(tmp);
        puts("PASS rejected changed hide owner before cleanup");
        return 0;
    }
    if(WEXITSTATUS(s))return 2;
    FILE *ref=fopen("build/gd33/word.cert","rb");
    if(!ref||fseek(tmp,0,SEEK_SET))return 2;
    int c;
    do {c=fgetc(ref);if(c!=fgetc(tmp))return 2;}while(c!=EOF);
    if(ferror(tmp)||ferror(ref)||fclose(tmp)||fclose(ref))return 2;
    if(wanted){puts("FAIL substituted hide owner produced the complete pinned certificate");return 1;}
    puts("PASS unchanged caller");
    return 0;
}
int main(int argc,char **argv){
    if(argc!=3||test(argv[1],0))return 2;
    return test(argv[2],73);
}
