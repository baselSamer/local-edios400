const form = document.querySelector('#capture-form');
const address = document.querySelector('#address');
const captureButton = document.querySelector('#capture');
const streamButton = document.querySelector('#stream');
const status = document.querySelector('#status');
const preview = document.querySelector('#preview');
const placeholder = document.querySelector('#placeholder');
const snapshot = document.querySelector('#snapshot');
const save = document.querySelector('#save');

let capturedAddress;
let snapshotUrl;
let streamImage;
let streamTimeout;

address.value = localStorage.getItem('cameraAddress') || address.value;

function refreshStreamButton() {
  streamButton.disabled = !capturedAddress || capturedAddress !== address.value.trim() || captureButton.disabled;
  streamButton.textContent = streamImage ? 'Stop live view' : 'Start live view';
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
  refreshStreamButton();
}

form.addEventListener('submit', async (event) => {
  event.preventDefault();
  if (captureButton.disabled) return;

  const cameraAddress = address.value.trim();
  captureButton.disabled = true;
  address.readOnly = true;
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
    refreshStreamButton();
  }
});

streamButton.addEventListener('click', () => {
  if (streamImage) {
    stopStream('Live view stopped.');
    return;
  }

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
  refreshStreamButton();
});

address.addEventListener('input', () => stopStream(''));
