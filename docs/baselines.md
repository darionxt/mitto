# Recording Baselines

A **Baseline** is ground truth: what real Chrome sent, and what its pages' scripts could see. This page is how to record the Baselines of a **Chrome Release** on Windows, because the **Persona** is Windows Chrome, and [where each Chrome Release comes from](#where-each-chrome-release-comes-from). They end up in `tests/baselines/RELEASE/`, where [Parity Checks](parity.md) compare with them. Terms in **bold** are defined in [CONTEXT.md](../CONTEXT.md), and [capture.md](capture.md) explains the capture kit.

## What it takes

- A Windows machine with someone logged in. Chrome runs windowed on that desktop, never headless, because headless Chrome is not the Chrome the Persona claims to be. It needs no clicks, whether you work at the machine or over SSH.
- uv, and a copy of the repository. The machine needs no native build, no Git and no GitHub login. Over SSH, from a checkout:

  ```bash
  git archive --format=tar HEAD -o mitto.tar
  scp mitto.tar HOST:
  ssh HOST mkdir mitto
  ssh HOST tar -xf mitto.tar -C mitto
  ```

- Chrome at the exact stable build, with nothing that can update it.

## Install Chrome

Google's update server names the stable build of a Chrome Release and its installer. Ask it in PowerShell on the Windows machine, with the Chrome Release in place of `RELEASE` in `targetversionprefix`:

```powershell
$request = @"
<?xml version="1.0" encoding="UTF-8"?>
<request protocol="3.0" updater="Omaha" updaterversion="1.3.37.0" shell_version="1.3.37.0" ismachine="0" sessionid="{$([guid]::NewGuid())}" installsource="ondemand" requestid="{$([guid]::NewGuid())}" dedup="cr">
<hw physmemory="16" sse="1" sse2="1" sse3="1" ssse3="1" sse41="1" sse42="1" avx="1"/>
<os platform="win" version="10.0.26100.0" sp="" arch="x64"/>
<app appid="{8A69D345-D564-463C-AFF1-A69D9E530F96}" version="" nextversion="" ap="x64-stable-statsdef_1" lang="en" brand="GCEA" installage="-1"><updatecheck targetversionprefix="RELEASE."/></app>
</request>
"@
$answer = [xml](Invoke-WebRequest https://tools.google.com/service/update2 -Method Post -ContentType application/xml -Body $request -UseBasicParsing).Content
$check = $answer.response.app.updatecheck
$package = $check.manifest.packages.package
$url = @($check.urls.url | Where-Object { $_.codebase -like 'https://dl.google.com/*' })[0].codebase + $package.name
$check.manifest.version
$url
```

