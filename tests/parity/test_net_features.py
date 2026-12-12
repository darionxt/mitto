"""native/feature_list.cc against the features that each Persona's Chrome had switched when it recorded its Baselines.

A Session runs with the //net features that native/feature_list.cc states: one list for every Persona, as
base::FeatureList is the process's. chrome.txt beside each Persona's Baselines lists, for each run of the wire, the
network-related features that its Chrome had switched, each with the field trial that switched it and that trial's
parameters. Each feature that it lists is set the same way in feature_list.cc, with the same parameters, or is one that
LEFT_ALONE names with the reason a Session leaves it. So the launches of the seed that the next Baselines are recorded
with show up here, and so do the studies that end. docs/baselines.md, "The features of //net", says how each is decided.

These tests need no native library.
"""

import re
import urllib.parse
from collections.abc import Iterator, Mapping
from dataclasses import dataclass, field
from pathlib import Path

import pytest

from mitto._persona import ENGINE_RELEASE_PERSONA, WINDOWS_PERSONAS
from tools.parity import BASELINES_DIRECTORY

NATIVE = Path(__file__).resolve().parents[2] / "native"

ENGINE_RELEASE = next(release for release, persona in WINDOWS_PERSONAS.items() if persona == ENGINE_RELEASE_PERSONA)

# The features that a Persona's chrome.txt lists and a Session leaves as they are, with why. Most live outside what a
# Session runs of Chrome's code. chrome.txt names a feature that has to do with the network in its name, whether or not
# it is //net's.
LEFT_ALONE = {
    "AdjustPreconnectRetryInterval": "chrome/browser/navigation_predictor: the search engine's preconnects",
    "AomVpxUsePresentationThreadType": "media: video decoding threads",
    "BackForwardCacheCCNSIgnoreUnchangedCookies": "content: the browser's back/forward cache",
    "CdmProcessPriorityElevation": "media: the content decryption module",
    "CdmThreadPriorityElevation": "media: the content decryption module",
    "ConfigureQuicHints": "stated per Session by ConfigureQuicHints() in native/network_session_configurator.cc",
    "ContextualTasksCookiePrefetch": "components/contextual_tasks",
    "EnforceP2PSocketPortRestrictions": "services/network/p2p: WebRTC's sockets",
    "EnhancedFieldsForSecOps": "components/safe_browsing: reports",
    "EnhancedSecurityEventFields": "components/policy: reports",
    "FencedFramesAutomaticBeaconCredentials": "third_party/blink/common: fenced frames' beacons",
    "FencedFramesCrossOriginAutomaticBeaconData": "third_party/blink/common: fenced frames' beacons",
    "FontDataServiceForCSSLocalFonts": "content: fonts",
    "HistogramDenylist": "components/metrics",
    "HttpsFirstBalancedModeAutoEnable": "chrome/common: HTTPS-First mode's setting",
    "LogicalClearHttpCache": (
        "not at 100%: SpeedUpClearSiteDataCacheDeletion turns it on for half the installations of 156.0.8078.12 and "
        "later, so a Session keeps //net's default"
    ),
    "NtpMostVisitedHighDpiFavicons": "components/search: the New Tab page",
    "OptimizeWebRequestProxyForServiceWorkerAutoPreload": "content: extensions and service workers",
    "PervasiveSharedDictionaries": "services/network: shared dictionaries, which a Session does not have",
    "PrioritizeResizeTaskRunnerOnStartup": "content: the browser's start",
    "PrivateAi": "components/private_ai",
    "ReduceMojoURLLoaderFactoryCloning": "content: the browser's URL loader factories",
    "SafeBrowsingWaitForDnsForRealTimeLookup": "components/safe_browsing",
    "SearchNavigationPrefetch": "chrome/browser/preloading: the search engine's prefetches",
    "ServiceWorkerRaceNetworkRequestDeprecateTwoPhaseWrite": "content: service workers",
    "UseHighPriorityThreadGroup": "base/task: a thread group of WebRTC's study",
    "WebRTCBoostMediaIOThreads": "components/webrtc",
    "WebRtcUseMediaThreadTypes": "third_party/blink/common: WebRTC",
}

_RUN = re.compile(r"(?P<run>\S+\.json): the network-related part of chrome://version/\?show-variations-cmd in the ")
_NAME = re.compile(r"\bk(\w+)\.name\b")
_FEATURE = re.compile(r"&\s*(?:\w+::)*k(\w+)\b")
_COMMENT = re.compile(r"//[^\n]*")
_STRING = re.compile(r'"([^"]*)"')
_PARAM = re.compile(r'\{\s*"([^"]+)"\s*,\s*"([^"]*)"\s*\}')
_QUIC_HINT = re.compile(r'SetKnownQuicAlternativeService\(\s*"([^"]+)"\s*,\s*(\d+)\s*,\s*(\d+)\s*\)')


