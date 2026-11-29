// Local contract tests for Code.gs; no Google account or network is used.
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
let rows = [], token, maxRows = 1000, busy = false, assertions = 0;
const range = (r, c, n, m) => ({
  setValues(values) { values.forEach((row, i) => { rows[r - 1 + i] ||= []; row.forEach((v, j) => { rows[r - 1 + i][c - 1 + j] = v; }); }); return this; },
  getValues() { return Array.from({length: n}, (_, i) => Array.from({length: m}, (_, j) => rows[r - 1 + i]?.[c - 1 + j] ?? '')); },
  setNumberFormat() { return this; }, setFontWeight() { return this; }, setBackground() { return this; }, setFontColor() { return this; }
});
const sheet = {
  getRange(r, c, n, m) { return typeof r === 'string' ? range(1, 1, 1, 1) : range(r, c, n, m); },
  getLastRow() { return rows.length; }, getMaxRows() { return maxRows; }, insertRowsAfter(_, count) { maxRows += count; },
  setFrozenRows() {}, setColumnWidth() {}
};
const context = vm.createContext({
  PropertiesService: {getScriptProperties: () => ({getProperty: () => token, setProperty: (_, value) => { token = value; }})},
  SpreadsheetApp: {openById: () => ({getSheetByName: () => sheet, insertSheet: () => sheet}), flush() {}},
  LockService: {getScriptLock: () => { let held = false; return {tryLock: () => (held = !busy), hasLock: () => held, releaseLock: () => { held = false; }}; }},
  Utilities: {getUuid: () => 'test-uuid', Charset: {UTF_8: 'UTF-8'}, base64Encode: text => Buffer.from(text, 'utf8').toString('base64'), base64Decode: text => Buffer.from(text, 'base64'), newBlob: bytes => ({getDataAsString: () => Buffer.from(bytes).toString('utf8')})},
  ContentService: {MimeType: {JSON: 'json'}, createTextOutput: text => ({text, setMimeType() { return this; }})}
});
vm.runInContext(fs.readFileSync(path.join(__dirname, 'Code.gs'), 'utf8'), context);
const check = (value, message) => { assertions++; assert.ok(value, message); };
const call = request => JSON.parse(context.doPost({postData: {contents: JSON.stringify({token, ...request})}}).text);
const fixture = process.argv[2] ? JSON.parse(fs.readFileSync(process.argv[2], 'utf8')) : {schemaVersion: 1, profileId: 'CH1.Subway', udsVersion: '9.7', sky: {properties: {}}, weather: {properties: {}}, localPP: {settings: {}}};
context.setupEnvironmentSync();
check(rows.length === 1, 'setup creates header');
const id = fixture.profileId;
const raw = JSON.stringify(fixture);
check(!call({action: 'publish', profileId: id, token: 'wrong', snapshotJson: raw}).ok && rows.length === 1, 'unauthorized writes rejected');
check(!call({action: 'fetch', profileId: id}).ok, 'missing profile rejected');
check(call({action: 'publish', profileId: id, snapshotJson: raw}).revision === 1, 'first revision published');
let received = call({action: 'fetch', profileId: id});
check(received.ok && received.snapshotJson === raw, 'exact snapshot text round trip');
const changed = structuredClone(fixture);
changed.sky.properties.ProtocolTest = '=한국어 / quotes " and emoji 🌫️'.repeat(4000);
const large = JSON.stringify(changed);
check(large.length < 524288, 'fixture is inside protocol limit');
check(call({action: 'publish', profileId: id, snapshotJson: large}).revision === 2, 'next revision published');
received = call({action: 'fetch', profileId: id});
check(received.revision === 2 && received.snapshotJson === large, 'long Unicode data round trips across chunks');
const parts = rows.filter(row => row[0] === id && row[1] === 2);
check(parts.length > 1 && parts.every(row => row[7].length <= 30004 && row[7].startsWith('b64:')), 'payload cells are bounded and formula safe');
const other = structuredClone(fixture); other.profileId = 'CH1.Boss';
check(call({action: 'publish', profileId: other.profileId, snapshotJson: JSON.stringify(other)}).revision === 1, 'profile revisions isolated');
const oldToken = token, beforeRows = rows.length;
context.setupEnvironmentSync();
check(token === oldToken && rows.length === beforeRows, 'setup preserves token and records');
check(!call({action: 'publish', profileId: id, snapshotJson: JSON.stringify({...fixture, schemaVersion: 2})}).ok, 'unsupported schema rejected');
check(!call({action: 'publish', profileId: '=BAD', snapshotJson: raw}).ok, 'invalid IDs rejected');
check(!call({action: 'unknown', profileId: id}).ok, 'unknown action rejected');
busy = true;
check(!call({action: 'fetch', profileId: id}).ok, 'busy sheet returns retryable error');
busy = false;
const removed = parts[parts.length - 1]; rows.splice(rows.indexOf(removed), 1);
check(!call({action: 'fetch', profileId: id}).ok, 'partial latest revision rejected instead of returning stale data');
rows.push(removed);
const oldPart = removed[5]; removed[5] = 1;
check(!call({action: 'fetch', profileId: id}).ok, 'duplicate chunk index rejected');
removed[5] = oldPart;
rows[0][0] = 'bad header';
check(!call({action: 'fetch', profileId: id}).ok, 'altered transport header rejected');
console.log(`PASS: ${assertions} Apps Script contract checks${process.argv[2] ? ' using real Unreal snapshot' : ''}`);
