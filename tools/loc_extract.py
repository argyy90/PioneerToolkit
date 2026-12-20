"""Collects every LOCTEXT / NSLOCTEXT of the mod into Localization/en.json (namespace|key -> English text).
Run after changing texts:  python tools/loc_extract.py
Then translate the new keys in Localization/<lang>.json and run tools/loc_embed.py."""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'Source', 'PioneerToolkit')
STR = r'"((?:[^"\\]|\\.)*)"'
# one or more string literals in a row ("a" "b" is one string in C++), possibly over several lines
MULTI = r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
RE_NS = re.compile(r'#define\s+LOCTEXT_NAMESPACE\s+' + STR)
RE_LOC = re.compile(r'(?<![A-Z_])LOCTEXT\(\s*' + STR + r'\s*,\s*' + MULTI + r'\)')
RE_NSLOC = re.compile(r'NSLOCTEXT\(\s*' + STR + r'\s*,\s*' + STR + r'\s*,\s*' + MULTI + r'\)')
RE_PART = re.compile(STR)

def join(literals):
    return ''.join(m.group(1) for m in RE_PART.finditer(literals))

def unescape(s):
    return bytes(s, 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')

def main():
    texts, problems = {}, []
    for base, _, files in os.walk(SRC):
        for name in sorted(files):
            if not name.endswith(('.cpp', '.h')):
                continue
            path = os.path.join(base, name)
            text = open(path, encoding='utf-8').read()
            namespaces = [(m.start(), unescape(m.group(1))) for m in RE_NS.finditer(text)]
            def ns_at(pos):
                ns = None
                for start, n in namespaces:
                    if start < pos: ns = n
                return ns
            found = [(ns_at(m.start()), m.group(1), join(m.group(2))) for m in RE_LOC.finditer(text)
                     if not text[max(0, m.start() - 8):m.start()].endswith('define ')]
            found += [(unescape(m.group(1)), m.group(2), join(m.group(3))) for m in RE_NSLOC.finditer(text)]
            for n, k, v in found:
                if n is None:
                    problems.append('%s: LOCTEXT without namespace: %s' % (name, k))
                    continue
                key = '%s|%s' % (n, unescape(k))
                v = unescape(v)
                if key in texts and texts[key] != v:
                    problems.append('%s: key %s used with two texts' % (name, key))
                texts[key] = v
    out = os.path.join(ROOT, 'Localization', 'en.json')
    for p in problems:
        print('PROBLEM', p)
    if problems:
        # en.json is the reference for loc_merge: a wrong one would drop translations there
        print('en.json NOT written, fix the problems first')
        return 1
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(dict(sorted(texts.items())), f, ensure_ascii=False, indent=1)
    print('%d texts -> %s' % (len(texts), out))
    return 0

if __name__ == '__main__':
    sys.exit(main())
