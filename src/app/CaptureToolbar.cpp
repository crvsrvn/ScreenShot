#include "app/CaptureToolbar.h"

#include "app/Theme.h"
#include "app/ToolbarIcons.h"
#include "app/WindowChrome.h"

#include "core/config/Settings.h"

#include <QCoreApplication>
#include <QColorDialog>
#include <QCursor>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QMenu>
#include <QWheelEvent>
#include <QHBoxLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <tuple>

namespace ss {

namespace {

const QList<QColor> kPalette{QColor(230, 60, 60), QColor(255, 160, 0), QColor(255, 230, 0), QColor(60, 180, 75),
                             QColor(40, 120, 220), QColor(150, 60, 220), QColor(255, 255, 255), QColor(0, 0, 0)};

struct ToolDef {
    AnnotationEditor::Tool tool;
    const char* name;
    const char* text;
    const char* tip;
};

const ToolDef kTools[] = {
    {AnnotationEditor::Tool::Rect, "rect", QT_TRANSLATE_NOOP("CaptureToolbar", "Rect"), QT_TRANSLATE_NOOP("CaptureToolbar", "Rectangle / ellipse (Ctrl+1 / Ctrl+2)")},
    {AnnotationEditor::Tool::Ellipse, "ellipse", QT_TRANSLATE_NOOP("CaptureToolbar", "Ellipse"), QT_TRANSLATE_NOOP("CaptureToolbar", "Ellipse (Ctrl+2)")},
    {AnnotationEditor::Tool::Line, "line", QT_TRANSLATE_NOOP("CaptureToolbar", "Line"), QT_TRANSLATE_NOOP("CaptureToolbar", "Line / polyline (Ctrl+3); Tab switches to arrow")},
    {AnnotationEditor::Tool::Arrow, "arrow", QT_TRANSLATE_NOOP("CaptureToolbar", "Arrow"), QT_TRANSLATE_NOOP("CaptureToolbar", "Arrow / line (Ctrl+4 / Ctrl+3); Tab switches between them")},
    {AnnotationEditor::Tool::Pencil, "pencil", QT_TRANSLATE_NOOP("CaptureToolbar", "Pencil"), QT_TRANSLATE_NOOP("CaptureToolbar", "Pencil (B); Shift for a straight line")},
    {AnnotationEditor::Tool::Highlighter, "highlighter", QT_TRANSLATE_NOOP("CaptureToolbar", "Marker"), QT_TRANSLATE_NOOP("CaptureToolbar", "Highlighter (Ctrl+5)")},
    {AnnotationEditor::Tool::Mosaic, "mosaic", QT_TRANSLATE_NOOP("CaptureToolbar", "Mosaic"), QT_TRANSLATE_NOOP("CaptureToolbar", "Mosaic (Ctrl+6)")},
    {AnnotationEditor::Tool::Blur, "blur", QT_TRANSLATE_NOOP("CaptureToolbar", "Blur"), QT_TRANSLATE_NOOP("CaptureToolbar", "Gaussian blur (Ctrl+7)")},
    {AnnotationEditor::Tool::Text, "text", QT_TRANSLATE_NOOP("CaptureToolbar", "Text"), QT_TRANSLATE_NOOP("CaptureToolbar", "Text (T); right-click to finish")},
    {AnnotationEditor::Tool::Eraser, "eraser", QT_TRANSLATE_NOOP("CaptureToolbar", "Eraser"), QT_TRANSLATE_NOOP("CaptureToolbar", "Eraser (Ctrl+8): erases annotations only")},
    {AnnotationEditor::Tool::Step, "step", QT_TRANSLATE_NOOP("CaptureToolbar", "Step"), QT_TRANSLATE_NOOP("CaptureToolbar", "Step number (N): click to add, drag to add a pointer, double-click to add a note")},
    {AnnotationEditor::Tool::Magnifier, "magnifier", QT_TRANSLATE_NOOP("CaptureToolbar", "Magnify"), QT_TRANSLATE_NOOP("CaptureToolbar", "Magnifier (M): drag the area to enlarge")},
    {AnnotationEditor::Tool::Spotlight, "spotlight", QT_TRANSLATE_NOOP("CaptureToolbar", "Spotlight"), QT_TRANSLATE_NOOP("CaptureToolbar", "Spotlight: darken everything outside the area")},
    {AnnotationEditor::Tool::SmartErase, "smartErase", QT_TRANSLATE_NOOP("CaptureToolbar", "Smart erase"), QT_TRANSLATE_NOOP("CaptureToolbar", "Smart erase: fill the area from its surroundings")},
};

// 工具表里的文案按声明时的上下文查翻译
QString trTool(const char* source) { return QCoreApplication::translate("CaptureToolbar", source); }

} // namespace

void CaptureToolbar::rebuildTools()
{
    auto* row = static_cast<QHBoxLayout*>(m_tools->layout());
    const QStringList common = m_target->settings().stringValue(QStringLiteral("annotation.toolbarCommon")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    QList<const ToolDef*> ordered;
    for (const QString& name : common)
        for (const auto& d : kTools)
            if (name.trimmed() == QLatin1String(d.name) && m_toolButtons.contains(name.trimmed()) && !ordered.contains(&d))
                ordered.append(&d);
    // 先全部摘下，再按常用区顺序插到主栏行首，其余按工具表顺序放进“更多”面板
    auto* moreRow = static_cast<QHBoxLayout*>(m_moreTools->layout());
    for (QToolButton* b : std::as_const(m_toolButtons)) {
        row->removeWidget(b);
        moreRow->removeWidget(b);
    }
    int index = 0;
    for (const ToolDef* d : ordered)
        row->insertWidget(index++, m_toolButtons.value(QString::fromLatin1(d->name)));
    for (const auto& d : kTools)
        if (!ordered.contains(&d) && m_toolButtons.contains(QString::fromLatin1(d.name)))
            moreRow->addWidget(m_toolButtons.value(QString::fromLatin1(d.name)));
    for (QToolButton* b : std::as_const(m_toolButtons))
        b->show(); // 换了父控件的按钮需要重新显示
    m_moreTools->setVisible(ordered.size() < m_toolButtons.size());
    m_recentButton->setVisible(false);
    m_recentTool = AnnotationEditor::Tool::None;
    adjustSize();
}

AnnotationEditor::Tool CaptureToolbar::buttonTool(AnnotationEditor::Tool tool)
{
    if (tool == AnnotationEditor::Tool::Ellipse)
        return AnnotationEditor::Tool::Rect;
    if (tool == AnnotationEditor::Tool::Line)
        return AnnotationEditor::Tool::Arrow;
    return tool;
}

const char* CaptureToolbar::kToolText(AnnotationEditor::Tool tool)
{
    for (const auto& d : kTools)
        if (d.tool == tool)
            return d.text;
    return "";
}

QString CaptureToolbar::toolName(AnnotationEditor::Tool tool)
{
    for (const auto& d : kTools)
        if (d.tool == tool)
            return QString::fromLatin1(d.name);
    return QStringLiteral("none");
}

AnnotationEditor::Tool CaptureToolbar::toolFromName(const QString& name)
{
    for (const auto& d : kTools)
        if (name == QLatin1String(d.name))
            return d.tool;
    return AnnotationEditor::Tool::None;
}

CaptureToolbar::CaptureToolbar(ToolbarTarget* target)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
    , m_target(target)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_AlwaysShowToolTips); // 工具栏从不激活，Qt 默认只给激活窗口显示悬停提示
    theme::makeSurface(this); // 与 AITranslator 截图翻译的工具栏一致：金色描边的圆角面板，内边距与间距 6
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    m_tools = new QWidget(this);
    auto* row = new QHBoxLayout(m_tools);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    layout->addWidget(m_tools, 0, Qt::AlignLeft); // 选项行更宽时不把主栏按钮拉开
    // 自定义工具栏（ANN-14）：常用区按设置顺序；其余折叠进“更多”；最近从折叠区用过的工具有一个浮动按钮
    for (const auto& d : kTools) {
        if (buttonTool(d.tool) != d.tool)
            continue;
        QToolButton* b = addButton(m_tools, QString::fromLatin1(d.name), trTool(d.text), trTool(d.tip), true);
        m_toolButtons.insert(QString::fromLatin1(d.name), b);
        const AnnotationEditor::Tool tool = d.tool;
        connect(b, &QToolButton::clicked, this, [this, tool, b](bool checked) {
            if (m_syncing)
                return;
            m_target->setTool(checked ? tool : AnnotationEditor::Tool::None);
            if (!checked)
                b->setChecked(false);
        });
    }
    m_recentButton = addButton(m_tools, QStringLiteral("recent"), QString(), tr("Last tool used from More"), true);
    m_recentButton->setVisible(false);
    connect(m_recentButton, &QToolButton::clicked, this, [this](bool checked) {
        if (!m_syncing)
            m_target->setTool(checked ? m_recentTool : AnnotationEditor::Tool::None);
    });
    // “更多”（参考 PixPin 的副区）：弹出面板两行图标按钮，第一行是折叠的工具，第二行是低频操作
    m_moreButton = addButton(m_tools, QStringLiteral("more"), tr("More"), tr("More tools and options"));
    auto* moreMenu = new QMenu(m_moreButton);
    moreMenu->setAttribute(Qt::WA_AlwaysShowToolTips);
    auto* morePanel = new QWidget(moreMenu);
    auto* panelLayout = new QVBoxLayout(morePanel);
    panelLayout->setContentsMargins(6, 3, 6, 3);
    panelLayout->setSpacing(6);
    for (QWidget** panelRow : {&m_moreTools, &m_moreActions}) {
        *panelRow = new QWidget(morePanel);
        auto* l = new QHBoxLayout(*panelRow);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(6);
        panelLayout->addWidget(*panelRow, 0, Qt::AlignLeft); // 两行按钮各自靠左，不被拉宽
    }
    auto* panelAction = new QWidgetAction(moreMenu);
    panelAction->setDefaultWidget(morePanel);
    moreMenu->addAction(panelAction);
    m_moreButton->setMenu(moreMenu);
    m_moreButton->setPopupMode(QToolButton::InstantPopup);
    rebuildTools();
    connect(&target->settings(), &Settings::changed, this, [this](const QString& key, const QVariant&) {
        if (key == QLatin1String("annotation.toolbarCommon"))
            rebuildTools();
        else if (key == QLatin1String("annotation.palette") && m_paletteRow)
            rebuildPalette();
    });
    auto* sep = new QFrame(m_tools);
    sep->setFrameShape(QFrame::VLine);
    row->addWidget(sep);
    // 主栏只留输出：二维码（检测到才出现）/ 钉图 / 保存 / 取消 / 复制；复制即完成，放在最右（与 Snipaste、微信截图一致）
    QToolButton* codesButton = addButton(m_tools, QStringLiteral("codes"), tr("QR"), tr("Decode QR codes / barcodes in the selection"));
    connect(codesButton, &QToolButton::clicked, this, [this] { m_target->detectCodes(); });
    codesButton->setVisible(false);
    QToolButton* pinButton = addButton(m_tools, QStringLiteral("pin"), tr("Pin"), tr("Pin to screen (Ctrl+T)"));
    connect(pinButton, &QToolButton::clicked, this, [this] { m_target->pin(); });
    pinButton->setVisible(target->supportsPin());
    connect(addButton(m_tools, QStringLiteral("save"), tr("Save"), tr("Save to file (Ctrl+S)")), &QToolButton::clicked, this, [this] { m_target->save(); });
    connect(addButton(m_tools, QStringLiteral("cancel"), tr("Cancel"), tr("Cancel (Esc)")), &QToolButton::clicked, this, [this] { m_target->cancel(); });
    connect(addButton(m_tools, QStringLiteral("copy"), tr("Copy"), tr("Copy to clipboard (Enter)")), &QToolButton::clicked, this, [this] { m_target->copy(); });

