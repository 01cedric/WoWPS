#!/usr/bin/env python3
"""Rebuild the realm's AzerothCore world source archives as the pinned database, not only its base dumps.

AzerothCore at the pin (4e80596) ships data/sql/base/db_world - a squash whose `updates` table lists the update files it
already contains - and data/sql/updates/db_world, whose files the server's DB updater applies on top in name order. The
realm's *_source_sql archives held the base dumps alone, so every generator missed the updates after the squash (e.g. the
Halls of Stone Tribunal's escort path and summon groups of 2026_08_01_00).

This tool rebuilds every archive member that is a db_world base dump: the base dump of the checkout, then each update file
the base `updates` table does not list, applied in order. No MySQL server is needed; the statements run in SQLite through a
small MySQL-dialect translation (string escapes, identifiers, INSERT IGNORE, user variables, ALTER TABLE). A statement it
cannot translate or that fails is a hard error unless it touches no archived table and no table an archived table's
statements read (it is then listed in the report as not applied).

The output keeps the base dump's text: its header and CREATE TABLE, every unchanged row's line byte for byte, its order.
A changed row is reformatted in place (MySQL dump escaping, float columns as their shortest float32 text), a deleted row is
dropped, a new row is appended to the table's last INSERT. The columns stay the base dump's, so every reader keeps working:
an update's new column is reported and left out, and creature's 2026_06_16_00 migration (id1 -> id, id2 / id3 -> the new
creature_multispawn table) is projected back - id1 is `id`, id2 / id3 the spawn's creature_multispawn entries in order.

Archives are written deterministically (sorted names, mtime 0, uid / gid 0, mode 0644, gzip mtime 0); an archive whose
members did not change is left untouched. Non-SQL members (C++ sources, csv) are carried over unchanged. The sha256 pins of
the changed archives and members in tools/local_realm (*.py, *.json) are rewritten, and world_script_source_manifest.json
keeps both the base dump's hash (what fetch_world_script_sources downloads) and the updated member's.

Usage: build_updated_source_archives.py <azerothcore checkout> [--report tools/tests/fixtures/SOURCE_UPDATES_REPORT.json] [--check]
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import io
import json
import re
import sqlite3
import struct
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
MANIFEST = HERE / 'world_script_source_manifest.json'
# 4.1900 db_world tables an archive carries beyond the base dumps it was cut from: creature_formations (the linked groups -
# Auriaya's Sanctum Sentries since 2026_07_19_07) and creature_multispawn (2026_06_16_00's id2 / id3 table; creature.sql's
# id2 / id3 already project it) beside creature.sql.
ADDED_MEMBERS = {'world_source_sql.tar.gz': ('creature_formations.sql', 'creature_multispawn.sql')}
ADDED_NAMES = {n for names in ADDED_MEMBERS.values() for n in names}

# ---------------------------------------------------------------------------------------------------------------- lexing
LEX = re.compile(r"""
    (?P<ws>\s+)
  | (?P<lcomment>(?:--(?=\s|$)|\#)[^\n]*)
  | (?P<bcomment>/\*.*?\*/)
  | (?P<sstr>'(?:[^'\\]|\\.|'')*')
  | (?P<dstr>"(?:[^"\\]|\\.|"")*")
  | (?P<ident>`(?:[^`]|``)*`)
  | (?P<var>@@?[A-Za-z_][A-Za-z0-9_.$]*)
  | (?P<num>0x[0-9A-Fa-f]+|(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)
  | (?P<word>[A-Za-z_$][A-Za-z0-9_$]*)
  | (?P<op>:=|<=>|<<|>>|<=|>=|<>|!=|\|\||&&|[-+*/%=<>(),.;&|^~!])
""", re.S | re.X)
ESC = {'0': '\0', 'b': '\b', 'n': '\n', 'r': '\r', 't': '\t', 'Z': '\x1a'}


def unquote(tok: str) -> str:
    body, out, i = tok[1:-1], [], 0
    q = tok[0]
    while i < len(body):
        c = body[i]
        if c == '\\' and i + 1 < len(body):
            out.append(ESC.get(body[i + 1], body[i + 1]))
            i += 2
        elif c == q and i + 1 < len(body) and body[i + 1] == q:
            out.append(q)
            i += 2
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def lex(text: str):
    """Statements of a MySQL script as lists of (kind, text) tokens; comments dropped."""
    stmts, cur, pos = [], [], 0
    while pos < len(text):
        m = LEX.match(text, pos)
        if not m:
            raise ValueError(f'cannot lex at {text[pos:pos + 60]!r}')
        pos = m.end()
        kind = m.lastgroup
        if kind in ('ws', 'lcomment', 'bcomment'):
            continue
        tok = m.group()
        if kind == 'op' and tok == ';':
            if cur:
                stmts.append(cur)
            cur = []
            continue
        cur.append((kind, tok))
    if cur:
        stmts.append(cur)
    return stmts


def ident(tok) -> str:
    kind, text = tok
    return text[1:-1].replace('``', '`') if kind == 'ident' else text


