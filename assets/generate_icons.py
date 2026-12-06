"""Regenerate the original MouseSplit SVG glyphs and Windows icon.

Requires PySide6 for SVG rasterization and Pillow for ICO encoding. Neither is
needed by the application at runtime.
"""

from pathlib import Path

from PIL import Image
from PySide6.QtCore import QByteArray, Qt
from PySide6.QtGui import QImage, QPainter
from PySide6.QtSvg import QSvgRenderer


ROOT = Path(__file__).resolve().parent
GLYPHS = {
    "mouse": '<rect x="5" y="2.5" width="14" height="19" rx="7"/><path d="M12 2.5v7"/><path d="M5 10h14"/>',
    "monitor": '<rect x="2.5" y="3.5" width="19" height="14" rx="2"/><path d="M12 17.5v3.5M8 21h8"/>',
    "settings": '<circle cx="12" cy="12" r="3"/><path d="m10.1 2.8-.5 1.9-1.7.8-1.8-1-2.4 2.4 1 1.8-.8 1.7-1.9.5v3.4l1.9.5.8 1.7-1 1.8 2.4 2.4 1.8-1 1.7.8.5 1.9h3.4l.5-1.9 1.7-.8 1.8 1 2.4-2.4-1-1.8.8-1.7 1.9-.5v-3.4l-1.9-.5-.8-1.7 1-1.8-2.4-2.4-1.8 1-1.7-.8-.5-1.9z"/>',
    "activity": '<path d="M2 12h4l2.5-6 4 12 3-8 2 2H22"/>',
    "connected": '<path d="M8.5 8.5 7 10a4 4 0 0 0 5.7 5.7l2-2M15.5 15.5l1.5-1.5A4 4 0 0 0 11.3 8.3l-2 2"/><path d="M10 14l4-4"/>',
    "disconnected": '<path d="m8.5 8.5-1 1A4 4 0 0 0 12 16m3.5-.5 1-1A4 4 0 0 0 12 8M10 14l4-4M3 3l18 18"/>',
    "play": '<path d="M8 4.5v15l12-7.5z"/>',
    "pause": '<rect x="5.5" y="4.5" width="4" height="15" rx="1"/><rect x="14.5" y="4.5" width="4" height="15" rx="1"/>',
    "paint": '<path d="M12 2.5a9.5 9.5 0 1 0 0 19h2a2.2 2.2 0 0 0 1.6-3.8 2 2 0 0 1 1.5-3.4H19a2.5 2.5 0 0 0 2.5-2.5A9.5 9.5 0 0 0 12 2.5z"/><circle cx="6.8" cy="11" r=".65"/><circle cx="9" cy="6.7" r=".65"/><circle cx="15" cy="6.7" r=".65"/><circle cx="18" cy="11" r=".65"/>',
    "save": '<path d="M4 2.5h13l3 3v16H4zM7.5 2.5v6h8v-6M7.5 21.5v-8h9v8"/>',
    "reset": '<path d="M3.5 11a8.5 8.5 0 1 1 1.3 6M3.5 4v7h7"/>',
    "info": '<circle cx="12" cy="12" r="9"/><path d="M12 11v5M12 8h.01"/>',
    "check": '<path d="m4.5 12.5 5 5 10-11"/>',
    "warning": '<path d="M10.1 3.8a2.2 2.2 0 0 1 3.8 0l8 14.2a2.2 2.2 0 0 1-1.9 3.3H4a2.2 2.2 0 0 1-1.9-3.3zM12 9v5M12 17.5h.01"/>',
    "error": '<circle cx="12" cy="12" r="9"/><path d="m8.5 8.5 7 7m0-7-7 7"/>',
    "power": '<path d="M12 2v10M6.3 5.8a9 9 0 1 0 11.4 0"/>',
    "identify": '<path d="M2.5 12s3.5-6 9.5-6 9.5 6 9.5 6-3.5 6-9.5 6-9.5-6z"/><circle cx="12" cy="12" r="2.7"/>',
    "chevron-down": '<path d="m5 9 7 7 7-7"/>',
    "close": '<path d="M5 5l14 14M19 5 5 19"/>',
}


def main() -> None:
    target = ROOT / "icons"
    target.mkdir(exist_ok=True)
    for name, paths in GLYPHS.items():
        svg = (
            '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" '
            'viewBox="0 0 24 24" fill="none" stroke="#AAB6C9" '
            'stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">'
            f"{paths}</svg>\n"
        )
        (target / f"{name}.svg").write_text(svg, encoding="utf-8")

    svg_bytes = (ROOT / "app-icon.svg").read_bytes()
    frames = []
    for size in (16, 24, 32, 48, 64, 128, 256):
        image = QImage(size, size, QImage.Format.Format_ARGB32_Premultiplied)
        image.fill(Qt.GlobalColor.transparent)
        painter = QPainter(image)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        QSvgRenderer(QByteArray(svg_bytes)).render(painter)
        painter.end()
        raw = image.convertToFormat(QImage.Format.Format_RGBA8888)
        frame = Image.frombytes("RGBA", (size, size), bytes(raw.bits()))
        frames.append(frame)
    frames[-1].save(ROOT / "MouseSplit.ico", format="ICO", append_images=frames[:-1],
                    sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)])
    frames[-1].save(ROOT / "app-icon.png")


if __name__ == "__main__":
    main()
