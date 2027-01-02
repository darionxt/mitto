# Persona data

A **Persona** is the browser identity mitto presents to servers. Its data says what one **Chrome Release** on one operating system sends by default for each **Request Kind**. It is package data, so changing it needs no native rebuild. Terms in **bold** are defined in [CONTEXT.md](../CONTEXT.md).

There is one Persona for each Chrome Release in the **Supported Window**, all on Windows, named `chrome_RELEASE_windows`. [`persona=`](api.md#persona) lists them. A **Session** takes one when it is created, and `mitto.Session()` and `mitto.get()` present the **Engine Release**'s. A request takes its Request Kind as `kind`, which is navigation for `GET` and fetch for other methods by default:

```python
with mitto.Session() as session:
    session.get(url)
    session.get(url, kind="script")
    session.post(url, json={"a": 1})
    session.post(url, kind="navigation", data={"a": "b"}, files={"file": ("a.txt", b"text", "text/plain")})
    session.get(url, kind="script", initiator="https://example.com/page")
```

## The file

Each Persona is one file, `src/mitto/personas/NAME.json`, which [`src/mitto/_persona.py`](../src/mitto/_persona.py) reads:

| Key | Meaning |
| --- | --- |
| `release` | The Chrome Release |
| `operating_system` | The operating system the Persona claims, independent of the **Host** |
| `accept_language` | The value for `Accept-Language`, which is a Session setting |
| `user_agent` | The value for `User-Agent` where no request's headers reach: a `CONNECT` and a fetch for a certificate. `//net` takes it from the Session's context. It is also the `User-Agent` line of each kind but `worker`, whose line `//net` adds after `Referer`, as it does for the script of a worker that Chrome's browser asks for |
| `kinds.KIND.credentials_mode` | `same-origin`, as a page's `fetch()` has unless it asks otherwise, as an `XMLHttpRequest` has without `withCredentials` and as an element in cors mode has, such as a font, or `include`, as another element has |
| `kinds.KIND.priority` | The request's priority, such as `HIGHEST`, as in the C API's `MITTO_PRIORITY_HIGHEST` |
| `kinds.KIND.priority_incremental` | Whether the response can be used as it arrives |
| `kinds.KIND.headers` | `name: value` lines in the order Chrome sends them, with the case HTTP/1.1 sends |
| `kinds.KIND.body.lines` | The names in `headers` that only a request with a body has. A kind without `body` cannot have one, so a body with `script` or `image` is refused |
| `kinds.KIND.body.content_types` | The value for `Content-Type`, by what the body is: `text`, `form`, `json` or `multipart`. `<boundary>` stands for the boundary of a multipart body |
| `page_features.seed` | The version of the variations seed that the rest of `page_features` was worked out with, for review |
| `page_features.enable_blink_features` | The runtime-enabled features that a **Page** of the Persona turns on beside the Engine Release's, as [below](#what-a-page-of-each-persona-turns-on-and-off) |
| `page_features.disable_blink_features` | Those that it turns off |
| `page_features.v8_flags` | V8's flags that it sets, after the Engine Release's |

In `headers`, `<content-type>` stands for what the body says of itself or what a caller gives, `<ping-to>` for the URL that a ping's link goes to, which a caller gives and a Page names, and without which the native core removes the line, `<ping-from>` for the URL of a ping's page, which the native core writes or removes, `<last-event-id>` for the last event's ID of an EventSource that connects again, which a caller gives and a Page names, and without which the native core removes the line, and `<machine>` for the value that the Session's [Machine](#a-machine-of-its-own) gives a hint that follows the machine. `<origin>` is never sent, because the native core writes that line's value or removes the line. `Sec-Fetch-Mode` and `Sec-Fetch-Dest` say what the request is for, which the native core also needs on a later hop, and `Sec-Fetch-User` says that the user started it. `headers` also holds each [client hint](#client-hints) that a server can ask for, which the native core removes until one has.

## What comes from where

The file does not hold everything on the wire, because Chrome does not decide everything in one place either. mitto hands each part to `//net` the way Chrome's network service does, so that it lands where Chrome's does.

| On the wire | Comes from |
| --- | --- |
| `Host`, `Connection`, and the pseudo-headers of HTTP/2 and HTTP/3 | `//net` |
| The lines in `headers` | The C API's `headers`. HTTP/2 and HTTP/3 send the names in lower case |
| The values of `Origin` and `Sec-Fetch-*`, and whether those and `sec-ch-*` go at all | The native core, from the page a request comes from ([below](#the-initiator)) and what its origin [has asked for](#client-hints). A line in `headers` keeps its place, and one that the native core adds goes after the others |
| `Content-Length` | `//net`, after `Connection` or the pseudo-headers, from the C API's `body`. It says 0 for `POST` and `PUT` with no body at all, and for any method with an empty one |
| `Referer` | The native core, from the page a request comes from, or the C API's `referrer` for a caller's. `//net` drops a `Referer` among the headers, and sends this one after them |
| `Accept-Encoding` | `//net`, after `Referer`. The native core turns on Brotli and Zstandard as Chrome does, and `//net` advertises them only over HTTPS and to localhost |
| `Accept-Language` | `//net`, after `Accept-Encoding`, from the Session setting |
| `Cookie` | `//net`, after `Accept-Language`, from the Session's cookie store ([cookies](parity.md#cookies)) |
| The `priority` header, last in HTTP/2 and HTTP/3 and absent in HTTP/1.1 | `//net`, from `priority` and `priority_incremental` |
| The HTTP/2 stream weight and the HTTP/3 `PRIORITY_UPDATE` | `//net`, from the same two values |

So a line for `Referer`, `Accept-Encoding`, `Accept-Language` or `priority` does not belong in `headers`. Giving `Referer` there is an error, and giving the others would put them in the wrong place, or send `priority` over HTTP/1.1 as well.

## What a body adds

`data`, `json` and `files` make a body, and the native core hands it to `//net`, which adds `Content-Length`. `Content-Type` goes out with a body on a fetch or a navigation, and `Cache-Control: max-age=0` on a navigation only, a frame's included. Each has its place in `headers` in the file, from the Baselines. What the body is decides its `Content-Type`:

| Argument | The body | `Content-Type` of a fetch | `Content-Type` of a navigation |
| --- | --- | --- | --- |
| `data=b"..."` | As it is | None, as for an `ArrayBuffer` | None |
| `data="..."` | UTF-8 | `text/plain;charset=UTF-8` | `text/plain` |
| `data={...}` | As `URLSearchParams` writes it | `application/x-www-form-urlencoded;charset=UTF-8` | `application/x-www-form-urlencoded` |
| `json=...` | As `JSON.stringify` writes it, except that a float keeps Python's text. NaN and the infinities are refused, where `JSON.stringify` would write `null` | `application/json` | `application/json` |
| `files={...}`, with text fields in a mapping in `data` | As Blink's `FormData` writes it, with text fields first | `multipart/form-data; boundary=...` | The same |
| `data=file`, a file object in binary mode | From where it stands, and with a `Content-Length` if it can seek. See [Streams](parity.md#streams) | None, as for a `File` with no type | None |
| `data=parts`, an iterable of bytes | Each part as it comes, and with no `Content-Length` unless `headers` gives one. See [Streams](parity.md#streams) | None, as for a `ReadableStream` | None |

A mapping follows `URLSearchParams` on a navigation too. A real form writes a line break in a value as `%0D%0A`, where `URLSearchParams` keeps a lone `%0A`, so a caller who wants the form's writes `\r\n`.

A multipart body has a boundary of `----WebKitFormBoundary` and 16 random letters and digits, drawn as Blink draws them. A field's name has `%0D%0A` for any line break and `%22` for a quote, and a file name has `%0D`, `%0A` and `%22`, so that neither can break out of its line. A value of a text field has its line breaks changed to CRLF, and a file's content stays as it is. A file with no name is Blink's `blob`. A file with no type, or one that holds a control character or anything else outside ASCII, says `application/octet-stream`, and any other type goes in lower case, as a `Blob` writes it. mitto does not guess a type from a file's name: what Chrome does depends on the operating system's own list, so it would differ between **Hosts**.

Fetch refuses a body with `GET` or `HEAD`, so a Session does too.

## The Initiator

`initiator=` takes the URL of the page a request is made from, which counts as a top-level page. Without it, a navigation counts as started by the browser, and a subresource as coming from the page at the root of the origin of its URL. A URL that is not valid ends the request with `ERR_INVALID_ARGUMENT`.

From the page and the URL of each hop, the native core sets these, in code ported from Chrome ([which code](parity.md#the-initiator-and-each-hop)):

| On the wire | What decides it |
| --- | --- |
| `Sec-Fetch-Site` | How far from the page's origin the URL and every URL before it have been: `same-origin`, `same-site` or `cross-site`. With no page it is `none` on every hop |
| `Referer` | `strict-origin-when-cross-origin`: the whole page on its own origin, its origin elsewhere, and nothing from HTTPS to HTTP. Once it has shrunk it stays that way, also when a redirect comes back |
| `Origin` on a fetch | The page's origin, for another origin or for a method but `GET` and `HEAD`. Once a redirect has left an origin other than the page's for yet another, it is `null` for the rest of the chain |
| `Origin` on a navigation | The page's origin for a method but `GET` and `HEAD`, or `null` with no page or from HTTPS to HTTP. `//net` makes it `null` at a redirect to another origin |
| `Origin` on a script or image | Nothing for `GET` and `HEAD`, nor on a `style`, `favicon` or `worker` |
| `Origin` on a font or a module | The page's origin, wherever it goes, because Blink sets it for an element in cors mode, in its place among Blink's lines. `//net` and the CORS rules of a `fetch` change it on a redirect, as for a `fetch` |
| `Origin` on an `xhr` or a `beacon` | As on a `fetch`: the page's origin for another origin or for a method but `GET` and `HEAD`, so a beacon's `POST` sends it to its own origin too |
| `Sec-Fetch-Storage-Access` | `active` with `credentials_mode` of `include`, for a URL that is not of the same site as the page. So a cross-site `script`, `image`, `style`, `beacon`, `favicon`, `iframe` or `frame` sends it, and a `fetch()`, an `xhr`, a font or a module does not. A navigation becomes the first party, so it does not either |
| `Ping-From` and `Referer` on a `ping` | `Ping-From` is the page's URL, from an `http:` page or to a URL of the page's origin, as Blink's `PingLoader` sends it, and nothing otherwise, and a ping sends no `Referer`, as its policy is never. A ping's own lines, `Content-Type`, `Cache-Control`, a caller's `Ping-To` and `Ping-From`, go in the order of Blink's `HTTPHeaderMap` with the hints and `User-Agent` always, as Blink sets them on the request |
| `accept-signature` | Only for a page's request whose integrity metadata names Ed25519 public keys of 32 bytes, such as a `fetch()`'s, a script's or a sheet's: a member for each key, after `Sec-Fetch-Dest`, as Chrome's network service writes it ([Signatures](runtime.md#signatures)). A caller's request sends none |
| Mode `same-origin`, which a `worker` has | The request fails with `ERR_FAILED` before it goes to another origin than the page's, at its start or at a redirect, as Chrome's `CorsURLLoader` fails it |
| `sec-ch-*` and `Sec-Fetch-*` | Only for a URL that is potentially trustworthy, so not over plain HTTP to a host that is not local. A redirect to such a URL takes them away. A redirect from one adds `Sec-Fetch-*` on any kind, and `sec-ch-*` only on a navigation |
| The place of `sec-ch-*` | A navigation sends them again on each hop, after `Sec-Fetch-Dest`. A subresource keeps them where they are |

`//net` decides from the same page which cookies go ([cookies](parity.md#which-site-a-request-belongs-to)) and which connections a request can use ([partitioning](parity.md#partitioning)).

An `iframe` or a `frame` is the navigation of a frame whose parent is the page of `initiator=`, a top-level page, or without one the page at the root of the origin of its URL. The native core gives it what Chrome's `NavigationRequest` gives a frame: the page's site for cookies on every hop, and an `IsolationInfo` of a frame, with the page's origin as the top frame's and its URL's origin as the frame's, which `//net` moves on each redirect. So a frame of another site gets only `SameSite=None` cookies and sets no others, and says its storage access, as the Baselines of a frame show.

### A CORS preflight

A `fetch`, an `xhr`, a font or a module to another origin than its page's, with a method that is not `GET`, `HEAD` or `POST` or a line that is neither forbidden nor CORS-safelisted, goes only after a preflight, as Chrome's network service sends one. The line that needs it can be the Persona's, such as `Content-Type: application/json`, or a caller's. A client hint that Chrome adds counts as safelisted, and a forbidden line, such as `User-Agent` or `sec-ch-ua`, counts for nothing. No Persona holds the preflight's lines, because Chrome's network service writes them itself, the same in every Chrome Release ([which code](parity.md#a-cors-preflight)):

| Line | Value |
| --- | --- |
| `Accept` | `*/*` |
| `Access-Control-Request-Method` | The request's method |
| `Access-Control-Request-Headers` | The names that need it, in lower case, sorted, without repeats, joined by commas. None if only the method needs it |
| `Origin` | The page's origin, or `null` once a redirect has tainted it |
| `User-Agent` | The request's own line, if it has one |
| `Sec-Fetch-Mode` | `cors` |
| `Sec-Fetch-Site`, `Sec-Fetch-Dest` | What the native core sets for the request |

`//net` adds `Referer`, the request's, `Accept-Encoding` and `Accept-Language`, and it goes at the request's priority, with no cookie and no client hint. The request goes only if the answer, which may not be a redirect, has an ok status, an `Access-Control-Allow-Origin` that allows the request, with `Access-Control-Allow-Credentials: true` for one that sends credentials, and `Access-Control-Allow-Methods` and `Access-Control-Allow-Headers` that name its method and lines, or `*` for one without credentials. Otherwise the request ends with `ERR_FAILED`, and nothing else goes to that server. A Session keeps what a preflight allowed for the request's page, URL and partition, for as long as `Access-Control-Max-Age` says, 5 seconds without it and two hours at most, so a request that it covers goes without one. At a redirect, the request waits for one where it is about to go, if it needs one there, and follows the redirect only once that allows it, as Chrome's does.

## Client hints

Chrome sends `sec-ch-ua`, `sec-ch-ua-mobile` and `sec-ch-ua-platform` to everyone. The other hints go once a server has asked, so a server that asks and gets nothing could tell. A **Session** keeps what each origin has asked for, for as long as the Session lasts. Which code this follows is [in parity.md](parity.md#client-hints).

| What a server says | What it does |
| --- | --- |
| `Accept-CH` on the response to a navigation | Replaces what the origin of that response has asked for. A redirect on the way counts, at once, for its own origin, and a 204 or 205 does not count, because Chrome shows nothing for it. An empty value takes everything back |
| `Accept-CH` on the response to a script, an image or a fetch | Nothing |
| `Accept-CH` that is not a list of tokens, or over plain HTTP to a host that is not local | Nothing. A token that names no hint counts for nothing, and names go in any case |
| A hint in both `Accept-CH` and `Critical-CH` that the navigation did not send | A navigation that started with `GET` or another safe method starts over from its first URL, with the hint, and the caller sees only the end of it. It does this once for each origin. A `POST` goes on, and the next navigation has the hint |
| `Clear-Site-Data` with `"clientHints"`, `"cookies"`, `"cache"` or `"*"` | Takes everything back for that origin, unless a subresource says it from another site, and `Accept-CH` and `Critical-CH` beside it count for nothing |
| The `ACCEPT_CH` frame in ALPS, for a navigation | The navigation sends those hints too, and nothing has gone out without them. They count for that request alone, as they do in Chrome, so what a server wants kept it says in `Accept-CH` |

| Request | Which of those hints it sends |
| --- | --- |
| A navigation | What the origin of its URL has asked for, on each hop. So `initiator=` plays no part |
| A script, image or fetch to its page's origin | What that origin has asked for, at its start |
| A script, image or fetch to another origin | None, because a page's permissions policy keeps them for its own origin and a Session has no other policy to go by |
| One of those on a redirect | Keeps what it has within its page's origin. Elsewhere it loses them, and does not get them back if it returns |
| An `iframe` or a `frame` | What its page's origin has asked for, to that origin alone, as a subresource, and on each hop in a navigation's way and order. Its own origin's `Accept-CH`, `Critical-CH` and frame in ALPS count for nothing, because only the outermost main frame parses them |
| A `worker` | None: Chrome's browser asks for a worker's script with no hint |
| A `paint_worklet` | None: Blink adds the hints to what a document fetches, and a worklet has a fetcher of its own |

Over plain HTTP to a host that is not local, a request sends no client hints at all.

### Where they go

A navigation sends them in the order of `headers`, and on a later hop in that same order after `Sec-Fetch-Dest`. A restart for `Critical-CH` sends them after `Accept` and before `Sec-Fetch-Site`. The hop right after it sends those again first, and then what is new, [as Chrome does](parity.md#starting-over). One for the frame in ALPS leaves the lines it had in place, and adds the new ones there.

A script, image or fetch has no order of its own to write down. Blink holds those lines in a hash table, so their order depends on which lines there are, and the same two hints can swap places when a server asks for a third. In `headers`, a subresource therefore has its lines in the order they go with no hint added, then the hints. Once a hint goes, the native core [works out the order](parity.md#the-order-of-a-subresources-lines) of `User-Agent`, `Content-Type` and the hints, ahead of the other lines, as Blink's table gives it.

### What they say

| Hints | The Persona says | Because |
| --- | --- | --- |
| `sec-ch-ua-full-version`, `sec-ch-ua-full-version-list` | The build that recorded the Baselines of the Chrome Release | The Baselines hold this |
| `sec-ch-ua-arch`, `sec-ch-ua-bitness`, `sec-ch-ua-wow64`, `sec-ch-ua-model`, `sec-ch-ua-form-factors` | `"x86"`, `"64"`, `?0`, `""`, `"Desktop"` | The Baselines hold this, and it is the same for a 64-bit Chrome on any x64 desktop PC with Windows |
| `device-memory`, `sec-ch-device-memory`, `dpr`, `sec-ch-dpr`, `viewport-width`, `sec-ch-viewport-width`, `sec-ch-viewport-height`, `rtt`, `downlink`, `ect`, `sec-ch-prefers-color-scheme`, `sec-ch-prefers-reduced-motion`, `sec-ch-prefers-reduced-transparency` and `sec-ch-ua-platform-version` | `<machine>`, which a Session fills from its **Machine** when it opens | Chrome reads them from the machine it runs on, and the Session claims [a machine of its own](#a-machine-of-its-own), which [`machine=`](api.md#machine) gives or which is drawn for it |

`rtt` and `downlink` go with [Chrome's noise for each host](#the-noise-on-rtt-and-downlink), its cap and its rounding, which the native core works out on each hop.

In mitto 0.1 every Session claimed one machine, which [`Machine.named("mitto-0.1")`](api.md#machinenamed) still gives:

| Hints | The Machine of mitto 0.1 says | Because |
| --- | --- | --- |
| `sec-ch-ua-platform-version` | `"19.0.0"` | The Windows that recorded the Baselines says this, which the normal form hides. It only says how new Windows is, and Windows 11 24H2 says the same |
| `device-memory`, `sec-ch-device-memory` | `8` | A value [no Baseline holds](capture.md#what-stays-and-what-does-not). A common size, where the real value is the machine's, rounded |
| `dpr`, `sec-ch-dpr` | `1` | No Baseline holds it. The scale of a display at 100% |
| `viewport-width`, `sec-ch-viewport-width`, `sec-ch-viewport-height` | `1920`, `1920`, `945` | No Baseline holds it. A Chrome window that fills a 1920 by 1080 display at that scale |
| `rtt`, `downlink`, `ect` | `50`, `10`, `4g` | No Baseline holds it. A good connection, of 50 ms and 10,000 kbps. In Chrome they follow what it measures, with some noise for each host, which the Machine now gets too, so its `downlink` is from `9` to `10` by host |
| `sec-ch-prefers-color-scheme`, `sec-ch-prefers-reduced-motion`, `sec-ch-prefers-reduced-transparency` | `light`, `no-preference`, `no-preference` | No Baseline holds it. What Windows has as it comes |

`width` and `sec-ch-width` say how wide an image is laid out, which only a page knows, and Chrome sends neither for an image with no width of its own. `save-data` needs a setting that a Persona does not have on. So a Persona has no line for them, and they do not go.

## What a caller changes

`Session(accept_language=...)` replaces the Persona's `accept_language`, and an empty string sends no `Accept-Language`. For one request, [`credentials=`](api.md#credentials) and [`mode=`](api.md#mode) take the place of a kind's `credentials_mode` and of the value of its `Sec-Fetch-Mode` line, and an element in cors mode gets an `Origin` line first, where Blink puts it. `headers` changes the Persona's lines, by name in any case:

| In `headers` | On the wire |
| --- | --- |
| A name the Persona has | Takes the place of the Persona's line, which keeps the Persona's spelling of the name, as HTTP/1.1 shows |
| Another name | After the Persona's lines, in the order given, before what `//net` adds. On a `fetch` or an `xhr`, a name that a page's script may set goes [in the order of Blink's table](#where-they-go), as does one that the Persona has |
| A name the Persona has, with `None` | The line is gone |
| Another name, with `None` | Nothing changes, so this cannot remove what `//net` adds |
| `User-Agent`, with `None` | The line leaves its place, and `//net` adds the Persona's `user_agent` after the other lines, because a request always gets one from the context |
| `Referer` | Goes as given to every hop or, with `None`, goes from every hop, in place of what the Initiator would make of it. `//net` still decides where it goes |
| A line that the native core sets, such as `Origin`, `Sec-Fetch-Site` or `sec-ch-ua` | Stays as given or, with `None`, stays gone on each hop, also over plain HTTP. `//net` still changes an `Origin` on a redirect, as it does in Chrome: `null` for another origin, and gone when the method changes |
| A client hint that no server has asked for | Goes as given, on each hop |
| `Content-Type`, with a body | Takes the place of the line in the file, whatever the body is, so a type for bytes goes where a text body's would. `None` removes it |

On a script, image or fetch that sends a hint a server asked for, `User-Agent`, `Content-Type` and the hints go [in the order of Blink's table](#where-they-go), so a caller's own `Content-Type` goes there too, as a page's does. On a `fetch` or an `xhr` with lines of a caller's that a page's script may set, those go there with them, hint or no hint.

A name that `//net` would add, such as `Accept-Encoding`, counts as another name: it follows the Persona's lines, and `//net` then leaves it alone. `Cookie` is the exception: it keeps that place, but `//net` writes over its value whenever the store holds a cookie for the URL, and it does not follow a redirect to another origin.

## Write one

[`tools/release/persona.py`](../tools/release/persona.py) writes the file from the Baselines of its Chrome Release in [`tests/baselines`](../tests/baselines), with the Chrome Release in place of `RELEASE`:

```bash
uv run python -m tools.release persona RELEASE
```

It takes away what the table above leaves to `//net`. Over the three protocols, a Request Kind differs only in what `//net` adds and in the case of its names, so one list of lines serves all three. The lines of a body come from the cases `navigation_form_*`, `fetch_post_text_*` and `fetch_post_json_same_origin`, in `cases/`, and the client hints from `client_hints_form`, `client_hints_fetch_post`, `client_hints_script` and `client_hints_image`, with `<machine>` for [the hints that follow the machine](#what-they-say). The priority comes from the `priority` header over HTTP/2. The script also holds `credentials_mode` and the `Content-Type` of a body that no Recording Case sends, and refuses a Baseline whose `Content-Type` is not its own. [`tests/release`](../tests/release) checks that it writes each file in the repository byte for byte.

The kinds after the first four come from [the cases of documents](baselines.md#documents), in `documents/`, which hold no hint but those that go by default. Blink holds the lines of every subresource in one map, so their hints come from the case of a kind that has them all:

| Kind | Its lines, priority and `Sec-Fetch-Site` | Its body | Its hints |
| --- | --- | --- | --- |
| `style` | `style` | None | `client_hints_script` |
| `font` | `font` | None | `client_hints_script` |
| `module` | `module` | None | `client_hints_script` |
| `xhr` | `xhr_post_text`, and `xhr_get` for the priority | `xhr_post_text` | `client_hints_fetch_post` |
| `worker` | `worker` | None | None |
| `beacon` | `beacon_text`, and `beacon_blob`, a body with no `Content-Type`, for the priority | `beacon_text`. A page writes JSON as text | `client_hints_fetch_post` |
| `iframe` | `iframe_form_urlencoded`, a form that POSTs into a frame, and `frame_same_origin` for `Sec-Fetch-Site` and the priority | `iframe_form_urlencoded`, whose lines a top-level form's body adds in the same places, in each Chrome Release | `client_hints_navigation`, in a navigation's order, but `Sec-Fetch-User`, which a frame's navigation has not, with a body's lines, which that case lacks, each right after the line it follows in the kind's own |
| `frame` | `frame_frameset_form`, a form that POSTs into a frame of a frameset, and `frame_frameset` for `Sec-Fetch-Site` and the priority | `frame_frameset_form` | `client_hints_navigation`, as `iframe` |
| `object` | `frame_object` | None | `client_hints_navigation`, as `iframe` |
| `embed` | `frame_embed` | None | `client_hints_navigation`, as `iframe` |
| `favicon` | `favicon` | None | `client_hints_image` |
| `object_image` | `object_image` | None | `client_hints_image` |
| `embed_image` | `embed_image` | None | `client_hints_image` |
| `track` | `preload_track` | None | `client_hints_script` |
| `module_json` | `module_json` | None | `client_hints_script` |
| `module_css` | `css_module` | None | `client_hints_script` |
| `paint_worklet` | `paint_worklet` | None | None |
| `prefetch` | `prefetch` | None | `client_hints_script` |
| `xslt` | `xslt_import`, and `xslt_processing_instruction`, which does not wait as the imports do, for the priority | None | `client_hints_script` |
| `ping` | `ping`, with `<ping-to>` and `<ping-from>` for the values of `Ping-To` and `Ping-From` | `ping`, whose `text/ping` goes with the body `PING` that the Session makes | `client_hints_fetch_post` |
| `event_source` | `event_source_reconnect`, which has `Origin` and `Last-Event-ID` in their places, with `<last-event-id>` for its value, and `event_source` for `Sec-Fetch-Site` and the priority | None | `client_hints_fetch` |

A `User-Agent` that comes after `Referer` in a Baseline is `//net`'s, as on a worker's script, so the kind has no line for it.

`page_features`, [below](#what-a-page-of-each-persona-turns-on-and-off), comes from another script, and the file keeps it when this one writes the rest.

[`tests/test_persona.py`](../tests/test_persona.py) compares the file, with the values of the Machine of mitto 0.1, with every Baseline of the main **Request Kinds** of its Chrome Release, including HTTP/3, and with the order and the values of those cases, without a native library. It writes out what `//net` adds. The [Parity Checks](parity.md) then show what `//net` and the native core really do. In the cases of a body, the value of `Sec-Fetch-Site` is left out there, because the native core sets it from the page.

## What differs between Chrome Releases

An older Chrome Release runs on the network code of the **Engine Release**, and differs only by its Persona ([ADR-0005](adr/0005-older-releases-as-data.md)). Chrome 155 and 156 need nothing else: [their Baselines](baselines.md#what-differs-from-chrome-157) differ from Chrome 157's in `sec-ch-ua` and `User-Agent` only, along with `sec-ch-ua-full-version` and `sec-ch-ua-full-version-list` where a server has asked, so those four lines are all that differs between the three files. The Baselines of [the Recording Cases](baselines.md#the-recording-cases) agree, with redirects, bodies, cookies, plain HTTP and a proxy: every case differs in those lines only. Plain HTTP and a `CONNECT` have no `sec-ch-ua`, so there it is `User-Agent` alone.

[`tools/workspace/compare`](building.md#compare-two-releases), run from each of 155.0.8059.85 and 156.0.8078.80 to 157.0.8103.27, agrees with that. These files are the same in all three, so what sets up a connection did not move:

| Where | Files |
| --- | --- |
| `chromium/src` | `components/network_session_configurator/browser/network_session_configurator.cc`, `services/network/ssl_config_service_mojo.cc`, `services/network/ssl_config_type_converter.cc`, `net/socket/ssl_client_socket_impl.cc`, `net/http/http_network_session.{h,cc}` and `net/quic/quic_context.{h,cc}` |
| BoringSSL | `ssl/handshake_client.cc` and `ssl/ssl_key_share.cc`. `ssl/extensions.cc` only gains a stricter check of trust anchor IDs, and from 155 some renames |
| QUICHE | `tls_client_handshaker.cc`, `crypto/transport_parameters.cc`, `http/quic_spdy_session.cc`, `http/quic_spdy_client_session.cc`, `http/http_encoder.cc`, `quic_packet_creator.cc` and `quic_versions.cc` under `quiche/quic/core` |

The trust anchor IDs in the compiled-in root store are the same 28 in all three, although its version goes from 39 to 40 to 42.

If a later Chrome Release does differ, the difference has to reach the native core per Session, because one process can hold Sessions of several Personas:

- `GetNewSSLConfig()`, `ConfigureHttp2Params()`, `ConfigureQuicParams()` and `ConfigureQuicHints()` in the native core are per Session, so a value there becomes a Session setting that comes from Persona data.
- `native/feature_list.cc` is per process, so its features state one thing for every Persona. A Chrome Release that differs there needs the per-Session value that the feature feeds. For example, a different `google_connection_options` goes in `QuicParams::connection_options` with `TryQuicByDefault` off, or `ORIG` goes out twice, and a Chrome Release without `trust_anchors` needs an empty `SSLContextConfig::trust_anchor_ids` and not another state of `TLSTrustAnchorIDs`.
- A difference that is neither is a decision for the milestone's plan, and does not stay on the known-gaps list.

## What a Page of each Persona turns on and off

The **Runtime** follows the same rule: one V8 and one set of bindings ship, the Engine Release's ([ADR-0008](adr/0008-v8-and-bindings-from-web-idl.md)). A Page has the Engine Release's runtime-enabled features for stable on Windows and V8's defaults ([runtime.md](runtime.md#runtime-enabled-features)), and its Persona's `page_features` says what to turn on and off beside them, so that a page of an older Chrome Release lacks what that release had not shipped yet, and has what it had that the Engine Release has off. The Page applies them from its [start message](runtime.md#the-messages), before V8 starts. The Engine Release's own Persona has them too, for what its variations seed switches.

[`tools/release/page_features.py`](../tools/release/page_features.py) works them out, from each Chrome Release's tag in Chromium's public Git, with no checkout, and from the variations seed that Google's server gives its milestone on the day, with nothing of the machine in the question:

- **Blink's features.** Each Chrome Release's set for stable on Windows, from its own `runtime_enabled_features.json5`, by the generator's rules ([`runtime_features.py`](../native/bindings/bindings_generator/runtime_features.py)). A feature that its file does not have is off. The Page turns off each feature of the Engine Release's set that the release had off or did not have yet, and turns on each that it had on and the Engine Release has off.
- **The variations seed.** The Baselines are recorded with the seed ([#207](https://github.com/darionxt/mitto/issues/207)), so a Persona's Chrome runs with what its seed switches for most installations. A study counts when its filter takes Windows, the stable channel, the Persona's build and locale, the country of the Baselines and a desktop, as Chrome's `study_filtering.cc` takes them, and when its groups switch a `base::Feature` alike for more than half of all installations, with the share of a layer's slots that it holds. A study that splits installations, such as one whose group of 1% turns on a V8 flag, leaves most of them in its default group, as a Baseline is recorded again when it draws another. Chrome copies the state of a `base::Feature` that a field trial overrides into the runtime-enabled feature that names it in its entry, and into those of the tables in `content/child/runtime_features.cc`. Then that file's `ResolveInvalidConfigurations()` turns off a feature whose `base::Feature` the seed turned off, such as `FencedFrames`, whose entry names no `base::Feature`, when `kFencedFrames` is off. Its rules are `if`s on `base::FeatureList::IsEnabled()` alone, so one holds when the seed's states make its condition true as C++ would, and one that the seed decides only in part, leaving the defaults of the other `base::Feature`s to decide it, goes to review. A rule in another form stops the run, and so does control flow such as an `else`, whose rule holds only where the one before it does not, or a `return`, a preprocessor directive, which may leave a rule or a call out of Windows' build, or a definition of the function in another form. A call in a comment or a literal counts for nothing. A study whose filter follows the machine, such as Windows' version, is left aside, and named for review when it switches a runtime-enabled feature, a `base::Feature` that such a rule reads or a V8 flag.
- **V8's features.** Each JavaScript, WebAssembly or internal feature that the Engine Release's V8 ships and the release's did not, from `v8/src/flags/feature-flags.h` at the V8 that the release's `DEPS` pins, gets a `--no-` flag. One that the release shipped and the Engine Release's V8 has staged gets its flag, and one that it no longer has, or only as an experiment, goes to review. The flags of the seed's `V8Flag_` features follow, as gin sets them, and win.
- **Unload's deprecation.** The seed switches `DeprecateUnload`, `DeprecateUnloadByAllowList` and `DeprecateUnloadByBucket`, three `base::Feature`s of the network service that no runtime-enabled feature takes, which take `unload` out of the permissions policy of the pages they cover, so that `document.featurePolicy.allowedFeatures()` leaves it out and `getAllowlistForFeature("unload")` gives `[]` there. `deprecated_unload` holds what most installations have of them ([`deprecated_unload.py`](../tools/release/deprecated_unload.py)): `enabled`, `allow_list`, the hosts of `DeprecateUnloadByAllowList` when it is on, where none means every host, and `by_bucket`, its `percent` and `bucket` when `DeprecateUnloadByBucket` is on. The hosts are there only when they change what a page sees: while the buckets take every host, a host on the list changes nothing, so `allow_list` is `null`, and once they take part of the hosts, the list goes into the file and its hosts go to review (the owner's call, 2026-11-13). A Page applies it to its document's host as Chrome's `permissions_policy_features_internal.cc` does: every page without either list, and otherwise only pages of http and https, those whose host is on the allow list, and those that the host's hash puts in the share of hosts that the bucket picks. The seed gives each installation a bucket of its own, so `bucket` is `null` and goes to review once `percent` is between 0 and 100: a Page then deprecates unload on no host that the allow list leaves out.

What the release's `content/child/runtime_features.cc`, `gin/gin_features.cc`, `gin/v8_initializer.cc` and `content/renderer/render_process_impl.cc` do differently from the Engine Release's, which set features and V8's flags in ways this does not work out, such as from the default of a `base::Feature`, goes to review too. So does a seed of another version than the one in the `chrome.txt` of the release's Baselines, since a Persona's data and its Baselines have to come from one seed. [releasing.md](releasing.md#6-write-the-persona-data) says when it runs: on the day the Baselines are recorded.

### Chrome 155, 156 and 157

Worked out on 2026-11-12, from 155.0.8059.85, 156.0.8078.80 and 157.0.8103.39 and the seed `20261111-170049.393000-production`, which [#207](https://github.com/darionxt/mitto/issues/207) also walked. Worked out again later that day with `20261112-010037.919000-production`, the seed that [the Baselines of the Script Fingerprint](baselines.md#its-baselines) were recorded with then, it gave the same lists. Worked out again on 2026-12-11 with `20261210-170048.001000-production`, the seed that those Baselines were recorded again with that day and that each `chrome.txt` names, it gave Chrome 155 and 156 the same lists and Chrome 157 its two launches ([#662](https://github.com/darionxt/mitto/issues/662)), and the Persona files name that seed:

| Persona | Blink features turned on | Turned off | V8 flags |
| --- | --- | --- | --- |
| `chrome_155_windows` | 3 | 79 | 8 |
| `chrome_156_windows` | 1 | 42 | 7 |
| `chrome_157_windows` | 1 | 5 | 7 |

- The seed turns off `AttributionReporting`, which takes `attributionSrc` from the elements and `setAttributionReporting()` from `XMLHttpRequest`, and `TopicsAPI`, with `document.browsingTopics()`, in all three, and Protected Audience, `Fledge` and `AdInterestGroupAPI`, with 13 members of `Navigator`, in 155 and 156. It also switches four features that no interface or member is behind: `XMLRustForNonXslt` off in all three, and in 155 `ConstructableStylesheetCache` and `GenerateXSLTWarningBanner` off and `AIPageContentTrackedElementsPassword` on. In 157 it launches two more for every installation: `GlobalPrivacyControlApi` on, which implies `GlobalPrivacyControl` and gives `navigator.globalPrivacyControl` in a window and a worker, and `FencedFrames` and `FencedFramesAPIChanges` off, which take Fenced Frames away. `FencedFrames` names no `base::Feature`, and `ResolveInvalidConfigurations()` turns it off because the seed turns `kFencedFrames` off.
- V8 15.5, 15.6 and 15.7 ship the same JavaScript and WebAssembly features, and gin and content set V8's flags in the same way in all three, so no flag hides a JavaScript feature. V8's only difference is the internal `homomorphic_ic`, an inline cache shipped from 156, which 155's seed turns on. The V8 flags are the seed's: `V8SqrtAllocationLimits`, with its five factors, and `V8DateTimePatternGeneratorCacheEviction` in all three, and `V8HomomorphicIC` in 155. They change when V8 collects garbage, a cache of `Intl` and inline caches, so time and memory, and nothing a page can list.
- Unload's deprecation came later, on 2026-11-13 ([#222](https://github.com/darionxt/mitto/issues/222)), from the seed that Google's server gave then for all three, `20261112-170058.210000-production`, since it no longer gives the Baselines' seed. All three have it on with the buckets at 100%, so unload is deprecated on every page of http and https, as the Baselines of all three show, and the 64 hosts of the seed's allow list change nothing, so `allow_list` is `null`. The next run works out every key of `page_features` from one seed again.
- `content/child/runtime_features.cc` differs: 156 copies `WebAuthenticationRemoteClientDataJson` from a `base::Feature`, and 157 copies `DeclarativeWebMCP` from `kWebMCP` when a field trial overrides it and turns on `WebAudioBypassOutputBuffering` on desktops. No interface or member is behind those two that 157 turns on, so the Personas need nothing for them.
- Against #207's walks of seeded Chrome 155, 156 and 157, each Persona's features put the 1,547 interfaces and members behind a feature that the walks show where that Chrome has them, but for 65 that are wrong for every Persona alike: the Engine Release's own set lacks Payment Request and Web Share, which Chrome's content layer turns on from a `base::Feature` on by default, and has `AbstractRange`'s legacy members and `measureUserAgentSpecificMemory()`, which Chrome leaves out. The walks leave out the prototypes of `Node`'s interfaces.

### What an older Persona cannot turn off

A Page of an older Persona can turn off a feature, but it cannot take away what the Engine Release has with no feature, nor give back what only the older release had, nor move a member. On 2026-11-12:

- **Members.** None is missing or extra. Every interface and member that 157 has and 155 or 156 lacks is behind a runtime-enabled feature, in the walks, in [the Baselines of the Script Fingerprint](baselines.md#what-differs-from-chrome-157-in-a-page) and in the diff of Blink's IDL files between the tags. The features that only the older release's file has and has on, 34 for 155 and 18 for 156, shipped for good: the Engine Release has their members with no feature, such as `CSSContainerRule.prototype.conditions`, or they change behaviour only.
- **The order of members.** Turning a feature off cannot move a member, so a page of 155 or 156 lists these in 157's order, which is a Known Gap of those Personas, for [#206](https://github.com/darionxt/mitto/issues/206). Only four interface objects moved in 156, and the other moves came with 157:
  - On the global, the interface objects `ProgressEvent`, `Lock` and `LockManager` moved from 156 to 157, and `Clipboard`, `ClipboardItem`, `ServiceWorker` and `ServiceWorkerContainer` from 155 to 156. For the first five, Blink's IDL files moved the decision whether a context exposes them between the template and each context.
  - In prototypes, members that 155 and 156 install after `constructor`, with what each context decides, come before it in 157, with what the template holds ([runtime.md](runtime.md#how-the-generator-works)): `pseudoTarget` of `UIEvent`, `AnimationEvent` and `TransitionEvent`, `onerror` of `Worker` and `SharedWorker`, `closed` and `cancel` of `ReadableStreamDefaultReader` and `ReadableStreamBYOBReader`, `ink`, `mediaCapabilities`, `permissions` and `mediaSession` of `Navigator`, most of the members that modules add to `ServiceWorkerRegistration`, and `paintTime` and `presentationTime` of `PerformanceSoftNavigation`, `PerformancePaintTiming`, `PerformanceElementTiming`, `LargestContentfulPaint` and `InteractionContentfulPaint`. None of their features changed between the releases, and Blink's `bind_gen` did, so a Persona would need its release's own phase of each member, which no feature gives. A dedicated worker shows two more moves of this kind, on interfaces that only a worker has ([baselines.md](baselines.md#what-differs-from-chrome-157-in-frames-and-workers)): `mediaCapabilities` and `permissions` of `WorkerNavigator`, as of `Navigator`, and of `WorkerGlobalScope`, `isSecureContext`, `crossOriginIsolated`, `scheduler` and the operations of the `WindowOrWorkerGlobalScope` mixin but `createImageBitmap` and `fetch`.
  - `vendor`, `vendorSub` and `productSub` of `Navigator` moved within the members that are always there, as 157 moved them into the `NavigatorID` mixin.

  The walks leave out the prototypes of `Node`'s interfaces, and the Baselines of the Script Fingerprint, which have them, show that none of them moved ([baselines.md](baselines.md#what-differs-from-chrome-157-in-a-page)).
- **A drag's types.** In Chrome 155, `dataTransfer.types` has `chromium/x-drag-id` while something of the page is dragged over it ([baselines.md](baselines.md#its-baselines-of-input)), and no feature brings it back.
- **Behaviour that no feature holds.** V8's and Blink's code beside the features is the Engine Release's for every Persona, as the network's is ([What no Baseline covers](#what-no-baseline-covers)). So is what the seed switches through a `base::Feature` that no runtime-enabled feature takes, but unload's deprecation, which `deprecated_unload` carries.
  - WebCrypto shows three such differences. In 155 and 156, each read of `algorithm` and of `usages` of a `CryptoKey` makes a new object, and 157 gives the same one each time. 155's `exportKey()` and `wrapKey()` do not look whether the key's algorithm has an export, which from 156 on is a NotSupportedError before `extractable` counts. `SubtleCrypto.supports("exportKey", …)` is false for every algorithm in 155 and 156, and 157 answers for the algorithm, and asks the same of the key that a `"wrapKey"` is to wrap. A Page does as 157 does in all three.

## What no Baseline covers

Baselines record a fresh connection that goes well. Everything else is the Engine Release's whichever Persona is presented, which is the imperfect emulation that [ADR-0005 accepts](adr/0005-older-releases-as-data.md#consequences). Between 155 and 157, it changed in these places:

| What | Where it shows |
| --- | --- |
| The HSTS preload list. Chrome 155 and 156 have the same one. 2,730 hosts are only in Chrome 157's and 2,361 only in theirs | A plain HTTP request to one of those hosts: the native core asks for HTTPS as Chrome 157 does, whichever Persona it presents |
| QUIC connection migration, in `net/quic/quic_chromium_client_session.cc` and `quic_migration_attempt_context.cc`, with new features and new defaults | When the network or the path changes |
| Closing an HTTP/2 session after a protocol error, in `net/spdy/spdy_session.cc` | When a server breaks the protocol |
| `HttpCacheZstdCompression` and `HttpCacheZstdDecompression` by default from 157, and `LogicalClearHttpCache` for half the installations from 156, which a Session leaves off ([the features of `//net`](baselines.md#the-features-of-net)) | What a [cache](parity.md#the-http-cache) keeps on disk, and never on the wire |
| A 206 response that runs past the range asked for fails with `ERR_CONTENT_LENGTH_MISMATCH` instead of going into the cache, in `net/http/partial_data.cc`, `http_cache_writers.cc` and `http_cache_transaction.cc`. 157.0.8103.39 and 156.0.8078.80 have it, and 155.0.8059.86 does not | A Session with a cache, when a server sends more than the range that a request asked for |

No Baseline holds a hint beyond those that go by default on a request of the kinds after the first four, so where their hints go, once a server has asked, comes from the cases above and from Chrome's code: a frame's in a navigation's order, and a font's or a module's in Blink's map with `Origin` first, which Blink sets before it adds the others ([the order](parity.md#the-order-of-a-subresources-lines)).

## A machine of its own

In mitto 0.1, once a server asked for the hints that follow the machine, every Session of a Persona sent [the same values](#what-they-say). Each is a value a real Chrome sends, but real Chrome users spread over many machines, so all Sessions landed on one point, which a server can count. A Session that saved its cookies and came back also came back as that one machine.

So each Session now claims a **Machine** of its own, drawn from [a table](#the-table) unless [`machine=`](api.md#machine) gives one. This section says what decides each of those values in Chrome, which values go together, how common each one is, and how the table and a draw are made. The decision is [ADR-0007](adr/0007-a-machine-of-its-own-per-session.md), and [M5](roadmap.md#m5-a-machine-for-each-session) builds it. Everything it plans is built: the Machine, its draw from the table, its values in the hints, the Machine saved with the cookies, the noise on `rtt` and `downlink` for each host, `sec-ch-ua-platform-version` hidden in the normal form, and a step of the release routine that refreshes the table. [M7](roadmap.md#m7-script-parity) adds [what a page reads](#what-a-page-reads-beside-the-hints) and no hint sends: the time zone, the processors, the work area and the window's place, the touch points, and Windows' contrast themes and colour filters, and gives a page [the same machine](#the-runtime). [M8](roadmap.md#m8-documents) adds the display's refresh rate, at which a page's animation frame callbacks run, and [M10](roadmap.md#m10-graphics-and-the-runtime-ships) [the GPU](#the-gpu) and the sound output.

No Baseline holds these values, and recording them on other machines would put those machines in the repository. So what follows comes from Chromium's source at 155.0.8059.85, 156.0.8078.80 and 157.0.8103.39. What each file named here does with these values is the same in all three, apart from checks that became `CHECK`, so each answer holds for every **Chrome Release** in the **Supported Window**. The one exception is in the table: Chrome 157 lets a contrast theme decide the colour scheme, and 155 and 156 do not. Each path is under `chromium/src`.

### What decides each value

| Hints | What Chrome reads | What it sends on Windows | Where |
| --- | --- | --- | --- |
| `device-memory`, `sec-ch-device-memory` | The memory that Windows reports, in MiB, taken to the nearer power of two, and to the lower one on a tie. A desktop then holds it between 2 and 32 GiB, and Android between 1 and 8 | `2`, `4`, `8`, `16` or `32`. `8` stands for more than 6 GiB and up to 12 GiB, so a machine with 16 GB sends `16` | `third_party/blink/common/device_memory/approximated_device_memory.cc` |
| `dpr`, `sec-ch-dpr` | The scale of a display, times the zoom of the page. A navigation takes the primary display's scale, and a script, image or fetch the scale of the display its window is on. On Windows a display's scale is its DPI over 96, which is the scale in Windows' display settings | `1`, `1.25`, `1.5`, `1.75`, `2` and so on, as the shortest decimal | `content/browser/client_hints/client_hints.cc` (`GetDeviceScaleFactor`, `GetZoomFactor`), `third_party/blink/renderer/core/loader/frame_fetch_context.cc`, `ui/display/win/dpi.cc` |
| `viewport-width`, `sec-ch-viewport-width`, `sec-ch-viewport-height` | The size of the window's page area in device-independent pixels, divided by the zoom and rounded. A navigation reads it from the tab's view, or else from the last top-level page that the profile laid out, and leaves the line out if it has neither. A script, image or fetch reads the page's layout size, which on a desktop is the whole page area, a scrollbar included, so both give the same value | Whole numbers. A window that fills the display has the display's work area, which leaves out the taskbar, less Chrome's own bars. With no saved size, Chrome's first window on a display of 16:10 or wider, with a work area wider than 1600, is half the work area less 15 wide. After that Chrome keeps the size the user left | `content/browser/client_hints/client_hints.cc` (`GetViewportSize`, `GetScaledViewportSize`), `third_party/blink/renderer/core/frame/local_frame_view.cc` (`ViewportWidth`, `ViewportHeight`), `chrome/browser/ui/window_sizer/window_sizer.cc` (`GetDefaultWindowBounds`) |
| `rtt` | The round trip of HTTP that Chrome's network quality estimator has measured, with [noise for each host](#the-noise-on-rtt-and-downlink), at most 3000 and rounded to 50 ms | A multiple of 50 from `0` to `3000` | `content/browser/client_hints/client_hints.cc` (`RoundRtt`), `third_party/blink/renderer/platform/network/network_state_notifier.cc` (`RoundRtt`) |
| `downlink` | The throughput the estimator has measured, with the same noise, at most 10,000 kbps and rounded to 50 kbps, in Mbps | A multiple of 0.05 from `0` to `10`, as the shortest decimal, such as `2.65` | `content/browser/client_hints/client_hints.cc` (`RoundKbpsToMbps`), `third_party/blink/renderer/platform/network/network_state_notifier.cc` (`RoundMbps`) |
| `ect` | The same round trip, with no noise: `slow-2g` from 2010 ms, `2g` from 1420 ms, `3g` from 272 ms, and `4g` below that or with no estimate at all | `4g`, `3g`, `2g` or `slow-2g` | `net/nqe/network_quality_estimator.cc`, `net/nqe/network_quality_estimator_params.h`, `services/network/public/cpp/client_hints.h` |
| `sec-ch-prefers-color-scheme` | In a normal profile, the colour mode of Chrome's own theme, which by default follows the app mode of Windows, `AppsUseLightTheme`. In Incognito, the app mode itself. From Chrome 157, a contrast theme decides it instead | `light` or `dark` | `chrome/browser/chrome_content_browser_client.cc` (`GetPreferredColorScheme`), `ui/native_theme/os_settings_provider_win.cc` |
| `sec-ch-prefers-reduced-motion` | Windows' animation effects, `SPI_GETCLIENTAREAANIMATION` | `no-preference`, or `reduce` with them off | `ui/gfx/animation/animation_win.cc`, `content/browser/web_contents/web_contents_impl.cc` |
| `sec-ch-prefers-reduced-transparency` | Windows' transparency effects, `EnableTransparency` in the user's registry | `no-preference`, or `reduce` with them off | `ui/native_theme/os_settings_provider_win.cc` |
| `sec-ch-ua-platform-version` | The version of `Windows.Foundation.UniversalApiContract` in the registry, as `MAJOR.MINOR.0`. Windows 10 before 1809 gets it from a table in the code, and a registry that cannot be read gives `19.0.0` | [One value for each Windows](#which-windows) | `components/embedder_support/user_agent_utils.cc` (`GetUniversalApiContractVersion`) |
| `sec-ch-ua-arch`, `sec-ch-ua-bitness`, `sec-ch-ua-wow64` | The processor architecture of Windows, and whether Chrome is a 32-bit build on 64-bit Windows | `"x86"`, `"64"` and `?0` for 64-bit Chrome on x64 Windows. `"arm"` on Windows on Arm, also for an x64 Chrome there. `?1` for 32-bit Chrome on x64 Windows, still with `"64"` | `components/embedder_support/user_agent_utils.cc` (`GetCpuArchitecture`, `GetCpuBitness`, `IsWoW64`) |
| `sec-ch-ua-model`, `sec-ch-ua-form-factors` | Nothing of the machine | `""` and `"Desktop"` on every Windows machine | `components/embedder_support/user_agent_utils.cc` (`BuildModelInfo`, `GetFormFactorsClientHint`) |

Chrome reads the memory, the platform version and the architecture once in each run, the first time it needs them. The other values follow the machine as it changes, such as a window that is made larger.

### What a page reads beside the hints

A page reads more of the machine than a server does. In Chromium 157.0.8103.39:

| A page reads | What Chrome reads | What it gives on Windows | Where |
| --- | --- | --- | --- |
| `Intl.DateTimeFormat().resolvedOptions().timeZone`, and the offsets and names of `Date` | Windows' time zone and the region of the user's settings. ICU looks the zone up in its windowsZones table, which comes from Unicode's CLDR, and takes the first zone that the table lists for that region, or for the world if the region has none. Blink sets that zone in each renderer, and V8 gives its canonical name, and `UTC` for `Etc/UTC` | [A zone of that table](#the-time-zone), such as `America/New_York` for Eastern Time in the United States, and never another zone of the same region, such as `America/Detroit` | `third_party/icu/source/common/wintz.cpp`, `third_party/blink/renderer/core/timezone/timezone_controller.cc`, `v8/src/objects/intl-objects.cc` (`DefaultTimeZone`) |
| `navigator.hardwareConcurrency` | The number of logical processors in Chrome's processor group, as `GetSystemInfo()` gives it | A whole number from 1 to 64 | `base/system/sys_info_win.cc` |
| The times that `requestAnimationFrame()` gives its callbacks | The primary display's vsyncs, which Chrome's vsync thread waits for with `WaitForVBlank()`, and its refresh rate, as `QueryDisplayConfig()` gives it, from which Chrome works out the period in whole microseconds. Chrome begins a frame at a vsync for a visible page that asks for one | Times a period apart, such as 16.6 and 16.7 milliseconds at 60 Hz, [as runtime.md says](runtime.md#animation-frames) | `ui/gl/vsync_provider_win.cc`, `ui/gl/vsync_thread_win.cc`, `components/viz/service/frame_sinks/external_begin_frame_source_win.cc` |
| `navigator.maxTouchPoints` | Whether a touch screen is ready, `SM_DIGITIZER`, and how many touch points it takes, `SM_MAXIMUMTOUCHES` | `0` without a touch screen | `ui/base/pointer/pointer_device_win.cc` |
| `navigator.mediaDevices.enumerateDevices()` | The microphones, cameras and devices that play sound that Windows has, which Chrome's browser lists to a page that may not capture as one entry of each kind it has, with no ID, group or label | One `audioinput`, `videoinput` and `audiooutput` for each kind the computer has, in that order | `content/browser/renderer_host/media/media_devices_manager.cc` |
| `navigator.getBattery()` | Whether Windows reports a battery, its charge and the time left | A desktop's: charging, at 1, with no time to charge and none to run down | `services/device/battery/battery_status_manager_win.cc` |
| `navigator.cpuPerformance` | The CPU's model and its logical processors, which give a tier from 1 to 4 | The tier of the processors, for an AMD or Intel CPU of none of the models that Chrome singles out | `content/browser/cpu_performance/cpu_performance.cc` |
| `navigator.keyboard.getLayoutMap()` | The keyboard layout that Windows has on | The US layout, which Windows sets up for the locale `en-US` of every Persona | `ui/events/keycodes/dom/dom_keyboard_layout_map_win.cc` |
| `screen.availLeft`, `screen.availTop`, `screen.availWidth`, `screen.availHeight` | The primary display's work area, which leaves out the taskbar, in pixels over the scale, enclosed | The display less a taskbar of 48 on Windows 11 and 40 on Windows 10, [as read](#the-taskbar-and-chromes-bars) | `ui/display/win/screen_win.cc` |
| `screenX`, `screenY`, `outerWidth`, `outerHeight` | Where the window is and how large, with Chrome's bars and borders | For a maximised window, the work area. For Chrome's first window on a new profile, [the place and size](#the-taskbar-and-chromes-bars) that `GetDefaultWindowBounds()` gives | `chrome/browser/ui/window_sizer/window_sizer.cc` |
| `forced-colors` and `prefers-contrast` in `matchMedia()`, and from Chrome 157 `prefers-color-scheme` | Whether a contrast theme is on, `SPI_GETHIGHCONTRAST`, and its Window and WindowText colours | `forced-colors: active` with any contrast theme. `prefers-contrast: more` at a contrast of at least 7:1 between the two colours, `less` at 2.5:1 or less, `custom` between them, and `no-preference` with no theme. The colour scheme is `dark` for a Window colour whose lightness is below 33%, and `light` above 67% | `ui/native_theme/os_settings_provider_win.cc`, `ui/native_theme/os_settings_provider.cc` |
| `inverted-colors` in `matchMedia()` | Whether Windows' colour filter is on, and which filter it is, in the user's registry | Nothing in Chrome 155, 156 and 157: their runtime-enabled feature `InvertedColors` is experimental, so `inverted-colors` does not parse, and a query of it never matches, whatever the filter. A set that turns it on gives `inverted` for the filter that inverts colours, and `none` with no filter or any other, greyscale inverted too | `ui/native_theme/os_settings_provider_win.cc`, `third_party/blink/renderer/platform/runtime_enabled_features.json5` |

| `UNMASKED_VENDOR_WEBGL`, `UNMASKED_RENDERER_WEBGL`, `MAX_VERTEX_UNIFORM_VECTORS` and `MAX_SAMPLES` of WebGL | The GPU that Windows gives first, its vendor, its device ID and the name that its driver gives it, and the limits of its driver's Direct3D 11, on which ANGLE draws | [Values that follow the GPU](#the-gpu) | `libANGLE/Context.cpp`, `libANGLE/Display.cpp`, `libANGLE/renderer/d3d/d3d11/Renderer11.cpp` and `renderer11_utils.cpp` of `third_party/angle/src` |
| `powerEfficient` of `navigator.mediaCapabilities.decodingInfo()` | The formats that the driver's Direct3D 11 video decoder takes, less those that Chrome's list of driver bugs turns off | [Formats that follow the GPU](#the-gpu) | `media/gpu/windows/supported_profile_helpers.cc`, `gpu/config/gpu_driver_bug_list.json` |
| `sampleRate` and `baseLatency` of an `AudioContext`, and the `maxChannelCount` of its destination | The format in which Windows mixes sound for the default output device, and the period in which it does so | The sample rate and the channels of that format, and the period over the rate, such as 0.01 for 480 frames at 48000 hertz | `media/audio/win/core_audio_util_win.cc` (`GetPreferredAudioParametersInternal`) |

#### The time zone

So a page on Windows can only read a time zone that is the first of its region in the windowsZones table of the ICU that its Chrome builds with. [`src/mitto/time_zones.json`](../src/mitto/time_zones.json) lists them, 363 for Chromium 157.0.8103.39, by the names that a page reads, such as `Asia/Calcutta`, where other browsers give `Asia/Kolkata`. [The release routine](releasing.md#7-refresh-the-table-of-machines) writes it from the table of the ICU that the Engine Release's `DEPS` pins, which is under the Unicode License v3, and a Machine takes no other zone. `document.lastModified` alone goes by [Windows' own rules](runtime.md#windows-time-zones) of it.

A Machine's time zone is drawn to fit the locale of the Persona, which a page's `Intl` falls back to: every Persona's is `en-US`, and a draw gives it `America/New_York`. The owner chose both on 2026-11-12: the locale to choose the zone, over a zone drawn on its own or one that each caller has to give, and one zone for `en-US`, over the zones of the United States weighted by the US Census Bureau's estimates of their people. Sessions that leave through one address then claim one zone, as the computers of a household or an office do, where a draw for each Session would put one address in several zones, and the largest zone of the United States is where that is seen least. A later version may draw the zone by weight instead, and a saved Machine keeps the zone it has.

A server can compare the time zone with where the address its requests come from is, and the default matches that only by chance. So a caller whose requests leave through a proxy gives the zone of the proxy's exit with [`time_zone=`](api.md#machinedraw), such as `Machine.draw(time_zone="Europe/Berlin")`.

The locale stays the Persona's. [`accept_language=`](api.md#accept_language) changes what `Accept-Language` says, as a person's languages in Chrome's settings do, and not the language of Chrome itself, so a Page's `Intl` keeps falling back to `en-US`.

#### Contrast themes and colour filters

Windows 11 has four contrast themes, and Windows 10 four others, in theme files of the same names. Each turns on forced colours. Each has a contrast of at least 7:1 between its Window and WindowText colours, so it gives `prefers-contrast: more`. Read from `C:\Windows\Resources\Ease of Access Themes`, on Windows 11 26H2 on 2026-11-12 and on Windows 10 22H2 on 2026-12-17:

| A Machine's `contrast_theme` | Windows | In Settings | File | Window, WindowText | Colour scheme |
| --- | --- | --- | --- | --- | --- |
| `aquatic` | 11 | Aquatic | `hcblack.theme` | 32 32 32, 255 255 255 | `dark` |
| `desert` | 11 | Desert | `hcwhite.theme` | 255 250 239, 61 61 61 | `light` |
| `dusk` | 11 | Dusk | `hc1.theme` | 45 50 54, 255 255 255 | `dark` |
| `night-sky` | 11 | Night sky | `hc2.theme` | 0 0 0, 255 255 255 | `dark` |
| `high-contrast-1` | 10 | High Contrast #1 | `hc1.theme` | 0 0 0, 255 255 0 | `dark` |
| `high-contrast-2` | 10 | High Contrast #2 | `hc2.theme` | 0 0 0, 0 255 0 | `dark` |
| `high-contrast-black` | 10 | High Contrast Black | `hcblack.theme` | 0 0 0, 255 255 255 | `dark` |
| `high-contrast-white` | 10 | High Contrast White | `hcwhite.theme` | 255 255 255, 0 0 0 | `light` |

With a theme on, Chrome takes the [system colours](runtime.md#the-cascade) of CSS from eight of its colours. From the same files, both read on 2026-12-17:

| `contrast_theme` | ButtonFace | ButtonText | GrayText | Hilight | HilightText | HotTrackingColor |
| --- | --- | --- | --- | --- | --- | --- |
| `aquatic` | 32 32 32 | 255 255 255 | 166 166 166 | 142 227 240 | 38 59 80 | 117 233 252 |
| `desert` | 255 250 239 | 32 32 32 | 103 103 103 | 144 57 9 | 255 245 227 | 28 94 117 |
| `dusk` | 45 50 54 | 182 246 240 | 166 166 166 | 161 191 222 | 33 45 59 | 112 235 222 |
| `night-sky` | 0 0 0 | 255 238 50 | 166 166 166 | 214 180 253 | 43 43 43 | 128 128 255 |
| `high-contrast-1` | 0 0 0 | 255 255 255 | 0 255 0 | 0 128 0 | 255 255 255 | 128 128 255 |
| `high-contrast-2` | 0 0 0 | 255 255 255 | 192 192 192 | 0 0 255 | 255 255 255 | 128 128 255 |
| `high-contrast-black` | 0 0 0 | 255 255 255 | 63 242 63 | 26 235 255 | 0 0 0 | 255 255 0 |
| `high-contrast-white` | 255 255 255 | 0 0 0 | 96 0 0 | 55 0 110 | 255 255 255 | 0 0 159 |

With none, `GetSysColor()` gives the same eight as 240 240 240, 0 0 0, 109 109 109, 0 120 212, 255 255 255 and 0 102 204, with a Window of 255 255 255 and a WindowText of 0 0 0. Windows 10's Hilight is 0 120 215, and its other seven are the same.

Windows 11 still calls the files by Windows 10's names, so each name in Settings goes with the file of its colours. The colour scheme is the one that Chrome 157 takes from the theme. Chrome 155 and 156 keep the colour scheme of the app mode under a contrast theme, so a Machine holds only the scheme that the theme gives, which an app mode of that scheme gives them too, and each of the three Chrome Releases can send it.

Of Windows' colour filters, Chrome reads only the one that inverts colours, and no page of Chrome 155 to 157 can read even that, [as above](#what-a-page-reads-beside-the-hints). A Machine holds the filter all the same, since it is what Windows has. A user can also change a theme's colours, which gives `custom` or `less`, and a Machine holds no such theme.

#### The GPU

A Machine holds its GPU by three values, the vendor, the PCI device ID and the name that the driver gives, and [`src/mitto/_gpu.py`](../src/mitto/_gpu.py) works out from them what a page reads:

| A page reads | What it is |
| --- | --- |
| `UNMASKED_VENDOR_WEBGL` | `Google Inc. (Intel)`, `Google Inc. (AMD)` or `Google Inc. (NVIDIA)` |
| `UNMASKED_RENDERER_WEBGL` | ANGLE's three parts, such as `ANGLE (Intel, Intel(R) UHD Graphics 630 (0x00003E92) Direct3D11 vs_5_0 ps_5_0, D3D11)`: the vendor, the driver's name with the device ID, and Direct3D 11, each without the commas it has |
| `MAX_VERTEX_UNIFORM_VECTORS` | `4096`, and `4095` on NVIDIA, where ANGLE keeps the first from shaders |
| `MAX_SAMPLES` | `16` on Intel's Skylake, Gemini Lake, Kaby Lake, Coffee Lake, Comet Lake and Ice Lake, and `8` on every other GPU. Each format that WebGL draws into takes as many |

Everything else that WebGL gives is the same for each GPU of the table. The GPU also decides which video formats Chrome decodes with it:

| GPUs | H.264 | HEVC Main | HEVC Main 10 | HEVC range extensions | VP9 profile 0 | VP9 profile 2 | AV1 Main |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Intel's Ivy Bridge, 0x0166 | | | | | | | |
| Intel's other Ivy Bridge, and Haswell | Yes | | | | | | |
| Intel's Skylake, AMD's RX 580 | Yes | Yes | Yes | | | | |
| Intel's Gemini Lake, Kaby Lake, Coffee Lake and Comet Lake, AMD's Picasso, Renoir and Cezanne, NVIDIA's GT 1030 and GTX 1050 Ti | Yes | Yes | Yes | | Yes | Yes | |
| Intel's Ice Lake, NVIDIA's GTX 1650, GTX 1660 SUPER and RTX 2060 | Yes | Yes | Yes | Yes | Yes | Yes | |
| Intel's Tiger Lake and later, NVIDIA's RTX 30, 40 and 50 | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| AMD's Rembrandt, Raphael, Phoenix, RX 6600, RX 7600 and RX 9070 XT | Yes | Yes | Yes | | Yes | Yes | Yes |
| NVIDIA's GT 710 | Yes | Yes | | | | | |
| NVIDIA's GTX 1060 | Yes | Yes | Yes | | Yes | | |

Chrome's list of driver bugs takes away what some drivers offer: it uses no decoder on the 0x0166 at all, no HEVC on Haswell and no VP9 on Skylake.

A page reads the HEVC columns in [the types of media that it asks for](runtime.md#media-types), as Chrome decodes HEVC on the GPU alone, every column in the `powerEfficient` of `decodingInfo()`, and those of H.264 and HEVC in what `RTCRtpReceiver.getCapabilities()` lists.

Chrome also asks the driver for the largest frame of each format. A Machine does not hold it. A Page works it out from the vendor and the formats, in [`platform_decoders.cc`](../native/media/platform_decoders.cc), as width by height and the other way round:

| GPUs | HEVC, VP9 and AV1 |
| --- | --- |
| Intel's with AV1, so Tiger Lake and later | 16384 by 16384 |
| Intel's others | 8192 by 8192, and 4096 by 4096 for HEVC Main 10 on Skylake |
| NVIDIA's with HEVC Main 10 | 8192 by 8192 |
| NVIDIA's GT 710 | 1920 by 1080 |
| AMD's with VP9 | 8192 by 4352 |
| AMD's RX 580 | 4096 by 4096 |

For H.264 it is 4096 by 4096 on each of them. Two kinds of GPU are larger or smaller than this: NVIDIA's RTX 50 series takes H.264 up to 8192 by 8192, and AMD's Picasso the others up to 4096 by 4096 alone. Their vendor and formats do not tell them from others.

A caller can claim any other GPU of the three vendors by giving all three values. mitto then cannot know its samples or its formats, so a page reads 8 samples, as on most GPUs, and H.264 alone.

Where the values come from, all read on 2027-01-01:

- **The strings and the uniform vectors** are ANGLE's, in Chromium's source.
- **The device IDs** are those of the [PCI ID Repository](https://pci-ids.ucw.cz/), 2027.01.01.
- **The drivers' names** were checked against the renderers that real browsers sent to [Web3D Survey](https://web3dsurvey.com/webgl2). Four of them differ from the GPU's name in shops: 0x0152 is `Intel(R) HD Graphics`, 0x0A16 `Intel(R) HD Graphics Family`, 0x15D8 `AMD Radeon(TM) Vega 8 Graphics` and 0x67DF `Radeon RX 580 Series`. The site states no licence, and no table of it was taken over.
- **The samples** were checked against the reports of [D3d12infoDB](https://d3d12infodb.boolka.dev/), which hold what drivers said of each format. That site states no licence either, and no table of it was taken over. They are Direct3D 12's answers, and ANGLE asks Direct3D 11. Of the 12 device IDs with 16 samples, 0x1912, 0x5912 and 0x5917 have reports of their own, and the other nine take the value of a GPU of the same generation. 0x3185 is the least certain. The driver decides as well: Intel's drivers of version 31 gave its later GPUs 16 samples too, and those of version 32 give them 8, which is what they have here.
- **The video formats** are those of the tables that [Intel](https://github.com/intel/media-driver), [AMD](https://github.com/GPUOpen-LibrariesAndSDKs/AMF/wiki/GPU%20and%20APU%20HW%20Features%20and%20Support) and [NVIDIA](https://developer.nvidia.com/video-encode-and-decode-gpu-support-matrix-new) publish. Intel's is of its driver for Linux, and Chrome asks the one for Windows. So where a maker's table has no row, has two that differ, or speaks of Linux alone, the row rests on what Windows' drivers said to [DXVA Checker](https://bluesky-soft.com/en/dxvac/deviceInfo/decoder/): Ivy Bridge, Haswell, HEVC Main 10 on Skylake, VP9 profile 2 on Gemini Lake, the GT 710, VP9 profile 2 on the GTX 1050 Ti, the RX 580, Picasso and Renoir. The RTX 5070 takes the formats of the 5070 Ti.

The largest frames were read on 2027-01-02:

- **Chromium's tests** come first, as they asked Windows' drivers. [The change that lists the sizes](https://chromium-review.googlesource.com/c/chromium/src/+/6312674) names an RX 580 with 4096 by 4096, an RX 6600 and an integrated Radeon with 8192 by 4352, and Intel's UHD 750, DG1 and A380 with 16384 by 16384. [A later one](https://chromium-review.googlesource.com/c/chromium/src/+/6561941) is for old GPUs of NVIDIA that stop at 1920 by 1080.
- **Intel's** [table](https://github.com/intel/media-driver/blob/master/docs/media_features.md) has those of Skylake to Ice Lake and of H.264. It gives Tiger Lake to Raptor Lake 8192 by 8192 on Linux, where Chromium's tests and [Intel's guide](https://www.intel.com/content/www/us/en/docs/onevpl/developer-reference-media-intel-hardware/1-1/details.html) have 16384.
- **NVIDIA's** are in [its guide to the decoder](https://docs.nvidia.com/video-technologies/video-codec-sdk/13.0/nvdec-video-decoder-api-prog-guide/index.html).
- **AMD's** wiki says 4K and 8K. The exact sizes, and those of Picasso, Renoir and Cezanne, are in the lists of Linux's driver, [`soc15.c`](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/soc15.c) and its neighbours.
- **DXVA Checker** has HEVC on the GT 710 and HEVC Main 10 on Skylake.
- **What `chrome://gpu` said on Windows**, in reports of bugs, agrees: 16384 by 16384 on [a Tiger Lake](https://github.com/Scirra/Construct-bugs/issues/8626), 8192 by 8192 on [a UHD Graphics 620](https://github.com/brave/brave-browser/issues/63072) and [an RTX 3080](https://github.com/brave/brave-browser/issues/31528), 8192 by 4320, which Chromium's list had before 4352, on [a Radeon 780M](https://github.com/webgpu/webgpu-samples/issues/339), and 4096 by 4096 for H.264 on all four.

### The noise on `rtt` and `downlink`

Before it caps and rounds, Chrome multiplies the estimate by `0.9 + ((hash + salt) mod 21) × 0.01`, one of 21 values from 0.90 to 1.10, where the hash is of the host of the request's URL. It does this in two places, which give a host two different numbers:

| | A navigation, on each hop | A script, image or fetch |
| --- | --- | --- |
| Where | The browser, in `content/browser/client_hints/client_hints.cc` | The renderer of the page, in `third_party/blink/renderer/platform/network/network_state_notifier.cc` |
| The hash of the host | libc++'s `std::hash<std::string>`, cut to 32 bits | Blink's hash of a string, `StringImpl::GetHash()`, which has 24 bits |
| The salt | 1 to 21, drawn once in each run of the browser | 1 to 20, drawn once in each renderer process |

So one host gets one value for its navigations and often another for the subresources of its pages, and both change when Chrome starts again.

A Session does the same, in `native/network_quality.cc`, which ports `GetRandomMultiplier`, `RoundRtt` and `RoundKbpsToMbps` of the browser and `GetRandomMultiplier`, `RoundRtt` and `RoundMbps` of the renderer with their names:

| | A navigation | A script, image or fetch |
| --- | --- | --- |
| When | At its start, on each hop for the host of that hop, and on a restart for `Critical-CH` or for the frame in ALPS for the host it goes to | At its start, for the host it starts at. A redirect keeps them, as Blink does, or takes them away at another origin |
| The hash | libc++'s own `std::hash`, which the native core is built with as Chrome is, with the same ABI version on every platform | Blink's rapidhash of a string, in `native/string_hasher.cc`, which the order of [a subresource's lines](parity.md#the-order-of-a-subresources-lines) also takes |
| The salt | One for the Session, from 1 to 21 | One for each site of a page, from 1 to 20, which stands for its renderer process |

A Session draws the salts each time it opens: from the seed of its Machine if it has one, so that the same Machine sends the same values again, and at random otherwise. The browser's salt reaches the native core as a Session setting, with the estimate. A renderer's comes from a key that the Session draws beside it, and from the site of the page, so that a page of a new site gets a salt of its own without the native core holding any. The hop after a restart for `Critical-CH` keeps the restart's values for the hints that its own origin did not ask for, [as it keeps those hints](parity.md#starting-over), and has its own for the rest. A value that a caller gives in `headers` goes as given, on each hop.

`tests/test_client_hints.py` checks each of these against a port of the same code in Python, `tests/network_noise.py`, on hosts of each length that the two hashes read in a way of their own, and with the cases of `content/browser/client_hints/client_hints_unittest.cc`. The native core calls the libc++ that Chrome builds with, so the port in Python of its CityHash64 is checked there too, and `tests/test_network_noise.py` checks the rapidhash there against the values that Blink's own tests pin.

What the estimator has measured depends on the network. It keeps an estimate for each network it has seen, in the profile. On a network it has not seen, it starts from typical values for the kind of connection until requests have been measured: 90 ms and 1456 kbps on Ethernet, 116 ms and 2658 kbps on Wi-Fi, and 115 ms and 1961 kbps when it cannot tell, in `net/nqe/network_quality_estimator_params.cc`. A field trial can change them. So a new Chrome on Wi-Fi sends `rtt` of `100` or `150`, `downlink` from `2.4` to `2.9` and `ect` of `4g`, until it has measured more. A Persona's `downlink` of `10` takes an estimate of at least 9.1 to 11.1 Mbps, by the noise for the host.

### Which Windows

Chrome 155, 156 and 157 run on Windows 10 and 11. Anything older counts as obsolete, in `chrome/browser/obsolete_system/obsolete_system_win.cc`. So `sec-ch-ua-platform-version` can be any value of Windows 10 or 11. It names the contract, and not the build, so one value stands for several versions of Windows:

| Windows | Build | `sec-ch-ua-platform-version` | From |
| --- | --- | --- | --- |
| 10, 1507 to 1803 | 10240 to 17134 | `"1.0.0"` to `"6.0.0"` | Chrome's own table |
| 10, 1809 | 17763 | `"7.0.0"` | Microsoft |
| 10, 1903 and 1909 | 18362, 18363 | `"8.0.0"` | Microsoft |
| 10, 2004 to 21H2 | 19041 to 19044 | `"10.0.0"` | Microsoft |
| 10, 22H2 | 19045 | `"10.0.0"` | Read from the registry, on 2026-12-17 |
| 11, 21H2 | 22000 | `"14.0.0"` | Microsoft's SDK for that build |
| 11, 22H2 | 22621 | `"15.0.0"` | Microsoft |
| 11, 23H2 | 22631 | `"15.0.0"` | Not confirmed. Microsoft gives it 22H2's SDK |
| 11, 24H2 | 26100 | `"19.0.0"` | Microsoft |
| 11, 25H2 | 26200 | `"19.0.0"` | Not confirmed. It is 24H2's build with an enablement package |
| 11, 26H2 | 26300 | `"19.0.0"` | Read from the registry, on 2026-11-08 |
| 11, 26H1 | 28000 | Not known | Its SDK adds contract 20 as experimental only. It only comes on new devices, not as an update |

Microsoft's sources are its page on [detecting Windows 11 through client hints](https://learn.microsoft.com/en-us/microsoft-edge/web-platform/how-to-detect-win11), which stops at 21H2 for Windows 10 and gives Windows 11 as "13 and above", the contract versions of each SDK in [its API catalog](https://apisof.net/), the pages of APIs that came with 24H2 such as [`UserAgeRange`](https://learn.microsoft.com/en-us/uwp/api/windows.system.useragerange), and [its release information](https://learn.microsoft.com/en-us/windows/release-health/windows11-release-information) for builds and dates, all read on 2026-11-08. Reading the registry on each version would confirm the rest. The Windows that recorded the Baselines says `"19.0.0"`, as [Windows 11 24H2 does](#what-they-say), and the normal form hides it.

### What goes together

- **The display, its scale, the work area and the window.** The work area is the display less the taskbar, which follows the Windows, a maximised window is the work area, and Chrome's first window takes its place and size from the work area. A viewport is at most as wide as the display in device-independent pixels, which is its pixels over the scale, and a window that fills the display is exactly that wide. Its height is at most the work area over the scale, less Chrome's bars. The taskbar and Chrome's bars keep their size in device-independent pixels at any scale, give or take a pixel of rounding ([as read](#the-taskbar-and-chromes-bars)), so a scale and a viewport have to be drawn with a display, and not apart from it. For example, a 1920 by 1080 display at 125% is 1536 by 864, and a window that fills it is 1536 wide.
- **The Windows version and the viewport's height.** Windows 10 and Windows 11 have taskbars of different heights, 40 and 48, so a window that fills the display has a height that follows the version. [The heights below](#the-taskbar-and-chromes-bars) say how each was found.
- **The round trip, `ect` and `downlink`.** `ect` follows the round trip with no noise, so `4g` goes with an `rtt` of at most 300, and `3g` with 250 to 1550. The throughput is an estimate of its own, which `ect` does not read.
- **The Windows version and the Chrome Release.** Every Windows 10 and 11 runs every Chrome Release in the Supported Window, so the Persona does not limit the platform version. How common each version is does.
- **A contrast theme, the Windows and the colour scheme.** Each contrast theme is of one Windows, and from Chrome 157 it decides the colour scheme, [as above](#contrast-themes-and-colour-filters).
- **The time zone and the locale.** The locale is the Persona's, and the time zone is drawn for it, [as above](#the-time-zone).
- **The GPU, the processors, the memory, the display and its refresh rate.** Most GPUs of the table are part of a processor, so they go with the numbers of threads of the processors that have them, and a card goes with a computer that someone would put it into. So each GPU has a range of processors, of memory, of the display's width and of its refresh rate, and a Machine has one whose ranges hold its values. The processors' ranges are those of the makers' pages, but for Meteor Lake's, 16 to 22, whose processors have 18 and 22 threads, numbers that [the table](#the-table) does not have. The other ranges are mitto's judgement, such as at least 16 GiB with an RTX 4070, as no public statistics join them. A Machine that no range holds, such as one with 4 processors, 2 GiB and 144 Hz, has the UHD Graphics 770: about 3 in 1,000.
- **The GPU and the Windows version.** Microsoft's lists of the processors for Windows 11 ([Intel's](https://learn.microsoft.com/en-us/windows-hardware/design/minimum/supported/windows-11-supported-intel-processors), [AMD's](https://learn.microsoft.com/en-us/windows-hardware/design/minimum/supported/windows-11-supported-amd-processors)) have Intel's Core i3 to i9 from the 8th generation on, so ten of the table's GPUs are of processors that Windows 11 does not support: Ivy Bridge, Haswell, Skylake and the Kaby Lake of the 7th generation. They go with Windows 10. Windows 11 can be put on such a computer all the same, so a few Machines have that pair: 5.7%, [as below](#how-common-each-one-is). The oldest of AMD's in the table, 0x15D8, is of processors that AMD's list has, and a card can be in any computer. The newest GPUs are drawn with Windows 10 too, which is rare but possible: [Intel's driver](https://www.intel.com/content/www/us/en/download/785597/intel-arc-graphics-windows.html) for Meteor Lake and Arrow Lake names Windows 10 22H2.
- **On their own.** The memory, the processors, the touch points, the refresh rate, the colour scheme, reduced motion, reduced transparency and the colour filter are each apart from the rest. The memory and the processors go loosely with the kind of machine, with each other and with the display, a touch screen with a laptop's display, and a high refresh rate with a display for games, but no public statistics join them, and only the GPU is drawn to fit them. The settings are a user's own.
- **The zoom.** Chrome keeps a zoom for each host, and a default. It multiplies `dpr` and divides the viewport, as the page would. A machine at 100% is the common case, and a zoom for each host would be a setting of its own.

#### The taskbar and Chrome's bars

A window that fills the display is as wide as the work area, and its page area is the work area's height less Chrome's bars. Chrome's first window on a new profile, with no size saved, sits 10 from the work area's top left corner and is as high as the work area less 20. It is as wide as half the work area less 15 when the primary display is 16:10 or wider and the work area is wider than 1600, and otherwise as wide as the work area less 20, at most 1050. On a display in portrait, a window that would be higher than wide is three quarters of its width high instead (`chrome/browser/ui/window_sizer/window_sizer.cc`, `GetDefaultWindowBounds`, with `kWindowTilePixels` and `kWindowMaxDefaultWidth` in `window_sizer_aura.cc`). So a 1920 by 1080 display at 125%, with a work area 1536 wide, gets a first window 1050 wide. Its page area is the window less the bars and the window's border. Each value here is in device-independent pixels, as `screen` and a page's sizes have them:

| Windows | Scale | Taskbar | Bars, maximised | Bars and top border, first window | Side borders, first window | How |
| --- | --- | --- | --- | --- | --- | --- |
| 11 | 100% | 48 | 87 | 95 | 16 | Read |
| 11 | 125% | 48 | 86 | 95 | 14 | Read |
| 11 | 150% | 48 | 87 | 94 | 15 | Read |
| 11 | 200% | 48 | 87 | 93 | 13 | Read |
| 10 | 100% | 40 | 87 | 95 | 16 | Read |
| 10 | 125% and up | Not read | Taken from Windows 11 | Taken from Windows 11 | Taken from Windows 11 | The same code draws Chrome's bars on both. Not confirmed |

The taskbar is `screen.height - screen.availHeight`, the bars are `outerHeight - innerHeight`, and the side borders are `outerWidth - innerWidth`. A maximised window has no border. So a window that fills a 1920 by 1080 display on Windows 11 at 100% has a viewport of 1920 by 945, which is what [the Persona claims](#what-they-say) today.

A Machine holds the work area and the window as these give them: a maximised window at the work area's place and of its size, and Chrome's first window 10 from its top left corner with the size of `GetDefaultWindowBounds()`. The sizes were read. The places come from the source, and a reading of `screenX` and `screenY` would confirm them.

How each was read, on 2026-11-08, and on Windows 10 22H2 on 2026-12-17:

- **Windows 11.** Chrome 157.0.8103.39 on Windows 11 26H2, build 26300, with the taskbar as Windows sets it up, at the bottom and not hidden. At each scale, a new profile read its first window, then the same window maximised. The same profile, restarted once its variations seed had arrived, gave the same bars when maximised, so the field trials of that seed change none of them. A restarted Chrome restores the window it had, which at 125% came back a pixel or two off the first window's size, so only a first start gives the first window's values.
- **Windows 11 24H2.** A hosted `windows-2025` runner, whose Windows Server 2025 is build 26100, with Chrome 156.0.8078.80, at 100% only. It gave the same as 26H2.
- **Windows 10 22H2.** Chrome 157.0.8103.39 on build 19045, with the taskbar as Windows sets it up, at 100% only: a new profile's first window, and a maximised one. Chrome drew the same bars and borders there as on Windows 11. A hosted `windows-2022` runner, whose Windows Server 2022 has the taskbar of Windows 10, had given the same with Chrome 156.0.8078.80.

The readings of Windows 11 26H2 and Windows 10 22H2 had work areas wider than 1600, so their first windows were half as wide. The runners' work areas were 1024 wide, and their first windows 1004, the other case.

Chromium 157's source gives the bars of a maximised window as 87, at any scale: a tab strip of 41, which is a tab of 34, 1 of overlap with the toolbar and 6 of padding (`chrome/browser/ui/layout_constants.cc`, `kTabHeight`, `kTabStripPadding`), and a toolbar of 46, which is a button of 34 with a margin of 6 above and below (`kToolbarButtonHeight`, `TOOLBAR_INTERIOR_MARGIN`). With the tab strip shown, Chrome draws its own title bar on Windows 10 and 11 alike, and a maximised window has no top border (`chrome/browser/ui/views/frame/browser_frame_view_win.cc`, `FrameTopBorderThickness`, `TopAreaHeight`). The readings agree, except that at 125% the page area came out a pixel higher, from rounding to whole pixels. The first window's size came out up to 2 larger than `GetDefaultWindowBounds` gives at 125% and 150%, for the same reason. What the source cannot give is the taskbar, which is Windows', and the border of a window that is not maximised, which comes from Windows' system metrics in pixels, such as `SM_CXSIZEFRAME`, so it changes with the scale. A field trial such as `IsToolbarGlowUpEnabled` could still change the bars for some users.

### How common each one is

These are the public statistics found on 2026-11-08, with the latest period each had then. None of them splits by browser and Windows together, and none measures what Chrome sends, so each weight is a step away from it.

| What | Source and period | What it says |
| --- | --- | --- |
| Windows 10 against 11 | [StatCounter](https://gs.statcounter.com/windows-version-market-share/desktop/worldwide), desktop, worldwide, October 2026 | Windows 11 74.2%, Windows 10 25.2%, older 0.6%. It moves by several points from month to month |
| | [Steam's survey](https://store.steampowered.com/hwsurvey/?platform=pc), Windows, October 2026 | Windows 11 77.4%, Windows 10 22.5% |
| | [Firefox Public Data Report](https://data.firefox.com/dashboard/hardware), week of 2026-10-26 | Of Windows, about 61% Windows 11, 34% Windows 10 and 5% Windows 7 |
| Each version of Windows 11 | None | No public source splits Windows 11 by version. AdDuplex, which did, closed in 2023 |
| The size of the display, in CSS pixels | StatCounter, [desktop screen resolution](https://gs.statcounter.com/screen-resolution-stats/desktop/worldwide), October 2026, all desktop systems | 1920×1080 27.8%, 1536×864 9.2%, 800×600 8.7%, 1366×768 7.5%, 1280×720 4.5%, 2560×1440 3.8%, and a long tail. It reads `screen.width` and `screen.height`, so a 1920×1080 display at 125% counts as 1536×864. macOS is in it, and 800×600 looks like machines that are not people's |
| The size of the display, in pixels | Steam, Windows, October 2026 | 1920×1080 51.9%, 2560×1440 22.5%, 2560×1600 5.8%, 3840×2160 5.1%, 3440×1440 3.2%, 1920×1200 3.0%, 1366×768 2.3%. Machines for games |
| | Firefox, week of 2026-10-26, all desktop systems | 1920×1080 51.2%, 1366×768 13.5%, 1920×1200 5.1%, 2560×1440 4.4%, 1600×900 4.0%, 2880×1800 2.2%, 3840×2160 2.1% |
| The scale | None | No public source gives it. StatCounter's sizes in CSS pixels beside the others' in pixels are the only way to see it: 1536×864 is 1920×1080 at 125%, and 1280×720 can be 1920×1080 at 150% |
| The memory | Firefox, week of 2026-10-26, all desktop systems | In Chrome's values, worked out here from Firefox's rounded sizes: `2` 3.2%, `4` 12.4%, `8` 34.5%, `16` 33.2%, `32` 12.3%, and 4.4% that Firefox does not name |
| | Steam, Windows, October 2026 | 16 GB 41.3%, 32 GB 38.2%, 8 GB 7.0%. Machines for games |
| Dark mode | [Chrome Platform Status](https://chromestatus.com/metrics/feature/timeline/popularity/3581), `PreferredColorSchemeDarkSetting`, early November 2026 | About 40% of page loads, on every platform with Android, which is not Windows alone |
| Reduced motion and transparency | None | Only how many pages ask for them, not how many users turn them on |
| The round trip and throughput | [Chrome UX Report](https://developer.chrome.com/docs/crux/bigquery) | A round trip in three bins for each origin, country and kind of device, in BigQuery. A table for all desktops would have to be worked out from it there. Not fetched |
| The processors | Firefox, week of 2026-10-26, all desktop systems | Physical cores: 4 29.9%, 2 23.9%, 6 15.1%, 8 12.2%, 10 7.6%, 12 3.8%, 14 2.5%, 16 2.0%, and 2.9% that Firefox does not name. A page reads logical processors, which Firefox does not count |
| The time zone | None for desktop users | The US Census Bureau's estimates give the people of each state, in the public domain, and so of each zone of the United States |
| Touch screens, contrast themes and colour filters | None | Only how many pages ask for `pointer: coarse`, `forced-colors` or `inverted-colors`, not how many users have them |
| The GPU | Firefox, week of 2026-12-14, all desktop systems | Intel 63.6%, AMD 14.2%, NVIDIA 12.8%, Apple 4.8%, and 4.6% of others. It names 18 families, 16 of Intel's and 2 of AMD's, from Coffee Lake with 11.1% down to Gemini Lake with 1.1%. It names no family with a share below about 1%, and so none of NVIDIA's |
| The systems of the same computers | Firefox, week of 2026-12-14 | Windows 11 52.1%, Windows 10 28.5%, Windows 7 3.8%, macOS 7.6%, Linux 7.2%, and 0.9% of others. So Windows 10 is on 35.4% of those with Windows 10 or 11, where StatCounter has 25.4% |
| GPUs of processors that Windows 11 does not support, on Windows 11 | None | No public source counts them |
| The sound output | None | No public source counts sample rates, periods or channels |
| The refresh rate | Mozilla's [GLAM](https://glam.telemetry.mozilla.org/), Firefox's metric `gfx.target_frame_rate`, release channel, Windows, Firefox 159, read on 2026-11-13 | The rate that Firefox draws at, which follows the primary display on Windows, the highest of each client: 60 Hz 82.9%, 144 Hz 4.3%, 155 to 183 Hz 3.1%, 120 Hz 2.6%, 75 Hz 1.9%, 30 Hz 1.4%, 240 Hz 1.4%, 100 Hz 1.0%, 50 Hz 0.5%, and about 1% at other rates. Firefox 157 and 158 give the same. 30 Hz looks like remote desktops and virtual machines. The data carries no licence |
| | Steam, StatCounter, the Firefox Public Data Report | None of them counts the refresh rate. Market research counts the monitors sold at high rates, not the displays in use |

Firefox rounds the memory to whole GB, so for Chrome's values 3 GB counts as `2`, 6 GB as `4`, 7 and 12 GB as `8`, 14, 15 and 24 GB as `16`, and 31 and 64 GB as `32`. 6 and 12 GB sit on Chrome's ties, so a few of them would go up instead.

Firefox counts physical cores, and a page reads logical processors, so the owner set a rule on 2026-11-12: two for each core, as Intel's Hyper-Threading and AMD's simultaneous multithreading give, but 16 for 10 cores and 20 for 14, as Intel's processors with cores of two kinds mostly have, whose efficient cores run one thread each. So the processors are `4`, `8`, `12`, `16`, `20`, `24` and `32`. Some processors run one thread on each core, such as Intel's Celerons, and those machines would give fewer.

Where a public source has nothing, a Machine can still take what most users have: Windows ships with animations and transparency on, so `no-preference` for both is what most real machines say, and a value that most users share puts no Session on a point of its own. The owner took the same for the taskbar, at the bottom as Windows sets it up and as Windows 11 keeps it, for no touch screen, no contrast theme and no colour filter, on 2026-11-12. A touch screen also gives a page `ontouchstart`, `TouchEvent` and `pointer: coarse`, which the Runtime does not have yet.

Only GLAM counts the refresh rate, and its data carries no licence, so the table takes the owner's weights for it, chosen on 2026-11-13 in the shape of GLAM's shares, with GLAM as the check: 60 Hz in 84% of draws, 144 Hz in 5%, 120 and 165 Hz in 3% each, 75 and 240 Hz in 2% each and 100 Hz in 1%, without the 30 and 50 Hz of remote desktops and virtual machines. Firefox's users on Windows lean to older machines and machines for work, so Chrome's likely have high rates more often than GLAM finds. A Machine takes a whole number of hertz from 24, the lowest rate of displays for films, to 1000. Chrome caps no idle period between frames, which lasts until the next vsync, and the 41.7 milliseconds of 24 Hz keep it within the 50 that a page expects of an idle period.

The GPU takes Firefox's shares of the three vendors, without Apple's, which no Windows computer has, and without the others: Intel 70.2%, AMD 15.6% and NVIDIA 14.2%. Within a vendor, a family that Firefox names has its share, and the rest goes to the families that it does not name by weights that the owner chose on 2027-01-01. For AMD, 67% of the rest is in processors, a third each for Rembrandt, Raphael and Phoenix, and 33% are cards: 8.25% RX 580, 11.55% RX 6600, and 6.6% each RX 7600 and RX 9070 XT. For NVIDIA, 16 cards from the GT 710 to the RTX 5070 have from 3% to 11% each, the RTX 3060 the most. All of Intel's families have names, and what is left goes to them by their shares. Sandy Bridge, with 1.5%, is left out: its Direct3D 11 has feature level 10.1 alone, with which WebGL has other limits.

Firefox counts more of Windows 10 than the table has, and the GPUs of processors that Windows 11 does not support are mostly in those computers, so their shares are too large for the table: 20.3% in all. The script works out what they are with the table's own part of Windows 10, 15.4%, and gives the rest to Intel's other GPUs by their shares. For that it has to know how many of these GPUs are on Windows 11, and no public source says so. **That it is one in ten is the owner's assumption**, of 2027-01-01. With two in ten, the GPUs would have 16.3%. Firefox's shares also count computers with macOS, Linux and Windows 7, which the correction leaves in.

Each of these GPUs has a row for Windows 10, and one for Windows 11 with 2% of that row's weight, which the owner chose on the same day. Only 12% of Machines have Windows 10 and the few processors and the display that such a GPU goes with, so these GPUs cannot have their 15.4% with Windows 10 alone. With 2%, 5.7% of Machines have Windows 11 and such a GPU, and 69% of the Machines with Windows 10 and at most 8 processors have one, near the 7 in 10 that Firefox's shares give for its own computers. A smaller weight would bring the first below 5.7%, and the second above what Firefox's shares give.

Firefox's shares move with the holidays: in the last weeks of December fewer computers at work are on, and NVIDIA's share is up to 1.3 points larger. So [the release routine](releasing.md#7-refresh-the-table-of-machines) takes the GPUs and the systems of their computers from one week, and none that starts from 20 December to 6 January.

The sound output is the same in every draw, 48000 hertz, 480 frames and 2 channels. These are usual on Windows, and a value that most users share puts no Session on a point of its own.

#### Licences

| Source | Licence | Can the repository ship a table made from it? |
| --- | --- | --- |
| StatCounter | [CC BY-SA 3.0](https://gs.statcounter.com/faq), with a link to them wherever the data is used | Yes, as a file of its own under CC BY-SA 3.0 with that credit. The code keeps Apache-2.0, and the wheel then declares both |
| Firefox Public Data Report | The site says its content is under a Creative Commons licence, which Mozilla's [licensing page](https://www.mozilla.org/en-US/foundation/licensing/website-content/) gives as CC BY-SA 3.0 or later. The data files carry none of their own | As for StatCounter, though only Mozilla can say for certain that the data is covered |
| Chrome UX Report | [CC BY 4.0](https://developer.chrome.com/docs/crux/methodology) | Yes, with credit |
| Chrome Platform Status | None found for its data | No |
| Steam's survey | None, and Valve's terms keep all rights | No. It can only check what the others say |
| Cloudflare Radar | [CC BY-NC 4.0](https://developers.cloudflare.com/radar/) | No, since Apache-2.0 allows commercial use |
| Mozilla's GLAM | None stated. Its documentation says access is public, and Mozilla's licensing page covers the text of its websites, not this data | No. It can only check the owner's weights |
| [PCI ID Repository](https://pci-ids.ucw.cz/), for the GPUs' device IDs | The GNU GPL, version 2 or later, or the 3-clause BSD licence | Yes, under the second, with the credit that the table and [`MACHINE_TABLE_NOTICE`](../MACHINE_TABLE_NOTICE) have |
| Web3D Survey and D3d12infoDB | None stated | No. They only check [the GPUs'](#the-gpu) names and samples, and no table of theirs is copied |
| DXVA Checker's page of decoders | Its table may not be copied | No. It only checks single [video formats](#the-gpu) |
| ICU's windowsZones table, from Unicode's CLDR, which [the time zones](#the-time-zone) come from | [Unicode License v3](https://www.unicode.org/license.txt), with its notice wherever the data goes | Yes, with [`TIME_ZONES_NOTICE`](../TIME_ZONES_NOTICE) beside it, so the wheel declares `Apache-2.0 AND CC-BY-SA-3.0 AND Unicode-3.0` |

This is a reading of their terms, not legal advice. A table under a share-alike licence beside Apache-2.0 code is a decision for the owner.

#### Keeping the table current

StatCounter has a month on the second of the next and revises it for 45 days, through a CSV link that its page uses but does not document. Firefox's report is weekly, at stable JSON addresses, its processor cores and GPUs too. The Chrome UX Report is monthly, in BigQuery, and needs a Google Cloud account. So [a step of the release routine](releasing.md#7-refresh-the-table-of-machines) fetches StatCounter's newest month that it no longer revises and Firefox's newest week, writes the table again and shows its diff for review. The same step writes [the time zones](#the-time-zone) again from the ICU of the Engine Release. Steam's survey has no API and is no source for the table. GLAM has a public API but no licence, so the step only compares the owner's weights of the refresh rate with GLAM's newest version of Firefox, by hand.

### The table

[`src/mitto/machine_table.json`](../src/mitto/machine_table.json) holds a group of weighted rows for each set of values that are drawn together. [`tools/release/machines.py`](../tools/release/machines.py) writes it from the statistics above, which [`tools/release/machine_statistics.json`](../tools/release/machine_statistics.json) holds with their sources and periods, and the owner's weights. [The release routine](releasing.md#7-refresh-the-table-of-machines) fetches the statistics again and writes both files. This writes the table from the statistics as they are, and fetches nothing:

```bash
uv run python -m tools.release machines --saved
```

| Group | Its rows | From |
| --- | --- | --- |
| `platform_version` | `"19.0.0"` for Windows 11 and `"10.0.0"` for Windows 10, each with which Windows it is | StatCounter's shares of Windows 11 and 10. Older Windows cannot run Chrome 155 to 157, so it counts for nothing |
| `display` | The display in pixels, its scale, its work area, which window it has, that window's place and size and its viewport, for each Windows | Firefox's sizes in pixels, each split between 100%, 125%, 150% and 200% by how common StatCounter finds the size that each scale gives in CSS pixels. A size in CSS pixels that more than one display gives, such as 1280×720 from 1920×1080 at 150% and from 2560×1440 at 200%, is shared out between them by Firefox's shares. A size in pixels that gives no size StatCounter names at any of them is at 100%. Then the owner's weights for the window: 70% maximised and 30% Chrome's first window on a new profile, whose state is `normal`, and the owner's taskbar, at the bottom. Each Windows has the same displays and windows at the same weights, and its own taskbar in the work area and the viewport |
| `memory` | 2, 4, 8, 16 and 32 GiB | Firefox's sizes in whole GB, each counted as what Chrome sends for that many GiB, as above |
| `network` | Chrome's starting values for Wi-Fi and for Ethernet | The owner's weights: 60% Wi-Fi and 40% Ethernet |
| `color_scheme` | `light` and `dark` | The owner's weights: 30% `dark` |
| `reduced_motion`, `reduced_transparency` | `no-preference` | The owner's: what Windows comes with |
| `contrast_theme`, `inverted_colors` | `none` | The owner's: what Windows comes with |
| `time_zone` | `America/New_York`, for the locale `en-US` | The owner's: [one zone for each locale](#the-time-zone) |
| `processors` | 4, 8, 12, 16, 20, 24 and 32 | Firefox's physical cores, as logical processors by [the owner's rule](#how-common-each-one-is) |
| `touch_points` | `0` | The owner's: no touch screen |
| `audio_input`, `video_input`, `audio_output` | `true` and `false`, each on its own | The owner's weights (2026-11-13): a microphone in 70%, a camera in 50% and something that plays sound always |
| `refresh_rate` | 60, 75, 100, 120, 144, 165 and 240 Hz | The owner's weights, in the shape of GLAM's shares, [as above](#how-common-each-one-is). After the groups before it, so that a seed draws their values as it did before the table had it |
| `audio_output_rate` | 48000 hertz with a period of 480 frames | [The usual values on Windows](#how-common-each-one-is) |
| `audio_output_channels` | `2` | As above |
| `gpu` | 53 GPUs of 37 families, each with its vendor, its device ID, its driver's name and, under `fits`, its ranges. Ten have a row for each Windows, the one of Windows 11 marked as `rare`, and one has a second row without ranges | Firefox's shares of vendors and families and [the owner's](#how-common-each-one-is), corrected for the table's part of Windows 10 and for the ranges. Last of the groups, as it fits what the others gave |

The weights of the GPUs are not their shares. Drawn by its share alone among those that fit, a GPU with narrow ranges, such as the GT 710 with displays of at most 1920 and 75 Hz, would come out too seldom. So [`tools/release/gpus.py`](../tools/release/gpus.py), which holds the GPUs, their ranges and the owner's shares, works out how often whole Machines get each GPU with the weights that it has, makes the weights of those drawn too seldom larger, and goes on until every GPU is drawn as often as its share says. It does this again each time the table is written, because the weights of the Windows versions, the processors, the memory, the display and the refresh rate all change the outcome. It stops with an error if a GPU goes with too few Machines for its share. A family's GPUs share its part evenly, before the correction for Windows 10.

The work area, the window and the viewport follow from the display, the scale, the window's state and the Windows, by [the taskbar and Chrome's bars](#the-taskbar-and-chromes-bars), which [`src/mitto/_window.py`](../src/mitto/_window.py) holds: a maximised window is the work area, with the work area less Chrome's bars for its viewport, and Chrome's first window on a new profile has the place and size that `GetDefaultWindowBounds()` gives it, and that size less its bars and borders for its viewport. Windows 10 at 125% and up takes the bars and borders of Windows 11 and its own taskbar of 40, as that table does. Windows offers more scales than the four read there, such as 175% and 250%, which wait for a reading of Chrome's bars, so a display's share goes to those four.

A source's "Other", StatCounter's 800×600 and its sizes that only another system gives, such as 1470×956 of a Mac, count for nothing, because no size in pixels from Firefox gives them at a scale Windows offers. The weights of each group are whole numbers out of 1,000,000, so that a draw needs no floating point, and a row whose weight rounds to nothing is left out. The table has one line for each row, so that a change of weight is one line of its diff. It holds its licence and the credit of each source, and [`MACHINE_TABLE_NOTICE`](../MACHINE_TABLE_NOTICE) goes with it in the wheel.

[`Machine.draw()`](api.md#machinedraw) draws the groups in the order above, the GPU among those whose ranges hold the Machine's other values, and the row without ranges among them always, with the least weight there is. Each group takes a number of its own from the SHA-256 of the seed and the group's name, and the row that number lands on when each row has as many numbers as its weight, among the rows that fit what is fixed and drawn already. So a value fixed in one group leaves the others as the seed draws them, unless they have to fit together, and the same seed and table give the same Machine on every Host and in every Python. A row of the platform version only goes if a display fits it, so a viewport of one Windows draws that Windows. A contrast theme fixes the Windows and the colour scheme that go with it. A GPU fixed by its vendor or name draws the rest of the GPU to fit, and never takes the row without ranges, and a row marked as `rare` only if no other goes with what is fixed. So a GPU of a processor that Windows 11 does not support draws Windows 10, unless the platform version, a contrast theme or a viewport fixes Windows 11. If no row fits, the draw is an error that names the values which leave none. All three of its values together fix any GPU, whatever the rest of the Machine is. A display that no row has, given with its scale and viewport, gets the work area of a taskbar at its bottom, and a maximised window if the viewport fills that less Chrome's bars, or else a window around the viewport, with the bars and borders read at the nearest scale below. A Machine checks each value against [what Chrome can read](#what-decides-each-value) and [what a page reads](#what-a-page-reads-beside-the-hints), that the work area lies on the display, that a maximised window is the work area, and that the viewport fits on the display and in the window.

A Machine that mitto 0.2 saved lacks what only a page reads, and one that a build of mitto saved before the refresh rate, the GPU or the sound output lacks those. Loading it draws those fields from its seed to fit what it has, as a draw with each of its values fixed would, so a Machine drawn from the table comes back as the Machine that its seed draws now. One with no seed draws them from a number that the SHA-256 of what it holds gives, so it is the same Machine in every process, and once it is saved again it holds all of it. A file does not say that its Machine was a named one. So one with no seed and only values of `Machine.named("mitto-0.1")` is that Machine, and gets the rest from it: a caller who names it can go on with a file that mitto 0.2 saved.

[`tests/test_machine.py`](../tests/test_machine.py) checks that every value of a draw is one Chrome sends or gives a page, that each row keeps to [what goes together](#what-goes-together), that each seed draws every value but the GPU as it did before the table had GPUs, and that a Machine of mitto 0.2 loads the same in another process, [`tests/release/test_write_machines.py`](../tests/release/test_write_machines.py) that the script writes the table byte for byte, that whole Machines have the GPUs' shares and that few have Windows 11 with a GPU that goes with Windows 10, and [`tests/release/test_refresh_machines.py`](../tests/release/test_refresh_machines.py) that a refresh takes the periods that [the release routine](releasing.md#7-refresh-the-table-of-machines) names, writes the time zones, and changes nothing when a source fails, with answers that the sources gave on 2026-11-08, 2026-11-12 and 2027-01-01.

### The fonts

What a page measures through text follows the fonts of its machine, so a Machine claims fonts too: those of the families that every installation of its Windows has, by Microsoft's lists for [Windows 10](https://learn.microsoft.com/en-us/typography/fonts/windows_10_font_list) and [Windows 11](https://learn.microsoft.com/en-us/typography/fonts/windows_11_font_list), which [`tools/fonts/cases.py`](../tools/fonts/cases.py) names in `CLAIMED_FAMILIES`. One family goes beyond them: a Windows 10 22H2 with nothing added but its updates, at build 19045.6456, has SimSun-ExtG, which Microsoft's list for Windows 10 does not name. A Machine claims no family that Windows only adds later, with a language's fonts feature or the optional Pan-European fonts, and none that another program brings, such as Office's Aptos. Whatever else a Windows machine that the numbers come from has, its other fonts are not read.

Windows' fonts cannot ship with mitto, and no file of one does. A Page measures text from numbers instead, in mitto's own format, which [`tools/fonts`](../tools/fonts) takes from the fonts, GDI and DirectWrite of a Windows machine, and from Chrome on it, in [the release routine](releasing.md#the-fonts-numbers). Only names, versions, hashes and numbers leave that machine: never a font's outlines, its hints or any table's bytes. [`native/fonts`](../native/fonts) finds fonts and measures text with them ([runtime.md](runtime.md#fonts-and-text)). Layout and `document.fonts` ask it, with the numbers that the Page program holds, and a canvas will in M10.

The two have fonts of their own, so there are numbers for each, and a Machine's `sec-ch-ua-platform-version` says which it takes. Windows 11 has the families of Segoe UI Variable, Cascadia and others that Windows 10 lacks, and where both have a font, Windows 11's file is often a later one: 58 of Windows 10's 145 files are Windows 11's. Every version of a Windows takes the numbers of the one that was read, 22H2 for Windows 10 and 26H2 for Windows 11.

[`native/fonts/data`](../native/fonts/data) holds them as text, in a folder for each Windows, one row of numbers to a line, so that a change to a font reads as one:

| File | What it holds |
| --- | --- |
| `list.json` | The version of Windows and of Chrome that the numbers come from, and each font file by its name, size and SHA-256, with its faces |
| `faces/*.json` | A face, or a variable face at the coordinates of one of its named instances |
| `strikes.json` | The widths that GDI gives at whole sizes, for the few faces with bitmap strikes that Chrome measures that way, and the characters that a made-up bold leaves as wide as they are |
| `emoji.json` | The width of each of Unicode's emoji sequences that Segoe UI Emoji's own glyphs and ligatures do not give |
| `families.json` | The families as DirectWrite groups the faces, with the weight, width and style of each font in them. Beside the faces' own fonts those are the bold and slanted ones that DirectWrite makes up. It has the fonts of Windows' own files alone, and none that an app adds to one of those families |
| `fallback.json` | The face that draws a character which the page's own font has not, where Chrome asks DirectWrite for one |

A face holds:

- **Its names**: its family, style, full and PostScript names, and its typographic family and style, which are the name IDs 1, 2, 4, 6, 16 and 17, in English. A variable face also holds the names of its named instances and of the axes and values that its `STAT` table describes. CSS finds a font by these names. The script refuses every other name, such as a copyright or a licence, and any name that looks like one. Of its names in other languages a face has the IDs 1, 4, 6 and 16, since CSS finds a family by any of them, and `local()` a font: every one that the font has, all alike and without its language. The script stops unless Chrome found the same font by each of them as by the English one.
- **Its revision**, from its `head` table.
- **Its metrics**: the numbers of its `head`, `hhea`, `OS/2` and `post` tables that a line's height, an underline or a font-relative unit come from. Nine old faces have no x-height or cap height in their tables. DirectWrite works those out from the glyphs, so the numbers have them from Chrome's `1ex` and `1cap`, which come out as whole units of the font.
- **Whether it has bitmap strikes**, since Skia then keeps the bold or slanted font that DirectWrite makes up of it.
- **Its advances**, in the font's units, by character, and the advance of the glyph that stands for a character that it lacks. A glyph that no character has, such as a ligature's, is numbered from 0x110000 on.
- **Its kerning**, as classes of first and second glyphs with a value for each two, by script and in the font's order of lookups.
- **Its ligatures and single substitutions**, by the glyphs' numbers.
- **Which of those a page can turn off**: whether the font has them under `liga`, `clig` or `calt`, the features that `letter-spacing` and `font-variant-ligatures` turn off. All others are held as if they were under `ccmp`. The glyphs of half, a third and a quarter of the width, which only `text-combine-upright` and `font-feature-settings` turn on, stand under `hwid`, `twid` and `qwid`. No other feature is named.
- **Whether it has glyph classes** in its `GDEF` table, and which characters are marks by them. HarfBuzz goes by Unicode's categories in a font without any.
- **Its advances in vertical text**, and the glyphs that its `vert` feature puts in others' place there, with their advances from top to bottom.
- **How Blink trims full-width punctuation**: where its ink is and how much narrower its half-width form is, and in upright vertical text the same from top to bottom.

[`tools/fonts/write.py`](../tools/fonts/write.py) writes the files, and takes over only what it names, so something new in what a Windows machine gives stays out until a change lets it in. [`native/fonts/make_font_data.py`](../native/fonts/make_font_data.py) packs both folders into the table that a Page reads ([building.md](building.md#the-fonts-numbers)).

**Fallback** comes from two places. For most characters Chrome's own lists say which font to take, by the character's emoji kind, its block or its script. [`tools/fonts/chrome_fallback.py`](../tools/fonts/chrome_fallback.py) reads those lists from Chromium's source and follows Blink's rule, and the numbers hold none of it. For the other characters Chrome asks DirectWrite, and `fallback.json` holds what Chrome on that Windows then took. The rule was checked against Chrome 157 at over 18,000 characters on each Windows, and agreed at each. The script stops when they differ, so that a change in Chrome cannot pass unseen. Both are for a page in English or in no particular language. Han and Hangul are only sampled, but for the compatibility ideographs, such as U+F900, of which the lists leave many to DirectWrite. 87 of those have no answer in Windows 11's numbers.

**How close the numbers come** was checked against the widths that Chrome 157.0.8103.39 gives a page on each Windows, at the scales 1, 1.25, 1.5 and 2, for the texts and sizes in `tools/fonts/cases.py`. On Windows 11, 108,696 of 118,456 runs come out exact, and on Windows 10, 110,396 of 120,224, the emoji, Hebrew and Thai among them in every family. The 9,760 and 9,828 others change glyphs by rules that the numbers do not hold:

| Text | Family | Runs on Windows 11 | Exact | Runs on Windows 10 | Exact |
| --- | --- | --- | --- | --- | --- |
| Devanagari | Every one | 9,112 | 0 | 9,248 | 0 |
| Latin letters | Segoe Script | 408 | 0 | 408 | 0 |
| Arabic | Calibri and Calibri Light | 136 | 32 | 136 | 32 |
| ASCII's characters in a row | Gabriola | 68 | 0 | 68 | 0 |
| Japanese | Mongolian Baiti | 68 | 0 | 68 | 68 |

In vertical lines the heights of the same texts were checked, at the same sizes and scales in upright and in mixed orientation, and at 16 px on their side. On Windows 11, 206,412 of 243,880 come out exact, and on Windows 10, 209,504 of 247,520. Of the others, 19,380 and 19,656 are the families and texts of the table, and 18,088 and 18,360 the emoji in every family but Segoe UI Symbol, one of which Segoe UI Emoji draws as several glyphs.

On Windows 11 the widths were also checked with a font's features turned off or on by `font-feature-settings`: with none asked for, with `kern`, `liga` or `calt` off, and with `halt` or `hwid` on, in the 85 families that a Machine claims, at 16 and 72 px. 13,136 of 14,280 come out exact. Of the others, 1,134 are in the families and texts of the table, with full-width punctuation in Mongolian Baiti, and 10 in Segoe UI Variable Small at 72 px, each 1/64 px off. Windows 10's numbers hold the same features, and its Chrome was asked only with kerning or ligatures off, by `font-kerning` and `font-variant-ligatures`.

Han text and full-width letters are not in the count, for every family alike, since which font draws them goes by more than the family.

### Where it lives

[ADR-0007](adr/0007-a-machine-of-its-own-per-session.md) gives each Session a machine of its own, apart from its Persona, which stays one for each Chrome Release:

| Question | Decision | Because |
| --- | --- | --- |
| Drawn or fixed? | Drawn by default, from a table that ships with mitto. A caller can fix any value, or give the whole machine | A fixed default leaves every Session that does not ask on one point, which is the problem. A machine that the caller must always give would mostly be copied from one example, with the same result |
| Repeatable? | The same seed gives the same machine with the same table. The machine keeps its seed, and a later mitto that knows more fields draws the new ones from it, to fit those it has | Tests need the same values twice, and a saved machine must not change when mitto learns more |
| Saved? | In `cookie_file` and by [`Cookies.save()`](api.md#cookiessave), beside the cookies. A Session that loads the file is that machine | A returning user whose machine changed between visits would stand out |
| A file from mitto 0.1? | It has no machine, so it loads with the one every Session claimed then, the values [above](#what-they-say) | A returning Session must not change machine because mitto changed |
| What it holds | The memory, the display with its scale and refresh rate, the work area, the window, the viewport, the round trip and throughput as estimated before noise, the user's settings, the Windows version, the time zone, the processors, the touch points, the GPU and the sound output | What Chrome reads, and not what it sends, so that noise can be added for each host and a page reads the same machine |
| What it leaves to the Persona | `sec-ch-ua-arch`, `sec-ch-ua-bitness`, `sec-ch-ua-wow64`, `sec-ch-ua-model` and `sec-ch-ua-form-factors` | They are the same on every x64 Windows machine. Windows on Arm would need Baselines of its own first, to show that nothing else changes |
| The salts of the noise | Drawn each time a Session opens, from its seed if it has one, and never saved | Chrome draws them again each time it starts, so a returning user has new ones too. A seed gives the same ones again, so that a test sees the same values |
| On a Windows **Host** | Drawn as on every other Host, and never read from the machine mitto runs on | The owner decided this on 2026-11-08 |

Who writes each value: a Session writes its Machine's values into the Persona's lines when it opens, in place of `<machine>`, as the Persona's own values go. `rtt` and `downlink` change with the host, so the native core works them out on each hop, from the estimate and the salts that reach it as Session settings, [as Chrome does](#the-noise-on-rtt-and-downlink). The Persona's lines hold their places with the values of no noise.

The native core lists the cookies as `{"version": 1, "cookies": [...]}`, and refuses what it does not know ([ADR-0003](adr/0003-c-abi-and-ctypes.md)). So the Python layer writes the cookie file as version 2, with the machine beside the cookies, and hands the native core the cookies alone, as [Saved cookies](parity.md#saved-cookies) says.

### What happens to Parity Checks

A drawn value cannot be compared with a Baseline, so the normal form keeps its line in its place and hides the value as `<machine>`, for each of the 14 hints. `sec-ch-ua-platform-version` is one of them since 2026-11-08, when the Baselines were [written again](baselines.md#the-platform-version-hidden) with that one value changed. The order of the lines stays compared, and each Parity Check claims a Machine drawn for its Session.

What checks the values instead:

- Tests of each rounding against the cases of Chromium's own tests, `approximated_device_memory_unittest.cc` and `content/browser/client_hints/client_hints_unittest.cc`.
- A test that each value a draw can give is one that Chrome can send, by [the table above](#what-decides-each-value), and that a drawn machine keeps to [what goes together](#what-goes-together).
- Tests that a Session sends its machine's values on each hop, with `rtt` and `downlink` worked out for each host.
- [A check of each recording](capture.md#the-form-of-a-hidden-value), where the recordings are kept, that a value the normal form hides has the form a Session's has, and tests that hold a Session's values to the same forms. Real Chrome's formats are then compared, and the recording machine's values still never reach the repository.

### The Runtime

The **Runtime** reads the same machine, or a page could tell that its scripts and its requests disagree. So a page reads each value from the same Machine as the hints, worked out by the same code:

| A page reads | From the machine | How it agrees with the Session |
| --- | --- | --- |
| `navigator.deviceMemory` | The same memory | The Machine holds the value that `device-memory` sends |
| `jsHeapSizeLimit` of `performance.memory` and `console.memory` | The same memory, from which V8 works out its heap's limits ([building.md](building.md#what-chromes-renderer-sets-up-on-its-isolate)) | The Machine holds the memory that `device-memory` sends, and V8's heap follows it |
| `devicePixelRatio`, and `resolution` in `matchMedia()` | The scale, times the zoom | The value that `dpr` sends |
| `innerWidth`, `innerHeight`, and `width` and `height` in `matchMedia()` | The viewport | The values that `viewport-width` and `sec-ch-viewport-height` send |
| `visualViewport.width` and `height`, the `clientWidth` and `clientHeight` of the root element, and those of a box that scrolls | The scale, by which the viewport, and a scrollbar's 15 CSS pixels, or 10 with `scrollbar-width: thin`, become whole pixels of the display. `visualViewport` gives those over the scale, which can be a fraction, such as 610.4 where `innerHeight` is 610 at 125% | The viewport of the hints holds the scrollbars, as `innerWidth` does |
| `screen.width`, `screen.height` | The display, over the scale | Enclosed, by the function of [`src/mitto/_window.py`](../src/mitto/_window.py) that gives the work area |
| `screen.availLeft`, `screen.availTop`, `screen.availWidth`, `screen.availHeight` | The work area | As the Machine holds it |
| `outerWidth`, `outerHeight`, `screenX`, `screenY`, `screenLeft`, `screenTop` | The window's place and size | As the Machine holds it |
| `screen.colorDepth`, `screen.pixelDepth` | The display's depth | `24` for every Machine, whose display is not HDR, as `display::Display` gives by default (`ui/display/display.cc`) |
| `screen.orientation` | The display's shape | `portrait-primary` for a display at least as high as wide, and `landscape-primary` otherwise, at the angle 0, as `GetOrientationTypeForDesktop()` in `ui/display/display_util.cc` gives a display in its primary orientation. A Machine holds no rotation |
| `prefers-color-scheme`, `prefers-reduced-motion` and `prefers-reduced-transparency` in `matchMedia()` | The three settings | The values that their hints send |
| `prefers-contrast` and `forced-colors` in `matchMedia()` | The contrast theme, which no hint sends | `more` and `active` with any theme that a Machine can have, `no-preference` and `none` without one |
| `inverted-colors` in `matchMedia()` | The colour filter | Nothing: Chrome 157 does not parse it, [as above](#what-a-page-reads-beside-the-hints) |
| `color`, `color-gamut` and `dynamic-range` in `matchMedia()` | The display's depth, gamut and HDR | `8` bits a channel, `srgb` and `standard` for every Machine, whose display is neither wide-gamut nor HDR, as Chrome gives for such a display (`third_party/blink/renderer/core/css/media_values.cc`) |
| `pointer`, `any-pointer`, `hover` and `any-hover` in `matchMedia()` | A mouse and the touch points | `fine` and `hover`, as a desktop always has a mouse, with `coarse` among `any-pointer` too on a touch screen (`ui/base/pointer/pointer_device_win.cc`) |
| `navigator.connection` | The same estimate, with the renderer's noise for the page's host, in `third_party/blink/renderer/modules/netinfo/network_information.cc` | `effectiveType` is what `ect` sends. The native core works out `rtt` and `downlink` with the code that adds [the renderer's noise](#the-noise-on-rtt-and-downlink) to a subresource's hints, for the host of the document's URL and the salt of its site, so they are what a `fetch()` from the page to its own host sends. about:blank's host is empty, and gets noise too, as in Chrome |
| `navigator.userAgentData.getHighEntropyValues()` | The platform version, and what the Persona holds | [What a page reads of the Persona](#what-a-page-reads-of-the-persona) |
| `navigator.hardwareConcurrency` | The processors | As the Machine holds them |
| `navigator.maxTouchPoints` | The touch points | As the Machine holds them |
| The times of `requestAnimationFrame()`'s callbacks | The refresh rate | Frames a period apart, which Chrome works out from it, [as runtime.md says](runtime.md#animation-frames) |
| `Date`, and `Intl`'s time zone | The time zone | As the Machine holds it |
| `Intl`'s locale | The Persona's locale | The first language of the Persona's `Accept-Language` |
| The size of text, and which fonts there are | [The fonts](#the-fonts) that every installation of its Windows has | Text is as wide as in those fonts, but for [Known Gaps](runtime.md#fonts-and-text), and `document.fonts.check()` goes by them too |
| WebGL's vendor, renderer, vertex uniform vectors and samples, and the video formats that `decodingInfo()` calls power-efficient | The GPU | [As above](#the-gpu). A Page starts with them. [The types of media](runtime.md#media-types) that it plays follow the formats, and [runtime.md](runtime.md#the-members-pages-call-most) says what reads the rest in M10 |
| The sample rate, the period and the channels of an `AudioContext` | The sound output | As the Machine holds them, and nothing reads them yet. Without `audio_output` they say nothing |

A Page gets these values, the network's too, in [its start message](runtime.md#the-messages), and its `navigator`, `screen` and window give them ([runtime.md](runtime.md#the-window)). `matchMedia()` reads them too ([runtime.md](runtime.md#media-queries)). [The Normal Form of a Script Fingerprint](capture.md#the-normal-form-of-a-script-fingerprint) hides each value of the machine as `<machine>`, with a check of its form in real Chrome's recordings and in what a Machine gives, as on the wire, and [its Parity Checks](parity.md#the-machines-values) hold each such value of a Page to the Page's Machine.

The shape of a Machine allows three things. It keeps what Chrome reads, such as the display, its scale and the work area, and not only the viewport, so that `screen` and the window agree with the hints. It keeps the estimate before noise, because a page and a request add different noise. And it takes new fields: a machine saved by one version of mitto loads in a later one that knows more, which draws what is missing from the machine's seed to fit what it has.

#### What a page reads of the Persona

Chrome's browser hands each renderer one `UserAgentMetadata`, from which it writes the user agent client hints, and from which `navigator.userAgentData` gives a page the same values (`third_party/blink/renderer/core/frame/navigator_ua.cc`). A Persona holds those hints as its Chrome sent them, so a Session reads its Persona's own lines back into that data, in [`src/mitto/_navigator.py`](../src/mitto/_navigator.py), and the Page gets it in its start message:

| A page reads | From the Persona's line |
| --- | --- |
| `navigator.userAgent`, and `navigator.appVersion`, which is it without `Mozilla/` | `user_agent`, the Session's `User-Agent` |
| `brands`, `mobile` and `platform` of `navigator.userAgentData`, and of `getHighEntropyValues()` and `toJSON()` | `sec-ch-ua`, `sec-ch-ua-mobile` and `sec-ch-ua-platform` |
| `architecture`, `bitness`, `model`, `uaFullVersion`, `fullVersionList`, `wow64` and `formFactors` of `getHighEntropyValues()` | `sec-ch-ua-arch`, `sec-ch-ua-bitness`, `sec-ch-ua-model`, `sec-ch-ua-full-version`, `sec-ch-ua-full-version-list`, `sec-ch-ua-wow64` and `sec-ch-ua-form-factors` |
| `platformVersion` of `getHighEntropyValues()` | The Machine's platform version, which `sec-ch-ua-platform-version` sends |
| `navigator.language`, `navigator.languages` | The Session's `Accept-Language`, the Persona's or what [`accept_language=`](api.md#accept_language) gives, without its weights. Chrome writes both from its language setting, so `en-US,en;q=0.9` gives `["en-US", "en"]`, as [#207](https://github.com/darionxt/mitto/issues/207) read it. An empty one gives the Persona's locale |
| `navigator.platform` | `Win32`, which Chrome on Windows gives (`third_party/blink/renderer/core/execution_context/navigator_base.cc`), for a Persona of Windows |

`tests/test_navigator.py` checks that these values write each Persona's lines back as they are, and `tests/test_page_navigator.py` that a Page of a Session gives what that Session sends, for several Machines and each Persona.

### What changes for callers

- A Session that does not fix its machine sends values of its own to an origin that asks for them, and another Session sends others. A server that does not ask sees no change. [`Machine.named("mitto-0.1")`](api.md#machinenamed) gives the machine of mitto 0.1 back.
- `sec-ch-ua-platform-version` stops being `"19.0.0"` for everyone.
- A `cookie_file` written by the new version holds the machine as well, and mitto 0.1 refuses it, because its native core does not know the new version of the file. A file from mitto 0.1 loads in the new version as the machine above.
- So this ships in a new minor version, as [a run](releasing.md#when-a-run-starts) raises it, and not in a patch. Its release notes say so, from [its entry in `CHANGELOG.md`](../CHANGELOG.md#020).
