# SPDX-License-Identifier: GPL-3.0-or-later
import plistlib,unittest
from build_host import ROOT
from card import Session,CardError,parse,tlv
from pcsc import configure
class CardToolTests(unittest.TestCase):
    def test_command_fragments_and_response_continuation(self):
        class Connection:
            def __init__(self):self.requests=[];self.first=True
            def transmit(self,request):
                self.requests.append(request)
                if request[1]==0xa4 and request[2]==4:return b'\x90\0'
                if request[0]&0x10:return b'\x90\0'
                if request[1]==0xc0:return b'last\x90\0'
                return b'first\x61\x04'
        connection=Connection();session=Session(connection,'openpgp');self.assertEqual(session.command(0xda,0,0x5e,bytes(1000)),b'firstlast');self.assertEqual([len(p)-5 for p in connection.requests[1:-1]],[240,240,240,240,40]);self.assertEqual(connection.requests[-1],b'\0\xc0\0\0\x04')
    def test_error_is_not_retried_and_oversized_response_stops(self):
        class Connection:
            count=0
            def transmit(self,request):
                self.count+=1
                return b'\x90\0' if self.count==1 else b'\x63\xc2'
        connection=Connection();session=Session(connection,'piv')
        with self.assertRaises(CardError) as failure:session.command(0x20,0,0x80,b'123456\xff\xff')
        self.assertEqual(failure.exception.status,0x63c2);self.assertEqual(connection.count,2)
    def test_tlv_parser_rejects_truncation_and_preserves_duplicate_names(self):
        values=[(0x7f49,b'a'*512),(0x5fc10a,b'cert'),(0x71,b'old'),(0x71,b'new')];self.assertEqual(parse(b''.join(tlv(t,v) for t,v in values)),values)
        for value in (b'\x71',b'\x71\x80',b'\x71\x82\0',b'\x71\x05x',b'\x7f\x81'):
            with self.assertRaises(ValueError):parse(value)
    def test_ccid_registration_preserves_arrays_and_is_idempotent(self):
        original={'ifdVendorID':['0x1234'],'ifdProductID':['0x5678'],'ifdFriendlyName':['Existing'],'other':'kept'};encoded=plistlib.dumps(original);updated=configure(encoded);result=plistlib.loads(updated);self.assertEqual(result['other'],'kept');self.assertEqual(result['ifdFriendlyName'],['Existing','S3Key']);self.assertEqual(result['ifdVendorID'],['0x1234','0xCAFE']);self.assertEqual(result['ifdProductID'],['0x5678','0x2876']);self.assertEqual(configure(updated),updated)
        with self.assertRaises(ValueError):configure(plistlib.dumps({'ifdVendorID':[],'ifdProductID':['0x1234'],'ifdFriendlyName':[]}))
