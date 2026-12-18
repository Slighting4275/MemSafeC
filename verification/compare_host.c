/* Compare entire files. Section diagnostics never participate in acceptance.
 * Inputs are trusted local build products, on the ELF64 Linux build host. */
#include "test_process.h"
#include "backend/sha256.h"
#include <elf.h>
#include <stdlib.h>
#include <string.h>

static Blob input(const char *root, const char *name) {
    char path[2048];
    int n=snprintf(path,sizeof path,"%s/%s",root,name);
    REQUIRE(n>0 && (size_t)n<sizeof path);
    return read_file(path);
}

static void digest(Blob file) {
    uint8_t hash[32];
    sc_sha256((const uint8_t *)file.data,file.size,hash);
    for (unsigned i=0;i<32;i++) printf("%02x",hash[i]);
}

static const Elf64_Shdr *sections(Blob file, unsigned *count, const char **names, size_t *size) {
    if (file.size<sizeof(Elf64_Ehdr) || memcmp(file.data,ELFMAG,SELFMAG)) return nullptr;
    Elf64_Ehdr eh;
    memcpy(&eh,file.data,sizeof eh);
    REQUIRE(eh.e_ident[EI_CLASS]==ELFCLASS64 && eh.e_ident[EI_DATA]==ELFDATA2LSB &&
            eh.e_shentsize==sizeof(Elf64_Shdr) && eh.e_shstrndx<eh.e_shnum &&
            eh.e_shoff<=file.size && eh.e_shoff%alignof(Elf64_Shdr)==0 &&
            eh.e_shnum<=(file.size-eh.e_shoff)/sizeof(Elf64_Shdr));
    const Elf64_Shdr *s=(const Elf64_Shdr *)(file.data+eh.e_shoff);
    *count=eh.e_shnum;
    for (unsigned i=0;i<*count;i++)
        REQUIRE(s[i].sh_type==SHT_NOBITS || (s[i].sh_offset<=file.size && s[i].sh_size<=file.size-s[i].sh_offset));
    REQUIRE(s[eh.e_shstrndx].sh_type==SHT_STRTAB);
    *names=file.data+s[eh.e_shstrndx].sh_offset;
    *size=s[eh.e_shstrndx].sh_size;
    return s;
}

static void explain(Blob a, Blob b) {
    unsigned n,m;
    const char *x,*y;
    size_t nx,ny;
    const Elf64_Shdr *s=sections(a,&n,&x,&nx), *t=sections(b,&m,&y,&ny);
    if (!s || !t) return;
    if (n!=m) { printf(" section-count=%u/%u",n,m); return; }
    for (unsigned i=1;i<n;i++) {
        REQUIRE(s[i].sh_name<nx && t[i].sh_name<ny &&
                memchr(x+s[i].sh_name,0,nx-s[i].sh_name) && memchr(y+t[i].sh_name,0,ny-t[i].sh_name));
        const char *name=x+s[i].sh_name;
        if (strcmp(name,y+t[i].sh_name) || s[i].sh_type!=t[i].sh_type) {
            printf(" layout-change@%u",i);
            continue;
        }
        if (s[i].sh_size!=t[i].sh_size ||
            (s[i].sh_type!=SHT_NOBITS && memcmp(a.data+s[i].sh_offset,b.data+t[i].sh_offset,s[i].sh_size)))
            printf(" %s=%zu/%zu",name,(size_t)s[i].sh_size,(size_t)t[i].sh_size);
    }
}

int main(int argc,char **argv) {
    REQUIRE(argc==3);
    char path[1024];
    unsigned equal=0,different=0;
    while (fgets(path,sizeof path,stdin)) {
        REQUIRE(strchr(path,'\n'));
        path[strcspn(path,"\n")]=0;
        Blob a=input(argv[1],path),b=input(argv[2],path);
        bool same=a.size==b.size && !memcmp(a.data,b.data,a.size);
        printf("%s %s %zu %zu ",same?"IDENTICAL":"DIFFERENT",path,a.size,b.size);
        digest(a);
        putchar(' ');
        digest(b);
        if (same) ++equal;
        else { ++different; explain(a,b); }
        putchar('\n');
        free(a.data);
        free(b.data);
    }
    printf("identical=%u different=%u\n",equal,different);
    return different || !equal || ferror(stdin) || fflush(stdout)!=0;
}
