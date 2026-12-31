"""Restore smartWatch's local Keil 5 ST-Link defaults. No probe or IDE access."""
from pathlib import Path
from xml.etree import ElementTree as ET
import re
from tempfile import NamedTemporaryFile

BASE = Path(__file__).resolve().parents[1] / "MDK-ARM"
DLL = r"STLink\ST-LINKIII-KEIL_SWO.dll"
KEY = "ST-LINKIII-KEIL_SWO"
# Values written by uVision 5.41 for ST-Link on this ARMv8-M target.
# Utilities uses the selected debug driver. Its fallback ID differs from nTsel.
FLASH_DRIVER_ID = "4098"
# For a new entry, use SWD, sector erase, program, verify and reset/run.
# Existing probe selections and flash options are left intact.
SWD = (r"-U-O142 -O2254 -S0 -C0 -TO18 -TC10000000 -TP21 -TDS8007 -TDT0 "
       r"-TDC1F -TIEFFFFFFFF -TIP8 -FO15 -FD20000000 -FC1000 -FN1 "
       r"-FF0STM32U5xx_2M_0800.FLM -FS08000000 -FL0200000 "
       r"-FP0($$Device:STM32U575RITx$CMSIS\Flash\STM32U5xx_2M_0800.FLM)")

def change(text, field, value):
    pat = rf"<{field}>[^<]*</{field}>"
    if len(re.findall(pat, text)) != 1:
        raise ValueError(f"Expected one {field} for smartWatch")
    return re.sub(pat, lambda _: f"<{field}>{value}</{field}>", text)

def restore():
    project = BASE / "smartWatch.uvprojx"
    options = BASE / "smartWatch.uvoptx"
    original = {p:p.read_bytes() for p in (project, options)}
    proj, opts = (v.decode("utf8") for v in original.values())
    for xml in (proj, opts):
        if [x.findtext("TargetName") for x in ET.fromstring(xml).iter("Target")] != ["smartWatch"]:
            raise ValueError("Unexpected Keil target list")
    for key, value in (("UseTargetDll","1"), ("UseExternalTool","0"), ("bUseTDR","1"),
                       ("DriverSelection",FLASH_DRIVER_ID), ("Flash2",DLL)):
        proj = change(proj, key, value)
    for key, value in (("uSim","0"), ("uTrg","1"), ("nTsel","6"), ("pMon",DLL)):
        opts = change(opts, key, value)
    reg = ET.fromstring(opts).find(".//TargetDriverDllRegistry")
    if reg is None:
        raise ValueError("Missing Keil driver registry")
    # Do not reset existing custom port speed, trace or probe selections.
    if not any(x.findtext("Key") == KEY for x in reg):
        # Driver entries each use number 0, with Key identifying the driver.
        number = 0
        nl = "\r\n" if "\r\n" in opts else "\n"
        entry = nl.join(["        <SetRegEntry>",f"          <Number>{number}</Number>",
                         f"          <Key>{KEY}</Key>",f"          <Name>{SWD}</Name>",
                         "        </SetRegEntry>", ""])
        at = opts.index("</TargetDriverDllRegistry>")
        at = opts.rfind("\n",0,at)+1
        opts = opts[:at]+entry+opts[at:]
    for path, xml in ((project,proj),(options,opts)):
        ET.fromstring(xml)
        data = xml.encode("utf8")
        if data == original[path]:
            continue
        if path.read_bytes() != original[path]:
            raise RuntimeError(f"File changed during configuration: {path}")
        with NamedTemporaryFile(dir=BASE,delete=False) as tmp:
            tmp.write(data)
        Path(tmp.name).replace(path)
        print("Updated",path.name)
    for path, xml in ((project,proj),(options,opts)):
        if path.read_bytes()!=xml.encode("utf8"):
            raise RuntimeError(f"Keil configuration changed: {path}")
    print("smartWatch ST-Link Debugger / Use Debug Driver verified on disk")

if __name__ == "__main__":
    restore()
