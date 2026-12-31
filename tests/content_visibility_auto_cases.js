// When an element skips its contents for `content-visibility: auto`, and the size that it remembers of them, in a Page
// that a Session opened at an empty page, which tests/test_page_content_visibility_auto.py runs and compares with what
// Chrome 157 gave for the same script on the same page, in tests/data/content_visibility_auto_cases.json. Its value is a
// promise of the results as JSON, by the cases' names. A state is `+` for content that is not skipped and `-` for content
// that is, once in the callback of each of the next frames. H is the height of the viewport.

(async () => {
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => { for (let i = 0; i < count; ++i) await frame(); };
  const byId = (id) => document.getElementById(id);
  const round = (value) => Math.round(value * 100) / 100 + 0;
  // FAR is far from the viewport in whole pixels of each display; an edge is a few pixels off, as H may be odd.
  const H = innerHeight, W = innerWidth, FAR = 6 * Math.ceil(5 * H / 6);
  const inside = (size) => Math.floor(size) - 3, outside = (size) => Math.ceil(size) + 3;
  const state = (id = "p") => (byId(id).checkVisibility({ contentVisibilityAuto: true }) ? "+" : "-");
  const states = async (count = 4, ...ids) => {
    const given = (ids.length ? ids : ["p"]).map(() => "");
    for (let i = 0; i < count; ++i) {
      await frame();
      given.forEach((_, j) => { given[j] += state(ids[j]); });
    }
    return given.length === 1 ? given[0] : given;
  };
  const height = (id = "o") => round(byId(id).getBoundingClientRect().height);
  // The images whose requests have ended.
  const image = (name) => box(name, `height: 5px; background: url(/${name}.png)`);
  const asked = () => performance.getEntriesByType("resource").map(({ name }) => name.match(/(\w+)\.png/)?.[1]).filter(Boolean);
  const top = (id = "p") => round(byId(id).getBoundingClientRect().top);
  const box = (id, style = "", content = "", tag = "div") => `<${tag} id=${id} style="${style}">${content}</${tag}>`;
  const space = (size) => `<div style="height: ${size}px"></div>`;
  const inner = box("p", "margin: 0; width: 50px; height: 40px", "t", "p");
  const auto = (style = "", content = inner) => box("o", `content-visibility: auto; ${style}`, content);
  // Styles what is there, so that it has a lock.
  const styled = () => document.body.offsetHeight;
  let heard = [];
  const listen = (event) => heard.push((event.target.id === "o" ? "" : `${event.target.id} `) + (event.skipped ? "skipped" : "shown"));
  document.addEventListener("contentvisibilityautostatechange", listen, true);
  const results = {};
  const cases = async (group, list) => {
    results[group] = {};
    for (const [name, [html, read]] of Object.entries(list)) {
      heard = [];
      document.body.innerHTML = html;
      results[group][name] = await read();
      getSelection().removeAllRanges();
      document.body.innerHTML = "";
      scrollTo(0, 0);
      await frames(2);
    }
  };

  // From here on each case starts in the callback of a frame.
  await frames(2);
  const seen = async () => { styled(); return [await states(), height()]; };
  await cases("places", {
    near: [auto(), seen],
    unread: [auto(), async () => [await states(), height()]],
    asked_twice: [auto(), () => [state(), state()]],
    far: [space(FAR) + auto(), seen],
    just_near: [space(inside(2.5 * H)) + auto(), seen],
    just_far: [space(outside(2.5 * H)) + auto(), seen],
    beside_just_near: [auto(`position: absolute; top: 0; left: ${inside(2.5 * W)}px; width: 50px`), seen],
    beside_just_far: [auto(`position: absolute; top: 0; left: ${outside(2.5 * W)}px; width: 50px`), seen],
    in_a_scroller: [box("s", "overflow: auto; height: 100px", space(inside(100 + 1.5 * H)) + auto()), seen],
    far_in_a_scroller: [box("s", "overflow: auto; height: 100px", space(outside(100 + 1.5 * H)) + auto()), seen],
    clipped: [box("s", "overflow: hidden; height: 0", auto()), seen],
    invisible: [box("s", "visibility: hidden", auto()), seen],
    sized: [space(FAR) + auto("height: 70px"), seen],
    inline: [box("o", "content-visibility: auto", inner, "span"), seen],
    inline_block: [space(FAR) + auto("display: inline-block"), seen],
    contents: [space(FAR) + auto("display: contents"), async () => { styled(); return states(); }],
    a_row: [`${space(FAR)}<table style="border-spacing: 0"><tr id=o style="content-visibility: auto"><td id=p style="padding: 0; height: 40px"></td></tr></table>`, seen],
  });

  await cases("scrolls", {
    away_and_back: [auto() + space(2 * FAR), async () => {
      styled();
      const given = [await states()];
      scrollTo(0, FAR);
      given.push(await states(6), scrollY - FAR, height());
      scrollTo(0, 0);
      given.push(await states(6), height());
      return [...given, heard];
    }],
    to_a_far_one: [space(FAR) + auto() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      scrollTo(0, FAR);
      return [await states(6), top(), heard];
    }],
    into_view: [space(FAR) + auto() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      byId("p").scrollIntoView();
      return [state(), top(), await states(6), heard];
    }],
    into_view_and_away: [space(FAR) + auto() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      byId("p").scrollIntoView();
      scrollTo(0, 0);
      return [state(), await states(6), heard];
    }],
    the_box_into_view: [space(FAR) + auto() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      byId("o").scrollIntoView();
      return [state(), await states(6)];
    }],
    a_fragment: [space(FAR) + auto() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      location.hash = "p";
      const given = [state(), await states(6), top()];
      history.replaceState(null, "", location.pathname);
      return given;
    }],
    // Its load event's listener changes a style before the frame that scrolls.
    a_fragment_of_a_new_document: ["", async () => {
      const page = `<!doctype html><body style="margin: 0">${space(FAR)}${auto()}${space(2 * FAR)}<script>
        addEventListener("load", () => { document.body.style.color = "red"; });</script>`;
      const element = document.createElement("iframe");
      element.style.cssText = `width: 100%; height: ${H}px; border: 0`;
      element.src = `${URL.createObjectURL(new Blob([page], { type: "text/html" }))}#p`;
      document.body.append(element);
      await new Promise((resolve) => (element.onload = resolve));
      await frames(4);
      const target = element.contentDocument.getElementById("p");
      return [round(target.getBoundingClientRect().top), target.checkVisibility({ contentVisibilityAuto: true })];
    }],
    a_scroller: [box("s", "overflow: auto; height: 100px", auto() + space(2 * FAR)), async () => {
      styled();
      const given = [await states()];
      byId("s").scrollTop = FAR;
      given.push(await states(6));
      return given;
    }],
    its_own_offset: [auto("overflow: auto; height: 30px") + space(2 * FAR), async () => {
      styled();
      await frames(3);
      byId("o").scrollTop = 8;
      await frames(1);
      scrollTo(0, FAR);
      await frames(5);
      const given = [byId("o").scrollTop];
      scrollTo(0, 0);
      await frames(5);
      return [...given, byId("o").scrollTop];
    }],
  });

  const far = (content = inner) => space(FAR) + auto("", content);
  const button = box("p", "", "", "button");
  const popovers = `<div id=o popover=manual style="content-visibility: auto; position: absolute; inset: auto; top: ${FAR}px">${inner}</div><div id=q popover=manual>u</div>`;
  const closesOther = async () => {
    byId("o").showPopover();
    byId("q").showPopover();
    styled();
    const given = [state(), await states()];
    byId("q").hidePopover();
    return [...given, await states(), byId("o").matches(":popover-open"), heard];
  };
  await cases("others", {
    focus: [far(button), async () => {
      styled();
      await frames(3);
      byId("p").focus({ preventScroll: true });
      const given = [document.activeElement.id, state(), await states()];
      byId("p").blur();
      return [...given, state(), await states(), heard];
    }],
    focused_before: [space(FAR) + box("o", "", button), async () => {
      byId("p").focus({ preventScroll: true });
      byId("o").style.contentVisibility = "auto";
      styled();
      return [state(), await states()];
    }],
    a_selection: [far(), async () => {
      styled();
      await frames(3);
      getSelection().selectAllChildren(byId("p"));
      const given = [state(), await states()];
      getSelection().removeAllRanges();
      return [...given, state(), await states(), heard];
    }],
    a_selection_across: [far() + box("q", "", "u"), async () => {
      styled();
      await frames(3);
      getSelection().setBaseAndExtent(document.body, 0, byId("q").firstChild, 1);
      return [state(), await states()];
    }],
    // A selection that loses some of its nodes in there and gains none loses it, though others are left.
    a_selection_that_shrinks: [far(box("p", "", "t", "p") + box("q", "", "u", "p") + box("r", "", "v", "p")), async () => {
      styled();
      await frames(3);
      const select = (from, to) => getSelection().setBaseAndExtent(byId(from).firstChild, 0, byId(to).firstChild, 1);
      const given = [];
      for (const [from, to] of [["p", "r"], ["p", "q"], ["p", "r"], ["q", "q"]]) {
        select(from, to);
        given.push(state(), await states());
      }
      return [...given, heard];
    }],
    a_selection_that_moves: [far(box("p", "", "t", "p") + box("q", "", "u", "p")), async () => {
      styled();
      await frames(3);
      getSelection().selectAllChildren(byId("p"));
      const given = [state()];
      getSelection().selectAllChildren(byId("q"));
      return [...given, state(), await states(), heard];
    }],
    a_dialog: [far(box("p", "", "t", "dialog")), async () => {
      styled();
      await frames(3);
      byId("p").showModal();
      const given = [state(), height("p") > 0, await states()];
      byId("p").close();
      byId("p").style.display = "block";
      given.push(await states(), document.activeElement.id);
      byId("p").blur();
      return [...given, state(), heard];
    }],
    a_popover: [far("<div id=p popover>t</div>"), async () => {
      styled();
      await frames(3);
      byId("p").showPopover();
      const given = [state(), height("p") > 0, await states()];
      byId("p").hidePopover();
      byId("p").style.display = "block";
      return [...given, await states(), heard];
    }],
    // One that is `auto` itself has its ::backdrop in the top layer too, which is in it and counts for its content, also
    // once another one has left the top layer.
    two_popovers: [popovers, closesOther],
    two_popovers_and_no_backdrop: [`<style>#o::backdrop { display: none }</style>${popovers}`, closesOther],
    // The other one goes at once, before the first has a style again.
    two_popovers_and_one_opens_again: [popovers, async () => {
      byId("o").showPopover();
      byId("q").showPopover();
      styled();
      const given = [await states()];
      byId("o").hidePopover();
      await frames(3);
      byId("o").showPopover();
      byId("q").remove();
      return [...given, await states(), heard];
    }],
  });

  const small = "overflow: hidden; width: 100px; height: 20px";
  await cases("reads", {
    rect: [far(), async () => { styled(); await frames(3); return [height("p"), height(), state()]; }],
    text: [far(), async () => { styled(); await frames(3); return [byId("o").innerText, byId("p").innerText, byId("p").textContent]; }],
    text_at_once: [auto(), async () => { const given = [document.body.innerText]; await frames(3); return [...given, document.body.innerText]; }],
    computed: [far(), async () => {
      styled();
      await frames(3);
      const { contentVisibility, contain, overflow } = getComputedStyle(byId("o"));
      return [getComputedStyle(byId("p")).height, contentVisibility, contain, overflow, getComputedStyle(byId("o")).height];
    }],
    zoom: [far(box("p", "zoom: 2", "t")), async () => {
      styled();
      const given = [byId("p").currentCSSZoom, state()];
      await frames(3);
      return [...given, byId("p").currentCSSZoom, state()];
    }],
    zoom_in_a_hidden_one: [box("o", "content-visibility: hidden", box("p", "zoom: 2", "t")), async () => {
      styled();
      return [byId("p").currentCSSZoom, state(), byId("o").currentCSSZoom];
    }],
    // What needs only styles and boxes leaves the contents out of the next layout. Chrome gives no size to the first read
    // of a geometry after that, so the second one counts here.
    overflow_after_zoom: [box("o", `content-visibility: hidden; ${small}`, box("p", "zoom: 1.5; width: 200px; height: 10px")), async () => {
      const width = () => byId("o").scrollWidth;
      const given = [width(), byId("p").currentCSSZoom, width()];
      height("p");
      return [...given, height("p"), width()];
    }],
    overflow_after_visibility: [space(FAR) + auto(small, box("p", "width: 300px; height: 10px")), async () => {
      const width = () => byId("o").scrollWidth;
      styled();
      await frames(3);
      const given = [width(), byId("p").checkVisibility(), width()];
      height("p");
      return [...given, height("p"), width(), state()];
    }],
    visibility: [far(), async () => {
      styled();
      await frames(3);
      return [{}, { contentVisibilityAuto: true }].map((options) => [byId("p").checkVisibility(options), byId("o").checkVisibility(options)]);
    }],
    a_point: [auto(), async () => {
      const at = () => document.elementFromPoint(20, byId("o").getBoundingClientRect().top + 10)?.id;
      const given = [at()];
      await frames(3);
      return [...given, at()];
    }],
    a_fixed_box: [space(50) + auto("", box("p", "position: fixed; top: 0; height: 10px; width: 10px")), async () => {
      styled();
      await frames(3);
      return top() - top("o");
    }],
    margins: [auto("", box("p", "margin: 20px 0; height: 10px")), async () => { styled(); await frames(3); return height(); }],
    an_overflow: [auto("height: 10px; width: 50px", box("p", "height: 40px")), async () => {
      styled();
      await frames(3);
      return document.elementFromPoint(20, byId("o").getBoundingClientRect().top + 20)?.id ?? "none";
    }],
  });

  const two = (style = "", content = inner) => box("a", `content-visibility: auto; ${style}`, auto("", content));
  await cases("nested", {
    near: [two(), async () => { styled(); return [await states(4, "o", "p"), heard]; }],
    far: [space(FAR) + two(), async () => { styled(); return [await states(4, "o", "p"), heard]; }],
    away_and_back: [two() + space(2 * FAR), async () => {
      styled();
      await frames(3);
      scrollTo(0, FAR);
      const given = [await states(6, "o", "p")];
      scrollTo(0, 0);
      given.push(await states(6, "o", "p"));
      return [...given, heard];
    }],
    in_a_hidden_one: [box("a", "content-visibility: hidden", auto()), async () => {
      styled();
      const given = [await states()];
      byId("a").style.contentVisibility = "visible";
      styled();
      return [...given, await states(), heard];
    }],
    // A question about what is in there opens the outer one alone.
    around_a_hidden_one: [space(FAR) + auto("", image("open") + box("h", "content-visibility: hidden", inner + image("shut"))), async () => {
      styled();
      await frames(3);
      const given = [asked(), byId("p").checkVisibility()];
      for (let i = 0; i < 100 && !asked().length; ++i) await frames(3);
      return [...given, asked()];
    }],
  });

  // What is placed by something in an element has it show its contents.
  const anchor = (name) => box(name, `anchor-name: --${name}; width: 50px; height: 40px`);
  const placed = (style) => box("x", `position: absolute; width: 10px; height: 10px; ${style}`);
  const away = async (...ids) => {
    styled();
    await frames(3);
    scrollTo(0, FAR);
    return states(6, ...ids);
  };
  const pair = box("a", "content-visibility: auto", anchor("q")) + auto("", anchor("p"));
  await cases("anchors", {
    without: [auto("", anchor("p")) + placed("top: 0") + space(2 * FAR), () => away()],
    taken_out: [auto("", anchor("p")) + placed("top: anchor(--p bottom)") + space(2 * FAR), async () => {
      const given = [await away()];
      byId("x").remove();
      return [...given, await states(6), heard];
    }],
    not_shown: [auto("", anchor("p")) + placed("top: anchor(--p bottom)") + space(2 * FAR), async () => {
      const given = [await away()];
      byId("x").style.display = "none";
      return [...given, await states(6), heard];
    }],
    by_nothing_more: [auto("", anchor("p")) + placed("top: anchor(--p bottom)") + space(2 * FAR), async () => {
      const given = [await away()];
      byId("x").style.top = "0";
      return [...given, await states(6), heard];
    }],
    by_two: [pair + placed("top: anchor(--p bottom); left: anchor(--q right)") + space(2 * FAR), async () => {
      const given = [await away("p", "q")];
      byId("x").style.left = "0";
      return [...given, await states(6, "p", "q")];
    }],
    by_another: [pair + placed("top: anchor(--p bottom)") + space(2 * FAR), async () => {
      styled();
      await frames(3);
      byId("x").style.top = "anchor(--q bottom)";
      return away("p", "q");
    }],
    in_the_same: [auto("", anchor("p") + placed("top: anchor(--p bottom)")) + space(2 * FAR), () => away()],
  });

  await cases("changes", {
    not_shown: [auto(), async () => {
      styled();
      await frames(3);
      byId("o").style.display = "none";
      await frames(2);
      byId("o").style.display = "";
      const given = [height()];
      await frames(3);
      return [...given, height(), heard];
    }],
    taken_out: [auto(), async () => {
      styled();
      await frames(3);
      const o = byId("o");
      o.remove();
      await frames(2);
      document.body.append(o);
      const given = [height()];
      await frames(3);
      return [...given, height(), heard];
    }],
    taken_out_before_it_heard: [auto(), async () => {
      styled();
      const o = byId("o");
      o.remove();
      await frames(2);
      document.body.append(o);
      await frames(3);
      return heard;
    }],
    visible_and_back: [auto(), async () => {
      styled();
      await frames(3);
      byId("o").style.contentVisibility = "visible";
      const given = [height()];
      byId("o").style.contentVisibility = "auto";
      given.push(height());
      await frames(3);
      return [...given, height(), heard];
    }],
    hidden_and_back: [auto(), async () => {
      styled();
      await frames(3);
      byId("o").style.contentVisibility = "hidden";
      await frames(2);
      const given = [height()];
      byId("o").style.contentVisibility = "auto";
      given.push(height(), await states());
      return [...given, height(), heard];
    }],
    not_shown_far: [space(FAR) + auto(), async () => {
      styled();
      await frames(3);
      byId("o").style.display = "none";
      await frames(2);
      byId("o").style.display = "";
      return [height(), await states(), height(), heard];
    }],
    not_shown_around: [box("a", "", auto()), async () => {
      styled();
      await frames(3);
      byId("a").style.display = "none";
      await frames(2);
      byId("a").style.display = "";
      return [height(), state(), await states()];
    }],
    // The notice of the first look stays, and counts after that of the second.
    auto_again_as_it_came_near: [`<div id=s style="height: ${FAR}px"></div>` + auto(), async () => {
      styled();
      await frames(3);
      const s = byId("s"), o = byId("o");
      const observer = new ResizeObserver(() => {
        if (s.offsetHeight) return;
        observer.disconnect();
        o.style.contentVisibility = "visible";
        styled();
        o.style.contentVisibility = "auto";
        s.style.height = `${FAR}px`;
      });
      observer.observe(s);
      await frames(2);
      s.style.height = 0;
      return [await states(6), heard];
    }],
    three: [["a", "b", "o"].map((id) => box(id, "content-visibility: auto", "t")).join("") + space(FAR) + box("c", "content-visibility: auto", "t"), async () => {
      styled();
      await frames(3);
      return heard;
    }],
    later_content: [auto("", ""), async () => {
      styled();
      await frames(3);
      byId("o").innerHTML = inner;
      return [height(), state()];
    }],
  });

  const sized = "contain-intrinsic-size: auto 100px";
  const hidden = async (style = "content-visibility: hidden") => { byId("o").style.cssText += `; ${style}`; return height(); };
  const shown = box("o", sized, inner);
  await cases("remembers", {
    never_shown: [space(FAR) + auto(sized), async () => { styled(); await frames(3); return height(); }],
    // `content-visibility: auto` alone remembers as well.
    without_a_word: [auto() + space(2 * FAR), async () => {
      styled();
      const given = [height()];
      await frames(3);
      scrollTo(0, FAR);
      await frames(5);
      given.push(height());
      byId("o").style.width = "90%";
      byId("p").style.height = "70px";
      given.push(height());
      byId("o").style.containIntrinsicSize = "30px";
      given.push(height());
      byId("o").remove();
      return given;
    }],
    away: [auto(sized) + space(2 * FAR), async () => {
      styled();
      const given = [height()];
      await frames(3);
      given.push(height());
      scrollTo(0, FAR);
      await frames(5);
      given.push(height());
      byId("p").style.height = "70px";
      scrollTo(0, 0);
      given.push(height());
      await frames(5);
      given.push(height());
      scrollTo(0, FAR);
      await frames(5);
      return [...given, height()];
    }],
    hidden_later: [shown, async () => { await frames(3); return hidden(); }],
    hidden_at_once: [shown, async () => { styled(); return hidden(); }],
    changed_at_once: [shown, async () => { await frames(3); byId("p").style.height = "70px"; styled(); return hidden(); }],
    out_and_back: [shown, async () => { await frames(3); const o = byId("o"); o.remove(); document.body.append(o); return hidden(); }],
    out_for_a_frame: [shown, async () => { await frames(3); const o = byId("o"); o.remove(); await frames(2); document.body.append(o); return hidden(); }],
    not_shown_for_a_frame: [shown, async () => {
      await frames(3);
      byId("o").style.display = "none";
      await frames(2);
      return hidden("display: block; content-visibility: hidden");
    }],
    without_auto_for_a_frame: [shown, async () => {
      await frames(3);
      byId("o").style.containIntrinsicSize = "100px";
      await frames(2);
      return hidden(`${sized}; content-visibility: hidden`);
    }],
    size_containment_alone: [shown, async () => { await frames(3); return hidden("contain: size"); }],
    width: [box("o", `${sized}; display: inline-block`, inner), async () => {
      await frames(3);
      await hidden();
      return [round(byId("o").getBoundingClientRect().width), height()];
    }],
    one_side: [box("o", "contain-intrinsic-height: auto 100px; contain-intrinsic-width: 30px; display: inline-block", inner), async () => {
      await frames(3);
      await hidden();
      return [round(byId("o").getBoundingClientRect().width), height()];
    }],
    vertical: [box("o", `${sized}; display: inline-block; writing-mode: vertical-rl`, inner), async () => {
      await frames(3);
      await hidden();
      return [round(byId("o").getBoundingClientRect().width), height()];
    }],
    a_padding: [box("o", `${sized}; padding: 5px`, inner), async () => { await frames(3); return hidden(); }],
    a_fraction: [box("o", sized, box("p", "margin: 0; height: 40.3px")), async () => { await frames(3); return hidden(); }],
    none: [box("o", "contain-intrinsic-size: auto none", inner), async () => { styled(); const given = [await hidden()]; await hidden("content-visibility: visible"); await frames(3); return [...given, await hidden()]; }],
    before_other_observers: [shown, async () => {
      const said = [];
      const observer = new ResizeObserver(async () => said.push(await hidden(), await hidden("content-visibility: visible")));
      observer.observe(byId("o"));
      await frames(2);
      observer.disconnect();
      return said;
    }],
  });

  const framed = (style, content) => `<iframe id=f style="border: 0; height: 150px; ${style}" srcdoc="${`<!doctype html><body style='margin: 0'>${content}`.replaceAll('"', "&quot;")}"></iframe>`;
  const in_frame = async (loads = true) => {
    if (loads) await new Promise((resolve) => (byId("f").onload = resolve));
    await frames(4);
    const doc = byId("f").contentDocument;
    return doc.getElementById("p").checkVisibility({ contentVisibilityAuto: true }) ? "+" : "-";
  };
  await cases("frames", {
    near: [framed("", auto()), in_frame],
    just_near: [framed("", space(inside(150 + 1.5 * H)) + auto()), in_frame],
    just_far: [framed("", space(outside(150 + 1.5 * H)) + auto()), in_frame],
    in_a_far_frame: [space(FAR) + framed("", auto()), in_frame],
    in_a_frame_just_below: [space(H + 10) + framed("", auto()), in_frame],
    // Before that nothing in the frame's document has said `auto`.
    by_a_keyframe: [framed("", `<style>@keyframes k { 0%, 100% { opacity: 1 } }</style>${space(outside(150 + 1.5 * H))}${box("o", "animation: k 100s", inner)}`), async () => {
      const given = [await in_frame()];
      byId("f").contentDocument.styleSheets[0].cssRules[0].cssRules[0].style.contentVisibility = "auto";
      return [...given, await in_frame(false)];
    }],
    by_an_effect_from_outside: [framed("", space(outside(150 + 1.5 * H)) + box("o", "", inner)), async () => {
      const given = [await in_frame()];
      const effect = new KeyframeEffect(null, { contentVisibility: ["auto", "auto"] }, 1e5);
      const animation = new Animation(effect);
      animation.play();
      effect.target = byId("f").contentDocument.getElementById("o");
      given.push(await in_frame(false));
      animation.cancel();
      return given;
    }],
  });

  const event = new ContentVisibilityAutoStateChangeEvent("x", { skipped: true, bubbles: true });
  results.event = {
    made: [event.skipped, event.bubbles, new ContentVisibilityAutoStateChangeEvent("x").skipped, Object.prototype.toString.call(event)],
    heard: await new Promise((resolve) => {
      document.body.innerHTML = auto();
      byId("o").oncontentvisibilityautostatechange = (e) => resolve([e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed, e.skipped]);
    }),
  };
  document.body.innerHTML = "";
  return JSON.stringify(results);
})()
