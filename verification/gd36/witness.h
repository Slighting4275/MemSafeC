#ifndef GD36_WITNESS_H
#define GD36_WITNESS_H
/* Proof over a common substitution, not a collection of independent
 * existential observations. Each column denotes a typed free variable.
 * A new variable denotes the corresponding projection of the SINGLE
 * operation result in this rule instance. Unchanged terms may themselves
 * be arbitrary constructor trees, including earlier successful merges. */
enum Column {
    Execution, Cut, Activation, Suspended, Sequence, Descriptor, Backing,
    Generation, Index, Interval, Initialized, Permission, Occurrence,
    ConstructorHistory, TokenValue, Spelling, TextOwner, TextEvent,
    TextInterval, InverseHistory, HideHistory, Services, Columns
};
#define BIT(c) (1u << (c))
#define STATE (BIT(Execution)|BIT(Cut)|BIT(Activation)|BIT(Suspended)|BIT(Services))
#define VECTOR (BIT(Sequence)|BIT(Descriptor)|BIT(Backing)|BIT(Generation)|BIT(Index)|BIT(Interval)|BIT(Initialized)|BIT(Permission))
#define ORIGIN (BIT(Occurrence)|BIT(ConstructorHistory)|BIT(TokenValue)|BIT(HideHistory))
#define TEXT (BIT(Spelling)|BIT(TextOwner)|BIT(TextEvent)|BIT(TextInterval)|BIT(InverseHistory))
#define ALL ((1u<<Columns)-1)
static_assert((STATE|VECTOR|ORIGIN|TEXT)==ALL);
enum Transition {
    Raw536=1, Cache536, Ordinary546, Marker546, Quoted546, Optional508,
    SpareAppend, MovedAppend, Resume, Compact466, ChooseLeft, ChooseRight,
    SuccessfulScan, FailedScan, Hide572, Schedule579, Transitions
};

/* Columns are terms over two inputs. The frame has the current
 * destination and its suspended resources. The captured variable
 * denotes the chosen element BEFORE the edit, never a lookup in the
 * resulting word. Fresh terms are bound by this transition. */
enum SourceTerm { FrameTerm, CapturedTerm, ResultTerm, Terms };
typedef struct { unsigned columns[Terms]; } Mapping;
static Mapping transport_map(unsigned action) {
    unsigned result=BIT(Cut), capture=0;
    unsigned captureValue=ORIGIN|TEXT;
    unsigned emit=BIT(Sequence)|BIT(Index)|BIT(Interval)|BIT(Initialized)|
                  BIT(Occurrence)|BIT(ConstructorHistory)|BIT(TokenValue);
    unsigned services=BIT(Services)|BIT(InverseHistory);
    switch (action) {
    case Raw536: case Cache536: case Optional508:
    case Ordinary546: case Marker546: case Quoted546:
        /* Successful append into a prepared slot. For 546 the argument
         * is the constructed replacement, before the final spacing edit.
         * Allocation, if needed, is a separate preceding transition. */
        result |= emit;
        capture = captureValue;
        break;
    case SpareAppend: result |= BIT(Sequence)|BIT(Initialized); break;
    case MovedAppend:
        /* An older occurrence, reacquired at the same logical index. */
        result |= BIT(Sequence)|BIT(Initialized)|BIT(Generation)|BIT(Interval);
        break;
    case Resume:
        /* A nested return with the private destination suspended.
         * Snapshot of the rest of the stack may include a new cache. */
        result |= services|BIT(Suspended);
        break;
    case Compact466:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval);
        capture = captureValue;
        break;
    case ChooseLeft: case ChooseRight:
        /* Source is the left or right value selected by 307, respectively.
         * Result history records BOTH parents even when their bytes agree. */
        result |= BIT(Sequence)|BIT(Occurrence)|BIT(ConstructorHistory)|BIT(TokenValue);
        capture = captureValue;
        break;
    case SuccessfulScan:
        result |= services|BIT(Sequence)|ORIGIN|TEXT;
        break;
    case FailedScan: result |= services; break;
    case Hide572:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval)|ORIGIN|BIT(Services);
        capture = TEXT;
        break;
    case Schedule579:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval)|BIT(Initialized);
        capture = captureValue;
        break;
    default: REQUIRE(false);
    }
    capture &= ~result;
    return (Mapping){{ALL & ~(result|capture),capture,result}};
}
#endif
