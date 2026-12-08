// A form's POST, which tests/test_page_form_post.py runs in a Page that a Session opened and compares with what Chrome
// 157 gave for the same script on the same markup, in tests/data/form_post_cases.json: the bodies of each encoding type
// in UTF-8 and in other encodings, files, the submit button's overrides, the navigate event's formData and the second
// formdata event, frames with waiting navigations, other schemes, redirects, and reloads and traversals of a POST's
// document. The server answers each POST with a document titled with its method and path, and keeps each request,
// with its body, at /log, so each case's value holds what reached the server: the method, the path, the Content-Type
// and the body, each multipart boundary as BOUNDARY, Cache-Control and Origin, the page's own as origin. Its value is
// the record as JSON, each case's value or error by name.

(async () => {
  const cases = {};
  const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const boundary = /----WebKitFormBoundary[0-9A-Za-z]{16}/g;
  const log = async () => (await fetch("/log", {cache: "no-store"})).json();
  const requests = (entries) =>
    entries
      .filter((r) => r.path !== "/favicon.ico")
      .map((r) => [
        r.method,
        r.path,
        r.content_type ? r.content_type.replace(boundary, "BOUNDARY") : null,
        r.body === undefined ? null : r.body.replace(boundary, "BOUNDARY"),
        r.cache_control ?? null,
        r.origin === location.origin ? "origin" : (r.origin ?? null),
      ]);
  const run = async (name, f) => {
    const before = (await log()).length;
    try {
      const value = await f();
      await sleep(100);
      cases[name] = JSON.stringify({value, requests: requests((await log()).slice(before))});
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  // A frame named `name`, at about:blank, or at `url` once it has loaded.
  const frame = async (name, url) => {
    const iframe = document.createElement("iframe");
    iframe.name = name;
    document.body.append(iframe);
    if (url) {
      const loaded = landed(iframe);
      iframe.src = url;
      await loaded;
    }
    return iframe;
  };
  // Whether the frame loads within `ms`, a task after its load event, so that what the case does next is no
  // navigation that a document still loading makes.
  const landed = (iframe, ms = 3000) =>
    new Promise((resolve) => {
      const timer = setTimeout(() => resolve(false), ms);
      iframe.addEventListener(
        "load",
        () => {
          clearTimeout(timer);
          setTimeout(() => resolve(true), 100);
        },
        {once: true},
      );
    });
  // What the frame shows: its document's title, "no document" for one that its parent may not reach, such as an
  // error page, and its navigation's type and whether its response came over the network, or "no access" for such a
  // document.
  const state = (iframe) => {
    let doc;
    try {
      doc = iframe.contentDocument ? iframe.contentDocument.title : "no document";
    } catch (e) {
      doc = "threw " + e.name;
    }
    let navigation = null;
    try {
      const entry = iframe.contentWindow.performance.getEntriesByType("navigation")[0];
      navigation = entry ? [entry.type, entry.transferSize > 0] : null;
    } catch (e) {
      navigation = "no access";
    }
    return {doc, navigation, length: history.length};
  };
  // A form of `html`, in the document, whose first form it is.
  const form = (html) => {
    const div = document.createElement("div");
    div.innerHTML = html;
    document.body.append(div);
    return div.querySelector("form");
  };
  // Submits the form, with `submitter` if any, into `iframe`, and gives what the frame shows once it has loaded.
  const post = async (iframe, html, submitter) => {
    const f = form(html);
    const loaded = landed(iframe);
    if (submitter) f.querySelector(submitter).click();
    else f.submit();
    const value = {loaded: await loaded, ...state(iframe)};
    f.parentNode.remove();
    return value;
  };

  // Bodies.
  const b = await frame("b");
  await run("urlencoded", () =>
    post(
      b,
      `<form method=post action=/urlencoded target=b><input name=a value="x y&amp;z=+%"><input name=b value="€ü">` +
        `<input name="c d" value=""><textarea name=e>line1&#10;line2&#13;line3&#13;&#10;line4</textarea></form>`,
    ),
  );
  await run("urlencoded_windows_1252", () =>
    post(b, `<form method=post action=/w1252 target=b accept-charset=windows-1252><input name=a value="€ü日本"></form>`),
  );
  await run("urlencoded_iso_2022_jp", () =>
    post(
      b,
      `<form method=post action=/iso2022jp target=b accept-charset=ISO-2022-JP><input name=a value="日本">` +
        `<input name=b value=x></form>`,
    ),
  );
  await run("urlencoded_usv", async () => {
    const f = form(`<form method=post action=/usv target=b><input name=a></form>`);
    f.elements.a.value = "x\uD800y";
    const named = document.createElement("input");
    named.name = "n\uDC00";
    named.value = "1";
    f.append(named);
    const loaded = landed(b);
    f.submit();
    const value = {loaded: await loaded, ...state(b)};
    f.parentNode.remove();
    return value;
  });
  await run("charset_field", () =>
    post(
      b,
      `<form method=post action=/charset target=b accept-charset=windows-1252><input type=hidden name=_charset_>` +
        `<input name=a value=1></form>`,
    ),
  );
  await run("empty", () => post(b, `<form method=post action=/empty target=b></form>`));
  await run("text_plain", () =>
    post(
      b,
      `<form method=post action=/text target=b enctype=text/plain><input name=a value="x=y">` +
        `<textarea name=b>line1&#10;line2</textarea><input name=c value="€"></form>`,
    ),
  );
  await run("text_plain_windows_1252_by_get", () =>
    post(
      b,
      `<form target=b action=/euro method=post enctype=text/plain accept-charset=windows-1252>` +
        `<input name=a value="€\u0080"><button id=s formmethod=get>s</button></form>`,
      "#s",
    ),
  );
  // A text/plain POST form whose formdata listener makes its method GET: the submission stays the POST it began as.
  await run("text_plain_post_that_a_formdata_listener_makes_a_get", async () => {
    const f = form(
      `<form method=post action=/text-get target=b enctype=text/plain><input name=a value="x y"><input name=b value="&"></form>`,
    );
    f.addEventListener("formdata", () => {
      f.method = "get";
    });
    const loaded = landed(b);
    f.submit();
    const value = {loaded: await loaded, ...state(b)};
    f.parentNode.remove();
    return value;
  });
  await run("multipart_fields", () =>
    post(
      b,
      `<form method=post action=/multipart target=b enctype=multipart/form-data><input name=a value=x>` +
        `<input name='quote"name' value=v><textarea name="nl&#10;name">l1&#10;l2&#13;l3</textarea></form>`,
    ),
  );
  await run("multipart_files", async () => {
    const f = form(
      `<form method=post action=/files target=b enctype=multipart/form-data><input type=file name=f multiple>` +
        `<input type=file name=empty><input name=after value=1></form>`,
    );
    const files = new DataTransfer();
    files.items.add(new File(["hello\r\nworld"], 'a"b\nc.txt', {type: "text/plain"}));
    files.items.add(new File([new Uint8Array([0, 1, 2, 255])], "bin", {type: ""}));
    f.elements.f.files = files.files;
    const loaded = landed(b);
    f.submit();
    const value = {loaded: await loaded, ...state(b)};
    f.parentNode.remove();
    return value;
  });
  await run("multipart_windows_1252", async () => {
    const f = form(
      `<form method=post action=/multipart1252 target=b enctype=multipart/form-data accept-charset=windows-1252>` +
        `<input name="ü€日" value="ü€日"><input type=file name=f><input type=hidden name=_charset_></form>`,
    );
    const files = new DataTransfer();
    files.items.add(new File(["x"], "ü€日.txt", {type: "text/plain"}));
    f.elements.f.files = files.files;
    const loaded = landed(b);
    f.submit();
    const value = {loaded: await loaded, ...state(b)};
    f.parentNode.remove();
    return value;
  });
  await run("formenctype", () =>
    post(
      b,
      `<form method=post action=/formenctype target=b><input name=a value=1>` +
        `<button id=s name=s value=v formenctype=text/plain>s</button></form>`,
      "#s",
    ),
  );
  await run("formmethod_post_of_a_get_form", () =>
    post(
      b,
      `<form method=get action=/formmethod target=b><input name=a value=1>` +
        `<button id=s formmethod=post formaction=/formmethod-post>s</button></form>`,
      "#s",
    ),
  );
  await run("formmethod_get_of_a_text_plain_post_form", () =>
    post(
      b,
      `<form method=post action=/formmethod-get target=b enctype=text/plain><input name=a value="x y">` +
        `<button id=s formmethod=get>s</button></form>`,
      "#s",
    ),
  );
  await run("image_submitter", () =>
    post(
      b,
      `<form method=post action=/image target=b><input name=a value=1><input id=s type=image name=img alt=i></form>`,
      "#s",
    ),
  );
  await run("formaction_with_a_query", () =>
    post(b, `<form method=post action="/query?q=1#frag" target=b><input name=a value=1></form>`),
  );
  b.remove();

  // The navigate event's formData, which runs the form's entry list again, so a second formdata event fires.
  for (const [name, method, submitter] of [
    ["navigate_event_of_a_post", "post", ""],
    ["navigate_event_of_a_get_form_s_formmethod_post", "get", "formmethod=post"],
    ["navigate_event_of_a_post_form_s_formmethod_get", "post", "formmethod=get"],
  ]) {
    await run(name, async () => {
      const iframe = await frame("n", "/doc-n");
      const events = [];
      iframe.contentWindow.navigation.addEventListener("navigate", (e) => {
        events.push([
          "navigate",
          e.navigationType,
          e.formData === null ? null : [...e.formData].map(([k, v]) => k + "=" + v),
          new URL(e.destination.url).pathname,
        ]);
      });
      const f = form(
        `<form method=${method} action=/navigate target=n><input name=a value=1>` +
          `<button id=s name=s value=v ${submitter}>s</button></form>`,
      );
      f.addEventListener("formdata", (e) => events.push(["formdata", [...e.formData].length]));
      const loaded = landed(iframe);
      f.querySelector("#s").click();
      const value = {loaded: await loaded, ...state(iframe), events};
      f.parentNode.remove();
      iframe.remove();
      return value;
    });
  }
  await run("navigate_event_canceled", async () => {
    const iframe = await frame("c", "/doc-c");
    iframe.contentWindow.navigation.addEventListener("navigate", (e) => e.preventDefault());
    const f = form(`<form method=post action=/canceled target=c><input name=a value=1></form>`);
    const loaded = landed(iframe, 1000);
    f.submit();
    const value = {loaded: await loaded, ...state(iframe)};
    f.parentNode.remove();
    iframe.remove();
    return value;
  });
  await run("navigate_event_of_a_post_in_the_form_s_own_frame", async () => {
    const iframe = await frame("own", "/doc-own");
    const events = [];
    const doc = iframe.contentDocument;
    iframe.contentWindow.navigation.addEventListener("navigate", (e) =>
      events.push(["navigate", e.formData === null ? null : [...e.formData].map(([k, v]) => k + "=" + v)]),
    );
    const div = doc.createElement("div");
    div.innerHTML = `<form method=post action=/own><input name=a value=1></form>`;
    doc.body.append(div);
    const f = div.querySelector("form");
    f.addEventListener("formdata", () => events.push(["formdata"]));
    const loaded = landed(iframe);
    f.submit();
    const value = {loaded: await loaded, ...state(iframe), events};
    iframe.remove();
    return value;
  });

  // Frames and targets.
  await run("post_into_a_frame_whose_navigation_waits", async () => {
    const iframe = await frame("w", "/doc-w");
    iframe.contentWindow.location.href = "/waiting";
    // The form posts once the server has the GET, which it answers a second later, so that the GET always reaches it.
    while (!(await log()).some((r) => r.path === "/waiting")) {
      await sleep(20);
    }
    const value = await post(iframe, `<form method=post action=/after-waiting target=w><input name=a value=1></form>`);
    iframe.remove();
    return value;
  });
  await run("two_posts_in_a_task", async () => {
    const iframe = await frame("t");
    const f = form(`<form method=post action=/twice target=t><input name=a value=1></form>`);
    const loaded = landed(iframe);
    f.submit();
    f.elements.a.value = "2";
    f.submit();
    const value = {loaded: await loaded, ...state(iframe)};
    f.parentNode.remove();
    iframe.remove();
    return value;
  });
  for (const rel of ["noopener", "noreferrer"]) {
    await run(`named_target_of_a_${rel}_form`, async () => {
      const iframe = await frame("rel-" + rel);
      const value = await post(
        iframe,
        `<form method=post rel=${rel} target=rel-${rel} action=/rel-${rel}><input name=a value=1></form>`,
      );
      iframe.remove();
      return value;
    });
  }
  // A form whose rel has noreferrer sends Referer and Origin as its document's policy makes them, as Chrome 157's
  // FormSubmission::Navigate() makes its request anew, without the SetNoReferrer() of Create().
  await run("referrer_of_a_noreferrer_form", async () => {
    const iframe = await frame("nref");
    const sent = [];
    for (const method of ["get", "post"]) {
      const before = (await log()).length;
      await post(
        iframe,
        `<form method=${method} rel=noreferrer target=nref action=/nref-${method}><input name=a value=1></form>`,
      );
      for (const r of (await log()).slice(before)) {
        sent.push([r.method, r.referer === location.href ? "page" : (r.referer ?? null)]);
      }
    }
    iframe.remove();
    return sent;
  });
  // A form's POST from a document whose referrer policy is no-referrer, which sends Origin: null.
  await run("post_from_a_no_referrer_document", async () => {
    const iframe = await frame("nr", "/page#nr");
    const doc = iframe.contentDocument;
    const meta = doc.createElement("meta");
    meta.name = "referrer";
    meta.content = "no-referrer";
    doc.head.append(meta);
    const div = doc.createElement("div");
    div.innerHTML = "<form method=post action=/no-referrer><input name=a value=1></form>";
    doc.body.append(div);
    const loaded = landed(iframe);
    div.querySelector("form").submit();
    const value = {loaded: await loaded, ...state(iframe)};
    iframe.remove();
    return value;
  });
  await run("post_to_a_data_url", async () => {
    const iframe = await frame("d");
    const value = await post(iframe, `<form method=post target=d action="data:text/html,<title>data</title>"></form>`);
    iframe.remove();
    return value;
  });
  await run("post_to_a_blob_url", async () => {
    const iframe = await frame("bl");
    const url = URL.createObjectURL(new Blob(["<title>blob</title>"], {type: "text/html"}));
    const value = await post(iframe, `<form method=post target=bl action="${url}"><input name=a value=1></form>`);
    iframe.remove();
    return value;
  });

  // Redirects, reloads and traversals.
  for (const code of ["303", "307"]) {
    await run(`redirected_by_${code}_then_reloaded`, async () => {
      const iframe = await frame("x" + code);
      const first = await post(
        iframe,
        `<form method=post action="/redirect?${code}" target=x${code}><input name=a value=1></form>`,
      );
      const loaded = landed(iframe);
      iframe.contentWindow.location.reload();
      const value = {first, loaded: await loaded, ...state(iframe)};
      iframe.remove();
      return value;
    });
  }
  for (const how of ["location", "navigation", "history"]) {
    await run(`reload_by_${how}`, async () => {
      const iframe = await frame("r-" + how);
      await post(iframe, `<form method=post action="/reload-${how}" target=r-${how}><input name=a value=1></form>`);
      const loaded = landed(iframe);
      if (how === "location") iframe.contentWindow.location.reload();
      else if (how === "navigation") iframe.contentWindow.navigation.reload();
      else iframe.contentWindow.history.go(0);
      const value = {loaded: await loaded, ...state(iframe)};
      iframe.remove();
      return value;
    });
  }
  for (const kind of ["plain", "nostore", "maxage"]) {
    await run(`back_and_forward_${kind}`, async () => {
      const iframe = await frame("h-" + kind);
      await post(iframe, `<form method=post action="/back?${kind}" target=h-${kind}><input name=a value=1></form>`);
      let loaded = landed(iframe);
      iframe.contentWindow.location.href = `/next?${kind}`;
      await loaded;
      loaded = landed(iframe);
      history.back();
      const back = {loaded: await loaded, ...state(iframe)};
      loaded = landed(iframe);
      history.forward();
      const forward = {loaded: await loaded, ...state(iframe)};
      iframe.remove();
      return {back, forward};
    });
  }
  await run("back_then_reload", async () => {
    const iframe = await frame("br");
    await post(iframe, `<form method=post action="/back-reload?maxage" target=br><input name=a value=1></form>`);
    let loaded = landed(iframe);
    iframe.contentWindow.location.href = "/next-br";
    await loaded;
    loaded = landed(iframe);
    history.back();
    await loaded;
    loaded = landed(iframe);
    iframe.contentWindow.location.reload();
    const value = {loaded: await loaded, ...state(iframe)};
    iframe.remove();
    return value;
  });
  await run("back_to_a_fragment_of_a_post", async () => {
    const iframe = await frame("fr");
    await post(iframe, `<form method=post action="/fragment?maxage" target=fr><input name=a value=1></form>`);
    iframe.contentWindow.location.hash = "x";
    await sleep(100);
    let loaded = landed(iframe);
    iframe.contentWindow.location.href = "/next-fr";
    await loaded;
    loaded = landed(iframe);
    history.back();
    const value = {loaded: await loaded, ...state(iframe)};
    iframe.remove();
    return value;
  });
  // A reload after a navigation within a POST's document: one to a fragment keeps the POST, and pushState() makes the
  // document's method GET.
  for (const how of ["fragment", "push_state"]) {
    await run(`reload_after_a_${how}_in_a_post`, async () => {
      const iframe = await frame("w-" + how);
      await post(iframe, `<form method=post action="/within-${how}" target=w-${how}><input name=a value=1></form>`);
      if (how === "fragment") iframe.contentWindow.location.hash = "x";
      else iframe.contentWindow.history.pushState(null, "", `/within-${how}?pushed`);
      await sleep(100);
      const loaded = landed(iframe);
      iframe.contentWindow.location.reload();
      const value = {loaded: await loaded, ...state(iframe)};
      iframe.remove();
      return value;
    });
  }
  // A reload after the parent's document.open() of a POST's document, which gives the document the parent's URL and
  // leaves its entry, whose POST goes again to the entry's URL, as Blink's HistoryItem::GenerateResourceRequest() has it.
  await run("reload_after_the_parent_opens_a_post_s_document", async () => {
    const iframe = await frame("op");
    await post(iframe, `<form method=post action="/opened" target=op><input name=a value=1></form>`);
    const doc = iframe.contentDocument;
    doc.open();
    doc.write("<title>opened</title>");
    doc.close();
    const url = iframe.contentWindow.location.pathname;
    await sleep(100);
    const loaded = landed(iframe);
    iframe.contentWindow.location.reload();
    const value = {url, loaded: await loaded, ...state(iframe)};
    iframe.remove();
    return value;
  });
  // A reload after a javascript: URL's result replaced a POST's document.
  await run("reload_after_a_javascript_url_replaces_a_post_s_document", async () => {
    const iframe = await frame("js");
    await post(iframe, `<form method=post action="/replaced" target=js><input name=a value=1></form>`);
    const replaced = landed(iframe);
    iframe.contentWindow.location.href = "javascript:'<title>replaced</title>'";
    const first = {loaded: await replaced, ...state(iframe)};
    const loaded = landed(iframe);
    iframe.contentWindow.location.reload();
    const value = {first, loaded: await loaded, ...state(iframe)};
    iframe.remove();
    return value;
  });
  // A reload of a POST's document whose response has a validator, plainly and after a javascript: URL's result
  // replaced the document, with each POST's If-None-Match from the server's record, which Chrome 157 sends with
  // neither reload.
  for (const how of ["plain", "replaced"]) {
    await run(`reload_of_a_validated_post_${how}`, async () => {
      const before = (await log()).length;
      const iframe = await frame("v-" + how);
      await post(
        iframe,
        `<form method=post action="/validated-${how}?etag" target=v-${how}><input name=a value=1></form>`,
      );
      if (how === "replaced") {
        const replaced = landed(iframe);
        iframe.contentWindow.location.href = "javascript:'<title>replaced</title>'";
        await replaced;
      }
      const loaded = landed(iframe);
      iframe.contentWindow.location.reload();
      const value = {loaded: await loaded, ...state(iframe)};
      value.validators = (await log())
        .slice(before)
        .filter((r) => r.method === "POST")
        .map((r) => r.if_none_match ?? null);
      iframe.remove();
      return value;
    });
  }
  // A reload of a POST's document whose policy's form-action is 'none': Chrome's browser checks a reload that sends
  // the body again as a form's resubmission whose initiator is the document itself, so nothing goes, and the document
  // hears of the violation.
  await run("reload_of_a_post_s_document_whose_form_action_is_none", async () => {
    const iframe = await frame("fa");
    await post(iframe, `<form method=post action="/form-action?none" target=fa><input name=a value=1></form>`);
    const violations = [];
    iframe.contentDocument.addEventListener("securitypolicyviolation", (e) => violations.push(e.effectiveDirective));
    const loaded = landed(iframe, 1000);
    iframe.contentWindow.location.reload();
    const value = {loaded: await loaded, violations, ...state(iframe)};
    iframe.remove();
    return value;
  });
  // A frame whose parent and grandparent are both at /page: Chrome's browser cancels a GET of /page there, as the
  // frame would embed its own URL a third time, and lets a form's POST to it go.
  for (const method of ["get", "post"]) {
    await run(`${method}_under_two_documents_at_its_url`, async () => {
      const child = await frame("self-" + method, "/page#child");
      const doc = child.contentDocument;
      const grandchild = doc.createElement("iframe");
      grandchild.name = "in";
      doc.body.append(grandchild);
      const loaded = landed(grandchild);
      if (method === "get") {
        grandchild.src = "/page";
      } else {
        const div = doc.createElement("div");
        div.innerHTML = "<form method=post action=/page target=in><input name=a value=1></form>";
        doc.body.append(div);
        div.querySelector("form").submit();
      }
      const value = {loaded: await loaded, ...state(grandchild)};
      child.remove();
      return value;
    });
  }
  // Last, as Chrome's POST into an object's frame makes an entry in the session history, which a Page's does not.
  await run("post_into_an_object_s_frame", async () => {
    const div = document.createElement("div");
    div.innerHTML = `<object name=o type=text/html data=/doc-o></object>`;
    document.body.append(div);
    const object = div.firstChild;
    await new Promise((resolve) => object.addEventListener("load", resolve, {once: true}));
    await sleep(100);
    const f = form(`<form method=post target=o action=/object><input name=a value=1></form>`);
    const loaded = landed(object, 1500);
    f.submit();
    const value = {loaded: await loaded, doc: object.contentDocument ? object.contentDocument.title : "no document"};
    f.parentNode.remove();
    div.remove();
    return value;
  });
  return JSON.stringify(cases);
})();
