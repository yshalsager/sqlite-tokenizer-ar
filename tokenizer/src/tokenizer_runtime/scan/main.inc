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
  uint32_t *codepoints = scanner.codepoints;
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
      codepoints[i] = fold_codepoint_stage1(codepoints[i]);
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

  if (tokenizer != NULL && tokenizer->enableHonorificExpansions) {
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
