// 标注工具栏的选项区：按功能分行（工具选项 / 线条 / 颜色），没有可用项的行隐藏。
// 控件形式参考 Apple HIG：互斥的少数几项用分段按钮，列表项用只显示图标的弹出框，开关用图标按钮，名称都在悬停提示和无障碍名称里。
#include "app/CaptureToolbar.h"

#include "app/Theme.h"
#include "app/ToolbarIcons.h"
#include "app/WindowChrome.h"

#include "core/config/Settings.h"

#include <QAbstractItemView>
#include <QColorDialog>
#include <QConicalGradient>
#include <QFontComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QPainter>
#include <QSlider>
#include <QSpinBox>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace ss {

namespace {

using Tool = AnnotationEditor::Tool;

constexpr int kControlHeight = 28; // HIG：macOS 控件默认 28×28
constexpr int kGroupSpacing = 12;  // 同一行里不同功能组的间距
constexpr int kItemSpacing = 4;

const Qt::PenStyle kPenStyles[] = {Qt::SolidLine, Qt::DashLine, Qt::DotLine}; // 顺序同线型弹出框

// 收起时只显示图标，展开的列表显示图标 + 名称
class IconComboBox : public QComboBox {
public:
    using QComboBox::QComboBox;

    void showPopup() override
    {
        view()->setMinimumWidth(view()->sizeHintForColumn(0) + 2 * kGroupSpacing);
        QComboBox::showPopup();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QStylePainter p(this);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        p.drawComplexControl(QStyle::CC_ComboBox, option);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        itemIcon(currentIndex()).paint(&p, QRect(QPoint(8, (height() - iconSize().height()) / 2), iconSize()));
    }
};

// 数字框、滑块前说明用途的图标；绘制时才取像素图，跨缩放比例的显示器也清晰
class IconLabel : public QWidget {
public:
    IconLabel(const QIcon& icon, QWidget* parent)
        : QWidget(parent)
        , m_icon(icon)
    {
        setFixedSize(18, 18);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        m_icon.paint(&p, rect());
    }

private:
    QIcon m_icon;
};

// 圆形色块：选中时外面套一圈；well 为当前颜色，外圈是色相环，点开自定义颜色
class ColorButton : public QToolButton {
public:
    ColorButton(const QColor& color, bool well, QWidget* parent)
        : QToolButton(parent)
        , m_color(color)
        , m_well(well)
    {
    }
    void setColor(const QColor& color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF center = QRectF(rect()).center();
        const qreal outer = std::min(width(), height()) / 2.0 - 1.5;
        if (m_well) {
            QConicalGradient hue(center, 90);
            for (int i = 0; i <= 6; ++i)
                hue.setColorAt(i / 6.0, QColor::fromHsv(i % 6 * 60, 200, 240));
            p.setPen(QPen(hue, 3));
            p.drawEllipse(center, outer, outer);
        } else if (isChecked()) {
            p.setPen(QPen(theme::colors().text, 2));
            p.drawEllipse(center, outer, outer);
        }
        const qreal inner = outer - (m_well ? 3.5 : underMouse() && !isChecked() ? 1.5 : 3);
        p.setPen(QPen(theme::colors().strongStroke, 1));
        if (m_color.alpha() < 255) { // 半透明色垫一层网格
            p.setBrush(Qt::white);
            p.drawEllipse(center, inner, inner);
            p.setBrush(QBrush(Qt::gray, Qt::Dense4Pattern));
            p.drawEllipse(center, inner, inner);
        }
        p.setBrush(m_color);
        p.drawEllipse(center, inner, inner);
    }

private:
    QColor m_color;
    bool m_well;
};

QHBoxLayout* makeRowLayout(QWidget* widget, int spacing)
{
    auto* layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(spacing);
    return layout;
}

// 一行里的一组控件
QWidget* addGroup(QWidget* line)
{
    auto* group = new QWidget(line);
    makeRowLayout(group, kItemSpacing);
    line->layout()->addWidget(group);
    return group;
}

// 分段按钮的底板：里面的按钮连成一体
QWidget* addSegments(QWidget* parent)
{
    auto* segments = new QWidget(parent);
    segments->setProperty("segmented", true);
    segments->setAttribute(Qt::WA_StyledBackground);
    makeRowLayout(segments, 0)->setContentsMargins(1, 1, 1, 1);
    segments->setFixedHeight(kControlHeight);
    parent->layout()->addWidget(segments);
    return segments;
}

// 控件统一设置：对象名、提示（兼作无障碍名称）、不抢焦点，加进所在的组
template <typename W>
W* addControl(QWidget* group, W* control, const QString& name, const QString& tip)
{
    control->setObjectName(name);
    control->setToolTip(tip);
    control->setAccessibleName(tip);
    control->setFocusPolicy(Qt::NoFocus);
    group->layout()->addWidget(control);
    return control;
}

void addIconLabel(QWidget* group, const QString& name, const QString& tip)
{
    auto* label = new IconLabel(toolbarIcon(name), group);
    label->setToolTip(tip);
    group->layout()->addWidget(label);
}

// 数字框；有同名图标时前面放图标说明用途
QSpinBox* addSpin(QWidget* group, const QString& name, const QString& tip, int min, int max)
{
    if (hasToolbarIcon(name))
        addIconLabel(group, name, tip);
    QSpinBox* spin = addControl(group, new QSpinBox(group), name, tip);
    spin->setRange(min, max);
    spin->setAlignment(Qt::AlignCenter);
    spin->setFixedSize(60, kControlHeight);
    return spin;
}

// 图标弹出框：第 i 项的图标名为 name_i
QComboBox* addIconCombo(QWidget* group, const QString& name, const QString& tip, const QStringList& items)
{
    QComboBox* combo = addControl(group, new IconComboBox(group), name, tip);
    combo->setIconSize(QSize(18, 18));
    combo->setFixedSize(50, kControlHeight);
    for (int i = 0; i < items.size(); ++i)
        combo->addItem(toolbarIcon(QStringLiteral("%1_%2").arg(name).arg(i)), items[i]);
    return combo;
}

// 笔宽对该工具是否起作用：矩形 / 椭圆形状的荧光笔、马赛克、模糊、橡皮擦和智能擦除不用笔宽
bool usesWidth(const AnnotationEditor& e)
{
    switch (e.tool()) {
    case Tool::None:
    case Tool::Text:
    case Tool::SmartErase:
        return false;
    case Tool::Highlighter:
        return e.highlighterShape() == HighlighterAnnotation::Shape::Brush;
    case Tool::Mosaic:
    case Tool::Blur:
        return e.effectShape() == EffectAnnotation::Shape::Brush;
    case Tool::Eraser:
        return e.eraserShape() == EraserAnnotation::Shape::Brush;
    default:
        return true;
    }
}

bool usesColor(Tool tool)
{
    return tool != Tool::None && tool != Tool::Mosaic && tool != Tool::Blur && tool != Tool::Eraser && tool != Tool::SmartErase;
}

bool usesLineStyle(Tool tool)
{
    return tool == Tool::Rect || tool == Tool::Ellipse || tool == Tool::Line || tool == Tool::Arrow || tool == Tool::Pencil || tool == Tool::Magnifier || tool == Tool::Spotlight;
}

} // namespace

