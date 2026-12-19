#include <QApplication>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPainter>
#include <QTextBlock>
#include <QSyntaxHighlighter>
#include <QRegularExpression>
#include <QTabWidget>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QMenuBar>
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
#include <QPaintEvent>
#include <QResizeEvent>

// ---------------------------------------------------------------------------
// 1. Generic Multi-Language Syntax Highlighter
// ---------------------------------------------------------------------------
class SimpleHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit SimpleHighlighter(QTextDocument *parent = nullptr)
        : QSyntaxHighlighter(parent) {
        initRules();
    }

    void setExtension(const QString &ext) {
        m_ext = ext.toLower();
        rehighlight();
    }

protected:
    void highlightBlock(const QString &text) override {
        for (const auto &rule : m_rules) {
            auto it = rule.pattern.globalMatch(text);
            while (it.hasNext()) {
                auto match = it.next();
                setFormat(match.capturedStart(), match.capturedLength(), rule.format);
            }
        }
        // Multi-line C-style comment /* ... */
        setCurrentBlockState(0);
        int startIndex = 0;
        if (previousBlockState() != 1)
            startIndex = text.indexOf(m_commentStart);

        while (startIndex >= 0) {
            auto match = m_commentEnd.match(text, startIndex);
            int endIndex = match.capturedStart();
            int commentLength = 0;
            if (endIndex == -1) {
                setCurrentBlockState(1);
                commentLength = text.length() - startIndex;
            } else {
                commentLength = endIndex - startIndex + match.capturedLength();
            }
            setFormat(startIndex, commentLength, m_commentFormat);
            startIndex = text.indexOf(m_commentStart, startIndex + commentLength);
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QVector<Rule> m_rules;
    QString m_ext;
    QRegularExpression m_commentStart{R"(/\*)"};
    QRegularExpression m_commentEnd{R"(\*/)"};
    QTextCharFormat m_commentFormat;

    void initRules() {
        auto makeFmt = [](const QString &color, bool bold = false, bool italic = false) {
            QTextCharFormat fmt;
            fmt.setForeground(QColor(color));
            if (bold) fmt.setFontWeight(QFont::Bold);
            if (italic) fmt.setFontItalic(true);
            return fmt;
        };

        auto keywordFmt  = makeFmt("#C678DD", true);  // Purple
        auto typeFmt     = makeFmt("#E5C07B");        // Yellow
        auto stringFmt   = makeFmt("#98C379");        // Green
        auto numberFmt   = makeFmt("#D19A66");        // Orange
        auto funcFmt     = makeFmt("#61AFEF");        // Blue
        auto preprocFmt  = makeFmt("#56B6C2");        // Cyan
        m_commentFormat  = makeFmt("#5C6370", false, true); // Grey

        const QStringList keywords = {
            "alignas","alignof","and","auto","bool","break","case","catch","char",
            "class","const","constexpr","continue","def","default","delete","do",
            "double","elif","else","enum","except","explicit","export","extends",
            "extern","false","finally","float","for","friend","from","function",
            "goto","if","implements","import","in","inline","int","interface","is",
            "lambda","let","long","namespace","new","noexcept","None","not","null",
            "nullptr","operator","or","override","pass","private","protected","public",
            "raise","return","short","signed","sizeof","static","struct","switch",
            "template","this","throw","true","True","False","try","typedef","typename",
            "union","unsigned","using","var","virtual","void","volatile","while","with"
        };
        for (const auto &kw : keywords) {
            m_rules.append({QRegularExpression(QStringLiteral("\\b%1\\b").arg(kw)), keywordFmt});
        }

        // Types / capitalized identifiers
        m_rules.append({QRegularExpression(R"(\b[Q][A-Z][A-Za-z0-9_]*\b)"), typeFmt});
        m_rules.append({QRegularExpression(R"(\b(std|string|vector|map|size_t|uint\d+_t|int\d+_t)\b)"), typeFmt});

        // Preprocessor & decorators
        m_rules.append({QRegularExpression(R"(^\s*(#\s*[a-zA-Z]+|@[A-Za-z0-9_]+))"), preprocFmt});

        // Functions
        m_rules.append({QRegularExpression(R"(\b[A-Za-z0-9_]+(?=\s*\())"), funcFmt});

        // Numbers
        m_rules.append({QRegularExpression(R"(\b\d+(\.\d+)?\b)"), numberFmt});

        // Strings (single & double quoted)
        m_rules.append({QRegularExpression(R"("([^"\\]|\\.)*")"), stringFmt});
        m_rules.append({QRegularExpression(R"('([^'\\]|\\.)*')"), stringFmt});

        // Single-line comments (// and # for py/sh/yaml)
        m_rules.append({QRegularExpression(R"(//[^\n]*)"), m_commentFormat});
        m_rules.append({QRegularExpression(R"(#(?![ \t]*(include|define|ifdef|ifndef|endif|pragma|if|else|elif))[^\n]*)"), m_commentFormat});
    }
};

// ---------------------------------------------------------------------------
// 2. Code Editor with Line Numbers & Current Line Highlight
// ---------------------------------------------------------------------------
class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr) : QPlainTextEdit(parent) {
        m_lineNumberArea = new LineNumberArea(this);
        m_highlighter = new SimpleHighlighter(document());

        QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPointSize(11);
        setFont(font);
        setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
        setLineWrapMode(QPlainTextEdit::NoWrap);

        connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
        connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea);
        connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

        updateLineNumberAreaWidth(0);
        highlightCurrentLine();
    }

    int lineNumberAreaWidth() const {
        int digits = 1;
        int max = qMax(1, blockCount());
        while (max >= 10) { max /= 10; ++digits; }
        return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    }

    void lineNumberAreaPaintEvent(QPaintEvent *event) {
        QPainter painter(m_lineNumberArea);
        painter.fillRect(event->rect(), QColor("#21252B"));

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());

        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                QString number = QString::number(blockNumber + 1);
                painter.setPen(blockNumber == textCursor().blockNumber()
                                   ? QColor("#ABB2BF")
                                   : QColor("#4B5263"));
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

private slots:
    void updateLineNumberAreaWidth(int) {
        setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
    }

    void highlightCurrentLine() {
        QList<QTextEdit::ExtraSelection> extraSelections;
        if (!isReadOnly()) {
            QTextEdit::ExtraSelection selection;
            selection.format.setBackground(QColor("#2C313A"));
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

private:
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
// 3. Main Window (Acode / QuickEdit Clone)
// ---------------------------------------------------------------------------
class QuickEditWindow : public QMainWindow {
    Q_OBJECT
public:
    QuickEditWindow() {
        setWindowTitle("QuickEdit Qt");
        resize(1080, 720);
        applyDarkTheme();

        // Central Tab Widget + Find Bar
        auto *central = new QWidget(this);
        auto *mainLayout = new QVBoxLayout(central);
        mainLayout->setContentsMargins(0, 0, 0, 0);
        mainLayout->setSpacing(0);

        m_tabs = new QTabWidget(central);
        m_tabs->setTabsClosable(true);
        m_tabs->setMovable(true);
        m_tabs->setDocumentMode(true);
        connect(m_tabs, &QTabWidget::tabCloseRequested, this, &QuickEditWindow::closeTab);
        connect(m_tabs, &QTabWidget::currentChanged, this, &QuickEditWindow::updateStatusBar);
        mainLayout->addWidget(m_tabs, 1);

        // Find / Replace Bar (hidden by default)
        m_findBar = new QWidget(central);
        auto *findLayout = new QHBoxLayout(m_findBar);
        findLayout->setContentsMargins(8, 4, 8, 4);
        m_findInput = new QLineEdit(m_findBar);
        m_findInput->setPlaceholderText("Find...");
        m_replaceInput = new QLineEdit(m_findBar);
        m_replaceInput->setPlaceholderText("Replace...");
        auto *btnFindNext = new QPushButton("Next", m_findBar);
        auto *btnReplace = new QPushButton("Replace", m_findBar);
        auto *btnReplaceAll = new QPushButton("All", m_findBar);
        auto *btnCloseFind = new QPushButton("✕", m_findBar);
        btnCloseFind->setFixedWidth(28);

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

        // File Explorer Dock
        setupFileExplorer();

        // Menus & Toolbar
        setupMenus();

        // Status Bar
        m_statusLabel = new QLabel("Ln 1, Col 1", this);
        statusBar()->addPermanentWidget(m_statusLabel);

        // Start with one empty tab
        newFile();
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
        return qobject_cast<CodeEditor *>(m_tabs->currentWidget());
    }

    CodeEditor *editorAt(int idx) const {
        return qobject_cast<CodeEditor *>(m_tabs->widget(idx));
    }

    void applyDarkTheme() {
        setStyleSheet(R"(
            QMainWindow, QWidget { background: #282C34; color: #ABB2BF; }
            QPlainTextEdit { background: #282C34; color: #ABB2BF; border: none; selection-background-color: #3E4451; }
            QMenuBar, QToolBar { background: #21252B; border-bottom: 1px solid #181A1F; }
            QMenuBar::item:selected, QMenu::item:selected { background: #3E4451; }
            QMenu { background: #21252B; border: 1px solid #181A1F; }
            QTabBar::tab { background: #21252B; color: #7F848E; padding: 6px 14px; border-right: 1px solid #181A1F; }
            QTabBar::tab:selected { background: #282C34; color: #E5E9F0; border-top: 2px solid #61AFEF; }
            QTreeView { background: #21252B; border: none; }
            QTreeView::item:selected { background: #323842; color: #FFFFFF; }
            QLineEdit { background: #1B1D23; color: #ABB2BF; border: 1px solid #3E4451; padding: 4px; }
            QPushButton { background: #3E4451; color: #E5E9F0; border: none; padding: 4px 10px; }
            QPushButton:hover { background: #4B5263; }
            QStatusBar { background: #21252B; color: #9DA5B4; border-top: 1px solid #181A1F; }
        )");
    }

    void setupFileExplorer() {
        m_explorerDock = new QDockWidget("Files", this);
        m_explorerDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

        m_fsModel = new QFileSystemModel(this);
        m_fsModel->setRootPath(QDir::homePath());

        m_treeView = new QTreeView(m_explorerDock);
        m_treeView->setModel(m_fsModel);
        m_treeView->setRootIndex(m_fsModel->index(QDir::homePath()));
        for (int i = 1; i < 4; ++i) m_treeView->hideColumn(i);
        m_treeView->setHeaderHidden(true);

        connect(m_treeView, &QTreeView::doubleClicked, this, [this](const QModelIndex &idx) {
            QString path = m_fsModel->filePath(idx);
            if (QFileInfo(path).isFile()) openFilePath(path);
        });

        m_explorerDock->setWidget(m_treeView);
        addDockWidget(Qt::LeftDockWidgetArea, m_explorerDock);
    }

    void setupMenus() {
        auto *fileMenu = menuBar()->addMenu("&File");
        auto *actNew     = fileMenu->addAction("New", this, &QuickEditWindow::newFile, QKeySequence::New);
        auto *actOpen    = fileMenu->addAction("Open File...", this, &QuickEditWindow::openFile, QKeySequence::Open);
        auto *actOpenDir = fileMenu->addAction("Open Folder...", this, &QuickEditWindow::openFolder);
        auto *actSave    = fileMenu->addAction("Save", this, &QuickEditWindow::saveFile, QKeySequence::Save);
        fileMenu->addAction("Save As...", this, &QuickEditWindow::saveFileAs, QKeySequence::SaveAs);
        fileMenu->addAction("Close Tab", this, [this]() { closeTab(m_tabs->currentIndex()); }, QKeySequence::Close);
        fileMenu->addSeparator();
        fileMenu->addAction("Exit", this, &QWidget::close, QKeySequence::Quit);

        auto *editMenu = menuBar()->addMenu("&Edit");
        editMenu->addAction("Undo", [this]() { if (auto *e = currentEditor()) e->undo(); }, QKeySequence::Undo);
        editMenu->addAction("Redo", [this]() { if (auto *e = currentEditor()) e->redo(); }, QKeySequence::Redo);
        editMenu->addSeparator();
        editMenu->addAction("Find / Replace", this, [this]() {
            m_findBar->show();
            m_findInput->setFocus();
            m_findInput->selectAll();
        }, QKeySequence::Find);

        auto *viewMenu = menuBar()->addMenu("&View");
        viewMenu->addAction(m_explorerDock->toggleViewAction());
        viewMenu->addAction("Toggle Word Wrap", this, [this]() {
            if (auto *e = currentEditor()) {
                e->setLineWrapMode(e->lineWrapMode() == QPlainTextEdit::NoWrap
                                       ? QPlainTextEdit::WidgetWidth
                                       : QPlainTextEdit::NoWrap);
            }
        });

        auto *tb = addToolBar("Main");
        tb->setMovable(false);
        tb->addAction(actNew);
        tb->addAction(actOpen);
        tb->addAction(actOpenDir);
        tb->addAction(actSave);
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
            QString base = ed->filePath.isEmpty() ? "Untitled" : QFileInfo(ed->filePath).fileName();
            m_tabs->setTabText(i, modified ? base + " *" : base);
        });
        return ed;
    }

    bool maybeSave(int idx) {
        auto *ed = editorAt(idx);
        if (!ed || !ed->document()->isModified()) return true;
        auto ret = QMessageBox::warning(
            this, "Unsaved Changes",
            QStringLiteral("Save changes to \"%1\"?").arg(m_tabs->tabText(idx).remove(" *")),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ret == QMessageBox::Save) {
            m_tabs->setCurrentIndex(idx);
            return saveFile();
        }
        return ret != QMessageBox::Cancel;
    }

private slots:
    void newFile() {
        createEditorTab("Untitled");
    }

    void openFile() {
        QString path = QFileDialog::getOpenFileName(this, "Open File");
        if (!path.isEmpty()) openFilePath(path);
    }

    void openFolder() {
        QString dir = QFileDialog::getExistingDirectory(this, "Open Folder", QDir::homePath());
        if (!dir.isEmpty()) {
            m_treeView->setRootIndex(m_fsModel->index(dir));
            m_explorerDock->show();
        }
    }

    void openFilePath(const QString &path) {
        for (int i = 0; i < m_tabs->count(); ++i) {
            if (auto *e = editorAt(i); e && e->filePath == path) {
                m_tabs->setCurrentIndex(i);
                return;
            }
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QMessageBox::warning(this, "Error", "Cannot open file:\n" + f.errorString());
            return;
        }
        QTextStream in(&f);
        auto *ed = createEditorTab(QFileInfo(path).fileName(), path);
        ed->setPlainText(in.readAll());
        ed->document()->setModified(false);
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
        QString path = QFileDialog::getSaveFileName(this, "Save File As", ed->filePath);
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
        out << ed->toPlainText();
        ed->filePath = path;
        ed->highlighter()->setExtension(QFileInfo(path).suffix());
        ed->document()->setModified(false);
        m_tabs->setTabText(m_tabs->indexOf(ed), QFileInfo(path).fileName());
        updateStatusBar();
        return true;
    }

    void closeTab(int idx) {
        if (idx < 0) return;
        if (!maybeSave(idx)) return;
        QWidget *w = m_tabs->widget(idx);
        m_tabs->removeTab(idx);
        delete w;
        if (m_tabs->count() == 0) newFile();
    }

    void findNext() {
        auto *ed = currentEditor();
        QString needle = m_findInput->text();
        if (!ed || needle.isEmpty()) return;
        if (!ed->find(needle)) {
            ed->moveCursor(QTextCursor::Start);
            ed->find(needle);
        }
    }

    void replaceOne() {
        auto *ed = currentEditor();
        if (!ed) return;
        auto cur = ed->textCursor();
        if (cur.hasSelection() && cur.selectedText() == m_findInput->text()) {
            cur.insertText(m_replaceInput->text());
        }
        findNext();
    }

    void replaceAll() {
        auto *ed = currentEditor();
        QString needle = m_findInput->text();
        if (!ed || needle.isEmpty()) return;
        QString text = ed->toPlainText();
        text.replace(needle, m_replaceInput->text());
        ed->setPlainText(text);
    }

    void updateStatusBar() {
        auto *ed = currentEditor();
        if (!ed) return;
        auto cur = ed->textCursor();
        QString path = ed->filePath.isEmpty() ? "Untitled" : ed->filePath;
        m_statusLabel->setText(QStringLiteral("%1   |   Ln %2, Col %3   |   %4 chars")
                                   .arg(path)
                                   .arg(cur.blockNumber() + 1)
                                   .arg(cur.columnNumber() + 1)
                                   .arg(ed->document()->characterCount() - 1));
    }
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QuickEditWindow win;
    win.show();
    return app.exec();
}

#include "main.moc"
