// The CSS Custom Highlight API's Highlight and CSS.highlights, which tests/test_page_highlights.py runs in the Page
// program and compares with what Chrome 157 gave for the same script on the same markup, in
// tests/data/highlight_cases.json: a Highlight's ranges, priority and type, the registry's names, their errors, and
// iterators that see the changes made while they run. Each case starts with an empty CSS.highlights and builds its
// ranges in #work. Its value is the record as JSON, each case's value or error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value);
    }
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const work = document.getElementById("work");
  const fresh = () => {
    CSS.highlights.clear();
    work.textContent = "";
  };
  const run = (name, f) => {
    fresh();
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const attempt = (f) => {
    try {
      const result = f();
      return result === undefined ? "ok" : show(result);
    } catch (e) {
      return `${e.name}: ${e.message}`;
    }
  };
  // Ranges over the Text nodes of #work, each named by its data, which a case lists by name.
  const ranges = (...names) => {
    work.textContent = "";
    const made = {};
    for (const name of names) {
      const text = document.createTextNode(name);
      work.append(text);
      const r = new Range();
      r.selectNodeContents(text);
      made[name] = r;
    }
    return made;
  };
  // The name of a range that `made` holds, or what it is.
  const nameIn = (made) => (r) => Object.keys(made).find((name) => made[name] === r) ?? show(r);
  const listOf = (made, items) => items.map(nameIn(made)).join(",");

  run("CSS.highlights: one registry", () =>
    [
      CSS.highlights === CSS.highlights,
      CSS.highlights instanceof HighlightRegistry,
      Object.prototype.toString.call(CSS.highlights),
      CSS.highlights.size,
    ].join("|"),
  );
  run("CSS: the namespace and its highlights", () => {
    const d = Object.getOwnPropertyDescriptor(CSS, "highlights");
    return [
      Object.prototype.toString.call(CSS),
      typeof d.get,
      d.set,
      d.enumerable,
      d.configurable,
      d.get.name,
      attempt(() => d.get.call(undefined) === CSS.highlights),
      attempt(() => d.get.call({}) === CSS.highlights),
    ].join("|");
  });
  run("HighlightRegistry: no constructor", () =>
    [attempt(() => new HighlightRegistry()), attempt(() => HighlightRegistry())].join("|"),
  );
  run("Highlight: the constructor", () => {
    const m = ranges("a", "b", "c");
    const empty = new Highlight();
    const h = new Highlight(m.b, m.a, m.b, m.c, m.a);
    return [empty.size, h.size, listOf(m, [...h]), h.priority, h.type].join("|");
  });
  run("Highlight: a StaticRange", () => {
    const m = ranges("a");
    const s = new StaticRange({ startContainer: work, startOffset: 0, endContainer: work, endOffset: 1 });
    const h = new Highlight(s, m.a);
    return [h.size, h.has(s), h.has(m.a), [...h][0] === s].join("|");
  });
  run("Highlight: errors", () => {
    const m = ranges("a");
    return [
      attempt(() => new Highlight(m.a, {})),
      attempt(() => new Highlight(null)),
      attempt(() => Highlight(m.a)),
      attempt(() => new Highlight(m.a).add({})),
      attempt(() => new Highlight(m.a).add()),
      attempt(() => new Highlight(m.a).has("a")),
      attempt(() => new Highlight(m.a).delete(work)),
      attempt(() => Highlight.prototype.add.call({}, m.a)),
      attempt(() => Object.getOwnPropertyDescriptor(Highlight.prototype, "size").get.call(CSS.highlights)),
    ].join("|");
  });
  run("Highlight: add, has, delete and clear", () => {
    const m = ranges("a", "b", "c");
    const h = new Highlight();
    const log = [];
    log.push(h.add(m.a) === h, h.add(m.b) === h, h.add(m.a) === h, h.size, listOf(m, [...h]));
    log.push(h.has(m.a), h.has(m.c), h.delete(m.a), h.delete(m.a), h.size, listOf(m, [...h]));
    log.push(h.add(m.a) === h, listOf(m, [...h]), h.clear(), h.size, h.has(m.b));
    return log.join("|");
  });
  run("Highlight: priority", () => {
    const h = new Highlight();
    const seen = [h.priority];
    for (const value of [5, -3, "7", 2 ** 32 + 3, 1.9, -1.9, NaN, Infinity, 2 ** 31, null, true]) {
      h.priority = value;
      seen.push(h.priority);
    }
    return seen.join(",");
  });
  run("Highlight: type", () => {
    const h = new Highlight();
    const seen = [h.type];
    for (const value of ["spelling-error", "bogus", "grammar-error", "Highlight", "", "highlight"]) {
      h.type = value;
      seen.push(h.type);
    }
    return seen.join(",");
  });
  run("Highlight: its iterators", () => {
    const m = ranges("a", "b");
    const h = new Highlight(m.a, m.b);
    const forEach = [];
    h.forEach(function (value, key, set) {
      forEach.push(`${nameIn(m)(value)}=${nameIn(m)(key)}:${set === h}:${this}`);
    }, "self");
    return [
      listOf(m, [...h.values()]),
      listOf(m, [...h.keys()]),
      [...h.entries()].map((pair) => listOf(m, pair)).join(";"),
      forEach.join(";"),
      Highlight.prototype[Symbol.iterator] === Highlight.prototype.values,
      Highlight.prototype.keys === Highlight.prototype.values,
      Object.prototype.toString.call(h.values()),
      Object.getPrototypeOf(Object.getPrototypeOf(h.values())) ===
        Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]())),
    ].join("|");
  });
  run("Highlight: an iterator sees additions and deletions", () => {
    const m = ranges("a", "b", "c", "d", "e");
    const h = new Highlight(m.a, m.b, m.c);
    const it = h.values();
    const log = [nameIn(m)(it.next().value)];
    h.delete(m.a);
    log.push(nameIn(m)(it.next().value));
    h.add(m.d);
    h.delete(m.c);
    log.push(nameIn(m)(it.next().value));
    h.add(m.a);
    log.push(nameIn(m)(it.next().value));
    const last = it.next();
    log.push(last.done, last.value);
    h.add(m.e);
    log.push(it.next().done);
    return log.join(",");
  });
  run("Highlight: an iterator after a deletion before the range it gave last", () => {
    const m = ranges("a", "b", "c", "d");
    const h = new Highlight(m.a, m.b, m.c, m.d);
    const it = h.values();
    const log = [nameIn(m)(it.next().value), nameIn(m)(it.next().value)];
    h.delete(m.a);
    log.push(nameIn(m)(it.next().value));
    h.delete(m.b);
    h.delete(m.c);
    log.push(nameIn(m)(it.next().value), it.next().done);
    return log.join(",");
  });
  run("Highlight: clear() while it iterates", () => {
    const m = ranges("a", "b", "c");
    const h = new Highlight(m.a, m.b);
    const it = h.entries();
    const log = [listOf(m, it.next().value)];
    h.clear();
    h.add(m.c);
    log.push(listOf(m, it.next().value), it.next().done);
    return log.join(",");
  });
  run("Highlight: forEach() sees changes", () => {
    const m = ranges("a", "b", "c");
    const h = new Highlight(m.a, m.b);
    const seen = [];
    h.forEach((value) => {
      seen.push(nameIn(m)(value));
      if (value === m.a) {
        h.delete(m.b);
        h.add(m.c);
      }
    });
    return seen.join(",");
  });
  run("Highlight: a range the document loses stays", () => {
    const m = ranges("a", "b");
    const h = new Highlight(m.a);
    CSS.highlights.set("kept", h);
    work.textContent = "";
    return [h.has(m.a), h.size, m.a.collapsed, m.a.startContainer === work].join("|");
  });
  run("Highlight: an input's OpaqueRange", () => {
    work.innerHTML = '<input value="Hello">';
    const range = work.firstChild.createValueRange(0, 5);
    const h = new Highlight(range);
    CSS.highlights.set("value", h);
    const log = [h.has(range), h.size, CSS.highlights.get("value") === h];
    work.firstChild.remove();
    log.push(h.has(range), range.collapsed, range.startOffset, range.endOffset, h.delete(range), h.size);
    return log.join("|");
  });
  run("HighlightRegistry: set, get, has, delete and clear", () => {
    const r = CSS.highlights;
    const one = new Highlight();
    const two = new Highlight();
    const log = [r.set("one", one) === r, r.set("two", two) === r, r.size, r.get("one") === one];
    log.push(r.get("three"), r.has("two"), r.has("three"), r.delete("one"), r.delete("one"), r.size);
    log.push([...r.keys()].join(","), r.clear(), r.size, r.get("two"));
    return log.join("|");
  });
  run("HighlightRegistry: a name set again keeps its place", () => {
    const r = CSS.highlights;
    const first = new Highlight();
    const second = new Highlight();
    r.set("a", first);
    r.set("b", first);
    r.set("c", second);
    r.set("a", second);
    return [[...r.keys()].join(","), r.get("a") === second, r.get("b") === first, r.size].join("|");
  });
  run("HighlightRegistry: names", () => {
    const r = CSS.highlights;
    const h = new Highlight();
    r.set("", h);
    r.set(5, h);
    r.set("名", h);
    r.set("a b", h);
    r.set({ toString: () => "obj" }, h);
    return [[...r.keys()].join(","), r.has("5"), r.get(5) === h, r.has(""), r.delete(5)].join("|");
  });
  run("HighlightRegistry: errors", () => {
    const r = CSS.highlights;
    return [
      attempt(() => r.set("x", {})),
      attempt(() => r.set("x")),
      attempt(() => r.set("x", null)),
      attempt(() => r.set()),
      attempt(() => r.get()),
      attempt(() => r.has()),
      attempt(() => r.delete()),
      attempt(() => HighlightRegistry.prototype.set.call(new Highlight(), "x", new Highlight())),
      attempt(() => r.set({ toString() { throw new Error("name"); } }, new Highlight())),
      r.size,
    ].join("|");
  });
  run("HighlightRegistry: its iterators", () => {
    const r = CSS.highlights;
    const a = new Highlight();
    const b = new Highlight();
    r.set("a", a);
    r.set("b", b);
    const forEach = [];
    r.forEach(function (value, key, map) {
      forEach.push(`${key}:${value === (key === "a" ? a : b)}:${map === r}:${this}`);
    }, "self");
    return [
      [...r.keys()].join(","),
      [...r.values()].map((v) => (v === a ? "a" : "b")).join(","),
      [...r].map(([k, v]) => `${k}=${v === a ? "a" : "b"}`).join(","),
      forEach.join(";"),
      HighlightRegistry.prototype[Symbol.iterator] === HighlightRegistry.prototype.entries,
      Object.prototype.toString.call(r.entries()),
    ].join("|");
  });
  run("HighlightRegistry: an iterator sees additions and deletions", () => {
    const r = CSS.highlights;
    const h = new Highlight();
    r.set("a", h);
    r.set("b", h);
    r.set("c", h);
    const it = r.keys();
    const log = [it.next().value];
    r.delete("a");
    log.push(it.next().value);
    r.set("d", h);
    r.delete("c");
    log.push(it.next().value);
    r.set("b", new Highlight());
    log.push(it.next().done);
    r.set("e", h);
    log.push(it.next().done, [...r.keys()].join(","));
    return log.join(",");
  });
  run("HighlightRegistry: an iterator after a deletion before the name it gave last", () => {
    const r = CSS.highlights;
    const h = new Highlight();
    for (const name of ["a", "b", "c", "d"]) r.set(name, h);
    const it = r.keys();
    const log = [it.next().value, it.next().value];
    r.delete("a");
    log.push(it.next().value);
    r.delete("b");
    r.delete("c");
    log.push(it.next().value, it.next().done);
    return log.join(",");
  });
  run("HighlightRegistry: clear() while it iterates", () => {
    const r = CSS.highlights;
    const h = new Highlight();
    r.set("a", h);
    r.set("b", h);
    const it = r.entries();
    const log = [it.next().value[0]];
    r.clear();
    r.set("c", h);
    const next = it.next();
    log.push(next.value[0], next.value[1] === h, it.next().done);
    return log.join(",");
  });
  run("HighlightRegistry: highlightsFromPoint", () =>
    [typeof CSS.highlights.highlightsFromPoint, CSS.highlights.highlightsFromPoint.length].join("|"),
  );
  run("CSS.highlights: a frame's own", () => {
    const frame = document.createElement("iframe");
    work.append(frame);
    const other = frame.contentWindow.CSS.highlights;
    const log = [other === CSS.highlights, other instanceof HighlightRegistry];
    log.push(other instanceof frame.contentWindow.HighlightRegistry);
    other.set("framed", new frame.contentWindow.Highlight());
    log.push(other.size, CSS.highlights.size, CSS.highlights.has("framed"));
    CSS.highlights.set("main", new Highlight());
    log.push(other.has("main"), attempt(() => other.set("mixed", new Highlight())), other.size);
    return log.join("|");
  });
  run("CSS.highlights: of a removed frame", () => {
    const frame = document.createElement("iframe");
    work.append(frame);
    const css = frame.contentWindow.CSS;
    const before = css.highlights;
    before.set("kept", new frame.contentWindow.Highlight());
    frame.remove();
    const after = attempt(() => css.highlights);
    return [after, attempt(() => css.highlights === before), attempt(() => css.highlights.size)].join("|");
  });
  run("CSS.highlights: of a frame removed before it was read", () => {
    const frame = document.createElement("iframe");
    work.append(frame);
    const css = frame.contentWindow.CSS;
    frame.remove();
    return [
      attempt(() => css.highlights),
      attempt(() => css.highlights.size),
      attempt(() => css.highlights.set("x", new Highlight()) && css.highlights.size),
    ].join("|");
  });

  fresh();
  return JSON.stringify(cases);
})();
