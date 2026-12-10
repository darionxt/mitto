// Files and the DataTransfer data model, which tests/test_page_file_lists.py runs in the Page program and compares with
// what Chrome 157 gave for the same script on the same markup, in tests/data/file_list_cases.json: FileList, an input's
// files and their value, a copy's files, a structured clone of a FileList, and a DataTransfer that a script made, with
// its items, types, data and files. Its value is the record as JSON, each case's value or error by name.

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
  const run = (name, f) => {
    try {
      cases[name] = show(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const runAsync = async (name, f) => {
    try {
      cases[name] = show(await f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const $ = (id) => document.getElementById(id);
  const file = (name, text = "data", type = "text/plain") => new File([text], name, { type, lastModified: 1e12 });
  const names = (list) => Array.from(list, (f) => `${f.name}:${f.type}:${f.size}`).join(",");
  const listOf = (...files) => {
    const transfer = new DataTransfer();
    for (const f of files) transfer.items.add(f);
    return transfer.files;
  };
  const tick = () => new Promise((resolve) => setTimeout(resolve, 0));

  // FileList.
  run("FileList: no constructor", () => new FileList());
  run("FileList: an empty input's", () => {
    const list = $("f1").files;
    return [show(list), list.length, show(list.item(0)), show(list[0]), list === $("f1").files].join(",");
  });
  run("FileList: other types have none", () =>
    ["text", "hidden", "checkbox", "image"].map((type) => {
      const input = document.createElement("input");
      input.type = type;
      return show(input.files);
    }).join(","),
  );
  run("FileList: members", () => {
    const list = listOf(file("a.txt"), file("b.png", "xyz", "image/png"));
    return [list.length, names(list), show(list.item(5)), show(list[1]), Object.keys(list).join("|"),
      "item" in list, 1 in list, 2 in list].join(",");
  });

  // An input's files.
  run("files: setting a FileList", () => {
    const input = document.createElement("input");
    input.type = "file";
    const list = listOf(file("a.txt"), file("b.txt"));
    input.files = list;
    return [input.files === list, input.files.length, input.value].join(",");
  });
  run("files: setting null changes nothing", () => {
    const input = document.createElement("input");
    input.type = "file";
    input.files = listOf(file("a.txt"));
    input.files = null;
    return [input.files.length, input.value].join(",");
  });
  run("files: setting something else throws", () => {
    const input = document.createElement("input");
    input.type = "file";
    input.files = [file("a.txt")];
    return input.files.length;
  });
  run("files: setting them on another type", () => {
    const input = document.createElement("input");
    input.files = listOf(file("a.txt"));
    return show(input.files);
  });
  run("files: an empty value empties the list in place", () => {
    const input = document.createElement("input");
    input.type = "file";
    const transfer = new DataTransfer();
    transfer.items.add(file("a.txt"));
    const list = transfer.files;
    input.files = list;
    input.value = "";
    return [input.files === list, list.length, transfer.files.length, transfer.items.length, input.value].join(",");
  });
  run("files: the value of no files is empty", () => {
    const input = document.createElement("input");
    input.type = "file";
    input.files = listOf();
    return JSON.stringify(input.value);
  });
  run("files: a change of type drops them", () => {
    const input = document.createElement("input");
    input.type = "file";
    const list = listOf(file("a.txt"));
    input.files = list;
    input.type = "text";
    const text = show(input.files);
    input.type = "file";
    return [text, input.files === list, input.files.length, JSON.stringify(input.value)].join(",");
  });
  run("files: a copy has copies of them", () => {
    const input = document.createElement("input");
    input.type = "file";
    const list = listOf(file("a.txt", "abc"));
    input.files = list;
    const copy = input.cloneNode();
    return [copy.files === list, copy.files.length, copy.files[0] === list[0], names(copy.files),
      copy.files[0].lastModified, copy.value].join(",");
  });
  run("files: a required input is valid with a file", () => {
    const input = document.createElement("input");
    input.type = "file";
    input.required = true;
    document.body.appendChild(input);
    try {
      const states = [input.matches(":invalid")];
      input.files = listOf(file("a.txt"));
      states.push(input.matches(":invalid"), input.matches(":valid"));
      input.value = "";
      states.push(input.matches(":invalid"));
      return states.join(",");
    } finally {
      input.remove();
    }
  });
  run("files: the parser's input", () => [$("f1").files.length, JSON.stringify($("f1").value), show($("t1").files)].join(","));

  // A structured clone.
  run("clone: a FileList", () => {
    const list = listOf(file("a.txt", "abc"), file("b.png", "xyzw", "image/png"));
    const copy = structuredClone(list);
    return [show(copy), copy === list, copy.length, names(copy), copy[0] === list[0], copy[0].lastModified,
      copy instanceof FileList].join(",");
  });
  run("clone: an empty FileList", () => {
    const copy = structuredClone(listOf());
    return [show(copy), copy.length].join(",");
  });
  await runAsync("clone: a FileList's files keep their bytes", async () => {
    const copy = structuredClone(listOf(file("a.txt", "abc")));
    return await copy[0].text();
  });

  // DataTransfer.
  run("DataTransfer: a new one", () => {
    const transfer = new DataTransfer();
    return [transfer.dropEffect, transfer.effectAllowed, JSON.stringify(transfer.types), transfer.items.length,
      transfer.files.length, transfer.items === transfer.items, transfer.files === transfer.files,
      show(transfer.items)].join(",");
  });
  run("DataTransfer: dropEffect and effectAllowed stay none", () => {
    const transfer = new DataTransfer();
    transfer.dropEffect = "copy";
    transfer.effectAllowed = "all";
    return [transfer.dropEffect, transfer.effectAllowed].join(",");
  });
  run("DataTransfer: setDragImage", () => {
    const transfer = new DataTransfer();
    return show(transfer.setDragImage(document.body, 1, 2));
  });
  run("DataTransfer: setDragImage of null", () => new DataTransfer().setDragImage(null, 0, 0));
  run("DataTransfer: setData, getData and types", () => {
    const transfer = new DataTransfer();
    transfer.setData("text", "hello");
    transfer.setData(" TEXT/HTML ", "<b>x</b>");
    transfer.setData("Application/X-Custom", "c");
    transfer.setData("text/plain; charset=utf-8", "again");
    return JSON.stringify([transfer.types, transfer.getData("text/plain"), transfer.getData("TEXT"),
      transfer.getData("text/html"), transfer.getData("application/x-custom"), transfer.getData("missing")]);
  });
  run("DataTransfer: url reads the first URL", () => {
    const transfer = new DataTransfer();
    transfer.setData("text/uri-list", "# comment\r\n\r\n  not a url  \nHTTP://A.example:80/p q\nhttp://b.example/\n");
    return JSON.stringify([transfer.getData("url"), transfer.getData("URL"), transfer.getData("text/uri-list")]);
  });
  run("DataTransfer: url parses as Blink's URLs do", () => {
    const transfer = new DataTransfer();
    const urls = [];
    for (const list of ["\u0001data:t\rX", "\tHTTP://h\u00e9.example/\u00a0x", "javascript:a\tb"]) {
      transfer.setData("url", list);
      urls.push(transfer.getData("url"));
    }
    return JSON.stringify(urls);
  });
  run("DataTransfer: url of none", () => {
    const transfer = new DataTransfer();
    transfer.setData("url", "relative/path\n#x");
    return JSON.stringify([transfer.getData("url"), transfer.types]);
  });
  run("DataTransfer: types stay the same array until a change", () => {
    const transfer = new DataTransfer();
    const before = transfer.types;
    const same = before === transfer.types;
    transfer.setData("text", "a");
    const after = transfer.types;
    return [same, before === after, after === transfer.types, Object.isFrozen(after), JSON.stringify(after)].join(",");
  });
  run("DataTransfer: clearData", () => {
    const transfer = new DataTransfer();
    transfer.setData("text", "a");
    transfer.setData("text/html", "b");
    transfer.items.add(file("f.txt"));
    transfer.clearData("TEXT");
    const one = JSON.stringify(transfer.types);
    transfer.clearData();
    return [one, JSON.stringify(transfer.types), transfer.files.length, transfer.items.length].join(" ");
  });
  run("DataTransfer: files follow the items", () => {
    const transfer = new DataTransfer();
    const files = transfer.files;
    transfer.items.add(file("a.txt"));
    transfer.items.add("s", "text/plain");
    transfer.items.add(file("b.txt"));
    const two = [files.length, files === transfer.files, names(files)].join(",");
    transfer.items.remove(0);
    return two + " " + [files.length, names(files), JSON.stringify(transfer.types)].join(",");
  });

  // DataTransferItemList and DataTransferItem.
  run("items: add a string", () => {
    const transfer = new DataTransfer();
    const item = transfer.items.add("hello", "Text/HTML");
    return [show(item), item.kind, item.type, JSON.stringify(transfer.types), transfer.getData("text/html"),
      transfer.getData("Text/HTML")].join(",");
  });
  run("items: add a type twice", () => {
    const transfer = new DataTransfer();
    transfer.items.add("a", "text/plain");
    return transfer.items.add("b", "text/plain");
  });
  run("items: add a type twice in another case", () => {
    const transfer = new DataTransfer();
    transfer.items.add("a", "text/plain");
    const item = transfer.items.add("b", "TEXT/PLAIN");
    return [show(item), transfer.items.length, JSON.stringify(transfer.types)].join(",");
  });
  run("items: add a file", () => {
    const transfer = new DataTransfer();
    const f = file("p.png", "xyz", "image/png");
    const item = transfer.items.add(f);
    return [item.kind, item.type, item.getAsFile() === f, show(item.getAsString(null)), transfer.items.length,
      JSON.stringify(transfer.types)].join(",");
  });
  run("items: add with one argument that is no file", () => new DataTransfer().items.add("x"));
  run("items: indexed and removed", () => {
    const transfer = new DataTransfer();
    transfer.items.add("a", "text/a");
    transfer.items.add("b", "text/b");
    transfer.items.add("c", "text/c");
    const first = transfer.items[0];
    const again = transfer.items[0];
    transfer.items.remove(1);
    transfer.items.remove(9);
    return [first === again, first.type, show(transfer.items[2]), transfer.items.length,
      JSON.stringify(transfer.types), Object.keys(transfer.items).join("|")].join(",");
  });
  run("items: clear", () => {
    const transfer = new DataTransfer();
    transfer.items.add("a", "text/a");
    transfer.items.add(file("f.txt"));
    transfer.items.clear();
    return [transfer.items.length, transfer.files.length, JSON.stringify(transfer.types)].join(",");
  });
  run("items: getAsFile of a string", () => {
    const transfer = new DataTransfer();
    return show(transfer.items.add("a", "text/a").getAsFile());
  });
  await runAsync("items: getAsString calls back in a task", async () => {
    const transfer = new DataTransfer();
    transfer.items.add("hello", "text/plain");
    transfer.items.add(file("f.txt"));
    const log = [];
    transfer.items[0].getAsString(function (data) {
      log.push(`string ${data} ${this === undefined ? "undefined" : show(this)} ${arguments.length}`);
    });
    transfer.items[1].getAsString(() => log.push("file"));
    Promise.resolve().then(() => log.push("microtask"));
    log.push("sync");
    await tick();
    await tick();
    return log.join(";");
  });
  await runAsync("items: getAsString after a change", async () => {
    const transfer = new DataTransfer();
    transfer.items.add("old", "text/plain");
    const log = [];
    transfer.items[0].getAsString((data) => log.push(data));
    transfer.items.clear();
    transfer.items.add("new", "text/plain");
    await tick();
    await tick();
    return log.join(";");
  });

  return JSON.stringify(cases);
})();
