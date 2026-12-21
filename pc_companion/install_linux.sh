#!/usr/bin/env bash
# Installs deskclock_pc.py for the current user on Linux (Ubuntu): own Python environment + a systemd user service
# that starts at login and restarts itself.     ./install_linux.sh        install / update
#                                               ./install_linux.sh --uninstall
set -e
DIR="$HOME/.local/share/deskclock-pc"
UNIT="$HOME/.config/systemd/user/deskclock-pc.service"
HERE="$(cd "$(dirname "$0")" && pwd)"

if [ "$1" = "--uninstall" ]; then
    systemctl --user disable --now deskclock-pc.service 2>/dev/null || true
    rm -f "$UNIT"; rm -rf "$DIR"
    systemctl --user daemon-reload
    echo "Removed."; exit 0
fi

mkdir -p "$DIR" "$(dirname "$UNIT")"
cp "$HERE/deskclock_pc.py" "$HERE/requirements.txt" "$DIR/"
if ! python3 -m venv "$DIR/venv" 2>/dev/null; then
    echo "Python's venv module is missing:  sudo apt install python3-venv   (then run this again)"; exit 1
fi
"$DIR/venv/bin/pip" install --quiet --upgrade pip
"$DIR/venv/bin/pip" install --quiet -r "$DIR/requirements.txt"

cat > "$UNIT" <<UNIT
[Unit]
Description=DeskClock PC link (sends this computer's data to the clock over USB)

[Service]
ExecStart=$DIR/venv/bin/python $DIR/deskclock_pc.py
Restart=always
RestartSec=3

[Install]
WantedBy=default.target
UNIT
systemctl --user daemon-reload
systemctl --user enable --now deskclock-pc.service

echo
echo "Installed. Look at it with:   journalctl --user -u deskclock-pc -f"
if ! id -nG | tr ' ' '\n' | grep -qx dialout; then
    echo
    echo "!! You are not in the 'dialout' group, so the program cannot open the clock's USB port yet:"
    echo "     sudo usermod -aG dialout \$USER      and then log out and in again"
fi
if systemctl is-active --quiet brltty 2>/dev/null; then
    echo
    echo "!! The 'brltty' service is running: it often grabs CH340 USB-serial chips and the clock's port disappears."
    echo "     sudo systemctl disable --now brltty     (or: sudo apt remove brltty)"
fi
echo
echo "To upload new firmware to the clock (PlatformIO) or open a serial monitor, stop the program first:"
echo "     systemctl --user stop deskclock-pc       ...and later:   systemctl --user start deskclock-pc"
