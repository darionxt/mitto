// The geometry interfaces, which tests/test_page_geometry_interfaces.py runs in the Page program and compares with what
// Chrome 157 gave for the same script on the same markup, in tests/data/geometry_interface_cases.json: DOMPoint and
// DOMPointReadOnly, DOMQuad, DOMMatrix, DOMMatrixReadOnly and WebKitCSSMatrix, their constructors, transforms, strings
// and JSON, and their structured clones. Its value is the record as JSON, each case's value or error by name.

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
  // A number to 9 places, since trigonometry may differ in its last bits from one C library to another; -0 as such.
  const num = (v) => (Object.is(v, -0) ? "-0" : Number.isFinite(v) ? String(Math.round(v * 1e9) / 1e9) : String(v));
  const point = (p) => `${show(p)}(${[p.x, p.y, p.z, p.w].map(num).join(",")})`;
  const quad = (q) => [q.p1, q.p2, q.p3, q.p4].map(point).join(" ");
  const matrix = (m) => `${show(m)}(${Array.from(m.toFloat64Array(), num).join(",")})${m.is2D ? "2d" : "3d"}`;
  const rect = (r) => `${show(r)}(${[r.x, r.y, r.width, r.height].map(num).join(",")})`;

  // DOMPointReadOnly and DOMPoint.
  run("point: defaults", () => [point(new DOMPoint()), point(new DOMPointReadOnly())].join(" "));
  run("point: values", () => point(new DOMPoint(1, -2.5, NaN, Infinity)));
  run("point: setters", () => {
    const p = new DOMPoint();
    p.x = 1;
    p.y = 2;
    p.z = 3;
    p.w = 4;
    return point(p);
  });
  run("point: read-only setters do nothing", () => {
    const p = new DOMPointReadOnly(1, 2);
    p.x = 5;
    return point(p);
  });
  run("point: fromPoint", () =>
    [DOMPoint.fromPoint({ x: 1, z: 3 }), DOMPointReadOnly.fromPoint(), DOMPoint.fromPoint(new DOMPoint(7))]
      .map(point)
      .join(" "),
  );
  run("point: toJSON", () => JSON.stringify(new DOMPoint(1, 2, 3, 4)));
  run("point: matrixTransform of the plane", () => point(new DOMPoint(1, 2).matrixTransform({ a: 2, d: 3, e: 10 })));
  run("point: matrixTransform of space", () => point(new DOMPoint(1, 2, 3, 1).matrixTransform({ m33: 2, m43: 5 })));
  run("point: matrixTransform with values that differ", () => new DOMPoint().matrixTransform({ a: 1, m11: 2 }));
  run("point: matrixTransform of a 2D matrix off the plane", () => new DOMPoint().matrixTransform({ is2D: true, m33: 2 }));
  run("point: no function call", () => DOMPoint(1));

  // DOMQuad.
  run("quad: defaults", () => quad(new DOMQuad()));
  run("quad: points", () => quad(new DOMQuad({ x: 1 }, { x: 2, y: 1 }, { x: 3, y: 4, z: 5, w: 6 })));
  run("quad: its points are the same objects", () => {
    const q = new DOMQuad();
    return [q.p1 === q.p1, q.p1 instanceof DOMPoint, show(q.p1)].join(",");
  });
  run("quad: fromRect", () => quad(DOMQuad.fromRect({ x: 1, y: 2, width: 3, height: 4 })));
  run("quad: fromRect of nothing", () => quad(DOMQuad.fromRect()));
  run("quad: fromQuad", () => quad(DOMQuad.fromQuad({ p1: { x: 1 }, p3: { y: 2 } })));
  run("quad: getBounds", () => rect(new DOMQuad({ x: 4, y: 1 }, { x: 1, y: 7 }, { x: -2, y: 3 }, { x: 0, y: 0 }).getBounds()));
  run("quad: getBounds after a point moves", () => {
    const q = DOMQuad.fromRect({ x: 1, y: 2, width: 3, height: 4 });
    const before = rect(q.getBounds());
    q.p3.x = 10;
    q.p1.y = -1;
    return before + " " + rect(q.getBounds());
  });
  run("quad: getBounds with NaN", () => {
    const q = new DOMQuad();
    q.p2.x = NaN;
    return rect(q.getBounds());
  });
  run("quad: toJSON", () => JSON.stringify(DOMQuad.fromRect({ width: 1, height: 2 })));

  // Making a matrix.
  run("matrix: default", () => [matrix(new DOMMatrix()), matrix(new DOMMatrixReadOnly())].join(" "));
  run("matrix: six values", () => matrix(new DOMMatrix([1, 2, 3, 4, 5, 6])));
  run("matrix: sixteen values", () => matrix(new DOMMatrix([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 7, 8, 9, 1])));
  run("matrix: sixteen values of the plane", () =>
    matrix(new DOMMatrixReadOnly([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])),
  );
  run("matrix: wrong length", () => new DOMMatrix([1, 2, 3]));
  run("matrix: a string", () => matrix(new DOMMatrix("translate(10px, 20px) scale(2)")));
  run("matrix: an empty string", () => matrix(new DOMMatrix("")));
  run("matrix: none", () => matrix(new DOMMatrixReadOnly("none")));
  run("matrix: a 3D function", () => matrix(new DOMMatrix("translateZ(5px)")));
  run("matrix: matrix3d() of the plane", () => matrix(new DOMMatrix("matrix3d(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1)")));
  run("matrix: perspective", () => matrix(new DOMMatrix("perspective(100px)")));
  run("matrix: perspective of none", () => matrix(new DOMMatrix("perspective(none)")));
  run("matrix: absolute units", () => matrix(new DOMMatrix("translate(1in, 2cm) translateX(calc(10px + 2mm))")));
  run("matrix: a rotation in turns", () => matrix(new DOMMatrix("rotate(0.25turn)")));
  run("matrix: a string that does not parse", () => new DOMMatrix("translate(10px"));
  run("matrix: a relative length", () => new DOMMatrix("translate(1em)"));
  run("matrix: a viewport length", () => new DOMMatrix("translateX(10vw)"));
  run("matrix: a percentage", () => new DOMMatrix("translate(10%)"));
  run("matrix: a CSS-wide keyword", () => new DOMMatrix("inherit"));
  run("matrix: a number", () => matrix(new DOMMatrix(5)));
  run("matrix: copy of another", () => {
    const m = new DOMMatrix([1, 2, 3, 4, 5, 6]);
    const copy = new DOMMatrix(m);
    m.a = 9;
    return matrix(copy);
  });
  run("matrix: fromMatrix", () => matrix(DOMMatrix.fromMatrix({ a: 2, m22: 3, m41: 4 })));
  run("matrix: fromMatrix of 3D values", () => matrix(DOMMatrixReadOnly.fromMatrix({ m13: 1 })));
  run("matrix: fromMatrix with values that differ", () => DOMMatrix.fromMatrix({ b: 1, m12: 2 }));
  run("matrix: fromMatrix with NaN aliases", () => matrix(DOMMatrix.fromMatrix({ a: NaN, m11: NaN })));
  run("matrix: fromMatrix of a 2D matrix off the plane", () => DOMMatrix.fromMatrix({ is2D: true, m34: 1 }));
  run("matrix: fromMatrix of a 3D matrix on the plane", () => matrix(DOMMatrix.fromMatrix({ is2D: false })));
  run("matrix: fromFloat32Array", () => matrix(DOMMatrix.fromFloat32Array(new Float32Array([1, 2, 3, 4, 5, 6]))));
  run("matrix: fromFloat64Array", () =>
    matrix(DOMMatrixReadOnly.fromFloat64Array(new Float64Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2]))),
  );
  run("matrix: fromFloat32Array of the wrong length", () => DOMMatrix.fromFloat32Array(new Float32Array(5)));
  run("matrix: the read-only fromFloat32Array of the wrong length", () =>
    DOMMatrixReadOnly.fromFloat32Array(new Float32Array(5)),
  );
  run("matrix: a string of the fast path", () => matrix(new DOMMatrix("rotate() translateX(1px)")));
  run("matrix: a string with many decimals", () => matrix(new DOMMatrix("translateX(1.123456789px)")));

  // A matrix's attributes.
  run("matrix: attributes", () => {
    const m = new DOMMatrix([1, 2, 3, 4, 5, 6]);
    return [m.a, m.b, m.c, m.d, m.e, m.f, m.m11, m.m12, m.m21, m.m22, m.m41, m.m42, m.m33, m.m44].join(",");
  });
  run("matrix: isIdentity", () =>
    [[1, 0, 0, 1, 0, 0], [1, 0, 0, 1, 0, 1], [1, -0, 0, 1, 0, 0]].map((values) => new DOMMatrix(values).isIdentity).join(","),
  );
  run("matrix: setters of the plane", () => {
    const m = new DOMMatrix();
    m.a = 2;
    m.f = 3;
    m.m22 = 4;
    return matrix(m);
  });
  run("matrix: a setter off the plane leaves it", () => {
    const m = new DOMMatrix();
    const log = [];
    m.m13 = 0;
    log.push(m.is2D);
    m.m13 = 1;
    log.push(m.is2D);
    m.m13 = 0;
    log.push(m.is2D);
    return log.join(",");
  });
  run("matrix: m33 and m44", () => {
    const m = new DOMMatrix();
    m.m33 = 1;
    m.m44 = 1;
    const before = m.is2D;
    m.m44 = 2;
    return [before, m.is2D].join(",");
  });
  run("matrix: read-only setters do nothing", () => {
    const m = new DOMMatrixReadOnly();
    m.a = 5;
    return matrix(m);
  });

  // Transforms.
  run("matrix: translate", () => matrix(new DOMMatrix().translate(10, 20)));
  run("matrix: translate in z", () => matrix(new DOMMatrixReadOnly().translate(0, 0, 5)));
  run("matrix: scale", () => matrix(new DOMMatrix().scale(2)));
  run("matrix: scale with an origin", () => matrix(new DOMMatrix().scale(2, 3, 1, 10, 10)));
  run("matrix: scale with undefined", () => matrix(new DOMMatrix().scale(2, undefined, 1)));
  run("matrix: scale in z", () => matrix(new DOMMatrix().scale(1, 1, 2)));
  run("matrix: scaleNonUniform", () => matrix(new DOMMatrixReadOnly().scaleNonUniform(2)));
  run("matrix: scale3d", () => matrix(new DOMMatrix().scale3d(2, 1, 1, 1)));
  run("matrix: rotate", () => matrix(new DOMMatrix().rotate(30)));
  run("matrix: rotate about three axes", () => matrix(new DOMMatrix().rotate(30, 40, 50)));
  run("matrix: rotate about x", () => matrix(new DOMMatrix().rotate(90, 0)));
  run("matrix: rotateFromVector", () => matrix(new DOMMatrix().rotateFromVector(1, 1)));
  run("matrix: rotateFromVector of nothing", () => matrix(new DOMMatrix().rotateFromVector()));
  run("matrix: rotateAxisAngle", () => matrix(new DOMMatrix().rotateAxisAngle(1, 1, 1, 45)));
  run("matrix: rotateAxisAngle about z", () => matrix(new DOMMatrix().rotateAxisAngle(0, 0, 1, 90)));
  run("matrix: skewX and skewY", () => matrix(new DOMMatrix().skewX(45).skewY(10)));
  run("matrix: multiply", () => matrix(new DOMMatrix([1, 2, 3, 4, 5, 6]).multiply({ a: 2, e: 1 })));
  run("matrix: multiply by 3D values", () => matrix(new DOMMatrix([1, 2, 3, 4, 5, 6]).multiply({ m43: 1 })));
  run("matrix: flipX and flipY", () => {
    const m = new DOMMatrix([1, 2, 3, 4, 5, 6]);
    return [matrix(m.flipX()), matrix(m.flipY())].join(" ");
  });
  run("matrix: inverse", () => matrix(new DOMMatrix([2, 0, 0, 4, 6, 8]).inverse()));
  run("matrix: inverse of a singular matrix", () => matrix(new DOMMatrix([0, 0, 0, 0, 0, 0]).inverse()));
  run("matrix: inverse of a 3D matrix", () => matrix(new DOMMatrix([2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 0, 1, 2, 3, 1]).inverse()));
  run("matrix: transformPoint", () => point(new DOMMatrix([2, 0, 0, 2, 5, 5]).transformPoint({ x: 1, y: 1 })));
  run("matrix: transformPoint of space", () => point(new DOMMatrix().translate(1, 2, 3).transformPoint({ z: 1, w: 2 })));
  run("matrix: a transform makes a new object", () => {
    const m = new DOMMatrix();
    const translated = m.translate(1);
    return [translated === m, show(translated), show(new DOMMatrixReadOnly().translate(1))].join(",");
  });

  // The *Self() forms.
  run("matrix: translateSelf gives itself", () => {
    const m = new DOMMatrix();
    return [m.translateSelf(1, 2) === m, matrix(m)].join(",");
  });
  run("matrix: scaleSelf and rotateSelf", () => matrix(new DOMMatrix().scaleSelf(2, 3).rotateSelf(90)));
  run("matrix: preMultiplySelf", () => matrix(new DOMMatrix([1, 2, 3, 4, 5, 6]).preMultiplySelf({ a: 2, e: 1 })));
  run("matrix: multiplySelf", () => matrix(new DOMMatrix([1, 2, 3, 4, 5, 6]).multiplySelf(new DOMMatrix([0, 1, 1, 0, 2, 3]))));
  run("matrix: multiplySelf with values that differ", () => new DOMMatrix().multiplySelf({ c: 1, m21: 3 }));
  run("matrix: invertSelf of a singular matrix", () => {
    const m = new DOMMatrix([1, 1, 1, 1, 0, 0]);
    m.invertSelf();
    return matrix(m);
  });
  run("matrix: setMatrixValue", () => matrix(new DOMMatrix().setMatrixValue("translate(5px) rotate(90deg)")));
  run("matrix: setMatrixValue of 3D functions", () => matrix(new DOMMatrix().setMatrixValue("rotateY(90deg)")));
  run("matrix: setMatrixValue of perspective of none", () =>
    matrix(new DOMMatrix([1, 2, 3, 4, 5, 6]).setMatrixValue("perspective(none)")),
  );
  run("matrix: setMatrixValue that does not parse", () => new DOMMatrix([1, 2, 3, 4, 5, 6]).setMatrixValue("foo"));
  run("matrix: setMatrixValue after a failure", () => {
    const m = new DOMMatrix([1, 2, 3, 4, 5, 6]);
    try {
      m.setMatrixValue("translate(1em)");
    } catch {
      // The matrix stays as it was.
    }
    return matrix(m);
  });
  run("matrix: read-only has no *Self()", () =>
    ["translateSelf", "setMatrixValue", "invertSelf"].map((name) => name in DOMMatrixReadOnly.prototype).join(","),
  );

  // Strings and JSON.
  run("matrix: toString of the plane", () => new DOMMatrix([1, 0.5, -0, 1, 1e21, 0.1 + 0.2]).toString());
  run("matrix: toString of space", () => new DOMMatrix([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -0.25, 1.5, -2, 0, 1]).toString());
  run("matrix: String()", () => String(new DOMMatrixReadOnly([2, 0, 0, 2, 0, 0])));
  run("matrix: toString with NaN", () => new DOMMatrix([NaN, 0, 0, 1, 0, 0]).toString());
  run("matrix: toString with Infinity", () => `${new DOMMatrix([1, 0, 0, 1, Infinity, 0])}`);
  run("matrix: toJSON", () => JSON.stringify(new DOMMatrix([1, 2, 3, 4, 5, 6])));
  run("matrix: toJSON of a 3D matrix", () => JSON.stringify(new DOMMatrixReadOnly().translate(0, 0, 1)));
  run("matrix: toFloat32Array", () => {
    const array = new DOMMatrix([0.1, 0, 0, 1, 0, 0]).toFloat32Array();
    return [show(array), array.length, num(array[0])].join(",");
  });
  run("matrix: toFloat64Array", () => {
    const array = new DOMMatrix([0.1, 0, 0, 1, 0, 0]).toFloat64Array();
    return [show(array), array.length, array[0], array[15]].join(",");
  });

  // WebKitCSSMatrix.
  run("WebKitCSSMatrix: an alias", () =>
    [WebKitCSSMatrix === DOMMatrix, WebKitCSSMatrix.name, show(new WebKitCSSMatrix())].join(","),
  );
  run("WebKitCSSMatrix: a string", () => matrix(new WebKitCSSMatrix("matrix(1, 2, 3, 4, 5, 6)")));
  run("WebKitCSSMatrix: own property", () =>
    JSON.stringify(Object.getOwnPropertyDescriptor(window, "WebKitCSSMatrix"), (key, value) =>
      typeof value === "function" ? value.name : value,
    ),
  );

  // Structured clones.
  run("clone: a point", () => point(structuredClone(new DOMPoint(1, 2, 3, 4))));
  run("clone: a read-only point", () => point(structuredClone(new DOMPointReadOnly(1, NaN))));
  run("clone: a quad", () => {
    const copy = structuredClone(new DOMQuad({ x: 1 }, { y: 2 }, { z: 3 }, { w: 4 }));
    return [show(copy), quad(copy), rect(copy.getBounds())].join(" ");
  });
  run("clone: a quad's point", () => point(structuredClone(DOMQuad.fromRect({ x: 5 }).p1)));
  run("clone: a 2D matrix", () => matrix(structuredClone(new DOMMatrix([1, 2, 3, 4, 5, 6]))));
  run("clone: a 3D matrix", () => matrix(structuredClone(new DOMMatrix().translate(1, 2, 3))));
  run("clone: a read-only matrix", () =>
    [new DOMMatrixReadOnly([1, 2, 3, 4, 5, 6]), new DOMMatrixReadOnly().scale(1, 1, 2)]
      .map((m) => matrix(structuredClone(m)))
      .join(" "),
  );
  run("clone: a matrix that left the plane and came back", () => {
    const m = new DOMMatrix();
    m.m13 = 1;
    m.m13 = 0;
    return matrix(structuredClone(m));
  });
  run("clone: an object of each", () => {
    const copy = structuredClone({ p: new DOMPoint(1), m: new DOMMatrix(), q: new DOMQuad() });
    return [show(copy.p), show(copy.m), show(copy.q)].join(",");
  });

  // A worker has the interfaces, but a matrix of a string is the window's alone.
  await runAsync("worker: geometry", async () => {
    const source = `
      const results = [];
      for (const f of [
        () => new DOMMatrix([1, 2, 3, 4, 5, 6]).translate(1).toString(),
        () => new DOMPoint(1, 2).matrixTransform({ a: 2 }).x,
        () => new DOMMatrix("translate(1px)").toString(),
        () => typeof WebKitCSSMatrix,
        () => typeof DOMMatrix.prototype.setMatrixValue,
        () => new DOMMatrix().setMatrixValue("none"),
      ]) {
        try {
          results.push(String(f()));
        } catch (e) {
          results.push("threw " + e.name + ": " + e.message);
        }
      }
      postMessage(results.join(" | "));
    `;
    const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
    const worker = new Worker(url);
    const data = await new Promise((resolve, reject) => {
      worker.onmessage = (e) => resolve(e.data);
      worker.onerror = (e) => reject(new Error(e.message));
    });
    worker.terminate();
    URL.revokeObjectURL(url);
    return data;
  });
  await runAsync("worker: a clone from the window", async () => {
    const source = `onmessage = (e) =>
      postMessage([Object.prototype.toString.call(e.data.m), e.data.m.toString(), e.data.p.y].join(","));`;
    const url = URL.createObjectURL(new Blob([source], { type: "text/javascript" }));
    const worker = new Worker(url);
    const data = new Promise((resolve) => (worker.onmessage = (e) => resolve(e.data)));
    worker.postMessage({ m: new DOMMatrixReadOnly([1, 2, 3, 4, 5, 6]), p: new DOMPoint(0, 7) });
    const result = await data;
    worker.terminate();
    URL.revokeObjectURL(url);
    return result;
  });

  return JSON.stringify(cases);
})();
