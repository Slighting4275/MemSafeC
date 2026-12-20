#include "relation.h"
/* Search is untrusted. Emit a topologically ordered derivation DAG.
   Hold the entry and exit cache classes apart, even on failures. */
static bool known[Limit+1];
static size_t n;
static void fire(Clause c){
    if(!known[c.z]&&known[c.x]&&known[c.y]){
        known[c.z]=true;n++;
        printf("%u %u %u %u\n",c.x,c.y,c.z,c.line);
    }
}
int main(void){
    known[Limit]=true;
    size_t before;
    do{before=n;clauses(fire,Clean);}while(before!=n);
    return ferror(stdout);
}
