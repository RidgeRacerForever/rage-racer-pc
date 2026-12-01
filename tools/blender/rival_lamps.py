"""Offline authoring: read the renderer's class-specific rival lamp masks."""
import re


def lamp_definitions(text, bank, part):
    if bank == 128:
        group = {0: 'rival', 5: 'rivalCoupe', 10: 'rivalSport',
                 15: 'rivalPrototype'}[part]
        body = text.split('static const Lamp '+group+'[] = {', 1)[1].split('};', 1)[0]
    else:
        group = {88: 'clubCars', 96: 'sportCars', 102: 'expertCars',
                 112: 'proCars', 94: 'eliteCars'}[bank]
        body = text.split('static const Lamp '+group+'[7][4] = ', 1)[1].split(';', 1)[0]
    rows = re.findall(r'\{(\d+),\s*\{([^}]+)\},\s*\{([^}]+)\},\s*(LAMP_\w+),', body)
    if bank != 128:
        rows = rows[part//5*4:part//5*4+4]
    expected = 6 if bank == 128 and part == 15 else 4
    if len(rows) != expected:
        raise RuntimeError(f'Missing lamp definitions: {bank}/{part}')
    return [(int(source), tuple(float(x) for x in box.split(',')),
             tuple(float(x.strip().rstrip('f')) for x in position.split(',')),
             kind == 'LAMP_HEAD') for source, box, position, kind in rows]
