import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createServer } from 'node:net';
import { mkdtempSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { FrameSplitter, RwuForwarder } from './rwu.mjs';

test('splits on 0x00 and keeps partial frames across chunks', () => {
  const s = new FrameSplitter();
  assert.deepEqual(s.push(Uint8Array.from([0, 1, 2])), []);
  const out = s.push(Uint8Array.from([3, 0, 0, 4, 0]));
  assert.deepEqual(out.map((b) => [...b]), [[1, 2, 3, 0], [4, 0]]);
});

test('drops oversize frames and resynchronises', () => {
  const s = new FrameSplitter(4);
  const out = s.push(Uint8Array.from([1, 2, 3, 4, 5, 6, 0, 7, 0]));
  assert.deepEqual(out.map((b) => [...b]), [[7, 0]]);
  assert.equal(s.overflows, 1);
});

test('forwards whole frames from a device file to TCP', async () => {
  const dir = mkdtempSync(join(tmpdir(), 'sg-rwu-'));
  const dev = join(dir, 'tty');
  writeFileSync(dev, Buffer.alloc(0));
  const got = [];
  const srv = createServer((c) => c.on('data', (d) => got.push(...d)));
  await new Promise((r) => srv.listen(0, '127.0.0.1', r));
  const fwd = new RwuForwarder({ device: dev, target: `127.0.0.1:${srv.address().port}`, log: () => {} });
  fwd.connect();
  await new Promise((r) => setTimeout(r, 150));
  writeFileSync(dev, Buffer.from([5, 6, 0, 9]));
  fwd.openSerial();
  await new Promise((r) => setTimeout(r, 200));
  assert.deepEqual(got, [5, 6, 0]);
  assert.equal(fwd.status.frames_sent, 1);
  fwd.stop();
  srv.close();
});
