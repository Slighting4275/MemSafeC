#ifndef MEMSAFEC_SOUNDNESS_MODEL_H
#define MEMSAFEC_SOUNDNESS_MODEL_H

/* Prefix syntax for the two abstract machines. Uppercase names introduce
 * constructors of a datatype. Lowercase names denote defined operations.
 * Words have the interpretation Z/(2^64); Inputs and Key are parameters. */
typedef enum Sort {
    WORD, INPUTS, KEY, AFFINE, BOOL, A_STATE, W_STATE, EXPR, STEP, CODE,
    TERMINAL, A_OBS, W_OBS, NO_SORT
} Sort;

typedef struct Signature {
    const char *name;
    Sort sort;
    unsigned arity;
    Sort child[5];
    bool constructor;
} Signature;

#define OP(name, sort, arity, ...) { name, sort, arity, { __VA_ARGS__ }, false }
#define CT(name, sort, arity, ...) { name, sort, arity, { __VA_ARGS__ }, true }
static const Signature signature[] = {
    OP("zero", WORD, 0), OP("one", WORD, 0), OP("minus-one", WORD, 0),
    OP("+", WORD, 2, WORD, WORD), OP("*", WORD, 2, WORD, WORD),
    OP("pow2", WORD, 1, WORD), OP("shr", WORD, 2, WORD, WORD),
    OP("x0", WORD, 1, INPUTS), OP("x1", WORD, 1, INPUTS),
    OP("x2", WORD, 1, INPUTS), OP("x3", WORD, 1, INPUTS),
    OP("aff", AFFINE, 5, WORD, WORD, WORD, WORD, WORD),
    OP("lit", AFFINE, 1, WORD), OP("plus", AFFINE, 2, AFFINE, AFFINE),
    OP("scale", AFFINE, 2, AFFINE, WORD),
    OP("c0", WORD, 1, AFFINE), OP("c1", WORD, 1, AFFINE), OP("c2", WORD, 1, AFFINE),
    OP("c3", WORD, 1, AFFINE), OP("c4", WORD, 1, AFFINE),
    OP("dot", WORD, 2, AFFINE, INPUTS),
    CT("True", BOOL, 0), CT("False", BOOL, 0),
    OP("same", BOOL, 2, KEY, KEY),
    OP("if-a", AFFINE, 3, BOOL, AFFINE, AFFINE), OP("if-w", WORD, 3, BOOL, WORD, WORD),
    CT("NilA", A_STATE, 0), CT("PutA", A_STATE, 3, A_STATE, KEY, AFFINE),
    CT("NilW", W_STATE, 0), CT("PutW", W_STATE, 3, W_STATE, KEY, WORD),
    OP("get-a", AFFINE, 2, A_STATE, KEY), OP("get-w", WORD, 2, W_STATE, KEY),
    OP("lift", W_STATE, 2, A_STATE, INPUTS),
    CT("Arg0", EXPR, 0), CT("Arg1", EXPR, 0), CT("Arg2", EXPR, 0), CT("Arg3", EXPR, 0),
    CT("Literal", EXPR, 1, WORD), CT("Read", EXPR, 1, KEY),
    CT("Add", EXPR, 2, KEY, KEY), CT("Sub", EXPR, 2, KEY, KEY),
    CT("MulL", EXPR, 2, WORD, KEY), CT("MulR", EXPR, 2, KEY, WORD),
    CT("Shl", EXPR, 2, KEY, WORD), CT("Shr", EXPR, 2, WORD, WORD),
    OP("eval-a", AFFINE, 2, EXPR, A_STATE), OP("eval-w", WORD, 3, EXPR, W_STATE, INPUTS),
    CT("Skip", STEP, 0), CT("Write", STEP, 2, KEY, EXPR),
    OP("step-a", A_STATE, 2, STEP, A_STATE), OP("step-w", W_STATE, 3, STEP, W_STATE, INPUTS),
    CT("End", CODE, 0), CT("Next", CODE, 2, STEP, CODE),
    OP("run-a", A_STATE, 2, CODE, A_STATE), OP("run-w", W_STATE, 3, CODE, W_STATE, INPUTS),
    CT("Return", TERMINAL, 1, KEY), CT("Trap", TERMINAL, 0),
    CT("RetA", A_OBS, 1, AFFINE), CT("TrapA", A_OBS, 0),
    CT("RetW", W_OBS, 1, WORD), CT("TrapW", W_OBS, 0),
    OP("obs-a", A_OBS, 2, TERMINAL, A_STATE), OP("obs-w", W_OBS, 2, TERMINAL, W_STATE),
    OP("obs-lift", W_OBS, 2, A_OBS, INPUTS),
};
#undef CT
#undef OP

