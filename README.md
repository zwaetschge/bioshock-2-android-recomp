# BioShock 2 Remastered — Android Static Recompilation & Lazy-JIT Port

> **Deutsche Version:** [README.de.md](README.de.md)

An unofficial, 100% clean-room Android (`arm64-v8a`) recompilation and compatibility layer for the Windows PC (Win32, Direct3D 11) version of **BioShock 2 Remastered**.

**No copyrighted game files, binaries, assets, or lifted game code are included in this repository.** You must supply your own legally owned Windows PC copy of *BioShock 2 Remastered*.

---

## Dual-Mode Architecture (Lazy-JIT + Self-Build AOT)

| Mode | How to get it | Best for | Clean-room? |
|---|---|---|---|
| **Prebuilt Lazy-JIT APK** (`BioShock2-Android-*-lazy.apk`) | Download from Releases or build with `./build.sh --lazy` | Quickest install; compiles x86-32 functions to ARM64 on demand via Cranelift and caches them persistently on-device (`jit-cache/`) | **100% clean-room** (`0` lifted symbols, `0` game files) |
| **Self-Build AOT APK** (`BioShock2-Android-*-aot.apk`) | Build locally from your own PC install with `./build.sh "/path/to/BioShock 2 Remastered"` | Maximum CPU performance & lowest frame-time stutter; precompiles all 5 Win32 PE modules (`Bioshock2HD.exe`, `bink2w32.dll`, `fmodex.dll`, `fmod_event.dll`, `fmod_event_net.dll`) to native ARM64 (`167,394` functions in ~6.3 s via `bs2-aot`) with automatic Lazy-JIT fallback for any indirect/unlisted target | Built locally by you (never redistribute) |

---

## Key Features

- **Graphics (Direct3D 11 + DXGI 1.2 → Vulkan)**: Custom 32-bit guest COM bridge (`IDXGIFactory2::CreateSwapChainForHwnd`, `IDXGISwapChain1`, `ID3D11Device`) over DXVK Native 1.9.2b (`d3d11.floatControls = False`, `d3d11.invariantPosition = True`, persistent `DXVK_STATE_CACHE_PATH`, 3D texture staging support, hardware-caps D3D9 probe).
- **Dynamic Display & Aspect Ratios (4:3 / 16:10 / 31:27 / 16:9 / Ultrawide)**:
  - Never hardcodes 16:9 — dynamically scales `Native / 1080p / 900p / 720p / 540p` to the active aspect ratio (`Auto (Device) | 4:3 | 16:10 | 16:9 | Stretch`) with full 4:3, 3:2, 16:10, and 16:9 mode enumeration in DXGI/D3D9/Win32.
  - Distortion-free centered letterbox/pillarbox (`Gravity.CENTER` over black backdrop) whenever display and chosen aspect differ (unless `Stretch`), with 1:1 touch coordinate mapping inside the active game viewport.
