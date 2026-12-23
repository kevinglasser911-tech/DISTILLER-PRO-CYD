"""Run production LED rules, routes and frame driver against the simulated board."""
from pathlib import Path
import tempfile, subprocess, re
page = Path('DISTILLER_Pro/web_source.html').read_text(encoding='utf-8')
default = re.search("const caseDefault='([0-9a-f]{340})'", page)[1]
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'lights'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined',
                    '-fno-sanitize-recover=all', '-Itests/mock', '-IDISTILLER_Pro', 'tests/lights.cpp',
                    '-o', exe], check=True)
    subprocess.run([exe, default], check=True)
