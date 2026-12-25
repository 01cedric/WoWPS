"""2.51: SpellMgr::LoadSpellInfoCorrections, compiled to Spell.dbc column edits.

The reference applies `ApplySpellFix({ids}, [](SpellInfo* spellInfo) { ... })`
blocks to its SpellInfo store after loading Spell.dbc. Each statement of a block
that assigns a SpellInfo field from a constant is a column edit of the DBC row
(DBCStructure.h SpellEntry layout at the pin): set (`=`), or (`|=`) or and
(`&=`, with `~X` the usual clear). The creature decoder and the generator both
read the edited row, so a corrected spell decodes as the reference sees it.

A block holding anything else (a loop, a call, a field without a DBC column,
an expression this compiler does not evaluate) leaves its spells unparsed;
they stay refused as C++ special cases, as before 2.51.
"""
import re

# SpellInfo field -> Spell.dbc column (DBCStructure.h SpellEntry at the pin).
FIELD_COLUMNS = {
    'Category': 1, 'Dispel': 2, 'Mechanic': 3,
    'Attributes': 4, 'AttributesEx': 5, 'AttributesEx2': 6, 'AttributesEx3': 7, 'AttributesEx4': 8,
    'AttributesEx5': 9, 'AttributesEx6': 10, 'AttributesEx7': 11,
    'Stances': 12, 'StancesNot': 14, 'Targets': 16, 'TargetCreatureType': 17, 'RequiresSpellFocus': 18,
    'FacingCasterFlags': 19, 'CasterAuraState': 20, 'TargetAuraState': 21, 'CasterAuraStateNot': 22,
    'TargetAuraStateNot': 23, 'CasterAuraSpell': 24, 'TargetAuraSpell': 25, 'ExcludeCasterAuraSpell': 26,
    'ExcludeTargetAuraSpell': 27, 'CastTimeEntry': 28, 'RecoveryTime': 29, 'CategoryRecoveryTime': 30,
    'InterruptFlags': 31, 'AuraInterruptFlags': 32, 'ChannelInterruptFlags': 33, 'ProcFlags': 34,
    'ProcChance': 35, 'ProcCharges': 36, 'MaxLevel': 37, 'BaseLevel': 38, 'SpellLevel': 39,
    'DurationEntry': 40, 'PowerType': 41, 'ManaCost': 42, 'ManaCostPerlevel': 43, 'ManaPerSecond': 44,
    'ManaPerSecondPerLevel': 45, 'RangeEntry': 46, 'Speed': 47, 'StackAmount': 49,
    'CategoryEntry': 1, 'ManaCostPercentage': 204, 'StartRecoveryCategory': 205, 'StartRecoveryTime': 206,
    'MaxTargetLevel': 207, 'AreaGroupId': 224, 'SpellFamilyName': 208, 'MaxAffectedTargets': 212, 'DmgClass': 213,
    'PreventionType': 214, 'SchoolMask': 225, 'RuneCostID': 226,
}
FLOAT_FIELDS = {'Speed'}
# Effects[i].<field> -> first column of the three-slot array.
EFFECT_COLUMNS = {
    'Effect': 71, 'DieSides': 74, 'RealPointsPerLevel': 77, 'BasePoints': 80, 'Mechanic': 83,
    'TargetA': 86, 'TargetB': 89, 'RadiusEntry': 92, 'ApplyAuraName': 95, 'Amplitude': 98,
    'ValueMultiplier': 101, 'ChainTarget': 104, 'ItemType': 107, 'MiscValue': 110, 'MiscValueB': 113,
    'TriggerSpell': 116, 'PointsPerComboPoint': 119, 'DamageMultiplier': 216,
}
EFFECT_FLOAT_FIELDS = {'RealPointsPerLevel', 'ValueMultiplier', 'PointsPerComboPoint', 'DamageMultiplier'}
OPS = {'=': 0, '|=': 1, '&=': 2}
COPY = 3          # set from another (already edited) column
CUSTOM_COLUMN = 1000  # AttributesCu: merged with spell_custom_attr

