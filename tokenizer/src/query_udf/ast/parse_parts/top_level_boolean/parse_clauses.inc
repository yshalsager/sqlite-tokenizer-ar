static int find_first_top_level_operand_end(const char *text, int start, int end, int *outEnd) {
  int inQuote = 0;
  int depth = 0;
  int idx = start;
  while (idx < end) {
    char ch = text[idx];
    if (ch == '\\' && idx + 1 < end) {
      idx += 2;
      continue;
    }
    if (ch == '"') {
      inQuote = !inQuote;
      idx++;
      continue;
    }
    if (!inQuote) {
      if (ch == '(') {
        depth++;
        idx++;
        continue;
      }
      if (ch == ')') {
        if (depth <= 0) {
          return 0;
        }
        depth--;
        idx++;
        continue;
      }
      if (depth == 0 && isspace((unsigned char)ch)) {
        break;
      }
    }
    idx++;
  }
  if (inQuote || depth != 0) {
    return 0;
  }
  if (idx <= start) {
    return 0;
  }
  *outEnd = idx;
  return 1;
}

enum { OPERAND_REQUIRED = 1, OPERAND_OPTIONAL = 2, OPERAND_EXCLUDED = 4 };

/*
 * Reads the next whitespace-separated operand. `outBody` skips a leading `-`, which `outRole` already records.
 * Repeated signs count once, and any `-` among them excludes.
 */
static int next_signed_operand(const char *text, int end, int *pos, int *outRole, int *outStart, int *outBody, int *outEnd) {
  int start = *pos;
  while (start < end && isspace((unsigned char)text[start])) {
    start++;
  }
  if (start >= end) {
    return 0;
  }
  int body = start;
  *outRole = OPERAND_OPTIONAL;
  while (body < end && (text[body] == '+' || text[body] == '-')) {
    *outRole = text[body] == '-' || *outRole == OPERAND_EXCLUDED ? OPERAND_EXCLUDED : OPERAND_REQUIRED;
    start = body++;
    while (body < end && isspace((unsigned char)text[body])) {
      body++;
    }
  }
  if (!find_first_top_level_operand_end(text, body, end, outEnd)) {
    return -1;
  }
  *outStart = start;
  *outBody = *outRole == OPERAND_EXCLUDED ? body : start;
  *pos = *outEnd;
  return 1;
}

/* Collects the operands with one of `roles`, skipping the first `skip` and taking at most `take`, into one clause. */
static int gather_signed_operands(
    const char *text, int start, int end, int roles, int skip, int take, const char *occur, ParsedSimpleAstClause *out) {
  int pos = start;
  int role = 0;
  int operandStart = 0;
  int body = 0;
  int operandEnd = 0;
  int count = 0;
  int length = 0;
  while (count < take && next_signed_operand(text, end, &pos, &role, &operandStart, &body, &operandEnd) == 1) {
    if ((role & roles) == 0 || skip-- > 0) {
      continue;
    }
    if (take == 1) {
      if (!parse_simple_operand_clause(text, body, operandEnd, out)) {
        return 0;
      }
      if (role == OPERAND_EXCLUDED) {
        out->occur = "MUST_NOT";
        out->nOccur = 8;
      }
      return 1;
    }
    int nBody = operandEnd - body;
    if (length + nBody + 1 >= (int)sizeof(out->value)) {
      return 0;
    }
    if (count++ > 0) {
      out->value[length++] = ' ';
    }
    memcpy(out->value + length, text + body, (size_t)nBody);
    length += nBody;
  }
  out->value[length] = '\0';
  out->nValue = length;
  out->occur = occur;
  out->nOccur = (int)strlen(occur);
  out->kind = "group";
  out->nKind = 5;
  out->hasScope = 0;
  return length > 0;
}

/*
 * A query becomes a tree of pairs, and an optional group cannot require or exclude anything outside itself.
 * Splitting `+a b -c` by role instead of by position keeps every sign effective.
 * Returns 0 when there is nothing to regroup and -1 when the query is malformed.
 */
static int parse_signed_operands(const char *text, int start, int end, ParsedSimpleAstClause *left, ParsedSimpleAstClause *right) {
  int pos = start;
  int role = 0;
  int operandStart = 0;
  int body = 0;
  int operandEnd = 0;
  int required = 0;
  int optional = 0;
  int excluded = 0;
  int rc;
  while ((rc = next_signed_operand(text, end, &pos, &role, &operandStart, &body, &operandEnd)) == 1) {
    required += role == OPERAND_REQUIRED;
    optional += role == OPERAND_OPTIONAL;
    excluded += role == OPERAND_EXCLUDED;
  }
  if (rc < 0) {
    return -1;
  }
  int wanted = required + optional;
  if (required + excluded == 0 || wanted + excluded < 3) {
    return 0;
  }
  int ok;
  if (excluded > 0 && wanted > 0) {
    ok = gather_signed_operands(text, start, end, OPERAND_REQUIRED | OPERAND_OPTIONAL, 0, wanted, "SHOULD", left) &&
         gather_signed_operands(text, start, end, OPERAND_EXCLUDED, 0, excluded, "MUST_NOT", right);
  } else if (excluded > 0) {
    ok = gather_signed_operands(text, start, end, OPERAND_EXCLUDED, 0, 1, "MUST_NOT", left) &&
         gather_signed_operands(text, start, end, OPERAND_EXCLUDED, 1, excluded - 1, "MUST_NOT", right);
  } else if (optional > 0) {
    ok = gather_signed_operands(text, start, end, OPERAND_REQUIRED, 0, required, "MUST", left) &&
         gather_signed_operands(text, start, end, OPERAND_OPTIONAL, 0, optional, "SHOULD", right);
  } else {
    ok = gather_signed_operands(text, start, end, OPERAND_REQUIRED, 0, 1, "MUST", left) &&
         gather_signed_operands(text, start, end, OPERAND_REQUIRED, 1, required - 1, "MUST", right);
  }
  return ok ? 1 : -1;
}

