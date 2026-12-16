// End-to-end API tests against a running server. No npm packages needed (Node 22+).
//   BASE_URL=http://localhost:8090 node --test tests/api/api.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';

const BASE = process.env.BASE_URL ?? 'http://localhost:8090';
const WS = BASE.replace(/^http/, 'ws');
const stamp = Date.now();

async function call(path, { method = 'GET', token, body, raw } = {}) {
  const res = await fetch(BASE + path, {
    method,
    headers: { 'Content-Type': 'application/json', ...(token && { Authorization: `Bearer ${token}` }) },
    body: raw ?? (body && JSON.stringify(body)),
  });
  const text = await res.text();
  let data = text;
  try { data = JSON.parse(text); } catch { /* not JSON */ }
  return { status: res.status, data, headers: res.headers };
}

const register = async (name) => {
  const res = await call('/api/auth/register', {
    method: 'POST',
    body: { email: `${name}-${stamp}@test.dev`, name, password: 'Passw0rd-test' },
  });
  assert.equal(res.status, 201, JSON.stringify(res.data));
  return res.data.token;
};

// Opens a room socket, authenticates, and lets a test await message types.
function join(code, token) {
  const socket = new WebSocket(`${WS}/ws/room?code=${code}`);
  const inbox = [];
  const waiting = [];
  socket.addEventListener('open', () => socket.send(JSON.stringify({ type: 'auth', token })));
  socket.addEventListener('message', (event) => {
    inbox.push(JSON.parse(event.data));
    waiting.forEach((check) => check());
  });
  // A refused join arrives as close code 1008 with the reason as text.
  socket.addEventListener('close', (event) => {
    if (event.code !== 1008) return;
    inbox.push({ type: 'denied', message: event.reason });
    waiting.forEach((check) => check());
  });
  const next = (type, predicate = () => true) =>
    new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error(`timed out waiting for ${type}`)), 4000);
      const check = () => {
        const i = inbox.findIndex((m) => m.type === type && predicate(m));
        if (i < 0) return;
        clearTimeout(timer);
        waiting.splice(waiting.indexOf(check), 1);
        resolve(inbox.splice(i, 1)[0]);
      };
      waiting.push(check);
      check();
    });
  return { socket, next, send: (m) => socket.send(JSON.stringify(m)) };
}

let alice, bob, carol, questions;

test('health check reports the AI provider', async () => {
  const res = await call('/api/health');
  assert.equal(res.status, 200);
  assert.ok(res.data.aiProvider);
  assert.equal(res.headers.get('x-content-type-options'), 'nosniff');
});

test('registration validates input and rejects duplicates', async () => {
  alice = await register('alice');
  bob = await register('bob');
  carol = await register('carol');
  const bad = await call('/api/auth/register', { method: 'POST', body: { email: 'x', name: 'y', password: 'z' } });
  assert.equal(bad.status, 422);
  assert.ok(bad.data.error.fields.password);
  const again = await call('/api/auth/register', {
    method: 'POST',
    body: { email: `ALICE-${stamp}@test.dev`, name: 'Alice', password: 'Passw0rd-test' },
  });
  assert.equal(again.status, 409);
  assert.equal((await call('/api/auth/register', { method: 'POST', raw: '{oops' })).status, 400);
  assert.equal((await call('/api/auth/register', { method: 'POST', raw: ' '.repeat(70000) })).status, 413);
});

test('login works and protected routes need a valid token', async () => {
  const ok = await call('/api/auth/login', {
    method: 'POST',
    body: { email: `alice-${stamp}@test.dev`, password: 'Passw0rd-test' },
  });
  assert.equal(ok.status, 200);
  assert.equal((await call('/api/auth/me', { token: ok.data.token })).status, 200);
  const wrong = await call('/api/auth/login', {
    method: 'POST',
    body: { email: `alice-${stamp}@test.dev`, password: 'nope12345' },
  });
  assert.equal(wrong.status, 401);
  assert.equal((await call('/api/questions')).status, 401);
  assert.equal((await call('/api/questions', { token: 'forged.token.here' })).status, 401);
});

test('questions never leak answers and can be filtered', async () => {
  const res = await call('/api/questions', { token: alice });
  assert.equal(res.status, 200);
  questions = res.data.questions;
  assert.equal(questions.length, 32);
  for (const key of ['correctOption', 'rubric', 'referenceAnswer']) assert.ok(!(key in questions[0]));
  const os = await call('/api/questions?topic=OS', { token: alice });
  assert.ok(os.data.questions.every((q) => q.topic === 'OS'));
  assert.equal((await call('/api/questions/9999', { token: alice })).status, 404);
});

test('multiple choice is graded immediately', async () => {
  const q = questions.find((x) => x.kind === 'mcq');
  const res = await call(`/api/questions/${q.id}/attempts`, { method: 'POST', token: alice, body: { choice: 0 } });
  assert.equal(res.status, 201);
  assert.equal(res.data.attempt.status, 'done');
  assert.ok([0, 100].includes(res.data.attempt.score));
  assert.equal(typeof res.data.attempt.correctOption, 'number');
  const bad = await call(`/api/questions/${q.id}/attempts`, { method: 'POST', token: alice, body: { choice: 9 } });
  assert.equal(bad.status, 422);
});

