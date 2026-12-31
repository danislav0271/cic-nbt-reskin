# The files this build needs

All of them are in the repository. `RESOURCES.sha256` lists all 2057 files with their checksums:

```sh
sha256sum -c --quiet RESOURCES.sha256
```

| Where | What | Used by |
|---|---|---|
| `nbt_src/nbt/opt/hmi/data/ro/` | seven meshes with their shaders, the font `Frutiger.ttf` | the picture pack |
| `nbt_src/catalog/` | `catalog.json` and 1961 pictures by their number | the picture pack |
| `nbt_src/render/` | the controller in its positions, drawn from the meshes by `tools/nbt_render.py` | the picture pack |
| `dumps/stick_v14/res/` | `ResDB.bitmap`, `ResDB.text` | numbers and sizes of the pictures, texts of the menu |
| `dumps/stick_v14/libs/` | four libraries | the image of `toolchain`, which takes their names for linking |

Only for the lab (`tools/sh4vm`) and for another build of HmiMain (`tools/cic_port.py`), not for the build:

| Where | What |
|---|---|
| `dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain` | the HMI of B1107-501-1123S; from a copy of the flash's second image file system, only read: `python tools/ifs_extract.py IMAGE OUTDIR usr/Hmi/bin/HmiMain` |
| `dumps/stick_v14/res/`, `libs/` | all `ResDB.*`, `Frutiger.ttf`, `devg-carmine.so`, `libAppFramework.A.so`, `libCoreFramework.A.so`, `HmiGen_GenerationRules.xml` |
| `dumps/hmi/<build>/` | the same of another build |
