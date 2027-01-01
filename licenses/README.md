# Licenses

XReader itself, including its icon, flags and screenshots, is under the MIT license (the `LICENSE` file). It uses the components below, which keep their own licenses.

| Component | Files | License | Text |
|---|---|---|---|
| Qt 6.12.1, © The Qt Company Ltd. and other contributors | `Qt6*.dll`, `platforms/`, `styles/`, `imageformats/`, `translations/` | LGPL-3.0 | `LGPL-3.0.txt`, `GPL-3.0.txt` |
| Third-party code inside Qt | the same files | various permissive licenses | `Qt-third-party.txt` |
| Microsoft WebView2 SDK 1.0.4402.50, © Microsoft Corporation | `WebView2Loader.dll`, `WebView2.h` | BSD-style | `webview2/` in the built program, `third_party/webview2/` in the source code |
| GCC runtime libraries (MinGW 15.1.0), © Free Software Foundation, Inc. | `libgcc_s_seh-1.dll`, `libstdc++-6.dll` | GPL-3.0 with the GCC Runtime Library Exception 3.1 | `GPL-3.0.txt`, `GCC-exception-3.1.txt` |
| winpthreads, © mingw-w64 project | `libwinpthread-1.dll` | MIT and BSD-3-Clause | `winpthreads.txt` |
| mingw-w64 runtime | linked into the executables | various permissive licenses | `mingw-w64-runtime.txt` |

Only the WebView2 files are kept in the source repository. The rest is added when the portable version is built.

## Qt

XReader uses unmodified Qt libraries under the GNU Lesser General Public License version 3 and links to them dynamically: you may replace the Qt DLLs with your own compatible build. Reverse engineering for debugging such modifications is permitted.

- Source code of Qt 6.12.1: https://download.qt.io/archive/qt/6.12/6.12.1/
- Source code of GCC 15.1.0: https://gcc.gnu.org/releases.html
- Source code of mingw-w64: https://www.mingw-w64.org/

## Not included

The Microsoft Edge WebView2 Runtime is a part of Windows or is installed separately, under the terms of Microsoft.