@dataclass(frozen=True, slots=True)
class Switch:
    """A feature that a run's Chrome had switched, as chrome.txt lists it.

    Attributes:
        feature: The feature's name.
        enabled: Whether it was on, or else off.
        study: The field trial that switched it, or None.
        group: The group of that field trial that the run's Chrome drew, or None.
        params: The parameters of that group.
    """

    feature: str
    enabled: bool
    study: str | None
    group: str | None
    params: Mapping[str, str] = field(default_factory=dict[str, str])


@dataclass(frozen=True, slots=True)
class Launch:
    """A study that feature_list.cc makes a field trial of, with its group's parameters and the features it turns on."""

    study: str
    group: str
    params: Mapping[str, str]
    features: tuple[str, ...]


@dataclass(frozen=True, slots=True)
class LibraryFeatures:
    """What feature_list.cc turns on and off."""

    enabled: frozenset[str]
    disabled: frozenset[str]
    launches: tuple[Launch, ...]

    def launch_of(self, feature: str) -> Launch | None:
        """Return the launch that turns a feature on, or None."""
        return next((launch for launch in self.launches if feature in launch.features), None)


def _block(text: str, opening: str) -> str:
    """Return what the braces hold that the first match of the pattern `opening` ends with."""
    match = re.search(opening, text)
    assert match is not None, f"nothing matches {opening!r}"
    start = match.end()
    depth = 1
    for position in range(start, len(text)):
        depth += {"{": 1, "}": -1}.get(text[position], 0)
        if depth == 0:
            return text[start:position]
    raise AssertionError(f"no end to {opening!r}")


def library_features(text: str) -> LibraryFeatures:
    """Return what the text of feature_list.cc turns on and off.

    A name field kName.name, or a pointer &kName, is the feature "Name", as BASE_FEATURE names every feature that this
    file states.
    """
    text = _COMMENT.sub("", text)
    launches: list[Launch] = []
    for entry in _block(text, r"\blaunches\s*=\s*\{").split(".study =")[1:]:
        study, group = _STRING.findall(entry)[:2]
        params = dict(_PARAM.findall(_block(entry, r"\.params\s*=\s*\{")))
        features = tuple(_FEATURE.findall(_block(entry, r"\.features\s*=\s*\{")))
        launches.append(Launch(study, group, params, features))
    return LibraryFeatures(
        enabled=frozenset(_NAME.findall(_block(text, r"\benable_features\s*=\s*\{"))),
        disabled=frozenset(_NAME.findall(_block(text, r"\bdisable_features\s*=\s*\{"))),
        launches=tuple(launches),
    )


def _items(lines: list[str], heading: str) -> list[str]:
    """Return the indented lines under a heading of a run's part of chrome.txt."""
    if heading not in lines:
        return []
    items: list[str] = []
    for line in lines[lines.index(heading) + 1 :]:
        if not line.startswith("  "):
            break
        items.append(line.strip())
    return items


def chrome_switches(text: str) -> dict[str, list[Switch]]:
    """Return the features that the Chrome of each run of the wire had switched, by run, from the text of chrome.txt."""
    unquote = urllib.parse.unquote
    runs: dict[str, list[Switch]] = {}
    for part in text.split("\n\n"):
        lines = part.splitlines()
        if not lines or not (match := _RUN.match(lines[0])):
            continue
        groups: dict[str, str] = {}
        for item in _items(lines, "--force-fieldtrials:"):
            study, _, group = item.partition("/")
            groups[study] = group
        params: dict[tuple[str, str], dict[str, str]] = {}
        for item in _items(lines, "--force-fieldtrial-params:"):
            trial, values = item.split(":", 1)
            study, _, group = trial.partition(".")
            study, group = unquote(study), unquote(group)
            pairs = values.split("/")
            params[study, group] = {
                unquote(key): unquote(value) for key, value in zip(pairs[::2], pairs[1::2], strict=True)
            }
        switches: list[Switch] = []
        for heading, enabled in (("--enable-features:", True), ("--disable-features:", False)):
            for item in _items(lines, heading):
                feature, _, study = item.partition("<")
                group = groups.get(study)
                found = params.get((study, group), {}) if group is not None else {}
                switches.append(Switch(feature, enabled, study or None, group, found))
        runs[match["run"]] = switches
    return runs


