#!/usr/bin/env python3
"""Validate mirrored protocol command IDs without importing target-platform code."""

from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
CPP_PROTOCOL = ROOT / "lib" / "protocol" / "uartProtocol.hpp"
PYTHON_IDS = ROOT / "scripts" / "rpi" / "home" / "antho" / "command_ids.py"
KOTLIN_PROTOCOL = (
    ROOT
    / "android"
    / "TinyRemote"
    / "app"
    / "src"
    / "main"
    / "kotlin"
    / "com"
    / "tinycb"
    / "remote"
    / "ble"
    / "BleProtocol.kt"
)
KOTLIN_BUTTONS = KOTLIN_PROTOCOL.parents[1] / "data" / "ButtonCatalog.kt"

CPP_ENUM_RE = re.compile(r"^\s*(CMD_[A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+)")
PYTHON_ASSIGNMENT_RE = re.compile(r"^(CMD_[A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+)")
KOTLIN_ASSIGNMENT_RE = re.compile(
    r"^\s*const val\s+(CMD_[A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+)"
)


def parse_assignments(path: Path, pattern: re.Pattern[str]) -> dict[str, int]:
    values: dict[str, int] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        match = pattern.match(line)
        if match:
            name, literal = match.groups()
            numeric = int(literal, 16)
            if name in values:
                raise ValueError(f"{path}: duplicate definition of {name}")
            values[name] = numeric
    return values


def compare_subset(label: str, canonical: dict[str, int], mirror: dict[str, int]) -> list[str]:
    errors = []
    for name, value in mirror.items():
        if name not in canonical:
            errors.append(f"{label}: {name} does not exist in the C++ CommandId enum")
        elif canonical[name] != value:
            errors.append(
                f"{label}: {name} is 0x{value:04X}, C++ defines 0x{canonical[name]:04X}"
            )
    return errors


def main() -> int:
    cpp_ids = parse_assignments(CPP_PROTOCOL, CPP_ENUM_RE)
    python_ids = parse_assignments(PYTHON_IDS, PYTHON_ASSIGNMENT_RE)
    kotlin_protocol_ids = parse_assignments(KOTLIN_PROTOCOL, KOTLIN_ASSIGNMENT_RE)
    kotlin_button_ids = parse_assignments(KOTLIN_BUTTONS, KOTLIN_ASSIGNMENT_RE)

    errors = compare_subset("Python", cpp_ids, python_ids)
    errors.extend(compare_subset("Kotlin BLE protocol", cpp_ids, kotlin_protocol_ids))

    button_name_to_cpp = {
        "CMD_PREV": "CMD_PREVIOUS_TRACK",
        "CMD_NEXT": "CMD_NEXT_TRACK",
        "CMD_PLAY": "CMD_PLAY_PAUSE",
        "CMD_REPEAT": "CMD_TOGGLE_REPEAT",
        "CMD_SHUFFLE": "CMD_TOGGLE_RANDOM",
        "CMD_BRIGHT_DOWN": "CMD_SET_BRIGHTNESS_DOWN",
        "CMD_BRIGHT_UP": "CMD_SET_BRIGHTNESS_UP",
        "CMD_DISPLAY_OFF": "CMD_TOGGLE_DISPLAY",
        "CMD_VIEW_MENU": "CMD_NEXT_MENU_ITEM",
    }
    for android_name, value in kotlin_button_ids.items():
        if android_name == "CMD_LIBRARY":
            continue
        cpp_name = button_name_to_cpp.get(android_name)
        if cpp_name is None:
            errors.append(f"Kotlin button catalog: no canonical mapping for {android_name}")
        elif cpp_name not in cpp_ids:
            errors.append(f"Kotlin button catalog: mapped C++ command {cpp_name} is missing")
        elif value != cpp_ids[cpp_name]:
            errors.append(
                f"Kotlin button catalog: {android_name} is 0x{value:04X}, "
                f"{cpp_name} is 0x{cpp_ids[cpp_name]:04X}"
            )

    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1

    print(
        f"Validated {len(cpp_ids)} C++ command IDs, "
        f"{len(python_ids)} Python mirrors, and "
        f"{len(kotlin_protocol_ids) + len(button_name_to_cpp)} Android command uses."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
