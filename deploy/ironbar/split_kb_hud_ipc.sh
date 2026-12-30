#!/usr/bin/env bash
# Send a command to the running split-keyboard-hud instance over its
# QLocalServer socket. Usage: split_kb_hud_ipc.sh <cmd> [args...]
# e.g. split_kb_hud_ipc.sh theme rgb | opacity 70 | scale 24 | regen
python3 - "$@" <<'PY'
import socket, sys
msg = " ".join(sys.argv[1:]) + "\n"
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(2)
s.connect("/tmp/split-keyboard-hud")
s.sendall(msg.encode())
s.close()
PY
