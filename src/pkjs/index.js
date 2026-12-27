var Clay = require('@rebble/clay');

new Clay([
  { type: 'heading', defaultValue: 'Pew' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Shot feedback' },
      {
        type: 'toggle',
        messageKey: 'SoundEnabled',
        label: 'Sound effects',
        defaultValue: true
      },
      {
        type: 'toggle',
        messageKey: 'VibrationEnabled',
        label: 'Vibration',
        defaultValue: true
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
]);

// Clay sends changes on Save. Replay saved choices on startup in case
// the watch was disconnected or Pew was closed when the user saved.
Pebble.addEventListener('ready', function() {
  var saved = localStorage.getItem('clay-settings');
  if (saved) {
    Pebble.sendAppMessage(Clay.prepareSettingsForAppMessage(JSON.parse(saved)));
  }
});