# --------------------------------------------------------------------------------------------------------- schema model
class Column:
    def __init__(self, name: str, definition: str):
        self.name, self.definition = name, definition
        t = definition.lower()
        self.mysql_type = re.match(r'\s*([a-z]+)', t).group(1)
        self.float32 = self.mysql_type == 'float'
        self.real = self.mysql_type in ('float', 'double', 'decimal', 'real', 'numeric')
        self.integer = 'int' in self.mysql_type or self.mysql_type in ('bit', 'bool', 'boolean')

    def sqlite_def(self) -> str:
        t = self.definition
        d = re.search(r"\bDEFAULT\s+('(?:[^'\\]|\\.|'')*'|NULL|[-+]?[\d.]+(?:e[-+]?\d+)?|b'[01]+')", t, re.I)
        not_null = re.search(r'\bNOT\s+NULL\b', t, re.I)
        affinity = 'INTEGER' if self.integer else 'REAL' if self.real else 'TEXT COLLATE NOCASE'
        if d:
            v = d.group(1)
            if v.upper() == 'NULL':
                default = 'NULL'
            elif v.startswith("b'"):
                default = str(int(v[2:-1], 2))
            elif v.startswith("'"):
                s = unquote(v)
                default = sql_literal(convert(s, self))
            else:
                default = v
        elif not_null and not re.search(r'AUTO_INCREMENT', t, re.I):
            default = "''" if not (self.integer or self.real) else '0'   # MySQL's implicit default of a NOT NULL column
        else:
            default = 'NULL'
        auto = ''
        return f'"{self.name}" {affinity} DEFAULT {default}{auto}'


def convert(value, col: Column):
    """A MySQL string literal assigned to a numeric column (DEFAULT '0')."""
    if col.integer:
        try:
            return int(float(value))
        except ValueError:
            return 0
    if col.real:
        try:
            return float(value)
        except ValueError:
            return 0.0
    return value


class Table:
    def __init__(self, name: str, body: str, tail: str):
        self.name, self.tail = name, tail
        self.columns: list[Column] = []
        self.keys: list[tuple[str, str, list[str]]] = []   # (kind PRIMARY / UNIQUE / KEY, name, columns)
        self.auto = None
        for part in split_top(body):
            p = part.strip()
            if not p:
                continue
            m = re.match(r'`((?:[^`]|``)+)`\s+(.*)$', p, re.S)
            if m:
                c = Column(m.group(1).replace('``', '`'), m.group(2))
                if re.search(r'AUTO_INCREMENT', c.definition, re.I):
                    self.auto = c.name
                self.columns.append(c)
                continue
            self.add_key(p)

    def add_key(self, p: str):
        m = re.match(r'(PRIMARY\s+KEY|UNIQUE(?:\s+(?:KEY|INDEX))?|(?:FULLTEXT\s+|SPATIAL\s+)?(?:KEY|INDEX))\s*(?:`((?:[^`]|``)+)`)?\s*'
                     r'(?:USING\s+\w+\s*)?\((.*)\)', p, re.S | re.I)
        if not m:
            if re.match(r'(CONSTRAINT|CHECK|FOREIGN)', p, re.I):
                return
            raise ValueError(f'{self.name}: unsupported table element {p[:80]!r}')
        kind = 'PRIMARY' if m.group(1).upper().startswith('PRIMARY') else 'UNIQUE' if m.group(1).upper().startswith('UNIQUE') else 'KEY'
        cols = [c.replace('``', '`') for c in re.findall(r'`((?:[^`]|``)+)`', m.group(3))]
        self.keys.append((kind, m.group(2) or (cols[0] if cols else 'k'), cols))

    def column(self, name: str):
        for c in self.columns:
            if c.name.lower() == name.lower():
                return c
        return None

    def sqlite_create(self) -> list[str]:
        cols = [c.sqlite_def() for c in self.columns] + ['"__ln" INTEGER']
        for kind, _, kc in self.keys:
            if kind == 'PRIMARY':
                cols.append('PRIMARY KEY (' + ','.join(f'"{c}"' for c in kc) + ')')
            elif kind == 'UNIQUE':
                cols.append('UNIQUE (' + ','.join(f'"{c}"' for c in kc) + ')')
        out = [f'CREATE TABLE "{self.name}" (' + ', '.join(cols) + ')']
        for kind, kname, kc in self.keys:
            if kind == 'KEY' and kc:
                out.append(f'CREATE INDEX "{self.name}__{kname}" ON "{self.name}" (' + ','.join(f'"{c}"' for c in kc) + ')')
        return out


def split_top(body: str) -> list[str]:
    """Comma-separated parts of a CREATE TABLE body at nesting depth 0, outside strings."""
    parts, depth, cur, i = [], 0, [], 0
    while i < len(body):
        c = body[i]
        if c in "'`\"":
            j = i + 1
            while j < len(body):
                if body[j] == '\\' and c != '`':
                    j += 2
                    continue
                if body[j] == c:
                    if j + 1 < len(body) and body[j + 1] == c:
                        j += 2
                        continue
                    break
                j += 1
            cur.append(body[i:j + 1])
            i = j + 1
            continue
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
        if c == ',' and depth == 0:
            parts.append(''.join(cur))
            cur = []
        else:
            cur.append(c)
        i += 1
    parts.append(''.join(cur))
    return parts


CREATE = re.compile(r'CREATE\s+TABLE\s+(?:IF\s+NOT\s+EXISTS\s+)?`((?:[^`]|``)+)`\s*\((.*)\)([^()]*)$', re.S | re.I)

# ------------------------------------------------------------------------------------------------------ base dump files
ROW_TOKEN = re.compile(r"\s*(NULL|'(?:[^'\\]|\\.|'')*'|[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|0x[0-9A-Fa-f]+|[,();])", re.S)