void CaptureToolbar::buildOptions()
{
    m_options = new QWidget(this);
    auto* lines = new QVBoxLayout(m_options);
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(6);
    auto* separator = new QFrame(m_options);
    separator->setFrameShape(QFrame::HLine);
    lines->addWidget(separator);
    for (QWidget** line : {&m_toolLine, &m_strokeLine, &m_colorLine}) {
        *line = new QWidget(m_options);
        makeRowLayout(*line, kGroupSpacing);
        lines->addWidget(*line, 0, Qt::AlignLeft);
    }
    buildShapeOptions();
    buildArrowOptions();
    buildStepOptions();
    buildMagnifierOptions();
    buildStrengthOptions();
    buildTextOptions();
    buildStrokeOptions();
    buildColorOptions();
}

void CaptureToolbar::buildShapeOptions()
{
    // 形状（框选 / 箭头 / 荧光笔 / 效果 / 橡皮擦）
    m_shapeRow = addSegments(m_toolLine);
    for (const auto& [name, text] : QList<std::pair<QString, QString>>{{QStringLiteral("shape_brush"), tr("Brush")}, {QStringLiteral("shape_rect"), tr("Rect")}, {QStringLiteral("shape_ellipse"), tr("Ellipse")}}) {
        QToolButton* b = addButton(m_shapeRow, name, text, QString(), true);
        const int idx = name == QLatin1String("shape_brush") ? 0 : name == QLatin1String("shape_rect") ? 1 : 2;
        connect(b, &QToolButton::clicked, this, [this, idx] {
            AnnotationEditor& e = m_target->editor();
            if (buttonTool(e.tool()) == Tool::Rect)
                m_target->setTool(idx == 2 ? Tool::Ellipse : Tool::Rect);
            else if (e.tool() == Tool::Highlighter)
                e.setHighlighterShape(idx == 0 ? HighlighterAnnotation::Shape::Brush : HighlighterAnnotation::Shape::Rect);
            else if (e.tool() == Tool::Eraser)
                e.setEraserShape(static_cast<EraserAnnotation::Shape>(idx));
            else if (e.tool() == Tool::Magnifier)
                e.setMagnifierShape(idx == 2 ? MagnifierAnnotation::Shape::Ellipse : MagnifierAnnotation::Shape::Rect);
            else if (e.tool() == Tool::Spotlight)
                e.setSpotlightShape(idx == 2 ? SpotlightAnnotation::Shape::Ellipse : SpotlightAnnotation::Shape::Rect);
            else
                e.setEffectShape(static_cast<EffectAnnotation::Shape>(idx));
            syncFromEditor();
        });
    }
    for (const Tool tool : {Tool::Arrow, Tool::Line}) {
        QToolButton* b = addButton(m_shapeRow, tool == Tool::Arrow ? QStringLiteral("shape_arrow") : QStringLiteral("shape_line"), tool == Tool::Arrow ? tr("Arrow") : tr("Line"), QString(), true);
        connect(b, &QToolButton::clicked, this, [this, tool] {
            m_target->setTool(tool);
            syncFromEditor();
        });
    }

    // 填充（ANN-20）、圆角（ANN-21）
    m_fillRow = addGroup(m_toolLine);
    QToolButton* fill = addButton(m_fillRow, QStringLiteral("fill"), tr("Fill"), tr("Filled shape"), true);
    connect(fill, &QToolButton::clicked, this, [this](bool checked) { m_target->editor().setFilled(checked); });
    m_radiusRow = addGroup(m_toolLine);
    m_radius = addSpin(m_radiusRow, QStringLiteral("radius"), tr("Corner radius"), 0, 500);
    connect(m_radius, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_target->editor().setCornerRadius(v);
    });
}

