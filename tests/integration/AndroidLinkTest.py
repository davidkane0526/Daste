"""Daste's connection to an Android phone, against a phone played by Python.

    AndroidLinkTest.py PROBE     PROBE is android_adb_probe.cpp, built

The encrypted link is checked by Python's OpenSSL. On Windows this is the only
test of the Windows sockets and cryptography together with that link. Pairing and
a real Android system are covered by the emulator workflow, not here.
"""
import hashlib
import hmac
import os
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading

# Made for this test only.
PHONE = """-----BEGIN PRIVATE KEY-----
MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQCa013wJjsHqsiP
8moT7acs0xk2Yd77yX8nzx+z9QeUBPXfV4oEPTFqvsolEhM1C7tm3ElNwcSGN4zB
OXHm2GLPGJDJwT2T930tyQ6DzuneXf8MF0n+leIoxHDuP4O/LeBOZvg9Otyk+ldL
DkNq14llhtWEaK4LR7RWi8FZBmEtyFG1c3Gn95sP9WXdbs4He+/jjgEHucRMH9gi
jU5zFgOkfRLB/1XE8h8aiXXq97aMA17DVDn2/L4VFW7Z/gYMfPm0tjYIIvTit8+s
2dNPhRtVoQZqnTTBBOS0LZQx/Ust1UyX7W8p5EV4wBU4u2BcKgNa6dH5ERRf9IcX
2mvOBAxfAgMBAAECggEAROK8TghEhWHIQLuj1OANXJVEB30+QBrj12uBeIkR6RrX
5ppFTyOG5C6lNB85qoVgySBEATOwY+M9Xg9YDVTDic8tRIcVBcu8x21IZv7d8VEz
FEccZgh8CpV0hZx+2sXnohqQYnXZDBJSWpOrDVN+z0xRncsRfPVXWJZv3VNIU5y3
A5KAwp0iKwOyNHfRA9PtVLMbYeRM76DJPIPGnEfjj27a2/EnP7Gf0wWOjOkB0EHa
q0DOudcVh7h7zihoOLGW1W6nQvLMLmvBlR79P9+ib6RnefmlMf4H+l3b4fQMBVQp
hCp6dwi4ES4KJcuQJYWSNkQtfTh2ewXOlS2e5YoAMQKBgQDLQS3XBa7PU6azif+L
hG3oV3hbKo8ZmPFGZAVpK/SDw3nkoURzu0YqJgTUthhxXmeRu61vaR2hnr8qn/yS
hwMtceu33OnzRDGBUWT1bjfP0/DMqleCLyiUQsgyDTvPGooj2W/L4vL75xk8QeOo
1zR+xOhfqU5Dw/Zx22RqxGAYlwKBgQDDAOfGbv7o70p2hNPeOjZTZWqAJb2KLDWG
GZ4WxqFkJE/iOPYQRY61PKxMjQxNbbOVx6UojxE0Fud7l8tvzoo+9tguxV8rYZQH
QOlFK+klIRJp9ufcfG2PzP5T92bayOdY0UdiUD9D/HGtIT/7bXw7baAjIo5XvQbt
ZSkjqZObeQKBgQCFEHnLMGw+TTxwg+Kp2xv9JO6leJpQnsEuXSLxtJYSgTHWzQE8
ZxlLVLKK81/TMIPLc7vamU2N1pi+dhjrcLpS0ScJqvX6jeV/DON0jiC5zb3yr340
u1zsmz/nDKTgNDbFu38mUsDSy3vI6DX7/k/ewliC8BtN4AgCiCgYgdGLpwKBgQCE
ShzytWIhTBTMCphg7kTklqyFexT2o7871i01blMWyLuY0OO9bjK+KQcKd7Wc4Ysv
VV1qAoS9PbyUUAonM4r95CAMusExgOUXdqXJ01w7YBBJ6sKpBZCeOYdgFzqjuh+Y
VYGD5MTGrn+/4Aqz2zaoalp0+4BtbUNB0ZrzIpuMoQKBgEfDb4EOOmU0Ks7o52Ot
Ek1fcU7//iqJTiWCgpoMUQl/Qcc28wUZ0zITkoOlSNPnq9kJkJEzjzkcyK80zXy3
CrgH5dN/qWPcnYZLVFgfKuZ+qn6UlT4AYkw7WGc0oGAMKC62lAU294OLhxchQmFN
+KLlo+5sYrg5sD44cXj22Y+D
-----END PRIVATE KEY-----
-----BEGIN CERTIFICATE-----
MIIDDTCCAfWgAwIBAgIUVD94evJ2yxSYFDhfx2eN+zOwM1UwDQYJKoZIhvcNAQEL
BQAwFTETMBEGA1UEAwwKdGVzdCBwaG9uZTAgFw0yNjEyMjYxMzM1NTBaGA8yMDgx
MDkyODEzMzU1MFowFTETMBEGA1UEAwwKdGVzdCBwaG9uZTCCASIwDQYJKoZIhvcN
AQEBBQADggEPADCCAQoCggEBAJrTXfAmOweqyI/yahPtpyzTGTZh3vvJfyfPH7P1
B5QE9d9XigQ9MWq+yiUSEzULu2bcSU3BxIY3jME5cebYYs8YkMnBPZP3fS3JDoPO
6d5d/wwXSf6V4ijEcO4/g78t4E5m+D063KT6V0sOQ2rXiWWG1YRorgtHtFaLwVkG
YS3IUbVzcaf3mw/1Zd1uzgd77+OOAQe5xEwf2CKNTnMWA6R9EsH/VcTyHxqJder3
towDXsNUOfb8vhUVbtn+Bgx8+bS2Nggi9OK3z6zZ00+FG1WhBmqdNMEE5LQtlDH9
Sy3VTJftbynkRXjAFTi7YFwqA1rp0fkRFF/0hxfaa84EDF8CAwEAAaNTMFEwHQYD
VR0OBBYEFKCfzNhS/hsLFEo7cVv9HZX+PgGvMB8GA1UdIwQYMBaAFKCfzNhS/hsL
FEo7cVv9HZX+PgGvMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZIhvcNAQELBQADggEB
ABOC++hxZFp8vfJBzABlhA0XNDDbXqpGZf+AmRD0B9lHLqSM5jTQ44Kzbr/ECIXj
K0EFo1My3/ZYURfrDGAZB8/3GgEkLcD2GM6z2LbFIz1FJq1UU63Xgm88Bzvg3Sbx
VcEE+jwy6ge1+7AHx0iWKU41d2x6VMOuJd701leFj3L8cwO0kR9qQ7uIEFXIaIGP
5ubpnuvDTep7AMLK/rrO7jeVSaPOTi2rKRLyG1DMngWOunM468MyteeO1CYS+f5m
TK7zVQdviFDhkufjWRwy0NrqIzqXaW+7eVpjoEY3hYBhZfqiupp0x//E569AyFvh
49ejtu4uiZaanVjF97PwUtM=
-----END CERTIFICATE-----
"""


