/* Spells an option term the way extended_normalization spells tokens at the stage they are compared. */
static int extend_option_term(char **term, int *len, int afterNormalization) {
  uint32_t *codepoints = ar_malloc_array(*len + 1, sizeof(uint32_t));
  uint32_t *expanded = sqlite3_malloc64(((sqlite3_uint64)*len + 1) * PRESENTATION_FORM_MAX_LETTERS * sizeof(uint32_t));
  /* A code point becomes at most four letters of two bytes, and takes at least two bytes when it expands. */
  int cap = 0;
  int rc = ar_checked_int_sum((sqlite3_int64)*len * 4, 1, &cap);
  char *out = rc == SQLITE_OK ? sqlite3_malloc64((sqlite3_uint64)cap) : NULL;
  if (rc == SQLITE_OK && (codepoints == NULL || expanded == NULL || out == NULL)) {
    rc = SQLITE_NOMEM;
  }
  if (rc == SQLITE_OK) {
    int count = normalize_extended(codepoints, utf8_to_codepoints(*term, *len, codepoints, *len), expanded);
    if (afterNormalization) {
      count = normalize_codepoints_stage2(expanded, count);
    }
    *len = codepoints_to_utf8(expanded, count, out, cap - 1);
    out[*len] = '\0';
    sqlite3_free(*term);
    *term = out;
    out = NULL;
  }
  sqlite3_free(codepoints);
  sqlite3_free(expanded);
  sqlite3_free(out);
  return rc;
}

static int extend_option_terms(ArabicTokenizer *tokenizer) {
  int rc = SQLITE_OK;
  for (int i = 0; rc == SQLITE_OK && i < tokenizer->stopwordCount; i++) {
    char *term = (char *)tokenizer->stopwords[i].term;
    rc = extend_option_term(&term, &tokenizer->stopwords[i].len, 0);
    tokenizer->stopwords[i].term = term;
  }
  for (int i = 0; rc == SQLITE_OK && i < tokenizer->stemExclusionCount; i++) {
    rc = extend_option_term(&tokenizer->stemExclusions[i].term, &tokenizer->stemExclusions[i].len, 1);
  }
  return rc;
}

static int arabic_create(void *ctx, const char **argv, int argc, Fts5Tokenizer **ppOut) {
  (void)ctx;

  ArabicTokenizer *tokenizer = sqlite3_malloc(sizeof(*tokenizer));
  if (tokenizer == NULL) {
    return SQLITE_NOMEM;
  }
  memset(tokenizer, 0, sizeof(*tokenizer));

  for (int i = 0; i < argc; i++) {
    const char *arg = argv[i];
    if (arg == NULL) {
      arabic_free_tokenizer_data(tokenizer);
      sqlite3_free(tokenizer);
      return SQLITE_ERROR;
    }
    const char *stemPrefix = "stem_exclusion=";
    const char *stopPrefix = "stopwords=";
    size_t stemPrefixLen = strlen(stemPrefix);
    size_t stopPrefixLen = strlen(stopPrefix);
    if (strncmp(arg, stemPrefix, stemPrefixLen) == 0) {
      int rc = add_stem_exclusion_csv(tokenizer, arg + stemPrefixLen);
      if (rc != SQLITE_OK) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return rc;
      }
    } else if (strcmp(arg, "stem_exclusion") == 0) {
      if (i + 1 >= argc) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return SQLITE_ERROR;
      }
      int rc = add_stem_exclusion_csv(tokenizer, argv[++i]);
      if (rc != SQLITE_OK) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return rc;
      }
    } else if (strncmp(arg, stopPrefix, stopPrefixLen) == 0) {
      tokenizer->hasCustomStopwords = 1;
      int rc = add_stopwords_csv(tokenizer, arg + stopPrefixLen);
      if (rc != SQLITE_OK) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return rc;
      }
    } else if (strcmp(arg, "stopwords") == 0) {
      if (i + 1 >= argc) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return SQLITE_ERROR;
      }
      tokenizer->hasCustomStopwords = 1;
      int rc = add_stopwords_csv(tokenizer, argv[++i]);
      if (rc != SQLITE_OK) {
        arabic_free_tokenizer_data(tokenizer);
        sqlite3_free(tokenizer);
        return rc;
      }
    } else if (strcmp(arg, "disable_stopwords") == 0) {
      tokenizer->hasCustomStopwords = 1;
    } else if (strcmp(arg, "honorific_expansions") == 0) {
      tokenizer->enableHonorificExpansions = 1;
    } else if (strcmp(arg, "extended_normalization") == 0) {
      tokenizer->extendedNormalization = 1;
    } else {
      arabic_free_tokenizer_data(tokenizer);
      sqlite3_free(tokenizer);
      return SQLITE_ERROR;
    }
  }

  if (tokenizer->extendedNormalization) {
    int rc = extend_option_terms(tokenizer);
    if (rc != SQLITE_OK) {
      arabic_free_tokenizer_data(tokenizer);
      sqlite3_free(tokenizer);
      return rc;
    }
  }
  if (tokenizer->stopwordCount > 1) {
    qsort(tokenizer->stopwords, (size_t)tokenizer->stopwordCount, sizeof(StopwordTerm), compare_stopwords);
  }
  *ppOut = (Fts5Tokenizer *)tokenizer;
  return SQLITE_OK;
}