def row_values(line: str):
    """The values of one dump row line `(...)` / `(...),` / `(...);`."""
    vals, pos, expect = [], 0, '('
    while True:
        m = ROW_TOKEN.match(line, pos)
        if not m:
            raise ValueError(f'unsupported row syntax {line[pos:pos + 60]!r}')
        tok, pos = m.group(1), m.end()
        if expect == '(':
            if tok != '(':
                raise ValueError('row does not open')
            expect = 'v'
        elif expect == 'v':
            if tok == 'NULL':
                vals.append(None)
            elif tok.startswith("'"):
                vals.append(unquote(tok))
            elif tok.lower().startswith('0x'):
                vals.append(int(tok, 16))
            else:
                vals.append(float(tok) if any(c in tok for c in '.eE') else int(tok))
            expect = 's'
        elif expect == 's':
            if tok == ',':
                expect = 'v'
            elif tok == ')':
                rest = line[pos:].strip()
                if rest not in ('', ',', ';'):
                    raise ValueError(f'trailing text after row: {rest[:40]!r}')
                return vals, rest
            else:
                raise ValueError(f'unexpected {tok!r}')


class Dump:
    """A mysqldump base file: its text around the INSERT rows, and each row's line."""

    def __init__(self, path: Path):
        self.path = path
        self.text = path.read_text(encoding='utf-8')
        m = re.search(r'CREATE TABLE `((?:[^`]|``)+)` \((.*?)\n\)([^;]*);', self.text, re.S)
        if not m:
            raise ValueError(f'{path}: no CREATE TABLE')
        self.name = m.group(1)
        self.table = Table(self.name, m.group(2), m.group(3))
        lines = self.text.split('\n')
        self.segments: list = []      # str lines, or ('ins', header line, [row indices])
        self.rows: list[tuple[str, list]] = []   # (row text without its separator, values)
        i = 0
        while i < len(lines):
            ln = lines[i]
            if ln.startswith(f'INSERT INTO `{self.name}` VALUES'):
                if ln != f'INSERT INTO `{self.name}` VALUES':
                    raise ValueError(f'{path}: INSERT rows on the header line')
                block = []
                i += 1
                while True:
                    vals, sep = row_values(lines[i])
                    body = lines[i].rstrip()
                    body = body[:-1] if body.endswith((',', ';')) else body
                    if len(vals) != len(self.table.columns):
                        raise ValueError(f'{path}: {len(vals)} values for {len(self.table.columns)} columns')
                    block.append(len(self.rows))
                    self.rows.append((body, vals))
                    i += 1
                    if sep == ';':
                        break
                self.segments.append(('ins', ln, block))
                continue
            self.segments.append(ln)
            i += 1

    def render(self, row_order: list, new_rows: list[str]) -> str:
        """Rows by base index kept (row_order maps base index -> replacement text or None when deleted)."""
        out, last_ins = [], None
        for idx, seg in enumerate(self.segments):
            if isinstance(seg, tuple):
                last_ins = idx
        if last_ins is None and new_rows:
            # an empty table: open an INSERT after its DISABLE KEYS line
            for idx, seg in enumerate(self.segments):
                if isinstance(seg, str) and seg == f'/*!40000 ALTER TABLE `{self.name}` DISABLE KEYS */;':
                    self.segments.insert(idx + 1, ('ins', f'INSERT INTO `{self.name}` VALUES', []))
                    last_ins = idx + 1
                    break
            else:
                raise ValueError(f'{self.path}: no place for the new rows of an empty table')
        for idx, seg in enumerate(self.segments):
            if isinstance(seg, str):
                out.append(seg)
                continue
            _, header, block = seg
            rows = [row_order[r] for r in block if row_order[r] is not None]
            if idx == last_ins:
                rows += new_rows
            if not rows:
                continue
            out.append(header)
            out += [r + ',' for r in rows[:-1]] + [rows[-1] + ';']
        return '\n'.join(out)


# ------------------------------------------------------------------------------------------------------- value output
def sql_literal(v) -> str:
    if v is None:
        return 'NULL'
    if isinstance(v, (int, float)):
        return repr(v)
    return "'" + str(v).replace("'", "''") + "'"


def f32_text(v: float) -> str:
    f = struct.unpack('f', struct.pack('f', v))[0]
    for p in range(1, 10):
        s = f'{f:.{p}g}'
        if struct.unpack('f', struct.pack('f', float(s)))[0] == f:
            break
    if 'e' in s:
        mant, exp = s.split('e')
        s = f'{mant}e{int(exp)}'
    return s


def dump_value(v, col: Column) -> str:
    if v is None:
        return 'NULL'
    if col.integer:
        if isinstance(v, str):
            v = convert(v, col)
        return str(int(round(v)) if isinstance(v, float) else int(v))
    if col.real:
        if isinstance(v, str):
            v = convert(v, col)
        if col.float32:
            return f32_text(float(v))
        r = repr(float(v))
        return r[:-2] if r.endswith('.0') else r
    s = str(v) if not isinstance(v, (bytes, bytearray)) else v.decode('utf-8', 'replace')
    s = (s.replace('\\', '\\\\').replace("'", "\\'").replace('"', '\\"').replace('\0', '\\0').replace('\n', '\\n')
         .replace('\r', '\\r').replace('\x1a', '\\Z'))
    return f"'{s}'"


# ----------------------------------------------------------------------------------------------------------- the engine
FUNCS = {'IF': 'iif', 'IFNULL': 'ifnull', 'GREATEST': 'max', 'LEAST': 'min'}


