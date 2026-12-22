from pathlib import Path

from reportlab.graphics.barcode import qrencoder
from reportlab.lib.pagesizes import A4, landscape
from reportlab.lib.units import mm
from reportlab.pdfgen.canvas import Canvas


def make_cards():
    destination = Path(__file__).parent / "output" / "pdf" / "Cockpit-QR-Cards-A-and-B.pdf"
    destination.parent.mkdir(parents=True, exist_ok=True)
    width, height = landscape(A4)
    page = Canvas(str(destination), pagesize=(width, height), invariant=True)
    page.setTitle("Cockpit QR test cards A and B")
    page.setDash(3, 5)
    page.setStrokeGray(0.7)
    page.line(width / 2, 8 * mm, width / 2, height - 8 * mm)
    page.setDash()
    for index, name in enumerate(("A", "B")):
        center = width * (0.25 + 0.5 * index)
        lower = 67 * mm
        size = 90 * mm
        left = center - size / 2
        qr = qrencoder.QRCode(2, qrencoder.QRErrorCorrectLevel.M)
        qr.addData("https://example.org/#" + name)
        qr.make()
        count = qr.getModuleCount()
        cell = size / count
        page.setFillGray(0)
        page.setFont("Helvetica-Bold", 28)
        page.drawCentredString(center, 179 * mm, "Card " + name)
        grid = page.beginPath()
        for row in range(count):
            for col in range(count):
                if qr.isDark(row, col):
                    grid.rect(left + col * cell, lower + (count - row - 1) * cell, cell, cell)
        page.drawPath(grid, stroke=0, fill=1)
        page.setFont("Helvetica", 11)
        page.drawCentredString(center, 45 * mm, "Cockpit QR test  /  " + name)
        page.setFont("Helvetica", 9)
        page.drawCentredString(center, 34 * mm, "Print at 100%. Cut on the center line.")
        page.drawCentredString(center, 28 * mm, "Mount the two cards back-to-back.")
        page.setStrokeGray(0)
        for dx in [-25, 25]:
            page.line(center + dx*mm, 17*mm, center + dx*mm, 19*mm)
        page.line(center - 25*mm, 18*mm, center + 25*mm, 18*mm)
        page.drawCentredString(center, 12 * mm, "50 mm")
    page.showPage()
    page.save()
    print(destination)


if __name__ == "__main__":
    make_cards()
