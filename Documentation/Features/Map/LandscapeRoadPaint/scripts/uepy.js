// Minimal UE_MCP_Bridge client: node uepy.js <script.py> [resultVariable]
const net = require('net'), fs = require('fs'), crypto = require('crypto'), os = require('os'), path = require('path');
const dir = path.join(os.homedir(), '.ue-mcp', 'bridge');
const tf = fs.readdirSync(dir).find(f => f.endsWith('.token'));
const port = parseInt(tf), token = fs.readFileSync(path.join(dir, tf), 'utf8').trim();
let method = 'execute_python', params;
if (process.argv[2].endsWith('.py')) {
  params = { code: fs.readFileSync(process.argv[2], 'utf8') }; if (process.argv[3]) params.resultVariable = process.argv[3];
} else { method = process.argv[2]; const a3 = process.argv[3] || '{}'; params = JSON.parse(a3.startsWith('@') ? fs.readFileSync(a3.slice(1), 'utf8') : a3); }
const msg = JSON.stringify({ jsonrpc: '2.0', id: 1, method, params, timeoutMs: 600000 });
const s = net.connect(port, '127.0.0.1');
const key = crypto.randomBytes(16).toString('base64');
s.write(`GET / HTTP/1.1\r\nHost: 127.0.0.1:${port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: ${key}\r\nSec-WebSocket-Version: 13\r\nAuthorization: Bearer ${token}\r\n\r\n`);
let buf = Buffer.alloc(0), up = false, frags = [];
function send(str) {
  const p = Buffer.from(str), m = crypto.randomBytes(4); let h;
  if (p.length < 126) h = Buffer.from([0x81, 0x80 | p.length]);
  else if (p.length < 65536) { h = Buffer.alloc(4); h[0] = 0x81; h[1] = 0x80 | 126; h.writeUInt16BE(p.length, 2); }
  else { h = Buffer.alloc(10); h[0] = 0x81; h[1] = 0x80 | 127; h.writeBigUInt64BE(BigInt(p.length), 2); }
  const d = Buffer.from(p); for (let i = 0; i < d.length; i++) d[i] ^= m[i % 4];
  s.write(Buffer.concat([h, m, d]));
}
s.on('data', c => {
  buf = Buffer.concat([buf, c]);
  if (!up) { const i = buf.indexOf('\r\n\r\n'); if (i < 0) return; const hd = buf.slice(0, i).toString();
    if (!/ 101 /.test(hd.split('\r\n')[0])) { console.error(hd); process.exit(2); } up = true; buf = buf.slice(i + 4); send(msg); }
  while (buf.length >= 2) {
    const fin = buf[0] & 0x80, op = buf[0] & 0x0f; let len = buf[1] & 0x7f, off = 2;
    if (len === 126) { if (buf.length < 4) return; len = buf.readUInt16BE(2); off = 4; }
    else if (len === 127) { if (buf.length < 10) return; len = Number(buf.readBigUInt64BE(2)); off = 10; }
    if (buf.length < off + len) return;
    const p = buf.slice(off, off + len); buf = buf.slice(off + len);
    if (op === 8) { process.exit(0); }
    if (op === 9) continue;
    frags.push(p); if (!fin) continue;
    const t = Buffer.concat(frags).toString(); frags = [];
    let j; try { j = JSON.parse(t); } catch { console.log(t); continue; }
    if (j.method) continue; // progress notifications
    console.log(JSON.stringify(j.result ?? j.error, null, 1)); s.end(); process.exit(0);
  }
});
s.on('error', e => { console.error(e.message); process.exit(1); });
