#!/usr/bin/env python3
import argparse
import difflib
import gzip
import json
import re
import shutil
import struct
import subprocess
import sys
import urllib.request
import uuid
from pathlib import Path

import capstone
import pefile

SYMBOL_SERVER = "https://msdl.microsoft.com/download/symbols"
BUILD_INDEX = "https://raw.githubusercontent.com/m417z/winbindex/gh-pages/data/by_filename_compressed/taskbar.dll.json.gz"
AMD64 = 0x8664
INTERFACE_OFFSET = 0x10
EVENT_SIZE = 0x18
TASK_LIST_MODEL = 0x230
BOTTOM_ONLY_FEATURES = [61970341, 61966208]
TASK_LIST_RELEASED = {
    0x200, 0x218, 0x220, 0x230, 0x238, 0x240, 0x260, 0x268, 0x270, 0x278, 0x280, 0x290, 0x2A8, 0x2B0, 0x2C0,
}

TRAY_VTABLE = "const TrayUI::`vftable'{for `ITrayComponentHost'}"
SITE_VTABLES = [
    "const CTaskBand::`vftable'{for `ITaskListWndSite'}",
    "const CSecondaryTaskBand::`vftable'{for `ITaskListWndSite'}",
]

RELIED_ON = [
    r"TrayUI::GetMinSize\(",
    r"TrayUI::UpdateSecondaryTaskbarSize\(",
    r"TrayUI::_GetSaveStateAndInitRects\(",
    r"CSecondaryTray::_LoadSettings\(",
    r"(?<!Secondary)CTaskBand::GetTaskbarHost\(",
    r"CSecondaryTaskBand::GetTaskbarHost\(",
    r"TaskbarHost::TaskbarHost\(",
    r"TaskbarHost::FrameDepth\(",
    r"TaskbarHost::FrameHeight\(",
    r"TaskbarHost::UpdatePosition\(",
    r"TaskbarHost::TryLoadTaskbarFrameFromXamlExtension\(",
    r"CTaskListWnd::CTaskListWnd\(",
    r"implementation::TaskbarModel::TaskbarModel\(",
    r"implementation::TaskbarSettings::TaskbarSettings\(",
    r"implementation::TaskbarSettings::Location\(void\)",
    r"implementation::TaskbarSettings::Alignment\(void\)",
    r"implementation::TaskbarSettings::SearchMode\(void\)",
    r"implementation::TaskbarSettings::ShowTaskView\(void\)",
    r"implementation::TaskbarSettings::ShowDashboard\(void\)",
    r"implementation::TaskbarSettings::DisplayMode\(",
    r"implementation::TaskbarSettings::Location\(enum",
    r"CSecondaryTaskBand::_LoadSettings\(",
    r"CSecondaryTaskBand::_RefreshSettings\(",
    r"CSecondaryTaskBand::v_WndProc\(",
    r"GetTaskbarGlomLevelFlags\(",
    r"TrayUI::GetAutoHideFlags\(",
    r"CSecondaryTray::CheckSize\(",
    r"TrayUI::_Hide\(",
    r"implementation::TaskbarSettings::DisplayMode\(",
]


def llvm(tool, *args, text=None, check=True):
    if not shutil.which(tool):
        sys.exit(f"{tool} was not found. Install LLVM and put it on PATH.")
    return subprocess.run([tool, *args], input=text, capture_output=True, text=True, check=check).stdout


