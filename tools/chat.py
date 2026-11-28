"""Chat over the firmware UART. The Mac tokenizes input; the phone generates replies."""
import argparse
import codecs
from contextlib import contextmanager
import glob
import os
from pathlib import Path
import select
import sys
import termios
import time

from tokenizers import Tokenizer


@contextmanager
def serial_port(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    original = termios.tcgetattr(fd)
    try:
        attrs = termios.tcgetattr(fd)
        attrs[:6] = [0, 0, termios.CLOCAL | termios.CREAD | termios.CS8, 0,
                     termios.B115200, termios.B115200]
        attrs[6][termios.VMIN] = 1
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        os.set_blocking(fd, True)
        with os.fdopen(fd, "r+b", buffering=0, closefd=False) as port:
            yield port
    finally:
        try:
            termios.tcsetattr(fd, termios.TCSANOW, original)
        finally:
            os.close(fd)


def read_bytes(port, count, timeout=300):
    data = bytearray()
    while len(data) < count:
        if not select.select([port], [], [], timeout)[0]:
            raise TimeoutError("timed out waiting for firmware")
        chunk = port.read(count-len(data))
        if not chunk:
            raise OSError("serial disconnected")
        data.extend(chunk)
    return bytes(data)


def line(port, timeout=300):
    data = bytearray()
    while len(data) < 4096:
        c = read_bytes(port, 1, timeout)
        if c == b"\n":
            return bytes(data).rstrip(b"\r")
        data.extend(c)
    raise ValueError("invalid serial frame")


def connect(port):
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        port.write(b"HELLO\n")
        try:
            while True:
                msg = line(port, 4)
                if msg == b"QWEN CHAT 1":
                    return
                if msg.startswith(b"ERROR weights"):
                    raise ValueError(msg.decode())
        except TimeoutError:
            pass
    raise TimeoutError("chat firmware did not answer HELLO")


def turn(port, tokenizer, text):
    ids = tokenizer.encode(text, add_special_tokens=False).ids
    if not 1 <= len(ids) <= 113:
        print("Enter a message of 1 to 113 tokens.", file=sys.stderr)
        return
    port.write(("T" + "".join(f"{v:06x}" for v in ids) + "\n").encode())
    decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
    print("Assistant> ", end="", flush=True)
    while True:
        kind = read_bytes(port, 1)
        if kind == b"D":
            n = int(read_bytes(port, 8), 16)
            if n > 1 << 20:
                raise ValueError("invalid token frame length")
            print(decoder.decode(read_bytes(port, n)), end="", flush=True)
        else:
            msg = kind + line(port)
            if msg.startswith(b"STATS "):
                print(decoder.decode(b"", final=True))
                print(msg[6:].decode(), flush=True)
            elif msg == b"END":
                return
            elif msg != b"QWEN CHAT 1":
                raise ValueError(msg.decode(errors="replace"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="serial callout device (auto-detects a single USB UART)")
    parser.add_argument("--message", action="append", help="send a turn; repeat for follow-ups")
    args = parser.parse_args()
    ports = [args.port] if args.port else glob.glob("/dev/cu.usbserial*")
    if len(ports) != 1:
        parser.error("select the phone UART with --port")
    tokenizer = Tokenizer.from_file(str(Path(__file__).resolve().parents[1] / "build/source/tokenizer.json"))
    tokenizer.encode_special_tokens = True
    with serial_port(ports[0]) as port:
        connect(port)
        print("Connected to chat firmware. /new starts a new conversation. /quit exits.", flush=True)
        if args.message:
            for message in args.message:
                print("You> " + message, flush=True)
                turn(port, tokenizer, message)
            return
        while True:
            try:
                text = input("You> ").strip()
            except EOFError:
                return
            if text == "/quit":
                return
            if text == "/new":
                port.write(b"RESET\n")
                if line(port) != b"OK":
                    raise ValueError("firmware did not confirm reset")
            elif text:
                turn(port, tokenizer, text)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit(str(exc))
