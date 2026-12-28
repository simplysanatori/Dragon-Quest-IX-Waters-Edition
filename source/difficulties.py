"""Build 153: the tables of the four difficulties. Water's keeps the files the game already has. The other three
get their own folder with a copy of every table, and native/difficulty153.c opens the one that belongs to the
difficulty: levels, moves, skill trees, spell lists and enemies.

  water/o  Original: the tables of the clean game
  water/r  Rebalanced: the same with the numbers in balance_patch.py
  water/p  Rebalanced+: Rebalanced with what PLUS adds, and Water's ten new spells
  water/w  Water's: only what goes back into memory after one of the others"""
import os
import struct
import subprocess

import balance_patch as patch
from euro152 import col, repack
from formats import archive, tagged
from modifiers import CODE as MENU, LOADER, NAMES, _section
from rebalance import expand

TABLES = ["actdt_a.gp2", "actdt_b.gp2", "mon_btldata.nat", "mon_moddata.nat", "skilltable.bin", "spelltable.bin",
          "mons_info2.nat", *(f"level{n}.bin" for n in range(1, 13))]
# The names of what skill points give, on their page and in the list of someone's skills, and the messages about them
TEXTS = ["sklname.gp2", "sta_skl.gp2", "str_gskl.gp2"]
FOLDERS = "orp"
DIGITS = "0123456789abcdefghijklmnopqrstuvwxyz"

# Mistakes in the patch, and what Rebalanced has instead. None is the value of the clean game.
LEFT_OUT = {
    "growth": {(9, "deftness", 44): 40, (10, "might", 86): 330, (10, "might", 87): 334},
    "moves": {90: {"limit": 1499}},     # Twin Dragon Lash, 9691 in the patch. The others in its group have 1499
    "spells": {9: {38: 2}},             # Paladins learned Buff at 50, long after Kabuff
    "monsters": {
        0: {"fire": None},                                             # Slime
        1: None, 3: None, 8: None,                                     # She-slime, Dracky, Funghoul
        97: {"defence": None},                                         # Mummy boy
        133: {"attack": None, "defence": None},                        # Boppin' badger
        199: {"attack": None},                                         # Equinox, 1 in the patch
        **{row: {"dark": 125} for row in (332, 351, 352, 353, 354)},   # Baramos, 255 in the patch
        # Metal monsters: the same as on the map, where this table isn't used
        **{row: {"hp": hp, "death": None, "confusion": None, "fizzle": None, "stun": None, "charm": None}
           for row, hp in ((2, 3), (26, 5), (65, 4), (167, None), (277, 5), (278, None), (280, 3))},
    },
    "map": {166: None},    # King cureslime, surely meant for the Metal king slime below it
}

# Water's ten new spells. Seven of them go in the list in native/rebalance153.c, a vocation has room for 20 here.
NEW_SPELLS = {2: {61: 8, 62: 30}, 11: {67: 64}}
OTHER_SPELLS = [(2, 65, 55), (3, 71, 10), (3, 25, 34), (3, 68, 66), (10, 66, 46), (10, 69, 72), (2, 70, 68)]

# What Rebalanced+ changes on top
PLUS = {
    "moves": {
        49: {"mp": 10},                   # Oomph
        190: {"mp": 24},                  # Caster Sugar, for the whole party like in the patch
        77: {"mp": 6, "limit": 1499, "once": True},     # Victimiser
        # These hit only once, also with two weapons or a Falcon knife earring: Assassin's Stab, Persecutter,
        # Whopper Chop and Gigathrow
        **{move: {"once": True} for move in (78, 80, 114, 127)},
        108: {"mp": 8},                   # Hustle Dance
    },
    "spells": {
        5: {32: 4, 63: 12},     # Thief: Squelch, Evac
        6: {38: 6, 46: 40},     # Minstrel: Buff, Oomph
        8: {46: 34, 41: 22},    # Armamentalist: Oomph, Kasap
        11: {30: 38},           # Luminary: Multiheal
    },
}

# The Thief's own skills in Rebalanced+: Treasure Eye Land instead of Nose for Treasure at 42 points, and at 100
# Dually Deadly from Dragon Quest XI. While Thief is one of their vocations, the second weapon does full damage, see
# native/two_weapons153.c. The Spanish name is the one of Dragon Quest XI, the French, German and Italian are drafts.
AT_42, AT_100, TREASURE_EYE_LAND = 159, 163, 213
LEARNS = 23     # A new message, the game has them up to 22
DUALLY_DEADLY = {"en": ("Dually Deadly", "<Cap><ACTOR> learns Dually Deadly!"),
                 "fr": ("Ambidextrie", "<Cap><ACTOR> apprend Ambidextrie<!>"),
                 "de": ("Beidh<:a>ndigkeit", "<Cap><ACTOR> erlernt das Talent Beidh<:a>ndigkeit!"),
                 "it": ("Ambidestria", "<Cap><ACTOR> impara Ambidestria!"),
                 "es": ("Doble mortal", "<Cap><ACTOR> aprende Doble mortal.")}