typedef enum Orientation { FORWARD, RING_RULE, LIFT_BASE, LIFT_STEP } Orientation;
typedef struct Definition { const char *equation; Orientation orientation; } Definition;
#define DEF(eq) { eq, FORWARD }
#define RING(eq) { eq, RING_RULE }
static const Definition definitions[] = {
    RING("lit $w = aff $w zero zero zero zero"),
    RING("plus $a $b = aff + c0 $a c0 $b + c1 $a c1 $b + c2 $a c2 $b + c3 $a c3 $b + c4 $a c4 $b"),
    RING("scale $a $w = aff * c0 $a $w * c1 $a $w * c2 $a $w * c3 $a $w * c4 $a $w"),
    RING("c0 aff $w0 $w1 $w2 $w3 $w4 = $w0"),
    RING("c1 aff $w0 $w1 $w2 $w3 $w4 = $w1"),
    RING("c2 aff $w0 $w1 $w2 $w3 $w4 = $w2"),
    RING("c3 aff $w0 $w1 $w2 $w3 $w4 = $w3"),
    RING("c4 aff $w0 $w1 $w2 $w3 $w4 = $w4"),
    RING("dot $a $x = + + + + c0 $a * c1 $a x0 $x * c2 $a x1 $x * c3 $a x2 $x * c4 $a x3 $x"),
    DEF("if-a True $a $b = $a"), DEF("if-a False $a $b = $b"),
    DEF("if-w True $w0 $w1 = $w0"), DEF("if-w False $w0 $w1 = $w1"),
    DEF("get-a NilA $k = lit zero"),
    DEF("get-a PutA $s $j $a $k = if-a same $j $k $a get-a $s $k"),
    DEF("get-w NilW $k = zero"),
    DEF("get-w PutW $m $j $w $k = if-w same $j $k $w get-w $m $k"),
    { "lift NilA $x = NilW", LIFT_BASE },
    { "lift PutA $s $k $a $x = PutW lift $s $x $k dot $a $x", LIFT_STEP },
    DEF("step-a Skip $s = $s"),
    DEF("step-a Write $k $e $s = PutA $s $k eval-a $e $s"),
    DEF("step-w Skip $m $x = $m"),
    DEF("step-w Write $k $e $m $x = PutW $m $k eval-w $e $m $x"),
    DEF("run-a End $s = $s"),
    DEF("run-w End $m $x = $m"),
    DEF("run-a Next $i $p $s = run-a $p step-a $i $s"),
    DEF("run-w Next $i $p $m $x = run-w $p step-w $i $m $x $x"),
    DEF("obs-a Return $k $s = RetA get-a $s $k"),
    DEF("obs-a Trap $s = TrapA"),
    DEF("obs-w Return $k $m = RetW get-w $m $k"),
    DEF("obs-w Trap $m = TrapW"),
    DEF("obs-lift RetA $a $x = RetW dot $a $x"),
    DEF("obs-lift TrapA $x = TrapW"),
    DEF("eval-a Arg0 $s = aff zero one zero zero zero"),
    DEF("eval-a Arg1 $s = aff zero zero one zero zero"),
    DEF("eval-a Arg2 $s = aff zero zero zero one zero"),
    DEF("eval-a Arg3 $s = aff zero zero zero zero one"),
    DEF("eval-w Arg0 $m $x = x0 $x"), DEF("eval-w Arg1 $m $x = x1 $x"),
    DEF("eval-w Arg2 $m $x = x2 $x"), DEF("eval-w Arg3 $m $x = x3 $x"),
    DEF("eval-a Literal $w $s = lit $w"),
    DEF("eval-w Literal $w $m $x = $w"),
    DEF("eval-a Read $k $s = get-a $s $k"),
    DEF("eval-w Read $k $m $x = get-w $m $k"),
    DEF("eval-a Add $k $j $s = plus get-a $s $k get-a $s $j"),
    DEF("eval-w Add $k $j $m $x = + get-w $m $k get-w $m $j"),
    DEF("eval-a Sub $k $j $s = plus get-a $s $k scale get-a $s $j minus-one"),
    DEF("eval-w Sub $k $j $m $x = + get-w $m $k * minus-one get-w $m $j"),
    DEF("eval-a MulL $w $k $s = scale get-a $s $k $w"),
    DEF("eval-w MulL $w $k $m $x = * $w get-w $m $k"),
    DEF("eval-a MulR $k $w $s = scale get-a $s $k $w"),
    DEF("eval-w MulR $k $w $m $x = * get-w $m $k $w"),
    DEF("eval-a Shl $k $w $s = scale get-a $s $k pow2 $w"),
    DEF("eval-w Shl $k $w $m $x = * get-w $m $k pow2 $w"),
    DEF("eval-a Shr $w0 $w1 $s = lit shr $w0 $w1"),
    DEF("eval-w Shr $w0 $w1 $m $x = shr $w0 $w1"),
};
#undef DEF
#undef RING

#endif