def _wanted(switch: Switch) -> str:
    state = "on" if switch.enabled else "off"
    through = f" through {switch.study}" if switch.study else ""
    through += f"/{switch.group}" if switch.group else ""
    return f"{state}{through} with {dict(switch.params)}"


def differences(library: LibraryFeatures, chrome_txt: Mapping[str, str], left_alone: Mapping[str, str]) -> list[str]:
    """Return how the switches of each Persona's chrome.txt differ from feature_list.cc, one line each.

    Args:
        library: What feature_list.cc turns on and off.
        chrome_txt: The text of each Persona's chrome.txt, by Chrome Release.
        left_alone: The features that a Session leaves as they are.
    """
    found: dict[tuple[str, str], str] = {}
    for release, text in chrome_txt.items():
        for run, switches in chrome_switches(text).items():
            for switch in switches:
                if switch.feature in left_alone or (release, switch.feature) in found:
                    continue
                where = f"{release} {run}: {switch.feature} is {_wanted(switch)}"
                problem = _difference(library, switch)
                if problem:
                    found[release, switch.feature] = f"{where}, and native/feature_list.cc {problem}"
    engine = chrome_switches(chrome_txt[ENGINE_RELEASE]) if ENGINE_RELEASE in chrome_txt else {}
    for launch in library.launches:
        for feature in launch.features:
            for run, switches in engine.items():
                if not any(_is_launch(switch, feature, launch) for switch in switches):
                    found[ENGINE_RELEASE, feature] = (
                        f"{ENGINE_RELEASE} {run}: {feature} is not on through {launch.study}/{launch.group}, "
                        "as native/feature_list.cc turns it on"
                    )
                    break
    return sorted(found.values())


def _is_launch(switch: Switch, feature: str, launch: Launch) -> bool:
    return (switch.feature, switch.enabled, switch.study, switch.group) == (feature, True, launch.study, launch.group)


def _difference(library: LibraryFeatures, switch: Switch) -> str | None:
    """Return how feature_list.cc sets a feature other than a run's Chrome had it switched, or None."""
    launch = library.launch_of(switch.feature)
    if launch is None and switch.feature not in library.enabled | library.disabled:
        return "does not set it: set it there if every installation of that Chrome has it so, or name it in LEFT_ALONE"
    if not switch.enabled:
        return None if switch.feature in library.disabled else "turns it on"
    if switch.feature in library.disabled:
        return "turns it off"
    if launch is None:
        return None if not switch.params else "turns it on with no parameters"
    if (launch.study, launch.group, dict(launch.params)) != (switch.study, switch.group, dict(switch.params)):
        return f"turns it on through {launch.study}/{launch.group} with {dict(launch.params)}"
    return None


def _baseline_texts() -> dict[str, str]:
    return {
        release: (BASELINES_DIRECTORY / release / "chrome.txt").read_text(encoding="utf-8")
        for release in WINDOWS_PERSONAS
    }


def _library() -> LibraryFeatures:
    return library_features((NATIVE / "feature_list.cc").read_text(encoding="utf-8"))


def _all_switches() -> Iterator[tuple[str, str, Switch]]:
    for release, text in _baseline_texts().items():
        for run, switches in chrome_switches(text).items():
            for switch in switches:
                yield release, run, switch


def test_each_feature_that_a_personas_chrome_switched_is_set_alike_or_left_alone() -> None:
    assert differences(_library(), _baseline_texts(), LEFT_ALONE) == []


def test_each_feature_left_alone_is_in_a_personas_chrome_txt() -> None:
    listed = {switch.feature for _, _, switch in _all_switches()}

    assert sorted(set(LEFT_ALONE) - listed) == []


def test_a_feature_left_alone_is_not_set_too() -> None:
    library = _library()
    set_features = (
        library.enabled | library.disabled | {feature for launch in library.launches for feature in launch.features}
    )

    assert sorted(set(LEFT_ALONE) & set_features) == []


def test_each_run_of_the_wire_lists_what_its_chrome_had_switched() -> None:
    for release, text in _baseline_texts().items():
        runs = chrome_switches(text)

        assert {"http1.json", "http2.json", "http3.json"} <= set(runs), release
        assert all(runs.values()), release


