"""Run YOLO object detection on the laptop using EDIOS camera snapshots."""

import argparse
from http.client import HTTPConnection, HTTPException
from ipaddress import IPv4Address
from pathlib import Path
import sys

MAX_JPEG_BYTES = 2 * 1024 * 1024
WINDOW = "EDIOS Camera | YOLO"


def capture_jpeg(address):
    connection = HTTPConnection(str(address), timeout=5)
    try:
        connection.request("GET", "/capture")
        with connection.getresponse() as response:
            if response.status != 200:
                raise RuntimeError(f"Camera returned HTTP {response.status}.")
            if response.headers.get_content_type() != "image/jpeg":
                raise RuntimeError("Camera did not return a JPEG.")
            jpeg = response.read(MAX_JPEG_BYTES + 1)
            if len(jpeg) > MAX_JPEG_BYTES:
                raise RuntimeError("Camera JPEG exceeds 2 MiB.")
            return jpeg
    except (OSError, HTTPException) as error:
        raise RuntimeError(
            f"Could not read a frame from {address}. Check the camera address and Wi-Fi."
        ) from error
    finally:
        connection.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--address", type=IPv4Address, default=IPv4Address("192.168.4.1"),
                        help="Camera IPv4 address (default: 192.168.4.1).")
    source.add_argument("--image", type=Path, help="Run once on a local image instead.")
    parser.add_argument("--output", type=Path, help="Save the annotated image instead of opening a window.")
    args = parser.parse_args()
    if args.output is not None and args.image is None:
        parser.error("--output requires --image")

    try:
        import cv2
        import numpy as np
        from ultralytics import YOLO
    except (ImportError, OSError) as error:
        print(f"Could not load the YOLO dependencies: {error}", file=sys.stderr)
        return 1

    try:
        if args.image is not None:
            frame = cv2.imread(str(args.image), cv2.IMREAD_COLOR)
            if frame is None:
                raise RuntimeError(f"Could not open image: {args.image}")

        model = YOLO("yolo11n.pt")
        if args.image is not None:
            annotated = model.predict(frame, imgsz=320, conf=0.25, verbose=False)[0].plot()
            if args.output is not None:
                if not cv2.imwrite(str(args.output), annotated):
                    raise RuntimeError(f"Could not save image: {args.output}")
                print(f"Saved {args.output}")
                return 0

        cv2.namedWindow(WINDOW, cv2.WINDOW_NORMAL)
        try:
            if args.image is not None:
                cv2.imshow(WINDOW, annotated)
            while True:
                if args.image is None:
                    jpeg = capture_jpeg(args.address)
                    if not jpeg:
                        raise RuntimeError("Camera returned an empty JPEG.")
                    frame = cv2.imdecode(np.frombuffer(jpeg, dtype=np.uint8), cv2.IMREAD_COLOR)
                    if frame is None:
                        raise RuntimeError("Could not decode the camera JPEG.")
                    annotated = model.predict(frame, imgsz=320, conf=0.25, verbose=False)[0].plot()
                    cv2.imshow(WINDOW, annotated)
                if (cv2.waitKey(10) & 0xFF) in (27, ord("q")):
                    break
                if cv2.getWindowProperty(WINDOW, cv2.WND_PROP_VISIBLE) < 1:
                    break
        finally:
            cv2.destroyAllWindows()
    except KeyboardInterrupt:
        return 0
    except (OSError, RuntimeError, cv2.error) as error:
        print(f"YOLO: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
