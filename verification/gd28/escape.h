#ifndef GD28_ESCAPE
#define GD28_ESCAPE
/* Operations in the closed statement grammar. Register names are
   distinct even though each element lvalue has type char. */
enum Action28 { Init28=1,Guard28,Read28,PutValue28,Quote28,Slash28,
                PutEscape28,PutText28,Next28,End28 };
typedef struct {unsigned char op[9],quote,slash,escape;} Code28;
#endif
