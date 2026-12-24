// What tests/test_page_style_layout.py runs in the Page program, and ran in Chrome for the recording. No element has a
// box, as a grid with one shows the tracks that layout gave it.
(() => {
  const cases = {};
  const root = document.createElement("div");
  root.style.display = "none";
  document.body.append(root);
  const parent = document.createElement("div");
  const p = document.createElement("p");
  parent.append(p);
  root.append(parent);

  const read = (names) => {
    const style = getComputedStyle(p);
    return names.split(" ").map((name) => style.getPropertyValue(name));
  };
  // For each value, what the properties in `names` give for `name: value`.
  const each = (name, names, values) => {
    for (const value of values) {
      p.style.cssText = `${name}: ${value}`;
      cases[`${name}: ${value}`] = read(names);
    }
    p.style.cssText = "";
  };
  const all = (names, declarations) => {
    for (const css of declarations) {
      p.style.cssText = css;
      cases[css] = read(names);
    }
    p.style.cssText = "";
  };
  const inherited = (name, names, values) => {
    for (const value of values) {
      parent.style.cssText = `${name}: ${value}`;
      p.style.cssText = `${name}: inherit`;
      cases[`inherited ${name}: ${value}`] = read(names);
    }
    parent.style.cssText = p.style.cssText = "";
  };

  // Alignment.
  for (const name of ["align-content", "justify-content"]) {
    each(name, `${name} place-content`, ["normal", "baseline", "first baseline", "last baseline", "center", "safe center",
      "unsafe end", "start", "left", "unsafe right", "flex-start", "safe flex-end", "space-between", "space-around",
      "space-evenly", "stretch"]);
  }
  each("place-content", "align-content justify-content place-content", ["center", "center start", "baseline",
    "space-between stretch", "safe center unsafe end", "normal", "baseline center"]);
  for (const name of ["align-items", "align-self", "justify-items", "justify-self"]) {
    each(name, `${name} ${name.startsWith("align") ? name.replace("align", "place") : name.replace("justify", "place")}`,
      ["auto", "normal", "stretch", "baseline", "first baseline", "last baseline", "center", "safe center", "unsafe self-end",
        "self-start", "flex-start", "flex-end", "start", "end", "anchor-center", "safe anchor-center", "left", "unsafe right",
        "legacy", "legacy center", "left legacy", "right legacy"]);
  }
  each("place-items", "align-items justify-items place-items", ["center", "center legacy", "stretch legacy left",
    "last baseline", "normal safe end"]);
  each("place-self", "align-self justify-self place-self", ["auto", "center auto", "anchor-center", "last baseline left"]);
  for (const value of ["legacy", "legacy left", "center", "normal"]) {
    parent.style.justifyItems = value;
    for (const own of ["", "legacy", "legacy right", "normal", "inherit"]) {
      p.style.justifyItems = own;
      cases[`justify-items: ${own} in ${value}`] = read("justify-items place-items");
    }
  }
  parent.style.cssText = p.style.cssText = "";

  // Flexible boxes.
  each("flex-wrap", "flex-wrap flex-flow", ["nowrap", "wrap", "wrap-reverse", "balance", "balance wrap", "wrap-reverse balance",
    "balance nowrap"]);
  each("flex-flow", "flex-direction flex-wrap flex-flow", ["row", "column wrap", "wrap-reverse row-reverse", "column-reverse",
    "balance column"]);
  each("flex", "flex-grow flex-shrink flex-basis flex", ["none", "auto", "initial", "2", "2 3", "1 1 10%", "1 30px", "0 0 content",
    "calc(1 + 1) 0 calc(10px + 5%)", "1 1 0", "1 min-content"]);
  each("order", "order", ["3", "-2", "calc(1.5)", "calc(7 / 2)"]);

  // Gaps.
  each("gap", "row-gap column-gap gap", ["normal", "1em", "10% 5px", "5px normal", "calc(1px + 2%)", "0"]);
  for (const axis of ["column", "row"]) {
    each(`${axis}-rule-width`, `${axis}-rule-width ${axis}-rule`, ["thin", "medium", "thick", "3.7px", "0.2px", "1em, 2px",
      "repeat(2, 1px 2px, 3px)", "repeat(2, 1px, 2px)", "repeat(auto, 1px, 2.5px), 5px", "0, repeat(calc(1 + 1), thin)"]);
    each(`${axis}-rule-style`, `${axis}-rule-style ${axis}-rule`, ["none", "solid", "dotted, hidden", "repeat(auto, dashed)",
      "repeat(3, double, none)"]);
    each(`${axis}-rule-color`, `${axis}-rule-color ${axis}-rule`, ["red", "currentcolor", "red, blue", "repeat(2, lime, canvas)",
      "color-mix(in srgb, red, blue)", "repeat(auto, light-dark(red, blue))"]);
    each(`${axis}-rule`, `${axis}-rule-width ${axis}-rule-style ${axis}-rule-color ${axis}-rule`, ["none", "1px solid red",
      "solid", "red", "1px solid red, 2px dashed", "repeat(2, 1px solid red, thick dotted)", "repeat(auto, 1px solid lime)",
      "repeat(auto, 1px solid lime), 2px"]);
    all(`${axis}-rule`, [`${axis}-rule: 1px solid red, 2px; ${axis}-rule-width: 1px`,
      `${axis}-rule: repeat(2, 1px solid); ${axis}-rule-width: repeat(3, 1px)`,
      `${axis}-rule: repeat(2, 1px solid); ${axis}-rule-width: repeat(auto, 1px)`,
      `${axis}-rule: repeat(2, 1px solid); ${axis}-rule-width: 1px`]);
    each(`${axis}-rule-inset`, `${axis}-rule-inset-cap-start ${axis}-rule-inset-cap-end ${axis}-rule-inset-junction-start
      ${axis}-rule-inset-junction-end ${axis}-rule-inset-cap ${axis}-rule-inset-junction ${axis}-rule-inset-start
      ${axis}-rule-inset-end ${axis}-rule-inset`.replace(/\s+/g, " "), ["1px", "1px 2px", "1px 2px / 3px", "1px / 3px",
      "10% calc(1px + 2%)", "-1em", "overlap-join", "auto"]);
    each(`${axis}-rule-break`, `${axis}-rule-break`, ["none", "normal", "intersection", "spanning-item"]);
    each(`${axis}-rule-visibility-items`, `${axis}-rule-visibility-items`, ["all", "around", "between", "normal"]);
  }
  each("rule", "rule rule-width rule-style rule-color column-rule row-rule", ["1px solid red", "none", "repeat(auto, 1px solid)"]);
  all("rule rule-width rule-style rule-color rule-break rule-visibility-items", ["column-rule: 1px solid red",
    "column-rule-width: 5px, 2px; row-rule-width: 5px", "rule: 1px solid, 2px dashed; rule-width: 1px"]);
  each("rule-inset", "rule-inset rule-inset-cap rule-inset-junction rule-inset-start rule-inset-end", ["2px", "1px 2px",
    "1px 2px / 3px 4px"]);
  all("rule-inset rule-inset-cap rule-inset-junction rule-inset-start rule-inset-end", ["column-rule-inset-cap: 1px",
    "rule-inset-start: 3px"]);
  for (const name of ["rule-width: 3px, 7px", "column-rule-width: inherit; row-rule-width: inherit"]) {
    p.style.cssText = name;
    cases[`${name} with no style`] = read("column-rule-width row-rule-width");
  }
  p.style.cssText = "";
  for (const zoom of ["1", "1.5", "2"]) {
    parent.style.cssText = "rule: 3.5px solid, repeat(2, 1px)";
    p.style.cssText = `zoom: ${zoom}; rule-width: inherit; rule-style: solid`;
    cases[`rule widths in zoom ${zoom}`] = read("column-rule-width row-rule-width");
    p.style.cssText = `zoom: ${zoom}`;
    cases[`no rules in zoom ${zoom}`] = read("column-rule-width row-rule-width column-rule");
  }
  parent.style.cssText = p.style.cssText = "";

  // Columns.
  each("columns", "column-width column-count column-height column-wrap columns", ["auto", "3", "10em", "3 10em", "auto 2",
    "2 / 5em", "auto / 10px", "10px 2 / 3px", "auto auto"]);
  for (const name of ["break-after", "break-before"]) {
    each(name, `${name} page-${name} -webkit-column-${name}`, ["auto", "avoid", "always", "page", "left", "right", "recto",
      "verso", "column", "avoid-page", "avoid-column"]);
  }
  each("break-inside", "break-inside page-break-inside -webkit-column-break-inside", ["auto", "avoid", "avoid-page",
    "avoid-column"]);

  // Grids.
  const tracks = ["none", "100px 1fr", "[a] 1fr [b c] 2fr [d]", "repeat(2, 1fr)", "repeat(2, [x] 10px [y])",
    "[a] repeat(2, [x] 10px [y]) [b] auto", "repeat(auto-fill, 100px)", "[a] repeat(auto-fit, [b] 10px [c] 20px [d]) [e] 5px",
    "repeat(auto-fill, minmax(100px, 1fr))", "minmax(0, 1fr) minmax(auto, 2fr) minmax(min-content, 10%)", "fit-content(20em)",
    "min-content max-content auto", "calc(10px + 5%)", "subgrid", "subgrid [a] [b c] []", "subgrid repeat(2, [a] [b])",
    "subgrid [x] repeat(auto-fill, [a] [b]) [c]", "repeat(auto-fill, auto)", "repeat(auto-fill, min-content 10px)",
    "repeat(3, minmax(0, 1fr)) [end]", "repeat(calc(1 + 1), 5px)", "repeat(2, [a] 1px [a])", "0.5fr", "repeat(1, [x] 1px [y] 2px)",
    "1px [a] 2px [a] repeat(2, [a] 3px [a])", "repeat(auto-fill, [a b] 10px [c d])",
    "repeat(1, [a] 10px [b]) repeat(2, [c] 20px [d])", "repeat(2, [a] 10px [b]) repeat(1, [c] 20px [d])",
    "repeat(2, [a] 10px [b]) repeat(2, [c] 20px [d])", "repeat(1, [a] 10px [b]) [x] 5px repeat(1, [c] 20px [d])",
    "[s] repeat(1, [a] 10px [b]) repeat(2, [c] 20px [d]) [e]"];
  for (const name of ["grid-template-columns", "grid-template-rows"]) {
    each(name, `${name} grid-template grid`, tracks);
    inherited(name, name, ["2em [a] repeat(2, 1em)", "repeat(auto-fill, 1em [b])", "subgrid [a]"]);
  }
  for (const name of ["grid-auto-columns", "grid-auto-rows"]) {
    each(name, `${name} grid`, ["auto", "1fr", "10px 20%", "minmax(1px, 2fr) fit-content(3em)", "minmax(auto, 1fr)"]);
  }
  each("grid-auto-flow", "grid-auto-flow grid", ["row", "column", "dense", "column dense", "row dense", "normal"]);
  const areas = "grid-template-areas grid-template-rows grid-template-columns grid-template";
  each("grid-template-areas", areas, ["none", "'a a' 'b .'", "'a   a' '... b'", "'a'"]);
  each("grid-template", areas, ["none", "'a a' 'b c'", "[x] 'a a' 10px [y] 'b .' 1fr [z] / 1fr 2fr", "10px / 1fr",
    "'a' auto 'b' 5px", "auto 1fr / auto 1fr auto", "repeat(2, 10px) / none", "subgrid / subgrid"]);
  all(areas, ["grid-template-areas: 'a' 'b'; grid-template-rows: 1px", "grid-template-areas: 'a' 'b'; grid-template-rows: 1px 2px",
    "grid-template-areas: 'a' 'b'; grid-template-rows: 1px 2px 3px", "grid-template-areas: 'a'; grid-template-rows: repeat(1, 2px)",
    "grid-template-areas: 'a'; grid-template-rows: subgrid"]);
  each("grid", "grid", ["none", "auto-flow / 1fr", "1fr / auto-flow dense 10px", "'a' 1fr / 2fr", "auto-flow 10px / repeat(2, 1fr)"]);
  for (const name of ["grid-row-start", "grid-column-end"]) {
    each(name, `${name} grid-area grid-row grid-column`, ["auto", "2", "-3", "span 2", "span 1", "span a", "a", "a 2", "span a 3",
      "a -1", "span a 1", "1 a", "calc(1 + 1)", "\\31 a"]);
  }
  each("grid-area", "grid-row-start grid-column-start grid-row-end grid-column-end grid-row grid-column grid-area", ["a", "1",
    "1 / 2", "1 / 2 / 3", "1 / 2 / 3 / 4", "a / b", "a / a / a / a", "a / b / c", "auto", "auto / 1", "span 2 / a / auto / a",
    "1 / a / auto / auto", "a / auto"]);
  each("grid-row", "grid-row-start grid-row-end grid-row", ["1 / 3", "a", "a / b", "span 2", "auto / span 3", "a / a", "a / auto"]);

  // Anchors.
  each("anchor-name", "anchor-name", ["none", "--a", "--a, --b"]);
  each("anchor-scope", "anchor-scope", ["none", "all", "--a, --b"]);
  each("timeline-scope", "timeline-scope", ["none", "all", "--a, --b"]);
  each("position-anchor", "position-anchor", ["auto", "none", "normal", "--a"]);
  inherited("position-anchor", "position-anchor", ["auto", "none", "--a"]);
  const regions = ["none", "top", "top left", "top span-left", "center", "span-all", "center center", "start", "start end",
    "block-start", "inline-end", "block-start span-all", "start span-all", "span-all start", "span-all inline-end",
    "block-start center", "center inline-start", "self-start", "self-block-start center", "self-block-start self-inline-end",
    "span-start span-end", "span-block-start span-inline-end", "span-self-start", "x-start", "span-x-start y-end", "top span-all",
    "self-x-start bottom", "span-self-x-end", "end end", "span-block-end span-all", "center span-all", "x-self-start top",
    "span-x-self-start y-self-end", "bottom center", "left", "span-all span-self-end", "inline-start block-end"];
  each("position-area", "position-area", regions);
  inherited("position-area", "position-area", ["top left", "none", "start"]);
  each("position-try-fallbacks", "position-try-fallbacks position-try", ["none", "--a", "flip-block", "--a flip-block flip-inline",
    "flip-start --a", "flip-inline flip-block", "top left", "--a, bottom, flip-inline", "start span-all, flip-start flip-block",
    "flip-x", "flip-y --b", "flip-inline flip-start flip-block", "flip-x flip-y flip-start"]);
  each("position-try", "position-try-order position-try-fallbacks position-try", ["none", "most-width --a", "normal flip-block",
    "most-inline-size none", "most-height top, left"]);
  each("position-visibility", "position-visibility", ["always", "anchors-visible", "no-overflow", "anchors-valid",
    "anchors-valid no-overflow", "anchors-visible no-overflow anchors-valid"]);

  // Scrolling.
  each("scroll-snap-type", "scroll-snap-type", ["none", "x", "y mandatory", "both proximity", "block mandatory", "inline", "pair", "pair mandatory"]);
  each("scroll-snap-align", "scroll-snap-align", ["none", "start", "start end", "center center", "none end"]);
  each("scroll-marker-group", "scroll-marker-group", ["none", "before", "after", "before tabs", "links after", "after links"]);
  each("scroll-target-group", "scroll-target-group", ["none", "auto"]);
  each("scroll-initial-target", "scroll-initial-target", ["none", "nearest"]);
  const timeline = (kind, lists) => {
    const names = `${kind}-name ${kind}-axis ${kind === "view-timeline" ? `${kind}-inset ` : ""}${kind}`;
    all(names, lists);
  };
  timeline("scroll-timeline", ["scroll-timeline: none", "scroll-timeline: --a", "scroll-timeline: --a x, --b",
    "scroll-timeline: none inline", "scroll-timeline-name: --a, none", "scroll-timeline-name: --a, --b; scroll-timeline-axis: x",
    "scroll-timeline-name: --a, --b; scroll-timeline-axis: x, block", "scroll-timeline-axis: x, y",
    "scroll-timeline-axis: block, block", "scroll-timeline-name: --a, --b; scroll-timeline-axis: block"]);
  timeline("view-timeline", ["view-timeline: --a", "view-timeline: --a x 10px, --b 5% auto", "view-timeline-inset: 10px, auto 1em",
    "view-timeline-inset: auto auto", "view-timeline-inset: 10px 10px", "view-timeline-name: --a, --b; view-timeline-inset: auto, 2px",
    "view-timeline-name: --a, --b; view-timeline-inset: 2px", "view-timeline: --a 1px 2px"]);

  // Containers and view transitions.
  each("container-name", "container-name container", ["none", "a", "a b", "\\31 a"]);
  each("container-type", "container-type container", ["normal", "size", "inline-size", "scroll-state", "size scroll-state",
    "inline-size scroll-state", "anchored"]);
  each("container", "container-name container-type container", ["a / size", "a b", "none / inline-size"]);
  each("view-transition-name", "view-transition-name", ["none", "a", "auto", "match-element", "\\31 a"]);
  each("view-transition-class", "view-transition-class", ["none", "a", "a b", "\\31 a b"]);
  each("view-transition-scope", "view-transition-scope", ["none", "all"]);
  each("view-transition-group", "view-transition-group", ["normal", "contain", "nearest", "a"]);

  // Animations and transitions.
  const animation = "animation-delay animation-duration animation-timing-function animation-iteration-count animation-direction "
    + "animation-fill-mode animation-play-state animation-name animation-timeline animation-composition animation";
  each("animation", animation, ["none", "a", "1s a", "a 1s 2s", "a 2s ease-in-out infinite alternate both paused", "2s", "0s 1s a",
    "a 1s, b 2s linear", "linear 1s linear", "forwards 1s both forwards", "'none' 1s", "reverse reverse", "paused running 1s",
    "a 1s steps(3, jump-none)", "a 1s cubic-bezier(0.1, 0.7, 1, 0.1)", "a 1s linear(0, 0.5 20%, 1)", "a 1.5",
    "a 1s step-start", "a 1s steps(1, end)", "'a b' 1s", "a auto", "a calc(1s + 500ms)", "a 250ms", "none 1s forwards"]);
  all(animation, ["animation: a 1s; animation-timeline: --t", "animation: a 1s; animation-timeline: auto, auto",
    "animation-name: a, b, c; animation-duration: 1s, 2s", "animation-name: a; animation-duration: 1s, 2s",
    "animation-duration: auto", "animation-duration: auto, 1s; animation-timeline: scroll()", "animation-timeline: none",
    "animation-timeline: view(), scroll(root x)", "animation-timeline: view(x 10px auto)", "animation-timeline: scroll(self block)",
    "animation-timeline: scroll(nearest y)", "animation-timeline: view(1em 2em)", "animation-composition: add, accumulate",
    "animation-delay: -1s, calc(2 * 100ms)", "animation-iteration-count: 0.5, infinite, calc(3)",
    "animation-timing-function: ease, linear, step-end", "animation-timing-function: cubic-bezier(0.25, 0.1, 0.25, 1)",
    "animation-timing-function: steps(2, start), steps(2, jump-both), steps(4, jump-end)",
    "animation-timing-function: linear(0 10%, 1), linear(0, 1)", "animation-direction: alternate-reverse",
    "animation-fill-mode: none, both"]);
  each("animation-range", "animation-range-start animation-range-end animation-range animation", ["normal", "entry", "entry 10%",
    "entry exit", "entry 10% exit 90%", "10% 50%", "10px", "entry, exit", "cover 0% cover 100%", "normal 50%", "10% normal",
    "entry 1em", "contain calc(10% + 5px)", "0% 100%", "entry normal", "normal entry", "entry-crossing exit-crossing 20%"]);
  all("animation-range animation-range-start animation-range-end", ["animation-range-start: 10%, 20%",
    "animation-range-end: entry", "animation-range-start: entry; animation-range-end: 100%", "animation-range-start: 0%"]);
  const transition = "transition-property transition-duration transition-timing-function transition-delay transition-behavior transition";
  each("transition", transition, ["none", "all", "opacity 1s", "opacity 1s 2s", "1s", "opacity 0s 1s",
    "color 1s linear, width 2s ease-in 3s", "display 1s allow-discrete", "all 1s steps(2)", "--x 1s", "unknown 1s", "opacity",
    "-webkit-transform 1s", "margin 1s allow-discrete", "all 0s ease 0s", "WIDTH 1s"]);
  all(transition, ["transition-property: opacity, color, width; transition-duration: 1s, 2s", "transition-duration: 1s, 2s",
    "transition-behavior: allow-discrete", "transition-property: opacity; transition-delay: 1s, 2s",
    "transition-property: none, all", "transition-timing-function: ease-out"]);
  const trigger = "timeline-trigger-name timeline-trigger-source timeline-trigger-activation-range-start "
    + "timeline-trigger-activation-range-end timeline-trigger-active-range-start timeline-trigger-active-range-end "
    + "timeline-trigger-activation-range timeline-trigger-active-range timeline-trigger";
  all(trigger, ["timeline-trigger: none", "timeline-trigger: --a view()", "timeline-trigger: --a scroll() entry 10% exit 90%",
    "timeline-trigger: --a --t 10% 20% / 5% 25%", "timeline-trigger: --a view(), --b", "timeline-trigger-name: --a, --b",
    "timeline-trigger-active-range: 10% normal", "timeline-trigger-active-range: auto 10%", "timeline-trigger-active-range: normal",
    "timeline-trigger-active-range: entry", "timeline-trigger-active-range-start: 10%", "timeline-trigger-active-range-end: 10%",
    "timeline-trigger-activation-range: entry 10%", "timeline-trigger-activation-range-start: 10%, 20%",
    "timeline-trigger-source: auto, view(), none, --x", "animation-name: a"]);
  each("animation-trigger", "animation-trigger", ["none", "--a play", "--a play pause", "--a play-forwards play-backwards, none"]);
  each("trigger-scope", "trigger-scope", ["none", "all", "--a, --b"]);
  for (const [name, value] of [["animation", "a 1s 2s infinite"], ["transition", "opacity 1s"],
    ["animation-range", "entry 1em exit"], ["animation-timeline", "view(2em)"]]) {
    const names = { animation: "animation animation-name", transition: "transition", "animation-range": "animation-range",
      "animation-timeline": "animation-timeline animation-duration" }[name];
    inherited(name, names, [value]);
  }
  // A part that the parent never set still gives the child animation data.
  for (const [own, part] of [["animation-name: foo", "animation-delay"], ["timeline-trigger-name: --a", "timeline-trigger-source"],
    ["", "animation-delay"]]) {
    parent.style.cssText = own;
    p.style.cssText = `${part}: inherit`;
    cases[`${part} of a parent with "${own}"`] = read(`${part} timeline-trigger animation`);
  }
  parent.style.cssText = p.style.cssText = "";
  each("interest-delay", "interest-delay-start interest-delay-end interest-delay", ["normal", "1s", "1s 200ms", "normal 1s",
    "calc(1s + 1ms)"]);
  each("will-change", "will-change", ["auto", "contents", "scroll-position", "transform", "opacity, TOP", "contents, foo, --x",
    "Scroll-Position, Contents", "margin, will", "font"]);
  inherited("will-change", "will-change", ["transform", "auto", "opacity, left"]);

  // What a lengths' zoom does to them.
  p.style.cssText = "zoom: 2; gap: 1em 5px; columns: 10em 2 / 20px; grid-template-columns: 10px minmax(1em, 2fr) fit-content(5px); "
    + "grid-auto-rows: 3px; view-timeline-inset: 10px 1em; animation-range: 10px entry 1em; animation-timeline: view(10px); "
    + "column-rule: 3px solid; rule-inset: 4px; flex-basis: 12px";
  cases["lengths in zoom 2"] = read("gap columns grid-template-columns grid-auto-rows view-timeline-inset animation-range "
    + "animation-timeline column-rule rule-inset flex-basis");
  p.style.cssText = "";

  const widths = "column-rule-width row-rule-width column-rule border-top-width outline-width";
  for (const [around, own] of [["zoom: 2", ""], ["zoom: 2", "rule-style: solid; border-style: solid; outline-style: solid"],
    ["zoom: 2", "rule-width: initial"], ["zoom: 3", "zoom: 0.5; rule-style: solid"]]) {
    parent.style.cssText = around;
    p.style.cssText = own;
    cases[`line widths with "${own}" in ${around}`] = read(widths);
  }
  parent.style.cssText = p.style.cssText = "";

  // A link's rules have one color.
  for (const [what, html] of [["a link", "<a id=e href='x:y'>"], ["an element in a link", "<a href='x:y'><b id=e>"],
    ["an anchor without a link", "<a id=e>"], ["an SVG link", "<svg><a id=e href='x:y'>"]]) {
    for (const css of ["rule: 1px solid red, 2px dotted blue", "rule-color: red", "column-rule-color: repeat(2, red); row-rule-color: blue"]) {
      parent.innerHTML = html;
      const e = parent.querySelector("#e");
      e.style.cssText = css;
      cases[`${what} with ${css}`] = ["column-rule-color", "row-rule-color", "rule-color", "column-rule", "rule"]
        .map((name) => getComputedStyle(e).getPropertyValue(name));
    }
  }
  parent.innerHTML = "<a href='x:y' style='rule-color: red, blue'><b style='rule-color: inherit'></b></a>";
  cases["colors inherited from a link"] = getComputedStyle(parent.querySelector("b")).ruleColor;
  parent.replaceChildren(p);

  // SVG's text has no columns.
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const text = document.createElementNS("http://www.w3.org/2000/svg", "text");
  svg.append(text);
  document.body.append(svg);
  text.style.cssText = "columns: 3 10px; column-rule: 5px solid red; column-gap: 3px; row-rule: 5px solid red; column-span: all";
  cases["columns of SVG text"] = "columns column-count column-width column-rule column-gap row-rule column-span".split(" ")
    .map((name) => getComputedStyle(text).getPropertyValue(name));
  svg.remove();

  // A marker's box is in its scroller's group, whatever the element can hold, from the next layout on.
  const sheet = document.createElement("style");
  sheet.textContent = "#s { overflow: auto; scroll-marker-group: after } #s *::scroll-marker, #s *::before "
    + "{ content: 'x'; display: inline-block; transform: translateX(10px) }";
  document.head.append(sheet);
  const scroller = document.createElement("div");
  scroller.id = "s";
  document.body.append(scroller);
  for (const name of ["p", "img", "br", "input", "canvas", "textarea", "select"]) {
    const element = document.createElement(name);
    scroller.append(element);
    document.body.offsetWidth;
    cases[`transform of a marker of ${name}`] = ["::scroll-marker", "::before"]
      .map((pseudo) => getComputedStyle(element, pseudo).transform);
    element.style.display = "none";
    cases[`transform of a marker of ${name} without a box`] = getComputedStyle(element, "::scroll-marker").transform;
  }
  scroller.remove();
  sheet.remove();

  // What none of them sets.
  cases.initial = read("align-content align-items align-self justify-content justify-items justify-self flex-wrap row-gap "
    + "column-rule row-rule rule rule-inset grid grid-area grid-template anchor-name position-anchor position-area position-try "
    + "scroll-snap-type scroll-snap-align scroll-marker-group scroll-timeline view-timeline container view-transition-name "
    + "view-transition-class animation animation-range transition timeline-trigger timeline-trigger-active-range "
    + "animation-trigger trigger-scope interest-delay will-change");
  root.remove();
  return JSON.stringify(cases);
})();
