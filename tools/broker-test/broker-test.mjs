// Broker check for the device <-> backend contract.
// Usage: put the three flespi tokens into .env next to this file, then `node broker-test.mjs`.
// Tokens are read from the environment only and are never printed.

import mqtt from 'mqtt';

try { process.loadEnvFile('.env'); } catch { /* .env is optional if vars are already set */ }

const URL = process.env.MQTT_URL || 'mqtt://mqtt.flespi.io:1883';
const TOKENS = {
  devices: process.env.TOKEN_DEVICES,
  backend: process.env.TOKEN_BACKEND,
  mock: process.env.TOKEN_MOCK,
};
const ROOM = `aau-hack-ping_india/rooms/test-${Math.random().toString(36).slice(2, 8)}`;
const T = (name) => `${ROOM}/${name}`;
const WAIT = 3000;

for (const [k, v] of Object.entries(TOKENS)) {
  if (!v) { console.error(`Missing TOKEN_${k.toUpperCase()} in .env`); process.exit(1); }
}

const results = [];
const report = (ok, name, detail = '') => {
  results.push(ok);
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${name}${detail ? '  (' + detail + ')' : ''}`);
};

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function connect(role, extra = {}) {
  const client = await mqtt.connectAsync(URL, {
    username: TOKENS[role],
    clientId: `test-${role}-${Math.random().toString(36).slice(2, 8)}`,
    protocolVersion: 4,
    reconnectPeriod: 0,
    connectTimeout: 10000,
    ...extra,
  });
  client.on('error', () => {});
  return client;
}

// Resolves with the payload of the first message on `topic`, or null after `ms`.
function waitFor(client, topic, ms = WAIT) {
  return new Promise((resolve) => {
    const onMsg = (t, payload) => {
      if (t === topic) { cleanup(); resolve(payload); }
    };
    const timer = setTimeout(() => { cleanup(); resolve(null); }, ms);
    const cleanup = () => { clearTimeout(timer); client.off('message', onMsg); };
    client.on('message', onMsg);
  });
}

async function granted(client, topic) {
  try {
    const res = await client.subscribeAsync(topic, { qos: 0 });
    return res[0].qos !== 128;
  } catch {
    return false;
  }
}

// True if `subClient` gets nothing on `filter` after `pubClient` publishes to `topic`.
async function notDelivered(subClient, filter, pubClient, topic) {
  await subClient.subscribeAsync(filter, { qos: 0 }).catch(() => {});
  const got = new Promise((resolve) => {
    const onMsg = (t) => { if (t === topic) { subClient.off('message', onMsg); resolve(true); } };
    subClient.on('message', onMsg);
    setTimeout(() => { subClient.off('message', onMsg); resolve(false); }, WAIT);
  });
  await pubClient.publishAsync(topic, JSON.stringify({ v: 1, probe: true })).catch(() => {});
  const delivered = await got;
  await subClient.unsubscribeAsync(filter).catch(() => {});
  return !delivered;
}

async function main() {
  console.log(`Broker ${URL}, test room ${ROOM}\n`);

  // 1. All three tokens can log in.
  const c = {};
  for (const role of Object.keys(TOKENS)) {
    try {
      c[role] = await connect(role);
      report(true, `${role} token connects`);
    } catch (e) {
      report(false, `${role} token connects`, e.message);
    }
  }
  if (!c.devices || !c.backend || !c.mock) return;

  // 2. Allowed subscriptions.
  for (const name of ['telemetry', 'status', 'event']) {
    report(await granted(c.backend, T(name)), `backend may subscribe to ${name}`);
  }
  report(await granted(c.mock, T('cmd')), 'mock may subscribe to cmd');

  // 3. Allowed publishes arrive.
  let p = waitFor(c.backend, T('telemetry'));
  await c.devices.publishAsync(T('telemetry'), JSON.stringify({ v: 1, deviceId: 'test', people: 0, busy: 0, noise: 40, hum: 0 }));
  report(!!(await p), 'devices -> telemetry reaches backend');

  p = waitFor(c.mock, T('cmd'));
  await c.backend.publishAsync(T('cmd'), JSON.stringify({ v: 1, type: 'run_check', requestId: 'test-1' }));
  report(!!(await p), 'backend -> cmd reaches device');

  // 4. Photo sizes through the broker (base64 inside check_result).
  for (const kb of [20, 40, 64, 100]) {
    const data = Buffer.alloc(Math.floor(kb * 1024 * 0.75)).toString('base64');
    const msg = JSON.stringify({ v: 1, type: 'check_result', requestId: `size-${kb}`, status: 'ok', photo: { format: 'jpeg', width: 320, height: 240, data } });
    p = waitFor(c.backend, T('event'), 5000);
    await c.mock.publishAsync(T('event'), msg);
    const got = await p;
    report(!!got && got.length === msg.length, `check_result with ~${kb} KB photo arrives`, `${(msg.length / 1024).toFixed(0)} KB message`);
  }

  // 5. Retained status and last will.
  await c.devices.publishAsync(T('status'), JSON.stringify({ v: 1, deviceId: 'test', state: 'online', fw: 'test' }), { retain: true });
  await sleep(500);
  const late = await connect('backend');
  p = waitFor(late, T('status'));
  await late.subscribeAsync(T('status'));
  const retained = await p;
  report(!!retained && retained.toString().includes('online'), 'retained status is delivered to a late subscriber');

  const willClient = await connect('devices', {
    will: { topic: T('status'), payload: JSON.stringify({ v: 1, deviceId: 'test-will', state: 'offline' }), qos: 0, retain: true },
  });
  p = waitFor(late, T('status'), 8000);
  willClient.stream.destroy(); // drop the TCP connection without DISCONNECT, like a device losing power
  const will = await p;
  report(!!will && will.toString().includes('offline'), 'last will "offline" is published when a device drops');

  // 6. Forbidden actions are blocked.
  // flespi may answer a forbidden SUBSCRIBE with "granted" and then deliver nothing,
  // so these checks look at delivery, not at the SUBACK code.
  report(await notDelivered(c.devices, T('event'), c.mock, T('event')), 'devices may NOT read event (photos)');
  report(await notDelivered(c.devices, T('telemetry'), c.mock, T('telemetry')), 'devices may NOT read telemetry');
  report(await notDelivered(c.backend, T('cmd'), c.backend, T('cmd')), 'backend may NOT read cmd');
  report(await notDelivered(c.devices, 'aau-hack-ping_india/#', c.mock, T('event')), 'devices may NOT read everything');

  p = waitFor(c.mock, T('cmd'));
  await c.devices.publishAsync(T('cmd'), JSON.stringify({ v: 1, type: 'run_check', requestId: 'fake' })).catch(() => {});
  report(!(await p), 'devices may NOT send cmd (fake command is dropped)');

  p = waitFor(c.backend, T('telemetry')); // backend is subscribed to telemetry since step 2
  await c.backend.publishAsync(T('telemetry'), JSON.stringify({ v: 1, deviceId: 'fake' })).catch(() => {});
  report(!(await p), 'backend may NOT publish telemetry');

  // Clean up the retained status of the test room.
  const cleaner = await connect('devices');
  await cleaner.publishAsync(T('status'), '', { retain: true });

  for (const cl of [...Object.values(c), late, cleaner]) cl.end(true);
}

main()
  .catch((e) => { console.error('Test crashed:', e.message); results.push(false); })
  .finally(() => {
    const failed = results.filter((r) => !r).length;
    console.log(`\n${results.length - failed}/${results.length} passed`);
    process.exit(failed ? 1 : 0);
  });
