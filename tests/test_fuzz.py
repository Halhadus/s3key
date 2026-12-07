# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,random,unittest
from build_host import build
import support
class DecoderFuzzTests(unittest.TestCase):
    def test_deterministic_mutations_remain_bounded(self):
        lib=ctypes.CDLL(str(build()));support.LIB=lib;lib.host_init();lib.host_presence(0);rng=random.Random(0x53334b)
        seeds=[b'\x04',b'\x06\xa2\x01\x02\x02\x01',b'\x01\xa0',b'\x02\xa0',b'\x0a\xa0',b'\x0c\xa0',b'\x0d\xa0',b'\x50\xa0']
        for i in range(10000):
            if i%3==0:data=rng.randbytes(rng.randrange(0,2050))
            else:
                data=bytearray(rng.choice(seeds))
                for _ in range(rng.randrange(1,8)):
                    if data:data[rng.randrange(len(data))]=rng.randrange(256)
                    if rng.randrange(4)==0:data.extend(rng.randbytes(rng.randrange(64)))
                data=bytes(data)
            support.raw_call('ctap_request',data);support.raw_call('u2f_request',data)
