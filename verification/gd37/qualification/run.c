#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string.h>
/* Tab-separated log and command. Arguments are single words. Never
   interpret shell syntax. Preserve exit status of every invocation. */
int main(void){
    char row[16384];int status=0;
    while(fgets(row,sizeof row,stdin)){
        if(!strchr(row,'\n'))return 4;
        char *log=strtok(row,"\t\n"),*line=strtok(NULL,"\t\n");
        if(!log||!line)return 4;
        char save[sizeof row];strcpy(save,line);
        char *args[400]={};size_t n=0;
        for(char *p=strtok(line," ");p;p=strtok(NULL," ")){
            if(n>=399)return 4;
            args[n++]=p;
        }
        if(!n)return 4;
        pid_t pid=fork();if(pid<0)return 4;
        if(!pid){
            if(!freopen(log,"wx",stdout)||dup2(1,2)<0)_exit(126);
            execvp(args[0],args);_exit(127);
        }
        int result;if(waitpid(pid,&result,0)!=pid)return 4;
        int code=WIFEXITED(result)?WEXITSTATUS(result):128+WTERMSIG(result);
        printf("%s\t%d %s\n",log,code,save);
        if(fflush(stdout))return 4;
        if(code)status=code;
    }
    return ferror(stdin)?4:status;
}
