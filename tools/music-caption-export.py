#!/usr/bin/env python3
"""Export local canonical music timing without running speech inference."""
import argparse
import html
import json
import math
import pathlib

MAX_INPUT_BYTES = 16 * 1024 * 1024
MAX_CUES = 30000


def finite(value):
    return type(value) in (int, float) and math.isfinite(value)


def timestamp(ms, separator):
    seconds, milli = divmod(ms, 1000)
    minutes, seconds = divmod(seconds, 60)
    hours, minutes = divmod(minutes, 60)
    return f'{hours:02d}:{minutes:02d}:{seconds:02d}{separator}{milli:03d}'


def render(sidecar, fmt, granularity='line'):
    if fmt not in ('srt', 'vtt') or granularity not in ('line', 'word'):
        raise ValueError('Unsupported format or granularity')
    if not isinstance(sidecar, dict) or not isinstance(sidecar.get('meta'), dict):
        raise ValueError('Expected canonical sidecar metadata')
    duration = sidecar['meta'].get('durationMs')
    if not finite(duration) or duration <= 0:
        raise ValueError('Missing positive audio duration')
    rows = sidecar.get('transcriptLines' if granularity == 'line' else 'transcriptWords')
    if not isinstance(rows, list) or len(rows) > MAX_CUES:
        raise ValueError('Missing or oversized transcript')
    cues = []
    for row in rows:
        if not isinstance(row, dict):
            raise ValueError('Malformed cue')
        if row.get('synthetic') is True:
            continue
        if granularity == 'line' and not row.get('words'):
            continue  # no measured word evidence
        start, end = row.get('start' if granularity == 'line' else 'time'), row.get('end')
        caption = row.get('text')
        if not finite(start) or not finite(end) or not 0 <= start < end <= duration / 1000 + .001:
            raise ValueError('Invalid cue timing')
        if not isinstance(caption, str) or not caption.strip():
            raise ValueError('Missing cue text')
        a, b = round(start * 1000), round(end * 1000)
        if a >= b:
            raise ValueError('Cue too short for millisecond timestamps')
        # Keep authored text, not HTML/SRT formatting or extra cue delimiters.
        cues.append((a, b, html.escape(' '.join(caption.split()), quote=False)))
    if not cues:
        raise ValueError('No timed captions available')
    cues.sort(key=lambda cue: cue[0])
    sep = '.' if fmt == 'vtt' else ','
    result = ['WEBVTT\n\n'] if fmt == 'vtt' else []
    for index, (a, b, caption) in enumerate(cues, 1):
        prefix = f'{index}\n' if fmt == 'srt' else ''
        result.append(f'{prefix}{timestamp(a, sep)} --> {timestamp(b, sep)}\n{caption}\n\n')
    return ''.join(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sidecar', type=pathlib.Path)
    parser.add_argument('output', type=pathlib.Path)
    parser.add_argument('--granularity', choices=['line', 'word'], default='line')
    args = parser.parse_args()
    try:
        with args.sidecar.open('rb') as source:
            data = source.read(MAX_INPUT_BYTES + 1)
        if len(data) > MAX_INPUT_BYTES:
            raise ValueError('Sidecar exceeds size limit')
        output = render(json.loads(data), args.output.suffix.lower().lstrip('.'), args.granularity)
        with args.output.open('x', encoding='utf-8') as target:
            target.write(output)
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
