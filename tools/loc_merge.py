"""Fills translations into Localization/<code>.json from a patch file (same key format):
only keys that are missing or still identical to English are replaced.
python tools/loc_merge.py <code> <patch.json>"""
import json, os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOC = os.path.join(ROOT, 'Localization')
def full(k): return k if '|' in k else 'PioneerToolkit|' + k
code, patch = sys.argv[1], sys.argv[2]
en = json.load(open(os.path.join(LOC, 'en.json'), encoding='utf-8'))
path = os.path.join(LOC, code + '.json')
data = {full(k): v for k, v in json.load(open(path, encoding='utf-8')).items()}
new = {full(k): v for k, v in json.load(open(patch, encoding='utf-8')).items()}
n = 0
for k, v in new.items():
    if k not in en:
        print('unknown key', k); continue
    if k not in data or data[k] == en[k]:
        data[k] = v; n += 1
out = {k: data[k] for k in en if k in data}
json.dump(out, open(path, 'w', encoding='utf-8', newline='\n'), ensure_ascii=False, indent=1)
left = [k for k in en if out.get(k) == en[k]]
print('%s: %d filled, %d still identical to English: %s' % (code, n, len(left), ', '.join(k.split('|')[1] for k in left[:30])))