def test_the_hints_that_a_session_states_are_the_seeds() -> None:
    configurator = (NATIVE / "network_session_configurator.cc").read_text(encoding="utf-8")
    stated = ",".join(",".join(hint) for hint in _QUIC_HINT.findall(configurator))
    hints = {
        (release, switch.params.get("quic_hints"))
        for release, _, switch in _all_switches()
        if switch.feature == "ConfigureQuicHints"
    }

    assert stated
    assert hints == {(release, stated) for release in WINDOWS_PERSONAS}


def test_the_seeds_launch_of_optimistic_dns_is_read_with_its_parameters() -> None:
    launch = _library().launch_of("OptimisticDnsForTcp")

    assert launch == Launch(
        "OptimisticDnsForTcp",
        "OptimisticDns_AdjustIPv6_100ms_IPv6RTT_1_1",
        {
            "IPv6FallbackMax": "1500ms",
            "IPv6FallbackMin": "50ms",
            "IPv6FallbackRTTMultiplier": "1.1",
            "fallback_time": "100ms",
            "use_stale_connectors": "true",
        },
        ("AdjustIPv6FallbackTime", "EnableIntermediateDnsResults", "IPv6FallbackBasedOnRTT", "OptimisticDnsForTcp"),
    )


def _with_line(text: str, run: str, heading: str, line: str) -> str:
    """Return chrome.txt's text with a line added under a heading of a run's part."""
    start = text.index(f"{run}: the network-related part")
    position = text.index(f"{heading}\n", start) + len(heading) + 1
    return text[:position] + f"  {line}\n" + text[position:]


def _engine_text() -> str:
    return _baseline_texts()[ENGINE_RELEASE]


def test_a_launch_that_feature_list_cc_does_not_set_is_noticed() -> None:
    text = _with_line(_engine_text(), "http2.json", "--enable-features:", "HappyEyeballsV3<HappyEyeballsV3")

    assert differences(_library(), {ENGINE_RELEASE: text}, LEFT_ALONE) == [
        f"{ENGINE_RELEASE} http2.json: HappyEyeballsV3 is on through HappyEyeballsV3 with {{}}, and "
        "native/feature_list.cc does not set it: set it there if every installation of that Chrome has it so, or name "
        "it in LEFT_ALONE"
    ]


def test_a_feature_that_a_personas_chrome_had_off_is_noticed() -> None:
    text = _with_line(_engine_text(), "http1.json", "--disable-features:", "TryQuicByDefault<KillSwitch")

    assert differences(_library(), {ENGINE_RELEASE: text}, LEFT_ALONE) == [
        f"{ENGINE_RELEASE} http1.json: TryQuicByDefault is off through KillSwitch with {{}}, and "
        "native/feature_list.cc turns it on"
    ]


def test_other_parameters_are_noticed() -> None:
    text = _engine_text().replace("fallback_time/100ms", "fallback_time/150ms")

    found = differences(_library(), {ENGINE_RELEASE: text}, LEFT_ALONE)

    assert len(found) == 4
    assert all("'fallback_time': '150ms'" in line and "'fallback_time': '100ms'" in line for line in found)


def test_parameters_of_a_feature_that_feature_list_cc_turns_on_without_them_are_noticed() -> None:
    text = _with_line(
        _engine_text(), "http3.json", "--force-fieldtrial-params:", "StructuredHeadersInRust.EnabledLaunch:a/b"
    )

    assert differences(_library(), {ENGINE_RELEASE: text}, LEFT_ALONE) == [
        f"{ENGINE_RELEASE} http3.json: StructuredHeadersInRust is on through StructuredHeadersInRust/EnabledLaunch "
        "with {'a': 'b'}, and native/feature_list.cc turns it on with no parameters"
    ]


def test_a_launch_that_the_engine_releases_chrome_no_longer_has_is_noticed() -> None:
    text = _engine_text().replace("  EnableIntermediateDnsResults<OptimisticDnsForTcp\n", "")

    assert differences(_library(), {ENGINE_RELEASE: text}, LEFT_ALONE) == [
        f"{ENGINE_RELEASE} http1.json: EnableIntermediateDnsResults is not on through "
        "OptimisticDnsForTcp/OptimisticDns_AdjustIPv6_100ms_IPv6RTT_1_1, as native/feature_list.cc turns it on"
    ]


@pytest.mark.parametrize("release", sorted(set(WINDOWS_PERSONAS) - {ENGINE_RELEASE}))
def test_an_older_chrome_release_may_lack_a_launch_of_the_engine_release(release: str) -> None:
    text = _baseline_texts()[release].replace("  OptimisticDnsForTcp<OptimisticDnsForTcp\n", "")

    assert differences(_library(), {release: text}, LEFT_ALONE) == []
