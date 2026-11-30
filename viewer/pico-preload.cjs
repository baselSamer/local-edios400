const { ipcRenderer } = require('electron');

window.addEventListener('DOMContentLoaded', () => {
  if (!process.isMainFrame || location.href.split('#')[0] !== 'http://192.168.4.1/') return;

  const panel = document.querySelector('#esc-bench');
  const run = document.querySelector('#esc-run');
  const stop = document.querySelector('#esc-stop');
  if (!panel || !run || !stop) return;

  const listen = document.createElement('button');
  listen.type = 'button';
  listen.className = 'button';
  listen.textContent = 'Listen for Start or Stop';
  const status = document.createElement('p');
  status.setAttribute('role', 'status');
  panel.append(listen, status);

  let stopTimer;
  let focusVersion = 0;
  const clearStopTimer = () => clearTimeout(stopTimer);
  stop.addEventListener('click', clearStopTimer);
  window.addEventListener('blur', () => {
    focusVersion += 1;
    if (stopTimer) {
      clearStopTimer();
      stopTimer = undefined;
    }
  });

  listen.addEventListener('click', async () => {
    const version = focusVersion;
    listen.disabled = true;
    status.textContent = 'Recording for 3 seconds… Say Start or Stop.';
    try {
      const result = await ipcRenderer.invoke('pico:listen');
      if (result.error) {
        status.textContent = result.error;
      } else if (result.command === 'stop') {
        stop.click();
        status.textContent = 'Stop requested.';
      } else if (result.command === 'start') {
        if (version !== focusVersion || !document.hasFocus() || document.hidden ||
            panel.hidden || run.disabled) {
          status.textContent = 'Run is unavailable. Check the Pico bench status and try again.';
          return;
        }
        run.click();
        clearStopTimer();
        stopTimer = setTimeout(() => stop.click(), 6000);
        status.textContent = 'Run requested. Voice runs stop after 6 seconds.';
      } else {
        status.textContent = 'Say Start or Stop and try again.';
      }
    } catch {
      status.textContent = 'The voice command could not be processed.';
    } finally {
      listen.disabled = false;
    }
  });
});