class Build:
    def __init__(self, folder):
        folder = Path(folder)
        self.pe = pefile.PE(str(folder / "taskbar.dll"))
        self.image = self.pe.get_memory_mapped_image()
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        self.identity, _ = codeview(self.pe)
        info = self.pe.VS_FIXEDFILEINFO[0]
        parts = (info.FileVersionMS >> 16, info.FileVersionMS & 0xFFFF, info.FileVersionLS >> 16, info.FileVersionLS & 0xFFFF)
        self.version = ".".join(map(str, parts))
        self.symbols = self.read_symbols(folder / "taskbar.pdb")
        self.names = {}
        for name, address in sorted(self.symbols.items()):
            self.names.setdefault(address, name)
        self.ends = self.read_function_ends()
        self.imports = {
            entry.address - self.base: entry.name.decode()
            for library in self.pe.DIRECTORY_ENTRY_IMPORT
            for entry in library.imports
            if entry.name
        }

    def read_symbols(self, pdb):
        dump = llvm("llvm-pdbutil", "dump", "--publics", str(pdb))
        sections = [section.VirtualAddress for section in self.pe.sections]
        mangled = {}
        for name, section, offset in re.findall(r"`(.*)`\n\s+flags = [^,\n]+, addr = (\d+):(\d+)", dump):
            if 0 < int(section) <= len(sections):
                mangled[name] = sections[int(section) - 1] + int(offset)
        symbols = {name: address for name, address in mangled.items() if not name.startswith("?")}
        for block in llvm("llvm-undname", text="\n".join(mangled), check=False).split("\n\n"):
            lines = block.strip().split("\n")
            if len(lines) >= 2 and lines[0] in mangled:
                symbols[lines[1]] = mangled[lines[0]]
        return symbols

    def read_function_ends(self):
        table = self.pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
        ends = {}
        for at in range(table.VirtualAddress, table.VirtualAddress + table.Size, 12):
            begin, end, _ = struct.unpack_from("<III", self.image, at)
            if begin:
                ends[begin] = end
        return ends

    def symbol(self, name):
        if name not in self.symbols:
            raise KeyError(f"no symbol {name}")
        return self.symbols[name]

    def find(self, pattern):
        found = {}
        for name, address in sorted(self.symbols.items()):
            if re.search(pattern, name) and "lambda" not in name and address in self.ends:
                found.setdefault(address, name)
        return [address for address, _ in sorted(found.items(), key=lambda item: item[1])]

    def slot_of(self, vtable, function):
        for slot in range(0, 0x1000, 8):
            if struct.unpack_from("<Q", self.image, vtable + slot)[0] - self.base == function:
                return slot
        raise KeyError(f"{self.names.get(function)} is not in {self.names.get(vtable)}")

    def describe(self, address):
        if address in self.imports:
            return "import " + self.imports[address]
        if address in self.names:
            return re.sub(r"lambda_[0-9a-f]+", "lambda", self.names[address])
        return "?"

    def listing(self, start):
        decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        lines = []
        for i in decoder.disasm(self.image[start : self.ends[start]], start):
            operands = i.op_str
            if (i.mnemonic == "call" or i.mnemonic.startswith("j")) and operands.startswith("0x"):
                target = int(operands, 16)
                operands = f"+{target - start:#x}" if start <= target < self.ends[start] else self.describe(target)
            relative = re.search(r"\[rip ([+-]) (0x[0-9a-f]+|\d+)\]", operands)
            if relative:
                distance = int(relative[2], 0) * (1 if relative[1] == "+" else -1)
                operands = operands.replace(relative[0], f"[{self.describe(i.address + i.size + distance)}]")
            lines.append(f"{i.mnemonic} {operands}".strip())
        return lines

    def offsets(self, pattern, instruction):
        found = set()
        for function in self.find(pattern):
            matches = [match for line in self.listing(function) if (match := re.fullmatch(instruction, line))]
            if not matches:
                raise KeyError(f"expected instruction is missing from {self.describe(function)}")
            found.add(int(matches[0][1], 16))
        if len(found) != 1:
            raise KeyError(f"expected one offset from {pattern}, found {sorted(found)}")
        return found.pop()

    def model_settings_offset(self):
        found = set()
        for function in self.find(r"implementation::TaskbarModel::TaskbarModel\("):
            lines = self.listing(function)
            if f"lea rcx, [rbx + {INTERFACE_OFFSET:#x}]" not in lines:
                raise KeyError("TaskbarSettings is no longer handed out at the expected offset")
            for at, line in enumerate(lines):
                if line.startswith("call ") and "implementation::TaskbarSettings::TaskbarSettings(" in line:
                    for later in lines[at + 1 : at + 16]:
                        stored = re.fullmatch(r"mov qword ptr \[r\w+ \+ (0x[0-9a-f]+)\], rax", later)
                        if stored:
                            found.add(int(stored[1], 16))
                            break
        if len(found) != 1:
            raise KeyError(f"expected one settings member in TaskbarModel, found {sorted(found)}")
        return found.pop() - INTERFACE_OFFSET

    def task_list_model_offset(self):
        released = set()
        for function in self.find(r"CTaskListWnd::~CTaskListWnd\("):
            for line in self.listing(function):
                member = re.fullmatch(r"lea rcx, \[rbx \+ (0x2[0-9a-f]{2})\]", line)
                if member:
                    released.add(int(member[1], 16))
        if released != TASK_LIST_RELEASED:
            raise KeyError(f"CTaskListWnd releases other members than before: {sorted(map(hex, released))}")
        return TASK_LIST_MODEL

    def check_interface_offset(self):
        for function in self.find(r"produce<.*implementation::TaskbarSettings.*::add_Changed\("):
            adjusted = rf"lea r\w+, \[rcx - {INTERFACE_OFFSET:#x}\]"
            if not any(re.fullmatch(adjusted, line) for line in self.listing(function)):
                raise KeyError("the TaskbarSettings interface is no longer at the expected offset")

    def check_second_event(self, first):
        wanted = {f"lea rcx, [rbx + {first + INTERFACE_OFFSET + step:#x}]" for step in (0, EVENT_SIZE)}
        for function in self.find(r"implementation::TaskbarSettings::~TaskbarSettings\("):
            if not wanted.issubset(self.listing(function)):
                raise KeyError("TaskbarSettings no longer releases both events where they were expected")

    def check_registry_caller(self):
        lines = self.listing(self.find(r"CSecondaryTray::_LoadSettings\(")[0])
        read = next((at for at, line in enumerate(lines) if "import RegGetValueW" in line), None)
        writes = [line for line in lines[:read] if re.match(r"\w+ (rbx|ebx|bx|bl)\b", line) and not line.startswith(("push", "cmp", "test"))]
        if read is None or writes != ["mov rbx, rcx"]:
            raise KeyError("CSecondaryTray::_LoadSettings no longer holds the tray in rbx when it reads the position")

    def check_auto_hide_callers(self):
        load = self.listing(self.find(r"CSecondaryTray::_LoadSettings\(")[0])
        ask = next((at for at, line in enumerate(load) if re.fullmatch(r"mov rax, qword ptr \[rax \+ 0xb0\]", line)), None)
        if ask is None or [line for line in load[:ask] if re.match(r"\w+ rbx,", line)] != ["mov rbx, rcx"]:
            raise KeyError("CSecondaryTray::_LoadSettings no longer holds the tray in rbx when it asks about auto-hide")
        size = self.listing(self.find(r"CSecondaryTray::CheckSize\(")[0])
        inner = {int(m[1], 16) for line in size if (m := re.fullmatch(r"lea rdi, \[rbx - (0x[0-9a-f]+)\]", line))}
        flags = {int(m[1], 16) for line, then in zip(size, size[1:]) if then == "and esi, 1" and (m := re.fullmatch(r"mov esi, dword ptr \[rbx \+ (0x[0-9a-f]+)\]", line))}
        if "mov rbx, rcx" not in size or len(inner) != 1 or len(flags) != 1 or "mov rax, qword ptr [rax + 0xb0]" not in size:
            raise KeyError("CSecondaryTray::CheckSize no longer reads auto-hide as expected")
        shown = self.listing(self.find(r"implementation::TaskbarSettings::DisplayMode\(")[0])
        hosted = any(re.fullmatch(r"mov rcx, qword ptr \[rdi \+ 0x8[0-9a-f]\]", line) for line in shown)
        if not hosted or not {"mov rdi, rcx", "mov rax, qword ptr [rax + 0xb0]"}.issubset(shown):
            raise KeyError("TaskbarSettings::DisplayMode no longer asks about auto-hide as expected")
        inner, flags = inner.pop(), flags.pop()
        return inner, inner + flags

    def layout(self):
        tray = self.symbol(TRAY_VTABLE)
        get_min_size = self.symbol("public: virtual void __cdecl TrayUI::GetMinSize(struct HMONITOR__*, struct tagSIZE *)")
        update_size = self.symbol("public: virtual void __cdecl TrayUI::UpdateSecondaryTaskbarSize(int, struct HMONITOR__*)")
        sites = [self.symbol(name) for name in SITE_VTABLES]
        host_slots = set()
        for site, owner in zip(sites, ["CTaskBand", "CSecondaryTaskBand"]):
            getter = self.find(rf"(^|[ ]){owner}::GetTaskbarHost\(")
            host_slots.add(self.slot_of(site, getter[0]))
        if len(host_slots) != 1:
            raise KeyError("GetTaskbarHost is in a different slot in the two bands")
        self.check_registry_caller()
        secondary_interface, secondary_flags = self.check_auto_hide_callers()
        secondary = self.symbol("const CSecondaryTray::`vftable'{for `ISecondaryTray'}")
        check_size = self.symbol("public: virtual void __cdecl CSecondaryTray::CheckSize(int)")
        flags_thunk = self.symbol("[thunk]: public: virtual unsigned int __cdecl TrayUI::GetAutoHideFlags`adjustor{8}'(void)")
        if self.slot_of(tray, flags_thunk) != 0xB0:
            raise KeyError("TrayUI::GetAutoHideFlags is no longer in the slot the secondary tray asks")
        self.check_interface_offset()
        first_event = self.offsets(r"produce<.*implementation::TaskbarSettings.*::add_Changed\(", r"lea rcx, \[(?:rbx|r9) \+ (0x[0-9a-f]+)\]")
        self.check_second_event(first_event)
        return {
            "trayUiVtable": tray,
            "getMinSizeSlot": self.slot_of(tray, get_min_size),
            "updateSecondarySizeSlot": self.slot_of(tray, update_size),
            "getMinSize": get_min_size,
            "updateSecondarySize": update_size,
            "sharedThickness": self.offsets(r"TrayUI::GetMinSize\(struct HMONITOR", r"mov e\w\w, dword ptr \[rcx \+ (0x3[0-9a-f]{2})\]"),
            "siteVtables": sites,
            "getTaskbarHostSlot": host_slots.pop(),
            "hostFrame": self.offsets(r"TaskbarHost::FrameDepth\(", r"lea rbx, \[rcx \+ (0x[0-9a-f]+)\]"),
            "taskListModel": self.task_list_model_offset(),
            "modelSettings": self.model_settings_offset(),
            "settingsLocationItem": self.offsets(
                r"implementation::TaskbarSettings::Location\(void\)", r"lea rcx, \[rbx \+ (0x1[0-9a-f]{2})\]"
            )
            - INTERFACE_OFFSET,
            "settingsAlignmentItem": self.offsets(
                r"implementation::TaskbarSettings::Alignment\(void\)", r"add rcx, (0x[0-9a-f]+)"
            )
            - INTERFACE_OFFSET,
            "settingsSearchItem": self.offsets(
                r"implementation::TaskbarSettings::SearchMode\(void\)", r"(?:add rcx,|lea rbx, \[rcx \+) (0x[0-9a-f]+)\]?"
            )
            - INTERFACE_OFFSET,
            "settingsTaskViewItem": self.offsets(
                r"implementation::TaskbarSettings::ShowTaskView\(void\)", r"add rcx, (0x[0-9a-f]+)"
            )
            - INTERFACE_OFFSET,
            "settingsWidgetsItem": self.offsets(
                r"implementation::TaskbarSettings::ShowDashboard\(void\)", r"add rcx, (0x[0-9a-f]+)"
            )
            - INTERFACE_OFFSET,
            "settingsChangedEvents": [first_event, first_event + EVENT_SIZE],
            "taskBandFlags": self.offsets(r"CSecondaryTaskBand::_LoadSettings\(", r"lea rbx, \[rcx \+ (0x[0-9a-f]+)\]"),
            "bottomOnlyFeatureStates": [self.symbol(f"Feature_{feature}__private_cppFeatureState") for feature in BOTTOM_ONLY_FEATURES],
            "getAutoHideFlagsSlot": self.slot_of(tray, flags_thunk),
            "getAutoHideFlags": flags_thunk,
            "secondaryTrayVtable": secondary,
            "checkSizeSlot": self.slot_of(secondary, check_size),
            "secondaryInterface": secondary_interface,
            "secondaryAutoHideFlags": secondary_flags,
        }


