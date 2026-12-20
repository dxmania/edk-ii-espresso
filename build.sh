#!/usr/bin/env bash
{
set -eo pipefail

TARGET=DEBUG
TOOLCHAIN=GCC
CLEAN=0
JOBS=$(nproc 2>/dev/null || echo 4)
BUILD_WORKSPACE="${ESPRESSO_WORKSPACE:-}"
BUILD_DEFINES=()

usage() {
  cat <<'USAGE'
Build EspressoPkg and package it as an SBoot-loadable boot.img.

  ./build.sh                 DEBUG build with the GCC toolchain
  ./build.sh -b RELEASE      RELEASE build
  ./build.sh -t GCC5         use the older GCC5 toolchain tag
  ./build.sh -j 8            parallel jobs (default: all cores)
  ./build.sh -w ~/espresso   put Build/ and Conf/ in another folder
  ./build.sh --clean         remove this target's build output first
  ./build.sh --screen-log    full debug output, kept on screen through boot with NO display driver
USAGE
  exit "${1:-0}"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    -b|--target)    TARGET="$2"; shift 2 ;;
    -t|--toolchain) TOOLCHAIN="$2"; shift 2 ;;
    -j|--jobs)      JOBS="$2"; shift 2 ;;
    -w|--workspace) BUILD_WORKSPACE="$2"; shift 2 ;;
    --clean)        CLEAN=1; shift ;;
    --screen-log)   BUILD_DEFINES+=(-D SCREEN_LOG=TRUE); shift ;;
    -h|--help)      usage 0 ;;
    *)              echo "Unknown option: $1" >&2; usage 1 ;;
  esac
done

case "$TARGET" in DEBUG|RELEASE) ;; *) echo "Target must be DEBUG or RELEASE" >&2; exit 1 ;; esac
case "$TOOLCHAIN" in GCC|GCC5) ;; *) echo "Toolchain must be GCC or GCC5" >&2; exit 1 ;; esac

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EDK2="$ROOT/Common/edk2"
cd "$ROOT"

: "${GCC_ARM_PREFIX:=arm-linux-gnueabihf-}"
export GCC_ARM_PREFIX
export GCC5_ARM_PREFIX="${GCC5_ARM_PREFIX:-$GCC_ARM_PREFIX}"

missing=()
for tool in "${GCC_ARM_PREFIX}gcc" make gcc g++ python3 git iasl; do
  command -v "$tool" >/dev/null || missing+=("$tool")
done
[[ -f /usr/include/uuid/uuid.h ]] || missing+=("uuid-dev headers")
if [[ ${#missing[@]} -gt 0 ]]; then
  echo "Missing: ${missing[*]}" >&2
  echo "Install: sudo apt install build-essential uuid-dev python3 git gcc-arm-linux-gnueabihf acpica-tools" >&2
  exit 1
fi

EDK2_SUBMODULES=(
  BaseTools/Source/C/BrotliCompress/brotli
  MdeModulePkg/Library/BrotliCustomDecompressLib/brotli
  MdePkg/Library/MipiSysTLib/mipisyst
)

if [[ ! -f "$EDK2/edksetup.sh" ]]; then
  echo "==> Fetching edk2 submodule"
  git submodule update --init --depth 1 Common/edk2
fi
for sub in "${EDK2_SUBMODULES[@]}"; do
  if [[ -z "$(ls -A "$EDK2/$sub" 2>/dev/null)" ]]; then
    echo "==> Fetching edk2/$sub"
    git -C "$EDK2" submodule update --init --depth 1 "$sub"
  fi
done

if [[ -n "$BUILD_WORKSPACE" ]]; then
  mkdir -p "$BUILD_WORKSPACE"
  BUILD_WORKSPACE="$(cd "$BUILD_WORKSPACE" && pwd)"
else
  BUILD_WORKSPACE="$ROOT"
fi
export WORKSPACE="$BUILD_WORKSPACE"
export CONF_PATH="$WORKSPACE/Conf"
mkdir -p "$CONF_PATH"
export PACKAGES_PATH="$EDK2:$ROOT"
export EDK_TOOLS_PATH="$EDK2/BaseTools"
export PYTHON_COMMAND=python3

if [[ ! -x "$EDK_TOOLS_PATH/Source/C/bin/GenFv" ]]; then
  echo "==> Building BaseTools"
  make -C "$EDK_TOOLS_PATH" -j"$JOBS" \
    EXTRA_OPTFLAGS="-Wno-error=discarded-qualifiers"
fi

set +e

source "$EDK2/edksetup.sh" >/dev/null
status=$?
set -e
[[ $status -eq 0 ]] || { echo "edksetup.sh failed ($status)" >&2; exit "$status"; }

OUT="$WORKSPACE/Build/Espresso/${TARGET}_${TOOLCHAIN}"
FINAL="$ROOT/Build/Espresso/${TARGET}_${TOOLCHAIN}"
if [[ $CLEAN -eq 1 ]]; then
  echo "==> Removing $OUT"
  rm -rf "$OUT"
fi

echo "==> Compiling the ACPI tables"
ACPI_DIR="$ROOT/EspressoPkg/Drivers/EspressoAcpiDxe"
for asl in "$ACPI_DIR"/*.asl; do
  iasl -vs -tc -p "${asl%.asl}" "$asl" >/dev/null
  rm -f "${asl%.asl}.aml"
done

echo "==> Building EspressoPkg ($TARGET, $TOOLCHAIN, ${GCC_ARM_PREFIX}gcc)"
(cd "$WORKSPACE" && build -a ARM -t "$TOOLCHAIN" -b "$TARGET" -n "$JOBS" -p EspressoPkg/EspressoPkg.dsc "${BUILD_DEFINES[@]}")

echo "==> Assembling boot.img stub"
"${GCC_ARM_PREFIX}gcc" -c -march=armv7-a -mfpu=vfpv3-d16 \
  -o "$OUT/bootstub.o" "$ROOT/tools/bootstub/stub.S"
"${GCC_ARM_PREFIX}objcopy" -O binary -j .text "$OUT/bootstub.o" "$OUT/bootstub.bin"

echo "==> Packaging boot.img"
python3 "$ROOT/tools/package_bootimg.py" --force --stub "$OUT/bootstub.bin" \
  "$OUT/FV/ESPRESSO_EFI.fd" "$OUT/boot.img"

if [[ "$OUT" != "$FINAL" ]]; then
  mkdir -p "$FINAL/FV"
  cp "$OUT/FV/ESPRESSO_EFI.fd" "$FINAL/FV/"
  cp "$OUT/boot.img" "$FINAL/"
fi

echo "==> Packaging Odin tar (flashes the recovery partition)"
python3 "$ROOT/tools/package_odin.py" \
  "$FINAL/espresso-recovery.tar" "$FINAL/boot.img:recovery.img"

echo
echo "FD:        $FINAL/FV/ESPRESSO_EFI.fd"
echo "boot.img:  $FINAL/boot.img"
echo "Odin tar:  $FINAL/espresso-recovery.tar  (recovery.img)"

exit 0
}
