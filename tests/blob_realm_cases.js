// Which realm a Blob's reads are of when its method comes from another window's Blob.prototype, which
// tests/test_page_blob_realms.py compares with what Chrome 157 did: Blink makes each promise and stream in the realm of
// the blob that the method reads, whose tasks run while its window lives.
(async () => {
  const out = {};
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const settle = (promise) => Promise.race([
    promise.then((value) => ['fulfilled', value], (error) => ['rejected', `${error.name}`]),
    wait(2000).then(() => ['pending']),
  ]);
  const text = (value) => typeof value === 'string' ? value : String.fromCharCode(...new Uint8Array(value));
  const frame = () => {
    const element = document.createElement('iframe');
    document.body.append(element);
    return element;
  };
  const reads = async (blob, methods, Realm, readsStream = true) => {
    const result = {};
    for (const name of ['text', 'arrayBuffer', 'bytes']) {
      const promise = methods[name].call(blob);
      const [state, value] = await settle(promise);
      result[name] = [promise instanceof Realm.Promise, state, state === 'fulfilled' ? text(value) : value ?? null];
    }
    for (const [name, decode] of [['stream', (chunk) => text(chunk)], ['textStream', (chunk) => chunk]]) {
      let stream;
      try {
        stream = methods[name].call(blob);
      } catch (error) {
        result[name] = `${error.name}`;
        continue;
      }
      if (readsStream) {
        const [state, value] = await settle(stream.getReader().read());
        result[name] = [stream instanceof Realm.ReadableStream, state, state === 'fulfilled' ? decode(value.value) : null];
      } else {
        result[name] = [stream instanceof Realm.ReadableStream];
      }
    }
    const sliced = methods.slice.call(blob, 1, 3);
    result.slice = [sliced instanceof Realm.Blob, await settle(sliced.text())];
    return result;
  };

  // The methods of a removed frame's Blob.prototype, on a blob of this window.
  {
    const element = frame();
    const methods = element.contentWindow.Blob.prototype;
    element.remove();
    out['removed frame methods'] = await reads(new Blob(['foobar']), methods, window);
  }
  // This window's methods on a blob of a frame.
  {
    const element = frame();
    out['frame blob'] = await reads(new element.contentWindow.Blob(['foobar']), Blob.prototype, element.contentWindow);
    element.remove();
  }
  // This window's methods on a blob of a frame that is gone, whose streams are not read: Blink's reader refuses a read
  // in a realm that is gone, which is the streams' own rule.
  {
    const element = frame();
    const realm = element.contentWindow;
    const blob = new realm.Blob(['foobar']);
    const Realm = {Promise: realm.Promise, ReadableStream: realm.ReadableStream, Blob: realm.Blob};
    element.remove();
    out['removed frame blob'] = await reads(blob, Blob.prototype, Realm, false);
  }
  return out;
})()
