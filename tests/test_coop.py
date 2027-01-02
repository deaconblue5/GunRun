# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the co-op protocol using only Python and loopback connections."""

from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import io
from pathlib import Path
import socket
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import coop


class Board:
    def __init__(self, seat, count):
        lines = [f"COOP1 {n:08x} {seat + n:03x} {n:08x}\n" for n in range(count)]
        self.stdout = io.BytesIO("".join(lines).encode())
        self.stdin = io.BytesIO()

    def wait(self, timeout):
        return 0


class Protocol(unittest.TestCase):
    def setUp(self):
        self.pool = ThreadPoolExecutor(3)
        self.addCleanup(self.pool.shutdown)
        self.stack = ExitStack()
        self.addCleanup(self.stack.close)
        self.listener = self.stack.enter_context(socket.create_server((coop.LOOPBACK, 0)))
        self.code = b"12345678"

    def connect(self):
        peer = socket.create_connection(self.listener.getsockname(), timeout=2)
        return self.stack.enter_context(peer)

    def hello(self, seat, build=b"A" * 32, code=None):
        peer = self.connect()
        peer.sendall(coop.HELLO.pack(b"GRL1", code or self.code, seat, build))
        return peer

    def pair(self, delay=4):
        # Player 2 may arrive first.
        two = self.hello(2)
        one = self.hello(1)
        seats = coop.match(self.listener, self.stack, self.code, delay, wait=2)
        for peer in (one, two):
            self.assertEqual(coop.receive(peer, 1), bytes([delay]))
            coop.configure(peer)
        return one, two, seats

    def pipeline(self, delay, count):
        one, two, seats = self.pair(delay)
        boards = Board(1, count), Board(2, count)
        tasks = [self.pool.submit(coop.drive, board, sock, delay) for board, sock in zip(boards, (one, two))]
        self.assertEqual(coop.relay(seats, delay), count)
        for board, task in zip(boards, tasks):
            self.assertEqual(task.result(timeout=2), count)
            expected = []
            for frame in range(count):
                n = frame - delay
                a, b = (0, 0) if n < 0 else (n + 1, n + 2)
                expected.append(f"{frame:08x} {a:03x} {b:03x}\n")
            self.assertEqual(board.stdin.getvalue(), "".join(expected).encode())

    def test_zero_delay(self):
        self.pipeline(0, 20)

    def test_delayed_inputs(self):
        self.pipeline(4, 40)

    def test_short_session(self):
        self.pipeline(coop.MAX_DELAY, 2)

    def test_rejected_clients_leave_first_seat_intact(self):
        future = self.pool.submit(coop.match, self.listener, self.stack, self.code, 4, 3)
        first = self.hello(1)
        self.assertEqual(self.hello(1).recv(1)[0], coop.OCCUPIED)
        self.assertEqual(self.hello(2, code=b"wrongkey").recv(1)[0], coop.WRONG_CODE)
        second = self.hello(2)
        self.assertEqual(first.recv(1), b"\x04")
        self.assertEqual(second.recv(1), b"\x04")
        future.result(timeout=3)

    def test_build_mismatch_reaches_both_seats(self):
        peers = self.hello(1), self.hello(2, build=b"B" * 32)
        with self.assertRaisesRegex(coop.StopGame, "Different builds"):
            coop.match(self.listener, self.stack, self.code, 4, wait=2)
        for peer in peers:
            self.assertEqual(peer.recv(1)[0], coop.MISMATCH)

    def test_divergence_reaches_both_seats(self):
        one, two, seats = self.pair(0)
        one.sendall(coop.INPUT.pack(0, 1, 123))
        two.sendall(coop.INPUT.pack(0, 2, 456))
        with self.assertRaisesRegex(coop.StopGame, "RAM differs"):
            coop.relay(seats, 0)
        for peer in (one, two):
            with self.assertRaisesRegex(coop.StopGame, "RAM differs"):
                coop.read_pair(peer, 0)

    def test_ended_session(self):
        one, two, seats = self.pair(0)
        one.sendall(coop.INPUT.pack(0, coop.END, 0))
        two.sendall(coop.INPUT.pack(0, 5, 1))
        self.assertEqual(coop.relay(seats, 0), 0)
        self.assertIsNone(coop.read_pair(two, 0))

    def test_early_quit_with_inputs_in_flight(self):
        delay = 6
        one, two, seats = self.pair(delay)
        leaving = self.pool.submit(coop.drive, Board(1, 20), one, delay)
        playing = self.pool.submit(coop.drive, Board(2, 100), two, delay)
        self.assertEqual(coop.relay(seats, delay), 20)
        self.assertEqual(leaving.result(timeout=2), 20)
        self.assertEqual(playing.result(timeout=2), 20 + delay)
        two.shutdown(socket.SHUT_WR)
        self.assertEqual(seats[1].recv(coop.INPUT.size), b"")

    def test_truncated_packet(self):
        one, _, seats = self.pair(0)
        one.sendall(b"\x00")
        one.shutdown(socket.SHUT_WR)
        with self.assertRaisesRegex(coop.StopGame, "closed"):
            coop.relay(seats, 0)

    def test_invalid_frame_or_buttons(self):
        one, two, seats = self.pair(0)
        for frame, buttons in ((1, 0), (0, 0x800)):
            one.sendall(coop.INPUT.pack(frame, buttons, 0))
            two.sendall(coop.INPUT.pack(0, 0, 0))
            with self.assertRaisesRegex(coop.StopGame, "Invalid input"):
                coop.relay(seats, 0)

    def test_idle_peer(self):
        one, _, seats = self.pair(0)
        one.sendall(coop.INPUT.pack(0, 1, 0))
        seats[1].settimeout(0.05)
        with self.assertRaises(socket.timeout):
            coop.relay(seats, 0)


if __name__ == "__main__":
    unittest.main()
