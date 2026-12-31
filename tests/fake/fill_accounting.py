#!/usr/bin/env python3
# A plain INDIGO XML client that fills the project time accounting of the Scheduler Agent.
# usage: fill_accounting.py port SEMESTERS PROJECTS   semesters S00.. of 30 days, the second last is current, projects
#        P000.. with hours in all of them; prints "FILLED seconds"
#        fill_accounting.py port change COUNT         COUNT changes of the hours of P000..P009 in the current semester S
#                                                     given in the environment SEMESTER; prints "CHANGED seconds"
import os
import re
import socket
import sys
import threading
import time

port = int(sys.argv[1])
sock = socket.create_connection(("127.0.0.1", port))
sock.sendall(b"<getProperties version='2.0' client='fill'/>")
states = {}
cond = threading.Condition()
pattern = re.compile(r"<setTextVector device='Scheduler Agent' name='([^']+)' state='(\w+)'")


def reader():
	buf = ""
	while True:
		data = sock.recv(1 << 18)
		if not data:
			return
		buf += data.decode("utf-8", "replace")
		end = 0
		with cond:
			for m in pattern.finditer(buf):
				end = m.end()
				if m.group(2) in ("Ok", "Alert"):
					states.setdefault(m.group(1), []).append(m.group(2))
			cond.notify_all()
		buf = buf[max(end, len(buf) - 1000):]


threading.Thread(target=reader, daemon=True).start()
time.sleep(1)


def request(name, items):
	with cond:
		states.pop(name, None)
	texts = "".join("<oneText name='%s'>%s</oneText>" % item for item in items)
	sock.sendall(("<newTextVector device='Scheduler Agent' name='%s'>%s</newTextVector>" % (name, texts)).encode())
	with cond:
		if not cond.wait_for(lambda: states.get(name), timeout=20) or states[name][0] != "Ok":
			sys.exit("%s %s: %s" % (name, items[:2], states.get(name)))


start = time.time()
if sys.argv[2] == "change":
	for i in range(int(sys.argv[3])):
		request("AGENT_SCHEDULER_PROJECT_P%03d" % (i % 10), [(os.environ["SEMESTER"], 10 + i % 7)])
	print("CHANGED %.1f" % (time.time() - start))
else:
	semesters, projects = int(sys.argv[2]), int(sys.argv[3])
	length = 30 * 86400
	first = int(start) - length // 2 - (semesters - 2) * length
	iso = lambda t: time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t))
	names = ["S%02d" % i for i in range(semesters)]
	for i, name in enumerate(names):
		request("AGENT_SCHEDULER_ADD_SEMESTER", [("NAME", name), ("START", iso(first + i * length)), ("END", iso(first + (i + 1) * length - 1)), ("COPY_FROM", "")])
	for i in range(projects):
		request("AGENT_SCHEDULER_ADD_PROJECT", [("PROJECT", "P%03d" % i), ("TITLE", "Project number %d" % i)])
		request("AGENT_SCHEDULER_PROJECT_P%03d" % i, [(name, 10 + i % 30) for name in names])
	print("FILLED %.1f" % (time.time() - start))
