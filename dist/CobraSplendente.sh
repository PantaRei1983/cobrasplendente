#!/bin/sh
# Starts the launcher, whose file some programs unpack without the mark that makes it a program: sh CobraSplendente.sh. RecompLauncher starts this one too
cd "$(dirname "$(readlink -f "$0")")" || exit 1
[ -x CobraSplendente ] || chmod +x CobraSplendente
exec ./CobraSplendente "$@"
