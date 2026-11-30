// What document.applets holds, which tests/test_page_reachable_objects.py runs in the Page program and compares with
// what Chrome 157 gave for the same script, in tests/data/document_applets_cases.json. Chrome keeps an object that
// contains a Java applet in it, by its type or a param child's, where the HTML Standard's collection is always empty.
// Its value is the record as JSON, each case's value or error by name: mostly the IDs of what the collection holds,
// in order, while some markup is in the document.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "object" || typeof value === "function") return Object.prototype.toString.call(value);
    return typeof value + ":" + String(value);
  };
  const cases = {};
  const run = (name, f) => {
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const ids = (collection) => Array.from(collection, (element) => element.id || element.nodeName).join(",");
  // What the collection holds while `markup` is in a div of the document.
  const holding = (markup) => {
    const div = document.createElement("div");
    div.innerHTML = markup;
    document.body.appendChild(div);
    const answer = ids(document.applets);
    div.remove();
    return answer;
  };
  const java = "application/x-java-applet";

  run("empty", () => document.applets.length);
  run("the same object", () => document.applets === document.applets);
  run("its class", () => Object.prototype.toString.call(document.applets));

  run("type applet", () => holding(`<object id=a type=${java}></object>`));
  run("type bean", () => holding("<object id=a type=application/x-java-bean></object>"));
  run("type vm", () => holding("<object id=a type=application/x-java-vm></object>"));
  run("type with a version", () => holding(`<object id=a type='${java};version=1.8'></object>`));
  run("type that only starts with one", () => holding(`<object id=a type=${java}foo></object>`));
  run("type in upper case", () => holding(`<object id=a type=${java.toUpperCase()}></object>`));
  run("type after a space", () => holding(`<object id=a type=' ${java}'></object>`));
  run("type of another plugin", () => holding("<object id=a type=application/x-shockwave-flash></object>"));
  run("no type, a jar", () => holding("<object id=a data=x.jar></object>"));
  run("a java classid", () => holding("<object id=a classid='java:Foo.class'></object>"));

  run("param type", () => holding(`<object id=a><param name=type value=${java}></object>`));
  run("param TYPE", () => holding("<object id=a><param name=TYPE value=application/x-java-vm></object>"));
  run("param of another name", () => holding(`<object id=a><param name=code value=${java}></object>`));
  run("param in a div", () => holding(`<object id=a><div><param name=type value=${java}></div></object>`));
  run("param value after a space", () => holding(`<object id=a><param name=type value=' ${java}'></object>`));
  run("param of no value", () => holding("<object id=a><param name=type></object>"));

  run("java object in a plain one", () => holding(`<object id=outer><object id=inner type=${java}></object></object>`));
  run("plain object in a java one", () => holding(`<object id=outer type=${java}><object id=inner></object></object>`));
  run("param two objects down", () =>
    holding("<object id=o1><object id=o2><param name=type value=application/x-java-bean></object></object>"));
  run("java object in a div of a plain one", () =>
    holding(`<object id=outer><div><object id=inner type=${java}></object></div></object>`));
  run("two, in tree order", () =>
    holding(`<object id=b type=${java}></object><p><object id=c type=application/x-java-vm></object></p>`));

  run("an applet element", () => holding("<applet id=a code=Foo.class></applet>"));
  run("an embed of java", () => holding(`<embed id=a type=${java}>`));
  run("an object of another namespace", () => {
    const object = document.createElementNS("http://www.w3.org/2000/svg", "object");
    object.setAttribute("type", java);
    object.id = "svg";
    document.body.appendChild(object);
    const answer = ids(document.applets);
    object.remove();
    return answer;
  });
  run("an HTML OBJECT in upper case", () => {
    const object = document.createElementNS("http://www.w3.org/1999/xhtml", "OBJECT");
    object.setAttribute("type", java);
    object.id = "upper";
    document.body.appendChild(object);
    const answer = ids(document.applets);
    object.remove();
    return answer;
  });
  run("a type of another namespace", () => {
    const object = document.createElement("object");
    object.setAttributeNS("urn:x", "type", java);
    object.id = "ns-type";
    document.body.appendChild(object);
    const answer = ids(document.applets);
    object.remove();
    return answer;
  });
  run("a detached object", () => {
    const object = document.createElement("object");
    object.type = java;
    return ids(document.applets);
  });
  run("an object in a shadow tree", () => {
    const host = document.createElement("div");
    document.body.appendChild(host);
    host.attachShadow({ mode: "open" }).innerHTML = `<object id=s type=${java}></object>`;
    const answer = ids(document.applets);
    host.remove();
    return answer;
  });
  run("an object in a template", () => holding(`<template><object id=t type=${java}></object></template>`));

  run("live, by type", () => {
    const object = document.createElement("object");
    object.id = "live";
    document.body.appendChild(object);
    const applets = document.applets;
    const lengths = [applets.length];
    object.setAttribute("type", java);
    lengths.push(applets.length);
    object.type = "text/html";
    lengths.push(applets.length);
    object.setAttribute("type", java);
    object.removeAttribute("type");
    lengths.push(applets.length);
    object.remove();
    return lengths.join(",");
  });
  run("live, by a param", () => {
    const object = document.createElement("object");
    object.id = "live-param";
    const param = document.createElement("param");
    param.name = "type";
    object.appendChild(param);
    document.body.appendChild(object);
    const applets = document.applets;
    const lengths = [applets.length];
    param.value = java;
    lengths.push(applets.length);
    param.name = "code";
    lengths.push(applets.length);
    param.name = "type";
    lengths.push(applets.length);
    param.remove();
    lengths.push(applets.length);
    object.append(param);
    lengths.push(applets.length);
    object.remove();
    return lengths.join(",");
  });
  run("live, by an object child", () => {
    const outer = document.createElement("object");
    outer.id = "live-outer";
    document.body.appendChild(outer);
    const applets = document.applets;
    const inner = document.createElement("object");
    inner.id = "live-inner";
    outer.appendChild(inner);
    const lengths = [ids(applets)];
    inner.type = java;
    lengths.push(ids(applets));
    inner.remove();
    lengths.push(ids(applets));
    outer.remove();
    return lengths.join("|");
  });

  run("by name and ID", () => {
    const div = document.createElement("div");
    div.innerHTML = `<object id=byid type=${java}></object><object name=byname type=${java}></object>`;
    document.body.appendChild(div);
    const answer = [document.applets.namedItem("byid")?.id, document.applets.namedItem("byname")?.name,
                    document.applets.byid?.id, document.applets[0]?.id, document.applets.item(1)?.name,
                    Object.getOwnPropertyNames(document.applets).join(" ")].join(",");
    div.remove();
    return answer;
  });
  run("with the other collections", () => {
    const div = document.createElement("div");
    div.innerHTML = `<object id=together type=${java}></object>`;
    document.body.appendChild(div);
    const answer = [document.applets.length, document.embeds.length, document.plugins.length,
                    document.all.together === document.applets[0], document.together === document.applets[0]].join(",");
    div.remove();
    return answer;
  });
  run("another HTML document", () => {
    const other = document.implementation.createHTMLDocument("");
    other.body.innerHTML = `<object id=other type=${java}></object>`;
    return ids(other.applets) + "|" + ids(document.applets);
  });
  run("an XHTML document", () => {
    const other = new DOMParser().parseFromString(
      "<html xmlns='http://www.w3.org/1999/xhtml'><body><object id='x' type='application/x-java-applet'/>" +
        "<object id='y'><param name='type' value='application/x-java-vm'/></object></body></html>",
      "application/xhtml+xml");
    return ids(other.applets) + "|" + other.documentElement.nodeName;
  });
  run("an XML document", () => {
    const other = document.implementation.createDocument(null, "root");
    const object = other.createElementNS("http://www.w3.org/1999/xhtml", "object");
    object.setAttribute("type", "application/x-java-applet");
    object.id = "xml";
    other.documentElement.appendChild(object);
    return ids(other.applets);
  });
  return JSON.stringify(cases);
})();