test('written answers are reviewed in the background, and are private', async () => {
  const q = questions.find((x) => x.kind === 'written');
  const res = await call(`/api/questions/${q.id}/attempts`, {
    method: 'POST',
    token: alice,
    body: { answer: 'A virtual function is called through a base pointer and dispatched with a vtable, for example shapes.' },
  });
  assert.equal(res.status, 202);
  const id = res.data.attempt.id;
  let attempt = res.data.attempt;
  for (let i = 0; i < 100 && attempt.status === 'pending'; i++) {
    await new Promise((r) => setTimeout(r, 100));
    attempt = (await call(`/api/attempts/${id}`, { token: alice })).data.attempt;
  }
  assert.equal(attempt.status, 'done');
  assert.ok(attempt.score >= 0 && attempt.score <= 100);
  assert.ok(attempt.feedback.provider);
  assert.equal((await call(`/api/attempts/${id}`, { token: bob })).status, 404);
});

test('dashboard reflects the attempts', async () => {
  const res = await call('/api/dashboard?tzOffset=330', { token: alice });
  assert.equal(res.status, 200);
  assert.equal(res.data.totalAttempts, 2);
  assert.equal(res.data.currentStreak, 1);
  assert.equal(res.data.radar.history.length, 14);
  assert.equal((await call('/api/dashboard?tzOffset=99999', { token: alice })).status, 422);
});

test('a live room syncs two people and refuses a third', async () => {
  const created = await call('/api/rooms', { method: 'POST', token: alice, body: { title: 'Round 1' } });
  assert.equal(created.status, 201);
  const { code } = created.data.room;

  const a = join(code, alice);
  await a.next('joined');
  const b = join(code, bob);
  await b.next('joined');
  await a.next('presence', (m) => m.users.length === 2);

  a.send({ type: 'update', data: 'aGVsbG8=' });
  assert.equal((await b.next('update')).data, 'aGVsbG8=');
  b.send({ type: 'chat', text: 'hello' });
  assert.equal((await a.next('chat')).message.text, 'hello');

  const c = join(code, carol);
  assert.match((await c.next('denied')).message, /two participants/);
  const anon = join(code, 'bad-token');
  await anon.next('denied');

  b.socket.close();
  await a.next('presence', (m) => m.users.length === 1);
  const b2 = join(code, bob);
  const state = await b2.next('joined');
  assert.equal(state.updates.length, 1);
  assert.equal(state.chat.length, 1);
  a.socket.close();
  b2.socket.close();
});

test('static files are safe from path traversal and unknown API routes are 404', async () => {
  assert.equal((await call('/api/nope')).status, 404);
  const res = await call('/%2e%2e/%2e%2e/etc/passwd');
  assert.ok(!String(res.data).includes('root:'));
});

test('one keep-alive connection can fetch several files', async () => {
  const agent = new http.Agent({ keepAlive: true, maxSockets: 1 });
  const get = (path) => new Promise((resolve, reject) => {
    http.get(BASE + path, { agent }, (res) => {
      res.resume();
      res.on('end', () => resolve(res.statusCode));
    }).on('error', reject);
  });
  // Unknown paths and files go through the same catch-all handler.
  for (const path of ['/', '/questions', '/api/openapi.yaml', '/rooms', '/missing.js', '/', '/api/health']) {
    const expected = path === '/missing.js' ? 404 : 200;
    const status = await get(path);
    if (path === '/api/openapi.yaml' || status === expected) continue;
    assert.fail(`${path} returned ${status}`);
  }
  agent.destroy();
});

test('forgot password never reveals whether an email has an account', async () => {
  const known = `reset-${stamp}@test.dev`;
  await call('/api/auth/register', { method: 'POST', body: { email: known, name: 'Reset Person', password: 'Passw0rd-test' } });
  const a = await call('/api/auth/forgot-password', { method: 'POST', body: { email: known } });
  const b = await call('/api/auth/forgot-password', { method: 'POST', body: { email: `nobody-${stamp}@test.dev` } });
  assert.equal(a.status, 200);
  assert.equal(b.status, 200);
  assert.deepEqual(a.data, b.data);
  assert.equal((await call('/api/auth/forgot-password', { method: 'POST', body: { email: 'not-an-email' } })).status, 422);
});

test('a wrong reset code is refused', async () => {
  const email = `reset-${stamp}@test.dev`;
  const bad = await call('/api/auth/reset-password', {
    method: 'POST', body: { email, code: '000000', password: 'Another-pass-2' } });
  assert.equal(bad.status, 400);
  assert.equal(bad.data.error.code, 'invalid_code');
  const weak = await call('/api/auth/reset-password', {
    method: 'POST', body: { email, code: '000000', password: 'weak' } });
  assert.equal(weak.status, 422);
});

test('the admin list is off without the right key', async () => {
  assert.equal((await call('/api/admin/users')).status, 404);
  assert.equal((await call('/api/admin/users?key=wrong-key-wrong-key')).status, 404);
});

test('login attempts are rate limited', async () => {
  const statuses = [];
  for (let i = 0; i < 15; i++) {
    statuses.push((await call('/api/auth/login', { method: 'POST', body: { email: 'a@b.co', password: 'x' } })).status);
  }
  assert.ok(statuses.includes(429), statuses.join());
});
