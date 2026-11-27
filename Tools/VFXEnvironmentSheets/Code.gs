// Bound Apps Script for Ter_EnvironmentProfiles. Run setupEnvironmentSync once, then deploy as a Web App.
const SHEET_ID = '1Y1DVQX1qVgXntGCWQ1jFNpdLb1UwiDezpP6CltzHLjA';
const TAB_NAME = 'EnvironmentProfiles';
const HEADERS = ['ProfileId', 'Revision', 'UpdatedAtUTC', 'SchemaVersion', 'UDSVersion', 'Part', 'PartCount', 'PayloadBase64'];
const MAX_SNAPSHOT = 524288;
const CHUNK_SIZE = 30000;

function setupEnvironmentSync() {
  const props = PropertiesService.getScriptProperties();
  if (!props.getProperty('ACCESS_TOKEN')) {
    props.setProperty('ACCESS_TOKEN', Utilities.getUuid() + Utilities.getUuid());
  }
  const sheet = environmentSheet_();
  sheet.setFrozenRows(1);
  sheet.getRange(1, 1, 1, HEADERS.length).setFontWeight('bold').setBackground('#16324f').setFontColor('#ffffff');
  sheet.setColumnWidth(1, 220);
  sheet.setColumnWidth(3, 190);
  sheet.setColumnWidth(8, 480);
  sheet.getRange('A:A').setNumberFormat('@');
  sheet.getRange('C:C').setNumberFormat('@');
  sheet.getRange('E:E').setNumberFormat('@');
  sheet.getRange('H:H').setNumberFormat('@');
  // Copy ACCESS_TOKEN from Project Settings > Script properties into the local Unreal Editor preferences.
  return 'Ready. Deploy as Web App; execute as yourself. The request token protects this endpoint.';
}

function doGet() {
  return json_({ok: false, error: 'Use authenticated POST from the Unreal editor.'});
}

function doPost(e) {
  let lock;
  try {
    const text = e && e.postData && e.postData.contents;
    if (!text || text.length > 3 * MAX_SNAPSHOT) throw new Error('Invalid request size.');
    const request = JSON.parse(text);
    const token = PropertiesService.getScriptProperties().getProperty('ACCESS_TOKEN');
    if (!token || typeof request.token !== 'string' || request.token !== token) throw new Error('Unauthorized.');
    if (typeof request.profileId !== 'string' || !/^[A-Za-z0-9_.-]{1,80}$/.test(request.profileId)) throw new Error('Invalid profile ID.');
    if (request.action !== 'publish' && request.action !== 'fetch') throw new Error('Unknown action.');
    lock = LockService.getScriptLock();
    if (!lock.tryLock(10000)) throw new Error('Sheet is busy; retry.');
    const sheet = environmentSheet_();
    const rows = sheet.getLastRow() > 1 ? sheet.getRange(2, 1, sheet.getLastRow() - 1, HEADERS.length).getValues() : [];
    const ownRows = rows.filter(row => row[0] === request.profileId);
    const revision = ownRows.reduce((max, row) => Math.max(max, Number(row[1]) || 0), 0);
    if (request.action === 'publish') {
      validateSnapshot_(request.snapshotJson, request.profileId);
      const snapshot = JSON.parse(request.snapshotJson);
      const encoded = Utilities.base64Encode(request.snapshotJson, Utilities.Charset.UTF_8);
      const count = Math.ceil(encoded.length / CHUNK_SIZE);
      const updated = new Date().toISOString();
      if (revision >= 2147483647) throw new Error('Revision limit reached.');
      const next = revision + 1;
      const data = Array.from({length: count}, (_, i) => [
        request.profileId, next, updated, snapshot.schemaVersion, snapshot.udsVersion,
        i + 1, count, 'b64:' + encoded.slice(i * CHUNK_SIZE, (i + 1) * CHUNK_SIZE)
      ]);
      // Append immutable revisions in one range write. Prefix avoids interpreting chunks as formulas.
      const start = sheet.getLastRow() + 1;
      if (start + count - 1 > sheet.getMaxRows()) sheet.insertRowsAfter(sheet.getMaxRows(), start + count - 1 - sheet.getMaxRows());
      sheet.getRange(start, 1, count, HEADERS.length).setValues(data);
      SpreadsheetApp.flush();
      return json_({ok: true, profileId: request.profileId, revision: next, updatedAtUTC: updated});
    }
    if (!revision) throw new Error('Profile has not been published.');
    const latest = ownRows.filter(row => Number(row[1]) === revision).sort((a, b) => Number(a[5]) - Number(b[5]));
    const count = Number(latest[0][6]);
    const updated = String(latest[0][2]);
    if (!Number.isInteger(count) || count < 1 || count > 100 || latest.length !== count) throw new Error('Incomplete revision; publish it again.');
    const encoded = latest.map((row, i) => {
      if (Number(row[5]) !== i + 1 || Number(row[6]) !== count || String(row[2]) !== updated || Number(row[3]) !== 1
          || row[4] !== latest[0][4] || typeof row[7] !== 'string' || !row[7].startsWith('b64:')) throw new Error('Corrupt revision.');
      return row[7].slice(4);
    }).join('');
    const snapshotJson = Utilities.newBlob(Utilities.base64Decode(encoded)).getDataAsString('UTF-8');
    validateSnapshot_(snapshotJson, request.profileId);
    return json_({ok: true, profileId: request.profileId, revision, updatedAtUTC: updated, snapshotJson});
  } catch (error) {
    return json_({ok: false, error: String(error.message || error).slice(0, 300)});
  } finally {
    if (lock && lock.hasLock()) lock.releaseLock();
  }
}

function validateSnapshot_(text, id) {
  if (typeof text !== 'string' || !text.length || text.length > MAX_SNAPSHOT) throw new Error('Invalid snapshot size.');
  const data = JSON.parse(text);
  if (data.schemaVersion !== 1 || data.profileId !== id || typeof data.udsVersion !== 'string' || !data.udsVersion
      || !data.sky || !data.weather || !data.localPP) throw new Error('Snapshot identity/schema is invalid.');
}

function environmentSheet_() {
  const book = SpreadsheetApp.openById(SHEET_ID);
  let sheet = book.getSheetByName(TAB_NAME);
  if (!sheet) sheet = book.insertSheet(TAB_NAME);
  if (!sheet.getLastRow()) sheet.getRange(1, 1, 1, HEADERS.length).setValues([HEADERS]);
  const header = sheet.getRange(1, 1, 1, HEADERS.length).getValues()[0];
  if (header.some((value, i) => value !== HEADERS[i])) throw new Error('EnvironmentProfiles header differs. Do not edit transport columns.');
  return sheet;
}

function json_(value) {
  return ContentService.createTextOutput(JSON.stringify(value)).setMimeType(ContentService.MimeType.JSON);
}
