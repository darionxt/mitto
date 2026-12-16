"""native/feature_list.cc against the features that each Persona's Chrome had switched when it recorded its Baselines.

A Session runs with the //net features that native/feature_list.cc states: one list for every Persona, as
base::FeatureList is the process's. chrome.txt beside each Persona's Baselines lists, for each run of the wire, the
network-related features that its Chrome had switched, each with the field trial that switched it and that trial's
parameters. Each feature that it lists is set the same way in feature_list.cc, with the same parameters, or is one that
LEFT_ALONE names with the reason a Session leaves it. Where an older Chrome Release's chrome.txt switches a feature that
the Engine Release's switches too, the Engine Release's decides. So the launches of the seed that the next Baselines are
recorded with show up here, and so do the studies that end. docs/baselines.md, "The features of //net", says how each is
decided.

These tests need no native library.
"""

import re
import urllib.parse
from collections.abc import Iterator, Mapping
from dataclasses import dataclass, field
from pathlib import Path

from mitto._persona import ENGINE_RELEASE_PERSONA, WINDOWS_PERSONAS
from tools.capture import CLICK_RUNS, DOCUMENT_RUNS, RUNS, STYLE_RUNS
from tools.parity import BASELINES_DIRECTORY

NATIVE = Path(__file__).resolve().parents[2] / "native"

ENGINE_RELEASE = next(release for release, persona in WINDOWS_PERSONAS.items() if persona == ENGINE_RELEASE_PERSONA)

