#!/usr/bin/env bash
set -euo pipefail
APP="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
BUILD="$APP/build_dual"
MODE="${1:-build}"
WORKSPACE_OPT="${2:-}"
usage() {
  echo "Usage: bash $APP/run.sh [build|flash] [NCS workspace path]"
}
if [[ "$MODE" != build && "$MODE" != flash ]]; then usage; exit 2; fi
if ! command -v west >/dev/null; then
  echo "west bulunamadi. nRF Connect SDK v3.4.1 terminalini acip yeniden calistir." >&2
  exit 1
fi
if [[ -n "$WORKSPACE_OPT" ]]; then
  cd -- "$WORKSPACE_OPT"
elif ! west topdir >/dev/null 2>&1; then
  if [[ -n "${ZEPHYR_BASE:-}" && -d "$ZEPHYR_BASE" ]]; then
    cd -- "$ZEPHYR_BASE"
  fi
fi
if ! ROOT="$(west topdir 2>/dev/null)"; then
  echo "SDK West workspace bulunamadi." >&2
  echo "SDK workspace icinden calistir veya ikinci arguman olarak gercek SDK yolunu ver." >&2
  usage >&2
  exit 1
fi
cd -- "$ROOT"
echo "West workspace: $ROOT"
echo "Application: $APP"
echo "Build directory: $BUILD"
if [[ "$MODE" == build ]]; then
  west build -b nrf52840dk/nrf52840 -s "$APP" -d "$BUILD" -p always
  echo "BUILD PASS. Flash henuz yapilmadi."
  exit 0
fi
if [[ ! -f "$BUILD/CMakeCache.txt" ]]; then
  echo "Once build islemini calistir." >&2
  exit 1
fi
echo "DK shield'dan ayrilmis olmali; J202-P21 kablosu ve elektrodlara baglanti olmamali."
echo "Yalnizca DK programlama USB kablosu takili olmali."
echo "SW8 ON, SW9 VDD, SW10 OFF, SW6 DEFAULT."
if command -v nrfutil >/dev/null; then
  nrfutil device list || { echo "nrfutil aygit listelemesi basarisiz; flash iptal." >&2; exit 1; }
else
  echo "nrfutil bulunamadi; programlama ayarini SDK terminalinden dogrula." >&2
  exit 1
fi
read -r -p "Hedef DK'nin guncel seri numarasi (nrfutil listesinden): " SERIAL
[[ "$SERIAL" =~ ^[0-9]+$ ]] || { echo "Gecersiz seri numarasi." >&2; exit 1; }
read -r -p "Yukaridaki guvenli fiziksel kosullari dogruluyorsan FLASH yaz: " ANSWER
[[ "$ANSWER" == FLASH ]] || { echo "Flash iptal edildi."; exit 1; }
west flash -d "$BUILD" --dev-id "$SERIAL"
echo "Flash tamamlandi. USB'yi cikar, tum gucler kapaliyken shield'i yeniden bagla, sonra batarya ile BLE'yi tara."