def growth(jumps):
    """All natural stats of the patch, 99 values each. `jumps` are the steps that aren't in the short form."""
    result = {}
    for vocation, stats in patch.GROWTH.items():
        for name, (value, steps) in stats.items():
            values = [value]
            for level, step in enumerate(steps, 2):
                key = vocation, name, level
                values.append(jumps[key] if key in jumps else values[-1] + DIGITS.index(step))
            result[vocation, name] = values
    return result


def _records(data, tag):
    """Where the numbers of every record with this tag start"""
    for record in tagged(data)["records"]:
        if record["tag"] == tag:
            yield record["offset"] + 4 + (len(record["types"]) // 2 - 1 + 3) // 4 * 4, record["values"]


def _level(data, vocation, stats):
    data = bytearray(data)
    for row, (at, values) in enumerate(_records(bytes(data), 102)):
        assert list(struct.unpack_from(f"<{len(values)}I", data, at)) == values
        for (who, name), new in stats.items():
            if who == vocation:
                struct.pack_into("<I", data, at + 4 * patch.STATS.index(name), new[row])
    return bytes(data)


def _moves(data, clean, changes, priority):
    """An archive with one table of moves per language. Water's new moves and texts stay, the numbers are the clean
    game's with `changes` on top. With `priority` three skills still go first in a round, like in Water's."""
    head = bytearray(data)
    files, old = archive(data)[1], archive(clean)[1]
    for (name, new), (same, before) in zip(files, old):
        assert name == same
        at = head.index(new)
        if "actdt" not in name:         # The formulas: Water's has two stronger ones, and ten for its own moves
            if not priority:
                head[at + 4:at + len(before)] = before[4:]
            continue
        first = {}
        for i in range(struct.unpack_from("<I", before)[0] & 4095):
            words = struct.unpack_from("<15I", before, 4 + 60 * i)
            first[words[1] & 4095] = words
        for i in range(struct.unpack_from("<I", new)[0] & 4095):
            place = at + 4 + 60 * i
            words = list(struct.unpack_from("<15I", head, place))
            number = words[1] & 4095
            if number in first:
                words[2] = words[2] & ~255 | first[number][2] & 255
                assert words[5] == first[number][5] and words[7] == first[number][7], number
                if not priority:
                    words[11] = first[number][11]
            change = changes.get(number, {})
            words[2] = words[2] & ~255 | change.get("mp", words[2] & 255)
            words[7] = words[7] & ~0x3FFF | change.get("limit", words[7] & 0x3FFF)
            if change.get("once"):
                words[4] &= ~(1 << 20)
            words[5] = words[5] & ~(15 << 28) | change.get("targets", words[5] >> 28) << 28
            struct.pack_into("<15I", head, place, *words)
    return bytes(head)


def _skills(data, changes):
    data = bytearray(data)
    for at, values in _records(bytes(data), 102):
        if values[0] in changes:
            struct.pack_into("<2I", data, at + 16, *changes[values[0]])
    return bytes(data)


def _spells(data, lists):
    """The table again with other lists, {vocation: [(level, spell)]}. Its records are 16 bytes long: what it is,
    then vocation, spell and level."""
    lines = [(who, spell, level) for who in sorted(lists) for level, spell in lists[who]]
    records = [record for record in tagged(data)["records"] if record["tag"] == 103]
    start, end = records[0]["offset"], struct.unpack_from("<4I", data)[1]
    assert end - start == 16 * len(records) + 4 and data[end - 4:end] == b"\xff" * 4
    kind = data[start:start + 4]
    rows = b"".join(kind + struct.pack("<3I", *line) for line in lines)
    count, _, columns, texts = struct.unpack_from("<4I", data)
    head = struct.pack("<4I", count - len(records) + len(lines), start + len(rows) + 4, columns, texts)
    return head + data[16:start] + rows + data[end - 4:]


def _thief(data):
    data = bytearray(data)
    for at, values in _records(bytes(data), 102):
        if values[0] == AT_42:
            values[3] = values[6] = TREASURE_EYE_LAND
        elif values[0] == AT_100:
            values[3:7], values[8] = [0] * 4, LEARNS
        struct.pack_into(f"<{len(values)}I", data, at, *values)
    return bytes(data)


def _names(name, data, language):
    """One language of a file in TEXTS with the Thief's new skills"""
    count, start, size, strings = struct.unpack_from("<4I", data)
    text, message = (part.encode("ascii") + b"\0" for part in DUALLY_DEADLY[language])
    records, new = bytearray(data[:start]), message if name == "str_gskl.gp2" else text
    if name == "str_gskl.gp2":
        (at, total), = ((at, values[0]) for at, values in _records(data, 102))
        struct.pack_into("<I", records, at, total + 1)
        while records[-4:] == b"\xff" * 4:
            del records[-4:]
        records += records[-12:-8] + struct.pack("<2I", LEARNS, size) + b"\xff" * 4
        records += b"\xff" * (-len(records) % 16)
        count += 1
    else:
        rows = {values[0]: (at, values) for at, values in _records(data, 102 if name == "sklname.gp2" else 103)}
        struct.pack_into("<I", records, rows[AT_42][0] + 4, rows[AT_100][1][1])
        struct.pack_into("<I", records, rows[AT_100][0] + 4, size)
        if name == "sklname.gp2":       # An ability or something else
            struct.pack_into("<I", records, rows[AT_100][0] + 8, 0)
    struct.pack_into("<4I", records, 0, count, len(records), size + len(new), strings + 1)
    result = bytes(records) + data[start:start + size] + new
    return result + b"\xff" * (-len(result) % 16)


def texts(name, data):
    parts = {part: _names(name, table, part[-6:-4]) for part, table in archive(data)[1] if part[-6:-4] in DUALLY_DEADLY}
    assert len(parts) == 5
    for table in parts.values():
        tagged(table)       # Checks the records
    return repack(data, parts)


FIELDS = dict(hp=0x5C, mp=0x5E, attack=0x60, defence=0x62, agility=0x64)
RESISTANCES = ("fire ice wind blast earth dark light weapon dazzle sleep death mp_drain confusion fizzle stun poison "
               "paralysis blunt sap decelerate magic charm").split()


def _monsters(data, changes):
    data = bytearray(data)
    for row, change in changes.items():
        for name, value in change.items():
            if name in FIELDS:
                struct.pack_into("<H", data, 4 + 132 * row + FIELDS[name], value)
            else:
                data[4 + 132 * row + 0x6C + RESISTANCES.index(name)] = value
    return bytes(data)


def _smarter(data):
    """Bosses on the game's highest AI level: they know if they have the MP, and don't use Disruptive Wave when there's
    nothing to wipe. Those with a fixed order of moves get the one below, the game has no such boss on the highest."""
    data = bytearray(data)
    for at in range(4, len(data) - 131, 132):
        if data[at + 0x27] & 16:
            data[at + 0x10] = data[at + 0x10] & ~0x18 | (8 if data[at + 0x10] >> 5 == 3 else 16)
    return bytes(data)


def _on_map(data, changes):
    data = bytearray(data)
    for row, hp in changes.items():
        struct.pack_into("<H", data, 4 + 64 * row + 2, hp)
    return bytes(data)


def _without(changes, left_out):
    """What's left of the patch: another value for some numbers, and the clean game's for the ones with None"""
    result = {row: dict(change) for row, change in changes.items()}
    for row, new in left_out.items():
        if new is None:
            result.pop(row)
            continue
        for name, value in new.items():
            if value is None:
                result[row].pop(name, None)
            else:
                result[row][name] = value
    return result


def _with(lists, changes):
    """Spell lists with some spells at another level"""
    result = {who: dict((spell, level) for level, spell in lines) for who, lines in lists.items()}
    for who, new in changes.items():
        result.setdefault(who, {}).update(new)
    return {who: sorted((level, spell) for spell, level in lines.items()) for who, lines in result.items()}


def lists(data):
    result = {}
    for _, (who, spell, level) in _records(data, 103):
        result.setdefault(who, []).append((level, spell))
    return result


def patched(clean, exact=False):
    """The tables of Rebalanced. `exact` keeps the patch's mistakes, to compare it with the patch."""
    left = {name: {} for name in LEFT_OUT} if exact else LEFT_OUT
    stats = growth({**patch.JUMPS, **left["growth"]})
    result = {f"level{n}.bin": _level(clean[f"level{n}.bin"], n, stats) for n in range(1, 13)}
    moves = _without(patch.MOVES, left["moves"])
    for name in ("actdt_a.gp2", "actdt_b.gp2"):
        result[name] = moves
    result["skilltable.bin"] = _skills(clean["skilltable.bin"], patch.SKILLS)
    spells = _with(patch.SPELLS, left["spells"]) if left["spells"] else patch.SPELLS
    result["spelltable.bin"] = _spells(clean["spelltable.bin"], spells)
    result["mon_btldata.nat"] = _monsters(clean["mon_btldata.nat"], _without(patch.MONSTERS, left["monsters"]))
    result["mons_info2.nat"] = clean["mons_info2.nat"]
    result["mon_moddata.nat"] = _on_map(clean["mon_moddata.nat"], {row: hp for row, hp in patch.ON_THE_MAP.items() if row not in left["map"]})
    return result


def tables(clean, water):
    """All tables of the three, {letter: {name: data}}"""
    original = {name: clean[name] for name in TABLES}
    rebalanced = patched(clean)
    plus = dict(rebalanced)
    new = _with(patch.SPELLS, LEFT_OUT["spells"])
    for changes in (PLUS["spells"], NEW_SPELLS):
        new = _with(new, changes)
    assert all(len(lines) <= 20 for lines in new.values())
    plus["spelltable.bin"] = _spells(water["spelltable.bin"], new)
    plus["skilltable.bin"] = _thief(rebalanced["skilltable.bin"])
    plus["mon_btldata.nat"] = _smarter(rebalanced["mon_btldata.nat"])
    for name in ("actdt_a.gp2", "actdt_b.gp2"):
        changes = rebalanced[name]
        more = {move: {**changes.get(move, {}), **change} for move, change in PLUS["moves"].items()}
        original[name] = _moves(water[name], clean[name], {}, False)
        rebalanced[name] = _moves(water[name], clean[name], changes, False)
        plus[name] = _moves(water[name], clean[name], {**changes, **more}, True)
    return dict(zip(FOLDERS, (original, rebalanced, plus)))


# Build 152 translated the Modifiers menu of Build 151. Its text goes into this build's too, with these for the
# difficulties: three choices and what they do, then four.
CHOICES = {
    "en": ("Auto|Original|Hard", "Original|Rebal.|Rebal.+|Water"),
    "de": ("Auto|Original|Schwer", "Original|Rebal.|Rebal.+|Water"),
    "it": ("Auto|Base|Alta", "Base|Equil.|Equil.+|Water"),
    "es": ("Auto|Original|Alta", "Original|Equil.|Equil.+|Water"),
}
ABOUT = {
    "en": ("Enemies get stronger with a party of four or more.|Enemies keep their original stats.|"
           "Enemies are always as strong as for a party of six.",
           "The original game<1>s stats, spells and enemies.|Balance fixes by Einlanzer0 (patch 2.2). Four members, "
           "one vocation each.|Rebal. with up to six members, second vocations and dual wielding.|"
           "Enemies get stronger with a party of four or more."),
    "de": ("Gegner ab vier Helden stärker.|Originalwerte der Gegner.|Gegner wie bei sechs Helden.",
           "Werte, Zauber und Gegner des Originals.|Balance-Patch 2.2 von Einlanzer0. Vier Helden, eine Berufung.|"
           "Rebal. mit sechs Helden, zwei Berufungen und zwei Waffen.|Gegner ab vier Helden stärker."),
    "it": ("Nemici più forti da 4 eroi.|Statistiche originali dei nemici.|Nemici come con 6 eroi.",
           "Statistiche, incantesimi e nemici originali.|Correzioni di Einlanzer0 (patch 2.2). 4 eroi, una vocazione.|"
           "Equil. con 6 eroi, due vocazioni e due armi.|Nemici più forti da 4 eroi."),
    "es": ("Rivales más fuertes desde 4 héroes.|Atributos originales de los rivales.|Rivales como para 6 héroes.",
           "Atributos, conjuros y rivales originales.|Correcciones de Einlanzer0 (parche 2.2). 4 héroes, una vocación.|"
           "Equil. con 6 héroes, dos vocaciones y dos armas.|Rivales más fuertes desde 4 héroes."),
}
# The first and last string of each text that Build 152 translated in the menu, and where it is
TRANSLATED = ((("menu", NAMES), "Modifiers", "Fast"),
              (("resident", MENU), "Battles give no EXP.", "Effects scroll faster on the SELECT page."),
              (("menu", NAMES), "Allows you to change settings such as EXP, speed and difficulty.", None))


def translation(source, mod, written, language):
    """Puts the text of Build 152 into what Build 151 wrote, which makes that its new `written`, and returns a
    function that puts it into the new menu."""
    written = dict(written)
    if language not in ("de", "it", "es"):
        return written, bytes
    rom = mod.ndspy.rom.NintendoDSRom.fromFile(str(source))
    arm9, menu = bytes(rom.arm9), rom.loadArm9Overlays([2])[2]
    data = {"resident": (arm9, LOADER - _section(arm9, LOADER)), "menu": (menu.data, menu.ramAddress)}
    pairs = []
    for (where, at), first, last in TRANSLATED:
        block, (now, base) = written[where, at], data[where]
        start = block.index(first.encode() + b"\0")
        end = block.rindex((last or first).encode() + b"\0") + len(last or first) + 1
        old, new = block[start:end], bytes(now[at - base + start:at - base + end])
        written[where, at] = block[:start] + new + block[end:]
        new = new.rstrip(b"\0") + b"\0"
        for texts in (CHOICES, ABOUT):
            for part, lines in ((old, texts["en"]), (new, texts[language])):
                before, after = (col(line.split("|")) for line in lines)
                if before in part and (last or first) != first:
                    assert part.count(before) == 1
                    old, new = (old.replace(before, after), new) if part is old else (old, new.replace(before, after))
        pairs.append((old, new))

    def translate(part):
        for old, new in pairs:
            if old in part:
                assert part.count(old) == 1 and len(new) <= len(old), (language, len(old), len(new), old[:20])
                part = part.replace(old, new.ljust(len(old), b"\0"))
        return part
    return written, translate


# In the Modifiers menu, when someone would have to leave: that there's room for them, and that there isn't
LEAVE = {
    "en": ("Members in places 5 and 6 go to Patty in Stornway, and their items go in the bag.",
           "Only for a party of four, and Patty has no room for the others. This won<1>t change."),
    "fr": ("Les h<'e>ros 5 et 6 iront chez Tulipe <`a> Ablithia, et leurs objets dans le sac.",
           "Pour quatre h<'e>ros, mais Tulipe n<1>a plus de place. Rien ne changera."),
    "de": ("Helden 5 und 6 gehen zu Hilda in Stinsbruck, ihre Objekte in den Beutel.",
           "Nur für vier Helden, und Hilda hat keinen Platz mehr. Es ändert sich nichts."),
    "it": ("Gli eroi 5 e 6 vanno da Patty a Stornland e i loro oggetti nella borsa.",
           "Solo per quattro eroi, ma Patty non ha più posto. Non cambierà nulla."),
    "es": ("Los héroes 5 y 6 irán con Petricia a Pedranía y sus objetos a la bolsa.",
           "Solo para cuatro héroes, pero Petricia no tiene sitio. No cambiará nada."),
}

# native/difficulty153.c and the gates go into a part of the extra memory that nothing uses, and what it reads into
# another one. New blocks of the ARM9 file take them there.
CODE, DATA, ROOM = 0x02700000, 0x0277F000, 0x1000
API = "open person changed save load vocation early notice stay".split()
TREES, TREES_SIZE = 0x020EE758, 65              # Each vocation's five trees
CLEAN_WEAPONS, WEAPONS = 0x020DD1AC, 0x020DD1E8  # Which weapons they can use: a function in the clean game, then a list
WATERS_SPELLS = 0x027C1000

# What Water's changed in the code: where it starts, what happens instead, and the instruction that was there first.
# Without the numbers those are for Original and Rebalanced, with "all" also for Rebalanced+.
GATES = {
    # The passives
    0x027B0B78: ("mov r0,#0; bx lr", "cmp r0,#0"),                                 # Half-Inch
    0x027B0C20: ("mov r0,r2; bx lr", "push {r4-r11,lr}"),                          # Enemies choosing a target
    0x027B0E7C: ("mvn r0,#0; bx lr", "push {r4-r9,r11,lr}"),                       # Ailments
    0x027B0FA0: ("b 0x02156B38", "push {r4-r6,lr}"),                               # A Sage's spells going berserk
    0x027B1064: ("all", "bx lr", "push {r4-r7,r11,lr}"),                           # Defence
    0x027B1280: ("b 0x02156270", "push {r4-r6,lr}"),                               # Evasion
    0x027B135C: ("all", "bx lr", "push {r4-r11,lr}"),                              # Counter
    0x027B1518: ("b 0x02156F98", "push {r4-r10,lr}"),                              # Dodging
    0x027B16B0: ("mov r0,#0; bx lr", "push {r4-r11,lr}"),                          # Healing for a second ally
    0x027B1900: ("bx lr", "push {r4-r9,r11,lr}"),                                  # One more turn
    # Weapons and spells of a vocation are stronger
    0x023D4800: ("push {r4-r10,lr}; b 0x021E7BC4", "push {r0-r11,lr}"),
    0x023D4A30: ("ldr r1,[r5,#0x1c]; bx lr", "push {r1-r3,r6,r7,r12,lr}"),
    0x023D4AE0: ("b 0x020744D0", "push {r4,lr}"),
    0x023D4B28: ("push {r3-r5,lr}; b 0x021D90CC", "push {r3-r5,lr}"),
    0x023D4B80: ("push {r3-r5,lr}; b 0x021D9520", "push {r3-r5,lr}"),
    0x023D4BD8: ("mov r1,r4; bx lr", "ldr r1,[sp]"),
    0x023D4C00: ("ldr r0,[r4]; bx lr", "push {r0-r3,r12,lr}"),
    0x023D4C28: ("mov r0,#0x3E800000; bx lr", "ldr r0,[pc]"),
    # Enemies pay what a move cost before
    0x023D4C38: ("all", "ldr r0,[r1,#8]; bx lr", "push {r4-r6,lr}"),
}
# The second vocation: saving, loading, another main vocation, and choosing one at Alltrades
SECOND = {0x027B0000: ("save", "cmp r0,#0; beq 0x027B0040"), 0x027B0058: ("load", "mov r2,#0; cmp r0,#0"),
          0x027B0478: ("vocation", "push {r11,lr}; cmp r0,#0")}
ALLTRADES = 0x027B6BE0
READ = 0x027C6AA8, 0x023DA6C0
EXP = 0x1718            # In water/btl*.bin: battles give twice the EXP


def _gate(neutral, limit):
    """Jumps to `neutral` for the first `limit` of the three and changes no register, also not the flags."""
    return (f"push {{r1,r12}}; mrs r12,cpsr; mov r1,#0x27C0000; orr r1,r1,#0xFF00; ldrb r1,[r1,#0xC7]; sub r1,r1,#4; "
            f"cmp r1,#{limit}; blo other; msr cpsr_f,r12; pop {{r1,r12}}; STAY; other: msr cpsr_f,r12; pop {{r1,r12}}; {neutral}")


def _build(zig, work, source, opened, texts):
    folder = work / "b153"
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(work / "zig-global"))
    env.setdefault("ZIG_LOCAL_CACHE_DIR", str(work / "zig-local"))

    def run(*args):
        subprocess.run([str(zig), *map(str, args)], check=True, env=env)

    run("cc", "-target", "thumb-freestanding-eabi", "-mcpu=arm946e_s", "-mthumb", "-Oz", "-fno-builtin",
        "-ffreestanding", "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
        "-fno-jump-tables", "-Wall", "-Wextra", "-Werror", "-c", source, "-o", folder / "difficulty.o")
    (folder / "difficulty.ld").write_text(f"""opened = {opened:#x};
texts = {texts:#x};
memory = {DATA + 16:#x};
SECTIONS {{
  . = {CODE:#x}; .text : {{ KEEP(*(.start)) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) . = ALIGN(4); }}
  . = {DATA:#x}; .bss (NOLOAD) : {{ *(.bss .bss.*) . = ALIGN(4); }}
  ASSERT(. <= {DATA + 16:#x}, "data")
  /DISCARD/ : {{ *(.ARM.*) *(.comment) *(.note*) *(.eh_frame*) }}
}}
""", encoding="utf-8")
    run("ld.lld", "-T", folder / "difficulty.ld", folder / "difficulty.o", "-o", folder / "difficulty.elf")
    run("objcopy", "-O", "binary", "--only-section=.text", folder / "difficulty.elf", folder / "difficulty.bin")
    code = (folder / "difficulty.bin").read_bytes()
    return code, dict(zip(API, struct.unpack_from(f"<{len(API)}I", code)))


