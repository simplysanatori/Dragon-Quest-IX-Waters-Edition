"""Build 152: two knives or two fans, see native/two_weapons152.c. This puts that code in the rest of
the two places that rebalance.py uses and behind the Equip screen's own code, and connects it to the game."""
import os
import struct
import subprocess

from modifiers import LOADER, _section
from rebalance import CODE_END, STEPS_END

MODELS, HEAP_END = 0x026FA000, 0x02700000    # The last 24 KB of the extra memory
SCREEN = 5                                  # The Equip screen's overlay
NO_SHIELD = 0x5200                          # All weapons have a lower number than this, all shields a higher one


def _build(zig, work, source, names, start, at, screen):
    folder = work / "b152"
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(work / "zig-global"))
    env.setdefault("ZIG_LOCAL_CACHE_DIR", str(work / "zig-local"))

    def run(*args):
        return subprocess.run([str(zig), *map(str, args)], check=True, env=env)

    run("cc", "-target", "thumb-freestanding-eabi", "-mcpu=arm946e_s", "-mthumb", "-Oz", "-fno-builtin",
        "-ffreestanding", "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
        "-fno-jump-tables", "-Wall", "-Wextra", "-Werror", "-c", source, "-o", folder / "two.o")
    values = "".join(f"{name} = {value:#x};\n" for name, value in names.items())
    api = "twice second model tidy grid equip mixed".split()
    (folder / "two.ld").write_text(f"""{values}SECTIONS {{
  . = {screen:#x}; .screen : {{ {' '.join(f'LONG({name})' for name in api)} *(.screen .screen.data) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); }}
  . = {at:#x}; .battle : {{ *(.battle) . = ALIGN(4); }}
  . = {start:#x}; .resident : {{ *(.resident .resident.data) . = ALIGN(4); }}
  /DISCARD/ : {{ *(.ARM.*) *(.comment) *(.note*) *(.eh_frame*) }}
}}
""", encoding="utf-8")
    run("ld.lld", "-T", folder / "two.ld", folder / "two.o", "-o", folder / "two.elf")
    parts = []
    for name in ("resident", "battle", "screen"):
        run("objcopy", "-O", "binary", f"--only-section=.{name}", folder / "two.elf", folder / f"{name}.bin")
        parts.append((folder / f"{name}.bin").read_bytes())
    return *parts, dict(zip(api, struct.unpack_from(f"<{len(api)}I", parts[2])))


