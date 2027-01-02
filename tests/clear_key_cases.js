// What navigator.mediaCapabilities.decodingInfo() gives a page that asks for ClearKey, org.w3.clearkey.
// tests/test_page_media_capabilities.py runs it in a Page, and Chrome ran it for tests/data/media_capabilities_cases.json.
// The promise gives each question with its answer, a digit each for supported, smooth and powerEfficient, or
// the error, and the configuration of the key system's access, null without one; and what the access is like.
(async () => {
  const keySystem = 'org.w3.clearkey';
  const video = (contentType, more) => ({contentType, width: 1280, height: 720, bitrate: 1e6, framerate: 30, ...more});
  const vp8 = video('video/webm; codecs="vp8"');
  const opus = {contentType: 'audio/webm; codecs="opus"'};
  const both = {type: 'file', video: vp8, audio: opus};
  const withKeySystem = (streams, more) => ({type: 'file', ...streams, keySystemConfiguration: {keySystem, ...more}});
  const ofVideo = (more) => withKeySystem({video: vp8}, more);
  const requirements = ['required', 'optional', 'not-allowed'];
  const schemes = [null, '', 'cenc', 'cbcs', 'cbcs-1-9', 'cens', 'CENC'];

  const questions = [
    ...[keySystem, 'ORG.W3.CLEARKEY', ` ${keySystem}`, `${keySystem}.sub`, `webkit-${keySystem}`, 'org.w3'].map((name) => ofVideo({keySystem: name})),
    withKeySystem({audio: opus}), withKeySystem(both), withKeySystem(both, {audio: {}, video: {}}),
    ...['', 'cenc', 'webm', 'keyids', 'CENC', 'sinf', 'caf\u00e9'].map((initDataType) => ofVideo({initDataType})),
    ...requirements.flatMap((distinctiveIdentifier) => requirements.map((persistentState) => ofVideo({distinctiveIdentifier, persistentState}))),
    ...[[], ['temporary'], ['temporary', 'temporary'], ['persistent-license'], ['temporary', 'persistent-license'], ['Temporary'], ['']]
      .flatMap((sessionTypes) => [ofVideo({sessionTypes}), ofVideo({sessionTypes, persistentState: 'required'})]),
    ...['', 'SW_SECURE_CRYPTO', ' '].flatMap((robustness) => [ofVideo({video: {robustness}}), withKeySystem({audio: opus}, {audio: {robustness}})]),
    ...schemes.flatMap((encryptionScheme) => [ofVideo({video: {encryptionScheme}}), withKeySystem({audio: opus}, {audio: {encryptionScheme}})]),
    withKeySystem(both, {audio: {encryptionScheme: 'cenc'}, video: {encryptionScheme: 'cbcs'}}),
    withKeySystem(both, {audio: {robustness: 'x'}}), withKeySystem(both, {video: {robustness: 'x'}}),
    withKeySystem({...both, audio: {contentType: 'audio/mpeg'}}), withKeySystem({...both, video: video('video/webm; codecs="vp09.01.10.08"')}),
    withKeySystem({video: {...vp8, width: 16384, height: 16384}}), withKeySystem({video: {...vp8, width: 0, height: 0}}),
    ...[
      'video/webm; codecs="vp8"', 'video/webm; codecs=vp8', 'VIDEO/WebM; CODECS="vp8"', ' video/webm; codecs="vp8"', 'video/webm; codecs=" vp8 "',
      'video/webm; codecs="vp9"', 'video/webm; codecs="vp09.00.10.08"', 'video/webm; codecs="vp09.01.10.08"', 'video/webm; codecs="vp09.02.10.10"',
      'video/webm; codecs="vp09.03.10.10"', 'video/webm; codecs="av01.0.04M.08"', 'video/webm; codecs="av01.1.04M.08"', 'video/webm; codecs="av01.2.04M.10"',
      'video/mp4; codecs="avc1.42E01E"', 'video/mp4; codecs="avc3.640028"', 'video/mp4; codecs="avc1.F4001E"', 'video/mp4; codecs="vp09.00.10.08"',
      'video/mp4; codecs="vp09.01.10.08"', 'video/mp4; codecs="vp09.02.10.10"', 'video/mp4; codecs="av01.0.04M.08"', 'video/mp4; codecs="hvc1.1.6.L93.B0"',
      'video/mp4; codecs="hev1.2.4.L93.B0"', 'video/mp4; codecs="hvc1.3.E.L93.B0"', 'video/mp4; codecs="hvc1.4.10.L93.B0"', 'video/x-m4v; codecs="avc1.42E01E"',
      'video/matroska; codecs="avc1.42E01E"', 'video/x-matroska; codecs="vp8"', 'video/mp2t; codecs="avc1.42E01E"', 'application/mp4; codecs="avc1.42E01E"',
    ].flatMap((contentType) => ['file', 'media-source'].map((type) => ({...withKeySystem({video: {...vp8, contentType}}), type}))),
    ...[
      'audio/webm; codecs="opus"', 'audio/webm; codecs="vorbis"', 'audio/mp4; codecs="opus"', 'audio/mp4; codecs="flac"', 'audio/mp4; codecs="fLaC"',
      'audio/mp4; codecs="mp4a.40.2"', 'audio/mp4; codecs="mp4a.40.5"', 'audio/mp4; codecs="mp4a.40.42"', 'audio/mp4; codecs="mp4a.67"', 'audio/mp4; codecs="mp4a.69"',
      'audio/mp4; codecs="mp4a.6B"', 'audio/mp4; codecs="mp3"', 'audio/mp4; codecs="iamf.000.000.Opus"',
      'audio/mp4; codecs="iamf.000.000.Opus.x"', 'audio/mp4; codecs="iamf.000.000.Opus.\u00e9"',
      'audio/mp4; codecs="iamf\u0000,\topus"', 'audio/mp4; codecs="iamf\u0000,\u0001opus"',
      'audio/mp4; codecs="ac-3"', 'audio/x-m4a; codecs="mp4a.40.2"',
      'audio/mpeg', 'audio/mpeg; codecs="mp3"', 'audio/aac', 'audio/flac', 'audio/wav; codecs="1"', 'audio/ogg; codecs="opus"', 'application/ogg; codecs="opus"',
    ].flatMap((contentType) => ['file', 'media-source'].map((type) => ({...withKeySystem({audio: {contentType}}), type}))),
  ];

  const {mediaCapabilities} = navigator;
  const answers = [];
  for (const question of questions) {
    answers.push(await mediaCapabilities.decodingInfo(question).then(
      ({supported, smooth, powerEfficient, keySystemAccess}) =>
        [question, [supported, smooth, powerEfficient].map(Number).join(''), keySystemAccess && keySystemAccess.getConfiguration()],
      (error) => [question, String(error), null]));
  }

  const whole = withKeySystem(both, {initDataType: 'webm', video: {encryptionScheme: 'cenc'}});
  const info = await mediaCapabilities.decodingInfo(whole);
  const access = info.keySystemAccess;
  const configuration = access.getConfiguration();
  const parts = [configuration, configuration.sessionTypes, configuration.videoCapabilities, configuration.videoCapabilities[0]];
  const atOnce = [];
  const all = Object.entries({'a sound': withKeySystem({audio: opus}), 'a video': ofVideo(), 'none': ofVideo({initDataType: 'none'})})
    .map(([name, question]) => mediaCapabilities.decodingInfo(question).then(() => { atOnce.push(name); }));
  for (let i = 0; i < 50; i++) await null;
  const settledAtOnce = [...atOnce].sort();
  await Promise.all(all);
  return {
    answers,
    access: {
      info: JSON.stringify(info),
      type: [access instanceof MediaKeySystemAccess, String(access), access.keySystem],
      // The order of the members too.
      configuration: JSON.stringify(configuration),
      frozen: parts.map(Object.isFrozen),
      same: [access.getConfiguration() === configuration, (await mediaCapabilities.decodingInfo(whole)).keySystemAccess === access],
      atOnce: settledAtOnce,
    },
  };
})()
