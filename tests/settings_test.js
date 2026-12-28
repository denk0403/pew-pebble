// Run after pebble build. Exercise Clay and Pew together using the packaged JS.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const manifest = require('../build/appinfo.json');
const bundle = fs.readFileSync(__dirname + '/../build/pebble-js-app.js', 'utf8');
const storage = new Map();
const messages = [];

function launch() {
  const events = {};
  vm.runInNewContext(bundle, {
    localStorage: {
      getItem: key => storage.get(key) || null,
      setItem: (key, value) => storage.set(key, value)
    },
    Pebble: {
      addEventListener: (name, fn) => { events[name] = fn; },
      getAccountToken: () => '',
      getWatchToken: () => '',
      openURL: url => {
        assert.ok(url.startsWith('data:text/html'));
        const page = decodeURIComponent(url);
        for (const label of ['Sensitivity', 'Sound effects', 'Vibration', 'Save']) {
          assert.ok(page.includes(label));
        }
      },
      sendAppMessage: data => messages.push({ ...data })
    }
  });
  events.ready();
  return events;
}

assert.ok(manifest.capabilities.includes('configurable'));
let app = launch();
assert.equal(messages.length, 0);
// A settings record from a previous release must leave sensitivity unset.
storage.set('clay-settings', JSON.stringify({ SoundEnabled: false, VibrationEnabled: true }));
app = launch();
assert.deepEqual(messages.pop(), {
  [manifest.messageKeys.SoundEnabled]: 0,
  [manifest.messageKeys.VibrationEnabled]: 1
});
const levels = [0, 50, 95, 100];
for (const sound of [false, true]) {
  for (const vibration of [true, false]) {
    const level = levels.shift();
    app.showConfiguration();
    const response = JSON.stringify({
      Sensitivity: { value: level, precision: 0 },
      SoundEnabled: { value: sound },
      VibrationEnabled: { value: vibration }
    });
    const expected = {
      [manifest.messageKeys.Sensitivity]: level,
      [manifest.messageKeys.SoundEnabled]: Number(sound),
      [manifest.messageKeys.VibrationEnabled]: Number(vibration)
    };
    app.webviewclosed({ response: encodeURIComponent(response) });
    assert.deepEqual(messages.pop(), expected);
    app.showConfiguration();
    app.webviewclosed({ response: '' });
    assert.equal(messages.length, 0);
    app = launch();
    assert.deepEqual(messages.pop(), expected);
  }
}
console.log('Phone settings tests passed');
