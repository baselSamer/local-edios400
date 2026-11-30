const { app, BrowserWindow, ipcMain, session } = require('electron');
const { isIPv4 } = require('node:net');
const path = require('node:path');

const maxJpegBytes = 2 * 1024 * 1024;
let window;

ipcMain.handle('camera:capture', async (event, address) => {
  if (event.sender !== window?.webContents || event.senderFrame !== window.webContents.mainFrame) {
    throw new Error('Unknown camera viewer');
  }
  if (typeof address !== 'string' || !isIPv4(address)) {
    return { error: 'Enter the camera’s IPv4 address.' };
  }

  try {
    const response = await fetch(`http://${address}/capture`, {
      redirect: 'error',
      signal: AbortSignal.timeout(10_000),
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
  window.on('closed', () => { window = null; });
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
