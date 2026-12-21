#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int compare(const char *file,const char *a,const char *b,const char *c){
    FILE *f[3];
    const char *roots[]={a,b,c};
    char path[8192];
    for(int i=0;i<3;i++){
        int n=snprintf(path,sizeof path,"%s/%s",roots[i],file);
        if(n<0||(size_t)n>=sizeof path||!(f[i]=fopen(path,"rb"))){perror(path);exit(2);}
    }
    int equal=7;
    unsigned char buf[3][16384];
    size_t n[3];
    do{
        for(int i=0;i<3;i++)n[i]=fread(buf[i],1,sizeof buf[i],f[i]);
        for(int i=0;i<3;i++){
            int j=(i+1)%3;
            if(n[i]!=n[j]||memcmp(buf[i],buf[j],n[i]))equal&=~(1<<i);
        }
    }while(n[0]||n[1]||n[2]);
    for(int i=0;i<3;i++)if(ferror(f[i])||fclose(f[i]))exit(2);
    return equal;
}
int main(int argc,char **argv){
    if(argc!=5)return 2;
    char line[2048];
    int counts[4]={},n=0;
    while(fgets(line,sizeof line,stdin)){
        size_t l=strcspn(line,"\n");
        if(!l||!line[l])return 2;
        line[l]=0;
        int match=compare(line,argv[2],argv[3],argv[4]);
        for(int i=0;i<3;i++)counts[i]+=(match>>i)&1;
        counts[3]+=match==7;
        ++n;
        printf("%s\t%d\t%s\n",argv[1],match,line);
    }
    if(!n||ferror(stdin))return 2;
    printf("TOTAL\t%s\t%d\t%d\t%d\t%d\t%d\n",argv[1],n,counts[0],counts[1],counts[2],counts[3]);
    return 0;
}
