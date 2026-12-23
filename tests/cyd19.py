"""Host tests for the actual CYD19 loop, startup checks and checkpoint readers."""
from pathlib import Path
import tempfile, subprocess

src=Path('DISTILLER_Pro').resolve()
ino=(src/'DISTILLER_Pro.ino').read_text()
smart=(src/'smart256.h').read_text().split('// Dual-slot')[0].replace('#pragma once','')
advice=ino[ino.index('static uint8_t sensorAdvice('):].split('\n}',1)[0]+'\n}'
startup=ino[ino.index('static void startupTick()'):ino.index('void setup() {')]
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'check.cpp'
    template=Path('tests/cyd19.cpp').read_text()
    cpp.write_text(template.replace('// EMBED_SKETCH',smart+advice+startup))
    exe=cpp.with_suffix('')
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
                    '-fno-sanitize-recover=all','-I',src,cpp,'-o',exe],check=True)
    subprocess.run([exe],check=True)