    // 低频操作收进“更多”面板第二行
    connect(addButton(m_moreActions, QStringLiteral("clear"), tr("Clear"), tr("Remove all annotations (undoable)")), &QToolButton::clicked, this, [this] { m_target->editor().clearAll(); });
    QToolButton* modeButton = addButton(m_moreActions, QStringLiteral("mode"), tr("Capture"), tr("Mode: capture / scrolling capture / recording (Ctrl+Tab)"));
    connect(modeButton, &QToolButton::clicked, this, [this] { m_target->cycleMode(); });
    modeButton->setVisible(target->supportsCaptureOptions());
    QToolButton* scrollButton = addButton(m_moreActions, QStringLiteral("scroll"), tr("Scroll"), tr("Scrolling capture (Ctrl+L)"));
    connect(scrollButton, &QToolButton::clicked, this, [this] { m_target->startScroll(); });
    scrollButton->setVisible(target->supportsScroll());
    for (const auto& [name, text, tip] : QList<std::tuple<QString, QString, QString>>{{QStringLiteral("ratio"), tr("1:1 lock"), tr("Keep the current aspect ratio while resizing (Shift drags a square)")},
                                                                                     {QStringLiteral("shadow"), tr("Shadow"), tr("Add a shadow to the output")},
                                                                                     {QStringLiteral("border"), tr("Border"), tr("Add a border to the output")}}) {
        QToolButton* b = addButton(m_moreActions, name, text, tip, true);
        b->setVisible(target->supportsCaptureOptions());
        const QString n = name;
        connect(b, &QToolButton::clicked, this, [this, n](bool checked) {
            if (n == QLatin1String("ratio"))
                m_target->setRatioLocked(checked);
            else if (n == QLatin1String("shadow"))
                m_target->setShadowEnabled(checked);
            else
                m_target->setBorderEnabled(checked);
        });
    }
    // 在面板里点了任何按钮都收起面板（工具按钮可能随设置在主栏 / 面板间移动，对收起的面板 hide 无副作用）
    for (QToolButton* b : m_toolButtons.values() + m_moreActions->findChildren<QToolButton*>())
        connect(b, &QToolButton::clicked, moreMenu, &QWidget::hide);

