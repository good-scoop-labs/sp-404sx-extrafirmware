# Registered add-ons

One `NAME.json` per add-on, as `sdk/addon_pack.py` writes it: its name, version and the addresses of the unit it uses.
Every firmware build reads them and stops if one of the firmware's areas or patch sites hits one of those addresses
(`src/tools/addonmap.py`). See docs/ADDONS.md, "Compatibility". Registered: `NORM` (docs/NORM.md).