Compare the version with [Google's release feed](https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/stable/versions/all/releases?filter=endtime=none) before you go on: it has to be stable there. Then download the installer, and check that it is the file the server named and that Google signed it:

```powershell
curl.exe -fL --retry 5 -o chrome_installer.exe $url
(Get-FileHash chrome_installer.exe -Algorithm SHA256).Hash -eq $package.hash_sha256
(Get-AuthenticodeSignature chrome_installer.exe).SignerCertificate.Subject
```

The first line must say `True`, and the second must start with `CN=Google LLC`. Install it as the logged-in user. At the machine, run `.\chrome_installer.exe --verbose-logging --do-not-launch-chrome --channel=stable`. Those are the arguments the server's answer gives. Over SSH, the same through a task on that user's desktop:

```powershell
$installer = (Resolve-Path chrome_installer.exe).Path
$action = New-ScheduledTaskAction -Execute $installer -Argument '--verbose-logging --do-not-launch-chrome --channel=stable'
$principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName mitto-chrome-install -Action $action -Principal $principal
Start-ScheduledTask -TaskName mitto-chrome-install
while ((Get-ScheduledTask -TaskName mitto-chrome-install).State -eq 'Running') { Start-Sleep -Seconds 5 }
Unregister-ScheduledTask -TaskName mitto-chrome-install -Confirm:$false
```

Check the result straight away:

```powershell
(Get-Item "$env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe").VersionInfo.ProductVersion
Get-ScheduledTask | Where-Object { $_.TaskName -like 'Google*' }
Get-Service | Where-Object { $_.Name -like 'Google*' }
Test-Path "$env:LOCALAPPDATA\Google\GoogleUpdater"
```

The first line must be the version from before. The others must show nothing and `False`.

That is what holds updates back. This installer is the one the updater itself runs, so it installs Chrome and no updater, and nothing can move Chrome to another build. The installer on Chrome's download page brings the updater along and takes whatever build the rollout gives it. Holding that back with registry policies only works on a managed machine. The script below also fails if Chrome's version changes during a session.

To remove Chrome afterwards, with the build it has in place of `BUILD`:

```powershell
& "$env:LOCALAPPDATA\Google\Chrome\Application\BUILD\Installer\setup.exe" --uninstall --channel=stable --force-uninstall
```

### An older Chrome Release

The update server also answers for older Chrome Releases, so ask it the same way with an older one in `targetversionprefix`. A build that stopped serving is not in the release feed's list above. To check an older build, ask the feed for the builds of that Chrome Release that can be pinned, with the Chrome Release in place of `RELEASE` and the one after it in place of `NEXT`. The server's answer must be the newest of them:

```text
https://versionhistory.googleapis.com/v1/chrome/platforms/win64/channels/stable/versions/all/releases?filter=version>=RELEASE,version<NEXT,pinnable=true
```

Download and check the installer as above, then unpack it instead of installing it. A user can only have one build installed, and this leaves that one as it is:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\baselines\unpack.ps1 -Installer chrome_installer.exe -Out $env:USERPROFILE\mitto-chrome-bin\RELEASE
```

It needs no administrator and no updater can reach the result. Name `Chrome-bin\chrome.exe` in that directory with `-Chrome` when you record. It gets a variations seed like an installed Chrome, and [on the wire it is the same](#chrome-157).

Google does not say how long the server keeps answering. On 2026-11-06 it answered for every Chrome Release from 145 to 157, and not for 144 or older. So keep the installer until the Chrome Release leaves the **Supported Window**.

### Which build

Record the build that the server answers for the pin, with the Chrome Release in `targetversionprefix`. That is the newest build of the Chrome Release that the release feed marks as `pinnable`. Do not take the newest build that Chromium Dash or the feed's full list shows. Those lists also hold builds that Google gives only to a share of installations, and the server does not give them for a pin.

On 2026-11-07 the server answered this, which kept the builds the Baselines already came from:

| `targetversionprefix` | Answer |
|---|---|
| `155.` | 155.0.8059.85 |
| `156.` | 156.0.8078.80 |
| `157.` | 157.0.8103.39 |
| `155.0.8059.86`, `156.0.8078.81` or `156.0.8078.82` | `noupdate` |

The feed gives each build its share of a fraction group, and only shares in the same group compare. That day there were two groups. One holds the pinnable builds, and 157.0.8103.39 had all of it. In the other, none pinnable, 156.0.8078.80 had 49.5%, 156.0.8078.81 and 157.0.8103.38 24.75% each, and 156.0.8078.82 and 158.0.8127.18 0.5% each. 155.0.8059.86 had 10 to 25% of that group from 2026-10-20 to 2026-10-26, against 49.5 to 80% for 155.0.8059.85, and none since. So the pinned build of each older Chrome Release was also the one with the largest share, and the newer builds were rollouts to a few installations.

The Engine Release is the exception between two runs. Its Baselines keep the build that the engine is built from, `tools/workspace/chromium_tag`, even when the server pins a newer one by then. Its Persona names the build of its Baselines, and a Page runs that build's V8 and Blink. So a newer build would give the Baselines another full version than the Persona's, and could change what a page sees. A newer pinned build only reaches the engine through [a patch run](releasing.md#what-a-patch-run-does). A patch run records no Baselines, and the Persona keeps the build of its Baselines until the next run, which records all of them again.

On 2026-11-12 the server still gave 155.0.8059.85 and 156.0.8078.80, with the installers below. For `157.` it gave 157.0.8103.79, which the feed has marked pinnable since 2026-11-11. For `157.0.8103.39` it still gave that build and its installer. So [the Script Fingerprint](#the-script-fingerprint) of Chrome 157 came from the installed 157.0.8103.39, the Engine Release, as its wire Baselines and its Persona do. The run for Chrome 158 records all three Chrome Releases again, from the builds that the server pins then.

## The variations seed and the country

Chrome fetches a variations seed, and field trials from it apply from the next start. Without it, Chrome looks fine and runs with no field trials, so a recording session waits for the seed, restarts Chrome and checks that `chrome://version` lists active variations.

Studies in a seed can filter by country, so every recording of a Chrome Release uses one fixed country, including later comparisons with it. That country is the US, to go with the `en-US` locale, and `--variations-override-country=us` on every start of Chrome fixes it. Chrome uses that flag instead of what it stored for both session and permanent consistency. Do not leave it to the network's exit: a seed response only tells Chrome the exit's country in its `X-Country` header, and `variations_country` in `Local State` holds that. The seed's bytes were the same through every exit we tried, so that header is the only way the exit reaches Chrome, and the flag replaces it. Which country `Local State` shows only depends on the network, so do not write the value down.

`variations_country` does not show that the seed arrived either, because a seed can come without it. `variations_seed_serial_number` in `Local State` does. Chrome 157 writes the serial number once it has stored a seed whose signature holds (`VariationsSeedStore::StoreValidatedSeed` in `components/variations/variations_seed_store.cc`), and the country only when the seed came over HTTPS with an `X-Country` header (`VariationsService::OnSimpleLoaderComplete` in `components/variations/service/variations_service.cc`). On 2026-11-07, 9 of 54 new user data directories of Chrome 155, 156 and 157 had a seed and its serial number without `variations_country`, after Chrome had run from them. Every one of the 54 had a serial number. The ones of Chrome 157 without a country had `variations_seed_date` a few seconds before their fetch time, and Chrome 157 only takes that date from a response over HTTPS, so their seeds did not come over its fallback to plain HTTP. When a response leaves `X-Country` out is not known. A session of Chrome 157 whose seed came without it listed active variations, and its normal forms were byte for byte the Baselines.

To see that the flag works, read the field trials in `chrome://version/?show-variations-cmd` with and without it. With Chrome 157 and the seed of 2026-11-05, `ContextualTasksDesktop` filters on the US and `LensSidePanelUnification` on everywhere but the US, each with one group at 100%. With the flag the first is there and the second is not. Without it, from an exit elsewhere, it is the other way round.

Capture traffic stays out of all this. Chrome resolves `*.localhost` itself and never sends it through a proxy. The [case pages](capture.md#recording-cases) are at names that are not local, so their starts of Chrome have `--no-proxy-server`, and `--host-resolver-rules` sends those names to loopback with no DNS. The capture server only listens on loopback, and its own proxy refuses a tunnel to any name but its own, so nothing that reaches it leaves the machine. The raw recording holds each client's address as `peer`, so that this can be checked.

`chrome.txt` shows what one session drew, and only names that look network-related. The seed holds every study. To read it, take `VariationsSafeSeedV2` from the user data directory: zstd over a protocol buffer whose field 1 is the `VariationsSeed` of `components/variations/proto/variations_seed.proto`, with the serial number that `chrome.txt` names. A directory that Chrome has started from only once has the seed in `VariationsSeedV2` instead, and a `VariationsSafeSeedV2` of a few bytes. Once the safe seed holds it, `VariationsSeedV2` only points there. In the seed of 2026-11-05, no study names a feature that decides the ClientHello over TCP.

### Features on in Chrome's own code

`PartitionConnectionsByNetworkIsolationKey` and `SplitCacheByNetworkIsolationKey` are off in `//net` and on in Chrome, with no seed involved. `ChromeMainDelegate::CommonEarlyInitialization` in `chrome/app/chrome_main_delegate.cc` calls `NetworkAnonymizationKey::PartitionByDefault()` and `HttpCache::SplitCacheFeatureEnableByDefault()`, in 155.0.8059.85, 156.0.8078.80 and 157.0.8103.39 alike. These turn the features on unless the command line or a field trial overrides them.

Neither name is in any seed we read: those of 2026-11-05 and 2026-11-06, for all three Chrome Releases. A search of the decompressed seed finds no study or feature with `NetworkIsolationKey`, `NetworkAnonymizationKey`, `PartitionConnections` or `SplitCache` in its name, while `TryQuicByDefault` is there.

`chrome://version` lists overrides and not what is on by default, so `$NetworkNames`, which matches both names, has nothing to find there. That is why `chrome.txt` has a line for each under each run, saying `not overridden` or naming the switch that overrides it. A session started with `--enable-features=PartitionConnectionsByNetworkIsolationKey --disable-features=SplitCacheByNetworkIsolationKey` shows `--enable-features` and `--disable-features` on those lines, and both names in those lists.

Partitioning shows on the wire, although [not in a normal form](capture.md#what-it-does-not-capture-yet). Over HTTP/2 and HTTP/3, `navigation_link_cross_site` opens a connection of its own, although the certificate of an open connection to the same address covers its name. With `--disable-features=PartitionConnectionsByNetworkIsolationKey` it goes over the same connection as the navigations before it. The normal forms of those two sessions are identical in all nine files. The `connections` in a raw recording show the difference.

### The features of `//net`

A **Session** runs `//net` with the features that [`native/feature_list.cc`](../native/feature_list.cc) states. `base::FeatureList` belongs to the process, and one process holds Sessions of every **Persona**, so it is one list for all of them ([persona.md](persona.md#what-differs-between-chrome-releases)). A feature follows what every installation of each Persona's Chrome has from the seed that the Baselines were recorded with, which `chrome.txt` shows for each run. A study whose group switches a feature for all of them is a launch, and `feature_list.cc` sets that feature the same way, with the group's parameters: it makes a field trial of the study, as Chrome's variations do, because a feature reads its parameters from its field trial. Where Chrome Releases differ, the Engine Release's decides, because `//net` is its code ([what no Baseline covers](persona.md#what-no-baseline-covers)).

A study that splits installations leaves its features as `//net` has them by default, as [a Page's features](persona.md#what-a-page-of-each-persona-turns-on-and-off) do: a Baseline's Chrome drew one group, and only a group that more than half of all installations draw counts. So `LogicalClearHttpCache` stays off. In the seed of 2026-12-10, `SpeedUpClearSiteDataCacheDeletion` turns it on for half the installations of 156.0.8078.12 and later, and Chrome 155 is outside that study. It would change nothing in a Session either way: it only changes how the HTTP cache answers after Chrome's network service has cleared it, for `Clear-Site-Data` or for the user, which a Session never does.

[`tests/parity/test_net_features.py`](../tests/parity/test_net_features.py) compares the two. Each feature that a `chrome.txt` lists is set in `feature_list.cc` as that Chrome had it, through the same study and group with the same parameters, unless the Engine Release's `chrome.txt` lists it too, which then decides, or the test names it with why a Session leaves it as it is. Most of those live outside what a Session runs of Chrome's code, such as the search engine's preconnects in `chrome/browser`. `ConfigureQuicHints` is [stated per Session](#chrome-157), and the test holds its hints to the seed's. Each feature that `feature_list.cc` turns on through a study is on through that study in the Engine Release's `chrome.txt`, and each that it sets by name is switched so there too, unless the Engine Release has it so by default. So when the Baselines are recorded with a new seed, its new launches and the studies that ended fail the test, until `feature_list.cc` or the test says what a Session does about each. It sees only what `chrome.txt` lists, which is the features of `//net` whose names hold one of the words of `$NetworkNames` in the [recording script](#record-a-session).

In the seed of 2026-12-10, every installation of Chrome 155, 156 and 157 has these four from the study `OptimisticDnsForTcp`, with the same parameters, and `feature_list.cc` turns them on with those parameters:

| Feature | What it changes |
|---|---|
| `OptimisticDnsForTcp`, with `use_stale_connectors` | A connection that TLS goes over starts on the addresses of a stale answer in the host cache, while it asks DNS again, and races them against the new answer. An answer goes stale after its time to live, and a minute at the soonest. A connection for plain HTTP waits for the new answer, as in Chrome |
| `AdjustIPv6FallbackTime`, with `fallback_time` at 100 ms | The attempt over IPv4 starts 100 ms after the one over IPv6, and not 300 ms |
| `IPv6FallbackBasedOnRTT`, with a multiplier of 1.1, from 50 ms to 1.5 s | Where `//net` knows the server's round-trip time from a connection over QUIC, the attempt over IPv4 starts after 1.1 times that instead, held between 50 ms and 1.5 s. Elsewhere Chrome takes the round trip that its network quality estimator has for the network. A Session has no such estimator, so it waits 100 ms there: a Known Gap |
| `EnableIntermediateDnsResults` | The answer to each query of a lookup goes to the connection as it comes, before the others |

No Parity Check sees them, because a Baseline holds fresh connections to an address that answers at once. [`tests/test_dns.py`](../tests/test_dns.py) shows the first: once the host cache's answer is stale, a second request over TLS connects to its address while DNS still holds back the new answer. `//net` keeps an answer for a minute at least, whatever the record's time to live, so the test waits that long. `feature_list.cc` checks, when the first Session starts, that each feature of a launch is on with the launch's parameters.

`PervasiveSharedDictionaries`, another launch of that seed, stays off. It is a feature of `services/network`, which lets a shared dictionary serve every site, and a Session has no shared dictionaries ([roadmap](roadmap.md#m2-http-client-features)). The launches of `AdjustPreconnectRetryInterval` and `ServiceWorkerRaceNetworkRequestDeprecateTwoPhaseWrite` are outside a Session too, in the search engine's preconnects and in service workers.

## Record a session

From the repository's root on the Windows machine, with a new directory for both paths. `recordings` is ignored by Git:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\baselines\record.ps1 -Out recordings\a -UserDataDir $env:USERPROFILE\mitto-chrome\a
```

For an unpacked Chrome, add `-Chrome` with its `chrome.exe`.

Over SSH, a dropped connection would end it, so start it outside the SSH session and read its log. An SSH exit of 255 says nothing about the job:

```powershell
$record = 'powershell -NoProfile -ExecutionPolicy Bypass -File tools\baselines\record.ps1 -Out recordings\a -UserDataDir %USERPROFILE%\mitto-chrome\a'
Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = "cmd /c $record > record-a.log 2>&1"; CurrentDirectory = "$env:USERPROFILE\mitto" }
Get-Content "$env:USERPROFILE\mitto\record-a.log"
```

Log in seldom while a session records, about every five minutes. Windows' SSH server now and then resets every login for 4 to 15 minutes, above all after many short ones within a few minutes. The recording goes on meanwhile, so wait, and change nothing on the machine.

It takes a little under three minutes, and ends with `Done:` or with an error. Windows of Chrome open and close on the desktop meanwhile. If a case page fails, the reason is in `server-errors.log` in the output directory. A line there that ends in `bytes that did not wait for an answer to CONNECT` is no failure: during the starts through the proxy, Chrome's component updater sends its `POST` to `update.googleapis.com` over plain HTTP through the proxy, and the proxy drops it.

### What it does

[`tools/baselines/record.ps1`](../tools/baselines/record.ps1) does the following. At the machine you can do the same by hand, with `chrome` being `%LOCALAPPDATA%\Google\Chrome\Application\chrome.exe`:

1. It starts Chrome with the first five flags below and `about:blank`, waits until `Local State` has [`variations_seed_serial_number` or `variations_country`](#the-variations-seed-and-the-country), about 15 seconds, and closes Chrome through its window. It gives up if neither comes within six minutes. Do not kill it: Chrome counts that as a crash, and a crash streak makes it give up its seed.
2. It starts the capture server, `uv run python -m tools.capture --out recordings\a --click-in USER_DATA_DIRECTORY`, which writes the address and flags of [each run](capture.md#recording-cases) to `runs.json`.
3. For each run, it starts Chrome again with its flags and its address, in the order of that list. The first five are the pages of [the Script Fingerprint](#the-script-fingerprint), a top-level page, its three frames and its worker, then come the wire's. The server clicks what the case pages ask to have clicked, through the debugging port. The script waits until the server has written that run's files, when the page says "Recorded". It reads `chrome://version/?show-variations-cmd` in a new tab of that same Chrome, and closes Chrome. After each page of the Script Fingerprint, it stops the session if the directory drew another group of a study that changes what a page sees than the one that `$PageStudies` in the script names for it, the group of most installations, or none of a launch that the seed gives every installation of that Chrome Release. The server exits after the last.
4. It checks that every client's address is loopback, that `Accept-Language` is `en-US` and the Script Fingerprint's `navigator.language` too, in each case's raw record, that Chrome lists active variations, and that Chrome's version did not change.
5. It writes `chrome.txt`: the product and its build, the system, the flags, the seed's serial number and, for each run of the wire, the network-related part of that page. That part is the field trials and features whose names have to do with connections, protocols, DNS, headers or priorities, or with what decides the requests of [documents](capture.md#documents), such as keepalive requests, CORS, the back/forward cache and dedicated workers. The script's `$NetworkNames` is the exact list. Each run also gets a line for each of [the two features Chrome turns on in its own code](#features-on-in-chromes-own-code). Each run of the Script Fingerprint gets the group of each of `$PageStudies`, or `none` where the seed does not hold it.

| Flag | On | Why |
|---|---|---|
| `--user-data-dir=DIRECTORY` | Every start | A new directory for each session, with no `--headless` anywhere. Chrome ignores the certificate flag without it |
| `--no-first-run` | Every start | No first-run dialogs |
| `--no-default-browser-check` | Every start | No question about the default browser |
| `--lang=en-US` | Every start | The `en-US` locale, whatever language Windows has |
| `--variations-override-country=us` | Every start | See above |
| `--ignore-certificate-errors-spki-list=HASH` | Recording starts | Trusts the capture server's private certificate |
| `--origin-to-force-quic-on=AUTHORITY,...` | The HTTP/3 starts | Without it, Chrome refuses a certificate from an unknown root over QUIC. A case page has three names, so that run lists three |
| `--host-resolver-rules=RULES` | Starts at a case page, except through the proxy | Sends the names of the case pages to loopback |
| `--no-proxy-server` | Starts at a case page, except through the proxy | Names that are not local would otherwise go to whatever proxy the machine has |
| `--proxy-server=URL` | The starts through the proxy | Makes Chrome reach the case page through the capture server's proxy. What else Chrome sends meanwhile, such as asking for a new seed, the proxy refuses |
| `--remote-debugging-port=0` | Recording starts of the wire, by the script | How the script reads `chrome://version` and clicks the case pages without a person. At the machine you need no such flag, and you click yourself. `-NoDebuggingPort` leaves it out of every run, without field trials and features in `chrome.txt` and with only the Script Fingerprint and the main **Request Kinds**, and gives it to one start after the runs, which reads the groups that the starts of the Script Fingerprint had, as below |
| `--remote-debugging-port=9207` | The starts of the Script Fingerprint, by the script | How the script reads `chrome://version` once the page has posted its record. Port 0 would make `navigator.webdriver` true, and a fixed port changes nothing a page sees. `-NoDebuggingPort` leaves it out too |

With `-NoDebuggingPort`, no recording start has a port, and the script checks the groups of `$PageStudies`, the studies that change what a page sees, in one more start after the runs. Each of those studies has permanent consistency: its group is the user data directory's, and every start from that directory with the same seed draws the same one. So after the last run, the script starts Chrome from it again, with `--remote-debugging-port=0` on `about:blank`, reads `chrome://version` there, and stops at the same groups as step 3. A new seed can draw again, so it stops instead if the serial number in `Local State` before any start of the Script Fingerprint differs from the one before the start after the runs. A crash or a streak of failed fetches can make Chrome start from its safe seed under the same serial number, so it also stops if, before any of those starts, the beacon file `Variations` in the directory says that the last start did not exit cleanly or that crashes came before, or `Local State` counts a crash or 25 failed fetches in a row. `chrome.txt` gives that start's groups once, for every file of the Script Fingerprint, and says that they come from a start after the runs. A study of session consistency, which each start draws again, could not be checked that way, so `$PageStudies` holds none. On 2026-12-12, Chrome 157.0.8103.39 installed, with the seed whose serial number names `20261211-170050.920000`, showed it: a whole session with the debugging port took such a start too, through a copy of the script that is not in the repository and kept what each start showed, and that start had the groups of all 22 recording starts, and of its 223 field trials only four of session consistency differed from any of theirs. A session of Chrome 157 and one of Chrome 156 with `-NoDebuggingPort` checked their groups that way.

## Check and commit

1. Record a second session, with new paths, and compare the normal forms where you have Git, such as with `git diff --no-index recordings/a/http1.json recordings/b/http1.json` and the same for each file in `cases`, `documents`, `style` and `clicks` and each `.json` in `script` but the raw records. They should be identical. If they are not, find the cause and write it under the Chrome Release below. `chrome.txt` will differ, as Chrome 157 shows below.
2. Check that the files hold nothing personal. A normal form has placeholders for the host and no paths. `chrome.txt` has no paths, and the script leaves the page's command line and profile path out. Search both for the machine's name, the user's name and anything like a path or an address, in place of `NAME` here:

   ```bash
   grep -n -i -E 'NAME|[a-z]:\\|/users/|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+:' recordings/a/http?.json recordings/a/cases/{http?,plain_http,proxy_http?,client_hints_*}.json recordings/a/{documents,style,clicks}/http?.json recordings/a/script/{page,same_origin_frame,srcdoc_frame,cross_site_frame,worker}.json recordings/a/chrome.txt
   ```

3. On the Windows machine, check that each value the normal form hides as `<machine>` has [the form a Session's has](capture.md#the-form-of-a-hidden-value), on the wire and in [the Script Fingerprint](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint), that none of this machine's values shows in the Script Fingerprint's Normal Form, and that the machine has [no fonts but Windows 11's own](runtime.md#the-probe). Each directory should say `pass`. It prints no value, but the raw recordings it reads hold this machine's own, so they stay on it:

   ```powershell
   uv run python -m tools.capture.machine_forms recordings\a recordings\b
   ```

4. Copy `http1.json`, `http2.json`, `http3.json` and `chrome.txt` of the first session to `tests/baselines/RELEASE/`, the normal forms in its `cases` directory to `tests/baselines/RELEASE/cases/`, those in its `documents`, `style` and `clicks` directories to the directories of those names in `tests/baselines/RELEASE/`, and `script/page.json` with the later cases' files, `same_origin_frame.json`, `srcdoc_frame.json`, `cross_site_frame.json` and `worker.json`, to `tests/baselines/RELEASE/script/`. The wire's Parity Checks do not look in the last one. A later case's file keeps what differs from that session's `page.json`, so the two go together. Leave out `runs.json`, the raw recordings and the logs, which are not Baselines.
5. Write the Persona's file again, because `sec-ch-ua-full-version` and `sec-ch-ua-full-version-list` name the build. See [persona.md](persona.md#write-one).
6. Regenerate the known-gaps list on a Mac or Linux **Host**, and read its diff. See [parity.md](parity.md#the-known-gaps-list).

## Where each Chrome Release comes from

| Chrome Release | Source | Build | SHA-256 of the installer | Corrections |
|---|---|---|---|---|
| 155 | [Google's update server](#an-older-chrome-release), unpacked | 155.0.8059.85 | `2a9b18526096b614fbfda4324280fc69316e42dcb0668301f2cd8a4524054664` | None |
| 156 | [Google's update server](#an-older-chrome-release), unpacked | 156.0.8078.80 | `43cca215206b634b89d226ed71522c7f58c5430b8559b92e782dd7bd77add7cc` | None |
| 157 | [Google's update server](#install-chrome), installed | 157.0.8103.39 | `389b9e21de9a520a6e24ba807ee8760409ccc837457bbcc460d2fdce0d5e8df5` | None |

All of them are stable Chrome signed by Google, so what they send needs no correcting. Each is [the build to record](#which-build): the newest build of its Chrome Release that the release feed marks as `pinnable`, which is what the server answers with. The 155 and 156 builds were checked on 2026-11-06 for hash, signature and version, and [recorded](#chrome-155-and-156) that day. On 2026-11-07 the server still named all three builds and these installers, with the hashes above, and [sessions with that day's seed](#the-seed-of-2026-11-07) gave the Baselines byte for byte. On 2026-11-12 it named the same 155 and 156, and a newer build for the pin of 157, which [is not recorded](#which-build). The [Baselines of the Script Fingerprint](#its-baselines) come from these three builds.

A recording of an older Chrome Release gets the seed of the day it is recorded, as every installation of that Chrome Release does on that day. Each Chrome Release gets [its own cut](#their-variations-seeds) of that seed.

[Chrome for Testing](#chrome-for-testing) is only the fallback, for a Chrome Release the server no longer answers for.

## Chrome 157

Build 157.0.8103.39, recorded on 2026-11-05 and 2026-11-06 on Windows 11 build 26300, with a Windows display language other than English. `http1.json`, `http2.json` and `http3.json` in `tests/baselines/157` come from the first session. The [Recording Cases](#the-recording-cases) came a day later.

Five sessions from new user data directories gave identical normal forms for all four **Request Kinds** over all three protocols. One of them used `-NoDebuggingPort`, so the debugging port leaves no trace on the wire.

On 2026-11-06, with the same seed, four sessions from a Chrome [unpacked](#an-older-chrome-release) from the same installer gave those normal forms too, so unpacking changes nothing on the wire. So did three of four more from the installed Chrome. The fourth drew the field trial below.

The field trials of the first five do differ, with no effect on the normal form:

| Field trials | Differ between | Why |
|---|---|---|
| `HttpCacheZstdCompression`, `PervasiveSharedDictionaries`, `PrioritizeMainFrameNavigationNetworkResponse`, `PrioritizeResizeTaskRunnerOnStartupStudy`, `PrivateAiCloudflareProxy`, `ServiceWorkerRaceNetworkRequestDeprecateTwoPhaseWrite`, `VariationsFeatureAccessLogging` | User data directories | Permanent consistency: a new directory is a new client |
| `OptimisticDnsForTcp`, `ReduceMojoURLLoaderFactoryCloning` | Any two starts of Chrome | Session consistency: Chrome draws them at each start, which is why `chrome.txt` has one list per protocol |

One field trial does reach the normal form: `IncreaseAmplificationFactor`, with the feature `TryQuicByDefault`. In the seeds of these sessions it took 3 of the 100 slots of a layer, so about 3% of user data directories had it, and then each start of Chrome drew one of three groups. Those set `google_connection_options` to `["8AFF", "ORIG"]`, `["5AFF", "ORIG"]` or the usual `["ORIG"]`. One directory of the 13 here had it, and its HTTP/3 start drew `8AFF`.

In the seed of 2026-12-16, whose serial number names `20261216-010032.379000`, it takes 60 of the 100 slots, in all three Chrome Releases. So 60% of new user data directories have it, and each start from one of them draws one of two groups, half and half: `EnabledWithIncreasedAmplificationFactor5_20261215_STABLE_30`, which sends `["5AFF", "ORIG"]`, and `Control_20261215_STABLE_30`, which sends the usual `["ORIG"]`. So 30% of starts send `5AFF`, and 70%, those of the control group among them, send the usual option.

A Baseline holds what most installations send. So if a session's HTTP/3 normal form has such an option, and `chrome.txt` shows that group under that file, record another session and leave that one out. Leave it out too if `chrome.txt` shows either group under any file: its next start can draw the other one. With the seed of 2026-12-16, that makes two or three sessions for each that counts. The study applies from 146.0.7680.71, and in that seed from 150.0.0.0, so this goes for Chrome 155 and 156 too.

Another reaches the wire where no normal form can show it. `IncreaseHttp3Usage`, with the feature `ConfigureQuicHints`, is in every `chrome.txt` here, and it tells Chrome that `google.com` and `www.google.com` speak QUIC before either has sent an Alt-Svc. The capture server is neither of them, so [`native/network_session_configurator.cc`](../native/network_session_configurator.cc) states this by hand.

What can still move without a new Chrome Release is in [capture.md](capture.md#what-can-differ-between-chrome-installations).

## Chrome 155 and 156

Builds 155.0.8059.85 and 156.0.8078.80, [unpacked](#an-older-chrome-release), recorded on 2026-11-06 on the same Windows machine as Chrome 157. `http1.json`, `http2.json` and `http3.json` in `tests/baselines/155` and `tests/baselines/156` come from the first session of each. The [Recording Cases](#the-recording-cases) came later that day.

Five sessions of each Chrome Release, from new user data directories, gave identical normal forms for all four **Request Kinds** over all three protocols. None of the ten drew [the field trial that reaches the wire](#chrome-157).

### What differs from Chrome 157

Only `sec-ch-ua` and `User-Agent`, in every Request Kind over every protocol. That is 24 fields per Chrome Release. Everything else in the normal form is the same, including the ClientHello with `trust_anchors`, the HTTP/2 preface, the QUIC parameters and the order of the headers. So [their Personas](persona.md#what-differs-between-chrome-releases) differ in those two lines only.

| Chrome | `sec-ch-ua` | `User-Agent` has |
|---|---|---|
| 155 | `"Google Chrome";v="155", "Chromium";v="155", "Not(A:Brand";v="24"` | `Chrome/155.0.0.0` |
| 156 | `"Not:A-Brand";v="8", "Chromium";v="156", "Google Chrome";v="156"` | `Chrome/156.0.0.0` |
| 157 | `"Not-A.Brand";v="99", "Google Chrome";v="157", "Chromium";v="157"` | `Chrome/157.0.0.0` |

### Their variations seeds

Each Chrome Release gets its own seed. The server cuts them from one seed by milestone. All three carry the version `20261105-010033.555000-production`:

| Chrome | Studies | Bytes |
|---|---|---|
| 155 | 632 | About 237,880 |
| 156 | 620 | 229,296 |
| 157 | 586 | 209,169 |

Every study in a newer seed is in the older seeds, byte for byte, and all three have the same layers. What an older seed has on top are the studies with a `max_version` below the next Chrome Release, so the server drops a study once a Chrome Release is past it. It does not drop a study for its `min_version`, which Chrome itself applies: 70 studies in 155's seed start after 155.

So what Chrome 157 showed does not simply carry over, because the older seeds have 46 and 34 more studies. Those whose names have to do with the network are in `chrome.txt` and [below](#their-field-trials). Of the others, two come near the network: `RestrictLinkHeaderOnSubresource`, about `Link` response headers, which the capture server does not send, and `PqcCupSigning`, about signing update checks, which do not go to the capture server.

`IncreaseAmplificationFactor` is one of the shared studies, so what [Chrome 157](#chrome-157) shows about it holds here too. It has the same groups, the same `quic_options` and the same slots of its layer.

The serial number in `chrome.txt` can differ between sessions of one Chrome Release, in the part before the `#`. The studies stay the same when it does. The `chrome.txt` files in the repository now come from [a later seed](#its-baselines).

### Their field trials

Sessions differ in the same way as those of Chrome 157, with no effect on the normal form:

| Field trials | Differ between | Chrome Release |
|---|---|---|
| `OptimisticDnsForTcp`, `ReduceMojoURLLoaderFactoryCloning` | Any two starts of Chrome | Both |
| `PervasiveSharedDictionaries`, `SafeBrowsingWaitForDnsForRealTimeLookup`, `ServiceWorkerRaceNetworkRequestDeprecateTwoPhaseWrite` | User data directories | Both |
| `HttpCacheZstdCompression`, `VariationsFeatureAccessLogging` | User data directories | 155 |
| `PageActionsPrioritySelector`, `PrioritizeResizeTaskRunnerOnStartupStudy` | User data directories | 156 |

These apply to the older Chrome Releases and never appeared in the 10 sessions of stable Chrome 157 whose `chrome.txt` we compared, because their `max_version` comes before 157.0.8103.39 or before the 156 build. The normal form shows no trace of them, since it is Chrome 157's but for the two headers:

| Field trial | `max_version` | Chrome Release |
|---|---|---|
| `CdmServicePriorityElevation` | 157.0.8096.0 | 155 and 156 |
| `HttpsFirstBalancedModeAutoEnableDesktop` | 157.0.8093.0 | 155 and 156 |
| `IgnoreQuicCryptoConfigMemoryPressure` | 157.0.8089.0 | 155 and 156 |
| `EnforceP2PSocketPortRestrictionsKillSwitch` | 156.0.8061.0 | 155 |
| `KillSwitch_SearchNavigationPrefetch` | 156.0.8076.0 | 155 |
| `WebRTC-MediaTaskQueuePriorities` | 156.0.8073.999 | 155 |

`IncreaseHttp3Usage` is the same in all three: the group `EnabledWithConfigureMinimalQuicHints`, with `quic_hints` naming `google.com` and `www.google.com` on port 443, under each protocol in each `chrome.txt`. So [the hints](#chrome-157) that [`native/network_session_configurator.cc`](../native/network_session_configurator.cc) states hold for Chrome 155 and 156 as well.

Five directories are few for a field trial as rare as `IncreaseAmplificationFactor` was then, so another rare one could still be there. The check on each session's HTTP/3 normal form stays.

## The Recording Cases

`tests/baselines/RELEASE/cases` comes from the first of three sessions of each Chrome Release, recorded on 2026-11-06 through `record.ps1` with [the same builds](#where-each-chrome-release-comes-from), on the same Windows machine, windowed.

The three sessions of each Chrome Release gave identical normal forms in all nine files, and none drew [the field trial that reaches the wire](#chrome-157). In each, `http1.json`, `http2.json` and `http3.json` came out byte for byte the same as the Baselines already there, so neither the extended kit nor a newer seed moved them. The checks in [`tests/capture/test_chrome.py`](../tests/capture/test_chrome.py) that only read a recording hold for all nine sessions, so each case is what it says it is in windowed Chrome too.

A connection looks the same in every file of a protocol. `tls`, `quic`, `http2` and `http3` are the same in a main file, in its file in `cases` and, over HTTP/1.1 and HTTP/2, in the file through the proxy. So the cases differ from each other in their requests only.

### Documents

`tests/baselines/RELEASE/documents` holds [the cases of documents](capture.md#documents), the Request Kinds that M8's pages make. It comes from the first of two whole sessions of each Chrome Release, recorded on 2026-11-14 through `record.ps1` with [the same builds](#where-each-chrome-release-comes-from) on the same machine, windowed: 157.0.8103.39 installed, and 155 and 156 unpacked. That day the update server still named 155.0.8059.85 and 156.0.8078.80, with the installers in that table, and 157.0.8103.79 for the pin of 157, which [is not recorded](#which-build). The wire's Parity Checks read it beside `cases`, and [replay its cases](parity.md#what-a-session-cannot-replay-of-a-document) through a Session. The same sessions recorded [the Script Fingerprint's later cases](#the-script-fingerprint).

- **The new cases.** Both sessions of each Chrome Release gave the same three normal forms, and the checks of [`tests/capture/test_chrome.py`](../tests/capture/test_chrome.py) that only read a recording held for all six. Chrome asked for `/favicon.ico` in every run. No session drew [the field trial that reaches the wire](#chrome-157).
- **What was there before.** In all six sessions, the thirteen normal forms of the wire and `script/page.json` were byte for byte the Baselines already there, so neither the runs of documents nor a newer seed moves them. All 21 normal forms of a session were the same in both sessions of its Chrome Release. [The check of hidden values](capture.md#the-form-of-a-hidden-value) passed for all six, with 600 values in 16 raw recordings, as before, because these runs carry no hint. Its check of [the Script Fingerprint's values](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all five cases of each session.
- **The order.** Over HTTP/2 and HTTP/3, `order` is the same in all three Chrome Releases: `document_style`, `document_preload_style`, `document_preload_script`, `document_preload_font`, `document_script`, `document_image`, `document_style_body`, `document_preload_image`, `document_image_small` and `document_script_deferred`.

The cases of JSON and text modules, `module_json` and `module_text`, came later, on 2026-11-19, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261118-090034.726000`:

- **What was there before.** In all six sessions, the 18 other normal forms came out byte for byte the Baselines already there, and the three of documents differed from them only in the two new cases. So `documents` now comes from the first of these sessions of each Chrome Release, with 60 cases in each file. Both sessions of each Chrome Release gave the same 21 normal forms, the checks of [`tests/capture/test_chrome.py`](../tests/capture/test_chrome.py) that only read a recording held for all six, and the check of hidden values passed for all six.
- **Chrome 155.** It has no text modules: its `import()` of one rejects before any request, so its `module_text` is `refused`. `RequestKind.MODULE_TEXT` comes with the Chrome 158 run, when the Supported Window becomes 156-158, by the owner's choice of 2026-11-19, and until then [no check replays the case](parity.md#what-a-session-cannot-replay-of-a-document).
- **Sessions left out.** Chrome 157 took five new user data directories for its two, because three drew `Enabled_20261116` of `UniversalOptOutSettings` ([the Script Fingerprint](#the-script-fingerprint)), and the two it kept drew `Control_20261116`. A session of Chrome 156 drew [the field trial that reaches the wire](#chrome-157), `5AFF` and `8AFF` in its HTTP/3 normal forms, which were otherwise the other sessions', so a third session replaced it. The first round that day, with the seed `20261118-010038.534000`, had stopped at Chrome 155, whose static import of a text module failed the whole module script of the page, so the page takes the text module with `import()` now, whose request carries a static import's lines but for the path.

The cases of a `link` with `rel="prefetch"`, `prefetch` and `prefetch_cross_site`, came after those, on 2026-11-19, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the same seed:

- **What was there before.** In all six sessions, the 18 other normal forms came out byte for byte the Baselines already there, and the three of documents differed from them only in the two new cases, but for one session of Chrome 156, below. So `documents` now comes from the first of these sessions of each Chrome Release, with 62 cases in each file. The new cases were the same in both sessions of each Chrome Release, and in all three Chrome Releases but for `User-Agent` and `sec-ch-ua`, and `machine_forms` passed for all six.
- **The new cases.** Both go with `Sec-Purpose: prefetch`, the `Accept` of a navigation and `Priority: u=4, i`, in mode `no-cors` to the destination `empty`. The one of another site has `Sec-Fetch-Storage-Access: active`, and only the page's origin as `Referer`.
- **Sessions left out.** Chrome 157 took 15 new user data directories for its second session: 13 drew `Enabled_20261116` of `UniversalOptOutSettings`, and two got a newer seed, `20261118-170107.670000`, whose `FencedFramesDeprecation` put them in a new group, `DisabledLaunch`, which the script stops at too. The second session of Chrome 156 sent later `PRIORITY` frames on the streams of `document_image_small` and `document_script_deferred`, as Chrome raises an image's priority once layout puts it in the viewport while its stream is still open. Its first session, which `documents` comes from, sent none, as the Baselines before had none.

The cases of XSLT, `xslt_import`, `xslt_include`, `xslt_document` and `xslt_processing_instruction`, came after those, on 2026-11-29, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261124-121535.280000`:

- **What was there before.** In all six sessions, the 13 normal forms of the wire came out byte for byte the Baselines already there, and the three of documents differed from them only in the four new cases. So `documents` now comes from the first of these sessions of each Chrome Release, with 66 cases in each file. Both sessions of each Chrome Release gave the same 21 normal forms, and `machine_forms` passed for all six. The five files of `script` of Chrome 155 and 156 came out byte for byte too.
- **The new cases.** A sheet that an XSLT style sheet imports or includes, and the one that an XML document's processing instruction names, go in mode `same-origin` to the destination `xslt` with `Accept: text/css,*/*;q=0.1`: the imports and includes, which a script waits for, with `Priority: u=0`, and the processing instruction's with `u=1`. What `document()` reads goes as a `fetch()` in mode `same-origin` does, with `Accept: */*`, to the destination `empty`, with `u=0, i`. The four differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Chrome 157.** Every new user data directory of Chrome 157 drew `DisabledLaunch` of `FencedFramesDeprecation` from that seed, 23 of 23, which takes Fenced Frames away: the global object has no `Fence`, `FencedFrameConfig`, `HTMLFencedFrameElement` or `fence`, nor their prototypes, and nothing else of the Script Fingerprint changes. `record.ps1` stops at that group, so the two sessions of Chrome 157 let it through, by a change to a copy of the script that is not in the repository, with any other group still stopping a session. Their 13 normal forms of the wire came out byte for byte the Baselines already there, so the wire does not depend on Fenced Frames, and only their `documents` are Baselines: `script` stays that of [the Script Fingerprint's sessions](#its-baselines). Of the three directories that they took, one also drew `Enabled_20261116` of `UniversalOptOutSettings`, which stopped it.

The cases of hyperlink auditing, `ping` and `ping_cross_site`, and of `EventSource`, `event_source`, `event_source_cross_site`, `event_source_reconnect`, `event_source_credentials` and `worker_event_source`, came after those, on 2026-11-30, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the same seed as XSLT's:

- **What was there before.** In all six sessions, the 13 normal forms of the wire came out byte for byte the Baselines already there, and the three of documents differed from them only in the seven new cases. So `documents` now comes from the first of these sessions of each Chrome Release, with 73 cases in each file. Both sessions of each Chrome Release gave the same 21 normal forms, and `machine_forms` passed for all six. The five files of `script` of Chrome 155 and 156 came out byte for byte too.
- **The new cases.** A ping is a POST of `PING`, four bytes, as `text/ping`, with `Cache-Control: max-age=0`, `Ping-To`, the URL that the link goes to, and `Origin`, in mode `no-cors` to the destination `empty`, with `Priority: u=4, i` and no `Referer`. The one to the page's own origin has `Ping-From`, the page's URL, and the one to another site has none, and has `Sec-Fetch-Storage-Access: active`. The two differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **The cases of `EventSource`.** Its request is a GET with `Accept: text/event-stream`, of cache mode `no-store`, so that //net's `Pragma: no-cache` and `Cache-Control: no-cache` come first, in mode `cors` to the destination `empty`, with `Priority: u=1, i`. The one to another site and the one with `withCredentials` to the same site have `Origin`, and the second request of the stream to another site, after the stream ended, has `Last-Event-ID` after it, `event_source_reconnect`. The one with `withCredentials` sends the cookie. The classic worker's carries no client hints, and names the worker's script as `Referer`. The five differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Chrome 157.** As for XSLT, both new user data directories of Chrome 157 drew `DisabledLaunch` of `FencedFramesDeprecation`, and both sessions let it through by the same copy of the script, with any other group still stopping a session. None drew another group that stops one. Their `script` came out byte for byte that of XSLT's sessions of Chrome 157, and only their `documents` are Baselines.

The cases of the frames of `object` and `embed` elements, `frame_object`, `frame_object_cross_site`, `frame_embed` and `frame_embed_cross_site`, came after those, on 2026-12-03, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261202-170049.887000`:

- **What was there before.** In all six sessions, the 13 normal forms of the wire came out byte for byte the Baselines already there, and `machine_forms` passed for all six. So `documents` now comes from one of these sessions of each Chrome Release, with 77 cases in each file, whose cases from before came out byte for byte, `order` included: the first of Chrome 156 and 157, and the second of Chrome 155, as below.
- **The new cases.** Their navigations carry an iframe's lines but for `Sec-Fetch-Dest`, `object` and `embed`, as Chrome's browser takes the destination from the element that holds the frame. The four differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Differences between sessions.** The second session of Chrome 157 and the first of Chrome 155 sent later `PRIORITY` frames on the streams of `document_image_small` and `document_script_deferred` over HTTP/2, as a session of Chrome 156 did on 2026-11-19. The first of Chrome 155 also drew [the field trial that reaches the wire](#chrome-157), `8AFF` in its HTTP/3 normal forms, so its second session is the one that `documents` comes from.
- **Chrome 157.** As for XSLT, both sessions of Chrome 157 drew `DisabledLaunch` of `FencedFramesDeprecation`, which `record.ps1` stops at, and let it through by a copy of the script that is not in the repository and that lets that group alone through, with any other group still stopping a session. Their 13 normal forms of the wire came out byte for byte the Baselines already there, and only their `documents` are Baselines.

The cases of SVG's `feImage` and `use` elements, `svg_fe_image` and `svg_use`, came after those, on 2026-12-05, from whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261204-170053.232000`:

- **What was there before.** In the sessions kept, the 13 normal forms of the wire came out byte for byte the Baselines already there, and the three of documents differed from them only in the two new cases, `order` included. `machine_forms` passed for every whole session. So `documents` now comes from one session of each Chrome Release, with 79 cases in each file: the first of Chrome 155 and 157, and the seventh of Chrome 156, as below. Both sessions of Chrome 155 gave the same 21 normal forms, and the five files of `script` of Chrome 155 and 156 came out byte for byte too.
- **The new cases.** An `feImage`'s request carries `document_image`'s lines but for the path, `Referer`, which names the start page that holds the element, and its priority, the lowest of an image: `Priority: i` and the weight 147, where `document_image` has `u=2, i` and 183. The request of a `use` element for another document differs from the `feImage`'s only in `Sec-Fetch-Mode: same-origin`, with no `Origin`. The two differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Chrome 156.** It took seven sessions. The first stopped at the documents over HTTP/3, whose ordered requests came over two QUIC connections, as Chrome sometimes opens a second one in the middle of a page. The second gave another `order` over HTTP/2. The next four drew [the field trial that reaches the wire](#chrome-157), `5AFF` and `8AFF` in their HTTP/3 normal forms, which were otherwise the Baselines. The seventh drew none of these, and `documents` comes from it.
- **Chrome 157.** As for XSLT, both sessions drew `DisabledLaunch` of `FencedFramesDeprecation`, which `record.ps1` stops at, and let it through by a copy of the script that is not in the repository and that lets that group alone through. Their `script` differed from the Baselines only in Fenced Frames, and only their `documents` are Baselines. The second also drew the field trial that reaches the wire, so `documents` comes from the first, whose 13 normal forms of the wire came out byte for byte. Both drew `Control_20261116` of `UniversalOptOutSettings`, which `record.ps1` lets through, and no request of any session carried `Sec-GPC`.
- **The field trial that reaches the wire.** In this seed its groups name `20261201_STABLE_10`, and five of the eleven new user data directories drew it, four of Chrome 156 and one of Chrome 157, far more than the 3% of [before](#chrome-157).

The cases of forms that POST into frames, `iframe_form_urlencoded`, `iframe_form_multipart`, `iframe_form_text` and `iframe_form_cross_site`, came on the same day, 2026-12-05, from two more whole sessions of each Chrome Release through `record.ps1`, whose flow had no `svg` cases, with the same builds on the same machine, windowed, and the seed whose serial number names `20261204-170053.232000`:

- **What was there before.** In all six sessions, `machine_forms` passed, and the 13 normal forms of the wire came out byte for byte the Baselines already there, but for the two sessions below that drew the field trial that reaches the wire. Their 77 cases from before came out byte for byte those of the `svg` sessions above, `order` included, so each file of `documents` holds the 79 cases of the `svg` session of its Chrome Release and the four new ones of one of these sessions, the second of Chrome 155 and the first of Chrome 156 and 157, 83 cases in all. The two flows change different pages, and a run of the merged flow in Chrome for Testing 157 on the Mac gave each of the 83 cases the header names, `Referer`, `Origin` and `Sec-Fetch-*` of the Baselines, and the `order` that the same Chrome gives for the flow of the `svg` sessions alone. No session sent a header that the Baselines lack, `Sec-GPC` above all.
- **The new cases.** A script submits each form into a frame of its own, with no user activation, as a Page submits it. Each adds to the lines of `frame_same_origin` exactly what a body adds to a top-level form's: `Content-Length`, `Cache-Control: max-age=0`, `Content-Type` and `Origin`, each in the place it has in `navigation_form_urlencoded`, in all three Chrome Releases, both sessions and over all three protocols. So each Persona's `iframe` takes its body from its own Chrome Release's recording ([the Persona](persona.md#the-file)). They go with no `Sec-Fetch-User`, and the one to another site has `Sec-Fetch-Storage-Access: active`, as `frame_cross_site` has.
- **Differences between sessions.** The first of Chrome 155 and the second of Chrome 157 drew [the field trial that reaches the wire](#chrome-157), `5AFF` in their HTTP/3 normal forms, so `documents` comes from the other session of each.
- **Chrome 157.** As before, both sessions of Chrome 157 drew `DisabledLaunch` of `FencedFramesDeprecation` and let it through by the copy of the script that is not in the repository, which lets that group alone through, with any other group still stopping a session. Two more user data directories, the first of each session, drew `Enabled_20261116` of `UniversalOptOutSettings`, a study of the privacy signal that may change what requests carry, and were left out, as that group stops a session there too.

The cases of the images of `object` and `embed` elements of an image's type, `object_image` and `embed_image`, came after those, on 2026-12-07, from whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seeds whose serial numbers name `20261206-030029.663000`, for both sessions of Chrome 155 and 156 and the first of Chrome 157, and `20261207-010031.921000`, for the other three of Chrome 157:

- **What was there before.** In the sessions kept, the 13 normal forms of the wire came out byte for byte the Baselines already there, and `machine_forms` passed for every whole session. Both sessions of Chrome 155 and of Chrome 156 gave the same 21 normal forms, whose three of documents differed from the Baselines only in the two new cases, `order` included, and whose five files of `script` came out byte for byte. So `documents` now comes from one session of each Chrome Release, with 85 cases in each file: the first of Chrome 155 and 156, and the fourth of Chrome 157, as below.
- **The new cases.** Each carries `svg_fe_image`'s lines, the lowest priority of an image among them, but for the path, `Accept: */*` where an image has its list of image types, `Sec-Fetch-Dest: object` or `embed`, and `Referer`, which names the page that holds the element. The two differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`, and they were the same in all eight sessions.
- **Chrome 157.** It took four sessions. The first two gave another `order` over HTTP/2, `document_script` before `document_preload_script` in one and `document_preload_font` before both in the other, and the first of them also drew [the field trial that reaches the wire](#chrome-157), `5AFF` and `8AFF` in its HTTP/3 normal forms. Of two more, the first drew that field trial too, and the second gave the Baselines' `order` and wire, so `documents` comes from it. All four drew `DisabledLaunch` of `FencedFramesDeprecation`, which `record.ps1` stops at, and let it through by the copy of the script that is not in the repository, which lets that group alone through; their `script` differed from the Baselines only in Fenced Frames, and only their `documents` are Baselines. Two more user data directories, before the second session, drew `Enabled_20261116` of `UniversalOptOutSettings` and were left out, as that group stops a session; the four kept drew `Control_20261116`.

The cases of a `link` with `rel="preload"` and `as="track"`, `preload_track` and `preload_track_cross_site`, came after those, on 2026-12-10, from two whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261209-170050.561000`:

- **What was there before.** In the sessions kept, the 13 normal forms of the wire came out byte for byte the Baselines already there, and `machine_forms` passed for every whole session. Their three of documents differed from the Baselines only in the two new cases, `order` included, and the five files of `script` of Chrome 155 and 156 came out byte for byte. So `documents` now comes from one session of each Chrome Release, with 87 cases in each file: the first of Chrome 155 and 157, and the second of Chrome 156, as below. Both sessions of Chrome 155 and of Chrome 157 gave the same 21 normal forms.
- **The new cases.** The one of the page's origin carries `document_preload_image`'s lines, the lowest priority of an image among them, `Priority: i` and the weight 147, but for the path, `Accept: */*` and `Sec-Fetch-Dest: track`. The one of another site goes in mode `cors`, as its `crossorigin` asks, with `Origin` and only the page's origin as `Referer`. The two differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Chrome 156.** Its first session drew [the field trial that reaches the wire](#chrome-157), `5AFF` in its HTTP/3 normal forms, which were otherwise the Baselines, so `documents` comes from the second.
- **Chrome 157.** That seed put every new user data directory of Chrome 157 in `EnabledLaunch` of `UniversalOptOutSettings`, 12 of 12 that day before these sessions: a launch group, which every installation of Chrome 157 gets, and which gives every page `navigator.globalPrivacyControl` ([#662](https://github.com/darionxt/mitto/issues/662)). `record.ps1` stops at that group, so, on the owner's word and once, both sessions of Chrome 157 let it through by a copy of the script that is not in the repository and that lets exactly that group and `DisabledLaunch` of `FencedFramesDeprecation` through, with any other group still stopping a session. Both drew both groups. Their `script` differed from the Baselines only in Fenced Frames and in `navigator.globalPrivacyControl`, `false`, which the page, each frame and the worker gained, with its getter on `Navigator.prototype` and on `WorkerNavigator.prototype`. Their 13 normal forms of the wire came out byte for byte, no request carried `Sec-GPC` or any other header name that the Baselines lack, and only their `documents` are Baselines.

The cases of `stale-while-revalidate`, `stale_revalidation_image` and `stale_revalidation_script`, came on the same day, 2026-12-10, from two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the same seed as the track cases':

- **What was there before.** In all six sessions, the 13 normal forms of the wire came out byte for byte the Baselines already there, and `machine_forms` passed for all six. Their three of documents differed from those of the track cases' sessions only in the two new cases, `order` included, and the five files of `script` of Chrome 155 and 156 came out byte for byte. So `documents` now comes from the first of these sessions of each Chrome Release, with 89 cases in each file. Both sessions of each Chrome Release gave the same 21 normal forms.
- **The new cases.** Each is the revalidation of a response that the HTTP cache holds within its `stale-while-revalidate` time, which a later request of the page took stale. It carries `document_image`'s or `document_script`'s lines but for the path, `If-None-Match` after `Accept-Language`, and the priority, the lowest of all for both: `Priority: u=4, i` and the weight 110, as Blink sends a revalidation as a raw resource's request at the lowest priority. The two differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Chrome 157.** As for the track cases, both sessions drew `EnabledLaunch` of `UniversalOptOutSettings` and `DisabledLaunch` of `FencedFramesDeprecation`, and let them through, on the owner's word and once, by the same copy of the script. Their `script` differed from the Baselines only in Fenced Frames and in `navigator.globalPrivacyControl`, as the track cases' did. Their 13 normal forms of the wire came out byte for byte, no request carried `Sec-GPC` or any other header name that the Baselines lack, and only their `documents` are Baselines.

The cases of the frames of a frameset, `frame_frameset`, `frame_frameset_cross_site` and `frame_frameset_form`, came on 2026-12-31, from whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, windowed, and the seed whose serial number names `20261218-114224.623000`:

- **What was there before.** In the two sessions kept of each Chrome Release, the 13 normal forms of the wire, those of style and clicks and the five files of `script` came out byte for byte the Baselines already there, and `machine_forms` passed for every session. Their three of documents differed only in the three new cases, `order` included. The two sessions of each Chrome Release gave the same files byte for byte. So `documents` now comes from the first session kept of each, with 92 cases in each file.
- **The new cases.** Each is an iframe's request but for the path, `Referer`'s path and `Sec-Fetch-Dest: frame`, in all three Chrome Releases and over all three protocols: `frame_frameset` as `frame_same_origin`, `frame_frameset_cross_site` as `frame_cross_site`, and `frame_frameset_form` as `iframe_form_urlencoded`. The three differ between Chrome Releases only in `User-Agent` and `sec-ch-ua`.
- **Sessions left out.** 10 of the 16 sessions. Eight drew [the field trial that reaches the wire](#chrome-157), five of Chrome 155 and three of 156. Two more of 156 sent the later `PRIORITY` frames on the streams of `document_image_small` and `document_script_deferred` over HTTP/2 that sessions before them sent too.
- **Chrome 157.** Neither session stopped at a group of [the studies that change what a page sees](#the-script-fingerprint).

The seed's serial numbers name `20261113-170055.076000`, a newer seed than the one of 2026-11-12 that `chrome.txt` names. So `chrome.txt` stays that of [the Script Fingerprint's sessions](#its-baselines): the Personas' `page_features` come from the seed it names, and [step 6 of a run](releasing.md#6-write-the-persona-data) compares the two. The field trials of these sessions are here instead.

Field trials differed between sessions as before, with no effect on any normal form. `BackForwardCacheCCNSIgnoreUnchangedCookies`, about the back/forward cache, puts each user data directory in one of its groups: these six drew `Launch_20261016`, `Holdback_20261016` and `Enabled_20261016`. All of them gave the same `navigation_history_back`, because Chrome keeps no page in that cache whose scripts got a `no-store` answer, and the page that the traversal goes back to is one ([capture.md](capture.md#documents)). `NetworkQualityEstimatorAsyncNotifyHeadersReceived/Enabled_20261105`, which one session of Chrome 156 [drew on 2026-11-12](#its-baselines), was in three of the six directories, both of Chrome 156 and one of Chrome 157. `OptimisticDnsForTcp`, `PreconnectManagerDirectFastPath` and `CacheGurlSchemeIsHttpOrHttpsResult` differed between starts.

Before these, on 2026-11-13, two whole sessions with the installed Chrome 157.0.8103.39 tried the cases of that day. The thirteen files of the wire and `script/page.json` came out byte for byte the Baselines in `tests/baselines/157`, so [the clicker's gesture for its click alone](capture.md#record-a-client) does not move them. In headless Chrome 157.0.8103.51 on macOS, the three normal forms differed from those only in `User-Agent`, `sec-ch-ua-platform` and `Accept-Language`, which follow the operating system and the locale, and had the same `order`.

#### What differs between Chrome Releases in a document's requests

Only `sec-ch-ua` and `User-Agent`, with [the values above](#what-differs-from-chrome-157), and `module_text`, which Chrome 155 refuses. Each of the three files has 92 cases, all with `User-Agent` and all but seven with `sec-ch-ua`. That is 276 fields of `User-Agent` and 255 of `sec-ch-ua` per Chrome Release, and three fewer of each for Chrome 155, whose `module_text` has neither. The seven without are the preflight and what a worker asks for: the scripts of the classic worker and the module worker, `importScripts()`, the `fetch()` of the classic worker and of the worker from a `blob:` URL, and the classic worker's `EventSource`. Everything else is the same in all three, `order` included.

### Style and clicks

`tests/baselines/RELEASE/style` and `tests/baselines/RELEASE/clicks` hold [the cases of style](capture.md#style) and [those of clicks](capture.md#clicks). A session records them with no step of its own, after the documents: `record.ps1` takes their runs from `runs.json` as it takes the others, and the server's clicker clicks their pages as a mouse does, through the `Input` domain ([capture.md](capture.md#record-a-client)). The window that the last click opens closes itself once it has asked for the run's last path, so the script closes Chrome's one window, as after any run.

They come from [the sessions of 2026-12-16](#the-sessions-of-2026-12-16): 18 cases of style and three of clicks in each file, the same in both sessions of each Chrome Release, and in all three Chrome Releases but for `User-Agent` and `sec-ch-ua`. The wire's Parity Checks read them beside `cases` and `documents`, and skip each case until [a Page makes it](parity.md#what-only-a-page-makes-of-style-and-clicks).

### What differs between Chrome Releases

Only `sec-ch-ua` and `User-Agent`, with [the values above](#what-differs-from-chrome-157).
 Over the six files in `cases` from that day that is 76 fields of `sec-ch-ua` and 82 of `User-Agent` per Chrome Release. Plain HTTP and a `CONNECT` have no `sec-ch-ua`, so they differ in `User-Agent` alone.

### Their seed

Version `20261106-010110.492000-production`, a day newer than [the one above](#their-variations-seeds), with 630, 618 and 584 studies for Chrome 155, 156 and 157. All sessions of a Chrome Release got the same bytes. `IncreaseHttp3Usage` is the same group as before in all of them.

Field trials differ between sessions as they did before, with no effect on the normal form. These are new in that list: `PrioritizeResizeTaskRunnerOnStartupStudy` and `WinSboxCsrssLockdown` between user data directories and `CacheGurlSchemeIsHttpOrHttpsResult` between starts in Chrome 155, `SearchPrefetchHighPriorityPrefetches` between user data directories in Chrome 156, and `PreconnectManagerDirectFastPath` between starts in Chrome 157.

### Client hints

`cases/client_hints_http1.json`, `cases/client_hints_http2.json`, `cases/client_hints_http3.json` and `cases/client_hints_plain_http.json` come from the first of three later sessions of each Chrome Release, recorded on 2026-11-07, on the same machine with the same builds and the same seed. So did `chrome.txt`, until [the Script Fingerprint's sessions](#its-baselines) replaced it.

The three sessions of each Chrome Release gave identical normal forms in all thirteen files, and none drew [the field trial that reaches the wire](#chrome-157). The nine files from before came out byte for byte the same in all nine sessions, so neither these runs nor another day moved them. The checks in [`tests/capture/test_chrome.py`](../tests/capture/test_chrome.py) that only read a recording hold for these cases in each Chrome Release. A connection looks the same here as in the main file of its protocol, so these cases too differ from the others in their requests only.

The values that [follow the machine](capture.md#what-stays-and-what-does-not) are `<machine>` in these files, and they differ from what [a Session claims](persona.md#what-they-say) on purpose. `sec-ch-ua-platform-version` is too, since [it was hidden](#the-platform-version-hidden) on 2026-11-08.

Between Chrome Releases these files differ only in `sec-ch-ua`, `User-Agent`, `sec-ch-ua-full-version` and `sec-ch-ua-full-version-list`:

| Chrome | `sec-ch-ua-full-version` | `sec-ch-ua-full-version-list` |
|---|---|---|
| 155 | `"155.0.8059.85"` | `"Google Chrome";v="155.0.8059.85", "Chromium";v="155.0.8059.85", "Not(A:Brand";v="24.0.0.0"` |
| 156 | `"156.0.8078.80"` | `"Not:A-Brand";v="8.0.0.0", "Chromium";v="156.0.8078.80", "Google Chrome";v="156.0.8078.80"` |
| 157 | `"157.0.8103.39"` | `"Not-A.Brand";v="99.0.0.0", "Google Chrome";v="157.0.8103.39", "Chromium";v="157.0.8103.39"` |

Over the four files that is 123 fields of `sec-ch-ua`, 125 of `User-Agent` and 42 each of the other two per Chrome Release.

The seed's version is the same as [the day before](#their-seed), and so is the part of its serial number after the `#`, so the studies have not changed. The part before the `#` has grown. `OptimisticDnsForTcp` is in the `chrome.txt` of some user data directories and in none of the starts of others, which goes beyond [what Chrome 157 showed](#chrome-157), and the normal form is the same in both.

### The platform version hidden

On 2026-11-08 `sec-ch-ua-platform-version` joined the hints that the normal form hides, because each Session claims [a Windows of its own](persona.md#which-windows). The Baselines were written again with that one value changed: `"19.0.0"` became `<machine>` 17 times in each of `cases/client_hints_http1.json`, `cases/client_hints_http2.json` and `cases/client_hints_http3.json`, of each Chrome Release, and nothing else changed. On the Windows machine, the normal forms of the first session of each Chrome Release that recorded [the client hints](#client-hints), with that line hidden the same way, are byte for byte the Baselines in all thirteen files.

[The check of hidden values](capture.md#the-form-of-a-hidden-value) passed on the raw recordings of all three of those sessions of each Chrome Release, and of the three of [the seed of 2026-11-07](#the-seed-of-2026-11-07): 600 values in 13 raw recordings for each, and every one of them in its form.

## The Script Fingerprint

A recording session records the [Script Fingerprint](capture.md#the-script-fingerprint) of a top-level page in the first start of Chrome after the variations seed has arrived, and then that of [each later Recording Case](capture.md#its-recording-cases), a frame of the page's origin, a `srcdoc` frame, a frame of another site and a dedicated worker, each in a start of its own, before the wire's runs, from the same user data directory. So a Baseline of it has the seed's field trials, as every installation does from its second start, and the seed changes what a page sees: in Chrome 157 `setAttributionReporting` goes from `XMLHttpRequest.prototype` and two lists of `document.featurePolicy` lose features, and in Chrome 155 and 156 Protected Audience goes too ([#207](https://github.com/darionxt/mitto/issues/207)).

Three studies of the seed of 2026-11-11 split what a page sees by user data directory, each with 1% of directories in a group of its own: `FencedFramesDeprecation`, which takes Fenced Frames away, `UniversalOptOutSettings`, which adds `navigator.globalPrivacyControl`, and `V8Turbolev`, which changes V8's compilers. A Baseline holds what most installations see, so the session stops when the directory drew another group than `Default` of one of them, and a new directory draws again. A later seed may split more, and `$PageStudies` in the script names those it checks.

With the seeds of 2026-11-18, whose serial numbers name `20261118-010038.534000` and `20261118-090034.726000`, Chrome 157 put none of thirteen new user data directories in `Default` of `UniversalOptOutSettings` on 2026-11-19: eight drew `Enabled_20261116`, and five `Control_20261116`. `Control_20261116` sees what `Default` did: each of the five gave a `script/page.json` byte for byte the Baseline. `Enabled_20261116` adds `navigator.globalPrivacyControl`, `false`. So the script took a `Control_` group of that study as it took `Default`, and still stopped at `Enabled_`.

From the seed of 2026-12-10, the two studies of Chrome 157 are launches, each with one group for every installation: `EnabledLaunch` of `UniversalOptOutSettings` adds `navigator.globalPrivacyControl`, and `DisabledLaunch` of `FencedFramesDeprecation` takes Fenced Frames away ([#662](https://github.com/darionxt/mitto/issues/662)). So `$PageStudies` names, for each study, the group that a Baseline comes from: those two, and `Default` of `V8Turbolev`. The script stops at any other group, `Default` and `Control_` of the two launches too, and, as `Everyone` beside the two launches says, at a directory of Chrome 157 or later in none of their groups, which would have a page without them: that points at another seed, not at the directory. Chrome 155 and 156 hold no group of either launch, and from that seed no Chrome Release of the three holds `V8Turbolev`, whose filter starts at 159.

Chrome 157.0.8103.39, installed, with the seed of 2026-11-12, on 2026-11-12: five sessions from new user data directories gave the same `script/page.json`, 1,333,321 bytes, byte for byte. Two of them were whole sessions, two stopped after the Script Fingerprint, and one had `-NoDebuggingPort`, so the fixed debugging port leaves no trace in a page. Each drew `Default` of all three studies. In the two whole sessions, all thirteen normal forms of the wire were byte for byte the Baselines in `tests/baselines/157`, so the page that comes first moves nothing on the wire. [The check of hidden values](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all five: 73 values in their forms, and none of the 23 values it looked for in the Normal Form.

### Its Baselines

`tests/baselines/RELEASE/script/page.json` comes from two whole sessions of each Chrome Release, recorded on 2026-11-12 through `record.ps1` with [the same builds](#where-each-chrome-release-comes-from) on the same machine: 157.0.8103.39 installed, [and not the build pinned that day](#which-build), and 155 and 156 unpacked. All six got the seed `20261112-010037.919000-production`, with 665, 653 and 619 studies for Chrome 155, 156 and 157. The variations server gave the same serial numbers the same day.

- **The Script Fingerprint.** Both sessions of each Chrome Release gave the same `script/page.json`, byte for byte: 1,326,747 bytes for Chrome 155, 1,326,906 for 156 and 1,333,321 for 157, the same file as the five sessions of Chrome 157 above. No session drew a group other than `Default` of the studies in `$PageStudies`, so none had to be recorded again. In Chrome 155 and 156 only `V8Turbolev` applies, because the filters of `FencedFramesDeprecation` and `UniversalOptOutSettings` start at 157, so `chrome.txt` names no group of those two. [The check of hidden values](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all six: 73 values in their forms, and none of the 23 values it looked for in the Normal Form.
- **The wire.** In all six sessions, the thirteen normal forms of the wire were byte for byte the Baselines already there, so they stay as they are, and no session drew [the field trial that reaches the wire](#chrome-157). Each Chrome Release's `chrome.txt` is now that of a session of these, with the seed above and the groups of `$PageStudies`. It is the first session's for Chrome 155 and 157, and the second's for 156. The first session of Chrome 156 drew `Enabled_20261105` of `NetworkQualityEstimatorAsyncNotifyHeadersReceived`, which turns on that feature of `//net` for 10% of user data directories, and leaves it off for the rest, as `//net` has it by default. Its fourteen normal forms were the same as the second session's, whose `chrome.txt` shows what most installations have. That is what [`native/feature_list.cc`](../native/feature_list.cc) takes from it.
- **The Persona data.** `uv run python -m tools.release page-features`, run that day once the sessions were in, evaluated the same seed, and so no longer said that the Baselines had another one. Its lists for each Persona were the same as with the seed of 2026-11-11, so only the seed in each Persona's `page_features` changed ([persona.md](persona.md#chrome-155-156-and-157)).

Field trials differed between the two sessions of each Chrome Release as they did on the wire before, with no effect on any normal form. New in that list are `PreloadActivationReportWithExtensionInterception` and `NetworkQualityEstimatorAsyncNotifyHeadersReceived`, between user data directories in Chrome 156.

On 2026-12-11, two more whole sessions of each Chrome Release through `record.ps1`, with the same builds on the same machine, recorded them again for [#662](https://github.com/darionxt/mitto/issues/662), and two more of Chrome 156 for its `chrome.txt`. All eight got the seed whose serial number names `20261210-170048.001000`:

- **The Script Fingerprint.** Both sessions of Chrome 157 drew `EnabledLaunch` of `UniversalOptOutSettings` and `DisabledLaunch` of `FencedFramesDeprecation`, the groups that `$PageStudies` names, which every installation of Chrome 157 gets from that seed, and gave the same five files. Against the Baselines of 2026-11-12, its `page.json` lost Fenced Frames, the interface objects `Fence`, `FencedFrameConfig` and `HTMLFencedFrameElement` with their prototypes, and `window.fence`, and gained `navigator.globalPrivacyControl`, `false`, a getter with no setter on `Navigator.prototype` right after `mediaSession`: 2,144 objects and 1,330,870 bytes now. Its `worker.json` gained the same getter on `WorkerNavigator.prototype` and no longer lists Fenced Frames among what the page has and a worker lacks. Each frame's file came out byte for byte, as it keeps what differs from `page.json`. Every session of Chrome 155 and 156, which neither study holds, gave the five files of the Baselines byte for byte. No session of the three named a group of `V8Turbolev`, whose filter starts at 159 in that seed. [The check of hidden values](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all eight.
- **The wire.** The first session of each Chrome Release gave the thirteen normal forms of the wire and the three of documents byte for byte the Baselines, so they stay as they are. The second of each drew [the field trial that reaches the wire](#chrome-157), `5AFF` or `8AFF` in one or more HTTP/3 normal forms, which were otherwise the Baselines. No request of any session carried `Sec-GPC`, which Chrome sends only with the setting on, off in a new profile.
- **`chrome.txt`.** It is the first session's for Chrome 155 and 157, and the third's for 156. The first two sessions of Chrome 156 each drew groups that few installations have: `Holdback_20261016` of `BackForwardCacheCCNSIgnoreUnchangedCookies`, 5%, and `Control_20261105` of `NetworkQualityEstimatorAsyncNotifyHeadersReceived`, 10%, in the first, and that `Control_20261105`, `Enabled_20261016` of the first study, 5%, and the field trial that reaches the wire in the second. The third and fourth drew the groups of most installations, and the same 21 normal forms as the first. The network part moved since 2026-11-12, with no normal form affected. Every installation now has `OptimisticDnsForTcp`, with `AdjustIPv6FallbackTime`, `EnableIntermediateDnsResults` and `IPv6FallbackBasedOnRTT`, `AdjustPreconnectRetryInterval`, `PervasiveSharedDictionaries` and `ServiceWorkerRaceNetworkRequestDeprecateTwoPhaseWrite`, and Chrome 155 and 156 `HttpCacheZstdCompression`, whose filter ends before 157.0.8103.39, which has it on by default. `SpeedUpClearSiteDataCacheDeletion`, from 156.0.8078.12, now splits user data directories half and half between `Enabled_20261209`, which turns `LogicalClearHttpCache` on, and `Control_20261209`, which turns it off. The `chrome.txt` of Chrome 156 and 157 drew `Enabled_20261209`, as [`native/feature_list.cc`](../native/feature_list.cc) had it then, and no Parity Check sees that feature, which is about what the HTTP cache does on `Clear-Site-Data`. A Session now leaves it off ([the features of `//net`](#the-features-of-net)).
- **The Persona data.** `uv run python -m tools.release page-features`, run that day with the same seed, gave Chrome 155 and 156 the lists they had, and Chrome 157 `GlobalPrivacyControlApi` on and `FencedFrames` and `FencedFramesAPIChanges` off, `FencedFrames` through `ResolveInvalidConfigurations()` ([persona.md](persona.md#chrome-155-156-and-157)).

On 2026-12-16, [two more whole sessions of each Chrome Release](#the-sessions-of-2026-12-16) recorded them again, with [the probe's fourth step](runtime.md#the-probe), style and text, so each file is in format 2 now:

- **What was there before.** Without the fourth step's values and the format's number, each of the five files of each Chrome Release came out as the Baseline before.
- **The fourth step.** It adds 180 values to `page.json`, the same in both sessions of each Chrome Release. The file is 1,422,742 bytes for Chrome 155, 1,423,145 for 156 and 1,427,077 for 157 now. A frame's file keeps its size, as its style and text are the top-level page's, and the worker's, which has neither, names those values as what the page has and it lacks.
- **The display's scale.** On the same day, Chrome 157.0.8103.39 on the same machine gave one Normal Form of the page, byte for byte, with `--force-device-scale-factor` at 1, 1.25, 1.5, 1.75 and 2, headless and without the seed, the widths in Segoe UI Variable Small among them.
- **The check of hidden values.** [It](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all six, the check of the machine's fonts included.

### What differs from Chrome 157 in a page

Chrome 157's Normal Form has 2,144 objects, and those of Chrome 155 and 156 have 2,142 each. They differ in five ways. Everything else is the same in all three: every other value of the probe's third and fourth steps, every width of text and what `document.fonts.check()` says among them, the checks and their messages but for their order, the permission states, the permissions policy's lists, `Intl`, the media text of each feature of `matchMedia()`, `window.chrome` and `console.memory`. None of the three has what the seed turns off: Protected Audience, `attributionSrc`, `setAttributionReporting()` and `browsingTopics()`.

- **What the Persona decides.** `navigator.userAgent` and `appVersion` name the Chrome Release as `User-Agent` does. `navigator.userAgentData.brands` and the brands of `getHighEntropyValues()` are those of `sec-ch-ua`. Its `fullVersionList` and `uaFullVersion` are those of `sec-ch-ua-full-version-list` and `sec-ch-ua-full-version` ([the values above](#client-hints)).
- **What Chrome 157 added behind runtime-enabled features.** 4 interface objects and 65 members that Chrome 156 lacks, and in Chrome 155 also 3 static members of `RTCPeerConnection`. Each is behind a feature that the older Persona's `page_features` turns off ([persona.md](persona.md#chrome-155-156-and-157)):

  | Feature | What Chrome 157 has | Off in |
  |---|---|---|
  | `CanvasDrawElement` | The interface objects `CanvasPaintEvent`, `ElementGeometryUpdateEvent` and `ElementImage`. 9 members of `HTMLCanvasElement.prototype`, such as `captureElementImage` and `onpaint`, and 3 of `OffscreenCanvas.prototype`. `drawElementImage` of both 2D contexts, `texElementSubImage2D` of both WebGL contexts and `drawElementImageToTexture` of `GPUQueue` | 155, 156 |
  | `NewHTMLSettingMethods` | 22 members of `Element.prototype`, 12 of `CharacterData.prototype` and 10 of `ShadowRoot.prototype`, such as `appendHTML`, `afterHTMLUnsafe` and `streamHTML` | 155, 156 |
  | `TrustedTypesCreateParserOptions` | The interface object `TrustedHTMLParserOptions`, and `createParserOptions` of `TrustedTypePolicy.prototype` | 155, 156 |
  | `WebTransportReliability` | `reliability` of `WebTransport.prototype`, and `WebTransport.supportsReliableOnly` | 155, 156 |
  | `WebTransportHeaders` | `responseHeaders` of `WebTransport.prototype` | 155, 156 |
  | `RTCDiagnosticLogging` | `startDiagnosticLogging`, `stopDiagnosticLogging` and `cancelDiagnosticLogging` of `RTCPeerConnection`, which the Normal Form calls `webkitRTCPeerConnection`, the first name the probe reaches it by | 155 |

- **What Chrome 157's launches change.** From the seed of 2026-12-10, every installation of Chrome 157 has `navigator.globalPrivacyControl` and no Fenced Frames, which Chrome 155 and 156 still have: the interface objects `Fence`, `FencedFrameConfig` and `HTMLFencedFrameElement` and `window.fence`. The Persona of Chrome 157 turns on `GlobalPrivacyControlApi` and turns off `FencedFrames`, and those of 155 and 156 keep the Engine Release's `FencedFrames` and leave `GlobalPrivacyControl`, an experiment there, off.
- **Style.** What `getComputedStyle()` gives and `CSS.supports()` refuses differs in what these features of Blink decide, each of which the older Persona's `page_features` turns on or off:

  | Feature | What a page sees | Differs in |
  |---|---|---|
  | `CSSTextDecorationInset` | Chrome 157 has the property `text-decoration-inset` | 155, 156 |
  | `PositionVisibilitySingularValues` | Chrome 157 computes `position-visibility` as `anchor-visible`, and takes that and `anchor-valid`. The older two compute `anchors-visible` | 155, 156 |
  | `CSSTextDecorationSkipSpaces` | Chrome 155 has the property `text-decoration-skip-spaces` | 155 |
  | `CSSScrollSnapTypePair` | `scroll-snap-type` takes `pair` from Chrome 156 on | 155 |
  | `RadioButtonCircularBorderRadius` | An `<input type=radio>` has a `border-radius` of `50%` from Chrome 156 on | 155 |

- **The order of members.** The moves that [persona.md](persona.md#what-an-older-persona-cannot-turn-off) lists as Known Gaps of the older Personas, and no others. On the global, `ProgressEvent`, `Lock` and `LockManager` moved in 157, and `Clipboard`, `ClipboardItem`, `ServiceWorker` and `ServiceWorkerContainer` in 156. In prototypes, members of `UIEvent`, `AnimationEvent`, `TransitionEvent`, `Worker`, `SharedWorker`, both readers of `ReadableStream`, `Navigator`, `ServiceWorkerRegistration` and five kinds of performance entry moved in 157, and `navigator`'s getters and the checks follow. The probe also walks the prototypes of `Node`'s interfaces, which [#207](https://github.com/darionxt/mitto/issues/207)'s walks left out, and none of them moved between the three.

So between the Chrome Releases of the Supported Window, an older Persona's `page_features` covers every member that differs, and what it cannot give is the order of those members. The [Parity Checks of the Script Fingerprint](parity.md#the-script-fingerprint) show that order as gaps of those Personas, of the kind `shape`.

### Its Baselines in frames and workers

`same_origin_frame.json`, `srcdoc_frame.json`, `cross_site_frame.json` and `worker.json` in `tests/baselines/RELEASE/script/` come from two whole sessions of each Chrome Release, recorded on 2026-11-14 through `record.ps1` with [the same builds](#where-each-chrome-release-comes-from) on the same machine: 157.0.8103.39 installed, and 155 and 156 unpacked. They are the sessions that recorded [the documents](#documents), and all six got the seed whose serial number names `20261113-170055.076000`.

- **Each case.** Both sessions of each Chrome Release gave the same five files of the Script Fingerprint, byte for byte. Their `page.json` was byte for byte [the Baseline already there](#its-baselines), which a seed of the day before had given, so each later case's file keeps what differs from the committed `page.json`, and neither the newer seed nor the later cases' starts moved what a top-level page sees. Each file is within [its budget](capture.md#what-a-later-case-keeps), 50 KB for a frame and 250 KB for the worker:

  | Chrome | `same_origin_frame.json` | `srcdoc_frame.json` | `cross_site_frame.json` | `worker.json` |
  |---|---:|---:|---:|---:|
  | 155 | 3,965 | 3,868 | 6,073 | 92,485 |
  | 156 | 3,965 | 3,868 | 6,073 | 92,485 |
  | 157 | 3,965 | 3,868 | 6,073 | 92,721 |

  Chrome 157's `worker.json` was 92,884 bytes until [the sessions of 2026-12-11](#its-baselines). Its `navigator` gained `globalPrivacyControl` then, and it no longer lists Fenced Frames among what the page has and a worker lacks, as the page lost them. [The sessions of 2026-12-16](#the-sessions-of-2026-12-16) gave 104,067 bytes for Chrome 155 and 156 and 104,303 for 157, and the frames' files the sizes above.

- **The studies that change what a page sees.** None of the five starts of any session drew a group other than `Default`. In Chrome 157, `FencedFramesDeprecation` and `UniversalOptOutSettings` were `Default`, and in Chrome 155 and 156 neither applies, as [before](#its-baselines). None of the six named a group of `V8Turbolev`, which every session of the seed of 2026-11-12 had as `Default` in all three Chrome Releases: this seed no longer holds it for them, or put none of these directories in it. What a top-level page sees came out the same all the same.
- **The check of hidden values.** [It](capture.md#the-form-of-a-hidden-value-of-a-script-fingerprint) passed for all six: 73 values in the top-level page, 61 in each frame and 21 in the worker, each in its form, every frame's own size exactly 300 by 150, and none of the values of the machine that it looked for in the five files.

### What differs from Chrome 157 in frames and workers

- **A frame.** Each frame's file is the same in all three Chrome Releases, byte for byte. So a frame's Normal Form differs between them exactly as [the top-level page's](#what-differs-from-chrome-157-in-a-page) does, and being a frame adds nothing that an older Persona has to turn off.
- **The worker.** Chrome 155's and 156's Normal Forms of the worker are the same, but for what the Persona decides: the four interface objects that moved in 156 are not in a worker. Against Chrome 157's they differ in the ways a page's does but style, which a worker has not, in what a worker has:
  - **What the Persona decides.** `navigator.userAgent` and `appVersion`, `navigator.userAgentData.brands` and what `getHighEntropyValues()` gives, as in a page.
  - **What Chrome 157's launches change.** The worker has `navigator.globalPrivacyControl`, `false`, on `WorkerNavigator.prototype`. Fenced Frames are a window's only, so a worker of any of the three has none of them.
  - **What Chrome 157 added behind runtime-enabled features.** Of `CanvasDrawElement`, the interface object `ElementImage`, 3 members of `OffscreenCanvas.prototype`, `drawElementImage` of `OffscreenCanvasRenderingContext2D`, `texElementSubImage2D` of both WebGL contexts and `drawElementImageToTexture` of `GPUQueue`. Of `WebTransportReliability`, `reliability` of `WebTransport.prototype` and `WebTransport.supportsReliableOnly`, and of `WebTransportHeaders`, `responseHeaders`. These are features of [the page's table](#what-differs-from-chrome-157-in-a-page), which the older Persona's `page_features` already turns off, and a worker has nothing else that differs.
  - **The order of members.** `ProgressEvent`, `Lock` and `LockManager` on the global, and in prototypes `onerror` of `Worker`, both readers of `ReadableStream` and members of `ServiceWorkerRegistration`, moved as in a page. Two more moves of the same kind are on interfaces that only a worker has. `mediaCapabilities` and `permissions` of `WorkerNavigator` come first in 157, as those of `Navigator` do. Of `WorkerGlobalScope`, `isSecureContext`, `crossOriginIsolated`, `scheduler` and the operations of the `WindowOrWorkerGlobalScope` mixin but `createImageBitmap` and `fetch`, 12 members, come after `constructor` in 155 and 156 and before it in 157. The getters of the worker's global and of its `navigator` follow. [persona.md](persona.md#what-an-older-persona-cannot-turn-off) lists these two with the page's as Known Gaps of the older Personas.

So in frames and workers too, an older Persona's `page_features` covers every member that differs, and what it cannot give is the order of members. The Parity Checks run the cases of a frame of the page's origin, of a `srcdoc` frame, of a frame of another site and of the worker, where these order moves are the older Personas' Known Gaps ([parity.md](parity.md#the-script-fingerprint)).

## Input

The [Recording Cases of input](capture.md#recording-cases-of-input) need the desktop of the Windows machine, where `SendInput` reaches Chrome as a mouse and a keyboard do, so they are recorded after a recording session, from its user data directory, which holds its seed. From the repository's root on the Windows machine, with the session's two paths, as the user who is logged in at it:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\baselines\record-input.ps1 -Out recordings\a -UserDataDir $env:USERPROFILE\mitto-chrome\a -UsLayout
```

For an unpacked Chrome, add `-Chrome` with its `chrome.exe`. [`tools/baselines/record-input.ps1`](../tools/baselines/record-input.ps1) starts [the driver](capture.md#the-driver) in a task on that desktop, `mitto-baselines-input` unless `-TaskName` names another, so it works over SSH too, waits for it, removes the task and prints the driver's log. It takes two to four minutes. Nothing may use the desktop meanwhile: the input goes to the window in front. Every start of Chrome has the flags of `record.ps1`'s starts at a case page, `--lang=en-US` and `--variations-override-country=us` among them, and a window of a fixed place and size, `--window-position=40,40 --window-size=1100,860`. The display's scale and the viewport that the window gives go into each Baseline, and a check's Machine claims them.

The two typing cases need a US keyboard layout, and `-UsLayout` is what allows it: without it, the driver leaves them out and changes no layout. Decide it each time with whoever looks after the machine. While the typing is recorded, the whole desktop has the US layout, and not only Chrome's window. After the last case, the driver unloads the US one, if it loaded it, and puts the earlier layout back. The script stops with an error if it could not unload it, if a window of the desktop did not get its earlier layout back, or if the session's layouts or the user's settings of them are not what they were before: then change nothing, and have whoever looks after the machine check them. It also stops if Windows' settings of the mouse and the keyboard are not Windows' own.

At times the typing is refused: before the first key, the driver finds that Windows would not pass it on as keys, sends none, and ends with `failed` after its six attempts at each case. The cause is not known yet. Everything is put back as after any run, so move the session's `input` directory away and record the input again, from the same user data directory. Check that the version of the seed in its `Local State` is still the session's. On 2026-12-16 that happened in one of ten recordings with this driver, and the next one from the same directory went through.

Then, as for the wire:

1. Record a second session's input, from the second session's directory, and compare `input/*.json` but the raw records with `git diff --no-index`. They should be identical. If they are not, find the cause, and fix the driver or hide what changes in [the Normal Form](capture.md#the-normal-form-of-input), with its reason.
2. Search the Baselines for anything personal, as above. They hold no paths, names or addresses, and the screen's places are `<machine>`:

   ```bash
   grep -n -i -E 'NAME|[a-z]:\\|/users/|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+:|"screen": \[|composition' $(ls recordings/a/input/*.json | grep -v '\.raw\.json$')
   ```

3. Copy `input/CASE.json` of each case of the first session, without the raw records, to `tests/baselines/RELEASE/input/`. They take about 280 KB a Chrome Release.
4. Regenerate the known-gaps list of input on a Mac or Linux **Host**, and read its diff. See [parity.md](parity.md#the-known-gaps-list-of-input).

### Its Baselines of input

`tests/baselines/RELEASE/input` comes from [the sessions of 2026-12-16](#the-sessions-of-2026-12-16): ten cases for each Chrome Release, the same byte for byte in both sessions, 291,427 bytes for Chrome 155, 291,229 for 156 and 290,902 for 157.

Eight of the ten are the same in all three Chrome Releases. The other two differ so:

- **A right click.** In Chrome 155 and 156 the element that was clicked is still `:active` after `contextmenu` and at the end, and in Chrome 157 nothing is. That is `LongPressReleasesActiveState`, a feature of Blink that the older Personas' `page_features` turn off: with it, what Chrome looks up for the context menu leaves `:active` as it is.
- **A drag.** In Chrome 155, `dataTransfer.types` has `chromium/x-drag-id` after `text/plain`, from the first `dragenter` to `drop`. No feature decides that, since Chrome 156 moved the drag's ID into a clipboard format of its own, so it is [a Known Gap of that Persona](persona.md#what-an-older-persona-cannot-turn-off).

## The sessions of 2026-12-16

For [#744](https://github.com/darionxt/mitto/issues/744), whole sessions of each Chrome Release through `record.ps1` recorded [style and clicks](#style-and-clicks) and [the Script Fingerprint in format 2](#its-baselines), each followed by [its input](#input) from the same user data directory, with [the same builds](#where-each-chrome-release-comes-from) on the same machine, windowed. All got the seed whose serial number names `20261216-010032.379000`.

- **What was there before.** In both sessions kept of each Chrome Release, the 13 normal forms of the wire and the three of documents came out byte for byte the Baselines already there. `machine_forms` passed for all six.
- **What both sessions gave.** The two of each Chrome Release gave the same files byte for byte, 37 with those of input.
- **Sessions left out.** 12 of the 18 sessions. Ten drew [the field trial that reaches the wire](#chrome-157), which takes 60% of new user data directories in this seed: six of Chrome 155, two of 156 and two of 157. One more of Chrome 155 and one of 157 sent the later `PRIORITY` frames on the streams of `document_image_small` and `document_script_deferred` over HTTP/2 that [sessions before them](#documents) sent too.
- **Chrome 155's input.** The typing of its first session kept was refused at first. Its input is from a later start of the same user data directory, which still had the same seed after it.
- **`chrome.txt`.** It is the first session's for Chrome 155 and 156, and the second's for 157, whose first drew `Control_20261105` of `NetworkQualityEstimatorAsyncNotifyHeadersReceived`, 10%. Of the features that it lists, `BackForwardCacheCCNSAllowlist` is new: the group of `BackForwardCacheCCNSIgnoreUnchangedCookies` is `Launch_20261211` now, which also turns this feature of Blink off, as it is by default. In `SpeedUpClearSiteDataCacheDeletion`, which still splits installations half and half, Chrome 156 drew `Enabled_20261209` and Chrome 157 `Control_20261209`. And none of the three drew a group of `ReduceMojoURLLoaderFactoryCloning`, which takes 30% of user data directories, so [`tests/parity/test_net_features.py`](../tests/parity/test_net_features.py) names it no longer. A later session that draws one brings it back.
- **The Persona data.** `uv run python -m tools.release page-features`, run that day with the same seed, gave each Persona the lists it had, so only the seed in `page_features` changed.

## The seed of 2026-11-07

Later on 2026-11-07, three more sessions of each Chrome Release were recorded through `record.ps1`, with [the same builds](#where-each-chrome-release-comes-from) on the same machine. Each session recorded Chrome 155, 156 and 157 in turn, so Chrome 157 checks each session's seed. All nine gave normal forms byte for byte the same as `tests/baselines` in all thirteen files, so the Baselines stay as they are, `chrome.txt` included, and so do the Personas. None of them drew [the field trial that reaches the wire](#chrome-157).

Their seed had the version `20261106-170047.808000-production`, with 635, 623 and 589 studies for Chrome 155, 156 and 157. One session of Chrome 156 got `20261107-030038.770000-production` instead, with 626 studies. One of Chrome 157 got a seed of the same version with another part after the `#` and 591 studies. Field trials differed between sessions as before, with no effect on the normal form. New in that list are `CacheGurlSchemeIsHttpOrHttpsResult`, `HttpCacheZstdCompression`, `PreconnectManagerDirectFastPath` and `VariationsFeatureAccessLogging` in Chrome 156, and `SearchPrefetchHighPriorityPrefetches` and `WinSboxCsrssLockdown` in Chrome 157.

### Merkle Tree Certificates

No study in any of those seeds names `VerifyMTCs`, or anything with `MTC` or `Merkle` in its name, for any of the three Chrome Releases. So the feature stays at its default, which is off in 157. The normal forms did not change, so `trust_anchors` names the same 28 IDs as before in every file with TLS, and no Merkle Tree CA was added. [capture.md](capture.md#what-this-does-not-cover) says what would change if it were.

### The Platform Runtime component

None of the three has it. `chrome://components` listed no Platform Runtime from new user data directories after 30 seconds, about 7 minutes and 16 minutes. It listed none after a later start either, once the seed's field trials applied. No `PlatformRuntime` directory appeared.

The seeds do have a study for it, `PlatformRuntimeComponentStudy`, the same in all of them. Its groups turn the feature `EnablePlatformRuntimeComponent` on for 1% of user data directories and off for another 1%. They leave the other 98% at the feature's default, which is off. The study only applies to stable Chrome on Windows from 157.0.8079.0, so Chrome 155 and 156 never draw it, and our Chrome 157 drew the default group.

Chrome 157's source has two more conditions, in `MaybeRegisterPlatformRuntimeComponent` in `chrome/browser/component_updater/platform_runtime_component_installer.cc`. The browser must be Google Chrome on Windows. Its `chrome.exe` must also run from the directory that the registry names for the installation, so an [unpacked](#an-older-chrome-release) Chrome never registers the component.

It does not change the wire of a Baseline. `RequestHeaderIntegrityURLLoaderThrottle` hands every request to `PlatformRuntimeHeaders::Apply`, which adds no line. It only replaces the value of a line that the request already has, among those Chrome adds outside CORS, when the component's library returned a value under that name. Those are the lines that the same throttle adds for [Google's domains](capture.md#what-chrome-adds-for-googles-domains) alone, and the names of the case pages are not Google's. A Session sends none of those lines anyway. In the 1% of installed Chrome 157 that do have the component, it can change their values on Google's domains. We did not measure that: forcing the feature on would install the component into the directory of the installed Chrome that the Baselines come from.

## A Chrome that has run for a while

A Baseline comes from a new user data directory, so it cannot show what a directory gains over time. [capture.md](capture.md#what-can-differ-between-chrome-installations) has the comparison for the trust anchors. To repeat it:

1. Start Chrome from a new directory with [the first five flags](#what-it-does), and leave it until `PKIMetadata\VERSION\crs.pb` is in that directory. That took 335 seconds on 2026-11-06. Close it through its window.
2. Record from the same directory, which takes about 4 minutes:

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\baselines\record.ps1 -Out recordings\settled -UserDataDir $env:USERPROFILE\mitto-chrome\a -ExistingUserDataDir -SettleSeconds 20
   ```

3. Compare the normal forms with the Baselines, as in [Check and commit](#check-and-commit). What this records is a comparison, `chrome.txt` says so, and it does not go under `tests/baselines`.

`-ExistingUserDataDir` takes a directory that holds a variations seed. `-SettleSeconds` lets each start of Chrome run on an empty tab before the page opens. Chrome loads its components about two seconds after a start, and without the wait a recording is over by then, so it shows the compiled-in root store.

To read a list without recording, `crs.pb` is a `RootStore` from `net/cert/root_store.proto`. Chrome sends the `trust_anchor_id` of each entry in `trust_anchors`, and of each entry in `additional_certs` that has `tls_trust_anchor`.

## Chrome for Testing

Chrome for Testing keeps Windows builds of older Chrome Releases, so we checked whether it can stand in for stable Chrome. As it comes, it cannot. With two flags, it matches apart from one header. That makes it a usable fallback, but a Baseline from it holds a value we wrote ourselves, so stable Chrome stays the source as long as the update server has it.

The comparison is build 157.0.8103.39 against `tests/baselines/157`, recorded on 2026-11-06 with the procedure above. Sessions of each kind below gave identical normal forms. It says nothing about what the normal form [does not capture](capture.md#what-it-does-not-capture-yet), and builds of Chrome for Testing at 155 and 156 were not recorded.

### The build

- **Where it comes from.** `https://storage.googleapis.com/chrome-for-testing-public/VERSION/win64/chrome-win64.zip`. The bucket holds more than [its index](https://googlechromelabs.github.io/chrome-for-testing/known-good-versions-with-downloads.json) lists. On 2026-11-06 the index stopped at 155.0.8059.84, 156.0.8078.80 and 157.0.8103.38, and the bucket also had 155.0.8059.85, 156.0.8078.82 and 157.0.8103.39.
- **Whether it matches stable.** In version and source, yes: `chrome://version` gives both the same revision (`9a31f0ac`, `branch-heads/8103@{#1035}`) and V8. It is still a different build, without Google Chrome's branding. Build 157.0.8103.38 differs from it by one commit, the version number, and gave the same normal forms.
- **Whether it is signed.** No. `chrome.exe` and `chrome.dll` are `NotSigned`, so only the bucket's `x-goog-hash` header says a download arrived whole.

### Its variations seed and field trials

It fetches no seed by itself: only builds with Google Chrome's branding do, as `IsFetchingEnabled` in `components/variations/service/variations_service.cc` shows. In six minutes, a net log has no request for a seed, and `Local State` gets no `variations_country`. Stable Chrome asks within seconds.

It still has field trials. Builds without that branding apply the testing config in `testing/variations/fieldtrial_testing_config.json`, and `chrome://version` says `Variations Source: field-trial-config`. That is why [`record.ps1`](../tools/baselines/record.ps1) would find active variations even with no seed.

| Started with | Seed | Field trials | Normal form differs from stable in |
|---|---|---|---|
| The procedure's flags | None | The testing config, with experiments stable Chrome does not have | `sec-ch-ua`, extension `0x12e0`, `NOIP` |
| `--disable-field-trial-config` too | None | None | `sec-ch-ua` |
| `--variations-server-url=https://clientservices.googleapis.com/chrome-variations/seed --fake-variations-channel=stable` too | The same as stable's | Drawn from that seed | `sec-ch-ua` |

With those two flags it fetches the seed, and the testing config goes away. The seed is the one stable Chrome got, byte for byte. The second flag is there because Chrome for Testing has no channel, and studies filter on it. Without that flag the server sends another seed, and no network-related field trial applies. No filter in a study can see the branding. Its network-related field trials differ from stable's only as two stable user data directories differ from each other: the same seed, with other groups drawn. For example, `SafeBrowsingWaitForDnsForRealTimeLookup/Enabled_20260720` has a weight of 1 in 100 in it.

The two differences that come from the testing config, on top of `sec-ch-ua`:

| Field | Stable | Testing config | Study and feature |
|---|---|---|---|
| Extension `0x12e0` (`server_padding`), over all three protocols | Not sent | `{"type": "0x12e0", "data": "0000"}` | `PqcBandwidthExperiment`, `AddTLSServerHandshakePadding` |
| `google_connection_options`, over HTTP/3 | `["ORIG"]` | `["ORIG", "NOIP"]` | `IgnoreIPMatching`, `IgnoreIpMatching` |

Neither study nor feature is in stable's seed of that day. Sessions with no field trials and the four sessions with that seed also gave identical normal forms. None of those four drew the one field trial [that reaches the wire](#chrome-157).

### What needs correcting

Only `sec-ch-ua`, in every Request Kind over every protocol. That is 12 fields per Chrome Release:

| Chrome | `sec-ch-ua` |
|---|---|
| Chrome for Testing 157 | `"Chromium";v="157", "Not-A.Brand";v="99"` |
| Stable 157 | `"Not-A.Brand";v="99", "Google Chrome";v="157", "Chromium";v="157"` |
| Stable 156 | `"Not:A-Brand";v="8", "Chromium";v="156", "Google Chrome";v="156"` |
| Stable 155 | `"Google Chrome";v="155", "Chromium";v="155", "Not(A:Brand";v="24"` |

It lacks the brand, and adding the brand is not enough. `GenerateBrandVersionList` in `components/embedder_support/user_agent_utils.cc` shuffles the list by major version and by how many brands it holds, so take the value from real Chrome.

### If the fallback is needed

1. Repeat this comparison with the newest Chrome Release, where stable Chrome is still there to compare with. Anything but `sec-ch-ua` that differs comes back to the map as a decision.
2. Take the older build from the bucket, and record it with both flags. `-Chrome` names it and `-ExtraFlags` takes the flags, which is a list, so this needs `-Command` and not `-File`:

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -Command "& tools\baselines\record.ps1 -Out recordings\a -UserDataDir $env:USERPROFILE\mitto-chrome\a -Chrome chrome-win64\chrome.exe -ExtraFlags '--variations-server-url=https://clientservices.googleapis.com/chrome-variations/seed','--fake-variations-channel=stable'"
   ```

3. Replace `sec-ch-ua` in the normal forms, and say so under that Chrome Release on this page.

`-Tickets` is for another comparison: it has the capture server give out session tickets, and takes Chrome through [the runs that resume](capture.md#how-the-server-does-it).

For a session with no seed, `-NoVariationsSeed` takes the place of waiting for one. Whenever the Chrome is not Google Chrome, or `-NoVariationsSeed`, `-ExtraFlags`, `-ExistingUserDataDir`, `-SettleSeconds` or `-Tickets` is there, `chrome.txt` says that it describes a comparison and not a Baseline.
