# DocxToPdfConverter (`tool_pdf`) - Beta 0.2.1

An offline **C++17** command-line converter that transforms Microsoft Word (`.docx`) documents directly into PDF (`.pdf`) by parsing OpenXML (ECMA-376), shaping and measuring text with FreeType/HarfBuzz, computing 2D pagination and layout, and serializing PDF output with PoDoFo—without requiring Microsoft Word or LibreOffice.

> **Prebuilt Releases (Beta 0.2.1):** [**GitHub Releases (Latest)**](https://github.com/shiro-null/covert_pdf/releases/latest) *(rolling `latest-beta` tag)*
> - **Windows (x64):** `DocxToPdfConverter-windows-x64.zip` (includes `DocxToPdfConverter.exe`, runtime DLLs, and `assets/fonts/`)
> - **Linux (x64):** `DocxToPdfConverter-linux-x64.tar.gz` (includes `DocxToPdfConverter` and `assets/fonts/`)

---

## 1. Quick Start

Prebuilt release archives bundle the fallback `assets/fonts/` directory. Keep the extracted directory layout intact so the executable remains at the same level as `assets/fonts/`.

### Windows (PowerShell / CMD)

Extract `DocxToPdfConverter-windows-x64.zip` and run from the extracted folder:

```powershell
# Convert a .docx file (outputs PDF next to the source file)
.\DocxToPdfConverter.exe --real "C:\Path\to\document.docx"

# Specify custom PDF output and log file paths
.\DocxToPdfConverter.exe --real "C:\Path\to\document.docx" -o "C:\Output\document.pdf" --log "C:\Output\run.log"

# Run built-in demo mode (writes .\demo_output.pdf) to verify the environment
.\DocxToPdfConverter.exe --demo
```

### Linux (Terminal)

Extract `DocxToPdfConverter-linux-x64.tar.gz` and run directly:

```bash
tar -xzf DocxToPdfConverter-linux-x64.tar.gz
cd DocxToPdfConverter

# Convert a .docx file (outputs /path/to/document.pdf next to the source file)
./DocxToPdfConverter --real "/path/to/document.docx"

# Specify output PDF, missing-font policy, and custom log file
./DocxToPdfConverter --real "/path/to/document.docx" -o "/tmp/document.pdf" --missing-font-policy substitute --log "/tmp/run.log"

# Run built-in demo mode (writes ./demo_output.pdf)
./DocxToPdfConverter --demo
```

### CLI Options (`main.cpp`)

| Option | Required / Default | Description |
| :--- | :--- | :--- |
| `--real <input.docx>` | Choose one mode | Converts a `.docx` file to PDF. If `-o` is omitted, the PDF is written next to the source file with a `.pdf` extension. |
| `--demo` | Choose one mode | Runs a built-in A4 sample through Core $\rightarrow$ Writer (defaults to `./demo_output.pdf`). |
| `-o`, `--output <output.pdf>` | Optional | Sets the output PDF path. |
| `--missing-font-policy <policy>` | Default: `substitute` | Missing-font handling: `substitute` (metric-compatible / fallback fonts with warnings) or `reserve-blank` (reserves matching layout space while skipping invalid runs). |
| `--log <log_file.log>` | Auto-resolved | Writes detailed execution logs. By default, saves `docx_to_pdf_execution.log` in the executable directory (`GetModuleFileNameW` / `/proc/self/exe` / `_NSGetExecutablePath`), safely falling back to `current_path()` and then `temp_directory_path()` if unwritable. |
| `-h`, `--help` | Optional | Prints CLI usage and exits with code `0`. |

> [!NOTE]
> **Exit Codes:** Returns `0` when PDF generation succeeds (or with `-h`/`--help`); returns `1` on invalid CLI arguments, missing `.docx` input, malformed/unsafe ZIP/XML packages, or `Critical` errors in Core/Writer (**no** blank PDF is created on fatal input errors).

### Font Discovery & Runtime Files

* **Bundled `assets/fonts/` (read-only):** `FontCatalogResolver` checks `<exe_dir>/assets/fonts`, `../assets/fonts`, and `../../assets/fonts` before `current_path()` variants, allowing invocation from any working directory without creating stray workspace folders. Writer fallback resolution also honors `DOCX_PDF_FONT_DIR`.
* **Font Catalog Cache (`font_catalog_cache.txt`):** Atomically written (`#PLATFORM=<os>`, `#CACHE_VERSION=3`) in the standard user cache directory:
  * **Windows:** `%LOCALAPPDATA%\DocxToPdfConverter\font_catalog_cache.txt` (indexes Registry font keys, `%WINDIR%\Fonts`, and `%LOCALAPPDATA%\Microsoft\Windows\Fonts`)
  * **Linux:** `$XDG_CACHE_HOME/DocxToPdfConverter/font_catalog_cache.txt` (default `~/.cache/DocxToPdfConverter/font_catalog_cache.txt`; scans `/usr/share/fonts`, `/usr/local/share/fonts`, `~/.local/share/fonts`, `~/.fonts`)
  * **macOS:** `~/Library/Caches/DocxToPdfConverter/font_catalog_cache.txt` (scans `/System/Library/Fonts`, `/Library/Fonts`, `~/Library/Fonts`)
  * *(Fallback: `<temp_dir>/DocxToPdfConverter/font_catalog_cache.txt`)*
* **Automatic Cache Refresh:** Invalidates automatically if `assets/fonts/` contains newer fonts or on platform/version mismatch, and triggers a single OS rescan per process if a requested font is missing from the cached index.
* **Isolated Temporary Media:** Embedded `media/` resources in `.docx` files are extracted only to `<temp_dir>/d2p_media_<pid>_<timestamp>_<seq>` and automatically removed via RAII upon completion, making concurrent runs safe.

---

## 2. Build from Source

### Prerequisites

* **C++17** compiler (GCC or Clang on Linux/macOS; Visual Studio 2022 MSVC on Windows)
* **CMake $\ge 3.15$** and **Ninja** (recommended on Linux)
* **vcpkg** with `VCPKG_ROOT` configured (or installed at `$HOME/vcpkg` / `../vcpkg`)
  * On Linux, building vcpkg dependencies from source requires: `autoconf`, `autoconf-archive`, `automake`, `bison`, `build-essential`, `curl`, `flex`, `libtool`, `nasm`, `ninja-build`, `perl`, `pkg-config`, `tar`, `unzip`, `zip`.

### Linux Build & Tests

```bash
cmake -S . -B build_release \
  -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" \
  -DBUILD_TESTING=ON

cmake --build build_release --parallel
ctest --test-dir build_release --output-on-failure
```

*(Alternatively, use [CMakePresets.json](CMakePresets.json): `cmake --preset linux-debug && cmake --build --preset linux-build` to build Debug into `build-linux/`.)*

### Windows Build & Tests (PowerShell)

```powershell
cmake -S . -B build_release `
  -G "Visual Studio 17 2022" `
  -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DBUILD_TESTING=ON

cmake --build build_release --config Release --parallel
ctest --test-dir build_release -C Release --output-on-failure
```

*(Alternatively, use the `windows-debug` / `windows-build` presets in [CMakePresets.json](CMakePresets.json) to build into `build/`.)*

### CTest Targets (`CMakeLists.txt`)

| Target | Test Scope |
| :--- | :--- |
| `WriterTests` | Validates `OutputContractValidator`, `PageRenderPlanner`, UTF-8 Vietnamese/image PDF rendering, and 100-page output. |
| `CoreNormalizerTests` | Tests Phase 1 (`DocumentNormalizer` passes, zero-trust validation, contextual spacing, dynamic field classification). |
| `CoreMeasurerTests` | Tests Phase 2 (`LayoutMeasurer`, real FreeType/HarfBuzz shaping, `FontCatalogResolver`, and `MissingFontPolicy`). |
| `CorePaginatorTests` | Tests Phase 3 (`LayoutPaginator`, keep/widow rules, multi-page tables, header repetition, `row_span` grouping). |
| `CoreEmitterTests` | Tests Phase 4 (`LayoutEmitter`, Header/Footer slots, dynamic field substitution, absolute PDF coordinates, borders/shading). |
| `CoreVisualHarness` | Isolated 4-phase Core visual verification generating SVG/HTML reports and checking geometry invariants under `test_data/visual_reports/`. |

---

## 3. Architecture & Security

All three layers communicate strictly through neutral data contracts defined in [DocumentData.h](include/core/d2p/DocumentData.h):

```mermaid
flowchart LR
    DOCX[".docx File\n(OPC / OpenXML)"] --> Reader["Layer 1: DocumentReaders\n(miniz + pugixml)"]
    Reader -->|"CoreLogic::DocumentDataInput"| Core["Layer 2: CoreLogic\n(4-Phase Layout Engine + FreeType/HarfBuzz)"]
    Core -->|"CoreLogic::DocumentDataOutput"| Writer["Layer 3: DocumentWriters\n(PoDoFo + Atomic Sink)"]
    Writer --> PDF[".pdf File"]
```

### Layer 1 — Reader (`DocumentReaders`)
* Unzips `.docx` archives in RAM using `miniz`; resolves primary parts via `_rels/.rels` (`/officeDocument`) and `word/_rels/document.xml.rels` (`/styles`, `/numbering`, `/settings`, `/theme`), excluding `glossary/` parts to avoid Building Blocks style pollution.
* Enforces ZIP/XML security checks prior to extraction: **Zip Slip** protection (rejects `..`, `\0`, leading `/`, `:`, and paths escaping target root), **Zip Bomb** limits (`<= 10,000` entries, `<= 256 MB` single entry, `<= 512 MB` total uncompressed, `<= 100x` compression ratio for entries `> 10 MB`), and safe `pugixml` parsing immune to DTD entity expansion (`Billion Laughs`).

### Layer 2 — Core Layout Engine (`CoreLogic`, 4 Isolated Phases)
1. **Normalizer (`DocumentNormalizer`):** Runs 6 standard passes to partition sections, sanitize and audit geometry/style inputs, bind Header/Footer slots, resolve `contextualSpacing`, classify fallback dynamic fields, and emit diagnostics/metrics (`Critical` halts early).
2. **Measurer (`LayoutMeasurer`):** Shapes UTF-8 text and computes metrics with **FreeType + HarfBuzz**, resolves fonts in 3 tiers with per-codepoint glyph coverage fallback (`split_word_by_primary_glyph_coverage`), lays out supported OMML formulas as 2D math boxes, wraps oversized tokens, calculates floating box insets, and scales images proportionally.
3. **Paginator (`LayoutPaginator`):** Paginates per section (supporting mixed Portrait/Landscape), enforces `widow_orphan_control`, `keep_with_next`, `keep_lines`, and `page_break_before`/`after`, repeats `w:tblHeader` rows, keeps/splits `w:vMerge` (`row_span`) clusters, honors `w:cantSplit`, and synchronously splits tall multi-column rows.
4. **Emitter (`LayoutEmitter`):** Selects `default`/`first`/`even` Headers and Footers, substitutes dynamic fields (`PAGE`, `NUMPAGES`, `SECTIONPAGES`), emits math glyphs and vector primitives, deduplicates borders, merges contiguous highlights/underlines, and converts coordinates to PDF points.

### Layer 3 — Writer (`DocumentWriters`)
* `WriterFacade` (wrapped by `PdfWriter`) validates the contract (`OutputContractValidator`), plans 4 render layers (`PageRenderPlanner`: background rectangles $\rightarrow$ images $\rightarrow$ lines $\rightarrow$ text), resolves/embeds TrueType fonts (`FontResourceResolver`), composes PDF streams via **PoDoFo** (`ContentStreamComposer`), and writes output atomically via `OutputFileSink` (`MoveFileExW` on Windows with lock detection, `std::filesystem::rename` on POSIX).

### Dependencies & Bundled Fonts

* **C++ Dependencies (`vcpkg.json`):** `freetype`, `harfbuzz`, `miniz`, `podofo`, `pugixml`.
* **Bundled Open-Source Fonts in `assets/fonts/` (19 `.ttf` fonts + 4 license files, no cache bundled):**
  * **Noto Sans** (`NotoSans-{Regular,Bold,Italic,BoldItalic}.ttf` — [OFL.txt](assets/fonts/OFL.txt)): full Vietnamese UTF-8 and multi-script fallback.
  * **Liberation Serif / Sans / Mono** (12 `.ttf` files — [LICENSE-Liberation.txt](assets/fonts/LICENSE-Liberation.txt)): metric-compatible substitutes for *Times New Roman*, *Arial*, and *Courier New*.
  * **DejaVu Sans** (`DejaVuSans.ttf`, `DejaVuSans-Bold.ttf` — [LICENSE-DejaVu.txt](assets/fonts/LICENSE-DejaVu.txt)): wide Unicode and symbol coverage.
  * **STIX Two Math** (`STIXTwoMath-Regular.ttf` — [LICENSE-STIX.txt](assets/fonts/LICENSE-STIX.txt)): default math font when the DOCX does not specify one; OpenType `MATH` metrics are used when available.

### Project Structure

```text
tool_pdf/
├── .github/workflows/auto-release-main.yml  # Linux/Windows CI build, CTest, and release packaging
├── CMakeLists.txt                           # Builds DocxToPdfConverter & 6 CTest targets
├── CMakePresets.json                        # Ninja (Linux) & VS2022 (Windows) vcpkg presets
├── vcpkg.json                               # Declares the 5 C++ library dependencies
├── main.cpp                                 # CLI entry point (--real / --demo), logging & RAII guards
├── assets/fonts/                            # Bundled NotoSans, Liberation, DejaVu, STIX Two Math & licenses
├── include/
│   ├── core/d2p/                            # Neutral data contracts, 4-phase layout & math engine headers
│   ├── readers/d2p/                         # Unzipper, OpenXML/OMML parsers & legacy symbol mapping
│   ├── writers/d2p/                         # Output validation, planning & PDF writer headers
│   └── {core,readers,writers}/p2d/          # Placeholder directories for future PDF -> DOCX pipeline
├── src/
│   ├── core/d2p/                            # Normalizer, Measurer, Paginator, Emitter, math & font resolver
│   ├── readers/d2p/                         # DocxReader, ZIP security checks & OpenXML/OMML parsers
│   ├── writers/d2p/                         # PdfWriter, WriterFacade, ContentStreamComposer & OutputFileSink
│   └── {core,readers,writers}/p2d/          # Placeholder directories for future PDF -> DOCX pipeline
├── tests/                                   # 6 CTest suites (Writer, 4 Core phases, VisualHarness & fixtures)
└── test_data/                               # Sample .docx/.pdf files & visual harness HTML reports
```

---

## 4. Feature Support & Known Limitations (Beta 0.2.1)

### Well Supported
* Full Vietnamese UTF-8 typography, canonical style inheritance (`w:name`, `docDefaults`, `basedOn`, theme fonts), indentation, tab stops (`w:tabs`, `w:defaultTabStop`) with leaders (`Dot`, `MiddleDot`, `Hyphen`, `Underscore`), line/paragraph spacing (including `w:beforeAutospacing`/`w:afterAutospacing` and block margin collapsing), `contextualSpacing`, alignments (`Left`, `Center`, `Right`, `Justify`), paragraph borders (`w:pBdr`), shading (`w:shd`), highlights, underlines, strikethrough, superscript/subscript, and `smallCaps`/`allCaps`.
* Multi-page tables: repeated headers (`w:tblHeader`), horizontal merges (`w:gridSpan`), vertical merges (`w:vMerge`) across page breaks, `w:cantSplit`, table style inheritance (`w:tblStyle`, `basedOn`, default table style for `w:tblBorders`, `w:tblCellMar`, and style `w:tcPr`), default cell margins (`108 twips` left/right), `<w:trHeight>` (`exact` / `atLeast` / `auto`), direct `w:tblBorders`/`w:tcBorders` (including `w:start`/`w:end` and default `0.5pt` thickness when `w:sz` is omitted), cell shading, and nested tables.
* Multi-section documents mixing `Portrait` and `Landscape` orientations, section page borders (`w:pgBorders` with single/double lines, `offsetFrom`, and `firstPage`/`notFirstPage` modes), per-section `default`/`first`/`even` Headers and Footers (including strict `titlePg` handling), and dynamic page fields (`<w:fldChar>` and `<w:fldSimple>`: `PAGE`, `NUMPAGES`, `SECTIONPAGES`).
* Structured document tags (`<w:sdt>`), CustomXML `<w:dataBinding>` value lookup, `<w14:checkbox>` state rendering, placeholder filtering, and hidden text (`<w:vanish>`) skipping.
* Legacy symbol-to-Unicode remapping for **Symbol**, **Wingdings**, **Wingdings 2**, **Wingdings 3**, and **Webdings** (in `<w:t>`, `<w:sym>`, and list bullets).
* Inline and floating images (PNG/JPEG with rotation) and **Floating TextBoxes** (`<wp:anchor>` + `<w:txbxContent>`, `<wps:bodyPr>`/`<a:bodyPr>` insets, `<wp:align>`, and VML `<v:textbox>`).
* **OMML math (`<m:oMath>` / `<m:oMathPara>`)** with 2D layout for fractions, superscripts/subscripts, radicals, n-ary operators and limits, delimiters, matrices/equation arrays, accents, bars, and function applications, plus operator-level line wrapping and proportional scaling inside narrow containers such as table cells. Display formulas support paragraph alignment; math font and default limit/justification settings are read from the DOCX, with STIX Two Math as the fallback font.
* Concurrency-safe execution (isolated temp directories, atomic font cache and PDF writes, UTF-8 Windows writer paths) with Zip Slip / Zip Bomb / XML entity protections.

### Known Limitations
* **OMML Math:** Support covers the implemented structures listed above, not every OMML element or Word-specific layout detail. Unrecognized structures may be flattened to their contained runs, and some stretchable symbols are approximated with vector geometry rather than font-provided constructions.
* **Multi-Column Layouts (`<w:cols>` > 1):** Body text currently flows sequentially in a single column across the content width.
* **Track Changes (`<w:ins>` / `<w:del>`):** Inserted text renders as normal text and deleted runs are skipped (no revision bars or strikethrough annotations).
* **RTL / BiDi Text (`<w:bidi/>`):** Full Unicode BiDi reordering and contextual shaping for Arabic/Hebrew are not implemented.
* **Footnotes, Endnotes & Hyperlinks:** Footnote/endnote regions are not rendered (`w:footnoteReference`/`w:endnoteReference` skipped), and hyperlinks render as static text without clickable PDF link annotations.
* **Conditional Table Formatting (`<w:tblStylePr>`) & Border Colors:** Base table style `w:tblPr`/`w:tcPr` inheritance is supported, but conditional style overrides (`firstRow`, `band1Horz`, etc.) are not evaluated; table and paragraph border strokes currently render in black while preserving stroke thickness.
* **Uncovered Glyphs & Invisible Control Codepoints (`ZWSP`, `NBSP`, `SoftHyphen`):** Under `substitute` policy, Core splits words and falls back across available fonts when glyphs are missing; however, characters absent from every installed/bundled font (such as certain CJK glyphs or 4-byte color emojis) or invisible control characters may still trigger a PoDoFo warning and be skipped while preserving layout flow.

---

## 5. Changelog — Beta 0.2.1

### Reader (`DocumentReaders`)
* **Canonical Style Names & TOC Hyperlink Colors:** Parsed `<w:name>` in `StylesDefinition` and added `basedOn` hierarchy helpers (`isCharacterStyleOrAncestorNamed`, `isParagraphStyleOrAncestorToc`) so numeric style IDs from OnlyOffice and localized Word resolve canonically; suppressed default `Hyperlink` blue color/underline inside TOC entries (`_Toc*` anchors / TOC paragraph styles) while keeping explicit direct run overrides, and isolated `w:pPr/w:rPr` paragraph-mark formatting from leaking into normal runs.
* **Table Inheritance, Cell Padding & Row Heights:** Always prepended the document's default table style chain when absent from `basedOn`, applied OOXML default cell padding (`108 twips` = `5.4pt` left/right, `0pt` top/bottom) when omitted, and treated `<w:trHeight>` with omitted `w:hRule` and `w:val > 0` as `AtLeast`.
* **Spacing, Inline Page Breaks & Image-Only Paragraphs:** Added `w:beforeAutospacing` / `w:afterAutospacing` resolution (`14.0pt` HTML auto-spacing when enabled, `0.0pt` when disabled), split paragraphs at inline `<w:br w:type="page"/>` runs into clean sequential segments (stripping page-break markers inside floating textboxes), and emitted image-only paragraphs directly as aligned `InputImage` blocks with spacing/break attributes intact.
* **Section Page Borders:** Parsed `<w:pgBorders>` (`w:offsetFrom`, `w:display`, `w:zOrder`, and per-edge styles, double lines, thickness, spacing, and color) into `PageSetup::borders`.

### Core Layout & Math Engine (`CoreLogic`)
* **OpenType Vertical Metrics:** Updated `FreeTypeHarfBuzzMetricsProvider` to resolve font ascent, descent, and line spacing using `OS/2` typographic metrics when `USE_TYPO_METRICS` (`0x0080`) is enabled, otherwise `OS/2` Windows metrics (`usWinAscent + usWinDescent`), falling back to FreeType face/size metrics.
* **Constrained OMML Math Layout:** Added `measure_and_serialize_constrained_math_box` to wrap top-level formula sequences at relational/binary operators when exceeding container width and uniformly scale oversized segments (`>= 0.05x`) inside tight containers such as table cells.
* **Tab Leaders, Punctuation Wrapping & Table Cell Viewports:** Added dot/middle-dot/hyphen/underscore tab leader rendering (`is_tab_leader_fragment`), suppressed unjustified stretching on leader fragments, skipped unused left stops in TOC lines so leaders span cleanly to the right page number, enforced opening/closing punctuation attachment rules across tokens, and introduced `LayoutViewportSandbox` to clamp negative horizontal indents and enforce cell bounds (emitting a warning if cell content still overflows rightward).
* **Pagination & Header/Footer Fidelity:** Applied OOXML vertical margin collapsing (`max(previous_space_after, current_space_before)`) consistently across body pages, table cells, and `keep_with_next` chains (including inline images and `row_span` clusters), prevented blank pages from empty trailing page-break paragraphs on overflow pages, enforced strict `different_first_page_header_footer` (`titlePg`) selection without falling back to the `default` band on page 1, and emitted single/double page borders (`emit_page_borders_to_output_page`).

### Writer, Diagnostics, Tests & CI
* **Windows UTF-8 Paths in Writer:** Switched `PdfSerializer`, `ContentStreamComposer`, and `FontResourceResolver` from `.string()` to `.u8string()` when passing file paths to PoDoFo (`Save`, `load_image`, `GetOrCreateFont`) so output, image, and font directories with Unicode/Vietnamese characters work reliably on Windows.
* **Unified English Diagnostics & Expanded Tests:** Standardized CLI (`main.cpp`), Reader, Core, and test diagnostics to English; added step-by-step progress flushes in `WriterTests`; added assertions for tab leaders, TOC tabs, and OS/2 font vertical metrics in `CoreMeasurerTests`; and expanded `CoreEmitterTests` (`14/14` cases) for `titlePg` and page borders.
* **GitHub Actions CI Fixes:** Pinned Windows builds to `windows-2022` (`Visual Studio 17 2022`), split `vcpkg` binary cache `restore`/`save` steps keyed per `runner_image` so caches save cleanly across builds, set a 60-minute job timeout with a 60-second per-test CTest timeout, and updated the automated release notes to English.
