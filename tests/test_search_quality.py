import json
import locale
import sqlite3
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXTENSION = ROOT / 'tokenizer/build/sqlite_tokenizer_ar.so'
SCHEMA = ROOT / 'ingester/sql/001_canonical_schema.sql'


def connect() -> sqlite3.Connection:
    conn = sqlite3.connect(':memory:')
    conn.enable_load_extension(True)
    conn.load_extension(str(EXTENSION))
    return conn


def corpus(pages: list[str], titles: list[str] = ()) -> sqlite3.Connection:
    conn = connect()
    conn.executescript(SCHEMA.read_text())
    for table, column, doc_map, store, texts in (
        ('page_fts', 'body', 'page_doc_map(rowid,book_id,page_id)', 'page_content_store', pages),
        ('title_fts', 'title', 'title_doc_map(rowid,book_id,title_id)', 'title_content_store', titles),
    ):
        for rowid, text in enumerate(texts, 1):
            conn.execute(f'INSERT INTO {doc_map} VALUES (?,?,?)', (rowid, rowid, rowid))
            conn.execute(f'INSERT INTO {table}(rowid,{column}) VALUES (?,?)', (rowid, text))
            conn.execute(f'INSERT INTO {store} VALUES (?,?)', (rowid, text))
    return conn


def search(conn: sqlite3.Connection, query: str, field: str = 'page', limit: int = 50) -> list[int]:
    row = conn.execute('SELECT sqlite_tokenizer_ar_execute_query_json(?,?,?,?)', (query, field, limit, '{}')).fetchone()
    return sorted(hit['item_id'] for hit in json.loads(row[0])['hits'])


def scalar(conn: sqlite3.Connection, sql: str, *args):
    return conn.execute(sql, args).fetchone()[0]


