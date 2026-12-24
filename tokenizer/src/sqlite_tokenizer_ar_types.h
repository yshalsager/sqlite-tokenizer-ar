#ifndef SQLITE_TOKENIZER_AR_TYPES_H
#define SQLITE_TOKENIZER_AR_TYPES_H

/* Internal placeholder for analyzer-empty tokens (e.g., tatweel-only terms). */
#define EMPTY_TERM_SENTINEL "\xEE\x80\x80" /* U+E000 */
#define EMPTY_TERM_SENTINEL_LEN 3
/* FTS5 analyzes every MATCH string. Text after this prefix is already analyzed and is split on spaces only. */
#define ANALYZED_QUERY_PREFIX "\xEE\x80\x81" /* U+E001 */
#define ANALYZED_QUERY_PREFIX_LEN 3
/* Lucene's StandardTokenizer splits longer words at this many UTF-16 units. */
#define TOKEN_MAX_UTF16_UNITS 255
/* Large enough for expanded presentation forms: four two-byte letters per unit. */
#define TOKEN_MAX_UTF8_BYTES (TOKEN_MAX_UTF16_UNITS * 8)
#define LUCENE_MAX_INT4 231
#define LUCENE_NUM_FREE_VALUES (255 - LUCENE_MAX_INT4)

typedef struct StemExclusionTerm {
  char *term;
  int len;
} StemExclusionTerm;

typedef struct StopwordTerm {
  const char *term;
  int len;
} StopwordTerm;

typedef struct ArabicTokenizer {
  StemExclusionTerm *stemExclusions;
  int stemExclusionCount;
  StopwordTerm *stopwords;
  int stopwordCount;
  int hasCustomStopwords;
  int enableHonorificExpansions;
  int extendedNormalization;
} ArabicTokenizer;

typedef struct AnalyzeTermsBuffer {
  char **terms;
  int *termLens;
  int *positions;
  int count;
  int cap;
  int rc;
} AnalyzeTermsBuffer;

typedef struct NormalizeOptions {
  int ignoreDiacritics;
  int ignoreHamzaForms;
  int ignoreLetterForms;
  int ignoreDigitForms;
  int lowercase;
  int keepWildcards;
  int collapseSeparators; /* any run of non-word characters becomes one space */
} NormalizeOptions;

#ifndef FTS5_TOKENIZE_QUERY
#define FTS5_TOKENIZE_QUERY 0x0001
#endif

/* Internal tokenizer mode used by helper UDFs to return logical positions. */
#define ARABIC_TOKENIZE_EMIT_POSITIONS 0x10000

static int arabic_tokenize(
    Fts5Tokenizer *pTokenizer,
    void *pCtx,
    int flags,
    const char *pText,
    int nText,
    int (*xToken)(void *pCtx, int tflags, const char *pToken, int nToken, int iStart, int iEnd));
static int arabic_create(void *ctx, const char **argv, int argc, Fts5Tokenizer **ppOut);
static void arabic_delete(Fts5Tokenizer *pTokenizer);

#endif
