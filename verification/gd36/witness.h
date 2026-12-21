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
#endif
