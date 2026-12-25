#!/usr/bin/env python3
# A plain INDIGO XML client that floods the Scheduler Agent of the stress test.
# usage: pump.py port add COUNT PREFIX [burst|paced]   add tasks named PREFIX0000.., prints "ADDED answers alerts seconds"
#        pump.py port urgent COUNT PREFIX [burst|paced] submit one-off urgent tasks
#        pump.py port delete COUNT PREFIX [burst|paced] delete the tasks PREFIX0000..
import re
import socket
import sys
import threading
import time
from xml.sax.saxutils import escape

port = int(sys.argv[1])
mode = sys.argv[2]
count = int(sys.argv[3])
prefix = sys.argv[4]
pace = sys.argv[5] if len(sys.argv) > 5 else "paced"

sock = socket.create_connection(("127.0.0.1", port))
sock.sendall(b"<getProperties version='2.0' client='stress'/>")

answers = []
cond = threading.Condition()
prop = {"add": "AGENT_SCHEDULER_ADD_TASK", "urgent": "AGENT_SCHEDULER_URGENT_TASK", "delete": "AGENT_SCHEDULER_DELETE_TASK"}[mode]
pattern = re.compile(r"<setTextVector device='Scheduler Agent' name='%s' state='(\w+)'(?: [^>]*message='([^']*)')?" % prop)


def reader():
	buf = ""
	while True:
		try:
			data = sock.recv(1 << 16)
		except OSError:
			return
		if not data:
			return
		buf += data.decode("utf-8", "replace")
		for m in pattern.finditer(buf):
			if m.group(1) != "Busy":
				with cond:
					answers.append((m.group(1), m.group(2) or ""))
					cond.notify_all()
		buf = buf[-4096:]


threading.Thread(target=reader, daemon=True).start()
time.sleep(1)

PRIORITIES = ["low", "normal", "high", "urgent"]


def task(i):
	name = "%s%04d" % (prefix, i)
	ra = "%02d:%02d:00" % ((i * 7) % 24, (i * 13) % 60)
	dec = "%+03d:%02d:00" % (40 + (i * 11) % 50, (i * 17) % 60)
	lines = ["// @task     %s" % name, "// @target   %s %s" % (ra, dec), "// @priority %s" % PRIORITIES[i % 3], "// @duration %d" % (1 + i % 5)]
	if i % 4 == 0:
		lines.append("// @repeat   %d" % (1 + i % 3))
	if i % 5 == 0:
		lines.append("// @altitude > %d" % (10 + i % 30))
	if i % 7 == 0:
		lines.append("// @twilight nautical")
	lines += ["", "var sequence = new Sequence(scheduler_task.name);", "sequence.wait(1);", "sequence.start();", ""]
	return "\n".join(lines)


def send(i):
	if mode == "delete":
		text, item = "%s%04d" % (prefix, i), "NAME"
	else:
		text, item = escape(task(i), {"'": "&apos;"}), "TASK"
	sock.sendall(("<newTextVector device='Scheduler Agent' name='%s'><oneText name='%s'>%s</oneText></newTextVector>" % (prop, item, text)).encode())


start = time.time()
if pace == "burst":
	for i in range(count):
		send(i)
	with cond:
		cond.wait_for(lambda: len(answers) >= count, timeout=1800)
else:
	for i in range(count):
		n = len(answers)
		send(i)
		with cond:
			cond.wait_for(lambda: len(answers) > n, timeout=30)
elapsed = time.time() - start
ok = sum(1 for a in answers if a[0] == "Ok")
alert = [a[1] for a in answers if a[0] == "Alert"]
print("ADDED %d %d %.1f" % (ok, len(alert), elapsed))
for message in sorted(set(alert))[:5]:
	print("ALERT %s" % message)
sock.close()
