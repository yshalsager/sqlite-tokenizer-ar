#!/usr/bin/env python3
"""Generate tokenizer/src/token_utils/unicode_tables.h from Unicode 12.1, the version Lucene 9.9's StandardTokenizer uses."""
import argparse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'tokenizer/src/token_utils/unicode_tables.h'
UCD = 'https://www.unicode.org/Public/12.1.0/ucd'
SOURCES = {
    'WordBreakProperty.txt': f'{UCD}/auxiliary/WordBreakProperty.txt',
    'Scripts.txt': f'{UCD}/Scripts.txt',
    'LineBreak.txt': f'{UCD}/LineBreak.txt',
    'UnicodeData.txt': f'{UCD}/UnicodeData.txt',
    'emoji-data.txt': 'https://www.unicode.org/Public/emoji/12.0/emoji-data.txt',
}
DIRECT = 0x800

CLASSES = [
    'OTHER', 'LETTER', 'HEBREW', 'NUMERIC', 'KATAKANA', 'EXTEND_NUM_LET', 'MID_LETTER', 'MID_NUM', 'MID_NUM_LET',
    'SINGLE_QUOTE', 'DOUBLE_QUOTE', 'EXTEND', 'ZWJ', 'HAN', 'HIRAGANA', 'SOUTH_EAST_ASIAN', 'SOUTH_EAST_ASIAN_MARK',
    'REGIONAL_INDICATOR', 'EMOJI', 'EMOJI_MODIFIER',
]
WORD_BREAK = {
    'ALetter': 'LETTER', 'Hebrew_Letter': 'HEBREW', 'Numeric': 'NUMERIC', 'Katakana': 'KATAKANA',
    'ExtendNumLet': 'EXTEND_NUM_LET', 'MidLetter': 'MID_LETTER', 'MidNum': 'MID_NUM', 'MidNumLet': 'MID_NUM_LET',
    'Single_Quote': 'SINGLE_QUOTE', 'Double_Quote': 'DOUBLE_QUOTE', 'Extend': 'EXTEND', 'Format': 'EXTEND', 'ZWJ': 'ZWJ',
    'Regional_Indicator': 'REGIONAL_INDICATOR',
}


def load(name: str, ucd_dir: Path | None) -> str:
    if ucd_dir is not None:
        return (ucd_dir / name).read_text(encoding='utf-8')
    with urllib.request.urlopen(SOURCES[name]) as response:
        return response.read().decode('utf-8')


def properties(text: str) -> dict[str, set[int]]:
    out: dict[str, set[int]] = {}
    for line in text.splitlines():
        fields = [part.strip() for part in line.split('#')[0].split(';')]
        if len(fields) < 2:
            continue
        first, _, last = fields[0].partition('..')
        out.setdefault(fields[1], set()).update(range(int(first, 16), int(last or first, 16) + 1))
    return out


def word_classes(ucd_dir: Path | None) -> dict[int, str]:
    word_break = properties(load('WordBreakProperty.txt', ucd_dir))
    scripts = properties(load('Scripts.txt', ucd_dir))
    emoji = properties(load('emoji-data.txt', ucd_dir))
    classes = {cp: name for prop, name in WORD_BREAK.items() for cp in word_break[prop]}
    for cp in emoji['Extended_Pictographic'] | emoji['Emoji']:
        classes.setdefault(cp, 'EMOJI')
    for cp in (0x23, 0x2A):
        del classes[cp]
    for cp in emoji['Emoji_Modifier']:
        classes[cp] = 'EMOJI_MODIFIER'
    for script, name in (('Han', 'HAN'), ('Hiragana', 'HIRAGANA')):
        for cp in scripts[script]:
            classes.setdefault(cp, name)
    for cp in properties(load('LineBreak.txt', ucd_dir))['SA']:
        classes[cp] = 'SOUTH_EAST_ASIAN_MARK' if classes.get(cp) == 'EXTEND' else 'SOUTH_EAST_ASIAN'
    return classes


def folds(ucd_dir: Path | None) -> dict[int, int]:
    out = {}
    for line in load('UnicodeData.txt', ucd_dir).splitlines():
        fields = line.split(';')
        cp = int(fields[0], 16)
        if fields[2] == 'Nd':
            target = ord('0') + int(fields[6])
        elif fields[13]:
            target = int(fields[13], 16)
        else:
            continue
        if target != cp:
            out[cp] = target
    return out


