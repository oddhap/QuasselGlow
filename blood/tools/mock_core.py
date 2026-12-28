#!/usr/bin/env python3
"""A tiny stand-in for a Quassel core, for tests: TLS with a throwaway self-signed certificate,
one network, two channels, 40 backlog messages. User "test", password "test". Prints its port.
A message containing "drop" makes it hang up; "later mention", "later pm" and "later offer PORT"
send a mention, a private message or a DCC CHAT offer a second later. Commands are printed. Options: --tls12, --port N, --password P, --mute (never answers),
--format (the backlog ends in formatted messages)."""
import re, socket, ssl, struct, subprocess, sys, tempfile, time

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
info = lambda i, name, kind=2: u32(i) + u32(1) + struct.pack(">H", kind) + u32(0) + ba(name)
info_raw = info(7, "#test")

def message(i, text, flags=0, place=info_raw, sender="ola!o@h", kind=1):
    return user("Message", struct.pack(">q", i) + u32(1760000000 + i) + u32(kind) + bytes([flags]) + place + ba(sender) + ba(text))

FORMAT = "--format" in sys.argv
FORMATTED = [
    "Hei 😀 bra 👍🏽 familie 👨‍👩‍👧 flagg 🇳🇴🇸🇪 tast 1️⃣ hjerte ❤️ ❤ \2fet 🎉\2 \x0300,04på rød 🔥 her\x03 https://example.org/😀 ok",
    "🎂" * 40,
    "\2fet\2 \x1dkursiv\x1d \2\x1dbegge\x0f \x1funderstreket\x1f \x1estrøket\x1e \x11fast bredde\x11 \x16omvendt\x16 vanlig",
    " ".join(f"\x03{n:02d}farge{n}\x03" for n in range(16)),
    "\x0300,04hvit på rød\x03 \x0301,08svart på gul\x03 \x04ff8800hex\x04 \x0304rød \2og fet \x1fog understreket\x0f slutt",
    "\2Fet lenke https://example.org/fet\2 og \x0303grønn https://example.org/gronn\x03 og https://exa\2mple.org/\2delt",
    ("\2fet \x1dkursiv\x1d og\2 \x0312,15blå på grå\x03 \x11fast\x11 " * 9).strip(),
    "\x11| a | b |\x11 \x11\2| fet |\x0f \x11\x1d| kursiv |\x0f \x11\2\x1d| begge |\x0f",
]
QUERY = info(9, "kari", 4)
last = 200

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
    hand({"MsgType": S("SessionInit"), "SessionState": mp({"BufferInfos": lst([user("BufferInfo", info_raw), user("BufferInfo", info(8, "#annen")), user("BufferInfo", QUERY)]), "NetworkIds": lst([user("NetworkId", u32(1))]), "Identities": lst([])})})
    while True:
        f = frame()
        kind = struct.unpack(">H", f[9:11])[0]
        if kind == 3 and b"IrcChannel" in f:
            packed(4, B("IrcChannel"), B("1/#annen" if b"#annen" in f else "1/#test"), B("topic"), S("Regler 📜: \2les\2 \x0304https://example.org/regler\x03 \x1dtakk\x1d" if FORMAT else "Regler: https://example.org/regler"), B("UserModes"), mp({"zoe": S(""), "ola": S("o"), "Kari": S("v")}))
        elif kind == 3:
            packed(4, B("Network"), B("1"), B("networkName"), S("TestNet"), B("myNick"), S("meg"), B("isConnected"), boolean(1))
        elif kind == 1 and b"requestBacklog" in f:
            i32 = lambda n: v(2, u32(n))
            packed(1, B("BacklogManager"), B(""), B("receiveBacklog"), user("BufferId", u32(7)), i32(-1), i32(-1), i32(500), i32(0), lst([message(100 + i, x, 0, kind=4 if i == 7 else 1) for i, x in reversed(list(enumerate(FORMATTED))) if FORMAT] + [message(i, f"melding {i} blåbær" + (" se https://example.org/en?a=1&b=2, ok" if i % 10 == 0 else "")) for i in range(40, 0, -1)]))
        elif kind == 2:
            if "drop".encode("utf-16-be") in f: raise EOFError
            global last
            text = f[f.index(b"\0\0\0\x0a\0", 60):][5:]
            text = text[4:4 + struct.unpack(">i", text[:4])[0]].decode("utf-16-be")
            print("said", text, flush=True)
            say = lambda *a, **k: packed(2, B("2displayMsg(Message)"), message(*a, **k))
            last += 1
            if text.startswith("later"):
                time.sleep(1)
                if "mention" in text: say(last, "meg: ser du <dette> & det?", 2)
                if "pm" in text: say(last, "hei på deg", 0, QUERY, "kari!k@h")
                if "offer" in text: say(last, "\1DCC CHAT chat 2130706433 " + text.split()[-1] + "\1", 0, info_raw, "mud!m@h")
            elif text.startswith("/part"): say(last, "", 1, info(8, "#annen") if "annen" in text else info_raw, "meg!m@h", 64)
            else: say(last, "ekko")
        elif kind == 1 and b"requestRemoveBuffer" in f:
            print("removed", struct.unpack(">I", f[-4:])[0], flush=True)
            packed(1, B("BufferSyncer"), B(""), B("removeBuffer"), user("BufferId", f[-4:]))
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
