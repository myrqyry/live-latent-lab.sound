"""Bark's bounded English punctuation normalization at the service boundary."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from bark_tts_worker import validate
assert validate('default','“Hello,” she said.\nIt’s fine…') == '"Hello," she said. It\'s fine...'
assert validate('default','One\u00a0word—another\tword')=='One word-another word'
assert validate('default','a'*157+'…')=='a'*157+'...'
for text in ('', '  \n', 'café', '你好', 'a'*158+'…', 'hi\x00', 'hi\u200b'):
    try:validate('default',text)
    except ValueError:pass
    else:raise AssertionError('Unsupported text admitted: '+repr(text))
print('BARK_TEXT_PASS')
