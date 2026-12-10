#!/usr/bin/env python3
# Merges the gcov data of the coverage builds of make coverage: line and function coverage of each source file of
# ain_imager_src and common_src, the files moc and rcc generate left out.
#
# usage: coverage_report.py OUTPUT_DIR OBJECT_DIR...
#   writes OUTPUT_DIR/coverage.txt, files sorted by size, and OUTPUT_DIR/coverage.json, with the functions and
#   the lines that never ran

import glob, json, os, subprocess, sys
from collections import defaultdict

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..')) + '/'
SOURCES = ('ain_imager_src/', 'common_src/')

lines = defaultdict(dict)	# file -> line -> ran
funcs = defaultdict(dict)	# file -> (name, line) -> ran


def take(data):
	for entry in data['files']:
		path = entry['file']
		if not os.path.isabs(path):
			path = os.path.join(data.get('current_working_directory', ''), path)
		path = os.path.normpath(path)
		if not path.startswith(ROOT):
			continue
		rel = path[len(ROOT):]
		if not rel.startswith(SOURCES) or '/moc' in rel or '/qrc_' in rel:
			continue
		for line in entry['lines']:
			number = line['line_number']
			lines[rel][number] = lines[rel].get(number, False) or line['count'] > 0
		for function in entry['functions']:
			key = (function.get('demangled_name', function['name']), function['start_line'])
			funcs[rel][key] = funcs[rel].get(key, False) or function['execution_count'] > 0


def gcov(object_dir, data_file):
	result = subprocess.run(['gcov', '--json-format', '--stdout', '-o', object_dir, data_file], cwd=object_dir, capture_output=True)
	for chunk in result.stdout.splitlines():
		if chunk.strip():
			take(json.loads(chunk))


if len(sys.argv) < 3:
	sys.exit(__doc__ or 'usage: coverage_report.py OUTPUT_DIR OBJECT_DIR...')
output_dir = sys.argv[1]
for object_dir in sys.argv[2:]:
	object_dir = os.path.abspath(object_dir)
	for notes in glob.glob(os.path.join(object_dir, '*.gcno')):
		base = notes[:-len('.gcno')]
		# an object that never ran has no .gcda: its notes give its lines with no runs
		gcov(object_dir, base + '.gcda' if os.path.exists(base + '.gcda') else base + '.o')

if not lines:
	sys.exit('no coverage data found')

report = {}
for rel in sorted(lines):
	report[rel] = {
		'lines': len(lines[rel]),
		'lines_run': sum(1 for ran in lines[rel].values() if ran),
		'functions': len(funcs[rel]),
		'functions_run': sum(1 for ran in funcs[rel].values() if ran),
		'functions_not_run': [f'{line}: {name}' for (name, line), ran in sorted(funcs[rel].items(), key=lambda kv: kv[0][1]) if not ran],
		'lines_not_run': sorted(number for number, ran in lines[rel].items() if not ran),
	}

os.makedirs(output_dir, exist_ok=True)
with open(os.path.join(output_dir, 'coverage.json'), 'w') as out:
	json.dump(report, out, indent=1)

total = sum(r['lines'] for r in report.values())
run = sum(r['lines_run'] for r in report.values())
text = [f'lines run: {run}/{total} {100.0 * run / total:.1f}%', '', '  lines            functions   file']
for rel, r in sorted(report.items(), key=lambda kv: -kv[1]['lines']):
	text.append(f"{100.0 * r['lines_run'] / max(r['lines'], 1):5.1f}% {r['lines_run']:5}/{r['lines']:<5}  {r['functions_run']:4}/{r['functions']:<4}   {rel}")
with open(os.path.join(output_dir, 'coverage.txt'), 'w') as out:
	out.write('\n'.join(text) + '\n')
print('\n'.join(text))
