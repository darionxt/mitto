// The "specified value" warnings of input types that a script's changes give, which
// tests/test_page_input_value_warnings.py runs in a Page that a Session opened at
// tests/data/input_value_warnings_page.html and compares with what Chrome 157 added to the console
// for the same page and script, in tests/data/input_value_warnings_cases.json. Each value that may
// warn names its case, so a warning says which case gave it. Cases named "styled_" are for an
// input that has a computed style, which a Page lacks, and those named "frame_" run only where the
// document can have frames. Its value is a promise of the cases run.

(async () => {
  const ran = [];
  const run = (name, f) => {
    ran.push(name);
    f();
  };
  const input = (type) => {
    const element = document.createElement("input");
    if (type !== undefined) element.type = type;
    return element;
  };

  // A type's change reads the value content attribute, whatever the element's style.
  run("attribute_then_type", () => {
    const element = input();
    element.setAttribute("value", "x:attribute_then_type");
    element.type = "number";
  });
  run("type_then_attribute", () => input("number").setAttribute("value", "x:type_then_attribute"));
  run("type_then_value", () => {
    input("number").value = "x:type_then_value";
  });
  run("type_then_default_value", () => {
    input("number").defaultValue = "x:type_then_default_value";
  });
  run("text_to_each_type", () => {
    for (const type of ["number", "range", "color", "date", "datetime-local", "month", "time", "week", "email", "url"]) {
      const element = input();
      element.setAttribute("value", "x:text_to_" + type);
      element.type = type;
    }
  });
  run("checkbox_to_number", () => {
    const element = input("checkbox");
    element.setAttribute("value", "x:checkbox_to_number");
    element.type = "number";
  });
  run("checkbox_to_color_without_value", () => {
    input("checkbox").type = "color";
  });
  run("hidden_to_date_without_value", () => {
    input("hidden").type = "date";
  });
  run("file_to_number", () => {
    const element = input("file");
    element.setAttribute("value", "x:file_to_number");
    element.type = "number";
  });
  run("number_to_checkbox", () => {
    const element = input("number");
    element.value = "5";
    element.setAttribute("value", "x:number_to_checkbox");
    element.type = "checkbox";
  });
  run("dirty_then_type", () => {
    const element = input();
    element.value = "dirty";
    element.setAttribute("value", "x:dirty_then_type");
    element.type = "number";
  });
  run("same_type_in_upper_case", () => {
    const element = input("number");
    element.setAttribute("value", "x:same_type_in_upper_case");
    element.type = "NUMBER";
  });
  run("color_red_then_type", () => {
    const element = input();
    element.setAttribute("value", "red");
    element.type = "color";
  });
  run("connected_type_change", () => {
    const element = input();
    element.setAttribute("value", "x:connected_type_change");
    document.body.append(element);
    element.type = "number";
    element.remove();
  });

  // Parsing makes the type with the value content attribute.
  run("inner_html", () => {
    document.createElement("div").innerHTML = '<input type="number" value="x:inner_html">';
  });
  run("insert_adjacent_html", () => {
    const div = document.createElement("div");
    div.insertAdjacentHTML("beforeend", '<input type="date" value="x:insert_adjacent_html">');
  });
  run("contextual_fragment", () => {
    document.createRange().createContextualFragment('<input type="time" value="x:contextual_fragment">');
  });
  // Chrome's fast fragment parser gives up at the table and the full parser parses it all again, so
  // the input warns twice in Chrome and once in a Page, which parses a fragment once.
  run("fast_path_fallback", () => {
    document.createElement("div").innerHTML = '<input type="number" value="x:fast_path_fallback"><table></table>';
  });
  // A copy's type reads a value content attribute that comes first, as Blink's
  // Element::CloneAttributesFrom() tells the copy of each attribute in turn.
  run("clone_value_before_type", () => {
    const element = input();
    element.setAttribute("value", "x:clone_value_before_type");
    element.type = "number";
    element.cloneNode();
  });
  run("clone_type_before_value", () => {
    const element = input("number");
    element.setAttribute("value", "x:clone_type_before_value");
    element.cloneNode();
  });
  run("clone_deep", () => {
    const div = document.createElement("div");
    div.innerHTML = '<input value="x:clone_deep" type="date"><input type="date" value="x:clone_deep_type_first">';
    div.cloneNode(true);
  });
  run("clone_value_before_text_type", () => {
    const element = input();
    element.setAttribute("value", "x:clone_value_before_text_type");
    element.type = "text";
    element.cloneNode();
  });
  run("clone_value_before_checkbox_type", () => {
    const element = input();
    element.setAttribute("value", "x:clone_value_before_checkbox_type");
    element.type = "checkbox";
    element.cloneNode();
  });
  run("import_node_from_template", () => {
    const template = document.createElement("template");
    template.innerHTML =
      '<input value="x:import_node_from_template" type="week"><input type="week" value="x:import_node_type_first">';
    document.importNode(template.content, true);
  });
  // A later value content attribute counts when the bits that the names of the attributes up to the
  // type attribute, and the class names before it, add to the copy's bloom filter cover value's, as
  // name's with type's do, and those of class c13, of é21 and of ā0, as Chrome for Testing showed.
  const cloneAfter = (name, attributes, owner = document) =>
    run(name, () => {
      const element = owner.createElement("input");
      for (const [attribute, value] of attributes) element.setAttribute(attribute, value);
      element.setAttribute("type", "number");
      element.setAttribute("value", "x:" + name);
      element.cloneNode();
    });
  cloneAfter("clone_after_name", [["name", "n"]]);
  cloneAfter("clone_after_id", [["id", "n"]]);
  cloneAfter("clone_after_class", [["class", "c13"]]);
  cloneAfter("clone_after_other_class", [["class", "c14"]]);
  cloneAfter("clone_after_upper_case_class", [["class", "C13"]]);
  cloneAfter("clone_after_classes", [["class", " z\tc13 "]]);
  cloneAfter("clone_after_latin1_name", [["\u00e921", ""]]);
  cloneAfter("clone_after_other_latin1_name", [["\u00e922", ""]]);
  cloneAfter("clone_after_wide_name", [["\u01010", ""]]);
  cloneAfter("clone_after_wide_class", [["class", "\u01010"]]);
  run("clone_class_after_type", () => {
    const element = input("number");
    element.setAttribute("class", "c13");
    element.setAttribute("value", "x:clone_class_after_type");
    element.cloneNode();
  });

  // A frame's about:blank is in quirks mode, whose class names fold to lower case, and a window whose
  // frame was removed adds nothing to a console. The Page program's command line has no frames.
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const framed = frame.contentDocument;
  if (framed) {
    cloneAfter("frame_clone_after_upper_case_class", [["class", "C13"]], framed);
    run("frame_type_change", () => {
      const element = framed.createElement("input");
      element.setAttribute("value", "x:frame_type_change");
      element.type = "number";
    });
    const kept = framed.createElement("input");
    kept.setAttribute("value", "x:frame_removed");
    frame.remove();
    run("frame_removed", () => {
      kept.type = "number";
    });
  } else {
    frame.remove();
  }

  // A document without a window adds nothing to a console.
  run("template_inner_html", () => {
    document.createElement("template").innerHTML = '<input type="number" value="x:template_inner_html">';
  });
  run("dom_parser", () => {
    new DOMParser().parseFromString('<input type="number" value="x:dom_parser">', "text/html");
  });
  run("created_document", () => {
    const created = document.implementation.createHTMLDocument("");
    created.body.innerHTML = '<input type="number" value="x:created_document">';
    const element = created.createElement("input");
    element.setAttribute("value", "x:created_document_type");
    element.type = "number";
  });
  run("adopted_from_created_document", () => {
    const created = document.implementation.createHTMLDocument("");
    created.body.innerHTML = '<input type="number" value="x:adopted_from_created_document">';
    const element = document.adoptNode(created.body.firstChild);
    element.type = "month";
  });

  // A value that a script sets warns only for an input with a computed style that is not hidden.
  const connected = (type, style) => {
    const element = input(type);
    if (style) element.setAttribute("style", style);
    document.body.append(element);
    return element;
  };
  run("connected_value_in_the_same_task", () => {
    connected("number").value = "x:connected_value_in_the_same_task";
  });
  await new Promise((resolve) => setTimeout(resolve, 0));
  run("styled_value", () => {
    const element = connected("number");
    element.offsetWidth;
    element.value = "x:styled_value";
  });
  run("styled_attribute", () => {
    const element = connected("date");
    element.offsetWidth;
    element.setAttribute("value", "x:styled_attribute");
  });
  run("styled_value_as_number", () => {
    const element = connected("number");
    element.offsetWidth;
    element.valueAsNumber = 3;
  });
  run("visibility_hidden_value", () => {
    const element = connected("number", "visibility: hidden");
    element.offsetWidth;
    element.value = "x:visibility_hidden_value";
  });
  run("display_none_value", () => {
    const element = connected("number", "display: none");
    element.offsetWidth;
    element.value = "x:display_none_value";
  });
  run("hidden_attribute_value", () => {
    const element = connected("number");
    element.hidden = true;
    element.offsetWidth;
    element.value = "x:hidden_attribute_value";
  });
  run("removed_after_style_value", () => {
    const element = connected("number");
    element.offsetWidth;
    element.remove();
    element.value = "x:removed_after_style_value";
  });
  return ran.join(",");
})()