# The features that a Persona's chrome.txt lists and a Session leaves as they are, with why. Most live outside what a
# Session runs of Chrome's code. chrome.txt names a feature that has to do with the network in its name, whether or not
# it is //net's. A key "Feature<Study/Group" leaves the feature alone only where that group of that study switches it, as
# for a study that is not at 100%, so that another group or study of it shows up and the split is looked at again.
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
    "LogicalClearHttpCache<SpeedUpClearSiteDataCacheDeletion/Enabled_20261209": (
        "not at 100%: the group turns it on for half the installations of 156.0.8078.12 and later, so a Session keeps "
        "//net's default"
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

# The features that native/feature_list.cc sets by name as the Engine Release has them by default, by their BASE_FEATURE,
# so that its chrome.txt need not list them, with whether that is on. Each other feature that it sets by name is the
# seed's, which that chrome.txt shows, so that a study that ends shows up.
ENGINE_DEFAULTS = {
    "AddTLSServerHandshakePadding": False,
    "AlpsForHttp2": True,
    "EnableTLS13EarlyData": False,
    "HttpCacheZstdCompression": True,
    "HttpCacheZstdDecompression": True,
    "IgnoreIpMatching": False,
    "IgnoreQuicCryptoConfigMemoryPressure": True,
    "NonMtcTrustAnchorIDs": True,
    "TLSTrustAnchorIDs": True,
    "TlsGreaseSigalgs": True,
    "TryQuicByDefault": True,
    "UseNewAlpsCodepointHttp2": True,
    "VerifyMTCs": False,
}

_RUN = re.compile(r"(?P<run>\S+\.json): the network-related part of chrome://version/\?show-variations-cmd in the ")
_NAME = re.compile(r"\bk(\w+)\.name\b")
_FEATURE = re.compile(r"&\s*(?:\w+::)*k(\w+)\b")
# A string literal, which stays whole, or a comment, which goes.
_COMMENT = re.compile(r'("(?:\\.|[^"\\\n])*")|//[^\n]*')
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


def _without_comments(text: str) -> str:
    return _COMMENT.sub(lambda match: match.group(1) or "", text)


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
    text = _without_comments(text)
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


def differences(
    library: LibraryFeatures,
    chrome_txt: Mapping[str, str],
    left_alone: Mapping[str, str],
    engine_defaults: Mapping[str, bool],
) -> list[str]:
    """Return how the switches of each Persona's chrome.txt differ from feature_list.cc, one line each.

    Args:
        library: What feature_list.cc turns on and off.
        chrome_txt: The text of each Persona's chrome.txt, by Chrome Release.
        left_alone: The features that a Session leaves as they are, by name or as "Feature<Study/Group".
        engine_defaults: The features that feature_list.cc may set by name as the Engine Release has them by default,
            with whether that is on.
    """
    engine = chrome_switches(chrome_txt[ENGINE_RELEASE]) if ENGINE_RELEASE in chrome_txt else {}
    decided_by_engine = {switch.feature for switches in engine.values() for switch in switches}
    found: dict[tuple[str, str], str] = {}
    for release, text in chrome_txt.items():
        for run, switches in chrome_switches(text).items():
            for switch in switches:
                if _left_alone(switch, left_alone) or (release, switch.feature) in found:
                    continue
                if release != ENGINE_RELEASE and switch.feature in decided_by_engine:
                    continue
                where = f"{release} {run}: {switch.feature} is {_wanted(switch)}"
                problem = _difference(library, switch)
                if problem:
                    found[release, switch.feature] = f"{where}, and native/feature_list.cc {problem}"
    for launch in library.launches:
        for feature in launch.features:
            for run, switches in engine.items():
                if not any(_is_launch(switch, feature, launch) for switch in switches):
                    found[ENGINE_RELEASE, feature] = (
                        f"{ENGINE_RELEASE} {run}: {feature} is not on through {launch.study}/{launch.group}, "
                        "as native/feature_list.cc turns it on"
                    )
                    break
    for feature in sorted(library.enabled | library.disabled):
        if engine_defaults.get(feature) == (feature in library.enabled):
            continue
        for run, switches in engine.items():
            if not any(switch.feature == feature for switch in switches):
                state = "on" if feature in library.enabled else "off"
                found[ENGINE_RELEASE, feature] = (
                    f"{ENGINE_RELEASE} {run}: {feature} is not switched, as native/feature_list.cc turns it {state}: "
                    "leave it to its default there, or name it in ENGINE_DEFAULTS if that is its default"
                )
                break
    # //base lets the list of features off win, so a feature in both lists says one thing and does another.
    for feature in sorted(library.enabled & library.disabled):
        found["", feature] = f"native/feature_list.cc turns {feature} both on and off"
    return sorted(found.values())


def _left_alone(switch: Switch, left_alone: Mapping[str, str]) -> bool:
    return switch.feature in left_alone or _scoped(switch) in left_alone


def _scoped(switch: Switch) -> str:
    return f"{switch.feature}<{switch.study}/{switch.group}"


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
    assert differences(_library(), _baseline_texts(), LEFT_ALONE, ENGINE_DEFAULTS) == []


def test_each_engine_default_is_set_by_name_in_feature_list_cc_to_that_default() -> None:
    library = _library()

    assert (
        sorted(
            name for name, on in ENGINE_DEFAULTS.items() if name not in (library.enabled if on else library.disabled)
        )
        == []
    )


def test_each_feature_left_alone_is_in_a_personas_chrome_txt() -> None:
    listed = {name for _, _, switch in _all_switches() for name in (switch.feature, _scoped(switch))}

    assert sorted(set(LEFT_ALONE) - listed) == []


def test_a_feature_left_alone_is_not_set_too() -> None:
    library = _library()
    set_features = (
        library.enabled | library.disabled | {feature for launch in library.launches for feature in launch.features}
    )

    assert sorted({name.partition("<")[0] for name in LEFT_ALONE} & set_features) == []


def test_each_run_of_the_wire_lists_what_its_chrome_had_switched() -> None:
    wire_runs = {f"{run.name}.json" for run in (*RUNS, *DOCUMENT_RUNS)}
    # The runs of style and clicks came after the others, so a release recorded before them lists none of them.
    later_runs = {f"{run.name}.json" for run in (*STYLE_RUNS, *CLICK_RUNS)}

    for release, text in _baseline_texts().items():
        runs = chrome_switches(text)

        assert set(runs) in (wire_runs, wire_runs | later_runs), release
        assert all(runs.values()), release


def test_the_hints_that_a_session_states_are_the_seeds() -> None:
    configurator = (NATIVE / "network_session_configurator.cc").read_text(encoding="utf-8")
    stated = ",".join(",".join(hint) for hint in _QUIC_HINT.findall(_without_comments(configurator)))
    hints: dict[tuple[str, str], list[tuple[bool, str | None]]] = {
        (release, run): [] for release, text in _baseline_texts().items() for run in chrome_switches(text)
    }
    for release, run, switch in _all_switches():
        if switch.feature == "ConfigureQuicHints":
            hints[release, run].append((switch.enabled, switch.params.get("quic_hints")))

    assert stated
    assert hints == {where: [(True, stated)] for where in hints}


# A feature_list.cc and a chrome.txt of their own, for the tests of the comparison, so that a new seed changes none of
# them.
_FEATURE_LIST = """
  // A comment that names net::features::kInAComment.name counts for nothing.
  const std::vector<std::string_view> enable_features = {
      net::features::kOnByName.name,
  };
  const std::vector<std::string_view> disable_features = {
      net::features::kOffByName.name,
  };
  const std::vector<SeedLaunch> launches = {
      {
          .study = "Study",
          .group = "Group",
          .params = {{"ratio", "1.1"}, {"time", "100ms"}},
          .features = {&net::features::kLaunched, &other::kAlsoLaunched},
      },
  };
"""
_OLDER_RELEASE = min(set(WINDOWS_PERSONAS) - {ENGINE_RELEASE})


def _chrome_txt(
    *,
    run: str = "http1.json",
    params: str = "Study.Group:ratio/1%2E1/time/100ms",
    enabled: tuple[str, ...] = ("AlsoLaunched<Study", "Launched<Study", "OnByName<OnStudy"),
    disabled: tuple[str, ...] = ("OffByName<OffStudy",),
) -> str:
    """Return a chrome.txt with one run, whose Chrome had what _FEATURE_LIST states, unless told otherwise."""
    lines = [
        f"{run}: the network-related part of chrome://version/?show-variations-cmd in the Chrome that recorded it",
        "--force-fieldtrials:",
        "  OffStudy/Disabled",
        "  OnStudy/EnabledLaunch",
        "  Study/Group",
        "--force-fieldtrial-params:",
        *(f"  {line}" for line in params.splitlines()),
        "--enable-features:",
        *(f"  {feature}" for feature in enabled),
        "--disable-features:",
        *(f"  {feature}" for feature in disabled),
    ]
    return "\n".join(lines) + "\n"


def _differences(chrome_txt: Mapping[str, str], left_alone: Mapping[str, str] | None = None) -> list[str]:
    return differences(library_features(_FEATURE_LIST), chrome_txt, left_alone or {}, {})


def test_the_text_of_feature_list_cc_is_read() -> None:
    assert library_features(_FEATURE_LIST) == LibraryFeatures(
        enabled=frozenset({"OnByName"}),
        disabled=frozenset({"OffByName"}),
        launches=(Launch("Study", "Group", {"ratio": "1.1", "time": "100ms"}, ("Launched", "AlsoLaunched")),),
    )


def test_the_switches_of_chrome_txt_are_read() -> None:
    assert chrome_switches(_chrome_txt()) == {
        "http1.json": [
            Switch("AlsoLaunched", True, "Study", "Group", {"ratio": "1.1", "time": "100ms"}),
            Switch("Launched", True, "Study", "Group", {"ratio": "1.1", "time": "100ms"}),
            Switch("OnByName", True, "OnStudy", "EnabledLaunch"),
            Switch("OffByName", False, "OffStudy", "Disabled"),
        ]
    }


def test_switches_set_alike_differ_in_nothing() -> None:
    assert _differences({ENGINE_RELEASE: _chrome_txt(), _OLDER_RELEASE: _chrome_txt()}) == []


def test_a_launch_that_feature_list_cc_does_not_set_is_noticed() -> None:
    text = _chrome_txt(enabled=("AlsoLaunched<Study", "Launched<Study", "New<NewStudy", "OnByName<OnStudy"))

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: New is on through NewStudy with {{}}, and native/feature_list.cc does not set "
        "it: set it there if every installation of that Chrome has it so, or name it in LEFT_ALONE"
    ]


