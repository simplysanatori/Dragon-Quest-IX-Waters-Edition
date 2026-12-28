"""Build 153: the Rebalanced difficulty, see native/rebalance153.c for what it does. This puts that code
in the place of an old text function that a later build replaced, and connects it to the game."""
import os
import struct
import subprocess

from modifiers import LOADER, SCALING, _section

CODE, CODE_END = 0x027B9D18, 0x027BA3EC
STEPS, STEPS_END = 0x027B1AF4, 0x027B1EE4   # In the place of an old damage function, which Build 141 replaced
RATES = 0x023D2028                          # How much stronger enemies get, from Build 85
LEVELS, GROWTH = 0x023D1000, 0x023D3000     # Two more parts of the ARM9 file with their own address
API = "rates turns protection spell_list refresh targets damage".split()


def _build(zig, work, source, rebalanced):
    folder = work / "b153"
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(work / "zig-global"))
    env.setdefault("ZIG_LOCAL_CACHE_DIR", str(work / "zig-local"))

    def run(*args):
        subprocess.run([str(zig), *map(str, args)], check=True, env=env)

    run("cc", "-target", "thumb-freestanding-eabi", "-mcpu=arm946e_s", "-mthumb", "-Oz", "-fno-builtin",
        "-ffreestanding", "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
        "-fno-jump-tables", "-Wall", "-Wextra", "-Werror", "-c", source, "-o", folder / "rebalance.o")
    (folder / "rebalance.ld").write_text(f"""is_rebalanced = {rebalanced:#x};
SECTIONS {{
  . = {CODE:#x}; .text : {{ KEEP(*(.start)) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) . = ALIGN(4); }}
  /DISCARD/ : {{ *(.ARM.*) *(.comment) *(.note*) *(.eh_frame*) }}
}}
""", encoding="utf-8")
    run("ld.lld", "-T", folder / "rebalance.ld", folder / "rebalance.o", "-o", folder / "rebalance.elf")
    run("objcopy", "-O", "binary", "--only-section=.text", folder / "rebalance.elf", folder / "rebalance.bin")
    code = (folder / "rebalance.bin").read_bytes()
    # In the short form of instructions (Thumb)
    return code, {name: address - 1 for name, address in zip(API, struct.unpack_from(f"<{len(API)}I", code))}


def apply(source, zig, work, mod, rebalanced):
    asm, rom = mod.asm, mod.ndspy.rom.NintendoDSRom.fromFile(str(source))
    arm9, ovs = bytearray(rom.arm9), rom.loadArm9Overlays()
    fight, action = bytearray(ovs[0].data), bytearray(ovs[24].data)
    code, to = _build(zig, work, mod.NATIVE / "rebalance153.c", rebalanced)
    bases = {"resident": LOADER, "scaling": SCALING, "levels": LEVELS, "growth": GROWTH}
    parts = {name: (arm9, base - _section(arm9, base)) for name, base in bases.items()}
    parts["fight"], parts["action"] = (fight, ovs[0].ramAddress), (action, ovs[24].ramAddress)

    def patch(where, at, old, new):
        """Same number of instructions in and out, and the old ones have to be there."""
        old, new = (part if isinstance(part, bytes) else asm(part, at) for part in (old, new))
        assert len(old) == len(new), hex(at)
        mod._patch_buf142(*parts[where], at, old, new, f"{where} rebalance")

    assert len(code) <= CODE_END - CODE, len(code)
    at = CODE - parts["resident"][1]
    assert arm9[at:at + 4] == asm("push {r4-r11,lr}", CODE) and arm9[at - 4:at] == struct.pack("<I", 0x0205AC50)
    arm9[at:at + len(code)] = code

    # Small steps between the game's registers and the code
    small, steps = b"", {}
    for name, text in {
        "rates": f"push {{r0-r3,r12,lr}}; mov r0,r7; mov r2,r5; blx {to['rates']}; mov r7,r0; pop {{r0-r3,r12,pc}}",
        "spells": f"""cmp r5,#3; poplo {{r4-r6,pc}}; mov r4,r0; bl {rebalanced}
            cmp r0,#0; moveq r0,r4; movne r0,#0x3F800000; pop {{r4-r6,pc}}""",
        "turns": f"push {{r1-r3,r12,lr}}; mov r0,r4; mov r1,r5; blx {to['turns']}; pop {{r1-r3,r12,pc}}",
        "protection": f"push {{r1-r3,r12,lr}}; blx {to['protection']}; pop {{r1-r3,r12,pc}}",
        "learned": f"push {{r0-r3,r12,lr}}; blx {to['spell_list']}; mov r4,r0; pop {{r0-r3,r12,pc}}",
        "known": f"push {{r1-r3,r12,lr}}; blx {to['spell_list']}; pop {{r1-r3,r12,pc}}",
        "targets": f"push {{r1-r3,r12,lr}}; mov r1,r6; add r2,sp,#0x128; blx {to['targets']}; and fp,r0,#0xff; pop {{r1-r3,r12,pc}}",
    }.items():
        steps[name] = STEPS + len(small)
        small += asm(text, steps[name])
    assert len(small) <= STEPS_END - STEPS, len(small)
    at = STEPS - parts["resident"][1]
    assert arm9[at:at + 4] == asm("push {r4-r11,lr}", STEPS)
    arm9[at:at + len(small)] = small

    table = struct.pack("<I", RATES)
    assert arm9[0x027B6F50 - parts["resident"][1]:][:4] == table
    patch("resident", 0x027B6ED8, "ldr r7,[pc,#0x70]; add r7,r7,r1,lsl #1", f"ldr r7,[pc,#0x70]; bl {steps['rates']}")
    patch("resident", 0x027B6AA4, "pop {r4-r6,pc}", f"b {steps['spells']}")
    patch("fight", 0x0215F66C, "mov r0,r4", f"bl {steps['turns']}")
    patch("resident", 0x027B40F8, "mov r0,#92", f"bl {steps['protection']}")

    # Spells by level, and working out someone's stats again
    patch("levels", 0x023D1CD0, "ldr r4,[pc,#0x40]", f"bl {steps['learned']}")
    patch("growth", 0x023D38C0, "ldr r0,[pc,#0x34]", f"bl {steps['known']}")
    patch("resident", 0x027C6C84, "bl 0x027C1400", f"blx {to['refresh']}")

    # Members five and six get their list from the function for monsters, so this is behind both of them.
    patch("action", 0x021EB820, "and fp,r0,#0xff", f"bl {steps['targets']}")
    patch("resident", 0x027C8264, "bl 0x027C0A90", f"blx {to['damage']}")

    for number, data in ((0, fight), (24, action)):
        ovs[number].data = bytes(data)
        rom.files[ovs[number].fileID] = ovs[number].save(compress=ovs[number].compressed)
    rom.arm9OverlayTable = mod.ndspy.code.saveOverlayTable(ovs)
    rom.arm9 = bytes(arm9)
    rom.saveToFile(str(source))
    return to, CODE + len(code), STEPS + len(small)
