// What scrolling does to boxes that CSS anchor positioning places, in a Page that a Session opened at an empty page,
// which tests/test_page_scrolling.py runs and compares with what Chrome 157 gave for the same script on the same page,
// in tests/data/anchored_scroll_cases.json: when a box goes along with the scrollers around its anchor, along which
// axes, how large it stays, and when it takes another of its positions. Its value is a promise of the record as JSON,
// each case's value or error by name. No case depends on a font, on scrollbars or on how large the window is, and every
// length is a whole number of pixels at the scales of the display that the record has, but for the one case that is
// about halves of them.

(async () => {
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = await f();
    } catch (e) {
      cases[name] = `threw ${e.name}: ${e.message}`;
    }
  };
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const task = () => new Promise((resolve) => setTimeout(resolve, 0));
  // Until a frame that begins from now on is over, with its layout.
  const wholeFrame = async () => {
    await frame();
    await task();
  };
  // Runs `f` with `markup` in the document until it ends, once a frame has shown it.
  const holding = async (markup, f, { shown = true } = {}) => {
    const root = document.createElement("div");
    root.innerHTML = markup;
    document.body.append(root);
    if (shown) await wholeFrame();
    try {
      return await f((id) => root.querySelector(`#${id}`), root);
    } finally {
      root.remove();
    }
  };
  // The value of `f` for each name and what it stands for, one after the other.
  const entriesOf = async (entries, f) => {
    const values = {};
    for (const [name, entry] of Object.entries(entries)) values[name] = await f(entry, name);
    return values;
  };

  // A scroller of 320 by 320 in a box of 400 by 400, and in it the anchor, of 40 by 40 at 120, 160.
  const CB = "position: relative; width: 400px; height: 400px";
  const S = "overflow: hidden; width: 320px; height: 320px";
  const ANCHOR = "<div id=a style='anchor-name: --a; width: 40px; height: 40px; margin-left: 120px'></div>";
  const ABOVE = "<div style='height: 160px'></div>";
  const BELOW = "<div id=below style='width: 1000px; height: 1000px'></div>";
  const P = "position: absolute; position-anchor: --a; width: 20px; height: 20px";
  const UNDER = "top: anchor(bottom); left: anchor(left)";
  const box = (style = UNDER, content = "") => `<div id=p style="${P}; ${style}">${content}</div>`;
  const inScroller = (after = box(), content = ABOVE + ANCHOR + BELOW, style = "") =>
    `<div id=cb style="${CB}"><div id=s style="${S}; ${style}">${content}</div>${after}</div>`;
  // Where an element is in the outer box, and how large it is.
  const placeIn = ($) => (id) => {
    const outer = $("cb").getBoundingClientRect();
    const own = $(id).getBoundingClientRect();
    return `${own.x - outer.x} ${own.y - outer.y}`;
  };
  const sizeOf = (e) => `${e.offsetWidth} by ${e.offsetHeight}`;

  await run("what a script sees of a scroll", () =>
    holding(inScroller(), async ($) => {
      const place = placeIn($);
      const values = { "at first": place("p") };
      const heard = new Promise((resolve) => {
        $("s").addEventListener("scroll", () => resolve(place("p")), { once: true });
      });
      $("s").scrollTo(40, 80);
      values["right after it"] = place("p");
      $("p").style.height = "24px";
      values["after another layout"] = place("p");
      const next = frame().then(() => place("p"));
      values["in the scroll event"] = await heard;
      values["in the frame's callback"] = await next;
      await task();
      values["after the frame"] = place("p");
      $("p").style.height = "20px";
      values["after one more layout"] = place("p");
      return values;
    }));

  await run("a scroll before the first frame", () =>
    holding(inScroller(), async ($) => {
      const place = placeIn($);
      const values = [place("p")];
      $("s").scrollTo(40, 80);
      values.push(place("p"));
      $("p").style.height = "24px";
      values.push(place("p"));
      await wholeFrame();
      return [...values, place("p")];
    }, { shown: false }));

  await run("what agrees after a scroll", () =>
    holding(inScroller(box(UNDER, "<b id=in style='display: block; height: 20px'></b>")), async ($) => {
      const at = (x, y) => {
        const { left, top } = $("cb").getBoundingClientRect();
        return document.elementFromPoint(left + x, top + y).id;
      };
      const read = () => ({
        "offsets": `${$("p").offsetLeft} ${$("p").offsetTop}`,
        "what is in it": placeIn($)("in"),
        "computed insets": `${getComputedStyle($("p")).left} ${getComputedStyle($("p")).top}`,
        "hits where it was": at(130, 210),
        "hits where the anchor's scroll takes it": at(90, 130),
      });
      const values = { "before": read() };
      $("s").scrollTo(40, 80);
      await wholeFrame();
      return { ...values, "after": read() };
    }));

  // Beside the anchor there is another in the scroller, at 200, 200, and one that does not scroll, at 40, 320.
  const OTHERS = {
    within: "<div style='anchor-name: --b; width: 40px; height: 40px; margin-left: 200px'></div>",
    without: "<div style='anchor-name: --o; width: 40px; height: 40px; margin-left: 40px'></div>",
  };
  await run("the axes that go along", () =>
    entriesOf({
      "both insets": UNDER,
      "one inset": "top: anchor(bottom); left: 10px",
      "position-area": "position-area: bottom",
      "position-area of a corner": "position-area: bottom right",
      "anchor-center": "top: 10px; left: 0; right: 0; justify-self: anchor-center",
      "no default anchor": "position-anchor: none; top: anchor(--a bottom); left: anchor(--a left)",
      "another anchor in the scroller": "top: anchor(--b bottom); left: anchor(--b left)",
      "another anchor outside of it": "top: anchor(--o bottom); left: anchor(left)",
      "a size of the anchor": "top: 10px; left: 10px; width: anchor-size(width)",
      "nothing of the anchor": "top: 10px; left: 10px",
    }, (style) =>
      holding(inScroller(OTHERS.without + box(style), ABOVE + ANCHOR + OTHERS.within + BELOW), async ($) => {
        const values = [placeIn($)("p")];
        $("s").scrollTo(40, 80);
        await wholeFrame();
        return [...values, placeIn($)("p")];
      })));

  // Each gives the place of the anchored box before a scroll, right after it and a frame later.
  await run("what is around the anchor", () =>
    entriesOf({
      "the box is in the scroller too": [
        inScroller("", ABOVE + ANCHOR + BELOW + box(), "position: relative"),
        ($) => $("s").scrollTo(40, 80)],
      "two scrollers": [
        inScroller(box(), `<div id=s2 style="overflow: hidden; width: 280px; height: 280px">${ABOVE + ANCHOR + BELOW}
          </div>${BELOW}`),
        ($) => { $("s").scrollTo(0, 40); $("s2").scrollTo(40, 40); }],
      "a scroller that the box is not in the way of": [
        `<div id=s2 style="overflow: hidden; width: 400px; height: 200px">${inScroller()}</div>`,
        ($) => { $("s2").scrollTo(0, 40); $("s").scrollTo(40, 80); }],
      "a sticky box": [
        inScroller(box(), `${ABOVE}<div style="position: sticky; top: 0">${ANCHOR}</div>${BELOW}`),
        ($) => $("s").scrollTo(40, 200)],
      "a transform": [
        `<div id=cb style="${CB}"><div style="transform: scale(.5); transform-origin: 0 0">
          <div id=s style="${S}">${ABOVE + ANCHOR + BELOW}</div></div>${box()}</div>`,
        ($) => $("s").scrollTo(40, 80)],
      "the scroller is the anchor": [
        `<div id=cb style="${CB}"><div id=s style="${S}; anchor-name: --a">${BELOW}</div>${box()}</div>`,
        ($) => $("s").scrollTo(40, 80)],
      "right to left": [
        inScroller(box(), `<div style="width: 1000px; height: 160px"></div>
          <div id=a style="anchor-name: --a; width: 40px; height: 40px; margin-right: 160px"></div>${BELOW}`,
        "direction: rtl"),
        ($) => $("s").scrollTo(-40, 80)],
      "clip": [
        inScroller(box(), ABOVE + ANCHOR + BELOW, "overflow: clip"),
        ($) => $("s").scrollTo(40, 80)],
    }, ([markup, scroll]) =>
      holding(markup, async ($) => {
        const values = [placeIn($)("p")];
        scroll($);
        values.push(placeIn($)("p"));
        await wholeFrame();
        return [...values, placeIn($)("p")];
      })));

  await run("a box anchored to an anchored one", () => {
    const next = (id, to, name) => `<div id=${id} style="position: absolute; position-anchor: ${to}; width: 20px;
      height: 20px; ${UNDER}; anchor-name: ${name}"></div>`;
    return entriesOf({
      "three in a row": next("p", "--a", "--p") + next("q", "--p", "--q") + next("r", "--q", "--r"),
      "the last one first": next("r", "--q", "--r") + next("q", "--p", "--q") + next("p", "--a", "--p"),
    }, (boxes) =>
      holding(inScroller(boxes), async ($) => {
        const read = () => ["p", "q", "r"].map(placeIn($));
        const values = [read()];
        $("s").scrollTo(40, 80);
        await wholeFrame();
        values.push(read());
        $("s").scrollTo(0, 40);
        await wholeFrame();
        return [...values, read()];
      }));
  });

  // Its first position fits as long as the anchor is 80 or more from the top.
  const FALLS_BACK = "position-area: top; height: 80px; position-try-fallbacks: flip-block";
  await run("another position after a scroll", () =>
    holding(inScroller(box(FALLS_BACK)), async ($) => {
      const top = () => placeIn($)("p").split(" ")[1];
      const values = [top()];
      for (const offset of [80, 120, 80, 40]) {
        $("s").scrollTo(0, offset);
        const before = top();
        await wholeFrame();
        values.push(`${before}, then ${top()}`);
      }
      $("s").scrollTo(0, 80);
      await wholeFrame();
      $("p").style.display = "none";
      await wholeFrame();
      $("p").style.display = "";
      await wholeFrame();
      return [...values, `shown again ${top()}`];
    }));

  await run("a position that never fits", () =>
    holding(inScroller(box("position-area: top; height: 240px; position-try-fallbacks: flip-block")), async ($) => {
      const values = [placeIn($)("p")];
      for (const offset of [40, 120, 0]) {
        $("s").scrollTo(0, offset);
        await wholeFrame();
        values.push(placeIn($)("p"));
      }
      return values;
    }));

  // The axes along which the anchor places a position that has no room count for the fixed one that is taken instead.
  await run("a fixed position after an anchored one", () => {
    const tries = `<style>@position-try --fixed { inset: 40px auto auto 40px }
      @position-try --anchored { inset: anchor(bottom) auto auto 40px }</style>`;
    return entriesOf({
      "in the first layout": ["height: 240px; top: anchor(bottom); left: 40px", "--fixed"],
      "later": ["top: anchor(bottom); left: 40px", "--fixed", "240px"],
      "along the other axis": ["margin-right: 240px; top: 40px; left: anchor(right)", "--fixed"],
      "after two others": ["height: 240px; top: 300px; left: 40px", "--anchored, --fixed"],
      "without an anchored one": ["height: 240px; top: 300px; left: 40px", "--fixed"],
    }, ([style, fallbacks, height]) =>
      holding(tries + inScroller(box(`${style}; position-try-fallbacks: ${fallbacks}`)), async ($) => {
        const values = [placeIn($)("p")];
        if (height) $("p").style.height = height;
        await wholeFrame();
        for (const offset of [16, 0]) {
          $("s").scrollTo(offset, offset);
          const before = placeIn($)("p");
          await wholeFrame();
          values.push(`${before}, then ${placeIn($)("p")}`);
        }
        return values;
      }));
  });

  // The height is that of the area above the anchor.
  const FILLS = "position-area: top; height: 100%";
  await run("a size that goes by the anchor's place", () =>
    holding(inScroller(box(FILLS)), async ($) => {
      const read = () => `${placeIn($)("p")}, ${sizeOf($("p"))}`;
      const values = { "at first": read() };
      $("s").scrollTo(40, 80);
      await wholeFrame();
      values["after a scroll"] = read();
      $("p").style.width = "40px";
      values["after another layout"] = read();
      await wholeFrame();
      values["a frame later"] = read();
      $("p").style.display = "none";
      await wholeFrame();
      $("p").style.display = "";
      await wholeFrame();
      values["shown again"] = read();
      return values;
    }));

  // What `content-visibility` hides gets its layout from a read of something in it. Then #e changes, which is around
  // none of it.
  const HIDES = "content-visibility: hidden";
  const placeAndSizeIn = ($) => (id) => `${placeIn($)(id)}, ${sizeOf($(id))}`;
  await run("hidden content that a read opens", () =>
    entriesOf({
      "around the box": [`<div style="${HIDES}">${inScroller(box(FILLS))}</div>`, "p"],
      "in the box": [inScroller(box(`${UNDER}; ${HIDES}`, "<b id=in style='display: block; height: 8px'></b>")), "in"],
    }, ([markup, id]) =>
      holding(`<div id=e></div>${markup}`, async ($) => {
        const read = () => placeAndSizeIn($)(id);
        const change = () => { $("e").style.height = $("e").style.height ? "" : "4px"; };
        const values = { "at first": read() };
        $("s").scrollTo(40, 80);
        values["after a scroll"] = read();
        change();
        values["after a change"] = read();
        await wholeFrame();
        values["after the frame"] = read();
        change();
        values["after another change"] = read();
        $("s").scrollTo(0, 40);
        change();
        await wholeFrame();
        values["after a scroll, a change and a frame"] = read();
        change();
        await wholeFrame();
        return { ...values, "after a change and a frame": read() };
      })));

  await run("content that is hidden after a scroll", () =>
    holding(`<div id=h>${inScroller(box(FILLS))}</div>`, async ($) => {
      const read = () => placeAndSizeIn($)("p");
      $("s").scrollTo(40, 80);
      await wholeFrame();
      const values = { "shown": read() };
      $("h").style.contentVisibility = "hidden";
      values["hidden"] = read();
      await wholeFrame();
      values["a frame later"] = read();
      $("s").scrollTo(0, 40);
      await wholeFrame();
      values["after another scroll"] = read();
      $("h").style.contentVisibility = "";
      values["shown again"] = read();
      await wholeFrame();
      return { ...values, "a frame after that": read() };
    }));

  await run("a scroller that has something to scroll to", () =>
    holding(inScroller(box(FILLS)), async ($) => {
      const read = () => `${placeIn($)("p")}, ${sizeOf($("p"))}`;
      $("below").style.display = "none";
      await wholeFrame();
      const values = [read()];
      $("below").style.display = "";
      $("s").scrollTo(40, 80);
      await wholeFrame();
      return [...values, read()];
    }));

  await run("an anchor that is one no longer", () =>
    holding(inScroller(box("top: anchor(bottom, 10px); left: anchor(left, 10px)")), async ($) => {
      const place = placeIn($);
      $("s").scrollTo(40, 80);
      await wholeFrame();
      const values = [place("p")];
      $("a").style.anchorName = "none";
      values.push(place("p"));
      await wholeFrame();
      values.push(place("p"));
      $("a").style.anchorName = "--a";
      values.push(place("p"));
      await wholeFrame();
      return [...values, place("p")];
    }));

  // The first observer scrolls, and has the second see the same frame after another layout.
  await run("a resize observer that scrolls", () =>
    holding(inScroller(), async ($) => {
      const place = placeIn($);
      const values = [];
      await new Promise((resolve) => {
        const second = new ResizeObserver(() => {
          second.disconnect();
          values.push(place("p"));
        });
        const first = new ResizeObserver(() => {
          first.disconnect();
          $("s").scrollTo(40, 80);
          values.push(place("p"));
          second.observe($("below"));
          resolve();
        });
        first.observe($("cb"));
      });
      await task();
      values.push(place("p"));
      await wholeFrame();
      return [...values, place("p")];
    }));

  // What a size is in pixels goes by where the box begins, but not by how far it has gone along.
  await run("the pixels of a box that half a pixel moves", () =>
    holding(`<div id=cb style="${CB}"><div style="transform: scale(.5); transform-origin: 0 0">
      <div id=s style="${S}">${ABOVE + ANCHOR + BELOW}</div></div>
      ${box(`${UNDER}; width: 10px; height: 10.5px`)}</div>`, async ($) => {
      const pixels = () => new Promise((resolve) => {
        const observer = new ResizeObserver(([entry]) => {
          observer.disconnect();
          const [{ inlineSize, blockSize }] = entry.devicePixelContentBoxSize;
          resolve(`${inlineSize} by ${blockSize}`);
        });
        observer.observe($("p"), { box: "device-pixel-content-box" });
      });
      const place = placeIn($);
      const before = place("p");
      const values = [await pixels()];
      $("s").scrollTo(1, 1);
      await wholeFrame();
      return [...values, await pixels(), place("p") === before ? "it is where it was" : "it has moved"];
    }));

  // In a frame of 400 by 400, whose viewport scrolls.
  await run("the viewport", () =>
    entriesOf({
      "position: fixed": "position: fixed",
      "position: absolute": "position: absolute",
      "position: fixed, by its area": `position: fixed; top: auto; left: auto; ${FALLS_BACK}`,
    }, async (style) => {
      const element = document.createElement("iframe");
      element.style.cssText = "width: 400px; height: 400px; border: 0";
      element.srcdoc = `<!doctype html><style>body { margin: 0; overflow: hidden }</style>
        ${ABOVE + ANCHOR + BELOW + box(`${UNDER}; ${style}`)}`;
      const loaded = new Promise((resolve) => { element.onload = resolve; });
      document.body.append(element);
      try {
        await loaded;
        await wholeFrame();
        const view = element.contentWindow;
        const read = () => {
          const { x, y } = view.document.getElementById("p").getBoundingClientRect();
          return `${x} ${y}`;
        };
        const values = [read()];
        for (const offset of [80, 120, 80]) {
          view.scrollTo(0, offset);
          const before = read();
          await wholeFrame();
          values.push(`${before}, then ${read()}`);
        }
        return values;
      } finally {
        element.remove();
      }
    }));

  return JSON.stringify(cases);
})()
