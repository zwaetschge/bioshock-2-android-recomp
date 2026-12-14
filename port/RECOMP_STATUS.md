# BioShock 2 Remastered — Android Recompilation Port Status

## Target Binary Summary
- **Title**: BioShock 2 Remastered (Windows PC, Direct3D 11, Steam AppID `409720`)
- **Application ID**: `ch.plum.bioshock2recomp`
- **Main executable**: `Build/Final/Bioshock2HD.exe` (`34.03 MiB`, PE32 x86, unpacked, image base `0x10900000`, size `0x2663000`, entry `0x10945651`, static TLS `525 B` with callback `0x11d3c840`)
- **Bundled lifted Win32 DLLs (4)**:
  - `bink2w32.dll` -> guest base `0x18000000` (`0x5c000`)
  - `fmodex.dll` -> guest base `0x18100000` (`0x17a000`)
  - `fmod_event.dll` -> guest base `0x18300000` (`0x6c000`)
  - `fmod_event_net.dll` -> guest base `0x18400000` (`0xcf000`)
- **Graphics API**: Direct3D 11 (`d3d11.dll`) + DXGI 1.2 (`IDXGIFactory2::CreateSwapChainForHwnd`, `IDXGISwapChain1`, `ID3D11Device::CreateDeferredContext` / `FinishCommandList` / `ExecuteCommandList`) + D3D9 hardware-caps probe (`Direct3DCreate9` / `GetDeviceCaps`) + precompiled DXBC shaders (`ShaderCache/ShaderCache.pcs11`, reflected via clean-room `D3DCOMPILER_43.dll!D3DReflect`)
- **Audio API**: FMOD Ex (`fmodex.dll` / `fmod_event.dll`) + Bink 2 (`bink2w32.dll`) over DirectSound 8 (`DirectSoundEnumerateW` + `DirectSoundCreate8`) -> Android AAudio (`48 kHz` stereo float)
- **Inventory**: [target-inventory.json](target-inventory.json)

---

## Verification Matrix

| Milestone | Status | Details |
|---|---|---|
| Clean-Room Tree Audit (`tools/audit_clean_tree.py`) | **PASS** | `0` findings (`0` game assets, `0` lifted symbols, `0` bundled Turnip, `0` private IPs/paths) |
| Offline ARM64 AOT Compiler (`bs2-aot`) | **PASS** | Compiles all 5 PE32 modules in `~6.3 s`: `167,394 / 181,605` functions (`compile_skip=0`, `panics=0`, `131.1 MiB` ARM64 bundle) |
| Host x86-64 Runtime (`bs2host`, Xvfb + Lavapipe) — Boot & Bink 2 Intros | **PASS** | All 4 Bink 2 intro videos play cleanly at `1280×720` (`~18–19 fps`, DirectSound `peak 0.885`), visually inspected (`2K MARIN`) |
| Host x86-64 Runtime — Scaleform GFx EULA & Main Menu | **PASS** | Art Deco EULA screen, interactive acceptance, Main Menu (`NEW GAME / LOAD GAME / OPTIONS / EXTRAS / QUIT TO WINDOWS`, `Version 1.0.29853`, `26.7 fps`), Select Difficulty (`EASY / MEDIUM / HARD`), and Adonis Luxury Resort loading screen visually verified |
| Host x86-64 Runtime — Live 3D In-Game Rapture & FMOD Audio | **PASS** | Verified in-game 3D first-person rendering (`1280×720`, `46,628/57,600` non-black, Vita-Chamber waking sequence in Adonis Luxury Resort with first-person 3D hand, water refraction, anamorphic specular bloom, dynamic lighting) + live FMOD Ex audio over DirectSound 8 (`mix peak 0.674–0.907`, `ur=0`) |
| Reproducible Self-Build AOT APK (`tools/build_all.sh`) | **PASS** | Verified end-to-end Docker build (`out/BioShock2-Android-0.1.0-aot.apk`, local-only, not distributed) |
| Clean-Room Lazy-JIT APK (`tools/build_lazy_all.sh`) | **PASS** | `out/BioShock2-Android-0.1.0-lazy.apk`, `0` lifted symbols, `0` bundled Turnip, `16 KiB` `PT_LOAD` & zipalign (`-P 16 4`), ARMv8.0-A baseline (`0` LRCPC2 insns), APK Signature Scheme v2+v3 (`v4=false`) |
| Real Physical ARM64 Android Device QA (Gameplay + Controls + Gyro + Audio) | **PENDING** | Not yet tested on physical Android hardware (build and host-verified only; ready for on-device verification) |

---

## Key Port-Specific Fixes Implemented
1. **D3D9 Hardware T&L Probe (`runtime/src/bsi_shims.c`)**: Complete 304-byte `D3DCAPS9` layout (`DevCaps` at `+0x1C` with `D3DDEVCAPS_HWTRANSFORMANDLIGHT | HWRASTERIZATION | PUREDEVICE`, SM 3.0 versions, `8192×8192` max textures) to pass `Bioshock2HD.exe`'s startup GPU probe cleanly.
2. **DXGI 1.2 & D3D11 Deferred Contexts (`gfx/d3d11/d3d11_bridge.cpp`)**: Implemented `IDXGIDevice::GetParent`, `IDXGIFactory2::CreateSwapChainForHwnd`, `IDXGISwapChain1` (`Present1`, `GetDesc1`, `GetFullscreenDesc`), and `ID3D11Device::CreateDeferredContext` / `FinishCommandList` / `ExecuteCommandList` / `ID3D11CommandList`.
3. **Clean-Room DXBC Shader Reflection (`runtime/src/d3d_reflect.c`)**: Full `D3DCOMPILER_43.dll!D3DReflect` parser for `RDEF` (reading actual `RD11` header strides `cb=24, bind=32, var=40`), `ISGN`/`ISG1`, `OSGN`/`OSG5`/`OSG1`, and `PCSG`, exposing `ID3D11ShaderReflection`, `ConstantBuffer`, `Variable`, and `Type` COM objects.
4. **FMOD Ex Audio (`runtime/src/ac_dsound.c` + `jit/src/lower_fp.rs`)**: Added `dsound.dll!DirectSoundEnumerateW` (`#3`) with a concrete device GUID so `fmodex.dll` binds cleanly to our 48 kHz DirectSound 8 -> AAudio mixer, and fixed `Cvtpi2ps`/`Cvtps2pi`/`Cvttps2pi` memory-operand dispatch in Cranelift lowering for FMOD's software DSP resampler.
5. **VS2015+ UCRT & Win32 Coverage (`runtime/src/fc2_msvcrt.c`, `runtime/src/bsi_shims.c`)**: Auto-mirrored CRT table across all 12 `api-ms-win-crt-*-l1-1-0.dll` modules plus UCRT math/stdio/time/convert extras (`fmax`/`fmaxf`/`fmin`/`fminf`/`log2f`/`_j1`, `strtoull`, `mbstowcs`, `_wfopen`, `_fseeki64`), `IMM32`, `SHELL32!SHGetSpecialFolderPathW`, and offline Steamworks AppID `409720`.
