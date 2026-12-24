static int json_builder_append_parsed_clause_recursive(
    char **json,
    int *jsonLen,
    int *jsonCap,
    const ParsedSimpleAstClause *clause,
    int depth) {
  if (depth > QUERY_AST_MAX_DEPTH) {
    return SQLITE_ERROR;
  }
  if (clause->nKind == 5 && token_equals_ascii_ci(clause->kind, clause->nKind, "group")) {
    ParsedSimpleAstClause *inner = ar_malloc_array(2, sizeof(ParsedSimpleAstClause));
    if (inner == NULL) {
      return SQLITE_NOMEM;
    }
    int innerCount = 0;
    int rc = parse_simple_query_ast_clauses(clause->value, clause->nValue, &inner[0], &inner[1], &innerCount) && innerCount > 0
                 ? json_builder_append_bytes(json, jsonLen, jsonCap, "{\"occur\":\"", 10)
                 : SQLITE_ERROR;
    if (rc == SQLITE_OK) {
      rc = json_builder_append_bytes(json, jsonLen, jsonCap, clause->occur, clause->nOccur);
    }
    if (rc == SQLITE_OK) {
      rc = json_builder_append_bytes(json, jsonLen, jsonCap, "\",\"node\":{\"kind\":\"group\",\"clauses\":[", 36);
    }
    for (int i = 0; rc == SQLITE_OK && i < innerCount; i++) {
      if (i > 0) {
        rc = json_builder_append_char(json, jsonLen, jsonCap, ',');
      }
      if (rc == SQLITE_OK) {
        rc = json_builder_append_parsed_clause_recursive(json, jsonLen, jsonCap, &inner[i], depth + 1);
      }
    }
    sqlite3_free(inner);
    return rc == SQLITE_OK ? json_builder_append_bytes(json, jsonLen, jsonCap, "]}}", 3) : rc;
  }

  return json_builder_append_clause_node(
      json,
      jsonLen,
      jsonCap,
      clause->occur,
      clause->nOccur,
      clause->kind,
      clause->nKind,
      clause->value,
      clause->nValue);
}
