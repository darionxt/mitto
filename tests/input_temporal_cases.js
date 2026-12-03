// The input types of dates and times, valueAsDate, valueAsNumber, stepUp() and stepDown(), which
// tests/test_page_input_temporal.py runs in the Page program and compares with what Chrome 157 gave for the same script
// on the same markup, in tests/data/input_temporal_cases.json: what each type keeps of a value, its number, its Date in
// UTC, and how a script steps it. Every Date comes from Date.UTC() and goes out as toISOString(), so that no time zone
// enters. Its value is the record as JSON, each case's value or error by name.

(() => {
  const show = (value) => {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (value instanceof Date) return "Date:" + (isNaN(value.valueOf()) ? "NaN" : value.toISOString());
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
  const $ = (id) => document.getElementById(id);
  const input = (type, attributes = {}) => {
    const element = document.createElement("input");
    element.type = type;
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };
  // What a value becomes once set, for each of `values`.
  const kept = (type, values, attributes = {}) =>
    values.map((value) => {
      const element = input(type, attributes);
      element.value = value;
      return JSON.stringify(element.value);
    }).join(",");
  const each = (f) => (step) => {
    try {
      return f(step);
    } catch (e) {
      return "threw " + e.name;
    }
  };

  // What each type keeps of a value.
  run("date: values", () =>
    kept("date", ["2026-12-03", "2026-02-29", "2024-02-29", "0001-01-01", "0000-01-01", "275760-09-13", "275760-09-14",
      "2026-1-3", " 2026-12-03", "2026-12-03T00:00", "+2026-12-03", "12026-12-03"]));
  run("month: values", () => kept("month", ["2026-12", "2026-13", "2026-00", "0001-01", "275760-09", "275760-10", "2026-1"]));
  run("week: values", () =>
    kept("week", ["2026-W49", "2026-W53", "2025-W53", "2020-W53", "2026-W00", "2026-W1", "2026-w49", "0001-W01"]));
  run("time: values", () =>
    kept("time", ["14:30", "14:30:59", "14:30:59.999", "14:30:59.9999", "24:00", "23:60", "14:30:5", "14:30:", "1:30",
      "14:30:59.", "00:00:00.000"]));
  run("datetime-local: values", () =>
    kept("datetime-local", ["2014-01-01T11:11", "2014-01-01 11:11", "2014-01-01T11:11:00", "2014-01-01T11:11:00.000",
      "2014-01-01T11:11:11.100", "2014-01-01T11:11:11.010", "2014-01-01T11:11:11.001", "2014-01-01T24:00",
      "2014-01-01", "275760-09-13T00:00", "275760-09-13T00:00:00.001"]));
  run("parsed values", () => ["d1", "m1", "w1", "t1", "l1"].map((id) => `${id}=${$(id).value}`).join(","));

  // valueAsNumber.
  run("valueAsNumber: parsed", () =>
    ["d1", "m1", "w1", "t1", "l1", "n1", "r1"].map((id) => `${id}=${$(id).valueAsNumber}`).join(","));
  run("valueAsNumber: other types", () =>
    ["text", "search", "hidden", "checkbox", "color", "file", "email"].map((type) => `${type}=${input(type).valueAsNumber}`).join(","));
  run("valueAsNumber: empty", () => ["date", "month", "week", "time", "datetime-local", "number", "range"].map(
    (type) => `${type}=${input(type).valueAsNumber}`).join(","));
  run("valueAsNumber: set date", () => [0, 1e12, -86400000, 86400000.5, -62135596800001, 8640000000000001].map(each((n) => {
    const element = input("date");
    element.valueAsNumber = n;
    return element.value;
  })).join(","));
  run("valueAsNumber: set month", () => [0, 1, 11, 12, -1, 683, 3301.5, -23641].map(each((n) => {
    const element = input("month");
    element.valueAsNumber = n;
    return element.value;
  })).join(","));
  run("valueAsNumber: set week", () => [0, -259200000, 1764547200000, 604800000 * 2900].map(each((n) => {
    const element = input("week");
    element.valueAsNumber = n;
    return element.value;
  })).join(","));
  run("valueAsNumber: set time", () => [0, 45000003, 45000040, 45000500, 45001000, 86399999, 86400000, -1, 3600000].map(each((n) => {
    const element = input("time");
    element.valueAsNumber = n;
    return element.value;
  })).join(","));
  run("valueAsNumber: set time with steps", () => [["60"], ["1"], ["0.5"], ["any"], ["3600"]].map(([step]) => {
    const element = input("time", { step });
    element.valueAsNumber = 45001500;
    return element.value;
  }).join(","));
  run("valueAsNumber: set datetime-local", () => [0, 946729800003, 1e12 + 1000, 1.5].map(each((n) => {
    const element = input("datetime-local");
    element.valueAsNumber = n;
    return element.value;
  })).join(","));
  run("valueAsNumber: set number and range", () => {
    const number = input("number");
    number.valueAsNumber = 1.5e-7;
    const range = input("range");
    range.valueAsNumber = 150;
    const stepped = input("range", { step: "10" });
    stepped.valueAsNumber = 44;
    return `${number.value}|${range.value}|${stepped.value}`;
  });
  run("valueAsNumber: NaN", () => {
    const element = input("date");
    element.value = "2026-12-03";
    element.valueAsNumber = NaN;
    return JSON.stringify(element.value);
  });
  run("valueAsNumber: infinite", () => {
    input("date").valueAsNumber = Infinity;
  });
  run("valueAsNumber: -infinite on text", () => {
    input("text").valueAsNumber = -Infinity;
  });
  run("valueAsNumber: set text", () => {
    input("text").valueAsNumber = 1;
  });
  run("valueAsNumber: set hidden", () => {
    input("hidden").valueAsNumber = 1;
  });

  // valueAsDate, in UTC.
  run("valueAsDate: parsed", () =>
    ["d1", "m1", "w1", "t1", "l1", "n1", "r1"].map((id) => `${id}=${show($(id).valueAsDate)}`).join(","));
  run("valueAsDate: empty", () => show(input("date").valueAsDate));
  run("valueAsDate: a new Date each time", () => $("d1").valueAsDate === $("d1").valueAsDate);
  run("valueAsDate: set date", () => [Date.UTC(2026, 11, 3), Date.UTC(2026, 11, 3, 23, 59, 59, 999), Date.UTC(1, 0, 1)].map(
    (ms) => {
      const element = input("date");
      element.valueAsDate = new Date(ms);
      return element.value;
    }).join(","));
  run("valueAsDate: set month", () => {
    const element = input("month");
    element.valueAsDate = new Date(Date.UTC(2026, 11, 31, 23, 59));
    return element.value;
  });
  run("valueAsDate: set week", () => [Date.UTC(2026, 11, 3), Date.UTC(2026, 0, 1), Date.UTC(2027, 0, 3)].map((ms) => {
    const element = input("week");
    element.valueAsDate = new Date(ms);
    return element.value;
  }).join(","));
  run("valueAsDate: set time", () => [Date.UTC(1970, 0, 1, 12, 30, 0, 3), Date.UTC(2026, 11, 3, 23, 59, 30)].map((ms) => {
    const element = input("time");
    element.valueAsDate = new Date(ms);
    return element.value;
  }).join(","));
  run("valueAsDate: set datetime-local", () => {
    const element = input("datetime-local");
    element.valueAsDate = new Date(Date.UTC(2026, 11, 3));
  });
  run("valueAsDate: set text", () => {
    input("text").valueAsDate = new Date(0);
  });
  run("valueAsDate: set null", () => {
    const element = input("date");
    element.value = "2026-12-03";
    element.valueAsDate = null;
    return JSON.stringify(element.value);
  });
  run("valueAsDate: set an invalid Date", () => {
    const element = input("date");
    element.value = "2026-12-03";
    element.valueAsDate = new Date(NaN);
    return JSON.stringify(element.value);
  });
  run("valueAsDate: set an object", () => {
    input("date").valueAsDate = {};
  });
  run("valueAsDate: set a number", () => {
    input("date").valueAsDate = 0;
  });
  run("valueAsDate: set undefined", () => {
    input("date").valueAsDate = undefined;
  });
  run("valueAsDate: set null on text", () => {
    input("text").valueAsDate = null;
  });
  run("valueAsDate: a Date beyond the range", () => {
    const element = input("date");
    element.value = "2026-12-03";
    element.valueAsDate = new Date(8640000000000000);
    return JSON.stringify(element.value);
  });

  run("valueAsNumber: bounds", () =>
    [["week", 1e30], ["week", -1e300], ["week", 8640000000000001], ["time", -1e-10], ["time", -0.4], ["time", 1e300],
      ["date", 1e300], ["month", -1e300]].map(([type, n]) => {
      const element = input(type, type === "time" ? { step: "0.001" } : {});
      element.valueAsNumber = n;
      return `${type} ${n}=${JSON.stringify(element.value)}`;
    }).join(","),
  );

  // What the selectors read of a value.
  run("selectors: a long year", () =>
    [["date", "0000002026-12-03", { max: "2000-01-01" }], ["month", "0000002026-12", { min: "2030-01" }],
      ["week", "0000002026-W49", { max: "2026-W01" }], ["datetime-local", "0000002026-12-03T10:00", { max: "2026-12-03T09:00" }],
      ["time", "10:00:00.5", { max: "10:00", step: "any" }], ["date", "2026-12-03", { min: "0000002026-12-04" }]].map(
      ([type, value, attributes]) => {
        const element = input(type, attributes);
        element.value = value;
        document.body.append(element);
        const result = [JSON.stringify(element.value), element.valueAsNumber, element.matches(":valid"),
          element.matches(":out-of-range"), element.matches(":in-range")].join("|");
        element.remove();
        return `${type}=${result}`;
      }).join(","),
  );

  // Stepping.
  const step = (type, value, attributes, calls) => {
    const element = input(type, attributes);
    element.value = value;
    return calls.map(([method, n]) => {
      try {
        if (n === undefined) element[method]();
        else element[method](n);
        return element.value;
      } catch (e) {
        return "threw " + e.name + ": " + e.message;
      }
    }).join(",");
  };
  run("stepUp: date", () => step("date", "2026-12-03", {}, [["stepUp"], ["stepUp", 30], ["stepDown", 2], ["stepUp", -1]]));
  run("stepUp: date step 7", () => step("date", "2026-12-03", { step: "7" }, [["stepUp"], ["stepDown"], ["stepDown"]]));
  run("stepUp: date with min", () => step("date", "2026-12-03", { min: "2026-12-01", step: "7" }, [["stepUp"], ["stepDown", 3]]));
  run("stepUp: month", () => step("month", "2026-12", {}, [["stepUp"], ["stepUp", 13], ["stepDown", 25]]));
  run("stepUp: week", () => step("week", "2026-W49", {}, [["stepUp"], ["stepUp", 5], ["stepDown", 60]]));
  run("stepUp: time", () => step("time", "12:00", {}, [["stepUp"], ["stepDown", 2], ["stepUp", 60]]));
  run("stepUp: time step 1", () => step("time", "12:00", { step: "1" }, [["stepUp"], ["stepUp", 2], ["stepDown", 3]]));
  run("stepUp: time step 0.001", () => step("time", "12:00", { step: "0.001" }, [["stepUp"], ["stepDown", 2]]));
  run("stepUp: time past midnight", () => step("time", "23:59", {}, [["stepUp"], ["stepUp", 2]]));
  run("stepUp: time reversed range", () =>
    step("time", "23:00", { min: "22:00", max: "02:00", step: "3600" }, [["stepUp"], ["stepDown"]]));
  run("stepUp: datetime-local", () =>
    step("datetime-local", "2014-01-01T11:11", {}, [["stepUp"], ["stepDown", 61], ["stepUp", 1440]]));
  run("stepUp: datetime-local step 1", () =>
    step("datetime-local", "2014-01-01T11:11", { step: "1" }, [["stepUp"], ["stepDown", 2]]));
  run("stepUp: empty values", () =>
    ["date", "month", "week", "time", "datetime-local", "number", "range"].map((type) => {
      const element = input(type);
      element.stepUp();
      return `${type}=${element.value}`;
    }).join(","));
  run("stepUp: empty values down", () =>
    ["date", "month", "week", "time", "datetime-local", "number"].map((type) => {
      const element = input(type);
      element.stepDown();
      return `${type}=${element.value}`;
    }).join(","));
  run("stepUp: off step", () => step("time", "12:00:30", {}, [["stepUp"], ["stepDown"]]));
  run("stepUp: beyond max and min", () =>
    step("date", "2026-12-03", { min: "2026-12-01", max: "2026-12-05" }, [["stepUp", 10], ["stepDown", 10], ["stepUp", -10]]));
  run("stepUp: value beyond max", () => step("date", "2026-12-20", { max: "2026-12-05" }, [["stepUp"], ["stepDown"]]));
  run("stepUp: min greater than max", () => step("date", "2026-12-03", { min: "2026-12-10", max: "2026-12-01" }, [["stepUp"]]));
  run("stepUp: step any", () => step("date", "2026-12-03", { step: "any" }, [["stepUp"]]));
  run("stepUp: step any number", () => step("number", "1", { step: "any" }, [["stepDown"]]));
  run("stepUp: invalid step", () => step("month", "2013-06", { step: "-1" }, [["stepUp"]]));
  run("stepUp: number", () => step("number", "1.5", { step: "0.5" }, [["stepUp"], ["stepDown", 4], ["stepUp", 0]]));
  run("stepUp: number off step", () => step("number", "3", { min: "-100", step: "3" }, [["stepUp"], ["stepDown"]]));
  run("stepUp: range", () => step("range", "6", { min: "0", max: "12", step: "3" }, [["stepUp"], ["stepUp", 5], ["stepDown", 10]]));
  run("stepUp: not steppable", () =>
    ["text", "search", "hidden", "checkbox", "color", "file", "email", "url"].map((type) => {
      try {
        input(type).stepUp();
        return `${type}=none`;
      } catch (e) {
        return `${type}=${e.name}: ${e.message}`;
      }
    }).join(";"));
  run("stepUp: a huge count", () => step("date", "2026-12-03", {}, [["stepUp", 2147483647], ["stepDown", 2147483647]]));
  run("stepUp: fires no event", () => {
    const element = input("date");
    element.value = "2026-12-03";
    const fired = [];
    for (const type of ["input", "change", "beforeinput"]) element.addEventListener(type, () => fired.push(type));
    element.stepUp();
    element.valueAsNumber = 0;
    element.valueAsDate = new Date(Date.UTC(2026, 0, 1));
    return `${element.value}|${fired.join(",")}`;
  });
  run("type change keeps the value", () => {
    const element = input("datetime-local");
    element.value = "2014-01-01T11:11";
    element.type = "date";
    const date = element.value;
    element.type = "text";
    element.value = "2014-01-01 11:11";
    element.type = "datetime-local";
    return `${date}|${element.value}`;
  });

  return JSON.stringify(cases);
})();
