#!/bin/sh
# Build the Self-Build AOT Android APK for BioShock 2 Remastered (precompiled ARM64 AOT + Lazy-JIT fallback)
# from your own PC copy (folder, ZIP, or Bioshock2HD.exe):
#   tools/build_all.sh <game folder | ZIP | Bioshock2HD.exe>
# Normally run through `./build.sh "/path/to/BioShock 2 Remastered"`.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd); cd "$ROOT"
SRC=${1:?usage: tools/build_all.sh <game folder, ZIP, or Bioshock2HD.exe>}
SDK=${ANDROID_SDK:-/sdk}
NDK="$SDK/ndk/27.3.13750724"
CMAKE="$SDK/cmake/3.31.6/bin/cmake"
NINJA="$SDK/cmake/3.31.6/bin/ninja"
PY=${PY:-python3}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 8)}
step() { echo; echo "=== $(date +%H:%M:%S) $*"; }

step "1/6 locating BioShock 2 Remastered PE32 binaries from $SRC"
mkdir -p work/aot-src work/aot out
BIN_DIR=$("$PY" - "$SRC" "$ROOT/work/aot-src" <<'PYEOF'
import os, shutil, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
want = {
    "bioshock2hd.exe", "bink2w32.dll", "fmodex.dll",
    "fmod_event.dll", "fmod_event_net.dll"
}
found = {}
if os.path.isfile(src) and src.lower().endswith(".exe"):
    parent = os.path.dirname(os.path.abspath(src))
    for f in os.listdir(parent):
        if f.lower() in want:
            found[f.lower()] = os.path.join(parent, f)
    for k, p in found.items():
        shutil.copyfile(p, os.path.join(dst, os.path.basename(p)))
elif os.path.isdir(src):
    for root, _, files in os.walk(src):
        if os.path.relpath(root, src).count(os.sep) > 3:
            continue
        for f in files:
            fl = f.lower()
            if fl in want and fl not in found:
                found[fl] = os.path.join(root, f)
    for k, p in found.items():
        shutil.copyfile(p, os.path.join(dst, os.path.basename(p)))
elif zipfile.is_zipfile(src):
    with zipfile.ZipFile(src) as z:
        for m in z.infolist():
            b = os.path.basename(m.filename.replace("\\", "/")).lower()
            if b in want and b not in found:
                found[b] = m.filename
                with z.open(m) as i, open(os.path.join(dst, os.path.basename(m.filename.replace("\\", "/"))), "wb") as o:
                    shutil.copyfileobj(i, o)
else:
    sys.exit(f"{src}: expected a game folder, ZIP archive, or Bioshock2HD.exe")
if "bioshock2hd.exe" not in found:
    sys.exit(f"Bioshock2HD.exe not found in {src}")
print(dst)
PYEOF
)
ls -lh "$BIN_DIR"

step "2/6 third-party sources & DXVK (Direct3D 11 + DXGI -> Vulkan)"
git config --global --add safe.directory "*" >/dev/null 2>&1 || true
sh tools/fetch_deps.sh
if [ ! -f work/dxvk-source/PINNED_REVISION ] || [ ! -d work/dxvk-source/generated ]; then
  $PY gfx/dxvk/prepare.py third_party/dxvk-native work/dxvk-source
  $PY gfx/dxvk/shaders.py work/dxvk-source
fi

step "3/6 building Cranelift ARM64 runtime library (libacjit.a) & host AOT compiler (bs2-aot)"
export CARGO_HOME="${CARGO_HOME:-$ROOT/work/cargo}"
export CARGO_TARGET_DIR="$ROOT/work/jit-target"
export CC_aarch64_linux_android="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang"
export AR_aarch64_linux_android="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar"
export CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$CC_aarch64_linux_android"
(cd "$ROOT/jit" && cargo build --release --target aarch64-linux-android --lib)
(cd "$ROOT/jit" && cargo build --release --bin bs2-aot)
JIT_LIB="$CARGO_TARGET_DIR/aarch64-linux-android/release/libacjit.a"
AOT_BIN="$CARGO_TARGET_DIR/release/bs2-aot"

step "4/6 AOT cross-compiling PE32 modules -> ARM64 bundle ($JOBS threads)"
AOT_BUNDLE="$ROOT/work/aot/bs2_aot_arm64.bin"
"$AOT_BIN" "$BIN_DIR" "$AOT_BUNDLE" --target aarch64 --jobs "$JOBS"

