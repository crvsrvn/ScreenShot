#include "app/ToolbarIcons.h"

#include "app/Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QtMath>
#include <algorithm>
#include <functional>

namespace ss {

namespace {

// 画在 20×20 的逻辑坐标里；painter 已设好画笔（2px、圆头）与颜色
using Draw = void (*)(QPainter&, const QColor&);

void drawRect(QPainter& p, const QColor&) { p.drawRect(QRectF(3, 4, 14, 12)); }
void drawEllipse(QPainter& p, const QColor&) { p.drawEllipse(QRectF(3, 4, 14, 12)); }
void drawLine(QPainter& p, const QColor&) { p.drawLine(QPointF(3, 16), QPointF(17, 4)); }
void drawArrow(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(3, 17), QPointF(16, 4));
    p.drawLine(QPointF(16, 4), QPointF(9, 5));
    p.drawLine(QPointF(16, 4), QPointF(15, 11));
}
void drawPencil(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(4, 16), QPointF(14, 6));
    p.drawLine(QPointF(14, 6), QPointF(16, 8));
    p.drawLine(QPointF(16, 8), QPointF(6, 18));
    p.drawLine(QPointF(6, 18), QPointF(3, 19));
    p.drawLine(QPointF(3, 19), QPointF(4, 16));
}
void drawHighlighter(QPainter& p, const QColor& c)
{
    QColor fill = c;
    fill.setAlphaF(0.45f);
    p.fillRect(QRectF(3, 8, 14, 6), fill);
    p.drawLine(QPointF(3, 16), QPointF(17, 16));
}
void drawMosaic(QPainter& p, const QColor& c)
{
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x)
            if ((x + y) % 2 == 0)
                p.fillRect(QRectF(3 + x * 4.7, 3 + y * 4.7, 4.7, 4.7), c);
}
void drawBlur(QPainter& p, const QColor& c)
{
    for (int i = 0; i < 3; ++i) {
        QColor ring = c;
        ring.setAlphaF(1.0f - i * 0.3f);
        p.setPen(QPen(ring, 2));
        p.drawEllipse(QPointF(10, 10), 3.0 + i * 2.6, 3.0 + i * 2.6);
    }
}
void drawText(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(4, 4), QPointF(16, 4));
    p.drawLine(QPointF(10, 4), QPointF(10, 17));
    p.drawLine(QPointF(7, 17), QPointF(13, 17));
}
void drawEraser(QPainter& p, const QColor&)
{
    p.save();
    p.translate(10, 10);
    p.rotate(-45);
    p.drawRect(QRectF(-7, -4, 14, 8));
    p.drawLine(QPointF(-2, -4), QPointF(-2, 4));
    p.restore();
}
void drawStep(QPainter& p, const QColor&)
{
    p.drawEllipse(QPointF(10, 10), 7, 7);
    p.drawLine(QPointF(10, 6), QPointF(10, 14));
    p.drawLine(QPointF(8, 8), QPointF(10, 6));
}
void drawMagnifier(QPainter& p, const QColor&)
{
    p.drawEllipse(QPointF(8.5, 8.5), 5.5, 5.5);
    p.drawLine(QPointF(12.5, 12.5), QPointF(17, 17));
}
void drawSpotlight(QPainter& p, const QColor& c)
{
    QColor dim = c;
    dim.setAlphaF(0.35f);
    p.fillRect(QRectF(2, 2, 16, 16), dim);
    p.setBrush(c);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(10, 10), 4.5, 4.5);
}
void drawSmartErase(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(3, 3, 14, 14));
    p.setPen(QPen(p.pen().color(), 2, Qt::DotLine));
    p.drawRect(QRectF(7, 7, 6, 6));
}
void drawMore(QPainter& p, const QColor& c)
{
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    for (int i = 0; i < 3; ++i)
        p.drawEllipse(QPointF(5 + i * 5, 10), 1.6, 1.6);
}
void drawClear(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(4, 6), QPointF(16, 6));
    p.drawLine(QPointF(8, 3), QPointF(12, 3));
    p.drawLine(QPointF(6, 6), QPointF(7, 17));
    p.drawLine(QPointF(14, 6), QPointF(13, 17));
    p.drawLine(QPointF(7, 17), QPointF(13, 17));
}
void drawCopy(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(3, 3, 10, 11));
    p.drawRect(QRectF(7, 7, 10, 11));
}
void drawSave(QPainter& p, const QColor& c)
{
    p.drawRect(QRectF(3, 3, 14, 14));
    p.fillRect(QRectF(6, 3, 8, 5), c);
    p.drawRect(QRectF(6, 11, 8, 6));
}
void drawPin(QPainter& p, const QColor& c)
{
    p.setBrush(c);
    p.drawEllipse(QPointF(10, 7), 4, 4);
    p.drawLine(QPointF(10, 11), QPointF(10, 18));
}
void drawCodes(QPainter& p, const QColor& c)
{
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawRect(QRectF(3, 3, 6, 6));
    p.drawRect(QRectF(11, 3, 6, 6));
    p.drawRect(QRectF(3, 11, 6, 6));
    p.drawRect(QRectF(12, 12, 2, 2));
    p.drawRect(QRectF(15, 15, 2, 2));
    p.drawRect(QRectF(12, 15, 2, 2));
}
void drawModeCapture(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(3, 6, 14, 10));
    p.drawEllipse(QPointF(10, 11), 3, 3);
    p.drawLine(QPointF(7, 6), QPointF(8, 4));
    p.drawLine(QPointF(8, 4), QPointF(12, 4));
    p.drawLine(QPointF(12, 4), QPointF(13, 6));
}
void drawScroll(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(4, 3, 12, 14));
    p.drawLine(QPointF(10, 6), QPointF(10, 14));
    p.drawLine(QPointF(7, 9), QPointF(10, 6));
    p.drawLine(QPointF(13, 9), QPointF(10, 6));
    p.drawLine(QPointF(7, 11), QPointF(10, 14));
    p.drawLine(QPointF(13, 11), QPointF(10, 14));
}
void drawRecord(QPainter& p, const QColor&)
{
    p.drawEllipse(QPointF(10, 10), 7, 7);
    p.setBrush(QColor(230, 50, 50));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(10, 10), 3.5, 3.5);
}
void drawRatio(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(3, 3, 14, 14));
    p.drawLine(QPointF(3, 17), QPointF(17, 3));
}
void drawShadow(QPainter& p, const QColor& c)
{
    QColor faint = c;
    faint.setAlphaF(0.4f);
    p.fillRect(QRectF(6, 6, 11, 11), faint);
    p.setBrush(theme::colors().surface[0]);
    p.drawRect(QRectF(3, 3, 11, 11));
}
void drawBorder(QPainter& p, const QColor&)
{
    p.drawRect(QRectF(3, 3, 14, 14));
    p.setPen(QPen(p.pen().color(), 1));
    p.drawRect(QRectF(6, 6, 8, 8));
}
void drawCancel(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(4, 4), QPointF(16, 16));
    p.drawLine(QPointF(16, 4), QPointF(4, 16));
}
void drawRecent(QPainter& p, const QColor&)
{
    p.drawEllipse(QPointF(10, 10), 7, 7);
    p.drawLine(QPointF(10, 6), QPointF(10, 10));
    p.drawLine(QPointF(10, 10), QPointF(13, 12));
}

