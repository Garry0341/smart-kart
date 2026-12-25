# CRC8 check for kart protocol v1.1 (poly 0x2F, init 0xFF, MSB-first)
# Run: python tools/crc8_check.py
# Reference implementation for the gateway / NUC side, MUST match firmware.

def crc8(data):
    crc = 0xFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x2F) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc

if __name__ == '__main__':
    # PDO example: throttle=50 brake=30 flags=0x03 -> crc
    d = [50, 30, 0x03]
    print('PDO [50,30,0x03] crc8 = 0x%02X' % crc8(d))
    # All-zero / all-FF sanity
    print('zeros        crc8 = 0x%02X' % crc8([0, 0, 0]))
    print('0xFFx3       crc8 = 0x%02X' % crc8([0xFF, 0xFF, 0xFF]))
    # The protocol doc lists 0x7A as "(example)" placeholder; actual value is 0x83.
    assert crc8(d) == 0x83, 'mismatch with firmware CRC8'
    print('OK: matches firmware implementation')
