#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    if(argc!=3) return 2;
    pid_t child=fork();
    if(child<0) return 2;
    if(!child){
        if(!freopen("/dev/null","w",stdout)) _exit(125);
        execl(argv[1],argv[1],argv[2],(char *)nullptr);
        _exit(126);
    }
    int s;
    if(waitpid(child,&s,0)!=child||!WIFEXITED(s))return 2;
    if(!WEXITSTATUS(s)){puts("FAIL accepted widget before the scan producing key 16");return 1;}
    if(WEXITSTATUS(s)!=1)return 2;
    puts("PASS rejected premature schedule");return 0;
}
