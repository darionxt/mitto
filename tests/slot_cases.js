// What slots take and when they signal a slot change, which tests/test_page_shadow_dom.py runs in the Page program and
// compares with what Chrome 157 gave for the same script, in tests/data/slot_cases.json. Its value is a promise for the
// record as JSON, each case's value or error by name. A case that awaits reads the slotchange events of its slots, in
// the order they fired, once the microtask that fires them has run.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const run = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // A node by its id, its data for a Text node and its nodeName for anything else.
  const label = (node) => {
    if (!node) return String(node);
    if (node.id) return node.id;
    if (node.nodeType === Node.TEXT_NODE) return JSON.stringify(node.data);
    return node.nodeName;
  };
  const labels = (nodes) => "[" + Array.from(nodes, label).join(",") + "]";
  // A host in the document with `light` as its children and `shadow` as its shadow tree's markup.
  const make = (light, shadow, init = {mode: "open"}) => {
    const host = document.createElement("div");
    host.id = "host";
    host.innerHTML = light;
    document.body.append(host);
    const root = host.attachShadow(init);
    root.innerHTML = shadow;
    return [host, root];
  };
  // Listens for slotchange on `root`, and gives what fired, in order, after the next delivery.
  const listen = (root) => {
    const fired = [];
    root.addEventListener("slotchange", (e) => {
      fired.push(label(e.target) + (e.eventPhase === Event.AT_TARGET ? "" : "@" + label(e.currentTarget)));
    });
    return async () => {
      await Promise.resolve();
      await Promise.resolve();
      return fired.join(" ");
    };
  };
  const settle = () => new Promise((resolve) => queueMicrotask(() => queueMicrotask(resolve)));
  // Runs `change` once the changes of making the trees have been delivered, and gives the slotchange events it made.
  const after = async (root, change) => {
    await settle();
    const fired = listen(root);
    change();
    return fired();
  };

  // What named slots take.
  await run("named assigned", () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>text<!--c--><u id=c slot=x></u><p id=d slot=y></p>',
                              '<slot id=sx name=x></slot><slot id=sd></slot><slot id=sz name=z>fallback</slot>');
    const [sx, sd, sz] = root.querySelectorAll("slot");
    return [labels(sx.assignedNodes()), labels(sd.assignedNodes()), labels(sz.assignedNodes()),
            labels(sd.assignedElements()), labels(sz.assignedNodes({flatten: true}))].join(" | ");
  });
  await run("named first of name", () => {
    const [host, root] = make('<i id=a slot=x></i>', '<slot id=s1 name=x></slot><slot id=s2 name=x></slot>');
    const [s1, s2] = root.querySelectorAll("slot");
    return [labels(s1.assignedNodes()), labels(s2.assignedNodes()), label(host.firstChild.assignedSlot)].join(" | ");
  });
  await run("assignedSlot", () => {
    const [host, root] = make('<i id=a slot=x></i>t<b id=b slot=none></b>', '<slot id=sx name=x></slot><slot id=sd></slot>');
    return Array.from(host.childNodes, (n) => label(n) + "=" + label(n.assignedSlot)).join(" ");
  });
  await run("assignedSlot closed", () => {
    const [host, root] = make('<i id=a slot=x></i>', '<slot id=sx name=x></slot>', {mode: "closed"});
    return [label(host.firstChild.assignedSlot), labels(root.firstChild.assignedNodes())].join(" | ");
  });
  await run("assignedSlot of nodes of no host", () => {
    const div = document.createElement("div");
    div.innerHTML = "<i></i>t<!--c-->";
    return [label(div.firstChild.assignedSlot), label(div.childNodes[1].assignedSlot), String("assignedSlot" in div.lastChild)].join(" | ");
  });
  await run("slot outside a shadow tree", () => {
    const div = document.createElement("div");
    div.innerHTML = "<slot><i id=a></i></slot>";
    const slot = div.firstChild;
    return [labels(slot.assignedNodes()), labels(slot.assignedNodes({flatten: true})), labels(slot.assignedElements({flatten: true}))].join(" | ");
  });
  await run("flatten nested", () => {
    const outer = document.createElement("div");
    document.body.append(outer);
    outer.innerHTML = '<span id=light>l</span>';
    const outerRoot = outer.attachShadow({mode: "open"});
    outerRoot.innerHTML = '<div id=inner><slot id=pass></slot><b id=own>o</b></div>';
    const inner = outerRoot.getElementById("inner");
    const innerRoot = inner.attachShadow({mode: "open"});
    innerRoot.innerHTML = '<slot id=last>fallback<slot id=fb></slot></slot>';
    const last = innerRoot.firstChild;
    return [labels(last.assignedNodes()), labels(last.assignedNodes({flatten: true})), labels(last.assignedElements({flatten: true})),
            label(outerRoot.getElementById("pass").assignedSlot)].join(" | ");
  });
  await run("flatten fallback", () => {
    const [host, root] = make('', '<slot id=s>t<b id=b></b><!--c--><slot id=inner><i id=i></i></slot></slot>');
    return labels(root.firstChild.assignedNodes({flatten: true}));
  });
  await run("assignedNodes options", () => {
    const [host, root] = make('<i id=a></i>', '<slot id=s></slot>');
    const slot = root.firstChild;
    return [labels(slot.assignedNodes(undefined)), labels(slot.assignedNodes(null)), labels(slot.assignedNodes({flatten: 1}))].join(" | ");
  });
  await run("assignedNodes bad options", () => document.createElement("slot").assignedNodes(5));
  await run("assigned after changes", () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=sx name=x></slot><slot id=sd></slot>');
    const [sx, sd] = root.querySelectorAll("slot");
    const steps = [];
    host.firstChild.slot = "";
    steps.push(labels(sx.assignedNodes()) + labels(sd.assignedNodes()));
    sd.name = "x";
    steps.push(labels(sx.assignedNodes()) + labels(sd.assignedNodes()));
    root.prepend(sd);
    steps.push(labels(sx.assignedNodes()) + labels(sd.assignedNodes()));
    sd.remove();
    steps.push(labels(sx.assignedNodes()) + labels(sd.assignedNodes()));
    host.append(document.createTextNode("t"));
    steps.push(labels(sx.assignedNodes()) + labels(sd.assignedNodes()));
    return steps.join(" ");
  });
  await run("host moves with its tree", () => {
    const [host, root] = make('<i id=a></i>', '<slot id=s></slot>');
    const div = document.createElement("div");
    div.append(host);
    const before = labels(root.firstChild.assignedNodes());
    host.remove();
    return before + " " + labels(root.firstChild.assignedNodes());
  });

  // Manual slot assignment.
  await run("manual assign", () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>t', '<slot id=s1 name=x></slot><slot id=s2></slot>', {mode: "open", slotAssignment: "manual"});
    const [s1, s2] = root.querySelectorAll("slot");
    const steps = [labels(s1.assignedNodes()) + labels(s2.assignedNodes())];
    s1.assign(host.childNodes[1], host.childNodes[2], host.childNodes[1]);
    steps.push(labels(s1.assignedNodes()) + labels(s2.assignedNodes()));
    s2.assign(host.childNodes[2]);
    steps.push(labels(s1.assignedNodes()) + labels(s2.assignedNodes()) + label(host.childNodes[2].assignedSlot));
    s1.assign();
    steps.push(labels(s1.assignedNodes()) + labels(s2.assignedNodes()) + label(host.childNodes[1].assignedSlot));
    return steps.join(" ");
  });
  await run("manual assign order", () => {
    const [host, root] = make('<i id=a></i><b id=b></b>', '<slot id=s></slot>', {mode: "open", slotAssignment: "manual"});
    const slot = root.firstChild;
    slot.assign(host.lastChild, host.firstChild);
    return labels(slot.assignedNodes());
  });
  await run("manual assign other nodes", () => {
    const [host, root] = make('<i id=a></i>', '<slot id=s></slot>', {mode: "open", slotAssignment: "manual"});
    const slot = root.firstChild;
    const stray = document.createElement("em");
    stray.id = "stray";
    slot.assign(stray, host.firstChild);
    const steps = [labels(slot.assignedNodes()), label(stray.assignedSlot)];
    host.append(stray);
    steps.push(labels(slot.assignedNodes()), label(stray.assignedSlot));
    stray.remove();
    steps.push(labels(slot.assignedNodes()));
    host.append(stray);
    steps.push(labels(slot.assignedNodes()));
    return steps.join(" ");
  });
  await run("manual assign then into tree", () => {
    const [host, root] = make('<i id=a></i>', '', {mode: "open", slotAssignment: "manual"});
    const slot = document.createElement("slot");
    slot.id = "s";
    slot.assign(host.firstChild);
    const steps = [labels(slot.assignedNodes()), label(host.firstChild.assignedSlot)];
    root.append(slot);
    steps.push(labels(slot.assignedNodes()), label(host.firstChild.assignedSlot));
    slot.remove();
    steps.push(labels(slot.assignedNodes()));
    return steps.join(" ");
  });
  await run("manual assign in named root", () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=s></slot>');
    root.firstChild.assign(host.firstChild);
    return labels(root.firstChild.assignedNodes());
  });
  await run("manual slot of other root", () => {
    const [host1, root1] = make('<i id=a></i>', '<slot id=s1></slot>', {mode: "open", slotAssignment: "manual"});
    const [host2, root2] = make('', '<slot id=s2></slot>', {mode: "open", slotAssignment: "manual"});
    root2.firstChild.assign(host1.firstChild);
    const steps = [labels(root2.firstChild.assignedNodes()), label(host1.firstChild.assignedSlot)];
    host2.append(host1.firstChild);
    steps.push(labels(root2.firstChild.assignedNodes()), label(host2.firstChild.assignedSlot));
    return steps.join(" ");
  });
  await run("manual assign bad", () => document.createElement("slot").assign(document.createComment("c")));
  await run("manual assign nothing", () => document.createElement("slot").assign());

  // When slotchange fires.
  await run("slotchange append to host", async () => {
    const [host, root] = make('', '<slot id=sx name=x></slot><slot id=sd></slot>');
    return after(root, () => {
      host.append(document.createElement("i"));
      const b = document.createElement("b");
      b.slot = "x";
      host.append(b);
      host.append(document.createComment("c"));
      host.append(document.createTextNode(""));
    });
  });
  await run("slotchange no slot for name", async () => {
    const [host, root] = make('', '<slot id=sx name=x></slot>');
    return after(root, () => {
      const b = document.createElement("b");
      b.slot = "y";
      host.append(b);
    });
  });
  await run("slotchange remove from host", async () => {
    const [host, root] = make('<i id=a></i><b id=b slot=x></b>t', '<slot id=sx name=x></slot><slot id=sd></slot>');
    return after(root, () => {
      host.lastChild.remove();
      host.firstChild.remove();
    });
  });
  await run("slotchange replace children of host", async () => {
    const [host, root] = make('<i id=a></i><b id=b slot=x></b>', '<slot id=sx name=x></slot><slot id=sd></slot>');
    return after(root, () => {
      host.textContent = "";
    });
  });
  await run("slotchange innerHTML of host", async () => {
    const [host, root] = make('<i id=a></i>', '<slot id=sx name=x></slot><slot id=sd></slot>');
    return after(root, () => {
      host.innerHTML = "<b slot=x></b>";
    });
  });
  await run("slotchange slot attribute", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=sx name=x></slot><slot id=sy name=y></slot><slot id=sd></slot>');
    const steps = [];
    steps.push(await after(root, () => host.firstChild.slot = "y"));
    steps.push(await after(root, () => host.firstChild.slot = "y"));
    steps.push(await after(root, () => host.firstChild.slot = "z"));
    steps.push(await after(root, () => host.firstChild.removeAttribute("slot")));
    steps.push(await after(root, () => host.lastChild.slot = ""));
    steps.push(await after(root, () => host.lastChild.removeAttribute("slot")));
    steps.push(await after(root, () => host.lastChild.setAttribute("slot", "")));
    steps.push(await after(root, () => host.lastChild.setAttribute("SLOT", "x")));
    return steps.join(" | ");
  });
  await run("slotchange slot name", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=s1 name=x></slot><slot id=s2 name=x></slot><slot id=sd></slot>');
    const [s1, s2, sd] = root.querySelectorAll("slot");
    const steps = [];
    steps.push(await after(root, () => s1.name = "y"));
    steps.push(await after(root, () => s1.name = "x"));
    steps.push(await after(root, () => s2.name = "w"));
    steps.push(await after(root, () => sd.name = ""));
    steps.push(await after(root, () => sd.removeAttribute("name")));
    steps.push(await after(root, () => sd.name = "q"));
    steps.push(await after(root, () => sd.removeAttribute("name")));
    return steps.join(" | ");
  });
  await run("slotchange insert slot", async () => {
    const [host, root] = make('<i id=a slot=x></i>', '<slot id=s2 name=x></slot>');
    const steps = [];
    steps.push(await after(root, () => {
      const s = document.createElement("slot");
      s.id = "s1";
      s.name = "x";
      root.prepend(s);
    }));
    steps.push(await after(root, () => {
      const s = document.createElement("slot");
      s.id = "s3";
      s.name = "x";
      root.append(s);
    }));
    steps.push(await after(root, () => {
      const s = document.createElement("slot");
      s.id = "sd";
      root.append(s);
    }));
    steps.push(await after(root, () => {
      const s = document.createElement("slot");
      s.id = "sy";
      s.name = "y";
      s.textContent = "fallback";
      root.append(s);
    }));
    return steps.join(" | ");
  });
  await run("slotchange insert slots together", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=old name=x></slot>');
    return after(root, () => {
      const div = document.createElement("div");
      div.innerHTML = '<slot id=n1 name=x></slot><slot id=n2 name=x></slot><slot id=n3></slot>';
      root.prepend(div);
    });
  });
  await run("slotchange remove slot", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=s1 name=x></slot><div id=wrap><slot id=s2 name=x></slot><slot id=sd></slot></div><slot id=sd2></slot>');
    const steps = [];
    steps.push(await after(root, () => root.getElementById("s1").remove()));
    steps.push(await after(root, () => root.getElementById("wrap").remove()));
    steps.push(await after(root, () => root.getElementById("sd2").remove()));
    return steps.join(" | ");
  });
  await run("slotchange remove all slots", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b></b>', '<slot id=s1 name=x></slot><slot id=sd></slot><slot id=s2 name=x></slot>');
    return after(root, () => root.innerHTML = "");
  });
  await run("slotchange fallback", async () => {
    const [host, root] = make('', '<slot id=s></slot><slot id=sx name=x><i></i></slot>');
    const [s, sx] = root.querySelectorAll("slot");
    const steps = [];
    steps.push(await after(root, () => s.append(document.createElement("b"))));
    steps.push(await after(root, () => s.append(document.createComment("c"))));
    steps.push(await after(root, () => s.append(document.createTextNode(""))));
    steps.push(await after(root, () => s.firstChild.remove()));
    steps.push(await after(root, () => s.textContent = ""));
    steps.push(await after(root, () => sx.firstChild.firstChild ? 0 : sx.firstChild.append("deeper")));
    host.append(document.createElement("u"));
    steps.push(await after(root, () => s.append(document.createElement("b"))));
    return steps.join(" | ");
  });
  await run("slotchange fallback of slot outside", async () => {
    const div = document.createElement("div");
    div.innerHTML = "<slot id=s></slot>";
    const fired = [];
    div.addEventListener("slotchange", (e) => fired.push(label(e.target)));
    div.firstChild.append(document.createElement("b"));
    await settle();
    return fired.join(" ");
  });
  await run("slotchange manual", async () => {
    const [host, root] = make('<i id=a></i><b id=b></b>', '<slot id=s1></slot><slot id=s2></slot>', {mode: "open", slotAssignment: "manual"});
    const [s1, s2] = root.querySelectorAll("slot");
    const [a, b] = host.children;
    const steps = [];
    steps.push(await after(root, () => s1.assign(a)));
    steps.push(await after(root, () => s1.assign(a)));
    steps.push(await after(root, () => s2.assign(a, b)));
    steps.push(await after(root, () => s1.assign(b)));
    steps.push(await after(root, () => b.remove()));
    steps.push(await after(root, () => host.append(b)));
    steps.push(await after(root, () => host.append(document.createElement("em"))));
    steps.push(await after(root, () => s2.remove()));
    steps.push(await after(root, () => root.append(s2)));
    steps.push(await after(root, () => s1.textContent = "x"));
    steps.push(await after(root, () => s2.assign()));
    return steps.join(" | ");
  });
  await run("slotchange manual slot of other root", async () => {
    const [host1, root1] = make('<i id=a></i>', '<slot id=s1></slot>', {mode: "open", slotAssignment: "manual"});
    const [host2, root2] = make('', '<slot id=s2></slot>', {mode: "open", slotAssignment: "manual"});
    root1.firstChild.assign(host1.firstChild);
    await settle();
    const fired1 = listen(root1), fired2 = listen(root2);
    root2.firstChild.assign(host1.firstChild);
    return (await fired1()) + " / " + (await fired2());
  });
  await run("slotchange manual slot outside", async () => {
    const [host, root] = make('<i id=a></i>', '<slot id=s1></slot>', {mode: "open", slotAssignment: "manual"});
    const loose = document.createElement("slot");
    loose.id = "loose";
    root.firstChild.assign(host.firstChild);
    await settle();
    const fired = [];
    loose.addEventListener("slotchange", (e) => fired.push("loose"));
    const inRoot = listen(root);
    loose.assign(host.firstChild);
    return (await inRoot()) + " / " + fired.join(" ");
  });
  await run("slotchange once per delivery", async () => {
    const [host, root] = make('', '<slot id=s></slot>');
    return after(root, () => {
      host.append(document.createElement("i"));
      host.append(document.createElement("b"));
      host.firstChild.remove();
    });
  });
  await run("slotchange nested slots", async () => {
    const outer = document.createElement("div");
    outer.id = "outer";
    document.body.append(outer);
    const outerRoot = outer.attachShadow({mode: "open"});
    outerRoot.innerHTML = '<div id=inner><slot id=pass></slot></div>';
    const inner = outerRoot.getElementById("inner");
    const innerRoot = inner.attachShadow({mode: "open"});
    innerRoot.innerHTML = '<slot id=last></slot>';
    await settle();
    const fired = [];
    outerRoot.addEventListener("slotchange", (e) => fired.push("outer:" + label(e.target) + "@" + label(e.currentTarget)));
    innerRoot.addEventListener("slotchange", (e) => fired.push("inner:" + label(e.target) + "@" + label(e.currentTarget) + ":" + e.composedPath().map(label).join(",")));
    outer.append(document.createElement("i"));
    await settle();
    return fired.join(" ");
  });
  await run("slotchange event", async () => {
    const [host, root] = make('', '<slot id=s></slot>');
    await settle();
    let event;
    root.firstChild.addEventListener("slotchange", (e) => event = e);
    host.append("t");
    await settle();
    return [event.constructor.name, event.bubbles, event.cancelable, event.composed, event.isTrusted, event.composedPath().map(label).join(",")].join(" ");
  });
  await run("slotchange after observers", async () => {
    const [host, root] = make('', '<slot id=s></slot>');
    await settle();
    const order = [];
    new MutationObserver(() => order.push("observer")).observe(host, {childList: true});
    root.addEventListener("slotchange", () => {
      order.push("slotchange");
      queueMicrotask(() => order.push("microtask"));
    });
    queueMicrotask(() => order.push("before"));
    host.append(document.createElement("i"));
    queueMicrotask(() => order.push("after"));
    await settle();
    await settle();
    return order.join(" ");
  });
  await run("slotchange in observer", async () => {
    const [host, root] = make('', '<slot id=s></slot>');
    await settle();
    const order = [];
    const observer = new MutationObserver(() => {
      order.push("observer");
      host.append(document.createElement("b"));
    });
    observer.observe(host, {childList: true});
    root.addEventListener("slotchange", () => order.push("slotchange"));
    host.append(document.createElement("i"));
    await settle();
    await settle();
    observer.disconnect();
    return order.join(" ");
  });
  await run("slotchange in slotchange", async () => {
    const [host, root] = make('', '<slot id=s></slot><slot id=sx name=x></slot>');
    await settle();
    const order = [];
    let once = true;
    root.addEventListener("slotchange", (e) => {
      order.push(label(e.target));
      if (e.target.id === "s" && once) {
        once = false;
        const b = document.createElement("b");
        b.slot = "x";
        host.append(b);
        host.append(document.createElement("u"));
      }
    });
    host.append(document.createElement("i"));
    await settle();
    await settle();
    return order.join(" ");
  });
  await run("slotchange of a host in no document", async () => {
    const host = document.createElement("div");
    const root = host.attachShadow({mode: "open"});
    root.innerHTML = "<slot id=s></slot>";
    return after(root, () => host.append(document.createElement("i")));
  });
  await run("slotchange closed", async () => {
    const [host, root] = make('', '<slot id=s></slot>', {mode: "closed"});
    return after(root, () => host.append(document.createElement("i")));
  });
  await run("slotchange parser", async () => {
    const [host, root] = make('', '<slot id=s></slot><slot id=sx name=x></slot>');
    return after(root, () => host.insertAdjacentHTML("beforeend", "text<i slot=x></i>"));
  });
  await run("slotchange move within host", async () => {
    const [host, root] = make('<i id=a></i><b id=b></b>', '<slot id=s></slot>');
    return after(root, () => host.append(host.firstChild));
  });
  await run("slotchange moveBefore", async () => {
    const [host, root] = make('<i id=a></i><b id=b slot=x></b>', '<slot id=s></slot><slot id=sx name=x></slot>');
    return after(root, () => host.moveBefore(host.lastChild, host.firstChild));
  });
  await run("slotchange host moves", async () => {
    const [host, root] = make('<i id=a></i>', '<slot id=s></slot>');
    return after(root, () => document.body.prepend(host));
  });
  await run("slotchange text data", async () => {
    const [host, root] = make('t', '<slot id=s></slot>');
    return after(root, () => host.firstChild.data = "changed");
  });
  await run("slotchange declarative", async () => {
    const div = document.createElement("div");
    const fired = [];
    div.setHTMLUnsafe('<div id=h><template shadowrootmode=open><slot id=ds></slot></template><i></i></div>');
    div.querySelector("#h").shadowRoot.addEventListener("slotchange", (e) => fired.push(label(e.target)));
    await settle();
    return fired.join(" ") || "none";
  });

  await run("slotchange order parser", async () => {
    const div = document.createElement("div");
    div.setHTMLUnsafe('<div id=h>t<template shadowrootmode=open><slot id=outer name=x><slot id=inner></slot></slot></template></div>');
    const fired = [];
    div.firstChild.shadowRoot.addEventListener("slotchange", (e) => fired.push(label(e.target)));
    await settle();
    return fired.join(" ");
  });
  await run("slotchange order DOM", async () => {
    const [host, root] = make('t', '<slot id=outer name=x></slot>');
    return after(root, () => {
      const inner = document.createElement("slot");
      inner.id = "inner";
      root.firstChild.append(inner);
    });
  });

  await run("slotchange manual rename", async () => {
    const [host, root] = make('<i id=a slot=x></i><b id=b slot=y></b>', '<slot id=s1></slot><slot id=s2></slot>', {mode: "open", slotAssignment: "manual"});
    const [s1, s2] = root.querySelectorAll("slot");
    const steps = [];
    steps.push(await after(root, () => s1.name = "x"));
    steps.push(await after(root, () => s2.name = "x"));
    steps.push(await after(root, () => host.firstChild.slot = "y"));
    steps.push(await after(root, () => host.firstChild.slot = "x"));
    steps.push(await after(root, () => s1.name = "z"));
    steps.push(await after(root, () => s1.name = "x"));
    steps.push(await after(root, () => s1.remove()));
    steps.push(await after(root, () => root.prepend(s1)));
    steps.push(await after(root, () => s1.append(document.createElement("u"))));
    steps.push(await after(root, () => s2.name = "y"));
    steps.push(await after(root, () => host.append(Object.assign(document.createElement("em"), {slot: "y"}))));
    steps.push(labels(s1.assignedNodes()) + labels(s2.assignedNodes()));
    return steps.join(" | ");
  });
  await run("slotchange manual rename to empty", async () => {
    const [host, root] = make('t', '<slot id=s1 name=a></slot>', {mode: "open", slotAssignment: "manual"});
    const s1 = root.firstChild;
    const steps = [];
    steps.push(await after(root, () => s1.name = ""));
    steps.push(await after(root, () => s1.removeAttribute("name")));
    steps.push(await after(root, () => s1.append(document.createElement("u"))));
    return steps.join(" | ");
  });

  await run("slotchange clone", async () => {
    const template = document.createElement("div");
    const root = template.attachShadow({mode: "open", clonable: true});
    root.innerHTML = "<slot id=c>fallback</slot><slot id=empty></slot>";
    await settle();
    const copy = template.cloneNode(true);
    const fired = [];
    copy.shadowRoot.addEventListener("slotchange", (e) => fired.push(label(e.target)));
    await settle();
    return fired.join(" ") || "none";
  });

  // A slot's automatic directionality.
  await run("dir auto of slot", () => {
    const [host, root] = make('<span>\u05d0</span>', '<slot id=s dir=auto>abc</slot><slot id=sx name=x dir=auto>\u05d0</slot><p id=p dir=auto><slot id=inner></slot></p>');
    const s = root.getElementById("s"), sx = root.getElementById("sx"), p = root.getElementById("p");
    const steps = [s.matches(":dir(rtl)"), sx.matches(":dir(rtl)"), p.matches(":dir(rtl)")];
    host.firstChild.slot = "x";
    steps.push(s.matches(":dir(rtl)"), sx.matches(":dir(rtl)"));
    host.dir = "rtl";
    steps.push(p.matches(":dir(rtl)"));
    host.append("abc");
    steps.push(s.matches(":dir(rtl)"));
    return steps.join(" ");
  });
  await run("dir auto of slot outside a shadow tree", () => {
    const div = document.createElement("div");
    div.innerHTML = "<slot dir=auto>\u05d0</slot>";
    document.body.append(div);
    return div.firstChild.matches(":dir(rtl)");
  });

  return JSON.stringify(cases, null, 1);
})()
