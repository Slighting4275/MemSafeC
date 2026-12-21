#include "test_process.h"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
static const char path[]="build/final/publish/safec23";
int main(void){
    unsigned total=0;
    for(unsigned trial=0;trial<32;trial++){
        struct stat before,after;
        REQUIRE(!stat(path,&before));
        pid_t child=fork();
        REQUIRE(child>=0);
        if(child==0){
            execlp("make","make","-W","build/obj-release/common/arena.o",
                   "BIN_RELEASE=build/final/publish/safec23","release",nullptr);
            _exit(127);
        }
        unsigned n=0;
        pid_t peer=fork(); REQUIRE(peer>=0);
        if(!peer){for(unsigned i=0;i<42;i++){Result r=run_command((const char *[]){path,"--version",nullptr});REQUIRE(!r.status&&!r.err.size&&strstr(r.out.data,"safec23 20.0.2"));free_result(r);} _exit(0);}
        int status;
        pid_t result;
        for(unsigned call=0;call<35u+(trial<8);call++){
            Result r=run_command((const char *[]){path,"--version",nullptr});
            REQUIRE(!r.status&&!r.err.size&&strstr(r.out.data,"safec23 20.0.2"));
            free_result(r);
            n++;
        }
        result=waitpid(child,&status,0);
        REQUIRE(result==child&&WIFEXITED(status)&&!WEXITSTATUS(status));
        REQUIRE(!stat(path,&after)&&before.st_ino!=after.st_ino);
        REQUIRE(waitpid(peer,&status,0)==peer&&WIFEXITED(status)&&!WEXITSTATUS(status)); n+=42;
        printf("trial %u calls %u\n",trial,n);
        fflush(stdout);
        total+=n;
    }
    printf("launches %u\n",total);
}