step "5/6 compiling libbioshock2recomp.so (ARM64 AOT + Lazy-JIT fallback)"
BD="$ROOT/work/build-android-aot"
$CMAKE -S "$ROOT/android/native" -B "$BD" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$NINJA" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-29 \
  -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release \
  -DAC_LAZY_JIT=ON \
  -DAC_JIT_LIB="$JIT_LIB" \
  -DAC_AOT_BUNDLE="$AOT_BUNDLE" \
  -DDXVK_SOURCE="$ROOT/work/dxvk-source"
$NINJA -C "$BD" -j "$JOBS" bioshock2recomp
rm -rf "$ROOT/android/app/src/main/jniLibs/arm64-v8a"
mkdir -p "$ROOT/android/app/src/main/jniLibs/arm64-v8a"
LLVM_BIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
"$LLVM_BIN/llvm-strip" --strip-unneeded \
  -o "$ROOT/android/app/src/main/jniLibs/arm64-v8a/libbioshock2recomp.so" \
  "$BD/libbioshock2recomp.so"
if [ -d "$BD/adrenotools" ]; then
  $NINJA -C "$BD" -j "$JOBS" main_hook file_redirect_hook gsl_alloc_hook hook_impl
  for h in libmain_hook.so libfile_redirect_hook.so libgsl_alloc_hook.so libhook_impl.so; do
    HSRC=$(find "$BD/adrenotools" -name "$h" | head -n1)
    [ -n "$HSRC" ] && "$LLVM_BIN/llvm-strip" --strip-unneeded \
      -o "$ROOT/android/app/src/main/jniLibs/arm64-v8a/$h" "$HSRC"
  done
fi
for so in "$ROOT/android/app/src/main/jniLibs/arm64-v8a/"*.so; do
  "$LLVM_BIN/llvm-readelf" -l "$so" | awk '/LOAD/{if ($NF != "0x4000" && $NF != "0x10000") {print "BAD PT_LOAD align in " FILENAME ": " $0; exit 1}}'
done
ls -lh "$ROOT/android/app/src/main/jniLibs/arm64-v8a/"

step "6/6 APK + v2/v3 signing (16-KiB aligned, v4 off) + SHA-256"
echo "sdk.dir=$SDK" > android/local.properties
export GRADLE_USER_HOME="${GRADLE_USER_HOME:-$ROOT/work/gradle}" ANDROID_USER_HOME="${ANDROID_USER_HOME:-$ROOT/work/android-user}"
rm -rf android/app/build/outputs/apk android/app/build/intermediates/apk android/app/build/intermediates/incremental/packageDebug
(cd android && sh ./gradlew --no-daemon -q assembleDebug)
VER=$(sed -n 's/.*versionName = "\(.*\)".*/\1/p' android/app/build.gradle.kts)
APK="out/BioShock2-Android-$VER-aot.apk"
cp android/app/build/outputs/apk/debug/app-debug.apk "$APK"
KS="$ROOT/work/release.keystore"
if [ ! -f "$KS" ]; then
  keytool -genkeypair -v -keystore "$KS" -storepass bioshock2 -keypass bioshock2 \
    -alias bioshock2 -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=BioShock 2 Remastered Android Port, OU=Community, O=OpenSource, L=Rapture, C=CH" >/dev/null 2>&1
fi
"$SDK/build-tools/35.0.0/zipalign" -f -P 16 4 "$APK" "${APK}.aligned"
mv "${APK}.aligned" "$APK"
"$SDK/build-tools/35.0.0/apksigner" sign \
  --ks "$KS" \
  --ks-pass pass:bioshock2 \
  --ks-key-alias bioshock2 \
  --key-pass pass:bioshock2 \
  --min-sdk-version 24 \
  --v1-signing-enabled false \
  --v2-signing-enabled true \
  --v3-signing-enabled true \
  --v4-signing-enabled false \
  "$APK"
rm -f "${APK}.idsig"
"$SDK/build-tools/35.0.0/zipalign" -c -P 16 4 "$APK"
"$SDK/build-tools/35.0.0/apksigner" verify --min-sdk-version 24 --verbose "$APK" | grep -E "Verified using"
(cd out && sha256sum *.apk > SHA256SUMS.txt)
ls -lh "$APK" out/SHA256SUMS.txt
cat out/SHA256SUMS.txt
