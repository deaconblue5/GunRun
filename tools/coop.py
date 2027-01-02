# SPDX-License-Identifier: GPL-3.0-only
"""Two-player lockstep experiment for the desktop engines. See docs/coop.md."""

import argparse
from contextlib import ExitStack
import hashlib
import os
from pathlib import Path
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

LOOPBACK = "127.0.0.1"
PORT = 34821
JOIN_SECONDS = 180
PLAY_SECONDS = 15
HELLO = struct.Struct("!4s8sB32s")  # version, invitation, seat, local build and files
INPUT = struct.Struct("!IHI")      # frame, buttons, work RAM check
PAIR = struct.Struct("!IHH")       # frame, buttons for P1 and P2
MASK = 0x7ff
END = 0x8000
DESYNC = 0x8001
WRONG_CODE = 255
OCCUPIED = 254
MISMATCH = 253
MAX_DELAY = 12
GAMES = {
    "mslug": ("201", "c1 c2 c3 c4 m1 p1 s1 v1 v2"),
    "mslug2": ("241", "c1 c2 c3 c4 m1 p1 p2 s1 v1 v2"),
    "mslugx": ("250", "c1 c2 c3 c4 c5 c6 m1 p1 p2 s1 v1 v2 v3"),
}
BIOS = {"000-lo.lo", "sfix.sfix", "sm1.sm1", "sp-s2.sp1"}


class StopGame(Exception):
    pass


def receive(sock, size):
    data = bytearray()
    while len(data) < size:
        part = sock.recv(size - len(data))
        if not part:
            raise StopGame("Connection closed.")
        data.extend(part)
    return data


def configure(sock):
    sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    sock.settimeout(PLAY_SECONDS)


def match(listener, stack, code, delay, wait=JOIN_SECONDS):
    seats = {}
    expected = None
    deadline = time.monotonic() + wait
    while len(seats) < 2:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise StopGame("Timed out waiting for a second player.")
        listener.settimeout(remaining)
        peer, _ = listener.accept()
        peer.settimeout(min(remaining, 5))
        try:
            version, invite, seat, build = HELLO.unpack(receive(peer, HELLO.size))
            if version != b"GRL1" or not secrets.compare_digest(invite, code) or seat not in (1, 2):
                peer.sendall(bytes([WRONG_CODE]))
            elif seat in seats:
                peer.sendall(bytes([OCCUPIED]))
            else:
                seats[seat] = stack.enter_context(peer)
                if expected is not None and expected != build:
                    for player in seats.values():
                        player.sendall(bytes([MISMATCH]))
                    raise StopGame("Different builds or game files.")
                expected = build
                print(f"Player {seat} connected.", flush=True)
                continue
        except (OSError, StopGame):
            if peer in seats.values():
                raise
        peer.close()
    listener.close()
    players = seats[1], seats[2]
    for player in players:
        configure(player)
        player.sendall(bytes([delay]))
    return players


def finish(players, inputs, delay):
    # Before a client reads the last reply, it sends up to "delay" more inputs. Closing with unread data
    # can reset TCP and lose the quit or desync message, especially through a forwarded port.
    for player, (_, buttons, _) in zip(players, inputs):
        if buttons == END:
            continue
        try:
            for _ in range(delay):
                if INPUT.unpack(receive(player, INPUT.size))[1] == END:
                    break
        except (OSError, StopGame):
            pass


def relay(players, delay):
    frame = 0
    while True:
        inputs = [INPUT.unpack(receive(player, INPUT.size)) for player in players]
        for number, buttons, _ in inputs:
            if number != frame or (buttons > MASK and buttons != END):
                raise StopGame(f"Invalid input at frame {frame}.")
        one, two = inputs
        if END in (one[1], two[1]):
            result = END
        elif one[2] != two[2]:
            result = DESYNC
        else:
            result = 0
        pair = PAIR.pack(frame, result or one[1], 0 if result else two[1])
        for player in players:
            player.sendall(pair)
        if result:
            finish(players, inputs, delay)
            if result == DESYNC:
                raise StopGame(f"Work RAM differs at frame {frame}.")
            return frame
        frame += 1


def serve(port, delay):
    # Only accept local connections. Two separate SSH forwards can meet here on a third machine.
    with socket.create_server((LOOPBACK, port)) as listener, ExitStack() as stack:
        code = secrets.token_bytes(8)
        print(f"One game on port {listener.getsockname()[1]}, code {code.hex()}", flush=True)
        return relay(match(listener, stack, code, delay), delay)


def join(sock, code, seat, build):
    sock.settimeout(JOIN_SECONDS + 5)
    sock.sendall(HELLO.pack(b"GRL1", code, seat, build))
    delay = receive(sock, 1)[0]
    if delay > MAX_DELAY:
        raise StopGame({
            WRONG_CODE: "Check the invitation code and protocol version.",
            OCCUPIED: "That seat is already taken.",
            MISMATCH: "Both players need the same game, engine build and files.",
        }.get(delay, "Bad reply from relay."))
    configure(sock)
    return delay


def read_pair(sock, frame):
    number, one, two = PAIR.unpack(receive(sock, PAIR.size))
    if number != frame:
        raise StopGame(f"Expected frame {frame}, got {number}.")
    if one == DESYNC:
        raise StopGame(f"Work RAM differs at frame {frame}.")
    if one == END:
        return None
    if (one | two) > MASK:
        raise StopGame("Invalid buttons from relay.")
    return one, two


