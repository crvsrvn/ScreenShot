// 标注编辑器的样式部分：各工具独立保存样式，滚轮调整标注的大小 / 粗细
#include "app/AnnotationEditor.h"

#include "core/config/Settings.h"

#include <QFontInfo>
#include <QHash>
#include <QJsonDocument>
#include <QMetaEnum>
#include <QPlainTextEdit>
#include <cmath>

namespace ss {

namespace {

constexpr int kMinFontPixels = 6; // 与工具栏字号框的范围一致
constexpr int kMaxFontPixels = 200;
constexpr int kFontStep = 2;
constexpr double kZoomStep = 0.5;
constexpr double kScaleStep = 1.05; // 整体缩放：每格 5%
constexpr double kMinScaledSide = 4.0;

QJsonObject readToolStyles(const Settings& settings)
{
    return QJsonDocument::fromJson(settings.stringValue(QStringLiteral("annotation.toolStyles")).toUtf8()).object();
}

void writeToolStyles(Settings& settings, const QJsonObject& styles)
{
    settings.setValue(QStringLiteral("annotation.toolStyles"), QString::fromUtf8(QJsonDocument(styles).toJson(QJsonDocument::Compact)));
}

QString toolKey(AnnotationEditor::Tool tool)
{
    return QString::fromLatin1(QMetaEnum::fromType<AnnotationEditor::Tool>().valueToKey(static_cast<int>(tool)));
}

// 字号（像素）；用磅值设的字体按实际像素换算
int fontPixels(const QFont& f)
{
    return f.pixelSize() > 0 ? f.pixelSize() : QFontInfo(f).pixelSize();
}

// 填充的矩形 / 椭圆，以及矩形、椭圆形状的荧光笔、效果、橡皮擦没有描边，改笔宽看不出变化
bool hasStroke(const Annotation& a)
{
    if (a.usesFill())
        return !a.style().filled;
    if (const auto* h = dynamic_cast<const HighlighterAnnotation*>(&a))
        return h->shape() == HighlighterAnnotation::Shape::Brush;
    if (const auto* e = dynamic_cast<const EffectAnnotation*>(&a))
        return e->shape() == EffectAnnotation::Shape::Brush;
    if (const auto* e = dynamic_cast<const EraserAnnotation*>(&a))
        return e->shape() == EraserAnnotation::Shape::Brush;
    return true;
}

} // namespace

// ---- 各工具的样式 ----

AnnotationEditor::Tool AnnotationEditor::toolGroup(Tool tool)
{
    return tool == Tool::Ellipse ? Tool::Rect : tool == Tool::Line ? Tool::Arrow : tool;
}

AnnotationEditor::Tool AnnotationEditor::toolOf(const Annotation& a)
{
    if (const auto* e = dynamic_cast<const EffectAnnotation*>(&a)) {
        switch (e->effect()) {
        case EffectAnnotation::Effect::Mosaic: return Tool::Mosaic;
        case EffectAnnotation::Effect::Blur: return Tool::Blur;
        case EffectAnnotation::Effect::Inpaint: return Tool::SmartErase;
        }
    }
    static const QHash<QString, Tool> tools{
        {QStringLiteral("rect"), Tool::Rect}, {QStringLiteral("ellipse"), Tool::Rect}, {QStringLiteral("line"), Tool::Arrow},
        {QStringLiteral("pencil"), Tool::Pencil}, {QStringLiteral("highlighter"), Tool::Highlighter}, {QStringLiteral("text"), Tool::Text},
        {QStringLiteral("eraser"), Tool::Eraser}, {QStringLiteral("step"), Tool::Step}, {QStringLiteral("magnifier"), Tool::Magnifier},
        {QStringLiteral("spotlight"), Tool::Spotlight}};
    return tools.value(a.type(), Tool::None);
}

void AnnotationEditor::loadToolStyles()
{
    const int width = m_settings.intValue(QStringLiteral("annotation.width"));
    const QColor color = QColor::fromString(m_settings.stringValue(QStringLiteral("annotation.color")));
    const bool ownColor = m_settings.boolValue(QStringLiteral("annotation.rememberColorPerTool"));
    const QJsonObject styles = readToolStyles(m_settings);
    for (size_t i = 0; i < m_toolOptions.size(); ++i) {
        const QJsonObject saved = styles.value(toolKey(static_cast<Tool>(i))).toObject();
        AnnotationStyle& s = m_toolOptions[i].style;
        s.width = std::clamp(saved.value(QStringLiteral("width")).toInt(width), 1, 100);
        const QColor own = QColor::fromString(saved.value(QStringLiteral("color")).toString());
        s.stroke = s.fill = ownColor && own.isValid() ? own : color;
        s.penStyle = Qt::SolidLine;
    }
    syncStyle();
}

void AnnotationEditor::saveToolStyle(Tool tool, const QString& field, const QJsonValue& value)
{
    // 每次都从设置读出再改：截图与各贴图的编辑器共用这一项
    QJsonObject styles = readToolStyles(m_settings);
    const QString key = toolKey(toolGroup(tool));
    QJsonObject style = styles.value(key).toObject();
    style.insert(field, value);
    styles.insert(key, style);
    writeToolStyles(m_settings, styles);
}

void AnnotationEditor::forgetToolStyles(const QString& field)
{
    QJsonObject styles = readToolStyles(m_settings);
    for (const QString& key : styles.keys()) {
        QJsonObject style = styles.value(key).toObject();
        style.remove(field);
        styles.insert(key, style);
    }
    writeToolStyles(m_settings, styles);
}

void AnnotationEditor::syncStyle()
{
    const AnnotationStyle& toolStyle = toolOptions(m_tool).style;
    const Annotation* a = m_doc.find(m_selectedId);
    m_style = a ? a->style() : toolStyle;
    if (!a)
        return;
    m_style.width = std::max(1, m_style.width / widthScale(toolOf(*a)));
    if (!a->usesFill())
        m_style.filled = toolStyle.filled;
}

int AnnotationEditor::widthScale(Tool tool)
{
    return tool == Tool::Mosaic || tool == Tool::Blur || tool == Tool::Eraser ? kBrushWidthScale : 1;
}

void AnnotationEditor::editStyle(Annotation* target, const StyleEdit& edit, bool merge)
{
    const Tool tool = target ? toolOf(*target) : m_tool;
    edit(toolOptions(tool).style, 1);
    if (target) {
        auto before = target->clone();
        AnnotationStyle s = target->style();
        edit(s, widthScale(tool));
        target->setStyle(s);
        m_doc.commitModification(target->id(), std::move(before), merge);
    }
    syncStyle();
    emit styleChanged();
}

// ---- 滚轮调整大小 / 粗细 ----

bool AnnotationEditor::adjustSize(int steps)
{
    if (!m_active)
        return false;
    if (steps == 0 || m_draft || m_drag != DragMode::None)
        return true; // 正在画或拖动：不响应
    if (m_textEdit) {
        Annotation* editing = m_doc.find(m_textEditingId);
        auto* text = dynamic_cast<TextAnnotation*>(editing);
        if (text || !editing) // 序号说明、箭头注释的字号不可调
            changeTextSize(text, steps);
        return true;
    }
    Annotation* a = m_doc.find(m_lastPlacedId);
    if (!a)
        a = m_doc.find(m_selectedId);
    if (!a && m_tool == Tool::None)
        return false;
    const Tool tool = a ? toolOf(*a) : m_tool;
    if (tool == Tool::Text)
        changeTextSize(dynamic_cast<TextAnnotation*>(a), steps);
    else if (tool == Tool::Magnifier)
        changeZoom(dynamic_cast<MagnifierAnnotation*>(a), steps);
    else if (a && !hasStroke(*a))
        scaleAnnotation(a, steps);
    else
        changeWidth(a, (a ? a->style().width / widthScale(tool) : toolOptions(tool).style.width) + steps, true);
    return true;
}

void AnnotationEditor::changeWidth(Annotation* target, int width, bool merge)
{
    const int w = std::clamp(width, 1, 100);
    saveToolStyle(target ? toolOf(*target) : m_tool, QStringLiteral("width"), w);
    editStyle(target, [w](AnnotationStyle& s, int scale) { s.width = w * scale; }, merge);
}

void AnnotationEditor::changeTextSize(TextAnnotation* target, int steps)
{
    QFont f = target ? target->font() : m_textFont;
    f.setPixelSize(std::clamp(fontPixels(f) + steps * kFontStep, kMinFontPixels, kMaxFontPixels));
    m_textFont.setPixelSize(f.pixelSize());
    if (m_textEdit) {
        m_textEdit->setFont(hostFont(f));
        positionTextEdit();
    }
    if (target) {
        auto before = target->clone();
        target->setFont(f);
        m_doc.commitModification(target->id(), std::move(before), true);
    }
    emit styleChanged();
}

void AnnotationEditor::changeZoom(MagnifierAnnotation* target, int steps)
{
    m_magnifierZoom = std::clamp((target ? target->zoom() : m_magnifierZoom) + steps * kZoomStep, 1.0, 8.0);
    if (target) {
        auto before = target->clone();
        QRectF r(QPointF(), target->source().size() * m_magnifierZoom);
        r.moveCenter(target->target().center());
        target->setTarget(r);
        m_doc.commitModification(target->id(), std::move(before), true);
    }
    emit styleChanged();
}

void AnnotationEditor::scaleAnnotation(Annotation* target, int steps)
{
    QRectF r = target->bounds();
    const QPointF center = r.center();
    r.setSize(r.size() * std::pow(kScaleStep, steps));
    if (steps < 0 && std::min(r.width(), r.height()) < kMinScaledSide)
        return;
    r.moveCenter(center);
    auto before = target->clone();
    target->setBounds(r);
    m_doc.commitModification(target->id(), std::move(before), true);
}

QFont AnnotationEditor::hostFont(QFont f) const
{
    f.setPixelSize(std::max(1, static_cast<int>(std::round(fontPixels(f) / m_hostScale))));
    return f;
}

} // namespace ss
