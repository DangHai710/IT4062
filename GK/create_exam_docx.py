from html import escape
from zipfile import ZIP_DEFLATED, ZipFile

OUTPUT = "De_thi_thu_TCP_Socket_co_ban.docx"
W = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"


def paragraph(text="", style=None, bold=False, size=24, font="Times New Roman",
              align=None, color=None):
    ppr = ""
    if style or align:
        ppr = "<w:pPr>"
        if style:
            ppr += f'<w:pStyle w:val="{style}"/>'
        if align:
            ppr += f'<w:jc w:val="{align}"/>'
        ppr += "</w:pPr>"
    rpr = (
        f'<w:rPr><w:rFonts w:ascii="{font}" w:hAnsi="{font}" '
        f'w:eastAsia="{font}"/><w:sz w:val="{size}"/>'
    )
    if bold:
        rpr += "<w:b/>"
    if color:
        rpr += f'<w:color w:val="{color}"/>'
    rpr += "</w:rPr>"
    return (
        f"<w:p>{ppr}<w:r>{rpr}<w:t xml:space=\"preserve\">"
        f"{escape(text)}</w:t></w:r></w:p>"
    )


def table(headers, rows, widths):
    borders = (
        '<w:tblBorders><w:top w:val="single" w:sz="6" w:color="333333"/>'
        '<w:left w:val="single" w:sz="6" w:color="333333"/>'
        '<w:bottom w:val="single" w:sz="6" w:color="333333"/>'
        '<w:right w:val="single" w:sz="6" w:color="333333"/>'
        '<w:insideH w:val="single" w:sz="4" w:color="777777"/>'
        '<w:insideV w:val="single" w:sz="4" w:color="777777"/></w:tblBorders>'
    )
    xml = (
        '<w:tbl><w:tblPr><w:tblW w:w="0" w:type="auto"/>'
        f"{borders}</w:tblPr><w:tblGrid>"
    )
    xml += "".join(f'<w:gridCol w:w="{width}"/>' for width in widths)
    xml += "</w:tblGrid>"
    for row_index, row in enumerate([headers] + rows):
        xml += "<w:tr>"
        for column, value in enumerate(row):
            shading = '<w:shd w:fill="DCE6F1"/>' if row_index == 0 else ""
            xml += (
                f'<w:tc><w:tcPr><w:tcW w:w="{widths[column]}" w:type="dxa"/>'
                f"{shading}</w:tcPr>"
                f'{paragraph(value, bold=row_index == 0, size=21)}</w:tc>'
            )
        xml += "</w:tr>"
    return xml + "</w:tbl>"


body = []
body.append(paragraph("ĐỀ THI THỬ – IT4062 LẬP TRÌNH MẠNG", bold=True,
                      size=34, align="center"))
body.append(paragraph("Xây dựng hệ thống đặt hàng qua TCP Socket", bold=True,
                      size=28, align="center"))
body.append(paragraph("Thời gian: 120 phút  |  Ngôn ngữ: C/C++  |  Thang điểm: 10",
                      size=22, align="center"))

body.append(paragraph("1. Mô tả bài toán", style="Heading1"))
body.append(paragraph(
    "Xây dựng chương trình Client và Server sử dụng TCP Socket, phục vụ đồng "
    "thời tối đa 32 client. Khách hàng đăng nhập, xem danh sách sản phẩm và "
    "đặt mua sản phẩm."
))
body.append(paragraph(
    "Dữ liệu được cho trước: 32 tài khoản user01 đến user32 (không cần mật "
    "khẩu) và danh sách sản phẩm dưới đây. Có thể khai báo trực tiếp trong "
    "chương trình, không cần đọc/ghi file."
))
body.append(table(
    ["Mã sản phẩm", "Tên", "Đơn giá (VNĐ)", "Tồn kho"],
    [
        ["P01", "Mouse", "100.000", "10"],
        ["P02", "Keyboard", "200.000", "20"],
        ["P03", "Monitor", "2.000.000", "5"],
    ],
    [2300, 2200, 2600, 1900],
))

body.append(paragraph("2. Giao thức ứng dụng", style="Heading1"))
body.append(paragraph(
    "Mỗi yêu cầu và mỗi dòng phản hồi kết thúc bằng ký tự xuống dòng (\\n). "
    "Client chờ nhận hết phản hồi trước khi gửi lệnh tiếp theo. Khi kết nối "
    "thành công, server gửi 200 OK."
))
body.append(table(
    ["Lệnh", "Chức năng / phản hồi thành công"],
    [
        ["LOGIN username", "Đăng nhập: 200 OK"],
        ["LIST", "Xem sản phẩm: 200 OK, các dòng dữ liệu và END"],
        ["ORDER product_id quantity", "Đặt hàng: 200 OK total_price"],
        ["QUIT", "Thoát: 200 OK, sau đó đóng kết nối"],
    ],
    [3500, 5500],
))
body.append(paragraph(
    "LIST và ORDER chỉ được sử dụng sau khi đăng nhập. Mỗi dòng sản phẩm có "
    "dạng mã|tên|đơn giá|tồn kho. ORDER thành công phải giảm tồn kho và trả "
    "tổng tiền; thất bại không thay đổi dữ liệu."
))

