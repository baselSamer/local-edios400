const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('camera', {
  capture: (address) => ipcRenderer.invoke('camera:capture', address),
});
