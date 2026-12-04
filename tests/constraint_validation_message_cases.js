// The validation messages of the input types whose messages hold a value that the locale formats, which
// tests/test_page_constraint_validation.py runs in the Page program on an empty page and compares with what Chrome 157
// on Windows gave for the same script, in tests/data/constraint_validation_message_cases.json: dates, months, weeks,
// times and local dates and times as Windows' en-US formats them, with or without seconds, and numbers. Each case's
// value is its flags of validity and its message, or its error, by name, as JSON.

(() => {
  const cases = {};
  const run = (name, f) => {
    try {
      cases[name] = String(f());
    } catch (e) {
      cases[name] = "threw " + e.name + ": " + e.message;
    }
  };
  const flags = (element) => {
    const v = element.validity;
    return ["valueMissing", "typeMismatch", "patternMismatch", "tooLong", "tooShort", "rangeUnderflow",
      "rangeOverflow", "stepMismatch", "badInput", "customError", "valid"].filter((name) => v[name]).join(",") || "-";
  };
  const input = (type, attributes, value) => {
    const element = document.createElement("input");
    element.setAttribute("type", type);
    for (const [name, attribute] of Object.entries(attributes)) element.setAttribute(name, attribute);
    element.value = value;
    return element;
  };
  // An input's flags and message, with its value, which shows what the type kept of it.
  const message = (type, attributes, value) => {
    const element = input(type, attributes, value);
    return `${element.value}|${flags(element)}|${element.validationMessage}`;
  };
  const each = (type, attributes, values) => values.map((value) => message(type, attributes, value)).join(" / ");

  // Dates.
  run("date underflow", () => message("date", { min: "2024-01-05" }, "2024-01-01"));
  run("date overflow", () => message("date", { max: "2024-12-31" }, "2025-01-01"));
  run("date not equal", () => message("date", { min: "2024-03-15", max: "2024-03-15" }, "2024-03-16"));
  run("date step mismatch", () => message("date", { min: "2024-01-01", step: "7" }, "2024-01-03"));
  run("date step mismatch close to the limit", () =>
    message("date", { min: "2024-01-01", max: "2024-01-05", step: "7" }, "2024-01-03"));
  run("date reversed range", () => message("date", { min: "2024-02-01", max: "2024-01-01" }, "2024-01-15"));
  run("date of the first year", () => message("date", { max: "0001-01-02" }, "0001-01-03"));
  run("date of a year of three digits", () => message("date", { min: "0999-11-30" }, "0999-11-01"));
  run("date of the last year", () => message("date", { min: "275760-09-13" }, "275760-09-12"));
  run("date of a year of five digits", () => message("date", { max: "10000-01-01" }, "10000-01-02"));
  run("date in an element of another language", () =>
    message("date", { min: "2024-01-05", lang: "de-DE" }, "2024-01-01"));
  run("date in an element of a right-to-left language", () =>
    message("date", { min: "2024-01-05", lang: "ar", dir: "rtl" }, "2024-01-01"));

  // Months, one of each name.
  run("month of each name", () =>
    Array.from({ length: 12 }, (_, i) => {
      const month = String(i + 1).padStart(2, "0");
      return message("month", { min: `2024-${month}` }, "2023-12");
    }).join(" / "));
  run("month overflow", () => message("month", { max: "2024-02" }, "2024-03"));
  run("month not equal", () => message("month", { min: "2024-05", max: "2024-05" }, "2024-06"));
  run("month step mismatch", () => message("month", { min: "2024-01", step: "2" }, "2024-02"));
  run("month step mismatch close to the limit", () =>
    message("month", { min: "2024-01", max: "2024-02", step: "2" }, "2024-02"));
  run("month reversed range", () => message("month", { min: "2024-09", max: "2024-03" }, "2024-05"));
  run("month of the first year", () => message("month", { max: "0001-01" }, "0001-02"));

  // Weeks.
  run("week underflow", () => message("week", { min: "2024-W05" }, "2024-W01"));
  run("week overflow of a 53rd week", () => message("week", { max: "2020-W53" }, "2021-W01"));
  run("week not equal", () => message("week", { min: "2024-W10", max: "2024-W10" }, "2024-W11"));
  run("week step mismatch", () => message("week", { min: "2024-W01", step: "2" }, "2024-W02"));
  run("week reversed range", () => message("week", { min: "2024-W20", max: "2024-W10" }, "2024-W15"));
  run("week of the first year", () => message("week", { max: "0001-W01" }, "0001-W02"));

  // Times, with and without seconds.
  run("time underflow in the morning", () => message("time", { min: "09:00" }, "08:00"));
  run("time underflow at noon", () => message("time", { min: "12:00" }, "11:59"));
  run("time underflow in the evening", () => message("time", { min: "23:59" }, "23:00"));
  run("time overflow past midnight", () => message("time", { max: "00:30" }, "01:00"));
  run("time overflow past one in the afternoon", () => message("time", { max: "13:05" }, "13:06"));
  run("time not equal", () => message("time", { min: "10:00", max: "10:00" }, "11:00"));
  run("time of a minimum with seconds", () => message("time", { min: "09:00:30" }, "09:00:00"));
  run("time of a minimum with milliseconds", () => message("time", { min: "09:00:00.5" }, "09:00:00"));
  run("time of a minimum with a millisecond", () => message("time", { min: "09:00:07.001" }, "09:00:00"));
  run("time of a maximum with seconds", () => message("time", { max: "09:00:30" }, "09:00:31"));
  run("time step mismatch of minutes", () => message("time", { step: "900" }, "09:07"));
  run("time step mismatch of seconds", () => message("time", { min: "09:00", step: "1" }, "09:00:00.5"));
  run("time step mismatch of milliseconds", () => message("time", { min: "09:00", step: "0.004" }, "09:00:00.001"));
  run("time step mismatch close to the limit", () =>
    message("time", { min: "09:00", max: "09:10", step: "900" }, "09:07"));
  run("time step of whole minutes, value with seconds", () => message("time", { step: "120" }, "09:01:30"));
  run("time reversed range", () =>
    each("time", { min: "21:00", max: "03:00" }, ["02:00", "22:00", "12:00", "21:00", "03:00"]));
  run("time reversed range with seconds", () =>
    each("time", { min: "21:00:15", max: "03:00" }, ["12:00", "21:00:10"]));
  run("time reversed range and a step", () =>
    each("time", { min: "21:00", max: "03:00", step: "3600" }, ["12:00", "22:30"]));

  // Local dates and times.
  run("datetime-local underflow", () => message("datetime-local", { min: "2024-01-05T13:05" }, "2024-01-05T13:00"));
  run("datetime-local overflow at midnight", () =>
    message("datetime-local", { max: "2024-01-01T00:00" }, "2024-01-01T00:01"));
  run("datetime-local overflow before midnight", () =>
    message("datetime-local", { max: "2024-12-31T23:59" }, "2025-01-01T00:00"));
  run("datetime-local of a minimum with seconds", () =>
    message("datetime-local", { min: "2024-01-05T13:05:30" }, "2024-01-05T13:00"));
  run("datetime-local of a minimum with milliseconds", () =>
    message("datetime-local", { min: "2024-01-05T13:05:30.25" }, "2024-01-05T13:00"));
  run("datetime-local not equal", () =>
    message("datetime-local", { min: "2024-06-01T08:00", max: "2024-06-01T08:00" }, "2024-06-01T09:00"));
  run("datetime-local step mismatch of minutes", () =>
    message("datetime-local", { min: "2024-01-01T00:00", step: "1800" }, "2024-01-01T00:10"));
  run("datetime-local step mismatch of seconds", () =>
    message("datetime-local", { min: "2024-01-01T00:00", step: "10" }, "2024-01-01T00:00:03"));
  run("datetime-local step mismatch close to the limit", () =>
    message("datetime-local", { min: "2024-01-01T00:00", max: "2024-01-01T00:20", step: "1800" },
      "2024-01-01T00:10"));
  run("datetime-local reversed range", () =>
    message("datetime-local", { min: "2024-02-01T10:00", max: "2024-01-01T10:00" }, "2024-01-15T10:00"));
  run("datetime-local of the first year", () =>
    message("datetime-local", { max: "0001-01-01T00:00" }, "0001-01-01T12:00"));

  // Numbers, which Windows' en-US writes as they are.
  run("number underflow of a negative minimum", () => message("number", { min: "-5" }, "-10"));
  run("number underflow of a decimal minimum", () => message("number", { min: "0.5" }, "0.25"));
  run("number overflow of a large maximum", () => message("number", { max: "123456789" }, "123456790"));
  run("number overflow of a maximum in exponent notation", () => message("number", { max: "1e21" }, "2e21"));
  run("number overflow of a small maximum", () => message("number", { max: "0.000001" }, "0.5"));
  run("number not equal", () => message("number", { min: "-2.5", max: "-2.5" }, "3"));
  run("number step mismatch of decimals", () => message("number", { min: "0", step: "0.1" }, "0.15"));
  run("number step mismatch of negatives", () => message("number", { min: "-1", step: "0.25" }, "-0.9"));
  run("number step mismatch close to the limit", () =>
    message("number", { min: "0", max: "1", step: "0.75" }, "1"));
  run("number reversed range", () => message("number", { min: "10", max: "5" }, "7"));
  run("number in an element of another language", () =>
    message("number", { min: "1.5", lang: "de-DE" }, "1"));

  return JSON.stringify(cases);
})();
