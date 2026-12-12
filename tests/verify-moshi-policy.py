"""Model-free supervision and validation regressions; never load a GPU."""
import hashlib,pathlib,socket,struct,sys,tempfile,time,unittest
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from native_moshi import Worker,validate
from tts_worker import Engine,speech_options

class PolicyTest(unittest.TestCase):
    def test_missing_config_and_options(self):
        engine=Engine('reader',pathlib.Path('.'))
        self.assertFalse(engine.supports('moshi_native'))
        with self.assertRaises(ValueError):engine.synthesize('moshi_native','default','Hello.')
        self.assertEqual(speech_options('moshi_native',{}),{})
        with self.assertRaises(ValueError):speech_options('moshi_native',{'seed':2})
        for voice,text in [('other','Hello.'),('default',''),('default','\n'),('default','你好'),('default','a'*601)]:
            with self.assertRaises(ValueError):validate(voice,text)
        validate('default','Hello.')
    def test_paired_reader_is_dedicated(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            engine=Engine('reader',root,moshi_config=(root,root,root,root,3))
            self.assertTrue(engine.supports('moshi_native'))
            for other in ('kokoro','piper','zonos3','chatterbox_native'):
                self.assertFalse(engine.supports(other))
                with self.assertRaisesRegex(ValueError,'Paired reader'):
                    engine.synthesize(other,'default','Hello.')
            with self.assertRaises(ValueError):Worker(root,root,root,root,None)
    def test_digest_and_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);p=root/'model';p.write_bytes(b'good')
            worker=Worker(root,root,root)
            with patch('native_moshi.ASSETS',{'model':(4,'sha256',hashlib.sha256(b'good').hexdigest())}):
                worker.verify_assets(None,time.monotonic()+2)
                self.assertIn('model',worker.identities)
                p.write_bytes(b'evil')
                with self.assertRaisesRegex(RuntimeError,'digest'):worker.verify_assets(None,time.monotonic()+2)
                p.write_bytes(b'too long')
                with self.assertRaisesRegex(RuntimeError,'size'):worker.verify_assets(None,time.monotonic()+2)
    def test_hard_idle_and_request_cap_override_keep_warm(self):
        class Child:
            def poll(self):return None
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);engine=Engine('reader',root,moshi_config=(root,root,root))
            worker=Worker(root,root,root);worker.child=Child()
            engine.models['moshi_native']=worker;engine.retention.acquire('moshi_native','client',-1)
            with patch.object(worker,'close') as close:
                worker.last_use=time.monotonic()-19;engine.sweep();self.assertIn('moshi_native',engine.models)
                worker.last_use=time.monotonic()-21;engine.sweep();close.assert_called_once();self.assertNotIn('moshi_native',engine.models)
            worker.last_use=time.monotonic();worker.requests=4;self.assertTrue(worker.expired())
    def test_paired_extended_request_cap(self):
        class Child:
            def poll(self):return None
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            worker=Worker(root,root,root,root,3)
            worker.child=Child()
            worker.requests=4
            self.assertFalse(worker.expired())
            with patch.object(worker,'close') as close:
                worker.requests=15
                worker.finish()
                self.assertFalse(worker.expired())
                close.assert_not_called()
                worker.requests=16
                self.assertTrue(worker.expired())
                worker.finish()
                close.assert_called_once()
            worker.last_use=time.monotonic()-21
            worker.requests=1
            self.assertTrue(worker.expired())
    def test_stream_protocol_requires_explicit_terminal_and_exact_blocks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            block=bytes([1,2])*1920
            for payload,expected in [
                (struct.pack('<I',3840)+block+struct.pack('<I',0),[block]),
                (struct.pack('<I',3840)+block,None),
                (struct.pack('<I',0),None),
                (struct.pack('<I',3840)+block[:100],None),
                (struct.pack('<I',3842)+block+b'xx',None),
            ]:
                with self.subTest(length=len(payload)):
                    a,b=socket.socketpair()
                    worker=Worker(root,root,root);worker.channel=a
                    try:
                        b.sendall(payload);b.shutdown(socket.SHUT_WR)
                        with patch.object(worker,'begin'):
                            if expected is None:
                                with self.assertRaises(RuntimeError):list(worker.stream('default','Hello.'))
                                self.assertIsNone(worker.channel)
                            else:
                                self.assertEqual(list(worker.stream('default','Hello.')),expected)
                                self.assertIs(worker.channel,a)
                    finally:
                        worker.close();b.close()
if __name__=='__main__':unittest.main()
