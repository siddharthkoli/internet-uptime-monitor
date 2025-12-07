# Per-day Bitmask Storage — Design & Flow

This document summarizes the compact per-day bitmask storage implementation added to the firmware, the upload flow, and the APIs you can use. It covers file formats, atomic write semantics, batching, migration, edge-cases, and test steps.

**Location**
- Implementation: `src/storage_binary.cpp`
- Public storage API: `include/storage.h`
- Binary helpers / declarations: `include/storage_binary.h`
- Helpers moved to: `include/utils.h`, `src/utils.cpp`
- `main` integration: `src/main.ino`
- Constants: `include/constants.h`

---

## Summary
- Failed minutes are stored per calendar day in a compact 1440-bit bitmask (180 bytes) inside a binary file `/fail_YYYYMMDD.bin`.
- A small 4-byte `last_successful_upload` file stores the last confirmed uploaded minute with date+minute packing, enabling safe bookkeeping.
- Files are written atomically (write to `.tmp` then rename) to avoid partial corruption.
- Historical failed minutes are uploaded in bounded JSON batches (default payload cap 16 KB). A `FailedMinutesBatchGenerator` class yields batches and handles clearing bits after successful uploads.
- Migration from the old newline-delimited JSON (`/failed_logs.txt`) is performed at boot if present.

---

## On-disk formats

### Per-day bitmask file: `/fail_YYYYMMDD.bin`
- Header (6 bytes): 4 bytes magic `FMB1`, 1 byte version (1), 1 byte reserved
- Body (180 bytes): 1440 bits — bit N => minute N (0..1439) of the day
- Total: 186 bytes

Notes
- Bit ordering: within each byte the LSB represents the smaller minute index.
- File naming encodes the date (YYYYMMDD). A file per day keeps boundaries natural at midnight.

### Last successful upload: `/last_successful_upload.dat`
- 4 bytes (little-endian) packed structure:
  - bits 0–4: day (1–31)
  - bits 5–8: month (1–12)
  - bits 9–15: year offset from 2025 (0–127 → covers 2025–2152)
  - bits 16–26: minute-of-day (0–1439)
  - remaining bits reserved

This provides minute-level resolution for the last confirmed upload.

---

## Key functions & classes

Files and primary symbols to inspect:
- `include/storage.h`: public storage API (keeps signatures compatible): `storageInit`, `saveFailedLog`, `readFailedLogs`, `clearFailedLogs`.
- `include/storage_binary.h`: detailed binary helpers and `FailedMinutesBatchGenerator` declaration.
- `src/storage_binary.cpp`: implementation of read/write, generator, migration, recovery.
- `include/utils.h` / `src/utils.cpp`: `bitSet`, `bitClear`, `bitTest`, `bitCount`, `makeFailFilenameForDate`.
- `src/main.ino`: integrates batch upload after a successful current-minute upload.

