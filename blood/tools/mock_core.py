#!/usr/bin/env python3
"""A tiny stand-in for a Quassel core, for tests: TLS with a throwaway self-signed certificate,
one network, two channels, 40 backlog messages. User "test", password "test". Prints its port.
A message containing "drop" makes it hang up. Options: --tls12, --port N, --password P, --mute (never answers)."""
import socket, ssl, struct, subprocess, sys, tempfile, os

PASSWORD = sys.argv[sys.argv.index("--password") + 1] if "--password" in sys.argv else "test"
u32 = lambda n: struct.pack(">I", n & 0xFFFFFFFF)
qs = lambda s: (lambda b: u32(len(b)) + b)(s.encode("utf-16-be"))
ba = lambda s: (lambda b: u32(len(b)) + b)(s.encode())
v = lambda t, body: u32(t) + b"\0" + body
S, B = lambda s: v(10, qs(s)), lambda s: v(12, ba(s))
boolean = lambda x: v(1, bytes([x]))
user = lambda name, body: v(127, ba(name + "\0") + body)
lst = lambda items: v(9, u32(len(items)) + b"".join(items))
mp = lambda d: v(8, u32(len(d)) + b"".join(qs(k) + x for k, x in d.items()))
info = lambda i, name: u32(i) + u32(1) + struct.pack(">H", 2) + u32(0) + ba(name)
info_raw = info(7, "#test")

def message(i, text, flags=0):
    return user("Message", struct.pack(">q", i) + u32(1760000000 + i) + u32(1) + bytes([flags]) + info_raw + ba("ola!o@h") + ba(text))

def reader(c):
    def exact(n):
        out = b""
        while len(out) < n:
            part = c.recv(n - len(out))
            if not part: raise EOFError
            out += part
        return out
    return exact

def serve(raw, ctx):
    raw.recv(8, socket.MSG_WAITALL)
    raw.sendall(bytes([1, 0, 0, 2]))
    c = ctx.wrap_socket(raw, server_side=True)
    exact = reader(c)
    if "--mute" in sys.argv: exact(1 << 30)
    frame = lambda: exact(struct.unpack(">I", exact(4))[0])
    send = lambda b: c.sendall(u32(len(b)) + b)
    hand = lambda d: send(u32(2 * len(d)) + b"".join(B(k) + x for k, x in d.items()))
    packed = lambda kind, *vals: send(u32(1 + len(vals)) + v(130, struct.pack(">H", kind)) + b"".join(vals))
    assert "ClientInit".encode("utf-16-be") in frame()
    hand({"MsgType": S("ClientInitAck"), "Configured": boolean(1), "FeatureList": v(11, u32(1) + qs("LongMessageId"))})
    if qs("test") + v(12, ba("Password")) + S(PASSWORD) not in frame():
        return hand({"MsgType": S("ClientLoginReject"), "Error": S("Wrong user or password")})
    hand({"MsgType": S("ClientLoginAck")})
    hand({"MsgType": S("SessionInit"), "SessionState": mp({"BufferInfos": lst([user("BufferInfo", info_raw), user("BufferInfo", info(8, "#annen"))]), "NetworkIds": lst([user("NetworkId", u32(1))]), "Identities": lst([])})})
    while True:
        f = frame()
        kind = struct.unpack(">H", f[9:11])[0]
        if kind == 3 and b"IrcChannel" in f:
            packed(4, B("IrcChannel"), B("1/#annen" if b"#annen" in f else "1/#test"), B("topic"), S("Regler: https://example.org/regler"), B("UserModes"), mp({"zoe": S(""), "ola": S("o"), "Kari": S("v")}))
        elif kind == 3:
            packed(4, B("Network"), B("1"), B("networkName"), S("TestNet"), B("myNick"), S("meg"), B("isConnected"), boolean(1))
        elif kind == 1 and b"requestBacklog" in f:
            i32 = lambda n: v(2, u32(n))
            packed(1, B("BacklogManager"), B(""), B("receiveBacklog"), user("BufferId", u32(7)), i32(-1), i32(-1), i32(500), i32(0), lst([message(i, f"melding {i} blåbær" + (" se https://example.org/en?a=1&b=2, ok" if i % 10 == 0 else "")) for i in range(40, 0, -1)]))
        elif kind == 2:
            if "drop".encode("utf-16-be") in f: raise EOFError
            packed(2, B("2displayMsg(Message)"), message(41, "ekko", 0))
        elif kind == 5:
            packed(6, f[11:])

d = tempfile.mkdtemp()
subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", d + "/k", "-out", d + "/c", "-days", "2", "-subj", "/CN=mock"], check=True, capture_output=True)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(d + "/c", d + "/k")
if "--tls12" in sys.argv: ctx.maximum_version = ssl.TLSVersion.TLSv1_2
s = socket.create_server(("127.0.0.1", int(sys.argv[sys.argv.index("--port") + 1]) if "--port" in sys.argv else 0))
print(s.getsockname()[1], flush=True)
while True:
    c, _ = s.accept()
    try: serve(c, ctx)
    except (EOFError, ssl.SSLError, ConnectionError): pass
    finally: c.close()
