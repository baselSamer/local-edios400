const { spawn } = require('node:child_process');
const { isIPv4 } = require('node:net');
const path = require('node:path');

const wavBytes = 96_044;
const voiceDirectory = path.join(__dirname, '..', 'voice');

async function recordWav(address, signal) {
  const response = await fetch(`http://${address}/api/microphone`, {
    method: 'POST',
    headers: { 'X-EDIOS-Mic-Test': 'record' },
    redirect: 'error',
    signal,
  });
  if (!response.ok || !response.body || response.headers.get('content-type') !== 'audio/wav') {
    await response.body?.cancel();
    throw new Error('The ESP32 microphone did not return a WAV recording.');
  }

  const chunks = [];
  let bytes = 0;
  for await (const chunk of response.body) {
    bytes += chunk.length;
    if (bytes > wavBytes) throw new Error('The ESP32 microphone recording was too large.');
    chunks.push(chunk);
  }
  if (bytes !== wavBytes) throw new Error('The ESP32 microphone recording was incomplete.');
  return Buffer.concat(chunks, bytes);
}

function recognize(wav, signal) {
  return new Promise((resolve) => {
    const child = spawn(path.join(voiceDirectory, '.venv', 'bin', 'python'), [
      path.join(voiceDirectory, 'recognize.py'),
    ], { signal, stdio: ['pipe', 'pipe', 'ignore'] });
    let output = '';
    child.stdout.setEncoding('utf8');
    child.stdout.on('data', (chunk) => { output += chunk; });
    child.stdin.on('error', () => {});
    child.on('error', () => resolve({
      error: signal.aborted ? 'Voice recognition stopped.' : 'Set up voice/.venv using the README first.',
    }));
    child.on('close', (code) => {
      try {
        if (code === 0) return resolve(JSON.parse(output));
      } catch {
        // Report a decoder failure if its output was incomplete.
      }
      resolve({ error: 'Voice recognition failed or timed out.' });
    });
    child.stdin.end(wav);
  });
}

async function listenForCommand(address, signal) {
  if (typeof address !== 'string' || !isIPv4(address)) {
    return { error: 'Enter the ESP32 camera IPv4 address.' };
  }
  try {
    const wav = await recordWav(address, AbortSignal.any([signal, AbortSignal.timeout(8000)]));
    return await recognize(wav, AbortSignal.any([signal, AbortSignal.timeout(10000)]));
  } catch {
    return { error: 'Could not record from the ESP32 microphone. Check its address and Wi-Fi.' };
  }
}

module.exports = { listenForCommand };
