"""Atomic, strict JSON file writes shared by both editors."""
import json
import os
import tempfile
from pathlib import Path


def write_json_atomic(path, data, *, final_newline=False):
    path = Path(path)
    payload = json.dumps(data, indent=2, allow_nan=False, ensure_ascii=False)
    if final_newline:
        payload += '\n'
    fd, tmp = tempfile.mkstemp(prefix='.' + path.name + '.', dir=path.parent)
    try:
        with os.fdopen(fd, 'w', encoding='utf8', newline='\n' if final_newline else None) as stream:
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)
    return path


def normalize_suffix(path, extension, label):
    """Normalize a compound suffix without dropping the containing directory."""
    path = Path(path)
    name = path.name
    if name.lower().endswith(extension.lower()):
        name = name[:-len(extension)]
    else:
        # Allow a bare name or a name ending in the document-kind marker.
        marker = extension.rsplit('.', 1)[0]
        if name.lower().endswith(marker.lower()):
            name = name[:-len(marker)]
    if not name.strip():
        raise ValueError(f'Enter a {label} name')
    return path.with_name(name + extension)


def read_json(path):
    """Reject non-standard numbers and duplicate object keys before decoding."""
    def reject_constant(value):
        raise ValueError(f'Invalid JSON number: {value}')

    def unique_object(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f'Duplicate JSON key: {key}')
            result[key] = value
        return result

    path = Path(path)
    if path.stat().st_size > 128*1024*1024:
        raise ValueError("JSON document exceeds 128 MiB")
    return json.loads(path.read_text(encoding='utf8'),
                      parse_constant=reject_constant, object_pairs_hook=unique_object)


def require_number(value):
    if type(value) not in (int, float):
        raise ValueError('Expected JSON number')
    return value


def require_list(value, maximum):
    if not isinstance(value, list) or len(value) > maximum:
        raise ValueError('Invalid JSON array')
    return value