def message(name, a, b, body=b""):
    command = struct.unpack("<I", name)[0]
    return struct.pack("<6I", command, a, b, len(body), 0, command ^ 0xFFFFFFFF) + body


def exactly(link, size):
    data = b""
    while len(data) < size:
        part = link.recv(size - len(data))
        if not part:
            raise EOFError
        data += part
    return data


def receive(link):
    head = exactly(link, 24)
    _, a, b, size, _, _ = struct.unpack("<6I", head)
    return head[:4], a, b, exactly(link, size)


class Phone:
    """Wireless debugging and the clipboard helper of one phone, as Daste sees them."""

    def __init__(self, folder, certificate, secret, tls=True):
        self.secret, self.tls = secret, tls
        self.running = self.enrolled = False
        self.starts = "background"  # or "foreground" alone, or "never"
        self.jar = b""
        self.problems = []
        path = os.path.join(folder, "phone.pem")
        with open(path, "w", encoding="ascii") as out:
            out.write(PHONE)
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.context.minimum_version = ssl.TLSVersion.TLSv1_3
        self.context.set_ecdh_curve("X25519")  # Python offers P-256 alone otherwise
        self.context.load_cert_chain(path)
        self.context.verify_mode = ssl.CERT_REQUIRED
        self.context.load_verify_locations(cadata=certificate)
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.port = str(self.listener.getsockname()[1])
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            link, _ = self.listener.accept()
            threading.Thread(target=self.guard, args=(link,), daemon=True).start()

    def guard(self, link):
        try:
            self.serve(link)
        except (EOFError, OSError):
            pass  # Daste hung up, or its key was refused
        except Exception as error:  # reported by the test itself
            self.problems.append(repr(error))
        finally:
            link.close()

    def serve(self, link):
        name, *_ = receive(link)
        assert name == b"CNXN"
        banner = b"device::ro.product.name=x;ro.product.model=Test phone;features=cmd,shell_v2"
        if not self.tls:
            link.sendall(message(b"CNXN", 0x01000001, 1 << 20, banner))
            return
        link.sendall(message(b"STLS", 0x01000000, 0))
        assert receive(link)[0] == b"STLS"
        link = self.context.wrap_socket(link, server_side=True)
        link.sendall(message(b"CNXN", 0x01000001, 1 << 20, banner))
        streams = {}
        while True:
            name, theirs, ours, body = receive(link)
            if name == b"OPEN":
                service = body.rstrip(b"\0").decode()
                if service.startswith("localabstract:daste-clip-") and not self.running:
                    link.sendall(message(b"CLSE", 0, theirs))
                    continue
                ours = 100 + len(streams)
                handler = self.shell(service[13:]) if service.startswith("shell,v2,raw:") else self.helper()
                streams[ours] = handler
                link.sendall(message(b"OKAY", ours, theirs))
                self.answer(link, streams, ours, theirs, next(handler))
            elif name == b"WRTE" and ours in streams:
                link.sendall(message(b"OKAY", ours, theirs))
                self.answer(link, streams, ours, theirs, streams[ours].send(body))
            elif name == b"CLSE":
                streams.pop(ours, None)

    @staticmethod
    def answer(link, streams, ours, theirs, reply):
        data, end = reply
        # Small blocks, all at once: some phones do not wait for each OKAY.
        for at in range(0, len(data), 20000):
            link.sendall(message(b"WRTE", ours, theirs, data[at:at + 20000]))
        if end:
            link.sendall(message(b"CLSE", ours, theirs))
            streams.pop(ours, None)

    def shell(self, command):
        if "; exec app_process" in command:  # lives as long as its shell
            self.running = self.starts == "foreground"
            while True:
                yield b"", False
        data, reply = b"", (b"", False)
        while True:
            data += yield reply
            given, at, closed = b"", 0, False
            while len(data) - at >= 5:
                kind, size = data[at], struct.unpack_from("<I", data, at + 1)[0]
                if len(data) - at < 5 + size:
                    break
                given += data[at + 5:at + 5 + size] if kind == 0 else b""
                closed = closed or kind == 4
                at += 5 + size
            if not closed:
                continue
            out, code = b"", 0
            if "cat >" in command and "/secret" in command:
                assert "chown -hR 2000:2000 /data/local/tmp/daste-" in command
                self.enrolled = given.decode() == self.secret.hex()
            elif command.startswith("[ -f "):
                code = 0 if self.enrolled else 9
                out = hashlib.sha256(self.jar).hexdigest().encode() + b"  helper\n" if self.jar else b""
            elif "cat >" in command:
                self.jar = given
                out = hashlib.sha256(given).hexdigest().encode() + b"  helper\n"
            elif "app_process" in command:
                assert " setsid app_process " in command
                assert command.index("chown -hR 2000:2000") < command.index("app_process")
                self.running = self.starts == "background"
            elif command.startswith("grep -q 'daste-clip: fatal'"):
                code = 0 if self.starts == "never" else 1
            elif "tail -n 24" in command:
                out = "not running\ndaste-clip: fatal: Example\n  at 类.start\n".encode()
            elif command.startswith("for k in manufacturer model"):
                out = b"Maker\nTest phone\n99\n"
            elif "rm -rf /data/local/tmp/daste-" in command:
                self.running = self.enrolled = False
                self.jar = b""
            packets = (b"\1" + struct.pack("<I", len(out)) + out if out else b"") + b"\3" + struct.pack("<I", 1) + bytes([code])
            reply = (packets, True)

    def helper(self):
        def frame(kind, body=b""):
            return struct.pack(">IB", len(body) + 1, kind) + body

        nonce = os.urandom(32)
        data, out, end, known = b"", frame(1, b"\1" + nonce), False, False
        while True:
            data += yield out, end
            out = b""
            while len(data) >= 4 and len(data) >= 4 + struct.unpack(">I", data[:4])[0]:
                size = struct.unpack(">I", data[:4])[0]
                kind, body, data = data[4], data[5:4 + size], data[4 + size:]
                if not known:
                    theirs, proof = body[:32], body[32:]
                    if kind != 2 or not hmac.compare_digest(proof, hmac.digest(self.secret, b"daste-pc" + nonce + theirs, "sha256")):
                        end = True
                        break
                    known = True
                    out += frame(3, hmac.digest(self.secret, b"daste-phone" + theirs + nonce, "sha256") + b"release=99\npid=1\n")
                elif kind == 5:
                    out += frame(6, body[:4] + b"\0") + frame(4, b"\0" + body[5:].decode().swapcase().encode())
                elif kind == 7:
                    out += frame(8)