def test_a_feature_left_alone_is_not_compared() -> None:
    text = _chrome_txt(enabled=("AlsoLaunched<Study", "Launched<Study", "New<NewStudy", "OnByName<OnStudy"))

    assert _differences({ENGINE_RELEASE: text}, {"New": "why"}) == []


def test_a_feature_that_a_personas_chrome_had_off_is_noticed() -> None:
    text = _chrome_txt(
        enabled=("AlsoLaunched<Study", "Launched<Study"), disabled=("OffByName<OffStudy", "OnByName<KillSwitch")
    )

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: OnByName is off through KillSwitch with {{}}, and native/feature_list.cc turns "
        "it on"
    ]


def test_other_parameters_are_noticed() -> None:
    text = _chrome_txt(params="Study.Group:ratio/1%2E1/time/150ms")

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: {feature} is on through Study/Group with {{'ratio': '1.1', 'time': '150ms'}}, "
        "and native/feature_list.cc turns it on through Study/Group with {'ratio': '1.1', 'time': '100ms'}"
        for feature in ("AlsoLaunched", "Launched")
    ]


def test_parameters_of_a_feature_that_feature_list_cc_turns_on_without_them_are_noticed() -> None:
    text = _chrome_txt(params="OnStudy.EnabledLaunch:a/b\nStudy.Group:ratio/1%2E1/time/100ms")

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: OnByName is on through OnStudy/EnabledLaunch with {{'a': 'b'}}, and "
        "native/feature_list.cc turns it on with no parameters"
    ]