body.append(paragraph("3. Mã phản hồi lỗi", style="Heading1"))
body.append(table(
    ["Mã phản hồi", "Trường hợp"],
    [
        ["400 BAD_REQUEST", "Lệnh không tồn tại, sai cú pháp hoặc số lượng không hợp lệ"],
        ["401 NOT_LOGGED_IN", "Chưa đăng nhập"],
        ["403 INVALID_ACCOUNT", "Tài khoản không tồn tại"],
        ["404 PRODUCT_NOT_FOUND", "Sản phẩm không tồn tại"],
        ["409 INSUFFICIENT_STOCK", "Không đủ hàng (kể cả hết hàng)"],
        ["503 SERVER_BUSY", "Đã đủ 32 kết nối; đóng kết nối mới"],
    ],
    [3500, 5500],
))

body.append(paragraph("4. Ví dụ trao đổi bản tin", style="Heading1"))
for line in [
    "S: 200 OK",
    "C: LOGIN user01",
    "S: 200 OK",
    "C: LIST",
    "S: 200 OK",
    "   P01|Mouse|100000|10",
    "   P02|Keyboard|200000|20",
    "   P03|Monitor|2000000|5",
    "   END",
    "C: ORDER P01 2",
    "S: 200 OK 200000",
    "C: ORDER P01 20",
    "S: 409 INSUFFICIENT_STOCK",
    "C: QUIT",
    "S: 200 OK",
]:
    body.append(paragraph(line, size=20, font="Consolas"))

body.append(paragraph("5. Yêu cầu lập trình", style="Heading1"))
body.append(paragraph("Server: ./server <port>", bold=True))
for item in [
    "Sử dụng pthread, select() hoặc poll() để phục vụ tối đa 32 client đồng thời.",
    "Quản lý trạng thái đăng nhập riêng cho mỗi kết nối; cho phép nhiều kết nối dùng cùng tài khoản.",
    "Kiểm tra yêu cầu, trả đúng mã lỗi và bảo đảm tồn kho không âm khi nhiều client đặt hàng đồng thời.",
    "Giải phóng kết nối khi client thoát hoặc ngắt kết nối.",
]:
    body.append(paragraph("• " + item))
body.append(paragraph("Client: ./client <server_ip> <port>", bold=True))
for item in [
    "Cho phép nhập trực tiếp 4 lệnh giao thức từ bàn phím; không cần xây dựng menu.",
    "Gửi yêu cầu, nhận và hiển thị phản hồi; với LIST, đọc đến dòng END nếu thành công.",
]:
    body.append(paragraph("• " + item))

body.append(paragraph("6. Thang điểm", style="Heading1"))
body.append(table(
    ["Nội dung", "Điểm"],
    [
        ["Kết nối TCP và chương trình Client", "2.0"],
        ["Server phục vụ đồng thời tối đa 32 client", "2.0"],
        ["LOGIN và quản lý trạng thái", "1.0"],
        ["LIST", "1.0"],
        ["ORDER và cập nhật tồn kho nhất quán", "2.0"],
        ["Xử lý mã lỗi, QUIT và mất kết nối", "1.5"],
        ["Nâng cao: xử lý đầy đủ phân mảnh/gộp yêu cầu TCP", "0.5"],
        ["Tổng cộng", "10.0"],
    ],
    [7600, 1400],
))
body.append(paragraph(
    "Lưu ý: Không yêu cầu lưu lịch sử, mã đơn hàng, hủy đơn, cơ sở dữ liệu hay "
    "giao diện đồ họa. Phần cơ bản được kiểm thử với yêu cầu gửi tuần tự, "
    "không chủ động chia nhỏ hoặc gộp bản tin. Dữ liệu trở về ban đầu khi "
    "khởi động lại server."
))

document_xml = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    f'<w:document xmlns:w="{W}"><w:body>'
    + "".join(body)
    + '<w:sectPr><w:pgSz w:w="11906" w:h="16838"/>'
      '<w:pgMar w:top="850" w:right="900" w:bottom="850" w:left="900" '
      'w:header="425" w:footer="425" w:gutter="0"/></w:sectPr>'
      '</w:body></w:document>'
)

styles_xml = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    f'<w:styles xmlns:w="{W}">'
    '<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii="Times New Roman" '
    'w:hAnsi="Times New Roman" w:eastAsia="Times New Roman"/>'
    '<w:sz w:val="24"/></w:rPr></w:rPrDefault></w:docDefaults>'
    '<w:style w:type="paragraph" w:default="1" w:styleId="Normal">'
    '<w:name w:val="Normal"/><w:pPr><w:spacing w:after="100" '
    'w:line="276" w:lineRule="auto"/></w:pPr></w:style>'
    '<w:style w:type="paragraph" w:styleId="Heading1"><w:name w:val="heading 1"/>'
    '<w:basedOn w:val="Normal"/><w:pPr><w:keepNext/><w:spacing w:before="240" '
    'w:after="100"/></w:pPr><w:rPr><w:b/><w:color w:val="365F91"/>'
    '<w:sz w:val="28"/></w:rPr></w:style></w:styles>'
)

content_types = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
    '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
    '<Default Extension="xml" ContentType="application/xml"/>'
    '<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>'
    '<Override PartName="/word/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml"/>'
    '</Types>'
)
root_relationships = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
    '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>'
    '</Relationships>'
)
document_relationships = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
    '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" Target="styles.xml"/>'
    '</Relationships>'
)

with ZipFile(OUTPUT, "w", ZIP_DEFLATED) as docx:
    docx.writestr("[Content_Types].xml", content_types)
    docx.writestr("_rels/.rels", root_relationships)
    docx.writestr("word/document.xml", document_xml)
    docx.writestr("word/styles.xml", styles_xml)
    docx.writestr("word/_rels/document.xml.rels", document_relationships)

print(f"Created {OUTPUT}")