def run(probe, *arguments, given=None):
    done = subprocess.run([probe, *arguments], input=given, stdout=subprocess.PIPE, timeout=40, text=True, encoding="ascii")
    return done.stdout.split("\n")[:-1]


def main():
    probe = os.path.abspath(sys.argv[1])
    helper = os.path.join(os.path.dirname(__file__), "../../android-helper/dist/daste-clip.jar")
    with tempfile.TemporaryDirectory() as folder:
        state, other = os.path.join(folder, "state"), os.path.join(folder, "other")
        certificate, secret = (bytes.fromhex(part) for part in run(probe, "new", state)[0].split(" "))
        run(probe, "new", other)

        old = Phone(folder, certificate, secret, tls=False)
        assert run(probe, "enroll", "127.0.0.1", old.port, state) == ["failed connect 2"]
        phone = Phone(folder, certificate, secret)
        refused = run(probe, "enroll", "127.0.0.1", phone.port, other)
        assert refused == ["failed connect 4"], refused
        assert run(probe, "sync", "127.0.0.1", phone.port, state, helper)[-1].startswith("failed session 2")
        assert run(probe, "enroll", "127.0.0.1", phone.port, state) == ["connected Test phone"]
        assert phone.enrolled

        texts = ["plain", "中文 Abc\r\n", "x" * 65536]
        # The probe leaves when its input ends, so the last answers may be cut off.
        process = subprocess.Popen([probe, "sync", "127.0.0.1", phone.port, state, helper], stdin=subprocess.PIPE,
                                   stdout=subprocess.PIPE, text=True, encoding="ascii")
        watchdog = threading.Timer(40, process.kill)
        watchdog.start()
        lines = iter(process.stdout.readline, "")
        for number, text in enumerate(texts, 1):
            process.stdin.write(text.encode().hex() + "\n")
            process.stdin.flush()
            assert next(line for line in lines if line.startswith("stored")).split() == ["stored", str(number), "0"]
            assert next(line for line in lines if line.startswith("clip")).split() == ["clip", "0", text.swapcase().encode().hex()]
        process.stdin.close()
        process.wait(20)
        watchdog.cancel()
        with open(helper, "rb") as jar:
            assert phone.jar == jar.read()

        # A phone that ends what a finished shell leaves behind.
        phone.running, phone.starts = False, "foreground"
        assert run(probe, "sync", "127.0.0.1", phone.port, state, helper, given="")[1] == "detail background: not running"
        # A phone where it cannot run says why.
        phone.running, phone.starts = False, "never"
        told = run(probe, "sync", "127.0.0.1", phone.port, state, helper)
        assert told[-1].startswith("failed session 4"), told
        assert "detail background: daste-clip: fatal: Example" in told and "detail foreground:   at ???.start" in told, told
        assert "detail phone: Test phone" in told and "detail foreground: does not answer" in told, told
        phone.running = True

        assert run(probe, "wrong", "127.0.0.1", phone.port, state, helper)[-1].startswith("failed session 3")
        assert run(probe, "forget", "127.0.0.1", phone.port, state) == ["connected Test phone"]
        assert not phone.running and not phone.enrolled
        assert not phone.problems, phone.problems
    print("Android link tests passed")


if __name__ == "__main__":
    main()
