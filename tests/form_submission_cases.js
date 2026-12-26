// A form's submission, which tests/test_page_form_submission.py runs in a Page that a Session opened and compares with
// what Chrome 157 gave for the same script on the same markup, in tests/data/form_submission_cases.json: submit(),
// requestSubmit() and submit buttons, the submit event, interactive validation, the submit button's overrides, the
// entry list's encodings, dialog submissions, javascript: actions, planned navigations, targets, sandboxes and
// form-action. Each submission goes into a frame, whose URL the case reads without its origin, as the server's port
// differs. Its value is the record as JSON, each case's value or error by name.

(async () => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (Array.isArray(value)) return "[" + value.map(show).join(",") + "]";
    if (typeof value === "object" || typeof value === "function") {
      return Object.prototype.toString.call(value) + (value.id ? "#" + value.id : "");
    }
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
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  // A frame named `name` in the document, at about:blank.
  const frame = (name) => {
    const iframe = document.createElement("iframe");
    iframe.name = name;
    document.body.append(iframe);
    return iframe;
  };
  // Where the frame is once its next load has come, its URL without its origin, or "none" if none comes in time.
  const landed = (iframe, ms = 2000) =>
    new Promise((resolve) => {
      const timer = setTimeout(() => resolve("none"), ms);
      iframe.addEventListener("load", () => {
        clearTimeout(timer);
        resolve(iframe.contentWindow.location.href.replace(/^[^/]*\/\/[^/]*/, ""));
      }, {once: true});
    });
  // A container of `markup` in the document, removed with the frames that `f` made once `f` has settled.
  const holding = async (markup, f) => {
    const div = document.createElement("div");
    div.innerHTML = markup;
    document.body.append(div);
    const $ = (id) => div.querySelector("#" + id);
    try {
      return await f($, div);
    } finally {
      div.remove();
    }
  };
  const named = (node) => (node === null ? "null" : node === undefined ? "undefined" : node.id || node.nodeName);
  const watchSubmit = (form, events) =>
    form.addEventListener("submit", (e) => {
      events.push("submit(" + [named(e.submitter), e.isTrusted, e.bubbles, e.cancelable, e.composed,
        e.constructor.name].join(",") + ")");
    });

  // Submit buttons, submit() and requestSubmit().
  await run("a submit button's click", () =>
    holding("<form id=f target=s1 action=/a><input name=a value='b c'><input name=n value=''>" +
      "<button id=b name=btn value=v>b</button><input type=submit id=i name=inp value=w></form>", async ($) => {
      const iframe = frame("s1");
      const events = [];
      watchSubmit($("f"), events);
      const first = landed(iframe);
      $("b").click();
      const byButton = await first;
      const second = landed(iframe);
      $("i").click();
      const byInput = await second;
      iframe.remove();
      return [events.join(" "), byButton, byInput].join(" | ");
    }));
  await run("an image button's click", () =>
    holding("<form id=f target=s2 action=/a><input name=a value=1><input type=image id=i name=img>" +
      "<input type=image id=j></form>", async ($) => {
      const iframe = frame("s2");
      let next = landed(iframe);
      $("i").click();
      const withName = await next;
      next = landed(iframe);
      $("j").click();
      const withoutName = await next;
      iframe.remove();
      return [withName, withoutName].join(" | ");
    }));
  await run("submit() fires no submit event and validates nothing", () =>
    holding("<form id=f target=s3 action=/a><input name=a required></form>", async ($) => {
      const iframe = frame("s3");
      const events = [];
      watchSubmit($("f"), events);
      $("f").querySelector("input").addEventListener("invalid", () => events.push("invalid"));
      const next = landed(iframe);
      $("f").submit();
      const where = await next;
      iframe.remove();
      return [events.join(" ") || "none", where].join(" | ");
    }));
  await run("requestSubmit()", () =>
    holding("<form id=f target=s4 action=/a><input name=a value=1><button id=b name=btn value=v>b</button>" +
      "<button id=r type=reset>r</button></form><form id=g><button id=o>o</button></form><div id=d></div>",
      async ($) => {
        const iframe = frame("s4");
        const events = [];
        watchSubmit($("f"), events);
        const errors = [];
        for (const submitter of ["r", "o", "d"]) {
          try {
            $("f").requestSubmit($(submitter));
          } catch (e) {
            errors.push(e.name + ": " + e.message);
          }
        }
        let next = landed(iframe);
        $("f").requestSubmit();
        const without = await next;
        next = landed(iframe);
        $("f").requestSubmit($("b"));
        const withButton = await next;
        iframe.remove();
        return [errors.join(" / "), events.join(" "), without, withButton].join(" | ");
      }));
  await run("a submit event that a listener cancels", () =>
    holding("<form id=f target=s5 action=/a><input name=a value=1></form>", async ($) => {
      const iframe = frame("s5");
      $("f").addEventListener("submit", (e) => e.preventDefault(), {once: true});
      let next = landed(iframe, 500);
      $("f").requestSubmit();
      const canceled = await next;
      next = landed(iframe);
      $("f").requestSubmit();
      const after = await next;
      iframe.remove();
      return [canceled, after].join(" | ");
    }));
  await run("disabled and outside submit buttons", () =>
    holding("<form id=f target=s6 action=/a><button id=b disabled>b</button></form>" +
      "<button id=o form=f name=o value=1>o</button>", async ($) => {
      const iframe = frame("s6");
      let next = landed(iframe, 500);
      $("b").click();
      const disabled = await next;
      next = landed(iframe);
      $("o").click();
      const outside = await next;
      iframe.remove();
      return [disabled, outside].join(" | ");
    }));

  // Interactive validation.
  await run("interactive validation as a form submits", () =>
    holding("<form id=f target=s7 action=/a><input id=a name=a required><input id=b name=b required></form>",
      async ($) => {
        const iframe = frame("s7");
        const events = [];
        watchSubmit($("f"), events);
        for (const id of ["a", "b"]) $(id).addEventListener("invalid", (e) => events.push("invalid:" + id + ":" +
          e.cancelable));
        let next = landed(iframe, 500);
        $("f").requestSubmit();
        const invalid = await next;
        $("f").noValidate = true;
        next = landed(iframe);
        $("f").requestSubmit();
        const novalidate = await next;
        iframe.remove();
        return [events.join(" "), invalid, novalidate].join(" | ");
      }));
  await run("formnovalidate", () =>
    holding("<form id=f target=s8 action=/a><input name=a required><button id=b formnovalidate>b</button>" +
      "<button id=c>c</button></form>", async ($) => {
      const iframe = frame("s8");
      let next = landed(iframe, 500);
      $("c").click();
      const blocked = await next;
      next = landed(iframe);
      $("b").click();
      const passed = await next;
      iframe.remove();
      return [blocked, passed].join(" | ");
    }));

  // The submit button's overrides and the attributes.
  await run("formaction, formmethod, formtarget and formenctype", () =>
    holding("<form id=f target=s9 action=/a method=post><input name=a value='x y'>" +
      "<button id=b formaction=/other formmethod=GET formtarget=s10>b</button>" +
      "<button id=c formmethod=get formenctype=text/plain formaction=/plain>c</button></form>", async ($) => {
      const first = frame("s9");
      const second = frame("s10");
      let next = landed(second);
      $("b").click();
      const overridden = await next;
      next = landed(first);
      $("c").click();
      const plain = await next;
      first.remove();
      second.remove();
      return [overridden, plain].join(" | ");
    }));
  await run("an action with a query and a fragment, and none", () =>
    holding("<form id=f target=s11 action='/q?x=1#frag'><input name=a value=1></form>" +
      "<form id=g target=s11><input name=b value=2></form>", async ($) => {
      const iframe = frame("s11");
      let next = landed(iframe);
      $("f").submit();
      const query = await next;
      next = landed(iframe);
      $("g").submit();
      const none = await next;
      iframe.remove();
      return [query, none.replace(/^\/[^?]*/, "<page>")].join(" | ");
    }));
  await run("an empty entry list and a text/plain query", () =>
    holding("<form id=e target=s22 action=/empty></form><form id=t target=s22 action=/plain method=post " +
      "enctype=text/plain><input name='?q' value='a\tb'><button id=b formmethod=get>b</button></form>", async ($) => {
      const iframe = frame("s22");
      let next = landed(iframe);
      $("e").submit();
      const empty = await next;
      next = landed(iframe);
      $("b").click();
      const plain = await next;
      iframe.remove();
      return [empty, plain].join(" | ");
    }));
  await run("the entry list's encodings", () =>
    holding("<form id=w target=s12 action=/e accept-charset='bogus windows-1252'><input name=t></form>" +
      "<form id=u target=s12 action=/e accept-charset=utf-16><input name=t></form>" +
      "<form id=k target=s12 action=/e accept-charset=shift_jis><input name=t></form>", async ($) => {
      const iframe = frame("s12");
      const results = [];
      for (const id of ["w", "u", "k"]) {
        $(id).querySelector("input").value = "中é &+=\n\r\n%";
        const next = landed(iframe);
        $(id).submit();
        results.push(await next);
      }
      iframe.remove();
      return results.join(" | ");
    }));

  // Dialogs and javascript: actions.
  await run("dialog submissions", () =>
    holding("<dialog id=d open><form id=f method=dialog><button id=v value=ok>v</button>" +
      "<button id=n>n</button><input type=image id=i></form></dialog>", async ($) => {
      const results = [];
      for (const id of ["v", "n", "i"]) {
        $("d").show();
        $(id).click();
        results.push(id + ":" + $("d").open + ":" + JSON.stringify($("d").returnValue));
      }
      $("d").show();
      $("f").submit();
      results.push("submit:" + $("d").open + ":" + JSON.stringify($("d").returnValue));
      return results.join(" ");
    }));
  await run("a dialog submission outside a dialog", () =>
    holding("<form id=f method=dialog><button id=b value=x>b</button></form>", async ($) => {
      $("b").click();
      return "fine";
    }));
  await run("a javascript: action", () =>
    holding("<form id=f target=s13 action='javascript:parent.formRan = (parent.formRan || 0) + 1'></form>" +
      "<form id=g target=s13 method=post action='javascript:parent.formRan = (parent.formRan || 0) + 10'></form>",
      async ($) => {
        const iframe = frame("s13");
        window.formRan = 0;
        $("f").submit();
        await wait(300);
        const get = window.formRan;
        $("g").submit();
        await wait(300);
        iframe.remove();
        return [get, window.formRan].join(" ");
      }));

  // Planned navigations.
  await run("a second submission replaces the first", () =>
    holding("<form id=f target=s14 action=/one><input name=a value=1></form>" +
      "<form id=g target=s14 action=/two><input name=b value=2></form>", async ($) => {
      const iframe = frame("s14");
      let loads = 0;
      iframe.addEventListener("load", () => ++loads);
      const next = landed(iframe);
      $("f").submit();
      $("g").submit();
      const where = await next;
      await wait(300);
      iframe.remove();
      return [where, loads].join(" | ");
    }));
  await run("a form that submits twice in a row", () =>
    holding("<form id=f target=s15 action=/twice><input name=a value=1></form>", async ($) => {
      const iframe = frame("s15");
      let loads = 0;
      iframe.addEventListener("load", () => ++loads);
      const next = landed(iframe);
      $("f").querySelector("input").value = "1";
      $("f").requestSubmit();
      $("f").querySelector("input").value = "2";
      $("f").requestSubmit();
      const where = await next;
      await wait(300);
      iframe.remove();
      return [where, loads].join(" | ");
    }));
  await run("a submission takes the place of a frame's javascript: URL", () =>
    holding("<form id=f target=s16 action=/after><input name=a value=1></form>", async ($) => {
      const iframe = frame("s16");
      window.jsUrlRan = false;
      iframe.src = "javascript:parent.jsUrlRan = true, 'x'";
      const next = landed(iframe);
      $("f").submit();
      const where = await next;
      await wait(200);
      iframe.remove();
      return [where, window.jsUrlRan].join(" | ");
    }));
  await run("a frame's javascript: URL that a submission canceled fires no load", async () => {
    const iframe = document.createElement("iframe");
    iframe.name = "s23";
    const loads = [];
    iframe.onload = () => loads.push(iframe.contentWindow.location.href.replace(/^[^/]*\/\/[^/]*/, ""));
    const form = document.createElement("form");
    form.target = "s23";
    form.action = "/formaction";
    document.body.append(form);
    iframe.src = "javascript:false";
    document.body.append(iframe);
    form.submit();
    await wait(1000);
    iframe.remove();
    form.remove();
    return loads.join(" ");
  });
  await run("a submission inside a javascript: URL wins over its result", async () => {
    const iframe = frame("s24");
    const start = landed(iframe);
    iframe.srcdoc = "<form id=f action=/fromjs><input name=a value=1></form>" +
      "<a id=a href=\"javascript:document.getElementById('f').submit(), 'result'\">a</a>";
    await start;
    const loads = [];
    iframe.addEventListener("load", () => loads.push(
      iframe.contentWindow.location.href.replace(/^[^/]*\/\/[^/]*/, "") + ":" +
      iframe.contentDocument.body.textContent.trim()));
    iframe.contentDocument.getElementById("a").click();
    await wait(1000);
    iframe.remove();
    return loads.join(" ");
  });
  await run("a submission into a frame whose navigation waits", () =>
    holding("<form id=f target=s25 action=/submitted><input name=a value=1></form>", async ($) => {
      const iframe = frame("s25");
      const start = landed(iframe);
      iframe.src = "/start";
      await start;
      const events = [];
      const navigation = iframe.contentWindow.navigation;
      navigation.addEventListener("navigate", (e) =>
        events.push("navigate:" + e.destination.url.replace(/^[^/]*\/\/[^/]*/, "")));
      navigation.addEventListener("navigateerror", (e) => events.push("navigateerror:" + e.error.name));
      const loads = [];
      iframe.addEventListener("load", () => loads.push(iframe.contentWindow.location.href.replace(/^[^/]*\/\/[^/]*/, "")));
      iframe.contentWindow.location.href = "/pending";
      events.push("location set");
      $("f").requestSubmit();
      events.push("submitted");
      await wait(1000);
      iframe.remove();
      return [events.join(" "), loads.join(" ")].join(" | ");
    }));
  await run("a form's second submission to another frame", () =>
    holding("<form id=f target=s26 action=/first><input name=a value=1></form>" +
      "<form id=g target=s28 action=/first><input name=a value=1></form>", async ($) => {
      const one = frame("s26");
      const two = frame("s27");
      const three = frame("s28");
      const four = frame("s29");
      const landings = [landed(one, 1000), landed(two, 1000), landed(three, 1000), landed(four, 1000)];
      // requestSubmit() cancels the form's last planned submission; submit() does not.
      $("f").requestSubmit();
      $("f").target = "s27";
      $("f").action = "/second";
      $("f").requestSubmit();
      $("g").submit();
      $("g").target = "s29";
      $("g").action = "/second";
      $("g").submit();
      const where = await Promise.all(landings);
      for (const iframe of [one, two, three, four]) iframe.remove();
      return where.join(" ");
    }));
  await run("window.stop() in the parent cancels a frame's planned submission", async () => {
    const parent = frame("s30");
    const start = landed(parent);
    parent.srcdoc = "<iframe name=s31></iframe><form id=f target=s31 action=/stopped><input name=a value=1></form>";
    await start;
    const child = parent.contentDocument.querySelector("iframe");
    const loads = [];
    child.addEventListener("load", () => loads.push(child.contentWindow.location.href.replace(/^[^/]*\/\/[^/]*/, "")));
    parent.contentDocument.getElementById("f").requestSubmit();
    parent.contentWindow.stop();
    await wait(1000);
    // The same submission without the stop.
    parent.contentDocument.getElementById("f").requestSubmit();
    await wait(1000);
    parent.remove();
    return loads.join(" ") || "none";
  });
  await run("a form removed in its formdata event", () =>
    holding("<form id=f target=s17 action=/gone><input name=a value=1></form>", async ($) => {
      const iframe = frame("s17");
      const form = $("f");
      form.addEventListener("formdata", () => form.remove(), {once: true});
      const next = landed(iframe, 500);
      form.submit();
      const where = await next;
      iframe.remove();
      return where;
    }));
  await run("a submission inside the formdata event", () =>
    holding("<form id=f target=s18 action=/inner><input name=a value=1></form>", async ($) => {
      const iframe = frame("s18");
      const form = $("f");
      let inner = "";
      form.addEventListener("formdata", () => {
        form.submit();
        inner = "submitted";
      }, {once: true});
      const next = landed(iframe);
      form.submit();
      const where = await next;
      iframe.remove();
      return [inner, where].join(" | ");
    }));
  await run("a form outside the document", () => {
    const form = document.createElement("form");
    form.target = "s19";
    form.action = "/out";
    const iframe = frame("s19");
    const events = [];
    watchSubmit(form, events);
    const next = landed(iframe, 500);
    form.submit();
    form.requestSubmit();
    return next.then((where) => {
      iframe.remove();
      return [events.join(" ") || "none", where].join(" | ");
    });
  });

  // Targets, rel, sandboxes and form-action.
  await run("a base element's target", () =>
    holding("<base target=s20><form id=f action=/based><input name=a value=1></form>", async ($) => {
      const iframe = frame("s20");
      const next = landed(iframe);
      $("f").submit();
      const where = await next;
      iframe.remove();
      return where;
    }));
  await run("a target that names no frame", () =>
    holding("<form id=f target=nowhere action=/x></form>", async ($) => {
      const before = window.length;
      $("f").submit();
      await wait(300);
      return [before, window.length].join(" ");
    }));
  await run("a form in a frame without allow-forms", async () => {
    const iframe = document.createElement("iframe");
    iframe.sandbox = "allow-same-origin";
    iframe.srcdoc = "<form action=/sandboxed><input name=a value=1></form>";
    const loaded = landed(iframe);
    document.body.append(iframe);
    await loaded;
    const doc = iframe.contentDocument;
    const events = [];
    doc.forms[0].addEventListener("submit", () => events.push("submit"));
    doc.forms[0].requestSubmit();
    doc.forms[0].submit();
    const next = landed(iframe, 500);
    const where = await next;
    iframe.remove();
    return [events.join(" ") || "none", where].join(" | ");
  });
  await run("form-action and a javascript: action", async () => {
    const iframe = document.createElement("iframe");
    iframe.srcdoc = "<meta http-equiv=Content-Security-Policy content=\"form-action 'none'\">" +
      "<form action='javascript:parent.blockedRan = true'></form>";
    const loaded = landed(iframe);
    document.body.append(iframe);
    await loaded;
    window.blockedRan = false;
    const doc = iframe.contentDocument;
    const violations = [];
    doc.addEventListener("securitypolicyviolation", (e) => violations.push(e.violatedDirective + ":" +
      e.blockedURI));
    doc.forms[0].submit();
    await wait(300);
    iframe.remove();
    return [window.blockedRan, violations.join(" ")].join(" | ");
  });
  await run("a submission's navigate event in its own frame", async () => {
    const iframe = document.createElement("iframe");
    iframe.srcdoc = "<form action=/navigated><input name=a value=1><button id=b>b</button></form>";
    const loaded = landed(iframe);
    document.body.append(iframe);
    await loaded;
    const doc = iframe.contentDocument;
    const events = [];
    iframe.contentWindow.navigation.addEventListener("navigate", (e) => {
      events.push([named(e.sourceElement), e.navigationType, e.formData === null, e.hashChange,
        e.destination.url.replace(/^[^/]*\/\/[^/]*/, "")].join(","));
    });
    const next = landed(iframe);
    doc.getElementById("b").click();
    const where = await next;
    iframe.remove();
    return [events.join(" "), where].join(" | ");
  });

  await run("a submission to the document's own URL pushes", () =>
    holding("<form id=f target=s32 action=/same><input name=a value=1></form>", async ($) => {
      const iframe = frame("s32");
      const first = landed(iframe);
      $("f").requestSubmit();
      await first;
      await wait(100);
      const types = [];
      iframe.contentWindow.navigation.addEventListener("navigate", (e) => types.push(e.navigationType));
      const second = landed(iframe);
      $("f").requestSubmit();
      const where = await second;
      iframe.remove();
      return [types.join(" "), where].join(" | ");
    }));
  await run("a text/plain GET query takes its bytes as Latin-1", () =>
    holding("<form id=f target=s33 action=/latin method=post enctype=text/plain accept-charset=windows-1252>" +
      "<input name=a value='é’'><button id=b formmethod=get>b</button></form>", async ($) => {
      const iframe = frame("s33");
      const next = landed(iframe);
      $("b").click();
      const where = await next;
      iframe.remove();
      return where;
    }));
  await run("a form that its formdata listener moves submits from its new document", async () => {
    const one = frame("s34");
    const two = frame("s35");
    const ready = [landed(one), landed(two)];
    one.srcdoc = "<form id=f action=/moved><input name=a value=1></form>";
    two.srcdoc = "<p>two</p>";
    await Promise.all(ready);
    const form = one.contentDocument.getElementById("f");
    form.addEventListener("formdata", () => two.contentDocument.body.append(form), {once: true});
    const landings = [landed(one, 1000), landed(two, 1000)];
    form.requestSubmit();
    const where = await Promise.all(landings);
    one.remove();
    two.remove();
    return where.join(" ");
  });
  await run("the formdata event's FormData writes a multipart body in the form's encoding", () =>
    holding("<form id=f target=s36 action=/multi accept-charset=windows-1252><input name='né' value='é’'></form>",
      async ($) => {
        const iframe = frame("s36");
        let body;
        $("f").addEventListener("formdata", (e) => { body = new Response(e.formData).arrayBuffer(); });
        const next = landed(iframe);
        $("f").requestSubmit();
        await next;
        const bytes = Array.from(new Uint8Array(await body));
        const text = String.fromCharCode(...bytes);
        const part = text.slice(text.indexOf("Content-Disposition"), text.lastIndexOf("\r\n--"));
        iframe.remove();
        return Array.from(part, (c) => c.charCodeAt(0) < 0x80 && c >= " " ? c : "%" + c.charCodeAt(0).toString(16))
          .join("");
      }));

  await run("form-action refuses a GET submission", async () => {
    const iframe = frame("s37");
    const start = landed(iframe);
    iframe.srcdoc = "<meta http-equiv=Content-Security-Policy content=\"form-action 'none'\">" +
      "<form id=f action=/refused><input name=a value=1></form>" +
      "<script>function go() { document.getElementById('f').requestSubmit(); }<\/script>";
    await start;
    const win = iframe.contentWindow;
    const path = (url) => String(url).replace(/^[^/]*\/\/[^/]*/, "");
    const events = [];
    win.navigation.addEventListener("navigate", (e) =>
      events.push("navigate:" + e.navigationType + ":" + path(e.destination.url)));
    win.navigation.addEventListener("navigateerror", (e) => events.push("navigateerror:" + e.error.name));
    win.document.addEventListener("securitypolicyviolation", (e) => events.push("violation:" + [path(e.blockedURI),
      e.violatedDirective, e.effectiveDirective, e.originalPolicy, e.disposition, e.statusCode, e.sample,
      path(e.sourceFile), e.lineNumber, e.columnNumber, e.documentURI, path(e.referrer)].join(",")));
    const loads = [];
    iframe.addEventListener("load", () => loads.push(path(iframe.contentWindow.location.href)));
    win.go();
    events.push("submitted");
    await wait(1000);
    iframe.remove();
    return [events.join(" "), loads.join(" ") || "none"].join(" | ");
  });
  await run("a navigation that a form-action violation's listener starts goes on", async () => {
    const iframe = frame("s41");
    const start = landed(iframe);
    iframe.srcdoc = "<meta http-equiv=Content-Security-Policy content=\"form-action 'none'\">" +
      "<form id=f action=/refused2><input name=a value=1></form>" +
      "<script>function go() { document.getElementById('f').requestSubmit(); }<\/script>";
    await start;
    const win = iframe.contentWindow;
    const path = (url) => String(url).replace(/^[^/]*\/\/[^/]*/, "");
    const events = [];
    win.navigation.addEventListener("navigate", (e) =>
      events.push("navigate:" + path(e.destination.url) + ":" + e.signal.aborted));
    win.navigation.addEventListener("navigateerror", (e) => events.push("navigateerror:" + e.error.name));
    win.document.addEventListener("securitypolicyviolation", () => {
      events.push("violation");
      const result = win.navigation.navigate("/fallback");
      result.committed.then(() => events.push("committed"), (e) => events.push("committed rejected:" + e.name));
    });
    const loads = [];
    iframe.addEventListener("load", () => loads.push(path(iframe.contentWindow.location.href)));
    win.go();
    await wait(1000);
    iframe.remove();
    return [events.join(" "), loads.join(" ") || "none"].join(" | ");
  });
  await run("a script's modified clicks of a link and a submit button", () =>
    holding("<a id=a target=s38 href=/linked>a</a><a id=j target=s38 href='javascript:top.jsRan.push(1)'>j</a>" +
      "<form id=f target=s39 action=/clicked><button id=b>b</button></form>", async ($) => {
      const one = frame("s38");
      const two = frame("s39");
      window.jsRan = [];
      const results = [];
      // Ctrl alone and Meta alone are left out: Chrome on macOS opens a new tab for Meta, and on Windows for Ctrl.
      for (const init of [{shiftKey: true}, {altKey: true}, {button: 1}, {metaKey: true, altKey: true},
        {ctrlKey: true, altKey: true}, {ctrlKey: true, shiftKey: true}, {}]) {
        const ran = window.jsRan.length;
        const landings = [landed(one, 500), landed(two, 500)];
        const options = {bubbles: true, cancelable: true, ...init};
        $("a").dispatchEvent(new MouseEvent("click", options));
        $("b").dispatchEvent(new MouseEvent("click", options));
        const where = await Promise.all(landings);
        // Once /linked is there: its commit drops a javascript: URL that still waits in the frame, and can come first.
        $("j").dispatchEvent(new MouseEvent("click", options));
        await wait(100);
        results.push((Object.keys(init).join("+") || "none") + ":" + where.join(",") + "," +
          (window.jsRan.length - ran));
      }
      one.remove();
      two.remove();
      return results.join(" ");
    }));
  await run(":user-valid and :user-invalid after a submission attempt", () =>
    holding("<form id=f target=s40 action=/user><input id=r required><input id=v value=x required>" +
      "<select id=s required><option value=''>none</option></select><textarea id=t required></textarea>" +
      "<input id=n name=n><button id=b>b</button></form>" +
      "<form id=g target=s40 action=/user novalidate><input id=q required></form>" +
      "<form id=h target=s40 action=/user><input id=p required></form>", async ($) => {
      const iframe = frame("s40");
      const ids = ["r", "v", "s", "t", "n", "b", "q", "p"];
      const state = () => ids.map((id) =>
        id + ($(id).matches(":user-invalid") ? "!" : "") + ($(id).matches(":user-valid") ? "+" : "")).join(" ");
      const steps = ["before:" + state()];
      $("r").addEventListener("invalid", () => steps.push("in invalid:" + $("r").matches(":user-invalid")),
        {once: true});
      $("f").requestSubmit();
      steps.push("requestSubmit:" + state());
      $("g").requestSubmit();
      $("h").submit();
      steps.push("novalidate and submit():" + state());
      steps.push("clone:" + $("r").cloneNode().matches(":user-invalid") + "," +
        $("s").cloneNode(true).matches(":user-invalid"));
      $("v").value = "";
      steps.push("emptied:" + state());
      $("f").reset();
      steps.push("reset:" + state());
      await wait(300);
      iframe.remove();
      return steps.join(" / ");
    }));

  // POST, which navigates nowhere in a Page yet but still fires its events.
  await run("a POST submission's events", () =>
    holding("<form id=f method=post target=s21 action=/posted><input name=a value=1></form>", async ($) => {
      const events = [];
      watchSubmit($("f"), events);
      $("f").addEventListener("formdata", () => events.push("formdata"));
      $("f").requestSubmit();
      return events.join(" ");
    }));

  return JSON.stringify(cases);
})()
