// The sizes that lines of vertical text and of ruby give their blocks, which tests/test_page_layout.py runs in the Page
// program and compares with what Chrome 157 gave for the same script, in tests/data/inline_cases.json. Its value is the
// record as JSON: what each case gave, by name. No case has a scrollbar or a size that a font or the window decides:
// every line has a `line-height`, and the length of a text counts in none.

(() => {
  const cases = {};
  const run = (name, f) => {
    const root = document.createElement("div");
    root.style.cssText = "width: 500px; display: flow-root; font-size: 20px; line-height: 30px";
    document.body.append(root);
    const element = (id) => root.querySelector(`#${id}`);
    // The used width and height of each element that has an ID, in their order.
    const read = () =>
      Object.fromEntries(
        [...root.querySelectorAll("[id]")].map((e) => {
          const { width, height } = getComputedStyle(e);
          return [e.id, `${width} ${height}`];
        }),
      );
    try {
      cases[name] = f({ root, element, read });
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
    root.remove();
  };
  // A case of markup alone, in which an `i` is a box in a line.
  const BOX = "display: inline-block; vertical-align: top; width: 10px; height: 40px";
  const SHEET = `<style>i { ${BOX} }</style>`;
  const sizes = (name, markup) =>
    run(name, ({ root, read }) => {
      root.innerHTML = SHEET + markup;
      return read();
    });
  const MODES = ["vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr"];
  const ORIENTATIONS = ["mixed", "upright", "sideways"];

  sizes(
    "lines of each writing mode and orientation",
    MODES.flatMap((mode) =>
      ORIENTATIONS.map(
        (orientation) => `<div id=${mode}-${orientation} style="writing-mode: ${mode}; text-orientation: ${orientation};
          height: 10px">a<br>\u4e00<br>b</div>`,
      ),
    ).join(""),
  );

  // Each block is as long as nothing, so its text breaks wherever it can.
  const breaks = (style) =>
    [
      ["ideographs", "\u4e00\u4e8c\u4e09"],
      ["words", "ab cd ef"],
      ["mixed", "a\u4e00b\u4e8cc"],
      ["closed", "\u4e00\u3002\u4e8c"],
      ["opened", "\u4e00\uff08\u4e8c"],
      ["hyphen", "ab\u00adcd"],
      ["joined", "\u4e00\u2060\u4e8c"],
      ["bidi", "ab \u05d0\u05d1 cd"],
      ["kept", "\u4e00\u4e8c ab", "word-break: keep-all"],
      ["cut", "abc", "word-break: break-all"],
      ["anywhere", "abc", "overflow-wrap: anywhere"],
      ["unbroken", "\u4e00 ab", "white-space: nowrap"],
      ["lines", "\u4e00\n\nab", "white-space: pre"],
    ]
      .map(([id, text, more = ""]) => `<div id=${id} style="${style}; height: 0; ${more}">${text}</div>`)
      .join("");
  sizes("where mixed text breaks", breaks("writing-mode: vertical-rl"));
  sizes("where upright text breaks", breaks("writing-mode: vertical-lr; text-orientation: upright"));
  sizes("where sideways text breaks", breaks("writing-mode: sideways-lr"));

  sizes(
    "lengths of lines",
    `<style>.v { writing-mode: vertical-rl }</style>
     <div id=most class=v style="height: max-content"><i></i><i></i></div>
     <div id=least class=v style="height: min-content"><i></i><i></i></div>
     <div id=float class=v style="float: left"><i></i><i></i></div>
     <div id=limited class=v style="float: left; max-height: 70px"><i></i><i></i></div>
     <div id=short class=v style="height: 60px"><i></i><i></i><i></i></div>
     <div id=indented class=v style="float: left; text-indent: 15px"><i></i><i></i></div>
     <div id=hanging class=v style="height: 90px; text-indent: 15px"><i></i><i></i></div>
     <div id=padded class=v style="float: left"><span style="padding: 3px 5px 7px 11px; margin: 2px 4px 1px">
       <i></i></span></div>
     <div id=turned style="float: left; writing-mode: sideways-lr">
       <span style="border: solid; border-width: 1px 2px 3px"><i></i></span></div>`,
  );

  // In mixed and upright text the baseline is the middle of a line, and in sideways text its bottom. The lines have no
  // height of their own.
  const heights = (id, style) =>
    [
      ["raised", `<i style="width: 60px; vertical-align: 0"></i><i style="width: 20px; vertical-align: 35px"></i>`],
      ["lowered", `<i style="width: 60px; vertical-align: 0"></i><i style="width: 20px; vertical-align: -35px"></i>`],
      ["ends", `<i style="width: 50px"></i><i style="width: 40px; vertical-align: bottom"></i>`],
      [
        "percent",
        `<i style="width: 40px; vertical-align: 0"></i><span style="line-height: 50px; vertical-align: 50%"><i
         style="width: 40px; vertical-align: 0"></i></span>`,
      ],
    ]
      .map(
        ([line, boxes]) =>
          `<div id=${id}-${line} style="${style}; float: left; height: 80px; font-size: 0; line-height: 0">
             ${boxes}</div>`,
      )
      .join("");
  sizes(
    "heights of lines",
    heights("mixed", "writing-mode: vertical-rl") +
      heights("upright", "writing-mode: vertical-lr; text-orientation: upright") +
      heights("sideways", "writing-mode: vertical-rl; text-orientation: sideways") +
      heights("turned", "writing-mode: sideways-rl"),
  );
  // `super` and `sub` shift a box by a share of its parent's em, which `font-size-adjust` leaves as it is. The first
  // box reaches past the line's own font, whichever that is.
  const square = "width: 60px; height: 60px";
  sizes(
    "shifts by the em",
    ["horizontal-tb", "vertical-rl"]
      .flatMap((mode) =>
        ["none", "1"].flatMap((adjust) =>
          ["super", "sub"].map(
            (align) => `<div id=${mode}-${adjust}-${align} style="writing-mode: ${mode}; float: left; font-size: 30px;
              line-height: 0; font-size-adjust: ${adjust}"><i style="${square}; vertical-align: 0"></i><i
              style="${square}; vertical-align: ${align}"></i></div>`,
          ),
        ),
      )
      .join(""),
  );
  sizes(
    "a taller line among others",
    `<div id=text style="writing-mode: vertical-rl; height: 5px">a<br><span style="line-height: 50px">b</span><br>c
     </div>
     <div id=box style="writing-mode: vertical-lr; height: 40px">a<br><i style="width: 45px"></i><br>c</div>`,
  );

  sizes(
    "vertical boxes in horizontal lines, and horizontal in vertical",
    `<div id=line><div id=block style="display: inline-block; vertical-align: top; writing-mode: vertical-rl;
       height: 70px">a<br>b</div></div>
     <div id=column style="writing-mode: vertical-rl; height: 60px"><div id=across style="display: inline-block;
       vertical-align: top; writing-mode: horizontal-tb; width: 50px">a<br>b</div></div>
     <div><span id=span style="writing-mode: vertical-lr; vertical-align: top; height: 40px">a<br>b</span></div>`,
  );

  run("a change of the mode, the orientation and the text", ({ root, element, read }) => {
    root.innerHTML = `<div id=box style="writing-mode: vertical-rl; height: 0">\u4e00\u4e8c ab</div>`;
    const { style, firstChild } = element("box");
    const record = [read()];
    for (const [name, value] of [
      ["textOrientation", "upright"],
      ["writingMode", "horizontal-tb"],
      ["writingMode", "sideways-lr"],
      ["textOrientation", ""],
      ["writingMode", "vertical-lr"],
    ]) {
      style[name] = value;
      record.push(read());
    }
    firstChild.data = "\u4e00\u4e8c\u4e09\u56db";
    record.push(read());
    return record;
  });

  // The boxes of ruby are as wide and as high as they say, on the baseline of text that has no height of its own.
  const box = (width, height, style = "") =>
    `<i style="width: ${width}px; height: ${height}px; vertical-align: 0; ${style}"></i>`;
  const ruby = (base, annotation, style = "") => `<ruby style="${style}">${base}<rt>${annotation}</rt></ruby>`;
  const boxes = (name, blocks) =>
    sizes(
      name,
      Object.entries(blocks)
        .map(
          ([id, [style, content]]) =>
            `<div id=${id} style="font-size: 0; line-height: 0; ${style}">${content}</div>`,
        )
        .join(""),
    );
  const FLOAT = "float: left";

  boxes("widths of ruby", {
    narrow: [FLOAT, ruby(box(40, 20), box(10, 10))],
    wide: [FLOAT, ruby(box(10, 20), box(40, 10))],
    row: [FLOAT, ruby(box(10, 20), box(40, 10)) + ruby(box(30, 20), box(20, 10))],
    pairs: [FLOAT, `<ruby>${box(10, 20)}<rt>${box(40, 10)}</rt>${box(30, 20)}<rt>${box(20, 10)}</rt></ruby>`],
    between: [FLOAT, box(20, 20) + ruby(box(10, 20), box(50, 10)) + box(20, 20)],
    nested: [FLOAT, ruby(ruby(box(10, 20), box(30, 10)), box(50, 10))],
    "in-annotation": [FLOAT, ruby(box(10, 20), ruby(box(20, 10), box(60, 5)))],
    "no-annotation": [FLOAT, `<ruby>${box(10, 20)}</ruby>`],
    "no-base": [FLOAT, `<ruby><rt>${box(30, 10)}</rt></ruby>`],
    alone: [FLOAT, `${box(10, 20)}<rt>${box(30, 10)}</rt>`],
    padded: [FLOAT, ruby(box(10, 20), box(40, 10), "padding: 0 3px 0 5px; margin: 0 2px")],
    "padded-annotation": [FLOAT, `<ruby>${box(10, 20)}<rt style="padding: 0 3px 0 5px">${box(40, 10)}</rt></ruby>`],
    least: ["width: min-content", ruby(box(10, 20) + box(15, 20), box(20, 10) + box(5, 10))],
    most: ["width: max-content", ruby(box(10, 20) + box(15, 20), box(20, 10) + box(5, 10))],
  });

  // The annotation hangs over the text beside it, but not over the rest. What it takes is what the text alone lacks.
  run("how far ruby hangs over text", ({ root }) => {
    const width = (content) => {
      root.innerHTML = `${SHEET}<div style="float: left">${content}</div>`;
      return parseFloat(getComputedStyle(root.lastChild).width);
    };
    return ["", "font-size: 30px", "font-size: 12px"].flatMap((textStyle) => {
      const beside = `<span style="${textStyle}">mmmm</span>`;
      const text = width(beside);
      return ["", "ruby-align: center", "ruby-align: start", "ruby-align: space-between", "ruby-overhang: none"].map(
        (style) => {
          const column = ruby(box(10, 20), box(80, 10), style);
          const lacks = [
            text + 80 - width(column + beside),
            text + 80 - width(beside + column),
            text + 80 + text - width(beside + column + beside),
          ];
          // The font's width decides whether a zero has a sign.
          return `${textStyle} ${style}: ${lacks.map((lack) => (Math.round(lack * 10) / 10 || 0).toFixed(1))}`;
        },
      );
    });
  });

  const UNDER = "ruby-position: under";
  const ONE_DEEP = ruby(box(30, 20), box(10, 5));
  const TWO_DEEP = ruby(ruby(box(30, 20), box(10, 10)), box(10, 15));
  boxes("heights of lines of ruby", {
    over: [FLOAT, ruby(box(30, 20), box(10, 15))],
    under: [FLOAT, ruby(box(30, 20), box(10, 15), UNDER)],
    "in-line": ["line-height: 70px", ruby(box(30, 20), box(10, 15))],
    "in-line-under": ["line-height: 70px", ruby(box(30, 20), box(10, 15), UNDER)],
    "beside-higher": [FLOAT, box(10, 60) + ruby(box(30, 20), box(10, 15))],
    "beside-lower": [FLOAT, box(10, 30, "vertical-align: -25px") + ruby(box(30, 20), box(10, 15), UNDER)],
    both: [FLOAT, ruby(ruby(box(30, 20), box(10, 15)), box(10, 25), UNDER)],
    twice: [FLOAT, ruby(ruby(box(30, 20), box(10, 15)), box(10, 25))],
    "on-annotation": [FLOAT, ruby(box(30, 20), ruby(box(10, 15), box(10, 7)))],
    "under-annotation": [FLOAT, ruby(box(30, 20), ruby(box(10, 15), box(10, 7), UNDER))],
    uneven: [FLOAT, ruby(box(30, 20), box(10, 15)) + ruby(box(30, 40), box(10, 5))],
    second: [FLOAT, `${box(10, 20)}<br>${ruby(box(30, 20), box(10, 15))}<br>${box(10, 20)}`],
    lines: [FLOAT, `${ruby(box(30, 20), box(10, 15), UNDER)}<br>${ruby(box(30, 20), box(10, 15))}`],
    "roomy-lines": ["line-height: 60px", `${box(10, 20)}<br>${ruby(box(30, 20), box(10, 35))}<br>${box(10, 20)}`],
    raised: [FLOAT, box(10, 20) + ruby(box(30, 20), box(10, 15), "vertical-align: 10px")],
    // The outer annotation goes right over those of the first ruby in its base, even if a later one has more levels.
    "deeper-last": [FLOAT, ruby(ONE_DEEP + TWO_DEEP, box(10, 25))],
    "deeper-first": [FLOAT, ruby(TWO_DEEP + ONE_DEEP, box(10, 25))],
  });

  // Six boxes with six over them break between any two, and fewer boxes stay together.
  const many = (count, width, height) => box(width, height).repeat(count);
  const sixes = ruby(many(6, 10, 20), many(6, 5, 10));
  boxes("where ruby breaks", {
    whole: ["width: 100px", sixes],
    halves: ["width: 30px", sixes],
    thirds: ["width: 25px", sixes],
    "wide-annotation": ["width: 50px", ruby(many(6, 10, 20), many(6, 20, 10))],
    few: ["width: 15px", ruby(many(3, 10, 20), many(3, 5, 10))],
    "after-box": ["width: 40px", box(20, 20) + sixes],
    "after-float": ["width: 50px", box(20, 40, "float: left") + sixes],
    unwrapped: ["width: 30px; white-space: nowrap", sixes],
    "one-annotation": ["width: 30px", ruby(many(6, 10, 20), box(50, 10))],
    nested: ["width: 30px", ruby(sixes, many(6, 5, 10))],
    "least-width": ["width: min-content", ruby(many(6, 10, 20), many(6, 15, 10))],
  });

  boxes(
    "ruby in each writing mode",
    Object.fromEntries(
      MODES.flatMap((mode) =>
        ["over", "under"].map((position) => [
          `${mode}-${position}`,
          [
            `${FLOAT}; writing-mode: ${mode}; text-orientation: sideways; height: 90px`,
            ruby(box(20, 30), box(15, 10), `ruby-position: ${position}`) + box(12, 20),
          ],
        ]),
      ),
    ),
  );

  // The annotation takes the room that the margin, the padding and the block before leave.
  const block = (style, content) => `<div style="${style}">${content}</div>`;
  const first = ruby(box(30, 20), box(10, 15));
  boxes("room for ruby between blocks", {
    margin: ["display: flow-root", block("margin-top: 10px", first)],
    padding: ["", block("padding-top: 10px", first)],
    border: ["", block("border-top: 3px solid; margin-top: 10px", first)],
    root: ["display: flow-root", block("margin-top: 10px; overflow: hidden", first)],
    negative: ["display: flow-root; padding-top: 50px", block("margin-top: -10px", first)],
    before: ["", block("line-height: 60px", box(10, 20)) + block("", first)],
    // The annotation needs 15 pixels, and half of the line before is free.
    "before-less": ["", block("line-height: 20px", box(10, 10)) + block("", first)],
    "before-equal": ["", block("line-height: 30px", box(10, 10)) + block("", first)],
    "before-more": ["", block("line-height: 40px", box(10, 10)) + block("", first)],
    // What the block before has at its start takes from the room that it leaves, and padding at its end adds to it.
    "before-padded": ["", block("line-height: 40px; padding-top: 10px", box(10, 10)) + block("", first)],
    "before-border-top": ["", block("line-height: 40px; border-top: 10px solid", box(10, 10)) + block("", first)],
    "before-padded-end": ["", block("line-height: 20px; padding-bottom: 5px", box(10, 10)) + block("", first)],
    "before-border": ["", block("line-height: 60px; border-bottom: 2px solid", box(10, 20)) + block("", first)],
    "before-low": ["", block("line-height: 60px; height: 10px", box(10, 20)) + block("", first)],
    after: ["", block("", ruby(box(30, 20), box(10, 15), UNDER)) + block("line-height: 60px", box(10, 20))],
    "after-padding": ["padding-bottom: 10px", ruby(box(30, 20), box(10, 15), UNDER)],
  });

  // The marks add to a block what its line has no room for. How much depends on the font, but every font lacks some in a
  // line of no height, and of each ten pixels that the line is higher, they get five.
  run("emphasis marks", ({ root }) => {
    const added = (style, lineHeight) => {
      root.innerHTML = `<div style="${style}; line-height: ${lineHeight}px">a</div>`;
      return parseFloat(getComputedStyle(root.firstChild).height) - lineHeight;
    };
    return ["", "text-emphasis: dot", "text-emphasis: dot; text-emphasis-position: under", "text-emphasis: ''"].map(
      (style) => [added(style, 100), added(style, 0) > 0, (added(style, 0) - added(style, 10)).toFixed(1)],
    );
  });

  run("a change of ruby", ({ root, element, read }) => {
    root.innerHTML = `${SHEET}<div id=block style="font-size: 0; line-height: 0; float: left">${box(10, 20)}<ruby
      id=ruby>${box(30, 20)}<rt id=rt>${box(50, 15)}</rt></ruby></div>`;
    const record = [read()];
    const change = (f) => {
      f();
      record.push(read());
    };
    const [column, annotation] = [element("ruby"), element("rt")];
    change(() => (column.style.rubyPosition = "under"));
    change(() => (annotation.firstChild.style.width = "20px"));
    change(() => annotation.remove());
    change(() => column.append(annotation));
    change(() => (annotation.style.display = "none"));
    change(() => (annotation.style.display = ""));
    change(() => (column.style.display = "inline"));
    change(() => (column.style.display = "block ruby"));
    return record;
  });

  return JSON.stringify(cases);
})();