def presentation_forms(ucd_dir: Path | None) -> dict[int, list[int]]:
    """Arabic presentation forms spelled as ordinary letters. Phrase ligatures (honorifics) are left alone."""
    out = {}
    for line in load('UnicodeData.txt', ucd_dir).splitlines():
        fields = line.split(';')
        cp = int(fields[0], 16)
        if not (0xFB50 <= cp <= 0xFDFF or 0xFE70 <= cp <= 0xFEFF) or not fields[5].startswith('<'):
            continue
        letters = [int(part, 16) for part in fields[5].split('> ')[1].split()]
        if letters[0] == 0x20:
            letters = letters[1:]
        if 0x20 not in letters and len(letters) <= 4:
            out[cp] = letters
    return out


def class_ranges(classes: dict[int, str]) -> list[tuple[int, int, str]]:
    out: list[list] = []
    for cp in sorted(cp for cp in classes if cp >= DIRECT):
        if out and out[-1][1] == cp - 1 and out[-1][2] == classes[cp]:
            out[-1][1] = cp
        else:
            out.append([cp, cp, classes[cp]])
    return [tuple(item) for item in out]


def fold_ranges(mapping: dict[int, int]) -> list[tuple[int, int, int, int]]:
    out: list[list[int]] = []
    for cp in sorted(cp for cp in mapping if cp >= DIRECT):
        delta = mapping[cp] - cp
        if out and out[-1][3] == delta:
            first, last, step, _ = out[-1]
            gap = cp - last
            if gap <= 2 and (first == last or gap == step):
                out[-1][1], out[-1][2] = cp, gap
                continue
        out.append([cp, cp, 1, delta])
    return [tuple(item) for item in out]


def rows(items: list[str], per_line: int) -> str:
    return '\n'.join('    ' + ' '.join(items[i:i + per_line]) for i in range(0, len(items), per_line))


def render(ucd_dir: Path | None) -> str:
    classes = word_classes(ucd_dir)
    mapping = folds(ucd_dir)
    ids = {name: index for index, name in enumerate(CLASSES)}
    enum = '\n'.join(f'  WB_{name},' for name in CLASSES)
    direct_classes = rows([f'{ids[classes.get(cp, "OTHER")]},' for cp in range(DIRECT)], 32)
    direct_folds = rows([f'0x{mapping.get(cp, cp):04X},' for cp in range(DIRECT)], 16)
    high_classes = rows([f'{{0x{a:X}, 0x{b:X}, WB_{name}}},' for a, b, name in class_ranges(classes)], 3)
    high_folds = rows([f'{{0x{a:X}, 0x{b:X}, {step}, {delta}}},' for a, b, step, delta in fold_ranges(mapping)], 4)
    forms = rows(
        [
            f'{{0x{cp:04X}, {{{", ".join(f"0x{x:04X}" for x in letters)}}}}},'
            for cp, letters in sorted(presentation_forms(ucd_dir).items())
        ],
        3,
    )
    return f'''/* Generated by scripts/generate_unicode_tables.py from Unicode 12.1. Do not edit. */
#ifndef SQLITE_TOKENIZER_AR_UNICODE_TABLES_H
#define SQLITE_TOKENIZER_AR_UNICODE_TABLES_H

#include <stdint.h>

#define UNICODE_DIRECT_LIMIT 0x{DIRECT:X}
#define PRESENTATION_FORM_MAX_LETTERS 4

typedef enum WordClass {{
{enum}
}} WordClass;

static const uint8_t kWordClassDirect[UNICODE_DIRECT_LIMIT] = {{
{direct_classes}
}};

static const struct {{
  uint32_t first;
  uint32_t last;
  uint8_t cls;
}} kWordClassRanges[] = {{
{high_classes}
}};

/* Simple lowercase mapping, plus every decimal digit to ASCII. */
static const uint16_t kFoldDirect[UNICODE_DIRECT_LIMIT] = {{
{direct_folds}
}};

static const struct {{
  uint32_t first;
  uint32_t last;
  int32_t step;
  int32_t delta;
}} kFoldRanges[] = {{
{high_folds}
}};

static const struct {{
  uint16_t form;
  uint16_t letters[PRESENTATION_FORM_MAX_LETTERS];
}} kPresentationForms[] = {{
{forms}
}};

#endif
'''


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ucd-dir', type=Path, help='Read the Unicode data files from this directory instead of unicode.org')
    parser.add_argument('--check', action='store_true', help='Fail if the committed header is out of date')
    args = parser.parse_args()
    content = render(args.ucd_dir)
    if args.check:
        if OUTPUT.read_text(encoding='utf-8') != content:
            raise SystemExit(f'error: {OUTPUT} is out of date')
        print('ok: unicode_tables')
        return
    OUTPUT.write_text(content, encoding='utf-8')
    print(f'wrote {OUTPUT}')


if __name__ == '__main__':
    main()
