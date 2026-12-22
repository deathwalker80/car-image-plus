#!/bin/sh
# Car Image Plus - builds the plugin for the PC with the stand-ins (test/hmi_finta.cpp, test/sys_finto.c) and the PC
# build of carimage-tool, lays out a fake F60 head unit at the real paths and runs test/plugin_host (whole run, then
# with the disable file, then after 3 short starts).
# It writes /opt/hmi, /opt/aa, /fs/sda0, /var/opt, /mnt/umass0 and /dev/shmem: run it only in a throw-away container.
set -e
cd "$(dirname "$0")/.."
R=$(cd .. && pwd)
clang++ -O1 -std=c++17 -w -fno-exceptions -fno-rtti -c car_image_plus.cpp -o /tmp/cip_plugin_pc.o
clang++ -O1 -std=c++17 -w -fno-exceptions -fno-rtti -c test/hmi_finta.cpp -o /tmp/cip_hmi_finta.o
clang -O1 -Wall -c test/sys_finto.c -o /tmp/cip_sys_finto.o
clang++ -O1 -std=c++17 -Wall -c test/plugin_host.cpp -o /tmp/cip_plugin_host.o
clang++ /tmp/cip_plugin_pc.o /tmp/cip_hmi_finta.o /tmp/cip_sys_finto.o /tmp/cip_plugin_host.o -o /tmp/cip_plugin_host -lm
gcc -DCI_HOST -O2 -Wall -o /tmp/cip_tool_pc "$R/tool/carimage_tool.c"
# the fake head unit (the tree of tests/test_tool.py) at the real paths
rm -rf /opt/hmi /opt/aa /opt/car /fs/sda0 /var/opt/carimageplus /var/opt/conn /mnt/umass0 /dev/shmem/CarImagePlus.*
T=$(python3 -c "
import sys; sys.argv=['x','/tmp/cip_tool_pc']
src=open('$R/tests/test_tool.py').read()
ns={'__name__':'pre'}
exec(compile(src[:src.index('root = mini_root()')],'t','exec'),ns)
print(ns['mini_root']())")
mkdir -p /dev/shmem /opt/aa /var/opt
cp -a "$T"/. /
rm -rf "$T"
mkdir -p /opt/hmi/ID5/data/ro/Plugins/CarImagePlus /mnt/umass0/car-image
# the gallery: the pictures of 9 other cars in the update repository and in use (names as the real ones)
for c in f45 f46 f54 f55 f56 f57 f66 j01 u25; do
  for b in /opt/hmi /fs/sda0/repository/istep/opt/hmi; do
    d=$b/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_G$c; mkdir -p "$d"
    cp "$b"/ID5/data/ro/mini/id6l/assetDB/2DWidgets/Hero/512x256/Hero_ID6_F60/id6_f60_herographic.png "$d/id6_${c}_herographic.png"
  done
done
mkdir -p /tmp && rm -f /tmp/carimageplus-reset
# the restart command of the unit (the PC build of carimage-tool only checks it is there and prints what it would start)
mkdir -p /opt/car/bin && printf "#!/bin/sh\\n" > /opt/car/bin/OnOffDSICommander && chmod 755 /opt/car/bin/OnOffDSICommander
cp /tmp/cip_tool_pc /opt/hmi/ID5/data/ro/Plugins/CarImagePlus/carimage-tool
cp pacchetto/CarImagePlus/ripristina.png pacchetto/CarImagePlus/ripristina-sel.png pacchetto/CarImagePlus/segno.png /opt/hmi/ID5/data/ro/Plugins/CarImagePlus/
python3 - <<'PY'
from PIL import Image
U = "/mnt/user-data/uploads/auto-hero/id6_f60_herographic.png"
D = "/mnt/umass0/car-image/"
im = Image.open(U).convert("RGBA")
im.save(D + "a-mia-f60.png")
Image.new("RGB", (512, 256), (200, 40, 40)).save(D + "b-opaca.png")
im.resize((1200, 600), Image.LANCZOS).save(D + "c-grande.png")
open(D + "d-rotta.png", "wb").write(open(U, "rb").read()[:3000])
open(D + "leggimi.txt", "w").write("not a picture\n")
PY
ln -f /mnt/umass0/car-image/a-mia-f60.png /mnt/umass0/car-image/.nascosto.png
cp /mnt/umass0/car-image/a-mia-f60.png /mnt/umass0/car-image/e-quinta.png
cp /mnt/umass0/car-image/a-mia-f60.png /mnt/umass0/car-image/f-sesta.png
echo "== whole run"; /tmp/cip_plugin_host
echo "== disable file"; touch /opt/aa/carimageplus.disable; rm -f /dev/shmem/CarImagePlus.avvii; /tmp/cip_plugin_host spento; rm -f /opt/aa/carimageplus.disable
echo "== 3 short starts"; echo 3 > /dev/shmem/CarImagePlus.avvii; /tmp/cip_plugin_host avvii
echo "== log of the plugin"; cat /dev/shmem/CarImagePlus.log | tail -40