class Engine:
    def __init__(self, base_dir: Path):
        self.base_dir = base_dir
        self.db = sqlite3.connect(':memory:')
        self.db.execute('PRAGMA case_sensitive_like = OFF')
        self.tables: dict[str, Table] = {}      # lower name -> live schema
        self.loaded: set[str] = set()
        self.dropped: set[str] = set()
        self.dumps: dict[str, Dump] = {}
        self.vars: dict[str, object] = {}
        self.base_names = {p.stem.lower(): p for p in base_dir.glob('*.sql')}
        self.schema_notes: dict[str, list[str]] = {}

    def ensure(self, name: str):
        key = name.lower()
        if key in self.loaded or key in self.dropped or key not in self.base_names:
            return
        dump = Dump(self.base_names[key])
        self.dumps[key] = dump
        t = Table(dump.name, '', '')
        t.columns, t.keys, t.auto, t.tail = list(dump.table.columns), list(dump.table.keys), dump.table.auto, dump.table.tail
        self.create(t)
        cols = ','.join(f'"{c.name}"' for c in t.columns) + ',"__ln"'
        marks = ','.join('?' * (len(t.columns) + 1))
        self.db.executemany(f'INSERT INTO "{t.name}" ({cols}) VALUES ({marks})',
                            ((*vals, i) for i, (_, vals) in enumerate(dump.rows)))
        self.loaded.add(key)

    def create(self, t: Table):
        for s in t.sqlite_create():
            self.db.execute(s)
        self.tables[t.name.lower()] = t

    def referenced(self, toks) -> set[str]:
        return {ident(t).lower() for t in toks if t[0] in ('ident', 'word') and ident(t).lower() in self.base_names}

    # -------------------------------------------------------------------------------------------- statement handling
    def run(self, toks, where: str):
        words = [t[1].upper() for t in toks[:4] if t[0] == 'word']
        head = words[0] if words else ''
        for name in self.referenced(toks):
            self.ensure(name)
        if head == 'SET':
            return self.set_stmt(toks)
        if head in ('START', 'BEGIN', 'COMMIT', 'ROLLBACK', 'LOCK', 'UNLOCK', 'USE'):
            return
        if head == 'CREATE':
            return self.create_stmt(toks)
        if head == 'DROP':
            return self.drop_stmt(toks)
        if head == 'ALTER':
            return self.alter_stmt(toks)
        if head == 'TRUNCATE':
            name = ident([t for t in toks if t[0] in ('ident', 'word') and t[1].upper() not in ('TRUNCATE', 'TABLE')][0])
            self.db.execute(f'DELETE FROM "{name}"')
            return
        if head in ('INSERT', 'REPLACE', 'DELETE', 'UPDATE', 'SELECT'):
            self.db.execute(self.translate(toks))
            return
        raise ValueError(f'unsupported statement {head}')

    def translate(self, toks) -> str:
        toks = list(toks)
        out = []
        # INSERT without a column list: name the table's columns (the hidden __ln column is not one of them)
        if toks and toks[0][1].upper() in ('INSERT', 'REPLACE'):
            i = 1
            while i < len(toks) and toks[i][1].upper() in ('IGNORE', 'INTO', 'LOW_PRIORITY', 'DELAYED', 'HIGH_PRIORITY'):
                i += 1
            name = ident(toks[i]).lower()
            nxt = toks[i + 1][1].upper() if i + 1 < len(toks) else ''
            if nxt in ('VALUES', 'VALUE', 'SELECT', '(') and nxt != '(':
                cols = [('op', '(')]
                for j, c in enumerate(self.tables[name].columns):
                    if j:
                        cols.append(('op', ','))
                    cols.append(('ident', f'`{c.name}`'))
                cols.append(('op', ')'))
                toks[i + 1:i + 1] = cols
            elif nxt == '(':
                # `(` may open the column list or a parenthesised SELECT; a column list holds only identifiers
                j = i + 2
                while j < len(toks) and toks[j][1] != ')':
                    j += 1
                inner = toks[i + 2:j]
                if inner and inner[0][1].upper() == 'SELECT':
                    pass
        k = 0
        while k < len(toks):
            kind, text = toks[k]
            up = text.upper()
            if kind == 'sstr' or kind == 'dstr':
                out.append(sql_literal(unquote(text)))
            elif kind == 'ident':
                out.append('"' + ident(toks[k]).replace('"', '""') + '"')
            elif kind == 'var':
                name = text.lower()
                if k + 1 < len(toks) and toks[k + 1][1] == ':=':
                    raise ValueError('user variable assignment inside a statement')
                if name not in self.vars:
                    raise ValueError(f'unset user variable {text}')
                out.append(sql_literal(self.vars[name]))
            elif kind == 'word' and up == 'IGNORE' and k > 0 and toks[k - 1][1].upper() == 'INSERT':
                out.append('OR IGNORE')
            elif kind == 'word' and up in FUNCS and k + 1 < len(toks) and toks[k + 1][1] == '(':
                out.append(FUNCS[up])
            elif kind == 'word' and up == 'DIV':
                out.append('/')
            elif kind == 'word' and up == 'XOR':
                raise ValueError('XOR is not translated')
            elif kind == 'word' and up == 'ON' and k + 2 < len(toks) and toks[k + 1][1].upper() == 'DUPLICATE':
                # ON DUPLICATE KEY UPDATE a = VALUES(a) -> ON CONFLICT DO UPDATE SET a = excluded.a
                out.append('ON CONFLICT DO UPDATE SET')
                k += 4
                continue
            elif kind == 'word' and up == 'VALUES' and k + 3 < len(toks) and toks[k + 1][1] == '(' and toks[k + 3][1] == ')' \
                    and any(t[1].upper() == 'DUPLICATE' for t in toks[:k]):
                out.append('excluded."' + ident(toks[k + 2]) + '"')
                k += 4
                continue
            elif kind == 'op' and text == '&&':
                out.append('AND')
            elif kind == 'op' and text == '||':
                out.append('OR')
            elif kind == 'op' and text == '<=>':
                out.append('IS')
            elif kind == 'op' and text == '!' :
                out.append('NOT')
            else:
                out.append(text)
            k += 1
        return ' '.join(out)

    def set_stmt(self, toks):
        # SET @a := expr, @b = expr ; SET NAMES / sql_mode / FOREIGN_KEY_CHECKS ... are session settings
        parts, cur, depth = [], [], 0
        for t in toks[1:]:
            if t[1] == '(':
                depth += 1
            elif t[1] == ')':
                depth -= 1
            if t[1] == ',' and depth == 0:
                parts.append(cur)
                cur = []
            else:
                cur.append(t)
        parts.append(cur)
        for p in parts:
            if not p or p[0][0] != 'var' or p[0][1].startswith('@@'):
                continue
            if len(p) < 3 or p[1][1] not in ('=', ':='):
                raise ValueError('unsupported SET')
            value = self.db.execute('SELECT ' + self.translate(p[2:])).fetchone()[0]
            self.vars[p[0][1].lower()] = value

    def create_stmt(self, toks):
        words = [t[1].upper() for t in toks[:3]]
        if words[:2] != ['CREATE', 'TABLE']:
            raise ValueError(f'unsupported CREATE {words[1:2]}')
        text = ' '.join(t[1] for t in toks)
        # rebuild the original text (tokens joined keep strings / identifiers as written)
        m = CREATE.match(text)
        if not m:
            raise ValueError('unsupported CREATE TABLE')
        name = m.group(1)
        if name.lower() in self.tables and re.search(r'IF\s+NOT\s+EXISTS', text[:60], re.I):
            return
        self.ensure(name)
        if name.lower() in self.tables and name.lower() not in self.dropped:
            raise ValueError(f'CREATE TABLE {name}: exists')
        self.dropped.discard(name.lower())
        t = Table(name, m.group(2), m.group(3))
        self.create(t)
        self.loaded.add(name.lower())
        self.schema_notes.setdefault(name.lower(), []).append('created by an update')

    def drop_stmt(self, toks):
        words = [t[1].upper() for t in toks]
        if words[:2] != ['DROP', 'TABLE']:
            raise ValueError('unsupported DROP')
        names = [ident(t) for t in toks[2:] if t[0] in ('ident', 'word') and t[1].upper() not in ('IF', 'EXISTS')]
        for n in names:
            self.db.execute(f'DROP TABLE IF EXISTS "{n}"')
            self.tables.pop(n.lower(), None)
            self.dropped.add(n.lower())
            self.loaded.discard(n.lower())
            self.schema_notes.setdefault(n.lower(), []).append('dropped by an update')

    def alter_stmt(self, toks):
        if toks[1][1].upper() != 'TABLE':
            raise ValueError('unsupported ALTER')
        name = ident(toks[2])
        t = self.tables[name.lower()]
        specs, cur, depth = [], [], 0
        for tk in toks[3:]:
            if tk[1] == '(':
                depth += 1
            elif tk[1] == ')':
                depth -= 1
            if tk[1] == ',' and depth == 0:
                specs.append(cur)
                cur = []
            else:
                cur.append(tk)
        specs.append(cur)
        for sp in specs:
            w = [x[1].upper() for x in sp]
            text = ' '.join(x[1] for x in sp)
            note = self.schema_notes.setdefault(name.lower(), [])
            if w[0] == 'DROP' and len(w) > 1 and w[1] in ('INDEX', 'KEY'):
                kname = ident(sp[2])
                self.db.execute(f'DROP INDEX IF EXISTS "{t.name}__{kname}"')
                t.keys = [k for k in t.keys if not (k[0] == 'KEY' and k[1] == kname)]
            elif w[0] == 'DROP' and len(w) > 2 and w[1] == 'PRIMARY':
                raise ValueError('DROP PRIMARY KEY is not translated')
            elif w[0] == 'DROP':
                col = ident(sp[2] if w[1] == 'COLUMN' else sp[1])
                for kname in [k[1] for k in t.keys if k[0] == 'KEY' and col in k[2]]:
                    self.db.execute(f'DROP INDEX IF EXISTS "{t.name}__{kname}"')
                t.keys = [k for k in t.keys if col not in k[2]]
                self.db.execute(f'ALTER TABLE "{t.name}" DROP COLUMN "{col}"')
                t.columns = [c for c in t.columns if c.name.lower() != col.lower()]
                note.append(f'column {col} dropped')
            elif w[0] == 'ADD' and len(w) > 1 and w[1] in ('INDEX', 'KEY', 'UNIQUE', 'PRIMARY', 'CONSTRAINT', 'FULLTEXT'):
                before = len(t.keys)
                t.add_key(text[4:])
                for kind, kname, kc in t.keys[before:]:
                    if kind == 'KEY':
                        self.db.execute(f'CREATE INDEX "{t.name}__{kname}" ON "{t.name}" (' + ','.join(f'"{c}"' for c in kc) + ')')
                    else:
                        self.db.execute(f'CREATE UNIQUE INDEX "{t.name}__{kname}" ON "{t.name}" (' + ','.join(f'"{c}"' for c in kc) + ')')
            elif w[0] == 'ADD':
                i = 2 if w[1] == 'COLUMN' else 1
                col = ident(sp[i])
                definition = re.sub(r'\s+(AFTER\s+\S+|FIRST)\s*$', '', ' '.join(x[1] for x in sp[i + 1:]), flags=re.I)
                c = Column(col, definition)
                self.db.execute(f'ALTER TABLE "{t.name}" ADD COLUMN {c.sqlite_def()}')
                t.columns.append(c)
                note.append(f'column {col} added')
            elif w[0] in ('CHANGE', 'RENAME') and (w[0] == 'CHANGE' or (len(w) > 1 and w[1] == 'COLUMN')):
                i = 2 if (len(w) > 1 and w[1] == 'COLUMN') else 1
                old = ident(sp[i])
                new = ident(sp[i + 1]) if w[0] == 'CHANGE' else ident(sp[i + 2])
                if old != new:
                    self.db.execute(f'ALTER TABLE "{t.name}" RENAME COLUMN "{old}" TO "{new}"')
                    note.append(f'column {old} renamed {new}')
                c = t.column(old)
                c.name = new
                if w[0] == 'CHANGE':
                    c.__init__(new, re.sub(r'\s+(AFTER\s+\S+|FIRST)\s*$', '', ' '.join(x[1] for x in sp[i + 2:]), flags=re.I))
                t.keys = [(k, n, [new if x == old else x for x in kc]) for k, n, kc in t.keys]
            elif w[0] == 'MODIFY':
                i = 2 if w[1] == 'COLUMN' else 1
                col = ident(sp[i])
                c = t.column(col)
                c.__init__(c.name, re.sub(r'\s+(AFTER\s+\S+|FIRST)\s*$', '', ' '.join(x[1] for x in sp[i + 1:]), flags=re.I))
                note.append(f'column {col} modified ({c.definition})')
            elif w[0] in ('ENGINE', 'COMMENT', 'DEFAULT', 'CHARACTER', 'COLLATE', 'ROW_FORMAT', 'CONVERT', 'AUTO_INCREMENT'):
                continue
            else:
                raise ValueError(f'unsupported ALTER spec {text[:60]!r}')


