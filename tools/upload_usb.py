"""Upload the segmented Qwen model and run its fixed prompt in a PongoOS shell."""
import argparse
import json
import os
from pathlib import Path
import re
import select
import shlex
import subprocess
import sys
import time


def expect(process, pattern, timeout):
    deadline = time.monotonic() + timeout
    buffer = b""
    while time.monotonic() < deadline:
        if not select.select([process.stdout], [], [], max(0, deadline - time.monotonic()))[0]:
            break
        chunk = os.read(process.stdout.fileno(), 8192)
        if not chunk:
            raise RuntimeError("pongoterm closed")
        sys.stdout.buffer.write(chunk)
        sys.stdout.buffer.flush()
        buffer = buffer[-8192:] + chunk
        if re.search(rb"QWEN error:|USB error:|linking failed|Failed to open file|\[Disconnected\]", buffer):
            raise RuntimeError("device or upload error")
        match = re.search(pattern, buffer)
        if match:
            return match
    raise RuntimeError(f"timed out waiting for {pattern!r}")


def command(process, text):
    process.stdin.write((text + "\n").encode())
    process.stdin.flush()


def upload(process, path):
    size = path.stat().st_size
    command(process, "/send " + shlex.quote(str(path)))
    expect(process, f"Uploaded {size} bytes".encode(), 180)


def run(process, build, chat=False):
    prefix = "chat" if chat else "qwen"
    label = "CHAT" if chat else "QWEN"
    blocks = json.loads((build / "segments/manifest.json").read_text())["blocks"]
    status = label.encode() + rb" blocks (\d+)/(\d+)( finished)?\r?\n"
    expect(process, rb"\[Connected\]", 15)
    command(process, prefix + "-status")
    state = expect(process, status + b"|Bad command: " + prefix.encode() + b"-status", 15)
    if state.group(1) is None:
        upload(process, build / ("chat-stage" if chat else "qwen-usb"))
        command(process, "modload")
        state = expect(process, status, 60)
    index, count = map(int, state.group(1, 2))
    if count != len(blocks) or index > count:
        raise RuntimeError("module and local manifest disagree")
    if state.group(3):
        return
    for i in range(index, count):
        block = blocks[i]
        path = build / "segments" / block["file"]
        if path.stat().st_size != block["size"]:
            raise RuntimeError(f"unexpected file size for {path}")
        upload(process, path)
        command(process, prefix + "-block")
        expect(process, f"{label} blocks {i+1}/{count}\r?\n".encode(), 60)
    if chat:
        upload(process, build / "chat.bin")
        command(process, "chat-bind")
        expect(process, rb"CHAT image ready", 15)
        command(process, "bootr")
        # The USB shell disappears at handoff. Confirm boot on the independent UART.
        try:
            expect(process, rb"\[Disconnected\]|USB error:", 10)
        except RuntimeError:
            pass
        return
    command(process, "qwen-run")
    expect(process, rb"QWEN done\r?\n", 1800)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument("--pongoterm", type=Path, default=root.parent / "PongoOS/scripts/pongoterm")
    parser.add_argument("--chat", action="store_true", help="stage weights and boot the standalone chat firmware")
    args = parser.parse_args()
    with subprocess.Popen([args.pongoterm], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as process:
        try:
            run(process, root / "build", args.chat)
        except (OSError, RuntimeError) as exc:
            sys.exit(str(exc))
        finally:
            process.terminate()