def test_a_launch_that_the_engine_releases_chrome_no_longer_has_is_noticed() -> None:
    text = _chrome_txt(enabled=("Launched<Study", "OnByName<OnStudy"))

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: AlsoLaunched is not on through Study/Group, as native/feature_list.cc turns it on"
    ]


def test_an_older_chrome_release_may_lack_a_launch_of_the_engine_release() -> None:
    older = _chrome_txt(enabled=("OnByName<OnStudy",), params="")

    assert _differences({ENGINE_RELEASE: _chrome_txt(), _OLDER_RELEASE: older}) == []


def test_the_engine_release_decides_a_feature_that_an_older_release_switches_otherwise() -> None:
    older = _chrome_txt(
        params="Study.Group:ratio/1%2E1/time/120ms",
        enabled=("AlsoLaunched<Study", "Launched<Study"),
        disabled=("OffByName<OffStudy", "OnByName<KillSwitch"),
    )

    assert _differences({ENGINE_RELEASE: _chrome_txt(), _OLDER_RELEASE: older}) == []


def test_a_feature_that_only_an_older_release_switches_is_compared() -> None:
    older = _chrome_txt(disabled=("OffByName<OffStudy", "Other<OtherStudy"))

    assert _differences({ENGINE_RELEASE: _chrome_txt(), _OLDER_RELEASE: older}) == [
        f"{_OLDER_RELEASE} http1.json: Other is off through OtherStudy with {{}}, and native/feature_list.cc does not "
        "set it: set it there if every installation of that Chrome has it so, or name it in LEFT_ALONE"
    ]


def test_a_feature_left_alone_where_one_group_switches_it_is_compared_where_another_does() -> None:
    text = _chrome_txt(enabled=("AlsoLaunched<Study", "Launched<Study", "New<NewStudy", "OnByName<OnStudy"))
    text = text.replace("--force-fieldtrials:\n", "--force-fieldtrials:\n  NewStudy/Half\n")

    assert _differences({ENGINE_RELEASE: text}, {"New<NewStudy/Half": "why"}) == []
    assert len(_differences({ENGINE_RELEASE: text}, {"New<NewStudy/Launch": "why"})) == 1
    assert len(_differences({ENGINE_RELEASE: text}, {"New<OtherStudy/Half": "why"})) == 1


def test_a_study_of_a_feature_set_by_name_that_the_engine_releases_chrome_no_longer_has_is_noticed() -> None:
    text = _chrome_txt(enabled=("AlsoLaunched<Study", "Launched<Study"))

    assert _differences({ENGINE_RELEASE: text}) == [
        f"{ENGINE_RELEASE} http1.json: OnByName is not switched, as native/feature_list.cc turns it on: leave it to its "
        "default there, or name it in ENGINE_DEFAULTS if that is its default"
    ]
    assert differences(library_features(_FEATURE_LIST), {ENGINE_RELEASE: text}, {}, {"OnByName": True}) == []
    assert len(differences(library_features(_FEATURE_LIST), {ENGINE_RELEASE: text}, {}, {"OnByName": False})) == 1


def test_a_parameter_with_two_slashes_and_a_comment_after_it_is_read_whole() -> None:
    text = _FEATURE_LIST.replace(
        '{"time", "100ms"}},', '{"time", "100ms"}, {"url", "https://example.test/"}},  // A "comment".'
    )

    assert library_features(text).launches[0].params == {
        "ratio": "1.1",
        "time": "100ms",
        "url": "https://example.test/",
    }


def test_a_feature_turned_both_on_and_off_is_noticed() -> None:
    text = _FEATURE_LIST.replace("kOffByName.name,", "kOffByName.name, net::features::kOnByName.name,")

    assert differences(library_features(text), {ENGINE_RELEASE: _chrome_txt()}, {}, {"OnByName": True}) == [
        f"{ENGINE_RELEASE} http1.json: OnByName is on through OnStudy/EnabledLaunch with {{}}, and "
        "native/feature_list.cc turns it off",
        "native/feature_list.cc turns OnByName both on and off",
    ]
