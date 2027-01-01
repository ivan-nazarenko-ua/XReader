<img src="resources/icon.svg" width="96" align="right" alt="">

# XReader

[Українська](README.md) | **English** | [Français](README.fr.md)

A portable reader for `.txt` books on Windows. It needs no installation, runs from a flash drive and remembers where you stopped in every book.

- a library with reading progress;
- appearance profiles: colors, font sizes, background image;
- a profile of its own for any book;
- simple markup: headings, quotes, highlights;
- export to HTML;
- interface in Ukrainian, English and French.

![A book in the reading window](docs/book-en.jpg)

![The main window of XReader](docs/main-en.png)

## Requirements

- **Windows 10 or 11, 64-bit, only.** The program does not work on Linux or macOS.
- **Microsoft Edge WebView2 Runtime.** Windows 11 includes it, and most Windows 10 computers have it too. If it is missing, the program will tell you; it is a free download [from Microsoft](https://developer.microsoft.com/microsoft-edge/webview2/).

## Getting started

Download the archive from the [latest release](../../releases/latest), unpack it anywhere you like, for example to a flash drive, and run `XReader.exe`. Move the whole folder, not just the `.exe`: the other files are needed too.

The folder must be writable, otherwise your settings and progress will not be saved. For this reason, avoid `Program Files`.

The program is not digitally signed and is built with MinGW, so on Windows it may trigger a false positive in Windows Defender (Microsoft Defender) or SmartScreen. This does not mean that it contains a virus: the source code is open, and you can build the program yourself.

To avoid the SmartScreen window, before extracting the downloaded archive, right-click it, open **Properties**, select **Unblock** at the bottom of the **General** tab and click **OK**. Do this only if you downloaded the archive from the page of this project.

## Reading

1. Click **Choose file…** and select a book.
2. Click **Read**.

The book opens where you stopped last time; a new or finished one opens at the beginning. The encoding (UTF-8, UTF-16 or Windows-1251) is detected automatically.

In the book window:

| Action | Result |
|---|---|
| Double click or `F11` | turn full screen on or off |
| `Esc` | leave full screen |
| `Home` | go to the beginning of the book, to the table of contents |
| Right click | menu with the export command |

Below the book title there is a table of contents: a list of all chapter headings. Click an entry to jump to that chapter. A book without chapters has no table of contents.

### Library

A book appears in the library after you click **Read** for the first time, or when you add it with **Add…**. The most recently read books are at the top.

- **A single click** makes the book current.
- **A double click** opens it.
- **Add…** adds one or more books from a folder without opening them. Hold Ctrl or Shift to select several files.
- **Delete** removes the book from the library together with its progress. The book file itself stays where it is.

A book counts as finished (100%) when its last paragraph is visible. If the file has been moved or deleted, the book is marked “file not found”.

### Book header

Normally the header is the first line that starts with exactly one `#`. If there is none, the file name is used.

If the title is simply the first line of your book, turn on **First line as the header**: the program will take the first line that has any letters or digits. Every book has its own setting.

## Profiles

A profile is a set of colors, font sizes and a background image. All changes are saved at once. **New…** makes a copy of the current profile.

- **Background image:** JPG or PNG. The program keeps its own copy, so you may delete the original.
- **Layer over image:** a translucent fill between the image and the text. It helps when a colorful image makes the text hard to read. You can set its color and opacity.

  ![The layer is off on the left and on on the right](docs/layer-en.jpg)

- **Effects:** **Header shadow** applies to the book title and the chapter headers, **Text shadow** to the text, the quotes and the table of contents. The look of the shadows is set in `styles.css`.
- **Reset** restores the default colors or font sizes.

### A profile for a book

A book without a profile of its own opens with the one currently selected in the program. To change that, select the book and the profile you want, then click one of these in the “Book” group:

- **Attach current** – the book will always open with this profile;
- **Apply current** – only for now, until you select another book;
- **Detach** – the book will follow the current profile of the program again. This button appears when the attached profile is the one selected.

## Markup

You can use the following in the text of a book:

```text
# Book title
## Chapter
An ordinary paragraph with **highlighted text**.
'''
A quote of one
or more paragraphs.
'''
```

- The first line with a single `#` is the book header; all other lines with `#` are subheadings, which make up the table of contents.
- A highlight or a quote lasts until the next marker of the same kind, even across several paragraphs.
- `***` stays plain text, so scene separators are safe.
- Blank lines are not shown.
- HTML tags are removed; other text in angle brackets is kept.

The program never changes your book files.

## Export to HTML

Right-click in the book window, choose **Export the book…** and select where to save it. You get a page with the same appearance that opens in any browser. If there is a background image, a copy of it is saved next to the page: keep the two files together.

## Where the data is kept

Everything is in the program folder: the settings, library and progress are in `settings.json`, the images are in `resources`. The program leaves no files or registry entries of its own on the computer.

To update to a new version, replace the program files but keep `settings.json` and the `resources` folder.

For fine-tuning, you can edit `styles.css` and `container.html` next to the program. The colors and font sizes in `styles.css` are the defaults: the first profile starts with them and **Reset** restores them. Existing profiles do not change. If something breaks, delete these files and the program will restore the defaults.

## Building

You need Qt 6.12 for MinGW, CMake and Ninja. The commands for Git Bash, with Qt installed in `C:\Qt`:

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.1/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1510_64/bin/g++.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/mingw_64
cmake --build build/release
ctest --test-dir build/release --output-on-failure
cmake --build build/release --target portable
```

The finished program will be in `dist/XReader`.

## Licenses

- XReader – [MIT](LICENSE).
- Qt, WebView2 and other components have their own licenses: [list and texts](licenses/README.md).
