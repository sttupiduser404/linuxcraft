#!/usr/bin/env python3
"""Все строки tr("...") из исходников. С параметром --check сверяет их с en.json."""
import ast, json, pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent.parent
LIT = r'"(?:[^"\\]|\\.)*"'
found = []
for f in sorted((root / 'src').rglob('*.cpp')) + sorted((root / 'src').rglob('*.h')):
    for m in re.finditer(r'\btr\(\s*((?:%s\s*)+)' % LIT, f.read_text()):
        s = ''.join(ast.literal_eval(x) for x in re.findall(LIT, m[1]))
        if s not in found:
            found.append(s)
if '--check' not in sys.argv:
    print(json.dumps(found, ensure_ascii=False, indent=0))
    sys.exit()
en = json.loads((root / 'i18n/en.json').read_text())
bad = [f'нет перевода: {s!r}' for s in found if not en.get(s)]
bad += [f'лишняя строка: {s!r}' for s in en if s not in found]
args = lambda s: sorted(re.findall(r'%\d', s))
bad += [f'разные параметры: {s!r}' for s in found if en.get(s) and args(s) != args(en[s])]
print('\n'.join(bad) or f'переведено всё: {len(found)}')
sys.exit(bool(bad))
