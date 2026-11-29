import importlib.util
import pathlib
import unittest

path = pathlib.Path(__file__).resolve().parents[1] / 'tools' / 'music-caption-export.py'
spec = importlib.util.spec_from_file_location('caption_export', path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class CaptionExportTests(unittest.TestCase):
    def test_timing_and_escape(self):
        sidecar = {'meta': {'durationMs': 3000}, 'transcriptLines': [
            {'start': .125, 'end': 1.25, 'text': 'A & <B>', 'words': [{'text': 'A'}]},
            {'start': 1.4, 'end': 2, 'text': 'next', 'words': [{'text': 'next'}]},
            {'start': 2, 'end': 3, 'text': 'synthetic', 'synthetic': True, 'words': [{'text': 'x'}]},
        ]}
        self.assertEqual(module.render(sidecar, 'vtt'), 'WEBVTT\n\n00:00:00.125 --> 00:00:01.250\nA &amp; &lt;B&gt;\n\n00:00:01.400 --> 00:00:02.000\nnext\n\n')
        self.assertIn('00:00:00,125 --> 00:00:01,250', module.render(sidecar, 'srt'))
        self.assertNotIn('synthetic', module.render(sidecar, 'srt'))

    def test_rejects_invalid_clock(self):
        for start, end in [(2, 1), (0, float('nan')), (-1, 1), (1, 4)]:
            with self.assertRaises(ValueError):
                module.render({'meta': {'durationMs': 3000}, 'transcriptWords': [{'time': start, 'end': end, 'text': 'x'}]}, 'srt', 'word')

    def test_word_mode(self):
        self.assertIn('00:00:01.000 --> 00:00:01.200\nhello', module.render({'meta': {'durationMs': 3000}, 'transcriptWords': [{'time': 1, 'end': 1.2, 'text': 'hello'}]}, 'vtt', 'word'))

if __name__ == '__main__':
    unittest.main()