_ENUM_LINE = re.compile(r'^\s*([A-Z][A-Z0-9_]+)\s*(?:=\s*([^,/{}]+?))?\s*,?\s*(?://.*)?$')
_DEFINE = re.compile(r'^\s*#define\s+([A-Z][A-Z0-9_]+)\s+(.+?)\s*(?://.*)?$')
_CONST = re.compile(r'\b(?:constexpr|const)\s+\w+\s+([A-Z][A-Z0-9_]+)\s*=\s*([^;]+);')


def _evaluate(expression, names):
    """An integer or float constant expression over known names, else None."""
    text = expression.strip()
    text = re.sub(r'\b(?:uint32|int32|uint64|int64|uint8|int8|float|double)\s*\(', '(', text)
    text = re.sub(r'(?<=[0-9])[uUlLfF]+\b', '', text)
    text = re.sub(r'\b(?:static_cast|reinterpret_cast)<[^>]+>', '', text)

    def name(match):
        word = match.group(0)
        if word in names:
            return repr(names[word])
        raise KeyError(word)
    try:
        text = re.sub(r'\b[A-Za-z_][A-Za-z0-9_]*\b', name, text)
    except KeyError:
        return None
    if not re.fullmatch(r'[0-9a-fA-FxX\s\.\(\)\|\&\~<>\+\-\*/e]*', text):
        return None
    try:
        value = eval(text, {'__builtins__': {}}, {})
    except Exception:
        return None
    return value


def parse_enums(texts):
    """Enumerators, #defines and named constants of the given header texts."""
    names = {}
    for text in texts:
        text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        for match in _CONST.finditer(text):
            value = _evaluate(match.group(2), names)
            if value is not None:
                names.setdefault(match.group(1), value)
        for block in re.finditer(r'\benum\b[^{;]*\{(.*?)\}', text, flags=re.S):
            body = re.sub(r'//[^\n]*', '', block.group(1))
            body = '\n'.join(l for l in body.split('\n') if not l.strip().startswith('#'))
            items, depth, current = [], 0, ''
            for character in body:
                if character == ',' and depth == 0:
                    items.append(current); current = ''
                    continue
                depth += character == '('
                depth -= character == ')'
                current += character
            items.append(current)
            counter = 0
            for item in items:
                item = ' '.join(item.split())
                if not item:
                    continue
                match = re.fullmatch(r'([A-Za-z_][A-Za-z0-9_]*)\s*(?:=\s*(.+))?', item)
                if not match:
                    counter = None
                    continue
                value = _evaluate(match.group(2), names) if match.group(2) is not None else counter
                if value is None:
                    counter = None
                    continue
                names.setdefault(match.group(1), value)
                counter = value + 1 if isinstance(value, int) else None
        for line in text.split('\n'):
            match = _DEFINE.match(line)
            if match:
                value = _evaluate(match.group(2), names)
                if value is not None:
                    names.setdefault(match.group(1), value)
    return names


def _blocks(text):
    """(ids, body) of every ApplySpellFix block, in file order."""
    out = []
    for match in re.finditer(r'ApplySpellFix\(\{([^}]*)\},\s*\[\]\(SpellInfo\*\s*spellInfo\)\s*\{', text):
        index, depth = match.end(), 1
        while depth:
            character = text[index]
            depth += character == '{'
            depth -= character == '}'
            index += 1
        ids = [int(v) for v in re.findall(r'\b\d+\b', re.sub(r'//[^\n]*', '', match.group(1)))]
        out.append((ids, text[match.end():index - 1]))
    return out


def _value(expression, names, is_float):
    text = expression.strip()
    lookup = re.fullmatch(r'sSpell(?:Duration|Range|Radius|CastTimes|Category)Store\.LookupEntry\((.+)\)', text)
    if lookup:
        text = lookup.group(1)
    target = re.fullmatch(r'SpellImplicitTargetInfo\((.+)\)', text)
    if target:
        text = target.group(1)
    value = _evaluate(text, names)
    if value is None:
        return None
    if is_float:
        import struct
        return struct.unpack('<I', struct.pack('<f', float(value)))[0]
    if isinstance(value, float):
        if value != int(value):
            return None
        value = int(value)
    return value & 0xFFFFFFFF


