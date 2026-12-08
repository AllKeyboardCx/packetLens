import struct
def frame(i):
    payload = bytes([0x41 + (i % 26)]) * (20 + (i % 7) * 40)
    tcp = (i % 4 != 3)
    sport = 40000 + (i % 500)
    if tcp:
        l4 = struct.pack('!HHIIBBHHH', sport, 443, 1000 + i, 0, 0x50, 0x18, 64240, 0, 0)
        proto = 6
    else:
        l4 = struct.pack('!HHHH', sport, 53, 8 + len(payload), 0)
        proto = 17
    total = 20 + len(l4) + len(payload)
    src = bytes([172, 21, 47, 27])
    dst = bytes([93, 184, 216, 34]) if i % 2 == 0 else bytes([142, 250, 80, 46])
    ip = struct.pack('!BBHHHBBH4s4s', 0x45, 0, total, 0x1234 + i, 0x4000, 64, proto, 0, src, dst)
    mac1 = bytes([0x58, 0x02, 0x05, 0xc6, 0x3b, 0x5c])
    mac2 = bytes([0x5c, 0xc0, 0xb8, 0xe6, 0x35, 0x7b])
    eth = (mac1 + mac2) if i % 2 == 0 else (mac2 + mac1)
    return eth + b'\x08\x00' + ip + l4 + payload

out = open(r'tests/data/replay_demo.pcap', 'wb')
out.write(struct.pack('<IHHiIII', 0xa1b2c3d4, 2, 4, 0, 0, 65535, 1))
t0 = 1700000000
for i in range(150):
    f = frame(i)
    us = i * 80000
    out.write(struct.pack('<IIII', t0 + us // 1000000, us % 1000000, len(f), len(f)))
    out.write(f)
out.close()
print('wrote', out.tell() if hasattr(out,'tell') else '')