# ------------------------------------------------------------------------------------------------------- the build
def pending_updates(ac: Path):
    base = ac / 'data/sql/base/db_world'
    applied = set(re.findall(r"\('([^']+\.sql)','[0-9A-F]+','RELEASED'", (base / 'updates.sql').read_text()))
    upd = ac / 'data/sql/updates/db_world'
    return [p for p in sorted(upd.glob('*.sql')) if p.name not in applied]


def apply_all(ac: Path, archived: set[str]):
    eng = Engine(ac / 'data/sql/base/db_world')
    for name in sorted(archived):
        eng.ensure(name)
    unapplied, per_update = [], {}
    for path in pending_updates(ac):
        stmts = lex(path.read_text(encoding='utf-8', errors='strict'))
        touched = set()
        for n, toks in enumerate(stmts, 1):
            refs = {ident(t).lower() for t in toks if t[0] in ('ident', 'word')}
            hit = refs & archived
            try:
                eng.run(toks, f'{path.name}#{n}')
            except Exception as exc:   # noqa: BLE001 - classified below
                if hit:
                    raise SystemExit(f'{path.name} statement {n} on {sorted(hit)} failed: {exc}\n  {" ".join(t[1] for t in toks)[:300]}')
                unapplied.append({'update': path.name, 'statement': n, 'error': str(exc)[:160],
                                  'text': ' '.join(t[1] for t in toks)[:160]})
                continue
            touched |= hit
        per_update[path.name] = sorted(touched)
    return eng, unapplied, per_update


