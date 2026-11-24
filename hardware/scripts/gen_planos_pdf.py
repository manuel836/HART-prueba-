"""gen_planos_pdf.py — Compila ../planos_hart_diy_v2.pdf (carta)."""
import io, json
from reportlab.lib.pagesizes import letter
from reportlab.pdfgen import canvas
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import Table, TableStyle, Paragraph, SimpleDocTemplate, Spacer
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.lib import colors
from pypdf import PdfReader, PdfWriter, PageObject, Transformation

pdfmetrics.registerFont(TTFont('DV', '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('DVB', '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'))
from reportlab.pdfbase.pdfmetrics import registerFontFamily
registerFontFamily('DV', normal='DV', bold='DVB', italic='DV', boldItalic='DVB')
LW, LH = letter
FOOT = 'Comunicador HART DIY v2.0 (todo en uno) · módem HART por software en ESP32 · 2026-11-24'
PCB = json.load(open('../pcb_ruteada.json'))
STS = PCB['stats']

def cover():
    from reportlab.graphics.shapes import Drawing, Rect, String, Line, Polygon
    buf = io.BytesIO()
    doc = SimpleDocTemplate(buf, pagesize=letter, leftMargin=17 * mm, rightMargin=17 * mm, topMargin=14 * mm, bottomMargin=14 * mm)
    ss = getSampleStyleSheet()
    T = ParagraphStyle('T', parent=ss['Normal'], fontName='DVB', fontSize=20, leading=25)
    ST = ParagraphStyle('ST', parent=ss['Normal'], fontName='DV', fontSize=10.8, leading=14)
    H = ParagraphStyle('H', parent=ss['Normal'], fontName='DVB', fontSize=12, leading=15, spaceBefore=5)
    B = ParagraphStyle('B', parent=ss['Normal'], fontName='DV', fontSize=9.0, leading=11.6, leftIndent=10, bulletIndent=0)
    R = ParagraphStyle('R', parent=B, textColor=colors.HexColor('#b00020'), fontName='DVB', fontSize=10.5, leftIndent=0)
    story = [Paragraph('Comunicador HART DIY v2.0 — todo en uno', T), Spacer(1, 2),
             Paragraph('Lee y (con candados) escribe transmisores HART desde el teléfono con un ESP32, sin módem HART. '
                       'La misma baquelita alimenta el transmisor desde un power bank o una fuente externa, trae la '
                       'resistencia de 250 Ω integrada, mide mA y voltaje, y también se conecta en paralelo a un lazo vivo.', ST),
             Spacer(1, 8)]
    dw = Drawing(182 * mm, 32 * mm)
    boxes = [('Power bank', 'o fuente 24 V', '→ USB / J3'), ('24 V + 250 Ω', 'relevador K1', 'medición mA/V'),
             ('Front-end', 'HART FSK', '1200/2200 Hz'), ('ESP32', 'módem por', 'software'), ('Teléfono', 'WiFi / USB', 'Claude Code')]
    for i, (a, b, c_) in enumerate(boxes):
        x = i * 37 * mm
        dw.add(Rect(x, 2 * mm, 31 * mm, 27 * mm, rx=3 * mm, ry=3 * mm, fillColor=colors.white, strokeWidth=1.2))
        for j, t in enumerate((a, b, c_)):
            dw.add(String(x + 15.5 * mm, (20 - j * 6.3) * mm, t, fontName='DVB' if j == 0 else 'DV', fontSize=8.8, textAnchor='middle'))
        if i < 4:
            xa = x + 31.5 * mm
            dw.add(Line(xa, 15.5 * mm, xa + 5 * mm, 15.5 * mm, strokeWidth=1.2))
            dw.add(Polygon([xa + 5.3 * mm, 15.5 * mm, xa + 3.5 * mm, 16.8 * mm, xa + 3.5 * mm, 14.2 * mm], fillColor=colors.black))
    story += [dw, Spacer(1, 6), Paragraph('Modos (sin resistencia externa en ninguno)', H)]
    for t in ['<b>ALIMENTAR</b>: el power bank (5 V por el USB del ESP32) se eleva a 24 V; la placa alimenta al transmisor '
              'a través de 240 Ω + shunt de 10 Ω, limita la corriente a ~31 mA y la mide.',
              '<b>FUENTE EXT</b>: tu fuente de 24 V (20–30 V) entra por J3; OR de diodos con el elevador.',
              '<b>LAZO</b>: relevador en reposo; la placa queda en paralelo con un lazo vivo que ya tiene fuente y '
              'resistencia. Si detecta voltaje o corriente en bornes se niega a alimentar.',
              '<b>4 HILOS</b>: transmisor con salida activa (mA+ a LAZO+, mA− a COM, JP2 puesto).']:
        story.append(Paragraph(t, B, bulletText='•'))
    story.append(Paragraph('Verificado (simulación y pruebas; ver hardware/sim, tools/ y tests/)', H))
    for t in ['Ruta HART completa en ngspice: carga vista por el transmisor 247 Ω (LAZO), 290 Ω (ALIMENTAR), 247 Ω (4 HILOS); '
              'en el ADC llegan 655 / 750 / 659 mVpp por cada 1 mApp del transmisor (la portadora se detecta desde ≈ 100 mVpp en el lazo).',
              'Etapa de 24 V: 21.3 / 18.6 / 15.9 V en bornes a 4 / 12 / 20 mA (14.0 V a 20 mA con TIP31C de β bajo); corto en bornes '
              '≈ 31 mA y 0.4–0.9 W en Q1 sin disipador; rizo del elevador −56 dB a 1.2 kHz.',
              'Firmware (núcleo portable): 136 verificaciones en PC: demodulador con ruido, hum y desvíos de reloj; escritura con '
              'candados (interruptor físico, identificación, confirmación en 2 pasos, modo experto); ajuste 4-20 mA asistido; '
              'enclavamientos de la alimentación de lazo.',
              f'PCB de una cara {STS["board_mm"][0]:.0f} × {STS["board_mm"][1]:.0f} mm con plano de tierra: conectividad verificada '
              f'contra el netlist, DRC sin violaciones (separación mínima {STS["min_gap_mm"]:.2f} mm), {STS["jumpers"]} puentes de alambre.']:
        story.append(Paragraph(t, B, bulletText='•'))
    story.append(Paragraph('Contenido', H))
    for t in ['1. Portada  ·  2. Esquemático hoja 1: front-end HART  ·  3. Esquemático hoja 2: 24 V, relevador y medición',
              '4. PCB: cobre a escala 1:1 para planchado  ·  5. PCB: montaje  ·  6. Conexión en los 4 modos  ·  7. Lista de materiales']:
        story.append(Paragraph(t, B))
    story.append(Spacer(1, 7))
    safety = [Paragraph('SEGURIDAD — léelo antes de conectar', R)] + [Paragraph(t, B, bulletText='•') for t in [
        'Herramienta de taller NO certificada: nunca en áreas clasificadas ni del lado de campo de barreras intrínsecamente seguras.',
        'En planta: modo LAZO, con SW1-2 ARMAR 24V en OFF, con autorización y aviso a operación, empezando en ESCUCHA.',
        'Escribir (rangos, unidades, cero, corriente fija, ajuste 4-20 mA) cambia lo que ve el proceso: SW1-1 ESCRITURA en OFF '
        'salvo cuando de verdad vayas a escribir; en un lazo vivo, lazo en manual o bypass autorizado.',
        'Alimenta el ESP32 con un power bank (equipo flotante). Si usas laptop por USB, desconéctala del cargador.']]
    tb = Table([[x] for x in safety], colWidths=[180 * mm])
    tb.setStyle(TableStyle([('BOX', (0, 0), (-1, -1), 1.5, colors.HexColor('#b00020')), ('LEFTPADDING', (0, 0), (-1, -1), 8),
                            ('TOPPADDING', (0, 0), (-1, -1), 2), ('BOTTOMPADDING', (0, 0), (-1, -1), 2)]))
    story.append(tb)
    doc.build(story, onFirstPage=lambda c, d: (c.setFont('DV', 7.5), c.drawString(17 * mm, 7 * mm, FOOT)))
    buf.seek(0)
    pages = PdfReader(buf).pages
    assert len(pages) == 1, 'la portada no cabe en una hoja'
    return pages[0]

def fit(src_pdf, landscape_page=True, margin=10 * mm, title=None):
    page = PdfReader(src_pdf).pages[0]
    w, h = float(page.mediabox.width), float(page.mediabox.height)
    PW, PH = (LH, LW) if landscape_page else (LW, LH)
    top = 13 * mm if title else 0
    s = min((PW - 2 * margin) / w, (PH - 2 * margin - top) / h)
    out = PageObject.create_blank_page(width=PW, height=PH)
    tx, ty = (PW - w * s) / 2, (PH - top - h * s) / 2
    out.merge_transformed_page(page, Transformation().scale(s).translate(tx, ty))
    if title:
        buf = io.BytesIO(); c = canvas.Canvas(buf, pagesize=(PW, PH))
        c.setFont('DVB', 13); c.drawString(margin, PH - 11 * mm, title)
        c.setFont('DV', 7.5); c.drawString(margin, 5 * mm, FOOT)
        c.showPage(); c.save(); buf.seek(0)
        out.merge_page(PdfReader(buf).pages[0])
    return out

def bom_pages():
    buf = io.BytesIO()
    doc = SimpleDocTemplate(buf, pagesize=letter, leftMargin=13 * mm, rightMargin=13 * mm, topMargin=13 * mm, bottomMargin=13 * mm)
    ss = getSampleStyleSheet()
    st = ParagraphStyle('t', parent=ss['Normal'], fontName='DV', fontSize=7.3, leading=8.8)
    h = ParagraphStyle('h', parent=ss['Normal'], fontName='DVB', fontSize=13, leading=17)
    rows = open('../BOM_resumen.md', encoding='utf-8').read().splitlines()
    t1, t2, notes = [], [], []
    cur = t1
    for l in rows:
        if l.startswith('| Cant. | Otros'): cur = t2; continue
        if l.startswith('|') and not l.startswith('|---') and not l.startswith('| Cant.'):
            cur.append([Paragraph(x.strip(), st) for x in l.strip('|').split('|')])
        elif l and not l.startswith('#') and not l.startswith('|'):
            notes.append(Paragraph(l.replace('**', ''), st))
    story = [Paragraph('7. Lista de materiales', h), Spacer(1, 3)]
    hdr = [Paragraph(x, st) for x in ('Cant.', 'Referencias', 'Valor', 'Descripción', 'MXN c/u')]
    tb = Table([hdr] + t1, colWidths=[11 * mm, 34 * mm, 21 * mm, 112 * mm, 12 * mm], repeatRows=1)
    tb.setStyle(TableStyle([('GRID', (0, 0), (-1, -1), 0.3, colors.grey), ('BACKGROUND', (0, 0), (-1, 0), colors.HexColor('#e8e8e8')),
                            ('VALIGN', (0, 0), (-1, -1), 'TOP'), ('TOPPADDING', (0, 0), (-1, -1), 1.2), ('BOTTOMPADDING', (0, 0), (-1, -1), 1.2)]))
    story += [tb, Spacer(1, 6)]
    hdr2 = [Paragraph(x, st) for x in ('Cant.', 'Otros materiales', 'MXN c/u')]
    tb2 = Table([hdr2] + t2, colWidths=[11 * mm, 167 * mm, 12 * mm])
    tb2.setStyle(TableStyle([('GRID', (0, 0), (-1, -1), 0.3, colors.grey), ('BACKGROUND', (0, 0), (-1, 0), colors.HexColor('#e8e8e8'))]))
    story += [tb2, Spacer(1, 6)] + [x for n in notes for x in (n, Spacer(1, 3))]
    doc.build(story, onFirstPage=lambda c, d: (c.setFont('DV', 7.5), c.drawString(13 * mm, 6 * mm, FOOT)),
              onLaterPages=lambda c, d: (c.setFont('DV', 7.5), c.drawString(13 * mm, 6 * mm, FOOT)))
    buf.seek(0); return PdfReader(buf).pages

w = PdfWriter()
w.add_page(cover())
w.add_page(fit('../esquematico_1.pdf', True, title='2. Esquemático, hoja 1: front-end HART (aislado en DC)'))
w.add_page(fit('../esquematico_2.pdf', True, title='3. Esquemático, hoja 2: 24 V desde el power bank, relevador de modo y medición'))
w.add_page(PdfReader('../pcb_cobre_1a1.pdf').pages[0])          # escala 1:1: NO escalar
w.add_page(PdfReader('../pcb_montaje.pdf').pages[0])
w.add_page(fit('../conexiones_v2.pdf', True, title='6. Conexión en los 4 modos (ninguno necesita resistencia externa)'))
for p in bom_pages(): w.add_page(p)
w.add_metadata({'/Title': 'Comunicador HART DIY v2.0 — Planos', '/Author': 'Generado con Claude'})
w.write('../planos_hart_diy_v2.pdf')
print('ok', len(w.pages), 'páginas')
