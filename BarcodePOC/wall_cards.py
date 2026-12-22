from pathlib import Path
from reportlab.graphics.barcode import qrencoder
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.pdfgen.canvas import Canvas


def grid(name):
    qr = qrencoder.QRCode(2, qrencoder.QRErrorCorrectLevel.M)
    qr.addData("https://example.org/#" + name)
    qr.make()
    return ["".join("1" if qr.isDark(y,x) else "0" for x in range(25)) for y in range(25)]


def make():
    path = Path(__file__).parent / "output/pdf/Cockpit-Wall-Targets-A4.pdf"
    page = Canvas(str(path), pagesize=A4, invariant=True)
    page.setTitle("Cockpit wall targets")
    for name, wall in (("A","Front wall"),("B","Left wall")):
        page.setFont("Helvetica-Bold", 22)
        page.drawCentredString(105*mm, 274*mm, name + "   " + wall)
        # 155 mm of ink and four white modules all around fit on a 210 mm page.
        pattern = page.beginPath()
        for y,row in enumerate(grid(name)):
            for x,color in enumerate(row):
                if color=="1":
                    pattern.rect((27.5+x*6.2)*mm, (71+(24-y)*6.2)*mm, 6.2*mm, 6.2*mm)
        page.drawPath(pattern,stroke=0,fill=1)
        page.setFont("Helvetica",11)
        page.drawCentredString(105*mm,36*mm,"Print at actual size (100%). Black square width 155 mm.")
        page.setLineWidth(.8)
        page.line(55*mm,23*mm,155*mm,23*mm)
        for x in (55,155): page.line(x*mm,21.5*mm,x*mm,24.5*mm)
        page.setFont("Helvetica",9)
        page.drawCentredString(105*mm,17*mm,"100 mm")
        page.showPage()
    page.save()


if __name__=="__main__":
    make()