def apply(source, zig, work, mod, rebalanced, other, start, at):
    """`other` has the addresses of rebalance.py's functions. Its code ends at `start` and its small steps at `at`."""
    asm, rom = mod.asm, mod.ndspy.rom.NintendoDSRom.fromFile(str(source))
    arm9, ovs = bytearray(rom.arm9), rom.loadArm9Overlays()
    fight, screen, action = (bytearray(ovs[number].data) for number in (0, SCREEN, 24))
    field = bytearray(ovs[17].data)
    resident, main = LOADER - _section(arm9, LOADER), 0x02000000
    screen += bytes(-len(screen) % 4)
    names = {"rebalanced": rebalanced, "refresh": other["refresh"] | 1, "damage": other["damage"] | 1, "models": MODELS}
    code, small, more, to = _build(zig, work, mod.NATIVE / "two_weapons152.c", names, start, at,
                                    ovs[SCREEN].ramAddress + len(screen))
    to = {name: address & ~1 for name, address in to.items()}
    screen += more

    steps = {}
    kind = f"cmp r2,#1; bxne lr; cmp r1,#{NO_SHIELD}; movlo r2,#0; bx lr"
    for name, text in {
        # Bag: weapons always go to the weapons' list, also when they come from the shield's place
        "add": "mov r2,r4; " + kind.replace("movlo r2,#0", "movlo r2,#0; movlo r4,#0"),
        "remove": "mov r2,r6; " + kind.replace("movlo r2,#0", "movlo r2,#0; movlo r6,#0"),
        "count": "mvn r3,#0; " + kind,
        "find": "push {r3,lr}; bl COUNT; mvn r12,#0; pop {r3,pc}",
        # Attack without the second weapon's
        "attack": "ldr r2,[r2,#8]; cmp r1,#9; ldrbeq r12,[r3,#8]; tsteq r12,#15; biceq r2,r2,#0xff; biceq r2,r2,#0x300; cmp lr,#0; bx lr",
        "preview": "ldr r1,[r1,#8]; cmp r0,#9; ldrbeq r12,[r2,#8]; tsteq r12,#15; biceq r1,r1,#0xff; biceq r1,r1,#0x300; cmp lr,#0; bx lr",
        "second": f"push {{r7,lr}}; blx {to['second']}; pop {{r7,pc}}",
        "model": f"cmp r9,#9; bne 0x02032698; ldr r1,[sp,#0x14]; push {{r3,lr}}; blx {to['model']}; pop {{r3,pc}}",
    }.items():
        steps[name] = at + len(small)
        small += asm(text.replace("COUNT", str(steps.get("count"))), steps[name])

    own = {}
    for name, text in {
        "grid": f"push {{r0,lr}}; blx {to['grid']}; cmp r0,#0; pop {{r0,lr}}; bxne lr; b OLD",
        "place": "add r0,r9,#0x3d00; ldrb r0,[r0,#0xbc]; cmp r0,#1; cmpeq r7,#7; moveq r7,#8; mov r0,r5; bx lr",
        "equip": f"push {{r3,lr}}; mov r3,r9; blx {to['equip']}; pop {{r3,pc}}",
        "off": "cmp r7,#8; moveq r1,#1; b 0x02083748",
        "back": f"ldr r12,[pc,#28]; ldrb r12,[r12]; cmp r12,#0; beq 0x0207cb48; mov r1,r3; mov r2,#1; mov r3,#1; b 0x0207c388; nop; .word {to['mixed']}",
        # Someone else on the Shield tab: they may have another kind of weapon
        "switch": "push {r4,lr}; mov r4,r0; bl 0x02155544; add r0,r4,#0x3d00; ldrb r1,[r0,#0xbc]; cmp r1,#1; popne {r4,pc}; "
                  "ldr r1,[r0,#0xcc]; orr r1,r1,#0x300; str r1,[r0,#0xcc]; mov r0,r4; bl 0x021555c0; pop {r4,pc}",
    }.items():
        own[name] = ovs[SCREEN].ramAddress + len(screen)
        if name == "grid":
            place = 0x021555C0 - ovs[SCREEN].ramAddress
            word = struct.unpack_from("<I", screen, place)[0]
            assert word >> 24 == 0xEA
            text = text.replace("OLD", str(0x021555C0 + 8 + ((word & 0xFFFFFF ^ 0x800000) - 0x800000) * 4))
        screen += asm(text, own[name])

    # Which place an item is compared with. The Equip screen's code is only there while that screen is open.
    steps["compare"] = at + len(small)
    hook = struct.unpack("<I", asm(f"b {own['grid']}", 0x021555C0))[0]
    small += asm("ldr r0,[pc,#36]; ldr r0,[r0]; ldr r2,[pc,#32]; cmp r0,r2; ldreq r0,[pc,#28]; ldrbeq r0,[r0]; cmpeq r0,#1; "
                 f"streq r1,[sp,#0xe0]; strne r1,[sp,#0xdc]; bx lr; nop; .word 0x021555C0; .word {hook:#x}; .word {to['mixed']:#x}",
                 steps["compare"])
    assert start + len(code) <= CODE_END and at + len(small) <= STEPS_END, (start + len(code) - CODE_END, at + len(small) - STEPS_END)
    assert arm9[at - resident:at - resident + len(small)] == bytes(len(small))
    arm9[start - resident:start - resident + len(code)] = code
    arm9[at - resident:at - resident + len(small)] = small

    where = {"main": (arm9, main), "resident": (arm9, resident), "fight": (fight, ovs[0].ramAddress),
             "screen": (screen, ovs[SCREEN].ramAddress), "action": (action, ovs[24].ramAddress),
             "field": (field, ovs[17].ramAddress), "extra": (arm9, 0x023D6000 - _section(arm9, 0x023D6000))}

    def patch(part, place, old, new):
        old, new = (text if isinstance(text, bytes) else asm(text, place) for text in (old, new))
        assert len(old) == len(new), hex(place)
        mod._patch_buf142(*where[part], place, old, new, f"{part} two weapons")

    patch("main", 0x020850E0, "add r1,r0,#0x200; ldrsh r1,[r1,#0xac]", asm("ldr pc,[pc,#-4]", 0) + struct.pack("<I", to["twice"] | 1))
    patch("main", 0x0207C3A8, "mov r2,r4", f"bl {steps['add']}")
    patch("main", 0x0207C4B0, "mov r2,r6", f"bl {steps['remove']}")
    patch("main", 0x0207C7C0, "mvn r3,#0", f"bl {steps['count']}")
    patch("main", 0x0207CAC4, "mvn r12,#0", f"bl {steps['find']}")
    patch("main", 0x02084528, "ldrne r2,[r2,#8]", f"blne {steps['attack']}")
    patch("main", 0x0208491C, "ldrne r1,[r1,#8]", f"blne {steps['preview']}")
    patch("main", 0x02084088, "str r1,[sp,#0xdc]", f"bl {steps['compare']}")
    patch("resident", 0x027C6C84, f"blx {other['refresh']}", f"blx {to['tidy']}")
    patch("resident", 0x027C8264, f"blx {other['damage']}", f"bl {steps['second']}")
    patch("field", 0x021B3B88, "bl 0x02032698", f"bl {steps['model']}")
    patch("extra", 0x023DFDFC, struct.pack("<I", HEAP_END - 0x02401000), struct.pack("<I", MODELS - 0x02401000))
    # Blocking needs a real shield
    patch("main", 0x02085BA8, "cmp r0,#0", f"cmp r0,#{NO_SHIELD}")
    patch("fight", 0x021561A4, "cmp r1,#0", f"cmp r1,#{NO_SHIELD}")
    patch("fight", 0x02156F54, "cmp r0,#0", f"cmp r0,#{NO_SHIELD}")
    patch("action", 0x021EC5F8, "cmp r0,#0", f"cmp r0,#{NO_SHIELD}")

    patch("screen", 0x021555C0, bytes(screen[0x021555C0 - ovs[SCREEN].ramAddress:][:4]), f"b {own['grid']}")
    patch("screen", 0x021551DC, "bl 0x02155544", f"bl {own['switch']}")
    patch("screen", 0x02157FFC, "mov r0,r5", f"bl {own['place']}")
    patch("screen", 0x021580BC, "bl 0x0208359c", f"bl {own['equip']}")
    patch("screen", 0x02157CA4, "bl 0x02083748", f"bl {own['off']}")
    patch("screen", 0x021582A8, "bl 0x0207cb48", f"bl {own['back']}")

    ovs[SCREEN].ramSize = len(screen)
    for number, data in ((0, fight), (SCREEN, screen), (17, field), (24, action)):
        ovs[number].data = bytes(data)
        rom.files[ovs[number].fileID] = ovs[number].save(compress=ovs[number].compressed)
    rom.arm9OverlayTable = mod.ndspy.code.saveOverlayTable(ovs)
    rom.arm9 = bytes(arm9)
    rom.saveToFile(str(source))
    return len(code), CODE_END - start, len(small), len(more), to
