"""Generate tiny pcap / pcapng fixtures for the PacketLens reader tests."""
import struct
import sys
from pathlib import Path

DATA = Path(__file__).resolve().parent / "data"
DATA.mkdir(parents=True, exist_ok=True)


def ip4(a, b, c, d):
    return bytes((a, b, c, d))


def ethernet(payload, etype=0x0800):
    return b"\x02\x00\x00\x00\x00\x01" + b"\x02\x00\x00\x00\x00\x02" + struct.pack(">H", etype) + payload


def ipv4(src, dst, proto, payload):
    total = 20 + len(payload)
    hdr = struct.pack(">BBHHHBBH", 0x45, 0, total, 0, 0, 64, proto, 0) + src + dst
    return hdr + payload


def tcp(sport, dport, data=b""):
    hdr = struct.pack(">HHIIBBHHH", sport, dport, 1, 0, 5 << 4, 0x18, 8192, 0, 0)
    return hdr + data


def udp(sport, dport, data=b""):
    return struct.pack(">HHHH", sport, dport, 8 + len(data), 0) + data


def icmp(data=b""):
    return bytes((8, 0, 0, 0)) + data


A = ip4(10, 0, 0, 1)
B = ip4(8, 8, 8, 8)

FRAMES = [
    (1700000000, 123456, ethernet(ipv4(A, B, 6, tcp(50000, 443, b"hello")))),
    (1700000000, 223456, ethernet(ipv4(B, A, 6, tcp(443, 50000, b"world")))),
    (1700000000, 323456, ethernet(ipv4(A, B, 17, udp(5353, 53, b"dns")))),
]


def write_pcap(path, big_endian):
    magic = 0xA1B2C3D4
    e = ">" if big_endian else "<"
    with path.open("wb") as fh:
        fh.write(struct.pack(e + "IHHiIII", magic, 2, 4, 0, 0, 65535, 1))
        for sec, usec, frame in FRAMES:
            fh.write(struct.pack(e + "IIII", sec, usec, len(frame), len(frame)))
            fh.write(frame)


def block(btype, body):
    total = 12 + len(body) + ((-len(body)) % 4)
    pad = b"\x00" * ((-len(body)) % 4)
    return struct.pack("<II", btype, total) + body + pad + struct.pack("<I", total)


def write_pcapng(path):
    shb = block(0x0A0D0D0A, struct.pack("<IHHq", 0x1A2B3C4D, 1, 0, -1))
    idb_body = struct.pack("<HHI", 1, 0, 65535)
    opt = struct.pack("<HH", 9, 1) + b"\x06" + b"\x00" * 3
    opt_end = struct.pack("<HH", 0, 0)
    idb = block(1, idb_body + opt + opt_end)
    chunks = [shb, idb]
    for sec, usec, frame in FRAMES:
        ts = sec * 1000000 + usec
        body = struct.pack("<IIIII", 0, ts >> 32, ts & 0xFFFFFFFF, len(frame), len(frame)) + frame
        chunks.append(block(6, body))
    path.write_bytes(b"".join(chunks))


def main():
    write_pcap(DATA / "sample.pcap", False)
    write_pcap(DATA / "sample_be.pcap", True)
    write_pcapng(DATA / "sample.pcapng")
    sizes = {p.name: p.stat().st_size for p in DATA.iterdir() if p.is_file()}
    print("fixtures:", sizes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
