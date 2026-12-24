static int is_arabic_diacritic(uint32_t cp) {
  return cp == 0x064B || cp == 0x064C || cp == 0x064D || cp == 0x064E || cp == 0x064F || cp == 0x0650 || cp == 0x0651 ||
         cp == 0x0652;
}

static int word_class(uint32_t cp) {
  if (cp < UNICODE_DIRECT_LIMIT) {
    return kWordClassDirect[cp];
  }
  int low = 0;
  int high = (int)(sizeof(kWordClassRanges) / sizeof(kWordClassRanges[0])) - 1;
  while (low <= high) {
    int mid = (low + high) / 2;
    if (cp < kWordClassRanges[mid].first) {
      high = mid - 1;
    } else if (cp > kWordClassRanges[mid].last) {
      low = mid + 1;
    } else {
      return kWordClassRanges[mid].cls;
    }
  }
  return WB_OTHER;
}

static uint32_t fold_codepoint_stage1(uint32_t cp) {
  if (cp < UNICODE_DIRECT_LIMIT) {
    return kFoldDirect[cp];
  }
  int low = 0;
  int high = (int)(sizeof(kFoldRanges) / sizeof(kFoldRanges[0])) - 1;
  while (low <= high) {
    int mid = (low + high) / 2;
    if (cp < kFoldRanges[mid].first) {
      high = mid - 1;
    } else if (cp > kFoldRanges[mid].last) {
      low = mid + 1;
    } else {
      int32_t offset = (int32_t)(cp - kFoldRanges[mid].first);
      return offset % kFoldRanges[mid].step == 0 ? (uint32_t)((int32_t)cp + kFoldRanges[mid].delta) : cp;
    }
  }
  return cp;
}

static uint32_t normalize_codepoint_stage2(uint32_t cp) {
  if (cp == 0x0622 || cp == 0x0623 || cp == 0x0625) {
    return 0x0627;
  }
  if (cp == 0x0649) {
    return 0x064A;
  }
  if (cp == 0x0629) {
    return 0x0647;
  }
  if (cp == 0x0640 || is_arabic_diacritic(cp)) {
    return 0;
  }

  return cp;
}

static int normalize_codepoints_stage2(uint32_t *codepoints, int len) {
  int outLen = 0;
  for (int i = 0; i < len; i++) {
    uint32_t cp = normalize_codepoint_stage2(codepoints[i]);
    if (cp != 0) {
      codepoints[outLen++] = cp;
    }
  }
  return outLen;
}

static int is_digit_codepoint(uint32_t cp) {
  return (cp >= '0' && cp <= '9') || (cp >= 0x0660 && cp <= 0x0669) || (cp >= 0x06F0 && cp <= 0x06F9);
}

/* Marks and invisible characters that vary between spellings of the same word. */
static int is_ignorable_mark(uint32_t cp) {
  if (cp < 0x0600) {
    return cp == 0x00AD;
  }
  if (cp < 0x0700) {
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0640 || cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06ED) ||
           (cp >= 0x0610 && cp <= 0x061A) || cp == 0x061C;
  }
  return (cp >= 0x08D3 && cp <= 0x08FF && cp != 0x08E2) || (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
         (cp >= 0x2060 && cp <= 0x2069) || cp == 0xFEFF;
}

static uint32_t unify_letter_variant(uint32_t cp) {
  switch (cp) {
    case 0x0671: /* alef wasla */
      return 0x0627;
    case 0x06CC: /* Farsi yeh */
      return 0x064A;
    case 0x06A9: /* keheh */
      return 0x0643;
    default:
      return cp;
  }
}

/* Writes the ordinary letters a presentation form stands for, or `cp` itself. Returns how many were written. */
static int expand_presentation_form(uint32_t cp, uint32_t out[PRESENTATION_FORM_MAX_LETTERS]) {
  if (cp >= 0xFB50 && cp <= 0xFEFF) {
    int low = 0;
    int high = (int)(sizeof(kPresentationForms) / sizeof(kPresentationForms[0])) - 1;
    while (low <= high) {
      int mid = (low + high) / 2;
      if (cp < kPresentationForms[mid].form) {
        high = mid - 1;
      } else if (cp > kPresentationForms[mid].form) {
        low = mid + 1;
      } else {
        int count = 0;
        while (count < PRESENTATION_FORM_MAX_LETTERS && kPresentationForms[mid].letters[count] != 0) {
          out[count] = kPresentationForms[mid].letters[count];
          count++;
        }
        return count;
      }
    }
  }
  out[0] = cp;
  return 1;
}

static int is_presentation_form(uint32_t cp) {
  uint32_t letters[PRESENTATION_FORM_MAX_LETTERS];
  return expand_presentation_form(cp, letters) != 1 || letters[0] != cp;
}

/* Rewrites spelling variants that Lucene's ArabicNormalizer keeps apart. */
static int normalize_extended(const uint32_t *in, int len, uint32_t *out) {
  int outLen = 0;
  for (int i = 0; i < len; i++) {
    uint32_t letters[PRESENTATION_FORM_MAX_LETTERS];
    int count = expand_presentation_form(in[i], letters);
    for (int j = 0; j < count; j++) {
      if (!is_ignorable_mark(letters[j])) {
        out[outLen++] = unify_letter_variant(letters[j]);
      }
    }
  }
  return outLen;
}
