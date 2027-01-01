# XReader

Portable reader for `.txt` books. Windows 10/11 x64 only, runs from a flash drive. Qt 6.12 Widgets, MinGW, CMake; books are rendered by Microsoft Edge WebView2. The interface is in Ukrainian, English and French; code comments and source strings are in English.

## Build and test

Qt lives in `C:\Qt`; its tools are not all on PATH. From Git Bash:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.1/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1510_64/bin/g++.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/mingw_64
cmake --build build/release
ctest --test-dir build/release --output-on-failure
cmake --build build/release --target portable   # dist/XReader, ready to copy to a flash drive
```

The exe, `styles.css`, `container.html` and `WebView2Loader.dll` must be in one folder; the build copies them. `portable` overwrites the templates in `dist` but keeps `settings.json` and images.

If a test run prints nothing, run `tst_core.exe -o out.txt,txt` and read the file.

## Layout

- `src/settings.*` – profiles, current book, library with reading positions (`settings.json`)
- `src/backgroundstore.*` – copies of background images in `resources/` next to the exe
- `src/textparser.*` – encoding detection, tag stripping, text to HTML
- `src/pagebuilder.*` – profile values into CSS, filling `container.html`
- `src/webview.*` – WebView2 host (COM); `src/reader.js` – script injected into the page
- `src/readerwindow.*`, `src/mainwindow.*` – windows; `src/dialogs.*` – the only way to ask for a file or a color
- `src/language.*` – supported languages, detection, live switching; `translations/*.ts`, `resources/flags/`
- `README.md` (Ukrainian), `README.en.md`, `README.fr.md` – the user guide; change all three together, quoting interface strings exactly; `docs/` – screenshots for them
- `tests/tst_core.cpp` – tests of the first four, which form the UI-free `xreader_core` library
- `resources/` – master templates and the icon; `icon.ico` is generated from `icon.svg` (render it large in a browser, then ImageMagick with `icon:auto-resize`)
- The version is set only in `project()` of `CMakeLists.txt`; the window title and the exe properties (`resources/app.rc.in`) take it from there
- `LICENSE` – MIT, for our own code and images; `licenses/` – texts for everything else, copied by `portable`
- `third_party/webview2/` – header and loader DLL from the official NuGet package

## Rules that are easy to break

- `styles.css` and `container.html` are master templates. The program never modifies them; all substitutions happen in memory. If they are missing next to the exe, they are restored from copies embedded in it.
- The user may edit `styles.css`, so never assume particular values in it. The quote color replaces only the color in `.quote` `border-left` (always three components: width, style, color); the shadow options only remove `text-shadow`, its value comes from the template. `text-shadow` is inherited: `<h2>`, `.quote` and `.toc` are inside `.text-content`. The table of contents takes the header color (`.toc *`, so that the list markers match the links) but the text size (`.toc`) and the text shadow option.
- Never change or delete the user's original files. Only copies inside the exe's `resources/` folder may be removed, through `BackgroundStore`. Each profile owns its image; picking the image already in use is a no-op.
- Leave no files on the host computer. The WebView2 data folder is `resources/xreader-cache-<pid>`, deleted on exit; leftovers of a crash or an unplugged drive are deleted the next time a book is opened. The temp folder is used only if the drive is write-protected.
- Leave no traces in the registry either: native file dialogs store the selected file, a destroyed `QFileDialog` stores its history, `QColorDialog` stores custom colors. Always go through `Dialogs::pickFile()`, `Dialogs::pickFiles()`, `Dialogs::pickSaveFile()` and `Dialogs::pickColor()`.
- Paths in `settings.json` are relative to the exe when on the same drive, because the drive letter changes.
- Every settings change is saved at once; reading positions are saved at most every 2 seconds and when the reader closes.
- A reading position is a block index (`p, h2` in document order) plus an offset, not pixels. Changing which blocks the parser emits shifts saved positions. It is saved as `paragraph`; the `block` key of version 1.1 and older also counted blank lines and is converted on opening with `ParsedText::blankBlocks`.

## Licenses

- Do not add pictures, fonts or code from stock sites or elsewhere without checking that the license allows publishing the files themselves in a public repository.
- After updating Qt, MinGW or WebView2 or deploying new DLLs, update `licenses/README.md`. `Qt-third-party.txt` is collected from the attribution pages of Qt Core and Qt GUI in the Qt documentation.
- Qt must stay dynamically linked (LGPL).

## Library

- A book is added when it is opened for reading or with the "Add…" button (`Settings::addBooks()`), not when its file is chosen. Adding a known book changes neither its position nor its place. The order is most recently read first; there is no size limit, entries are removed only by the user.
- A book opens at its saved position; a new or finished one opens at the beginning.
- A book may have an attached profile, stored by name; without one, or if that profile does not exist, the active profile is used and nothing is saved. Open a book with `Settings::readingProfile()`, not `active()`. Rename profiles only through `renameActiveProfile()`, which updates the books.
- Deleting a book removes only its entry in `settings.json`, never the file.
- The progress is the scrolled share of the page, measured by `reader.js`. A book is finished when its last block is visible; this alone is shown as 100%. Entries of older versions have none (`UnknownProgress`) until the book is scrolled again.

## Export

- The menu of the reader window saves the page as `.html` with a copy of the background image next to it, under the same base name. The page is built again with a changed `Profile::backgroundImage`, not by replacing text in the HTML: the book itself may contain the same string.
- Existing files are overwritten only after a confirmation, and the book file never.

## Markup rules

- The first line with exactly one `#` is the header (`%HEADER%`) and is removed from the content. Any other line starting with `#` is an `<h2>`. Without a header line the file name (no extension) is used; an explicitly empty `#` stays empty.
- The rule above is the default. With the per-book option `firstLineAsHeader` the header is the first line that has a letter or a digit, with or without leading `#`, and every other `#` line is an `<h2>`. Only our markup and spaces are removed from it; it is not highlighted if the highlight covers it whole.
- `**` toggles a highlight and `'''` toggles a quote, counted through the whole document. Only runs of exactly two / three characters count, so a `***` separator is plain text.
- An open highlight is closed and reopened in every block: HTML does not let a `<span>` cross paragraphs.
- Blank lines, including those with nothing but markers or tags, produce no block.
- The table of contents (`ParsedText::tocHtml`) links to every non-empty `<h2>` and is inserted before the text as part of `%CONTENT%`, so that a user's own `container.html` keeps working. It must not contain `p` or `h2`: they are counted in positions.
- Only known HTML tags are removed; other text in angle brackets is kept and escaped. Tags that are ordinary words (`<menu>`, `<time>`) need a closing pair or attributes to count as tags.

## Interface languages

- Wrap interface strings in `tr()` with English text. Then build the `update_translations` target and translate the new entries in both `.ts` files; no `unfinished` entries should remain. They are embedded in the exe.
- The language is the global `language` key of `settings.json`. While it is empty or unsupported, the system interface language is used, or English if that one is not supported. The detected language is not saved.
- Switching works without a restart through `QEvent::LanguageChange`. Text set from code must be refreshed in `MainWindow::showTexts()`.
- To add a language: an entry in `Language::supported()`, a `.ts` file, a flag (`.svg` source and 144x96 `.png`), and the lists in `CMakeLists.txt`, including `--translations` of `windeployqt`.

## Adding a profile setting

Update `Profile` (field, `toJson`, `fromJson`), `PageBuilder::applyProfile`, the control in `mainwindow.ui`, its binding and `showProfile()` in `mainwindow.cpp`, and the tests. A color or a size also belongs in `Profile::copyColors()` / `copySizes()` and `PageBuilder::defaultProfile()`. Missing keys in an old `settings.json` must fall back to the default.

The defaults are read from `styles.css` next to the exe at startup and when the main window is activated; use `Settings::defaults()`, not `Profile()`. The values in `Profile` are used only for what the CSS does not set, and must match `resources/styles.css` (tested). They go to the first profile, to missing keys and to the Reset buttons; existing profiles do not follow the CSS. Sizes are in rem; `fromJson()` converts the quote size of version 1.0, which was in em.
