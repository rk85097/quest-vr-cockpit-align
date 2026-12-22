"""Regenerate the A4 sheets directly from the two 25 x 25 reader patterns."""
from pathlib import Path
import re
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.pdfgen.canvas import Canvas

root = Path(__file__).resolve().parents[1]
source = (root / "BarcodePOC/android/CardCorners.java").read_text(encoding="utf-8")
dest = root / "print"


def draw(sheet, name):
    array = re.search(r"String\[\]\s+" + name + r"\s*=\s*\{(.*?)\};", source, re.S)
    rows = re.findall(r'"([01]{25})"', array[1])
    if len(rows) != 25:
        raise ValueError("Unexpected reader pattern")
    sheet.setFillGray(.28)
    sheet.setFont("Helvetica-Bold", 10)
    sheet.drawCentredString(105*mm, 279*mm, "V R   C O C K P I T   A L I G N")
    sheet.setFillGray(0)
    sheet.setFont("Helvetica-Bold", 42)
    sheet.drawCentredString(105*mm, 259*mm, "CARD " + name)
    # 25 modules x 6.2 mm, with at least four blank modules on every side.
    pattern = sheet.beginPath()
    for y, row in enumerate(rows):
        for x, value in enumerate(row):
            if value == "1":
                pattern.rect((27.5+x*6.2)*mm, (71+(24-y)*6.2)*mm, 6.2*mm, 6.2*mm)
    sheet.drawPath(pattern, stroke=0, fill=1)
    sheet.setFont("Helvetica-Bold", 12)
    sheet.drawCentredString(105*mm, 36*mm, "Print on A4 at actual size (100%). Turn off Fit to page.")
    sheet.setFont("Helvetica", 10)
    sheet.drawCentredString(105*mm, 29.5*mm, "The black square must measure 155 mm across. Keep the white border.")
    sheet.setLineWidth(.75)
    sheet.line(55*mm, 20*mm, 155*mm, 20*mm)
    for x in (55, 155):
        sheet.line(x*mm, 18.5*mm, x*mm, 21.5*mm)
    sheet.setFont("Helvetica-Bold", 9)
    sheet.drawCentredString(105*mm, 14*mm, "100 mm")
    sheet.showPage()


if __name__ == "__main__":
    dest.mkdir(exist_ok=True)
    for cards, file in [("A","Cockpit-QR-A.pdf"), ("B","Cockpit-QR-B.pdf"), ("AB","Cockpit-Wall-Targets-A4.pdf")]:
        pdf = Canvas(str(dest / file), pagesize=A4, invariant=True)
        pdf.setTitle("VR Cockpit Align | " + ("Cards A and B" if cards == "AB" else "Card " + cards))
        pdf.setAuthor("VR Cockpit Align")
        for card in cards:
            draw(pdf, card)
        pdf.save()
