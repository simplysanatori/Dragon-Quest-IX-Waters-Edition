"""Build 153: the second cut of someone with two swords or knives is with the left hand.

The game's own movement for two cuts, Falcon Slash's, does both with the right one. This makes another one from the
player's own copy of the game: the body, the legs and the first cut stay, and for the second cut both arms do what they
did for the first one, mirrored. The body already turns back for that cut, so the left arm only has to follow it.

The white trail of that cut is changed in the same way, so that it follows the left hand's weapon."""
import struct

FILE, MOVEMENT = "data/chara/ms01_hayabusa.chr", "skill.nsbca"
TRAILS, SECOND = "data/effect/et0030.chr", 4        # The two white trails, and the part of it that holds the second one
# Where that goes: its middle, and the direction of the first two of its three axes. The left hand's weapon comes from
# high on the left, goes low in front, and ends high on the right (pictures 18 to 22).
MIDDLE = 2.179, 17.879, -0.153
AXES = 0.990, -0.134, -0.035, 0.129, 0.796, 0.592
FRAMES, EARLIER = 31, 7                             # The second cut is that much later than the first one
ARMS = {4: 6, 5: 7, 6: 4, 7: 5}                     # Left upper and lower arm, right upper and lower arm: the other side's
START = {4: (12, 15), 5: (12, 15), 6: (16, 19), 7: (16, 19)}    # Between these pictures an arm goes over to the mirrored one
BACK, LAST = (22, 29), 16                           # And back to the end of the old movement
# A number for each of the nine places of a turn that the game keeps short: one is 1 or -1, and these are the others
SHORT = (4, 5, 7, 8), (3, 5, 6, 8), (3, 4, 6, 7), (1, 2, 7, 8), (0, 2, 6, 8), (0, 1, 6, 7), (1, 2, 4, 5), (0, 2, 3, 5), (0, 1, 3, 4)


def _signed(value, bits):
    return value - (1 << bits) if value >> bits - 1 & 1 else value


def _turn(data, short, long, index):
    """One turn as its nine numbers"""
    if index & 0x8000:
        info, a, b = struct.unpack_from("<H2h", data, short + 6 * (index & 0x7FFF))
        turn = [0.0] * 9
        turn[info & 15] = -1.0 if info & 16 else 1.0
        for place, value in zip(SHORT[info & 15], (a, b, -b if info & 32 else b, -a if info & 64 else a)):
            turn[place] = value / 4096
        return turn
    words = struct.unpack_from("<5h", data, long + 10 * index)
    last = words[4] & 7
    for word in words[:4]:
        last = last << 3 | word & 7
    x, y = [word >> 3 for word in words[:3]], [words[3] >> 3, words[4] >> 3, _signed(last & 0x1FFF, 13)]
    x, y = [value / 4096 for value in x], [value / 4096 for value in y]
    return x + y + [x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]]


def _four(turn):
    """The same turn as four numbers, which can be mixed. Only with square roots, so that it's the same on every computer."""
    a, b, c, d, e, f, g, h, i = turn
    size = [1 + a - e - i, 1 - a + e - i, 1 - a - e + i, 1 + a + e + i]
    most = size.index(max(size))
    rows = ((size[0], b + d, c + g, f - h), (b + d, size[1], f + h, g - c), (c + g, f + h, size[2], b - d), (f - h, g - c, b - d, size[3]))
    return _one([value / 2 for value in rows[most]])


def _one(four):
    length = sum(value * value for value in four) ** 0.5
    return [value / length for value in four]


def _mix(first, second, part):
    if part <= 0 or part >= 1:
        return second if part >= 1 else first
    p, q = _four(first), _four(second)
    side = -1 if sum(a * b for a, b in zip(p, q)) < 0 else 1
    x, y, z, w = _one([a * (1 - part) + side * b * part for a, b in zip(p, q)])
    return [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z),
            2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]


def _soft(frame, start, stop):
    part = min(max((frame - start) / (stop - start), 0), 1)
    return part * part * (3 - 2 * part)


def _pack(turn):
    a, b, c, d, e, last = (max(-4096, min(4095, round(value * 4096))) for value in turn[:6])
    last &= 0x1FFF
    return struct.pack("<5h", *(value << 3 | low & 7 for value, low in zip((a, b, c, d, e), (last >> 9, last >> 6, last >> 3, last, last >> 12))))


