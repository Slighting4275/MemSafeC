#include <stdint.h>
int main(int argc,char **argv) {
    if(argc!=2) return 1;
    uint8_t b[7]={65,66,67,68,69,70,71};
    int fd=sc_open_write(argv[1u]);
    if(fd<0) return 2;
    int64_t first=sc_write_fd(fd,b,7u);
    int64_t next=sc_write_fd(fd,b,1u);
    if(sc_close_fd(fd)!=0) return 3;
    if(sc_write_fd(fd,b,1u)>=0) return 4;
    if(next>=0) return 5;
    if(first<0) sc_write_stdout("F",1u);
    else if(first==3) sc_write_stdout("P",1u);
    else if(first==7) sc_write_stdout("S",1u);
    else return 6;
    return 0;
}
