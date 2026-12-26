#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODE=""
ACTION="install"
TARGET_USER=""

usage() {
    cat <<'EOF'
Install or remove the Woodyshot systemd service.

Usage:
  install-systemd.sh --user [--uninstall]
  sudo install-systemd.sh --system <desktop-user> [--uninstall]

Options:
  --user          Install a user service under ~/.config/systemd/user
  --system USER   Install the system template and enable it for USER
  --uninstall     Stop, disable and remove the installed unit
  -h, --help      Show this help

The user service starts with the graphical session. The system service runs
as the named desktop user and expects woodyshot in /usr/local/bin or /usr/bin.
Override DISPLAY or other environment variables in /etc/default/woodyshot.
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --user)
            MODE="user"
            ;;
        --system)
            MODE="system"
            if [[ $# -lt 2 || "$2" == -* ]]; then
                echo "error: --system needs a desktop username" >&2
                usage >&2
                exit 2
            fi
            TARGET_USER="$2"
            shift
            ;;
        --uninstall)
            ACTION="uninstall"
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
    shift
done

if [[ -z "$MODE" ]]; then
    echo "error: specify --user or --system <desktop-user>" >&2
    usage >&2
    exit 2
fi

if [[ "$MODE" == "user" ]]; then
    if [[ -n "$TARGET_USER" ]]; then
        echo "error: --user does not take a username" >&2
        exit 2
    fi

    unit_dir="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
    unit_file="$unit_dir/woodyshot.service"

    if [[ "$ACTION" == "uninstall" ]]; then
        systemctl --user disable --now woodyshot.service || true
        rm -f "$unit_file"
        systemctl --user daemon-reload || true
        echo "Removed $unit_file"
        exit 0
    fi

    install -Dm644 "$ROOT/packaging/systemd/user/woodyshot.service" "$unit_file"
    systemctl --user daemon-reload
    systemctl --user enable --now woodyshot.service
    echo "Installed and started $unit_file"
    exit 0
fi

if [[ $EUID -ne 0 ]]; then
    echo "error: --system must be run as root (for example with sudo)" >&2
    exit 1
fi

if [[ -z "$TARGET_USER" || "$TARGET_USER" == "root" ]]; then
    echo "error: --system needs the desktop username, not root" >&2
    exit 2
fi

if ! id "$TARGET_USER" >/dev/null 2>&1; then
    echo "error: user does not exist: $TARGET_USER" >&2
    exit 2
fi

unit_file="/etc/systemd/system/woodyshot@.service"
instance="woodyshot@${TARGET_USER}.service"

if [[ "$ACTION" == "uninstall" ]]; then
    systemctl disable --now "$instance" || true
    rm -f "$unit_file"
    systemctl daemon-reload
    echo "Removed $unit_file and disabled $instance"
    exit 0
fi

install -Dm644 "$ROOT/packaging/systemd/system/woodyshot@.service" "$unit_file"
systemctl daemon-reload
systemctl enable --now "$instance"
echo "Installed $unit_file and started $instance"
