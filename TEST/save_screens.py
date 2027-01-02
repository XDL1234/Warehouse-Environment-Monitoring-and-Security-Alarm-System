"""Encode native test pixel streams as PNG without changing any display pixels."""
from pathlib import Path
from PIL import Image
base = Path(__file__).resolve().parents[1]/'OBJ/ui'
for image in base.glob('*.rgb'):
    Image.frombytes('RGB',(480,800),image.read_bytes()).save(image.with_suffix('.png'))
    Image.frombytes('L',(128,64),image.with_suffix('.mono').read_bytes()).save(base/(image.stem+'-oled.png'))
print('LCD + OLED renders:',len(list(base.glob('*.rgb'))))

