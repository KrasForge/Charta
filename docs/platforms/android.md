---
type: platform
title: "Android app"
description: "How Doodlebound is built, tested, signed and packaged, and how the Kotlin interface reaches the C++ library."
tags: ["android", "gradle", "release", "jni"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-1a9e5ad496a08575d5455dd0
    resource: repo://android/app/build.gradle.kts
  - id: openwiki-source-74e04f378c2e129db570cbab
    resource: repo://scripts/android-demo-package.sh
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Android app

Doodlebound needs Android 10 (API 29) and OpenGL ES 3.0. It runs offline and without an account.

## Build

JDK 17, Android SDK 36 with build tools 35.0.0, NDK 28.2.13676358 and CMake 3.22.1; set `ANDROID_HOME`.

```sh
cd android
./gradlew --no-daemon :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n com.ikore.doodlebound/.MainActivity
```

## Structure

| Part | Files |
| --- | --- |
| screens, camera, picture picker, saved levels, sharing | the Kotlin files in `android/app/src/main/java` |
| calls into C++ | `NativeBridge.kt` and `NativeBridge.cpp` |
| drawing and game loop | `cpp/render/MobileRenderer.cpp`, which uses the headers in `src/` |

After a photo is converted, the user reviews and corrects the marks before playing. That step is part of the design,
because the recognition works by colour and makes mistakes.

## Release

A release build needs `DOODLEBOUND_KEYSTORE`, `DOODLEBOUND_KEY_ALIAS`, `DOODLEBOUND_STORE_PASSWORD` and
`DOODLEBOUND_KEY_PASSWORD`. Without them Gradle stops; it never makes an unsigned release. Raise
`DOODLEBOUND_VERSION_CODE` for each release and keep the same key, or phones refuse the update.

`scripts/android-demo-package.sh` builds the package for testers from a clean commit: the APK, the libraries with debug
symbols, the [guide for testers](../../android/HANDOFF.md), the licences, the sheet to print, and checksums. It does not
overwrite an existing package. The `signed-demo` job of `android-demo.yml` does the same with secrets of the repository.

## Budgets

| Measure | Target on the reference phone |
| --- | --- |
| frame time | 95 percent of frames within 33.3 ms; aim for 60 per second |
| memory (PSS) | at most 350 MB, and less than 20 MB growth after repeated use |
| APK | at most 150 MB |

These are goals, not measured results.

## Scripts for a device

| Script | Use |
| --- | --- |
| `android-demo-verify-apk.sh` | signature, 16 KB alignment, both processor types |
| `android-demo-emulator-smoke.sh` | start and lifecycle on an emulator; runs in CI |
| `android-demo-profile.sh` | start time, frame times and memory on a phone |
| `android-demo-device-report.sh` | a description of the device for a bug report |

A green emulator says nothing about camera, light or speed on a real phone. The package's `BUILD.txt` therefore says
that acceptance on a device is pending.