void CaptureToolbar::buildArrowOptions()
{
    // 箭头样式（ANN-25）：起点 / 终点
    m_arrowRow = addGroup(m_toolLine);
    const QStringList heads{tr("None"), tr("Triangle"), tr("Open"), tr("Round dot"), tr("Bar")}; // 顺序同 LineAnnotation::Head
    m_arrowStart = addIconCombo(m_arrowRow, QStringLiteral("arrowStart"), tr("Line start"), heads);
    m_arrowEnd = addIconCombo(m_arrowRow, QStringLiteral("arrowEnd"), tr("Line end"), heads);
    for (QComboBox* combo : {m_arrowStart, m_arrowEnd})
        connect(combo, &QComboBox::currentIndexChanged, this, [this] {
            if (!m_syncing)
                m_target->editor().setArrowHeads(static_cast<LineAnnotation::Head>(m_arrowStart->currentIndex()), static_cast<LineAnnotation::Head>(m_arrowEnd->currentIndex()));
        });
}

void CaptureToolbar::buildTextOptions()
{
    // 文字（ANN-32）
    m_textRow = addGroup(m_toolLine);
    m_fontCombo = addControl(m_textRow, new QFontComboBox(m_textRow), QStringLiteral("font"), tr("Font"));
    m_fontCombo->setFixedSize(150, kControlHeight);
    m_fontSize = addSpin(m_textRow, QStringLiteral("fontSize"), tr("Font size"), 6, 200);
    QToolButton* bold = addButton(m_textRow, QStringLiteral("bold"), tr("Bold"), QString(), true);
    QToolButton* italic = addButton(m_textRow, QStringLiteral("italic"), tr("Italic"), QString(), true);
    auto applyFont = [this, bold, italic] {
        if (m_syncing)
            return;
        QFont f = m_fontCombo->currentFont();
        f.setPixelSize(m_fontSize->value());
        f.setBold(bold->isChecked());
        f.setItalic(italic->isChecked());
        m_target->editor().setTextFont(f);
    };
    connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, applyFont);
    connect(m_fontSize, &QSpinBox::valueChanged, this, applyFont);
    connect(bold, &QToolButton::clicked, this, applyFont);
    connect(italic, &QToolButton::clicked, this, applyFont);
    // 文字装饰（ANN-33）
    auto addDecor = [this](const QString& name, const QString& text, const QString& tip, bool TextDecor::* field) {
        connect(addButton(m_textRow, name, text, tip, true), &QToolButton::clicked, this, [this, field](bool on) {
            TextDecor d = m_target->editor().textDecor();
            d.*field = on;
            m_target->editor().setTextDecor(d);
        });
    };
    addDecor(QStringLiteral("outline"), tr("Outline"), tr("Outline the text"), &TextDecor::outline);
    addDecor(QStringLiteral("background"), tr("Background"), tr("Fill a box behind the text"), &TextDecor::background);
    addDecor(QStringLiteral("textShadow"), tr("Shadow"), tr("Drop shadow under the text"), &TextDecor::shadow);
}