Important APIs:
- `bool writeDayBitmaskAtomic(const String &filename, const uint8_t buf[180])` — atomic write helper.
- `bool readDayBitmask(const String &filename, uint8_t buf[180])` — read and validate header.
- `DateMinute readLastSuccessfulUpload()` / `bool writeLastSuccessfulUpload(const DateMinute &dm)` — last success R/W.
- `class FailedMinutesBatchGenerator` — constructor accepts `batchSize` (# entries). Methods: `hasNext()`, `nextBatch()`, `markBatchSuccess()`, `getLatestUploadedMinute()`.

---

## Runtime flows

### Recording a failure (per-minute loop)
1. In the main loop, construct current-minute JSON and attempt `httpPost()`.
2. If POST fails, call `saveFailedLog(jsonStr)` (API preserved). The implementation does:
   - Get current NTP date/time.
   - Load the day's 180-byte buffer from `/fail_YYYYMMDD.bin` (or zero it if missing).
   - `bitSet(buf, minuteOfDay)` and persist via `writeDayBitmaskAtomic`.
3. No bits are set for minutes the device did not observe (i.e., device offline or powered off). We only record observed failed POSTs.

### Successful current-minute upload
1. If the current minute POST succeeds, update `last_successful_upload` with the date and minute using `writeLastSuccessfulUpload()`.
2. After that, attempt to send historical failures using `FailedMinutesBatchGenerator`.

### Uploading historical failures (batched)
1. Construct a `FailedMinutesBatchGenerator(batchSize)` where `batchSize = floor(BATCH_PAYLOAD_CAP_BYTES / avgEntrySize)` (default cap = 16 KB). The code currently assumes avgEntrySize ≈ 85 bytes and computes a batch size accordingly.
2. Loop: while `batchGen.hasNext()`:
   - `String batch = batchGen.nextBatch()` — returns a JSON array string with up to `batchSize` objects.
   - Attempt `httpPost(batch, EDGE_FUNCTION_URL, EDGE_FUNCTION_JWT)` with retry/backoff.
   - On success: `batchGen.markBatchSuccess()` — this clears bits for the minutes included in that batch and persists the updated day files or deletes empty day files. Also read `batchGen.getLatestUploadedMinute()` and call `writeLastSuccessfulUpload()` with that minute.
   - On failure: stop processing further batches until next opportunity (respect retry policy).
3. The generator scans day files in chronological order and yields entries in date → minute order.

### Clearing & housekeeping
- After a batch clears all bits in a day file, `writeDayBitmaskAtomic` is not called; the canonical file is deleted (`SPIFFS.remove(filename)`).
- `clearFailedLogs()` removes all `/fail_*.bin` files (used for manual reset or testing).

---

## Migration & boot recovery

### Migration
- `migrateOldLogs()` runs at `storageInit()`.
- If `/failed_logs.txt` exists, the function reads it line-by-line, parses JSON lines, and sets corresponding bits in per-day buffers. The migration writes per-day `.tmp` files and renames to canonical files on success, then renames `/failed_logs.txt` → `/failed_logs.txt.bak`.
- The migration is idempotent and tolerant of parse errors (logs and skips malformed lines).

### Boot recovery
- `bootRecovery()` looks for `.tmp` files and attempts to recover them:
  - If canonical file missing, rename `.tmp` → canonical.
  - If canonical exists, the `.tmp` is discarded.
- This protects against incomplete operations left after power loss.

---

## Atomicity & flash wear
- Writes are atomic: write to `.tmp` then rename. This avoids leaving half-written canonical files.
- Frequent bit flips on the same day rewrite the whole 186-byte file. To reduce wear you can keep today's buffer in RAM and flush periodically, but current implementation writes immediately for durability.
- Removing CRC reduced complexity; if you need integrity checks later we can reintroduce a footer CRC.

---

## Batching tuning
- Default payload cap `BATCH_PAYLOAD_CAP_BYTES = 16384` (16 KB).
- Average serialized entry size (estimate): 70–120 bytes depending on `DEVICE_ID` length and whether a `date` field is included.
- Formula: `batchSize = floor(BATCH_PAYLOAD_CAP_BYTES / avgEntrySize)`
- Heuristics:
  - Start with `avgEntrySize = 85` and tune after measuring serialized sizes via logging.
  - Before building a batch, optionally check `ESP.getFreeHeap()` and reduce `batchSize` if memory is low.
  - Send one batch per main loop iteration (or per N seconds) to avoid blocking minute cadence. If uploads still cause missed minutes, consider using a FreeRTOS uploader task.

---

## Edge cases & behavior
- Date changes (midnight) are handled naturally because minute bits are stored in date-named files.
- If the device's clock is corrected by NTP, subsequent minutes use the corrected date; no retroactive marking occurs for unobserved minutes.
- We explicitly do NOT backfill minutes for periods the device was offline — only record minutes where an upload was attempted and failed.
- Partial batch success: the code clears only the minutes included in a successful batch. If the server returns partial per-item success, `markBatchSuccess()` could be adapted to clear only acknowledged items (server must support that semantics).

---

## Testing & verification

### Build & run
```bash
cd firmware
platformio run
platformio run -e esp32doit-devkit-v1 -t upload
platformio device monitor -b 115200
```

### Manual tests
- Simulate network failure and confirm `/fail_YYYYMMDD.bin` is created and has a bit set for the failed minute (use serial debug to print `bitCount`).
- Restore network and confirm batches are produced, POSTed, and then the day files are cleared.
- Test migration by creating a sample `/failed_logs.txt` on SPIFFS and rebooting; verify migration to `/fail_YYYYMMDD.bin` and that original file is `.bak`ed.
- For boot recovery test: create a `.tmp` file and simulate a boot; verify `bootRecovery()` promotes/rejects temp files as expected.

---

## Where to look in the code
- `src/storage_binary.cpp` — read/write logic, generator, migration, recovery.
- `include/storage_binary.h` — types and class declarations.
- `include/storage.h` — public wrapper API used by `main.ino`.
- `src/main.ino` — how `saveFailedLog`, `writeLastSuccessfulUpload`, and the batch generator are used.
- `src/utils.cpp` / `include/utils.h` — bit helpers & filename helper.

---

## Next actions (optional)
- Run a full `platformio run` and fix any compile or link issues on your machine.
- Add unit tests for `bitSet/bitTest/bitCount` and for read/write round-trips (PlatformIO Unity framework).
- Add optional streaming upload to avoid building large in-memory strings if batches become very large.

---

If you want, I can add this file to the repo (already created at `docs/bitmask-storage.md`) and/or update any docstrings in headers to reference this doc. Want me to open a PR-style patch or run the build next?