from pathlib import Path
import hashlib
root=Path(__file__).resolve().parents[1]
header=(root/'src/audio/miniaudio.h').read_bytes()
assert b'#define MA_VERSION_REVISION 26' in header
assert hashlib.sha256(header).hexdigest()=='6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e'
print('MINIAUDIO_PIN_PASS 0.11.26')