def codeview(pe):
    for entry in getattr(pe, "DIRECTORY_ENTRY_DEBUG", []):
        data = pe.get_data(entry.struct.AddressOfRawData, entry.struct.SizeOfData)
        if data[:4] == b"RSDS":
            guid = uuid.UUID(bytes_le=data[4:20])
            age = struct.unpack_from("<I", data, 20)[0]
            name = data[24:].split(b"\0")[0].decode().replace("\\", "/").split("/")[-1]
            return f"{guid.hex.upper()}{age:X}", name
    sys.exit("The file has no debug signature.")


def download(url, path):
    with urllib.request.urlopen(url) as response:
        path.write_bytes(response.read())


def fetch(args):
    with urllib.request.urlopen(BUILD_INDEX) as response:
        index = json.loads(gzip.decompress(response.read()))
    matches = [
        entry["fileInfo"]
        for entry in index.values()
        if entry.get("fileInfo", {}).get("machineType") == AMD64
        and entry["fileInfo"].get("version", "").split(" ")[0] == args.version
    ]
    if len(matches) != 1:
        sys.exit(f"Found {len(matches)} x64 builds with version {args.version}.")
    folder = Path(args.folder)
    folder.mkdir(parents=True, exist_ok=True)
    dll = folder / "taskbar.dll"
    download(f"{SYMBOL_SERVER}/taskbar.dll/{matches[0]['timestamp']:08X}{matches[0]['virtualSize']:x}/taskbar.dll", dll)
    identity, name = codeview(pefile.PE(str(dll)))
    download(f"{SYMBOL_SERVER}/{name}/{identity}/{name}", folder / "taskbar.pdb")
    print(identity)


