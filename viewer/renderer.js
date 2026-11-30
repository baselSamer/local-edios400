const form = document.querySelector('#capture-form');
const address = document.querySelector('#address');
const captureButton = document.querySelector('#capture');
const streamButton = document.querySelector('#stream');
const yoloButton = document.querySelector('#yolo');
const picoButton = document.querySelector('#pico');
const detections = document.querySelector('#detections');
const status = document.querySelector('#status');
const preview = document.querySelector('#preview');
const placeholder = document.querySelector('#placeholder');
const snapshot = document.querySelector('#snapshot');
const save = document.querySelector('#save');

let capturedAddress;
let snapshotUrl;
let streamImage;
let streamTimeout;
let yoloRun;
let detectionUrl;

address.value = localStorage.getItem('cameraAddress') || address.value;

function refreshControls() {
  streamButton.disabled = !capturedAddress || capturedAddress !== address.value.trim() || captureButton.disabled;
  streamButton.textContent = streamImage ? 'Stop live view' : 'Start live view';
  yoloButton.disabled = captureButton.disabled || !address.value.trim();
  yoloButton.textContent = yoloRun ? 'Stop YOLO' : 'Start YOLO';
}

function stopStream(message) {
  clearTimeout(streamTimeout);
  if (streamImage) {
    streamImage.removeAttribute('src');
    streamImage.remove();
    streamImage = undefined;
  }
  snapshot.hidden = !snapshotUrl;
  status.textContent = message;
  refreshControls();
}

function stopYolo(message) {
  if (!yoloRun) return;
  yoloRun = undefined;
  void window.camera.stopYolo().catch(() => {});
  detections.hidden = true;
  detections.removeAttribute('src');
  if (detectionUrl) {
    URL.revokeObjectURL(detectionUrl);
    detectionUrl = undefined;
  }
  placeholder.hidden = Boolean(snapshotUrl);
  snapshot.hidden = !snapshotUrl;
  status.textContent = message;
  refreshControls();
}

form.addEventListener('submit', async (event) => {
  event.preventDefault();
  if (captureButton.disabled) return;

  const cameraAddress = address.value.trim();
  captureButton.disabled = true;
  address.readOnly = true;
  stopYolo('');
  stopStream('Capturing JPEG…');

  try {
    const result = await window.camera.capture(cameraAddress);
    if (result.error) {
      status.textContent = result.error;
      return;
    }
    const nextUrl = URL.createObjectURL(new Blob([result.jpeg], { type: 'image/jpeg' }));
    const frame = new Image();
    frame.src = nextUrl;
    try {
      await frame.decode();
    } catch {
      URL.revokeObjectURL(nextUrl);
      status.textContent = 'The camera returned a JPEG that could not be opened.';
      return;
    }
    if (snapshotUrl) URL.revokeObjectURL(snapshotUrl);
    snapshotUrl = nextUrl;
    snapshot.src = snapshotUrl;
    snapshot.hidden = false;
    placeholder.hidden = true;
    capturedAddress = cameraAddress;
    save.href = snapshotUrl;
    save.download = `edios-${new Date().toISOString().replaceAll(':', '-')}.jpg`;
    save.hidden = false;
    localStorage.setItem('cameraAddress', cameraAddress);
    status.textContent = `Captured ${frame.naturalWidth} × ${frame.naturalHeight}`;
  } catch {
    status.textContent = 'The viewer could not capture a JPEG.';
  } finally {
    captureButton.disabled = false;
    address.readOnly = false;
    refreshControls();
  }
});

streamButton.addEventListener('click', () => {
  if (streamImage) {
    stopStream('Live view stopped.');
    return;
  }

  stopYolo('');
  const image = new Image();
  streamImage = image;
  image.alt = 'Live camera';
  image.onload = () => {
    if (streamImage !== image) return;
    clearTimeout(streamTimeout);
    snapshot.hidden = true;
    status.textContent = 'Live view';
  };
  image.onerror = () => {
    if (streamImage === image) stopStream('Live view ended. Check the connection and try again.');
  };
  status.textContent = 'Opening live view…';
  preview.append(image);
  streamTimeout = setTimeout(() => stopStream('No stream received. Check the connection and try again.'), 12_000);
  image.src = `http://${capturedAddress}:81/stream?${Date.now()}`;
  refreshControls();
});

yoloButton.addEventListener('click', async () => {
  if (yoloRun) {
    stopYolo('YOLO stopped.');
    return;
  }

  stopStream('');
  const run = { address: address.value.trim() };
  yoloRun = run;
  status.textContent = 'Starting YOLO and capturing a frame…';
  refreshControls();

  try {
    while (yoloRun === run) {
      const result = await window.camera.yoloFrame(run.address);
      if (yoloRun !== run) return;
      if (result.error) {
        stopYolo(result.error);
        return;
      }

      const nextUrl = URL.createObjectURL(new Blob([result.jpeg], { type: 'image/jpeg' }));
      const frame = new Image();
      frame.src = nextUrl;
      try {
        await frame.decode();
      } catch {
        URL.revokeObjectURL(nextUrl);
        if (yoloRun === run) stopYolo('The YOLO frame could not be displayed.');
        return;
      }
      if (yoloRun !== run) {
        URL.revokeObjectURL(nextUrl);
        return;
      }

      detections.src = nextUrl;
      if (detectionUrl) URL.revokeObjectURL(detectionUrl);
      detectionUrl = nextUrl;
      detections.hidden = false;
      snapshot.hidden = true;
      placeholder.hidden = true;
      status.textContent = `YOLO live · ${result.count} ${result.count === 1 ? 'detection' : 'detections'}`;
    }
  } catch {
    if (yoloRun === run) stopYolo('Could not run YOLO. Check the Python setup and camera connection.');
  }
});

address.addEventListener('input', () => {
  stopYolo('');
  stopStream('');
});
refreshControls();

picoButton.addEventListener('click', async () => {
  picoButton.disabled = true;
  stopYolo('');
  stopStream('Opening the Pico dashboard…');
  try {
    const result = await window.camera.openPicoDashboard(address.value.trim());
    status.textContent = result.error || 'Pico dashboard opened.';
  } catch {
    status.textContent = 'Could not open the Pico dashboard.';
  } finally {
    picoButton.disabled = false;
  }
});
