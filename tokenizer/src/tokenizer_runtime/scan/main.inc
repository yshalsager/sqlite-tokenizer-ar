static int emit_analyzed_query(
    void *pCtx,
    const char *pText,
    int nText,
    int (*xToken)(void *pCtx, int tflags, const char *pToken, int nToken, int iStart, int iEnd)) {
  int start = ANALYZED_QUERY_PREFIX_LEN;
  for (int i = start; i <= nText; i++) {
    if (i < nText && pText[i] != ' ') {
      continue;
    }
    if (i > start) {
      int rc = xToken(pCtx, 0, pText + start, i - start, start, i);
      if (rc != SQLITE_OK) {
        return rc;
      }
    }
    start = i + 1;
  }
  return SQLITE_OK;
}

static int arabic_tokenize_scan(
    ArabicTokenizer *tokenizer,
    void *pCtx,
    int flags,
    const char *pText,
    int nText,
    int (*xToken)(void *pCtx, int tflags, const char *pToken, int nToken, int iStart, int iEnd)) {
  int emitPositions = ((flags & ARABIC_TOKENIZE_EMIT_POSITIONS) != 0);
  int logicalPosition = 0;
  WordScanner scanner;
  scanner.text = pText;
  scanner.nText = nText;
  uint32_t expanded[TOKEN_MAX_UTF16_UNITS * PRESENTATION_FORM_MAX_LETTERS];
  uint32_t *codepoints = tokenizer->extendedNormalization ? expanded : scanner.codepoints;
  char term[TOKEN_MAX_UTF8_BYTES];

  int idx = 0;
  while (idx < nText) {
    WordCursor cursor = {0};
    cursor.pos = idx;
    word_cursor_peek(&scanner, &cursor);
    if (cursor.cls == WB_END) {
      idx++;
      continue;
    }
    int start = idx;
    int isToken = scan_token(&scanner, &cursor);
    idx = cursor.pos;
    if (!isToken) {
      continue;
    }

    int position = logicalPosition++;
    int len = cursor.count;
    for (int i = 0; i < len; i++) {
      scanner.codepoints[i] = fold_codepoint_stage1(scanner.codepoints[i]);
    }
    if (tokenizer->extendedNormalization) {
      len = normalize_extended(scanner.codepoints, len, expanded);
    }
    int termLen = codepoints_to_utf8(codepoints, len, term, (int)sizeof(term));
    if (is_stopword(tokenizer, term, termLen)) {
      continue;
    }

    len = normalize_codepoints_stage2(codepoints, len);
    if (len == 0) {
      /* Tatweel-only word. Lucene indexes an empty term; FTS5 cannot, so documents get a placeholder. */
      if ((flags & FTS5_TOKENIZE_DOCUMENT) == 0) {
        continue;
      }
      memcpy(term, EMPTY_TERM_SENTINEL, EMPTY_TERM_SENTINEL_LEN);
      termLen = EMPTY_TERM_SENTINEL_LEN;
    } else {
      int excluded = 0;
      if (tokenizer->stemExclusionCount > 0) {
        termLen = codepoints_to_utf8(codepoints, len, term, (int)sizeof(term));
        excluded = is_stem_exclusion(tokenizer, term, termLen);
      }
      if (!excluded) {
        len = stem_codepoints_arabic_light(codepoints, len);
        termLen = codepoints_to_utf8(codepoints, len, term, (int)sizeof(term));
      }
    }

    int rc = xToken(pCtx, 0, term, termLen, emitPositions ? position : start, emitPositions ? position : idx);
    if (rc != SQLITE_OK) {
      return rc;
    }
  }

  return SQLITE_OK;
}

static int arabic_tokenize(
    Fts5Tokenizer *pTokenizer,
    void *pCtx,
    int flags,
    const char *pText,
    int nText,
    int (*xToken)(void *pCtx, int tflags, const char *pToken, int nToken, int iStart, int iEnd)) {
  ArabicTokenizer *tokenizer = (ArabicTokenizer *)pTokenizer;
  char *expandedText = NULL;
  const char *scanText = pText;
  int scanLen = nText;

  if (tokenizer->enableHonorificExpansions) {
    int rc = expand_honorific_phrases(pText, nText, &expandedText, &scanLen);
    if (rc != SQLITE_OK) {
      return rc;
    }
    if (expandedText != NULL) {
      scanText = expandedText;
    }
  }

  int rc = arabic_tokenize_scan(tokenizer, pCtx, flags, scanText, scanLen, xToken);
  sqlite3_free(expandedText);
  return rc;
}

/* What FTS5 calls. Only MATCH strings may carry the analyzed prefix or the no-hit placeholder: internal callers pass user and page text. */
static int arabic_tokenize_fts5(
    Fts5Tokenizer *pTokenizer,
    void *pCtx,
    int flags,
    const char *pText,
    int nText,
    int (*xToken)(void *pCtx, int tflags, const char *pToken, int nToken, int iStart, int iEnd)) {
  if ((flags & FTS5_TOKENIZE_QUERY) != 0 && nText > ANALYZED_QUERY_PREFIX_LEN &&
      memcmp(pText, ANALYZED_QUERY_PREFIX, ANALYZED_QUERY_PREFIX_LEN) == 0) {
    return emit_analyzed_query(pCtx, pText, nText, xToken);
  }
  if ((flags & FTS5_TOKENIZE_QUERY) != 0 && nText == NO_HIT_QUERY_LEN && memcmp(pText, NO_HIT_QUERY, NO_HIT_QUERY_LEN) == 0) {
    return xToken(pCtx, 0, ANALYZED_QUERY_PREFIX, ANALYZED_QUERY_PREFIX_LEN, 0, nText);
  }
  return arabic_tokenize(pTokenizer, pCtx, flags, pText, nText, xToken);
}
