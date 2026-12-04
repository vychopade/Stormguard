// SPDX-License-Identifier: Apache-2.0
// Roadside Weather Unit forwarder: reads the RWU Pico's USB serial stream
// (COBS frames, 0x00 delimited) and forwards whole frames to sg-controld's
// RWU listener on the car (TCP, default port 7601). The bridge does not
// decode or alter the frames; sg-controld checks CRC and the kF2Rwu flag.
//
// The USB CDC device ignores the baud rate. The port is opened as a plain
// file after `stty raw`, which works on Linux and macOS (not Windows).

import { createReadStream } from 'node:fs';
import { createConnection } from 'node:net';
import { spawnSync } from 'node:child_process';

/** Splits a byte stream into 0x00-terminated frames (delimiter kept). */
export class FrameSplitter {
  constructor(maxLen = 256) {
    this.maxLen = maxLen;
    this.buf = [];
    this.overflows = 0;
    this.discarding = false;
  }
  /** @param {Uint8Array} chunk @returns {Buffer[]} complete frames */
  push(chunk) {
    const out = [];
    for (const b of chunk) {
      if (b === 0) {
        if (this.buf.length > 0 && !this.discarding) out.push(Buffer.from([...this.buf, 0]));
        this.buf = [];
        this.discarding = false;
      } else if (this.discarding) {
        // drop until the next delimiter resynchronises
      } else if (this.buf.length >= this.maxLen) {
        this.overflows++;
        this.buf = [];
        this.discarding = true;
      } else {
        this.buf.push(b);
      }
    }
    return out;
  }
}

export class RwuForwarder {
  /** @param {{device: string, target: string, log?: (s: string) => void}} o */
  constructor({ device, target, log = console.log }) {
    this.device = device;
    this.target = target;
    this.log = log;
    this.status = { device, target, serial_open: false, connected: false, frames_in: 0, frames_sent: 0, dropped: 0 };
    this.sock = null;
    this.splitter = new FrameSplitter();
    this.stopped = false;
    this.stream = null;
  }

  stop() {
    this.stopped = true;
    this.stream?.destroy();
    this.sock?.destroy();
  }

  start() {
    this.openSerial();
    this.connect();
  }

  openSerial() {
    const flag = process.platform === 'darwin' ? '-f' : '-F';
    spawnSync('stty', [flag, this.device, 'raw', '-echo'], { stdio: 'ignore' });
    if (this.stopped) return;
    const s = createReadStream(this.device, { highWaterMark: 256 });
    this.stream = s;
    s.on('open', () => {
      this.status.serial_open = true;
      this.log(`rwu: reading ${this.device}`);
    });
    s.on('data', (d) => {
      for (const f of this.splitter.push(d)) {
        this.status.frames_in++;
        if (this.sock && this.status.connected) {
          this.sock.write(f);
          this.status.frames_sent++;
        } else {
          this.status.dropped++; // car offline: stale RWU data is useless, never queued
        }
      }
    });
    const reopen = (e) => {
      if (this.status.serial_open) this.log(`rwu: ${this.device} closed${e ? ` (${e.code || e.message})` : ''}`);
      this.status.serial_open = false;
      if (!this.stopped) setTimeout(() => this.openSerial(), 1000);
    };
    s.on('error', reopen);
    s.on('close', () => reopen());
  }

  connect() {
    if (this.stopped) return;
    const [host, port] = this.target.split(':');
    const sock = createConnection({ host, port: Number(port || 7601) });
    sock.setNoDelay(true);
    sock.on('connect', () => {
      this.status.connected = true;
      this.sock = sock;
      this.log(`rwu: forwarding to ${this.target}`);
    });
    sock.on('error', () => {});
    sock.on('close', () => {
      this.status.connected = false;
      this.sock = null;
      if (!this.stopped) setTimeout(() => this.connect(), 1000);
    });
  }
}