def drive(game, sock, delay):
    # Give the board neutral input while filling the pipeline. Both seats play frame n's input on n + delay.
    frame = 0
    for line in game.stdout:
        if not line.startswith(b"COOP1 "):
            continue
        _, number, buttons, check = line.split()
        if int(number, 16) != frame or int(buttons, 16) > MASK:
            raise StopGame(f"Invalid local input at frame {frame}.")
        sock.sendall(INPUT.pack(frame, int(buttons, 16), int(check, 16)))
        pair = (0, 0) if frame < delay else read_pair(sock, frame - delay)
        if pair is None:
            return frame
        game.stdin.write(f"{frame:08x} {pair[0]:03x} {pair[1]:03x}\n".encode("ascii"))
        game.stdin.flush()
        frame += 1
    if game.wait(timeout=5) or not frame:
        raise StopGame("The local engine stopped. Check the co-op build and ROM folder.")
    sock.sendall(INPUT.pack(frame, END, 0))
    for number in range(max(0, frame - delay), frame + 1):
        if read_pair(sock, number) is None:
            break
    return frame


def game_files(root, game):
    found = list((root / "user" / "GunRun" / "Games").glob(f"*/files/{game}"))
    if len(found) != 1:
        raise StopGame("Start the game once in GunRun or give its unpacked folder with --rom-path.")
    return found[0]


def fingerprint(engine, folder, home):
    # Use relative, plain filenames even when the user's folder includes non-ASCII characters.
    roms = home / "roms"
    roms.mkdir()
    # Only the files used by this game count. Two folders may contain different extra files.
    prefix, parts = GAMES[engine.stem]
    names = set(BIOS)
    for part in parts.split():
        suffix = "bin" if engine.stem == "mslugx" else "sp2" if part == "p2" else part
        names.add(f"{prefix}-{part}.{suffix}")
    for name in sorted(names):
        shutil.copyfile(folder / name, roms / name)
    digest = hashlib.sha256()
    for path in [engine, *sorted(roms.iterdir())]:
        digest.update(path.name.encode())
        with path.open("rb") as source:
            part = hashlib.sha256()
            for block in iter(lambda: source.read(1024 * 1024), b""):
                part.update(block)
            digest.update(part.digest())
    return digest.digest()


def environment(home):
    # Start both boards at power-on with the same arcade settings, apart from any personal saves and hotkeys.
    env = {k: v for k, v in os.environ.items() if not k.startswith(("SLUG_", "MSLUG_", "MS_TEST_"))}
    env.update(SLUG_HOME=str(home), SLUG_SETUP="1 0 1 0", MSLUG_OPTIMIZED="1", MSLUG_DIPS="1 4 3 1 60 0")
    return env


def play(engine, folder, seat, code, port, extra=()):
    with tempfile.TemporaryDirectory(prefix="gunrun-") as work:
        home = Path(work)
        build = fingerprint(engine, folder, home)
        print(f"Waiting for both players in {engine.stem}.", flush=True)
        with socket.create_connection((LOOPBACK, port), timeout=5) as sock:
            delay = join(sock, code, seat, build)
            print(f"Player {seat}, delay {delay} frames. Use P1 controls. Esc ends the session.", flush=True)
            command = [engine, "--coop-stdio", "--rom-path", "roms", *extra]
            with subprocess.Popen(command, cwd=home, env=environment(home), stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE) as game:
                try:
                    return drive(game, sock, delay)
                finally:
                    if game.poll() is None:
                        try:
                            game.stdin.close()
                            game.wait(timeout=2)
                        except (OSError, subprocess.TimeoutExpired):
                            game.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    server = commands.add_parser("serve", help="host one two-player session on loopback")
    server.add_argument("--delay", type=int, choices=range(MAX_DELAY + 1), default=4, help="input delay in frames")
    client = commands.add_parser("play", help="connect locally or through an SSH forward")
    client.add_argument("seat", choices=(1, 2), type=int)
    client.add_argument("game", choices=GAMES)
    client.add_argument("--code", help="16-digit hex invitation (prompted if omitted)")
    client.add_argument("--root", type=Path, default=Path.cwd(), help="GunRun folder")
    client.add_argument("--engine-dir", type=Path, help="folder with the co-op engine build")
    client.add_argument("--rom-path", type=Path, help="unpacked game and BIOS folder")
    client.add_argument("--frames", type=int, help="run this many frames without a window for a test")
    client.add_argument("--input", type=Path, help="local P1 button script for --frames")
    for command in (server, client):
        command.add_argument("--port", type=int, default=PORT)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("invalid port")
    if args.action == "serve":
        return serve(args.port, args.delay)
    if (args.input and not args.frames) or (args.frames is not None and args.frames <= 0):
        parser.error("tests need --frames with a positive count")
    code = bytes.fromhex(args.code or input("Enter the invitation code > ").strip())
    if len(code) != 8:
        parser.error("expected a 16-digit hex code")
    name = args.game + (".exe" if os.name == "nt" else "")
    engine = ((args.engine_dir or args.root / "engine") / name).resolve(strict=True)
    folder = args.rom_path or game_files(args.root, args.game)
    extra = ["--headless", "--frames", str(args.frames)] if args.frames else []
    if args.input:
        extra.extend(["--input", str(args.input.resolve(strict=True))])
    return play(engine, folder, args.seat, code, args.port, extra)


if __name__ == "__main__":
    try:
        print(f"Session ended after {main()} frames.")
    except (OSError, ValueError, StopGame, subprocess.TimeoutExpired) as error:
        sys.exit(f"Co-op stopped. {error}")
    except EOFError:
        sys.exit("Missing invitation code.")
    except KeyboardInterrupt:
        sys.exit("Co-op cancelled.")
