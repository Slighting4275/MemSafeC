#include <stdint.h>
enum { Slots=38, Blocks=7, Capacity=128 };
typedef struct {
    uint32_t root,depth,field,deref,exclusive,parents,ancestors,arena;
} Origin;
typedef struct {
    uint32_t block,offset,kind,src,dst,depth,first,last;
    uint8_t sites[Slots],invalid[Slots];
} Observation;
typedef struct {
    uint32_t version,count;
    Origin origin[5];
    Observation rows[Capacity];
    uint32_t edge[36][16];
} Certificate;
