import struct
def eth(src, dst, etype):
    return src + dst + struct.pack('!H', etype)
mac1 = bytes([0x58, 0x02, 0x05, 0xc6, 0x3b, 0x5c])
mac2 = bytes([0x5c, 0xc0, 0xb8, 0xe6, 0x35, 0x7b])
def v6_tcp(i):
    src = bytes([0x20, 0x01, 0x0d, 0xb8] + [0]*10 + [0, 1])
    dst = bytes([0x20, 0x01, 0x0d, 0xb8] + [0]*10 + [0, 2])
    payload = bytes([0x40 + (i % 20)]) * (40 + (i % 5) * 60)
    tcp = struct.pack('!HHIIBBHHH', 50000 + i, 443, 100 + i, 0, 0x50, 0x18, 65535, 0, 0)
    plen = len(tcp) + len(payload)
    ip6 = struct.pack('!IHBB', 0x60000000, plen, 6, 64) + src + dst
    return eth(mac1, mac2, 0x86DD) + ip6 + tcp + payload
def v6_udp(i):
    src = bytes([0x20, 0x01, 0x0d, 0xb8] + [0]*10 + [0, 1])
    dst = bytes([0x20, 0x01, 0x0d, 0xb8] + [0]*10 + [0, 3])
    payload = bytes([0x51]) * (12 + i)
    udp = struct.pack('!HHHH', 5353, 53, 8 + len(payload), 0)
    plen = len(udp) + len(payload)
    ip6 = struct.pack('!IHBB', 0x60000000, plen, 17, 64) + src + dst
    return eth(mac2, mac1, 0x86DD) + ip6 + udp + payload
def vlan_tcp(i, vid):
    payload = bytes([0x61 + (i % 10)]) * (30 + (i % 4) * 50)
    tcp = struct.pack('!HHIIBBHHH', 40000 + i, 8443, 500 + i, 0, 0x50, 0x18, 65535, 0, 0)
    src = bytes([10, 0, 0, 5])
    dst = bytes([10, 0, 0, 9])
    total = 20 + len(tcp) + len(payload)
    ip = struct.pack('!BBHHHBBH4s4s', 0x45, 0, total, 0x4400 + i, 0x4000, 64, 6, 0, src, dst)
    tag = struct.pack('!HH', 0x0050 | vid, 0x0800)
    return eth(mac1, mac2, 0x8100) + tag + ip + tcp + payload
frames = []
for i in range(12):
    frames.append(v6_tcp(i))
for i in range(6):
    frames.append(v6_udp(i))
for i in range(10):
    frames.append(vlan_tcp(i, 100))
for i in range(6):
    frames.append(vlan_tcp(i, 7))
out = open(r'tests/data/sample6.pcap', 'wb')
out.write(struct.pack('<IHHiIII', 0xa1b2c3d4, 2, 4, 0, 0, 65535, 1))
t0 = 1700000000
for i, f in enumerate(frames):
    us = i * 250000
    out.write(struct.pack('<IIII', t0 + us // 1000000, us % 1000000, len(f), len(f)))
    out.write(f)
out.close()
print('frames', len(frames))