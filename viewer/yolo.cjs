const { spawn } = require('node:child_process');
const path = require('node:path');
const { createInterface } = require('node:readline');

const yoloDirectory = path.join(__dirname, '..', 'yolo');
const python = process.platform === 'win32'
  ? path.join(yoloDirectory, '.venv', 'Scripts', 'python.exe')
  : path.join(yoloDirectory, '.venv', 'bin', 'python');
const setupError = 'YOLO could not start. Complete the Python and model setup in the README.';
const maxReplyLength = 4 * 1024 * 1024;

function createYoloWorker() {
  const child = spawn(python, ['-u', path.join(yoloDirectory, 'detect.py'), '--worker'], {
    cwd: yoloDirectory,
    stdio: ['pipe', 'pipe', 'pipe'],
    windowsHide: true,
  });
  const lines = createInterface({ input: child.stdout, crlfDelay: Infinity });
  const replies = lines[Symbol.asyncIterator]();
  let spawnError;
  child.on('error', (error) => { spawnError = error; });
  child.stdin.on('error', () => {});
  child.stderr.on('data', (chunk) => process.stderr.write(chunk));

  function close() {
    lines.close();
    child.stdin.destroy();
    child.kill();
  }

  return {
    close,
    async detect(jpeg) {
      let timedOut = false;
      const timeout = setTimeout(() => {
        timedOut = true;
        close();
      }, 60_000);
      try {
        child.stdin.write(JSON.stringify({ jpeg: Buffer.from(jpeg).toString('base64') }) + '\n');
        const reply = await replies.next();
        if (timedOut) return { error: 'YOLO timed out. Try starting detection again.' };
        if (spawnError || reply.done) return { error: setupError };
        if (reply.value.length > maxReplyLength) return { error: 'The YOLO response was too large.' };

        const result = JSON.parse(reply.value);
        if (typeof result.error === 'string') return { error: result.error };
        if (typeof result.jpeg !== 'string' || !Number.isSafeInteger(result.count)) {
          return { error: 'YOLO returned an invalid response.' };
        }
        return { jpeg: new Uint8Array(Buffer.from(result.jpeg, 'base64')), count: result.count };
      } catch {
        return { error: setupError };
      } finally {
        clearTimeout(timeout);
      }
    },
  };
}

module.exports = { createYoloWorker };
