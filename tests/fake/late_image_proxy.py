#!/usr/bin/env python3
"""A proxy between AIN and a real INDIGO server that delivers the image of an exposure late.

usage: late_image_proxy.py listen_port server_port logfile

A CCD_IMAGE of an Imager Agent that comes Ok is held back and sent right after the next update of
AGENT_START_PROCESS or a CCD_EXPOSURE going Busy of that agent, or after HOLD_SECONDS when neither
comes. So the last frame of a batch reaches AIN after the batch ended, as it can over a slow
network, and a frame in the middle of a batch after the next exposure started.

Every connection whose client starts with an HTTP request, the downloads of the images, is passed
through as it is. The log has a line for each held image and for what released it.
"""
import re
import select
import socket
import sys
import threading
import time

HOLD_SECONDS = 2.0

listen_port, server_port, log_path = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
log_lock = threading.Lock()

TAG = re.compile(rb"<([A-Za-z]+)")


def log(text):
	with log_lock, open(log_path, "a") as file:
		file.write("%.3f %s\n" % (time.time(), text))


def attribute(start_tag, name):
	match = re.search(rb"\s" + name + rb"\s*=\s*(['\"])(.*?)\1", start_tag, re.S)
	return match.group(2).decode("utf-8", "replace") if match else ""


def next_element(buffer):
	"""(element, rest) of the first complete top level element, or (None, buffer)."""
	start = buffer.find(b"<")
	if start < 0:
		return None, buffer
	match = TAG.match(buffer, start)
	if not match:
		end = buffer.find(b">", start)
		return (None, buffer) if end < 0 else (buffer[start:end + 1], buffer[end + 1:])
	end_of_start = buffer.find(b">", start)
	if end_of_start < 0:
		return None, buffer
	if buffer[end_of_start - 1:end_of_start] == b"/":
		return buffer[start:end_of_start + 1], buffer[end_of_start + 1:]
	closing = b"</" + match.group(1) + b">"
	end = buffer.find(closing, end_of_start)
	if end < 0:
		return None, buffer
	end += len(closing)
	return buffer[start:end], buffer[end:]


def pipe(source, target):
	try:
		while True:
			data = source.recv(65536)
			if not data:
				break
			target.sendall(data)
	except OSError:
		pass
	for sock in (source, target):
		try:
			sock.shutdown(socket.SHUT_RDWR)
		except OSError:
			pass


def reorder(server, client):
	"""The messages of the server to AIN, with the images of the Imager Agent held back."""
	buffer = b""
	held = []	# (time, device, element)
	try:
		while True:
			readable, _, _ = select.select([server], [], [], 0.1)
			if readable:
				data = server.recv(65536)
				if not data:
					break
				buffer += data
			out = b""
			while True:
				element, buffer = next_element(buffer)
				if element is None:
					break
				start_tag = element[:element.find(b">") + 1]
				tag = TAG.match(start_tag).group(1) if TAG.match(start_tag) else b""
				device, name, state = attribute(start_tag, b"device"), attribute(start_tag, b"name"), attribute(start_tag, b"state")
				if tag == b"setBLOBVector" and device.startswith("Imager Agent") and name == "CCD_IMAGE" and state == "Ok":
					held.append((time.time(), device, element))
					log("HOLD %s.CCD_IMAGE" % device)
					continue
				out += element
				release = (tag == b"setSwitchVector" and name == "AGENT_START_PROCESS") or (tag == b"setNumberVector" and name == "CCD_EXPOSURE" and state == "Busy")
				if release and any(h[1] == device for h in held):
					for h in [h for h in held if h[1] == device]:
						out += h[2]
						held.remove(h)
						log("RELEASE %s.CCD_IMAGE after %s %s" % (device, name, state))
			for h in [h for h in held if time.time() - h[0] > HOLD_SECONDS]:
				out += h[2]
				held.remove(h)
				log("RELEASE %s.CCD_IMAGE after a timeout" % h[1])
			if out:
				client.sendall(out)
	except OSError:
		pass
	for sock in (server, client):
		try:
			sock.shutdown(socket.SHUT_RDWR)
		except OSError:
			pass


def handle(client):
	server = socket.create_connection(("127.0.0.1", server_port))
	first = client.recv(65536)
	if not first:
		client.close()
		server.close()
		return
	server.sendall(first)
	threading.Thread(target=pipe, args=(client, server), daemon=True).start()
	if first.startswith(b"GET ") or first.startswith(b"PUT ") or first.startswith(b"POST "):
		pipe(server, client)
	else:
		reorder(server, client)


listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
listener.bind(("127.0.0.1", listen_port))
listener.listen(8)
log("LISTEN %d -> %d" % (listen_port, server_port))
while True:
	connection, _ = listener.accept()
	threading.Thread(target=handle, args=(connection,), daemon=True).start()
