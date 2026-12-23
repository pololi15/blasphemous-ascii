#!/bin/bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
base="$PWD"
movie="$base/blasphemous_ascii_loop.mp4"
if [[ ! -r "$movie" ]]; then
    printf 'No se encontró el vídeo: %s\n' "$movie" >&2
    exit 1
fi
cd .blasphemous
if [[ ! -x ./player || player.c -nt ./player || layer.xml -nt ./player ]]; then
    tmp=$(mktemp -d)
    trap 'rm -f "$tmp"/{layer,viewporter,xdg}.{c,h} && rmdir "$tmp"' EXIT
    protocols=$(pkg-config --variable=pkgdatadir wayland-protocols)
    for protocol in layer viewporter; do
        xml="layer.xml"
        if [[ "$protocol" == viewporter ]]; then
            xml="$protocols/stable/viewporter/viewporter.xml"
        fi
        wayland-scanner client-header "$xml" "$tmp/$protocol.h"
        wayland-scanner private-code "$xml" "$tmp/$protocol.c"
    done
    wayland-scanner private-code "$protocols/stable/xdg-shell/xdg-shell.xml" "$tmp/xdg.c"
    gcc -O3 -march=native -Wall -I"$tmp" player.c "$tmp"/*.c -o player $(pkg-config --cflags --libs wayland-client libavformat libavcodec libavutil libswscale liblz4) -lm
fi
if [[ "${1:-}" == --test ]]; then
    ./player "$movie" --test
    exit
fi
if [[ "${1:-}" == --foreground ]]; then
    ./player "$movie"
    exit
fi
: "${WAYLAND_DISPLAY:?Ejecuta este script desde una sesión de Hyprland o Wayland compatible.}"
if systemctl --user is-active --quiet blasphemous-ascii.service; then
    systemctl --user restart blasphemous-ascii.service
else
    systemd-run --user --collect --unit=blasphemous-ascii --property=PartOf=graphical-session.target \
        --setenv="WAYLAND_DISPLAY=$WAYLAND_DISPLAY" "$PWD/player" "$movie"
fi
