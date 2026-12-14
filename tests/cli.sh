#!/bin/sh
set -eu

program=$1
DISPLAY=
export DISPLAY

check_exit() {
    expected=$1
    message=$2
    shift 2
    status=0
    output=$("$program" "$@" 2>&1) || status=$?
    case "$output" in
        *"$message"*) [ "$status" -eq "$expected" ] && return ;;
    esac
    printf 'Unexpected result for %s (exit %s): %s\n' "$*" "$status" "$output" >&2
    exit 1
}

check_exit 0 'Usage: monhop' --help
check_exit 0 '--titles' --help
check_exit 0 '--version' --help
version_output=$("$program" --version)
if ! printf '%s\n' "$version_output" | grep -Eq '^monhop [0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$'; then
    printf 'Unexpected version output: %s\n' "$version_output" >&2
    exit 1
fi
check_exit 1 'No DISPLAY set' --list
check_exit 1 'No DISPLAY set' --titles
check_exit 1 'No DISPLAY set' --window-ids
check_exit 2 '--list, --titles and --window-ids are mutually exclusive' --titles --window-ids
check_exit 2 '--list, --titles and --window-ids are mutually exclusive' --list --titles
check_exit 1 'No DISPLAY set' DP-1 --window-id 0x123 --dry-run
check_exit 1 'No DISPLAY set' --window-id 4294967295 --dry-run -- next
check_exit 2 'Unknown or ambiguous option' --unknown
check_exit 2 'missing its argument' --title
check_exit 2 'must not be empty' --title ''
check_exit 2 'at most one monitor' DP-1 --dry-run eDP-1
check_exit 2 'at most one monitor' next -- 0
check_exit 2 'mutually exclusive' --title game --window-id 123
check_exit 2 'nonzero 32-bit' --window-id 0
check_exit 2 'nonzero 32-bit' --window-id 0x
check_exit 2 'nonzero 32-bit' --window-id 4294967296
check_exit 2 'between 0 and 60' --wait -1
check_exit 2 'between 0 and 60' --wait 60.1
check_exit 2 'between 0 and 60' --wait nan
check_exit 2 'between 0 and 60' --wait 1second

printf 'CLI tests passed.\n'