def movement(data):
    """The game's movement with new turns for the arms behind it"""
    data = bytearray(data)
    block, = struct.unpack_from("<I", data, 16)
    assert data[:4] == b"BCA0" and data[block:block + 4] == b"JNT0" and len(data) % 4 == 0
    base = block + 0x30                             # The only one in this file
    frames, joints, _, short, long = struct.unpack_from("<2H3I", data, base + 4)
    assert data[base:base + 4] == b"J\0AC" and (frames, joints) == (FRAMES, 14)
    short, long, places = short + base, long + base, {}
    for joint in ARMS:
        place = base + struct.unpack_from("<H", data, base + 20 + 2 * joint)[0]
        assert struct.unpack_from("<I", data, place)[0] == joint << 24 | 0x3A38     # Three numbers for where it is, then its turns
        places[joint] = place + 16
    old = {}
    for joint, place in places.items():
        info, keys = struct.unpack_from("<2I", data, place)
        assert info >> 30 == 0                      # One for each picture
        old[joint] = [_turn(data, short, long, index) for index in struct.unpack_from(f"<{FRAMES}H", data, base + keys)]
    new, turns = {}, []
    for joint, other in ARMS.items():
        new[joint] = []
        for frame, turn in enumerate(old[joint]):
            a, b, c, d, e, f, g, h, i = old[other][min(max(frame - EARLIER, 0), LAST)]
            part = _soft(frame, *START[joint]) * (1 - _soft(frame, *BACK))
            packed = _pack(_mix(turn, [a, -b, -c, -d, e, f, -g, h, i], part))
            if packed not in turns:
                turns.append(packed)
            new[joint].append(turns.index(packed))
    keys = len(data)
    first = keys + 2 * FRAMES * len(ARMS)
    first += -(first - long) % 10
    for number, (joint, place) in enumerate(places.items()):
        struct.pack_into("<2I", data, place, FRAMES - 1 << 16, keys - base + 2 * FRAMES * number)
        data += struct.pack(f"<{FRAMES}H", *((first - long) // 10 + index for index in new[joint]))
    data += bytes(first - len(data)) + b"".join(turns)
    data += bytes(-len(data) % 4)
    struct.pack_into("<I", data, 8, len(data))
    struct.pack_into("<I", data, block + 4, len(data) - block)
    return bytes(data)


def archive(rom, ndspy):
    """The file as the game would load it, and what tells it apart from the other ones: a place in it and the four bytes there"""
    old = bytes(rom.getFileByName(FILE))
    files = ndspy.narc.NARC(old)
    files.setFileByName(MOVEMENT, movement(files.getFileByName(MOVEMENT)))
    new = files.save()
    place = old.index(b"hayabusa")
    place += -place % 4
    assert len(old) % 4 == 0
    return new + bytes(-len(new) % 4), len(new), place, old[place:place + 4]


def trails(rom):
    """What changes in the loaded file of the white trails: places in it with their new bytes, and what tells it
    apart from the other files: a place with the four bytes there, which are different afterwards"""
    old = bytes(rom.getFileByName(TRAILS))
    data = bytearray(old)
    start = data.index(b"BCA0")
    base = start + struct.unpack_from("<I", data, start + 16)[0] + 0x30     # The only one in this file
    frames, _, _, short, long = struct.unpack_from("<2H3I", data, base + 4)
    place = base + struct.unpack_from("<H", data, base + 20 + 2 * SECOND)[0]
    assert data[base:base + 4] == b"J\0AC" and struct.unpack_from("<I", data, place)[0] == SECOND << 24 | 0x3900
    place += 4
    for middle in MIDDLE:
        info, keys = struct.unpack_from("<2I", data, place)     # The way it goes later stays
        last = info >> 16 & 0x1FFF                              # One for every fourth picture, and from this one on for each
        assert info >> 30 == 2
        form = f"<{last // 4 + frames - last}{'h' if info >> 29 & 1 else 'i'}"
        ways = struct.unpack_from(form, data, base + keys)
        struct.pack_into(form, data, base + keys, *(way - ways[0] + round(middle * 4096) for way in ways))
        place += 8
    index, = struct.unpack_from("<H", data, place)
    assert not index & 0x8000
    data[base + long + 10 * index:base + long + 10 * index + 10] = _pack(AXES)
    words = [place for place in range(0, len(data), 4) if data[place:place + 4] != old[place:place + 4]]
    starts = [place for place in words if place - 4 not in words]
    ends = [place + 4 for place in words if place + 4 not in words]
    assert all((end - start) % 12 == 0 for start, end in zip(starts, ends))
    spot = starts[0] + 4
    return [(start, bytes(data[start:end])) for start, end in zip(starts, ends)], spot, old[spot:spot + 4]
