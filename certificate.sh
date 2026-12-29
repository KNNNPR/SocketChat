#!/bin/bash
set -euo pipefail
umask 077
dir=${1:-data}
mkdir -p "$dir"
cd "$dir"
if [[ -f server.crt && -f server.key ]]; then exit 0; fi
if [[ -e server.crt || -e server.key ]]; then
    echo "Missing part of the certificate pair. Restore it or use a new directory." >&2
    exit 1
fi
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc \
    -keyout server.key -out server.crt -days 365 -subj '/CN=socketchat.local' \
    -addext 'subjectAltName=DNS:socketchat.local'
echo "Created TLS certificate in $PWD"
