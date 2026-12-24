/* Each word of a flat query nests two levels. Clauses hold 8 KiB values, so recursive walkers keep them on the heap. */
#define QUERY_AST_MAX_DEPTH 64

typedef struct ParsedSimpleAstClause {
  const char *occur;
  int nOccur;
  const char *kind;
  int nKind;
  int hasScope;
  char value[8192];
  int nValue;
} ParsedSimpleAstClause;

