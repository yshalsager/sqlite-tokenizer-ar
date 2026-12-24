static int levenshtein_over_limit(int maxEdits) {
  return maxEdits == INT_MAX ? INT_MAX : maxEdits + 1;
}

static int levenshtein_codepoints(const uint32_t *a, int nA, const uint32_t *b, int nB, int maxEdits) {
  if (maxEdits < 0) {
    maxEdits = 0;
  }
  int lenDiff = nA - nB;
  if (lenDiff < 0) {
    lenDiff = -lenDiff;
  }
  if (lenDiff > maxEdits) {
    return levenshtein_over_limit(maxEdits);
  }
  if (nA == nB && nA > 0 && memcmp(a, b, (size_t)nA * sizeof(uint32_t)) == 0) {
    return 0;
  }
  if (nA == 0) {
    return nB;
  }
  if (nB == 0) {
    return nA;
  }

  int local[64];
  int *row = nB < 64 ? local : ar_malloc_array(nB + 1, sizeof(int));
  if (row == NULL) {
    return -1;
  }
  for (int j = 0; j <= nB; j++) {
    row[j] = j;
  }
  int distance = levenshtein_over_limit(maxEdits);
  for (int i = 1; i <= nA; i++) {
    int diagonal = row[0];
    int minInRow = row[0] = i;
    for (int j = 1; j <= nB; j++) {
      int best = diagonal + (a[i - 1] != b[j - 1]);
      diagonal = row[j];
      if (row[j] + 1 < best) {
        best = row[j] + 1;
      }
      if (row[j - 1] + 1 < best) {
        best = row[j - 1] + 1;
      }
      row[j] = best;
      if (best < minInRow) {
        minInRow = best;
      }
    }
    if (minInRow > maxEdits) {
      break;
    }
    if (i == nA && row[nB] <= maxEdits) {
      distance = row[nB];
    }
  }
  if (row != local) {
    sqlite3_free(row);
  }
  return distance;
}