void CaptureToolbar::buildStepOptions()
{
    // 序号（ANN-35）
    m_stepRow = addGroup(m_toolLine);
    m_stepStyle = addIconCombo(m_stepRow, QStringLiteral("stepStyle"), tr("Step number style"), {tr("1, 2, 3"), tr("A, B, C"), tr("I, II, III")});
    connect(m_stepStyle, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!m_syncing)
            m_target->editor().setStepStyle(static_cast<StepAnnotation::NumberStyle>(idx));
    });
    m_stepValueRow = addGroup(m_toolLine);
    m_stepValue = addSpin(m_stepValueRow, QStringLiteral("stepValue"), tr("Step number"), 1, 9999);
    connect(m_stepValue, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_target->editor().setStepNumber(v);
    });
}

void CaptureToolbar::buildMagnifierOptions()
{
    // 放大（ANN-37）
    m_magnifierRow = addGroup(m_toolLine);
    m_zoom = addSpin(m_magnifierRow, QStringLiteral("zoom"), tr("Zoom"), 1, 8);
    m_zoom->setSuffix(QStringLiteral(" ×"));
    connect(m_zoom, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_target->editor().setMagnifierZoom(v);
    });
    QToolButton* includeBelow = addButton(m_magnifierRow, QStringLiteral("includeBelow"), tr("With annotations"), tr("Magnify the annotations underneath too"), true);
    connect(includeBelow, &QToolButton::clicked, this, [this](bool on) { m_target->editor().setMagnifierIncludeAnnotations(on); });
    QToolButton* magShadow = addButton(m_magnifierRow, QStringLiteral("magShadow"), tr("Shadow"), tr("Drop shadow under the magnified area"), true);
    connect(magShadow, &QToolButton::clicked, this, [this](bool on) { m_target->editor().setMagnifierShadow(on); });
}

void CaptureToolbar::buildStrengthOptions()
{
    // 强度（ANN-29）
    m_strengthRow = addGroup(m_toolLine);
    addIconLabel(m_strengthRow, QStringLiteral("strength"), tr("Strength"));
    m_strength = addControl(m_strengthRow, new QSlider(Qt::Horizontal, m_strengthRow), QStringLiteral("strength"), tr("Strength"));
    m_strength->setRange(1, 100);
    m_strength->setFixedWidth(120);
    connect(m_strength, &QSlider::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_target->editor().setEffectStrength(v);
    });
}

void CaptureToolbar::buildStrokeOptions()
{
    // 笔宽（ANN-06）：预设（圆点大小表示粗细）+ 微调
    m_widthRow = addGroup(m_strokeLine);
    QWidget* segments = addSegments(m_widthRow);
    const QStringList presets = m_target->settings().stringValue(QStringLiteral("annotation.widthPresets")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& preset : presets) {
        const int w = preset.trimmed().toInt();
        if (w <= 0 || m_widthButtons.size() >= 5 || m_widthButtons.contains(w))
            continue;
        QToolButton* b = addButton(segments, QStringLiteral("width_%1").arg(w), tr("Pen width %1").arg(w), QString(), true);
        connect(b, &QToolButton::clicked, this, [this, w] {
            m_target->editor().setWidth(w);
            syncFromEditor();
        });
        m_widthButtons.insert(w, b);
    }
    segments->setVisible(!m_widthButtons.isEmpty());
    m_width = addSpin(m_widthRow, QStringLiteral("width"), tr("Pen width"), 1, 100);
    connect(m_width, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_syncing)
            m_target->editor().setWidth(v);
    });

    // 线型（ANN-21）、端点 / 连接（ANN-24）
    m_styleRow = addGroup(m_strokeLine);
    m_lineStyle = addIconCombo(m_styleRow, QStringLiteral("lineStyle"), tr("Line style"), {tr("Solid"), tr("Dash"), tr("Dot")});
    connect(m_lineStyle, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!m_syncing)
            m_target->editor().setPenStyle(kPenStyles[idx]);
    });
    QToolButton* capSquare = addButton(m_styleRow, QStringLiteral("capSquare"), tr("Square ends"), tr("Square line ends (off: round)"), true);
    connect(capSquare, &QToolButton::clicked, this, [this](bool on) { m_target->editor().setCapStyle(on ? Qt::SquareCap : Qt::RoundCap); });
    QToolButton* joinMiter = addButton(m_styleRow, QStringLiteral("joinMiter"), tr("Sharp corners"), tr("Sharp line joins (off: round)"), true);
    connect(joinMiter, &QToolButton::clicked, this, [this](bool on) { m_target->editor().setJoinStyle(on ? Qt::MiterJoin : Qt::RoundJoin); });
}

