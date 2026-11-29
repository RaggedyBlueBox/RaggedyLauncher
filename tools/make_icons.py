#!/usr/bin/env python3
"""Create Windows package icons from the artwork supplied by the project owner."""
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent.parent
source = Image.open(root / 'assets/RaggedyIcon.png').convert('RGB')
sizes = {
    'StoreLogo.png': (50, 50),
    'Square44x44Logo.png': (44, 44),
    'Square150x150Logo.png': (150, 150),
    'Wide310x150Logo.png': (310, 150),
    'SplashScreen.png': (620, 300),
    'HeaderLogo.png': (256, 256),
}
for name, size in sizes.items():
    icon = source.copy()
    icon.thumbnail(size, Image.Resampling.LANCZOS)
    image = Image.new('RGB', size, (11, 16, 32))
    image.paste(icon, ((size[0] - icon.width) // 2, (size[1] - icon.height) // 2))
    image.save(root / 'src/host/uwp/Assets' / name, optimize=True)
    image.save(root / 'assets' / name, optimize=True)
