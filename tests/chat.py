"""Integration test against a real loopback server and a disposable certificate."""
import os
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

server, certificate = sys.argv[1:]
password = b"temporary-test-password"


def packet(kind, sender="", target="", filename="", data=b""):
    body = f"{kind}\t{sender}\t{target}\t{filename}\t".encode() + data
    return struct.pack("!I", len(body)) + body


def read_exact(sock, size):
    data = bytearray()
    while len(data) < size:
        part = sock.recv(size - len(data))
        assert part, "unexpected disconnect"
        data.extend(part)
    return bytes(data)


def receive(sock, kind):
    while True:
        size, = struct.unpack("!I", read_exact(sock, 4))
        fields = read_exact(sock, size).split(b"\t", 4)
        if fields[0] == b"USERS" and kind != b"USERS":
            continue
        assert fields[0] == kind, (fields[0], kind)
        return fields


def start():
    global process, port
    process = subprocess.Popen([server, "127.0.0.1", "0", directory],
                               stdout=subprocess.PIPE, text=True)
    port = int(process.stdout.readline().strip().split(":")[-1])


def stop():
    for sock in clients:
        sock.close()
    clients.clear()
    process.terminate()
    process.wait(timeout=12)


def connect(name, mode="REGISTER", error=None, secret=password):
    raw = socket.create_connection(("127.0.0.1", port), timeout=5)
    sock = context.wrap_socket(raw, server_hostname="socketchat.local")
    clients.append(sock)
    login = packet(mode, name, data=secret)
    sock.sendall(login[:2])
    sock.sendall(login[2:])
    if error:
        assert receive(sock, b"ERROR")[-1] == error
        sock.close()
    else:
        assert receive(sock, b"WELCOME")[1] == name.encode()
    return sock


with tempfile.TemporaryDirectory() as directory:
    subprocess.run(["bash", certificate, directory], check=True)
    root = Path(directory)
    clients = []
    context = ssl.create_default_context(cafile=str(root / "server.crt"))
    start()
    try:
        alice = connect("Alice")
        bob = connect("Bob")
        eve = connect("Eve")
        assert receive(eve, b"USERS")[-1].splitlines() == [b"Alice", b"Bob", b"Eve"]
        connect("Alice", error=b"NAME_TAKEN")
        connect("Alice", "LOGIN", b"BAD_CREDENTIALS", b"wrong-password")
        connect("Alice", "LOGIN", b"ALREADY_ONLINE")
        private = b"private text"
        public = "Привет, мир!".encode()
        # Two packets in one write, with a forged sender field.
        alice.sendall(packet("TEXT", "Bob", "Bob", data=private) +
                      packet("TEXT", data=public))
        for client in (alice, bob):
            assert receive(client, b"TEXT")[1:] == [b"Alice", b"Bob", b"", private]
        for client in (alice, bob, eve):
            assert receive(client, b"TEXT")[1:] == [b"Alice", b"", b"", public]

        limit = 5 * 1024 * 1024
        for data in (b"", b"z" * limit):
            bob.sendall(packet("FILE", target="Alice", filename="test.bin", data=data))
            for client in (alice, bob):
                assert receive(client, b"FILE")[-1] == data
        bob.sendall(packet("FILE", filename="large.bin", data=b"x" * (limit + 1)))
        assert receive(bob, b"ERROR")[-1] == b"INVALID_MESSAGE"

        blob = bytes(range(256)) * 1024
        bob.sendall(packet("FILE", target="Alice", filename="данные.bin", data=blob))
        for client in (alice, bob):
            assert receive(client, b"FILE")[1:] == [b"Bob", b"Alice", "данные.bin".encode(), blob]
        bob.sendall(packet("FILE", filename="public.bin", data=blob))
        for client in (alice, bob, eve):
            assert receive(client, b"FILE")[2:] == [b"", b"public.bin", blob]
        bob.sendall(packet("FILE", filename="../unsafe", data=blob))
        assert receive(bob, b"ERROR")[-1] == b"INVALID_MESSAGE"
        bob.sendall(packet("TEXT", data=b"x"*4097))
        assert receive(bob, b"ERROR")[-1] == b"INVALID_MESSAGE"
        eve.close()
        # Wait until Bob receives the departure update.
        while b"Eve" in receive(bob, b"USERS")[-1]:
            pass
        bob.sendall(packet("TEXT", target="Eve", data=b"offline"))
        assert receive(bob, b"ERROR")[-1] == b"OFFLINE"
        log = (root / "chat.log").read_bytes()
        assert public in log and private not in log and password not in log and blob not in log
        assert password not in (root / "users.db").read_bytes()
        for filename in ["server.key", "users.db", "chat.log"]:
            assert not (os.stat(root / filename).st_mode & 0o077)
        print("TLS, authentication, public/private routing, files and logging OK")
    finally:
        stop()
    start()
    try:
        connect("Alice", "LOGIN")
        print("Login after restart OK")
    finally:
        stop()
