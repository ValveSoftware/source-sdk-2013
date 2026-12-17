#!/bin/bash

for arg in "$@"; do
	case "$arg" in
		--*) ;;
		*) if [ -e "$arg" ]; then chmod -R +w "$arg" || true; fi ;;
	esac
done

exit 0
