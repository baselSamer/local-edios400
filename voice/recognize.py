"""Recognize a single command from the ESP32 microphone's WAV recording."""

import io
import json
import sys
import wave


def recognize():
    from pocketsphinx import Decoder

    with wave.open(io.BytesIO(sys.stdin.buffer.read(96045)), "rb") as recording:
        if (recording.getnchannels(), recording.getsampwidth(),
                recording.getframerate(), recording.getnframes()) != (1, 2, 16000, 48000):
            raise ValueError("Expected a three-second, mono 16 kHz WAV recording")
        audio = recording.readframes(48000)
        if len(audio) != 96000:
            raise ValueError("The WAV recording is incomplete")

    decoder = Decoder(loglevel="ERROR")
    decoder.start_utt()
    decoder.process_raw(audio, no_search=False, full_utt=True)
    decoder.end_utt()
    hypothesis = decoder.hyp()
    text = hypothesis.hypstr.strip().lower() if hypothesis else ""
    return text if text in {"start", "stop"} else None


if __name__ == "__main__":
    try:
        print(json.dumps({"command": recognize()}))
    except ImportError:
        print(json.dumps({"error": "Install the voice dependencies in voice/.venv first."}))
    except (OSError, ValueError, RuntimeError, EOFError, wave.Error) as error:
        print(error, file=sys.stderr)
        print(json.dumps({"error": "Could not recognize the microphone recording."}))