static int parse_simple_query_ast_clauses(
    const char *query,
    int nQuery,
    ParsedSimpleAstClause *left,
    ParsedSimpleAstClause *right,
    int *outCount) {
  int start = 0;
  int end = 0;
  trim_ascii_space_span(query, nQuery, &start, &end);
  if (start >= end) {
    *outCount = 0;
    return 1;
  }

  int opStart = -1;
  int opEnd = -1;
  int opKind = 0;
  int leftFallbackGroup = 0;
  int rightFallbackGroup = 0;
  int opRc = find_simple_top_level_operator(query, start, end, &opStart, &opEnd, &opKind);
  if (opRc < 0) {
    return 0;
  }

  if (opKind == 0) {
    if (parse_simple_operand_clause(query, start, end, left)) {
      if (left->nKind == 5 && !left->hasScope &&
          (token_equals_ascii_ci(left->value, left->nValue, "AND") || token_equals_ascii_ci(left->value, left->nValue, "OR") ||
           token_equals_ascii_ci(left->value, left->nValue, "NOT"))) {
        return 0;
      }
      *outCount = 1;
      return 1;
    }

    int signedRc = parse_signed_operands(query, start, end, left, right);
    if (signedRc != 0) {
      *outCount = 2;
      return signedRc > 0;
    }

    int firstEnd = 0;
    if (!find_first_top_level_operand_end(query, start, end, &firstEnd)) {
      return 0;
    }
    if (!parse_simple_operand_clause(query, start, firstEnd, left)) {
      return 0;
    }
    if (left->nKind == 5 && !left->hasScope &&
        (token_equals_ascii_ci(left->value, left->nValue, "AND") || token_equals_ascii_ci(left->value, left->nValue, "OR") ||
         token_equals_ascii_ci(left->value, left->nValue, "NOT"))) {
      return 0;
    }

    int restStart = firstEnd;
    while (restStart < end && isspace((unsigned char)query[restStart])) {
      restStart++;
    }
    if (restStart >= end) {
      return 0;
    }

    if (parse_simple_operand_clause(query, restStart, end, right)) {
      *outCount = 2;
      return 1;
    }

    int nRest = end - restStart;
    if (nRest <= 0 || nRest >= (int)sizeof(right->value)) {
      return 0;
    }
    right->occur = "SHOULD";
    right->nOccur = 6;
    right->kind = "group";
    right->nKind = 5;
    right->hasScope = 0;
    memcpy(right->value, query + restStart, (size_t)nRest);
    right->value[nRest] = '\0';
    right->nValue = nRest;
    *outCount = 2;
    return 1;
  }

  if (!parse_simple_operand_clause(query, start, opStart, left)) {
    int leftStart = start;
    int leftEnd = opStart;
    trim_ascii_space_span(query, opStart, &leftStart, &leftEnd);
    int nLeft = leftEnd - leftStart;
    if (nLeft <= 0 || nLeft >= (int)sizeof(left->value)) {
      return 0;
    }
    left->occur = "SHOULD";
    left->nOccur = 6;
    left->kind = "group";
    left->nKind = 5;
    left->hasScope = 0;
    memcpy(left->value, query + leftStart, (size_t)nLeft);
    left->value[nLeft] = '\0';
    left->nValue = nLeft;
    leftFallbackGroup = 1;
  }
  if (!parse_simple_operand_clause(query, opEnd, end, right)) {
    int restStart = opEnd;
    while (restStart < end && isspace((unsigned char)query[restStart])) {
      restStart++;
    }
    int nRest = end - restStart;
    if (nRest <= 0 || nRest >= (int)sizeof(right->value)) {
      return 0;
    }
    right->occur = "SHOULD";
    right->nOccur = 6;
    right->kind = "group";
    right->nKind = 5;
    right->hasScope = 0;
    memcpy(right->value, query + restStart, (size_t)nRest);
    right->value[nRest] = '\0';
    right->nValue = nRest;
    rightFallbackGroup = 1;
  }

  if (opKind == 1) { /* AND */
    if (left->nOccur == 6) {
      left->occur = "MUST";
      left->nOccur = 4;
    }
    if (right->nOccur == 6) {
      right->occur = "MUST";
      right->nOccur = 4;
    }
  } else if (opKind == 3) { /* NOT */
    right->occur = "MUST_NOT";
    right->nOccur = 8;
  } else if (opKind == 2) { /* OR */
    int innerStart = 0;
    int innerEnd = 0;
    int innerKind = 0;
    if (leftFallbackGroup && find_simple_top_level_operator(left->value, 0, left->nValue, &innerStart, &innerEnd, &innerKind) >= 0 &&
        innerKind == 1) {
      left->occur = "MUST";
      left->nOccur = 4;
    }
    innerStart = 0;
    innerEnd = 0;
    innerKind = 0;
    if (rightFallbackGroup && find_simple_top_level_operator(right->value, 0, right->nValue, &innerStart, &innerEnd, &innerKind) >= 0 &&
        innerKind == 1) {
      right->occur = "MUST";
      right->nOccur = 4;
    }
  }

  *outCount = 2;
  return 1;
}
