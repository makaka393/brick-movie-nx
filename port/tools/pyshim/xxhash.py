"""legomovie-renut: the two functions of the xxhash module the tools use, over the system libxxhash (ctypes), for a
Linux host without the PyPI package. Put tools/pyshim on PYTHONPATH."""
import ctypes
import ctypes.util

_lib = ctypes.CDLL(ctypes.util.find_library('xxhash') or 'libxxhash.so.0')
_lib.XXH3_64bits.restype = ctypes.c_uint64
_lib.XXH3_64bits.argtypes = [ctypes.c_char_p, ctypes.c_size_t]


def xxh3_64_intdigest(data):
    data = bytes(data)
    return _lib.XXH3_64bits(data, len(data))


def xxh3_64_hexdigest(data):
    return '%016x' % xxh3_64_intdigest(data)
