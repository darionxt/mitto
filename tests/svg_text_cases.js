// Text in SVG, which tests/test_page_svg_text.py runs in the Page program and compares with what Chrome 157 on Windows
// gave for the same script, in tests/data/svg_text_cases.json. Its value is a function of a font, in base 64, which gives
// the record as JSON: what each case gave, by name. The font is the test's own, whose letters say how wide they are, in
// tests/test_page_svg_text.py. At 20px, A is 20 pixels wide, B and a space are 10, i is 6, and the Hebrew letters are 20
// (alef) and 10 (bet). It is 16 pixels above its baseline and 4 below.

(font) => {
  const face = new FontFace("Test", Uint8Array.from(atob(font), (c) => c.charCodeAt(0)).buffer);
  document.fonts.add(face);

  const cases = {};
  const near = (v) => Math.round(v * 1000) / 1000 || 0;
  const point = (p) => `${near(p.x)},${near(p.y)}`;
  const rect = (r) => `${near(r.x)},${near(r.y)} ${near(r.width)}x${near(r.height)}`;
  const tried = (run) => {
    try {
      return run();
    } catch (e) {
      return `threw ${e.name}: ${e.message}`;
    }
  };
  // A case of markup in an svg at 0,0, of 400 by 200 pixels unless `attributes` say something else: what `run` gives,
  // which may change the markup.
  const changed = (name, html, run, attributes = "") => {
    const root = document.createElement("div");
    root.style.cssText = "position: absolute; left: 0; top: 0; font: 20px/1 Test";
    document.body.append(root);
    cases[name] = tried(() => {
      root.innerHTML = `<svg width=400 height=200 style="display: block" ${attributes}>${html}</svg>`;
      return run((id) => root.querySelector(`#${id}`), root.firstChild);
    });
    root.remove();
  };
  // One that gives what `read` does of each element with an ID.
  const markup = (name, html, read, attributes) =>
    changed(name, html, (_, svg) => Object.fromEntries([...svg.querySelectorAll("[id]")].map((e) => [e.id, read(e)])), attributes);

  // Where each character starts and ends, and its turn if it has one.
  const places = (e) =>
    Array.from({ length: e.getNumberOfChars() }, (_, i) => {
      const turn = e.getRotationOfChar(i);
      return `${point(e.getStartPositionOfChar(i))} ${point(e.getEndPositionOfChar(i))}${turn ? ` @${near(turn)}` : ""}`;
    }).join(" | ");
  const starts = (e) => Array.from({ length: e.getNumberOfChars() }, (_, i) => point(e.getStartPositionOfChar(i))).join(" ");
  const extents = (e) => Array.from({ length: e.getNumberOfChars() }, (_, i) => rect(e.getExtentOfChar(i))).join(" | ");

  markup(
    "lengths",
    `<text id=plain x=10 y=50>AB A</text><text id=empty></text><text id=space> </text>
     <text id=spans x=10 y=50>A<tspan id=span>BA</tspan><tspan id=in_none style="display: none">A</tspan>B</text>
     <text x=10 y=50>A<a id=link>BB</a></text><tspan id=stray>A</tspan>
     <text id=none style="display: none">AB</text><defs><text id=in_defs>AB</text></defs>
     <text id=comment>A<!-- B -->B</text><text id=title>A<title>BB</title></text>`,
    (e) => `${e.getNumberOfChars?.()} ${near(e.getComputedTextLength?.())}`,
  );
  markup("parts", `<text id=plain>AB iA</text><text id=spans>AB<tspan id=span> iA</tspan></text>`, (e) =>
    [[0, 1], [1, 2], [2, 2], [0, 99], [1, 0]].map(([start, count]) => near(tried(() => e.getSubStringLength(start, count)))).join(" "),
  );
  markup("places of a plain text", `<text id=text x=10 y=50>AB iA<tspan id=span>BA</tspan></text>`, places);
  markup("extents of a plain text", `<text id=text x=10 y=50>AB iA<tspan id=span>BA</tspan></text>`, extents);
  markup(
    "indexes that are too large",
    `<text id=text>AB</text><text id=empty></text>`,
    (e) =>
      ["getSubStringLength", "getStartPositionOfChar", "getEndPositionOfChar", "getExtentOfChar", "getRotationOfChar", "selectSubString"].map(
        (name) => [2, 3].map((index) => tried(() => String(e[name](index, 1)))),
      ),
  );

  markup(
    "places by attributes",
    `<text id=x x="10 40 90" y=50>ABAB</text><text id=y x=10 y="50 60">ABA</text>
     <text id=dx x=10 y=50 dx="5 0 10">ABAB</text><text id=dy x=10 y=50 dy="1 2 3">ABAB</text>
     <text id=all x="10 100" y="50" dx="1 2 3" dy="4 5">ABAB</text>
     <text id=units x="10% 2em" y="50%" dx="1ex">AB</text><text id=none>AB</text>
     <text id=over x="10 40 90 120" y=50>A<tspan id=over_span x=200 dx=3>BA</tspan>B</text>
     <text id=lists x="10 20 30 40 50" y=50>A<tspan id=no_list>BA</tspan>B</text>
     <text id=second x=10 y=50>AB<tspan id=second_line x=10 dy="1.2em">BA</tspan></text>`,
    starts,
  );
  markup(
    "turned characters",
    `<text id=one x=10 y=50 rotate=90>AB</text><text id=list x=10 y=50 rotate="0 45 -30">ABAB</text>
     <text id=over x=10 y=50 rotate="10 20 30">A<tspan id=over_span rotate=5>BA</tspan>B</text>
     <text id=spaces x=10 y=50 rotate="0 10 20 30">A B</text>`,
    (e) => `${places(e)} / ${extents(e)}`,
  );

  markup(
    "anchors",
    `<text id=start x=100 y=50>ABi</text><text id=middle x=100 y=50 text-anchor=middle>ABi</text>
     <text id=end x=100 y=50 text-anchor=end>ABi</text>
     <text id=chunks x="100 200" y=50 text-anchor=middle>ABi</text>
     <text id=by_y x=100 y="50 60" text-anchor=end>ABi</text>
     <text id=spans x=100 y=50 text-anchor=end>A<tspan text-anchor=start>B</tspan><tspan x=300 text-anchor=middle>AA</tspan></text>
     <text id=shifted x=100 y=50 dx="0 10" text-anchor=middle>AA</text>
     <text id=rtl x=100 y=50 direction=rtl>AB</text><text id=rtl_end x=100 y=50 direction=rtl text-anchor=end>AB</text>
     <text id=vertical x=100 y=50 text-anchor=middle writing-mode=vertical-rl>AB</text>`,
    starts,
  );
  const text_length = `<text id=wider x=10 y=50 textLength=80>AAB</text><text id=narrower x=10 y=50 textLength=30>AAB</text>
     <text id=glyphs x=10 y=50 textLength=100 lengthAdjust=spacingAndGlyphs>AAB</text>
     <text id=one x=10 y=50 textLength=80>A</text><text id=zero x=10 y=50 textLength=0>AAB</text>
     <text id=percent x=10 y=50 textLength="50%">AAB</text>
     <text id=nested x=10 y=50 textLength=200>A<tspan id=inner textLength=50>AB</tspan>A</text>
     <text id=before x=10 y=50><tspan textLength=60>AA</tspan>BA</text>
     <text id=before_glyphs x=10 y=50><tspan textLength=60 lengthAdjust=spacingAndGlyphs>AA</tspan>BA</text>
     <text id=anchored x=200 y=50 textLength=80 text-anchor=middle>AAB</text>
     <text id=turned x=10 y=50 textLength=100 lengthAdjust=spacingAndGlyphs rotate=90>AB</text>
     <text id=vertical x=100 y=50 textLength=60 writing-mode=vertical-rl>AAB</text>`;
  markup("lengths that attributes set", text_length, (e) => `${near(e.getComputedTextLength())}: ${places(e)}`);
  markup("extents that attributes set", text_length, extents);
  changed("textLength of a text", `<text id=text>AAB</text><text id=set textLength=80>AAB</text>`, (byId) => {
    const text = byId("text");
    const read = () => [text.textLength.baseVal.value, text.textLength.animVal.value, text.getAttribute("textLength")].map((v) => v && near(v));
    const steps = [read()];
    text.firstChild.data = "AB";
    steps.push(read());
    text.textLength.baseVal.value = 100;
    steps.push(read(), starts(text));
    text.removeAttribute("textLength");
    steps.push(read(), starts(text), near(byId("set").textLength.baseVal.value));
    return steps;
  });

  const scaled = `<text id=text x=10 y=20>ABi A</text>
     <g transform="scale(2)"><text id=twice x=10 y=20>ABi A</text></g>
     <g transform="scale(0.5)"><text id=half x=10 y=20 rotate="0 90">ABi A</text></g>
     <g transform="scale(3 1)"><text id=stretched x=10 y=20 textLength=100>ABi A</text></g>
     <g transform="rotate(30)"><text id=turned x=10 y=20 dx="0 5">ABi A</text></g>
     <text id=precise x=10 y=20 text-rendering=geometricPrecision>ABi A</text>
     <text id=spaced x=10 y=20 letter-spacing=2 word-spacing=3>ABi A</text>`;
  const measured = (e) => `${near(e.getComputedTextLength())}: ${places(e)}`;
  markup("text in a larger view", scaled, measured, `viewBox="0 0 200 100"`);
  markup("text in a view that is half as large again", scaled, measured, `viewBox="0 0 266.6666 133.3333"`);
  markup("text in a view of another ratio", scaled, measured, `viewBox="0 0 100 100" preserveAspectRatio=none`);
  markup("text in a zoomed svg", scaled, measured, `viewBox="0 0 400 200" transform-origin="0 0" transform="scale(1.5)"`);

  markup(
    "white space",
    `<text id=collapsed x=10 y=50>  A   B  </text><text id=preserved x=10 y=50 xml:space=preserve>  A   B  </text>
     <text id=pre x=10 y=50 style="white-space: pre"> A
\tB</text><text id=lines x=10 y=50>A
     <tspan id=line>B</tspan>
     </text><text id=line_spaces x=10 y=50 style="white-space: pre-line">A
B</text><text id=nowrap x=10 y=50 style="width: 10px; white-space: normal">A B A B</text>`,
    (e) => `${e.getNumberOfChars()}: ${starts(e)}`,
  );
  // AA is 2 pixels narrower than its letters are.
  markup(
    "kerning and spacing",
    `<text id=kerned x=10 y=50>AAB</text><text id=apart x=10 y=50 dx="0 1">AAB</text>
     <text id=not_kerned x=10 y=50 style="font-kerning: none">AAB</text>
     <text id=letters x=10 y=50 letter-spacing=5>AB A</text><text id=words x=10 y=50 word-spacing=7>AB A</text>
     <text id=negative x=10 y=50 word-spacing=-15>AB A</text><text id=span x=10 y=50>A<tspan>A</tspan>B</text>`,
    measured,
  );
  markup(
    "two directions",
    `<text id=rtl x=100 y=50>\u05d0\u05d1</text><text id=mixed x=100 y=50>A\u05d0\u05d1B</text>
     <text id=chunks x="100 200" y=50>\u05d0\u05d1\u05d0</text>
     <text id=chunk_inside x="100 150 200" y=50>A\u05d0\u05d1B</text>
     <text id=base x=100 y=50 direction=rtl>A\u05d0 B</text>
     <text id=anchored x=100 y=50 direction=rtl text-anchor=middle>\u05d0\u05d1</text>
     <text id=override x=100 y=50 direction=rtl unicode-bidi=bidi-override>AB</text>
     <text id=shifted x=100 y=50 dx="0 5">\u05d0\u05d1</text>
     <text id=length x=100 y=50 textLength=100>A\u05d0\u05d1B</text>
     <text id=turned x=100 y=50 rotate="10 20">\u05d0\u05d1</text>`,
    places,
  );
  const modes = ["vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr", "tb", "horizontal-tb"];
  markup(
    "writing modes",
    modes.map((mode) => `<text id=${mode} x=100 y=50 style="writing-mode: ${mode}">AB\u6c34</text>`).join("") +
      ["upright", "sideways", "mixed"]
        .map((turn) => `<text id=${turn} x=100 y=50 style="writing-mode: vertical-rl; text-orientation: ${turn}">AB\u6c34</text>`)
        .join("") +
      `<text id=attributes x="100 110" y="50 90" dy="0 0 5" rotate="0 0 30" style="writing-mode: vertical-rl">ABA</text>
       <text id=length x=100 y=150 textLength=90 lengthAdjust=spacingAndGlyphs style="writing-mode: sideways-lr">ABA</text>`,
    (e) => `${near(e.getComputedTextLength())}: ${places(e)} / ${extents(e)}`,
  );

  const baselines = ["auto", "alphabetic", "ideographic", "middle", "central", "mathematical", "hanging", "text-before-edge", "text-after-edge"];
  const aligned = [
    ...["auto", "baseline", "before-edge", "text-before-edge", "middle", "central", "after-edge", "text-after-edge"],
    ...["ideographic", "alphabetic", "hanging", "mathematical"],
  ];
  const aligned_at = (e) => `${starts(e)} / ${extents(e)}`;
  const by_baseline = (tag) => baselines.map((b) => `<${tag} id=${b} dominant-baseline=${b}>B</${tag}>`).join("");
  markup("dominant baselines", baselines.map((b) => `<text id=${b} x=10 y=50 dominant-baseline=${b}>A</text>`).join(""), aligned_at);
  markup("dominant baselines of spans", `<text x=10 y=50>A${by_baseline("tspan")}</text>`, aligned_at);
  markup(
    "alignment baselines",
    `<text x=10 y=50>A${aligned.map((b) => `<tspan id=${b} style="font-size: 40px" alignment-baseline=${b}>B</tspan>`).join("")}</text>
     <text x=10 y=50 dominant-baseline=central>A<tspan id=in_central alignment-baseline=hanging>B</tspan></text>`,
    starts,
  );
  const shifts = { baseline: "baseline", sub: "sub", super: "super", length: "5", negative: "-5px", percent: "50%", em: "1em" };
  const shifted = Object.entries(shifts)
    .map(([id, value]) => `<text x=10 y=50>A<tspan id=${id} baseline-shift="${value}">B</tspan>A</text>`)
    .join("");
  const nested = `<text x=10 y=50><tspan baseline-shift=super>A<tspan id=nested font-size=10 baseline-shift=sub>B</tspan></tspan></text>`;
  markup("shifted baselines", shifted + nested, starts);
  markup("shifted baselines in a larger view", shifted + nested, starts, `viewBox="0 0 200 100"`);

  const at = (e, points) => points.map(([x, y]) => e.getCharNumAtPosition({ x, y })).join(" ");
  const points = [[10, 50], [9, 50], [29.5, 50], [30.5, 50], [39, 34], [39, 33], [39, 54], [39, 55], [41, 50], [55, 50], [300, 50]];
  const texts = `<text id=text x=10 y=50>ABAB</text><text id=list x="10 40" y=50>ABAB</text>
     <text id=turned x=10 y=50 rotate=90>AB</text><text id=glyphs x=10 y=50 textLength=120 lengthAdjust=spacingAndGlyphs>ABAB</text>
     <text id=rtl x=10 y=50>\u05d0\u05d1</text><text id=span x=10 y=50>A<tspan id=inner>B</tspan>AB</text>
     <text id=overlap x="10 10" y=50>AB</text>`;
  markup("characters at places", texts, (e) => at(e, points));
  markup("characters at places in a larger view", texts, (e) => at(e, points), `viewBox="0 0 200 100"`);
  markup("characters at no place", `<text id=text x=0 y=0>A</text>`, (e) =>
    [{}, { x: NaN }, { x: Infinity }, { x: 5 }, { x: 5, y: -1, z: 9 }].map((p) => tried(() => e.getCharNumAtPosition(p))),
  );

  changed("changes", `<g id=group><text id=text x=10 y=50>AB</text></g><text id=other x=0 y=9>B</text>`, (byId, svg) => {
    const text = byId("text");
    const steps = {};
    const step = (name, run) => {
      run();
      steps[name] = `${near(text.getComputedTextLength())}: ${starts(text)}`;
    };
    step("none", () => {});
    step("x", () => text.setAttribute("x", "20 60"));
    step("x of the list", () => (text.x.baseVal[1].value = 70));
    step("dx", () => text.setAttribute("dx", "0 3"));
    step("no x", () => text.removeAttribute("x"));
    step("data", () => (text.firstChild.data = "ABA"));
    step("a span", () => text.append(document.createElementNS(svg.namespaceURI, "tspan")));
    step("text of the span", () => (text.lastChild.textContent = "BB"));
    step("y of the span", () => text.lastChild.setAttribute("y", 90));
    step("font size", () => (text.style.fontSize = "40px"));
    step("font size of the group", () => ((text.style.fontSize = ""), (byId("group").style.fontSize = "10px")));
    step("anchor", () => ((text.style.textAnchor = "end"), text.setAttribute("x", 100)));
    step("transform", () => byId("group").setAttribute("transform", "scale(2)"));
    step("view", () => svg.setAttribute("viewBox", "0 0 100 50"));
    step("width", () => svg.setAttribute("width", 100));
    step("rotate", () => text.setAttribute("rotate", 45));
    step("length", () => text.setAttribute("textLength", 90));
    step("glyphs", () => text.setAttribute("lengthAdjust", "spacingAndGlyphs"));
    step("no span", () => text.lastChild.remove());
    step("space", () => (text.setAttributeNS("http://www.w3.org/XML/1998/namespace", "xml:space", "preserve"), (text.firstChild.data = " A ")));
    step("elsewhere", () => svg.append(text));
    steps.other = starts(byId("other"));
    return steps;
  });

  const range_rects = (e) => {
    const range = document.createRange();
    const node = e.firstChild;
    return [[0, 1], [1, 3], [0, 4], [2, 2]].map(([start, end]) => {
      range.setStart(node, start);
      range.setEnd(node, end);
      return [...range.getClientRects()].map(rect).join(" + ") || "none";
    });
  };
  const ranges = `<text id=text x=10 y=50>AB A</text><text id=list x="10 60 90" y=50>AB A</text>
     <text id=turned x=10 y=50 rotate=90>AB A</text><text id=rtl x=100 y=50>\u05d0\u05d1\u05d0\u05d1</text>
     <text id=glyphs x=10 y=50 textLength=120 lengthAdjust=spacingAndGlyphs>AB A</text>
     <g transform="translate(5 5) scale(2)"><text id=twice x=10 y=20>AB A</text></g>`;
  markup("rects of ranges", ranges, range_rects);
  markup("rects of ranges in a larger view", ranges, range_rects, `viewBox="0 0 266.6666 133.3333"`);

  // With the ink of the glyphs, whose boxes are as wide as the letters and half as tall as the font, and without a stroke.
  const boxes = `<g id=group><text id=text x=10 y=50>AB A</text></g><text id=empty x=10 y=50></text>
     <text id=spans x=10 y=50>A<tspan id=span>BA</tspan><a id=link>A</a></text>
     <text id=turned x=10 y=50 rotate=45>AB</text><text id=list x="10 100" y="50 90">AB</text>
     <text id=stroked x=10 y=50 stroke=black stroke-width=4>AB</text>
     <text id=vertical x=100 y=50 writing-mode=vertical-rl>AB</text>
     <text id=glyphs x=10 y=50 textLength=60 lengthAdjust=spacingAndGlyphs>AB</text>
     <text id=moved x=10 y=50 transform="translate(5 5) scale(2)">AB</text><text id=none style="display: none">AB</text>`;
  for (const [where, attributes] of [["", ""], [" in a larger view", `viewBox="0 0 200 100"`], [" at a scale of 1.5", `viewBox="0 0 266.6666 133.3333"`]]) {
    markup(`bounding boxes${where}`, boxes, (e) => rect(e.getBBox()), attributes);
    markup(`client rects${where}`, boxes, (e) => [...e.getClientRects()].map(rect).join(" + ") || "none", attributes);
  }

  changed("parts that are selected", `<text id=text x=10 y=50>AB iA<tspan id=span>BA</tspan></text>`, (byId) => {
    const selection = getSelection();
    return [["text", 0, 2], ["text", 1, 3], ["text", 3, 99], ["span", 0, 1], ["span", 1, 0]].map(([id, start, count]) => {
      selection.removeAllRanges();
      byId(id).selectSubString(start, count);
      return `${selection} ${selection.rangeCount} ${selection.type}`;
    });
  });
  return JSON.stringify(cases);
}
