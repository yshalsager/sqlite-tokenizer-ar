static int json_builder_append_leaf_entries_from_clause(
    char **json,
    int *jsonLen,
    int *jsonCap,
    const ParsedSimpleAstClause *clause,
    const char *parentOccur,
    int nParentOccur,
    int *ioNeedsComma,
    int depth) {
  if (depth > QUERY_AST_MAX_DEPTH) {
    return SQLITE_ERROR;
  }
  const char *effectiveOccur = clause->occur;
  int nEffectiveOccur = clause->nOccur;
  compose_clause_occur_text(
      parentOccur,
      nParentOccur,
      clause->occur,
      clause->nOccur,
      &effectiveOccur,
      &nEffectiveOccur);

  if (clause->nKind == 5 && token_equals_ascii_ci(clause->kind, clause->nKind, "group")) {
    ParsedSimpleAstClause *inner = ar_malloc_array(2, sizeof(ParsedSimpleAstClause));
    if (inner == NULL) {
      return SQLITE_NOMEM;
    }
    int innerCount = 0;
    int rc = parse_simple_query_ast_clauses(clause->value, clause->nValue, &inner[0], &inner[1], &innerCount) && innerCount > 0
                 ? SQLITE_OK
                 : SQLITE_ERROR;
    for (int i = 0; rc == SQLITE_OK && i < innerCount; i++) {
      rc = json_builder_append_leaf_entries_from_clause(
          json, jsonLen, jsonCap, &inner[i], effectiveOccur, nEffectiveOccur, ioNeedsComma, depth + 1);
    }
    sqlite3_free(inner);
    return rc;
  }

  return json_builder_append_leaf_entry(
      json,
      jsonLen,
      jsonCap,
      effectiveOccur,
      nEffectiveOccur,
      clause->kind,
      clause->nKind,
      clause->value,
      clause->nValue,
      ioNeedsComma);
}
