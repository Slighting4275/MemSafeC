#include "test_process.h"
#include <string.h>
int main(void){
    FILE *in=fopen("build/tests/general.cert","rb");
    char data[65536],copy[65536];
    REQUIRE(in);
    size_t n=fread(data,1,sizeof data,in);
    REQUIRE(n<sizeof data-1&&feof(in)&&!fclose(in));
    size_t header=strlen(data)+1;
    REQUIRE(header+128<n);
    for(unsigned i=0;i<8;i++){
        memcpy(copy,data,n);
        size_t len=n;
        switch(i){
        case 0:copy[0]='X';break;
        case 1:copy[5]='X';break;
        case 2:copy[header]='f';break;
        case 3:copy[header+15]='1';break;
        case 4:copy[header+18]='X';break;
        case 5:len--;break;
        case 6:copy[len++]='x';break;
        case 7:memmove(copy+header,copy+header+1,n-header-1);len--;break;
        }
        FILE *out=fopen("build/tests/rejected.cert","wb");
        REQUIRE(out&&fwrite(copy,1,len,out)==len&&!fclose(out));
        Result r=run_command((const char *[]){"build/tests/lifetime_control","--general-replay",
            "build/tests/primitive.sc","build/tests/rejected.cert",nullptr});
        printf("mutation %u status %d %s",i,r.status,r.err.data);
        REQUIRE(r.status==1&&strstr(r.err.data,"verification/general.h"));
        free_result(r);
    }
}
