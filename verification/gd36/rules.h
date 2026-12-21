#ifndef GD36_RULES_H
#define GD36_RULES_H

/* Address flow, relative to ONE distinguished fresh vector. Each site
 * classifies every use of a named carrier on that source line. A callee
 * receives only the indicated loan. A captured ScPpToken is not an
 * address of the containing vector. The hash and grammar bind the map. */
enum Carrier {
    None, Body, Optional, SubOut, AddOut, Push, Replaced, Fold, Left,
    Raw, ReadArgs, SubRaw, ChildRaw, Slice, Selection, Seed, String,
    Element, Text, FamilyBase, FormalArgs, SelectedArg, TailArg, ExpandArg, Emit, SliceArg, Carriers
};
enum Effect {
    Read = 1, Edit = 2, Grow = 4, Retire = 8, Escape = 16, CacheEdit = 32, Mark = 64
};
typedef struct { unsigned line, effects, to; } Use;
typedef struct {
    const char *name;
    unsigned first, last;
    Use sites[16];
} CarrierRule;

static const CarrierRule region[Carriers] = {
    [Body] = {"body",557,584,{{560,0,SubOut},{561,0,Fold},{567,Read,None},{568,Read,None},
        {573,Edit,None},{579,Read,None},{584,Retire,None}}},
    [Optional] = {"optional",500,517,{{501,0,SubOut},{502,0,Fold},{504,Read,String},
        {505,Read,None},{506,Edit,None},{507,Read,None},{508,Read,None},{510,Retire,None},{516,Retire,None}}},
    [SubOut] = {"out",475,549,{{508,0,AddOut},{536,0,AddOut},{546,0,AddOut}}},
    [AddOut] = {"out",256,259,{{257,0,Push}}},
    [Push] = {"tokens",236,245,{{236,Read,None},{237,Read,None},{238,Read,None},
        {239,Grow,Replaced},{241,Edit,None},{242,Edit,None},{244,Read|Edit,None}}},
    [Replaced] = {"data",240,245,{{240,Read,None},{241,Edit,None}}},
    [Fold] = {"tokens",455,471,{{456,Read,None},{457,Read,None},{459,Read,None},
        {462,Read,Left},{466,Edit,None},{469,Edit,None}}},
    [Left] = {"out",306,349,{{307,Edit,None},{308,Edit,None},{338,Edit,None},{342,Edit,None},{343,Edit,None}}},
    [Raw] = {"raw",557,584,{{559,0,ReadArgs},{560,0,SubRaw},{583,Retire,None}}},
    [ReadArgs] = {"raw",422,449,{{429,Read,None},{440,Read,None},{445,0,Push}}},
    [SubRaw] = {"raw",475,549,{{498,0,ChildRaw},{501,0,SubRaw},
        {520,0,Slice},{528,0,ChildRaw}}},
    [ChildRaw] = {"raw",412,417,{{414,0,Slice},{414,0,Seed}}},
    /* 408 returns a slice to precisely the two callers at 414 and 520.
     * Include both possible consumers even when considering just one. */
    [Slice] = {"raw",408,409,{{408,Read,Selection},{408,Read,Seed}}},
    [Selection] = {"data",520,539,{{520,Read,None},{523,0,String},{529,0,None},{534,Read,None}}},
    [Seed] = {"tokens",589,605,{{590,Read,None}}},
    [String] = {"raw",353,393,{{355,Read,None},{357,0,Text},{370,0,Element}}},
    [Element] = {"tok",371,385,{{371,Read,None},{372,Read,None},{379,0,Text}}},
    /* Metadata after collection. The backing of an embedded vector
     * has a distinct lifetime. Do not charge its release to the family. */
    [FamilyBase] = {"args",560,582,{{560,0,FormalArgs},{581,Read,None},{582,Retire,None}}},
    [FormalArgs] = {"args",475,549,{{497,0,TailArg},{501,0,FormalArgs},{519,0,SelectedArg}}},
    [SelectedArg] = {"arg",520,539,{{520,Read,SliceArg},{521,Read,None},{528,0,ExpandArg},
        {529,Read,None},{530,Read,None}}},
    [TailArg] = {"variadic",498,517,{{498,0,ExpandArg},{500,Read,None}}},
    [ExpandArg] = {"arg",412,417,{{412,Read,None},{414,Read,Emit},{414,Read,SliceArg},{416,Mark,None}}},
    [Emit] = {"out",589,605,{{600,CacheEdit,None}}},
    [SliceArg] = {"arg",408,409,{{408,Read,None}}},
    [Text] = {"token",291,303,{{291,Read,None},{292,Read,None},{293,Read,None},{295,Read,None},
        {297,Read,None},{298,Read,None},{301,Read,None}}}
};

/* Dependency classes of authorized value constructors. File denotes
 * stable file content, Key the logical inverse (not a table pointer).
 * Decimal is a future formatting obligation. Hide includes older tails.
 * The final classes are deliberately inadmissible in a durable result. */
enum Support {
    FileBytes=1, Key=2, Decimal=4, Hide=8, Slot=16, EntryAddress=32, Scratch=64
};
enum Value {
    Empty, Lexical, Builtin, Quoted, Pasted, Placemark, Definition,
    RawWord, CacheWord, Copy508, Copy536, Publish546, Published,
    Compacted, Merged, Rescanned, Values
};
typedef struct { unsigned introduce, parent[5]; } Constructor;
static const Constructor value[Values] = {
    [Lexical] = {FileBytes|Key,{}},
    [Builtin] = {Decimal,{}},
    [Quoted] = {Key,{}},
    [Pasted] = {Key|Hide,{}},
    [Placemark] = {0,{Definition}},
    [Definition] = {0,{Lexical,Builtin}},
    [RawWord] = {0,{Lexical,Rescanned}},
    [CacheWord] = {0,{RawWord,Rescanned}},
    [Copy508] = {0,{Compacted}},
    [Copy536] = {0,{RawWord,CacheWord}},
    [Publish546] = {0,{Definition,Placemark,Quoted}},
    [Published] = {0,{Copy508,Copy536,Publish546}},
    [Compacted] = {0,{Published,Merged}},
    [Merged] = {0,{Compacted,Published,Pasted}},
    [Rescanned] = {Hide,{Compacted}}
};
/* Logical dependencies that may be transported by the identity map,
 * by reconstructing an inverse after a writer, or by prefix extension. */
enum Step { Append=1, Replace, Intern, AllocateHide, Scan, Dispose, Child, Steps };
enum Method { Identity=1, Inverse, Prefix };
#endif
