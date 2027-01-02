# web-platform-tests

M8 holds the **Runtime** to Chrome's results in [web-platform-tests](https://web-platform-tests.org/), failures included, M9 to those of style, layout and input, and M10 to those of graphics, sound and cryptography ([roadmap.md](roadmap.md)). A harness runs each testharness.js test of the chosen directories in a **Page**, compares each subtest's result with what Windows Chrome of the **Engine Release** gave, and holds the differences to a list in the repository, as the [Parity Checks](parity.md) hold theirs to their **Known Gaps**. Terms in **bold** are defined in [CONTEXT.md](../CONTEXT.md). [darionxt/mitto#260](https://github.com/darionxt/mitto/issues/260) found how, and chose M8's directories, [#720](https://github.com/darionxt/mitto/issues/720) chose M9's, and [#968](https://github.com/darionxt/mitto/issues/968) M10's, with [tests of Khronos' WebGL conformance suite](#khronos-webgl-tests) beside them.

## The files

Everything is in [`tests/wpt`](../tests/wpt):

| File | What it holds | What writes it |
| --- | --- | --- |
| `wpt/` | A small root of web-platform-tests, copied from the Engine Release's tree, with the tools that serve it. [`ORIGIN.md`](../tests/wpt/ORIGIN.md) says from where | `uv run python -m tools.wpt copy`, in a release run |
| `khronos/` | The chosen tests of [Khronos' WebGL conformance suite](#khronos-webgl-tests), with the files that they name and the suite's licence | The same command |
| `tests.json` | Each test of both copies, one per line: its address, whether it has the long timeout, and what it needs that a Page does not give, or did not in M8 | The same command |
| `chrome.json` | Chrome's result for each test that runs, one per line: the harness status, how many subtests ran, and each subtest that does not pass, with its status and message. A flaky test has a line for each of its two results | `uv run python -m tools.wpt record`, on the Windows machine |
| `display.json` | What the pages of that recording saw of the display: the viewport, `devicePixelRatio`, the colour scheme, the screen and its work area, and the version of Windows | The same command |
| `differences.json` | Each place where a Page's result differs from Chrome's, one per line, or [one line for a test that fails in bulk](#one-line-for-a-test-that-fails-in-bulk) | `uv run python -m tools.wpt differences` |

The code is in [`tools/wpt`](../tools/wpt).

`copy` writes `wpt/`, `khronos/` and `tests.json` anew, so with the checkout that [`ORIGIN.md`](../tests/wpt/ORIGIN.md) names it changes nothing: afterwards `git status` names each file that somebody added, changed or left out by hand, a page of a trial that stayed for instance. Run it so after any change to the copy or to what it takes. It needs about two minutes and a checkout, which CI has not, so no test does it. The repository's copy does not hold M10's tests yet, and `copy` adds them: they come with Chrome's results for them, since each test that runs must have one.

## Which tests

The copy holds the directories of #260's table, which cover each part of M8, the rest of that ticket's list, `streams/` and `compression/`, which the owner added for streams in [#379](https://github.com/darionxt/mitto/issues/379), `domxpath/`, which joined with XPath in [#382](https://github.com/darionxt/mitto/issues/382), `sanitizer-api/`, which joined with the Sanitizer in [#380](https://github.com/darionxt/mitto/issues/380), `xml/xslt/`, which joined with XSLT in [#400](https://github.com/darionxt/mitto/issues/400), `eventsource/`, which joined with EventSource in [#504](https://github.com/darionxt/mitto/issues/504), `content-security-policy/`, `mixed-content/` and `trusted-types/`, which joined with the policies that hold a Page's requests and scripts back in [#503](https://github.com/darionxt/mitto/issues/503), and `upgrade-insecure-requests/`, which the owner added there for that policy's upgrades, whole: [`tools/wpt/parts.py`](../tools/wpt/parts.py) names them, and which ticket each part is. One file of them is left out, `xml/xslt/resources/large_CDATA.xml`: at 11.8 MB it would be the copy's largest by far, and only a reftest, `large-cdata.html`, uses it, which the harness never runs (`_LEFT_OUT` in [`tools/wpt/copying.py`](../tools/wpt/copying.py)). A test is a page with its query, as wptserve serves it, such as `encoding/textdecoder-labels.any.html` and its worker variant `encoding/textdecoder-labels.any.worker.html`, both made from one `.any.js`. A test runs in a window, and an `.any.js` or `.worker.js` test also in a dedicated worker. Its variants for shared workers, service workers and ShadowRealm are not in the list, since M8 leaves those scopes out. Reftests, manual tests and crashtests are out too.

M9's parts are those of #720's table, which [`parts.py`](../tools/wpt/parts.py) names after M8's: places such as `css/css-grid/` or `css/selectors/hover-`, each the ticket of M9 that its tests are for. A test belongs to the first part that holds it, so a test of M8's directories stays in the copy as M8's, though a part of M9 owns its differences, as `css-module/` of the scripts' directory is #723's. Most tests of those places are reftests, so the copy takes only their testharness.js tests, as the manifest lists them, with the `support/`, `resources/`, `helpers/` and `processors/` directories beside them and every file that they name, rather than whole directories. What #720 left out of M9 is in no part: `editing/run/`, MathML, SMIL in `svg/animations/`, canvas, which is M10's, fullscreen, pointer lock, the clipboard, touch events, text fragments, the permission element, the tentative interest invokers and menus, animation worklets, the CSS layout API and printing. Scroll-driven animations are in a part of their own, whose tests run while their differences belong to `out` rather than to a ticket. `--milestone M8` or `--milestone M9` gives a command only the tests of M8's directories or of M9's parts, and `--milestone M10` those of M10's.

M10's parts are those of #968's choice, and the copy takes their tests as it takes M9's: `WebCryptoAPI/`, `png/`, `html/canvas/` with the canvas tests of `css/` and of the `<canvas>` element, `imagebitmap-renderingcontext/`, `webgl/`, `webaudio/`, `media-capabilities/` and the tests of `canPlayType()`. Left out are `drawElementImage()` and the permission policy that pauses the audio of hidden frames, which stay Known Gaps. The tests of sound that comes from a media element or a stream, or goes to a device that the page chooses, are in a part of their own, which runs while its differences belong to `out`.

Of the 22,006 tests, 10,775 of M8's and 11,231 of M9's, 2,179 drive the browser through `testdriver.js`, 496 and 1,683, and 215 of those do not run, 52 and 163, as they ask for something that [the harness does not do](#tests-that-drive-the-browser): `tests.json` lists each with that in what it needs. 21,791 tests run, 10,723 and 11,068.

What else a test needs that a Page cannot give in M8 comes from #260's scan of the test and the scripts it includes: layout or style, a second window, a service or shared worker, WebSocket or media. Media is a video or audio element in the page's own markup, or a script that makes one, a stream or a recorder, or that sends sound to a device that it chooses, not one that only writes `<video>` as text, as editing's tests do. The scan reads text, so it finds a need a little too often. Such a test runs like any other, and its differences stay in the list until a later milestone gives what it needs.

## Run them

A run needs a native library with the Page program beside it, as a wheel holds them, or as `out/mitto` and `out/runtime` of a build give them once both files are in one directory ([building.md](building.md#build-the-runtime)), and the ports below free on loopback:

```bash
uv run python -m tools.wpt run
```

It prints each difference that the list does not have, and each listed one that is gone, with how many there are, and exits with 1 if there are any. A prefix runs only the tests whose address starts with it, such as `uv run python -m tools.wpt run dom/nodes/`, and holds only their part of the list, as `--milestone` does for a milestone's tests. `--jobs N` runs N Pages at once, 12 by default, since most of them only wait out a timeout, and 2N of those that the list has as `TIMEOUT`; `--jobs 1` runs one at a time throughout, and `--results FILE` also writes each test's result to a file. `uv run python -m tools.wpt serve` serves the tests until you stop it, to open one by hand.

## What a run does

1. It starts `wpt serve` from the copy's tools, in a process of its own, on Chromium's ports for web-platform-tests: HTTP on 8001 and 8081, HTTPS on 8444 and 8445, HTTP/2 on 9000, and the others of `PORTS` in [`server.py`](../tools/wpt/server.py). Messages that name an origin, such as `http://web-platform.test:8001`, are then those of Chrome's runs. It serves `web-platform.test`, `not-web-platform.test` and their `www`, `www1`, `www2` and IDN names, with the copy's certificate, which names each of them.
2. It serves mitto's own [`testharnessreport.js`](../tools/wpt/reporter/testharnessreport.js) in place of the browser's, which asks testharness.js to wait for the runner rather than time out by itself, notes the address that the test started at, before the test can push state or change its fragment, and once the tests have completed posts every subtest's name, status and message and the harness status to [`collect.py`](../tools/wpt/reporter/collect.py), a handler of the server that keeps them. At `/khronos/` it serves the copy of [Khronos' suite](#khronos-webgl-tests). Nothing reaches into the Page from outside while a test runs, as with the probe of the Script Fingerprint.
3. For each test, it opens a new Page on a new **Session** at the test's URL, as a caller's Page loads a page: HTTPS for a name with `.https.`, HTTP/2 for `.h2.` and the `www` name for `.www.`, as wptrunner has it. The Session presents the Engine Release's **Persona** and one **Machine**, whose display is that of `display.json`, so that what a test reads of it, such as the window's height in a message, is Chrome's: a viewport of 800 by 600 CSS pixels at a `devicePixelRatio` of 2, and a dark colour scheme. The rest of the Machine is drawn from a fixed seed, so it is the same in every run and on every Host. It finds the server's names on loopback and accepts its certificate through settings that only the private `_settings` argument reaches, as the Parity Checks find the capture server. Each of the Pages that run at once has an HTTP cache, in a directory that the tests it runs share one after another, as each Chrome of the recording keeps its profile's cache across its tests ([below](#chromes-results)), since Chrome always has one and tests such as those of `fetch()`'s cache modes need it.
4. A test has wptrunner's timeout, 10 seconds, or 60 for one whose manifest entry says `long`, from the start of its Page. A test that has posted nothing by then gives its results through `evaluate()`, for a page whose Content Security Policy refused the post, or ran out of time. The Page ending first is a crash.
5. It compares each test's result with Chrome's by [Blink's rule](#blinks-rule), and the differences with the list.

A busy machine can make a test late, so each test that disagrees with the list runs again, and its second result counts if that one agrees. The run names such tests and says what their first tries gave. The second time a test has 5 seconds more. `link-multiple-load-events.html` needs them: it waits 8 of its 10 seconds itself, and on Windows single requests took up to 1.2 seconds, so that on 2026-12-26 it ran out of time twice in one job, with nothing wrong in the Page.

A test that runs out of time in a Page as the list has it, because the list says so or because it runs out of time in Chrome and has no line, gets 3 seconds rather than its full timeout, so that a run stays short while many tests wait for what the Runtime lacks. One that finishes within them shows as a difference. One that would finish later stays as listed in a pull request's run and `main`'s. The nightly run finds it, with `--full-timeouts`, which gives such a test its full timeout too, and so does `differences`, when it writes the list from a run of its own. The run's report says of each test that finished how long it took and what to do with its line, such as "listed as a timeout, passes in 6 s: take the line away". A test that finishes in some runs only gets a `FLAKY` line.

## Tests that drive the browser

A test that needs a person at the browser calls [`testdriver.js`](https://web-platform-tests.org/writing-tests/testdriver.html), which leaves the clicks and keys to whoever runs the test. wptrunner hands them to ChromeDriver, and the harness does what those two do, in a Page and in the Chrome of a [recording](#chromes-results) alike, so that a result differs only by what the browsers do with the input:

1. The server sends wptrunner's own scripts with `testdriver.js`: `message-queue.js` and `testdriver-extra.js`, which put each call into a queue of the test's window, with the elements as selectors and the window or frame as an ID.
2. While the test runs, a `Driver` of [`driving.py`](../tools/wpt/driving.py) takes one call after another from that queue, performs it, and answers the test as wptrunner would, errors included. [`driving.js`](../tools/wpt/driving.js) runs in the page for it and says where an element is and what takes the focus. It is ported from ChromeDriver, and Pages and Chrome run the same file, so both press the same pixels.
3. In Chrome, [`driving_chrome.py`](../tools/wpt/driving_chrome.py) sends the events that ChromeDriver would, through the `Input` domain of the debugging port. In a Page, [`driving_page.py`](../tools/wpt/driving_page.py) moves the Page's own mouse and keyboard.

It does three things: `click()`, `send_keys()` and the sequences of `Actions` with a mouse, a wheel and keys, in the test's window, in a window that the test opened and in the frames of both. A test that asks for anything else has that in what it needs in `tests.json`, which the scan reads from the test's own text: `touch` and `pen`, the `accessibility tree`, a `protocol handler`, the `window state`, a `permission`, a `window`, and `text fragment` for the three tests whose windows open at one. No Page looks for that text, and the tests ask the server for its result without a pause, 16,000 times in six seconds, until the machine has no port left for the others. `window` stands for the two tests that Chrome [answers otherwise with one](#what-a-recording-keeps-from-the-machine). What the scan misses fails in the test with an error, and a recording names the test in `unsupported-N.txt` and gives it no line in `chrome.json`, since such a result says nothing about Chrome. A run then says that Chrome has no result for the test, until the scan labels it.

Where the two still differ from a person or from each other:

- The debugging port gives an event to the page that it names, or for `click()` to the frame of another site, and does not look for what is under the mouse first, as Chrome does for a person's. So the pointers of a sequence never reach a frame of another site, in Chrome's results either.
- A Page's clicks count as Windows counts a person's: one that comes within half a second and two pixels of the last counts on from it. ChromeDriver counts anew for each sequence, so the Page's mouse waits until the half second has passed, which puts off the test's deadline as long.
- An `<option>` gets its events from a script, as ChromeDriver has it, and no click.
- Windows tells a window once more where the mouse is about 16 ms after a press, while the button is held and nothing else has come. A Page's mouse does so too, as recorded with a real one. The debugging port goes past Windows, so a test that writes down each event has one `pointermove` and `mousemove` fewer in Chrome's results if it holds the button that long.
- In a drop, Windows gives the target an `effectAllowed` of `all` where the page set none, or none that exists, and so does a Page. The debugging port gives `uninitialized`.
- A key of the debugging port writes into an element with `contenteditable` that has the focus but no caret. A real key, and a Page's, writes nothing there.
- A test whose script in a frame of another origin asks for a click gets it in Chrome alone, since the harness reaches no such frame of a Page. `focus-event-after-switching-iframes.sub.html` runs out of time there.
- Nobody closes an `alert()` in a recording, so a test that opens one runs out of time in Chrome. In a Page `alert()` returns at once.
- A place that counts from the viewport counts from the window's own corner, also in a sequence that a test sends to a frame. The WebDriver standard means the frame's corner, but ChromeDriver adds no offset, so Chrome's public results have none either.

### What a recording keeps from the machine

The tests that drive the browser are recorded in Chromes without windows (`--headless`), whose pages see the recording's screen through `--screen-info`. That keeps three things of the machine out of the results, and the tests off the machine:

- **The mouse.** Windows gives the window under the machine's own cursor a mouse event whenever other windows open or close, as they do for each test. In a window, a test then loses a press or a hover in the middle of its sequence, once in one recording and once in another.
- **The focus.** Chrome gives fullscreen only to a page whose window has the system's focus, which one of several windows has. Without windows each has its own.
- **The clipboard.** A windowed Chrome copies to the machine's. One without windows has its own. Should a test that drives the browser ever run in a window, a key that would copy, cut or paste fails it. After each test the recorder also looks at how often Windows says that the clipboard has changed, never at what it holds, and ends the recording if that number moved.

On 2026-12-28 the 1,941 tests ran twice each way in stable Chrome 159 on a Windows runner of GitHub's. Without windows the two recordings gave every test the same result. In two windows 38 tests changed from one recording to the next. 1,919 tests have the same result with a window and without. Of the other 22, 20 agree with [the public runs](#against-the-public-runs-of-chrome) only without, and two that click on a scrollbar run out of time in a window, as in the public runs, and pass without. A person's Chrome has a window, so these two have no result here and do not run.

Baselines never come from a Chrome without windows ([baselines.md](baselines.md#what-it-takes)): they are what Chrome sends and what its pages can read of it, and in both the two kinds could differ. These tests ask something else, what a page does with a click, a key or a turn of the wheel once Chrome has it, and there a window is what spoils the answer. That the answer is a windowed Chrome's too is not taken for granted: each test whose result differs from the windowed Chromes of the public runs [has a reason](#against-the-public-runs-of-chrome), or no result here.

One thing still reaches the machine from there: **a drag**. The debugging port takes a drag that a page starts only between a press and its release. One that starts later, in a page that was slow, would go to Windows and to the machine's real mouse. So after each move with a button down, the recorder waits until the page has seen it, and a second debugging session on the same page takes every drag that Chrome hands on (`Input.setInterceptDrags`). If one comes after the release, the test runs again in a new Chrome.

## Khronos' WebGL tests

web-platform-tests has few tests of WebGL, whose own are [Khronos' conformance suite](https://github.com/KhronosGroup/WebGL). `copy` takes 351 of its tests from the Engine Release's tree: those that its lists name in the directories of `conformance/` and `conformance2/` that [`khronos.py`](../tools/wpt/khronos.py) gives, which cover what joins a page to the renderer, such as contexts, state, limits and extensions. The others mostly ask whether the renderer itself draws and compiles right, which a Page leaves to Chromium's own. A test runs with the version of WebGL that the lists ask for, and with 1 where both would do.

The suite has a harness of its own, and its files stay as they are. [`khronos.html`](../tools/wpt/reporter/khronos.html), a page of mitto's, shows a test in a frame, as that harness does, and reports it as a testharness.js test, so that everything else here takes it as one. Its query is the test, so an address reads `mitto/khronos.html?conformance/context/context-creation.html?webglVersion=1`.

- **Each check of a test is a subtest**, named by its number, such as `check 17`, with what the suite says of it as the message of one that fails. Chrome's results name no subtest that passes, but they hold how many ran, so a Page that makes one check fewer differs.
- A check that the suite skips is `PRECONDITION_FAILED`, with the reason as its message.
- A test that makes more than 10,000 checks ends in an error that says so, which keeps its results small.
- Each test has the long timeout, since drawing without a GPU is slow on a busy machine. It needs media if its own markup has a video.

Chrome's results for them are recorded with the whole of Chrome on WARP, Windows' own software renderer, by `--use-angle=d3d11-warp`, so that they hold nothing of the recording machine's GPU. A recording asks each such Chrome what WebGL calls its renderer before its first test, and ends if that is not WARP. The `webgl/` tests of web-platform-tests run with the others, on the machine's GPU.

## Blink's rule

Blink compares a run with a baseline in `wpt_results_processor.py`, and so does the harness:

- The harness status must be Chrome's, with its message for an error.
- Each subtest's status must be Chrome's, which is PASS for one that Chrome's result does not list.
- A FAIL or PRECONDITION_FAILED must have Chrome's message, where Chrome's has one. The message of a TIMEOUT or NOTRUN does not count.
- Every subtest that Chrome's result lists must have run. Chrome's result does not name the subtests that pass, so a different number of subtests is one more difference.
- A test that ran out of time, or whose browser ended, on either side compares only that, as Blink records a test that runs out of time as `Timeout` alone: how far it got depends on when it stopped.

A flaky test, whose two recordings of Chrome differ, matches either: a subtest differs only where it differs from both.

Before they compare, messages have what differs from run to run replaced by a placeholder: each UUID by `<uuid>`, such as a token that a handler keys a stash with, and each number with eight decimals or more, or thirteen digits or more, by `<number>`, such as one from `Math.random()`, `performance.now()` or `Date.now()`. Chrome's results and the list hold them so. Where a subtest fails in Chrome too, since a number that varies misses a bound (`expected a number less than 4 but got <number>`), any number of a Page's that misses the same bound matches it: a time that has many decimals in one run can be a round 4 in the next. No other `<number>` matches a number that is written out.

## The list of differences

`tests/wpt/differences.json` holds each difference, one per line, with the keys `test`, `subtest`, `chrome` and `mitto`, and `owner` on a line that another ticket owns ([below](#who-owns-a-difference)). `subtest` is `null` for the test as a whole: its harness status, or how many subtests ran, such as `"222 subtests"`. `chrome` and `mitto` are each side's outcome, such as `"PASS"`, `"FAIL: assert_true: expected true got false"` or `"TIMEOUT"`, and `null` for a subtest that one side did not run. A line of M9's or M10's can stand for [a whole test](#one-line-for-a-test-that-fails-in-bulk). A test with no line matches Chrome, and `grep '"test": "dom/nodes/' tests/wpt/differences.json` lists a directory's.

A test whose result in a Page varies between runs or Hosts, such as one that depends on timing, has one line whose `mitto` is `"FLAKY"`, with `subtest` and `chrome` `null`, and none of its differences: a run does not compare it. M9 has fourteen. `css/css-view-transitions/composite-accumulate.html` makes its check in an animation frame that it does not wait for, so the failure counts only if the frame comes before the end of the test. The value is wrong either way, `none` in 60 of 60 loads where Chrome has 200 pixels, as computed styles don't show the animations of a transition's pseudo-elements ([Known Gap](runtime.md#view-transitions)), so a pass proves nothing. `css/css-values/random-item-computed.html` fails because `random()` gives no value in a Page, with a number in its message that each run picks at random, such as `expected 800`. `observe-animated-image.tentative.html` in `largest-contentful-paint/animated/`, with its two likes for a GIF and a WebP, fails in a Page just as in Chrome, with the time of the image's paint in its message, such as `got 2212`. `css/css-properties-values-api/font-property-unit-cycles.tentative.html` does not vary. It differs by Host, for which the list has no other mark: it computes a font's weight and width as `tan(atan2(1ch, 1px))`, which is Chrome's 14.75 on Linux and Windows and 15 on macOS, whose maths library rounds. `web-animations/timing-model/timelines/timelines.html` goes by how fast the page loads: the first frame can have the time of a vsync from before the navigation, and the document's timeline then reads 0, in Chrome too. `update-and-send-events.html` in the same directory has a check that fails in a Page just as in Chrome, with a frame's time in its message, such as `104.5`. `web-animations/interfaces/Animation/finished.html` shortens an animation once it is `ready`, whose promise settles in a task after the frame. On a runner on which that task comes 1/60 of a second or more after the frame's time, the animation's time has moved on by then, and shortening it takes the time back to that of the frame, in Chrome too. `web-animations/timing-model/animations/finish-promise-after-reverse-delay.html` runs an animation backwards into its delay of 50 ms, which three frames at 60 Hz take as well. Nothing asks for another frame after one that finds the animation right at the end of the delay, so it never finishes then, in Chrome too. `layout-instability/recent-input.html` wants the time of a layout shift's entry to be earlier than the time at which its observer goes on. Both come in whole tenths of a millisecond, and the entry is made before the frame is painted. Chrome paints it before the observer hears of the entry, but a Page paints nothing, so the two times are often the same tenth: in 7 of 40 runs on Linux and Windows, and more often on a faster machine. `event-timing/buffered-and-duration-threshold.html` goes on at the first entry of an event that its observer hears of. If the mouse's move has had a frame of its own before the press, that is an entry of the move, and the press's is too short for the test's check. A Page has mostly had that frame, and Chrome had not. `element-timing/observe-multiple-images.html` asks for its second image one frame and one task after the first, which has no size until it arrives. If the second arrives before it, it is painted 100 pixels higher, and its entry says so (`expected 250 but got 150`). With twelve copies at once on a runner that was so in 392 of 900 runs in a Page, and one at a time in none of 300. Chrome was right in each of 400 loads, one at a time; it was not measured with twelve. `intersection-observer/v2/delay-test.html` gives its observer some 100 ms to spare. macOS may put off the timers of an idle thread for longer than that, so the observer's timer and the test's own then run one right after the other, and the test makes its check before the frame, in Chrome too: on a macOS runner in 22 of 100 loads in a Page and in 6 of 100 in Chrome. One of M8's is `html/semantics/forms/the-input-element/image-width-height.html`, which hides an image button in its `load` event and then reads its `width` and its `height`. If a frame has come between its insertion and that event, the button has a box, and the read of `width`, which takes the box away, gives 0 and not the attribute's value. Chrome's two recordings differ by that in two subtests, and a Page's runs in others too. Another is `html/semantics/interactive-elements/the-summary-element/interactive-content.html`, whose first check gave other results from run to run in Chrome 157, and in a Page on a busy Windows machine, where the click sometimes failed with `move target out of bounds`. The three `dom/nodes/NodeList-static-length-getter-tampered-indexOf-` tests search a list five million times: 15 seconds alone on a Windows runner and 22 on a Linux one, of 60. Beside a busy loop for each processor they took 35 to 46 on Windows, and ran out of time in 11 of 18 runs on Linux. `xhr/xhr-timeout-longtask.any.js` gives a request 150 ms that the server answers after 100, and holds the thread for 200, so the answer is late if the server takes 100 ms more: in a window in 53 of 60 runs beside busy loops on a Windows runner, and in none of 60 alone. On a macOS runner it fails alone too, in 393 of 800 loads: in 370 of them the answer left the server after the 200 ms, and no load with so late an answer passed. Chrome fails there when the answer comes after 200 ms. Two other loads of a Page failed with an answer that left some 22 ms before the end, and why is not known. `workers/Worker-creation-happens-in-parallel.https.html` holds the thread until its worker has started, for 10 seconds at most, which is all the time that it has. The eight `sharedworker-` tests of `upgrade-insecure-requests/gen/iframe-blank-inherit.meta/` end with the error of `SharedWorker`, a Known Gap, before or after their first subtests.

A run fails on a difference that is not in the list and on one in the list that is gone. A difference whose outcome has changed counts as both, so the list always says exactly how a Page differs from Chrome. There is one list for every **Host**. Each of M8's tickets empties what it owns, and M8's exit leaves only the differences of tests that need what a later milestone gives.

To write the list again from what the Page does now, with every test at its full timeout:

```bash
uv run python -m tools.wpt differences
```

It takes about 80 minutes for M8's tests and 12 for M9's on the Mac with its 12 Pages at once, and prints how many differences each ticket owns, and how many tests and subtests differ in each part of M8 and each directory. `--from FILE ...` writes it from the results of earlier runs instead, such as those that CI's jobs keep on each Host, and marks a test flaky where they disagree. Those runs gave 3 seconds to each test that the list had run out of time, so such a test stays out of time in the list even if it now finishes later than that. A test that the list marks stays marked: delete its line by hand once it no longer varies. A prefix or `--milestone` writes only the part of those tests. `uv run python -m tools.wpt counts` prints the counts of the list as it is. Read the diff before you commit it: fixing something only removes lines, and an added line means the Page moved away from Chrome.

How many subtests differ counts each subtest whose outcome differs, each that one side ran and the other did not, and all of Chrome's subtests of a test that ran out of time or crashed on one side only. A subtest counts once where the list can tell that its line and the difference in how many ran are the same subtest: one of Chrome's that the Page did not run, or one that only the Page ran in a test where Chrome ran fewer.

### One line for a test that fails in bulk

M9's tests ask for style and layout, so a Page that has neither fails them in bulk: with a line for each subtest the list would have about 180,000 lines and 57 MB. So a test of M9 or M10 has one line if a Page passes nothing of it, or if more than 20 of its subtests differ:

```json
{"test": "css/css-grid/parsing/grid-area-valid.html", "subtest": null, "chrome": "OK, 24 of 24 subtests pass", "mitto": "OK, 3 of 24 subtests pass", "differing": 21, "digest": "0123456789abcdef"}
```

`chrome` and `mitto` are each side's harness status and counts, and `differing` is how many subtests differ, counted as above. `digest` stands for which those are: the start of the SHA-256 of each differing subtest's name with both sides' statuses, and of the harness status and the number of subtests where those differ. It leaves every message out, the harness's too, so a message with a number or an address in it changes nothing, and nor does a subtest that fails as before for another reason. A subtest that fails in Chrome too, with another message, is one that differs, and stays in the digest until the messages are the same. A subtest that passed in only one of Chrome's two recordings never counts as passing, since a Page may do either.

These keep a line for each difference, however many there are:

- a test whose differences have several owners, since a line has one;
- a test that ran another number of subtests in each of Chrome's two recordings, since a Page may run either;
- a test of M8's directories, whose list was of a size to read before M9's tests came.

A run holds such a test to its one line. When that changes, the run prints the test's counts and digest in the list and now, and the first 10 differences there are now, since a digest does not say which subtests it stands for. This writes every one of them into the list from the results of that run, to read in the diff and then drop:

```bash
uv run python -m tools.wpt differences PREFIX --line-by-line --from wpt-results/*/wpt-results.json
```

`differences` turns a test from one form into the other by itself: once a Page passes something of it and 20 subtests or fewer differ, each has a line, with the owner that the one line had. `--line-by-line` is also how `move` can give the differences of one test to several owners: the next `differences` without it leaves such a test line by line. Run that one before you commit the list, since `--line-by-line` takes the messages of the first run that it reads, and a Host whose messages differ would not match them. A test that stays line by line is `FLAKY` if its messages differ between Hosts, as any other is.

### A change of what a Page does

A pull request that changes what a Page does changes the list in the same pull request. One command does that with the pull request's own build, on any one Host ([what a run needs](#run-them)):

```bash
uv run python -m tools.wpt update
```

It runs the tests as `run` does and writes into the list only what changed, with each line's owner kept, and one line or one for each difference as [a test of M9 or M10 has them](#one-line-for-a-test-that-fails-in-bulk). Prefixes such as `css/selectors/ css/css-values/` or `--milestone M9` run only those tests and leave every other line alone, which is enough while you work. All of M9's tests take about 4 and a half minutes on the Mac, and M8's and M9's together about 13 and a half. Run them all before the pull request is ready, since a change in one place reaches tests in many: `CSS.supports()` decides what tests of every directory do.

A busy machine can make a test late, so a test whose result is not the list's runs again, with its full timeout and 5 seconds more. Its lines change only once two of at most three runs give the same ones. The command names the tests that never did, leaves their lines as they were, and exits with 1.

Last, it prints each test that differs in more subtests than before, how many tests changed, and each owner's differences before and after. Read the first part: a diff of the list shows a test that moved away from Chrome as one more line only where it has a line for each difference.

A test can also move away because a Page does more than before. One that asks `CSS.supports()` first goes on into checks that it used to skip.

Two things need more than this command:

- **A test that the list has as `TIMEOUT`** gets 3 seconds, as in any run. If the change should let it finish later than that, `differences` with its address as the prefix gives it its full timeout.
- **Another Host.** There is one list for all, and CI holds each Host to it, macOS on `main` and in the nightly run alone. On 2026-12-16 the Mac, Linux and Windows gave the same results for M9's tests, two runs on each, but for the second test that is `FLAKY` [above](#the-list-of-differences), so any Host will do. That was before a Page had layout, and fonts, scale or speed may tell the Hosts apart later. Since a Page claims the same Machine on every Host, look for the cause in mitto first. Where a Host's job fails on a test that `update` wrote, write the list from the results that the jobs of that run keep, into a directory to delete afterwards. A test on which they disagree is then `FLAKY`:

  ```bash
  gh run download RUN --pattern 'wpt-results-*' --dir wpt-results
  uv run python -m tools.wpt differences --from wpt-results/*/wpt-results.json
  ```

A draft runs no `wpt` job, so run one by hand on its branch first ([a full run of a draft](building.md#a-full-run-of-a-draft)) to see the other Hosts. The full run that marking it ready starts is of the pull request, which builds its own wheels. A push to a ready pull request that changes only the list takes the wheels of the run before it ([below](#in-ci)).

If main has changed the same lines when you merge it, neither side's line is right, since a digest is of what both changes do together. Take main's `differences.json` whole, build, run `update` again, and repeat any `move` of the pull request's own.

## Who owns a difference

Each difference has an owner: the ticket whose missing behaviour causes it, which empties it. That is the ticket of the test's part of M8 or M9, as [`parts.py`](../tools/wpt/parts.py) maps them, unless the line names another, such as `"owner": "#283"` for a test of `encoding/` that needs XHR. A test in no part has no owner until a line names one. A ticket closes once it owns no difference, which one command shows:

```bash
uv run python -m tools.wpt owner '#268'
```

It prints how many differences, tests and subtests the ticket owns, and `--list` prints each difference too. `none` in place of a ticket stands for the differences that no ticket owns.

A ticket whose own differences come from what another ticket makes gives them to that ticket, and its closing comment says why:

```bash
uv run python -m tools.wpt move '#285' encoding/legacy-mb-
```

That gives #285 every difference of the tests whose address starts with a prefix. `--outcome TEXT` moves only those whose outcome in a Page contains the text, and `--owned-by OWNER` only those that an owner has now, each with or without prefixes. A test can have differences of two owners whose outcomes read alike, which only the second tells apart. A test with [one line](#one-line-for-a-test-that-fails-in-bulk) moves whole or not at all: its line holds no subtest's outcome, so `--outcome` leaves it and says so, until `--line-by-line` has written it out. Moving differences back to the ticket of their part takes the owner off their lines. Editing a line by hand does the same as `move`.

A difference whose cause is behaviour that the [roadmap](roadmap.md) or #259's Decisions put in a later milestone belongs to that milestone until it has tickets, as `"owner": "M10"` stood for structured clones of `ImageData` and `ImageBitmap`, which need canvas. One whose cause is what the roadmap leaves out, such as media playback, WebSocket, WebRTC, WebGPU's behaviour or service workers, belongs to `"out"`, as does one whose cause no ticket brings and is decided to stay a Known Gap, such as `window.find()` and `text-fit`, and one where a Page does what a person's Chrome does and [the recording does not](#tests-that-drive-the-browser), such as the `effectAllowed` of a drop, and one that a test of a canvas has because Chrome's result follows the GPU of the machine that recorded it: a Page draws on the processor, and is not meant to agree there. So does `document-lastModified.html`, whose failure in Chrome comes from Windows' rules, which a Page gives for its own Machine's zone. A line names such an owner only where the roadmap, #259 or such a decision puts the behaviour there: what an M8 ticket covers belongs to that ticket. `move` takes them as it takes a ticket, and gives a milestone's differences to its tickets once it has them:

```bash
uv run python -m tools.wpt move '#975' html/infrastructure/safe-passing-of-structured-data/ --owned-by M10
```

Those of a later milestone and of `"out"` stay listed past M8. `counts` lists them after the tickets' total, on which M8's exit is judged, so that a ticket's count never holds them.

Writing the list again keeps each line's owner. A line whose outcome has changed keeps the owner of the line it replaces, for the same subtest, and any other new line belongs to its part's ticket. `counts` prints what each owner owns before the other counts, where a test whose differences have two owners counts once for each.

## Chrome's results

They are Windows Chrome's of the Engine Release, as a Baseline is ([baselines.md](baselines.md)), recorded again in each release run. #260 found that none of the results in the Engine Release's tree is Chrome's as shipped: they are mostly `headless_shell`'s, with Blink's test and experimental features on, and differ from stable Chrome for about 4% of the tests.

On the Windows machine, from the repository's root, with Chrome of the Engine Release [installed](baselines.md#install-chrome) and a new directory:

```powershell
uv run python -m tools.wpt record --chrome $env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe --user-data-dirs $env:USERPROFILE\mitto-wpt\a
```

Chrome runs windowed on the desktop, as for Baselines, but for [the tests that drive the browser](#what-a-recording-keeps-from-the-machine). Over SSH, start it through a task with an Interactive principal, as `record.ps1` starts Chrome, so that its windows are on the desktop and a dropped connection does not end it, and read its log:

```powershell
$record = "cd /d $env:USERPROFILE\mitto && uv run python -m tools.wpt record --chrome $env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe --user-data-dirs $env:USERPROFILE\mitto-wpt\a > wpt-record.log 2>&1"
$action = New-ScheduledTaskAction -Execute 'cmd.exe' -Argument "/c $record"
$principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName mitto-wpt -Action $action -Principal $principal | Out-Null
Start-ScheduledTask -TaskName mitto-wpt
Unregister-ScheduledTask -TaskName mitto-wpt -Confirm:$false
Get-Content "$env:USERPROFILE\mitto\wpt-record.log"
```

For each of two recordings, it:

1. starts Chrome from a new user data directory, `N/seed` under the given one, with the first five flags of [a recording session](baselines.md#what-it-does), waits until `Local State` has the variations seed, and closes it;
2. copies that directory once for each window, 8 by default (`--windows`), and starts a Chrome from each copy with those flags, the server's certificate and names, `--no-proxy-server`, `--allow-pre-commit-input`, `--mute-audio` and a debugging port of its own from 9207 up, with the server as for a run in a Page. ChromeDriver starts Chrome with `--allow-pre-commit-input` too: without it, Chrome drops clicks, keys and wheel turns until it shows a page's first contents, or for half a second if the page has none to show, and a test that sends its input at once waits for it in vain. `--mute-audio` keeps the tests from being heard: the audio service hands the sound device zeros in place of a page's samples, after the page has made them, while the stream's sample rate, buffer, latency and clock stay the device's. Each Chrome runs its tests one after another, as wptrunner runs a browser;
3. opens each test in a new window of its Chrome, as wptrunner gives each test a window, with the test's timeout. The window opens at the test itself, so that the test is the first page of its history, and the debugging port's `Fetch` domain holds the test's request until the window is ready. Before it opens, any window that an earlier test left open closes, and the settings page in Chrome's first window deletes the cookies and other data of every site, service workers included, as a person would there, since each test in a Page has a Session of its own. The HTTP cache stays, as [tests in Pages](#what-a-run-does) share one too. Each window's contents are 800 by 600 CSS pixels, as Blink's own runs have them, through `Browser.setContentsSize`, and the page's focus is emulated through `Emulation.setFocusEmulationEnabled`, since only the window in front has the system's focus. At that size the windows do not fit side by side, so they are cascaded from the top left of the screen's work area to its bottom right, each with a strip at its bottom left that no other window covers, and each Chrome's first window takes that size too and is minimized, since Chrome makes a new window at the size of the last one before it gives it its own, and Windows opens a window of a process in the background behind the windows in front: Chrome hides only a window that something covers wholly, and a hidden page runs its timers late and no animation frames. The reporter notes the page's visibility. A test that reported from a hidden page runs again, twice at most, and `hidden-N.txt` names any that never reported from a visible one;
4. gives a window a new Chrome for its next test, from a new copy of the directory with the seed such as `N/3-2`, if its Chrome hangs or ends or a test leaves its page hanging, whose process Chrome may give to the next test's page. A test whose headers name an endpoint for the Reporting API gets a new Chrome too, unless it is the first of its Chrome: Chrome delivers one report at once, and any page's others only a minute later, and nothing clears that. The new Chrome's first window opens at the window's own place, so it covers no other test. A test that Chrome failed, or that hung with no result, runs once more there, and only one that Chrome fails twice ends the recording. The command prints why each new Chrome started;
5. runs [Khronos' tests](#khronos-webgl-tests) after the others, the same way, in as many Chromes that draw with WARP, each from a new copy of the directory with the seed;
6. runs the tests that [drive the browser](#what-a-recording-keeps-from-the-machine) last, the same way, in as many Chromes without windows, or in one for each test if they are fewer;
7. writes each result to `N/results.jsonl` as it comes, so that a recording that ends early can [go on](#a-recording-that-ended-early), and at the end all of them to `results-N.json` beside the user data directories, and closes each Chrome.

It then writes `chrome.json` from both recordings: a test whose two results differ is flaky, and keeps both. A prefix or `--milestone` records only those tests and keeps the others' lines as they are. If all of them drive the browser it opens no window at all, not even to fetch the seed, since the kept lines' display is the one to show, and nobody at the machine notices it. It still belongs in the session of someone signed in: Chrome asks Windows for the mouse, for reduced motion and for high contrast there, and in a session of its own, as a task has that runs whether anyone is signed in or not, pages see no mouse (`hover: none`). Beside it, `display.json` says what the pages saw of the display. The command reads it in a blank window first, and again in each test's page once the test has reported, and it fails if a page saw another display, or if the two recordings did or had another build of Chrome. It also fails, before the first test, on a display that no Machine has, such as one at a custom scale of 110%, since no Page could show that to its tests. The lines that a prefix or `--milestone` keeps must be of the same display, so the command fails without a `display.json` that says so. The recording keeps the Windows machine's own display settings, its scale and its colour scheme, and only notes them there. It prints Chrome's build, which must be the Engine Release's, as `tools/workspace/chromium_tag` names it. The two recordings take about 100 minutes for M8's tests and 50 for M9's. Copy `chrome.json` and `display.json` back to the repository together, since a run shows Pages the display that `display.json` names, and the results files if you want to read them, which name no path or machine.

Covered windows and emulated focus change no result. On 2026-12-15, Chrome 157.0.8103.39 on the recording machine ran 324 tests that need animation frames and 152 of focus twice: in 8 cascaded windows with emulated focus, and one at a time in a window in front without it. The 4,791 subtests gave the same results byte for byte, and no page was hidden. 28 of the focus tests run out of time both ways, since each opens a window without a gesture, so what this says about focus rests on the other 124.

Chrome as shipped blocks a window that a page opens without a gesture, so a test that opens one fails or runs out of time in Chrome's results, as it does in a real Chrome that nobody clicks in. wptrunner passes `--disable-popup-blocking`, and Blink's results differ there.

### A recording that ended early

Start the same command again, with the same `--user-data-dirs`, if a recording ended early, as when the machine restarted or Chrome failed a test twice. It keeps the results that `N/results.jsonl` has and runs only the other tests, from new copies of the seed of that recording, so both halves have the same seed. A recording that has every result starts no Chrome. The command says how many results it kept and how many tests are left. It fails if Chrome's build, the seed or the display is not that of the results, or if they are of other tests or timeouts. A recording that was killed can leave its server and its Chromes running. The next start finds their ports in use and fails, so end them first. A recording that ended before its first test started has a seed but no results to go on from, and the command fails too: delete the directory `N`, and keep the ones before it.

### Against the public runs of Chrome

Two recordings agree on a fault of the recorder as they agree on Chrome's own results, so compare a new recording with someone else's too. [wpt.fyi](https://wpt.fyi) publishes several runs a week of stable Chrome on Linux, which ChromeDriver drives through wptrunner:

1. `https://wpt.fyi/api/runs?product=chrome-157&label=stable&max-count=3` lists runs of a milestone, each with its `id`. Take two of the milestone that was recorded, since a test may vary there as well, and from about the day of the copy's commit: a later run is of newer tests, some with more subtests.
2. `https://wpt.fyi/api/search?run_ids=ID&q=` gives every test of a run: its address, its harness status (`O`, `T` or `E`, for example), and how many of how many subtests passed.
3. For each test that drives the browser, compare that with the status and the number of passes in `results-1.json` and `results-2.json`. Look into each test where both recordings pass fewer than both runs, or more, and give it a reason before its results go into `chrome.json`.
4. Take Edge's public runs too (`product=edge-157`), which are windowed on Windows with the same engine: where they give what the recordings give, Linux is the reason. A run's `results_url` without `-summary_v2.json.gz`, then `/` and the test's address, has each subtest's message, which mostly names the reason.

Reasons that are no fault of the recorder:

- The public runs start Chrome with `--disable-popup-blocking`, with switches for its address spaces, and with a Blink feature for tests that gives view transitions more time.
- They run on Linux.
- ChromeDriver waits until a frame has loaded before it clicks in it, where the recorder clicks at once, as a person may. The tests of `replace-before-load/` with a click pass only so.
- The copy's version of a test is older or newer than theirs, and has other subtests.
- A machine whose system asks for reduced motion scrolls at once where a test waits for a smooth scroll. GitHub's runners do, and those of Edge's public runs.
- A size decides. `root-scroll-marker-activation-and-scroll-tracking.html` wants its page to end at 400 pixels, as it does in a viewport 600 high. `draggable_select.html` and `select_inside_draggable_element.html` let go on the lower edge of a `<select>`, and its height in the machine's font decides whether that is still in the element that listens.

On 2026-12-28 this found that the recorder had named the left and right arrow keys wrongly, for which 134 subtests of `html/interaction/focus/focusgroup` failed in both recordings. The runs' own results are not in the repository.

## In CI

The `wpt` jobs of CI run once a Host's build job has built the wheel, beside that Host's tests ([building.md](building.md#the-jobs-of-a-host)), from the installed wheel. Three run `python -m tools.wpt run` on Linux and three on Windows: `--milestone M8 --shard 1/2 --jobs 12`, the same with `--shard 2/2`, and `--milestone M9 --jobs 12`. 12 tests run at once, since most Pages wait out a timeout with nothing to do, and 24 of those that the list has as `TIMEOUT`. Each job keeps its tests' results as an artifact whose name starts with `wpt-results-RUNNER-M8` or `wpt-results-RUNNER-M9`, and `--from` takes the files of all of them together. On macOS, whose runners are few, only `main` and the nightly run have `wpt` jobs, one for M8 and then one for M9. A draft pull request runs no native job, so no `wpt` job either, unless it is started by hand ([a full run of a draft](building.md#a-full-run-of-a-draft)). On 2026-12-31, with the tests that drive the browser among M9's, each of the three took 7 to 9 minutes on Linux and about 9 on Windows. Before 2026-12-25, one job took 16 to 17 minutes for M8 and another about 8 for M9.

A push to a ready pull request that changes only the list of differences takes the wheels of the run before it, and its `wpt` jobs start within a few minutes of the push, without the native jobs' builds and tests ([building.md](building.md#a-push-that-changes-only-the-list-of-differences)). `docs/building.md` says when it does not, and why a run of it cannot pass a required check for code that the tests have not seen. A pull request marked ready right after a green [full run](building.md#a-full-run-of-a-draft) on its head, with `main` unmoved, runs no `wpt` job: the full run's results are for the same files ([building.md](building.md#a-pull-request-marked-ready-after-its-full-run)).