def _target(lhs):
    """(first column, is_float, width) of a SpellInfo lvalue, or None."""
    match = re.fullmatch(r'spellInfo->(?:Effects\[(?:EFFECT_)?(\d)\]\.)?(\w+)(?:\[(?:EFFECT_)?(\d)\])?', lhs.strip())
    if not match:
        return None
    effect, field, element = match.groups()
    if effect is not None:
        if field == 'SpellClassMask':
            base = 122 + int(effect) * 3
            return (base + int(element), False, 1) if element is not None else (base, False, 3)
        if field in EFFECT_COLUMNS and element is None:
            return EFFECT_COLUMNS[field] + int(effect), field in EFFECT_FLOAT_FIELDS, 1
        return None
    if field == 'SpellFamilyFlags':
        return (209 + int(element), False, 1) if element is not None else (209, False, 3)
    if field == 'AttributesCu' and element is None:
        return CUSTOM_COLUMN, False, 1
    if field in FIELD_COLUMNS and element is None:
        return FIELD_COLUMNS[field], field in FLOAT_FIELDS, 1
    return None


def _statement(statement, names):
    """[(column, op, value)] for one statement, or None."""
    match = re.fullmatch(r'(.+?)\s*(\|=|&=)\s*(.+)', statement, flags=re.S)
    if match and '=' not in match.group(1):
        targets, op, expression = [match.group(1)], match.group(2), match.group(3)
    else:
        parts = [p for p in re.split(r'(?<![=!<>|&])=(?!=)', statement)]
        if len(parts) < 2:
            return None
        targets, op, expression = parts[:-1], '=', parts[-1]
    expression = expression.strip()
    out = []
    for lhs in targets:
        target = _target(lhs)
        if target is None:
            return None
        column, is_float, width = target
        flag = re.fullmatch(r'flag96\((.+),(.+),(.+)\)', expression)
        if width == 3:
            if not flag or op != '=':
                return None
            for k in range(3):
                value = _value(flag.group(k + 1), names, False)
                if value is None:
                    return None
                out.append((column + k, 0, value))
            continue
        if op != '=' and is_float:
            return None
        source = _target(expression) if expression.startswith('spellInfo->') else None
        if source is not None:
            if op != '=' or source[2] != 1 or source[1] != is_float or source[0] == CUSTOM_COLUMN or column == CUSTOM_COLUMN:
                return None
            out.append((column, COPY, source[0]))
            continue
        if expression == 'SpellImplicitTargetInfo()':
            value = 0
        else:
            value = _value(expression, names, is_float)
        if value is None:
            return None
        out.append((column, OPS[op], value))
    return out


def compile_corrections(source, names):
    """({spell: [(column, op, value), ...]}, unparsed spell ids) in file order."""
    names = dict(names)
    names.setdefault('IN_MILLISECONDS', 1000)
    edits, unparsed = {}, set()
    for ids, body in _blocks(source):
        body = re.sub(r'//[^\n]*', '', body)
        body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
        statements = [s.strip() for s in body.split(';') if s.strip()]
        compiled = []
        for statement in statements:
            parts = _statement(statement, names)
            if parts is None:
                compiled = None
                break
            compiled.extend(parts)
        for spell in ids:
            if compiled is None:
                unparsed.add(spell)
            else:
                edits.setdefault(spell, []).extend(compiled)
    for spell in unparsed:
        edits.pop(spell, None)
    return edits, unparsed


def apply(row, edits):
    """The row with the edits applied (a new list)."""
    row = list(row)
    for column, op, value in edits:
        if column == CUSTOM_COLUMN:
            continue
        if op == COPY:
            row[column] = row[value]
        elif op == 0:
            row[column] = value
        elif op == 1:
            row[column] = (row[column] | value) & 0xFFFFFFFF
        else:
            row[column] = row[column] & value & 0xFFFFFFFF
    return row
