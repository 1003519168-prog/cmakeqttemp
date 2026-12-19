#include <QApplication>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextFormat>
#include <QSyntaxHighlighter>
#include <QRegularExpression>
#include <QTabWidget>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QStringConverter>
#include <QMessageBox>
#include <QMenuBar>
#include <QAction>
#include <QToolBar>
#include <QStatusBar>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDockWidget>
#include <QTreeView>
#include <QFileSystemModel>
#include <QFileInfo>
#include <QDir>
#include <QKeySequence>
#include <QCloseEvent>
#include <QFontDatabase>
#include <QScroller>
#include <QStandardPaths>
#include <QList>
#include <QVector>

// ---------------------------------------------------------------------------
// Helper: Pick JetBrains Mono if installed, otherwise best system monospace
// ---------------------------------------------------------------------------
static QFont makeTerminalFont(int pointSize) {
    QFont font;
    if (QFontDatabase::hasFamily("JetBrains Mono")) {
        font = QFont("JetBrains Mono", pointSize);
    } else {
        font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPointSize(pointSize);
    }
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    return font;
}

// ---------------------------------------------------------------------------
// 1. Extension-Aware Multi-Language Syntax Highlighter (no Q_OBJECT)
// ---------------------------------------------------------------------------
class SimpleHighlighter : public QSyntaxHighlighter {
public:
    explicit SimpleHighlighter(QTextDocument *parent = nullptr)
        : QSyntaxHighlighter(parent) {
        buildPalette();
        setExtension("cpp");
    }

    void setExtension(const QString &ext) {
        QString e = ext.toLower();
        if (e == m_ext && !m_rules.isEmpty()) return;
        m_ext = e;
        m_rules.clear();
        m_useCBlockComment = false;
        m_useHtmlBlockComment = false;

        if (e == "py" || e == "pyw") {
            addPythonRules();
        } else if (e == "json") {
            addJsonRules();
        } else if (e == "html" || e == "htm" || e == "xml" || e == "svg" || e == "ui") {
            addMarkupRules();
        } else if (e == "md" || e == "markdown") {
            addMarkdownRules();
        } else if (e == "sh" || e == "bash" || e == "yml" || e == "yaml" || e == "toml" || e == "ini") {
            addConfigShellRules();
        } else {
            addCLikeRules();
        }
        rehighlight();
    }

