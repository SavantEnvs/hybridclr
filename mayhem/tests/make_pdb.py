#!/usr/bin/env python3
"""Write a minimal portable PDB (ECMA-335 metadata root, PortablePdb-Metadata.md tables).

It is the fixture for mayhem/tests/image_test.cpp and the seed of the fuzz_pdbimage target:
  Document 1:  name "/src/Program.cs" (separator '/', parts "", "src", "Program.cs")
  Method 0x06000001: document 1, sequence points  IL 0 -> line 10 col 5,  IL 4 -> line 12 col 5
  Method 0x06000002: document 1, no sequence points
Usage: make_pdb.py <out.pdb>
"""
import struct
import sys


def cu32(v):  # ECMA-335 II.23.2 compressed unsigned
    if v < 0x80:
        return bytes([v])
    if v < 0x4000:
        return struct.pack(">H", v | 0x8000)
    return struct.pack(">I", v | 0xC0000000)


def ci32(v):  # compressed signed, values in [-64, 63]
    assert -64 <= v <= 63
    return bytes([((v & 0x3F) << 1) | (1 if v < 0 else 0)])


def pad4(b):
    return b + b"\0" * (-len(b) % 4)


blob = bytearray(b"\0")


def add_blob(data):
    off = len(blob)
    blob.extend(cu32(len(data)) + data)
    return off


src = add_blob(b"src")
prog = add_blob(b"Program.cs")
doc_name = add_blob(b"/" + cu32(0) + cu32(src) + cu32(prog))
seq = add_blob(
    cu32(0)  # local signature
    # first record: IL 0, deltaLines 0 + unsigned deltaColumns 7 (span on one line), start 10:5
    + cu32(0) + cu32(0) + cu32(7) + cu32(10) + cu32(5)
    # second record: IL +4, deltaLines 1, signed deltaColumns 2, start line +2, column +0
    + cu32(4) + cu32(1) + ci32(2) + ci32(2) + ci32(0)
)
blob = pad4(bytes(blob))
strings = pad4(b"\0")
guids = bytes(range(1, 17))  # one GUID, index 1

DOCUMENT, MDI = 0x30, 0x31
tables = struct.pack("<IBBBBQQ", 0, 2, 0, 0, 1, (1 << DOCUMENT) | (1 << MDI), 0)
tables += struct.pack("<II", 1, 2)  # row counts
tables += struct.pack("<HHHH", doc_name, 1, 0, 1)  # Document: name, hashAlgorithm, hash, language
tables += struct.pack("<HH", 1, seq)  # MethodDebugInformation 1
tables += struct.pack("<HH", 1, 0)  # MethodDebugInformation 2
tables = pad4(tables)
pdb_stream = pad4(bytes(20) + struct.pack("<IQ", 0, 0))

streams = [(b"#Pdb", pdb_stream), (b"#~", tables), (b"#Strings", strings), (b"#GUID", guids), (b"#Blob", blob)]
version = pad4(b"PDB v1.0\0")
header_len = 16 + len(version) + 4 + sum(8 + len(pad4(n + b"\0")) for n, _ in streams)
root = struct.pack("<IHHII", 0x424A5342, 1, 1, 0, len(version)) + version + struct.pack("<HH", 0, len(streams))
body = b""
off = header_len
for name, data in streams:
    root += struct.pack("<II", off, len(data)) + pad4(name + b"\0")
    body += data
    off += len(data)
assert len(root) == header_len
with open(sys.argv[1], "wb") as f:
    f.write(root + body)
