static uint32_t normalize_codepoint_with_options(uint32_t cp, const NormalizeOptions *options) {
  if (options->keepWildcards && (cp == '*' || cp == '?')) {
    return cp;
  }
  if (options->lowercase && !is_digit_codepoint(cp)) {
    cp = fold_codepoint_stage1(cp);
  }
  if (options->ignoreDiacritics && (options->indexForms ? cp == 0x0640 || is_arabic_diacritic(cp) : is_ignorable_mark(cp))) {
    return 0;
  }
  if (options->ignoreHamzaForms && (cp == 0x0622 || cp == 0x0623 || cp == 0x0625)) {
    return 0x0627;
  }
  if (options->ignoreLetterForms) {
    if (cp == 0x0649) {
      return 0x064A;
    }
    if (cp == 0x0629) {
      return 0x0647;
    }
    if (!options->indexForms) {
      cp = unify_letter_variant(cp);
    }
  }
  if (options->ignoreDigitForms) {
    if (cp >= 0x0660 && cp <= 0x0669) {
      return (uint32_t)('0' + (cp - 0x0660));
    }
    if (cp >= 0x06F0 && cp <= 0x06F9) {
      return (uint32_t)('0' + (cp - 0x06F0));
    }
  }
  return cp;
}

/* Normalizes one source code point into zero or more. */
static int normalize_codepoint_expanded(uint32_t cp, const NormalizeOptions *options, uint32_t out[PRESENTATION_FORM_MAX_LETTERS]) {
  uint32_t letters[PRESENTATION_FORM_MAX_LETTERS] = {cp};
  int count = options->ignoreLetterForms && !options->indexForms ? expand_presentation_form(cp, letters) : 1;
  int outCount = 0;
  for (int i = 0; i < count; i++) {
    uint32_t normalized = normalize_codepoint_with_options(letters[i], options);
    if (normalized != 0) {
      out[outCount++] = normalized;
    }
  }
  return outCount;
}

static int normalize_text_with_options(
    const char *input,
    int nInput,
    const NormalizeOptions *options,
    char **zOut,
    int *nOut) {
  int cap = 0;
  int capRc = ar_utf8_expanded_capacity(nInput, &cap);
  if (capRc != SQLITE_OK) {
    return capRc;
  }
  char *out = sqlite3_malloc64((sqlite3_uint64)cap);
  if (out == NULL) {
    return SQLITE_NOMEM;
  }
  int inPos = 0;
  int outPos = 0;
  while (inPos < nInput) {
    int consumed = 0;
    uint32_t cp = 0;
    if (!utf8_decode(input + inPos, nInput - inPos, &consumed, &cp)) {
      inPos++;
      continue;
    }
    inPos += consumed;
    uint32_t normalized[PRESENTATION_FORM_MAX_LETTERS];
    int normalizedCount = normalize_codepoint_expanded(cp, options, normalized);
    char encoded[PRESENTATION_FORM_MAX_LETTERS * 4];
    int encodedLen = codepoints_to_utf8(normalized, normalizedCount, encoded, (int)sizeof(encoded));
    if (encodedLen <= 0) {
      continue;
    }
    int required = 0;
    if (ar_checked_int_sum(outPos, encodedLen + 1, &required) != SQLITE_OK) {
      sqlite3_free(out);
      return SQLITE_TOOBIG;
    }
    if (required > cap) {
      int nextCap = 0;
      int growRc = ar_grow_capacity(cap, required, 64, &nextCap);
      if (growRc != SQLITE_OK) {
        sqlite3_free(out);
        return growRc;
      }
      char *next = sqlite3_realloc64(out, (sqlite3_uint64)nextCap);
      if (next == NULL) {
        sqlite3_free(out);
        return SQLITE_NOMEM;
      }
      out = next;
      cap = nextCap;
    }
    memcpy(out + outPos, encoded, (size_t)encodedLen);
    outPos += encodedLen;
  }
  out[outPos] = '\0';
  *zOut = out;
  *nOut = outPos;
  return SQLITE_OK;
}

static int sqlite_value_bool(sqlite3_value *value, int defaultValue) {
  if (value == NULL || sqlite3_value_type(value) == SQLITE_NULL) {
    return defaultValue;
  }
  return sqlite3_value_int(value) != 0;
}