void CaptureToolbar::buildColorOptions()
{
    // 颜色（ANN-03、ANN-04）：当前颜色（点开自定义）+ 色板；色板来自设置，可编辑 / 排序 / 导入导出，滚轮调透明度
    auto* well = addControl(m_colorLine, new ColorButton(m_target->editor().style().stroke, true, m_colorLine), QStringLiteral("customColor"), tr("Pick a color (with opacity)"));
    well->setFixedSize(kControlHeight, kControlHeight);
    m_customColor = well;
    connect(well, &QToolButton::clicked, this, [this] {
        const QColor c = theme::getColor(m_target->editor().style().stroke, nullptr, tr("Annotation color"), QColorDialog::ShowAlphaChannel);
        if (c.isValid()) {
            m_target->editor().setColor(c);
            refreshColorButtons();
        }
    });
    m_paletteRow = addGroup(m_colorLine);
    rebuildPalette();
}

QToolButton* CaptureToolbar::makeColorButton(const QColor& color)
{
    auto* b = new ColorButton(color, false, m_paletteRow);
    b->setFixedSize(24, 24);
    b->setCheckable(true);
    const QString name = color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb);
    b->setToolTip(name);
    b->setAccessibleName(name);
    return b;
}

void CaptureToolbar::refreshColorButtons()
{
    const QColor current = m_target->editor().style().stroke;
    const QList<QColor> colors = paletteColors();
    for (int i = 0; i < m_colorButtons.size() && i < colors.size(); ++i)
        m_colorButtons[i]->setChecked(colors[i].rgba() == current.rgba());
    if (m_customColor)
        static_cast<ColorButton*>(m_customColor)->setColor(current);
}

