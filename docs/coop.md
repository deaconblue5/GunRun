# Two-player co-op prototype

This is a desktop experiment for Metal Slug 1, 2 and X. Each player runs the game locally. A Python relay pairs their
inputs in frame order. Four frames of input delay are the default. A late packet stalls both games. There is no
rollback, prediction, reconnect or matchmaking.

## Before playing

Use Python 3.9 or later with the standard library. Each player needs their own copy of the same game and BIOS, and
the same co-op engine build. Follow [Building the games](BUILDING.md#metal-slug-1-to-5-and-x) using `1`, `2` or `x`.
The engine is the game executable built by `games12/build.py`. Leave the normal launcher and installed engines alone.

Start the game once in the regular launcher to unpack the local files. Run the commands below from the source tree.
Replace `GUNRUN` with your installed GunRun folder and `BUILD` with the folder with the new game executable
and its libraries. If the launcher uses a different data location, pass `--rom-path FOLDER` in place of `--root GUNRUN`.
Use its unpacked `files/mslug2` folder with the BIOS files alongside the game files.

## One session

Run the relay in one terminal. It prints a single-use invitation and waits up to three minutes.

```sh
python tools/coop.py serve
```

Both players can test on the same computer. Open two more terminals. Each player runs their own command and enters
the invitation when prompted. For 1 or X, replace `mslug2` on both machines with `mslug` or `mslugx`.

```sh
python tools/coop.py play 1 mslug2 --root GUNRUN --engine-dir BUILD
python tools/coop.py play 2 mslug2 --root GUNRUN --engine-dir BUILD
```

Both use the **first controller** on their own computer. On the keyboard, use **1** to start, the arrows to move,
**Z** to shoot, **X** to jump and **C** to throw a grenade. The relay assigns the second player's controls to port 2.
The test uses the arcade machine, free play, optimized speed, 4:3 and a temporary player folder. Personal settings
and saves are separate. The pause menu and save shortcuts are disabled. **Esc** or closing the window ends the session
for both players. Start a new relay for another game.

## Two computers

The relay listens only on `127.0.0.1`. For a private test over the internet, run just `coop.py` with Python on a host
both players can already access through SSH. Use `python3 coop.py serve` there. No game files are needed on the host.

Each remote player opens a local forward to that host and keeps it running during play. Use your own authorized SSH
login in place of `user@host`. A player on the relay machine can skip the forward.

```sh
ssh -N -L 127.0.0.1:34821:127.0.0.1:34821 user@host
```

Run the same player commands on the two PCs. Only SSH needs to be reachable. Keep the game port private. The invitation
pairs the seats, and the SSH tunnels provide transport protection. For a slower connection, try `serve --delay 6`.
The range is 0 to 12 frames. A stalled connection times out after 15 seconds during play.

## What travels

The peers send their seat, invitation, protocol version and a combined SHA-256 digest of the engine and required local
files. A mismatch stops the session before launch. After that, each engine writes one P1 button mask and a check of
64 KiB of work RAM to its local pipe per frame. Each client sends a 10-byte record to the relay. The relay checks
the frame numbers, input ranges and RAM checks and returns the same 8-byte pair to both players. Input from frame
`n` applies on frame `n + delay`, with neutral input during startup.

No ROMs, images, audio, saves or memory contents are sent. A RAM mismatch stops the session. The check only covers
work RAM and cannot detect every kind of divergence. Use trusted peers.

## Checks

Run the protocol tests without any game files. The second command uses your own engine and unpacked files. It runs two
local network peers for 2,400 frames and compares five samples from each with an offline two-player run using the same
delayed buttons. A separate one-player run checks that player 2 actually affected the result.

```sh
python tests/test_coop.py
python tests/coop_engines.py BUILD/mslug2.exe FOLDER
```

For a custom scripted test, give each local `play` command `--frames 1200 --input buttons.txt`. Use the engine's
ordinary P1 button script on both clients. For example, `325-331 start` holds Start for seven frames. Each client
reads its own file locally. Debug commands are disabled.
