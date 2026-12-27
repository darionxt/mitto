// The places of fieldsets, their legends and what else is in them, which tests/test_page_fieldsets.py runs in the Page
// program and compares with what Chrome 157 gave for the same script on the same page, in
// tests/data/fieldset_cases.json. Each case builds a fieldset, #f, in #work, 400 pixels wide, mostly with the legend #l
// and the content #a. No value depends on a font or a scrollbar. The value is the record as JSON, each case's value or
// error by name.

(async () => {
  const cases = {};
  const work = document.getElementById("work");
  const $ = (id) => document.getElementById(id);
  const run = async (name, f) => {
    work.textContent = "";
    try {
      cases[name] = String(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const number = (value) => String(Math.round(value * 1000) / 1000);
  // Each element with an ID, with its size and its place in #work.
  const places = () => {
    const origin = work.getBoundingClientRect();
    return Array.from(work.querySelectorAll("[id]"), (element) => {
      const rect = element.getBoundingClientRect();
      const place = `${number(rect.left - origin.left)},${number(rect.top - origin.top)}`;
      return `${element.id} ${number(rect.width)}x${number(rect.height)}@${place}`;
    }).join(" ");
  };
  // Reads the places, and again after each of `changes`.
  const show = (name, html, ...changes) => run(name, () => {
    work.innerHTML = html;
    const seen = [places()];
    for (const f of changes) {
      f();
      seen.push(places());
    }
    return seen.join("|");
  });
  const hits = (...points) => points.map(([x, y]) => {
    const origin = work.getBoundingClientRect();
    const element = document.elementFromPoint(origin.left + x, origin.top + y);
    return element ? element.id || element.localName : "null";
  }).join(" ");

  const f = (style, content, more = "") => `<fieldset id=f class=f style="${style}" ${more}>${content}</fieldset>`;
  const l = (style = "", content = "") => `<legend id=l style="${style}">${content}</legend>`;
  // 30 by 40 pixels.
  const b = (id = "a", style = "") => `<div id=${id} class=b style="${style}"></div>`;
  const both = l() + b();

  // Sizes.
  await show("size: with the browser's own style",
    `<fieldset id=f>${b()}</fieldset><fieldset id=g><legend id=l>${b("b")}</legend>${b("c")}</fieldset>`);
  await show("size: empty", f("", "") + "<fieldset id=g class=f><legend id=l></legend></fieldset>");
  await show("size: a legend lower than the border", f("border-width: 41px", both));
  await show("size: a legend with margins", f("", l("margin: 5px 6px 7px 8px") + b()));
  await show("size: a legend with margins in a wide border",
    f("border-width: 41px", l("margin: 5px 6px 27px 8px") + b()));
  await show("size: a legend after the content", f("", b() + l()));
  await show("size: two legends", f("", l() + "<legend id=m></legend>" + b()));
  await show("size: a legend that is no child", f("", `<div>${l("width: 50px; height: 20px")}</div>` + b()));
  await show("size: a legend that takes the size of its content", f("", l("width: auto; height: auto", b())));
  await show("size: a legend wider than the fieldset", f("width: 100px", l("width: 200px") + b()));
  const sizes = ["height: 100px", "height: 10px", "max-height: 30px", "min-height: 120px",
    "height: 100px; box-sizing: border-box", "width: min-content", "width: max-content", "display: inline-block",
    "display: inline", "float: right", "position: absolute; right: 5px; top: 7px", "display: table", "display: none",
    "contain: size", "contain: inline-size; width: max-content",
    "contain: size; contain-intrinsic-size: 70px 80px; width: max-content", "writing-mode: vertical-rl",
    "writing-mode: vertical-lr; height: 200px", "aspect-ratio: 2; width: 150px", "padding: 10%", "border-style: none",
    "direction: rtl"];
  for (const style of sizes) await show(`size of a style: ${style}`, f(style, both));
  await show("size: the least one of a fieldset",
    `<div style="width: 60px">${f("min-width: min-content", l("width: 90px") + b())}</div>`);
  await show("size: a part of the fieldset's height", f("height: 200px", l() + '<div id=a style="height: 50%"></div>'));
  await show("size: a part of a height that is not known",
    f("", l() + `<div id=a style="height: 50%">${b("b")}</div>`));
  await show("size: in a flexible box", '<div style="display: flex; height: 150px">' +
    f("", l() + b("a", "height: 100%")) +
    `<fieldset id=g class=f style="flex: 1; align-self: end">${b("b")}</fieldset></div>`);
  await show("size: margins do not come out", f("padding: 0; border: none", b("a", "margin: 15px 0")) + b("b"));
  await show("size: beside a float", '<div style="float: left; width: 80px; height: 30px"></div>' + f("", both));
  await show("size: a fieldset in another",
    f("", l() + `<fieldset id=g class=f><legend id=m></legend>${b()}</fieldset>`));
  await show("size: floats in the content and the legend",
    f("", l("width: auto; height: auto", b("m", "float: left")) + b("a", "float: left")));

  // Where the legend stands along the border.
  const legends = ["text-align: center", "text-align: right", "text-align: end", "text-align: -webkit-center",
    "margin-left: auto", "margin: 0 auto", "margin-right: auto", "margin-inline: 10px auto",
    "text-align: right; margin-right: 9px", "text-align: center; margin: 0 9px 0 2px",
    "position: relative; left: 5px; top: 6px", "transform: translate(5px, 6px)", "writing-mode: vertical-rl",
    "display: flex", "display: table", "display: inline", "display: contents", "width: 50%", "width: 100%",
    "height: 50%", "box-sizing: border-box; padding: 4px"];
  for (const style of legends) await show(`legend: ${style}`, f("", l(style) + b()));
  for (const align of ["left", "center", "right", "CENTER", "justify"]) {
    await show(`legend: align=${align}`, f("", `<legend id=l align=${align}></legend>` + b()));
  }
  for (const style of ["text-align: left", "text-align: right", "margin-left: auto", "margin-right: auto"]) {
    await show(`legend: ${style} from right to left`, f("", l(style) + b(), "dir=rtl"));
  }

  // The display of the content.
  const items = '<i id=a style="width: 30px; height: 40px"></i><i id=b style="width: 50px; height: 20px"></i>';
  const displays = ["display: flex", "display: inline-flex", "display: flex; flex-direction: row-reverse; gap: 7px",
    "display: flex; flex-flow: column wrap; height: 60px",
    "display: flex; justify-content: space-between; align-items: center", "display: grid", "display: inline-grid",
    "display: grid; grid-template-columns: 1fr 3fr; gap: 5px",
    "display: grid; grid-template-areas: 'x y'; justify-content: end",
    "display: grid; grid-auto-flow: column; grid-auto-columns: 60px",
    "display: grid; grid-template-rows: 50% 50%; height: 100px"];
  for (const style of displays) await show(`content: ${style}`, f(style, l() + items));
  await show("content: a second legend in a grid", f("display: grid; grid-template-columns: 60px 70px",
    l() + '<legend id=m style="grid-column: 2"></legend>' + items));
  const line = (id, style = "") => `<div id=${id} style="height: 30px; ${style}"></div>`;
  const lines = line("a") + line("b") + line("c");
  for (const style of ["columns: 3; column-gap: 9px", "column-width: 100px; column-gap: 10px",
    "columns: 2; column-gap: 10px; column-fill: auto; height: 60px"]) {
    await show(`content: ${style}`, f(style, l() + lines));
  }
  await show("content: a spanner",
    f("columns: 2; column-gap: 10px", l() + line("a") + line("b", "column-span: all") + line("c")));
  await show("content: a fieldset in columns",
    '<div style="columns: 2; column-gap: 10px; column-fill: auto; height: 100px">' +
    f("", l() + '<div id=a style="height: 130px"></div>') + "</div>");

  // Positioned boxes and other references.
  const corner = b("a", "position: absolute; right: 1px; top: 2px");
  for (const style of ["position: static", "position: relative", "transform: translate(0)", "contain: layout",
    "will-change: position"]) {
    await show(`positioned: ${style}`, f(style, l() + corner + b("b", "position: absolute")));
  }
  await show("positioned: as the fieldset changes", f("", l() + corner),
    () => ($("f").style.position = "relative"),
    () => ($("f").style.position = ""),
    () => ($("f").style.transform = "scale(1)"),
    () => ($("f").style.transform = ""));
  await show("positioned: in the legend", f("position: relative", l("", corner)));
  await run("offsets", () => {
    work.innerHTML = f("position: relative; margin: 5px", both);
    return ["f", "l", "a"].map($).map((e) =>
      `${e.id} ${e.offsetParent.id} ${e.offsetLeft},${e.offsetTop} ${e.offsetWidth}x${e.offsetHeight} ` +
      `${e.clientLeft},${e.clientTop} ${e.clientWidth}x${e.clientHeight}`).join(" ");
  });
  await run("computed sizes", () => {
    work.innerHTML = f("padding: 5%; display: grid; grid-template-columns: 1fr", both);
    const style = getComputedStyle($("f"));
    return `${style.width} ${style.height} ${style.paddingLeft} ${style.display} ${style.gridTemplateColumns} ` +
      getComputedStyle($("l")).width;
  });

  // Changes.
  await show("change: the legend floats, is positioned, goes and comes",
    f("", l() + '<legend id=m style="height: 25px"></legend>' + b()),
    () => ($("l").style.float = "left"),
    () => ($("l").style.cssText = "position: absolute"),
    () => ($("l").style.cssText = ""),
    () => $("l").remove(),
    () => $("m").remove(),
    () => $("f").insertAdjacentHTML("beforeend", l()),
    () => $("f").prepend($("a")));
  const second = '<legend id=m style="height: 25px"></legend>';
  await show("change: a legend in display: contents",
    f("", `<span id=s style="display: contents">${l("padding: 0; width: 50px; height: 20px")}</span>` + second + b()),
    () => ($("l").style.float = "left"),
    () => ($("l").style.float = ""),
    () => ($("s").style.display = "block"),
    () => ($("s").style.display = "contents"),
    () => $("s").remove());
  await show("change: the legends of a fieldset in another",
    f("", l() + `<fieldset id=g class=f>${second}<legend id=n></legend>${b()}</fieldset>`),
    () => ($("m").style.float = "left"),
    () => ($("l").style.position = "absolute"),
    () => $("n").remove(),
    () => ($("m").style.float = ""));
  // The fieldset is being laid out as these styles change.
  for (const style of ["", "display: flex", "overflow: hidden; height: 60px"]) {
    await show(`change: the legend floats in a container ${style}`,
      "<style>@container (width < 250px) { #l { float: left } #a { height: 20px } }</style>" +
      f(`container-type: inline-size; ${style}`, l() + second + b() + b("b")),
      () => ($("f").style.width = "200px"),
      () => ($("f").style.width = "300px"),
      () => $("l").remove());
  }
  await show("change: the display of the fieldset", f("", l() + items),
    () => ($("f").style.display = "flex"),
    () => ($("f").style.display = "grid"),
    () => ($("f").style.display = "none"),
    () => ($("f").style.display = ""));
  await show("change: what the content gets from the fieldset", f("display: flex", l() + items),
    () => ($("f").style.gap = "11px"),
    () => ($("f").style.padding = "4px"),
    () => ($("f").style.flexDirection = "column"),
    () => ($("f").style.alignItems = "end"));
  await show("change: columns", f("column-gap: 10px", l() + lines),
    () => ($("f").style.columnCount = "2"),
    () => ($("f").style.columnCount = "3"),
    () => ($("f").style.columnCount = ""));
  await show("change: the heights of the parts", f("", both),
    () => ($("l").style.height = "60px"),
    () => ($("a").style.height = "10px"),
    () => ($("f").style.borderWidth = "80px"),
    () => $("a").remove());
  // A box in front of the legend goes behind the others if what comes after the legend has no box.
  const first = b("x", "position: absolute");
  const hidden = '<div style="display: none"></div>';
  for (const [next, html] of [["a box", ""], ["white space", " "], ["a hidden box", hidden]]) {
    await show(`change: a box in front of the legend, then ${next}`, f("", first + l() + html + b()),
      () => ($("x").style.position = ""),
      () => ($("x").style.float = "left"),
      () => $("x").remove(),
      () => $("l").insertAdjacentHTML("beforebegin", b("x")));
  }
  await run("change: other scrollbars leave the content as it was", () => {
    work.innerHTML = f("width: 100px; height: 100px; overflow: scroll", l() + '<div id=a style="height: 20px"></div>');
    const width = $("a").offsetWidth;
    return ["none", "thin", "auto"].map((value) => {
      $("f").style.scrollbarWidth = value;
      return $("a").offsetWidth === width;
    }).join(" ");
  });

  // Scrolling.
  const tall = '<div id=a style="width: 500px; height: 300px"></div>';
  const scrolled = (e = $("f")) =>
    `${e.scrollLeft},${e.scrollTop} ${e.scrollWidth}x${e.scrollHeight} ${e.clientWidth}x${e.clientHeight}`;
  const scroller = (overflow, more = "") =>
    (work.innerHTML = f(`height: 100px; scrollbar-width: none; overflow: ${overflow}`, l() + tall + more));
  for (const overflow of ["visible", "hidden", "scroll", "clip"]) {
    await run(`scroll: overflow: ${overflow}`, () => {
      scroller(overflow);
      const before = scrolled();
      $("f").scrollTo(50, 70);
      return `${before}|${scrolled()} ${places()}`;
    });
  }
  await run("scroll: to the end", () => {
    scroller("auto");
    $("f").scrollTo(9999, 9999);
    const end = scrolled();
    $("a").style.height = "150px";
    return `${end}|${scrolled()}`;
  });
  await run("scroll: an element into view", () => {
    scroller("auto", b("b"));
    $("b").scrollIntoView({ block: "nearest" });
    return `${scrolled()} ${places()}`;
  });
  await run("scroll: after another legend", () => {
    scroller("auto", '<legend id=m style="height: 25px"></legend>');
    $("f").scrollTo(50, 70);
    $("l").style.float = "left";
    const floats = `${scrolled()} ${places()}`;
    $("l").remove();
    return `${floats}|${scrolled()} ${places()}`;
  });
  await run("scroll: the target of the event", async () => {
    scroller("auto");
    const event = new Promise((resolve) => $("f").addEventListener("scroll", resolve, { once: true }));
    $("f").scrollTop = 20;
    const { target, bubbles } = await event;
    return `${target.id} ${bubbles}`;
  });
  await run("scroll: a sticky box", () => {
    scroller("auto");
    $("a").insertAdjacentHTML("beforebegin", b("b", "position: sticky; top: 3px"));
    $("f").scrollTop = 80;
    return places();
  });

  await run("scroll: an initial target", () => {
    scroller("auto", b("b", "scroll-initial-target: nearest"));
    const seen = [scrolled()];
    $("b").style.marginTop = "20px";
    seen.push(scrolled());
    $("f").scrollTop = 5;
    seen.push(scrolled());
    $("b").style.marginTop = "0";
    seen.push(scrolled());
    return seen.join("|");
  });
  await run("scroll: an initial target in a scroller inside", () => {
    scroller("auto", '<div id=s style="height: 50px; overflow: hidden"><div style="height: 70px"></div>' +
      b("b", "scroll-initial-target: nearest") + '<div style="height: 90px"></div></div>');
    return `${scrolled()} ${scrolled($("s"))}`;
  });
  await run("scroll: places to snap to", () => {
    scroller("auto", b("b", "scroll-snap-align: start"));
    const seen = [scrolled()];
    $("f").style.scrollSnapType = "y mandatory";
    seen.push(scrolled());
    $("f").scrollTop = 10;
    seen.push(scrolled());
    return seen.join("|");
  });

  // Each of these has scrolled to its end when layout clamps its offset, all in one frame. A `div` hears of that.
  const clamped = [];
  work.textContent = "";
  for (const [box, tag, style, legend] of [
    ["a div", "div", "", ""],
    ["a fieldset", "fieldset", "", ""],
    ["a fieldset with a legend", "fieldset", "", "<legend></legend>"],
    ["a flexible fieldset", "fieldset", "display: flex", ""],
  ]) {
    for (const [change, act] of [
      ["a lower child", (element) => { element.lastChild.style.height = "150px"; }],
      ["a child that goes", (element) => element.lastChild.remove()],
      ["a higher box", (element) => { element.style.height = "250px"; }],
    ]) {
      const element = document.createElement(tag);
      element.className = "f";
      element.style.cssText = `height: 100px; overflow: auto; scrollbar-width: none; ${style}`;
      element.innerHTML = `${legend}<div style="flex: none; width: 50px; height: 300px"></div>`;
      const events = [];
      for (const type of ["scroll", "scrollend"]) {
        element.addEventListener(type, () => events.push(type));
      }
      work.append(element);
      element.scrollTop = 9999;
      clamped.push({ name: `${box}, ${change}`, element, events, act });
    }
  }
  const ended = async (some, from) => {
    for (let i = 0; i < 100 && !some.every(({ events }) => events.includes("scrollend", from)); i++) {
      await new Promise(requestAnimationFrame);
    }
  };
  await ended(clamped, 0);
  for (const { events, element, act } of clamped) {
    events.push(`at ${element.scrollTop}, then`);
    act(element);
  }
  await ended(clamped.slice(0, 3), 3);
  for (let i = 0; i < 3; i++) await new Promise(requestAnimationFrame);
  for (const { name, element, events } of clamped) {
    cases[`scroll: what layout clamps in ${name}`] = `${events.join(" ")} at ${element.scrollTop}`;
  }

  // Only the box with `position: absolute` moves, for which the fieldset is not laid out as a whole. It loses the room
  // for a legend higher than its height until it is.
  for (const [name, style, legend] of [
    ["a height below the legend's", "height: 10px", "height: 60px"],
    ["a height", "height: 100px", ""],
    ["a height below the legend's, which scrolls", "height: 10px; overflow: auto; scrollbar-width: none", "height: 60px"],
  ]) {
    await run(`change: the place of an absolute box in a fieldset with ${name}`, () => {
      work.innerHTML = f(`position: relative; ${style}`, l(legend) + b("a", "position: absolute; top: 5px; left: 6px"));
      const seen = [places()];
      $("a").style.top = "25px";
      seen.push(places());
      $("a").style.left = "26px";
      seen.push(places());
      $("f").style.width = "120px";
      seen.push(places());
      return seen.join("|");
    });
  }

  // The box of the content scrolls, not the fieldset's own, so only a tabindex lets the fieldset have the focus.
  await run("focus: a fieldset that scrolls", () => {
    const seen = [];
    for (const html of [f("height: 50px; overflow: auto", l() + tall), f("height: 50px; overflow: scroll", l() + tall),
      f("height: 50px; overflow: auto", l() + tall, "tabindex=0"),
      `<div id=f style="height: 50px; overflow: auto">${tall}</div>`]) {
      work.innerHTML = html;
      $("f").focus();
      seen.push(document.activeElement.id || document.activeElement.localName);
      document.activeElement.blur();
    }
    return seen.join(" ");
  });

  // Hits.
  await run("hit: the parts of a fieldset", () => {
    work.innerHTML = f("border-width: 21px; height: 60px; width: 200px", both);
    return hits([2, 2], [35, 5], [100, 10], [25, 25], [35, 35], [100, 60], [35, 80], [100, 95], [300, 40]);
  });
  await run("hit: beside a high legend", () => {
    work.innerHTML = f("width: 200px", l("height: 60px") + b());
    return hits([20, 5], [100, 5], [100, 30], [100, 50], [20, 80]);
  });
  await run("hit: content that the fieldset clips", () => {
    work.innerHTML = f("height: 50px; overflow: hidden; scrollbar-width: none", l() + tall);
    return hits([20, 10], [20, 40], [20, 55], [20, 62], [20, 90]);
  });

  return JSON.stringify(cases);
})();
