"""Bake the SteamVR controls with Pillow and Inter Medium/SemiBold. No runtime font loader."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


out = Path(__file__).resolve().parents[1] / "recorder" / "fit"
out.mkdir(exist_ok=True)
S = 3
ink, muted, accent = "#F6F4FE", "#BAB9CD", "#DBADFF"
palette = {
    "#90EDC4":"#91DB67", "#FFA4AB":"#FF7887",
    "#14141F":"#23262E", "#39364B":"#343B46", "#0C0D16":"#0E141B", "#29283B":"#3D4450",
    "#412F60":"#1868BB", "#8554BD":"#1A9FFF", "#F3E0FF":"#FFFFFF", "#2B293A":"#343B46",
    "#2B293D":"#3D4450", "#464257":"#464D58", "#454159":"#596573", "#3D394D":"#3D4450",
    "#D6AAFF":"#166ACC", "#282738":"#3D4450", "#444154":"#464D58", "#20112E":"#FFFFFF",
    "#493066":"#1868BB", "#B079EB":"#1A9FFF", "#F5E7FF":"#FFFFFF", "#DFB1FF":"#FFFFFF",
    "#F2E7FF":"#FFFFFF", "#BAB9CD":"#B8BCBF", "#DBADFF":"#66C0F4", "#F6F4FE":"#FFFFFF",
}


# Recorder labels are baked once so a language change needs no runtime font engine.
translations = {
    "Калибровка": ("Calibration", "Kalibrierung"),
    "Посадка": ("Position", "Position"),
    "Поворот": ("Rotation", "Drehung"),
    "Предплечье": ("Forearm", "Unterarm"),
    "Размер": ("Size", "Größe"),
    "Ширина панели": ("Panel width", "Panelbreite"),
    "Вдоль руки": ("Along arm", "Längs"),
    "Кисть  ↔  Локоть": ("Hand  ↔  Elbow", "Hand  ↔  Ellbogen"),
    "Поперёк": ("Across arm", "Seitlich"),
    "К большому пальцу": ("Toward thumb", "Zum Daumen"),
    "Высота": ("Height", "Höhe"),
    "Над запястьем": ("Above wrist", "Über dem Handgelenk"),
    "Панель": ("Panel", "Panel"),
    "Поворот в плоскости": ("In-plane rotation", "In der Ebene drehen"),
    "Вокруг руки": ("Roll", "Um den Arm"),
    "Положение панели": ("Around arm", "Panelposition"),
    "Наклон": ("Tilt", "Neigung"),
    "К кисти или локтю": ("Hand or elbow", "Hand oder Ellbogen"),
    "Привязка": ("Anchor", "Anker"),
    "Ось движения": ("Follow motion of", "Bewegung folgen"),
    "Компенсация": ("Compensation", "Ausgleich"),
    "Сгиб кисти": ("Wrist bend", "Handgelenkbeugung"),
    "Длина руки": ("Arm length", "Armlänge"),
    "Плечо → запястье": ("Shoulder → wrist", "Schulter → Handgelenk"),
    "Кисть прямо": ("Straight wrist", "Hand gerade"),
    "Вдоль предплечья": ("In line with forearm", "Parallel zum Unterarm"),
    "Кисть": ("Hand", "Hand"),
    "Предплечье · IK": ("Forearm · IK", "Unterarm · IK"),
    "Задать ноль": ("Set neutral", "Nullpunkt setzen"),
    "Убрать ноль": ("Clear neutral", "Nullpunkt löschen"),
    "Быстрый поворот": ("Quick turn", "Schnelldrehung"),
    "Сбросить": ("Reset", "Zurücksetzen"),
    "Отменить": ("Undo", "Rückgängig"),
    "Сохранить": ("Save", "Speichern"),
    "Левая рука": ("Left hand", "Linke Hand"),
    "Правая рука": ("Right hand", "Rechte Hand"),
    "Есть изменения": ("Unsaved changes", "Nicht gespeichert"),
    "Сохранено": ("Saved", "Gespeichert"),
    "Ошибка записи": ("Could not save", "Speichern fehlgeschlagen"),
    "Исходная посадка": ("Default fit", "Standardposition"),
    "Поднимите руку": ("Raise your hand", "Hand heben"),
    "Ноль задан": ("Neutral set", "Nullpunkt gesetzt"),
    "Выпрямите кисть в кадре": ("Keep wrist straight in view", "Hand sichtbar und gerade"),
}


def begin(w, h, color=None):
    global image, draw
    image = Image.new("RGBA", (w*S, h*S), color)
    draw = ImageDraw.Draw(image)


def finish(name):
    result = image.resize((image.width//S, image.height//S), Image.Resampling.LANCZOS)
    if lang != "ru":
        name = name.replace(".tga", f"_{lang}.tga")
    result.save(out / name)


def box(x, y, w, h, r, color, stroke=None):
    r, stroke = min(4, r), None
    draw.rounded_rectangle((x*S, y*S, (x+w)*S-1, (y+h)*S-1), radius=r*S,
                           fill=palette.get(color,color), outline=palette.get(stroke,stroke), width=S)


def line(points, color, width=2):
    draw.line([(x*S, y*S) for x, y in points], fill=palette.get(color,color), width=round(S*width), joint="curve")


def text(x, y, label, size, color=ink, align="mm", weight="SemiBold"):
    font = ImageFont.truetype(f"Inter-{weight}.ttf", size*S)
    label = {"Ширина корпуса":"Ширина панели", "Циферблат":"Панель",
             "Положение ремешка":"Положение панели", "За чем следуют часы":"Ось движения"}.get(label,label)
    if lang != "ru" and any("А" <= ch <= "я" or ch in "Ёё" for ch in label):
        label = translations[label][int(lang == "de")]
    if align == "lm" and x == 24 and y > 100:
        assert font.getlength(label) <= 156*S, label
    draw.text((x*S, y*S), label, font=font, fill=palette.get(color,color), anchor=align)


for lang in ("ru", "en", "de"):
    for page in ["placement", "angles", "arm"]:
        begin(640, 400)
        box(0, 0, 640, 400, 18, "#14141F", "#39364B")
        text(24, 29, "Калибровка", 22, ink, "lm")
        line([(230, 18), (230, 42)], "#39364B", 1.3)
        line([(20, 106), (620, 106)], "#3D394D", 1)
        for tab, name in enumerate(["Посадка", "Поворот", "Предплечье"]):
            selected = page == ["placement", "angles", "arm"][tab]
            if selected:
                box(24+tab*198, 105, 196, 3, 0, "#1A9FFF")
            text(122+tab*198, 82, name, 18, "#F3E0FF" if selected else muted)
        labels = {
            "placement": [("Размер", "Ширина корпуса"), ("Вдоль руки", "Кисть  ↔  Локоть"),
                          ("Поперёк", "К большому пальцу"), ("Высота", "Над запястьем")],
            "angles": [("Циферблат", "Поворот в плоскости"), ("Вокруг руки", "Положение ремешка"),
                       ("Наклон", "К кисти или локтю")],
            "arm": [("Привязка", "За чем следуют часы"), ("Компенсация", "Сгиб кисти"),
                    ("Длина руки", "Плечо → запястье"), ("Кисть прямо", "Вдоль предплечья")],
        }[page]
        for i, (name, hint) in enumerate(labels):
            cy = 140 + i*54
            text(24, cy-10, name, 18, ink, "lm")
            text(24, cy+10, hint, 13, muted, "lm", "Medium")
            if i < 3:
                line([(24, cy+27), (615, cy+27)], "#2B293A", 1)
            if page == "arm" and i in (0, 3):
                names = ["Кисть", "Предплечье · IK"] if i == 0 else ["Задать ноль", "Убрать ноль"]
                for x, label in zip((185, 408), names):
                    box(x, cy-21, 212, 42, 10, "#2B293D", "#464257")
                    text(x+106, cy-1, label, 18, muted if i == 0 else accent)
                continue
            for x in (209, 497):
                box(x-24, cy-21, 48, 42, 10, "#2B293D", "#464257")
                line([(x-8, cy), (x+8, cy)], ink, 2.5)
                if x == 497:
                    line([(x, cy-8), (x, cy+8)], ink, 2.5)
            box(257, cy-3, 192, 6, 3, "#454159")
        if page == "angles":
            text(24, 301, "Быстрый поворот", 16, muted, "lm")
            for x, name in [(185, "−90°"), (408, "+90°")]:
                box(x, 281, 212, 42, 10, "#2B293D", "#464257")
                text(x+106, 301, name, 19, accent)
        line([(20, 333), (620, 333)], "#3D394D", 1)
        for x, w, label in [(20, 172, "Сбросить"), (204, 172, "Отменить"), (388, 232, "Сохранить")]:
            save = x == 388
            box(x, 344, w, 44, 11, "#D6AAFF" if save else "#282738", None if save else "#444154")
            if save:
                line([(431, 366), (437, 372), (449, 359)], "#20112E", 2.6)
            text(x+w/2+(13 if save else 0), 365, label, 18, "#20112E" if save else ink)
        finish(page + ".tga")

    # One line of numeric sprites, hand badges and the status messages.
    begin(288, 416)
    glyphs = {"ru": "0123456789−,°м%с", "en": "0123456789−.°m%c", "de": "0123456789−,°m%c"}
    for i, glyph in enumerate(glyphs[lang]):
        text(8+i*18, 15, glyph, 19, "#F2E7FF")
    for i, name in enumerate(["Левая рука", "Правая рука"]):
        text(1, 48+i*32, name, 16, muted, "lm")
    for i, (name, color) in enumerate([("Есть изменения", "#FFD29A"), ("Сохранено", "#90EDC4"),
                                       ("Ошибка записи", "#FFA4AB"), ("Исходная посадка", muted),
                                       ("Поднимите руку", muted), ("Ноль задан", "#90EDC4"),
                                       ("Выпрямите кисть в кадре", "#FFD29A")]):
        text(254, 112+i*32, name, 16, color, "rm")
    for i, name in enumerate(["Кисть", "Предплечье · IK"]):
        y = 322 + i*48
        box(1, y, 212, 42, 10, "#493066", "#B079EB")
        text(107, y+20, name, 18, "#F5E7FF")
        line([(14,y+21), (18,y+25), (26,y+16)], "#DFB1FF", 2)
    finish("marks.tga")
