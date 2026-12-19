static const char *subject(const char *file,const char *sig){
    static char data[8000000];
    FILE *f=fopen(file,"rb");
    if(!f)exit(4);
    size_t n=fread(data,1,sizeof data,f);
    if(ferror(f)||fclose(f))exit(4);
    if(n==sizeof data)exit(3);
    if(memchr(data,0,n))exit(5);
    data[n]=0;
    const char *p=strstr(data,sig);
    if(!p||strstr(p+1,sig))exit(2);
    return p;
}