// ---- 选项行 ----

// 画笔形状：一段手绘曲线
void drawBrush(QPainter& p, const QColor&)
{
    QPainterPath path(QPointF(3, 13));
    path.cubicTo(QPointF(6, 3), QPointF(9, 4), QPointF(10, 10));
    path.cubicTo(QPointF(11, 16), QPointF(14, 16), QPointF(17, 6));
    p.drawPath(path);
}
void drawFill(QPainter& p, const QColor& c)
{
    p.setBrush(c);
    p.drawRect(QRectF(3, 4, 14, 12));
}
void drawRadius(QPainter& p, const QColor&)
{
    QPainterPath path(QPointF(4, 17));
    path.lineTo(4, 12);
    path.arcTo(QRectF(4, 4, 16, 16), 180, -90);
    path.lineTo(17, 4);
    p.drawPath(path);
}
template <Qt::PenStyle style>
void drawLineStyle(QPainter& p, const QColor& c)
{
    QPen pen(c, 2, style, Qt::FlatCap);
    if (style == Qt::DashLine)
        pen.setDashPattern({2.2, 1.2});
    else if (style == Qt::DotLine)
        pen.setDashPattern({1, 1});
    p.setPen(pen);
    p.drawLine(QPointF(1, 10), QPointF(19, 10));
}
// 粗线的方形端点，里面是线的中心线
void drawCapSquare(QPainter& p, const QColor& c)
{
    p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
    p.drawPolyline(QPolygonF{QPointF(17, 5), QPointF(4, 5), QPointF(4, 15), QPointF(17, 15)});
    p.setBrush(c);
    p.drawEllipse(QPointF(9, 10), 1.4, 1.4);
    p.drawLine(QPointF(9, 10), QPointF(17, 10));
}
// 粗线的尖角转折
void drawJoinMiter(QPainter& p, const QColor& c)
{
    p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
    p.drawPolyline(QPolygonF{QPointF(4, 17), QPointF(4, 4), QPointF(17, 4)});
    p.drawPolyline(QPolygonF{QPointF(11, 17), QPointF(11, 11), QPointF(17, 11)});
}
// 箭头端点（顺序同 LineAnnotation::Head）：按终点画，起点左右翻转
template <int head, bool start>
void drawHead(QPainter& p, const QColor& c)
{
    if (start) {
        p.translate(20, 0);
        p.scale(-1, 1);
    }
    p.drawLine(QPointF(2, 10), QPointF(head == 1 ? 11 : 17, 10));
    if (head == 1) {
        p.setBrush(c);
        p.drawPolygon(QPolygonF{QPointF(11, 6), QPointF(18, 10), QPointF(11, 14)});
    } else if (head == 2) {
        p.drawPolyline(QPolygonF{QPointF(12, 5), QPointF(17, 10), QPointF(12, 15)});
    } else if (head == 3) {
        p.setBrush(c);
        p.drawEllipse(QPointF(15, 10), 3, 3);
    } else if (head == 4) {
        p.drawLine(QPointF(17, 5), QPointF(17, 15));
    }
}
void drawGlyph(QPainter& p, const QString& text, int pixelSize, bool bold = false)
{
    QFont font;
    font.setPixelSize(pixelSize);
    font.setBold(bold);
    p.setFont(font);
    p.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, text);
}
void drawStepNumeric(QPainter& p, const QColor&) { drawGlyph(p, QStringLiteral("1"), 16); }
void drawStepAlpha(QPainter& p, const QColor&) { drawGlyph(p, QStringLiteral("A"), 16); }
void drawStepRoman(QPainter& p, const QColor&) { drawGlyph(p, QStringLiteral("II"), 16); }
void drawStepValue(QPainter& p, const QColor&) { drawGlyph(p, QStringLiteral("#"), 16); }
void drawBold(QPainter& p, const QColor&) { drawGlyph(p, QStringLiteral("B"), 17, true); }
void drawItalic(QPainter& p, const QColor&)
{
    p.drawLine(QPointF(8, 4), QPointF(14, 4));
    p.drawLine(QPointF(11.5, 4), QPointF(8.5, 16));
    p.drawLine(QPointF(6, 16), QPointF(12, 16));
}
// 用线段画的字母 A
QPainterPath letterA(QPointF offset = {})
{
    QPainterPath path;
    path.moveTo(4.5, 17);
    path.lineTo(10, 3);
    path.lineTo(15.5, 17);
    path.moveTo(6.5, 12);
    path.lineTo(13.5, 12);
    return path.translated(offset);
}
// 空心字：粗描边挖掉中间
void drawTextOutline(QPainter& p, const QColor& c)
{
    p.setPen(QPen(c, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(letterA());
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(letterA());
}
// 实心底上挖出字
void drawTextBackground(QPainter& p, const QColor& c)
{
    p.setBrush(c);
    p.drawRoundedRect(QRectF(2, 2, 16, 16), 3, 3);
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.translate(3, 3);
    p.scale(0.7, 0.7);
    p.setBrush(Qt::NoBrush);
    p.drawPath(letterA());
}
void drawTextShadow(QPainter& p, const QColor& c)
{
    QColor faint = c;
    faint.setAlphaF(0.35f);
    p.setPen(QPen(faint, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(letterA(QPointF(2, 1.5)));
    p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(letterA(QPointF(-1.5, -0.5)));
}
// 叠在一起的两层：连同下面的标注一起放大
void drawLayers(QPainter& p, const QColor&)
{
    p.drawPolygon(QPolygonF{QPointF(10, 3), QPointF(18, 7.5), QPointF(10, 12), QPointF(2, 7.5)});
    p.drawPolyline(QPolygonF{QPointF(2, 12.5), QPointF(10, 17), QPointF(18, 12.5)});
}
void drawMagShadow(QPainter& p, const QColor& c)
{
    QColor faint = c;
    faint.setAlphaF(0.35f);
    p.setPen(Qt::NoPen);
    p.setBrush(faint);
    p.drawEllipse(QPointF(11.5, 11.5), 6.5, 6.5);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.setPen(QPen(c, 1.5));
    p.setBrush(Qt::transparent);
    p.drawEllipse(QPointF(8.5, 8.5), 6, 6);
}
// 强度：由小到大的三列点
void drawStrength(QPainter& p, const QColor& c)
{
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    for (int x = 0; x < 3; ++x)
        for (int y = 0; y < 3; ++y)
            p.drawEllipse(QPointF(4 + x * 6, 4 + y * 6), 0.9 + x * 0.8, 0.9 + x * 0.8);
}

struct Entry {
    const char* name;
    Draw draw;
};

const Entry kEntries[] = {
    {"rect", drawRect}, {"ellipse", drawEllipse}, {"line", drawLine}, {"arrow", drawArrow}, {"pencil", drawPencil},
    {"highlighter", drawHighlighter}, {"mosaic", drawMosaic}, {"blur", drawBlur}, {"text", drawText}, {"eraser", drawEraser},
    {"step", drawStep}, {"magnifier", drawMagnifier}, {"spotlight", drawSpotlight}, {"smartErase", drawSmartErase},
    {"more", drawMore}, {"recent", drawRecent}, {"clear", drawClear},
    {"copy", drawCopy}, {"save", drawSave}, {"pin", drawPin}, {"codes", drawCodes},
    {"mode", drawModeCapture}, {"modeStatic", drawModeCapture}, {"modeScroll", drawScroll}, {"modeRecord", drawRecord},
    {"scroll", drawScroll}, {"ratio", drawRatio}, {"shadow", drawShadow}, {"border", drawBorder}, {"cancel", drawCancel},
    {"shape_brush", drawBrush}, {"shape_rect", drawRect}, {"shape_ellipse", drawEllipse}, {"shape_arrow", drawArrow}, {"shape_line", drawLine},
    {"fill", drawFill}, {"radius", drawRadius}, {"capSquare", drawCapSquare}, {"joinMiter", drawJoinMiter},
    {"lineStyle_0", drawLineStyle<Qt::SolidLine>}, {"lineStyle_1", drawLineStyle<Qt::DashLine>}, {"lineStyle_2", drawLineStyle<Qt::DotLine>},
    {"arrowStart_0", drawHead<0, true>}, {"arrowStart_1", drawHead<1, true>}, {"arrowStart_2", drawHead<2, true>}, {"arrowStart_3", drawHead<3, true>}, {"arrowStart_4", drawHead<4, true>},
    {"arrowEnd_0", drawHead<0, false>}, {"arrowEnd_1", drawHead<1, false>}, {"arrowEnd_2", drawHead<2, false>}, {"arrowEnd_3", drawHead<3, false>}, {"arrowEnd_4", drawHead<4, false>},
    {"stepStyle_0", drawStepNumeric}, {"stepStyle_1", drawStepAlpha}, {"stepStyle_2", drawStepRoman}, {"stepValue", drawStepValue},
    {"zoom", drawMagnifier}, {"includeBelow", drawLayers}, {"magShadow", drawMagShadow}, {"strength", drawStrength},
    {"bold", drawBold}, {"italic", drawItalic}, {"outline", drawTextOutline}, {"background", drawTextBackground}, {"textShadow", drawTextShadow},
};

// 预设笔宽（width_4 等）：圆点大小表示粗细，其余名称返回 0
int presetWidth(const QString& name)
{
    const QLatin1String prefix("width_");
    return name.startsWith(prefix) ? name.sliced(prefix.size()).toInt() : 0;
}

Draw drawFor(const QString& name)
{
    for (const Entry& e : kEntries)
        if (name == QLatin1String(e.name))
            return e.draw;
    return nullptr;
}

// 未指定颜色时：常态用控件文字色，选中态（金色按钮上）用主按钮文字色
QIcon renderIcon(const std::function<void(QPainter&, const QColor&)>& draw, const QColor& requested)
{
    const QColor off = requested.isValid() ? requested : theme::colors().controlText;
    const QColor on = requested.isValid() ? requested : theme::colors().onAccent;
    QIcon icon;
    for (const auto& [color, state] : {std::pair{off, QIcon::Off}, std::pair{on, QIcon::On}}) {
        for (int scale : {1, 2, 3}) { // 高分屏（NFR-07）：按整数倍各画一份
            QPixmap pm(20 * scale, 20 * scale);
            pm.fill(Qt::transparent);
            pm.setDevicePixelRatio(scale);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); // Fluent 图标的细线
            p.setBrush(Qt::NoBrush);
            draw(p, color);
            icon.addPixmap(pm, QIcon::Normal, state);
        }
    }
    return icon;
}

} // namespace

bool hasToolbarIcon(const QString& name)
{
    return drawFor(name) || presetWidth(name) > 0;
}

QIcon toolbarIcon(const QString& name, const QColor& requested)
{
    if (const int width = presetWidth(name); width > 0)
        return renderIcon([width](QPainter& p, const QColor& c) {
            const qreal radius = std::clamp(1.0 + width * 0.4, 1.4, 8.0);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(10, 10), radius, radius);
        }, requested);
    const Draw draw = drawFor(name);
    return draw ? renderIcon(draw, requested) : QIcon();
}

} // namespace ss