class ExecuteQueryTest(unittest.TestCase):
    def check(self, pages, cases):
        conn = corpus(pages)
        for query, expected in cases.items():
            with self.subTest(query=query):
                self.assertEqual(search(conn, query), expected)

    def test_analyzed_phrases_are_not_analyzed_again(self):
        self.check(
            ['بر الوالدين واجب', 'صلى الله عليه وسلم', 'الوالد والولد', 'كتاب'],
            {'"بر الوالدين"': [1], '"الله"': [2], '"صلى الله"': [2], '"الوالد"': [1, 3]},
        )

    def test_stopword_operands_are_dropped(self):
        self.check(
            ['كتاب في الفقه', 'قلم'],
            {'في AND كتاب': [1], 'كتاب AND في': [1], 'في OR قلم': [2], 'في': [], 'في AND من': [], '"في" AND كتاب': [1], '"في" AND "كتاب"': [1]},
        )

    def test_boolean_shapes(self):
        self.check(
            ['alpha beta', 'alpha', 'beta', 'alphabet beta', 'gamma'],
            {
                '+alpha beta': [1, 2],
                'alph* AND beta': [1, 4],
                'alpha OR (bet* AND alphabet)': [1, 2, 4],
                'gam?a': [5],
                'ALPH*': [1, 2, 4],
            },
        )

    def test_signs_apply_to_the_whole_query(self):
        self.check(
            ['alpha beta gamma', 'alpha', 'beta delta', 'alpha beta', 'gamma'],
            {
                '+alpha +beta +gamma': [1],
                '+alpha +beta -gamma': [4],
                '+alpha beta -gamma': [2, 4],
                'alpha beta -gamma': [2, 3, 4],
                'delta beta +gamma': [1, 5],
                '+alpha +beta delta': [1, 4],
                'alpha -gamma -beta': [2],
                '-alpha -beta -gamma': [],
                'alpha -+beta -gamma': [2],
                'alpha --beta -gamma': [2],
                'alpha +-beta': [2],
                '+(alpha gamma) + beta - "beta gamma"': [4],
            },
        )

    def test_phrases_respect_gaps(self):
        self.check(
            ['كتاب في الفقه', 'كتاب الفقه', 'كتاب جديد الفقه', 'الفقه كتاب'],
            {'"كتاب الفقه"': [2], '"كتاب في الفقه"': [1, 3], '"كتاب الفقه"~1': [1, 2, 3]},
        )

    def test_long_phrases_in_boolean_queries(self):
        self.check(
            ['كتاب في الفقه الإسلامي مفيد', 'alpha beta gamma delta', 'alpha beta x gamma delta'],
            {
                '"كتاب في الفقه الإسلامي مفيد" AND مف*': [1],
                '"alpha beta gamma delta"~1 AND alp*': [2, 3],
                '"alpha beta gamma delta" AND alp*': [2],
            },
        )

    def test_patterns_keep_letters_the_index_keeps(self):
        self.check(['رحمٰن', 'رحمن', 'کتاب', 'كتاب'], {'رحمٰ?': [1], '*حمٰن': [1], 'رحمٰن~0': [1], 'کت*': [3], 'كت*': [4]})

    def test_fuzzy_stopword(self):
        self.check(['فيل', 'قلم'], {'في~1': [1]})

    def test_utf8_locale_does_not_split_characters(self):
        previous = locale.setlocale(locale.LC_CTYPE)
        self.addCleanup(locale.setlocale, locale.LC_CTYPE, previous)
        try:
            locale.setlocale(locale.LC_CTYPE, 'en_US.UTF-8')
        except locale.Error:
            self.skipTest('no en_US.UTF-8 locale')
        self.check(['2024', '٢٠٢٤', '24'], {'٢٠٢٤': [1, 2], '+٢٠٢٤ -24 -25': [1, 2]})

    def test_scoped_phrases_check_positions_like_plain_ones(self):
        pages = ['alpha beta', 'alpha في beta', 'beta alpha']
        self.check(pages, {'page:"alpha beta"': [1], 'page:"alpha beta"^2': [1], 'page:"alpha في beta"': [2], 'page:"alpha beta"~1': [1, 2]})

    def test_phrases_in_combined_queries_check_positions(self):
        self.check(
            ['alpha beta', 'alpha في beta', 'beta alpha', 'alpha في beta gamma', 'gamma', 'alpha beta gamma delta'],
            {
                '("alpha beta")': [1, 6],
                '+"alpha beta" -zz': [1, 6],
                'alpha NOT "alpha beta"': [2, 3, 4],
                '"alpha beta" OR gam*': [1, 4, 5, 6],
                'gam* NOT (delta OR "alpha beta")': [4, 5],
                '("alpha beta" OR "beta gamma") AND gam*': [4, 6],
                'page:(+"alpha في beta" -gamma)': [2],
            },
        )

    def test_required_phrase_keeps_its_boost(self):
        conn = corpus(['alpha beta', 'gamma'])
        sql = "SELECT json_extract(sqlite_tokenizer_ar_execute_query_json(?,'page',5,'{}'), '$.hits[0].score')"
        for query in ('"alpha beta"^2', 'page:"alpha beta"^2'):
            with self.subTest(query=query):
                self.assertEqual(scalar(conn, sql, '+' + query), scalar(conn, sql, query))

    def test_combined_phrase_limit_counts_only_real_matches(self):
        conn = corpus(['alpha في beta'] * 20 + ['alpha beta filler filler filler'])
        self.assertEqual(search(conn, '("alpha beta")', limit=1), [21])

    def test_no_hit_placeholder_is_not_searched(self):
        self.check(['a __nohit__ x', 'alpha'], {'qqq~1': [], 'title:zz': [], 'title:zz OR alpha': [2], 'alpha NOT title:zz': [2], '__nohit__': [1]})

    def test_many_words(self):
        words = [f'word{i}' for i in range(25)]
        self.check([' '.join(words), 'word7', 'other'], {' '.join(words): [1, 2], ' AND '.join(words): [1]})

    def test_wildcard_brackets_are_literal(self):
        self.check(['abc', 'bbc'], {'[ab]b?': [], '[ab]*': []})

    def test_wildcards_ignore_case_beyond_ascii(self):
        self.check(['Éclair', 'éclat'], {'É?lair': [1], 'ÉCL*': [1, 2]})

    def test_analyzed_prefix_in_page_text_is_ordinary_text(self):
        self.check(['\ue001بر الوالدين واجب', 'بر الوالدين واجب'], {'"بر الوالدين"': [1, 2]})
        self.check(['\ue001الكتاب'], {'\ue001الكتاب': [1], '(\ue001الكتاب)': [1]})
        conn = connect()
        analyzed = scalar(conn, 'SELECT sqlite_tokenizer_ar_analyze_json(?)', '\ue001الكتاب في')
        self.assertEqual(json.loads(analyzed), ['كتاب'])
        planned = scalar(conn, "SELECT sqlite_tokenizer_ar_plan_query_json(?,'page','{}')", '"\ue001foo\0' + 'A' * 100 + '"')
        self.assertIn('match_template', json.loads(planned))

    def test_plan_reports_excluded_phrases(self):
        sql = "SELECT sqlite_tokenizer_ar_plan_query_json(?,'page','{}')"
        planned = json.loads(scalar(connect(), sql, 'كتاب -"كتاب في الفقه"'))
        self.assertEqual(planned['unsupported'], ['verification_boolean'])

    def test_plan_does_not_verify_dropped_phrases(self):
        sql = "SELECT sqlite_tokenizer_ar_plan_query_json(?,'page','{}')"
        self.assertEqual(json.loads(scalar(connect(), sql, 'كتاب AND "في"'))['verify'], [])

    def test_deep_queries_parse_and_plan(self):
        conn = connect()
        words = [f'word{i}' for i in range(25)]
        parsed = scalar(conn, 'SELECT sqlite_tokenizer_ar_parse_query_ast_json(?)', ' '.join(words))
        self.assertIn('word24', parsed)
        sql = "SELECT sqlite_tokenizer_ar_plan_query_json(?,'page','{}')"
        planned = json.loads(scalar(conn, sql, ' AND '.join(words) + ' AND "كتاب الفقه"'))
        self.assertEqual(planned['unsupported'], [])

    def test_vocalised_wildcard(self):
        self.check(['كتاب', 'قلم', 'أحمد'], {'كِتَ*': [1], 'أ*': [3]})


