# Releasing

Each mitto release ships one engine, built from the **Engine Release**, and presents every **Chrome Release** of the **Supported Window** as **Persona** data on it ([ADR-0005](adr/0005-older-releases-as-data.md)). Chrome ships a new stable milestone every few weeks, and the routine on this page moves mitto with it. It lists every step in order, with the machine it runs on and whether it needs the owner's OK. Terms in **bold** are defined in [CONTEXT.md](../CONTEXT.md).

## When a run starts

A run starts when a milestone reaches its stable date in [Chromium Dash](https://chromiumdash.appspot.com/schedule), not its early stable date. About two weeks before the stable date, the early stable date gives the milestone to a small share of users only, and most installations are still on the one before. The run makes that milestone the Engine Release, records every Chrome Release of the new Supported Window, drops the oldest, and publishes.

A run raises the minor version: 0.1.0, 0.2.0 and so on. Between two runs, a change that every caller can take as it is raises the patch, or waits for the next minor version. [A patch run](#a-patch-run) says when a security fix in a patch build of the Engine Release gets a patch of its own. While mitto is at 0.x, a change that is not compatible, such as one whose files an older mitto cannot read, may also ship in a minor version of its own, without waiting for a run. Either goes through the [last three steps](#10-the-version) only, and the next run still raises the minor version by one. Every version is made from `main`, so a patch only follows the newest minor version, and no patch of an older one ships. How versions are numbered from 1.0 on is decided when 1.0 comes. Dropping a Chrome Release, and with it its Persona, only happens in a run.

## The steps

| Step | Where | Who approves |
| --- | --- | --- |
| 1. [Find the builds](#1-find-the-builds) | Any machine | Nobody |
| 2. [Check out the new Engine Release](#2-check-out-the-new-engine-release) | The workspace's macOS, Linux and Windows machines | Nobody |
| 3. [Make the source export](#3-make-the-source-export) | The workspace's macOS, Linux and Windows machines | The owner, before it is published |
| 4. [Record Baselines](#4-record-baselines), the wire's and the Script Fingerprint's, with the Platform Runtime component, and Chrome's results for web-platform-tests | A Windows machine | Nobody |
| 5. [Check for Merkle Tree Certificates](#5-check-for-merkle-tree-certificates) | The workspace, the Windows machine and any machine | The owner, if a seed turns them on |
| 6. [Write the Persona data](#6-write-the-persona-data) | Any machine | Nobody |
| 7. [Refresh the table of Machines](#7-refresh-the-table-of-machines) | Any machine | Review of the run's pull request |
| 8. [Drop the oldest Chrome Release](#8-drop-the-oldest-chrome-release) | Any machine | Nobody |
| 9. [The known-gaps list](#9-the-known-gaps-list) | A macOS or Linux **Host** | The owner, for any gap that stays |
| 10. [The version](#10-the-version) | Any machine | Review of the run's pull request |
| 11. [The tag](#11-the-tag) | Any machine | The owner |
| 12. [The publish](#12-the-publish) | GitHub's hosted runners | The owner, in the `pypi` environment |

"Any machine" is one with the repository and uv. The scripts of steps 1, 6, 7 and 8 need no native library. Steps 2 to 10 end in one pull request, and CI builds it from the new export on its macOS, Linux and Windows runners.

### 1. Find the builds

```bash
uv run python -m tools.release builds
```

This prints the next Supported Window: the milestone after the newest Persona, as the Engine Release, and the two before it. From Chromium Dash it takes the Engine Release's stable date and early stable date. From [Google's version history](https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/stable/versions/all/releases?filter=endtime=none) it takes the newest Windows stable build of each Chrome Release that can be pinned, and prints it beside the build of the Chrome Release's Baselines. Windows is used because every Persona is Windows Chrome. `--engine RELEASE` names another Engine Release, such as during a run, once its Persona exists.

Each Chrome Release is recorded at its newest pinnable build, because that is the one Google's update server gives for it ([Install Chrome](baselines.md#install-chrome)). A newer build in a partial rollout cannot be pinned, and is not recorded. Each run records the older Chrome Releases again at their newest pinnable builds, because `sec-ch-ua-full-version-list` names the build. An Engine Release with no pinnable build yet has `none yet`, and the run waits for one.

### 2. Check out the new Engine Release

1. Write the new Engine Release's newest pinnable build from [step 1](#1-find-the-builds) into [`tools/workspace/chromium_tag`](../tools/workspace/chromium_tag). Its checkout and its Baselines take the same build, so that the engine runs the network code that was recorded.
2. Rerun [`tools/workspace/bootstrap.py`](building.md#set-up-the-workspace) on each of the workspace's three machines: the macOS, the Linux and the Windows machine. It creates `$MITTO_WORKSPACE/chromium-<tag>` for the new release, with its own checkout and `out/mitto`, and fetches the profiles of the new V8's builtins. If a patch no longer applies, the script stops after the sync. Update the patch against the new checkout and rerun the script. Delete a patch the new release no longer needs.
3. [Build the native core](building.md#build-the-native-core) and [the Runtime](building.md#build-the-runtime) in the new checkout on each machine. On the Windows machine, check first that Visual Studio and the Windows SDK are the versions that the new release asks for, in its `docs/windows_build_instructions.md` and `build/vs_toolchain.py`. They are the machine's and not the checkout's, and a build stops before it starts without that SDK.

   Then, on each machine, check that V8 builds with Chrome's settings ([V8's settings](building.md#v8s-settings)):

   ```bash
   uv run python -m tools.workspace.v8_settings
   ```

   It compares what V8 compiles with under `args.gn` and `runtime_args.gn` with what it compiles with in Chrome's official build for that machine's OS, as the new checkout records that build's arguments, and prints each difference. A difference means that the official build or V8's defaults moved with the new release. Set that setting in [`tools/workspace/runtime_args.gn`](../tools/workspace/runtime_args.gn) to what Chrome's build has, and run the script again. A difference that can change neither what a page sees nor how fast its scripts run, such as one in how V8 reports a crash, may stay instead, with the owner's OK: add it to `DIFFERENT_ON_PURPOSE` in [`tools/workspace/v8_settings.py`](../tools/workspace/v8_settings.py), with why. Write each setting that changed into the table of that section, with where it comes from.

   On the macOS or the Linux machine, run [html5lib's tokenizer tests](building.md#the-html-tokenizers-tests) of the new release against the HTML tokenizer, which that build makes. From the new checkout's `src`, where `mitto` is the repository's `native/`, copy the new release's copy of the tests over the repository's, from where [`ORIGIN.md`](../native/test/html5lib_tokenizer/ORIGIN.md) names it, and run them:

   ```bash
   cp third_party/catapult/third_party/html5lib-1.1/html5lib/tests/testdata/tokenizer/*.test mitto/test/html5lib_tokenizer/
   out/mitto/html_tokenizer_test mitto/test/html5lib_tokenizer mitto/test/html5lib_tokenizer_failures.txt
   ```

   If the tree has moved them, such as to a newer html5lib or to a `third_party/html5lib-tests` of its own, take them from there and update `ORIGIN.md`, and copy their `README.md`, `LICENSE` and `AUTHORS.rst` along. Read the diff of the tests and what the program prints. A test that fails now, or one in [the list of failures](../native/test/html5lib_tokenizer_failures.txt) that passes, is a new test or a change to an old one. Fix the tokenizer, or put the test in the list under the reason it fails, and say which in the run's pull request.

   Do the same for [html5lib's tree construction tests](building.md#the-tree-builders-tests), against the tree builder in the new release's Runtime build, below, from where [their `ORIGIN.md`](../native/test/html5lib_tree/ORIGIN.md) names them:

   ```bash
   cp third_party/catapult/third_party/html5lib-1.1/html5lib/tests/testdata/tree-construction/*.dat mitto/test/html5lib_tree/
   out/runtime/html_tree_builder_test mitto/test/html5lib_tree mitto/test/html5lib_tree_failures.txt
   ```

   A test that now builds another tree without skipping a rule, or one in [their list of failures](../native/test/html5lib_tree_failures.txt) that passes or skips a rule, is a new test or a change to an old one. Fix the tree builder, or put the test in the list under the reason it fails, and say which in the run's pull request. A test goes in the list only where Chrome builds another tree: run the program on the new release's own copy of the tests too, as [the tree builder's tests](building.md#the-tree-builders-tests) says, and read what Chrome built for that test there.

   Copy [web-platform-tests](wpt.md) of the new release too, with the tools that serve them, from the new checkout's `src`:

   ```bash
   uv run python -m tools.wpt copy $MITTO_WORKSPACE/chromium-BUILD/src
   ```

   It replaces `tests/wpt/wpt`, `tests/wpt/khronos` and `tests/wpt/tests.json`, with M8's directories whole, the testharness.js tests of M9's and M10's parts with what they need, and [the chosen tests of Khronos' suite](wpt.md#khronos-webgl-tests). Write the build into [their `ORIGIN.md`](../tests/wpt/ORIGIN.md), with the tools' revision from `third_party/wpt_tools/README.chromium` and upstream's commit, which the message of Chromium's newest commit that imports web-platform-tests names ("Import wpt@"), as Chromium's GitHub mirror lists the commits of `third_party/blink/web_tests/external/wpt` up to the tag, and the suite's revision, from `third_party/webgl/README.chromium`. If the tree has moved a directory that [`tools/wpt/parts.py`](../tools/wpt/parts.py) or [`khronos.py`](../tools/wpt/khronos.py) names, follow it there. Read the diff of `tests.json`: each test that is new, gone or renamed, or whose timeout or needs changed, shows there. [Step 4](#4-record-baselines) records Chrome's results for the new copy, and [step 9](#9-the-known-gaps-list) compares a Page with them.

   The build of the Runtime runs [the bindings generator](runtime.md#the-bindings) over the new release's whole Web IDL database. If it stops on a kind of definition, a type or an extended attribute that it does not handle, read how the new release's `bind_gen` handles it and what it changes for a page, and teach the generator, in `extended_attributes.py` or the module that the message names. Then, on the macOS or the Linux machine, show in the run's pull request the interfaces and members that the generator adds or drops between the two Engine Releases, for review. Build its listing again in the old release's Runtime build directory, which step 3 of the run before made, so that the same generator plans both, and compare the two:

   ```bash
   autoninja -C ../../chromium-OLD_BUILD/src/out/runtime mitto/bindings:generate_bindings
   diff ../../chromium-OLD_BUILD/src/out/runtime/gen/mitto/bindings/web_idl_listing.txt out/runtime/gen/mitto/bindings/web_idl_listing.txt
   ```

   That builds the old database and the listing only, not V8. The diff names each interface and member with the features and conditions it is behind, so it shows what a page of the new release gains or loses, and what a feature now turns on. An interface with a class in [`interfaces.gni`](../native/bindings/interfaces.gni) that changed is one whose class may have to follow. The [Parity Checks of the Script Fingerprint](parity.md#the-script-fingerprint) in [step 9](#9-the-known-gaps-list) show what the new release changed in a page, against the Baselines that [step 4](#4-record-baselines) records.

   The same build runs [the style generator](runtime.md#the-style-generator) over the new release's CSS data. If it stops on a parameter that it does not know, or on one that is gone, read what the new release's scripts in `third_party/blink/renderer/build/scripts` do with it, and teach the generator, in the module that the message names. A generator that knows the new parameters refuses the old release's data, so build the old listing first, in the old release's Runtime build directory, with the generator as it was. Then compare the two:

   ```bash
   autoninja -C ../../chromium-OLD_BUILD/src/out/runtime mitto/css:style_tables
   diff ../../chromium-OLD_BUILD/src/out/runtime/gen/mitto/css/css_properties_listing.txt out/runtime/gen/mitto/css/css_properties_listing.txt
   ```

   It names each property, keyword, descriptor and media feature that the new release adds, drops, or moves behind another feature.

   Chrome's content layer, and Chrome itself, also turn some runtime-enabled features on or off when a renderer starts, which the file of features does not say: the table in `SetRuntimeFeaturesFromChromiumFeatures()` and the end of `SetRuntimeFeaturesFromCommandLine()` in `content/child/runtime_features.cc`, the web preferences that `WebViewImpl::ApplyWebPreferences()` copies, and `ChromeContentRendererClient::SetRuntimeFeaturesDefaultsBeforeBlinkInitialization()`. Look there for a feature that a member a page sees is behind, as the listing names it, and keep `CONTENT_ENABLED` and `CONTENT_DISABLED` in [`runtime_features.py`](../native/bindings/bindings_generator/runtime_features.py) to those, with where each comes from. The Parity Checks of step 9 show any that this missed, as a member that Chrome has and the Page lacks, or the other way round.
4. [Compare](building.md#compare-two-releases) the build of each older Chrome Release in the new Supported Window with the new one. A change in the network code that sets up a connection is one that Persona data may have to undo for the older Chrome Releases ([what differs between Chrome Releases](persona.md#what-differs-between-chrome-releases)). It is a decision for the milestone's plan.
5. On the macOS or the Linux machine, [compare the files that mitto ports](building.md#the-files-mitto-ports), from the build that `tools/workspace/chromium_tag` named before this run, as `git show main:tools/workspace/chromium_tag` prints it, to the new one:

   ```bash
   uv run python -m tools.workspace.upstream OLD_BUILD BUILD
   ```

   Review the diff of each upstream file. A change that a port must follow goes into the run's pull request. One that it need not follow is written down there, with why. If the script stops because a file is missing at the new build, find where its code went, and move the `Upstream:` line with the port.

   Then [record the notices of the upstream files](building.md#the-files-mitto-ports) at the new build, and write those that changed into the ports and [the third-party notices](building.md#notices-of-ported-code), in the same pull request:

   ```bash
   uv run python -m tools.upstream_notices record $MITTO_WORKSPACE/chromium-BUILD/src
   uv run python -m tools.upstream_notices write
   uv run python -m tools.workspace.notices ported
   ```

   The diff of `tools/upstream_notices.json` shows each notice that the new build changed.
6. Once the new release works, delete the old release's `chromium-<tag>` directory on each machine.

Each release has its own checkout because a shallow checkout cannot move to a new release in place: gclient would fetch every branch with full history. Until the last step, the old checkout and its build output stay usable.

### 3. Make the source export

[Make the source export](building.md#make-the-source-export) of the new release, with a slice from each of the workspace's three machines, publish it with the owner's OK, and write its URL and SHA-256 into [`tools/workspace/source_export.json`](../tools/workspace/source_export.json) and, with `uv run python -m tools.workspace.notices ported`, into [the third-party notices](building.md#the-source-of-the-code-under-the-lgpl), which name the export as where the source of the code under the LGPL is. CI and the release workflow then build the native core from it. Each slice also traces the build of [the Runtime](building.md#build-the-runtime), and the Linux slice its builds under AddressSanitizer and UndefinedBehaviorSanitizer, so the export carries the Page program's files too: V8 with the builtins profiles that step 2's bootstrap fetched for the new V8, ICU's whole data file, and Blink's Web IDL files with the scripts that build the Web IDL database. A build from the export with `--config runtime` then makes the Page program and the database with no checkout, and the slice's `-j 5` on the Mac keeps V8's compile jobs within its memory. The Windows machine's slice and its build from the archive take the Visual Studio and the Windows SDK that [step 2](#2-check-out-the-new-engine-release) checked: they stay the machine's and are not in the export, and a build from the export stops before it starts without that SDK. The Windows jobs of CI and of the release workflow install the SDK that [`.github/actions/install-windows-sdk/action.yml`](../.github/actions/install-windows-sdk/action.yml) pins, so a new SDK version goes there too, with its installer and that installer's SHA-256.

On each of the three machines, [update its parts of the third-party notices](building.md#third-party-notices), the library's and the Page program's, from builds of the new export, such as the ones that check the archive, and commit the result with the run's pull request. CI's test of the installed wheel fails on a Host whose part is wrong, and the release workflow's on a Host whose library part is. A Host's parts can also come from the run of that pull request: [merge](building.md#third-party-notices) the notices that CI's job of that Host keeps.

From the same build on the macOS or the Linux machine, check [ICU's data](building.md#icus-data) again. This check is for the library only: the Page program holds ICU's whole data file, which V8's `Intl` reads ([ICU's data and V8's snapshot](building.md#icus-data-and-v8s-snapshot)), so no item can be missing there. Disassemble the unstripped library with `objdump -d`, and find every call to ICU's entry points to its data, whose names end in the ICU version, such as `ures_openDirect_78`. A caller that the table of that section does not name, or a new caller of one that passes a name on, such as `base::CodepageToUTF16()`, may ask for an item that the library lacks. Read what it asks for, and add the item to [`native/make_icu_data.py`](../native/make_icu_data.py). The build stops if an item in that list is missing from ICU's new data.

### 4. Record Baselines

On the Windows machine, [record Baselines](baselines.md) of every Chrome Release in the new Supported Window: the Engine Release [installed](baselines.md#install-chrome), and the older ones [unpacked](baselines.md#an-older-chrome-release), each at the build that the update server gives. [Check and commit](baselines.md#check-and-commit) them, update [where each Chrome Release comes from](baselines.md#where-each-chrome-release-comes-from), and write down what the recording found under its Chrome Release on that page.

Each session records the Script Fingerprint's Baselines too, as [baselines.md](baselines.md#the-script-fingerprint) says, with no step of its own: `RELEASE/script/page.json` for a top-level page, and for its frames and its worker `same_origin_frame.json`, `srcdoc_frame.json`, `cross_site_frame.json` and `worker.json`, which keep what differs from `page.json` and go with it. Each of those must stay within [its budget](capture.md#what-a-later-case-keeps), which a test holds it to. They take the place of what the Runtime's tests compared with Chrome until M7. The [Parity Checks of the Script Fingerprint](parity.md#the-script-fingerprint) in [step 9](#9-the-known-gaps-list) compare a Page of each Persona with them, so a difference that a new Chrome brought shows there: a change that the Runtime must follow, in a class or in the generator, or a gap to keep. Say which in the run's pull request.

Each session also records [what a document requests](capture.md#documents) beside the main Request Kinds, `RELEASE/documents/http1.json`, `http2.json` and `http3.json`, with no step of its own. The wire's Parity Checks replay those cases, so a line that moved shows as a gap, as in the other files. A check skips the cases that only a page makes until a Page makes them ([parity.md](parity.md#what-a-session-cannot-replay-of-a-document)), so read the diff of these files against those of the run before in the run's pull request too: a line that moved there is a change in what Chrome sends for a Request Kind that M8's pages make, and `order` is the order of a document's requests on the wire.

The [input](baselines.md#input) is a step of its own: record it after each session, from the same user data directory, with `record-input.ps1 -UsLayout`, once whoever looks after the machine has agreed to the layout. Its Baselines are in `RELEASE/input/`.

Each session also records [what a page's style asks for](capture.md#style) and [the navigations that a click starts](capture.md#clicks) ([baselines.md](baselines.md#style-and-clicks)), `RELEASE/style/` and `RELEASE/clicks/`, each with `http1.json`, `http2.json` and `http3.json`, with no step of its own. The wire's Parity Checks replay their cases through a Page ([parity.md](parity.md#what-only-a-page-makes-of-style-and-clicks)), so a line that moved shows as a gap there too. It is a change in what an element's style, a paint worklet, a CSS module, layout's priority of an image or a user's click makes Chrome send.


On the same machine, record Chrome's results for web-platform-tests with the Engine Release installed ([wpt.md](wpt.md#chromes-results)), from a copy of the repository that has step 2's copy of the tests: two recordings from new user data directories, which take about 100 minutes for M8's tests and 50 for M9's. Copy `tests/wpt/chrome.json` and `tests/wpt/display.json` back, and check that the build it printed is the Engine Release's, and in the diff of `display.json` that the viewport is still 800 by 600. Its diff shows what the new release and the new tests changed in Chrome's results. A test that is flaky now, with a line for each result, is worth a look in the run's pull request: a test whose two recordings disagree is held to either.

Then check for the Platform Runtime component, which [no Chrome has shown so far](capture.md#what-this-does-not-cover-1). Start Chrome of each Chrome Release from a new user data directory with [the first five flags](baselines.md#what-it-does), leave it for 15 minutes, and open `chrome://components`. Write down whether it lists Platform Runtime, and whether the user data directory has a `PlatformRuntime` directory. If one does, the component reaches Chrome, and by Chrome's source its library can change the lines Chrome adds for [Google's domains](capture.md#what-chrome-adds-for-googles-domains). That is a decision for the milestone's plan.

### 5. Check for Merkle Tree Certificates

With `VerifyMTCs` on, Chrome adds the IDs of its Merkle Tree CAs to `trust_anchors` ([what this does not cover](capture.md#what-this-does-not-cover)). [`native/feature_list.cc`](../native/feature_list.cc) states it off, so a Session would not follow. When the Engine Release moves, check three places:

- In the new checkout on the workspace, the default of `kVerifyMTCs` in `net/base/features.cc`.
- On the Windows machine, the variations seed of each recording. `chrome://version/?show-variations-cmd` of a recording start must not name `VerifyMTCs`, and neither may the seed itself, `VariationsSafeSeedV2` in the user data directory, once decompressed ([how to read it](baselines.md#the-variations-seed-and-the-country)). `record.ps1` keeps a feature or field trial in `chrome.txt` when its name has `mtc` in it, so `chrome.txt` shows one that a recording drew.
- In the new Baselines, `trust_anchors` in each ClientHello. The Parity Checks of [step 9](#9-the-known-gaps-list) show a gap there if Chrome sent more IDs than the compiled-in root store has.

Write the answer down under the recording in [baselines.md](baselines.md). If any of the three shows `VerifyMTCs` on, what a Session sends is a decision for the milestone's plan.

### 6. Write the Persona data

For each Chrome Release whose Baselines are new:

```bash
uv run python -m tools.release persona RELEASE
```

This writes `src/mitto/personas/chrome_RELEASE_windows.json` from `tests/baselines/RELEASE`, [as persona.md describes](persona.md#write-one). For the new Engine Release, also name its Persona in [`src/mitto/_persona.py`](../src/mitto/_persona.py): a constant like the others, its entry in `__all__` and in `WINDOWS_PERSONAS`, and `ENGINE_RELEASE_PERSONA`. The tests that check what a Session presents by default name the Engine Release, and fail until they move with it. The README's line follows in [step 8](#8-drop-the-oldest-chrome-release).

Then work out again what a Page of each Persona turns on and off beside the new Engine Release's runtime-enabled features and V8's defaults, from each Chrome Release's tag and today's variations seed of its milestone ([persona.md](persona.md#what-a-page-of-each-persona-turns-on-and-off)):

```bash
uv run python -m tools.release page-features
```

It takes the Engine Release's build from `tools/workspace/chromium_tag`, which [step 2](#2-check-out-the-new-engine-release) wrote, and each Persona's build from its file, reads their files from Chromium's Gitiles servers and the seeds from Google's variations server, and writes `page_features` into each Persona's file, the oldest's too until step 8 drops it, its lists and `deprecated_unload`, what the seed says of unload's deprecation. It prints, for each Persona, what its lists gain and lose, how `deprecated_unload` changes, what the seed switches and what goes to review.

Run it on the day that [step 4](#4-record-baselines) records the Baselines, once it has. The variations server only gives the seed of the moment, and a Persona's data and its Baselines have to come from one seed, as the Baselines and a real installation do. The script reads the version of the seed that each Chrome Release's Baselines were recorded with from the `Variations seed:` line of their `chrome.txt`, and the report says when it differs from the one it fetched. Then run it again, or record again, so that both have the same seed.

Put the report into the run's pull request, and decide on each item under "To review":

- **A seed other than the Baselines'.** As above.

- **A feature on in an older Chrome Release that the Engine Release's file no longer has.** It shipped for good or it is gone. Look for its members in the listing's diff of step 2, and in the old release's IDL files. A member that a page of the older release sees and the Engine Release no longer has is a Known Gap of that Persona: write it, with why, under [what an older Persona cannot turn off](persona.md#what-an-older-persona-cannot-turn-off).
- **A V8 feature that an older Chrome Release shipped and the Engine Release's V8 cannot turn on.** The same, if a page can see it.
- **A state that the Engine Release's dependencies between features cannot give.** Turn on or off the feature that it depends on or that implies it, in the script, if that gives the older release's state, or write it down as a Known Gap.
- **A file that sets runtime-enabled features or V8's flags and differs from the Engine Release's**: `content/child/runtime_features.cc`, `gin/gin_features.cc`, `gin/v8_initializer.cc` or `content/renderer/render_process_impl.cc`. Read the diff between the two tags. An entry that turns a feature on from the default of a `base::Feature`, a default that moved or a flag that one of them sets for every renderer, which a page can see, goes into the script.
- **A `V8Flag_` feature that the seed turns on with parameters that no more than half of all installations share.** The Page sets no flag for it, since its groups disagree on the value. Whether a Page needs one is a decision for the milestone's plan.
- **A study of the seed whose filter follows the machine**, such as Windows' version, and switches a runtime-enabled feature, a `base::Feature` that a rule of `ResolveInvalidConfigurations()` reads, or a V8 flag. Its features stay as they are by default, and whether the Machine should decide them is a decision for the milestone's plan.
- **Unload deprecated on part of the hosts with a bucket of each installation's own.** `DeprecateUnloadByBucket` gives each installation a bucket, so the Persona has none, and a Page deprecates unload only on the hosts of the allow list. Whether the Machine should draw a bucket is a decision for the milestone's plan. Parameters of `DeprecateUnload` or `DeprecateUnloadByAllowList` that no more than half of all installations share go to review too, with those of the most in the Persona.
- **Unload deprecated on the hosts of an allow list.** Once the buckets no longer take every host, the hosts of `DeprecateUnloadByAllowList`'s list change what a page sees, so they go into each Persona's file, and the report names how many. Read them before the run's pull request takes them: while the buckets took every host, the files held none ([persona.md](persona.md#what-a-page-of-each-persona-turns-on-and-off)).

Write the counts of each Persona's lists, what the seed switches and the Known Gaps under a new record in persona.md, as for the Chrome Releases there.

Then run `uv run pytest tests/test_persona.py tests/release`. If the script refuses, for example because a Content-Type is not the one it knows, Chrome has changed what a request sends. Change the script and [persona.md](persona.md) to say what it does now.

### 7. Refresh the table of Machines

```bash
uv run python -m tools.release machines
```

This fetches the public statistics that [the table of Machines](persona.md#the-table) is made from again, writes them to [`tools/release/machine_statistics.json`](../tools/release/machine_statistics.json), and writes [`src/mitto/machine_table.json`](../src/mitto/machine_table.json) from them. It prints the period it took from each source, and whether that is new, revised or as before. It also writes [`src/mitto/time_zones.json`](../src/mitto/time_zones.json), [the time zones](persona.md#the-time-zone) that Chrome on Windows can give a page, from the ICU that the build in `tools/workspace/chromium_tag` pins, and says whether they changed. Then read the diff:

```bash
git diff -- tools/release/machine_statistics.json src/mitto/machine_table.json src/mitto/time_zones.json
```

| Source | How often it updates | What a refresh takes |
| --- | --- | --- |
| StatCounter: Windows 10 against 11, and the display in CSS pixels | Monthly. A month comes out on the second of the next, and StatCounter revises it for 45 days from then | The newest month it no longer revises, so a month counts from the middle of the month after next. It asks the CSV link that StatCounter's pages use for their download, which StatCounter does not document |
| Firefox Public Data Report: the display in pixels, the memory and the processor cores | Weekly, at stable JSON addresses under `data.firefox.com/datasets/desktop/hardware` | Its newest week |
| Firefox Public Data Report: the GPUs' vendors and models, and the systems of the same computers (`osName`) | Weekly, at the same place | The newest week that all three have and that does not start from 20 December to 6 January, as the shares of the systems correct those of the GPUs. In those weeks fewer computers at work are on, and the vendors' shares move by more than a point, which the next release would have to take back |
| ICU's windowsZones table, from Unicode's CLDR: the time zones | With each build of Chromium that rolls ICU | The table of the ICU that the Engine Release's `DEPS` pins, through Chromium's Gitiles servers |

The statistics' diff shows which shares moved, and the table's what that does to the weights. The table's credits name the period of each source, so they follow what was fetched, and [`MACHINE_TABLE_NOTICE`](../MACHINE_TABLE_NOTICE) leaves the periods to them. The owner's weights, which the table marks, stay as they are: they are in [`tools/release/machines.py`](../tools/release/machines.py), and only a change there moves them. A name that a source did not give before, such as a new version of Windows or a new display size, counts only where [persona.md](persona.md#the-table) says the table takes it, so look for one in the diff.

If a source does not answer, or answers in a form the script does not read, such as a CSV of another month or JSON without its shares, the script says which and why, exits with an error and changes none of the files. The table then stays as it was for this run: say so in the run's pull request. A form that has changed for good is a change to [`tools/release/machine_sources.py`](../tools/release/machine_sources.py) and to the answers saved in `tests/release/data`, which `tests/release` checks it with, and no network.

`--saved` writes the table from the statistics as they are and fetches nothing, such as after a change to an owner's weight. It leaves the time zones as they are.

The refresh rate has no source that the table can take, and keeps [the owner's weights](persona.md#how-common-each-one-is), in the shape of GLAM's shares. Compare them with what GLAM gives for the newest version of Firefox that it has, on Windows:

```bash
curl -s https://glam.telemetry.mozilla.org/api/v1/data/ -H 'Content-Type: application/json' -d '{"query": {"channel": "release", "os": "Windows", "process": "parent", "probe": "gfx_target_frame_rate", "product": "fog", "aggregationLevel": "version", "app_id": "release", "ping_type": "metrics"}}'
```

Each version has an entry for each kind of aggregation. The one whose `client_agg_type` is `max` counts each client once, by the highest rate it reported, and its `histogram` gives each bucket's share, by the bucket's lower end, such as `56.53` for 60 Hz. If the shares have moved by more than a point, bring the owner new weights for `_REFRESH_RATES` in [`tools/release/machines.py`](../tools/release/machines.py), and say so in the run's pull request.

#### The GPUs

[`tools/release/gpus.py`](../tools/release/gpus.py) holds the GPUs of the table, with the ranges of processors, memory, display width and refresh rate that each goes with, whether Windows 11 supports its processor, and the owner's shares of the families that Firefox does not name. Each run, `--saved` too, [works out the GPUs' weights again](persona.md#the-table), so that whole Machines have the shares of vendors and families whatever moved, the GPUs' shares or the weights of another group. So the diff can show new weights for every GPU when only the displays moved.

Two lines of what the script prints, and one error, ask for a change to `FAMILIES` there:

- **`GPUs that Firefox names and tools/release/gpus.py does not`**: a family has grown past about 1%. Add it, with one to five of its GPUs: each one's device ID from the [PCI ID Repository's list](https://pci-ids.ucw.cz/), whose version the source of the table's `gpu` group names, the name that its driver gives it, and its ranges. Give [`src/mitto/_gpu.py`](../src/mitto/_gpu.py) its samples and its video formats, from the makers' tables that [persona.md](persona.md#the-gpu) links. A test fails for a GPU that has none there.
- **`GPUs of tools/release/gpus.py that Firefox no longer names`**: a family has fallen below it. Its GPUs have left the table, and its share goes to the vendor's other families. Nothing has to change, and the family can stay for a run in which it comes back.
- **An error that a GPU goes with too few Machines for its share**: its ranges leave it too few processors, displays or sizes of memory. Widen them if the GPU is found with more, or bring the owner other shares.

NVIDIA's cards and most of AMD's have no name in Firefox's report, so a new generation never shows there. Look at their list once in a few runs, and bring the owner new shares when one is missing. A Machine whose values no range holds gets the one GPU that has a row without ranges, and a test fails when that is more than 4 in 1,000: then find out which Machines these are, and widen the ranges of a GPU that goes with them.

Ten of Intel's GPUs are of processors that Windows 11 does not support, and [go with Windows 10](persona.md#what-goes-together). Their shares follow Windows 10 by themselves: the script lowers them as the table's part of Windows 10 falls against Firefox's. But the fewer Machines have Windows 10, the more of these GPUs go with Windows 11, and a test fails when that is 7% of Machines or more. Then, or when the script says that one of these GPUs goes with too few Machines:

1. Look whether Microsoft's lists still leave these processors out, and whether a public source now counts them on Windows 11. That one in ten is there is [the owner's assumption](persona.md#how-common-each-one-is), `_ON_WINDOWS_11`, and the weight of their rows for Windows 11 is the owner's too, `_PART_ON_WINDOWS_11`.
2. If neither has changed, bring the owner a table without the oldest of them: take the family out of `FAMILIES` and put the name that Firefox gives it into `_LEFT_OUT`, as Sandy Bridge's. Its share goes to Intel's other families. Kaby Lake stays with 0x5917 alone, which Windows 11 supports.
3. See whether the test for Machines with no GPU then fails. Without these GPUs the weights of some others, such as the GT 1030's, come near the one of the row without ranges, and that row is drawn too often. Give the GPUs' weights more parts than `_PARTS` in [`tools/release/machines.py`](../tools/release/machines.py).

Firefox stops naming Windows 10 once it falls below about 1%. The script then stops and says that the shares of systems have to name it. By that time the table should have neither Windows 10 nor these GPUs, which is the owner's decision.

#### The fonts' numbers

A Page measures text from [numbers of Windows' fonts](persona.md#the-fonts). They change when a Windows update changes a font or DirectWrite, and when a new Chrome measures or falls back in another way, so take them again in each run. On the Windows machine of [step 4](#4-record-baselines), once Windows has its updates, with the Engine Release's Chrome and no other program's font in a family of Windows':

```powershell
uv run --only-group fonts python -m tools.fonts collect OUT --chrome C:\path\to\chrome.exe --emoji-test C:\path\to\emoji-test.txt --seed
```

`emoji-test.txt` is Unicode's list of emoji, which the Engine Release's checkout has at `third_party/rust/chromium_crates_io/vendor/unicode-width-v0_2/tests/emoji-test.txt`. ICU's tests have one too, but of Emoji 5.0, and the command takes none older than the one of the numbers before. When a newer one comes, raise `EMOJI_VERSION` in [`tools/fonts/cases.py`](../tools/fonts/cases.py). The command starts Chrome headless, once for each scale and each from a new user data directory, which it leaves in `OUT\profiles`. Give it a new folder as `OUT`: a run that stopped goes on when the command runs again, but numbers from another Windows, Chrome or font file are never mixed. It reads only Windows' fonts and the user's, and lists the faces of any family that a Machine does not claim without reading them. The numbers that reach the repository are only those that the next command takes from `OUT`, so copy `OUT` without `profiles`, and commit none of it.

Then, on a machine with the Engine Release's checkout:

```bash
cp -R native/fonts/data/windows_11 /absolute/path/to/before
uv run python -m tools.fonts write /absolute/path/to/OUT native/fonts/data/windows_11 --chromium "$MITTO_WORKSPACE/chromium-$(cat tools/workspace/chromium_tag)/src"
uv run python -m tools.fonts diff /absolute/path/to/before native/fonts/data/windows_11
uv run python -m tools.fonts expect /absolute/path/to/OUT native/test/fonts/windows_11.json --chromium "$MITTO_WORKSPACE/chromium-$(cat tools/workspace/chromium_tag)/src"
uv run pytest tests/fonts
```

Windows 10 has numbers of its own, in `windows_10` in place of `windows_11` in these commands. Take them in the same way, from a Windows 10 22H2 machine with its updates and no feature or program added. Its font files hardly change any more, as its general support ended in October 2025, but a new Chrome can measure its fonts in another way and Windows 11's as before. Without such a machine in a run, the numbers and the cases of `windows_10` stay as they are, `fonts_test` then checks them against the older Chrome, and the run's pull request says so. `list.json` has what they were read from: the build of Windows, the version of Chrome, and the size and SHA-256 of each font file. So a later run can tell whether a machine's fonts are still those, whatever updates it has had since.

`write` stops, and says why, at a font that `collect` could not read, at glyphs of upright text with two advances or that differ by script where the numbers have one for all, at a font that trims punctuation by `chws` or `vchw`, for which a Page has no rule, at numbers that a Page's rules for GDI's widths or a made-up bold would not give, where DirectWrite gives a character a font that a Machine does not claim, and where Chrome took another font than its own lists say. The last means that Blink's rule has changed: follow it in [`tools/fonts/chrome_fallback.py`](../tools/fonts/chrome_fallback.py) and in [`native/fonts/font_fallback_win.cc`](../native/fonts/font_fallback_win.cc), whose upstream files are in [step 2](#2-check-out-the-new-engine-release)'s comparison. `diff` says face by face what changed, and `expect` writes what Chrome made of the fonts, which [`fonts_test`](building.md#the-fonts-test) checks a build of the Runtime against. Where the test finds more or fewer differences than its `kKnownGaps` has, find out why, and correct the count there and in the docs that give it. Put the differences into the run's pull request, with the version of Windows.

### 8. Drop the oldest Chrome Release

```bash
uv run python -m tools.release drop
```

This deletes the oldest Persona's file, its Baselines, the Script Fingerprint's among them, and its entries in the known-gaps lists of the wire, of the Script Fingerprint and of input, and takes its name out of `src/mitto/_persona.py`. It also writes the line of [`README.md`](../README.md) that names the Supported Window, from the Personas that are left and `ENGINE_RELEASE_PERSONA`, in the words that `tests/test_docs.py` checks. It refuses while there are only three Personas, so it only runs once the new Engine Release has one. It also refuses, without changing anything, if `_persona.py` names the oldest anywhere else, if the Engine Release is not the newest Persona, or if the README has no such line. It then prints any other line of code that still names it, by its Persona, a build or its `User-Agent`. A line in `tests/release` that holds what Chromium Dash said on one day is a record and stays.

Then go through the docs with the [rule below](#lines-that-name-a-chrome-release), with the dropped Chrome Release in place of `RELEASE`:

```bash
git grep -n -w RELEASE -- docs
```

The run that drops Chrome 155, the Chrome 158 run, also gives text modules a Request Kind of their own, by the owner's choice of 2026-11-19 ([parity.md](parity.md#what-a-session-cannot-replay-of-a-document)): Chrome 155 has no text modules, so its Persona can have no lines for one. Add `RequestKind.MODULE_TEXT` from the `module_text` case of the documents' Baselines, as `RequestKind.MODULE_JSON` came from `module_json`, with its source in `tools/release/persona.py`, and write the file of each Persona that the run keeps again, 156's and 157's too, with `tools.release persona` as in [step 6](#6-write-the-persona-data), since a Persona's file with no lines of a Request Kind cannot send one. Let a Page's text modules take it, replay `module_text` through it and drop its `made_by_a_page`. The list of differences of web-platform-tests in [step 9](#9-the-known-gaps-list) then loses the four lines of text modules' `Accept` and `Sec-Fetch-Dest`.

### 9. The known-gaps list

On a macOS or Linux Host, [build the native core from the new export](building.md#build-from-the-source-export), then [write the known-gaps list again](parity.md#the-known-gaps-list) with `MITTO_NATIVE_LIBRARY` set, and read its diff. Then build [the Runtime](building.md#build-the-runtime) from the same export, put the Page program beside the library, and write the [Script Fingerprint's list](parity.md#their-known-gaps-list) again with `uv run python -m tools.parity --script`, and [that of input](parity.md#the-known-gaps-list-of-input) with `uv run python -m tools.parity --input`. A gap of the kind `shape`, `persona` or `machine` there is for the Runtime to match, since the exit of M7 keeps Known Gaps of missing behaviour only, unless it is what an older Persona cannot turn off, such as a member that its release installed in another order. With the owner's OK, that one stays as a Known Gap of that Persona: write it under [what an older Persona cannot turn off](persona.md#what-an-older-persona-cannot-turn-off), as a new record. The Parity Checks now run every Persona on the new engine, so a gap of an older Chrome Release that the run brought is network code that moved. It goes back into Persona data, as [persona.md](persona.md#what-differs-between-chrome-releases) says how, or the owner decides to keep it. Write down what differs between the Chrome Releases of the new Supported Window on that page, as a new record.

Last, with the same library and Page program, write the list of differences of [web-platform-tests](wpt.md#the-list-of-differences) again, which gives every test its full timeout, and read its diff:

```bash
uv run python -m tools.wpt differences
```

A test whose result changed against the list is a new test, a changed test, a change in Chrome or a change in the Runtime. The diffs of `tests.json` and `chrome.json` from steps 2 and 4 tell which. Fix the Runtime where a Page should follow, or keep the difference, and say which in the run's pull request. A difference of a test that needs what a later milestone gives stays. Each line keeps its owner, and a new difference belongs to the ticket of its test's part, or to the one that the run gives it with `move` ([wpt.md](wpt.md#who-owns-a-difference)).

### 10. The version

Raise `version` in [`pyproject.toml`](../pyproject.toml) and run `uv lock`, which writes it into `uv.lock` too. Gather the lines in `changelog.d/` into the version's entry in `CHANGELOG.md`, as [What changes for callers](#what-changes-for-callers) says, and read the notes of the version's GitHub release, which hold that entry:

```bash
uv run python -m tools.release changelog X.Y.Z
uv run python -m tools.release notes X.Y.Z
```

A run adds to the entry what it changes for callers itself, such as the Persona that [step 8](#8-drop-the-oldest-chrome-release) dropped, whose name `persona=` refuses from then on. Without an entry for the version, the second command stops and says so, and so do `tests/release` and the first job of the release workflow. While `changelog.d/` still holds a file, the second command and that job stop and name it. The run's pull request then holds everything from step 2 on.

### 11. The tag

Once the pull request is merged, tag its commit on `main` as `vX.Y.Z`, with the version of step 10, and push the tag, with the owner's OK. The tag starts the publish.

### 12. The publish

The tag starts [the release workflow](building.md#the-release-workflow), `.github/workflows/release.yml`. It checks that the tag is the version in `pyproject.toml` and that its commit is on `main`, builds the wheels from nothing, with no Actions cache, on the hosted runners that CI uses, and runs every test against each installed wheel. It then waits for the owner's approval in the `pypi` environment: approve the run's deployment once the three builds have passed. It uploads the wheels to PyPI with Trusted Publishing. No API token can upload to `mitto`. The symbols archives go to the GitHub release of the tag, not to PyPI, and so does the source export that the wheels are built from, which the workflow's first job downloaded and checked against its pin. With the tag, that export is the [complete source of the code under the LGPL](building.md#the-source-of-the-code-under-the-lgpl) that `THIRD_PARTY_NOTICES` lists, and the notices say that the version's GitHub release carries it. There are wheels only, and no sdist. Last, it installs the version from PyPI on each Host and makes a request with it.

A [dry run](building.md#a-dry-run) does the same with a pre-release on TestPyPI, and needs no tag and no approval.

## A patch run

Between two runs, Chrome ships patch builds of each milestone, and many of them fix security bugs. Some fix code that mitto ships and that reads what servers send, such as `//net`, BoringSSL, QUICHE, and the parts of `//base` and ICU that the native core links, and V8 once the **Runtime** ships. A patch run moves the engine to such a build of the **Engine Release**, and ships a patch version.

### When one starts

The owner chose this on 2026-11-10, in [#188](https://github.com/darionxt/mitto/issues/188):

- By default, none starts. A fix in a patch build reaches mitto with the next run, whose [first step](#1-find-the-builds) takes the newest pinnable build of the next milestone, which carries the same fix. 157.0.8103.39 carried the fix for a 206 that overruns its range, which 156.0.8078.79 shipped first.
- The owner may start one when the newest pinnable build of the Engine Release carries a fix, in a file of the source export, that the release notes rate Critical or say is exploited in the wild. It is the owner's call each time, and nothing promises one.
- It has no deadline, and follows Chrome's build when the owner has the time.

### Find what a build changes

Run this after the [Chrome Releases](https://chromereleases.googleblog.com/) blog posts a stable update for desktop of the Engine Release:

```bash
uv run python -m tools.release patch-builds
```

It lists each Windows stable build of the Engine Release after the build in [`tools/workspace/chromium_tag`](../tools/workspace/chromium_tag), from Google's version history, partial rollouts included, with the day it first went out and whether it can be pinned. For each one it gives the commits since that build that change files of the [source export](building.md#make-the-source-export), and the severest fix that the release notes list for them. Its last line says whether a build carries a fix for which the owner may start a patch run. `--since BUILD` and `--until BUILD` look at other builds of the same milestone, and `--archive PATH` reads a local copy of the export instead of downloading the pinned one, which is 34 MiB. It needs the network, and no workspace, and took about 20 seconds.

The bugs behind a fix stay restricted until most users have it, but what changed does not. Each build is a tag of Chromium's repository, and the commits between two tags are public on its Gitiles server as soon as the build ships. The command reads them there:

- A file counts when the export holds it. `chrome/VERSION` changes in every build, and `DEPS` with every roll, so neither counts by itself.
- A submodule that the export holds files of, such as BoringSSL in `third_party/boringssl/src`, QUICHE, ICU or V8, moves in a commit of Chromium's that rolls it, such as one titled "Roll commits from side projects". The command reads the submodule's own commits between the two that Chromium names, and counts those that change files of the export. It does not read a submodule that the export holds nothing of, such as Skia.
- It lists apart a commit that changes `DEPS` and rolls no submodule, because one can move the toolchain that the export pins in `export.json`.
- It says when a build lacks a commit of the engine's build that changes exported files. A respin on a branch of its own can: 157.0.8103.50 and 157.0.8103.51 are on a branch from 157.0.8103.38, and lack the one commit of 157.0.8103.39, which only sets its version.
- The release notes list each security fix with the number of its bug and how severe it is, and a commit that fixes it names the same number on a `Bug:` line. The command matches the two, from the blog's posts of about the last two months. A revert names the bugs of the change it reverts, so the command shows the fixes it takes out, and a build carries a fix only when more of its commits bring the fix than revert it.
- Rolls can bring a commit of a submodule in and take it out again, such as a roll and its revert. The command counts what the build ends up with.

The notes only rate what the commits show. They can list a fix late or leave it out, and they name the component that the bug was filed under, which need not be where the fix is. The commits decide what a build changed.

### What the patch builds of 155 to 157 changed

Measured on 2026-11-10 with the command, against the export of 157.0.8103.39, for each pinnable patch build of a Chrome Release while it was the newest stable one:

| Build | Pinnable from | Days to the next stable date | What it changed in exported files | Fixes in the notes |
| --- | --- | --- | --- | --- |
| 155.0.8059.80 | 2026-10-13 | 7 | `net/socket/transport_client_socket_pool.cc` | Critical CVE-2026-110161, use after free in Network |
| 155.0.8059.85 | 2026-10-15 | 5 | Nothing | |
| 156.0.8078.74 | 2026-10-27 | 7 | The HTTP cache, ICU's `charstr.cpp` and its time zones, `base/metrics`, the epoll pump of `//base`, and the blocklist of certificates | High CVE-2026-118352 in the cache, CVE-2026-118318 in ICU, which the notes file under V8, and CVE-2026-118335 in Metrics. The blocklist, which adds eMudhra's compromised intermediates, is in no notes |
| 156.0.8078.80 | 2026-10-29 | 5 | How the HTTP cache handles a 206 that overruns its range | High CVE-2026-76029, improper input validation in Network |
| 157.0.8103.51 | 2026-11-09 | 8 | Nothing | |

- Three of the five changed exported code, and each of those carried a High or Critical fix. By the owner's rule, only 155.0.8059.80 called for a patch run.
- Each came five to eight days before the next stable date, so the next run followed within about a week.
- The notes of 2026-11-09 list nine fixes for 157.0.8103.50 and 157.0.8103.51. Those builds bring the two in XML. One shipped in 157.0.8103.39 already, and no commit from 157.0.8103.27 to 157.0.8103.51 names the bugs of the other six.
- V8 rolled in four of the five, and the notes listed V8 fixes for each of those four. The export holds V8 since `mitto-chromium-157.0.8103.39-3.tar.xz`, so nearly every patch build now changes exported code. Against that export, the command finds 25 commits in exported files from 157.0.8103.27 to 157.0.8103.39 where it found the HTTP cache's fix alone before: 10 rolls of V8 with their fixes, High ones among them, and a change of Blink's `runtime_enabled_features.json5`, which the Web IDL database reads.

### What a patch run does

It takes the newest pinnable build of the Engine Release that the command names, and goes through fewer steps than a run:

1. Write the build into `tools/workspace/chromium_tag`, as in [step 2](#2-check-out-the-new-engine-release), and make the source export of it, with the third-party notices and, if the build rolled ICU, a new check of ICU's data. First [update the pinned export on one machine](building.md#update-the-export-to-a-patch-build), from the diff between the two tags, which needs no checkout of the new build. If the script says that the diff can add a file to the build, [make the source export](#3-make-the-source-export) as in a run instead, from a new checkout and a slice on each of the workspace's three machines. Either way, build from the new archive with no checkout on each machine that made a part of it, publish it with the owner's OK, pin it and write the pin into the notices as [step 3](#3-make-the-source-export) does, and let CI build it on every **Host**. When the export is made as in a run, a build file changed, and that can move what V8 compiles with, so also check [V8's settings](#2-check-out-the-new-engine-release) in the new checkout on each machine, as step 2.3 of a run does. The updated export cannot move them: the script stops at any change to a build file.
2. [Compare the files that mitto ports](building.md#the-files-mitto-ports) from the engine's old build to the new one, as step 2.5 of a run does, and review them the same way: `uv run python -m tools.workspace.upstream OLD_BUILD BUILD` on the macOS or the Linux machine. A change that a port has to follow goes into the patch run's pull request. The record of the upstream files' notices stays as it was read, at an earlier build of the branch, which its test allows. If a diff changes a notice, record the notices again from a checkout of the new build, as step 2.5 of a run does.
3. Record no Baselines of the Script Fingerprint, as a patch run records none of the wire's: the owner chose this on 2026-11-13, in [#213](https://github.com/darionxt/mitto/issues/213). Until the next run, the Engine Release's Persona keeps the build of its Baselines, and the Script Fingerprint names that build too, in the `fullVersionList` and `uaFullVersion` of `getHighEntropyValues()`, so a recording of the new build alone would name a build that the Persona does not. A patch build can still change what a page sees, as 157.0.8103.39 changed Blink's runtime-enabled features ([above](#what-the-patch-builds-of-155-to-157-changed)), and that shows in two places. CI's [Parity Checks of the Script Fingerprint](parity.md#the-script-fingerprint) compare a Page of the new build with the run's Baselines, so a gap there is what the patch build changed in a page, and a decision for the owner, as on the wire.

   The same holds for [web-platform-tests](wpt.md): a patch run copies no tests and records none of Chrome's results, and CI's `wpt` jobs compare a Page of the new build with the run's, so a difference there is what the patch build changed in a page.

   The other is the generators' listings: show in the patch run's pull request the interfaces and members, and the CSS properties, that the generators add or drop between the two builds, as step 2.3 of a run does. Without a new checkout, compare the builds of the old archive and the new one with `--config runtime` on the macOS or the Linux machine, in the directories `OLD` and `NEW` that built them. From the repository's root, link the old one to this branch's `native/`, as `export.py build` linked the new one, so that the same generators plan both, and build its listings again, which takes seconds:

   ```bash
   ln -sfn "$PWD/native" OLD/chromium-OLD_BUILD/src/mitto
   (cd OLD/chromium-OLD_BUILD/src && third_party/ninja/ninja -C out/runtime mitto/bindings:generate_bindings mitto/css:style_tables)
   diff OLD/chromium-OLD_BUILD/src/out/runtime/gen/mitto/bindings/web_idl_listing.txt NEW/chromium-BUILD/src/out/runtime/gen/mitto/bindings/web_idl_listing.txt
   diff OLD/chromium-OLD_BUILD/src/out/runtime/gen/mitto/css/css_properties_listing.txt NEW/chromium-BUILD/src/out/runtime/gen/mitto/css/css_properties_listing.txt
   ```

4. Record no Baselines and write no Persona data, but what a Page of each Persona turns on and off: its lists are against the engine's runtime-enabled features, which a patch build can change. Run `uv run python -m tools.release page-features` and review its report, as [step 6](#6-write-the-persona-data) of a run does. Its seed is the day's, so the report says that the Baselines have an older one, which the next run brings together. Step 2 gives the checkout and the Baselines of the Engine Release the same build, and a patch run is the exception: until the next run, the Engine Release's Persona keeps the build of its Baselines, which `sec-ch-ua-full-version` and `sec-ch-ua-full-version-list` name, while the engine runs the new build. CI's Parity Checks still compare the engine with those Baselines, so a gap there is network code, or for the Script Fingerprint the Runtime, that the patch build changed, and a decision for the owner.
5. Raise the patch in [the version](#10-the-version), gather `changelog.d/` into its entry as that step does, and write in the entry each fix that the build brings to exported files, with its severity and CVE from the command, and that the Persona still names the build of its Baselines. Then [the tag](#11-the-tag) and [the publish](#12-the-publish), as in a run.

## What changes for callers

[`CHANGELOG.md`](../CHANGELOG.md) says what changes for callers in each version, under a heading `## X.Y.Z`, newest first: what a Session sends now, what a caller has to change, and what an older mitto cannot read any more. The notes of the version's GitHub release hold the entry after their first paragraph, which names the Supported Window and the Engine Release.

A change that callers will notice says so in the pull request that makes the change, in a file of its own in `changelog.d/`, named after its branch: `changelog.d/frame-storage.md` for the branch `feat/frame-storage`. The file holds the lines as the entry will: one item of its list a line, starting with `- `, with relative links from the repository's root. So two pull requests never change the same lines, where each used to add to the end of one list in `CHANGELOG.md`, and the second to merge had to merge `main` again. `tests/test_docs.py` checks the files as it checks `CHANGELOG.md`, and `tests/release` that the release can gather each one. Lines already in `CHANGELOG.md` stay where they are.

The release's own pull request gathers the files into the entry of the version that ships them: the next minor version, whether a run makes it or [a change ships in one of its own](#when-a-run-starts), or a patch that ships before it. A patch's pull request gathers what its own branch holds, as a run's does:

```bash
uv run python -m tools.release changelog X.Y.Z
```

The command writes each file's lines at the end of the version's entry, after the lines that it already has, in the order that the files came to `main`, and deletes the files. A version with no entry yet gets its heading, above the newest version before it, and the pull request writes the entry's first paragraph, as before. The command reads that order from git's history, so it runs in a clone with the history of `main`: in a shallow clone, every file would seem to come in one commit, and they would go by name. Until `changelog.d/` is empty, `tools.release notes` and the first job of the release workflow, a dry run's too, stop and name the files left.

Every version needs an entry, a patch too. A patch is made for its fix, and its notes are where a caller reads what it fixes and whether to take it. Without an entry, they would only say again what the notes of the version before said.

The release workflow writes the notes before it builds anything, and a dry run of a pre-release, such as `0.2.0rc1`, takes the entry of the release it comes before, so it shows the notes as that release will have them. GitHub shows each line of the notes on a line of its own, so a paragraph or an item of a list is one line, as on these pages. A relative link, such as `docs/api.md#machine`, leads from the repository's root, and the notes link it at the version's tag.

## Lines that name a Chrome Release

A line in the README or the docs that names a Chrome Release does one of two things:

- **It records what was measured.** It says which build, and usually which day, gave the result, such as the sections of [baselines.md](baselines.md) on each recording, what [capture.md](capture.md) measured, [what differs between Chrome Releases](persona.md#what-differs-between-chrome-releases), the milestones in [roadmap.md](roadmap.md) and what [`CHANGELOG.md`](../CHANGELOG.md) says a version changed. It stays as it was when the Supported Window moves, also once its Chrome Release has left, because it is still what was measured. A new measurement gets a record of its own, which says what it replaces.
- **It states the present Supported Window.** It follows the Window, and only these places hold one:
  - The line of [`README.md`](../README.md) that says which Chrome Releases this version presents, which [step 8](#8-drop-the-oldest-chrome-release) writes. A test checks it against `WINDOWS_PERSONAS` and `ENGINE_RELEASE_PERSONA`, and that no other line of the README names a Chrome Release.
  - [`persona=` in api.md](api.md#persona), which names every Persona and shows one in its example. A test checks that it names every Persona in `WINDOWS_PERSONAS`.
  - [Where each Chrome Release comes from](baselines.md#where-each-chrome-release-comes-from), with the build and the installer of each Chrome Release's Baselines.

Everywhere else, a page says "the Supported Window", "the Engine Release" or "an older Chrome Release", and links to one of those places. A procedure writes `RELEASE` or `BUILD` where a Chrome Release or a build goes.
