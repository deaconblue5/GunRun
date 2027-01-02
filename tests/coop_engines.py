# SPDX-License-Identifier: GPL-3.0-only
"""Compare two network peers with one offline game playing both sets of buttons."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import coop

FRAMES = 2400
SHOTS = (600, 1080, 1460, 1840, 2399)


def buttons(player):
    offset = 14 * (player - 1)
    yield 300 + offset, 305 + offset, "coin"
    for frame in (325, 380, 485, 660, 880, 1080, 1280, 1480):
        yield frame + offset, frame + offset + 6, "start"
    yield 595 + offset, 2110, "right"
    for frame in range(480 + offset, FRAMES, 17 + player):
        yield frame, frame + 5, "a"
    for frame in (775, 1170, 1690, 1880, 2120):
        yield frame + 4 * offset, frame + 9 + 4 * offset, "b"


def arguments(home, label, players, delay=0):
    script = home / (label + ".txt")
    with script.open("w", encoding="ascii") as out:
        for player in players:
            for start, end, name in buttons(player):
                if player == 2 and len(players) == 2:
                    name = name + "2" if name in ("coin", "start") else "p2" + name
                print(f"{start + delay}-{end + delay} {name}", file=out)
    args = ["--headless", "--frames", str(FRAMES), "--input", str(script)]
    for frame in SHOTS:
        args.extend(["--screenshot", f"{frame}:{home / label}-{frame}.png"])
    return args


def compare(home, engine, folder, delay):
    code = secrets.token_bytes(8)
    with socket.create_server((coop.LOOPBACK, 0)) as listener, ThreadPoolExecutor(2) as pool, ExitStack() as stack:
        port = listener.getsockname()[1]
        peers = [pool.submit(coop.play, engine, folder, seat, code, port, arguments(home, f"p{seat}", [seat]))
                 for seat in (1, 2)]
        linked = coop.relay(coop.match(listener, stack, code, delay, wait=15), delay)
        counts = [peer.result(timeout=15) for peer in peers]
        if linked != FRAMES or counts != [FRAMES, FRAMES]:
            raise RuntimeError(f"Early exit at {linked}, clients {counts}")
    for label, players in (("local", [1, 2]), ("solo", [1])):
        work = home / label
        work.mkdir()
        coop.fingerprint(engine, folder, work)
        args = arguments(home, label, players, delay)
        subprocess.run([engine, "--rom-path", "roms", *args], cwd=work, env=coop.environment(work),
                       check=True, timeout=90)
    changed = 0
    for frame in SHOTS:
        one, two, local, solo = [(home / f"{label}-{frame}.png").read_bytes()
                                 for label in ("p1", "p2", "local", "solo")]
        if not one or one != two or one != local:
            raise RuntimeError(f"Different images at frame {frame}")
        changed += one != solo
    if changed == 0:
        raise RuntimeError("Player 2 did not affect any of the sampled images")
    print(f"{engine.stem} passed {FRAMES} frames. Both peers matched local co-op at {len(SHOTS)} samples.")
    print(f"Player 2 affected {changed} samples.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("roms", type=Path)
    parser.add_argument("--delay", type=int, choices=range(coop.MAX_DELAY + 1), default=4)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        compare(Path(work), options.engine.resolve(strict=True), options.roms.resolve(strict=True), options.delay)
