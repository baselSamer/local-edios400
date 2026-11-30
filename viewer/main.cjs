const { app, BrowserWindow, ipcMain, session } = require('electron');
const { isIPv4 } = require('node:net');
const path = require('node:path');
const { createYoloWorker } = require('./yolo.cjs');

const maxJpegBytes = 2 * 1024 * 1024;
let window;
let yoloSession;

function checkViewer(event) {
  if (event.sender !== window?.webContents || event.senderFrame !== window.webContents.mainFrame) {
    throw new Error('Unknown camera viewer');
  }
}

async function captureJpeg(address, signal = AbortSignal.timeout(10_000)) {
  if (typeof address !== 'string' || !isIPv4(address)) {
    return { error: 'Enter the camera’s IPv4 address.' };
  }

  try {
    const response = await fetch(`http://${address}/capture`, {
      redirect: 'error',
      signal,
    });
    if (!response.ok) {
      await response.body?.cancel();
      return { error: `The camera returned HTTP ${response.status}. Try capturing again.` };
    }
    if (response.headers.get('content-type') !== 'image/jpeg' || !response.body) {
      await response.body?.cancel();
      return { error: 'The camera did not return a JPEG.' };
    }

    const chunks = [];
    let total = 0;
    for await (const chunk of response.body) {
      total += chunk.length;
      if (total > maxJpegBytes) {
        return { error: 'The JPEG exceeds 2 MB.' };
      }
      chunks.push(chunk);
    }
    return { jpeg: new Uint8Array(Buffer.concat(chunks, total)) };
  } catch {
    return { error: 'Could not reach the camera. Check its address and Wi-Fi connection.' };
  }
}

ipcMain.handle('camera:capture', (event, address) => {
  checkViewer(event);
  return captureJpeg(address);
});

function stopYolo() {
  const session = yoloSession;
  yoloSession = undefined;
  session?.abort.abort();
  session?.worker?.close();
}

ipcMain.handle('camera:yolo-stop', (event) => {
  checkViewer(event);
  stopYolo();
});

ipcMain.handle('camera:yolo-frame', async (event, address) => {
  checkViewer(event);
  const session = yoloSession ??= { abort: new AbortController(), busy: false };
  if (session.busy) return { error: 'YOLO is processing a frame.' };

  session.busy = true;
  try {
    const capture = await captureJpeg(address, AbortSignal.any([
      session.abort.signal,
      AbortSignal.timeout(10_000),
    ]));
    if (yoloSession !== session) return { error: 'YOLO stopped.' };
    if (capture.error) {
      stopYolo();
      return capture;
    }

    session.worker ??= createYoloWorker();
    const result = await session.worker.detect(capture.jpeg);
    if (result.error && yoloSession === session) stopYolo();
    return result;
  } finally {
    session.busy = false;
  }
});

function openWindow() {
  window = new BrowserWindow({
    width: 1000,
    height: 760,
    minWidth: 560,
    minHeight: 580,
    backgroundColor: '#101719',
    autoHideMenuBar: true,
    webPreferences: {
      preload: path.join(__dirname, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });
  window.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  window.webContents.on('will-navigate', (event) => event.preventDefault());
  window.loadFile(path.join(__dirname, 'index.html'));
  window.on('closed', () => {
    stopYolo();
    window = null;
  });
}

app.whenReady().then(() => {
  session.defaultSession.setPermissionRequestHandler((_contents, _permission, callback) => callback(false));
  openWindow();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) openWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