    QString extension() const { return m_ext; }

protected:
    void highlightBlock(const QString &text) override {
        for (const auto &rule : m_rules) {
            auto it = rule.pattern.globalMatch(text);
            while (it.hasNext()) {
                auto match = it.next();
                setFormat(match.capturedStart(), match.capturedLength(), rule.format);
            }
        }

        if (m_useCBlockComment) {
            highlightMultiLine(text, m_cCommentStart, m_cCommentEnd, m_commentFmt, 1);
        } else if (m_useHtmlBlockComment) {
            highlightMultiLine(text, m_htmlCommentStart, m_htmlCommentEnd, m_commentFmt, 2);
        } else {
            setCurrentBlockState(0);
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };

    QVector<Rule> m_rules;
    QString m_ext;
    bool m_useCBlockComment = false;
    bool m_useHtmlBlockComment = false;

    QRegularExpression m_cCommentStart{R"(/\*)"};
    QRegularExpression m_cCommentEnd{R"(\*/)"};
    QRegularExpression m_htmlCommentStart{R"(<!--)"};
    QRegularExpression m_htmlCommentEnd{R"(-->)"};

    QTextCharFormat m_keywordFmt, m_typeFmt, m_stringFmt, m_numberFmt;
    QTextCharFormat m_funcFmt, m_preprocFmt, m_commentFmt, m_tagFmt, m_headingFmt;

    static QTextCharFormat makeFmt(const QString &color, bool bold = false, bool italic = false) {
        QTextCharFormat fmt;
        fmt.setForeground(QColor(color));
        if (bold) fmt.setFontWeight(QFont::Bold);
        if (italic) fmt.setFontItalic(true);
        return fmt;
    }

    void buildPalette() {
        // High-contrast terminal / phosphor palette
        m_keywordFmt = makeFmt("#5AF78E", true);   // Terminal green
        m_typeFmt    = makeFmt("#F3F99D");         // Soft yellow
        m_stringFmt  = makeFmt("#9AEDFE");         // Cyan
        m_numberFmt  = makeFmt("#FF9F43");         // Amber
        m_funcFmt    = makeFmt("#57C7FF");         // Bright blue
        m_preprocFmt = makeFmt("#FF6AC1");         // Magenta
        m_commentFmt = makeFmt("#606F7B", false, true);
        m_tagFmt     = makeFmt("#FF5C57");         // Red
        m_headingFmt = makeFmt("#5AF78E", true);
    }

    void addKeywords(const QStringList &kws) {
        for (const auto &kw : kws) {
            m_rules.append({QRegularExpression(QStringLiteral("\\b%1\\b").arg(kw)), m_keywordFmt});
        }
    }

    void highlightMultiLine(const QString &text, const QRegularExpression &startRe,
                            const QRegularExpression &endRe, const QTextCharFormat &fmt, int stateId) {
        setCurrentBlockState(0);
        int startIndex = (previousBlockState() != stateId) ? text.indexOf(startRe) : 0;
        while (startIndex >= 0) {
            if (previousBlockState() != stateId && format(startIndex).foreground().color() == m_stringFmt.foreground().color()) {
                startIndex = text.indexOf(startRe, startIndex + 2);
                continue;
            }
            auto match = endRe.match(text, startIndex);
            int endIndex = match.capturedStart();
            int len = 0;
            if (endIndex == -1) {
                setCurrentBlockState(stateId);
                len = text.length() - startIndex;
            } else {
                len = endIndex - startIndex + match.capturedLength();
            }
            setFormat(startIndex, len, fmt);
            startIndex = text.indexOf(startRe, startIndex + len);
        }
    }

    void addCLikeRules() {
        m_useCBlockComment = true;
        addKeywords({
            "alignas","alignof","auto","bool","break","case","catch","char","class",
            "const","constexpr","continue","default","delete","do","double","else",
            "enum","explicit","export","extends","extern","false","final","finally",
            "float","for","friend","function","goto","if","implements","import","in",
            "inline","int","interface","let","long","namespace","new","noexcept","null",
            "nullptr","operator","override","package","private","protected","public",
            "return","short","signed","sizeof","static","struct","switch","template",
            "this","throw","true","try","typedef","typename","union","unsigned","using",
            "var","virtual","void","volatile","while","async","await","fun","val"
        });
        m_rules.append({QRegularExpression(R"(\b[Q][A-Z][A-Za-z0-9_]*\b)"), m_typeFmt});
        m_rules.append({QRegularExpression(R"(\b(std|string|vector|map|size_t|uint\d+_t|int\d+_t|String|Object|List)\b)"), m_typeFmt});
        m_rules.append({QRegularExpression(R"(^\s*#\s*[a-zA-Z]+)"), m_preprocFmt});
        m_rules.append({QRegularExpression(R"(\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\())"), m_funcFmt});
        m_rules.append({QRegularExpression(R"(\b(0x[0-9A-Fa-f]+|\d+(\.\d+)?[uUlLfF]*)\b)"), m_numberFmt});
        m_rules.append({QRegularExpression(R"(//[^\n]*)"), m_commentFmt});
        m_rules.append({QRegularExpression(R"RE("([^"\\]|\\.)*")RE"), m_stringFmt});
        m_rules.append({QRegularExpression(R"RE('([^'\\]|\\.)*')RE"), m_stringFmt});
    }

    void addPythonRules() {
        addKeywords({
            "and","as","assert","async","await","break","class","continue","def","del",
            "elif","else","except","False","finally","for","from","global","if","import",
            "in","is","lambda","None","nonlocal","not","or","pass","raise","return",
            "True","try","while","with","yield","match","case"
        });
        m_rules.append({QRegularExpression(R"(^\s*@[A-Za-z0-9_\.]+)"), m_preprocFmt});
        m_rules.append({QRegularExpression(R"(\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\())"), m_funcFmt});
        m_rules.append({QRegularExpression(R"(\b\d+(\.\d+)?\b)"), m_numberFmt});
        m_rules.append({QRegularExpression(R"(#[^\n]*)"), m_commentFmt});
        m_rules.append({QRegularExpression(R"RE("([^"\\]|\\.)*")RE"), m_stringFmt});
        m_rules.append({QRegularExpression(R"RE('([^'\\]|\\.)*')RE"), m_stringFmt});
    }

    void addJsonRules() {
        m_rules.append({QRegularExpression(R"(\b(true|false|null)\b)"), m_keywordFmt});
        m_rules.append({QRegularExpression(R"(\b-?\d+(\.\d+)?([eE][+-]?\d+)?\b)"), m_numberFmt});
        m_rules.append({QRegularExpression(R"RE("([^"\\]|\\.)*")RE"), m_stringFmt});
        m_rules.append({QRegularExpression(R"RE("([^"\\]|\\.)*"(?=\s*:))RE"), m_funcFmt});
    }

    void addMarkupRules() {
        m_useHtmlBlockComment = true;
        m_rules.append({QRegularExpression(R"(</?[A-Za-z0-9_:\-]+|/?>)"), m_tagFmt});
        m_rules.append({QRegularExpression(R"(\b[A-Za-z_:][A-Za-z0-9_:\.-]*(?=\s*=))"), m_typeFmt});
        m_rules.append({QRegularExpression(R"RE("([^"]*)")RE"), m_stringFmt});
        m_rules.append({QRegularExpression(R"RE('([^']*)')RE"), m_stringFmt});
    }

    void addMarkdownRules() {
        m_rules.append({QRegularExpression(R"(^#{1,6}\s+.*$)"), m_headingFmt});
        m_rules.append({QRegularExpression(R"(`[^`]+`)"), m_stringFmt});
        m_rules.append({QRegularExpression(R"(\*\*[^\*]+\*\*)"), m_typeFmt});
        m_rules.append({QRegularExpression(R"(\*[^\*]+\*)"), m_keywordFmt});
    }

    void addConfigShellRules() {
        addKeywords({"if","then","else","elif","fi","for","do","done","while","case","esac","function","return","export","true","false"});
        m_rules.append({QRegularExpression(R"(^\s*[A-Za-z0-9_\-\.]+(?=\s*[:=]))"), m_funcFmt});
        m_rules.append({QRegularExpression(R"(\$[A-Za-z_][A-Za-z0-9_]*|\$\{[^\}]+\})"), m_typeFmt});
        m_rules.append({QRegularExpression(R"(\b\d+(\.\d+)?\b)"), m_numberFmt});
        m_rules.append({QRegularExpression(R"(#[^\n]*)"), m_commentFmt});
        m_rules.append({QRegularExpression(R"RE("([^"\\]|\\.)*")RE"), m_stringFmt});
        m_rules.append({QRegularExpression(R"RE('([^'\\]|\\.)*')RE"), m_stringFmt});
    }
};

// ---------------------------------------------------------------------------
// 2. Code Editor: Terminal Look, Line Numbers, Auto-Indent, Android Fixes
// ---------------------------------------------------------------------------
class CodeEditor : public QPlainTextEdit {
public:
    explicit CodeEditor(QWidget *parent = nullptr) : QPlainTextEdit(parent) {
        m_lineNumberArea = new LineNumberArea(this);
        m_highlighter = new SimpleHighlighter(document());

#ifdef Q_OS_ANDROID
        setFont(makeTerminalFont(12));
        setInputMethodHints(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase | Qt::ImhMultiLine);
#else
        setFont(makeTerminalFont(11));
#endif
        updateTabStop();
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setFrameShape(QFrame::NoFrame);

        connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
        connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea);
        connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

#ifdef Q_OS_ANDROID
        // Force Qt 6 Android backing store to flush frames on every edit/cursor move
        connect(this, &QPlainTextEdit::textChanged, this, [this]() {
            viewport()->update();
            m_lineNumberArea->update();
        });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
            viewport()->update();
            m_lineNumberArea->update();
        });
#endif

        updateLineNumberAreaWidth(0);
        highlightCurrentLine();
    }

    void adjustZoom(int delta) {
        QFont f = font();
        int next = qBound(7, f.pointSize() + delta, 32);
        f.setPointSize(next);
        setFont(f);
        updateTabStop();
        updateLineNumberAreaWidth(0);
        m_lineNumberArea->update();
        viewport()->update();
    }

    int lineNumberAreaWidth() const {
        int digits = 1;
        int max = qMax(1, blockCount());
        while (max >= 10) { max /= 10; ++digits; }
        return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    }

    void lineNumberAreaPaintEvent(QPaintEvent *event) {
        QPainter painter(m_lineNumberArea);
        painter.fillRect(event->rect(), QColor("#0A0D10"));
        painter.setFont(font());

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        int currentBlock = textCursor().blockNumber();

        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                QString number = QString::number(blockNumber + 1);
                painter.setPen(blockNumber == currentBlock ? QColor("#5AF78E") : QColor("#3B4552"));
                painter.drawText(0, top, m_lineNumberArea->width() - 6,
                                 fontMetrics().height(), Qt::AlignRight, number);
            }
            block = block.next();
            top = bottom;
            bottom = top + qRound(blockBoundingRect(block).height());
            ++blockNumber;
        }
    }

    QString filePath;
    SimpleHighlighter *highlighter() const { return m_highlighter; }

protected:
    void resizeEvent(QResizeEvent *e) override {
        QPlainTextEdit::resizeEvent(e);
        QRect cr = contentsRect();
        m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            QTextCursor cur = textCursor();
            QString line = cur.block().text();
            QString indent;
            for (QChar ch : line) {
                if (ch == ' ' || ch == '\t') indent.append(ch);
                else break;
            }
            QString trimmed = line.left(cur.positionInBlock()).trimmed();
            if (trimmed.endsWith('{') || trimmed.endsWith(':')) {
                indent.append("    ");
            }
            QPlainTextEdit::keyPressEvent(e);
            insertPlainText(indent);
            return;
        }

        if (e->key() == Qt::Key_Tab && e->modifiers() == Qt::NoModifier) {
            insertPlainText("    ");
            return;
        }

        const QString t = e->text();
        if (t == "(" || t == "[" || t == "{") {
            const QChar open = t[0];
            const QChar close = (open == '(') ? ')' : (open == '[') ? ']' : '}';

            QPlainTextEdit::keyPressEvent(e);
            QTextCursor cur = textCursor();
            cur.insertText(QString(close));
            cur.movePosition(QTextCursor::Left);
            setTextCursor(cur);
            return;
        }

        QPlainTextEdit::keyPressEvent(e);
    }

private:
    void updateTabStop() {
        setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
    }

    void updateLineNumberAreaWidth(int) {
        setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
    }

    void highlightCurrentLine() {
        QList<QTextEdit::ExtraSelection> extraSelections;
        if (!isReadOnly()) {
            QTextEdit::ExtraSelection selection;
            selection.format.setBackground(QColor("#14191F"));
            selection.format.setProperty(QTextFormat::FullWidthSelection, true);
            selection.cursor = textCursor();
            selection.cursor.clearSelection();
            extraSelections.append(selection);
        }
        setExtraSelections(extraSelections);
    }

    void updateLineNumberArea(const QRect &rect, int dy) {
        if (dy)
            m_lineNumberArea->scroll(0, dy);
        else
            m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());

        if (rect.contains(viewport()->rect()))
            updateLineNumberAreaWidth(0);
    }

    class LineNumberArea : public QWidget {
    public:
        explicit LineNumberArea(CodeEditor *editor) : QWidget(editor), m_editor(editor) {}
        QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }
    protected:
        void paintEvent(QPaintEvent *event) override { m_editor->lineNumberAreaPaintEvent(event); }
    private:
        CodeEditor *m_editor;
    };

    LineNumberArea *m_lineNumberArea;
    SimpleHighlighter *m_highlighter;
};

// ---------------------------------------------------------------------------
// 3. Main Window (Terminal-Styled QuickEdit Clone, no Q_OBJECT)
// ---------------------------------------------------------------------------
class QuickEditWindow : public QMainWindow {
public:
    QuickEditWindow() {
        setWindowTitle("quickedit@qt:~$");
        resize(1120, 740);
        applyTerminalTheme();

        auto *central = new QWidget(this);
        auto *mainLayout = new QVBoxLayout(central);
        mainLayout->setContentsMargins(0, 0, 0, 0);
        mainLayout->setSpacing(0);

        m_tabs = new QTabWidget(central);
        m_tabs->setTabsClosable(true);
        m_tabs->setMovable(true);
        m_tabs->setDocumentMode(true);
        m_tabs->setElideMode(Qt::ElideMiddle);
        connect(m_tabs, &QTabWidget::tabCloseRequested, this, &QuickEditWindow::closeTab);
        connect(m_tabs, &QTabWidget::currentChanged, this, &QuickEditWindow::updateStatusBar);
        mainLayout->addWidget(m_tabs, 1);

        // Find / Replace Bar
        m_findBar = new QWidget(central);
        auto *findLayout = new QHBoxLayout(m_findBar);
        findLayout->setContentsMargins(6, 4, 6, 4);
        m_findInput = new QLineEdit(m_findBar);
        m_findInput->setPlaceholderText("/find...");
        m_replaceInput = new QLineEdit(m_findBar);
        m_replaceInput->setPlaceholderText(":replace...");
        auto *btnFindNext = new QPushButton("[next]", m_findBar);
        auto *btnReplace = new QPushButton("[repl]", m_findBar);
        auto *btnReplaceAll = new QPushButton("[all]", m_findBar);
        auto *btnCloseFind = new QPushButton("[x]", m_findBar);
        btnCloseFind->setFixedWidth(42);

        findLayout->addWidget(m_findInput);
        findLayout->addWidget(m_replaceInput);
        findLayout->addWidget(btnFindNext);
        findLayout->addWidget(btnReplace);
        findLayout->addWidget(btnReplaceAll);
        findLayout->addWidget(btnCloseFind);
        m_findBar->hide();
        mainLayout->addWidget(m_findBar);

        connect(m_findInput, &QLineEdit::returnPressed, this, &QuickEditWindow::findNext);
        connect(btnFindNext, &QPushButton::clicked, this, &QuickEditWindow::findNext);
        connect(btnReplace, &QPushButton::clicked, this, &QuickEditWindow::replaceOne);
        connect(btnReplaceAll, &QPushButton::clicked, this, &QuickEditWindow::replaceAll);
        connect(btnCloseFind, &QPushButton::clicked, m_findBar, &QWidget::hide);

        setCentralWidget(central);

        setupFileExplorer();
        setupMenusAndToolbar();

        m_statusLabel = new QLabel("LN 1 | COL 1", this);
        statusBar()->addPermanentWidget(m_statusLabel);

        newFile();

#ifdef Q_OS_ANDROID
        m_explorerDock->hide();
        statusBar()->hide();
#endif
    }

protected:
    void closeEvent(QCloseEvent *event) override {
        for (int i = m_tabs->count() - 1; i >= 0; --i) {
            if (!maybeSave(i)) {
                event->ignore();
                return;
            }
        }
        event->accept();
    }

private:
    QTabWidget *m_tabs = nullptr;
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findInput = nullptr;
    QLineEdit *m_replaceInput = nullptr;
    QLabel *m_statusLabel = nullptr;
    QFileSystemModel *m_fsModel = nullptr;
    QTreeView *m_treeView = nullptr;
    QDockWidget *m_explorerDock = nullptr;

    CodeEditor *currentEditor() const {
        int idx = m_tabs->currentIndex();
        return idx >= 0 ? static_cast<CodeEditor *>(m_tabs->widget(idx)) : nullptr;
    }

    CodeEditor *editorAt(int idx) const {
        return (idx >= 0 && idx < m_tabs->count())
                   ? static_cast<CodeEditor *>(m_tabs->widget(idx))
                   : nullptr;
    }

    QString defaultBrowseDir() const {
        QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        return docs.isEmpty() ? QDir::homePath() : docs;
    }

    void applyTerminalTheme() {
        setStyleSheet(R"(
            * {
                font-family: "JetBrains Mono", monospace;
            }
            QMainWindow, QWidget {
                background: #0D1117;
                color: #D8DEE9;
            }
            QPlainTextEdit {
                background: #0D1117;
                color: #E6EDF3;
                border: none;
                selection-background-color: #1F3A2E;
                selection-color: #5AF78E;
            }
            QMenuBar, QToolBar {
                background: #090C10;
                border-bottom: 1px solid #1F2630;
                spacing: 2px;
                padding: 2px;
            }
            QMenuBar::item {
                padding: 4px 8px;
                color: #8B949E;
            }
            QMenuBar::item:selected, QMenu::item:selected {
                background: #14191F;
                color: #5AF78E;
            }
            QMenu {
                background: #090C10;
                border: 1px solid #1F2630;
            }
            QToolButton {
                padding: 4px 8px;
                color: #8B949E;
                border: 1px solid transparent;
                border-radius: 2px;
            }
            QToolButton:hover {
                background: #14191F;
                color: #5AF78E;
                border: 1px solid #2A3441;
            }
            QTabBar::tab {
                background: #090C10;
                color: #6E7681;
                padding: 6px 14px;
                border-right: 1px solid #1F2630;
                border-top: 2px solid transparent;
            }
            QTabBar::tab:selected {
                background: #0D1117;
                color: #5AF78E;
                border-top: 2px solid #5AF78E;
            }
            QDockWidget::title {
                background: #090C10;
                color: #5AF78E;
                padding: 4px 8px;
                border-bottom: 1px solid #1F2630;
            }
            QTreeView {
                background: #090C10;
                border: none;
                border-right: 1px solid #1F2630;
            }
            QTreeView::item {
                padding: 4px;
                color: #8B949E;
            }
            QTreeView::item:selected {
                background: #14191F;
                color: #5AF78E;
            }
            QLineEdit {
                background: #090C10;
                color: #5AF78E;
                border: 1px solid #2A3441;
                padding: 4px 6px;
                border-radius: 2px;
            }
            QLineEdit:focus {
                border: 1px solid #5AF78E;
            }
            QPushButton {
                background: #090C10;
                color: #5AF78E;
                border: 1px solid #2A3441;
                padding: 4px 8px;
                border-radius: 2px;
            }
            QPushButton:hover {
                background: #14191F;
                border: 1px solid #5AF78E;
            }
            QStatusBar {
                background: #090C10;
                color: #5AF78E;
                border-top: 1px solid #1F2630;
            }
            QScrollBar:vertical {
                background: #090C10;
                width: 8px;
                margin: 0;
            }
            QScrollBar::handle:vertical {
                background: #2A3441;
                min-height: 28px;
            }
            QScrollBar::handle:vertical:hover {
                background: #5AF78E;
            }
            QScrollBar:horizontal {
                background: #090C10;
                height: 8px;
                margin: 0;
            }
            QScrollBar::handle:horizontal {
                background: #2A3441;
                min-width: 28px;
            }
        )");
    }

    void setupFileExplorer() {
        m_explorerDock = new QDockWidget("[files]", this);
        m_explorerDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

        m_fsModel = new QFileSystemModel(this);
        QString startDir = defaultBrowseDir();
        m_fsModel->setRootPath(startDir);

        m_treeView = new QTreeView(m_explorerDock);
        m_treeView->setModel(m_fsModel);
        m_treeView->setRootIndex(m_fsModel->index(startDir));
        for (int i = 1; i < 4; ++i) m_treeView->hideColumn(i);
        m_treeView->setHeaderHidden(true);
        QScroller::grabGesture(m_treeView->viewport(), QScroller::TouchGesture);

        connect(m_treeView, &QTreeView::clicked, this, [this](const QModelIndex &idx) {
            QString path = m_fsModel->filePath(idx);
            if (QFileInfo(path).isFile()) {
                openFilePath(path);
#ifdef Q_OS_ANDROID
                m_explorerDock->hide();
#endif
            }
        });

        m_explorerDock->setWidget(m_treeView);
        addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    }

    void setupMenusAndToolbar() {
        auto *fileMenu = menuBar()->addMenu("&file");

        auto *actNew = fileMenu->addAction("new");
        actNew->setShortcut(QKeySequence::New);
        connect(actNew, &QAction::triggered, this, &QuickEditWindow::newFile);

        auto *actOpen = fileMenu->addAction("open");
        actOpen->setShortcut(QKeySequence::Open);
        connect(actOpen, &QAction::triggered, this, &QuickEditWindow::openFile);

        auto *actOpenDir = fileMenu->addAction("dir");
        connect(actOpenDir, &QAction::triggered, this, &QuickEditWindow::openFolder);

        auto *actSave = fileMenu->addAction("save");
        actSave->setShortcut(QKeySequence::Save);
        connect(actSave, &QAction::triggered, this, &QuickEditWindow::saveFile);

        auto *actSaveAs = fileMenu->addAction("save_as");
        actSaveAs->setShortcut(QKeySequence::SaveAs);
        connect(actSaveAs, &QAction::triggered, this, &QuickEditWindow::saveFileAs);

        auto *actCloseTab = fileMenu->addAction("close");
        actCloseTab->setShortcut(QKeySequence::Close);
        connect(actCloseTab, &QAction::triggered, this, [this]() { closeTab(m_tabs->currentIndex()); });

        fileMenu->addSeparator();

        auto *actExit = fileMenu->addAction("exit");
        actExit->setShortcut(QKeySequence::Quit);
        connect(actExit, &QAction::triggered, this, &QWidget::close);

        auto *editMenu = menuBar()->addMenu("&edit");

        auto *actUndo = editMenu->addAction("undo");
        actUndo->setShortcut(QKeySequence::Undo);
        connect(actUndo, &QAction::triggered, this, [this]() {
            if (auto *e = currentEditor()) e->undo();
        });

        auto *actRedo = editMenu->addAction("redo");
        actRedo->setShortcut(QKeySequence::Redo);
        connect(actRedo, &QAction::triggered, this, [this]() {
            if (auto *e = currentEditor()) e->redo();
        });

        editMenu->addSeparator();

        auto *actFind = editMenu->addAction("find");
        actFind->setShortcut(QKeySequence::Find);
        connect(actFind, &QAction::triggered, this, [this]() {
            m_findBar->show();
            m_findInput->setFocus();
            m_findInput->selectAll();
        });

        auto *viewMenu = menuBar()->addMenu("&view");

        auto *actFiles = m_explorerDock->toggleViewAction();
        actFiles->setText("files");
        viewMenu->addAction(actFiles);

        auto *actWrap = viewMenu->addAction("wrap");
        connect(actWrap, &QAction::triggered, this, [this]() {
            if (auto *e = currentEditor()) {
                e->setLineWrapMode(e->lineWrapMode() == QPlainTextEdit::NoWrap
                                       ? QPlainTextEdit::WidgetWidth
                                       : QPlainTextEdit::NoWrap);
                e->viewport()->update();
            }
        });

        auto *actZoomIn = viewMenu->addAction("A+");
        actZoomIn->setShortcut(QKeySequence::ZoomIn);
        connect(actZoomIn, &QAction::triggered, this, [this]() {
            if (auto *e = currentEditor()) e->adjustZoom(1);
        });

        auto *actZoomOut = viewMenu->addAction("A-");
        actZoomOut->setShortcut(QKeySequence::ZoomOut);
        connect(actZoomOut, &QAction::triggered, this, [this]() {
            if (auto *e = currentEditor()) e->adjustZoom(-1);
        });

        auto *tb = addToolBar("Main");
        tb->setMovable(false);
        tb->addAction(actFiles);
        tb->addAction(actNew);
        tb->addAction(actOpen);
        tb->addAction(actOpenDir);
        tb->addAction(actSave);
        tb->addSeparator();
        tb->addAction(actUndo);
        tb->addAction(actRedo);
        tb->addAction(actFind);
        tb->addSeparator();
        tb->addAction(actZoomOut);
        tb->addAction(actZoomIn);
    }

    CodeEditor *createEditorTab(const QString &title, const QString &path = QString()) {
        auto *ed = new CodeEditor(m_tabs);
        ed->filePath = path;
        if (!path.isEmpty()) ed->highlighter()->setExtension(QFileInfo(path).suffix());

        int idx = m_tabs->addTab(ed, title);
        m_tabs->setCurrentIndex(idx);

        connect(ed, &QPlainTextEdit::cursorPositionChanged, this, &QuickEditWindow::updateStatusBar);
        connect(ed->document(), &QTextDocument::modificationChanged, this, [this, ed](bool modified) {
            int i = m_tabs->indexOf(ed);
            if (i < 0) return;
            QString base = ed->filePath.isEmpty() ? "untitled" : QFileInfo(ed->filePath).fileName();
            m_tabs->setTabText(i, modified ? "* " + base : base);
        });
        return ed;
    }

    bool maybeSave(int idx) {
        auto *ed = editorAt(idx);
        if (!ed || !ed->document()->isModified()) return true;
        QString label = ed->filePath.isEmpty() ? "untitled" : QFileInfo(ed->filePath).fileName();
        auto ret = QMessageBox::warning(
            this, "Unsaved Changes",
            QStringLiteral("Save changes to \"%1\"?").arg(label),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ret == QMessageBox::Save) {
            m_tabs->setCurrentIndex(idx);
            return saveFile();
        }
        return ret != QMessageBox::Cancel;
    }

    void newFile() {
        auto *ed = createEditorTab("untitled");
        ed->setFocus();
        updateStatusBar();
    }

    void openFile() {
        QString path = QFileDialog::getOpenFileName(this, "Open File", defaultBrowseDir());
        if (!path.isEmpty()) openFilePath(path);
    }

    void openFolder() {
        QString dir = QFileDialog::getExistingDirectory(this, "Open Folder", defaultBrowseDir());
        if (!dir.isEmpty()) {
            m_treeView->setRootIndex(m_fsModel->index(dir));
            m_explorerDock->show();
        }
    }

    void openFilePath(const QString &path) {
        for (int i = 0; i < m_tabs->count(); ++i) {
            if (auto *e = editorAt(i); e && e->filePath == path) {
                m_tabs->setCurrentIndex(i);
                e->setFocus();
                return;
            }
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QMessageBox::warning(this, "Error", "Cannot open file:\n" + f.errorString());
            return;
        }
        QTextStream in(&f);
        in.setEncoding(QStringConverter::Utf8);
        auto *ed = createEditorTab(QFileInfo(path).fileName(), path);
        ed->setPlainText(in.readAll());
        ed->document()->setModified(false);
        ed->setFocus();
        ed->viewport()->update();
        updateStatusBar();
    }

    bool saveFile() {
        auto *ed = currentEditor();
        if (!ed) return false;
        if (ed->filePath.isEmpty()) return saveFileAs();
        return writeToFile(ed, ed->filePath);
    }

    bool saveFileAs() {
        auto *ed = currentEditor();
        if (!ed) return false;
        QString start = ed->filePath.isEmpty() ? defaultBrowseDir() : ed->filePath;
        QString path = QFileDialog::getSaveFileName(this, "Save File As", start);
        if (path.isEmpty()) return false;
        return writeToFile(ed, path);
    }

    bool writeToFile(CodeEditor *ed, const QString &path) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::warning(this, "Error", "Cannot save file:\n" + f.errorString());
            return false;
        }
        QTextStream out(&f);
        out.setEncoding(QStringConverter::Utf8);
        out << ed->toPlainText();
        ed->filePath = path;
        ed->highlighter()->setExtension(QFileInfo(path).suffix());
        ed->document()->setModified(false);
        int idx = m_tabs->indexOf(ed);
        if (idx >= 0) m_tabs->setTabText(idx, QFileInfo(path).fileName());
        updateStatusBar();
        return true;
    }

    void closeTab(int idx) {
        if (idx < 0 || idx >= m_tabs->count()) return;
        if (!maybeSave(idx)) return;
        QWidget *w = m_tabs->widget(idx);
        if (w) {
            disconnect(w, nullptr, this, nullptr);
            if (auto *ed = static_cast<CodeEditor *>(w)) {
                disconnect(ed->document(), nullptr, this, nullptr);
            }
        }
        m_tabs->removeTab(idx);
        if (w) w->deleteLater();
        if (m_tabs->count() == 0) {
            newFile();
        } else {
            updateStatusBar();
            if (auto *ed = currentEditor()) {
                ed->setFocus();
                ed->viewport()->update();
            }
        }
    }

    void findNext() {
        auto *ed = currentEditor();
        QString needle = m_findInput->text();
        if (!ed || needle.isEmpty()) return;
        if (!ed->find(needle)) {
            ed->moveCursor(QTextCursor::Start);
            ed->find(needle);
        }
        ed->viewport()->update();
    }

    void replaceOne() {
        auto *ed = currentEditor();
        QString needle = m_findInput->text();
        if (!ed || needle.isEmpty()) return;
        auto cur = ed->textCursor();
        if (cur.hasSelection() && cur.selectedText() == needle) {
            cur.insertText(m_replaceInput->text());
        }
        findNext();
    }

    void replaceAll() {
        auto *ed = currentEditor();
        QString needle = m_findInput->text();
        if (!ed || needle.isEmpty()) return;
        QTextCursor cur = ed->textCursor();
        cur.beginEditBlock();
        ed->moveCursor(QTextCursor::Start);
        while (ed->find(needle)) {
            ed->textCursor().insertText(m_replaceInput->text());
        }
        cur.endEditBlock();
        ed->viewport()->update();
    }

    void updateStatusBar() {
        auto *ed = currentEditor();
        if (!ed) {
            m_statusLabel->setText("");
            return;
        }
        auto cur = ed->textCursor();
        QString name = ed->filePath.isEmpty() ? "untitled" : QFileInfo(ed->filePath).fileName();
        QString lang = ed->highlighter()->extension().toUpper();
        m_statusLabel->setText(QStringLiteral("%1 | %2 | LN %3 | COL %4 | %5B")
                                   .arg(name, lang)
                                   .arg(cur.blockNumber() + 1)
                                   .arg(cur.columnNumber() + 1)
                                   .arg(ed->document()->characterCount() - 1));
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setFont(makeTerminalFont(10));
    QuickEditWindow win;
    win.show();
    return app.exec();
}
