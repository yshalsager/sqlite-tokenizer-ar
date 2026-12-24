/*
 * UAX #29 word segmentation as implemented by Lucene's StandardTokenizer
 * (lucene/core/.../standard/StandardTokenizerImpl.jflex, 9.9.0).
 */

/* A token under construction. The code point at `pos` is already decoded but not yet part of the token. */
typedef struct WordCursor {
  int pos;
  int units;
  int count;
  int cls;
  int nextLen;
  uint32_t nextCp;
} WordCursor;

typedef struct WordScanner {
  const char *text;
  int nText;
  uint32_t codepoints[TOKEN_MAX_UTF16_UNITS];
} WordScanner;

enum { WB_END = -1 };

static void word_cursor_peek(const WordScanner *scanner, WordCursor *cursor) {
  if (!utf8_decode(scanner->text + cursor->pos, scanner->nText - cursor->pos, &cursor->nextLen, &cursor->nextCp) ||
      cursor->units + (cursor->nextCp > 0xFFFF ? 2 : 1) > TOKEN_MAX_UTF16_UNITS) {
    cursor->cls = WB_END;
    return;
  }
  cursor->cls = word_class(cursor->nextCp);
}

static void word_cursor_advance(WordScanner *scanner, WordCursor *cursor) {
  scanner->codepoints[cursor->count++] = cursor->nextCp;
  cursor->units += cursor->nextCp > 0xFFFF ? 2 : 1;
  cursor->pos += cursor->nextLen;
  word_cursor_peek(scanner, cursor);
}

static int word_class_extends(int cls) {
  return cls == WB_EXTEND || cls == WB_ZWJ || cls == WB_EMOJI_MODIFIER || cls == WB_SOUTH_EAST_ASIAN_MARK;
}

/* WB4: marks, format characters and joiners stay with the character before them. */
static void word_cursor_advance_with_marks(WordScanner *scanner, WordCursor *cursor) {
  do {
    word_cursor_advance(scanner, cursor);
  } while (word_class_extends(cursor->cls));
}

static int word_class_is_letter(int cls) {
  return cls == WB_LETTER || cls == WB_HEBREW;
}

static int word_class_joins(int prev, int cls) {
  if (cls == WB_EXTEND_NUM_LET) {
    return 1;
  }
  if (cls == WB_KATAKANA) {
    return prev == WB_KATAKANA || prev == WB_EXTEND_NUM_LET;
  }
  return (word_class_is_letter(cls) || cls == WB_NUMERIC) && prev != WB_KATAKANA;
}

/* WB6, WB7b, WB12: punctuation that only joins when the right kind of character follows it. */
static int word_class_joins_across(int prev, int mid, int next) {
  if (mid == WB_DOUBLE_QUOTE) {
    return prev == WB_HEBREW && next == WB_HEBREW;
  }
  int shared = (mid == WB_MID_NUM_LET || mid == WB_SINGLE_QUOTE);
  if (word_class_is_letter(prev)) {
    return (shared || mid == WB_MID_LETTER) && word_class_is_letter(next);
  }
  return prev == WB_NUMERIC && (shared || mid == WB_MID_NUM) && next == WB_NUMERIC;
}

static int scan_word(WordScanner *scanner, WordCursor *cursor) {
  int prev = WB_EXTEND_NUM_LET;
  int hasWord = 0;
  for (;;) {
    if (word_class_joins(prev, cursor->cls)) {
      prev = cursor->cls;
      hasWord |= prev != WB_EXTEND_NUM_LET;
      word_cursor_advance_with_marks(scanner, cursor);
      continue;
    }
    if (cursor->cls < WB_MID_LETTER || cursor->cls > WB_DOUBLE_QUOTE) {
      return hasWord;
    }
    int mid = cursor->cls;
    WordCursor ahead = *cursor;
    word_cursor_advance_with_marks(scanner, &ahead);
    if (word_class_joins_across(prev, mid, ahead.cls)) {
      *cursor = ahead;
    } else if (prev == WB_HEBREW && mid == WB_SINGLE_QUOTE) {
      *cursor = ahead;
      prev = WB_OTHER;
    } else {
      return hasWord;
    }
  }
}

static int scan_emoji(WordScanner *scanner, WordCursor *cursor) {
  int joined = 0;
  do {
    do {
      joined = cursor->cls == WB_ZWJ;
      word_cursor_advance(scanner, cursor);
    } while (word_class_extends(cursor->cls));
  } while (joined && cursor->cls == WB_EMOJI);
  return 1;
}

/* Scans from `cursor`, whose class has been peeked. Returns 0 when what it passed over is not a token. */
static int scan_token(WordScanner *scanner, WordCursor *cursor) {
  switch (cursor->cls) {
    case WB_LETTER:
    case WB_HEBREW:
    case WB_NUMERIC:
    case WB_KATAKANA:
    case WB_EXTEND_NUM_LET:
      return scan_word(scanner, cursor);
    case WB_HAN:
    case WB_HIRAGANA:
      word_cursor_advance_with_marks(scanner, cursor);
      return 1;
    case WB_SOUTH_EAST_ASIAN:
    case WB_SOUTH_EAST_ASIAN_MARK:
      do {
        word_cursor_advance_with_marks(scanner, cursor);
      } while (cursor->cls == WB_SOUTH_EAST_ASIAN);
      return 1;
    case WB_EMOJI:
    case WB_EMOJI_MODIFIER:
      return scan_emoji(scanner, cursor);
    case WB_REGIONAL_INDICATOR:
      word_cursor_advance_with_marks(scanner, cursor);
      if (cursor->cls != WB_REGIONAL_INDICATOR) {
        return 0;
      }
      word_cursor_advance_with_marks(scanner, cursor);
      return 1;
    default:
      word_cursor_advance(scanner, cursor);
      return 0;
  }
}
