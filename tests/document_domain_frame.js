// The script of each frame of tests/document_domain_cases.js and tests/document_domain_settings_cases.js: it tells its
// parent that it has loaded, and answers the requests of the window that asks: set document.domain, read it, name its
// window, touch another window's document, its parent's or one of its parent's frames, as the page names them, which it
// reads again where nothing catches it if it fails, read its window's marker, read Notification.permission, make a
// frame of its own, with a name, once it has loaded, find its frame by a name, set document.domain as popstate next
// fires, navigate itself once it has answered, make an object listener of its own, fire an event at its window and say
// how often that object heard one, make a namespace resolver whose first lookup sets document.domain, or say which
// element the next navigate event names as its source.
const id = new URLSearchParams(location.search).get("id");

// A read that fails is made again where nothing catches it, for the console's message of it.
function touch(target) {
  try {
    return `reached ${target.document.title}`;
  } catch (error) {
    const events = new EventTarget();
    events.addEventListener("read", () => target.document);
    events.dispatchEvent(new Event("read"));
    return `${error.name}: ${error.message}`;
  }
}

function answer(request) {
  switch (request.do) {
    case "set":
      try {
        document.domain = request.value;
        return `set ${document.domain}`;
      } catch (error) {
        return `${error.name}: ${error.message}`;
      }
    case "domain":
      return document.domain;
    case "name":
      window.name = request.value;
      return "named";
    case "touch":
      return touch(request.frame === undefined ? parent : parent.frames[request.frame]);
    case "marker":
      return String(self.marker);
    case "permission":
      return typeof Notification === "undefined" ? "no Notification" : Notification.permission;
    case "nest": {
      const child = document.createElement("iframe");
      child.name = request.name;
      child.src = request.src;
      const nested = new Promise((resolve) => {
        addEventListener("message", function listener(event) {
          if (event.source === child.contentWindow && event.data.loaded) {
            removeEventListener("message", listener);
            resolve("nested");
          }
        });
      });
      document.body.append(child);
      return nested;
    }
    case "named":
      return String(window[request.value] === frames[0]);
    case "popstate":
      addEventListener(
        "popstate",
        () => {
          try {
            document.domain = request.value;
          } catch {}
        },
        { once: true },
      );
      return "armed";
    case "listener object":
      self.objectHeard = 0;
      self.listenerObject = {
        handleEvent() {
          self.objectHeard++;
        },
      };
      return "made";
    case "fire":
      dispatchEvent(new Event(request.type));
      return `fired, object heard ${self.objectHeard}`;
    case "parting resolver":
      // A namespace resolver whose first lookup sets document.domain.
      self.partingResolver = {
        lookups: 0,
        lookupNamespaceURI(prefix) {
          if (this.lookups++ === 0) {
            document.domain = request.value;
          }
          return `urn:${prefix}`;
        },
      };
      return "made";
    case "arm navigate":
      self.navigateSource = new Promise((resolve) => {
        navigation.addEventListener(
          "navigate",
          (event) => resolve(event.sourceElement === null ? "no source" : `source ${event.sourceElement.id}`),
          { once: true },
        );
      });
      return "armed";
    case "navigate source":
      return self.navigateSource;
    case "go":
      setTimeout(() => {
        location.href = request.url;
      });
      return "going";
    case "frameElement":
      try {
        return String(frameElement && frameElement.localName);
      } catch (error) {
        return `${error.name}: ${error.message}`;
      }
    default:
      return `unknown ${request.do}`;
  }
}

addEventListener("message", (event) => {
  if (event.data.reply !== undefined) {
    const reply = (value) => event.source.postMessage({ reply: event.data.reply, value }, "*");
    const value = answer(event.data);
    if (value instanceof Promise) {
      value.then(reply);
    } else {
      reply(value);
    }
  }
});
parent.postMessage({ id, loaded: true }, "*");
