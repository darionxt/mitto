// The boxes of text fields and textareas, which tests/test_page_text_control_boxes.py runs in the Page program and
// compares with what Chrome 157 gave for the same script on the same page, in tests/data/text_control_box_cases.json:
// their sizes, how far they scroll, the places of their text by the rects of an OpaqueRange, and what a point hits. In
// the page's font each letter is 12 pixels wide and each line 20 pixels high, and the page gives the buttons of number
// and search fields their sizes, so no value depends on the fonts or the controls of a system. A rect is
// "width x height @ left, top" from the control's corner. No point is above or below the text it asks for, where Chrome
// goes by the platform's editing behavior. The value is the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  await document.fonts.load("20px even");
  const run = (name, f) => {
    document.activeElement.blur();
    work.textContent = "";
    try {
      cases[name] = String(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const $ = (id) => document.getElementById(id);
  const build = (html) => (work.innerHTML = html);
  const number = (value) => String(Math.round(value * 100) / 100);
  const size = (element) => {
    const rect = element.getBoundingClientRect();
    return `${number(rect.width)}x${number(rect.height)}`;
  };
  const place = (rect, origin) =>
    `${number(rect.width)}x${number(rect.height)}@${number(rect.left - origin.left)},${number(rect.top - origin.top)}`;
  // The sizes of controls, one for each markup.
  const sizes = (markups) =>
    markups
      .map((markup) => {
        build(markup);
        return size(work.querySelector("input, textarea"));
      })
      .join(" ");
  const text = (element, start, end) => {
    const origin = element.getBoundingClientRect();
    let range;
    try {
      range = element.createValueRange(start, end);
    } catch (e) {
      return e.name;
    }
    const rects = Array.from(range.getClientRects(), (rect) => place(rect, origin));
    return `${place(range.getBoundingClientRect(), origin)} [${rects.join(" ")}]`;
  };
  const scrolls = (element) =>
    `${element.clientWidth}x${element.clientHeight} of ${element.scrollWidth}x${element.scrollHeight} ` +
    `at ${number(element.scrollLeft)},${number(element.scrollTop)}`;
  // Where a point of the control is in its value.
  const caret = (element, x, y) => {
    const origin = element.getBoundingClientRect();
    const position = document.caretPositionFromPoint(origin.left + x, origin.top + y);
    if (!position) return "none";
    return `${position.offsetNode === element ? "" : position.offsetNode.nodeName + "@"}${position.offset}`;
  };
  const letters = "abcdefghijklmnopqrstuvwxyzabcd";

  // Text fields.
  run("field: types", () =>
    sizes(["text", "search", "tel", "url", "email", "password", "number", "nothing"].map((t) => `<input type=${t}>`)),
  );
  run("field: size", () => sizes(["1", "10", "0", "-5", "x", "10.7", "+5", "100"].map((s) => `<input size="${s}">`)));
  run("field: size of other types", () =>
    sizes(["search", "tel", "url", "email", "password", "number"].map((t) => `<input type=${t} size=5>`)),
  );
  run("field: a number's limits", () =>
    sizes(
      [
        "min=0 max=9",
        "min=0 max=9 step=1",
        "min=-100 max=100",
        "min=0 max=1 step=0.01",
        "min=.5 max=1.25",
        "min=-0.001 max=0",
        "min=0 max=1000",
        "min=0 max=1e3",
        "min=0 max=9 step=any",
        "min=0 max=9 step=x",
        "min=0",
        "max=9",
        "min=0 max=9 size=5",
        "min=0 max=9 value=123456",
      ].map((limits) => `<input type=number ${limits}>`),
    ),
  );
  run("field: padding, border and box-sizing", () =>
    sizes([
      '<input style="padding: 3px 5px; border: 2px solid">',
      '<input style="padding: 3px 5px; border: 2px solid; box-sizing: border-box">',
      '<input style="padding: 3px 5px; border: 2px solid; box-sizing: border-box; width: 100px; height: 50px">',
      '<input style="padding: 3px 5px; border: 2px solid; width: 100px; height: 50px">',
      '<input style="padding: 0 10%">',
    ]),
  );
  run("field: widths", () =>
    sizes(
      [
        "width: 50%",
        "min-width: 300px",
        "max-width: 50px",
        "display: block",
        "display: flex",
        "width: min-content",
        "width: max-content",
        "width: fit-content",
        "width: stretch",
        "width: calc(100% - 20px)",
        "aspect-ratio: 2",
        "position: absolute; left: 0; right: 0",
        "position: absolute; left: 0; right: 0; justify-self: stretch",
      ].map((style) => `<input style="${style}">`),
    ),
  );
  run("field: heights", () =>
    sizes(
      [
        "line-height: 40px",
        "line-height: 10px",
        "line-height: 0",
        "line-height: normal",
        "line-height: 2",
        "font-size: 40px",
        "height: 10px",
        "height: 50px; line-height: 30px",
        "min-height: 30px",
        "height: min-content",
        "height: 100%",
      ].map((style) => `<input style="${style}">`),
    ),
  );
  run("field: vertical", () =>
    sizes([
      '<input size=5 style="writing-mode: vertical-rl">',
      '<input size=5 style="writing-mode: vertical-lr">',
      '<input size=5 style="writing-mode: sideways-lr">',
      '<input type=number min=0 max=99 style="writing-mode: vertical-rl">',
      '<textarea cols=5 rows=3 style="writing-mode: vertical-rl"></textarea>',
    ]),
  );
  run("field: in boxes that shrink to fit", () =>
    [
      "<input size=5>",
      '<input style="width: 100%">',
      '<input style="width: 100%; padding: 0 3px">',
      '<input style="width: calc(10px + 50%)">',
      '<input style="max-width: 100%">',
      '<input style="width: 50%; min-width: 30px">',
      '<textarea style="width: 100%"></textarea>',
      '<textarea cols=5 style="max-width: 100%"></textarea>',
    ]
      .map((markup) =>
        ["min-content", "max-content"].map((width) => {
          build(`<div style="width: ${width}">${markup}</div>`);
          return `${number(work.firstChild.getBoundingClientRect().width)}/${size(work.firstChild.firstChild)}`;
        }),
      )
      .join(" "),
  );
  run("field: flex items", () =>
    [
      ["width: 100px", ""],
      ["width: 100px", "min-width: 0"],
      ["width: 400px", "flex: 1"],
      ["width: 400px; height: 50px", ""],
      ["width: 400px; height: 50px; align-items: center", ""],
      ["width: 400px; height: 50px; flex-direction: column", ""],
    ]
      .map(([container, item]) => {
        build(`<div style="display: flex; ${container}"><input id=a style="${item}"></div>`);
        return place($("a").getBoundingClientRect(), work.getBoundingClientRect());
      })
      .join(" "),
  );
  run("field: grid items", () =>
    [
      ["grid-template-columns: 100px", ""],
      ["grid-template-columns: 100px", "min-width: 0; width: 100%"],
      ["grid-template-columns: auto; width: 300px; height: 50px", ""],
      ["grid-template-columns: 300px; height: 50px", "justify-self: stretch; align-self: stretch"],
    ]
      .map(([container, item]) => {
        build(`<div style="display: grid; ${container}"><input id=a style="${item}"></div>`);
        return place($("a").getBoundingClientRect(), work.getBoundingClientRect());
      })
      .join(" "),
  );
  run("field: field-sizing", () =>
    sizes(
      [
        'value="abcd"',
        'value="abcd" size=10',
        "",
        "placeholder=abc",
        "value=ab placeholder=abcdef",
        "type=search value=ab",
        "type=search",
        "type=number value=12",
        "type=number min=0 max=9999",
        "type=email value=a@b",
        'value="abcd" style="padding: 0 5px"',
        'value="abcd" style="min-width: 100px"',
        'value="abcd" style="max-width: 30px"',
      ].map((attributes) => `<style>input { field-sizing: content }</style><input ${attributes}>`),
    ),
  );
  run("field: calc() widths in a box as narrow as its content", () =>
    ["50%", "calc(50% + 500px)", "calc(50% + 5px)"]
      .map((width) => {
        build(`<div id=a style="width: min-content"><input size=1 style="width: ${width}"></div>`);
        return `${size($("a"))} ${size(work.querySelector("input"))}`;
      })
      .join("|"),
  );
  run("field: getComputedStyle()", () => {
    build('<input id=a style="padding: 5px"><input id=b style="box-sizing: border-box; padding: 5px"><input id=c hidden>');
    return ["a", "b", "c"].map((id) => `${getComputedStyle($(id)).width} ${getComputedStyle($(id)).height}`).join("|");
  });
  run("field: zoom", () => {
    build('<input id=a size=5 style="zoom: 2"><input id=b size=5 value=abc style="zoom: .5">');
    return `${size($("a"))} ${$("a").offsetWidth}x${$("a").offsetHeight} ${size($("b"))} ${text($("b"), 1, 2)}`;
  });

  // Textareas.
  run("textarea: cols and rows", () =>
    sizes(
      ["", "cols=5", "rows=4", "cols=5 rows=4", "cols=0 rows=0", "cols=-1 rows=x", "cols=1 rows=1", "wrap=off cols=5"].map(
        (attributes) => `<textarea ${attributes}></textarea>`,
      ),
    ),
  );
  run("textarea: styles", () =>
    sizes(
      [
        "line-height: 30px",
        "line-height: 5px",
        "padding: 5px; border: 1px solid",
        "padding: 5px; border: 1px solid; box-sizing: border-box; width: 100px; height: 50px",
        "display: block",
        "width: 50%",
        "height: 10px",
        "overflow: hidden",
        "overflow: scroll",
        "width: stretch",
        "font-size: 40px",
      ].map((style) => `<textarea cols=5 style="${style}"></textarea>`),
    ),
  );
  run("textarea: field-sizing", () =>
    sizes(
      ["<textarea>abcd</textarea>", "<textarea>abcd\nef\n</textarea>", "<textarea></textarea>",
        "<textarea placeholder='abc\ndefg'></textarea>", "<textarea placeholder=abcdef rows=5>ab</textarea>",
        "<textarea style='width: 60px'>abcdefgh ij</textarea>", "<textarea style='max-height: 30px'>a\nb\nc</textarea>",
      ].map((markup) => `<style>textarea { field-sizing: content }</style>${markup}`),
    ),
  );

  // Beside text. The bottom of the empty box is on the baseline of the line.
  run("baselines", () =>
    [
      "<input id=a>",
      '<input id=a value=abc style="height: 60px">',
      '<input id=a value=abc style="padding: 10px 0 5px">',
      '<input id=a placeholder=abc style="height: 60px">',
      '<input id=a type=number value=1 style="height: 60px">',
      '<input id=a type=search value=1 style="height: 60px; border: 3px solid">',
      '<input id=a value=abc style="line-height: 40px">',
      "<textarea id=a></textarea>",
      "<textarea id=a>abc\nd</textarea>",
      '<textarea id=a style="overflow: visible">abc</textarea>',
    ]
      .map((markup) => {
        build(`<i id=i style="display: inline-block; width: 1px; height: 1px"></i>${markup}`);
        return number($("i").getBoundingClientRect().bottom - $("a").getBoundingClientRect().top);
      })
      .join(" "),
  );

  // Where the text is.
  run("text: in a field", () => {
    build("<input id=a value='abc def'>");
    return [[0, 7], [1, 3], [2, 2], [7, 7], [3, 1]].map(([start, end]) => text($("a"), start, end)).join("|");
  });
  run("text: in the middle of a field", () =>
    ["height: 60px", "height: 10px", "height: 61px", "padding: 10px 7px 30px", "border: 5px solid", "line-height: 40px",
      "height: 60px; line-height: 30px", "line-height: 10px", "height: 60px; box-sizing: border-box; padding-top: 10px",
      "align-content: start; height: 60px", "align-content: end; height: 60px"]
      .map((style) => {
        build(`<input id=a value=abc style="${style}">`);
        return text($("a"), 1, 2);
      })
      .join("|"),
  );
  run("text: of other types", () =>
    ["search", "number", "tel", "url", "email"]
      .map((type) => {
        build(`<input id=a type=${type} value=123 style="width: 100px; height: 40px">`);
        return text($("a"), 1, 3);
      })
      .join("|"),
  );
  run("text: directions and alignments", () =>
    ["direction: rtl", "text-align: center", "text-align: right", "text-align: end; direction: rtl", "text-indent: 24px",
      "writing-mode: vertical-rl", "writing-mode: vertical-lr; text-align: center", "letter-spacing: 3px"]
      .map((style) => {
        build(`<input id=a value=abc style="${style}">`);
        return text($("a"), 0, 2);
      })
      .join("|"),
  );
  run("text: buttons on the other side", () =>
    ["search", "number"]
      .map((type) => {
        build(`<input id=a type=${type} value=123 dir=rtl style="width: 100px">`);
        return text($("a"), 0, 3);
      })
      .join("|"),
  );
  run("text: in a textarea", () => {
    build("<textarea id=a cols=5 rows=6>ab\n\ncdefg hi\nj</textarea>");
    return [[0, 2], [0, 3], [2, 4], [1, 7], [4, 12], [9, 11], [3, 3], [0, 14]].map(([start, end]) => text($("a"), start, end)).join("|");
  });
  // What is before the first text goes to that text's end, or to the end of the range if it comes first.
  run("text: from a newline that the value starts with", () => {
    build("<textarea id=a cols=5 rows=6></textarea>");
    const rects = (value, ranges) => {
      $("a").value = value;
      return ranges.map(([start, end]) => text($("a"), start, end)).join("|");
    };
    return [
      rects("\nabc\nde", [[0, 0], [0, 1], [0, 2], [0, 4], [0, 5], [0, 7], [1, 1], [1, 2], [1, 7]]),
      rects("\n\nabc", [[0, 0], [0, 1], [0, 2], [0, 5], [1, 2], [2, 5]]),
      rects("\n", [[0, 1]]),
    ].join(" / ");
  });
  run("text: in a textarea with padding", () => {
    build('<textarea id=a cols=5 rows=2 style="padding: 4px 6px; border: 3px solid">ab\ncd</textarea>');
    return text($("a"), 1, 4);
  });
  run("text: without a value", () => {
    build("<input id=a><textarea id=b></textarea><input id=c placeholder=abc>");
    return ["a", "b", "c"].map((id) => text($(id), 0, 0)).join("|");
  });
  run("text: without a box", () => {
    build("<input id=a value=abc hidden><textarea id=b style='display: none'>abc</textarea><input id=c value=abc>");
    const range = $("c").createValueRange(0, 2);
    $("c").remove();
    const rect = range.getBoundingClientRect();
    return `${text($("a"), 0, 2)}|${text($("b"), 0, 2)}|${range.getClientRects().length} ${rect.width}x${rect.height}`;
  });
  run("text: a decoration without boxes", () => {
    build("<style>#a::-webkit-textfield-decoration-container { display: none }</style><input id=a type=search value=abc>");
    return `${size($("a"))} ${scrolls($("a"))} ${text($("a"), 0, 2)}`;
  });

  // Scrolling.
  run("scroll: a field", () => {
    build(`<input id=a size=10 value="${letters}">`);
    const a = $("a");
    const results = [scrolls(a), text(a, 0, 1)];
    a.scrollLeft = 100;
    results.push(scrolls(a), text(a, 0, 1), caret(a, 5, 10));
    a.scrollLeft = 1e6;
    results.push(scrolls(a), caret(a, 115, 10));
    a.scrollTo(24, 0);
    results.push(scrolls(a));
    a.scrollBy({ left: 12 });
    results.push(scrolls(a));
    a.scrollTop = 5;
    results.push(scrolls(a));
    a.value = "abc";
    results.push(scrolls(a));
    return results.join("|");
  });
  run("scroll: a field with padding", () => {
    build(`<input id=a size=10 value="${letters}" style="padding: 5px 10px; border: 2px solid">`);
    const a = $("a");
    a.scrollLeft = 30;
    return `${scrolls(a)}|${text(a, 3, 4)}|${caret(a, 13, 10)}|${caret(a, 1, 10)}`;
  });
  run("scroll: fields with buttons", () =>
    ["search", "number"]
      .map((type) => {
        build(`<input id=a type=${type} value=123456789012 style="width: 100px">`);
        $("a").scrollLeft = 1e6;
        return `${scrolls($("a"))} ${text($("a"), 11, 12)}`;
      })
      .join("|"),
  );
  run("scroll: a field from right to left", () => {
    build(`<input id=a size=10 dir=rtl value="${letters}">`);
    const results = [scrolls($("a")), text($("a"), 0, 1)];
    $("a").scrollLeft = -50;
    results.push(scrolls($("a")), text($("a"), 0, 1));
    return results.join("|");
  });
  run("scroll: a field that fits", () => {
    build("<input id=a value=abc><input id=b><input id=c placeholder=abcdefghijklmnopqrstuvwxyz size=5>");
    return ["a", "b", "c"].map((id) => scrolls($(id))).join("|");
  });
  run("scroll: a textarea", () => {
    build("<textarea id=a cols=5 rows=2>a\nb\nc\nd\ne</textarea>");
    const a = $("a");
    const results = [scrolls(a)];
    a.scrollTop = 30;
    results.push(scrolls(a), text(a, 2, 3), caret(a, 1, 1));
    a.scrollTop = 1e6;
    results.push(scrolls(a));
    a.value = "a";
    results.push(scrolls(a));
    return results.join("|");
  });
  run("scroll: textareas with padding", () => {
    build('<textarea id=a cols=5 rows=2 style="padding: 5px 7px">a\nb\nc</textarea><textarea id=b cols=5 rows=2 wrap=off>abcdefgh</textarea>');
    return `${scrolls($("a"))}|${scrolls($("b"))}`;
  });
  run("scroll: textareas with placeholders", () => {
    build("<textarea id=a cols=5 rows=2 placeholder='a\nb\nc\nd'></textarea><textarea id=b cols=5 rows=2 placeholder='a\nb\nc\nd'>x</textarea>");
    return `${scrolls($("a"))}|${scrolls($("b"))}`;
  });

  // Which ranges of a highlight a point hits. A control that moves into a frame takes its range along, whose highlight
  // stays the one of the first document, and there its place counts from the frame's corner.
  run("highlight: ranges of two textareas, one of which moves into a frame", () => {
    const style = "position: fixed; left: 0; top: 0; width: 120px; height: 40px; margin: 0; border: 0; padding: 0; font-size: 20px";
    build(`<textarea id=a style="${style}">abcdef</textarea><iframe id=f></iframe>`);
    const inner = $("f").contentWindow;
    const b = document.createElement("textarea");
    b.style = style;
    b.value = "abcdef";
    const names = new Map([[$("a").createValueRange(0, 3), "own"], [b.createValueRange(0, 3), "other"]]);
    const highlight = new Highlight(...names.keys());
    CSS.highlights.set("a", highlight);
    const hits = (w) =>
      w.CSS.highlights.highlightsFromPoint(3, 10).map(({ ranges }) => ranges.map((range) => names.get(range)).join("+")).join() || "none";
    const results = [hits(window)];
    for (const act of [() => inner.document.body.append(b), () => (b.style.display = "none"), () => (b.style.display = ""),
      () => (b.style.left = "50px"), () => (b.style.left = "0"), () => ($("f").style.display = "none"), () => ($("f").style.display = ""),
      () => (inner.CSS.highlights.set("a", highlight)), () => $("a").remove()]) {
      act();
      results.push(`${hits(window)} ${hits(inner)}`);
    }
    CSS.highlights.clear();
    return results.join("|");
  });

  // What a form sends of the lines.
  const sent = (form) => JSON.stringify(Array.from(new FormData(form), ([name, value]) => (name === "a" ? value : [name, value])));
  run("hard lines: values of wrap", () =>
    ["hard", "HaRd", "physical", "on", "soft", "off", "virtual", "", "hard ", "ſoft"]
      .map((wrap) => {
        build(`<form id=f><textarea name=a cols=5 rows=9 wrap="${wrap}">abcdefgh</textarea></form>`);
        return sent($("f"));
      })
      .join(" "),
  );
  run("hard lines: texts", () => {
    build("<form id=f><textarea id=a name=a cols=5 rows=9 wrap=hard></textarea></form>");
    return ["", "abcde", "abcdef", "abcdefghijkl", "ab cd ef gh", "abc  defgh ij", "abcde fg", "abcde   fg", "a\nbcdefgh\n\nij",
      "abcdef\n", "\n\nabcdef\n\n", "abc-defgh", "ab\tcdefg"]
      .map((value) => {
        $("a").value = value;
        return sent($("f"));
      })
      .join(" ");
  });
  run("hard lines: a style set just before, which a rule waits for", () => {
    build("<style>[style] { font-weight: normal }</style><form id=f><textarea id=a name=a cols=5 rows=9 wrap=hard data-a data-b data-c>abcdefgh</textarea></form>");
    $("a").style.width = "36px";
    return sent($("f"));
  });
  run("hard lines: white space without a box", () =>
    ["", "readonly"]
      .map((attributes) =>
        ["abc\n   ", "   \nabc", "abc\n   \nde", "   ", "abc   ", "ab  cd  efgh"]
          .map((value) => {
            build(`<form id=f><textarea id=a name=a cols=5 rows=9 wrap=hard ${attributes} style="white-space: normal"></textarea></form>`);
            $("a").value = value;
            return sent($("f"));
          })
          .join(" "),
      )
      .join(" | "),
  );
  run("hard lines: directions", () =>
    ["dir=rtl", 'style="direction: rtl; text-align: left"', 'style="writing-mode: vertical-rl"', "dirname=d dir=auto"]
      .map((attributes) => {
        build(`<form id=f><textarea name=a cols=5 rows=9 wrap=hard ${attributes}>ab cd\u202e efgh ij\u202d klm</textarea></form>`);
        return sent($("f"));
      })
      .join(" "),
  );
  run("hard lines: changes", () => {
    build("<form id=f><textarea id=a name=a cols=5 rows=9 wrap=hard>abcdefghij</textarea></form>");
    const a = $("a");
    const results = [sent($("f"))];
    for (const change of [() => (a.cols = 3), () => (a.wrap = "soft"), () => (a.wrap = "hard"), () => (a.style.width = "50px"),
      () => (a.style.whiteSpace = "pre"), () => (a.style.whiteSpace = ""), () => (a.style.display = "none"), () => (a.style.display = ""),
      () => $("f").remove()]) {
      const form = $("f");
      change();
      results.push(sent(form));
    }
    return results.join(" ");
  });

  // Hits.
  run("hit: a tall field", () => {
    build('<input id=a value=abcdef style="height: 60px; padding: 0 10px">');
    const a = $("a");
    return [[1, 30], [10, 30], [17, 30], [35, 22], [35, 38], [82, 30], [200, 30], [259, 30]].map(([x, y]) => caret(a, x, y)).join(" ");
  });
  run("hit: buttons", () => {
    build('<input id=a type=number value=123 style="width: 100px; height: 40px"><input id=b type=search value=123 style="width: 100px; height: 40px">');
    return ["a", "b"]
      .map((id) => {
        const rect = $(id).getBoundingClientRect();
        const hit = document.elementsFromPoint(rect.left + 95, rect.top + 20);
        return `${hit[0].id} ${hit.length} ${caret($(id), 95, 20)}`;
      })
      .join("|");
  });
  run("hit: lines of a textarea", () => {
    build("<textarea id=a cols=5 rows=6>ab\n\ncdefg hi\nj</textarea>");
    return [[1, 1], [50, 10], [5, 30], [5, 50], [50, 50], [30, 70], [5, 90]]
      .map(([x, y]) => caret($("a"), x, y))
      .join(" ");
  });
  run("hit: highlights", () => {
    build("<input id=a value=abcdef><br><textarea id=b cols=5>ab\ncd</textarea>");
    const field = new Highlight($("a").createValueRange(1, 3));
    const area = new Highlight($("b").createValueRange(1, 4));
    CSS.highlights.set("field", field);
    CSS.highlights.set("area", area);
    const found = (id, x, y) => {
      const rect = $(id).getBoundingClientRect();
      const hits = CSS.highlights.highlightsFromPoint(rect.left + x, rect.top + y);
      return hits.map((hit) => `${hit.highlight === field ? "field" : "area"}:${hit.ranges.length}`).join("+") || "none";
    };
    const results = [found("a", 5, 10), found("a", 18, 10), found("a", 30, 10), found("a", 42, 10), found("b", 5, 10),
      found("b", 18, 10), found("b", 5, 30), found("b", 18, 30), found("b", 50, 10)];
    CSS.highlights.clear();
    return results.join(" ");
  });
  run("hit: highlights of two trees", () => {
    build("<p id=p style='margin: 0; position: absolute; left: 0; top: 0'>abcd</p><div id=host style='position: absolute; left: 0; top: 0'></div>");
    const shadow = $("host").attachShadow({ mode: "open" });
    shadow.innerHTML = "<input value=abcd style='margin: 0; border: 0; padding: 0; font: inherit'>";
    const node = $("p").firstChild;
    const both = new Highlight(new StaticRange({ startContainer: node, startOffset: 0, endContainer: node, endOffset: 4 }));
    both.add(shadow.querySelector("input").createValueRange(0, 4));
    CSS.highlights.set("both", both);
    const results = [];
    for (const zIndex of [1, -1]) {
      $("p").style.zIndex = zIndex;
      for (const options of [{}, { shadowRoots: [shadow] }]) {
        const hits = CSS.highlights.highlightsFromPoint(18, 10, options);
        results.push(hits.map((hit) => hit.ranges.map((range) => range.constructor.name).join("+")).join(" ") || "none");
      }
    }
    CSS.highlights.clear();
    return results.join("|");
  });
  run("hit: a line cut by text-overflow", () => {
    build(`<input id=a size=10 value="${letters}" style="text-overflow: '-'">`);
    const a = $("a");
    const results = [caret(a, 5, 10), caret(a, 100, 10), caret(a, 115, 10), scrolls(a)];
    a.focus();
    results.push(caret(a, 100, 10), caret(a, 115, 10));
    return results.join("|");
  });

  // The arrow of a field with a list of options, by where text at the end of the field begins.
  const lists = "<datalist id=l><option>123</datalist><datalist id=e></datalist><datalist id=d><option disabled>123</datalist>" +
    '<datalist id=v><option value="">123</datalist><datalist id=n><div><option>123</option></div></datalist>';
  const start = () => {
    const a = $("a");
    return number(a.createValueRange(0, 1).getBoundingClientRect().left - a.getBoundingClientRect().left);
  };
  run("list: fields and lists", () =>
    ["", "list=l", "list=l type=search", "list=l type=url", "list=l readonly", "list=l disabled", "list=none", "list=e", "list=d", "list=v", "list=n"]
      .map((attributes) => {
        build(`<input id=a value=123 style="width: 300px; text-align: end" ${attributes}>${lists}`);
        return start();
      })
      .join(" "),
  );
  run("list: directions", () =>
    ["direction: rtl", "writing-mode: vertical-rl", "writing-mode: sideways-lr", "direction: rtl; writing-mode: vertical-lr"]
      .map((style) => {
        build(`<input id=a value=123 list=l style="inline-size: 300px; text-align: end; ${style}">${lists}`);
        return `${size($("a"))} ${text($("a"), 0, 3)}`;
      })
      .join("|"),
  );
  run("list: sizes", () =>
    sizes(["size=10", "size=10 type=search", 'style="field-sizing: content"', 'type=number style="field-sizing: content"']
      .map((attributes) => `<input value=123 list=l ${attributes}>${lists}`)),
  );
  run("list: styles of the arrow", () =>
    ["display: none", "display: none !important", "inline-size: 40px; padding: 0", "margin-left: 5px", "font-size: 10px"]
      .map((style) => {
        build(`<style>#a::-webkit-calendar-picker-indicator { ${style} }</style>` +
          `<input id=a value=123 list=l style="width: 300px; text-align: end">${lists}`);
        return start();
      })
      .join(" "),
  );
  run("list: changes", () => {
    build('<input id=a value=123 style="width: 300px; text-align: end"><datalist id=l><option>123</datalist>');
    const [a, list] = [$("a"), $("l")];
    const [option, second, div] = ["option", "option", "div"].map((name) => document.createElement(name));
    second.textContent = "456";
    const results = [start()];
    for (const change of [
      () => a.setAttribute("list", "l"),
      () => (list.firstChild.textContent = ""),
      () => list.firstChild.setAttribute("value", "x"),
      // Nothing tells the field of these two until something else does.
      () => (list.firstChild.disabled = true),
      () => list.firstChild.setAttribute("value", "y"),
      () => (list.firstChild.disabled = false),
      () => list.append(second),
      () => (list.id = "other"),
      () => a.setAttribute("list", "other"),
      () => list.remove(),
      () => work.append(list),
      () => (list.innerHTML = ""),
      () => {
        div.innerHTML = "<option>1</option>";
        list.append(div);
      },
      // Nor of an option that goes with the children of another element.
      () => (div.textContent = ""),
      () => list.append("x"),
      () => {
        option.textContent = "1";
        list.append(option);
      },
      () => (a.type = "search"),
      () => (a.type = "url"),
      () => {
        a.remove();
        option.remove();
        work.append(a);
      },
      () => (list.innerHTML = "<option>1</option>"),
      () => a.removeAttribute("list"),
    ]) {
      change();
      results.push(start());
    }
    return results.join(" ");
  });
  run("list: the text's place and the selection", () => {
    build(`<input id=a size=10 value="${letters}">${lists}`);
    const a = $("a");
    a.scrollLeft = 100;
    const results = [scrolls(a)];
    a.setAttribute("list", "l");
    results.push(scrolls(a));
    a.removeAttribute("list");
    results.push(scrolls(a));
    a.type = "tel";
    a.focus();
    a.setSelectionRange(2, 4);
    a.setAttribute("list", "l");
    results.push(`${document.activeElement.id} ${a.selectionStart} ${a.selectionEnd} ${getSelection().type} ${getSelection()}`);
    return results.join("|");
  });
  run("list: a hit of the arrow", () => {
    build(`<input id=a value=123 list=l style="width: 300px">${lists}`);
    const rect = $("a").getBoundingClientRect();
    return Array.from(document.elementsFromPoint(rect.left + 290, rect.top + 10), (element) => element.id || element.nodeName).join(" ");
  });

  // Placeholders have no part in the size and the baseline of a field.
  run("placeholder: another size", () => {
    build("<style>.x::placeholder { font-size: 40px; line-height: 50px }</style><input id=a class=x placeholder=abc>" +
      "<input id=b class=x placeholder=abc style='field-sizing: content'><textarea id=c class=x placeholder=abc></textarea>" +
      "<textarea id=d class=x placeholder=abc style='field-sizing: content'></textarea>");
    return ["a", "b", "c", "d"].map((id) => `${size($(id))} ${scrolls($(id))}`).join("|");
  });

  // Changes.
  run("changes: attributes", () => {
    build("<input id=a><textarea id=b></textarea>");
    const [a, b] = [$("a"), $("b")];
    const results = [size(a), size(b)];
    a.size = 5;
    b.cols = 3;
    results.push(size(a), size(b));
    b.rows = 5;
    a.type = "number";
    results.push(size(a), size(b));
    a.min = "0";
    results.push(size(a));
    a.max = "999";
    results.push(size(a));
    a.step = "0.1";
    results.push(size(a));
    a.type = "text";
    results.push(size(a));
    a.removeAttribute("size");
    b.removeAttribute("cols");
    results.push(size(a), size(b));
    return results.join(" ");
  });
  run("changes: values with field-sizing", () => {
    build("<style>#a, #b { field-sizing: content }</style><input id=a><textarea id=b></textarea>");
    const results = [];
    for (const value of ["abc", "abcdef", "", "ab\ncd\n"]) {
      $("a").value = value;
      $("b").value = value;
      results.push(size($("a")), size($("b")));
    }
    $("a").value = $("b").value = "";
    $("a").placeholder = $("b").placeholder = "abcde";
    results.push(size($("a")), size($("b")));
    $("a").style.fieldSizing = $("b").style.fieldSizing = "fixed";
    results.push(size($("a")), size($("b")));
    return results.join(" ");
  });
  run("changes: styles", () => {
    build("<input id=a value=abc>");
    const a = $("a");
    const results = [text(a, 0, 1)];
    for (const [name, value] of [["height", "60px"], ["lineHeight", "30px"], ["fontSize", "40px"], ["writingMode", "vertical-rl"], ["display", "none"], ["display", ""]]) {
      a.style[name] = value;
      results.push(`${size(a)} ${text(a, 0, 1)}`);
    }
    return results.join("|");
  });

  work.textContent = "";
  return JSON.stringify(cases);
})()
