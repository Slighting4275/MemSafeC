/* Restricted input is supplied separately. Never print a projection. */
#include "backend/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"private evidence unavailable or inconsistent at check %d\n",__LINE__);exit(1);} }while(0)
static FILE *checked(const char *root,const char *name,const char *hex){
    char path[4096],actual[65];
    int n=snprintf(path,sizeof path,"%s/%s",root,name);
    CHECK(n>0&&(size_t)n<sizeof path);
    FILE *f=fopen(path,"rb");
    CHECK(f&&!fseek(f,0,SEEK_END));
    long len=ftell(f);
    CHECK(len>0&&len<67108864&&!fseek(f,0,SEEK_SET));
    uint8_t *bytes=malloc(len),d[32];
    CHECK(bytes&&fread(bytes,1,len,f)==(size_t)len&&fgetc(f)==EOF&&!ferror(f));
    sc_sha256(bytes,len,d);
    free(bytes);
    for(unsigned i=0;i<32;i++)CHECK(snprintf(actual+2*i,3,"%02x",(unsigned)d[i])==2);
    CHECK(!strcmp(actual,hex)&&!fseek(f,0,SEEK_SET));
    return f;
}
static char *field(FILE *f,char *line,char **t,int count){
    CHECK(fgets(line,4096,f)&&strchr(line,'\n'));
    for(int i=0;i<count;i++){
        char *s=strpbrk(line,"\t\n");
        CHECK(s&&(*s=='\n')==(i==count-1));
        *s=0;
        t[i]=line;line=s+1;
    }
    return t[0];
}
static void finish(FILE *f){CHECK(fgetc(f)==EOF&&!ferror(f)&&!fclose(f));}
static const char digest[]="b9d1468303f4a7f2366a700edded6205238be940af96186fe54c015b642f46d2";
int main(int argc,char **argv){
    CHECK(argc==3);
    const char *archive=argv[1];
    FILE *list=fopen("docs/verification/gd29/write-detail.sha256","r");
    char name[256],hex[65],c;
    CHECK(list&&fscanf(list,"%64s %255s %c",hex,name,&c)==2&&!fclose(list));
    CHECK(!strcmp(name,"analysis/writes.tsv")&&!strcmp(hex,"ccb8f4d5abc053b9b49b0d7d971ca411e9b3e617463101241d03a1ad60576b2a"));
    FILE *detail=checked(archive,name,hex);
    CHECK(!fclose(checked(".",argv[2],"61cb0d293dac7f5e8f931b23b48c2dd57649d6940f7f78bcee30c32f8fd5d500")));
    FILE *units=fopen("docs/verification/gd29/units.sha256","r");
    CHECK(units);
    unsigned unit_count=0;
    while(fscanf(units,"%64s %255s",hex,name)==2){
        char old[512];
        CHECK(snprintf(old,sizeof old,"A/%s",name)>0);
        CHECK(!fclose(checked(archive,old,hex))&&!fclose(checked(".",name,hex)));
        unit_count++;
    }
    CHECK(unit_count==55);
    finish(units);
    FILE *files[]={checked(archive,"history/review28/history/review27/build/gd21/writes.tsv",
            "96ed6ba95c46f081fd5a02d0fb7ad744bdb64aeeda418ac4fa37adc46fc4238c"),
        checked(archive,"history/review28/A/build/gd21/writes.tsv",digest),
        checked(archive,"A/build/gd21/writes.tsv",digest),checked(".","build/gd21/writes.tsv",digest)};
    char buf[5][4096],*d[9],*r[4][11];
    for(unsigned i=0;i<4;i++)CHECK(fgets(buf[i],4096,files[i]));
    CHECK(fgets(buf[4],4096,detail));
    unsigned counts[3]={},add=0,remap=0,same=0,shift=0;
    for(unsigned i=0;i<6723;i++){
        field(detail,buf[4],d,9);
        bool inserted=!strcmp(d[3],"addition"),change=!strcmp(d[3],"union remap");
        CHECK(inserted==!strcmp(d[0],"0"));
        if(inserted)add++;
        else if(change)remap++;
        else {CHECK(!strcmp(d[3],"same"));same++;}
        for(unsigned j=inserted;j<4;j++){
            field(files[j],buf[j],r[j],11);
            CHECK(!strcmp(r[j][1],d[j<3?j:2]));
            for(unsigned k=0;k<6;k++)if(k!=1){
                const char *q=d[k?k+3:4];
                if(!j&&change&&k==5){
                    char temp[4096];strcpy(temp,q);
                    char *s=strstr(temp," .union tok");CHECK(s&&!strcmp(s," .union tok"));
                    strcpy(s," tok");CHECK(!strcmp(temp,r[j][k]));
                }else CHECK(!strcmp(q,r[j][k]));
            }
        }
        if(!inserted&&strcmp(d[0],d[1]))shift++;
        for(unsigned k=0;k<11;k++)CHECK(!strcmp(r[2][k],r[3][k]));
        const char *kind=r[3][6];
        if(!strcmp(kind,"conditional"))counts[0]++;
        else if(!strcmp(kind,"unresolved"))counts[1]++;
        else {CHECK(!strcmp(kind,"unclassified"));counts[2]++;}
    }
    finish(detail);
    for(unsigned i=0;i<4;i++)finish(files[i]);
    CHECK(same==6712&&remap==4&&add==7&&shift==6125);
    CHECK(counts[0]==27&&counts[1]==129&&counts[2]==6567);
    puts("GD27-GD28\t6716\tsame=6712\tremapped=4\tadded=7\tremoved=0\tshifted=6125");
    puts("GD28-GD29-GD30\t6723\tconditional=27\tunresolved=129\tunclassified=6567\tadded=0\tremoved=0\tremapped=0\tunits=55");
    return ferror(stdout);
}