    buildOptions();
    layout->addWidget(m_options);
    m_options->hide();

    connect(&target->editor(), &AnnotationEditor::toolChanged, this, [this] { syncFromEditor(); });
    connect(&target->editor(), &AnnotationEditor::selectionChanged, this, [this] { syncFromEditor(); });
    connect(&target->editor(), &AnnotationEditor::styleChanged, this, [this] {
        if (!m_syncing)
            syncFromEditor();
    });
}

QToolButton* CaptureToolbar::addButton(QWidget* row, const QString& name, const QString& text, const QString& tooltip, bool checkable)
{
    auto* b = new QToolButton(row);
    b->setObjectName(name);
    if (hasToolbarIcon(name)) {
        b->setIcon(toolbarIcon(name));
        b->setIconSize(QSize(18, 18));
        const bool option = m_options && m_options->isAncestorOf(row);
        b->setFixedSize(option ? QSize(28, row->property("segmented").toBool() ? 26 : 28) : QSize(32, 32));
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setToolTip(tooltip.isEmpty() ? text : tooltip.startsWith(text) ? tooltip : text + QStringLiteral(" - ") + tooltip);
    } else {
        b->setText(text);
        b->setToolTip(tooltip);
    }
    b->setAccessibleName(text);
    b->setCheckable(checkable);
    b->setFocusPolicy(Qt::NoFocus);
    row->layout()->addWidget(b);
    return b;
}

