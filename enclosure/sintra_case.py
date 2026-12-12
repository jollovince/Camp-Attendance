# Camp of Coffee attendance terminal: sintra (5 mm PVC foam board) version of the case.
# Same outside size and part positions as camp_terminal.scad, changed for flat boards cut by hand.
# Writes one HTML page per drawing; Edge turns them into PNG and PDF.
#   python sintra_case.py <out_dir>
import html, os, sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
T = 5            # sintra thickness
W = H = 200      # box outside width and height
D = 72           # box outside depth
IN = D - 2 * T   # wall depth between front and back panels = 62

INK, CUT, HIDE, DIM, HOLE = '#1d2110', '#c62828', '#1565c0', '#6b705c', '#ffffff'
PAGE_W, PAGE_H = 1123, 794


def esc(s):
    return html.escape(str(s))


class Sheet:
    """One drawing page. Piece coordinates are mm, y up from the bottom edge."""

    def __init__(self, title, subtitle):
        self.s = []
        self.title, self.subtitle = title, subtitle

    def piece(self, ox, oy, w, h, scale, name, edges):
        self.ox, self.oy, self.k, self.ph = ox, oy, scale, h
        X, Y = self.X, self.Y
        self.s.append(f'<rect x="{X(0)}" y="{Y(h)}" width="{w*scale}" height="{h*scale}" fill="#f3efe2" stroke="{INK}" stroke-width="2.2"/>')
        self.s.append(f'<text x="{X(w/2)}" y="{Y(h)-34}" text-anchor="middle" font-size="17" font-weight="700" fill="{INK}">{esc(name)}</text>')
        # edge names: bottom, top, left, right
        b, t, l, r = edges
        self.s.append(f'<text x="{X(w/2)}" y="{Y(0)+34}" text-anchor="middle" font-size="11" fill="{DIM}">{esc(b)}</text>')
        self.s.append(f'<text x="{X(w/2)}" y="{Y(h)-8}" text-anchor="middle" font-size="11" fill="{DIM}">{esc(t)}</text>')
        self.s.append(f'<text transform="translate({X(0)-30},{Y(h/2)}) rotate(-90)" text-anchor="middle" font-size="11" fill="{DIM}">{esc(l)}</text>')
        self.s.append(f'<text transform="translate({X(w)+48},{Y(h/2)}) rotate(90)" text-anchor="middle" font-size="11" fill="{DIM}">{esc(r)}</text>')
        self.dim_h(0, w, -0, f'{w} mm', below=True)
        self.dim_v(0, h, w, f'{h} mm')

    def X(self, x):
        return round(self.ox + x * self.k, 1)

    def Y(self, y):
        return round(self.oy + (self.ph - y) * self.k, 1)

    def dim_h(self, x0, x1, y, label, below=False):
        yy = self.Y(y) + (18 if below else -14)
        self.s.append(f'<line x1="{self.X(x0)}" y1="{yy}" x2="{self.X(x1)}" y2="{yy}" stroke="{DIM}" stroke-width="1" marker-start="url(#a)" marker-end="url(#a)"/>')
        self.s.append(f'<text x="{(self.X(x0)+self.X(x1))/2}" y="{yy-4}" text-anchor="middle" font-size="11" fill="{DIM}">{esc(label)}</text>')

    def dim_v(self, y0, y1, x, label):
        xx = self.X(x) + 16
        self.s.append(f'<line x1="{xx}" y1="{self.Y(y0)}" x2="{xx}" y2="{self.Y(y1)}" stroke="{DIM}" stroke-width="1" marker-start="url(#a)" marker-end="url(#a)"/>')
        self.s.append(f'<text transform="translate({xx+12},{(self.Y(y0)+self.Y(y1))/2}) rotate(90)" text-anchor="middle" font-size="11" fill="{DIM}">{esc(label)}</text>')

    def cut_rect(self, n, x0, x1, y0, y1):
        self.s.append(f'<rect x="{self.X(x0)}" y="{self.Y(y1)}" width="{(x1-x0)*self.k}" height="{(y1-y0)*self.k}" fill="{HOLE}" stroke="{CUT}" stroke-width="2"/>')
        if n:
            self.tag(n, (x0 + x1) / 2, (y0 + y1) / 2)

    def cut_hole(self, n, x, y, d, tag=True):
        self.s.append(f'<circle cx="{self.X(x)}" cy="{self.Y(y)}" r="{max(d/2*self.k, 2.2)}" fill="{HOLE}" stroke="{CUT}" stroke-width="1.8"/>')
        if tag and n:
            self.tag(n, x, y, dx=12, dy=-9)

    def hidden(self, x0, x1, y0, y1, label):
        self.s.append(f'<rect x="{self.X(x0)}" y="{self.Y(y1)}" width="{(x1-x0)*self.k}" height="{(y1-y0)*self.k}" fill="none" stroke="{HIDE}" stroke-width="1.4" stroke-dasharray="6 4"/>')
        if label:
            self.s.append(f'<text x="{self.X((x0+x1)/2)}" y="{self.Y((y0+y1)/2)+4}" text-anchor="middle" font-size="10.5" fill="{HIDE}">{esc(label)}</text>')

    def tag(self, n, x, y, dx=0, dy=0):
        cx, cy = self.X(x) + dx, self.Y(y) + dy
        self.s.append(f'<circle cx="{cx}" cy="{cy}" r="9" fill="{CUT}"/><text x="{cx}" y="{cy+4}" text-anchor="middle" font-size="11" font-weight="700" fill="#fff">{esc(n)}</text>')

    def raw(self, svg):
        self.s.append(svg)

    def page(self, table_rows=None, notes=None, table_x=650):
        body = []
        if table_rows:
            body.append(f'<foreignObject x="{table_x}" y="110" width="{PAGE_W-table_x-30}" height="{PAGE_H-130}"><div xmlns="http://www.w3.org/1999/xhtml" class="side">')
            body.append('<table><tr><th>#</th><th>Butas / gupit</th><th>Laki</th><th>Saan (mm)</th></tr>')
            for r in table_rows:
                body.append('<tr>' + ''.join(f'<td>{esc(c)}</td>' for c in r) + '</tr>')
            body.append('</table>')
            if notes:
                body.append('<ul>' + ''.join(f'<li>{n}</li>' for n in notes) + '</ul>')
            body.append('</div></foreignObject>')
        return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{PAGE_W}" height="{PAGE_H}" viewBox="0 0 {PAGE_W} {PAGE_H}" font-family="Segoe UI, Arial, sans-serif">
