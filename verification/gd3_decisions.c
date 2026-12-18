#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <sys/resource.h>
#include <string.h>
static double cpu(void){
    struct rusage u;
    REQUIRE(!getrusage(RUSAGE_CHILDREN,&u));
    return 1000.*(u.ru_utime.tv_sec+u.ru_stime.tv_sec)+.001*(u.ru_utime.tv_usec+u.ru_stime.tv_usec);
}
int main(int argc,char **argv){
    REQUIRE(argc>=3);
    unsigned accepted=0,rejected=0;
    double elapsed[2]={};
    double times[2][9]={};
    for(unsigned r=0;r<=9;r++){
        unsigned first=r%2;
        for(int i=3;i<argc;i++){
            if(r&&i>=22)break;
            Blob subject=read_file(argv[i]); REQUIRE(subject.size); free(subject.data);
            Result b[2];
            for(unsigned j=0;j<2;j++){
                unsigned p=first^j;
                double t=cpu();
                b[p]=run_command((const char *[]){argv[p+1],"check",argv[i],nullptr});
                if(r)times[p][r-1]+=cpu()-t;
                else elapsed[p]+=cpu()-t;
            }
            REQUIRE((b[0].status==0||b[0].status==1)&&b[0].status==b[1].status);
            REQUIRE(b[0].out.size==b[1].out.size&&b[0].err.size==b[1].err.size);
            REQUIRE(!b[0].err.size||!memcmp(b[0].err.data,b[1].err.data,b[0].err.size));
            REQUIRE(!b[0].out.size||!memcmp(b[0].out.data,b[1].out.data,b[0].out.size));
            if(!r){
                if(b[0].status)rejected++;else accepted++;
                printf("%s %d %zu\n",argv[i],b[0].status,b[0].err.size);
            }
            free_result(b[0]);free_result(b[1]);
        }
    }
    REQUIRE(accepted==136&&rejected==133);
    printf("PASS %u accepted %u rejected %.3f %.3f\n",accepted,rejected,elapsed[0],elapsed[1]);
    for(unsigned i=0;i<9;i++)printf("checks %.3f %.3f\n",times[0][i],times[1][i]);
}
