const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('camera', {
  yoloFrame: (address) => ipcRenderer.invoke('camera:yolo-frame', address),
  stopYolo: () => ipcRenderer.invoke('camera:yolo-stop'),
  openPicoDashboard: (address) => ipcRenderer.invoke('pico:open-dashboard', address),
  capture: (address) => ipcRenderer.invoke('camera:capture', address),
});