QList<QColor> CaptureToolbar::paletteColors() const
{
    QList<QColor> colors;
    for (const QString& s : m_target->settings().stringValue(QStringLiteral("annotation.palette")).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QColor c = QColor::fromString(s.trimmed());
        if (c.isValid())
            colors.append(c);
    }
    if (colors.isEmpty())
        colors = kPalette;
    return colors;
}

void CaptureToolbar::savePalette(const QList<QColor>& colors)
{
    QStringList names;
    for (const QColor& c : colors)
        names.append(c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb));
    m_target->settings().setValue(QStringLiteral("annotation.palette"), names.join(QLatin1Char(',')));
    rebuildPalette();
}

bool CaptureToolbar::exportPalette(const QString& path) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    for (const QColor& c : paletteColors())
        f.write((c.name(QColor::HexArgb) + QLatin1Char('\n')).toUtf8());
    return true;
}

bool CaptureToolbar::importPalette(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QList<QColor> colors;
    for (const QByteArray& line : f.readAll().split('\n')) {
        const QColor c = QColor::fromString(QString::fromUtf8(line).trimmed());
        if (c.isValid())
            colors.append(c);
    }
    if (colors.isEmpty())
        return false;
    savePalette(colors);
    return true;
}

void CaptureToolbar::rebuildPalette()
{
    for (QToolButton* b : m_colorButtons)
        delete b;
    m_colorButtons.clear();
    auto* layout = static_cast<QHBoxLayout*>(m_paletteRow->layout());
    const QList<QColor> colors = paletteColors();
    for (int i = 0; i < colors.size(); ++i) {
        QToolButton* b = makeColorButton(colors[i]);
        b->setObjectName(QStringLiteral("color_%1").arg(i));
        b->setFocusPolicy(Qt::NoFocus);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->installEventFilter(this);
        connect(b, &QToolButton::clicked, this, [this, i] {
            m_target->editor().setColor(paletteColors().value(i));
            refreshColorButtons();
        });
        connect(b, &QToolButton::customContextMenuRequested, this, [this, i](QPoint pos) {
            // 色板编辑（ANN-04）
            QList<QColor> colors = paletteColors();
            QMenu menu;
            QAction* edit = menu.addAction(tr("Edit color..."));
            QAction* add = menu.addAction(tr("Add color..."));
            QAction* remove = menu.addAction(tr("Remove"));
            QAction* left = menu.addAction(tr("Move left"));
            QAction* right = menu.addAction(tr("Move right"));
            menu.addSeparator();
            QAction* imp = menu.addAction(tr("Import palette..."));
            QAction* exp = menu.addAction(tr("Export palette..."));
            QAction* chosen = menu.exec(m_colorButtons.value(i) ? m_colorButtons[i]->mapToGlobal(pos) : QCursor::pos());
            if (chosen == edit) {
                const QColor c = theme::getColor(colors[i], nullptr, tr("Palette color"), QColorDialog::ShowAlphaChannel);
                if (c.isValid()) {
                    colors[i] = c;
                    savePalette(colors);
                }
            } else if (chosen == add) {
                const QColor c = theme::getColor(colors[i], nullptr, tr("Palette color"), QColorDialog::ShowAlphaChannel);
                if (c.isValid()) {
                    colors.insert(i + 1, c);
                    savePalette(colors);
                }
            } else if (chosen == remove && colors.size() > 1) {
                colors.removeAt(i);
                savePalette(colors);
            } else if (chosen == left && i > 0) {
                colors.swapItemsAt(i, i - 1);
                savePalette(colors);
            } else if (chosen == right && i + 1 < colors.size()) {
                colors.swapItemsAt(i, i + 1);
                savePalette(colors);
            } else if (chosen == imp) {
                const QString path = QFileDialog::getOpenFileName(nullptr, tr("Import palette"), QString(), tr("Palette (*.txt)"));
                if (!path.isEmpty())
                    importPalette(path);
            } else if (chosen == exp) {
                const QString path = QFileDialog::getSaveFileName(nullptr, tr("Export palette"), QStringLiteral("palette.txt"), tr("Palette (*.txt)"));
                if (!path.isEmpty())
                    exportPalette(path);
            }
        });
        layout->addWidget(b);
        m_colorButtons.append(b);
    }
    refreshColorButtons();
}