def project_rows(eng: Engine, key: str):
    """The live rows of an archived table in the base dump's columns, with their base row index (or None)."""
    dump = eng.dumps[key]
    live = eng.tables.get(key)
    if live is None:
        raise SystemExit(f'archived table {dump.name} was dropped by an update')
    base_cols = [c.name for c in dump.table.columns]
    live_names = {c.name.lower(): c.name for c in live.columns}
    select, extra = [], {}
    for c in base_cols:
        if c.lower() in live_names:
            select.append(f'"{live_names[c.lower()]}"')
        elif key == 'creature' and c in ('id1', 'id2', 'id3') and 'id' in live_names:
            select.append('"id"' if c == 'id1' else 'NULL')
            extra[c] = True
        else:
            raise SystemExit(f'{dump.name}: base column {c} has no live column (schema notes {eng.schema_notes.get(key)})')
    dropped_new = [c.name for c in live.columns if c.name.lower() not in {b.lower() for b in base_cols} and not
                   (key == 'creature' and c.name == 'id')]
    rows = eng.db.execute(f'SELECT "__ln", {",".join(select)} FROM "{live.name}" ORDER BY "__ln" IS NULL, "__ln", rowid').fetchall()
    if extra:
        multi = {}
        if 'creature_multispawn' in eng.tables:
            for guid, entry in eng.db.execute('SELECT "spawnId", "entry" FROM "creature_multispawn" ORDER BY "spawnId", rowid'):
                multi.setdefault(guid, []).append(entry)
        gi = base_cols.index('guid')
        i2, i3 = base_cols.index('id2'), base_cols.index('id3')
        out = []
        for r in rows:
            r = list(r)
            more = multi.get(r[1 + gi], [])
            if len(more) > 2:
                raise SystemExit(f'creature {r[1 + gi]}: {len(more)} multispawn entries do not fit id2 / id3')
            r[1 + i2] = more[0] if more else 0
            r[1 + i3] = more[1] if len(more) > 1 else 0
            out.append(tuple(r))
        rows = out
    return rows, dropped_new


def same(a, b) -> bool:
    if a is None or b is None:
        return a is b
    if isinstance(a, str) or isinstance(b, str):
        return str(a) == str(b)
    return float(a) == float(b)


