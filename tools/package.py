"""Create a portable, allowlisted ZIP. Adapted from DesktopWidget/tools/make_zip.py (MIT)."""
import hashlib
import re
import struct
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
FILES = (
    "LICENSE",
    "README.md",
    "THIRD_PARTY.md",
    "docs/card.png",
    "licenses/desktop-widget-MIT.txt",
    "licenses/holiday-cn-MIT.txt",
    "licenses/json11-MIT.txt",
)


def verify_exe(data):
    """Check the PE32+ header, resources and imported libraries without executing it."""
    def u16(offset):
        return struct.unpack_from("<H", data, offset)[0]

    def u32(offset):
        return struct.unpack_from("<I", data, offset)[0]

    pe = u32(0x3C)
    opt = pe + 24
    if (data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\x00\x00" or u16(pe + 4) != 0x8664
            or u16(opt) != 0x20B or u16(opt + 68) != 2):
        raise ValueError("Expected a Windows x64 GUI executable")
    if "盼头设置".encode("utf-16le") not in data:
        raise ValueError("Chinese dialog resource missing or incorrectly encoded")
    sections = opt + u16(pe + 20)

    def offset(rva):
        for section in range(sections, sections + 40 * u16(pe + 6), 40):
            delta = rva - u32(section + 12)
            if 0 <= delta < u32(section + 16):
                return delta + u32(section + 20)
        raise ValueError("Invalid PE section")

    descriptor = offset(u32(opt + 120))
    imports = set()
    while u32(descriptor + 12):
        name = offset(u32(descriptor + 12))
        imports.add(data[name:data.index(b"\x00", name)].decode("ascii").lower())
        descriptor += 20
    allowed = {"user32.dll", "gdi32.dll", "gdiplus.dll", "shell32.dll", "advapi32.dll",
               "ole32.dll", "comctl32.dll", "comdlg32.dll", "shcore.dll", "kernel32.dll",
               # The Windows SDK links GetDpiForMonitor via this API set.
               "api-ms-win-shcore-scaling-l1-1-1.dll", "msvcrt.dll", "ucrtbase.dll"}
    unexpected = [dll for dll in imports - allowed if not dll.startswith("api-ms-win-crt-")]
    if not imports or unexpected:
        raise ValueError(f"Review DLL dependencies: {unexpected}")
    print("System imports:", ", ".join(sorted(imports)))


def main(exe):
    data = exe.read_bytes()
    verify_exe(data)
    config = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"project\(Pantou VERSION ([0-9]+\.[0-9]+\.[0-9]+) ", config)
    if not match:
        raise ValueError("Missing Pantou version")
    DIST.mkdir(exist_ok=True)
    out = DIST / f"Pantou-{match.group(1)}-windows-x64.zip"
    entries = {"Pantou.exe": data}
    entries.update({file: (ROOT / file).read_bytes() for file in FILES})
    entries["使用说明.txt"] = (ROOT / "docs/使用说明.txt").read_text(
        encoding="utf-8").replace("\n", "\r\n").encode("utf-8-sig")
    with zipfile.ZipFile(out, "w") as archive:
        for name, content in entries.items():
            info = zipfile.ZipInfo("Pantou/" + name)
            info.create_system = 0
            info.external_attr = 0x20
            archive.writestr(info, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(out) as archive:
        if archive.testzip() or archive.read("Pantou/Pantou.exe") != data:
            raise ValueError("ZIP integrity check failed")
    digest = hashlib.sha256(out.read_bytes()).hexdigest()
    checksum = out.with_suffix(".zip.sha256")
    checksum.write_bytes(f"{digest}  {out.name}\n".encode())
    print(f"{out.name}  {out.stat().st_size} bytes  SHA-256 {digest}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python tools/package.py PATH_TO_PANTOU_EXE")
    main(Path(sys.argv[1]))
