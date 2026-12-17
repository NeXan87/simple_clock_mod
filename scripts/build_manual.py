# -*- coding: utf-8 -*-
"""Генератор руководства по эксплуатации simple_clock_mod в формате docx.

Запуск из корня репозитория:  python scripts/build_manual.py
Результат:                    docs/руководство_по_эксплуатации.docx
"""
import os

from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.opc.constants import RELATIONSHIP_TYPE as RT
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOC_PATH = os.path.join(ROOT, "docs", "руководство_по_эксплуатации.docx")


def _validate_table_data(headers, rows, widths_cm, center_cols):
    column_count = len(headers)
    if column_count == 0:
        raise ValueError("A table must have at least one header")
    for row_index, row in enumerate(rows, start=1):
        if len(row) != column_count:
            raise ValueError(
                f"Table row {row_index} has {len(row)} cells; expected {column_count}"
            )
    if widths_cm is not None and len(widths_cm) != column_count:
        raise ValueError(
            f"Table has {column_count} columns but {len(widths_cm)} column widths"
        )
    if center_cols is not None and any(index < 0 or index >= column_count for index in center_cols):
        raise ValueError(f"Centered column indexes must be in range 0..{column_count - 1}")


def build_manual():
    doc = Document()

    # --- стили документа: Calibri, чёрные заголовки ---
    normal = doc.styles["Normal"]
    normal.font.name = "Calibri"
    normal.font.size = Pt(11)
    normal.element.rPr.rFonts.set(qn("w:eastAsia"), "Calibri")
    normal.paragraph_format.line_spacing = 1.0
    for name, size in (("Heading 1", 18), ("Heading 2", 15), ("Heading 3", 13)):
        style = doc.styles[name]
        style.font.name = "Calibri"
        style.font.size = Pt(size)
        style.font.color.rgb = RGBColor(0, 0, 0)
        style.element.rPr.rFonts.set(qn("w:eastAsia"), "Calibri")
    doc.styles["Heading 2"].paragraph_format.space_after = Pt(6)  # интервал под заголовками разделов
    doc.styles["Heading 3"].paragraph_format.space_after = Pt(6)  # интервал под подразделами

    # --- поля страницы: верхнее 2 см, левое 3 см, правое 1,5 см, нижнее 2 см ---
    section = doc.sections[0]
    section.top_margin = Cm(2)
    section.left_margin = Cm(3)
    section.right_margin = Cm(1.5)
    section.bottom_margin = Cm(2)

    # --- нумерация страниц: поле PAGE внизу по центру; титульный лист без номера ---
    section.different_first_page_header_footer = True
    footer_par = section.footer.paragraphs[0]
    footer_par.alignment = WD_ALIGN_PARAGRAPH.CENTER
    page_run = footer_par.add_run()
    fld_begin = OxmlElement("w:fldChar")
    fld_begin.set(qn("w:fldCharType"), "begin")
    instr = OxmlElement("w:instrText")
    instr.set(qn("xml:space"), "preserve")
    instr.text = "PAGE"
    fld_end = OxmlElement("w:fldChar")
    fld_end.set(qn("w:fldCharType"), "end")
    page_run._r.append(fld_begin)
    page_run._r.append(instr)
    page_run._r.append(fld_end)


    def add_heading(text, level=1):
        # level 1 — раздел (Heading 2), level 2 — подраздел (Heading 3);
        # Heading 1 зарезервирован за заголовком на титульном листе
        doc.add_heading(text, level + 1)


    def format_body_paragraph(par, alignment=WD_ALIGN_PARAGRAPH.JUSTIFY):
        par.alignment = alignment
        par.paragraph_format.space_before = Pt(10)
        par.paragraph_format.space_after = Pt(10)


    def add_paragraph(text="", bold=False, center=False, size=None):
        par = doc.add_paragraph()
        alignment = WD_ALIGN_PARAGRAPH.CENTER if center else WD_ALIGN_PARAGRAPH.JUSTIFY
        format_body_paragraph(par, alignment)
        run = par.add_run(text)
        run.bold = bold
        if size is not None:
            run.font.size = Pt(size)
        return par


    def add_hyperlink(par, url, text):
        """Добавляет в абзац кликабельную ссылку (в python-docx нет прямого API)."""
        r_id = par.part.relate_to(url, RT.HYPERLINK, is_external=True)
        link = OxmlElement("w:hyperlink")
        link.set(qn("r:id"), r_id)
        run = OxmlElement("w:r")
        r_pr = OxmlElement("w:rPr")
        color = OxmlElement("w:color")
        color.set(qn("w:val"), "0563C1")
        underline = OxmlElement("w:u")
        underline.set(qn("w:val"), "single")
        r_pr.append(color)
        r_pr.append(underline)
        run.append(r_pr)
        text_el = OxmlElement("w:t")
        text_el.set(qn("xml:space"), "preserve")
        text_el.text = text
        run.append(text_el)
        link.append(run)
        par._p.append(link)
        return par


    def set_cell_margins(t, top, left, bottom, right):
        """Поля ячеек таблицы в dxa (двадцатых пункта); прямого API в python-docx нет."""
        tbl_pr = t._tbl.tblPr
        cell_mar = OxmlElement("w:tblCellMar")
        for tag, value in (("top", top), ("left", left), ("bottom", bottom), ("right", right)):
            side = OxmlElement("w:" + tag)
            side.set(qn("w:w"), str(value))
            side.set(qn("w:type"), "dxa")
            cell_mar.append(side)
        look = tbl_pr.find(qn("w:tblLook"))
        if look is not None:
            look.addprevious(cell_mar)  # порядок дочерних tblPr: tblCellMar до tblLook
        else:
            tbl_pr.append(cell_mar)


    def set_table_width_100(t):
        """Ширина таблицы 100% рабочей области (w:tblW pct 5000); прямого API в python-docx нет."""
        tbl_pr = t._tbl.tblPr
        tbl_w = tbl_pr.find(qn("w:tblW"))
        if tbl_w is None:
            tbl_w = OxmlElement("w:tblW")
            anchor = None  # порядок дочерних tblPr: tblW до tblLayout/tblCellMar/tblLook
            for tag in ("w:tblLayout", "w:tblCellMar", "w:tblLook"):
                anchor = tbl_pr.find(qn(tag))
                if anchor is not None:
                    break
            if anchor is not None:
                anchor.addprevious(tbl_w)
            else:
                tbl_pr.append(tbl_w)
        tbl_w.set(qn("w:w"), "5000")  # 5000 пятидесятых процента = 100 %
        tbl_w.set(qn("w:type"), "pct")


    def add_bullet_list(items):
        for item in items:
            par = doc.add_paragraph(item, style="List Bullet")
            format_body_paragraph(par)


    def add_numbered_list(items):
        for item in items:
            par = doc.add_paragraph(item, style="List Number")
            format_body_paragraph(par)


    def add_table(headers, rows, widths_cm=None, center_cols=None):
        rows = tuple(rows)
        _validate_table_data(headers, rows, widths_cm, center_cols)

        t = doc.add_table(rows=1, cols=len(headers))
        t.style = "Table Grid"
        set_table_width_100(t)  # ширина таблицы — 100% рабочей области
        # поля ячеек: верх/низ 0,1 см (57 dxa), слева/справа — штатные Word 108 dxa
        set_cell_margins(t, 57, 108, 57, 108)
        for i, txt in enumerate(headers):
            cell = t.rows[0].cells[i]
            cell.text = str(txt)
            cell.paragraphs[0].runs[0].bold = True
            cell.paragraphs[0].alignment = WD_ALIGN_PARAGRAPH.CENTER  # заголовки по центру горизонтали
        for row in rows:
            cells = t.add_row().cells
            for i, txt in enumerate(row):
                cells[i].text = str(txt)
        for row in t.rows:
            for cell in row.cells:
                cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
                for par in cell.paragraphs:
                    par.paragraph_format.space_before = Pt(0)
                    par.paragraph_format.space_after = Pt(0)
        if center_cols:  # тело: перечисленные колонки — горизонтально по центру
            for row in t.rows[1:]:
                for i, cell in enumerate(row.cells):
                    if i in center_cols:
                        for par in cell.paragraphs:
                            par.alignment = WD_ALIGN_PARAGRAPH.CENTER
        if widths_cm:
            # фиксированные ширины колонок, см (autofit off → tblLayout fixed)
            t.autofit = False
            for i, width in enumerate(widths_cm):
                t.columns[i].width = Cm(width)
            for row in t.rows:
                for i, width in enumerate(widths_cm):
                    row.cells[i].width = Cm(width)
        return t


    # --- титульный лист ---
    title = doc.add_heading("Часы на базе Arduino Nano", 1)
    title.alignment = WD_ALIGN_PARAGRAPH.CENTER
    title.runs[0].font.size = Pt(22)
    add_paragraph("Руководство по эксплуатации", bold=True, center=True, size=16)
    link_par = add_paragraph(center=True)
    add_hyperlink(link_par, "https://github.com/NeXan87/simple_clock_mod",
              "github.com/NeXan87/simple_clock_mod")
    add_paragraph()
    # --- фото изделия: 100% ширины рабочей области, горизонтально по центру ---
    img_par = add_paragraph(center=True)
    img_par.add_run().add_picture(
        os.path.join(ROOT, "photos", "shtrih.jpg"),
        width=section.page_width - section.left_margin - section.right_margin)
    doc.add_page_break()

    # --- 1 Описание и работа ---
    add_heading("1 Описание и работа")
    add_heading("1.1 Назначение", 2)
    add_paragraph("Часы предназначены для отображения текущего времени и даты, температуры и "
      "влажности воздуха, атмосферного давления, а также для звуковой сигнализации "
      "по будильнику и расписанию рабочих смен. Изделие эксплуатируется в "
      "помещениях при питании от источника постоянного тока 7,5–12 В.")
    add_heading("1.2 Технические характеристики", 2)
    add_table(
        ["Параметр", "Значение"],
        [
            ("Напряжение питания", "7,5–12 В постоянного тока"),
            ("Защита цепи питания", "предохранитель 0,5 А"),
            ("Контроллер", "Arduino Nano (ATmega328P), 16 МГц, 32 КБ флеш, 2 КБ ОЗУ"),
            ("Индикация", "8-разрядный семисегментный светодиодный индикатор на драйвере "
                          "MAX7219; двоеточие — два светодиода с ШИМ"),
            ("Часы реального времени", "DS3231SN, шина I2C, адрес 0x68; при отсутствии "
                                       "питания время удерживает батарейка модуля RTC"),
            ("Память настроек", "EEPROM AT24C32 на модуле RTC, адрес 0x57: 22 параметра, "
                                "слот будильника, слот расписания"),
            ("Датчик температуры и влажности", "DHT22: −40…+80 °C; 0…100 %"),
            ("Датчик давления", "BMP280, шина I2C, адрес 0x76 или 0x77: 300…1100 гПа, "
                                "вывод в мм рт. ст."),
            ("Датчик освещённости", "фоторезистор на входе A3 — автоматическая яркость "
                                    "день/ночь"),
            ("Звуковой сигнализатор", "пассивный пьезоизлучатель"),
            ("Органы управления", "три тактовые кнопки UP, DOWN, SELECT"),
            ("Отладочный порт", "Serial, 115200 бод"),
        ],
        # ширины колонок, см: пропорции 5,19/11,31 растянуты до 100% ширины (сумма 17,09 см)
        widths_cm=(5.38, 11.71),
    )
    add_heading("1.3 Состав изделия", 2)
    add_table(
        ["Узел", "Компонент", "Подключение"],
        [
            ("Контроллер", "Arduino Nano (ATmega328P, 16 МГц)", "32 КБ flash, 2 КБ RAM"),
            ("Табло", "8-разрядный 7-сегментный индикатор на драйвере MAX7219",
             "SPI: MOSI D11, SCK D13, LOAD/CS D10"),
            ("RTC", "DS3231SN, модуль с EEPROM AT24C32", "I2C: SDA A4, SCL A5; RTC 0x68, EEPROM 0x57"),
            ("Датчик T/RH", "DHT22", "D8"),
            ("Датчик давления", "BMP280", "I2C, адрес 0x76 или 0x77"),
            ("Датчик освещённости", "фоторезистор, делитель 10 кОм, конденсатор 4,7 мкФ", "A3"),
            ("Секундные точки", "два светодиода двоеточия, ШИМ", "D5"),
            ("Зуммер", "пассивный пьезоизлучатель", "D9"),
            ("Кнопки", "три тактовые: UP (SW1), SELECT (SW2), DOWN (SW3), внешняя подтяжка "
                       "10 кОм к 5 В, RC-фильтр 100 нФ", "D2, D3, D4"),
            ("Питание", "7,5–12 В, предохранитель 0,5 А", "по схеме"),
        ],
        # ширины колонок, см: Узел и Подключение зафиксированы, Компонент — остаток рабочей ширины
        widths_cm=(3.44, 7.95, 5.7),
    )
    add_heading("1.4 Индикация", 2)
    add_bullet_list([
        "Главные разряды (левые четыре): в режиме часов — время ЧЧ:ММ; по кнопке "
        "DOWN или автоматически показывается дата ДД.ММ; в режимах настройки — "
        "редактируемое значение, мигает редактируемое поле.",
        "Дополнительные разряды 8888 (правые четыре): в режиме часов — автоматическая "
        "ротация температуры (°C), влажности (%) и давления (мм рт. ст., суффикс P) с "
        "периодом параметра Pr13; в режимах настройки — метки tIME, dAtE, ALAr, PrNN, "
        "StA1…ALE2.",
        "Секундные точки (двоеточие) мигают с привязкой к секунде RTC; яркости — "
        "параметры Pr08–Pr10.",
        "Десятичная точка DP четвёртого разряда — индикатор включённого будильника "
        "(в редакторе расписания — включённости текущего времени).",
        "Er вместо значения — ошибка опроса датчика (температура/влажность — DHT22, "
        "давление — BMP280); прочерки — данных ещё нет.",
    ])

    # --- 2 Использование по назначению ---
    add_heading("2 Использование по назначению")
    add_heading("2.1 Включение", 2)
    add_numbered_list([
        "Подключите источник питания 7,5–12 В постоянного тока.",
        "При подаче питания выполняется тест индикаторов (~2 с); при включённом "
        "динамике играется короткая мелодия-приветствие (до 1 с), после чего часы "
        "переходят в режим часов.",
        "Если время или дата сбились (например, при длительном отсутствии питания и "
        "разряженной батарейке RTC), установите их согласно п. 2.4.",
    ])
    add_heading("2.2 Органы управления", 2)
    add_paragraph("Управление — тремя кнопками UP, DOWN, SELECT. Драйвер кнопок различает "
      "следующие события:")
    add_table(
        ["Событие", "Описание"],
        [
            ("Клик", "нажатие и отпускание"),
            ("Удержание", "нажатие дольше 600 мс"),
            ("Импульсное удержание", "после удержания — шаг каждые 200 мс"),
            ("Мультиклик", "серия кликов, закрывается паузой 500 мс; различаются 1, 2 и 3 клика"),
        ],
        # ширины колонок, см: Событие зафиксировано, Описание — остаток рабочей ширины
        widths_cm=(4.69, 12.4),
    )
    add_paragraph("Успешное сохранение подтверждается бипом; настройки записываются в EEPROM и "
      "сохраняются при отключении питания.")
    add_heading("2.3 Режим часов", 2)
    add_table(
        ["Действие", "Результат"],
        [
            ("Клик UP", "время будильника ЧЧ:ММ и метка ALAr, 5 с (Pr19)"),
            ("Клик DOWN", "ручной показ даты ДД.ММ.ГГГГ, 5 с (Pr18); повторный клик во время "
                          "показа не продлевает его"),
            ("Автоматически", "дата ДД.ММ.ГГГГ каждую минуту на 30-й секунде, 3 с по умолчанию "
                              "(Pr20/Pr21)"),
            ("Клик/удержание UP или SELECT во время показа даты",
             "закрыть показ и обработать нажатие штатно"),
            ("Клик SELECT", "редактор расписания смен (п. 2.6)"),
            ("Двойной клик SELECT", "редактор будильника (п. 2.5)"),
            ("Тройной клик SELECT", "редактор параметров PrNN (п. 2.7)"),
            ("Удержание SELECT", "настройка времени и даты (п. 2.4)"),
            ("Любая кнопка при звонке", "глушит будильник"),
        ],
        # ширины колонок: Действие 35%, Результат — остаток рабочей ширины
        widths_cm=(5.98, 11.11),
    )
    add_heading("2.4 Настройка времени и даты", 2)
    add_bullet_list([
        "Вход — удержание SELECT в режиме часов. UP/DOWN (клик или импульсное "
        "удержание) — шаг ±1; клик SELECT — следующее поле: часы → минуты → день → "
        "месяц → год.",
        "Редактируемое поле мигает; на дополнительных разрядах метка tIME (время) "
        "или dAtE (дата).",
        "Выход — удержание SELECT: изменённые поля записываются в RTC (секунды "
        "обнуляются), подтверждение — бип.",
        "Таймаут бездействия 15 с — выход без записи.",
        "Дата проверяется по календарю: учитывается число дней в месяце и "
        "високосный год.",
    ])
    add_heading("2.5 Будильник", 2)
    add_paragraph("Показ времени будильника — клик UP в режиме часов: ЧЧ:ММ и метка ALAr "
      "(длительность — Pr19). Точка DP4 горит, пока будильник включён.")
    add_paragraph("Редактор времени будильника — вход двойным кликом SELECT:")
    add_table(
        ["Действие", "Результат"],
        [
            ("Клик UP / DOWN", "шаг ±1 по текущему полю"),
            ("Клик SELECT", "часы ↔ минуты"),
            ("Удержание UP / DOWN", "включение/выключение будильника (DP4, запись в EEPROM)"),
            ("Удержание SELECT", "сохранить время (бип) и выйти"),
            ("Таймаут 15 с", "выход без сохранения"),
        ],
        # ширины колонок: Действие 35%, Результат — остаток рабочей ширины
        widths_cm=(5.98, 11.11),
    )
    add_paragraph("Срабатывание: в минуту срабатывания запускается мелодия, играющая по кругу "
      "до заглушения. Любая кнопка глушит сигнал — в этот день он не повторяется; "
      "если сигнал не заглушить, он отключится сам через 10 минут. Пока открыт "
      "редактор будильника, срабатывание подавлено.")
    add_heading("2.6 Расписание смен", 2)
    add_paragraph("Расписание задаёт звуковые уведомления о начале смены, начале и конце обеда "
      "и окончании смены. Всего 11 редактируемых времён; в минуту срабатывания "
      "включённого времени играется мелодия-уведомление. Во время работы редактора "
      "уведомления подавлены.")
    add_paragraph("Редактор — вход одиночным кликом SELECT в режиме часов:")
    add_table(
        ["Действие", "Результат"],
        [
            ("Клик SELECT", "перебор времён по кругу (метка на 8888: StA1…ALE2)"),
            ("Удержание UP / DOWN", "вкл/выкл текущего времени (DP4, запись в EEPROM, бип) — "
                                    "работает в просмотре и в правке"),
            ("Удержание SELECT", "вход в правку выбранного времени"),
            ("Клик UP / DOWN (в правке)", "шаг ±1"),
            ("Клик SELECT (в правке)", "часы ↔ минуты"),
            ("Удержание SELECT (в правке)", "сохранить (бип) и вернуться к перебору"),
            ("Таймаут 15 с", "выход в режим часов"),
        ],
        # ширины колонок: Действие 35%, Результат — остаток рабочей ширины
        widths_cm=(5.98, 11.11),
    )
    add_paragraph("Слоты расписания и заводские времена (редактируются в редакторе):")
    add_table(
        ["Метка", "Назначение", "Заводское время"],
        [
            ("StA1", "начало смены 1", "07:00"),
            ("StA2", "начало смены 2", "08:00"),
            ("StA3", "начало смены 3", "00:00, выключено"),
            ("Lun1", "начало обеда", "12:00"),
            ("Lun2", "конец обеда", "12:30"),
            ("ShE1", "конец смены, будни кроме пятницы", "15:42"),
            ("ShE2", "конец смены, будни кроме пятницы", "16:42"),
            ("FrE1", "конец смены, пятница", "14:42"),
            ("FrE2", "конец смены, пятница", "15:42"),
            ("ALE1", "конец смены, все дни", "19:30"),
            ("ALE2", "конец смены, все дни", "20:30"),
        ],
        # ширины колонок: Метка 22,6%, Назначение 51%, Заводское время — остаток 26,4%
        widths_cm=(3.86, 8.72, 4.51),
    )

    add_heading("2.7 Параметры PrNN", 2)
    add_paragraph("Редактор параметров — вход тройным кликом SELECT в режиме часов. На главных "
      "разрядах отображается номер параметра «PrNN».")
    add_table(
        ["Действие", "Результат"],
        [
            ("Клик UP / DOWN (номер)", "выбор параметра по кругу Pr00…Pr21"),
            ("Клик SELECT (номер)", "переход к значению"),
            ("Клик UP / DOWN (значение)", "правка с шагом 1 или 5"),
            ("Клик SELECT (значение)", "назад к номеру без сохранения"),
            ("Удержание SELECT (значение)", "сохранить в EEPROM и применить (бип)"),
            ("Удержание SELECT (номер)", "выход из редактора"),
            ("Таймаут 15 с", "выход без сохранения"),
        ],
        # ширины колонок: Действие 35%, Результат — остаток рабочей ширины
        widths_cm=(5.98, 11.11),
    )
    add_paragraph("Заводской сброс: подтвердить значение Pr00 = 1 удержанием SELECT — все "
      "параметры, будильник и расписание смен возвращаются к заводским значениям.")
    add_paragraph("Список параметров:")
    add_table(
        ["Параметр", "Назначение", "Диапазон", "Заводское", "Шаг"],
        [
            ("Pr00", "заводской сброс настроек (служебный)", "0 / 1", "0", "1"),
            ("Pr01", "динамик (0 — выключен, 1 — включён)", "0…1", "1", "1"),
            ("Pr02", "анимация смены минуты на ЧЧ:ММ", "0…7", "2", "1"),
            ("Pr03", "анимация ротации на 8888", "0…7", "3", "1"),
            ("Pr04", "яркость индикаторов при ярком свете", "10…255", "255", "5"),
            ("Pr05", "яркость индикаторов в полной темноте", "10…255", "10", "5"),
            ("Pr06", "нижняя граница ADC «свет»", "0…1020", "40", "5"),
            ("Pr07", "верхняя граница ADC «темнота»", "0…1020", "800", "5"),
            ("Pr08", "пиковая яркость мигания секундных точек", "0…255", "20", "5"),
            ("Pr09", "яркость форс-режима точек", "0…255", "20", "5"),
            ("Pr10", "ночная яркость точек", "0…255", "5", "5"),
            ("Pr11", "яркость табло днём", "1…15", "15", "1"),
            ("Pr12", "яркость табло ночью", "1…15", "3", "1"),
            ("Pr13", "период ротации 8888, с", "1…99", "4", "1"),
            ("Pr14", "задержка подтверждения день/ночь, с", "1…99", "1", "1"),
            ("Pr15", "часовой пояс, часов от UTC", "−12…+14", "+3", "1"),
            ("Pr16", "период опроса DHT22, с", "2…99", "10", "1"),
            ("Pr17", "период опроса BMP280, с", "1…99", "10", "1"),
            ("Pr18", "длительность показа даты, с", "1…99", "5", "1"),
            ("Pr19", "длительность показа времени будильника, с", "1…99", "5", "1"),
            ("Pr20", "автоматический показ даты (0 — выкл., 1 — вкл.)", "0…1", "1", "1"),
            ("Pr21", "длительность автоматического показа даты, с", "1…10", "3", "1"),
        ],
        # ширины колонок: Параметр 12,5%, Назначение — остаток 54,5%, Диапазон/Заводское/Шаг — по 11%
        widths_cm=(2.14, 9.31, 1.88, 1.88, 1.88),
        # колонки Параметр, Диапазон, Заводское, Шаг — горизонтально по центру
        center_cols=(0, 2, 3, 4),
    )
    add_paragraph("Эффекты анимаций перехода цифр выбираются параметрами Pr02 (смена минуты на "
      "главных разрядах) и Pr03 (ротация блока 8888):")
    add_table(
        ["Код", "Эффект", "Описание"],
        [
            ("0", "NONE", "без анимации — кадр меняется мгновенно"),
            ("1", "BLINK", "попеременное мигание старого и нового содержимого"),
            ("2", "ROLL_UP", "прокрутка вверх: старое уходит вверх, новое входит снизу"),
            ("3", "ROLL_DOWN", "прокрутка вниз: старое уходит вниз, новое входит сверху"),
            ("4", "TWIST_FILL", "новое значение заполняет сегменты разрядов по кольцу"),
            ("5", "TWIST_CLEAR", "старое значение гаснет по кольцу, затем появляется новое"),
            ("6", "SLIDE_UP", "старое уходит вверх, окно-пауза, новое входит снизу"),
            ("7", "SLIDE_DOWN", "старое уходит вниз, окно-пауза, новое входит сверху"),
        ],
        # ширины колонок: Код 9%, Эффект 26%, Описание — остаток 65%
        widths_cm=(1.54, 4.44, 11.11),
        center_cols=(0,),
    )
    add_paragraph("Прокрутка (ROLL_*, SLIDE_*) выполняется шагами по половине разряда, а не "
      "попиксельно; разряды, содержимое которых не изменилось, в анимации не участвуют.")
    add_paragraph("Связанные параметры корректируются автоматически: Pr04 не опускается ниже "
      "Pr05, Pr07 всегда выше Pr06, Pr08 не бывает ниже Pr10, дневная яркость Pr11 "
      "не бывает темнее ночной Pr12.")

    # --- 3 Техническое обслуживание ---
    add_heading("3 Техническое обслуживание")
    add_bullet_list([
        "Протирать корпус и табло мягкой сухой тканью при снятом питании; не "
        "допускать попадания жидкости внутрь изделия.",
        "Предохранитель заменять только на аналогичный, номиналом 0,5 А.",
        "Изделие не содержит обслуживаемых узлов; разборка не предусмотрена.",
        "При устойчивой потере времени заменить батарейку модуля RTC (тип — "
        "установленная на модуле).",
    ])

    # --- 4 Меры безопасности ---
    add_heading("4 Меры безопасности")
    add_bullet_list([
        "Подключать изделие только к источнику постоянного тока 7,5–12 В; "
        "превышение напряжения может привести к выходу изделия из строя.",
        "Замену предохранителя выполнять только на номинал 0,5 А.",
        "Не эксплуатировать изделие в условиях повышенной влажности и конденсата.",
        "Все работы по монтажу и подключению датчиков выполнять при снятом питании.",
    ])

    # --- 5 Возможные неисправности и способы устранения ---
    add_heading("5 Возможные неисправности и способы устранения")
    add_table(
        ["Проявление", "Вероятная причина", "Действие"],
        [
            ("Табло не светится", "нет питания; перегорел предохранитель",
             "проверить питание; заменить предохранитель на 0,5 А"),
            ("Er на месте температуры и влажности", "сбой опроса DHT22",
             "проверить подключение датчика к линии D8"),
            ("Er на месте давления", "сбой BMP280",
             "проверить подключение к шине I2C и адрес 0x76/0x77"),
            ("Время показывает 00:00 или сбилось",
             "разряжена батарейка модуля RTC; сбой шины I2C",
             "заменить батарейку модуля RTC; проверить подключение; установить "
             "время (п. 2.4)"),
            ("Настройки не сохраняются", "не отвечает EEPROM AT24C32 (адрес 0x57)",
             "проверить подключение модуля RTC"),
            ("Мелодии и сигналы не звучат", "выключен динамик (Pr01 = 0)",
             "включить динамик в редакторе параметров (п. 2.7)"),
        ],
    )

    # --- 6 Хранение ---
    add_heading("6 Хранение")
    add_paragraph("Хранить изделие в сухих отапливаемых помещениях без паров кислот и щелочей; "
      "условия хранения — как для бытовой радиоэлектронной аппаратуры.")

    # --- сохранение ---
    os.makedirs(os.path.dirname(DOC_PATH), exist_ok=True)
    doc.save(DOC_PATH)
    print("OK:", DOC_PATH, "-", os.path.getsize(DOC_PATH), "bytes")


if __name__ == "__main__":
    build_manual()