def _memory(trees, weapons, spells, taught, moves):
    """memory.bin, see the struct in native/difficulty153.c"""
    rows = b"".join(bytes(row) for row in spells)
    assert len(rows) < 384 and len(trees) == TREES_SIZE and len(weapons) == 24 and len(taught) == 9
    return (trees.ljust(68, b"\0") + weapons + taught.ljust(12, b"\0") + rows.ljust(384, b"\0")
            + b"".join(struct.pack("<2HI", *move) for move in moves) + bytes(8))


def _growth(tables):
    """What someone's second vocation gives: EXP and skill points up to a level, and a quarter of its stats"""
    data = b""
    for vocation in range(1, 13):
        for _, values in _records(tables[f"level{vocation}.bin"], 102):
            data += struct.pack("<IH9Bx", values[0], values[10], *(values[n] // 4 for n in (1, 3, 2, 4, 5, 7, 6, 8, 9)))
    assert len(data) == 12 * 99 * 16
    return data


def _numbers(data):
    """The numbers of an archive's moves that the difficulties change, {(move, word): value}"""
    found = [{(words[1] & 4095, n): words[n] for words in struct.iter_unpack("<15I", part[4:4 + 60 * (struct.unpack_from("<I", part)[0] & 4095)])
              for n in (2, 4, 5, 7, 11)} for name, part in archive(data)[1] if "actdt" in name]
    assert all(one == found[0] for one in found)    # The same in every language
    return found[0]


def apply(source, clean, zig, work, mod, language):
    """`clean` is the player's own copy of the game."""
    asm, open_rom = mod.asm, mod.ndspy.rom.NintendoDSRom.fromFile
    rom, before = open_rom(str(source)), open_rom(str(clean))
    arm9, old9 = bytearray(rom.arm9), bytes(before.loadArm9().sections[0].data)
    resident, growth, extension = (base - _section(arm9, base) for base in (LOADER, 0x023D3000, 0x023D6000))
    both = [{name: bytes(one.getFileByName(f"data/prm/{name}")) for name in TABLES} for one in (before, rom)]
    files = tables(*both)
    for name in TEXTS:
        data = bytes(before.getFileByName(("data/bin/menu/" if name == "sta_skl.gp2" else "data/prm/") + name))
        for letter in FOLDERS:
            files[letter][name] = texts(name, data) if letter == "p" else data

    # What goes into memory
    at = TREES - 0x02000000
    trees = {letter: bytes(old9[at:at + TREES_SIZE]) for letter in FOLDERS}
    trees["w"] = bytes(arm9[at:at + TREES_SIZE])
    assert old9[CLEAN_WEAPONS - 0x02000000:][:4] == asm("push {r4-r8,lr}", CLEAN_WEAPONS)
    weapons = {letter: b"".join(struct.pack("<H", sum(1 << tree for tree in trees[letter][5 * n:5 * n + 4])) for n in range(1, 13))
               for letter in FOLDERS}
    weapons["w"] = bytes(arm9[WEAPONS - 0x02000000:][:24])
    spells = {letter: [(who, spell, level) for who, lines in sorted(lists(files[letter]["spelltable.bin"]).items())
                       for level, spell in lines] for letter in FOLDERS}
    spells["p"] += OTHER_SPELLS
    rows = arm9[WATERS_SPELLS - resident:][:360]
    spells["w"] = [tuple(rows[n:n + 3]) for n in range(0, 360, 3) if rows[n]]
    taught = bytearray(9)
    for _, spell, _ in {row for part in spells.values() for row in part}:
        taught[spell >> 3] |= 1 << (spell & 7)
    numbers = {letter: _numbers(part["actdt_a.gp2"]) for letter, part in {**files, "w": both[1]}.items()}
    changed = sorted(key for key in numbers["w"] if len({part[key] for part in numbers.values()}) > 1)
    notices = col([*LEAVE["en" if language == "fr" else language], *LEAVE["fr"]])    # Behind the tables
    notices += bytes(-len(notices) % 4)
    words = DATA + ROOM - len(notices)
    for letter in FOLDERS + "w":
        folder = dict(files.get(letter, {}))
        folder["memory.bin"] = _memory(trees[letter], weapons[letter], spells[letter], bytes(taught),
                                       [(*key, numbers[letter][key]) for key in changed])
        assert len(folder["memory.bin"]) + 16 <= words - DATA, len(folder["memory.bin"])
        folder["growth.bin"] = _growth(files.get(letter, both[1]))
        assert letter != "w" or folder["growth.bin"] == bytes(arm9[0x027BC000 - resident:][:len(folder["growth.bin"])])
        rom.filenames["water"].folders.append((letter, mod.ndspy.fnt.Folder(files=sorted(folder), firstID=len(rom.files))))
        rom.files += [folder[name] for name in sorted(folder)]

    # The code, and one gate for each place. The game's own way to open a file starts with two instructions of the old one.
    old = "push {r4-r6,lr}; mov r6,r2"
    size = len(_build(zig, work, mod.NATIVE / "difficulty153.c", CODE, words)[0])
    code, to = _build(zig, work, mod.NATIVE / "difficulty153.c", CODE + size, words)
    assert len(code) == size
    code += asm(f"{old}; b 0x020D8BAC", CODE + size)

    def step(text):
        nonlocal code
        place = CODE + len(code)
        code += asm(text, place)
        return place

    where = {"main": 0x02000000, "resident": resident, "growth": growth, "extension": extension}

    def patch_in(part, place, old, new):
        old, new = (text if isinstance(text, bytes) else asm(text, place) for text in (old, new))
        assert len(old) == len(new), hex(place)
        mod._patch_buf142(arm9, where[part], place, old, new, f"{part} difficulty")

    for place, gate in GATES.items():
        limit = 3 if gate[0] == "all" else 2
        neutral, first = gate[-2:]
        part = "resident" if place >= LOADER else "growth"
        stay = f"{first}; b {place + 4}" if first != "ldr r0,[pc]" else "mov r0,#0x3E000000; orr r0,r0,#0xB00000; bx lr"
        patch_in(part, place, first, f"b {step(_gate(neutral, limit).replace('STAY', stay))}")
    for place, (name, first) in SECOND.items():
        patch_in("resident", place, first, asm("ldr pc,[pc,#-4]", 0) + struct.pack("<I", to[name]))
    here = step("push {r1,lr}; mov r1,#0x27C0000; orr r1,r1,#0xFF00; ldrb r1,[r1,#0xC7]; cmp r1,#5; pop {r1,lr}; "
                f"moveq r0,#10; bxeq lr; push {{r4-r7,r11,lr}}; b {ALLTRADES + 4}")
    patch_in("resident", ALLTRADES, "push {r4-r7,r11,lr}", f"b {here}")
    # Patty's list keeps the second vocation too: it's in two bytes that the original game doesn't use and didn't copy
    patch_in("main", 0x02086900, "ldrh r0,[r12,#0x54]; mov r4,#9; strh r0,[lr,#0x54]",
             "ldr r0,[r12,#0x54]; mov r4,#9; str r0,[lr,#0x54]")
    patch_in("main", 0x020D8BA4, old, asm("ldr pc,[pc,#-4]", 0) + struct.pack("<I", to["open"]))

    # The six cards on the field open and close with the four of the original game. With 233 or 234 in one of the
    # first four places there can be fewer of those, and the cards stayed shut. Now they follow the last one there is.
    ovs = rom.loadArm9Overlays([2, 3])
    for number, place in ((2, 0x0216E450), (3, 0x02180D90), ("water/walk6.bin", 0x150), ("water/qmark.bin", 0x29490)):
        data, base = (ovs[number].data, ovs[number].ramAddress) if type(number) is int else (rom.getFileByName(number), 0)
        data = bytearray(data)
        mod._patch_buf142(data, base, place, asm(CARD, place), asm(NEW_CARD, place), "cards")
        if type(number) is int:
            ovs[number].data = bytes(data)
            rom.files[ovs[number].fileID] = ovs[number].save(compress=ovs[number].compressed)
        else:
            rom.setFileByName(number, bytes(data))
    table = rom.loadArm9Overlays()
    for number in ovs:
        table[number].compressedSize = ovs[number].compressedSize
    rom.arm9OverlayTable = mod.ndspy.code.saveOverlayTable(table)

    # Joining at Patty's place: full with six members, or with four. The game's number here only has the members in the
    # first four places when there are four or fewer, so for that the order's own number counts.
    code_at, = (n for n in range(0x023DFBA0, 0x023DFC00, 4) if arm9[n - extension:][:8] == asm("cmp r0,#6; bx lr", n))
    here = step("push {r1}; mov r1,#0x27C0000; orr r1,r1,#0xFF00; ldrb r1,[r1,#0xC7]; cmp r1,#5; bne other; "
                "ldrb r1,[r12,#7]; cmp r1,#1; ldrbeq r0,[r12,#6]; cmp r0,#4; pop {r1}; bx lr; other: cmp r0,#6; pop {r1}; bx lr")
    patch_in("extension", code_at, "cmp r0,#6", f"b {here}")

    # Reading a save
    here = step(f"push {{r0-r3,r12,lr}}; ldr r12,[pc,#4]; blx r12; b next; .word {to['early']}; next: "
                f"pop {{r0-r3,r12,lr}}; b {READ[1]}")
    patch_in("resident", READ[0], f"bl {READ[1]}", f"bl {here}")

    # Twice the EXP, only in Water's
    exp = step(_gate("bx lr", 3).replace("STAY", "adds r0,r0,r0; mvnvs r0,#0x80000000; bx lr"))
    for name in rom.filenames["water"].files:
        if name.startswith("btl"):
            number = rom.filenames.idOf(f"water/{name}")
            rom.files[number] = _exp(bytes(rom.files[number]), exp, asm)

    assert len(code) <= ROOM, len(code)
    expand(arm9, CODE, code, 0)
    expand(arm9, DATA, bytes(words - DATA) + notices, 0)
    rom.arm9 = bytes(arm9)
    rom.saveToFile(str(source))
    return to


CARD = """mov r0,#0; mov r1,#0; again: ldrb r2,[r6,r1]; cmp r2,#4; movlo r0,r1; add r1,r1,#1; cmp r1,#4; blo again;
          cmp r5,#4; ldrblo r2,[r6,r5]; cmplo r2,#4; movlo r0,r5"""
NEW_CARD = """mov r0,#3; again: ldrb r2,[r6,r0]; cmp r2,#4; subhs r0,r0,#1; bhs again;
          cmp r5,#4; ldrblo r2,[r6,r5]; cmplo r2,#4; movlo r0,r5; ldrb r1,[r4,#0x75c]; cmp r0,r1; subhs r0,r1,#1"""


def _exp(data, gate, asm):
    base = 0x023B0000
    data = bytearray(data)
    list_at, count = struct.unpack_from("<2I", data, 40)
    entries, end = struct.unpack_from(f"<{count}I", data, list_at), data[list_at + 4 * count:]
    assert data[EXP:EXP + 8] == asm("adds r0,r0,r0; mvnvs r0,#0x80000000", base + EXP) and end == b"P6-BUNDLE-END!!\0"
    data[EXP:EXP + 8] = asm(f"bl {gate}; mov r0,r0", base + EXP)
    entries = sorted([*entries, 1 << 30 | EXP], key=lambda entry: entry & 0x3FFFFFFF)     # It moves, so its branches have a list
    data[list_at:] = struct.pack(f"<{len(entries)}I", *entries) + end
    struct.pack_into("<II", data, 44, len(entries), len(data))
    assert len(data) <= 0xB000
    return bytes(data)
