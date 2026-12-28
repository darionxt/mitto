// What a script reads in content that `content-visibility: hidden` hides, in a Page that a Session opened at an empty
// page, which tests/test_page_display_locks.py runs and compares with what Chrome 157 gave for the same script on the
// same page, in tests/data/display_lock_cases.json. Its value is a promise of the results as JSON, by the cases' names.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => {
    for (let i = 0; i < count; ++i) await frame();
  };
  const byId = (id) => document.getElementById(id);
  const round = (value) => Math.round(value * 1000) / 1000 + 0;
  const rect = (id) => {
    const r = byId(id).getBoundingClientRect();
    return [r.x, r.y, r.width, r.height].map(round);
  };
  const at = (x, y) => {
    const e = document.elementFromPoint(x, y);
    return e && (e.id || e.localName);
  };
  // `o` hides what is in it, which is a box of 60 by 40 pixels, `i`, with more in it than shows.
  const box = (id, style = "", content = "", tag = "div") => `<${tag} id=${id} style="${style}">${content}</${tag}>`;
  const place = "position: absolute; left: 10px; top: 20px; width: 200px";
  const hides = "content-visibility: hidden";
  const large = box("l", "width: 100px; height: 90px");
  const inner = (style = "", content = large) =>
    box("i", `margin: 5px; width: 25%; height: 30px; border: 2px solid; padding: 3px; overflow: hidden; ${style}`,
      content);
  const outer = (content = inner(), style = "") => box("o", `${place}; ${hides}; ${style}`, content);
  const results = {};
  // Each case has a page of its own, whose hidden content has no layout yet.
  const cases = async (group, list) => {
    results[group] = {};
    for (const [name, [html, read]] of Object.entries(list)) {
      document.body.innerHTML = html;
      results[group][name] = await read();
      scrollTo(0, 0);
      document.body.innerHTML = "";
    }
  };

  await cases("reads", {
    rect: [outer(), () => rect("i")],
    client_rects: [outer(), () => byId("i").getClientRects().length],
    offsets: [outer(), () => ["Left", "Top", "Width", "Height"].map((name) => byId("i")[`offset${name}`])],
    offset_parent: [outer(), () => byId("i").offsetParent?.id],
    client: [outer(), () => ["Left", "Top", "Width", "Height"].map((name) => byId("i")[`client${name}`])],
    scroll_size: [outer(), () => [byId("i").scrollWidth, byId("i").scrollHeight]],
    scroll: [outer(), () => {
      byId("i").scrollTop = 20;
      byId("i").scrollBy(10, 5);
      return [byId("i").scrollLeft, byId("i").scrollTop];
    }],
    scroll_into_view: [
      `${box("a", "height: 3000px")}${box("o", hides, inner())}${box("b", "height: 3000px")}`,
      () => (byId("i").scrollIntoView(), scrollY),
    ],
    scroll_into_view_if_needed: [
      `${box("a", "height: 3000px")}${box("o", hides, inner())}${box("b", "height: 3000px")}`,
      () => {
        byId("i").scrollIntoViewIfNeeded();
        return rect("i")[1] >= 0 && rect("i")[1] < innerHeight;
      },
    ],
    computed_width: [outer(), () => getComputedStyle(byId("i")).width],
    computed_margin: [outer(inner("margin-left: 10%")), () => getComputedStyle(byId("i")).marginLeft],
    computed_absolute: [outer(box("i", "position: absolute; width: 50%")), () => getComputedStyle(byId("i")).width],
    computed_inline: [outer(box("i", "width: 50%", "", "span")), () => getComputedStyle(byId("i")).width],
    computed_without_box: [outer(inner("display: none")), () => getComputedStyle(byId("i")).width],
    computed_before: [
      `<style>#i::before { content: ""; display: block; width: 50% }</style>${outer()}`,
      () => getComputedStyle(byId("i"), "::before").width,
    ],
    computed_color: [outer(inner("color: rgb(1, 2, 3)")), () => getComputedStyle(byId("l")).color],
    without_box: [outer(inner("display: none")), () => rect("i")],
    in_display_none: [outer(inner(), "display: none"), () => rect("i")],
    visible: [outer(), () => [byId("i").checkVisibility(), byId("o").checkVisibility()]],
    range: [outer(), () => {
      const range = new Range();
      range.selectNodeContents(byId("i"));
      const r = range.getBoundingClientRect();
      return [r.x, r.y, r.width, r.height];
    }],
    range_around: [outer(inner("", `${large}x`)), () => {
      const range = new Range();
      range.selectNode(byId("o"));
      return range.getClientRects().length;
    }],
    range_across: [`${box("a", "", "a")}${outer(inner("", `${large}x`))}${box("b", "", "b")}`, () => {
      const range = new Range();
      range.setStart(byId("a").firstChild, 0);
      range.setEnd(byId("b").firstChild, 1);
      return range.getClientRects().length;
    }],
    container_query: [
      `<style>#c { container-type: inline-size; width: 100px } #i { width: 50px }
        @container (min-width: 80px) { #i { width: 33px } }</style>
        ${outer(box("c", "", box("i", "height: 10px")))}`,
      () => rect("i"),
    ],
    container_style: [
      `<style>#c { container-type: inline-size; width: 100px } #i { color: rgb(9, 9, 9) }
        @container (min-width: 80px) { #i { color: rgb(1, 2, 3) } }</style>
        ${outer(box("c", "", box("i", "height: 10px")))}`,
      () => {
        const heard = [getComputedStyle(byId("i")).color];
        byId("c").style.width = "50px";
        return [...heard, getComputedStyle(byId("i")).color];
      },
    ],
    slotted: [
      outer(box("i", "width: 50px; height: 30px")),
      () => {
        const root = byId("o").attachShadow({ mode: "open" });
        root.innerHTML = "<div style='height: 20px'></div><slot></slot>";
        return rect("i");
      },
    ],
    image: [outer("<img id=i width=40 height=30>"), () => [byId("i").width, byId("i").height, byId("i").x, byId("i").y]],
  });

  const svg = (content) =>
    outer(`<svg id=s width=100 height=100 style="display: block" fill=red stroke=red>${content}</svg>`);
  const rectangle = "<rect id=i x=10 y=20 width=30 height=40 />";
  const point = (x, y) => new DOMPoint(x, y);
  await cases("svg", {
    box: [svg(rectangle), () => {
      const { x, y, width, height } = byId("i").getBBox();
      return [x, y, width, height];
    }],
    rect: [svg(rectangle), () => rect("i")],
    matrices: [svg(rectangle), () => {
      const [ctm, screen] = [byId("i").getCTM(), byId("i").getScreenCTM()];
      return [ctm.e, ctm.f, screen.e, screen.f];
    }],
    length: [svg(rectangle), () => byId("i").getTotalLength()],
    point: [svg(rectangle), () => [byId("i").getPointAtLength(5).x, byId("i").getPointAtLength(5).y]],
    in_fill: [svg(rectangle), () => [byId("i").isPointInFill(point(20, 30)), byId("i").isPointInStroke(point(10, 30))]],
    text: [svg("<text id=i y=20>ab</text>"), () => [byId("i").getNumberOfChars(), byId("i").getComputedTextLength() > 0]],
  });

  // The element that hides is as if it had no content, but for how much of it there is to scroll once a script has
  // asked for something in there.
  const own = () => [...rect("o"), byId("o").scrollWidth, byId("o").scrollHeight];
  await cases("own", {
    size: [outer(), () => [own(), rect("i"), own()]],
    after_a_change_inside: [outer(), async () => {
      rect("i");
      byId("i").style.height = "300px";
      const heard = [own()];
      await frames(2);
      return [...heard, own()];
    }],
    after_a_change_beside: [`${outer()}${box("b", "height: 10px")}`, async () => {
      rect("i");
      byId("b").style.height = "20px";
      const heard = [own()];
      await frames(2);
      return [...heard, own()];
    }],
    intrinsic: [outer(inner(), "contain-intrinsic-size: 70px 80px"), () => [own(), rect("i"), own()]],
    scroller: [outer(large, "height: 50px; overflow: hidden"), () => [own(), rect("l"), own()]],
    scroller_shown_first: [
      outer(large, "height: 50px; overflow: hidden; content-visibility: visible"),
      () => {
        const heard = [own()];
        byId("o").style.contentVisibility = "hidden";
        return [...heard, own(), rect("l"), own()];
      },
    ],
    shown_first: [outer(large, "content-visibility: visible"), () => {
      const heard = [own()];
      byId("o").style.contentVisibility = "hidden";
      return [...heard, own(), rect("l"), own()];
    }],
    row: [
      `<div style="display: flex; width: 300px">${box("o", hides, inner("width: 50px"))}${box("b", "flex: 1")}</div>`,
      () => [rect("o"), rect("i"), rect("o"), rect("b")],
    ],
  });

  await cases("changes", {
    size: [outer(), () => {
      const heard = [rect("i")];
      byId("i").style.width = "80px";
      return [...heard, rect("i")];
    }],
    order: [outer(), () => {
      const heard = [byId("i").offsetTop];
      byId("i").insertAdjacentHTML("beforebegin", box("b", "height: 7px"));
      heard.push(byId("i").offsetTop, rect("b"));
      byId("b").remove();
      return [...heard, byId("i").offsetTop];
    }],
    around: [outer(), () => {
      const heard = [rect("i")];
      byId("o").style.left = "30px";
      heard.push(rect("i"));
      byId("o").style.width = "400px";
      return [...heard, rect("i")];
    }],
    removed: [outer(), () => {
      const [i, heard] = [byId("i"), [rect("i")]];
      i.remove();
      const { width } = i.getBoundingClientRect();
      heard.push(width);
      byId("o").append(i);
      return [...heard, rect("i")];
    }],
    moved_out: [outer(inner("width: 50px")), () => {
      const heard = [rect("i")];
      document.body.append(byId("i"));
      return [...heard, rect("i"), at(10, 10)];
    }],
    moved_in: [`${outer("")}${inner("position: absolute; left: 0; top: 0; width: 50px")}`, () => {
      const heard = [rect("i"), at(20, 20)];
      byId("o").append(byId("i"));
      return [...heard, rect("i"), at(20, 20)];
    }],
    hidden: [outer(inner(), "content-visibility: visible"), () => {
      const heard = [rect("i"), rect("o"), at(20, 40)];
      byId("o").style.contentVisibility = "hidden";
      return [...heard, rect("i"), rect("o"), at(20, 40)];
    }],
    shown: [outer(), async () => {
      const heard = [rect("i"), rect("o"), at(20, 40)];
      byId("o").style.contentVisibility = "";
      heard.push(rect("i"), rect("o"), at(20, 40));
      await frames(2);
      return [...heard, rect("i"), at(20, 40)];
    }],
    without_box: [outer(), () => {
      const heard = [rect("i")];
      byId("o").style.display = "none";
      heard.push(rect("i"));
      byId("o").style.display = "";
      return [...heard, rect("i")];
    }],
  });

  await cases("nested", {
    inner: [outer(box("p", `height: 50px; ${hides}`, inner())), () => [rect("i"), rect("p"), rect("i")]],
    outer_first: [outer(box("p", hides, inner())), () => [rect("p"), rect("i"), rect("p"), byId("p").scrollHeight]],
    beside: [
      outer(box("p", hides, inner()) + box("q", `${hides}; margin: 0`, box("j", "height: 9px"))),
      () => [byId("p").scrollHeight, rect("j"), byId("p").scrollHeight, byId("q").scrollHeight, rect("i")],
    ],
  });

  // What hides its content, by whether an element in it counts as visible.
  const kinds = {};
  for (const display of [
    "block", "inline", "inline-block", "contents", "flex", "grid", "inline-flex", "list-item", "table", "inline-table",
    "table-row", "table-cell", "table-caption", "flow-root", "ruby", "ruby-text", "math",
  ]) {
    const child = box("i", "display: block; width: 50px; height: 30px");
    kinds[display] = [box("o", `display: ${display}; ${hides}`, child), () => [byId("i").checkVisibility(), rect("i")[2]]];
  }
  await cases("kinds", {
    ...kinds,
    button: [`<button id=o style="${hides}"><b id=i>b</b></button>`, () => byId("i").checkVisibility()],
    fieldset: [`<fieldset id=o style="${hides}"><b id=i>b</b></fieldset>`, () => byId("i").checkVisibility()],
    svg: [`<svg id=o style="${hides}">${rectangle}</svg>`, () => [byId("i").checkVisibility(), rect("i")[2]]],
    svg_group: [
      `<svg><g id=o style="${hides}">${rectangle}</g></svg>`,
      () => [byId("i").checkVisibility(), rect("i")[2], byId("o").getBBox().width],
    ],
    until_found: [
      box("o", "", inner("width: 50px")),
      () => (byId("o").setAttribute("hidden", "until-found"), [byId("i").checkVisibility(), rect("i")[2], rect("o")[3]]),
    ],
  });

  // Nothing of it shows, also when a script has asked for its layout.
  await cases("shows", {
    point: [outer(inner(), "height: 100px"), () => [at(30, 40), rect("i"), at(30, 40), at(30, 100)]],
    points: [
      outer(inner(), "height: 100px"),
      () => (rect("i"), document.elementsFromPoint(30, 40).map((e) => e.id || e.localName)),
    ],
    positioned: [
      outer(inner("position: absolute; z-index: 1"), "height: 100px"),
      () => [rect("i"), at(30, 40)],
    ],
    visibility: [outer(), () => (rect("i"), byId("i").checkVisibility())],
    focus: [outer(inner()), () => {
      byId("i").tabIndex = 0;
      rect("i");
      byId("i").focus();
      return document.activeElement.localName;
    }],
    focus_lost: [outer(inner(), "content-visibility: visible"), async () => {
      byId("i").tabIndex = 0;
      byId("i").focus();
      const heard = [document.activeElement.id];
      byId("o").style.contentVisibility = "hidden";
      rect("i");
      heard.push(document.activeElement.id);
      await frames(2);
      return [...heard, document.activeElement.id];
    }],
    anchor: [
      outer(inner("anchor-name: --a")) + box("b", "position: absolute; left: anchor(--a right, 7px)"),
      () => [getComputedStyle(byId("b")).left, rect("i"), getComputedStyle(byId("b")).left],
    ],
    observers: [outer(), async () => {
      const heard = [];
      const resize = new ResizeObserver(() => heard.push("resize"));
      const intersection = new IntersectionObserver((entries) => {
        for (const { isIntersecting, boundingClientRect } of entries) heard.push([isIntersecting, boundingClientRect.width]);
      });
      resize.observe(byId("i"));
      intersection.observe(byId("i"));
      await frames(3);
      heard.push("read", rect("i"));
      await frames(3);
      rect("i");
      heard.push("show");
      byId("o").style.contentVisibility = "";
      await frames(3);
      resize.disconnect();
      intersection.disconnect();
      return heard;
    }],
    lazy_image: [outer("<img id=i loading=lazy width=40 height=30>"), async () => {
      const heard = [];
      byId("i").onerror = () => heard.push("asked for");
      byId("i").src = "/nothing.png";
      rect("i");
      await frames(5);
      rect("i");
      await new Promise((resolve) => setTimeout(resolve, 200));
      heard.push("shown");
      const failed = new Promise((resolve) => byId("i").addEventListener("error", resolve));
      byId("o").style.contentVisibility = "";
      await failed;
      return heard;
    }],
    popover: [
      `<div id=o style="${hides}; height: 100px"><div id=i popover style="inset: 0; margin: 0; border: 0; padding: 0;
        width: 50px; height: 30px"></div></div>`,
      async () => {
        byId("i").showPopover();
        const heard = [at(5, 5), rect("i"), at(5, 5)];
        await frames(2);
        return [...heard, at(5, 5), rect("i")];
      },
    ],
  });

  await cases("scrolling", {
    offset_inside: [outer(), async () => {
      byId("i").scrollTop = 20;
      await frames(2);
      byId("i").style.color = "red";
      await frames(2);
      return byId("i").scrollTop;
    }],
    offset_inside_once_shown: [outer(inner(), "content-visibility: visible"), async () => {
      byId("i").scrollTop = 20;
      byId("o").style.contentVisibility = "hidden";
      await frames(2);
      const heard = [byId("i").scrollTop];
      byId("o").style.contentVisibility = "";
      return [...heard, byId("i").scrollTop];
    }],
    offset_inside_at_once: [outer(inner(), "content-visibility: visible"), () => {
      const offset = () => [byId("i").scrollLeft, byId("i").scrollTop];
      byId("i").scrollTo(10, 20);
      byId("o").style.contentVisibility = "hidden";
      const heard = offset();
      byId("o").style.contentVisibility = "";
      return [heard, offset()];
    }],
    own_offset: [
      box("o", "width: 100px; height: 50px; overflow: hidden", large),
      async () => {
        const events = [];
        byId("o").onscroll = () => events.push(byId("o").scrollTop);
        byId("o").scrollTop = 30;
        await frames(2);
        byId("o").style.contentVisibility = "hidden";
        const heard = [byId("o").scrollTop, byId("o").scrollHeight];
        await frames(2);
        heard.push(byId("o").scrollTop);
        byId("o").style.contentVisibility = "";
        heard.push(byId("o").scrollTop);
        await frames(2);
        return [...heard, byId("o").scrollTop, events];
      },
    ],
    own_size_after_frames: [
      box("o", "width: 100px; height: 50px; overflow: hidden", large),
      async () => {
        await frames(2);
        byId("o").style.contentVisibility = "hidden";
        await frames(2);
        return [byId("o").scrollHeight, rect("l")[1], byId("o").scrollHeight];
      },
    ],
    own_size_with_an_offset: [
      box("o", "width: 100px; height: 50px; overflow: hidden", large),
      () => {
        byId("o").scrollTop = 30;
        byId("o").style.contentVisibility = "hidden";
        return [byId("o").scrollHeight, rect("l")[1], byId("o").scrollTop, byId("o").scrollHeight];
      },
    ],
    own_offset_with_a_read_inside: [
      box("o", "width: 100px; height: 50px; overflow: hidden", large),
      async () => {
        byId("o").scrollTop = 30;
        byId("o").style.contentVisibility = "hidden";
        await frames(2);
        const heard = [byId("o").scrollTop, rect("l")[1], byId("o").scrollTop, byId("o").scrollHeight];
        byId("o").scrollTop = 10;
        heard.push(byId("o").scrollTop);
        byId("o").style.contentVisibility = "";
        return [...heard, byId("o").scrollTop];
      },
    ],
  });

  // Whether something hides its content goes by the size of a container, which only a layout gives.
  const sized = (style, content = inner()) => `<style>
    #c { container-type: inline-size; width: 100px }
    @container (min-width: 50px) { #o { ${hides} } }
    ${style}</style>${box("c", "", box("o", "", content))}`;
  // An entry comes only once the image has, so what counts is when it was asked for: not before the read, but then.
  const asked = (name) => performance.getEntriesByType("resource").find((entry) => entry.name.endsWith(name));
  const asked_by_a_read = async (name) => {
    await frames(5);
    const [is_early, start, width] = [!!asked(name), performance.now(), rect("i")[2]];
    for (let i = 0; i < 100 && !asked(name); ++i) await new Promise((resolve) => setTimeout(resolve, 20));
    return [is_early, width, asked(name)?.startTime >= start];
  };
  await cases("late", {
    shown_by_its_container: [sized(""), () => {
      const heard = [rect("o")[3]];
      byId("c").style.width = "40px";
      const { x, y } = byId("i").getBoundingClientRect();
      return [...heard, at(x + 4, y + 4), byId("l").checkVisibility({ contentVisibilityAuto: true }), rect("o")[3]];
    }],
    image: [`<style>#i { background: url(/image-in-hidden.png) }</style>${outer()}`,
      () => asked_by_a_read("/image-in-hidden.png")],
    image_by_a_container: [sized("#i { background: url(/image-in-container.png) }"),
      () => asked_by_a_read("/image-in-container.png")],
  });

  // SVGSVGElement.getIntersectionList() lays nothing out that is hidden, but finds what a read has laid out before.
  const shapes = "<svg id=i width=50 height=50><rect id=r width=10 height=10 /></svg>";
  const hits = (within = document) => {
    const [svg, shape] = ["i", "r"].map((id) => within.getElementById(id));
    const all = svg.createSVGRect();
    all.width = all.height = 40;
    return [
      svg.getIntersectionList(all, null).length, svg.checkIntersection(shape, all), svg.checkEnclosure(shape, all),
    ];
  };
  await cases("svg_hits", {
    alone: [outer(shapes), () => hits()[0]],
    after_a_read: [outer(shapes), () => {
      const heard = [hits(), rect("r")[2], hits()];
      byId("o").style.color = "red";
      return [...heard, hits()];
    }],
    after_a_change_inside: [outer(shapes), () => {
      const heard = [rect("r")[2]];
      byId("r").setAttribute("x", 45);
      return [...heard, hits(), hits()];
    }],
    after_it_was_shown: [outer(shapes, "content-visibility: visible"), () => {
      const heard = [hits()];
      byId("o").style.contentVisibility = "hidden";
      return [...heard, hits()];
    }],
  });

  // A scroller that hides its own content goes to its start, and back once it shows that.
  const far = box("c", "width: 1000px; height: 1000px");
  const scroller = (tail = "") =>
    `${box("o", "width: 100px; height: 100px; scrollbar-width: none; overflow: auto", far)}${tail}`;
  const offset = () => [byId("o").scrollLeft, byId("o").scrollTop].map(round);
  const hide = (is_hidden) => { byId("o").style.contentVisibility = is_hidden ? "hidden" : ""; };
  const scrolled = (read) => [scroller(), () => (byId("o").scrollTo(200, 300), read(byId("o")))];
  const offsets_of = (...steps) => scrolled(async (o) => {
    const heard = [];
    for (const step of steps) {
      await step(o);
      heard.push(offset());
    }
    return heard;
  });
  await cases("own_offset", {
    hidden_and_shown: offsets_of(() => hide(true), () => hide(false)),
    at_once: scrolled(() => (hide(true), hide(false), offset())),
    in_the_next_frames: scrolled(async () => {
      for (const is_hidden of [true, false]) {
        hide(is_hidden);
        await frames(2);
      }
      return offset();
    }),
    scrolled_while_hidden: offsets_of((o) => (hide(true), o.scrollTo(20, 30)), () => hide(false)),
    with_less_in_it: offsets_of(() => hide(true), () => { byId("c").style.height = "250px"; hide(false); }),
    twice: offsets_of(
      () => hide(true), () => hide(false), (o) => o.scrollTo(10, 500), () => hide(true), () => hide(false)),
    twice_and_then_at_the_start: offsets_of(
      () => hide(true), () => hide(false), (o) => o.scrollTo(0, 0), () => hide(true), () => hide(false)),
    without_a_box_meanwhile: offsets_of(
      () => hide(true), (o) => { o.style.display = "none"; }, (o) => { o.style.display = ""; }, () => hide(false)),
    without_scrolling_meanwhile: offsets_of(
      () => hide(true), (o) => { o.style.overflow = "visible"; hide(false); }, (o) => { o.style.overflow = "auto"; }),
    moved_meanwhile: offsets_of(() => hide(true), (o) => o.parentNode.append(o), () => hide(false)),
    out_of_the_document_meanwhile: scrolled(async (o) => {
      hide(true);
      const heard = [offset()];
      o.remove();
      await frames(2);
      document.body.append(o);
      heard.push(offset());
      hide(false);
      return [...heard, offset()];
    }),
    in_another_document_meanwhile: [scroller("<iframe id=f></iframe>"), async () => {
      const o = byId("o");
      o.scrollTo(200, 300);
      hide(true);
      const heard = [offset()];
      byId("f").contentDocument.body.append(o);
      heard.push([o.scrollLeft, o.scrollTop]);
      await frames(2);
      o.style.contentVisibility = "";
      return [...heard, [o.scrollLeft, o.scrollTop].map(round)];
    }],
    by_its_attribute: offsets_of((o) => { o.hidden = "until-found"; }, (o) => { o.hidden = false; }),
    events: scrolled(async (o) => {
      await frames(4);
      await new Promise((resolve) => setTimeout(resolve, 0));
      const heard = [];
      for (const type of ["scroll", "scrollend"]) o.addEventListener(type, () => heard.push(type));
      for (const is_hidden of [true, false]) {
        hide(is_hidden);
        heard.push(is_hidden ? "hidden" : "shown");
        for (let i = 1; i <= 4; ++i) {
          await frame();
          heard.push(i);
        }
      }
      return heard;
    }),
  });

  // What a frame in there has for its viewport, by its window and by a box in it.
  const framed = (content) => `<iframe id=i style="border: 0; width: 100px; height: 40px" srcdoc="<!doctype html>
    <body style='margin: 0'>${content}"></iframe>`;
  const child = framed("<p id=p style='margin: 0; height: 5px'>");
  const loaded = async () => {
    await new Promise((resolve) => (byId("i").onload = resolve));
    const view = byId("i").contentWindow;
    return {
      sizes: () => [view.innerWidth, view.innerHeight],
      width: () => view.document.getElementById("p").getBoundingClientRect().width,
    };
  };
  await cases("frames", {
    new: [outer(child), async () => {
      const { sizes, width } = await loaded();
      return [sizes(), width(), sizes()];
    }],
    element_read_first: [outer(child), async () => {
      const { sizes } = await loaded();
      return [rect("i"), sizes()];
    }],
    element_read_before_a_change: [`${outer(child)}${box("b", "height: 10px")}`, async () => {
      const { sizes, width } = await loaded();
      const heard = [rect("i")];
      byId("b").style.height = "20px";
      return [...heard, width(), sizes()];
    }],
    was_shown: [outer(child, "content-visibility: visible"), async () => {
      const { sizes, width } = await loaded();
      const heard = [sizes()];
      byId("o").style.contentVisibility = "hidden";
      heard.push(sizes());
      await frames(2);
      heard.push(sizes());
      byId("i").style.width = "60px";
      heard.push(sizes());
      await frames(2);
      heard.push(sizes(), width(), sizes());
      byId("o").style.contentVisibility = "";
      await frames(2);
      return [...heard, sizes()];
    }],
    hides_itself: [child.replace("border: 0;", `border: 0; ${hides};`), async () => {
      const { sizes, width } = await loaded();
      return [sizes(), width(), sizes()];
    }],
    // The frame's document lays out what is in the element, then the page's does, and then the frame's is laid out again
    // without it.
    left_the_frame: [framed(`<div id=o style='${hides}'><p id=p style='width: 30px; height: 5px'>`), async () => {
      const { width } = await loaded();
      const within = byId("i").contentDocument;
      const heard = [width()];
      document.body.append(within.getElementById("o"));
      return [...heard, rect("p")[2], within.body.offsetHeight, byId("p").checkVisibility()];
    }],
    computed_width: [outer(child), async () => {
      await loaded();
      const view = byId("i").contentWindow;
      return view.getComputedStyle(view.document.getElementById("p")).width;
    }],
    hits: [outer(framed(shapes)), async () => {
      await loaded();
      return hits(byId("i").contentDocument);
    }],
    ...Object.fromEntries(Object.entries({
      hits_was_shown: [shapes, (within) => hits(within)],
      hits_in_a_dialog_was_shown: [`<dialog id=d>${shapes}</dialog>`, (within) => hits(within),
        (within) => within.getElementById("d").showModal()],
      computed_was_shown: ["<p id=p style='margin: 0; height: 5px'>", (within) => {
        const width = (id) => within.defaultView.getComputedStyle(within.getElementById(id)).width;
        const heard = [width("p")];
        byId("i").style.width = heard[0] === "100px" ? "60px" : "100px";
        within.getElementById("q")?.remove();
        within.body.insertAdjacentHTML("beforeend", "<div id=q></div>");
        return [...heard, width("q"), width("p")];
      }],
      point_was_shown: ["<p id=p style='margin: 0; height: 20px'>", (within) => within.elementFromPoint(5, 5)?.id],
      nested_was_shown: ["<iframe id=n style='border: 0; width: 50px; height: 20px'></iframe>", (within) => {
        const { style, contentWindow, contentDocument } = within.getElementById("n");
        const heard = [];
        for (const width of ["50px", "30px"]) {
          style.width = width;
          heard.push(contentWindow.innerWidth, contentWindow.getComputedStyle(contentDocument.body).width);
        }
        return heard;
      }],
      animation_was_shown: ["<style>@keyframes a { to { left: 9px } } p { animation: a 99s }</style><p id=p>",
        (within) => [within.getAnimations().length, within.getAnimations()[0] === within.first, within.heard.length],
        (within) => {
          within.heard = [];
          within.first = within.getAnimations()[0];
          within.addEventListener("animationcancel", (event) => within.heard.push(event.type));
        }],
      scroll_was_shown: [`<div id=p style='width: 50px; height: 20px; overflow: hidden'><div style='height: 200px'></div>
        </div><div style='height: 300px'></div>`, (within) => [
        within.defaultView.scrollY, within.getElementById("p").scrollTop, ...within.heard.splice(0)],
        async (within) => {
          within.heard = [];
          within.defaultView.scrollTo(0, 50);
          within.getElementById("p").scrollTop = 30;
          await frames(3);
          for (const type of ["scroll", "scrollend"]) {
            within.addEventListener(type, (event) => within.heard.push(event.target.id ?? "document", type), true);
          }
        }],
    }).map(([name, [content, read, prepare]]) => [name, [outer(framed(content), "content-visibility: visible"), async () => {
      await loaded();
      const within = byId("i").contentDocument;
      await prepare?.(within);
      const heard = [read(within)];
      for (const value of ["hidden", ""]) {
        byId("o").style.contentVisibility = value;
        await frames(3);
        heard.push(read(within));
      }
      return heard;
    }]])),
  });

  return JSON.stringify(results);
})()