def render_table(eng: Engine, key: str):
    dump = eng.dumps[key]
    cols = dump.table.columns
    rows, dropped_new = project_rows(eng, key)
    pk = [k for k in dump.table.keys if k[0] == 'PRIMARY']
    pk_idx = [i for i, c in enumerate(cols) if pk and c.name in pk[0][2]]
    order: list = [None] * len(dump.rows)
    new_rows, changed, added = [], 0, 0

    def norm(vals):
        return tuple(None if v is None else str(v) if isinstance(v, str) else float(v) for v in vals)

    def place(ln, vals):
        nonlocal changed
        base_text, base_vals = dump.rows[ln]
        if all(same(a, b) for a, b in zip(vals, base_vals)):
            order[ln] = base_text
        else:
            order[ln] = '(' + ','.join(dump_value(v, c) for v, c in zip(vals, cols)) + ')'
            changed += 1

    loose = []
    for r in rows:
        ln, vals = r[0], list(r[1:])
        if ln is not None and order[ln] is None:
            place(ln, vals)
        else:
            loose.append(vals)
    # a row an update deleted and inserted again keeps its place: the same values, else the same key
    free_by_pk, free_by_vals = {}, {}
    for i, x in enumerate(order):
        if x is None:
            vals = dump.rows[i][1]
            if pk_idx:
                free_by_pk.setdefault(norm([vals[j] for j in pk_idx]), []).append(i)
            free_by_vals.setdefault(norm(vals), []).append(i)
    for vals in loose:
        ln = None
        for cand in free_by_vals.get(norm(vals), []):
            if order[cand] is None:
                ln = cand
                break
        if ln is None and pk_idx:
            for cand in free_by_pk.get(norm([vals[j] for j in pk_idx]), []):
                if order[cand] is None:
                    ln = cand
                    break
        if ln is not None:
            place(ln, vals)
            continue
        new_rows.append('(' + ','.join(dump_value(v, c) for v, c in zip(vals, cols)) + ')')
        added += 1
    deleted = sum(1 for x in order if x is None)
    return dump.render(order, new_rows), {'deleted': deleted, 'changed': changed, 'added': added,
                                          'rows': len(dump.rows) - deleted + added, 'baseRows': len(dump.rows),
                                          'droppedColumns': dropped_new, 'schema': eng.schema_notes.get(key, [])}


def render_new_table(eng: Engine, key: str) -> str:
    """A table an update created (no base dump): a mysqldump-shaped text of its live schema and rows, which sql_rows reads."""
    t = eng.tables[key]
    parts = [f'  `{c.name}` {c.definition}' for c in t.columns]
    for kind, kname, kc in t.keys:
        cols = ','.join(f'`{c}`' for c in kc)
        parts.append(f'  PRIMARY KEY ({cols})' if kind == 'PRIMARY' else
                     f'  UNIQUE KEY `{kname}` ({cols})' if kind == 'UNIQUE' else f'  KEY `{kname}` ({cols})')
    tail = t.tail.strip() or 'ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci'
    if not tail.upper().startswith('ENGINE'):
        tail = 'ENGINE=InnoDB ' + tail
    rows = eng.db.execute(f'SELECT {",".join(chr(34) + c.name + chr(34) for c in t.columns)} FROM "{t.name}" ORDER BY rowid').fetchall()
    out = ['-- Built by build_updated_source_archives.py: a table the pin\'s database updates create (no base dump)', '',
           f'DROP TABLE IF EXISTS `{t.name}`;', f'CREATE TABLE `{t.name}` (', ',\n'.join(parts), f') {tail};', '',
           f'LOCK TABLES `{t.name}` WRITE;']
    if rows:
        lines = ['(' + ','.join(dump_value(v, c) for v, c in zip(r, t.columns)) + ')' for r in rows]
        out += [f'INSERT INTO `{t.name}` VALUES'] + [ln + ',' for ln in lines[:-1]] + [lines[-1] + ';']
    out += ['UNLOCK TABLES;', '']
    return '\n'.join(out)


def updated_tables(ac: Path, names) -> dict[str, bytes]:
    """4.1900 db_world tables as the pinned database holds them (the base dump with the pending updates applied), by name:
    a base table in its base dump's columns and text (render_table), a table an update created in its live schema."""
    want = {n.lower() for n in names}
    eng, _, _ = apply_all(ac, want)
    out = {}
    for key in sorted(want):
        if key in eng.dumps:
            text, _ = render_table(eng, key)
        elif key in eng.tables:
            text = render_new_table(eng, key)
        else:
            raise SystemExit(f'{key}: neither a base dump nor a table the updates create')
        out[key] = text.encode('utf-8')
    return out


class PinnedWorld:
    """4.1900 `PinnedWorld(ac) / 'table.sql'`: the path of a db_world table as the pinned database holds it - for the AzerothCore
    side of the censuses, which read the checkout's tables. Rendered once per table set and kept in a cache directory keyed by
    the base updates list and the pending update files' bytes (prefetch renders several tables in one pass)."""

    def __init__(self, ac: Path, prefetch=()):
        self.ac = Path(ac)
        h = hashlib.sha256((self.ac / 'data/sql/base/db_world/updates.sql').read_bytes())
        for p in pending_updates(self.ac):
            h.update(p.name.encode())
            h.update(p.read_bytes())
        h.update(Path(__file__).read_bytes())
        import tempfile
        self.cache = Path(tempfile.gettempdir()) / 'wowps-pinned-world' / h.hexdigest()[:24]
        self.cache.mkdir(parents=True, exist_ok=True)
        if prefetch:
            self.render(prefetch)

    def render(self, names):
        missing = [n for n in names if not (self.cache / f'{n.lower()}.sql').exists()]
        if missing:
            for key, data in updated_tables(self.ac, missing).items():
                staged = self.cache / f'{key}.sql.tmp'
                staged.write_bytes(data)
                staged.replace(self.cache / f'{key}.sql')

    def __truediv__(self, filename: str) -> Path:
        name = filename[:-4] if filename.endswith('.sql') else filename
        self.render([name])
        return self.cache / f'{name.lower()}.sql'