- **On-Demand Vulkan Drivers (No Bundled Turnip)**:
  - No Mesa Turnip binary is bundled inside `jniLibs/`.
  - **Qualcomm Adreno 6xx/7xx/8xx**: 1-tap downloader/updater inside the launcher fetches the latest `DD-Turnip-Emu` (`.sha256`-verified) from [Droid-Deck/Drivers](https://github.com/Droid-Deck/Drivers).
  - **Custom Vulkan Driver**: Import any Adrenotools `.zip` (`meta.json` + `.so`) or raw `.so` via Android SAF.
  - **Mali / Immortalis / Xclipse**: Automatically stay on the System Vulkan driver.
  - **Safety**: SELinux-safe Vulkan pre-flight probe, `PT_LOAD` page-size check (`4 KiB` vs `16 KiB` kernels), and `.vk_boot_pending` crash-guard automatic fallback to System.
- **Audio**: Native FMOD Ex (`fmodex.dll` / `fmod_event.dll`) and Bink 2 (`bink2w32.dll`) audio routed through our DirectSound 8 mixer over native Android AAudio (`48 kHz` stereo, underrun-safe).
- **Controls & Gyro Aiming**:
  - Full USB/Bluetooth gamepad support (XInput) + touch overlay (auto-hides when a physical controller is active, passes menu taps through, phantom-gamepad filter).
  - **Built-in Gyro Aiming** (`Sensor.TYPE_GYROSCOPE`): Off by default; configurable in the launcher (`Off`, `While Aiming (L2/LT)`, `Always On`), sensitivity (`0.5×`–`2.0×`), and Y-axis invert; orientation-aware (`ROTATION_90`/`ROTATION_270`) with clean `onPause()` unregister.
- **Bilingual Launcher (EN + DE)**: Automatically follows the Android system language (English / Deutsch) with manual override.
- **3-Path Game Import & Accessible Saves**:
  - Import via Android SAF Folder picker, ZIP/ZIP64 picker, or automatic external/SD-card storage selection (`getExternalFilesDirs`).
  - Validates required BioShock 2 Remastered files (`Build/Final/Bioshock2HD.exe`, `ContentBaked/pc`, `ShaderCache/ShaderCache.pcs11`, plus bundled FMOD/Bink2 DLLs).
  - Saves stored in `Android/media/ch.plum.bioshock2recomp/saves/` (with `.nomedia`) so users can easily back up or transfer saves.
- **Diagnostics & Lifecycle**:
  - 1-tap **Copy Log** and **Export Log for GitHub** (SAF `.txt`) with prepended diagnostic header (device, GPU, active Vulkan driver & Mesa/API version, resolution, preset, APK/JIT version).
  - Clean process restart on quit or Recents swipe (`GameTaskService`) without requiring Force Stop.
- **Android 15+ Ready**: `arm64-v8a`, `minSdk 29`, `targetSdk 35`, `16 KiB` ELF & APK zipalign (`zipalign -c -P 16 4`), `android:extractNativeLibs="false"`, APK Signature Scheme v2+v3 (`--v4-signing-enabled false`).

---

## Quick Start (Prebuilt Lazy-JIT APK)

1. Install `BioShock2-Android-0.1.1-lazy.apk` on an `arm64-v8a` Android 10+ device.
2. Open the launcher and import your PC *BioShock 2 Remastered* folder (containing `Build/Final/Bioshock2HD.exe`, `ContentBaked/`, and `ShaderCache/`) via **Choose folder** or **Choose ZIP**.
3. *(Optional, Qualcomm Adreno 6xx/7xx/8xx)* Open **Settings → Vulkan Driver → Download DD-Turnip** for improved DXVK compatibility.
4. Tap **Play**.

---

## Building from Source (Docker / Reproducible)

### 1. Clean-Room Lazy-JIT APK (no game files required)

```bash
./build.sh --lazy
# Output: out/BioShock2-Android-0.1.1-lazy.apk + out/SHA256SUMS.txt
```

### 2. Self-Build AOT APK (maximum CPU performance)

Point `./build.sh` at your legally owned *BioShock 2 Remastered* PC directory (read-only):

```bash
./build.sh "/path/to/BioShock 2 Remastered"
# Compiles all 5 Win32 modules to ARM64 via bs2-aot and links them into:
#   out/BioShock2-Android-0.1.1-aot.apk + out/SHA256SUMS.txt
```

The AOT bundle is compiled offline from your local game executables and remains strictly on your machine. Any unreached/indirect guest target automatically falls back to the built-in Cranelift Lazy JIT.

---

## Current Verification Status

See [port/RECOMP_STATUS.md](port/RECOMP_STATUS.md) for the detailed breakdown of host verification (Lavapipe + Xvfb), offline AOT compiler metrics, packaging/ISA/clean-tree gates, and real Android hardware test status.

## Legal

See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
