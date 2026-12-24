typedef uint32_t (*codepoint_transform)(uint32_t cp);

static int transform_token_utf8(const char *in, int nIn, char *out, int outCap, codepoint_transform transform) {
  int inPos = 0;
  int outPos = 0;
  while (inPos < nIn) {
    int consumed = 0;
    uint32_t cp = 0;
    if (!utf8_decode(in + inPos, nIn - inPos, &consumed, &cp)) {
      inPos++;
      continue;
    }
    inPos += consumed;

    cp = transform(cp);
    if (cp == 0) {
      continue;
    }

    char encoded[4];
    int encodedLen = utf8_encode(cp, encoded);
    if (encodedLen <= 0) {
      continue;
    }
    if (outPos + encodedLen > outCap) {
      break;
    }
    memcpy(out + outPos, encoded, encodedLen);
    outPos += encodedLen;
  }
  return outPos;
}

static int utf8_to_codepoints(const char *in, int nIn, uint32_t *out, int outCap) {
  int inPos = 0;
  int outPos = 0;
  while (inPos < nIn && outPos < outCap) {
    int consumed = 0;
    uint32_t cp = 0;
    if (!utf8_decode(in + inPos, nIn - inPos, &consumed, &cp)) {
      inPos++;
      continue;
    }
    inPos += consumed;
    out[outPos++] = cp;
  }
  return outPos;
}

static int codepoints_to_utf8(const uint32_t *in, int nIn, char *out, int outCap) {
  int outPos = 0;
  for (int i = 0; i < nIn; i++) {
    if (outCap - outPos >= 4) {
      outPos += utf8_encode(in[i], out + outPos);
      continue;
    }
    char encoded[4];
    int encodedLen = utf8_encode(in[i], encoded);
    if (outPos + encodedLen > outCap) {
      break;
    }
    memcpy(out + outPos, encoded, encodedLen);
    outPos += encodedLen;
  }
  return outPos;
}
