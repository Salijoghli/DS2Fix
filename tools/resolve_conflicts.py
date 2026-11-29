# Resolve "both sides added" conflicts in the given files. Patch-list blocks (both sides end with "};") are merged
# into one list; ini blocks get a blank line between; everything else keeps HEAD then theirs.
import re, sys
for p in sys.argv[1:]:
    s = open(p, encoding='utf-8', newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    pat = re.compile(r'<<<<<<< HEAD' + re.escape(nl) + r'(.*?)=======' + re.escape(nl) + r'(.*?)>>>>>>> [^\r\n]*' + re.escape(nl), re.S)
    def fn(m):
        h, t = m.group(1), m.group(2)
        import re as _re
        islist = lambda b: all(_re.match(r'^\s+k[A-Z]\w*(,\s*k[A-Z]\w*)*,?\s*(\};)?\s*$', l) for l in b.splitlines() if l.strip())
        if h.rstrip().endswith('};') and t.rstrip().endswith('};') and islist(h) and islist(t):
            i = h.rstrip().rfind('};')
            return h[:i] + ',' + nl + t
        sep = nl if p.endswith('.ini') else ''
        return h + sep + t
    s2 = pat.sub(fn, s)
    open(p, 'w', encoding='utf-8', newline='').write(s2)
    print(p, 'left markers:', len(re.findall(r'^(<<<<<<<|>>>>>>>) ', s2, re.M)))
