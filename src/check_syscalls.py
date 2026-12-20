"""Check the linked module against both syscall masks in its compiled NPDM."""
import re
import struct
import subprocess
import sys
from pathlib import Path


def syscall_mask(npdm, section, header):
    offset, size = struct.unpack_from("<II", npdm, section + header + 0x30)
    allowed = set()
    for (descriptor,) in struct.iter_unpack("<I", npdm[section + offset:section + offset + size]):
        # A syscall descriptor holds 24 permission bits and a three-bit group index.
        if descriptor & 0x1F == 0xF:
            base = (descriptor >> 29) * 24
            allowed.update(base + i for i in range(24) if descriptor & (1 << (5 + i)))
    return allowed


def main(objdump, elf, metadata):
    assembly = subprocess.check_output([objdump, "-d", elf], text=True)
    used = {int(n, 16) for n in re.findall(r"\bsvc\s+#0x([0-9a-f]+)\b", assembly)}
    if not used:
        sys.exit("No SVC instructions found in SwitchWake")
    npdm = Path(metadata).read_bytes()
    aci, _, acid, _ = struct.unpack_from("<4I", npdm, 0x70)
    if npdm[aci:aci + 4] != b"ACI0" or npdm[acid + 0x200:acid + 0x204] != b"ACID":
        sys.exit("Invalid NPDM capability headers")
    missing = used - (syscall_mask(npdm, aci, 0) & syscall_mask(npdm, acid, 0x200))
    if missing:
        sys.exit("SwitchWake NPDM is missing SVC " + ", ".join(hex(n) for n in sorted(missing)))
    print(f"Verified all {len(used)} linked SVCs against both NPDM masks")


if __name__ == "__main__":
    main(*sys.argv[1:])
