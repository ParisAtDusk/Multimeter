#!/usr/bin/env python3
"""
generate_webpage.py  –  Converts web/index.html  →  application/include/web_page.h

Usage (called automatically by CMake pre-build step):
    python3 generate_webpage.py <input_html> <output_header>
"""

import sys
import os
import re
from datetime import datetime, timezone


def minify_html(source: str) -> str:
    """
    Lightweight minifier: strips HTML comments, collapses whitespace outside
    <script>/<style> blocks (those are left verbatim so JS/CSS stays valid).
    """
    source = re.sub(r'<!--(?!\[if).*?-->', '', source, flags=re.DOTALL)

    parts = re.split(r'(<script[\s\S]*?</script>|<style[\s\S]*?</style>)',
                     source, flags=re.IGNORECASE)
    result = []
    for part in parts:
        low = part.lstrip().lower()
        if low.startswith('<script') or low.startswith('<style'):
            result.append(part.strip())
        else:
            part = re.sub(r'\s+', ' ', part)
            part = re.sub(r'>\s+<', '><', part)
            result.append(part.strip())
    return ''.join(result)


def to_c_string_literal(data: bytes) -> str:
    """
    Encode bytes as concatenated C string literals, one per line.

    Rules that avoid every GCC string-literal pitfall:
      1. All non-ASCII bytes → octal escapes (\\ooo), NOT hex (\\xhh).
         Hex escapes are "greedy": \\xabcdef consumes as many hex digits as
         follow, so \\xe2<next-printable-hex-char> silently corrupts the string.
         Octal stops at exactly 3 digits, which is safe.
      2. A line NEVER ends with an active escape sequence. We track whether the
         last character written started an escape and, if so, close the string
         early and open a new one.
      3. Backslash and double-quote are always escaped.
      4. '?' is escaped as \\? to prevent trigraph sequences.
      5. Lines are kept ≤ 100 content characters wide.
    """
    MAX_LINE = 100

    def encode_byte(b: int) -> str:
        if b == ord('"'):  return '\\"'
        if b == ord('\\'): return '\\\\'
        if b == ord('?'):  return '\\?'
        if b == ord('\n'): return '\\n'
        if b == ord('\r'): return '\\r'
        if b == ord('\t'): return '\\t'
        if 0x20 <= b < 0x7F:
            return chr(b)
        # Octal escape – always exactly 3 digits, never greedy
        return f'\\{b:03o}'

    # Build a flat list of escape-strings first
    tokens = [encode_byte(b) for b in data]

    lines = []
    current = ''

    for tok in tokens:
        # If adding this token would exceed the line limit, flush
        if len(current) + len(tok) > MAX_LINE:
            lines.append(f'    "{current}"')
            current = ''

        # Never let a line end mid-escape: if tok starts with '\' and we're
        # at the very end of a chunk, it's already handled by the flush above.
        current += tok

    if current:
        lines.append(f'    "{current}"')

    return '\n'.join(lines)


def generate_header(input_path: str, output_path: str) -> None:
    with open(input_path, 'r', encoding='utf-8') as f:
        source = f.read()

    minified = minify_html(source)
    encoded  = minified.encode('utf-8')
    c_literal = to_c_string_literal(encoded)

    guard     = 'WEB_PAGE_H'
    timestamp = datetime.now(timezone.utc).strftime('%Y-%m-%d %H:%M UTC')

    header = (
        f'/* AUTO-GENERATED \u2013 DO NOT EDIT\n'
        f' * Source    : {os.path.basename(input_path)}\n'
        f' * Generated : {timestamp}\n'
        f' * Size      : {len(encoded)} bytes (minified UTF-8)\n'
        f' *\n'
        f' * Re-generate: python3 generate_webpage.py {input_path} {output_path}\n'
        f' */\n'
        f'#ifndef {guard}\n'
        f'#define {guard}\n'
        f'\n'
        f'#include <stddef.h>\n'
        f'\n'
        f'/* Minified content of {os.path.basename(input_path)} */\n'
        f'static const char WEB_PAGE_INDEX_HTML[] =\n'
        f'{c_literal};\n'
        f'\n'
        f'static const size_t WEB_PAGE_INDEX_HTML_LEN =\n'
        f'    sizeof(WEB_PAGE_INDEX_HTML) - 1U; /* exclude NUL terminator */\n'
        f'\n'
        f'#endif /* {guard} */\n'
    )

    os.makedirs(os.path.dirname(os.path.abspath(output_path)), exist_ok=True)
    with open(output_path, 'w', encoding='utf-8') as f:
        f.write(header)

    print(f'[generate_webpage] {input_path} -> {output_path}  ({len(encoded)} bytes minified)')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        print(f'Usage: {sys.argv[0]} <input.html> <output.h>', file=sys.stderr)
        sys.exit(1)
    generate_header(sys.argv[1], sys.argv[2])