void CaptureToolbar::syncOptions()
{
    AnnotationEditor& e = m_target->editor();
    const Tool tool = e.tool();
    const Annotation* selected = e.document().find(e.selectedId());
    const QString selectedType = selected ? selected->type() : QString();
    const bool frame = buttonTool(tool) == Tool::Rect;

    syncShapeOptions();
    m_fillRow->setVisible(frame);
    button(QStringLiteral("fill"))->setChecked(e.style().filled);
    m_radiusRow->setVisible(tool == Tool::Rect || (frame && selectedType == QLatin1String("rect")));
    m_radius->setValue(static_cast<int>(std::round(e.cornerRadius())));
    m_arrowRow->setVisible(buttonTool(tool) == Tool::Arrow);
    m_arrowStart->setCurrentIndex(static_cast<int>(e.arrowHeadStart()));
    m_arrowEnd->setCurrentIndex(static_cast<int>(e.arrowHeadEnd()));
    m_stepRow->setVisible(tool == Tool::Step || selectedType == QLatin1String("step"));
    m_stepStyle->setCurrentIndex(static_cast<int>(e.stepStyle()));
    m_stepValueRow->setVisible(selectedType == QLatin1String("step"));
    if (const auto* step = dynamic_cast<const StepAnnotation*>(selected))
        m_stepValue->setValue(step->number());
    m_magnifierRow->setVisible(tool == Tool::Magnifier || selectedType == QLatin1String("magnifier"));
    m_zoom->setValue(static_cast<int>(std::round(e.magnifierZoom())));
    button(QStringLiteral("includeBelow"))->setChecked(e.magnifierIncludeAnnotations());
    button(QStringLiteral("magShadow"))->setChecked(e.magnifierShadow());
    m_strengthRow->setVisible(tool == Tool::Mosaic || tool == Tool::Blur);
    m_strength->setValue(e.effectStrength());
    m_textRow->setVisible(tool == Tool::Text || selectedType == QLatin1String("text"));
    if (m_textRow->isVisibleTo(m_toolLine))
        syncTextOptions();

    // 选中了标注时笔宽与颜色都能改
    m_widthRow->setVisible(selected || usesWidth(e));
    m_width->setValue(e.style().width);
    for (auto it = m_widthButtons.cbegin(); it != m_widthButtons.cend(); ++it)
        it.value()->setChecked(it.key() == e.style().width);
    m_styleRow->setVisible(usesLineStyle(tool));
    m_lineStyle->setCurrentIndex(static_cast<int>(std::find(std::begin(kPenStyles), std::end(kPenStyles), e.style().penStyle) - std::begin(kPenStyles)));
    button(QStringLiteral("capSquare"))->setChecked(e.style().capStyle == Qt::SquareCap);
    button(QStringLiteral("joinMiter"))->setChecked(e.style().joinStyle == Qt::MiterJoin);
    refreshColorButtons();

    m_colorLine->setVisible(selected || usesColor(tool));
    for (QWidget* line : {m_toolLine, m_strokeLine}) {
        const QList<QWidget*> groups = line->findChildren<QWidget*>(Qt::FindDirectChildrenOnly);
        line->setVisible(std::any_of(groups.cbegin(), groups.cend(), [line](const QWidget* g) { return g->isVisibleTo(line); }));
    }
}

void CaptureToolbar::syncTextOptions()
{
    const AnnotationEditor& e = m_target->editor();
    m_fontCombo->setCurrentFont(e.textFont());
    m_fontSize->setValue(std::max(6, e.textFont().pixelSize()));
    button(QStringLiteral("bold"))->setChecked(e.textFont().bold());
    button(QStringLiteral("italic"))->setChecked(e.textFont().italic());
    button(QStringLiteral("outline"))->setChecked(e.textDecor().outline);
    button(QStringLiteral("background"))->setChecked(e.textDecor().background);
    button(QStringLiteral("textShadow"))->setChecked(e.textDecor().shadow);
}

// 形状分段按钮：只显示当前工具可选的形状
void CaptureToolbar::syncShapeOptions()
{
    const AnnotationEditor& e = m_target->editor();
    const Tool tool = e.tool();
    const bool frame = buttonTool(tool) == Tool::Rect;
    const bool line = buttonTool(tool) == Tool::Arrow;
    const bool effect = tool == Tool::Mosaic || tool == Tool::Blur || tool == Tool::Eraser;
    const bool area = frame || effect || tool == Tool::Magnifier || tool == Tool::Spotlight || tool == Tool::SmartErase;
    const bool highlighter = tool == Tool::Highlighter;
    int idx = static_cast<int>(e.effectShape());
    if (frame)
        idx = tool == Tool::Ellipse ? 2 : 1;
    else if (highlighter)
        idx = e.highlighterShape() == HighlighterAnnotation::Shape::Brush ? 0 : 1;
    else if (tool == Tool::Eraser)
        idx = static_cast<int>(e.eraserShape());
    else if (tool == Tool::Magnifier)
        idx = e.magnifierShape() == MagnifierAnnotation::Shape::Ellipse ? 2 : 1;
    else if (tool == Tool::Spotlight)
        idx = e.spotlightShape() == SpotlightAnnotation::Shape::Ellipse ? 2 : 1;
    else if (tool == Tool::SmartErase)
        idx = std::max(idx, 1); // 没有画笔形状，画笔按矩形处理

    m_shapeRow->setVisible(line || highlighter || area);
    auto sync = [this](const QString& name, bool visible, bool checked) {
        QToolButton* b = button(name);
        b->setVisible(visible);
        b->setChecked(checked);
    };
    sync(QStringLiteral("shape_brush"), highlighter || effect, idx == 0);
    sync(QStringLiteral("shape_rect"), highlighter || area, idx == 1);
    sync(QStringLiteral("shape_ellipse"), area, idx == 2);
    sync(QStringLiteral("shape_arrow"), line, tool == Tool::Arrow);
    sync(QStringLiteral("shape_line"), line, tool == Tool::Line);
}

} // namespace ss