void CaptureToolbar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (isVisible())
        m_target->layoutToolbar();
}

bool CaptureToolbar::eventFilter(QObject* watched, QEvent* event)
{
    // 颜色按钮上滚轮：调整该色的透明度并应用（ANN-04）
    if (event->type() == QEvent::Wheel) {
        const int index = static_cast<int>(m_colorButtons.indexOf(qobject_cast<QToolButton*>(watched)));
        if (index >= 0) {
            const int steps = static_cast<QWheelEvent*>(event)->angleDelta().y() / 120;
            QList<QColor> colors = paletteColors();
            QColor c = colors[index];
            c.setAlpha(std::clamp(c.alpha() + steps * 10, 10, 255));
            colors[index] = c;
            savePalette(colors);
            m_target->editor().setColor(c);
            refreshColorButtons();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void CaptureToolbar::syncFromEditor()
{
    m_syncing = true;
    AnnotationEditor& e = m_target->editor();
    const bool annotating = m_target->annotating();
    const AnnotationEditor::Tool tool = e.tool();
    for (auto it = m_toolButtons.cbegin(); it != m_toolButtons.cend(); ++it)
        it.value()->setChecked(annotating && toolFromName(it.key()) == buttonTool(tool));
    // 折叠区工具被使用：显示“最近”浮动按钮（ANN-14）
    const QString shown = toolName(buttonTool(tool));
    if (tool != AnnotationEditor::Tool::None && m_toolButtons.contains(shown) && m_toolButtons.value(shown)->parentWidget() == m_moreTools) {
        m_recentTool = buttonTool(tool);
        m_recentButton->setIcon(toolbarIcon(shown));
        m_recentButton->setToolTip(trTool(kToolText(m_recentTool)));
        m_recentButton->setVisible(true);
    }
    m_recentButton->setChecked(annotating && m_recentButton->isVisibleTo(m_tools) && buttonTool(tool) == m_recentTool);
    if (auto* b = button(QStringLiteral("ratio")))
        b->setChecked(m_target->ratioLocked());
    if (auto* b = button(QStringLiteral("shadow")))
        b->setChecked(m_target->shadowEnabled());
    if (auto* b = button(QStringLiteral("border")))
        b->setChecked(m_target->borderEnabled());
    if (auto* b = button(QStringLiteral("mode")); b && m_target->supportsCaptureOptions()) {
        b->setIcon(toolbarIcon(m_target->modeIconName()));
        b->setToolTip(m_target->modeName() + QStringLiteral(" - ") + tr("Mode: capture / scrolling capture / recording (Ctrl+Tab)"));
    }
    if (auto* b = button(QStringLiteral("codes"))) {
        const QString mode = m_target->settings().stringValue(QStringLiteral("capture.qrDetect"));
        b->setVisible(m_target->supportsCaptureOptions() && (mode == QLatin1String("manual") || m_target->hasCodes()));
        b->setToolTip(m_target->hasCodes() ? tr("QR code / barcode found - click to decode") : tr("Decode QR codes / barcodes in the selection"));
    }
    const bool showOptions = annotating && (tool != AnnotationEditor::Tool::None || e.selectedId() >= 0);
    m_options->setVisible(showOptions);
    if (showOptions)
        syncOptions();
    // 布局失效默认等事件循环才逐层上报：这里立即让各层尺寸缓存失效，大小才能马上收放
    for (QWidget* w : findChildren<QWidget*>())
        if (w->layout())
            w->updateGeometry();
    adjustSize();
    m_syncing = false;
}

QToolButton* CaptureToolbar::button(const QString& name) const
{
    return findChild<QToolButton*>(name);
}

} // namespace ss
