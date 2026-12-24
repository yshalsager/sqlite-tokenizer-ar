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
