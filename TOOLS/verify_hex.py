"""Check Keil HEX checksums, flash address space and the STM32F103ZE vectors."""
from pathlib import Path
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x08000000
VECTORS = {
    1: 'Reset_Handler', 16 + 30: 'TIM4_IRQHandler',
    16 + 37: 'USART1_IRQHandler', 16 + 38: 'USART2_IRQHandler',
    16 + 39: 'USART3_IRQHandler'
}

def verify(path):
    data = {}
    offset = 0
    end = False
    for record in path.read_text(encoding='ascii').splitlines():
        assert record.startswith(':') and not end, record
        row = bytes.fromhex(record[1:])
        assert len(row) == row[0]+5 and sum(row)%256 == 0, record
        n, addr, typ = struct.unpack('>BHB', row[:4])
        value = row[4:-1]
        if typ == 0:
            for k,b in enumerate(value,offset+addr):
                assert BASE <= k < BASE + 512*1024 and k not in data, hex(k)
                data[k] = b
        elif typ == 1:
            end = True
        elif typ in (2,4):
            offset = int.from_bytes(value,'big') << (4 if typ==2 else 16)
        else:
            assert typ in (3,5), typ
    assert end
    def word(i):
        return int.from_bytes(bytes(data[BASE+i*4+j] for j in range(4)),'little')
    assert 0x20000000 < word(0) <= 0x20010000 and not word(0)%8
    symbols = path.with_suffix('.map')
    text = symbols.read_text(encoding='latin1') if symbols.exists() else ''
    assert len({word(i) for i in VECTORS}) == len(VECTORS)
    for i,name in VECTORS.items():
        address = word(i)
        assert address & 1 and address-1 in data, name
        if text:
            match = re.search(r'^\s*'+name+r'\s+0x([0-9a-fA-F]+)\s+',text,re.M)
            assert match and int(match[1],16)==address, name
    print(f'PASS {path.name}: {len(data)} bytes, SP=0x{word(0):08X}, reset=0x{word(1):08X}, TIM4 and USART1/2/3 vectors OK')

if __name__=='__main__':
    targets = [Path(x) for x in sys.argv[1:]] or [
        ROOT/'OBJ/B/BoardB_Gateway.hex', ROOT/'OBJ/A/NodeA_RadioTest.hex']
    for target in targets:
        verify(target)
