# -*- coding: utf-8 -*-
"""Сборка печатной брошюры A5 из руководства по эксплуатации.

Сценарий «печатаем на альбомном A4, скрепляем скрепкой по центру, сгиб — книжечка A5»:
страницы исходного docx (A4 книжной ориентации) раскладываются вкладкой
(saddle stitch) — по две на листе A4 альбомной ориентации, в порядке, при котором
после печати «двусторонне, переворот по длинному краю» и сгиба стопы пополам
страницы идут по возрастанию.

Запуск из корня репозитория:  python scripts/build_booklet.py
Перед запуском соберите docx: python scripts/build_manual.py

Как печатать результат (docs/руководство_по_эксплуатации_брошюра_A4.pdf):
  1. Двусторонняя печать, переворот по длинному краю, масштаб «реальный размер» (100 %).
  2. Стопу согнуть пополам, скрепить скрепкой (или сшить) по линии сгиба.

Зависимости: python-docx (сборка docx), pywin32 (экспорт docx в PDF через
установленный Microsoft Word), pypdf (раскладка вкладкой). Работает только на
Windows с установленным Microsoft Word.
"""
import math
import os
import tempfile

from pypdf import PdfReader, PdfWriter, Transformation
from pypdf._page import PageObject
import win32com.client

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCX_PATH = os.path.join(ROOT, "docs", "руководство_по_эксплуатации.docx")
BOOKLET_PATH = os.path.join(ROOT, "docs", "руководство_по_эксплуатации_брошюра_A4.pdf")

# лист бумаги результата: A4 альбомной ориентации, пункты PDF (72/дюйм)
SHEET_W = 841.89  # 297 мм
SHEET_H = 595.28  # 210 мм


def docx_to_pdf(docx_path, pdf_path):
    """Экспортирует docx в PDF через Microsoft Word (COM), сохраняя верстку 1:1."""
    word = win32com.client.DispatchEx("Word.Application")
    try:
        word.Visible = False
        word.DisplayAlerts = 0
        doc = word.Documents.Open(docx_path, False, True)  # ReadOnly = True
        try:
            # wdExportFormatPDF=17, без открытия в Word, печать как есть, весь документ
            doc.ExportAsFixedFormat(pdf_path, 17, False, 0, 0)
        finally:
            doc.Close(0)  # wdDoNotSaveChanges
    finally:
        word.Quit()


def booklet_order(page_count):
    """Порядок страниц вкладкой: возвращает список кортежей (левая, правая) —
    0-базные номера страниц-источников для лицевой и оборотной стороны каждого
    листа, начиная с первого (обложка справа). Пустые позиции — None."""
    sheets = math.ceil(page_count / 4)  # страниц в тетради — кратное 4
    total = sheets * 4
    order = []
    for sheet in range(sheets):
        # лицо листа: слева — страница с конца, справа — следующая с начала
        order.append((total - 2 * sheet - 1, 2 * sheet))
        # оборот: продолжение с начала слева, продолжение с конца справа
        order.append((2 * sheet + 1, total - 2 * sheet - 2))
    return order, total


def build_booklet():
    if not os.path.exists(DOCX_PATH):
        raise SystemExit(f"Нет {DOCX_PATH} — сначала запустите python scripts/build_manual.py")

    tmp_pdf = os.path.join(tempfile.gettempdir(), "simple_clock_mod_manual_tmp.pdf")
    docx_to_pdf(DOCX_PATH, tmp_pdf)
    try:
        reader = PdfReader(tmp_pdf)
        source = reader.pages
        page_count = len(source)
        order, total = booklet_order(page_count)

        writer = PdfWriter()
        for left_idx, right_idx in order:
            sheet = PageObject.create_blank_page(width=SHEET_W, height=SHEET_H)
            for idx, half_center_x in ((left_idx, SHEET_W * 0.25), (right_idx, SHEET_W * 0.75)):
                if idx >= page_count:  # добивочная пустая страница до кратности 4
                    continue
                page = source[idx]
                w, h = float(page.mediabox.width), float(page.mediabox.height)
                # вписать A4-страницу в половину листа (место страницы A5) без искажений
                scale = min(SHEET_W / 2 / w, SHEET_H / h)
                op = Transformation().scale(scale).translate(
                    half_center_x - w * scale / 2, SHEET_H / 2 - h * scale / 2)
                sheet.merge_transformed_page(page, op)
            writer.add_page(sheet)

        writer.add_metadata({
            "/Title": "Руководство по эксплуатации — брошюра A4 → A5",
            "/Creator": "simple_clock_mod scripts/build_booklet.py",
        })
        with open(BOOKLET_PATH, "wb") as f:
            writer.write(f)
    finally:
        if os.path.exists(tmp_pdf):
            os.remove(tmp_pdf)

    print("OK:", BOOKLET_PATH, "-", os.path.getsize(BOOKLET_PATH), "bytes",
          f"({page_count} страниц docx -> {len(order) // 2} листов A4,"
          f" печать двусторонняя, {len(order)} сторон)")


if __name__ == "__main__":
    build_booklet()
