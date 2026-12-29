"""String literals of a C / C++ source, with their exact places. Used by make_tables.py and lang_build.py (2026-12-28).
Comments, character constants, #include lines and extern "C" are skipped. Offsets count characters of the text read as Latin-1,
so writing the text back as Latin-1 changes nothing outside the replaced literals."""
import re
TOK = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'', re.S)
ESC = {'n': '\n', 't': '\t', 'r': '\r', '"': '"', '\\': '\\', "'": "'", '0': '\0', 'a': '\a', 'b': '\b', 'f': '\f', 'v': '\v', '?': '?'}


def read(path):
    with open(path, encoding='latin-1', newline='') as f:
        return f.read()


def unescape(s):
    """C literal body -> text, one character per byte (Latin-1). UTF-8 bytes stay single bytes."""
    def one(m):
        t = m.group(1)
        if t[0] == 'x':
            return chr(int(t[1:], 16) & 255)
        if t[0] in '01234567':
            return chr(int(t, 8) & 255)
        return ESC[t]
    return re.sub(r'\\(x[0-9a-fA-F]+|[0-7]{1,3}|.)', one, s, flags=re.S)


def literals(src):
    """[(start, end, line, body)] of every string literal; body = the characters between the quotes as they stand in the file."""
    out = []
    for m in TOK.finditer(src):
        if m.group(0)[0] != '"':
            continue
        a = src.rfind('\n', 0, m.start()) + 1
        head = src[a:m.start()]
        if re.match(r'\s*#\s*include', head) or re.search(r'extern\s+$', head):
            continue
        out.append((m.start(), m.end(), src.count('\n', 0, m.start()) + 1, m.group(0)[1:-1]))
    return out


def _blank(src):
    """the source with comments and the insides of strings / characters replaced by spaces, same length"""
    def one(m):
        s = m.group(0)
        return s[0] + ' ' * (len(s) - 2) + s[-1] if s[0] in '"\'' else re.sub(r'[^\n]', ' ', s)
    return TOK.sub(one, src)


_cache = {}
def blank(src):
    if src not in _cache:
        _cache.clear(); _cache[src] = _blank(src)
    return _cache[src]


def calls(src, pos):
    """[(name, argument number, position of the opening bracket)] of the brackets around a place, innermost first; stops at a brace"""
    s, i, depth, arg, out = blank(src), pos - 1, 0, 0, []
    while i >= 0:
        c = s[i]
        if c in ')]}': depth += 1
        elif c in '([{':
            if depth: depth -= 1
            elif c == '(':
                m = re.search(r'([A-Za-z_]\w*)\s*$', s[max(0, i - 60):i]); out.append((m.group(1) if m else '', arg, i)); arg = 0
            elif c == '{': break
        elif c == ',' and not depth: arg += 1
        elif c == ';' and not depth: break
        i -= 1
    return out


def classes(src, pos):
    """count classes of the OWL_N calls around a place, outer first: 0 one, 1 few, 2 many"""
    return [a - 1 for name, a, _ in reversed(calls(src, pos)) if name == 'OWL_N' and 1 <= a <= 3]
