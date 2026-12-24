static int compare_stopwords(const void *left, const void *right) {
  const StopwordTerm *a = (const StopwordTerm *)left;
  const StopwordTerm *b = (const StopwordTerm *)right;
  if (a->len != b->len) {
    return a->len < b->len ? -1 : 1;
  }
  return memcmp(a->term, b->term, (size_t)a->len);
}

static int is_stopword(const ArabicTokenizer *tokenizer, const char *token, int nToken) {
  const StopwordTerm *stopwords = kArabicStopwords99;
  int count = kArabicStopwords99Count;
  if (tokenizer->hasCustomStopwords) {
    stopwords = tokenizer->stopwords;
    count = tokenizer->stopwordCount;
  }
  if (count == 0 || nToken > stopwords[count - 1].len) {
    return 0;
  }
  StopwordTerm key = {token, nToken};
  return bsearch(&key, stopwords, (size_t)count, sizeof(StopwordTerm), compare_stopwords) != NULL;
}