class HighlightTest(unittest.TestCase):
    def setUp(self):
        self.conn = connect()

    def spans(self, text, term):
        sql = 'SELECT sqlite_tokenizer_ar_find_all_normalized_match_spans_json(?,?)'
        found = json.loads(scalar(self.conn, sql, text, term))
        return [text[span['start'] : span['end']] for span in found]

    def matches(self, text, terms, mode):
        sql = 'SELECT sqlite_tokenizer_ar_matches_normalized(?,?,?)'
        return scalar(self.conn, sql, text, json.dumps(terms), mode)

    def test_span_covers_trailing_marks(self):
        self.assertEqual(self.spans('قال كِتَابٌ آخر', 'كتاب'), ['كِتَابٌ'])

    def test_phrase_ignores_separators(self):
        for text in ('بر  الوالدين', 'بر، الوالدين', 'بر\nالوالدين', 'برّ «الوالدين»'):
            with self.subTest(text=text):
                self.assertEqual(self.matches(text, ['بر', 'الوالدين'], 'phrase'), 1)

    def test_spelling_variants(self):
        for text in ('هٰذا', 'ٱلكتاب هذا', 'ﻫﺬﺍ', 'ه\u200fذا'):
            with self.subTest(text=text):
                self.assertEqual(self.matches(text, ['هذا'], 'any'), 1)
        self.assertEqual(self.matches('کتابی', ['كتابي'], 'any'), 1)

    def highlight(self, text, terms, mode, raw_terms=None):
        sql = "SELECT sqlite_tokenizer_ar_highlight_analyzed_matches(?,?,?,'[',']',50,?)"
        return scalar(self.conn, sql, text, json.dumps(terms), mode, json.dumps(raw_terms) if raw_terms else None)

    def test_raw_terms_do_not_bypass_all(self):
        self.assertIs(self.highlight('قال فيها', ['قلم'], 'all', ['فيها']), None)

    def test_raw_terms_match_whole_words(self):
        self.assertEqual(self.highlight('فيل في الفيلم', ['فيل'], 'all', ['في']), '[فيل] [في] الفيلم')

    def test_all_raw_terms_are_required(self):
        self.assertIsNone(self.highlight('قال فيها', [], 'all', ['فيها', 'من']))
        self.assertEqual(self.highlight('قال فيها', [], 'all', ['فيها']), 'قال [فيها]')

    def test_emoji_and_case(self):
        self.assertEqual(self.matches('👍🏽 😊', ['👍🏽'], 'phrase'), 1)
        self.assertEqual(self.matches('ünal', ['Ünal'], 'any'), 1)

    def test_overlapping_spans_render_once(self):
        sql = 'SELECT sqlite_tokenizer_ar_render_snippet_with_highlights(?,?,?,?)'
        self.assertEqual(scalar(self.conn, sql, 'abcdefghij', 2, 8, '3:5;4:6;0:1;9:10'), '…c[[def]]gh…')

    def test_highlight_is_linear(self):
        started = time.perf_counter()
        self.highlight('كتاب الفقه الكبير ' * 20000, ['كتاب'], 'any')
        self.assertLess(time.perf_counter() - started, 2)

    def test_invalid_json_is_rejected(self):
        with self.assertRaisesRegex(sqlite3.OperationalError, 'invalid terms_json'):
            sql = "SELECT sqlite_tokenizer_ar_find_all_analyzed_match_spans_json('كتاب', '[\"كتاب\"] x', 'any')"
            scalar(self.conn, sql)


class ExtendedNormalizationTest(unittest.TestCase):
    def index(self, options, text):
        conn = connect()
        conn.execute(f"CREATE VIRTUAL TABLE f USING fts5(t, tokenize='sqlite_tokenizer_ar {options}')")
        conn.execute('INSERT INTO f VALUES (?)', (text,))
        return conn

    def hits(self, options, text, query):
        return scalar(self.index(options, text), 'SELECT count(*) FROM f WHERE f MATCH ?', f'"{query}"')

    def test_variants_match_only_when_enabled(self):
        for text, query in (
            ('ٱلكتٰب', 'الكتب'),
            ('ﻋﻠﻢ ﺍﻟﺤﺪﻳﺚ', 'علم الحديث'),
            ('کتابی', 'كتابي'),
            ('كت\u00adاب', 'كتاب'),
        ):
            with self.subTest(text=text):
                self.assertEqual(self.hits('', text, query), 0)
                self.assertEqual(self.hits('extended_normalization', text, query), 1)

    def test_stopwords_with_marks(self):
        self.assertEqual(self.hits('extended_normalization', 'هٰذا', 'هٰذا'), 0)

    def test_option_terms_use_the_same_spelling(self):
        self.assertEqual(self.hits('extended_normalization stem_exclusion کتابها', 'کتابها', 'كتاب'), 0)
        self.assertEqual(self.hits('stopwords کتاب extended_normalization', 'کتاب', 'کتاب'), 0)

    def test_longest_token_of_ligatures(self):
        text = 'ﷲ' * 255
        self.assertEqual(self.hits('extended_normalization', text, text), 1)


if __name__ == '__main__':
    unittest.main()
