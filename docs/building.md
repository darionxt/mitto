# Building

The native core is built inside a Chromium checkout ([ADR-0002](adr/0002-build-inside-chromium-tree.md)). That checkout, its tools and its build output live in a **workspace** outside the repository. To get the library without a checkout, [build from the source export](#build-from-the-source-export). Terms in **bold** are defined in [CONTEXT.md](../CONTEXT.md).

## Requirements

- A macOS arm64, Linux x86_64 or Windows x64 Host.
- About 31 GiB of free disk space for the workspace, including compiled output (see [Disk usage](#disk-usage)), on a path without spaces.
- `git`, and [uv](https://docs.astral.sh/uv/) to run the set-up script with Python 3.12 or later. The script needs only Python's standard library. On macOS and Linux, depot_tools also needs `curl` and `bash`.
- On macOS, a full Xcode installation that includes the macOS SDK. The Command Line Tools are not enough: `gn gen` already looks for the SDK inside Xcode. Chromium's bots build Chromium 157 with the macOS 27.0 SDK (`mac_sdk_official_version` in `build/config/mac/mac_sdk.gni`), so that version is known to work. The native core also builds with Xcode 27.2 and its macOS 27.2 SDK. `xcode-select -p` must point into Xcode.
- On Linux, nothing more. A new Ubuntu 26.04 desktop install only needs `sudo apt-get install git curl`, and other distributions have not been tried. The checkout brings its own compiler, linker and sysroot, so the native core builds without a system C compiler. It also builds without Chromium's `build/install-build-deps.sh`, which installs hundreds of packages for the rest of Chromium.
- On Windows, what Chromium's own [instructions for Windows](https://chromium.googlesource.com/chromium/src/+/refs/tags/157.0.8103.39/docs/windows_build_instructions.md) ask for. The checkout brings its own compiler and linker, clang-cl and lld-link, but they take Windows' headers, libraries and some tools from the machine:
  - Visual Studio 2026, version 18.0 or later; Community is enough. It needs "Desktop development with C++" and that workload's ATL/MFC component. From the command line, its installer adds them with `--add Microsoft.VisualStudio.Workload.NativeDesktop --add Microsoft.VisualStudio.Component.VC.ATLMFC --includeRecommended`. Version 18.11 took 7.6 GiB this way, and its installer kept another 2.8 GiB of packages.
  - The Windows SDK 10.0.28000.2270, with its Debugging Tools for Windows, about 4 GiB with all its features. Its installer is on Microsoft's [Windows SDK downloads](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads) page. Chromium 157's `build/vs_toolchain.py` asks for `10.0.28000.0`, the directory that every build of that SDK installs into.
  - [Git for Windows](https://gitforwindows.org/), with `git` on `PATH`. depot_tools no longer brings its own git on Windows: it looks on `PATH` for a git inside a directory named `Git`. Its portable MinGit works as well, unpacked into a directory of that name.
  - An NTFS disk and a short path for the workspace, such as `C:\ws`. The longest path of the checkout of Chromium 157.0.8103.39 lies 228 characters below the workspace, so a workspace path of up to 31 characters keeps every path within Windows' limit of 260. Without Windows' own setting for long paths, which applies to every program, only git can go past that limit, because the script lets it.

## Set up the workspace

Choose a directory outside the repository and run the bootstrap script from the repository root:

```bash
export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
uv run tools/workspace/bootstrap.py
```

On Windows, in PowerShell:

```powershell
$env:MITTO_WORKSPACE = 'C:\ws'
uv run tools/workspace/bootstrap.py
```

The script:

1. clones depot_tools into the workspace;
2. writes a `.gclient` file pinned to the tag in [`tools/workspace/chromium_tag`](../tools/workspace/chromium_tag) and runs `gclient sync --no-history`, which fetches `src` and its dependencies at that tag without history, skips those that only Chromium's own bots need and runs Chromium's hooks;
3. applies the patches in [`tools/workspace/patches`](../tools/workspace/patches) to `src`, the only changes to Chromium's source ([ADR-0006](adr/0006-linux-library-without-system-libraries.md));
4. links the repository's `native/` directory into the checkout as `//mitto`;
5. copies [`tools/workspace/args.gn`](../tools/workspace/args.gn) into the `out/mitto` build directory and runs `gn gen`, with `//mitto` as the root of the build graph.

The first run downloads about 10 GB and can take hours on a slow connection. The server spends several minutes, sometimes more than ten, preparing `src` before any data arrives, and gclient shows no progress during that time. Arguments to the script, such as `--verbose`, are passed to `gclient sync`.

Running the script again is safe and quick when nothing has changed. After an interrupted run it continues the sync, but a fetch of `src` that did not finish starts over. The script keeps depot_tools' Python environments and gsutil's state in `$MITTO_WORKSPACE/.cache` and turns off depot_tools metrics collection with `DEPOT_TOOLS_METRICS=0`.

gclient refuses to sync a checkout with local changes, so each run takes the patches out before it syncs and applies them again afterwards. The next build therefore recompiles the patched files. If you have also changed those files in `src`, the script stops until you undo those changes.

Every git command that the script runs, those of depot_tools and gclient included, gets `core.autocrlf=false` and `core.eol=lf`, a Git LFS filter that does nothing, and on Windows also `core.longpaths=true`. They come through git's `GIT_CONFIG_COUNT` variables in the environment, which take precedence over the user's own git configuration and leave it as it is. So each file of the checkout has the same bytes on every **Host**, as the [source export](#make-the-source-export) needs: Git for Windows would otherwise write CRLF line endings into the files that a `.gitattributes` marks as text. Chromium's git server has no Git LFS, so a file that a dependency keeps in LFS stays the small pointer file that git holds. MinGit's own configuration requires an LFS filter without bringing git-lfs, which would stop the checkout. A `gclient sync` run by hand on Windows lacks these settings, so rerun the script instead. On Windows, depot_tools also prints a warning that it recommends changes to the user's global git configuration. The checkout does not need them, and the script leaves that configuration alone.

On Windows the script differs in three more ways. `//mitto` is a directory junction, because a symbolic link needs a privilege that most users lack. depot_tools' commands are its `.bat` wrappers, which run in cmd.exe whichever shell starts the script, as Chromium's instructions ask. And everything it runs gets `DEPOT_TOOLS_WIN_TOOLCHAIN=0`, so that depot_tools uses the Visual Studio installed on the machine rather than a packaged copy that only Google's own machines can download.

The workspace then looks like this:

```text
$MITTO_WORKSPACE/
  .cache/              Python environments and gsutil state for depot_tools
  depot_tools/
  chromium-<tag>/      Chromium checkout of one release
    .gclient           written by the script
    applied-patches/   copies of the patches applied to src
    src/               Chromium at the pinned tag, with the patches applied
      mitto/           link to the repository's native/, a junction on Windows
      out/mitto/       build directory for the native core
  compare/             shallow repositories for tools/workspace/compare, if used
  export/<tag>/        slices and archive from tools/workspace/export.py, if used
```

To use the Chromium tools by hand, put depot_tools on your `PATH`:

```bash
export PATH="$MITTO_WORKSPACE/depot_tools:$PATH"
```

On Windows, in PowerShell, also tell depot_tools to use the installed Visual Studio:

```powershell
$env:PATH = "$env:MITTO_WORKSPACE\depot_tools;$env:PATH"
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'
```

Change GN arguments in `tools/workspace/args.gn` and rerun the script; the copy in `out/mitto` is overwritten on every run. For experiments, create another build directory under `out/` instead.

Nothing in the Chromium tree refers to `//mitto`, and with these arguments the tree's full build graph does not even generate. So any `gn` command that loads the graph needs the same two switches the script passes, for example:

```bash
gn check out/mitto --root-target=//mitto '--root-pattern=//mitto:*'
```

A build from the [source export](#build-from-the-source-export) runs this check itself, for every `--config`, and CI builds that way. `autoninja` in a checkout does not, so run the check by hand there.

## Build the native core

From `$MITTO_WORKSPACE/chromium-<tag>/src`, with depot_tools on your `PATH`:

```bash
autoninja -C out/mitto mitto
```

On Windows, `autoninja` picks Siso, Chromium's other build tool, which does not follow the junction that `//mitto` is there and stops before it builds anything. Run the checkout's own ninja instead, from the same directory:

```powershell
third_party\ninja\ninja.exe -C out\mitto mitto
```

depot_tools' `ninja` command refuses a build directory where Siso has run, and this one does not.

This builds nine targets from [`native/`](../native), about 4,200 steps in all:

- `mitto_core`, the shared library `out/mitto/libmitto_core.dylib`, `libmitto_core.so` on Linux and `mitto_core.dll` on Windows. It exports only the C API in [`native/include/mitto/mitto.h`](../native/include/mitto/mitto.h), and on Windows also `GetHandleVerifier`, which `//base` marks `__declspec(dllexport)` in `base/win/scoped_handle_verifier.cc`, and `sqlite3_dbdata_init`, which SQLite's amalgamation marks so on Windows for its `dbdata` extension. A linker cannot take those away, and they clash with nothing, because Windows looks up an import in the DLL that the import names. `//base` only looks for its function in the program that started the process, and SQLite only calls its own.
- `mitto_core_test`, a small C program that drives a request through the C API, the way an outside caller does, and prints the result. Its scenarios of Pages need the Page program beside the library ([runtime.md](runtime.md#tests)).
- `html_tokenizer_test`, which runs html5lib's tokenizer tests against the **Runtime**'s HTML tokenizer in [`native/html`](../native/html). The library does not link the tokenizer: a **Page** runs in a process of its own ([ADR-0009](adr/0009-a-process-for-each-page.md)). See [The HTML tokenizer's tests](#the-html-tokenizers-tests).
- `media_query_test`, which runs the cases of Blink's own media query tests against the Runtime's CSS tokenizer, media query parser and evaluator in [`native/css`](../native/css), which the library does not link either. See [The media query tests](#the-media-query-tests).
- `css_parser_test`, which runs Blink's own tests of its CSS parser against the Runtime's. See [The CSS parser's tests](#the-css-parsers-tests).
- `content_security_policy_test`, which runs the cases of the network service's own Content-Security-Policy tests against the parser and matching that the library and the Page share. See [The Content-Security-Policy tests](#the-content-security-policy-tests).
- `orb_test`, which runs the cases of the network service's own Opaque Response Blocking tests against the library's port of it. See [The Opaque Response Blocking tests](#the-opaque-response-blocking-tests).
- `local_network_access_test`, which runs the cases of the network service's own Local Network Access tests against the library's port of it. See [The Local Network Access tests](#the-local-network-access-tests).
- `web_font_decoder_test`, which gives whole and broken font files to the Runtime's decoder of web fonts in [`native/web_fonts`](../native/web_fonts), which the library does not link. See [The web font decoder's tests](#the-web-font-decoders-tests).

Run the test program, which needs a network connection:

```bash
out/mitto/mitto_core_test
```

On Windows it is `out\mitto\mitto_core_test.exe`.

It fetches `https://example.com/` unless given another URL, a second argument gives it the settings that `mitto_session_create()` reads, and a third names one of the scenarios at the end of its source, such as `cancel-after-response`. The first line of its output shows the status and the protocol:

```text
status 200 over h2
```

A first build took about 5 minutes on a 10-core Mac and on a 16-core Linux machine, and most of the time goes to `//net` and its dependencies. On macOS arm64 the library is 17 MB, 11 MB once stripped with `strip -x` and 5.4 MB compressed. On Linux x86_64 it is 103 MB, 12 MB once stripped and 6.0 MB compressed. [Size of the library](#size-of-the-library) says where that goes.

On Windows x64, for Chromium 157.0.8103.39, the first build took 9 minutes, 4,082 steps, on the same 16-thread machine that builds it in 5 minutes on Linux, with Windows' real-time virus scan on. The DLL is 13.4 MB and 6.5 MB compressed. It needs no stripping, because its debug information is in `mitto_core.dll.pdb` beside it, 92 MB, and the build directory takes 1.3 GiB.

On Linux the library needs only glibc and libgcc from the system at run time, as `ldd` shows, and a test checks this. On Windows it loads only Windows' own DLLs, and no C runtime of Visual Studio, because Chromium's build links the C runtime into it. A test reads that from the DLL's import tables. [`tools/workspace/args.gn`](../tools/workspace/args.gn) turns off GLib, GIO, D-Bus, NSS and NSPR, and a patch to `//net` makes that possible for NSS and NSPR. So on Linux the Chrome Root Store is the only source of trust: certificates added to an NSS database are ignored ([ADR-0006](adr/0006-linux-library-without-system-libraries.md)).

### The HTML tokenizer's tests

The HTML tokenizer follows the HTML Standard's tokenization section, and Blink's `HTMLTokenizer` where Blink emits something else, which the code says at each place. [`native/test/html5lib_tokenizer`](../native/test/html5lib_tokenizer) holds html5lib's tokenizer tests as the **Engine Release**'s tree has them, and [its `ORIGIN.md`](../native/test/html5lib_tokenizer/ORIGIN.md) says where from. They are in the repository because CI has no checkout, and the source export holds only what a build reads. Run them from `$MITTO_WORKSPACE/chromium-<tag>/src`, where `mitto` is the repository's `native/`:

```bash
out/mitto/html_tokenizer_test mitto/test/html5lib_tokenizer mitto/test/html5lib_tokenizer_failures.txt
```

It runs each test once for each of its initial states, with its whole input in one piece and again one code unit at a time, and the two must give the same tokens and parse errors. It also checks the position that the tokenizer gives right after a start tag, which the tree builder hands a script element for the line and column its errors count from. [`native/test/html5lib_tokenizer_failures.txt`](../native/test/html5lib_tokenizer_failures.txt) lists the tests the tokenizer fails, under the reason for each. The program fails if a test it lists passes or one it does not list fails, and prints what it expected and what it got. `--print-failures` prints every test that fails in the form of the list.

The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the [sanitizer workflow](#sanitizer-builds-and-the-fuzz-target) run it too.

### The media query tests

`media_query_test` holds the case tables of Blink's `media_query_set_test.cc` and `media_query_evaluator_test.cc`, as the Engine Release has them, and sets up what a query reads as each Blink test sets up `MediaValuesCachedData`. It leaves out the tests that need a frame and its layout, the one of what a style sheet's cache depends on, and those of `@custom-media`, which need style sheets. It needs no files:

```bash
out/mitto/media_query_test
```

It prints each case that fails, with what it expected and what it got, and fails if any does. For Chromium 157.0.8103.39 all 712 cases pass. The release routine's [comparison of two releases](#compare-two-releases) shows when Blink changes those tests or the files that `native/css` ports, and their tables are copied again then. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

### The CSS parser's tests

`css_parser_test` holds the tests that Blink has of the files that `native/css` ports, as the Engine Release has them, as far as the Runtime has what they test: the tokenizer and its token stream, math functions, colors, CSS values and their serialization, sets of declarations, custom properties, `@supports` conditions, the declarations of a style attribute, rules, selectors, media features, an `img`'s `sizes`, the types of `attr()` and the syntax strings of `@property`. Those of what a style or the CSSOM makes of them, such as a selector's specificity, come with that. `style_sheet_rules_test.cc` beside them has sheets with the rules that Chrome 157's CSSOM gave for each, as [`style_sheet_text.h`](../native/test/css/style_sheet_text.h) writes them. They are in [`native/test/css`](../native/test/css), a file for each of Blink's, on a small stand-in for GoogleTest in [`native/test/unit_test.h`](../native/test/unit_test.h), so that only the fuzz build reads `//testing`. It needs no files:

```bash
out/mitto/css_parser_test
```

It prints each check that fails, with what it expected and what it got, and fails if any does. With an argument it runs only the tests whose name holds it, such as `css_parser_test CssTokenizer`, and fails if there is none. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

### The Content-Security-Policy tests

The library holds a frame's response to its `Content-Security-Policy` ([runtime.md](runtime.md#frames)), and the Page will hold its documents to theirs, with one port of the network service's parser and matching in [`native/content_security_policy.h`](../native/content_security_policy.h), [`native/csp_source.h`](../native/csp_source.h) and [`native/csp_source_list.h`](../native/csp_source_list.h), which links no more of `//net` than the Page program does. `content_security_policy_test` holds the cases of the network service's `content_security_policy_unittest.cc`, `csp_source_unittest.cc`, `csp_source_list_unittest.cc` and `csp_context_unittest.cc`, as the Engine Release has them, with Chrome 157's features: `CSPScriptSrcV2` off, so `script-src-v2` is no directive, and `ScriptSrcHashesV1` on. It has their cases of CSP Embedded Enforcement too: subsumption, the `csp` attribute's checks and `Allow-CSP-From`. Subsumption intersects each distinct source of two policies once and keeps each source that it gives once, where upstream takes each pair of sources and keeps a copy for each pair that gives it, which a few policies of overlapping sources would multiply past what memory holds, and its result is the same. It leaves out opaque fenced frames, which a Page does not have. It needs no files:

```bash
out/mitto/content_security_policy_test
```

It prints each check that fails, with what it expected and what it got, and fails if any does. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

### The Opaque Response Blocking tests

The library holds a Page's requests of mode no-cors to Opaque Response Blocking ([runtime.md](runtime.md#fetch)), with a port of the network service's in [`native/orb.h`](../native/orb.h), [`native/orb_sniffers.h`](../native/orb_sniffers.h) and [`native/orb_mimetypes.h`](../native/orb_mimetypes.h). `orb_test` holds the cases of the network service's `orb_impl_unittest.cc`, `orb_sniffers_unittest.cc` and `orb_mimetypes_unittest.cc` at the Engine Release, run as its test of ORB runs them, with a small stand-in for the checks of GoogleTest that they call:

```bash
out/mitto/orb_test
```

It prints each check that fails and fails if any does. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

### The Local Network Access tests

The library keeps a Page of the internet from the caller's machine and network ([runtime.md](runtime.md#local-network-access)), with a port of the network service's check in [`native/local_network_access_checker.h`](../native/local_network_access_checker.h) and [`native/ip_address_space.h`](../native/ip_address_space.h). `local_network_access_test` holds the cases of the network service's `local_network_access_checker_unittest.cc` and `ip_address_space_util_unittest.cc` at the Engine Release, where the library has what they test, and those of a response that came through a proxy or from the cache:

```bash
out/mitto/local_network_access_test
```

It prints each check that fails and fails if any does. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

### The web font decoder's tests

[`native/web_fonts`](../native/web_fonts) turns the file of a font that a page loads into one sfnt, as Blink's `DecodeWebFont()` does: OTS, which Chromium builds from `third_party/ots`, unpacks WOFF and WOFF2, writes the font anew with only what it understands or leaves to HarfBuzz, and refuses it otherwise, or if it unpacks to more than 128 MiB. The Page program does not call it yet. `web_font_decoder_test` takes the folder with the fuzz target's seeds:

```bash
out/mitto/web_font_decoder_test mitto/test/web_font_corpus
```

It checks that each whole font gives an sfnt with the tables that a font needs, and that the tables which HarfBuzz checks itself come out untouched, that halves of the files are refused, and that the decoder says of files that are no fonts what Chrome printed for them in Blink's web tests. It also holds the process's memory while the decoder refuses a WOFF2 of 856 bytes that unpacks to 129 MiB, once with its true size in its header and once with a small one: neither may take the memory first. The build job of each Host in CI runs it, and the `asan` and `ubsan` builds of the sanitizer workflow run it too.

The seeds in [`native/test/web_font_corpus`](../native/test/web_font_corpus) are copies, but for the last:

| Seed | What it is | Where it comes from |
| --- | --- | --- |
| `woff2` | WOFF2, TrueType outlines | `css/css-values/resources/IcTestFullWidth.woff2` of web-platform-tests |
| `woff_truetype` | WOFF, TrueType outlines and vertical metrics | `css/css-values/resources/ChTestShortZero.woff`, there too |
| `woff_cff` | WOFF, CFF outlines | `css/css-values/resources/ExTest.woff`, there too |
| `truetype_color` | TrueType with `COLR`, `CPAL` and `SVG` | `css/css-fonts/resources/colorization_SVG_COLR.ttf`, there too |
| `truetype_variable` | TrueType with a weight axis and layout tables | `css/css-text-decor/resources/UnderlineTest-VF.ttf`, there too |
| `collection` | Three TrueType fonts that share tables | [`native/test/sample_font/sample.ttc`](../native/test/sample_font), [our own](#the-fonts-test) |
| `woff2_bomb` | WOFF2 that unpacks to 129 MiB | fontTools, from `woff2` with a table `zero` of 129 MiB of zeros added |

The five copies from web-platform-tests are under its 3-Clause BSD License, and so is `woff2_bomb`, which is made from one of them: [`tests/wpt/wpt/LICENSE.md`](../tests/wpt/wpt/LICENSE.md) holds the text. The glyphs of `truetype_variable` are based on Roboto's, which are under the Apache License 2.0, as its `name` table says: [`tools/licences/Apache-2.0.txt`](../tools/licences/Apache-2.0.txt) holds that text.

## Build the Runtime

The **Runtime** runs a **Page**'s scripts in a process of its own, on the **Engine Release**'s V8 ([ADR-0008](adr/0008-v8-and-bindings-from-web-idl.md), [ADR-0009](adr/0009-a-process-for-each-page.md)). Its targets are in [`native/page`](../native/page) and [`native/bindings`](../native/bindings), and the group `//mitto:runtime` builds them. It exists only in a build directory that asks for it with the GN argument `mitto_enable_runtime`, which is off in [`tools/workspace/args.gn`](../tools/workspace/args.gn). [`tools/workspace/runtime_args.gn`](../tools/workspace/runtime_args.gn) turns it on, with the other arguments that the Runtime needs. The [source export](#build-from-the-source-export) carries what it reads, so it also [builds from there](#the-runtime-from-the-source-export), with no checkout. That build directory builds the Runtime and not the library, which `out/mitto` builds as before: [one of those arguments](#icus-data-and-v8s-snapshot) would clash with the library on Linux.

From `$MITTO_WORKSPACE/chromium-<tag>/src`, with depot_tools on your `PATH`, make a build directory of its own from both files and build it:

```bash
mkdir -p out/runtime
cat /path/to/mitto/tools/workspace/args.gn /path/to/mitto/tools/workspace/runtime_args.gn > out/runtime/args.gn
gn gen out/runtime --root-target=//mitto '--root-pattern=//mitto:*'
autoninja -C out/runtime runtime
```

On Windows, in PowerShell, with the checkout's ninja as for the native core:

```powershell
New-Item -ItemType Directory -Force out\runtime | Out-Null
Get-Content C:\path\to\mitto\tools\workspace\args.gn, C:\path\to\mitto\tools\workspace\runtime_args.gn | Set-Content out\runtime\args.gn
gn gen out\runtime --root-target=//mitto '--root-pattern=//mitto:*'
third_party\ninja\ninja.exe -C out\runtime runtime
```

A compile job of V8 needs far more memory than one of the library, and ninja runs as many jobs as the machine has cores, plus two. On a Mac with 16 GB, a build at that default took about 14 GiB with the system's compression of memory, and left the other programs on the machine with almost nothing, so build V8 there with about 5 jobs, such as `autoninja -j5 -C out/runtime runtime`, or on a larger machine.

This builds:

- `mitto_page`, the Page program, `out/runtime/mitto_page` and `mitto_page.exe` on Windows. The library starts it for each Page, with `--session=` and its end of the channel, and it then serves that Page's Session, as [runtime.md](runtime.md) describes. Given a script instead, it starts V8, runs the script in a new context, then the event loop until no task is ready and no timer, idle callback or scheduler task waits, and prints what the script returns, as `String()` writes it, or for a promise what it was fulfilled with. A script that throws, or whose promise is rejected or never settles, makes it print why to standard error and exit with 1. What a timer or a microtask throws goes to standard error, and the program goes on. `--version` prints V8's version. Each context has a `Window` for its global object and the interfaces that the Runtime implements, such as `Document`, `Element` and `EventTarget`, with Chrome's members and messages, and a `document`: about:blank's, or with `--html=MARKUP` before the script, the one that the HTML parser builds from that markup ([runtime.md](runtime.md#the-document)). `--viewport=WIDTHxHEIGHT` gives the window's viewport that size in CSS pixels; without it the viewport is 0 by 0. With `--worker` before the script instead, the context is a dedicated worker's, with a `DedicatedWorkerGlobalScope` for its global object, the interfaces that Chrome exposes there, and no document. With `--paint-worklet` it is that of a paint worklet of such a window, with a `PaintWorkletGlobalScope`. A script of `-` makes it read the script from standard input, for one longer than a command line holds: Windows' takes 32,767 characters. Scripts and markup are UTF-8, also on Windows, where the program reads its command line in UTF-16. `--enable-blink-features=` and `--disable-blink-features=`, before the script, turn runtime-enabled features on and off by name, as in Chrome ([runtime.md](runtime.md#runtime-enabled-features)). A Session's Page takes neither, nor `--html=`: its features come in its start message. `--js-flags=` gives V8 flags after the Engine Release's and the Persona's, as Chrome's option of that name does ([V8's flags](#v8s-flags)).
- `html_tree_builder_test`, which runs html5lib's tree construction tests against the HTML parser's tree builder in [`native/dom`](../native/dom): see [The tree builder's tests](#the-tree-builders-tests).
- `dom_test`, which runs Blink's tests of which rules apply to an element: see [The tests of computed style](#the-tests-of-computed-style).
- `fonts_test`, which checks the fonts that [`native/fonts`](../native/fonts) finds and the widths that it gives against what Chrome made of them, and runs Blink's tests of shaped text and of [`native/text`](../native/text): see [The fonts' test](#the-fonts-test).
- `style_test`, which runs Blink's tests of computed style against [`native/style`](../native/style): see [The tests of computed style](#the-tests-of-computed-style).
- `layout_test`, which runs Blink's tests of layout, and others of the box tree, against [`native/layout`](../native/layout) and [`native/geometry`](../native/geometry): see [The tests of layout](#the-tests-of-layout).
- `libraries_test`, which links and calls the libraries of [`native/libraries`](../native/libraries/BUILD.gn) that the Runtime's layout builds on, such as Skia's paths, so that a file which the source export lacks stops the build. It takes no arguments, and CI runs it on every Host.
- The Web IDL database, `out/runtime/gen/mitto/bindings/web_idl_database.pickle`: see [below](#the-web-idl-database).
- The bindings, which the bindings generator writes from the database into `out/runtime/gen/mitto/bindings`, with a listing of every interface and member it plans, `web_idl_listing.txt`, and the generator's own test, which checks that it refuses an extended attribute it does not know ([runtime.md](runtime.md#the-bindings)). The generator reads the whole database on every build, so a construct it does not handle stops the build with a message that names it.
- The style generator's listing of Blink's CSS data, `out/runtime/gen/mitto/css/css_properties_listing.txt` ([runtime.md](runtime.md#the-style-generator)). A json5 file that declares a parameter the generator does not know stops the build with a message that names it.

```text
$ out/runtime/mitto_page --version
15.7.112.23
$ out/runtime/mitto_page 'typeof WebAssembly'
object
$ out/runtime/mitto_page --html='<title>A</title><p class=x>Hello' 'document.querySelector(".x").outerHTML'
<p class="x">Hello</p>
```

[`tests/test_page_program.py`](../tests/test_page_program.py), [`tests/test_page_bindings.py`](../tests/test_page_bindings.py) and [`tests/test_page_document.py`](../tests/test_page_document.py) run the program that `MITTO_PAGE_PROGRAM` names, and skip without it. CI runs them on every Host, against the program in the wheel that it installs ([In CI](#in-ci)), and on Linux against builds of the program with AddressSanitizer and UndefinedBehaviorSanitizer ([Sanitizer builds](#sanitizer-builds-and-the-fuzz-target)).

The build needs one thing from the checkout that the native core does not: the profiles by which Chrome's releases lay out V8's builtins, about 20 MB, which [`tools/workspace/bootstrap.py`](../tools/workspace/bootstrap.py) fetches with V8's own `v8/tools/builtins-pgo/download_profiles.py`, as a hook of Chromium's `DEPS` does when `checkout_pgo_profiles` is set. That setting would also fetch Chrome's own profiles for its compiler, which nothing here reads.

### The tree builder's tests

The HTML parser's tree builder follows the HTML Standard's tree construction, and Blink's where Blink differs ([runtime.md](runtime.md#the-tree-builder)). [`native/test/html5lib_tree`](../native/test/html5lib_tree) holds html5lib's tree construction tests, from the same copy of html5lib as the tokenizer's, and [its `ORIGIN.md`](../native/test/html5lib_tree/ORIGIN.md) says where from. Run them from `$MITTO_WORKSPACE/chromium-<tag>/src`, where `mitto` is the repository's `native/`:

```bash
out/runtime/html_tree_builder_test mitto/test/html5lib_tree mitto/test/html5lib_tree_failures.txt
```

A test passes when it builds the tree it expects. One that builds another tree is fine only if [`native/test/html5lib_tree_failures.txt`](../native/test/html5lib_tree_failures.txt) lists it, under the reason for each: the tests where Chrome builds another tree than the test expects, which the tree builder builds too. The program fails if a test it lists passes, or if one it does not list fails, and prints what it expected and what it got. A test that says `#script-off` runs with the parser's scripting flag off, as for a document of no window, and the others with it on, as for a Page's document. A fragment attaches no declarative shadow roots, as `innerHTML`'s attach none. For Chromium 157.0.8103.39, 1,672 of the 1,700 tests pass, and 28 are listed. `--print-failures` prints every test that fails in the form of the list. It runs the parser on V8's C++ heap, as the Page program does, and links the same data.

These tests are html5lib-python 1.1's. The Engine Release's tree holds a newer copy of html5lib's tests in `third_party/blink/web_tests/html5lib/resources`, with what Chrome built for each beside them in `../generated/run-*-data-expected.txt`, which says where it fails. The program runs that copy too, with an empty list of failures, which shows what the tree builder builds where the two copies differ: on 2026-11-15, 1,773 of its 1,778 tests passed, and of the 5 that failed, one builds the tree that Chrome's results there record, and four expect a `selectedcontent` that the select element fills, which the parser does not. Chrome's results there come from its web tests, which turn on Blink's features that are experimental too, such as `InputInSelect`, so a test that Chrome fails there for one of those passes.

The build job of each Host in CI runs it, and the `runtime-asan` and `runtime-ubsan` builds of the [sanitizer workflow](#sanitizer-builds-and-the-fuzz-target) run it too.

### The fonts' test

`fonts_test` checks the Machine's fonts ([runtime.md](runtime.md#fonts-and-text)) against what Chrome on Windows 10 and on Windows 11 made of them, which [`native/test/fonts`](../native/test/fonts) holds in a file for each: the widths of text in each family at several sizes, weights and styles, with spacing, with kerning or ligatures off, and on Windows 11 with features turned off or on by `font-feature-settings`, its height in vertical lines, upright, mixed and on its side, each Arabic letter as it joins others, the metrics of lines and of the units `ex`, `ch` and `ic`, the face that a family, a weight, a width and a style take, also by the names that fonts have in other languages, the widths of emoji sequences and of characters that no font has, and the face that draws each character of the fonts on a page that has no font for it. Its other tests need no such file: Blink's own, those of a page's own faces, and [`installed_names_test.cc`](../native/test/fonts/installed_names_test.cc), which holds what the Machine says of 146 families' names to what `document.fonts.check()` said in the [Baseline](baselines.md) of a page. Run it from `$MITTO_WORKSPACE/chromium-<tag>/src`:

```bash
out/runtime/fonts_test mitto/test/fonts/windows_10.json
out/runtime/fonts_test mitto/test/fonts/windows_11.json
```

It prints how many cases of each kind come out as Chrome's, and the first that do not, or all of them with `--all`. `kKnownGaps` in [`fonts_test.cc`](../native/test/fonts_test.cc) has how many of a kind are known not to on each Windows, for the widths and the heights of text at each scale, for the reasons that [runtime.md](runtime.md#fonts-and-text) gives, and the program fails if it finds more or fewer, or a width that differs in another family, text or setting than those, or if the file lacks such a kind. It needs neither V8 nor a document, and runs in seconds.

Before that, the program runs the tests that Blink has of the files that [`native/text`](../native/text) ports, and of those in `native/fonts` that cut text into runs by script and by orientation, shape it, also from top to bottom, cut, join and justify shaped text and break it into lines, as the Engine Release has them. They are in [`native/test/text`](../native/test/text) and beside the files of cases, with the same small stand-in for GoogleTest as [the CSS parser's tests](#the-css-parsers-tests), and shape text in Windows 11's fonts, whichever file the program gets. Left out are the tests of what Chrome has turned off, such as ICU's way to capitalize a word, and those that need a hyphenation dictionary or a font of Blink's own.

[`tools/fonts/expected.py`](../tools/fonts/expected.py) writes the cases from the folder that `python -m tools.fonts collect` filled on a Windows machine, in the [release routine](releasing.md#the-fonts-numbers). The cases in the repository are those at the scale 1. `--scales` writes those of other scales too, of which a change to how text is measured should try all:

```bash
uv run python -m tools.fonts expect OUT /absolute/path/to/cases.json --chromium "$MITTO_WORKSPACE/chromium-<tag>/src" --scales 1,1.25,1.5,2
```

`--fonts=FOLDER` shapes the text by the font files of a folder, as for a caller who has [copies of Windows' own](runtime.md#fonts-and-text), such as a Windows machine's `C:\Windows\Fonts`. Then the program fails if more cases differ than are known to without the files, if one does that is exact without them, or if the folder has none of the files:

```bash
out/runtime/fonts_test --fonts=/absolute/path/to/fonts mitto/test/fonts/windows_11.json
```

Windows' fonts can't be in the repository, so each run also shapes text by a small font of our own, [`native/test/sample_font/sample.ttc`](../native/test/sample_font), which the program holds with its numbers: letters that change with their neighbours, joined forms that Unicode has no characters for, a letter that English has its own glyph for, a glyph for a variation sequence, one for upright text, heights of its own there, and a weight axis. It checks the widths and the heights with the file, without it and with another file of the same size, and reads the file cut short, with changed bytes and with damaged vertical metrics. [`tools/fonts/sample.py`](../tools/fonts/sample.py) makes the font and takes its numbers from it, and `tests/fonts/test_sample.py` checks that both are what it writes, where fontTools is installed:

```bash
uv run --group fonts python -m tools.fonts sample native/test/sample_font
```

CI runs it where it runs the tree builder's tests.

### The tests of computed style

`style_test` holds the tests that Blink has of the files that [`native/style`](../native/style) ports, as the Engine Release has them, as far as they need no document: lengths and their calculations, colors that wait for `currentcolor`, custom properties, `ComputedStyle` with its builder, what a CSS length computes to, rule sets and cascade layers, the cascade with its priorities, `var()` and `revert`, fonts' sizes, easing functions, and what each kind of value does to a style ([runtime.md](runtime.md#computed-style)). It has more for what the Runtime does in its own way, such as the layers of custom properties and the groups that styles share, and holds Chrome's own style sheets to the number of rules that each has. They are in [`native/test/style`](../native/test/style), on the same stand-in for GoogleTest as [the CSS parser's](#the-css-parsers-tests), and need no files, as the font that they measure is the sample that [`fonts_test`](#the-fonts-test) has too:

```bash
out/runtime/style_test
```

It prints each check that fails, with what it expected and what it got, and fails if any does. With an argument it runs only the tests whose name holds it. CI runs it where it runs the tree builder's tests.

`dom_test` is the same for Blink's tests that need a document, which it parses from HTML on a C++ heap of V8's: what selectors apply to pseudo-elements, to parts and in shadow trees, which rules an element collects in which order, the styles that they give it, what brings those up to date, held at random changes against a renewal of every style, and what Chrome changes in them for the element's kind and place. Its tests of boxes check which ones a document gets, and that after each change they are the same as in a tree that is made anew. A table is laid out after random changes too, as one that is new. Blink's tests of blocks, floats and lines in columns lay a flow out piece by piece, each as high as a column. Those of columns themselves, with their spanners, their balance and the positioned boxes in them, lay out a document with a box that has columns. It also makes the tree of a calculation of the Typed OM that a page nests as deep as it likes, and runs Blink's tests of the geometry interfaces' matrices and of the timing and the keyframes of [animation effects](runtime.md#web-animations), with some for the clock of a document's animations, which need the heap alone or not even that. For [Web Cryptography](runtime.md#web-cryptography) it holds the parameters of algorithms to the messages of Blink's own tests, and the hashes of `native/webcrypto` to Chromium's vectors, in [`native/test/webcrypto`](../native/test/webcrypto). For [media types](runtime.md#media-types) it runs Chromium's cases of codec strings and WebRTC's of the codecs of a call, in [`native/test/media`](../native/test/media). The others are in [`native/test/dom`](../native/test/dom), and it runs as `style_test` does.

### The tests of layout

`layout_test` holds the tests that Blink has of the files that [`native/geometry`](../native/geometry) and [`native/layout`](../native/layout) port, as the Engine Release has them, as far as they need no document: `LayoutUnit`, sizes, rects, sides and their writing modes, the exclusion space, constraint spaces, how lengths become sizes, relative offsets, how a size is spread over buckets, blocks with their margins and floats, flexible boxes, grids and the ranges and sets of their tracks, when a box keeps its last result, the items that a block's lines are made of, and the offsets in its text ([runtime.md](runtime.md#layout), also for [lines of text](runtime.md#lines-of-text)). The places that the tests of flexible boxes check are those that Chrome for Testing 157.0.8103.79 gave the same boxes, as Blink's tests check what DevTools shows of them. Those of grids are those of Blink's dumps of the fragments. Where Blink's tests write markup, those of text parse it and make the boxes from its `style` attributes and a few styles that Chrome has for elements, those of grids make them with styles that the cascade gives CSS text, and the others make the boxes by hand. Positioned boxes have no layout yet, so the tests check where they would go with no insets. Others, not Blink's, make box trees by hand and check the anonymous boxes in them, what contains a positioned box, which marks a change leaves, the box of each kind of element, what a layout leaves on the boxes, what `text-transform` makes of a text and of the parts that `::first-letter` cuts it into, how a block's text breaks into lines and where and how high the lines are, how they are justified, cut with an ellipsis and trimmed, vertical lines and combined text, the columns, annotations and overhang of ruby, where `text-autospace` puts space, with the widths of the fonts measured rather than written down, what the block keeps of its lines and the places and overflow that gives, scrollbars, the scrollable overflow, and the simplified layout. They are all in [`native/test/layout`](../native/test/layout), and run and print as [the tests of computed style](#the-tests-of-computed-style) do:

```bash
out/runtime/layout_test
```

### The check of V8's C++ heap

V8's collector frees an object of its C++ heap once nothing that it can see holds it ([runtime.md](runtime.md#what-the-bindings-run-on)). It does not look into the buffer of a `std::vector`, so a list of plain pointers there holds nothing, although it reads like any other. Such code compiles, and its tests pass unless a collection happens at just the wrong moment. So the bindings, every target that builds on them and [`native/webcrypto`](../native/webcrypto) compile with `blink-gc-plugin`, the check that Blink and V8 are built with, which the workspace's Clang brings on every Host. [`native/bindings/BUILD.gn`](../native/bindings/BUILD.gn) turns it on, and a finding stops the build:

```text
error: [blink-gc] Disallowed collection 'vector<mitto::Node *>' found; 'Node' is a garbage-collected type. Use heap collections to hold garbage-collected objects.
```

It reports each field, variable and parameter taken by value that is a `std::vector`, a map or a set of collected objects, of pointers to them or of `cppgc::Member`s, a `raw_ptr` or `raw_ref` to one, and, unless its class is for the stack alone, a field that is a `std::array` of pointers to them or a `std::optional` or `std::variant` with one or with a struct that has a `Trace()`. In their place:

| For | Write |
| --- | --- |
| A list that a function returns or a parameter takes by value | A `HeapValueVector` of `cppgc::Member`s, or of structs with a `Trace()` ([`heap_value_vector.h`](../native/dom/heap_value_vector.h)) |
| A list that an object on the heap keeps | The same, or a `HeapVector` or `HeapDeque`, which cannot be copied, or a `WeakHeapVector` or `WeakHeapSet`, which hold their items weakly ([`heap_vector.h`](../native/dom/heap_vector.h), [`heap_deque.h`](../native/dom/heap_deque.h)). The object's `Trace()` names it |
| A list that an object outside the heap keeps, or a callback | A `std::vector` of `cppgc::Persistent`, or of `cppgc::WeakPersistent` |
| A parameter that only reads a list | A reference to it |
| A `raw_ptr` or `raw_ref` | A `cppgc::Member` in an object on the heap, a `cppgc::Persistent` or `cppgc::WeakPersistent` in one outside it, and a plain pointer in a class that is for the stack alone, which `CPPGC_STACK_ALLOCATED()` marks |
| A `std::optional` of a pointer | A pointer that may be null |

New code starts with these. A plain list, map or set is fine inside one function where something else in sight holds its objects, such as the tree that a walk goes through, and where speed or a lookup by address asks for it. Then it gets an exception, whose reason names what holds them, or says that nothing is allocated on the heap meanwhile:

```cpp
CPPGC_PLUGIN_IGNORE("|node| holds the nodes above it.")
std::vector<const Node*> passed;
```

Only a review checks the reason, and "It is safe" is none. A tree no longer holds what a script took out of it, so a reason that names a tree needs that no script runs meanwhile. An exception stands before a variable, a field or a class, where it covers every field, and not before an expression. None reaches the containers of `//base` and Abseil that keep a standard one inside, such as `base::flat_map`, whose finding is in Chromium's header: use a `std::map` or `std::unordered_map` with an exception there.

The check also looks at the classes. It wants each field that holds something named in `Trace()`, and recognises `visitor->Trace(items_)` but not `items_.Trace(visitor)`, so write the first everywhere. A struct with a `cppgc::Member` that is neither on the heap nor for the stack alone says `CPPGC_DISALLOW_NEW()`, and a collected class with a `cppgc::Persistent` needs an exception that says when it lets go.

Three things are not obvious in a class ported from Blink. Its `DISALLOW_NEW()` is `CPPGC_DISALLOW_NEW()` here, while `STACK_ALLOCATED()` and `CPPGC_STACK_ALLOCATED()` are the same to the check. Its `SelfKeepAlive` is a `cppgc::Persistent` to the object itself, whose exception names the function that clears it, once the context goes at the latest. And its `Trace()` may read nothing that changes later but what it traces, which the check does not see: V8 marks on a thread of its own while the Page's code runs, so a plain field that decides what to trace is a data race. Blink leaves the items of some lists to its main thread for that reason, and the lists above do not.

It does not see V8's own handles in a standard container, a `std::deque`, most of the containers of `//base` and Abseil, or a list that is used without being declared, such as one that a loop takes straight from a function. So it does not replace the [sanitizer builds](#sanitizer-builds-and-the-fuzz-target). It adds about 7 % to the CPU time of compiling these files, as measured in CI on Linux.

### V8's settings

V8 builds with the settings that Chrome's releases build it with on 64-bit desktops ([ADR-0008](adr/0008-v8-and-bindings-from-web-idl.md)). Chrome's releases come from official builds, and Chromium's tree keeps the GN arguments of its official builder for each OS in `infra/config/generated/builders/ci/<os>-official/gn-args.json`. For Chromium 157 they are `is_official_build = true`, the OS and the CPU, and a few that only say how the build runs on Google's machines. Everything else that V8 builds with follows from those, by V8's own defaults in `v8/gni/v8.gni` and `v8/BUILD.gn`, so the Runtime's build takes the same defaults for the same CPU and OS. Where V8 decides by `is_official_build`, which the library's build leaves off, `runtime_args.gn` sets what an official build would.

| Setting | Value | Where it comes from |
| --- | --- | --- |
| Turbofan, `v8_enable_turbofan` | On | `v8/gni/v8.gni`: on unless in V8's lite mode, which only Chrome on iOS without Blink and on tvOS turns on |
| Maglev, `v8_enable_maglev` | On | `v8/BUILD.gn`: with Turbofan, on x64 and arm64 |
| Sparkplug, `v8_enable_sparkplug` | On | `v8/BUILD.gn`: unless V8 is built without compilers, `v8_jitless`, which follows lite mode |
| WebAssembly, `v8_enable_webassembly` | On | `v8/gni/v8.gni`: unless in lite mode |
| DrumBrake, V8's interpreter of WebAssembly, `v8_enable_drumbrake` | Off | `v8/gni/v8.gni`: only tvOS turns it on |
| Pointer compression, `v8_enable_pointer_compression`, in a cage that isolates share | On | `v8/gni/v8.gni`: on x64 and arm64. The cage follows it in `v8/BUILD.gn` |
| The external code space, `v8_enable_external_code_space` | On | `v8/BUILD.gn`: with pointer compression in a shared cage, on x64 and arm64 |
| V8's sandbox, `v8_enable_sandbox` | On | `v8/BUILD.gn`: with pointer compression in a shared cage and the external code space |
| cppgc's caged heap, `cppgc_enable_caged_heap` | On | `v8/BUILD.gn`: on x64 and arm64 |
| `Intl`, `v8_enable_i18n_support` | On | `v8/gni/v8.gni`. The program gives it ICU's whole data file, [as Chrome does](#icus-data-and-v8s-snapshot) |
| Temporal, `v8_enable_temporal_support` | On | `v8/gni/v8.gni`: everywhere but in Node.js |
| The startup snapshot in a file of its own, `v8_use_external_startup_data` | On | `v8/gni/v8.gni`: everywhere but iOS. The program holds that file |
| Builtins laid out by profiles, `v8_enable_builtins_optimization` | On | `v8/gni/v8.gni`: with Chrome's PGO, which official builds use on Windows, macOS and Linux (`build/config/compiler/pgo/pgo.gni`). Set in `runtime_args.gn` |
| V8's logging, `v8_logging_level` | 0: a failed check ends the process without a message | `v8/BUILD.gn`: 0 in official builds. Set in `runtime_args.gn` |
| V8's helpers for fuzzers, `v8_wasm_random_fuzzers` | Off | `v8/gni/v8.gni`: off in official builds. Set in `runtime_args.gn` |
| Instance types and layouts of V8's objects from metagen, `v8_use_metagen` | Off, from Torque | On in Chrome, as `v8/gni/v8.gni` has it. Set in `runtime_args.gn`: see below |

[`tools/workspace/v8_settings.py`](../tools/workspace/v8_settings.py) checks this on the Host it runs on, in the workspace's checkout, and [the release routine](releasing.md#2-check-out-the-new-engine-release) runs it on each:

```bash
export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
uv run python -m tools.workspace.v8_settings
```

It asks gn what V8 compiles with under `args.gn` followed by `runtime_args.gn`, and under the arguments of the Host's official builder: the defines of V8's code, of its builtins, of cppgc and of V8's platform, and the arguments of `mksnapshot`, which writes the builtins. The official builder's arguments go in without those that only say how the build runs and how much debug information it keeps, and with `chrome_pgo_phase = 0`, because Chrome's own profiles for its compiler are not in the checkout and only change how the compiler lays out code that it has anyway. Without them `v8_enable_builtins_optimization` would follow PGO off, so it stays on there as in Chrome. The script prints every difference, and exits with 1 if there is one. It accepts three, which `DIFFERENT_ON_PURPOSE` in the script explains: `OFFICIAL_BUILD`, which an official build defines for all of Chromium and which in V8 only decides whether its compiler keeps the names of its operators for debugging; `USE_GLIB=1`, which Chrome's Linux build defines for all of Chromium because it links GLib, which `args.gn` leaves out of the library and so of the Page program, and which no code of V8 reads; and `V8_USE_METAGEN=0`, below. For Chromium 157.0.8103.39 it found no other difference on any Host. Without the three settings of `runtime_args.gn`, it reports each of them, `V8_ENABLE_BUILTINS_OPTIMIZATION`, `V8_LOGGING_LEVEL` and `V8_WASM_RANDOM_FUZZERS`, and the profile that `mksnapshot` reads.

The one setting that differs from Chrome's is where V8's build takes the instance types and the layouts of V8's objects from. Chrome's build reads them from V8's headers with metagen, which loads `third_party/llvm-libclang`. Metagen asks gn for the flags it reads those headers with, by `gn desc` over all of Chromium's build graph, without the two switches above, and under `args.gn` that graph does not generate on Linux: `ui/gtk` asserts that GIO is on, and `args.gn` turns it off for the library. The source export also holds none of the build files that such a `gn desc` reads, on any Host. So `runtime_args.gn` takes them from V8's Torque compiler, as V8's build did before metagen, and as it still can while it moves to metagen (`v8/src/objects/instance-types-gen.h`). For Chromium 157.0.8103.39 on macOS, a Page program built each way was the same in every section, and V8's snapshot and builtins (`snapshot_blob.bin` and `gen/v8/embedded.S`) were the same byte for byte.

The script compares with the official builder of the Host's own OS, because the Page program is built for that OS as Chrome is. The three official builders differ only in their OS and CPU, and in arguments that only say how their builds run.

What differs from Chrome's renderers is outside V8's build: the flags that a renderer gives V8 when it starts, what Blink sets up on the isolate of its main thread, Blink's own snapshot of a context, and PartitionAlloc. The next three sections say what the Page program does of each, and what a page sees of it.

### V8's flags

V8's flags belong to the process, and each Page is a process of its own, so a Page sets them before V8 starts, as Chrome's renderer does. `SetEngineV8Flags()` in [`native/page/v8_flags.cc`](../native/page/v8_flags.cc) sets those that Chrome's own code sets in every renderer of the Engine Release, in its order, and turns on V8's trap handler for WebAssembly, as `RenderProcessImpl()` does. A later flag overrides an earlier one, so the flags of a Persona, which its variations seed's field trials set, go after these. The program's `--js-flags=`, Chrome's option of that name, adds flags last, separated by commas.

| Flag | Where Chrome's renderer sets it | What a page sees |
| --- | --- | --- |
| `--optimize-for-size`, for a Machine of 2 GiB | `RenderProcessImpl()` in `content/renderer/render_process_impl.cc`, on a low-end device, which `base::SysInfo::IsLowEndDevice()` says a desktop with at most 2048 MiB is | V8 trades speed for size. It also implies `--max-semi-space-size=1`, so a 2 GiB Machine's `jsHeapSizeLimit` is 1 GiB and 3 MiB, where three semi-spaces of 16 MiB would make it 1 GiB and 48 MiB |
| `--enable-sharedarraybuffer-per-context` | `RenderProcessImpl()` again, while `features::kSharedArrayBuffer` is off, as by default | `SharedArrayBuffer` only in a context that Blink's callback allows, one that is cross-origin isolated, as a document whose COOP and COEP isolate it is ([runtime.md](runtime.md#cross-origin-isolation)). Any other has none, as a page of Chrome without them has none. A shared `WebAssembly.Memory` still gives one, as in Chrome |

`gin/v8_initializer.cc` sets nothing of its own. Its `SetFeatureFlags()` turns each `V8Flag_` feature that a field trial or the command line overrides into a flag of the same name, in the order of the features' names, with its parameters after it, and each of Chrome's own `kV8` features in `gin/gin_features.cc` into its flag only when one overrides it. So the flags that a variations seed sets differ from one seed to the next, and belong to the Persona, whose Chrome Release's seed they come from ([#219](https://github.com/darionxt/mitto/issues/219)). `chrome://version/?show-variations-cmd` of a start after the seed has come lists the features that its field trials override, in `--enable-features` and `--disable-features`, and their parameters in `--force-fieldtrial-params`.

Chrome's renderer sets other flags only where a Page never is: `--noturbo_verify` and its kin in builds whose DCHECKs are on; flags for switches of `chrome://flags` and for features that only a field trial or the command line turns on, such as `--liftoff` and `--future`; and what `--js-flags=` gives. `SetFlags()` sets `--use_strict` only for an isolate in strict mode, which a renderer's is not.

### What Chrome's renderer sets up on its isolate

Beside V8's flags, [`native/page/page_isolate.cc`](../native/page/page_isolate.cc) and the program's console give V8 what gin and Blink give the isolate of a renderer's main thread, and what a page sees of it:

- **The heap's limits.** `gin::IsolateHolder` works them out from the machine's memory with `ResourceConstraints::ConfigureDefaults()`, so `jsHeapSizeLimit` of `performance.memory` and `console.memory` follows the memory: half of it for the old generation, at most 4 GiB on a 64-bit desktop, and three semi-spaces of up to 32 MiB, or of 1 MiB on a low-end device, so 4,395,630,592 bytes from 8 GiB up. A Page works them out from the memory of its Session's Machine, in GiB, which [its start message](runtime.md#the-messages) carries, and the command line from 8 GiB, the memory of the most common Machine. A Machine's memory is a power of two, where Windows reports a little less than a machine has, so a Page's limit for 2, 4 or 8 GiB is a little higher than most machines of that size show.
- **`Atomics.wait()`** throws `TypeError: Atomics.wait cannot be called in this context` on a main thread, as `V8PerIsolateData` makes the isolate refuse it.
- **WebAssembly.** V8 puts `WebAssembly.compileStreaming()` and `instantiateStreaming()` on `WebAssembly` only when the embedder tells it how to read a Response, which [`native/page/wasm_response_extensions.cc`](../native/page/wasm_response_extensions.cc) does as Blink's `v8_wasm_response_extensions.cc` does, with Blink's checks and messages. `new WebAssembly.Module()` and `new WebAssembly.Instance()` refuse more than 8 MB on a main thread with Blink's `RangeError`. WebAssembly's custom descriptors are on for a context only with the runtime-enabled feature `WebAssemblyCustomDescriptorsV2`, which is experimental and off. And V8's trap handler is on, as `features::kWebAssemblyTrapHandler` has it on 64-bit desktops ([above](#v8s-flags)), so a memory's bounds are guard pages rather than checks, which shows only in timing and in how much address space each memory takes.
- **`Error.isError()`** is true for a `DOMException`, through `SetIsJSApiWrapperNativeErrorCallback()`.
- **`Temporal.Now`** reads a clock coarsened to 100 microseconds, as Blink's `V8Initializer::InitializeContext()` sets it for a context that is not cross-origin isolated, and to 5 for one that is, each with a `TimeClamper` of its own, as `performance.now()` has one. Without it, V8 would read the platform's clock, coarsened to 5.
- **`console.memory`, `console.context()` and `console.createTask()`** come from V8's inspector, as in Chrome, which the Page starts as Blink does for each isolate. `memory` comes only for a context that the embedder says is a window's, and gives Blink's `MemoryInfo`, bucketized ([runtime.md](runtime.md#what-chrome-adds-beyond-the-idl-files)).

What Blink's other callbacks decide is a Known Gap until the Runtime has the feature behind it: `import()` and `import.meta` with module scripts (M8), Content Security Policy's `eval` and WebAssembly checks, which allow everything as for a page without a policy, and access checks across frames.

### Blink's context snapshot and PartitionAlloc

Chrome's renderers on Windows, macOS and Linux make each window's context from Blink's own V8 snapshot, `v8_context_snapshot.bin`, which `tools/v8_context_snapshot` writes at build time from a context with the objects of `Window`, `WindowProperties`, `HTMLDocument`, `Document`, `Node` and `EventTarget` ([`third_party/blink/renderer/bindings/modules/v8/v8_context_snapshot_impl.cc`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/blink/renderer/bindings/modules/v8/v8_context_snapshot_impl.cc)). The Page program makes its contexts from V8's own snapshot and its templates instead. What a page can see of that difference is the order of properties: the snapshot holds only the members that are always there, and Blink installs the others on each context's objects afterwards, in `InstallConditionalFeatures()`. The bindings generator follows that order ([runtime.md](runtime.md#how-the-generator-works)). The snapshot holds the same objects with the same attributes, names, `length`s and source text that templates make, and the generator runs with `--predictable` only to write the same file each time. The Runtime's `WebAssembly`, `console`, `Atomics` and `chrome`, and the global object's members around `chrome`, have the order of Chrome 157's, which the tests in [`tests/test_page_renderer.py`](../tests/test_page_renderer.py) hold.

Chrome allocates its memory with PartitionAlloc, which the library leaves out (`use_allocator_shim = false` in `args.gn`) and the Page program inherits. V8 itself still puts its `ArrayBuffer`s into PartitionAlloc, as in Chrome (`v8_enable_partition_alloc`, which follows the shared cage). Blink gives V8 allocators of its own for `ArrayBuffer`s, which take from PartitionAlloc's partition for them inside V8's sandbox (`third_party/blink/renderer/core/typed_arrays/array_buffer/array_buffer_contents.cc`), where a Page's V8 uses its own allocator inside its sandbox. Both give zeroed memory, and a page sees an allocator only when an allocation fails: `new ArrayBuffer()` of more than the allocator and the machine allow throws `RangeError: Array buffer allocation failed` in both, at a size that follows the machine. That size is not compared, as nothing of the machine is.

### ICU's data and V8's snapshot

The Page program holds ICU's whole data file, `third_party/icu/common/icudtl.dat`, 10.8 MB, and V8's startup snapshot, `snapshot_blob.bin`, which V8's build writes next to it. [`native/page/embed_data.py`](../native/page/embed_data.py) writes each into an assembly file while the program builds, as [`native/make_icu_data.py`](../native/make_icu_data.py) does for the library. When it starts, the program gives ICU its data with `udata_setCommonData()` and V8 its snapshot with `v8::V8::SetSnapshotDataBlob()`, as Chrome's renderers do with the files that the browser maps for them, so ICU and V8 read the same bytes as in Chrome.

They go inside the program rather than beside it as files for two reasons. The Page process opens no files of its own, so that Chromium's sandbox can hold it before the Runtime ships ([ADR-0009](adr/0009-a-process-for-each-page.md)), and the program then needs neither a file nor a handle from the library to start. And the wheel then ships one more file, not three. The data costs the same either way: the wheel compresses it, and the system maps it into memory from the program's file as it would from a data file, once for all Pages.

The library still holds only the few items of ICU's data that its own code reads ([ICU's data](#icus-data)). The Page program links no part of the library, and the library links no part of V8.

`runtime_args.gn` also gives ICU's build its stub data and the copy of the data file in the build directory, which `args.gn` turns off for the library. V8's `mksnapshot` runs during the build, links ICU and reads ICU's data from the file next to it, as in Chromium's own builds, and the stub gives it the symbol that ICU looks up its data by. The library defines that symbol itself (`//mitto:icu_data`). On macOS and Windows the linker then leaves the stub out of the library, but on Linux Chromium's build links a shared library with `--whole-archive`, so every object of ICU's static library goes into it, the stub's too, and the two clash. That is why a Runtime build directory does not build the library.

### The fonts' numbers

[`native/fonts/data`](../native/fonts/data) holds the numbers that a Page measures text with, as text, one folder for each version of Windows ([persona.md](persona.md#the-fonts)). [`native/fonts/make_font_data.py`](../native/fonts/make_font_data.py) packs the folders into one binary table while the program builds. A program holds it as the Page program holds ICU's data, and reads it where it lies, with nothing to parse or copy at its start. The Page program and `fonts_test` each hold it. The glyph of a character and the advance of a glyph are each read in two steps, however many a font has, and pages of equal advances are in the table once. The table is 6.9 MB, and 2.0 MB compressed, as in a wheel: 5.3 MB and 1.4 MB for Windows 11 alone, so Windows 10 adds 1.6 MB and 0.6 MB.

A list that two faces share is in the table once, and so is each table of kerning classes, whichever Windows the faces are of. So a file that both have adds little more than a row for each of its faces. The folders are each whole all the same, so that a new file in one changes nothing in the other. The script's docstring and its `FACE` give the order of the numbers, and `VERSION` changes with that order. `tests/fonts/test_font_data.py` packs the committed numbers, reads the table back and compares it with the text.

The library holds no numbers, but it reads the caller's [copies of Windows' font files](runtime.md#fonts-and-text) for its Pages, and knows them by a list of each file's SHA-256, size and number of faces. [`native/fonts/make_font_list.py`](../native/fonts/make_font_list.py) writes that list while the library builds, from the `list.json` of each folder, so a new folder needs nothing more. `tests/fonts/test_font_list.py` checks it.

`fonts_test` [checks what the Page makes of the table](#the-fonts-test).

### The Page program stands alone

`mitto_page` links V8, ICU's code and the parts of `//base` it uses, and not the library. The library exports only its C API, and V8's API is C++, so the program could only reach V8 through the library if the library exported it, with its own copy of libc++ and everything else that Chromium builds. The library would also grow by all of V8 for every caller who never opens a Page. The cost is that the two each hold their own copy of the code they share, such as `//base` and ICU's code.

The library builds as before: its target, its sources and `args.gn` are unchanged, and nothing of the Runtime is in its build graph while `mitto_enable_runtime` is off. On macOS, where the linker leaves the stub out, a library built in a Runtime build directory was also compared with one from `args.gn` alone, section by section as [a build from the export](#make-the-source-export) compares its library with its slice's. They were the same, with the same 20 exports and the same size.

### The Web IDL database

[`native/bindings/BUILD.gn`](../native/bindings/BUILD.gn) builds Blink's Web IDL database, as Blink's `web_idl_database` target in `third_party/blink/renderer/bindings/BUILD.gn` does: it runs Blink's `collect_idl_files.py` on Blink's lists of IDL files in `idl_in_core.gni` and `idl_in_modules.gni`, and then `build_web_idl_database.py` on the result, with `runtime_enabled_features.json5`. Blink's own targets cannot be used as they are, because their visibility leaves out everything outside Blink. They also read the IDL files that only Blink's tests see, such as those of `internals`, which a page never has and which Blink generates from files of its own, so this database leaves them out. That includes `core/timing/internals_profiler.idl`, which Blink lists with the files of pages but which only adds to `Internals`, so that the database cannot be built without Blink's tests. For Chromium 157.0.8103.39 it reads 2,177 of the 2,237 IDL files under `third_party/blink/renderer`: 864 of Blink's core and 1,313 of its modules. Of the others, 54 are for Blink's tests, 4 for Android's WebView, 1 for ChromeOS alone, and 1 is in no list of Blink's build. The database file is 12.9 MB. The [bindings generator](runtime.md#the-bindings) reads it. Its build reads each of these IDL files and Blink's scripts with the modules they import, so a source export made from a build of the Runtime carries them all.

### Times and sizes

Measured for Chromium 157.0.8103.39, each from an empty build directory:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Machine | 16 threads | 10 cores | 16 threads |
| Cold build of `runtime` in `out/runtime` | 15 minutes | 25 minutes | 22 minutes |
| Steps | 4,441 | 4,473 | 4,415 |
| `mitto_page` as built | 236.27 MB | 60.22 MB | 44.70 MB |
| `mitto_page`, stripped as the wheel strips the library | 42.21 MB | 40.73 MB | 44.70 MB |
| `mitto_page`, stripped and compressed with deflate | 16.08 MB | 15.22 MB | 16.98 MB |
| Build directory | 2.3 GiB | 1.5 GiB | 2.4 GiB |

Of the stripped program, ICU's data is 10.8 MB and V8's snapshot 0.37 MB. A wheel that carried the program would grow by about its compressed size, nearly three times what the wheel is today. On Linux the program needs only glibc and libgcc from the system, as `ldd` shows, like the library. On Windows, as for the library, the program holds no debug information to strip: it is in `mitto_page.exe.pdb` beside it, 301 MB. Sizes are in MB of 1,000,000 bytes.

The bindings of the interfaces that have no C++ class, about a thousand, are tables of data ([runtime.md](runtime.md#how-the-generator-works)). Measured on macOS arm64 against `main` at d5bac4c, from the same export: they add 1.11 MB to `mitto_page` as built, 0.81 MB stripped, of which 0.69 MB is constant data, and 0.13 MB compressed with deflate. The generator takes about 3 seconds with or without them, and their eight files compile in about half a second each. The tables of types, dictionaries and operations by which Known Gaps convert their arguments ([runtime.md](runtime.md#what-a-known-gap-does)), with the code that reads them, add 1.65 MB more as built, 1.01 MB stripped and 0.18 MB compressed, and about a second of compiling.

### What the Runtime costs

What the Runtime adds once a release ships it ([roadmap](roadmap.md), M10), as measured in CI at the end of M6:

- **The wheel** grows by the Page program, compressed, from 6.2, 5.6 and 6.7 MB to 23.5, 21.7 and 24.7 MB on Linux, macOS and Windows, and its symbols archive is then 34.5, 45.1 and 60.5 MB ([Build a wheel](#build-a-wheel)). The Linux wheel needs glibc 2.27 instead of 2.26.
- **The release workflow** builds from nothing, and the Runtime's build took 57 to 107 minutes after the library's in CI ([In CI](#in-ci)). Its whole job would take about as long as CI's from nothing, 84 to 164 minutes, so the build job's timeout of 90 minutes has to grow, as CI's is 240.
- **CI** builds it already. A native job from nothing takes 84 to 164 minutes, which the nightly run pays. One after a change in `native/` takes 11 to 18.5 minutes, and one with both builds cached 9.5 to 12.5, where a job with a cached library took 8 to 11 minutes before the Runtime.
- **The Actions cache** holds about 5.8 GB of the 10 GB that GitHub keeps for one set of `main`'s caches, where it held 2.9 GB without the Runtime ([In CI](#in-ci)).

## Build from the source export

A hosted runner has no room for a Chromium checkout, so the native core has a second way to build: from the **source export**, an archive of the files of Chromium that its build reads on each **Host**, with the patches already applied. It needs no workspace and no depot_tools.

Run this from the repository root, with a new directory on a path without spaces. It needs about 4.2 GiB there on Linux, 3.2 GiB on macOS and 4.7 GiB on Windows, including the build output, as well as `curl` and `tar`, which Windows brings: there the command takes them from `System32`, whatever else is on `PATH`. It took about 6 minutes on a 10-core Mac, one of them for the downloads, and about 10 minutes on a 16-thread Windows machine. macOS also needs the same Xcode as a checkout, and Windows the same Visual Studio and Windows SDK (see [Requirements](#requirements)). On Windows the longest path lies 198 characters below the directory, in the Runtime's build output, so a directory of up to 61 characters keeps every path within Windows' limit of 260.

```bash
uv run tools/workspace/export.py build /absolute/path/to/new/directory
```

On Windows, in PowerShell, with a short path such as `C:\ex`:

```powershell
uv run tools/workspace/export.py build C:\ex
```

The command:

1. downloads the archive that [`tools/workspace/source_export.json`](../tools/workspace/source_export.json) names and checks its hash, or uses a local archive given with `--archive`;
2. unpacks it as `chromium-<tag>`, with `src` next to an `export.json` that lists the toolchain;
3. on Windows, runs the export's `build/vs_toolchain.py`, Chromium's own script that picks the Visual Studio a build uses, and stops unless it finds one and the Windows SDK has the version that the script asks for. The script knows the SDK only by that version, so a missing SDK would otherwise stop the build later, with a message that does not say so;
4. downloads this Host's toolchain from Chromium's own storage and checks each package's hash;
5. links the repository's `native/` in as `//mitto`, a junction on Windows, and copies [`tools/workspace/args.gn`](../tools/workspace/args.gn), so that these two come from the repository and not from the export;
6. runs `gn gen --check`, so that an include that `gn check` refuses stops the build before it compiles anything;
7. runs `ninja`, says whether the library is the same as the one the export's slice built, as it is until `native/` changes, and prints the library's path.

Running it again continues where it stopped, and rebuilds what changed in `native/`. It refuses a directory that holds another export of the same release, so a new export needs a new directory. To run the tests against the library:

```bash
export MITTO_NATIVE_LIBRARY=/absolute/path/to/new/directory/chromium-<tag>/src/out/mitto/libmitto_core.so
uv run pytest
```

On macOS the file is `libmitto_core.dylib`. On Windows, in PowerShell:

```powershell
$env:MITTO_NATIVE_LIBRARY = 'C:\ex\chromium-<tag>\src\out\mitto\mitto_core.dll'
uv run pytest
```

### The Runtime from the source export

The same command builds [the Runtime](#build-the-runtime), the Page program and the Web IDL database, in `out/runtime`, from `args.gn` followed by `runtime_args.gn`, as in a checkout:

```bash
uv run tools/workspace/export.py build /absolute/path/to/new/directory --config runtime -j 5
```

`-j` sets how many build steps ninja runs at once, which by default is the number of cores plus two. V8's compile jobs need far more memory than the library's, so on a Mac with 16 GB build it with about 5. The command says whether `mitto_page` is the same as the one that the export's slice built, in the same way as for the library, and prints its path. The database is `out/runtime/gen/mitto/bindings/web_idl_database.pickle` beside it. The build of the library and the Runtime's can share one directory, each in its own build directory under `out/`, and then share the sources and the toolchain too.

Measured for Chromium 157.0.8103.39, in a directory where the library's build had run first:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Machine | 16 threads | 10 cores, `-j 5` | 16 threads |
| Build of `runtime` | 18.5 minutes | 20 minutes | 22 minutes |
| `out/runtime` | 2.3 GiB | 1.6 GiB | 2.4 GiB |

[CI](#in-ci) builds it the same way on every Host.

### Sizes

Measured for Chromium 157.0.8103.39, `mitto-chromium-157.0.8103.39-6.tar.xz`. The archive is the same for every Host: 38.7 MiB compressed, 310 MiB unpacked, 21,717 files. Of those, 19,240 are in every slice. The Windows slice alone adds 818, such as `base/win`, nasm, which BoringSSL's assembly needs there, and the Rust crates of Windows' API, the Linux slice alone 266 and the macOS slice alone 315, of which 23 are for every Host: the commit that named them came after the other two slices.

| Slice | Files | Unpacked |
| --- | --- | --- |
| Linux x86_64, from eight builds | 20,582 | 264 MiB |
| macOS arm64, from two builds | 20,577 | 263 MiB |
| Windows x64, from two builds | 20,116 | 288 MiB |

[The Runtime](#build-the-runtime)'s build reads 7,084 files that the native core's builds do not, 79 MiB unpacked, which make the archive 9.2 MiB larger than the 25.1 MiB of the export before it: V8, 3,122 files and 65 MiB, of which its two builtins profiles, `x64.profile` and `x64-rl.profile`, are 10.7 MB; Blink's IDL files and the scripts that read them, 2,229, with the Python projects that those scripts import, `tools/idl_parser`, ply, pyjson5, jinja2 and markupsafe; llvm-libc, 1,067; the Rust crates of V8's Temporal and libm, 547; and highway, fast_float, fp16 and dragonbox. The toolchain of Linux and macOS was measured for Chromium 157.0.8103.27, and is the same for 157.0.8103.39.

SQLite, in which the native core keeps the storage of pages, adds 53 files on every Host, 10.3 MiB unpacked, which make the archive 1.7 MiB larger than the 34.3 MiB of the export before it: Chromium's `sql/`, 36 files; `third_party/sqlite`, 13, of which SQLite's amalgamation `sqlite3.c` is 9.6 MB; the `.gni` of libprotobuf-mutator that `third_party/sqlite/BUILD.gn` imports, with that project's license and README; and the histograms of `sql/`, from which `sql/BUILD.gn` generates a header.

Blink's XML libraries, which the Page needs to read XML as Chrome does, add 188 files, 181 to 183 of them on each Host, 4.3 MiB unpacked, which make the archive 0.6 MiB larger than the 36.0 MiB of the export before it: libxml2, 105 files, of which its parser, `parser.c`, is 0.4 MB; libxslt, 53; and the Rust `xml` crate, 28, with Chromium's two build files for it. The patch `libxml-libxslt-visible-to-mitto.patch` lets `//mitto` depend on libxml and libxslt, whose build files let only Blink's targets see them.

What the Page's style, layout and fonts read adds 1,413 files on top, 17.3 MiB unpacked, which make the archive 2.1 MiB larger than the 36.6 MiB of the export before it: HarfBuzz, 362 files and 5.3 MiB, and the Rust crates of its other shapers, 661 and 9.2 MiB; Skia's paths with Chromium's configuration of Skia, 142; `ui/gfx/geometry`, 89; OTS, 82; Blink's CSS data with the scripts that read it and Chrome's user agent style sheets, 52; woff2, 19; and the emoji segmenter, 5. The Page program links HarfBuzz with the crates of its Rust shaper, `skrifa`, `read_fonts`, `font_types`, `bytemuck`, `core_maths` and `libm`, and the emoji segmenter, for its fonts; `ui/gfx/geometry`, whose sines and cosines `native/css` takes for `calc()`; and Skia's paths with the half of `ui/gfx/geometry` that uses Skia's types, for transforms. Blink's CSS data and the style sheets go into its build. The Page program does not link OTS and woff2 yet: [`native/web_fonts`](../native/web_fonts) does, in the native core's builds, for [its test](#the-web-font-decoders-tests) and its fuzz target. This is M9's one export. What M9 finds missing from it waits for the export of the next Engine Release, or is ported into `native/`.

| Toolchain package | Comes from | Linux x86_64: download | unpacked | macOS arm64: download | unpacked | Windows x64: download | unpacked |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Clang | Google Storage | 55 MiB | 325 MiB | 47 MiB | 303 MiB | 49 MiB | 224 MiB |
| Rust | Google Storage | 274 MiB | 1.41 GiB | 246 MiB | 1.28 GiB | 406 MiB | 2.41 GiB |
| Linux sysroot | Google Storage | 19 MiB | 221 MiB | | | | |
| `rc.exe`, the resource compiler | Google Storage | | | | | under 1 MiB | under 1 MiB |
| CPython, for build scripts | CIPD | 46 MiB | 152 MiB | 24 MiB | 82 MiB | 19 MiB | 51 MiB |
| mold, the Linux linker | CIPD | 12 MiB | 41 MiB | | | | |
| gn | CIPD | 4 MiB | 9 MiB | 1 MiB | 2 MiB | 1 MiB | 3 MiB |
| ninja | CIPD | under 1 MiB | under 1 MiB | under 1 MiB | under 1 MiB | under 1 MiB | under 1 MiB |
| Total | | 410 MiB | 2.14 GiB | 319 MiB | 1.66 GiB | 476 MiB | 2.68 GiB |

On Windows, Visual Studio and the Windows SDK come from the machine, as Xcode does on macOS: Chromium's own bots take them from a package that only Google's machines can download. The native core never runs `rc.exe` today, but gn's toolchain for Windows names it, and a resource file in `native/` would need it.

### Why the toolchain is not an asset

These packages come from Google Storage and CIPD, Chromium's package store, rather than from a release asset of ours. `DEPS` pins each of them for a Chromium release, they are the very packages Chromium's bots build with, and they stay available for old releases. An asset for each Host would fit within GitHub's 2 GiB limit, but it would only copy 300 to 500 MiB per Host and per **Engine Release** for no gain in what is checked: `export.json` records each package's SHA-256, and the build refuses anything else. If a package ever disappears from Chromium's storage, an asset can take over by changing its URL in `export.json`.

### In CI

A job per Host in [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) runs this command, runs it again with `--config runtime` in the same directory for [the Runtime](#the-runtime-from-the-source-export), [builds a wheel](#build-a-wheel) from the library and the Page program and runs `pytest` against the installed wheel. Since 2026-11-28 a job builds and others test ([The jobs of a Host](#the-jobs-of-a-host)). Builds on Linux and macOS are from 14 runs from a cold cache for Chromium 157.0.8103.27, and on Windows from two for 157.0.8103.39, and disk use is from the first. The range is mostly the runners: the same `native/` took 21 and 27 minutes on macOS. On Linux and macOS, the tests and the whole jobs are from the runs of 2026-11-08 and 2026-11-09, when the suite had about 6,800 tests. On Windows, the tests are from four runs, and each whole job from two.

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Runner | `ubuntu-latest`, 4 cores, 16 GB of memory | `xcode-27`, 3 cores, 7 GB of memory | `windows-2025-vs2026`, 4 cores, 16 GB of memory |
| Install of the Windows SDK | | | 1.7 to 2.8 minutes, in a job that builds |
| Build | 13 to 24 minutes, under one of them for the downloads | 14 to 28 minutes, under one of them for the downloads | 40 and 41 minutes, under one of them for the downloads |
| Tests | 7.5 to 9 minutes | 8 to 9.5 minutes | 10.5 minutes |
| Peak disk use of the job | 4.3 GiB, of which 4.1 GiB is the build's directory | 3.5 GiB, of which 3.2 GiB is the build's directory | 5.0 GiB on `D:`, of which 4.7 GiB is the build's directory, and 1.2 GiB on `C:` for the SDK |
| Disk free when the job starts | 86 GiB | 37 GiB | 147 GiB on `D:`, where the job works, and 31 GiB on `C:` |
| Whole job | 23 to 34 minutes | 25 to 37 minutes | 55 minutes, both times |
| Whole job with a cached library | 8 to 9.5 minutes | 8.5 to 10 minutes | 11 minutes |

The table above is from before the job built the Runtime. With it, on 2026-11-11, in one run from nothing and in runs that took the builds from the caches, on a branch whose pushes ran the job:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Build of the library | 21 minutes | 18 minutes | 24 minutes |
| Build of the Runtime, after it | 74 minutes | 83 minutes, with `-j 3` | 58 minutes |
| Build of the wheel with the Page program | 12 seconds | 11 seconds, or 50 when `dsymutil` reads the object files of a build that the job made | 20 seconds |
| Tests | 9 minutes | 9 to 9.5 minutes | 9.5 to 11 minutes |
| Whole job from nothing | 104 minutes | 112 minutes | 94 minutes |
| Whole job after a change in `native/page`, from `main`'s build directories | 11 minutes, of which the Runtime's build took 4 seconds | 13 minutes, the Runtime 8 seconds | 16 minutes, the Runtime 13 seconds |
| Whole job with both builds cached | 9.5 minutes | 10.5 minutes | 12.5 minutes |
| `out/runtime` | 2.3 GiB | 1.6 GiB | 2.5 GiB |
| Peak disk use of the job | 7.4 GiB | 5.7 GiB | 7.9 GiB on `D:` |
| Disk free when the job starts | 88 GiB | 36 GiB | 220 GiB on `D:` |

`main` built both from nothing after each of its five merges that changed `native/` on 2026-11-11, from facda21 to a100cdc, before [the nightly run](#what-main-a-pull-request-and-the-nightly-run-build) took that over. Under the nightly run's rules, its runs after the next two merges, 1660f0e and 0c6421e, at the end of M6, rebuilt only `native/` in `main`'s build directories. These are CI runs 42994403483, 43020992027, 43031593471, 43036686282 and 43058985034, then 43121997349 and 43155827086:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Build of the library from nothing | 16 to 23 minutes | 16 to 27 minutes | 24 to 42 minutes |
| Build of the Runtime from nothing, after it | 59 to 83 minutes | 79 to 90 minutes | 57 to 107 minutes |
| Tests | 8.5 to 9.3 minutes | 9.2 to 10.3 minutes | 9.4 to 11.6 minutes |
| Whole job from nothing | 84 to 116 minutes | 106 to 124 minutes | 93 to 164 minutes |
| After the merge of 1660f0e, from `main`'s build directories: the library, the Runtime and the whole job | 0.9, 1.0 and 12.3 minutes | 1.3, 0.8 and 13.5 minutes | 1.6, 1.4 and 17.7 minutes |
| After the merge of 0c6421e, the same | 0.6, 0.6 and 10.8 minutes | 1.2, 1.0 and 14.3 minutes | 1.7, 1.7 and 18.5 minutes |

So a job that builds from nothing, as the nightly run does, and as `main` and a pull request do after a change to `tools/workspace/`, takes 84 to 164 minutes: 94 to 112 in the run above, 84 to 164 in `main`'s runs of 2026-11-11, and 85 to 152 in a trial of the nightly run that day. The job's timeout is 240 minutes, and GitHub stops a job on a hosted runner after 6 hours. On Linux the job used at most 6.9 GiB of the runner's 16 GB of memory. On macOS the Runtime's build runs 3 steps at once, as many as the runner has cores: at ninja's default of 5, the build of the Runtime alone took 108 minutes on another runner of the same image, where the runner's 7 GB of memory never ran short enough to swap.

Since 2026-11-14 the job runs the tests from the installed wheel with `pytest -n auto`, a pytest-xdist worker per core: 4 on Linux and Windows, 3 on macOS. Run one at a time, they spent most of their time waiting on Pages and servers, and used about a quarter of one core. In `main`'s run 43590558630 and in three runs of the same tests in parallel, 43596090077, whose builds came from the caches, each with the same tests passed and skipped:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Tests, one at a time | 12.9 minutes | 15.2 minutes | 16.1 minutes |
| Tests, a worker per core | 3.8 to 4.2 minutes | 4.8 to 5.2 minutes | 5.5 to 6.5 minutes |

By 2026-12-25 that step took 49 minutes on Linux, 52 on Windows and 59 on macOS, and two tests of `tests/parity/test_parity.py` alone took most of it: each replayed every **Baseline**, one after the other, in one worker. Since then they are a test for each Chrome release, and replay eight of a Page's Baselines at once.

pytest runs with `--dist worksteal`, with which a worker that has no tests left takes some of another's. By default pytest-xdist hands the tests out in chunks, and one worker went on with several slow ones long after the others had ended. With 16 workers on a Linux x86_64 machine the whole suite took 721 seconds that way and 385 with `worksteal`, one run of each, with the same tests passed.

The tests marked `alone` time something by the wall clock: those of [`tests/test_asyncio_load.py`](../tests/test_asyncio_load.py) measure how late an event loop runs during 1000 requests or a large body, and one of [`tests/test_page_selected_content.py`](../tests/test_page_selected_content.py) times a copy of 200,000 children into a `selectedcontent` and `replaceChildren()` of 100,000 nodes in the Page program, which the job's step gives the installed one. Beside the other workers' tests, the operating system has the client wait for a CPU, and on 2026-11-14 a macOS runner's loop ran 0.64 seconds late, past the limit of 0.5. So a pytest-xdist worker skips them while other workers run beside it, and the next step of the job runs them by themselves, with `pytest -m alone`. Run them the same way after `pytest -n auto` on your machine, or run the suite without `-n`.

[`tests/good_tests.txt`](../tests/good_tests.txt) names the tests that caught a real error between 2026-11-25 and 2026-12-25: each failed in CI or before a push, on a fault that was then fixed. `pytest -m good` runs these alone. Whoever deletes or trims one first makes sure that another test catches the same fault, and a test that catches a new one joins the list.

On 2026-10-30 the Windows image had only the Windows SDK 10.0.26100, and Chromium 157's `build/vs_toolchain.py` asks for `10.0.28000.0`. So a Windows job that builds, and only such a job, first installs the SDK 10.0.28000.2270, unless the image already has that version. The installer comes from Microsoft's downloads page and is checked against its SHA-256. It installs only the feature for desktop C++ apps on x64, `OptionId.DesktopCPPx64`, which brings in 46 packages: the headers and libraries for x64 and x86 and the SDK's own tools, 1.2 GiB. The build needs nothing more. That took 1.7 to 2.8 minutes in three runs, downloads included, so the job installs the SDK each time rather than keeping its `10.0.28000.0` directories in the Actions cache, where they would take 1.2 GiB of the room that this repository's caches share, to save those two minutes at most. The version and the installer are pinned in [`.github/actions/install-windows-sdk/action.yml`](../.github/actions/install-windows-sdk/action.yml), which the [release workflow](#the-release-workflow) uses too, and change only when a new **Engine Release** asks for another SDK.

On Windows 11 22H2 and later, and on Windows Server 2025, the Windows of `windows-2025-vs2026`, `//net` asks Windows for a random source port before each TCP connect, with `SO_RANDOMIZE_PORT`, as Chrome there does (`kTcpPortRandomizationWin`). It does the same before it connects the UDP socket of each QUIC connection, on any Windows. Windows refuses about one such connect in 7,000 with `WSAENOBUFS`, however few ports are in use, or with `WSAEADDRINUSE` when the port it drew is still in TIME_WAIT towards the same server, which a request would report as `ERR_NO_BUFFER_SPACE` or `ERR_ADDRESS_IN_USE`. It refuses before it sends anything. So on Windows every Session makes its TCP and UDP sockets through [`native/connect_retrying_socket_factory.cc`](../native/connect_retrying_socket_factory.cc), which tries a connect that Windows refused so again, up to two more times, each with a new socket and so a new random port. A server sees one ordinary connect or QUIC handshake, and a request fails only where Windows refuses all three. Chrome there fails the request at once, which is the one way a Session differs from it here. The setting `refused_connects` of [`mitto.h`](../native/include/mitto/mitto.h), for tests, refuses connect attempts in the same way on every Host, so the tests of the retry run on each. Two made-up refusals leave a Session one attempt, which Windows can refuse in earnest, so there a test that makes up two asks once more after such an error, through [`tests/windows_refusals.py`](../tests/windows_refusals.py).

On `windows-2025-vs2026`, on 2026-11-09 and before the retry, 3 of 18 runs of the whole suite from the installed wheel failed, each with one or two requests that got `ERR_NO_BUFFER_SPACE`, and so did 2 of 18 runs with the range widened as below, one of them over QUIC. During those runs at most about 2,770 of the 16,384 dynamic ports were in use, and at each failure 13,800 or more were free, so the ports did not run out. TIME_WAIT lasts 120 seconds there, and Docker's services exclude 200 ports of the range, which made no difference once they stopped. A plain Python client saw about one refusal in 7,000 connects with the option, in each fifth of the range from empty to 90% full, about one in 138,000 with the range widened to 45,536 ports, and none in about 150,000 connects and binds without the option. With the retry, on 2026-11-10, 10 runs in a row of the release workflow's steps on `windows-2025-vs2026` passed, each with the Windows SDK installed, the native core built from nothing and every test run from the installed wheel.

The Windows job runs the same steps as the other Hosts, in Git's bash. Git for Windows sets `core.autocrlf` to true, which would check text files out with CRLF line ends, so the Windows jobs set it to false before the checkout, and every file has the bytes that the repository holds, as on the other Hosts.

The job keeps only the library, in the Actions cache: 21 MB on Linux, 6 MB on macOS and 28 MB on Windows, compressed. On Windows that includes the DLL's PDB, which the wheel's symbols archive holds. The key is the runner's name and a hash of `native/` and `tools/workspace/`, which holds the pin of the export. When none of that has changed, the job skips the build. A pull request can read the caches of `main` and its own, so one that changes neither directory uses the library that `main` built. One that changes either builds once, and `main` builds again after the merge.

A second cache keeps the build's directory, about 300 MB per **Host** and build, because what the export compiles to changes only with `tools/workspace/`. Its key is the runner's or the build's name and a hash of that directory. Each run of `main` that builds saves it, under a key that ends in the run's ID, and every later run on `main` and in a pull request restores the newest and rebuilds only what has changed in `native/` since. The last key to restore from holds only the first 40 characters of the hash. GitHub takes a cache whose whole key is one of the keys to restore from before a newer one that only starts with one: in a trial on 2026-12-25, a build on Linux so got `main`'s directory of a week before, saved under the bare hash, and compiled all of `native/`. In one trial, a change to one file in `native/` rebuilt 11 of about 4,000 objects on Linux and macOS. On Windows it rebuilt 27 of 4,082 steps, every object of `//mitto` and its links, in a minute and a half, and the whole job took 14 minutes. A change to `tools/workspace/` changes the key, so `main` and a pull request with that change build from nothing. A mistake in an incremental build shows in [the nightly run](#what-main-a-pull-request-and-the-nightly-run-build), which builds from nothing. CIPD packages are unpacked with a fixed file time, because ninja would otherwise rebuild what depends on them.

ninja goes by file times, and a checkout gives every file of `native/` the time of the checkout. So until 2026-12-25 each run compiled all of `//mitto` again, however little had changed: the 281 steps of the library and the 1,650 or so of the Runtime, in 15 minutes on Linux and 16 on Windows. [`tools/source_times.py`](../tools/source_times.py) gives ninja the times it needs. After a build, `record` writes a digest and a time for each file of `native/` into the build directory, which the cache keeps with it. Before a build, `restore` gives each file whose digest is the recorded one its recorded time, and any other file the time of now. So ninja compiles a file that differs from the last build, and what includes it, even where the new file is older than the old one. One case escapes it: when a header in `native/` takes the place of a generated one that is included by the same path, the old one is still in the build directory, and what included it is not compiled again. The nightly run, which builds from nothing, shows that. In a trial on 2026-12-25, five merges of that day, `d4293b1d3` to `fe6fc7e5f`, were built one over the other. Each changed `native/`. ninja reran no step of the library for any of them, and 415, 1,025, 7, 1,132 and 200 steps of the Runtime, in 8 seconds to 12 minutes on Linux and 20 seconds to 12 minutes on Windows. A change to a header that many files include still costs most of a whole build.

On Windows the key of a build directory also names the image's MSVC and the image, after the hash, as in `-msvc14.52.37025-image20261116.315.1`. Chromium's `build/toolchain/win/setup_toolchain.py` turns the directories that `vcvarsall.bat` sets into `-imsvc` and `-libpath` flags of every compile and link, and the directories of MSVC carry its version, so over a directory built with another MSVC ninja finds the commands changed and reruns every step. Until 2026-11-20 the key named neither. The runners then had two images at once: 20261103.298, with Visual Studio 18.11 and MSVC 14.51.36231, and 20261116.315, with 18.12 and MSVC 14.52.37025. `main` had saved its directories on the second, so a job on the first rebuilt all 4,058 of the library's steps and 5,240 of the Runtime's, in about 2 hours 50 minutes, while a job on the second rebuilt 85 and 781 ([#418](https://github.com/darionxt/mitto/issues/418)). Since then `main` has saved directories for each image. A run on an image that `main` has not built on yet restores `main`'s directories with the same MSVC, or else others of `main`'s with the same hash, and ninja rebuilds what differs. In a trial on 2026-11-20, a run on the second image with a change to one file in `native/` restored the directories saved before under the old key, and rebuilt 85 of the library's steps and 782 of the Runtime's, in 1.5 and 4.5 minutes, about as many as Linux and macOS rebuild after such a change. The Windows SDK stays out of the key: the job installs the version that the workflow pins, always at the same path, and ninja does not track the headers of the system. Linux takes its sysroot from the export, so the commands there name nothing of the image's, and its keys name neither.

On macOS the key of a build directory names the image too, after the hash, as in `-image20261123.0387.2`, but no MSVC. Chromium's build links Xcode's SDK into the build directory, so the commands name nothing of the image's, and until 2026-11-26 the key named no image. That day the `xcode-27` runners had two images at once: 20261104.0337, on which `main` had saved its directories on 2026-11-20, and 20261123.0387, with the same Xcode builds and SDKs. Over those directories a job on the first rebuilt 89 of the library's steps and 850 of the Runtime's, while a job on the second reran all 4,002 and 5,271, and its native job took about 2 hours 30 minutes rather than 35 ([#485](https://github.com/darionxt/mitto/issues/485)). Each image installs Xcode anew, and the build's inputs include the SDK's files: in a trial on the second image, `ninja -n -d explain` over those directories found the system module map, 520 of the library's outputs and 549 of the Runtime's older than the SDK's `SDKSettings.json`, dated 2026-11-23 there, and every other step depended on them. Since the key had not changed, `main` saved nothing, and every job on the new image built everything again. Since then `main` has saved directories for each image, as on Windows. A run on an image that `main` has not built on yet restores `main`'s directories of another image, or else those saved before the key named the image, and ninja rebuilds what differs, which after a new image can be every step. Each image's pair of directories takes about 670 MB of the cache, so while the runners move to a new image the cache holds two or three pairs, until GitHub evicts those that no run restores any more.

The Runtime is cached in the same two ways. The job keeps the Page program, with its PDB on Windows, which the wheel's symbols archive holds: 40 MB on Linux, 16 MB on macOS and 70 MB on Windows, compressed. Its key is `runtime-`, the runner's name and the same hash of `native/` and `tools/workspace/` as the library's, so it changes whenever anything that the Runtime builds from in this repository changes, as well as whenever the library's key does. `out/runtime` has a cache of its own, keyed like the library's build directory by a hash of `tools/workspace/` alone: 447 MB on Linux, 390 MB on macOS and 543 MB on Windows. `main` saves and later runs restore it in the same way. After a change in `native/page`, the Runtime then built in 6 steps, the compile of `mitto_page.cc` and the link among them.

On 2026-12-25 GitHub kept up to 30 GB of caches for the repository, which was full, and dropped those used least recently. One set of `main`'s build directories took 8.3 GB of it: 2.9 GB for the three Hosts, and 5.4 GB for the six [sanitizer builds](#sanitizer-builds-and-the-fuzz-target). Another 18 GB were 45 finished sanitizer builds, which no run had ever read, and which the sanitizers' jobs no longer save. Each push to `main` that builds adds a set of directories, so [`.github/workflows/build-directory-caches.yml`](../.github/workflows/build-directory-caches.yml) runs after each run of CI and of the sanitizers on `main`, and keeps only the newest directory of each key. It touches only `main`'s caches, and only those whose key starts with `native-objects-` or `runtime-objects-` and ends in a run's ID. The directories from before the keys had one stay, since a branch from then still restores them, until no run has used them for a week and GitHub drops them. Every run that builds restores `main`'s newest directories, so the caches that go first are those that no run reads. A pull request keeps only CI's library and Page program, about 180 MB for each commit that changes `native/`, and they go when it closes ([below](#what-main-a-pull-request-and-the-nightly-run-build)).

No cache keeps the export itself, so every job that builds downloads it from its release asset. Since it carries the Runtime it is 34.3 MiB rather than 25.1 MiB, so each such job downloads 9.2 MiB more, beside the toolchain's 319 to 476 MiB, and unpacks 79 MiB more into the build's directory. The library's caches do not grow from it: the library and `out/mitto` are what they were, because the native core's build reads the same files. A new pin changes `tools/workspace/`, though, so as with any new export each cache gets a new key, and the first build on each runner, on `main` and in the pull request that pins it, starts from nothing.

`xcode-27` is a preview image. Its default is Xcode 27.1 with the macOS 27.0 SDK, the SDK that Chromium's bots use. The Python jobs use it as well, because 9 of 90 jobs on `macos-latest` got no runner within 15 minutes and were cancelled, and none of 36 on `xcode-27` did.

#### The jobs of a Host

One job builds for each Host, and everything that needs only the wheel runs beside each other after it. The tests are in three parts, and `web-platform-tests` in three:

| Job | Waits for | What it does |
| --- | --- | --- |
| `Build on <runner>` | "What the push changes", when that runs | Restores the caches, builds the library and the Runtime and saves the caches, as above. Runs the C++ test programs of the build directories, such as html5lib's tokenizer tests and Blink's layout tests. Builds the wheel, and keeps three artifacts: `wheel-<runner>`, `notices-<runner>`, and `core-test-<runner>`, which holds the C test program |
| `Tests (1 of 3) on <runner>` to `Tests (3 of 3) on <runner>` | That build | Takes those artifacts, installs the wheel into a new environment, and runs its part of the tests from it and its part of the tests that run alone. The first also runs the tests of Pages through the C API, with the installed library beside the C test program |
| `Native core on <runner>` | Those three | Passes when all three have, on a Linux runner. A part that failed, was cancelled or was skipped fails it. Its last step is `Passed on <commit>` |
| `web-platform-tests (M8, 1 of 2) on <runner>`, `web-platform-tests (M8, 2 of 2) on <runner>` and `web-platform-tests (M9, whole) on <runner>` | That build, or on [a push that changes only the list](#a-push-that-changes-only-the-list-of-differences) that Host's reuse job | Installs the wheel and runs [web-platform-tests](wpt.md#in-ci), those of M8's directories in two parts or those of M9's parts. On macOS only `main` and the nightly run have them, as two jobs of which one waits for the other |

`pytest --shard K/N` runs one part of N of the tests, and `python -m tools.wpt run --shard K/N` one of web-platform-tests. [`tools/shards.py`](../tools/shards.py) decides by a checksum of the test's name, so each test is in exactly one part, in the same one on every Host, and a test that is added or removed moves no other.

On Linux and macOS `Native core on <runner>` is a check that `main` requires, so that job runs only once the build has passed. When the build fails, is cancelled or is skipped, the job is skipped under the expression in its name, and the check is not passed ([Which checks `main` requires](#which-checks-main-requires)). An artifact keeps no file modes, so the job of the first part makes the C test program executable again.

How long a Host's jobs take, in minutes, without what they waited for a runner. That is the longest chain of jobs that wait for each other: a build, its slowest part of the tests, and `Native core`:

| | Linux | Windows | macOS |
| --- | --- | --- | --- |
| Until 2026-12-25, one native job for each Host: the median of 21 runs of pull requests since 2026-12-20 | 65 | 79 | 81 |
| Now, when all of `native/` compiles | 31 | 40 | 31 |
| Now, over the build directory of the merge before: 868 of the Runtime's 1,650 or so steps | 20 | 27 | 29 |
| of that, the build | 11 | 15 | 17 |
| and the slowest part of the tests | 9 | 11 | 13 |
| Machine minutes of all of a Host's jobs, before | 100 | 135 | 124 |
| and now, over that build directory | 63 | 78 | 60 |

The rows of now are single runs on 2026-12-25, of `c64723516` over `fe6fc7e5f`. The times of macOS's tests are from the run that compiled everything.

GitHub runs at most 20 of this account's jobs at once, and at most five on macOS, where a job often waits longest. It cancels one that has waited 15 minutes for a runner, which fails the run. From 2026-12-15 to 2026-12-25 that alone failed 36 of 212 runs that ran to the end. So a pull request holds few macOS runners: one for the build, three for the tests and one for the Python job, which runs on one version of Python there and on Windows. It runs no `web-platform-tests` on macOS, and neither does a [full run](#a-full-run-of-a-draft).

What that leaves for `main` to find: in the 30 days to 2026-12-25, `web-platform-tests` failed on all three Hosts in 61 runs, and on macOS alone in 20. One of the 20 was a fault of mitto's, an order of custom properties that changed from run to run. 10 passed on the same commit when run again, and 9 were not run again. `main` runs them on macOS on each push, unless the run is cancelled or macOS has no runner for it. [The nightly run](#the-nightly-run) runs them too. When they fail, or get no runner, it opens an issue that names the job, and whoever triages that issue reads the job's log, as for any other failure of the nightly run. A night in which a job got no runner does not count as checked, so the next night runs again even if `main` has not moved.

### Sanitizer builds and the fuzz target

On Linux x86_64 the same export also makes the builds that look for memory bugs. Each one has its own directory under `out/`, so one directory can hold them all, and they share about 2.4 GiB of sources and toolchain there. macOS refuses them, because only Linux traces them.

```bash
uv run tools/workspace/export.py build /absolute/path/to/new/directory --config asan
```

| `--config` | Turns on | Also builds | Build directory |
| --- | --- | --- | --- |
| `asan` | AddressSanitizer and LeakSanitizer | | 1.9 GiB |
| `ubsan` | UndefinedBehaviorSanitizer | | 1.7 GiB |
| `fuzz` | AddressSanitizer and libFuzzer | `session_settings_fuzzer`, `request_options_fuzzer`, `cookies_fuzzer`, `socks5_auth_fuzzer`, `client_hints_fuzzer`, `sri_message_signatures_fuzzer`, `content_security_policy_fuzzer`, `orb_fuzzer`, `html_tokenizer_fuzzer`, `media_query_fuzzer`, `css_parser_fuzzer`, `css_selector_fuzzer`, `web_font_fuzzer`, `page_messages_fuzzer` | 2.2 GiB |
| `runtime-asan` | AddressSanitizer and LeakSanitizer | The Page program, the tree builder's test and the Web IDL database, as `runtime` does, instead of the library | 3.1 GiB |
| `runtime-ubsan` | UndefinedBehaviorSanitizer | The same | 2.7 GiB |
| `runtime-fuzz` | AddressSanitizer and libFuzzer | `html_tree_builder_fuzzer`, `xml_parser_fuzzer`, `xpath_fuzzer`, `xslt_fuzzer` and `loaded_font_fuzzer`, with V8, as the Runtime's args build them | 3.5 GiB |

Each of them stops at the first report.

The fuzz targets have a build of their own because Chromium's fuzzing builds define `FUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION`, which changes what BoringSSL does, so the library in that build is not the one that ships.

The tree builder's fuzz target, `html_tree_builder_fuzzer`, makes its nodes on V8's C++ heap as the Page program does, so it builds in `runtime-fuzz`, with `args.gn` followed by `runtime_args.gn` and the fuzz build's args, and V8's Perfetto tracing kept on as in the Page program, since a fuzzing build would switch V8 to tracing files of its own that the export does not hold. Its first byte picks a fragment's context element, from a list that reaches every insertion mode, or a document, which must get the same tree whole and in pieces, and whether the parser's scripting flag is on, and its seeds in [`native/test/html_tree_builder_corpus`](../native/test/html_tree_builder_corpus) start each insertion mode. `xml_parser_fuzzer`, built the same way, feeds XML to the readers of both [XML parsers](runtime.md#the-xml-parsers), libxml2 and the Rust xml crate: its first byte picks the reader, a document, which must get the same tree whole and in pieces of a size it picks too, save a document of libxml2's with an error whole or in pieces, whose errors follow what has come, and a document of the Rust crate with an error or with something after its root element, both of which pieces change in Chrome too (both parses still run for the sanitizers), or a fragment of libxml2's with one of three contexts, and its seeds are in [`native/test/xml_parser_corpus`](../native/test/xml_parser_corpus). `xslt_fuzzer`, built the same way, feeds a style sheet and a source to the code that drives libxslt for [`XSLTProcessor`](runtime.md#xslt): the sheet parsed and compiled as a processor's is, then applied with Blink's extension function, sort, security preferences and writer of the result. Its first byte takes the html method for a sheet that names none and gives the transform a parameter, a NUL ends the sheet, and its seeds are in [`native/test/xslt_corpus`](../native/test/xslt_corpus).

XPath's fuzz target, `xpath_fuzzer`, builds in `runtime-fuzz` too. Its first byte picks one of two documents, an XML document that the libxml2 reader builds, with namespaces, attributes, text, a CDATA section, a comment and processing instructions, or an HTML document with elements of each namespace that HTML's names treat apart, a context node in it, and a result type; the rest is an expression, which it parses as `document.evaluate()` does and evaluates, reading the result as its type allows. Its seeds in [`native/test/xpath_corpus`](../native/test/xpath_corpus) reach each axis and function, and its dictionary has the lexer's names and operators.

`loaded_font_fuzzer`, for the [files of a page's own fonts](runtime.md#fonts-and-text), builds in `runtime-fuzz` as well, since only the Runtime's args build the fonts. Its first byte picks the text's orientation, size and direction, and whether it asks for a place on the font's axes and for features; the rest is a font file, in which it shapes a text and takes the units and heights that layout asks for. Each must be a number, and the same from a second font of the file. A page's file goes through Chrome's sanitizer before that, which leaves the tables of rules, axes, colours and bitmaps as they are, and the fuzz target gives the file as it is. Its seeds in [`native/test/loaded_font_corpus`](../native/test/loaded_font_corpus) are the test fonts that a page loads, and some with a count or an offset that leads past its table's end. [`tools/fonts/loaded.py`](../tools/fonts/loaded.py) writes both:

```bash
uv run --group fonts python -m tools.fonts loaded native/test/loaded_fonts native/test/loaded_font_corpus
```

`runtime-asan` and `runtime-ubsan` add the sanitizer's arguments to [the Runtime](#build-the-runtime)'s, `args.gn` followed by `runtime_args.gn`, so each builds `//mitto:runtime` without the library in a directory of its own, as `runtime` does. Under UndefinedBehaviorSanitizer V8 turns on every check of `-fsanitize=undefined` for its own code, where Chromium picks a few (`v8/BUILD.gn`). The source export's Linux slice traces both. To run the Page program's tests against one of them:

```bash
export MITTO_PAGE_PROGRAM=/absolute/path/to/new/directory/chromium-<tag>/src/out/runtime-asan/mitto_page
ASAN_OPTIONS=detect_leaks=1 uv run pytest tests/test_page_program.py tests/test_page_bindings.py tests/test_page_document.py tests/test_page_media.py
```

To run the C test program against a local [capture server](capture.md), with `mitto_core_test` from the `asan` or the `ubsan` build:

```bash
export MITTO_CORE_TEST=/absolute/path/to/new/directory/chromium-<tag>/src/out/asan/mitto_core_test
ASAN_OPTIONS=detect_leaks=1 uv run pytest tests/test_core_test_program.py
```

Over each of HTTP/1.1, HTTP/2 and HTTP/3 it makes a request, cancels and releases one before and after its response, destroys a Session and exits the process with one running. It also makes a request that fails on the certificate, tries settings that are refused, fetches a missing intermediate, and destroys a Session and exits the process during such a fetch. A report fails the test, and the test shows it. Chromium's default options leave leak checks off, so the command turns them on. Python cannot load a sanitized library, because the sanitizers' runtime is linked into the program that starts.

To fuzz the code that reads a Session's settings, from the repository root, with new inputs going into a directory of your own. `request_options_fuzzer` does the same for a request's options, `cookies_fuzzer` for cookies, `socks5_auth_fuzzer` for what a SOCKS5 proxy answers, `client_hints_fuzzer` for what a server asks for, `sri_message_signatures_fuzzer` for a response's signatures and its `Unencoded-Digest` line, `content_security_policy_fuzzer` for a `Content-Security-Policy`, a response's lines or one value of a header or of a meta element, `orb_fuzzer` for the head and first bytes of a response that Opaque Response Blocking reads, `html_tokenizer_fuzzer` for HTML, `media_query_fuzzer` for what a page gives `matchMedia()`, `css_parser_fuzzer` for style sheets, `style` attributes and the conditions of `CSS.supports()`, `css_selector_fuzzer` for the selectors a page gives `querySelector()` and the like, `web_font_fuzzer` for the font files that a page loads, `page_messages_fuzzer` for what a Page sends its Session and what a Session sends its Page, and `html_tree_builder_fuzzer`, `xml_parser_fuzzer` and `xslt_fuzzer`, from `runtime-fuzz`, for the markup that the tree builder, the XML parsers and XSLT take, and `loaded_font_fuzzer`, from there too, for font files, with the files of that name:

```bash
mkdir corpus
ASAN_OPTIONS=detect_leaks=1 /absolute/path/to/new/directory/chromium-<tag>/src/out/fuzz/session_settings_fuzzer -max_total_time=60 -dict=native/test/session_settings_fuzzer.dict corpus native/test/session_settings_corpus
```

Give the targets from `runtime-fuzz`, but for `loaded_font_fuzzer`, `-detect_leaks=0` as well. They free V8's heap only once in many inputs, and libFuzzer looks for leaks after each input that leaves more allocations than it frees, until it has done so a thousand times. Each time takes a tenth of a second or more, so about two minutes of a run of five would go into that. The process still looks for leaks once as it ends, and fails if it finds one.

[`.github/workflows/sanitizers.yml`](../.github/workflows/sanitizers.yml) runs one job per build on `ubuntu-latest`. `main` runs all six when a push changes `native/`, `tools/workspace/` or the tests that they run, and [the nightly run](#what-main-a-pull-request-and-the-nightly-run-build) runs all six from nothing. A pull request that is ready for review runs `asan`, `ubsan` and `fuzz` when it changes `native/`, `tools/workspace/` or `tests/test_core_test_program.py`. It skips `runtime-asan` and `runtime-ubsan`, and runs `runtime-fuzz` only when it changes what that build fuzzes: the tree builder and the tokenizer that it runs, `native/dom/html_tree_builder.*` and `native/html/`; the XML parsers, `native/dom/libxml_tree_builder.*`, `native/dom/xml_tree_builder.*`, `native/dom/xml_dom_builder.*`, `native/dom/xml_errors.*` and `native/xml/`; the code that drives libxslt, `native/dom/xsl_style_sheet.*`, `native/dom/xslt_*` and `native/dom/xml_document_parser_scope.*`; what reads the files of a page's own fonts and shapes text in them, in `native/fonts`; the five fuzz targets with their dictionaries and seeds; or `tools/workspace/`. A change to `native/dom/BUILD.gn` alone does not count, since nearly every change to the Runtime touches it. The workflow's first job, which runs only on a pull request, reads this from the files that merging it would change. On 2026-11-20 each of the Runtime's three builds held a runner for 72 to 99 minutes on a pull request whose change `main`'s build directories did not cover, while one of `main`'s CI runs waited about two hours for runners. What a pull request skips, `main` builds on the push that merges it, and the nightly run from nothing. A draft runs none of them, and a push that changes only the list of differences runs them again as any push does, since they take 11 minutes and no required check waits for them. The workflow fuzzes each target for five minutes, or for one minute on a pull request, a target per core at once ([`.github/fuzz.sh`](../.github/fuzz.sh)), and keeps any input that crashed one as an artifact of the run. It fails too when a target gets through far fewer inputs a second than it should: next to each target's name stands the least. Builds reuse objects from `main` in the same way as in the job above. No run keeps the builds themselves in the cache, which took 2.2 to 2.5 GB for each commit of `main` in December 2026 and which no other commit could use. These jobs are not required checks, because they do not run on every pull request.

Builds of the native core are from two runs from a cold cache, and those of the Runtime from one, on 2026-11-11, when the sizes were measured too. `runtime-fuzz`'s are from two runs of a pull request from a cold cache, on 2026-11-13 and 2026-11-14, and its sizes from `main`'s first run. After a change in `native/page`, with `main`'s build directories, each of the Runtime's builds took under a minute, and their whole jobs about a minute.

| | `asan` | `ubsan` | `fuzz` | `runtime-asan` | `runtime-ubsan` | `runtime-fuzz` |
| --- | --- | --- | --- | --- | --- | --- |
| Build | 19 and 26 minutes | 17 and 20 minutes | 24 and 26 minutes | 63 minutes | 66 minutes | 66 and 89 minutes |
| Cached, compressed | 65 MiB | 41 MiB | 182 MiB | 89 MiB | 70 MiB | 109 MiB |
| Build directory in the cache | 426 MiB | 356 MiB | 622 MiB | 609 MiB | 536 MiB | 681 MiB |

#### Pages of a Session under UBSan

`runtime-asan` and `runtime-ubsan` build no library, and Python cannot load one that is built with a sanitizer. So they run only tests that start the Page program themselves, and skip those among them that open a Page through a Session: on 2026-12-31 `runtime-ubsan` ran about 9,300 of the 20,262 tests in `tests/test_page*.py`. [The nightly run](#the-nightly-run) runs all of them under UndefinedBehaviorSanitizer in a job of its own, `Pages of a Session under UBSan`, in [`nightly.yml`](../.github/workflows/nightly.yml). It installs the wheel that CI's Linux build made in the same run, puts the Page program of `runtime-ubsan` in the place of the wheel's, and runs every `tests/test_page*.py` and the tests outside them that open Pages: `test_header_order.py`, `test_native.py`, `test_range_order.py` and three files of the Parity Checks. A new `tests/test_page*.py` is part of it without an entry anywhere. AddressSanitizer has no such job.

The job stands in `nightly.yml` because its two programs come from two workflows that this one calls, and only the workflow that calls them can have a job wait for both. So nothing is built twice, and both programs are of the same commit. `runtime-ubsan` keeps its Page program as the artifact `page-program-ubsan` for two days, in the nightly run alone, and before its own tests: when one of those fails, this job still runs. It runs too when another job of CI or of the sanitizers has failed. When one of the two programs was not built, it fails at the download.

The Page program ends at the first report, which fails a test that still waits for the Page. A test that has its result by then passes, so UndefinedBehaviorSanitizer writes each report into a file, and a step after the tests prints the files and fails if there is one. Before the tests, the job looks for the sanitizer's handlers in the installed Page program, since the wheel's own would pass every test and check nothing. In a trial on 2027-01-01 with a deliberate overflow, the job failed on a test that waited for the Page, on the report of a Page whose test had passed, and with the wheel's own program before any test.

What stays out:

| Tests | Why |
| --- | --- |
| The 9 marked `alone` | They time something by the wall clock, which a sanitizer's build and the tests beside them hold up |
| The 160 of [`tests/test_page_process.py`](../tests/test_page_process.py) | They need the C test program, and are about processes that are killed and channels that close. CI's test jobs run them with the wheel's Page program |
| `web-platform-tests` | They hold a Page to Chrome's time limits, and compare with a list of what the wheel's Page program gives |

A test that skips itself on Linux, such as those that need a copy of Windows' fonts, skips here too. No test is left out for being slow otherwise, and no report is suppressed.

The tests run in three parts, split as [CI's are](#the-jobs-of-a-host), with a worker per core. In two trials on 2027-01-01, 20,554 passed without a report each time, and a part took 13 to 16 minutes, the three together 42 and 43 machine minutes, of which setting up took about half a minute each. The Parity Checks took an eighth of that.

To run some of these tests on Linux, put the library of `mitto` and the Page program of `runtime-ubsan` into one directory, since the library starts the program beside it:

```bash
cd /absolute/path/to/new/directory/chromium-<tag>/src/out
mkdir session-pages
cp mitto/libmitto_core.so runtime-ubsan/mitto_page session-pages
export MITTO_NATIVE_LIBRARY="$PWD/session-pages/libmitto_core.so" MITTO_PAGE_PROGRAM="$PWD/session-pages/mitto_page"
cd /absolute/path/to/mitto
UBSAN_OPTIONS=print_stacktrace=1 uv run pytest -n auto --dist worksteal tests/test_page_history.py
```

### What `main`, a pull request and the nightly run build

[`ci.yml`](../.github/workflows/ci.yml) and [`sanitizers.yml`](../.github/workflows/sanitizers.yml) run on each push to a pull request and to `main`. [`.github/workflows/nightly.yml`](../.github/workflows/nightly.yml) calls both with the input `from-nothing`, which turns off every cache of their native jobs and leaves out CI's Python jobs, which build nothing.

| | What the native jobs build | What they keep in the cache | A newer push |
| --- | --- | --- | --- |
| A pull request | Only what `native/` changed, in `main`'s build directories, or nothing when the pull request changes neither `native/` nor `tools/workspace/`. Of the sanitizer builds, `asan`, `ubsan` and `fuzz`, and `runtime-fuzz` only when it changes what that build fuzzes ([Sanitizer builds](#sanitizer-builds-and-the-fuzz-target)) | CI's library and Page program, until it closes | Cancels the runs of its earlier commits |
| `main` | The same, in the build directories of its last run, with all six sanitizer builds, and `web-platform-tests` on macOS too | The library, the Page program and the build directories, of which only the newest stay | Cancels nothing |
| The nightly run | Everything from nothing, on every Host and in each sanitizer configuration, with the same tests as `main` and [the tests of a Session's Pages under UBSan](#pages-of-a-session-under-ubsan), and fuzzes each target for five minutes | Nothing | Waits for the run before it |

A build from nothing catches what an incremental one can miss: a file deleted or renamed in the tree whose old output still sits in `out/`, a dependency that `BUILD.gn` does not declare but that the restored directory already holds, a generator whose inputs are not all declared, such as the bindings generator's scripts and IDL files, and file times that make ninja skip a step. Until 2026-11-11 `main` built from nothing after each merge that changed `native/`, which with the Runtime took about 2 hours a merge: `main`'s runs on that day took 113, 124 and 165 minutes on Linux, macOS and Windows, and three of them ran at once. That check now runs once a night, on what merged during the day, and pull requests, which always built incrementally, are as they were. In a trial on 2026-11-11, a push that changed a file of the library and one of the Page program restored `main`'s build directories and rebuilt 39 of the library's steps and 35 of the Runtime's, all of `//mitto`, and its native jobs took 11, 13 and 16 minutes on Linux, macOS and Windows, as a pull request's do.

A cache entry cannot be overwritten under the same key, so the key of a build directory ends in the ID of the run that saved it, and a run restores the newest whose key starts the same. Until 2026-12-25 `main` saved a directory once for each `tools/workspace/`, so `native/` drifted from it with every merge, and each run built all that had merged since.

#### The nightly run

The nightly run starts at 21:20 UTC, and by hand from the repository's Actions tab or with `gh workflow run nightly.yml`. GitHub may start a scheduled run late: the Sanitizers' daily run, set for 04:23 UTC until the nightly run replaced it, started 7 to 9 hours late in each of its six runs, from 2026-11-06 to 2026-11-11. Its first job asks the Actions API for the last run of the workflow on `main` whose builds ran to the end, whether they passed or failed, and compares that run's commit with `main`'s head. A run that waited for the one before it starts seconds after that one ends, before the API may list it as finished: in a trial, a run that started 3 seconds after the one before it ended did not find it. So the job first waits until every earlier run shows as finished. A scheduled run stops there when they are equal, so a failure is reported once and not every night until `main` moves. A run that was cancelled checked nothing and does not count, and neither does one whose first job failed and so built nothing, or one with a job that got no runner, such as the build on macOS, since what that job runs is still to be checked. A run started by hand always builds, which is how a failure that may be a flake is tried again. The run's summary links the commits merged since the last run that passed with its builds, since a run that skipped them passes too. In a trial on 2026-11-11 the whole run took 2 hours 34 minutes: CI's native jobs took 85, 103 and 152 minutes on Linux, macOS and Windows, and the sanitizers' 20 to 84, where `runtime-asan` took longest. On 2026-12-31 it took 3 hours 4 minutes. Since 2027-01-01 [the tests of a Session's Pages under UBSan](#pages-of-a-session-under-ubsan) start once CI's and the sanitizers' jobs have all ended, and take about 15 minutes more. They count like any other job: when they fail, the issue names them, and when one of them gets no runner, the commit does not count as checked, and the next night builds it again.

When a job fails or gets no runner, the run's last job opens an issue titled "Nightly build from nothing failed", with the label `needs-triage`. It names the run, its failed jobs and the commits merged since the last one that passed, where the cause lies. While that issue is open, a later failure adds a comment to it. GitHub also mails the person who last changed the workflow's `cron` line when a scheduled run fails, if their notification settings for Actions ask for it.

#### A full run of a draft

[`.github/workflows/full-run.yml`](../.github/workflows/full-run.yml) runs `ci.yml` by hand on a branch's head, such as a draft's, without marking the pull request ready for review: the build and the tests on each Host, `web-platform-tests` on Linux and Windows, and the Python jobs. It is how a session has the wpt results of its draft, and so the list that goes with its code, before the pull request is at the head of the queue.

```bash
gh workflow run full-run.yml --ref BRANCH
```

It starts by hand only, from the Actions tab or with the command above, and only on a branch of this repository, so a fork's code cannot run. It tests the branch's head as it is, not merged with `main`, so merge `main` first if it has moved. Its checks stand on that head as `Full run / Native core on ...`, which is not a check that `main` requires: only the run of a pull request that is ready counts for the merge. When the pull request is marked ready right after a green full run on its head, with `main` unmoved, that run takes the full run's results ([below](#a-pull-request-marked-ready-after-its-full-run)). It restores `main`'s caches and, on any branch but `main`, saves none of its own, not of the builds nor of uv, since only its branch could restore them.

A label on the pull request would be more visible, but CI would then start for every label on every pull request, and the run that a label starts is newer than the full run of a ready pull request, which GitHub then judges the required checks by. A run by the pull request's number would be `main`'s, with a pull request's code in reach of `main`'s caches and its checks on `main`'s commit.

#### A push that changes only the list of differences

A push to a ready pull request to `main` that changes nothing but [`tests/wpt/differences.json`](../tests/wpt/differences.json) follows a run whose wheels have already passed every test but web-platform-tests. So CI takes those wheels instead of building and testing them again, and the required checks pass after the tests that read the list, [`tests/test_wpt.py`](../tests/test_wpt.py) and [`tests/test_wpt_pages.py`](../tests/test_wpt_pages.py), have run from them on each Host. The job "What the push changes" decides, in a few seconds:

1. The merge commit under test merges into the commit that `main` is at now, which the job asks GitHub for. GitHub can start a run on an older merge commit, from before `main` moved, and by its files alone such a merge looks as if `main` had stood still.
2. The push changes only that file, from the head before it to the head after it, without moving it, deleting it or making it a link.
3. The pull request's last CI run on the head before it belongs to this pull request and this repository, not to a fork.
4. Each job of that run named `Native core on <Host>`, or the reuse job of that name, passed, and names the merge commit that it passed on, which is a merge of that head. Its last step names it, and GitHub's API gives it with the job's result.
5. That merge commit and the one under test now differ in that file alone. So every other file is as it was when the wheels were tested, `ci.yml` and the Python code of the tests included, and nothing that `main` has merged since changes one. A run that differed in anything else is a run of other code.
6. The wheels of the three Hosts are still there. The reuse jobs take them by the IDs that this job read, so a run that is run again later cannot put another wheel in their place.

Anything else runs everything, as it always did, and so does an API that does not answer. The job prints why, in its summary too. The merge commit that a job names is the only thing taken from the run itself, and it counts only if it merges the head that GitHub records for that run. So a run that another `ci.yml` made cannot stand in for this one: the push would then change `ci.yml` as well. A pull request from a fork always runs everything, and reuses nothing.

A run that got an older merge commit runs everything on that commit, since each job checks out the run's own. So it does not test the pull request with `main` as it is, and its checks pass all the same. The job says which commit of `main` it merges into and where `main` is: merge `main` into the branch for a run that tests the two together.

`web-platform-tests` runs on Linux and Windows from the same wheel, since its results are what the push is for. So do the Python jobs, and the sanitizers on a pull request that changes what they build. The reuse jobs read and write no cache of a build. The wheel goes on to this run's artifacts, so a second such push takes it from there. Should it be gone by the time a runner has started, the job is red, and running all the jobs again decides anew. The notices artifact, which only [merging the third-party notices](#third-party-notices) reads, stays with the run that built the wheel.

#### A pull request marked ready after its full run

At the head of the queue a draft merges `main`, gets a [full run](#a-full-run-of-a-draft) on its head, and is marked ready once that run is green. When `main` has not moved since, the pull request's merge commit holds the same files as that head, and the run that marking it ready starts would build and test again what the full run has just passed. So that run takes the full run's results instead: the build and test jobs are skipped, the reuse jobs pass `Native core on <Host>` with the full run's wheels, without installing or testing them, and `web-platform-tests` does not run again. Since they only move each wheel from that run to this one, they all run on Linux, and the check of macOS waits for no macOS runner. The job "What the push changes" decides, in a few seconds:

1. The merge commit under test merges the pull request's head into the commit that `main` is at now, which the job asks GitHub for as on [a push that changes only the list](#a-push-that-changes-only-the-list-of-differences), and holds the same tree as that head. So no file differs, `ci.yml` included, and `main` has nothing that the head lacks.
2. It takes the newest run of `full-run.yml`, started by hand, on this branch and on that head. A run by hand takes its workflows from the commit it runs on, so that run ran the workflows under test now.
3. Each job of that run named `Full run / Native core on <Host>` passed, and its last step names that head.
4. The wheels of the three Hosts are still there. The reuse jobs take them by ID, as on [a push that changes only the list](#a-push-that-changes-only-the-list-of-differences).

Anything else runs everything, as it always did: `main` has moved since the head merged it, the run got an older merge commit, the head has no full run (as after a push that followed one), a native job of the full run failed, was cancelled or is still running, a wheel is gone, or the API does not answer. The job prints why, in its summary too, and when it takes the full run's results, it links that run there. A pull request opened as ready, or reopened, runs everything, and so does a push to a ready pull request unless it changes only the list.

The required checks then stand on a merge commit whose tree is the one that the full run's native jobs built and tested, with the same `ci.yml`. The reuse jobs put the wheels into this run's artifacts and name the merge commit in their last step, as a native job does, so a later push that changes only the list finds them here and decides as before. The Python jobs run as on any ready pull request, and so do the sanitizers when the pull request changes what they build. The results of `web-platform-tests` for these files are the full run's.

#### Which checks `main` requires

`Native core on ubuntu-latest` and `Native core on xcode-27`, by name, from GitHub Actions. GitHub counts a job that a condition skips, or one that ends as neutral, as a pass of the check of its name. So no job that can be skipped may have one of those names without a matrix: a skipped job of a matrix keeps the expression in its name, `Native core on ${{ matrix.runner }}`, which no check asks for. Each build and reuse job, and each `Native core` job, has a matrix of one for this, and the job that a push does not use is skipped under that name. A `Native core` job runs only once its Host's build job has passed, so a build that fails or is cancelled leaves `Native core on <Host>` unpassed, and so does one that is skipped, unless the Host's reuse job takes its place. A build job for each Host is also what lets that Host's tests and `web-platform-tests` wait for that Host's build alone.

#### Concurrency and the pull requests' caches

A push to a pull request cancels the runs of its earlier commits in both workflows: their `concurrency` group is the pull request's number, with `cancel-in-progress`. A [full run by hand](#a-full-run-of-a-draft) has a group of its own for its branch, so a push does not cancel it, and a second one of the branch does. On `main` and in the nightly run the group is the run's own ID, so no run cancels or waits for another. Two nightly runs do not overlap: one started during another waits for it.

A cache that a pull request saves belongs to `refs/pull/<number>/merge`, and only that pull request's runs can restore it. When a pull request closes, merged or not, [`.github/workflows/pull-request-caches.yml`](../.github/workflows/pull-request-caches.yml) deletes them, as [GitHub's documentation](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manage-caches#force-deleting-cache-entries) shows. A pull request from a fork gets a token that can only read, so the workflow skips it, and GitHub evicts those caches a week after their last use. On 2026-11-11 the repository held 11.09 GB of the 10 GB that GitHub keeps, and that evening the caches of two merged pull requests took about 4 GB of it: each of their commits had saved about 640 MB of builds.

## Build a wheel

A wheel of mitto is for one **Host**. Its tag is `py3-none-PLATFORM`, and it holds the native library next to [`src/mitto/_native.py`](../src/mitto/_native.py), where the loader looks for it ([ADR-0003](adr/0003-c-abi-and-ctypes.md)). From the repository root, name a library built [from the source export](#build-from-the-source-export) or [in a checkout](#build-the-native-core):

```bash
MITTO_WHEEL_LIBRARY=/absolute/path/to/libmitto_core.dylib uv build --wheel
```

On Linux the file is `libmitto_core.so`. On Windows, in PowerShell:

```powershell
$env:MITTO_WHEEL_LIBRARY = 'C:\ex\chromium-<tag>\src\out\mitto\mitto_core.dll'
uv build --wheel
```

The build hook in [`tools/wheel.py`](../tools/wheel.py):

1. strips a copy of the library. On macOS it runs `dsymutil` and then `strip -x`, and checks that the copy's code signature still holds, because macOS on arm64 does not load a library whose signature does not. On Linux it runs `objcopy --only-keep-debug`, `strip` and `objcopy --add-gnu-debuglink`. A DLL holds no debug information to strip: its CodeView debug record names its PDB, `mitto_core.dll.pdb`, by file name alone, because Chromium's build links with `/pdbaltpath:%_PDB%`. The hook copies the DLL as it is, and takes the PDB of that name next to the library, once it has checked that the PDB's GUID and age are those the record names;
2. takes the wheel's platform from the stripped library: `macosx_X_0_arm64` from the `minos` of its `LC_BUILD_VERSION` on macOS, `manylinux_2_X_x86_64` from the highest glibc symbol version it needs on Linux, and `win_amd64` from the machine in its PE header on Windows. `auditwheel`, which checks manylinux wheels, has a policy for some versions of glibc only, and a version without one becomes the next version with one;
3. puts it into the wheel as `mitto/libmitto_core.dylib`, `mitto/libmitto_core.so` or `mitto/mitto_core.dll`;
4. writes what stripping removed into an archive next to the wheel, named after it: `mitto-<version>-py3-none-<platform>.symbols.tar.xz`. It holds the dSYM bundle on macOS, `libmitto_core.so.debug` on Linux and `mitto_core.dll.pdb` on Windows.

With `MITTO_WHEEL_PAGE_PROGRAM` naming [the Page program](#build-the-runtime) too, the hook also puts it into the wheel next to the library, as `mitto/mitto_page` or `mitto/mitto_page.exe`, stripped as the library is, and adds what stripping removed to the same archive: `mitto_page.dSYM`, `mitto_page.debug` or `mitto_page.exe.pdb`. CI's native job does that for its tests ([In CI](#in-ci-1)). Without the variable the wheel holds no Page program, and the [release workflow](#the-release-workflow) sets none, so a release's wheels stay as they were until the release that ships the Runtime ([roadmap](roadmap.md), M10). [`tests/test_wheel.py`](../tests/test_wheel.py) builds a wheel as the release workflow does, from a library with a Page program next to it, and checks that the wheel holds no Page program, and that the release workflow never names the variable. Run against an installed wheel, it also checks that the wheel holds a Page program only where `MITTO_PAGE_PROGRAM` names the one installed from it, as in CI.

Every wheel also holds `LICENSE` and the [third-party notices](#third-party-notices) of its library, [`THIRD_PARTY_NOTICES`](../THIRD_PARTY_NOTICES), in its `.dist-info/licenses` directory. `license-files` in `pyproject.toml` names both, and the wheel's `METADATA` lists them in `License-File` lines.

Without `MITTO_WHEEL_LIBRARY` the build stops, so that no wheel without a library can go out: it would install anywhere and fail on its first request. An editable install, which `uv sync` makes, needs no library, because the loader takes the one in `MITTO_NATIVE_LIBRARY`. mitto ships no sdist, because a build from source needs the source export and Chromium's toolchain.

The hook needs Xcode on macOS, `objcopy` and `strip` from GNU binutils on Linux, and nothing more on Windows. On macOS the library only points to the debug information, which stays in the build's object files. For a library whose build directory is gone, such as one restored from CI's cache, `dsymutil` warns about each missing file, and the symbols keep function names but lose line numbers.

To turn an address in the library, such as one from a crash report, back into a function name, unpack the symbols archive and run one of these, on macOS and on Linux, with the address's offset from the start of the library in place of `0x3c44`:

```bash
atos -o libmitto_core.dylib.dSYM -l 0 0x3c44
addr2line -f -C -e libmitto_core.so.debug 0x3c44
```

On Windows, put `mitto_core.dll` from the wheel next to `mitto_core.dll.pdb` from the archive, and run LLVM's `llvm-symbolizer`, such as the one in the toolchain of a [build from the source export](#build-from-the-source-export), under `third_party\llvm-build\Release+Asserts\bin`. A crash report names the address as `mitto_core.dll+0x3c44`, an offset from the start of the DLL, which `--relative-address` asks for. Without it, the tool takes the address as one in the DLL loaded at its preferred base, `0x180000000`. It prints the function and the file and line it lies in:

```powershell
llvm-symbolizer --obj=mitto_core.dll --relative-address 0x3c44
```

Measured for Chromium 157.0.8103.39, in MB of 1,000,000 bytes:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Tag | `py3-none-manylinux_2_26_x86_64` | `py3-none-macosx_13_0_arm64` | `py3-none-win_amd64` |
| Wheel | 6.1 MB | 5.5 MB | 6.7 MB |
| Library, installed | 12.3 MB | 10.8 MB | 13.4 MB |
| Symbols archive | 12.8 MB | 11.5 MB, or under 1 MB without the object files | 16.6 MB |

The tag follows from Chromium's build. Chromium 157 sets `mac_deployment_target` to 13.0 in `build/config/mac/mac_sdk.gni`. Its Linux sysroot is Debian bullseye, and `build/linux/sysroot_scripts/reversion_glibc.py` rewrites the sysroot's glibc so that no symbol needs a version above 2.26. The library needs 2.25, for `getentropy` and `getrandom`, and auditwheel has no policy for 2.25, so the tag says 2.26. A Windows wheel's tag names only the CPU, as Windows has no version in a tag. [`tests/test_wheel.py`](../tests/test_wheel.py) keeps the tag equal to what the library needs: what `auditwheel show` says on Linux, the `minos` that `otool -l` shows on macOS, and the machine in the DLL's PE header on Windows.

A wheel with the Page program is tagged for the highest version that any of its binaries needs. On Linux the Page program needs glibc 2.27, for `memfd_create()`, which V8 calls in `v8/src/base/platform/platform-posix.cc`, and which `reversion_glibc.py` leaves at 2.27 on purpose, in its `SYMBOL_ALLOWLIST`. So CI's Linux wheel is tagged `manylinux_2_27_x86_64`, and a release that ships the Runtime will need glibc 2.27 too, unless the Page program stops needing it. On macOS and Windows its tag is the library's. Measured for Chromium 157.0.8103.39, a wheel with the Page program, as CI built it when its job first built the Runtime on 2026-11-11, was 22.2 MB on Linux, 20.8 MB on macOS and 23.7 MB on Windows, and its symbols archive 33.2 MB, 42.4 MB and 57.6 MB. At the end of M6, with the DOM, the loading of documents, timers and `fetch()`, CI's wheels of `main` at 0c6421e, from run 43155827086, measured:

| | Linux x86_64 | macOS arm64 | Windows x64 |
| --- | --- | --- | --- |
| Wheel with the Page program, as CI builds it | 23.5 MB | 21.7 MB | 24.7 MB |
| The same wheel without it, as the release workflow builds it | 6.2 MB | 5.6 MB | 6.7 MB |
| `mitto_page`, installed | 45.1 MB | 42.8 MB | 47.2 MB |
| `mitto_page`, compressed in the wheel | 17.3 MB | 16.0 MB | 18.0 MB |
| Symbols archive of the wheel with the Page program | 34.5 MB | 45.1 MB | 60.5 MB |

The wheel without the Page program is CI's wheel less the program's entry in the zip file. That leaves the program's line in `RECORD`, so the size is high by about 100 bytes at most.

To check a wheel, install it into a new environment and run the tests there, with `MITTO_WHEEL` naming the wheel, `MITTO_HOST_NOTICES` naming what the [notices script](#third-party-notices) prints for the library's build, `MITTO_PAGE_NOTICES` what it prints for the Page program's, for a wheel that holds one, and `MITTO_NATIVE_LIBRARY` unset. Print the notices first, because `uv run` would install the project into the new environment:

```bash
uv run python -m tools.workspace.notices host /absolute/path/to/chromium-<tag>/src/out/mitto > dist/host-notices.txt
export UV_PROJECT_ENVIRONMENT=/absolute/path/to/new/environment
uv sync --no-install-project
uv pip install --python "$UV_PROJECT_ENVIRONMENT/bin/python" dist/mitto-*.whl
MITTO_WHEEL="$(ls "$PWD"/dist/mitto-*.whl)" MITTO_HOST_NOTICES="$PWD/dist/host-notices.txt" "$UV_PROJECT_ENVIRONMENT/bin/python" -m pytest
```

On Windows the environment's Python is `Scripts\python.exe` instead of `bin/python`.

The suite then runs against the installed package, and `MITTO_WHEEL` adds the tests of the wheel itself: that the installed package loads the wheel's library, that the tag is what the library needs, that the symbols archive belongs to the library and names a function that the stripped library does not, that the wheel holds the notice of every project that its library and its Page program link on this Host, and that it holds a Page program only if `MITTO_PAGE_PROGRAM` names the one installed from it.

### Third-party notices

The library links Chromium and about 80 projects that Chromium uses, such as BoringSSL, QUICHE, ICU, zlib, Brotli, zstd, Abseil, Perfetto, Rust crates and the Rust standard library. The Page program links most of them too, and about 25 more, such as V8, libxml, libxslt, Highway and the crates of V8's `Temporal`. Their licences ask that a binary carries their notices, so [`THIRD_PARTY_NOTICES`](../THIRD_PARTY_NOTICES) holds an entry for each project, with the text of its licence, and every wheel carries that file. After the projects, it holds the [notices of other holders in the files of Chromium and V8 that the two link](#notices-in-linked-files), then the [notices of the code that mitto ports](#notices-of-ported-code), and last [where the source of the code under the LGPL is](#the-source-of-the-code-under-the-lgpl).

[`tools/workspace/notices.py`](../tools/workspace/notices.py) writes the projects' entries from the build graphs of the library and the Page program, as Chromium's `tools/licenses/licenses.py` does for Chrome. The source export does not hold that script, and the script would also count the build's tools:

1. `gn desc` describes every target of the build graph, in a directory of its own with the build directory's `args.gn`, so that the build directory stays as it is.
2. From `//mitto:mitto_core`, or for the Page program from `//mitto/page:mitto_page`, it follows the dependencies whose code a binary links: static libraries, source sets, Rust libraries and groups. An action, an executable and a Rust procedural macro only run during the build, so it stops there. protoc, the program that generates the HSTS preload list and serde's derive macros need no notice.
3. A linked target's code lies in the directories of its sources, or in the target's own directory when all its sources are generated. A Rust crate's code counts as its target's directory, which holds its `README.chromium`.
4. A directory belongs to the nearest project: a directory under a `third_party` directory, or a crate's `third_party/rust/<crate>/<epoch>`, that holds a `README.chromium`. One without, such as a project inside another project, is the nearest directory with licence files, and one with neither belongs to the project around it. Code outside any project is Chromium's, but for V8's, which Chromium's script also takes apart: its entry, and those of the Strongtalk assembler and fdlibm, whose code V8 holds, with their licence files in `v8/`. V8's code also brings the entry of Python's list sort, which V8's `Array.prototype.sort` is ported from, with the comment at the top of the file that ports it: its copyright line and what it says of the port. That code reaches the Page program only as code that the build generates, which the walk does not see. mitto's own code is under `LICENSE`.
5. The `README.chromium` gives each project's name, URL, licence and licence files, with `COPYING` when the files it names do not exist. A dependency marked `Shipped: no` gets no entry: Chromium marks code whose licence another entry already carries that way, such as the part of ICU that `//base` copies. The Rust standard library has no `README.chromium`, and its licence texts come from the Rust toolchain. A linked project without a licence file stops the script.

The Hosts link slightly different projects: only Linux links glog's symbolizer and xdg-user-dirs, and Windows does not link libc++abi or the crates that the Rust standard library reads backtraces with. Linux and Windows link compiler-rt, and only Windows links the code that `//net` takes from Mozilla to read Windows' certificate stores. gn on one Host cannot describe another Host's build, so each entry says on which Hosts the library links its project, `Library on`, and on which the Page program does, `Page program on`. Each binary on each Host has its own part, which that Host writes from a build of the [source export](#build-from-the-source-export) or of a [checkout](#build-the-native-core), the library's from its build directory and the Page program's from [the Runtime's](#build-the-runtime):

```bash
uv run python -m tools.workspace.notices update /absolute/path/to/chromium-<tag>/src/out/mitto
uv run python -m tools.workspace.notices update --page-program /absolute/path/to/chromium-<tag>/src/out/runtime
```

Each says which entries changed, and drops an entry that no binary links on any Host any longer. `gn desc` needs no build, only the build directory's `args.gn`. The build job of each Host in CI, `Build on <runner>`, keeps that Host's two parts as the artifact `notices-<runner>` of its run, the library's in `native-core/` and the Page program's in `runtime/`, so one machine can take another Host's parts from there:

```bash
gh run download <run-id> --name notices-ubuntu-latest --dir /absolute/path/to/new/directory
uv run python -m tools.workspace.notices merge /absolute/path/to/new/directory/native-core/host-notices.txt
uv run python -m tools.workspace.notices merge /absolute/path/to/new/directory/runtime/page-notices.txt
```

Update the parts whenever what a binary links may change: when the **Engine Release** moves, in [the release routine](releasing.md#3-make-the-source-export), when `native/BUILD.gn` or the build files of the Page program change their dependencies, and when `tools/workspace/args.gn` or `tools/workspace/runtime_args.gn` changes. Until a part is right, the test of the installed wheel fails on that Host and names each project that the notices get wrong: one they miss, one they say is linked but is not, and one whose licence text changed, and so each [notice in a linked file](#notices-in-linked-files) that they get wrong.

Measured for Chromium 157.0.8103.39, the notices are 1.0 MB, and they add 0.1 MB to a wheel.

#### Notices in linked files

Most files of Chromium's own code carry only The Chromium Authors' notice, and most of V8's only the V8 project authors', which the entries of The Chromium Project and of V8 hold. Some also carry the notice of code that came from elsewhere, further down in the file too: the files of `//net` that came from Mozilla carry the MPL 1.1, the GPL 2 and the LGPL 2.1, V8's inspector carries Google's and Apple's BSD licences, and a few files of V8 carry notices of the Apache License, of Go's and Dart's licences, or of an MIT licence. So, after the projects, `THIRD_PARTY_NOTICES` holds each such notice of the files that the library or the Page program links from Chromium's and V8's own directories: an entry for each licence, with the files that carry it, on which Hosts each binary links each, and the copyright lines under the licence in each file.

The same `update` and `merge` commands write them, from the same build graphs, as each Host's part holds the notices in the files that its binary links beside the projects. The script reads every comment of a linked C, C++, Objective-C++, Rust, assembly or CSS file up to the code after it, and takes each notice in it: from a copyright line, from a licence block such as Mozilla's, or from the start of a licence's text with no copyright line in its comment, as a notice may only point at another project's files. A notice of The Chromium Authors or the V8 project authors under their own licence, Chromium's few lines or the text of the entry of The Chromium Project or of V8, is not one of code from elsewhere, though another holder's copyright line beside theirs is listed with it; under another licence, their notice is listed too. In a file of another kind, such as the MASM source of V8's heap that Windows links, it only makes sure that no line names another holder's copyright. The headers of Linux's sysroot, which the Linux build lists among its sources, are the system's, as the SDKs of macOS and Windows are, and the script does not read them, nor a toolchain's files: the export leaves them out. A notice that an entry of a project holds already, its licence and its copyright lines, as V8's entries hold that of the Strongtalk assembler, is left out once the script finds both in that entry; `HELD_LICENCES` in [`tools/workspace/notices.py`](../tools/workspace/notices.py) names the entries that may hold one. The notices of fdlibm's code in V8 and of ICU's code in `//base` name other years than their entries, so their files are listed. The full text of each licence that these notices name rather than hold follows the notices of ported code: Chromium's for the MPL 1.1, the GPL 2 and the LGPL 2.1, and those that [`tools/licences`](../tools/licences) holds for the licences that a notice names only by their URL: the Apache License 2.0, as Chromium's Rust toolchain has it, and Go's and Dart's LICENSE files, from `go.googlesource.com/go` and `github.com/dart-lang/sdk`. A notice that names a licence the script does not know, or that it cannot read, stops it. `tools.upstream_notices record` records the texts of Chromium's licence files that the notices in linked files name, as `THIRD_PARTY_NOTICES` holds them once each part given with `--notices /absolute/path/to/part.txt`, as `host` printed it, replaces its binary's notices on its Host: a notice that names a licence no other notice names, or one whose file moved, needs the parts that name it.

#### Notices of ported code

Much of the library and the Page program is ported from Chromium rather than built from it, and each port starts with the notices of the files it comes from ([The files mitto ports](#the-files-mitto-ports)). Most of them are The Chromium Authors', under The Chromium Project's licence, whose entry comes first. The rest came to Chromium from WebKit, KDE and other projects, so after the projects `THIRD_PARTY_NOTICES` holds each licence other than The Chromium Authors' that a ported file starts with: Apple's, Google's and others' BSD licences, the LGPL 2 and 2.1 of the files that came from KDE, an MIT licence from libxslt and a few more, each with the files that carry it and the copyright lines under it in those files. The full text of each licence that those notices name rather than hold follows them: the LGPL 2 and 2.1, the GPL 2 and 3, the MPL 1.1, the licence files of V8, Skia, ICU and WebRTC, and WebRTC's patent grant. [`tools/upstream_notices.json`](../tools/upstream_notices.json) holds those texts as Chromium's source has them, so the script needs no checkout:

```bash
uv run python -m tools.workspace.notices ported
```

A test fails unless `THIRD_PARTY_NOTICES` holds these notices as the ported files have them, so a new port whose notice is not The Chromium Authors' runs this after `tools.upstream_notices write` puts the notice into it. A notice that names a licence the record does not hold, such as a version of the GPL that no other names, needs `tools.upstream_notices record` first. If the script does not know where Chromium's source holds that licence, it stops, and `LICENCE_FILES` in [`tools/upstream_notices.py`](../tools/upstream_notices.py) gets its path.

#### The source of the code under the LGPL

The LGPL also asks that whoever has a binary can have the complete source of the files it covers, to change them and build the binary again. So `THIRD_PARTY_NOTICES` ends with the ported files that carry a notice of the LGPL, alone or beside other licences, such as the MPL 1.1 and the GPL 2, and the linked files of Chromium that do, the files of `//net` that came from Mozilla. It says where the complete source of a version's library and Page program is: the tag `vX.Y.Z` of this repository, which holds those files and the scripts that build the two, and the [source export](#build-from-the-source-export) that [`tools/workspace/source_export.json`](../tools/workspace/source_export.json) pins at that tag, which the notices name by its URL and SHA-256. They end with a written offer of that source, for three years at least. The [release workflow](#the-release-workflow) puts the export on the version's GitHub release, beside the wheels, and this page says how to build the library and the Page program from the two.

`uv run python -m tools.workspace.notices ported` writes that part too, from the ported files, the linked files above and the pin, so it runs again whenever the pin changes, as in the last step of [making the source export](#make-the-source-export); `update` and `merge` write it again too. A test fails when the list lacks a file that carries a notice of the LGPL or holds one that carries none, and when the notices name another export than the pin.

### In CI

The build job of each Host builds a wheel from the library and the Page program that it built or restored, and keeps the wheel and its symbols archive as an artifact of the run. When it builds the library, it also prints this Host's part of the [third-party notices](#third-party-notices) from the same build, and keeps it next to the library in the cache and as an artifact, and when it builds the Runtime, the Page program's part, next to the Page program. The test job of the Host, `Native core on <runner>`, takes both, installs the wheel into a new environment and runs the tests as above ([The jobs of a Host](#the-jobs-of-a-host)), with `MITTO_PAGE_PROGRAM` naming the Page program in the installed package, so that [`tests/test_page_program.py`](../tests/test_page_program.py) runs the one from the wheel. Building the wheel takes 12 seconds on Linux, 20 on Windows and 11 on macOS, or 50 when `dsymutil` reads the object files of a build that the job made, and keeping and installing it a few seconds more.

Once, the wheels also passed their tests on the oldest system that their tags claim and that GitHub offers. The Linux wheel ran in an `amazonlinux:2` container on `ubuntu-latest`, with glibc 2.26. The macOS wheel ran on `macos-15`, with macOS 15.8: GitHub no longer offers `macos-14`, and never had an arm64 runner with macOS 13.

## Size of the library

The roadmap aims at about 5 MB per wheel. A wheel holds the library, stripped as the [wheel's build](#build-a-wheel) strips it and compressed with deflate, beside the Python package and the [third-party notices](#third-party-notices), which add 0.1 MB. Measured for Chromium 157.0.8103.39, in MB of 1,000,000 bytes, before and after [#123](https://github.com/darionxt/mitto/issues/123):

| | Linux x86_64 | macOS arm64 |
| --- | --- | --- |
| Library, stripped, before | 26.94 MB | 23.86 MB |
| Library, stripped, now | 12.32 MB | 10.84 MB |
| Wheel, before | 12.3 MB | 11.2 MB |
| Wheel, now | 6.14 MB | 5.55 MB |

### What takes the space

The linker writes a map of the library when its link command, which `ninja -C out/mitto -t commands mitto_core | tail -1` prints, gets `-Wl,-map,map.txt` on macOS or `-Wl,-Map=map.txt` on Linux as well. The map names the object file of each symbol, so each byte counts for the project of its object file. Only the sections that stripping keeps count here. The last row is what the linker writes itself: on Linux the unwind tables, the relocations and the strings that it merges from all objects, and on macOS the loader's tables and the code signature.

| Part | Linux before | Linux now | macOS before | macOS now |
| --- | --- | --- | --- | --- |
| ICU's data | 10.82 | 0.32 | 10.82 | 0.32 |
| `//net`, without QUICHE | 5.29 | 4.47 | 5.18 | 4.43 |
| of which the HSTS preload list | 0.78 | 0.78 | 0.79 | 0.79 |
| of which the Chrome Root Store | 0.38 | 0.38 | 0.38 | 0.38 |
| QUICHE | 1.08 | 1.08 | 1.11 | 1.11 |
| BoringSSL | 1.15 | 1.15 | 0.93 | 0.92 |
| ICU's code | 1.10 | 0.63 | 1.09 | 0.63 |
| SQLite and `//sql` | 0.92 | 0 | 0.92 | 0 |
| `//base` | 0.86 | 0.82 | 0.82 | 0.78 |
| zlib, Brotli and zstd | 0.76 | 0.76 | 0.66 | 0.66 |
| Rust's standard library and crates | 0.46 | 0.46 | 0.43 | 0.43 |
| simdutf | 0.44 | 0.44 | 0.15 | 0.15 |
| Abseil | 0.23 | 0.23 | 0.21 | 0.21 |
| libc++ | 0.21 | 0.21 | 0.32 | 0.32 |
| RE2 | 0.18 | 0.18 | 0.18 | 0.18 |
| mitto's own code | 0.16 | 0.16 | 0.15 | 0.15 |
| `//components`, for device bound sessions | 0.13 | 0 | 0.13 | 0 |
| Everything else: protobuf, `//url`, Perfetto, PartitionAlloc, `//crypto` | 0.33 | 0.31 | 0.37 | 0.30 |
| What the linker writes itself | 2.82 | 1.10 | 0.39 | 0.25 |
| Total | 26.94 | 12.32 | 23.86 | 10.84 |

By section, before and now:

| Linux x86_64 | Before | Now |
| --- | --- | --- |
| `.text` | 11.10 | 8.78 |
| `.rodata`, which holds ICU's data | 12.92 | 2.34 |
| `.rodata.str1.1`, the strings that the linker merges | 0.40 | 0.34 |
| `.eh_frame` and `.eh_frame_hdr` | 1.55 | 0.03 |
| `.rela.dyn` | 0.55 | 0.46 |
| `.data.rel.ro` | 0.27 | 0.24 |
| Other sections | 0.15 | 0.13 |

| macOS arm64 | Before | Now |
| --- | --- | --- |
| `__TEXT,__text` | 9.91 | 7.71 |
| `__TEXT,__const`, which holds ICU's data | 12.85 | 2.27 |
| `__TEXT,__cstring` | 0.40 | 0.34 |
| `__DATA_CONST,__const` | 0.30 | 0.26 |
| `__LINKEDIT`, the loader's tables and the code signature | 0.27 | 0.15 |
| Other sections | 0.13 | 0.11 |

### SQLite, for page storage

Since [#287](https://github.com/darionxt/mitto/issues/287) the library keeps a page's `localStorage` in SQLite, through `//sql`, as Chrome's storage service does ([ADR-0010](adr/0010-a-directory-of-its-own-for-page-storage.md)), so SQLite is linked again, with the ICU extension that Chromium's build of it turns on: `SQLITE_ENABLE_ICU`, in `third_party/sqlite/sqlite_common_configuration_flags.gni`, which no build argument turns off, and which Chrome links too. Measured on macOS arm64 against `main` at d55a1e3, from the same export, the stripped library grows from 11.22 MB to 12.70 MB, by 1.48 MB, and compressed from 5.63 MB to 6.37 MB, by 0.75 MB. Of that, SQLite is 0.87 MB and `//sql` 0.04 MB. ICU's code grows by 0.47 MB, from 0.63 MB, for the two functions that the extension gives each database: `icu_load_collation()`, which reaches ICU's collation, and `regexp`, which reaches its regular expressions. No statement that the library runs calls either ([ICU's data](#icus-data)). The storage code of mitto's own is 0.04 MB, and the rest 0.06 MB.

### What each change saves

Each change was measured on its own, on top of the build before #123, as the stripped library and as the library compressed, which is what a wheel holds. Identical code folding, `--icf=all`, was already on: Chromium turns it on for every build with lld or mold that is neither a debug nor a sanitizer build.

| Change | Linux: stripped, compressed | macOS: stripped, compressed | Taken |
| --- | --- | --- | --- |
| [ICU's data](#icus-data) cut to the items the library can read, which needs the next row | −10.50, −4.45 | −10.50, −4.45 | Yes |
| `enable_device_bound_sessions` and `enable_disk_cache_sql_backend` off | −2.88, −1.35 | −2.44, −1.17 | Yes |
| `exclude_unwind_tables` | −1.54, −0.52 | 0, 0 | Yes |
| `optimize_for_size` | −2.16, −0.94 | −1.86, −0.86 | No, see [what is left](#what-is-left) |
| `is_official_build`, with `chrome_pgo_phase = 0` | −3.01, −1.26 | −1.37, −0.65 | No, see [what is left](#what-is-left) |
| `is_official_build` without ThinLTO | −2.54, −1.03 | −0.86, −0.41 | No |
| `use_thin_lto`, without the optimizations of an official build | −0.51, −0.29 | −0.51, −0.23 | No, see [what is left](#what-is-left) |
| lld instead of mold | −0.05, −0.07 | | No |
| All that is taken, together | −14.62, −6.21 | −13.02, −5.70 | |

The ICU row is measured on the data alone, because without the row below it the library could read much more of it.

What each taken change does besides size:

- **`enable_device_bound_sessions = false` and `enable_disk_cache_sql_backend = false`.** `//net` makes neither unless its embedder asks. Its builder makes the device bound session service only after `set_has_device_bound_session_service(true)`, and the SQL backend of the HTTP cache only for the cache type of that name, while a **Session** asks for neither: it uses the blockfile backend. Behind both flags, `//net` only leaves out the calls into these two, which find nothing there today. Together they linked SQLite and `//sql`, and SQLite's ICU extension linked ICU's collation, regular expressions, break iterators and resource bundles, and with them the reason to keep most of ICU's data. Chrome on Windows has both. If mitto ever offers device bound sessions, the first flag comes back, and SQLite and that data with it. Page storage links SQLite and `//sql` again ([above](#sqlite-for-page-storage)), so the flags now leave out only the code of these two.
- **ICU's data**: see [below](#icus-data). The library reads the same bytes it read before, from a smaller package.
- **`exclude_unwind_tables = true`.** As in Chrome's releases, the compiler leaves out the tables that unwind a stack at run time. Chromium's code throws no exceptions, and Rust's panics abort. What the library loses is the stack in a crash message of its own, which then stops at the first frame. A debugger still unwinds with `.debug_frame`, which the compiler writes instead and which the symbols archive keeps. The sanitizer builds keep the tables, because their reports need them.

### ICU's data

`//url` turns a hostname that is not ASCII into ASCII by UTS 46, with ICU, and ICU reads the rules from its data. Chromium links all of ICU's data into a program, 10.82 MB in 2,360 items, for the many parts of Chrome that use ICU. ICU reads an item only when one of its functions asks for that item by name. Of those functions, the library links only those in the table below, and each asks for fixed names, so the library holds those 9 items and no other, 0.32 MB. [`native/make_icu_data.py`](../native/make_icu_data.py) copies them unchanged from Chromium's data file while the library builds, into a package of ICU's own format, under the symbol through which ICU finds its data. [`tools/workspace/args.gn`](../tools/workspace/args.gn) then has ICU's own build leave its data out.

| Items | Read by | For |
| --- | --- | --- |
| `uts46.nrm`, `nfkc.nrm`, `nfkc_cf.nrm` | ICU's loader of normalizations, which knows these by name | `//url`'s IDNA reads `uts46`, and the NFKC of `//base` reads `nfkc` |
| `cnvalias.icu`, `windows-1252-html.cnv` | `ucnv_open()` | The realm of a Basic or Digest challenge, which `//net` reads as ISO-8859-1. Chromium's data makes that name stand for windows-1252, as HTML does |
| `keyTypeData.res`, `timezoneTypes.res`, `metadata.res`, `langInfo.res` | ICU's code for locales | The default locale, which ICU canonicalizes when NTLM writes a user name in upper case. `keyTypeData` points into `timezoneTypes` |

The rest is for collation, break iteration, regular expressions, formatting, the names of languages, regions and currencies, time zones, transliteration and character sets other than ISO-8859-1 and UTF-8, and the library links no function that reads it.

The library itself shows this. Of ICU's entry points to its data, `udata_open()`, `udata_openChoice()`, `ures_open()`, `ures_openDirect()`, `ures_openNoDefault()` and `ucnv_open()`, the linker keeps only three, on both Hosts, and `objdump -d` of the unstripped library shows every call to them:

| Entry point | Called by |
| --- | --- |
| `ucnv_open()` | `base::CodepageToUTF16()`, which only `//net`'s Basic and Digest handlers reach, with ISO-8859-1 |
| `udata_openChoice()` | ICU's loader of normalizations; `haveAliasData()` and `createConverterFromFile()`, which `ucnv_open()` calls; `res_load()`, which `ures_openDirect()` calls |
| `ures_openDirect()` | ICU's `AliasReplacer` for `metadata`, `LikelySubtagsData` for `langInfo`, and the keyword table of `uloc_keytype.cpp` for `keyTypeData` |

Since SQLite came back for page storage ([above](#sqlite-for-page-storage)), the linker keeps five more on macOS, `ucol_open()`, `udata_open()`, `ures_open()`, `ures_openNoDefault()` and `uregex_open()`, which only SQLite's ICU extension reaches, from the functions `icu_load_collation()` and `regexp` that it gives each database. No statement that the library runs calls either, so the library still reads only these 9 items, and a statement that did would fail for want of ICU's data. `-Wl,-why_live,<symbol>` on the link, such as `-Wl,-why_live,_ucol_open_78`, says which caller keeps a function, which is how SQLite's ICU extension turned up. [`tests/test_hostnames.py`](../tests/test_hostnames.py) holds what IDNA gives for 46 hostnames, as recorded from a library with all of ICU's data, and the tests of proxies answer Basic and Digest challenges. A test run is how the first version of this list was found wrong: it lacked the windows-1252 table, and every challenge failed.

What the library links can change with any **Engine Release**, so [the release routine](releasing.md#3-make-the-source-export) checks this list again.

### What is left

Now the wheels are 6.14 MB on Linux and 5.55 MB on macOS. Of the stripped library, `//net` and QUICHE are 5.55 MB on Linux and 5.54 MB on macOS, BoringSSL 1.15 and 0.92 MB, and `//base`, zlib, Brotli and zstd, ICU's code, Rust, simdutf and libc++ most of the rest. `//net` holds data that decides what a Session does: the HSTS preload list, 0.78 MB, and the Chrome Root Store, 0.38 MB. These further cuts were measured and not taken, and each is the owner's choice:

| Cut | Saves per wheel | Costs |
| --- | --- | --- |
| `optimize_for_size = true` | About 0.9 MB on each Host | Speed: the compiler optimizes C++ with `-Os` instead of `-O2`, and Rust for size, as Chrome does only on Android. Nothing changes on the wire |
| `use_thin_lto = true`, with `use_mold = false` for Linux | About 0.25 MB on each Host | On macOS the linker writes ThinLTO's object files into a directory that it removes afterwards, so the symbols archive keeps function names but loses line numbers. `use_mold` exists on Linux only, so gn warns about it on macOS |
| `is_official_build = true` with `chrome_pgo_phase = 0`, `is_cfi = false`, `enable_dsyms = false` and `enable_stripping = false`, which brings ThinLTO with its optimizations | About 0.45 MB on Linux and 0.4 MB on macOS beyond the cut above it | A new source export: an official build reads `build/util/LASTCHANGE`, which only a checkout has. A failed `CHECK()` then crashes without writing its message, and a failed check that is not fatal yet, such as `DUMP_WILL_BE_CHECK()`, only logs, as in Chrome, where other builds crash. The build's date becomes its commit's time, as in Chrome, where other builds round it down to the first Sunday of the month. `//net` stops applying the HSTS preload list and its pins 70 days after that date, so this moves mitto's day onto Chrome's |

Other parts of `//net` that a build flag leaves out are small on macOS: Reporting with Network Error Logging 0.14 MB, mDNS 0.04 MB, WebSockets 0.02 MB and Kerberos 0.01 MB, before compression. Each would need the same reading of what a Session reaches as the two flags above, and none was tried. The HSTS preload list and the Chrome Root Store decide what a Session does, so they stay.

## The release workflow

[`.github/workflows/release.yml`](../.github/workflows/release.yml) builds the wheels of a release on the hosted runners that CI uses, and publishes them. A tag `vX.Y.Z` on `main` starts it, in [the release routine](releasing.md#11-the-tag). Its jobs run in this order, and each starts only once those before it have passed:

1. **Check what to publish.** The tag must be `v` and the version in `pyproject.toml`, and its commit must be on `main`. `uv run python -m tools.release version --tag vX.Y.Z` makes the first check and prints the version. PyPI must not have that version yet, because an index never takes a version twice. The job also writes the notes of the GitHub release with `uv run python -m tools.release notes X.Y.Z`. They name the **Supported Window**, the **Engine Release**, the Chromium build of the engine, and the build of Chrome that each **Persona** presents, and hold [what changes for callers](releasing.md#what-changes-for-callers) in that version, from `CHANGELOG.md`. They refuse a version with no entry there, a `changelog.d/` that still holds a file that the release's pull request has not gathered into the entry, and an engine built from another milestone than the Engine Release's. The run's summary shows them. Last, the job downloads the source export that the repository pins, for the GitHub release, with `uv run python -m tools.release source-export DIRECTORY`. It asks up to five times, as GitHub can answer 504 for a while. It checks that the download is the archive that the pin names by its SHA-256, and an export of the engine's build by its folder and its `export.json`, so a pin that names no such archive stops the run before anything builds.
2. **Build and test**, on `ubuntu-latest`, `xcode-27` and `windows-2025-vs2026`. The Windows job first installs the Windows SDK as CI's does ([In CI](#in-ci)), and runs its steps in Git's bash. Each job [builds the native core from the source export](#build-from-the-source-export) that the repository pins, [builds the wheel](#build-a-wheel) and its symbols archive from the library in its build directory, and prints this Host's part of the [third-party notices](#third-party-notices). It then installs the wheel into a new environment and runs every test against it, with `MITTO_WHEEL` and `MITTO_HOST_NOTICES` set, as above. It builds from nothing: no job of the workflow restores or saves an Actions cache, setup-uv's included, so nothing that another run left can get into a release. The macOS symbols archive therefore keeps its line numbers. It builds neither the Runtime nor a wheel with the Page program: it does not set `MITTO_WHEEL_PAGE_PROGRAM`, and the test of the installed wheel checks that the wheel holds no Page program ([Build a wheel](#build-a-wheel)).
3. **Publish**, from a job in the `pypi` environment, which allows only tags `v*` and waits for the owner's approval. So the owner approves once every build and test has passed, and nothing is public before. It is the only job with `id-token: write`, so no other job can get the OIDC token that Trusted Publishing uploads with, and PyPI takes uploads to `mitto` from this workflow in this environment only. It uploads the three wheels and nothing else: there is no sdist, and the symbols archives are not for PyPI.
4. **GitHub release** of the tag, with the three wheels, the three symbols archives, the source export, a `SHA256SUMS` file of the seven, and the notes of the first job. With the tag, the source export is the [complete source of the code under the LGPL](#the-source-of-the-code-under-the-lgpl) that the notices list, and the notes say so.
5. **Install**, on each Host, at the same time as the GitHub release: `pip install mitto==X.Y.Z` from PyPI into a new environment of the newest Python that mitto supports, and a request with it to a local server. It tries for five minutes, because an index can take a while to list a new version.

A tag that fails the first job has published nothing. Delete it, fix what the job says, and tag again. Once the wheels are on PyPI, rerun what failed with `gh run rerun <run-id> --failed` rather than tagging again, because PyPI would refuse the version. That also finishes a publish that stopped after one wheel: the rerun sends the same three wheels, and PyPI takes a file that it already has, byte for byte, as it takes a new one. It refuses another file of the same name. A macOS job that GitHub cancels after about 15 minutes, with no runner named, has not started: rerun it the same way.

In the first dry run, on 2026-11-07, the whole run took 33 minutes. The build jobs took 27 minutes on macOS and 32 on Linux, of which the native core took 18 and 24 minutes and the tests about 8 minutes on either Host. Each later job took under half a minute.

In the first dry run with Windows, on 2026-11-09, the build jobs took 24 minutes on macOS, 28 on Linux and 36 on Windows, of which the native core took 15, 19 and 24 minutes, the tests about 9 minutes on each Host, and the install of the Windows SDK 2 minutes. CI's two builds from nothing on Windows had taken 40 and 41 minutes. Each later job took under half a minute. The Linux and Windows jobs needed two reruns with `gh run rerun <run-id> --failed`, because GitHub answered 504 to the download of the source export during an incident on its side, and their last attempt took 37 minutes from start to the end of the run.

### A dry run

Run by hand, the workflow is a dry run. It publishes a pre-release to TestPyPI from the `testpypi` environment, which waits for nobody, and makes no public GitHub release. For example, from `main`:

```bash
gh workflow run release.yml --ref main -f version=0.1.0rc1
```

It does what a release does, with these differences:

- The version comes from the input, and must be a pre-release in PEP 440's normal form, such as `0.1.0rc1` or `0.1.0.dev1`. Each build job writes it into its own checkout's `pyproject.toml` and `uv.lock` with `uv version`, so the branch keeps its version. TestPyPI never takes a version twice, even once it is deleted, so each dry run needs a new one.
- No tag is checked, so a dry run can run from any branch. A run by hand is a dry run even from a tag.
- Its notes hold the entry in `CHANGELOG.md` of the release that the pre-release comes before, such as 0.2.0 for `0.2.0rc1`, so its summary shows the notes of that release. Like the release, it stops while `changelog.d/` holds a file, so a dry run before the release's pull request merges runs from that pull request's branch, once it has [gathered the files](releasing.md#what-changes-for-callers).
- It publishes to TestPyPI, and installs from `https://test.pypi.org/simple/`.
- The GitHub release is a draft named `dry-run-<version>`, which only those who can write to the repository see, and the job deletes it again once its assets are up. A draft makes no tag.

GitHub only offers a run by hand of a workflow that is on the default branch.

## Work on the Python package

The Python package is in [`src/mitto`](../src/mitto). Working on it needs [uv](https://docs.astral.sh/uv/) but no Chromium checkout. This command, run from the repository root, creates `.venv` with Python 3.12, the lowest version mitto supports, and the locked development tools:

```bash
uv sync
```

Run the checks:

```bash
uv run ruff check
uv run ruff format --check
uv run pyright
uv run pytest
```

To run the tests on another Python version:

```bash
uv run --python 3.14 --isolated pytest
```

Tests that call the real native core are skipped when there is no native library. They need no network connection, because they only talk to a local server. To run them against a local build, name the library in `MITTO_NATIVE_LIBRARY`:

```bash
export MITTO_NATIVE_LIBRARY="$MITTO_WORKSPACE/chromium-<tag>/src/out/mitto/libmitto_core.dylib"
uv run pytest
```

On Linux the file is `libmitto_core.so`. On Windows, in PowerShell:

```powershell
$env:MITTO_NATIVE_LIBRARY = "$env:MITTO_WORKSPACE\chromium-<tag>\src\out\mitto\mitto_core.dll"
uv run pytest
```

The tests of the asyncio API go through each way that an event loop can hear of a Session's events on the Host: on macOS and Linux by watching the Session's file descriptor and through the thread that Windows has instead, and on Windows on `ProactorEventLoop` and on `SelectorEventLoop`.

Those tests include the **Parity Checks**, described in [parity.md](parity.md).

Tests of how the loader rejects a library compile small stub libraries with `cc`, and are skipped when there is no C compiler. A new Ubuntu install has none, and the native core's build does not need one. Install `gcc` to run these tests. Windows has no `cc` of its own, so they are skipped there unless one is on `PATH`, such as MinGW's on GitHub's Windows runners. The tests of the wheel's build hook do not compile a stub on Windows, because a DLL from `cc` has no PDB: they build a wheel from a made-up DLL and PDB instead, on every Host.

To check the whole path from Python through the native core to a real server, with `MITTO_NATIVE_LIBRARY` set as above and a network connection:

```bash
uv run python -c "import mitto; print(mitto.get('https://example.com/').status)"
```

It prints `200`.

The loader in [`src/mitto/_native.py`](../src/mitto/_native.py) uses `MITTO_NATIVE_LIBRARY` if it is set, and otherwise `libmitto_core.dylib`, `libmitto_core.so` on Linux or `mitto_core.dll` on Windows, next to that file in the installed package. If the variable names something that is not a file, loading fails rather than falling back to the installed library. The loader refuses a library whose ABI version differs from its own `ABI_VERSION`, and a test keeps that constant equal to `MITTO_ABI_VERSION` in the C header.

## Disk usage

Measured for Chromium 157.0.8103.27 on macOS arm64, after building the native core:

| Path under `$MITTO_WORKSPACE` | Size |
| --- | --- |
| `chromium-<tag>/src`, without `out` | 28.6 GiB |
| `chromium-<tag>/src/out/mitto` | 1.0 GiB |
| `depot_tools` | 0.8 GiB |
| `.cache` | 0.6 GiB |
| Total | 31.0 GiB |

Of `src`, 3.6 GiB is the `.git` directories of `src` and its 143 git dependencies. Each additional release kept in the workspace needs its own `chromium-<tag>` directory.

On Linux x86_64 the same workspace takes 29.7 GiB, of which 1.4 GiB is `out/mitto`.

On Windows x64, for Chromium 157.0.8103.39, the workspace takes 25.6 GiB after building the native core: 22.9 GiB for `chromium-<tag>/src` without `out`, in about 1.07 million files, 1.3 GiB for `out/mitto`, 0.8 GiB for `depot_tools` and 0.6 GiB for `.cache`. Visual Studio and the Windows SDK come on top, on the system disk (see [Requirements](#requirements)).

## Compare two releases

Older Chrome Releases are reproduced as **Persona** data and never built ([ADR-0005](adr/0005-older-releases-as-data.md)), so they only need comparing. `tools/workspace/compare` shows where their TLS, HTTP/2 and QUIC differences may lie, without a full checkout. **Baselines** recorded from real Chrome remain the ground truth.

```bash
export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
tools/workspace/compare 156.0.8078.80 157.0.8103.27
```

The script:

1. fetches each tag of `chromium/src` at depth 1 into `$MITTO_WORKSPACE/compare/src`, which is independent of the `chromium-<tag>` checkouts;
2. prints the size of the whole change in `src` and a per-file summary of its default network paths, or of the paths given after the two tags;
3. reads the BoringSSL and QUICHE revisions and URLs from each tag's `DEPS`, fetches those commits into `compare/boringssl` and `compare/quiche`, and prints the same for each whole repository, because TLS and QUIC code lives there and a diff of `src` alone misses it.

Diffs go to stdout, and progress and warnings go to stderr. Tags and commits the repositories already hold are not fetched again, so a rerun needs no network.

These costs come on top of the [disk usage](#disk-usage) above. They were measured on macOS arm64 with 156.0.8078.80 and 157.0.8103.27, and the times depend on the connection:

| Step | Time | Disk |
| --- | --- | --- |
| First tag | about 8.5 minutes, most of it the server preparing the pack | 1.35 GiB |
| Tag from another milestone | about 2 minutes | about 200 MiB |
| Tag from the same milestone | seconds | under 1 MiB |
| BoringSSL and QUICHE, two commits each | seconds | under 100 MiB |
| Diff | about 15 seconds | none |

The repositories keep every tag and commit they fetch. Delete `$MITTO_WORKSPACE/compare` to free the space; the next run fetches what it needs again.

### The files mitto ports

Some of mitto is ported from Chromium rather than built from it: code that the source export leaves out, such as Blink's and the browser process's, and code whose build target brings in too much, such as the network service's. Each file in `native/`, `src/mitto/`, `tools/fonts/`, `tools/release/` and `tools/wpt/` that ports code or copies values names each file they come from, by its path in Chromium's `src`, on a line of its own beside its prose: `// Upstream: services/network/sec_header_helpers.cc` in C++ and JavaScript, and `# Upstream: <path>` in Python and GN. Code from a project inside the tree, such as `third_party/rapidhash`, gets the line too. A file that only calls Chromium's code, the way Chrome does, names nothing. A test checks that every file whose comments say it is ported, or a port, has such a line, and that every line that is meant as one is in this form. CI has no checkout, so the test does not check the paths.

```bash
export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
uv run python -m tools.workspace.upstream 156.0.8078.80 157.0.8103.39
```

The script collects those paths, runs `tools/workspace/compare` on those of `chromium/src`, and then prints the diff of each one between the two tags, with the files that port it. A file of a project that `DEPS` pins at a path of the tree, such as V8, Skia, HarfBuzz or ICU, comes from that project's repository at the two revisions, which the script fetches into `$MITTO_WORKSPACE/compare/deps`, as [the update of the source export](#update-the-export-to-a-patch-build) does. It fails if a path is not a file at either tag, as when upstream moves a file, or is in another repository at the new tag, and before it compares anything if a file that says it is ported names nothing or a line is not in the form. `compare` is a bash script, so this runs on macOS or Linux. From 156.0.8078.80 to 157.0.8103.39, 19 of the 56 files changed, and none of the changes was one that a port had to follow.

Each port also starts with the notices of the files it names, word for word: their copyright lines and their licence, Chromium's own, Blink's LGPL or another project's, in the port's own comment markers. A `.cc` or `.mm` file without `Upstream:` lines of its own, beside a `.h` that has them, takes the notices of every file the `.h` names, as it may port code from any of them, those of the file of its own name first. Where an upstream notice says its licence is "found in the LICENSE file", the port says which: `the LICENSE file of Chromium's source tree` for Chromium's own code, and for a project in the tree the nearest `LICENSE` above the upstream file, as in `the file v8/LICENSE of Chromium's source tree`. WebRTC's notice also names the `PATENTS` file beside it, whose grant goes the same way, and the `AUTHORS` file. A port keeps every copyright line it has, two notices with the same licence share one copy of its text, and a copyright line that two upstream files have comes once. [`tools/upstream_notices.json`](../tools/upstream_notices.json) records the notices of every upstream file that a port names, as the Engine Release has them: each licence text once, by an id from its words, and each file's copyright lines with the id of its text, a line per file. A test checks every port against the record, so a port that lacks a notice of a file it names fails, as does one that has a copyright line under another licence than the upstream file's or whose notices do not start it, and so does a record that holds a file no port names, or lacks one that a port does.

A new port, or a new `Upstream:` line, adds its notices and its line of the record with two commands on a machine with a checkout of the Engine Release, and a third puts a notice other than The Chromium Authors' into [the third-party notices](#notices-of-ported-code):

```bash
uv run python -m tools.upstream_notices record "$MITTO_WORKSPACE/chromium-$(cat tools/workspace/chromium_tag)/src"
uv run python -m tools.upstream_notices write
uv run python -m tools.workspace.notices ported
```

`record` reads each upstream file that a port names, and the full text of each licence that a notice names rather than holds, and rewrites the record; it stops at a notice whose licence does not end as a known one does, which a port's line comments could not hold, and at a kind of file whose comments it does not know. `write` puts the notices that a port lacks at its top, after a `#!` line, and keeps the port's own lines. `check` says which port lacks what, as the test does. Neither the source export nor CI has the upstream files, which is why the record is in the repository.

## Make the source export

[`tools/workspace/export.py`](../tools/workspace/export.py) makes the source export by hand, on machines that hold a workspace. Make a new one when:

- the **Engine Release** moves, in [the release routine](releasing.md);
- a patch in [`tools/workspace/patches`](../tools/workspace/patches) or a value in [`tools/workspace/args.gn`](../tools/workspace/args.gn) changes;
- a new build configuration, such as another sanitizer, needs files that this one does not;
- `native/page` or `native/bindings` starts to depend on a target outside the Runtime's build graph, as for `native/` below;
- `native/` starts to depend on a target outside the current build graph. Until then, `native/` can include any header that a target in the graph declares, because the export keeps those even when nothing includes them yet. A build that needs something else stops with a missing file.

What a build reads differs per Host, and `gn` on Linux knows nothing of the inputs of macOS or Windows, so each Host contributes a **slice**. A slice covers every build configuration that the Host has: the plain one and the Runtime's, `runtime`, on every Host, and also `asan`, `ubsan`, `fuzz`, `runtime-asan`, `runtime-ubsan` and `runtime-fuzz` on Linux. `mitto-chromium-157.0.8103.39-4.tar.xz` is the first export whose Linux slice traces the last three. For `mitto-chromium-157.0.8103.39-6.tar.xz`, on 2026-12-15, the slices took 98 minutes on Linux for its eight builds, 32 minutes on macOS with `-j 5` and 36 minutes on Windows, and the merge 3 minutes on macOS. The builds from the archive in step 4 took 125 minutes on Linux for all eight, 36 minutes on macOS and 37 minutes on Windows for both, before the tests.

1. On each Host, in a workspace [set up by the bootstrap script](#set-up-the-workspace), from the same commit of this repository, with the bootstrap script run again from that commit:

   ```bash
   export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
   uv run tools/workspace/export.py slice
   ```

   On Windows, in PowerShell:

   ```powershell
   $env:MITTO_WORKSPACE = 'C:\ws'
   uv run tools/workspace/export.py slice
   ```

   This builds each configuration from nothing in `out/export-trace-<config>`, the native core or, for `runtime`, the group `//mitto:runtime`, with depot_tools off the `PATH`, and then copies what those builds used to `$MITTO_WORKSPACE/export/<tag>/<host>`, where `<host>` is `linux`, `mac` or `win`. It removes each build directory afterwards, and `out/mitto` stays as it was. The Runtime's build compiles V8, whose compile jobs need far more memory than the library's, so on a Mac with 16 GB add `-j 5`, as for [the Runtime](#build-the-runtime) in a checkout: it sets how many build steps ninja runs at once, which by default is the number of cores plus two. Don't set `PYTHONUTF8=1` for the slice on Windows: Chromium's ACL step reads `icacls` in the system's code page.

2. Copy the other two slices to the same place on the Linux or the macOS machine, for example with `rsync -az`, or from Windows with its `tar` and `scp`.

3. There, merge the slices:

   ```bash
   uv run tools/workspace/export.py merge
   ```

   This writes `$MITTO_WORKSPACE/export/<tag>/mitto-chromium-<tag>.tar.xz` and prints its size, its hash and its contents per directory. The same slices give the same bytes, on macOS as on Linux.

4. On each Host, [build from that archive](#build-from-the-source-export) with `--archive` in a new directory, once with each `--config` that the Host has, and run the tests. The build must not find its way back to the checkout: keep depot_tools off the `PATH` and `MITTO_WORKSPACE` unset. The command must also say each time that the library is the same as the one the slice built, or for `runtime` that the Page program is. A difference means that a file the export left out changed the result without stopping the build, for example through `path_exists()` in GN or `__has_include` in C++. On Linux the comparison covers the whole file. On macOS it covers the file's sections, because the rest holds the absolute paths of the object files. On Windows it covers the whole DLL except the 16 bytes that name its PDB, the signature in its CodeView debug record: the linker hashes that signature from the PDB, which holds the absolute paths of the build. A DLL built in another directory differs from the slice's in those 16 bytes alone.

5. Publish the archive, with the owner's OK:

   ```bash
   gh release create chromium-<tag> "$MITTO_WORKSPACE/export/<tag>/mitto-chromium-<tag>.tar.xz" --prerelease --title "Source export of Chromium <tag>" --notes "Chromium's files for building the native core. See docs/building.md."
   ```

   A later export of the same Engine Release gets a new asset name in the same release, because commits that name the earlier asset must still build. Copy the archive to a name such as `mitto-chromium-<tag>-2.tar.xz` and add it with `gh release upload chromium-<tag>`.

6. Write the asset's URL and SHA-256 into [`tools/workspace/source_export.json`](../tools/workspace/source_export.json), and then into [the third-party notices](#the-source-of-the-code-under-the-lgpl), which name them as where the source of the code under the LGPL is:

   ```bash
   uv run python -m tools.workspace.notices ported
   ```

A slice holds:

- every file that `gn` read, and every source, header, input and script that a target in the build graph declares;
- every file in `ninja -t deps` and in the depfiles that build steps left behind;
- every file of the source tree that a build step's command line names, such as a compiler's warning suppression list, which no depfile lists;
- every file below a directory of the source tree that compilers search with `-isystem`, or `-imsvc` on Windows, because `-MMD` and `/showIncludes:user` leave those headers out of what they report;
- every file that a build script's Python opened or got as an argument, recorded through Python's audit events, which see this on every Host without root;
- `DEPS`, and `build/toolchain/win/rc/win/rc.exe.sha1`, the SHA-1 by which a hook of `DEPS` downloads `rc.exe`, both of which the merge reads;
- the `BUILD.gn` of the Host's Clang modules, which `gn` only checks with `path_exists()`: `build/modules/linux/BUILD.gn` on Linux and `build/modules/win/BUILD.gn` on Windows, under the name that `gn` writes into `gen/module_platform.txt`. macOS has none;
- the licence files that apply to all of the above: `LICENSE`, `COPYING`, `NOTICE`, `AUTHORS` and similar names in each directory on the way up to a kept file, and `README.chromium` with the file its `License File:` field names.

It leaves out the build output, `//mitto` and the toolchain. It stops if it would keep a prebuilt program, for macOS, Linux or Windows, because that belongs in the toolchain list at the top of the script. Paths in a slice use `/` on every Host. Windows finds a file whatever the case of its path, so a tool there can name a file in another case than its directory does, and a Windows slice names each file as its directory spells it. Visual Studio's and the SDK's headers are system headers there, which the compiler does not report, and they lie outside the checkout in any case.

The merge stops if a path differs between slices, other than `build/config/gclient_args.gni`, which gclient writes per Host and whose `checkout_*` values decide nothing in this build graph. So a file must have the same bytes in every slice, which the bootstrap script's git settings make sure of on Windows. A file that several slices hold comes from the Linux slice, then the macOS one, then the Windows one. Windows keeps no file modes, so a file that only the Windows slice holds goes into the archive as `0644`: only Windows builds with it, and Windows has no use for a mode. The merge also stops if a third-party project in the export has no licence file. It reads the toolchain's pins from `DEPS`, resolves those in CIPD to a hash with depot_tools, and downloads `rc.exe` to check it against its SHA-1 and record its SHA-256.

### Update the export to a patch build

A patch build of the **Engine Release** changes few files of the tree, and seldom what the native core's build reads, so the export of the build before it still names every file that the new build reads, on every **Host**. For a [patch run](releasing.md#a-patch-run), one machine can then update that export from the diff between the two tags, with no checkout of the new build and no slices. [`tools/workspace/update_export.py`](../tools/workspace/update_export.py) does it, on macOS or Linux, in a workspace whose depot_tools the bootstrap script set up, once [`tools/workspace/chromium_tag`](../tools/workspace/chromium_tag) names the new build:

```bash
export MITTO_WORKSPACE=/absolute/path/to/mitto-workspace
uv run python -m tools.workspace.update_export
```

It updates the pinned export, or the one that `--archive` names. It:

1. fetches the two tags of chromium/src at depth 1 into `$MITTO_WORKSPACE/compare/src`, as [`compare`](#compare-two-releases) does, and into `compare/deps` each dependency that `DEPS` moved between them and that the export holds files of, such as V8, BoringSSL or ICU, at the two commits that `DEPS` names;
2. takes each file of the export that git changed from the new tag, in chromium/src or in the dependency that holds it, and applies a patch of [`tools/workspace/patches`](../tools/workspace/patches) again where upstream changed a patched file;
3. writes again the files that hooks of `DEPS` write, not git: `build/util/LASTCHANGE.committime`, which holds the new build's commit time, and, when V8 moved, V8's builtins profiles for the new V8's version, from Chromium's storage;
4. pins the toolchain of the new `DEPS`, as the merge does;
5. writes `$MITTO_WORKSPACE/export/<tag>/mitto-chromium-<tag>.tar.xz`, with the same files as the old export, and prints its size, its hash and the files that changed.

It stops before it writes anything, and the export then needs slices as above, when the diff:

- deletes a file of the export;
- changes a build file of the export, a `BUILD.gn`, another `.gn` or `.gni` file or a `.pydeps` list, which can add a file to the build or a target to its graph;
- adds to a file of the export an `#include`, `#import` or `__has_include` of a header that no file of the export ends with, other than a generated one, or an import to a Python script;
- changes a patched file so that its patch no longer applies, which needs the patch updated as in a run;
- is between builds of different branches, such as of two milestones.

Those are the ways in which a build can come to read a file that the export does not hold, on any Host. The rule is stricter than it needs to be: a change to a `BUILD.gn` that only changes a flag stops it too.

The archive's `export.json` names the export it came from, under `updated_from`, and holds no fingerprints of traced builds, since no slice built anything. So a build from it says that it has nothing to compare its library with. [Build from that archive](#build-from-the-source-export) on the machine, with `--archive` and no checkout, once with each `--config` that it has, and let CI build it on every Host, as for any export.

On 2026-11-10 this updated the export of 157.0.8103.27 (`mitto-chromium-157.0.8103.27-2.tar.xz`) to 157.0.8103.39 in 2 minutes on the Mac, with both tags already in `compare/src`. Upstream had changed 7 of its files: five of the HTTP cache, the fix for a 206 that overruns its range, as well as `DEPS` and `chrome/VERSION`. Of the dependencies, only ANGLE had moved, which the export holds 5 files of, licences and a `.gni` file, none of them changed. All 12,380 files under `src/` of the result had the same bytes, modes and times as in the export that slices made of 157.0.8103.39, `mitto-chromium-157.0.8103.39.tar.xz`, and so did the toolchain's pins. Only `export.json`, with its `updated_from` and no fingerprints, differed, and the README, whose text names Windows since the export of 157.0.8103.39 that added its slice.

With the Runtime in the export, a patch build changes V8 too. The same day, the script took `mitto-chromium-157.0.8103.39-3.tar.xz` to 157.0.8103.27, the other way through the same diff, in 3 minutes. 32 of its files changed: 23 of V8, from ten of its rolls, Blink's `runtime_enabled_features.json5`, the HTTP cache's five, `DEPS` and `chrome/VERSION`. None was a build file or added an include, and it fetched the builtins profiles of V8 15.7.112.12. On the Mac the result built the library and the Runtime with no checkout, and that `mitto_page` printed `15.7.112.12` for `--version`. No export of 157.0.8103.27 that carries the Runtime exists to compare that with.
