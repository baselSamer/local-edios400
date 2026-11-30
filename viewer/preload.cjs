const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('camera', {
  yoloFrame: (address) => ipcRenderer.invoke('camera:yolo-frame', address),
  stopYolo: () => ipcRenderer.invoke('camera:yolo-stop'),
  capture: (address) => ipcRenderer.invoke('camera:capture', address),
});