def entry(build):
    lines = ["    {", f'        .identity = "{build.identity}",', f'        .version = "{build.version}",']
    lines.append("        .tested = false,")
    for key, value in build.layout().items():
        shown = "{" + ", ".join(f"0x{v:X}" for v in value) + "}" if isinstance(value, list) else f"0x{value:X}"
        lines.append(f"        .{key} = {shown},")
    return "\n".join([*lines, "    },"])


def layout(args):
    print(entry(Build(args.build)))


def compare(args):
    reference, candidate = Build(args.reference), Build(args.candidate)
    changed = 0
    for pattern in RELIED_ON:
        before, after = reference.find(pattern), candidate.find(pattern)
        if len(before) != len(after) or not before:
            changed += 1
            print(f"\nREVIEW {pattern}: {len(before)} function(s) in the reference, {len(after)} here")
            continue
        for old, new in zip(before, after):
            difference = list(
                difflib.unified_diff(reference.listing(old), candidate.listing(new), "reference", "candidate", n=3, lineterm="")
            )
            if difference:
                changed += 1
                print(f"\nREVIEW {candidate.describe(new)}")
                print("\n".join(difference[: args.lines]))
    print(f"\n{changed} function(s) differ from the reference.")


def main():
    parser = argparse.ArgumentParser(description="Fetch a Taskbar.dll build and compare it with a tested one.")
    commands = parser.add_subparsers(required=True)
    get = commands.add_parser("fetch", help="download a build and its public symbols")
    get.add_argument("version", help="file version, for example 10.0.26100.9974")
    get.add_argument("folder")
    get.set_defaults(run=fetch)
    show = commands.add_parser("layout", help="print the table entry for a build")
    show.add_argument("build")
    show.set_defaults(run=layout)
    check = commands.add_parser("compare", help="show how the code Sashbar relies on differs from a tested build")
    check.add_argument("reference")
    check.add_argument("candidate")
    check.add_argument("--lines", type=int, default=60, help="most diff lines to print per function")
    check.set_defaults(run=compare)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
