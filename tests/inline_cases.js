// The sizes that lines of vertical text give their blocks, which tests/test_page_layout.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/inline_cases.json. Its value is the record as
// JSON: what each case gave, by name. No case has a scrollbar or a size that a font or the window decides: every line
// has a `line-height`, and the length of a text counts in none.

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
  const sizes = (name, markup) =>
    run(name, ({ root, read }) => {
      root.innerHTML = `<style>i { ${BOX} }</style>${markup}`;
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
  const box = "width: 60px; height: 60px";
  sizes(
    "shifts by the em",
    ["horizontal-tb", "vertical-rl"]
      .flatMap((mode) =>
        ["none", "1"].flatMap((adjust) =>
          ["super", "sub"].map(
            (align) => `<div id=${mode}-${adjust}-${align} style="writing-mode: ${mode}; float: left; font-size: 30px;
              line-height: 0; font-size-adjust: ${adjust}"><i style="${box}; vertical-align: 0"></i><i
              style="${box}; vertical-align: ${align}"></i></div>`,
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

  return JSON.stringify(cases);
})();
