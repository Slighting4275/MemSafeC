#include <stdint.h>
enum { Limit=256, Lanes=112, Sites=15, Fan=4 };
typedef struct { uint32_t first,width,weak,writes; } Range8;
typedef struct {
    uint32_t block,kind,offset,src,dst,depth,first,last,width;
    Range8 input[Fan],output[Fan],drop[Fan];
    uint16_t origins[Lanes];
    uint8_t invalid[Lanes];
} Cut8;
typedef struct {
    uint32_t version,locals,slots,blocks,count,sites;
    uint32_t parent[Sites],ancestor[Sites],root[Sites];
    Cut8 row[Limit];
} Image8;