<defs><marker id="a" viewBox="0 0 10 10" refX="5" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0 0 L10 5 L0 10 z" fill="{DIM}"/></marker></defs>
<rect width="{PAGE_W}" height="{PAGE_H}" fill="#fff"/>
<text x="32" y="44" font-size="24" font-weight="700" fill="{INK}">{esc(self.title)}</text>
<text x="32" y="68" font-size="13" fill="#4a5038">{esc(self.subtitle)}</text>
<g font-size="11"><rect x="32" y="{PAGE_H-34}" width="22" height="10" fill="#fff" stroke="{CUT}" stroke-width="2"/><text x="60" y="{PAGE_H-25}" fill="{INK}">pula = gupitin / butasan</text>
<rect x="210" y="{PAGE_H-34}" width="22" height="10" fill="none" stroke="{HIDE}" stroke-dasharray="5 3" stroke-width="1.5"/><text x="238" y="{PAGE_H-25}" fill="{INK}">asul na putol-putol = nasa likod / gabay lang, HUWAG gupitin</text>
<text x="{PAGE_W-32}" y="{PAGE_H-25}" text-anchor="end" fill="{DIM}">Sintra 5 mm · lahat ng sukat ay mm · Camp of Coffee attendance terminal</text></g>
{''.join(self.s)}{''.join(body)}</svg>'''


pages = []

# ------------------------------------------------------------------ 1. front panel
s = Sheet('1. Front panel (harap) — 1 piraso, 200 × 200',
          'Tingin mula sa HARAP. Sukat mula sa KALIWANG gilid (x) at mula sa IBABANG gilid (y). Tanggal-kabit ito: 4 na turnilyo sa kanto.')
s.piece(70, 120, W, H, 2.6, '', ('ibabang gilid', 'itaas na gilid', 'kaliwa', 'kanan'))
s.hidden(18, 126, 119.5, 180.5, '')                      # TFT module outline
s.cut_rect(1, 32.3, 117.3, 121.5, 178.5)
for i, (x, y) in enumerate([(21, 122.5), (123, 122.5), (21, 177.5), (123, 177.5)]):
    s.cut_hole(2 if i == 0 else '', x, y, 3)
s.hidden(42, 102, 50.25, 89.75, 'RFID sa likod — TAP CARD')
s.hidden(145, 179, 89, 144, '')                          # fingerprint holder
s.cut_rect(3, 152.5, 171.5, 96, 124)
for i, (x, y) in enumerate([(10, 10), (190, 10), (10, 190), (190, 190)]):
    s.cut_hole(4 if i == 0 else '', x, y, 3.5)
s.raw(f'<text x="{s.X(162)}" y="{s.Y(86)}" text-anchor="middle" font-size="10" fill="{HIDE}">PLACE FINGER</text>')
s.raw(f'<text x="{s.X(100)}" y="{s.Y(191)}" text-anchor="middle" font-size="10" fill="{HIDE}">CAMP OF COFFEE (sticker o marker)</text>')
pages.append(('01_front_panel', s.page([
    ('1', 'Bintana ng TFT screen', '85 × 57', 'x 32.3 → 117.3 · y 121.5 → 178.5 (21.5 mula sa itaas)'),
    ('2', '4 butas: turnilyo ng TFT', 'Ø 3', '(21, 122.5) (123, 122.5) (21, 177.5) (123, 177.5)'),
    ('3', 'Butas ng fingerprint (patayo)', '19 × 28', 'x 152.5 → 171.5 · y 96 → 124'),
    ('4', '4 butas: turnilyo ng takip', 'Ø 3.5', '(10, 10) (190, 10) (10, 190) (190, 190)'),
], [
    'Ang kapal ng sintra (5 mm) na ang nagsisilbing <b>uka (recess)</b> ng fingerprint — nakalubog ang salamin, parang sa time clock.',
    'Walang butas para sa RFID: idikit ang RC522 sa likod ng panel (double-sided tape). Bumabasa ito kahit may 5 mm na sintra.',
    'TFT: M3 × 16 na turnilyo mula sa harap, tapos 2 nut bawat turnilyo bilang spacer, saka ang TFT, saka nut.',
    'Bintana: magbutas muna sa 4 na kanto (Ø 3), saka hiwain ng cutter gamit ang steel ruler. Dahan-dahan, ilang ulit.',
])))

# ------------------------------------------------------------------ 2. back panel
s = Sheet('2. Back panel (likod) — 1 piraso, 200 × 200',
          'Markahan sa LOOB na mukha. Tingin mula sa harap papunta sa likod, kaya kaliwa = kaliwa. Dito nakakabit ang Mega, breadboard at microSD.')
s.piece(70, 120, W, H, 2.6, '', ('ibabang gilid', 'itaas na gilid', 'kaliwa', 'kanan'))
for x0, y0 in [(5, 5), (185, 5), (5, 185), (185, 185)]:
    s.hidden(x0, x0 + 10, y0, y0 + 10, '')
s.hidden(12, 113.6, 16, 69.3, 'Arduino Mega')
mega = [(13.97, 2.54), (15.24, 50.8), (66.04, 7.62), (66.04, 35.56), (90.17, 50.8), (96.52, 2.54)]
for i, (hx, hy) in enumerate(mega):
    s.cut_hole(1 if i == 0 else '', 12 + hx, 16 + hy, 3)
s.hidden(18.5, 181.5, 120.5, 175.5, 'Breadboard (sticker sa likod nito)')
s.hidden(152.7, 194.7, 20, 44, 'microSD')
for i, x in enumerate([50, 150]):
    s.cut_hole(2 if i == 0 else '', x, 92, 8)
    s.cut_rect('', x - 2, x + 2, 92, 104)
pages.append(('02_back_panel', s.page([
    ('1', '6 butas: Arduino Mega', 'Ø 3', '(26, 18.5) (27.2, 66.8) (78, 23.6) (78, 51.6) (102.2, 66.8) (108.5, 18.5)'),
    ('2', '2 keyhole (pang-sabit sa pader)', 'Ø 8 + uka 4 × 12', 'gitna (50, 92) at (150, 92); uka paitaas hanggang y 104'),
], [
    'Mas madali: ilapag ang Mega sa pwesto (x 12, y 16 ang kanto sa ibabang kaliwa), tapos markahan ng ballpen ang 6 na butas.',
    'Mega: M3 × 12 na turnilyo + 6 mm na spacer (o 2 nut) para hindi dumikit ang ilalim ng board.',
    'Breadboard: tanggalin ang papel sa likod at idikit sa asul na kahon. microSD: double-sided tape, dikit sa kanang pader.',
    'Keyhole: opsyonal, kung isasabit sa pader. Kung sa mesa, gamitin ang 2 paa (pahina 5).',
    'Ang 4 maliit na parisukat sa kanto ay ang mga poste (pahina 5) — doon papasok ang turnilyo ng front panel.',
])))

# ------------------------------------------------------------------ 3. left and right walls
s = Sheet('3. Kaliwa at kanang pader — 2 piraso, 190 × 62',
          'Pahiga ang drawing: pakaliwa = IBABA ng kahon, pakanan = ITAAS. Ang "mula sa likod" ay sukat mula sa gilid na nakadikit sa back panel.')
s.piece(80, 150, 190, IN, 2.55, 'KALIWANG pader (left)', ('LIKOD na gilid (dikit sa back panel)', 'HARAP na gilid', 'ibaba', 'itaas'))
s.cut_rect(1, 42, 56, 7, 20)
s.cut_rect(2, 11, 26, 6, 21)
s.cut_hole(3, 90, 19.5, 10)
for i, a in enumerate([115, 127, 139, 151, 163]):
    for b in (30, 45):
        s.cut_hole(4 if (i == 0 and b == 30) else '', a, b, 6)
s.piece(80, 470, 190, IN, 2.55, 'KANANG pader (right)', ('LIKOD na gilid (dikit sa back panel)', 'HARAP na gilid', 'ibaba', 'itaas'))
s.cut_rect(5, 119.5, 166.5, 15, 29)
s.cut_rect(6, 19, 35, 1, 8)
pages.append(('03_side_walls', s.page([
    ('1', 'USB ng Mega', '14 × 13', 'mula sa ibaba 42 → 56 · mula sa likod 7 → 20'),
    ('2', 'DC jack ng Mega', '15 × 15', 'mula sa ibaba 11 → 26 · mula sa likod 6 → 21'),
    ('3', 'Butas ng kable ng kuryente', 'Ø 10', 'mula sa ibaba 90 · mula sa likod 19.5'),
    ('4', '10 butas na hangin (vent)', 'Ø 6', 'mula sa ibaba 115, 127, 139, 151, 163 · mula sa likod 30 at 45'),
    ('5', 'USB ng ESP32 (mahabang uka)', '47 × 14', 'mula sa ibaba 119.5 → 166.5 · mula sa likod 15 → 29'),
    ('6', 'Slot ng microSD card', '16 × 7', 'mula sa ibaba 19 → 35 · mula sa likod 1 → 8'),
], [
    '<b>I-test fit muna</b> bago butasan ang #1, #2 at #5: ikabit ang Mega at breadboard sa back panel, itapat ang pader, at markahan kung nasaan talaga ang USB.',
    'Ang taas ng USB ng ESP32 (#5) ay depende kung gaano kataas nakatusok ito sa breadboard — kaya mahaba ang uka.',
])))

# ------------------------------------------------------------------ 4. top and bottom walls
s = Sheet('4. Itaas at ibabang pader — 2 piraso, 200 × 62',
          'Tingin mula sa labas. Pakaliwa/pakanan = kaliwa/kanan ng kahon (tingin mula sa harap). Sukat mula sa KALIWANG dulo at mula sa LIKOD na gilid.')
s.piece(80, 150, 200, IN, 2.45, 'ITAAS na pader (top)', ('LIKOD na gilid (dikit sa back panel)', 'HARAP na gilid', 'kaliwa', 'kanan'))
for i, x in enumerate([34, 40, 46]):
    for j, z in enumerate([27.5, 33.5, 39.5]):
        s.cut_hole(1 if (i == 0 and j == 0) else '', x, z, 3)
for i, x in enumerate(range(80, 165, 12)):
    for z in (25, 40):
        s.cut_hole(2 if (i == 0 and z == 25) else '', x, z, 6)
s.hidden(24.5, 55.5, 18, 49, '')
s.piece(80, 470, 200, IN, 2.45, 'IBABANG pader (bottom)', ('LIKOD na gilid (dikit sa back panel)', 'HARAP na gilid', 'kaliwa', 'kanan'))
s.raw(f'<text x="{s.X(100)}" y="{s.Y(31)+4}" text-anchor="middle" font-size="13" fill="{DIM}">walang butas</text>')
pages.append(('04_top_bottom', s.page([
    ('1', '9 butas para sa tunog ng buzzer', 'Ø 3', 'mula sa kaliwa 34, 40, 46 · mula sa likod 27.5, 33.5, 39.5'),
    ('2', '16 butas na hangin (vent)', 'Ø 6', 'mula sa kaliwa 80, 92 … 164 (bawat 12) · mula sa likod 25 at 40'),
], [
    'Idikit ang buzzer sa loob ng itaas na pader, tapat ng 9 na butas (hot glue). Ang asul na bilog ay ang laki ng buzzer.',
    'Ang 2 pader na ito ay buong 200 ang haba; ang kaliwa/kanan na pader (190) ay nasa pagitan nila.',
])))

# ------------------------------------------------------------------ 5. small parts
s = Sheet('5. Maliliit na piraso', 'Poste sa kanto, lalagyan ng fingerprint sensor, at 2 paa para nakasandal sa mesa (20°).')
k = 2.4
def small(x, y, w, h, name, count):
    s.piece(x, y, w, h, k, '', ('', '', '', ''))
    if name:
        s.raw(f'<text x="{s.X(w/2)}" y="{s.Y(h)-10}" text-anchor="middle" font-size="12.5" font-weight="700" fill="{INK}">{esc(name)} — {count}</text>')
small(70, 130, 10, 62, 'Poste', '8 pcs')
small(70 + 50, 130, 10, 62, '', '')
s.raw(f'<text x="85" y="{130+62*k+58}" font-size="11.5" fill="{INK}">Pagdikitin ang 2 piraso → 10 × 10 × 62.</text>')
s.raw(f'<text x="85" y="{130+62*k+74}" font-size="11.5" fill="{INK}">4 na poste, isa sa bawat kanto sa loob.</text>')
small(230, 130, 15, 50, 'FP gilid', '2 pcs')
small(230, 395, 34, 15, 'FP ibaba', '1 pc')
# fingerprint holder sketch
fx, fy, fk = 70, 500, 2.2
s.raw(f'''<g transform="translate({fx},{fy})">
<text x="0" y="-12" font-size="12.5" font-weight="700" fill="{INK}">Ayos ng lalagyan (likod ng front panel)</text>
<rect x="0" y="0" width="{34*fk}" height="{55*fk}" fill="none" stroke="{DIM}" stroke-dasharray="4 3"/>
<rect x="0" y="0" width="{5*fk}" height="{50*fk}" fill="#d7cfb4" stroke="{INK}"/>
<rect x="{29*fk}" y="0" width="{5*fk}" height="{50*fk}" fill="#d7cfb4" stroke="{INK}"/>
<rect x="0" y="{50*fk}" width="{34*fk}" height="{5*fk}" fill="#d7cfb4" stroke="{INK}"/>
<rect x="{5.25*fk}" y="{5.5*fk}" width="{23.5*fk}" height="{45*fk}" fill="#9e9e9e" stroke="{INK}"/>
<text x="{17*fk}" y="{28*fk}" text-anchor="middle" font-size="10" fill="#fff">AS608</text>
<text x="{17*fk}" y="-2" text-anchor="middle" font-size="9.5" fill="{DIM}">bukas sa itaas (kable)</text>
</g>''')
# legs
lx, ly, lk = 400, 150, 2.5
s.raw(f'''<g transform="translate({lx},{ly})">
<text x="0" y="-16" font-size="12.5" font-weight="700" fill="{INK}">Paa (stand) — 2 pcs, tatsulok</text>
<polygon points="0,{141*lk} {51*lk},{141*lk} {51*lk},0" fill="#f3efe2" stroke="{INK}" stroke-width="2"/>
<text x="{25*lk}" y="{141*lk+16}" text-anchor="middle" font-size="11" fill="{DIM}">51 (sa mesa)</text>
<text x="{51*lk+8}" y="{70*lk}" font-size="11" fill="{DIM}">141</text>
<text transform="translate({20*lk},{70*lk}) rotate(-70)" text-anchor="middle" font-size="11" fill="{DIM}">150 → idikit sa back panel</text>
<text x="0" y="{141*lk+40}" font-size="11.5" fill="{INK}">Sulok sa ibaba-kanan = 90°.</text>
<text x="0" y="{141*lk+56}" font-size="11.5" fill="{INK}">Idikit ang gilid na 150 sa likod, x 30 at x 165,</text>
<text x="0" y="{141*lk+72}" font-size="11.5" fill="{INK}">dulo pantay sa ilalim ng kahon → sandal na 20°.</text>
</g>''')
pages.append(('05_small_parts', s.page([
    ('—', 'Poste (2 strip bawat poste)', '10 × 62 ×8', 'loob ng 4 na kanto, dikit sa back panel at 2 pader'),
    ('—', 'FP gilid', '15 × 50 ×2', 'patayo sa likod ng front panel: x 145 → 150 at 174 → 179, y 94 → 144'),
    ('—', 'FP ibaba', '34 × 15 ×1', 'x 145 → 179, y 89 → 94'),
    ('—', 'Paa', 'tatsulok 51 × 141 ×2', 'likod ng kahon, x 30 at x 165'),
], [
    'Ang FP na piraso ay nakatayo sa gilid nila (15 mm ang taas mula sa panel). Isuksok ang AS608 mula sa itaas, salamin nakaharap sa butas, tapos lagyan ng kaunting hot glue.',
    'Pilot hole Ø 2 sa gitna ng bawat poste (harap na dulo) para sa turnilyo ng front panel.',
], table_x=610)))

# ------------------------------------------------------------------ 6. cut list, layout, steps
s = Sheet('6. Cut list, ayos sa sintra, at paano buuin',
          'Kasya lahat sa isang sintra na 2 ft × 2 ft (610 × 610 mm), 5 mm ang kapal. Mag-iwan ng 3–5 mm sa pagitan ng bawat hiwa.')
lk = 0.82
L = [(0, 0, 200, 200, 'Front 200×200'), (205, 0, 200, 200, 'Back 200×200'),
     (410, 0, 200, 62, 'Top 200×62'), (410, 67, 200, 62, 'Bottom 200×62'),
     (410, 134, 190, 62, 'Left 190×62'), (410, 201, 190, 62, 'Right 190×62')]
L += [(i * 15, 205, 10, 62, '') for i in range(8)]
L += [(125, 205, 15, 50, ''), (145, 205, 15, 50, ''), (165, 205, 34, 15, '')]
ox, oy = 40, 100
s.raw(f'<rect x="{ox}" y="{oy}" width="{610*lk}" height="{610*lk}" fill="#fafafa" stroke="{DIM}" stroke-dasharray="6 4"/>')
s.raw(f'<text x="{ox+610*lk/2}" y="{oy+610*lk+16}" text-anchor="middle" font-size="11" fill="{DIM}">sintra 610 × 610 (2 ft × 2 ft)</text>')
for x, y, w, h, name in L:
    s.raw(f'<rect x="{ox+x*lk}" y="{oy+y*lk}" width="{w*lk}" height="{h*lk}" fill="#f3efe2" stroke="{INK}" stroke-width="1.3"/>')
    if name:
        s.raw(f'<text x="{ox+(x+w/2)*lk}" y="{oy+(y+h/2)*lk+4}" text-anchor="middle" font-size="10.5" fill="{INK}">{esc(name)}</text>')
s.raw(f'<text x="{ox+4}" y="{oy+(205+72)*lk}" font-size="9.5" fill="{INK}">8 poste + 3 FP</text>')
for i in range(2):
    x0, y0 = 220 + i * 60, 290
    s.raw(f'<polygon points="{ox+x0*lk},{oy+(y0+141)*lk} {ox+(x0+51)*lk},{oy+(y0+141)*lk} {ox+(x0+51)*lk},{oy+y0*lk}" fill="#f3efe2" stroke="{INK}" stroke-width="1.3"/>')
s.raw(f'<text x="{ox+250*lk}" y="{oy+450*lk}" text-anchor="middle" font-size="10" fill="{INK}">2 paa</text>')
steps = [
    '<b>Gamit:</b> sintra 5 mm (2×2 ft), cutter + steel ruler, drill (Ø 2, 3, 3.5, 6, 8, 10), liha, Mighty Bond o rugby, hot glue, M3 turnilyo + nut, 4 wood screw (para sa takip).',
    'Gupitin ang lahat ng piraso (pahina 1–5). Hiwain nang ilang beses ang sintra bago baliin; liha ang gilid.',
    'Butasan ang front panel (p.1). Ikabit ang TFT, idikit ang RC522, idikit ang lalagyan ng fingerprint at isuksok ang AS608.',
    'Ikabit ang Mega, breadboard (may ESP32) at microSD sa back panel (p.2).',
    'Idikit ang ITAAS at IBABANG pader sa back panel, tapos ang KALIWA at KANAN sa pagitan nila. Gamitin ang front panel bilang gabay para kuwadrado.',
    'Idikit ang 4 na poste sa loob ng kanto. Butasan ang mga port sa pader <b>pagkatapos</b> i-test fit ang Mega at ESP32 (p.3–4).',
    'Ilagay ang buzzer sa itaas na pader. Ikabit ang mga wire (tingnan ang wiring schematic).',
    'Isara ang front panel gamit ang 4 na turnilyo sa kanto. Idikit ang 2 paa sa likod kung sa mesa ilalagay.',
    'Label: sulatan o lagyan ng sticker ang "CAMP OF COFFEE", "TAP CARD" (bilog sa RFID) at "PLACE FINGER".',
]
s.raw(f'<foreignObject x="570" y="96" width="{PAGE_W-600}" height="{PAGE_H-140}"><div xmlns="http://www.w3.org/1999/xhtml" class="side"><table><tr><th>Piraso</th><th>Laki (mm)</th><th>Ilan</th></tr>'
      + ''.join(f'<tr><td>{a}</td><td>{b}</td><td>{c}</td></tr>' for a, b, c in [
          ('Front panel', '200 × 200', '1'), ('Back panel', '200 × 200', '1'), ('Itaas / ibaba', '200 × 62', '2'),
          ('Kaliwa / kanan', '190 × 62', '2'), ('Poste strip', '10 × 62', '8'), ('FP gilid', '15 × 50', '2'),
          ('FP ibaba', '34 × 15', '1'), ('Paa', 'tatsulok 51 × 141', '2')])
      + '</table><ol>' + ''.join(f'<li>{x}</li>' for x in steps) + '</ol></div></foreignObject>')
pages.append(('06_cut_list_steps', s.page()))

CSS = '''<style>@page{size:1123px 794px;margin:0}html,body{margin:0}svg{display:block}
.side{font:12px 'Segoe UI',Arial,sans-serif;color:#1d2110}.side table{border-collapse:collapse;width:100%;margin-bottom:10px}
.side th{background:#2b3117;color:#fff;text-align:left;padding:5px 6px;font-size:11px}.side td{border-bottom:1px solid #ddd;padding:5px 6px;vertical-align:top}
.side td:first-child{font-weight:700;color:#c62828}.side ul,.side ol{padding-left:18px;margin:6px 0}.side li{margin:0 0 6px;line-height:1.4}
.pg{page-break-after:always}</style>'''
for name, svg in pages:
    with open(os.path.join(out, name + '.html'), 'w', encoding='utf8') as f:
        f.write(f'<!DOCTYPE html><html><head><meta charset="utf-8">{CSS}</head><body>{svg}</body></html>')
with open(os.path.join(out, 'all.html'), 'w', encoding='utf8') as f:
    f.write(f'<!DOCTYPE html><html><head><meta charset="utf-8">{CSS}</head><body>' + ''.join(f'<div class="pg">{svg}</div>' for _, svg in pages) + '</body></html>')
print('\n'.join(n for n, _ in pages))
