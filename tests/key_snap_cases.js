// Where a key's scroll ends in a scroller with `scroll-snap-type`: key_case_harness.js says what a case is. After each
// key a case waits until nothing has moved for 20 frames, and notes where the viewport and the scroller are. Chrome for
// Testing 157 played them on a Mac. A page of a scroller as small as these is the same there as on Windows.
keyCases.add((() => {
  "use strict";
  const { find, note, nameOf } = keyCases;
  const read = () => [scrollX, scrollY, ...(find("s") ? [find("s").scrollLeft, find("s").scrollTop] : [])].join();
  const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const still = async () => {
    for (let same = 0, last = read(); same < 20; last = read()) {
      await frame();
      same = read() === last ? same + 1 : 0;
    }
  };
  const one = (html, keys, more = {}) => ({
    html, focus: "s", skip: ["keydown", "keypress", "keyup", "focus", "blur"], keys,
    still: async () => {
      await still();
      note(read());
    },
    ...more,
  });
  // A box of 200px by 200px in a document that is larger than the window, with an area at each of `places`, each
  // [left, top, width, height, style].
  const scroller = (type, places, more = "") =>
    `<div id="s" tabindex="0" style="position: relative; width: 200px; height: 200px; overflow: auto;` +
    ` scrollbar-width: none; scroll-snap-type: ${type}; ${more}">` +
    `<div style="width: 2000px; height: 2000px"></div>` +
    places.map(([left, top, width, height, style = "scroll-snap-align: start"], i) =>
      `<div id="a${i}" style="position: absolute; left: ${left}px; top: ${top}px; width: ${width}px;` +
      ` height: ${height}px; ${style}"></div>`).join("") +
    `</div><div style="width: 3000px; height: 5000px"></div>`;
  const column = (tops, style) => tops.map((top) => [0, top, 100, 50, style]);
  const row = (lefts, style) => lefts.map((left) => [left, 0, 50, 100, style]);
  const STOP = "scroll-snap-align: start; scroll-snap-stop: always";
  const from = (left, top) => ({ last: () => find("s").scrollTo({ left, top, behavior: "instant" }) });
  // The events that come to the scroller or to the document, with the areas that a snap event names.
  for (const type of ["scrollsnapchanging", "scrollsnapchange", "scrollend"]) {
    document.addEventListener(type, (event) => {
      const areas = [event.snapTargetBlock, event.snapTargetInline].filter((area) => area !== undefined).map(nameOf);
      note(`${type}:${nameOf(event.target)}${areas.length ? `(${areas})` : ""}`);
    }, { capture: true });
  }
  const seesKeys = { skip: ["keypress", "focus", "blur"] };
  const viewport = (type, tops) =>
    `<style>html { scroll-snap-type: ${type} } body { position: relative }</style>` +
    `<div style="width: 3000px; height: 9000px"></div>` + tops.map((top) =>
      `<div style="position: absolute; left: 0; top: ${top}px; width: 100px; height: 50px; scroll-snap-align: start">` +
      `</div>`).join("");
  const onViewport = (html, keys, more = {}) => one(html, keys, { focus: undefined, ...more });
  return {
    "an arrow goes to the next area": one(scroller("y mandatory", column([0, 150, 300, 600])),
      ["ArrowDown", "ArrowDown", "ArrowDown", "ArrowUp"]),
    "an arrow along the other axis goes 40px": one(scroller("y mandatory", column([0, 150])),
      ["ArrowRight", "ArrowLeft"]),
    "the arrows of a row": one(scroller("x mandatory", row([0, 150, 300])), ["ArrowRight", "ArrowRight", "ArrowLeft"]),
    "the arrows of a row from right to left": one(
      scroller("x mandatory", row([150, 0, -150]), "direction: rtl"), ["ArrowLeft", "ArrowLeft", "ArrowRight"]),
    "an arrow at the last area keeps the document": one(scroller("y mandatory", column([0, 150])),
      ["ArrowDown", "ArrowDown"]),
    "an arrow at the last area of proximity": one(scroller("y proximity", column([0, 50])),
      ["ArrowDown", "ArrowDown"]),
    "an arrow with an area out of proximity": one(scroller("y proximity", column([0, 700])),
      ["ArrowDown", "ArrowDown"]),
    "an arrow in a scroller without areas": one(scroller("y mandatory", []), ["ArrowDown"]),
    "an arrow where an area covers the scrollport": one(
      scroller("both mandatory", [[0, 0, 100, 800], [0, 900, 50, 50]]), ["ArrowDown", "ArrowDown"]),
    "an arrow where an area comes before 40px": one(
      scroller("both mandatory", [[0, 0, 100, 800], [0, 20, 50, 50, STOP]]), ["ArrowDown", "ArrowDown"]),
    "an arrow from between two areas": one(scroller("y proximity", column([0, 300])), ["ArrowDown", "ArrowUp"],
      from(0, 150)),
    "centers and ends": one(
      scroller("y mandatory", [
        ...column([200, 400], "scroll-snap-align: center"), ...column([700], "scroll-snap-align: end"),
      ]),
      ["ArrowDown", "ArrowDown", "ArrowDown", "Home"]),
    "a page goes to the area nearest to its end": one(scroller("y mandatory", column([0, 100, 150, 190, 210, 400])),
      ["PageDown", "PageDown", "PageUp", "PageUp"]),
    "Space goes as a page does": one(scroller("y mandatory", column([0, 100, 150, 190, 210, 400])),
      ["Space", "Space", "Shift+Space"]),
    "a page goes no further than itself": one(scroller("y mandatory", column([0, 85, 201])),
      ["PageDown", "PageDown"]),
    "a page goes further than 40% of itself": one(scroller("y mandatory", column([0, 79, 220])),
      ["PageDown", "PageUp"]),
    "a page without an area at 40% to 100% of it": one(scroller("y mandatory", column([0, 79, 400])),
      ["PageDown", "PageDown", "PageUp"]),
    "a page without an area on it": one(scroller("y mandatory", column([0, 500, 1200])),
      ["PageDown", "PageDown", "PageUp"]),
    "a page of proximity": one(scroller("y proximity", column([0, 150, 1000])),
      ["PageDown", "PageDown", "PageUp"]),
    "a page in an area that is larger": one(scroller("y mandatory", [[0, 0, 100, 900], [0, 900, 100, 300]]),
      ["PageDown", "PageDown", "PageDown", "PageDown", "PageDown", "PageDown"]),
    "a page with an area to stop at": one(
      scroller("y mandatory", [...column([0, 60], STOP), ...column([170])]), ["PageDown", "PageDown"]),
    "a page within the scroll padding": one(
      scroller("y mandatory", column([0, 90, 150, 200, 260, 420]), "scroll-padding: 50px 0"), ["PageDown", "PageDown"]),
    "a page of a row": one(scroller("block mandatory", row([0, 100, 190, 350]), "writing-mode: vertical-lr"),
      ["Space", "Space", "Shift+Space", "PageDown"]),
    "the ends of a scroller": one(scroller("y mandatory", column([50, 300, 1500])), ["End", "Home", "End"]),
    "the ends of a scroller of proximity": one(scroller("y proximity", column([40, 300, 1500, 1750])), ["End", "Home"]),
    "the ends along the other axis": one(scroller("x mandatory", row([0, 300])), ["End", "Home"], from(300, 0)),
    "both axes": one(
      scroller("both mandatory", [[0, 0, 50, 50], [300, 0, 50, 50], [0, 300, 50, 50], [300, 300, 50, 50]]),
      ["ArrowDown", "ArrowRight", "ArrowUp", "End"]),
    "a hidden scroller": one(scroller("y mandatory", column([0, 150]), "overflow: hidden"), ["ArrowDown", "PageUp"]),
    "a clipped scroller": one(scroller("y mandatory", column([0, 150]), "overflow: clip"), ["ArrowDown"]),
    "the events of a snap": one(scroller("y mandatory", column([0, 150, 300])), ["down:ArrowDown", "up:ArrowDown"],
      seesKeys),
    "the events of a key that does not snap": one(scroller("y proximity", column([0, 700])),
      ["down:ArrowDown", "up:ArrowDown"], seesKeys),
    "the events at the last area": one(scroller("y mandatory", column([0, 150])), ["down:ArrowUp", "up:ArrowUp"],
      seesKeys),
    "a script at the event of a snap": one(scroller("y mandatory", column([0, 150, 300])), ["ArrowDown", "ArrowDown"], {
      setup: () => {
        find("s").addEventListener("scrollsnapchange", (event) => {
          if (event.snapTargetBlock === find("a1")) find("s").scrollBy(0, 100);
        });
      },
    }),
    "a snap is smooth without a scroll-behavior": one(
      scroller("y mandatory", column([0, 150]), "scroll-behavior: auto"), ["ArrowDown"], {
        setup: () => {
          let frames = 0;
          find("s").addEventListener("scroll", () => {
            if (++frames === 2) note("in steps");
          });
        },
      }),
    // The first key is under way as the second one comes.
    "a key while a snap runs": one(scroller("x mandatory", row([0, 600])), ["ArrowRight", "ArrowRight"], {
      still: async () => {
        if (find("s").scrollLeft === 0) {
          while (find("s").scrollLeft === 0) await frame();
          note(find("s").scrollLeft < 600 ? "under way" : "there");
          return;
        }
        await still();
        note(read());
      },
    }),
    // The layout changes as soon as the key has moved the scroller, which goes on and does not snap back.
    "a layout while an arrow scrolls": one(scroller("y proximity", column([0, 700])), ["ArrowDown", "ArrowDown"], {
      setup: () => {
        find("s").addEventListener("scroll", () => { find("a1").style.top = "710px"; }, { once: true });
      },
    }),
    "the area moves while an arrow scrolls": one(
      scroller("y proximity", column([0, 700])), ["ArrowDown", "ArrowDown"], {
        setup: () => {
          find("s").addEventListener("scroll", () => { find("a0").style.top = "10px"; }, { once: true });
        },
      }),
    "a layout while an arrow scrolls the viewport": onViewport(viewport("y proximity", [0, 8000]),
      ["ArrowDown", "ArrowDown"], {
        setup: () => {
          addEventListener("scroll", () => { document.body.lastElementChild.style.top = "8010px"; }, { once: true });
        },
      }),
    "an arrow in the viewport": onViewport(viewport("y mandatory", [0, 250, 900]),
      ["ArrowDown", "ArrowDown", "ArrowUp", "Home"]),
    "an arrow in the viewport of proximity": onViewport(viewport("y proximity", [0, 100, 8000]),
      ["ArrowDown", "ArrowDown", "ArrowUp"]),
    "a page in the viewport": onViewport(viewport("y mandatory", [0, 5000]), ["PageDown", "PageDown", "PageUp"]),
    "the ends of the viewport": onViewport(viewport("y mandatory", [70, 3000, 5000]), ["End", "Home"]),
    "the events of the viewport": onViewport(viewport("y mandatory", [0, 250, 900]), ["down:ArrowDown", "up:ArrowDown"],
      seesKeys),
    // The second key comes before the snap of the first one has reached the same area, and ends it on its way.
    "a key while the viewport snaps": onViewport(viewport("y mandatory", [0, 5000]), ["ArrowDown", "ArrowDown"], {
      still: async () => {
        if (scrollY === 8) {
          while (scrollY === 8) await frame();
          note(scrollY < 5008 ? "under way" : "there");
          return;
        }
        await still();
        note(scrollY < 5008 ? "stopped" : "there");
      },
    }),
    // A scroller starts at its initial target until something scrolls it.
    "a key scrolls a scroller from its initial target": one(
      scroller("none", [[0, 300, 50, 50, "scroll-initial-target: nearest"]]), ["ArrowDown", "Shift"], {
        last: () => {
          find("s").firstChild.addEventListener("grow", (event) => { event.target.style.height = "2500px"; });
          find("s").addEventListener("keydown", (event) => {
            if (event.key === "Shift") find("s").firstChild.dispatchEvent(new Event("grow"));
          });
        },
      }),
  };
})());
