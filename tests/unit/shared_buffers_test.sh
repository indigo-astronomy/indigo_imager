#!/bin/bash
# The workers of ain_imager run the same code at once, the buffers of a function are its own in each of them. A static
# char buffer of a function is shared by all of them and mixes the names of their agents; a static array of pointers
# keeps the buffers of the call that set it, a later call reads a buffer that is gone. Only arrays of names that do not
# change, strings and the names of INDIGO, may be static.
cd "$(dirname "$0")/../../ain_imager_src" || exit 1
python3 -I - *.cpp <<'PY'
import re, sys
found = []
for name in sys.argv[1:]:
	text = open(name).read()
	for m in re.finditer(r'^[ \t]+static\s+char\s+\w+\s*\[[^\]]+\]', text, re.M):
		found.append((name, text[:m.start()].count('\n') + 1, 'static char buffer', m.group(0).strip()))
	for m in re.finditer(r'^[ \t]+static\s+(?:const\s+)?char\s*\*\s*(?:const\s+)?\w+\s*\[[^\]]*\]\s*(=\s*\{(.*?)\})?\s*;', text, re.M | re.S):
		init = m.group(2)
		if init is not None:
			init = re.sub(r'"(?:[^"\\]|\\.)*"', '', init)
			if not re.search(r'\b[a-z_][a-z0-9_]*\b', init):
				continue
		found.append((name, text[:m.start()].count('\n') + 1, 'static array of pointers to buffers', m.group(0).strip().split('\n')[0]))
for name, line, what, code in found:
	print('%s:%d: %s: %s' % (name, line, what, code))
if found:
	print('  shared_buffers_test: 0 passed, 1 failed')
	sys.exit(1)
print('  shared_buffers_test: 2 passed, 0 failed')
PY
