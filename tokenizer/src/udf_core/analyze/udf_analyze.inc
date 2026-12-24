typedef struct AnalyzeJson {
  char *json;
  int len;
  int cap;
  int positions;
} AnalyzeJson;

static int analyze_append_json(void *ctx, int flags, const char *token, int nToken, int position, int end) {
  (void)flags;
  (void)end;
  AnalyzeJson *out = ctx;
  if (nToken == EMPTY_TERM_SENTINEL_LEN && memcmp(token, EMPTY_TERM_SENTINEL, EMPTY_TERM_SENTINEL_LEN) == 0) {
    return SQLITE_OK;
  }
  int rc = json_builder_append_char(&out->json, &out->len, &out->cap, out->len == 0 ? '[' : ',');
  if (rc == SQLITE_OK && out->positions) {
    rc = json_builder_append_bytes(&out->json, &out->len, &out->cap, "{\"term\":", 8);
  }
  if (rc == SQLITE_OK) {
    rc = json_builder_append_escaped_string(&out->json, &out->len, &out->cap, token, nToken);
  }
  if (rc == SQLITE_OK && out->positions) {
    rc = json_builder_append_bytes(&out->json, &out->len, &out->cap, ",\"position\":", 12);
    if (rc == SQLITE_OK) {
      rc = json_builder_append_int(&out->json, &out->len, &out->cap, position);
    }
    if (rc == SQLITE_OK) {
      rc = json_builder_append_char(&out->json, &out->len, &out->cap, '}');
    }
  }
  return rc;
}

static void analyze_json(sqlite3_context *context, sqlite3_value *value, int positions) {
  const char *text = (const char *)sqlite3_value_text(value);
  int nText = sqlite3_value_bytes(value);
  ArabicTokenizer tokenizer = {0};
  AnalyzeJson out = {NULL, 0, 0, positions};
  int rc = arabic_tokenize((Fts5Tokenizer *)&tokenizer, &out, FTS5_TOKENIZE_QUERY | ARABIC_TOKENIZE_EMIT_POSITIONS,
                           text, nText, analyze_append_json);
  if (rc == SQLITE_OK && out.len == 0) {
    sqlite3_result_text(context, "[]", -1, SQLITE_STATIC);
    return;
  }
  if (rc == SQLITE_OK) {
    rc = json_builder_append_char(&out.json, &out.len, &out.cap, ']');
  }
  if (rc != SQLITE_OK) {
    sqlite3_free(out.json);
    sqlite3_result_error_nomem(context);
    return;
  }
  sqlite3_result_text(context, out.json, out.len, sqlite3_free);
}

static void udf_sqlite_tokenizer_ar_analyze_json(sqlite3_context *context, int argc, sqlite3_value **argv) {
  (void)argc;
  analyze_json(context, argv[0], 0);
}

static void udf_sqlite_tokenizer_ar_analyze_positions_json(sqlite3_context *context, int argc, sqlite3_value **argv) {
  (void)argc;
  analyze_json(context, argv[0], 1);
}
