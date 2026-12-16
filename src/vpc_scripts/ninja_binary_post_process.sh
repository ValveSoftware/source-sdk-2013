#!/bin/bash

set -euo pipefail

SCRIPT_PATH="$(dirname "$(realpath "$0")")"
SRC_ROOT="$(realpath "$SCRIPT_PATH/..")"
VERBOSE=0
BINARY=""

TOOLCHAIN_PREFIX=""

export STRIP="${STRIP:-"${TOOLCHAIN_PREFIX}strip"}"
export OBJCOPY="${OBJCOPY:-"${TOOLCHAIN_PREFIX}objcopy"}"
export GEN_SYM="${GEN_SYM:-"$SRC_ROOT/devtools/gendbg.sh"}"

DO_STRIP=0
DO_GEN_DBG=0

function verbose()
{
	if [ "$VERBOSE" != "1" ]; then
		return
	fi

	echo "$@"
}

function info()
{
	echo "$@"
}

function error()
{
	echo "ERROR:" "$@" >&2
	exit 1
}

function print_usage()
{
    cat <<EOF
Usage: $0 --binary <path> [options] [operations]

Examples:
    $0 --strip --binary <path>

Options:
    -b|--binary         Which target to process
    -h|--help           Print this help text
    -v|--verbose        Verbose output

Operations:
    --strip             Strip symbols from binary
    --gen-dbg           Strip symbols from binary
EOF
}

while [[ $# -gt 0 ]]; do
	case $1 in
		-b|--binary) BINARY="$(realpath "$2")"; shift; shift;;
		-v|--verbose) VERBOSE=1; shift ;;
		-h|--help) print_usage; exit 0;;

		--strip) DO_STRIP=1; shift;;
		--gen-dbg) DO_GEN_DBG=1; shift;;

		*) error "Unknown option $1" ;;
	esac
done

if [ "$DO_GEN_DBG" == "1" ]; then
	"$GEN_SYM" "$BINARY"
fi

if [ "$DO_STRIP" == "1" ]; then
	"$STRIP" ${STRIP_FLAGS--x -S} "$BINARY"
fi

# Ensure the .dbg binary is newer than the stripped file
# Otherwise it will cause a rebuild
if [ "$DO_GEN_DBG" == "1" ]; then
	touch "$BINARY.dbg"
fi