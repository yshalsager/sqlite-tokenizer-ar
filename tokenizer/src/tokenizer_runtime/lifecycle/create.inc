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

  if (tokenizer->stopwordCount > 1) {
    qsort(tokenizer->stopwords, (size_t)tokenizer->stopwordCount, sizeof(StopwordTerm), compare_stopwords);
  }
  *ppOut = (Fts5Tokenizer *)tokenizer;
  return SQLITE_OK;
}