def write_archive(path: Path, files: dict[str, bytes]) -> bytes:
    raw = io.BytesIO()
    with gzip.GzipFile(filename='', mode='wb', fileobj=raw, mtime=0) as compressed:
        with tarfile.open(fileobj=compressed, mode='w', format=tarfile.USTAR_FORMAT) as archive:
            for name, data in sorted(files.items()):
                member = tarfile.TarInfo(name)
                member.size, member.mode, member.mtime = len(data), 0o644, 0
                member.uid = member.gid = 0
                member.uname = member.gname = ''
                archive.addfile(member, io.BytesIO(data))
    return raw.getvalue()


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('azerothcore', type=Path)
    ap.add_argument('--archives', type=Path, default=HERE)
    ap.add_argument('--report', type=Path, default=PROJECT / 'tools/tests/fixtures/SOURCE_UPDATES_REPORT.json')
    ap.add_argument('--check', action='store_true', help='fail when an archive would change; write nothing')
    ap.add_argument('--no-pins', action='store_true', help='do not rewrite the hash pins in tools/local_realm')
    a = ap.parse_args()
    ac = a.azerothcore
    base_dir = ac / 'data/sql/base/db_world'
    archives = {}
    for path in sorted(a.archives.glob('*source*.tar.gz')):
        with tarfile.open(path) as t:
            members = {m.name: t.extractfile(m).read() for m in t.getmembers() if m.isfile()}
        if any(n.endswith('.sql') and (base_dir / Path(n).name).exists() for n in members):
            archives[path] = members
    # 4.1900 the members an archive gains (ADDED_MEMBERS): a placeholder the render below fills
    for path in list(archives):
        for name in ADDED_MEMBERS.get(path.name, ()):
            archives[path].setdefault(name, b'')
    archived = {Path(n).stem.lower() for members in archives.values() for n in members
                if n.endswith('.sql') and ((base_dir / Path(n).name).exists() or n in ADDED_NAMES)}
    eng, unapplied, per_update = apply_all(ac, archived)
    rendered, tables = {}, {}
    for key in sorted(archived):
        if key not in eng.dumps:  # a table an update creates (creature_multispawn)
            data = render_new_table(eng, key).encode('utf-8')
            rendered[key] = data
            rows = eng.db.execute(f'SELECT COUNT(*) FROM "{eng.tables[key].name}"').fetchone()[0]
            tables[eng.tables[key].name] = {'createdByUpdate': True, 'rows': rows, 'sha256': sha(data)}
            continue
        text, stats = render_table(eng, key)
        base = (base_dir / f'{eng.dumps[key].path.name}').read_bytes()
        data = text.encode('utf-8')
        if text == eng.dumps[key].text:
            data = base
        rendered[key] = data
        tables[eng.dumps[key].name] = {**stats, 'baseSha256': sha(base), 'sha256': sha(data)}
    pins, changed_archives = {}, {}
    for path, members in archives.items():
        new = {}
        for name, data in members.items():
            stem = Path(name).stem.lower()
            if name.endswith('.sql') and stem in rendered:
                new[name] = rendered[stem]
                if data != rendered[stem]:
                    pins[sha(data)] = sha(rendered[stem])
            else:
                new[name] = data
        if new == members:
            continue
        old_bytes = path.read_bytes()
        out = write_archive(path, new)
        pins[sha(old_bytes)] = sha(out)
        changed_archives[path] = out
    report = {
        'azerothcore': 'data/sql/base/db_world + data/sql/updates/db_world (the files the base `updates` table does not list)',
        'updatesApplied': [p.name for p in pending_updates(ac)],
        'updatesTouchingArchivedTables': {k: v for k, v in per_update.items() if v},
        'notApplied': unapplied,
        'tables': {k: v for k, v in sorted(tables.items())},
        'archives': {p.name: {'sha256': sha(changed_archives.get(p, p.read_bytes())),
                              'members': sorted(m for m in archives[p] if m.endswith('.sql'))} for p in sorted(archives)},
        'projection': 'creature keeps id1 / id2 / id3: id1 = id, id2 / id3 = the creature_multispawn entries of the spawn',
    }
    n = sum(1 for v in tables.values() if v.get('deleted') or v.get('changed') or v.get('added') or v.get('createdByUpdate'))
    print(f'{len(report["updatesApplied"])} updates, {n} of {len(tables)} archived tables changed, '
          f'{len(changed_archives)} archives to rewrite, {len(unapplied)} statements not applied (no archived table)')
    if a.check:
        if changed_archives:
            raise SystemExit('archives out of date: ' + ', '.join(p.name for p in changed_archives))
        print('archives current')
        return
    for path, out in changed_archives.items():
        path.write_bytes(out)
    if not a.no_pins and pins:
        targets = [p for p in sorted(HERE.glob('*.py')) + sorted(HERE.glob('*.json')) if p.name != Path(__file__).name]
        for p in targets:
            s = p.read_text(encoding='utf-8')
            t = s
            for old, new in pins.items():
                if old != new:
                    t = t.replace(old, new)
            if t != s:
                p.write_text(t, encoding='utf-8')
                print('pins', p.relative_to(PROJECT))
    manifest = json.loads(MANIFEST.read_text())
    for name, row in manifest['tables'].items():
        stem = Path(name).stem.lower()
        if stem in rendered:
            base = (base_dir / name).read_bytes()
            row['baseBytes'], row['baseSha256'] = len(base), sha(base)
            row['bytes'], row['sha256'] = len(rendered[stem]), sha(rendered[stem])
    manifest['updates'] = 'data/sql/updates/db_world applied on the base dumps by build_updated_source_archives.py'
    MANIFEST.write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n')
    a.report.parent.mkdir(parents=True, exist_ok=True)
    a.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')


if __name__ == '__main__':
    main()
