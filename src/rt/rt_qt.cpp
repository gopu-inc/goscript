#include "cgoscript.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCompleter>
#include <QContextMenuEvent>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHash>
#include <QHelpEvent>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSlider>
#include <QStandardPaths>
#include <QSplitter>
#include <QStringListModel>
#include <QStyle>
#include <QSyntaxHighlighter>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolTip>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>
#include <vector>

#ifndef Q_OS_WIN
#include <csignal>
#include <sys/types.h>
#endif

namespace {

const GsModuleAPI* module_api = nullptr;
void* module_context = nullptr;
int last_process_exit_code = 0;

QApplication* application() {
    return qobject_cast<QApplication*>(QApplication::instance());
}

QWidget* widget(void* handle) {
    return static_cast<QWidget*>(handle);
}

QLayout* layout(void* handle) {
    return static_cast<QLayout*>(handle);
}

QTreeWidgetItem* tree_item(void* handle) {
    return static_cast<QTreeWidgetItem*>(handle);
}

int invoke_callback(void* callback) {
    if (!module_api || !module_api->invoke_callback || !callback) return 0;
    return module_api->invoke_callback(module_context, callback);
}

QFont monospace_font(int point_size = 10) {
    QFont font(QStringLiteral("JetBrains Mono"));
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    font.setPointSize(point_size);
    return font;
}

class GoScriptHighlighter final : public QSyntaxHighlighter {
public:
    explicit GoScriptHighlighter(QTextDocument* parent)
        : QSyntaxHighlighter(parent) {
        QTextCharFormat keyword_fmt;
        keyword_fmt.setForeground(QColor(QStringLiteral("#68c9ff")));
        keyword_fmt.setFontWeight(QFont::Bold);

        const QStringList keywords = {
            QStringLiteral("async"),    QStringLiteral("await"),
            QStringLiteral("break"),    QStringLiteral("catch"),
            QStringLiteral("class"),    QStringLiteral("cn"),
            QStringLiteral("continue"), QStringLiteral("dict"),
            QStringLiteral("else"),     QStringLiteral("enm"),
            QStringLiteral("except"),   QStringLiteral("export"),
            QStringLiteral("extends"),  QStringLiteral("finally"),
            QStringLiteral("fn"),       QStringLiteral("for"),
            QStringLiteral("from"),     QStringLiteral("golem"),
            QStringLiteral("if"),       QStringLiteral("impl"),
            QStringLiteral("import"),   QStringLiteral("in"),
            QStringLiteral("jmp"),      QStringLiteral("lambda"),
            QStringLiteral("let"),      QStringLiteral("loop"),
            QStringLiteral("lt"),       QStringLiteral("map"),
            QStringLiteral("match"),    QStringLiteral("muts"),
            QStringLiteral("new"),      QStringLiteral("nnl"),
            QStringLiteral("only"),     QStringLiteral("packet"),
            QStringLiteral("pub"),      QStringLiteral("raise"),
            QStringLiteral("ret"),      QStringLiteral("return"),
            QStringLiteral("sandbox"),  QStringLiteral("security"),
            QStringLiteral("sh"),       QStringLiteral("spawn"),
            QStringLiteral("struct"),   QStringLiteral("switch"),
            QStringLiteral("sysf"),     QStringLiteral("throw"),
            QStringLiteral("timeout"),  QStringLiteral("try"),
            QStringLiteral("type"),     QStringLiteral("unsafe"),
            QStringLiteral("use"),      QStringLiteral("whith"),
            QStringLiteral("with")
        };
        for (const QString& kw : keywords) {
            rules_.push_back(
                {QRegularExpression(QStringLiteral("\\b") + kw + QStringLiteral("\\b")),
                 keyword_fmt});
        }

        QTextCharFormat literal_fmt;
        literal_fmt.setForeground(QColor(QStringLiteral("#9cdbff")));
        literal_fmt.setFontWeight(QFont::Bold);
        for (const QString& lit :
             {QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("nil")}) {
            rules_.push_back(
                {QRegularExpression(QStringLiteral("\\b") + lit + QStringLiteral("\\b")),
                 literal_fmt});
        }

        QTextCharFormat type_fmt;
        type_fmt.setForeground(QColor(QStringLiteral("#b9e4ff")));
        const QStringList types = {
            QStringLiteral("int"),     QStringLiteral("i8"),     QStringLiteral("i16"),
            QStringLiteral("i32"),     QStringLiteral("i64"),    QStringLiteral("u8"),
            QStringLiteral("u16"),     QStringLiteral("u32"),    QStringLiteral("u64"),
            QStringLiteral("float"),   QStringLiteral("f32"),    QStringLiteral("f64"),
            QStringLiteral("double"),  QStringLiteral("string"), QStringLiteral("str"),
            QStringLiteral("char"),    QStringLiteral("bool"),   QStringLiteral("boolean"),
            QStringLiteral("void"),    QStringLiteral("any"),    QStringLiteral("array"),
            QStringLiteral("list"),    QStringLiteral("vector")
        };
        for (const QString& ty : types) {
            rules_.push_back(
                {QRegularExpression(QStringLiteral("\\b") + ty + QStringLiteral("\\b")),
                 type_fmt});
        }

        QTextCharFormat builtin_fmt;
        builtin_fmt.setForeground(QColor(QStringLiteral("#61afef")));
        const QStringList builtins = {
            QStringLiteral("print"),   QStringLiteral("println"),
            QStringLiteral("len"),     QStringLiteral("str"),
            QStringLiteral("atoi"),    QStringLiteral("type_of"),
            QStringLiteral("typeod"),  QStringLiteral("inputln"),
            QStringLiteral("exit"),    QStringLiteral("open"),
            QStringLiteral("ARGV")
        };
        for (const QString& bi : builtins) {
            rules_.push_back(
                {QRegularExpression(QStringLiteral("\\b") + bi + QStringLiteral("\\b")),
                 builtin_fmt});
        }

        QTextCharFormat ns_fmt;
        ns_fmt.setForeground(QColor(QStringLiteral("#70d5ff")));
        rules_.push_back(
            {QRegularExpression(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]*(?=::)")), ns_fmt});

        QTextCharFormat import_fmt;
        import_fmt.setForeground(QColor(QStringLiteral("#8bdcff")));
        rules_.push_back({QRegularExpression(
            QStringLiteral("\\bimport\\s+([A-Za-z_][A-Za-z0-9_.]*)")), import_fmt, 1});

        QTextCharFormat fn_decl_fmt;
        fn_decl_fmt.setForeground(QColor(QStringLiteral("#f3f8ff")));
        fn_decl_fmt.setFontWeight(QFont::Bold);
        rules_.push_back({QRegularExpression(
            QStringLiteral("\\b(?:pub\\s+)?(?:async\\s+)?fn\\s+([A-Za-z_][A-Za-z0-9_]*)")),
            fn_decl_fmt, 1});

        QTextCharFormat struct_fmt;
        struct_fmt.setForeground(QColor(QStringLiteral("#91d8ff")));
        struct_fmt.setFontWeight(QFont::DemiBold);
        rules_.push_back({QRegularExpression(
            QStringLiteral("\\b(?:struct|class|enm)\\s+([A-Za-z_][A-Za-z0-9_]*)")),
            struct_fmt, 1});

        QTextCharFormat impl_fmt;
        impl_fmt.setForeground(QColor(QStringLiteral("#77c4ff")));
        impl_fmt.setFontWeight(QFont::DemiBold);
        rules_.push_back({QRegularExpression(
            QStringLiteral("\\bimpl\\s+([A-Za-z_][A-Za-z0-9_]*)")), impl_fmt, 1});

        QTextCharFormat member_fmt;
        member_fmt.setForeground(QColor(QStringLiteral("#a8ddff")));
        rules_.push_back({QRegularExpression(
            QStringLiteral("(?<=\\.)[A-Za-z_][A-Za-z0-9_]*(?=\\s*\\()")), member_fmt});

        QTextCharFormat decorator_fmt;
        decorator_fmt.setForeground(QColor(QStringLiteral("#9cdbff")));
        rules_.push_back(
            {QRegularExpression(QStringLiteral("@[A-Za-z_][A-Za-z0-9_:]*")), decorator_fmt});

        QTextCharFormat decl_fmt;
        decl_fmt.setForeground(QColor(QStringLiteral("#eff8ff")));
        decl_fmt.setFontWeight(QFont::Bold);
        rules_.push_back(
            {QRegularExpression(
                 QStringLiteral("\\b(?:struct|class|enm|impl)\\s+([A-Za-z_][A-Za-z0-9_]*)")),
             decl_fmt, 1});

        QTextCharFormat fn_fmt;
        fn_fmt.setForeground(QColor(QStringLiteral("#61afef")));
        rules_.push_back(
            {QRegularExpression(QStringLiteral("\\b([A-Za-z_][A-Za-z0-9_]*)\\s*(?=\\()")),
             fn_fmt, 1});

        QTextCharFormat number_fmt;
        number_fmt.setForeground(QColor(QStringLiteral("#9cdbff")));
        rules_.push_back(
            {QRegularExpression(
                 QStringLiteral("\\b(?:0[xX][0-9a-fA-F]+|0[bB][01]+|0[0-7]+|[0-9]+(?:\\.[0-9]+)?)\\b")),
             number_fmt});

        string_fmt_.setForeground(QColor(QStringLiteral("#a9dfff")));
        comment_fmt_.setForeground(QColor(QStringLiteral("#6a737d")));
        comment_fmt_.setFontItalic(true);

        rules_.push_back(
            {QRegularExpression(QStringLiteral("f?\"(?:\\\\.|[^\"\\\\])*\"")), string_fmt_});
        rules_.push_back(
            {QRegularExpression(QStringLiteral("f?'(?:\\\\.|[^'\\\\])*'")), string_fmt_});
        rules_.push_back(
            {QRegularExpression(QStringLiteral("//[^\\n]*")), comment_fmt_});
    }

protected:
    void highlightBlock(const QString& text) override {
        for (const Rule& rule : rules_) {
            QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
            while (it.hasNext()) {
                QRegularExpressionMatch match = it.next();
                int start = match.capturedStart(rule.capture_group);
                int len = match.capturedLength(rule.capture_group);
                if (start >= 0 && len > 0) setFormat(start, len, rule.format);
            }
        }

        // Multi-line /* ... */ block comments
        setCurrentBlockState(0);
        static const QRegularExpression comment_start(QStringLiteral("/\\*"));
        static const QRegularExpression comment_end(QStringLiteral("\\*/"));

        int start_index = 0;
        if (previousBlockState() != 1) {
            QRegularExpressionMatch match = comment_start.match(text);
            start_index = match.hasMatch() ? match.capturedStart() : -1;
        }
        while (start_index >= 0) {
            QRegularExpressionMatch end_match = comment_end.match(text, start_index + 2);
            int comment_len = 0;
            if (!end_match.hasMatch()) {
                setCurrentBlockState(1);
                comment_len = text.length() - start_index;
            } else {
                comment_len = end_match.capturedEnd() - start_index;
            }
            setFormat(start_index, comment_len, comment_fmt_);
            QRegularExpressionMatch next_match =
                comment_start.match(text, start_index + comment_len);
            start_index = next_match.hasMatch() ? next_match.capturedStart() : -1;
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
        int capture_group = 0;
    };

    std::vector<Rule> rules_;
    QTextCharFormat string_fmt_;
    QTextCharFormat comment_fmt_;
};

class CodeEditor;

class LineNumberArea final : public QWidget {
public:
    explicit LineNumberArea(CodeEditor* editor);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    CodeEditor* editor_ = nullptr;
};

class CodeEditor final : public QPlainTextEdit {
public:
    struct Diagnostic {
        int line = 1;
        QString message;
        bool is_error = true;
    };

    explicit CodeEditor(const QString& initial_text = QString())
        : QPlainTextEdit(initial_text) {
        setFont(monospace_font(font_size_));
        setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * 4.0);
        setLineWrapMode(QPlainTextEdit::NoWrap);

        line_number_area_ = new LineNumberArea(this);
        highlighter_ = new GoScriptHighlighter(document());

        completer_model_ = new QStringListModel(this);
        completer_ = new QCompleter(completer_model_, this);
        completer_->setWidget(this);
        completer_->setCompletionMode(QCompleter::PopupCompletion);
        completer_->setCaseSensitivity(Qt::CaseInsensitive);
        completer_->setMaxVisibleItems(10);

        connect(completer_, QOverload<const QString&>::of(&QCompleter::activated),
                this, [this](const QString& completion) {
            insert_completion(completion);
        });
        connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) {
            update_line_number_area_width();
        });
        connect(this, &QPlainTextEdit::updateRequest, this,
                [this](const QRect& rect, int dy) {
            if (dy) line_number_area_->scroll(0, dy);
            else line_number_area_->update(0, rect.y(), line_number_area_->width(), rect.height());
            if (rect.contains(viewport()->rect())) update_line_number_area_width();
        });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
            refresh_extra_selections();
            line_number_area_->update();
        });
        connect(this, &QPlainTextEdit::textChanged, this,
                [this]() { refresh_local_completions(); });

        update_line_number_area_width();
        refresh_extra_selections();
    }

    int line_number_area_width() const {
        int digits = 1;
        int max_blocks = std::max(1, blockCount());
        while (max_blocks >= 10) {
            max_blocks /= 10;
            digits++;
        }
        digits = std::max(digits, 3);
        return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + 10;
    }

    void paint_line_number_area(QPaintEvent* event) {
        QPainter painter(line_number_area_);
        painter.fillRect(event->rect(), QColor(QStringLiteral("#1b1d21")));
        painter.setPen(QColor(QStringLiteral("#2d3139")));
        painter.drawLine(line_number_area_->width() - 1, event->rect().top(),
                         line_number_area_->width() - 1, event->rect().bottom());

        QTextBlock block = firstVisibleBlock();
        int block_number = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        int active_line = textCursor().blockNumber() + 1;

        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                int line_no = block_number + 1;
                const Diagnostic* diag = diagnostic_for_line(line_no);
                if (diag) {
                    painter.setBrush(diag->is_error
                                         ? QColor(QStringLiteral("#e06c75"))
                                         : QColor(QStringLiteral("#e5c07b")));
                    painter.setPen(Qt::NoPen);
                    int dot_y = top + (fontMetrics().height() - 6) / 2;
                    painter.drawEllipse(4, dot_y, 6, 6);
                }

                QFont f = font();
                f.setBold(line_no == active_line);
                painter.setFont(f);
                if (diag) {
                    painter.setPen(diag->is_error
                                       ? QColor(QStringLiteral("#e06c75"))
                                       : QColor(QStringLiteral("#e5c07b")));
                } else if (line_no == active_line) {
                    painter.setPen(QColor(QStringLiteral("#e2e6ed")));
                } else {
                    painter.setPen(QColor(QStringLiteral("#5c6370")));
                }
                painter.drawText(0, top, line_number_area_->width() - 8,
                                 fontMetrics().height(), Qt::AlignRight,
                                 QString::number(line_no));
            }
            block = block.next();
            top = bottom;
            bottom = top + qRound(blockBoundingRect(block).height());
            block_number++;
        }
    }

    void set_completions(const QStringList& words) {
        base_completions_ = words;
        refresh_local_completions();
    }

    QString context_text() const { return context_text_at(textCursor()); }

    QString context_text_at(const QTextCursor& target) const {
        const QString line = target.block().text();
        const int position = target.positionInBlock();
        static const QRegularExpression symbol_pattern(
            QStringLiteral("(?:[A-Za-z_][A-Za-z0-9_]*::)?[A-Za-z_][A-Za-z0-9_]*"));
        QString symbol;
        auto matches = symbol_pattern.globalMatch(line);
        while (matches.hasNext()) {
            const auto match = matches.next();
            if (match.capturedStart() <= position && position <= match.capturedEnd()) {
                symbol = match.captured();
                break;
            }
        }
        if (symbol.isEmpty()) {
            return QStringLiteral("AIDE RAPIDE\nPlace le curseur sur un mot-clé, un import ou un appel de fonction.");
        }

        static const QHash<QString, QString> descriptions = {
            {QStringLiteral("lt"), QStringLiteral("lt nom = valeur\nDéclare une variable Goscript modifiable." )},
            {QStringLiteral("cn"), QStringLiteral("cn NOM = valeur\nDéclare une constante par convention." )},
            {QStringLiteral("muts"), QStringLiteral("muts nom = valeur\nDéclare un état mutable, souvent utilisé pour les accumulateurs." )},
            {QStringLiteral("fn"), QStringLiteral("fn nom(paramètres) { ... }\nDéclare une fonction Goscript." )},
            {QStringLiteral("ret"), QStringLiteral("ret valeur\nRenvoie le résultat de la fonction courante." )},
            {QStringLiteral("import"), QStringLiteral("import module\nCharge un module Goscript ou une extension native. Les appels s'écrivent module::fonction(...)." )},
            {QStringLiteral("with"), QStringLiteral("with expression as nom: instruction\nLie une valeur pour une instruction. Le runtime ne fournit pas encore un protocole de contexte général." )},
            {QStringLiteral("await"), QStringLiteral("await expression\nAttend le résultat d'une opération asynchrone prise en charge." )},
            {QStringLiteral("spawn"), QStringLiteral("spawn expression\nDémarre une opération asynchrone prise en charge." )},
            {QStringLiteral("print"), QStringLiteral("print(valeur)\nÉcrit une valeur sur la sortie standard." )},
            {QStringLiteral("println"), QStringLiteral("println(valeur)\nÉcrit une valeur suivie d'un retour à la ligne." )},
            {QStringLiteral("rt"), QStringLiteral("Module rt\nInterface graphique Qt : fenêtres, widgets, éditeur de code, layouts, dialogues et shell intégré." )},
            {QStringLiteral("rt::button"), QStringLiteral("rt::button(texte)\nCrée un bouton Qt. Branche son action avec rt::on_click." )},
            {QStringLiteral("rt::terminal"), QStringLiteral("rt::terminal()\nOuvre le shell système intégré : $SHELL sur Linux/macOS et PowerShell sur Windows." )},
            {QStringLiteral("rt::on_click"), QStringLiteral("rt::on_click(bouton, callback)\nAppelle une fonction Goscript sans argument quand l'utilisateur clique." )},
            {QStringLiteral("rt::application"), QStringLiteral("rt::application()\nInitialise l'application Qt avant de créer des fenêtres et widgets." )},
            {QStringLiteral("rt::exec"), QStringLiteral("rt::exec()\nDémarre la boucle d'événements Qt et garde la fenêtre active." )},
            {QStringLiteral("rt::window"), QStringLiteral("rt::window(titre, largeur, hauteur)\nCrée une fenêtre de bureau redimensionnable." )},
            {QStringLiteral("rt::label"), QStringLiteral("rt::label(texte)\nCrée un texte d'interface non éditable." )},
            {QStringLiteral("rt::line_edit"), QStringLiteral("rt::line_edit(texte)\nCrée un champ de saisie sur une ligne." )},
            {QStringLiteral("rt::code_editor"), QStringLiteral("rt::code_editor(texte)\nCrée un éditeur Goscript avec couleurs, numéros de ligne, indentation, paires de parenthèses et autocomplétion." )},
            {QStringLiteral("rt::vbox"), QStringLiteral("rt::vbox()\nCrée un layout vertical pour empiler les widgets." )},
            {QStringLiteral("rt::hbox"), QStringLiteral("rt::hbox()\nCrée un layout horizontal pour aligner les widgets." )},
            {QStringLiteral("rt::splitter"), QStringLiteral("rt::splitter(horizontal)\nCrée un séparateur déplaçable pour redimensionner les panneaux." )},
            {QStringLiteral("rt::set_layout"), QStringLiteral("rt::set_layout(widget, layout)\nPlace un layout dans un widget." )},
            {QStringLiteral("rt::add"), QStringLiteral("rt::add(layout, widget)\nAjoute un widget au layout." )},
            {QStringLiteral("rt::show"), QStringLiteral("rt::show(fenêtre)\nAffiche la fenêtre Qt." )},
            {QStringLiteral("io"), QStringLiteral("Module io\nLecture et écriture de fichiers : io::read_file(path), io::write_file(path, texte)." )},
            {QStringLiteral("io::read_file"), QStringLiteral("io::read_file(path) -> string\nLit le contenu complet d'un fichier texte." )},
            {QStringLiteral("io::write_file"), QStringLiteral("io::write_file(path, texte) -> bool\nÉcrit le texte dans le fichier et indique si l'opération a réussi." )},
            {QStringLiteral("os"), QStringLiteral("Module os\nAccès au dossier courant, aux variables d'environnement et au système de fichiers." )},
            {QStringLiteral("os::getcwd"), QStringLiteral("os::getcwd() -> string\nRenvoie le dossier de travail courant." )},
            {QStringLiteral("os::list_dir"), QStringLiteral("os::list_dir(path) -> string\nRenvoie les noms des entrées du dossier, séparés par des virgules." )},
            {QStringLiteral("os::exists"), QStringLiteral("os::exists(path) -> bool\nIndique si un fichier ou dossier existe." )},
            {QStringLiteral("net"), QStringLiteral("Module net\nFonctions réseau et sous-modules socket, websocket et proxy." )},
            {QStringLiteral("db"), QStringLiteral("Module db\nAccès aux bases de données, notamment SQLite." )},
            {QStringLiteral("time"), QStringLiteral("Module time\nTemporisation et utilitaires liés au temps." )},
            {QStringLiteral("json"), QStringLiteral("Module json\nLecture et écriture de données JSON." )}
        };
        auto doc = descriptions.constFind(symbol);
        if (doc != descriptions.cend()) return doc.value();

        const QString name = symbol.section(QStringLiteral("::"), -1);
        const QString source = toPlainText();
        const QRegularExpression function_pattern(
            QStringLiteral("\\b(?:pub\\s+)?fn\\s+") + QRegularExpression::escape(name) +
            QStringLiteral("\\s*\\([^)]*\\)(?:\\s*:\\s*[A-Za-z_][A-Za-z0-9_<>, ?]*)?"));
        const auto function_match = function_pattern.match(source);
        if (function_match.hasMatch()) {
            return QStringLiteral("FONCTION DU PROJET\n") + function_match.captured().trimmed() +
                   QStringLiteral("\n\nFonction déclarée dans ce fichier. Cette signature indique son nom, ses paramètres et son type de retour. Son corps contient les instructions exécutées lors de l'appel. Elle est proposée dans l'autocomplétion.");
        }

        const QRegularExpression type_pattern(
            QStringLiteral("\\b(struct|class|enm)\\s+") + QRegularExpression::escape(name));
        const auto type_match = type_pattern.match(source);
        if (type_match.hasMatch()) {
            return QStringLiteral("TYPE DU PROJET — ") + type_match.captured(1) +
                   QStringLiteral("\n") + type_match.captured(0) +
                   QStringLiteral("\n\nDéclare une structure de données, une classe ou un ensemble de variantes. Cherche les champs entre accolades pour voir les valeurs stockées, puis les blocs impl pour trouver les opérations associées.");
        }

        const QRegularExpression impl_pattern(
            QStringLiteral("\\bimpl\\s+") + QRegularExpression::escape(name));
        if (impl_pattern.match(source).hasMatch()) {
            return QStringLiteral("IMPLÉMENTATION DU PROJET\nimpl ") + name +
                   QStringLiteral("\n\nCe bloc associe des fonctions au type ") + name +
                   QStringLiteral(". Les fonctions définies dedans décrivent les opérations utilisables par le code.");
        }

        const QRegularExpression variable_pattern(
            QStringLiteral("(?m)^\\s*(lt|cn|muts)\\s+") + QRegularExpression::escape(name) +
            QStringLiteral("(?:\\s*:\\s*([^=\\n]+))?\\s*=\\s*([^\\n]+)"));
        const auto variable_match = variable_pattern.match(source);
        if (variable_match.hasMatch()) {
            const QString kind = variable_match.captured(1);
            QString detail = kind == QStringLiteral("lt") ? QStringLiteral("variable modifiable") :
                             kind == QStringLiteral("cn") ? QStringLiteral("constante") :
                             QStringLiteral("variable mutable");
            QString result = QStringLiteral("VARIABLE DU PROJET — ") + detail +
                             QStringLiteral("\n") + variable_match.captured(0).trimmed();
            if (!variable_match.captured(2).isEmpty())
                result += QStringLiteral("\nType déclaré : ") + variable_match.captured(2).trimmed();
            result += QStringLiteral("\nValeur initiale : ") + variable_match.captured(3).trimmed() +
                      QStringLiteral("\n\nCe symbole est défini dans ce fichier. Sa valeur peut être lue par son nom; seule une déclaration lt ou muts permet de la modifier.");
            return result;
        }

        const QRegularExpression import_pattern(
            QStringLiteral("(?m)^\\s*import\\s+") + QRegularExpression::escape(name) +
            QStringLiteral("(?:\\s+as\\s+[A-Za-z_][A-Za-z0-9_]*)?"));
        if (import_pattern.match(source).hasMatch()) {
            return QStringLiteral("MODULE IMPORTÉ\n") + name +
                   QStringLiteral("\n\nL'instruction import charge ce module et le rend accessible dans ce fichier. Appelle ses fonctions avec le préfixe ") + name +
                   QStringLiteral(":: (par exemple ") + name +
                   QStringLiteral("::fonction(...)). L'alias indiqué après as, s'il existe, remplace ce préfixe.");
        }
        return QStringLiteral("SYMBOLE\n") + symbol +
               QStringLiteral("\nAppuie sur Ctrl+Espace pour parcourir les suggestions.");
    }

    void refresh_local_completions() {
        QStringList unique = base_completions_;
        static const QRegularExpression declarations(
            QStringLiteral("\\b(?:pub\\s+)?fn\\s+([A-Za-z_][A-Za-z0-9_]*)"));
        auto match = declarations.globalMatch(toPlainText());
        while (match.hasNext()) unique.append(match.next().captured(1));
        unique.removeDuplicates();
        unique.sort(Qt::CaseInsensitive);
        completer_model_->setStringList(unique);
    }

    void clear_diagnostics() {
        diagnostics_.clear();
        refresh_extra_selections();
        line_number_area_->update();
    }

    void add_diagnostic(int line, const QString& message, bool is_error) {
        diagnostics_.push_back({std::max(1, line), message, is_error});
        refresh_extra_selections();
        line_number_area_->update();
    }

    int diagnostic_count() const {
        return static_cast<int>(diagnostics_.size());
    }

    void goto_line(int line) {
        int clamped = std::max(1, std::min(line, document()->blockCount()));
        QTextBlock block = document()->findBlockByNumber(clamped - 1);
        if (!block.isValid()) return;
        QTextCursor cursor(block);
        setTextCursor(cursor);
        centerCursor();
        setFocus();
    }

    int cursor_line() const { return textCursor().blockNumber() + 1; }
    int cursor_column() const { return textCursor().positionInBlock() + 1; }

    void set_font_size(int pt) {
        font_size_ = std::max(8, std::min(32, pt));
        QFont f = font();
        f.setPointSize(font_size_);
        setFont(f);
        setTabStopDistance(QFontMetricsF(f).horizontalAdvance(QLatin1Char(' ')) * 4.0);
        update_line_number_area_width();
    }

    int font_size() const { return font_size_; }

    bool find_next(const QString& query, bool case_sensitive) {
        if (query.isEmpty()) return false;
        QTextDocument::FindFlags flags;
        if (case_sensitive) flags |= QTextDocument::FindCaseSensitively;
        if (find(query, flags)) return true;
        QTextCursor saved = textCursor();
        QTextCursor start(document());
        start.movePosition(QTextCursor::Start);
        setTextCursor(start);
        if (find(query, flags)) return true;
        setTextCursor(saved);
        return false;
    }

    int replace_current(const QString& query, const QString& replacement, bool case_sensitive) {
        if (query.isEmpty()) return 0;
        QTextCursor cursor = textCursor();
        Qt::CaseSensitivity cs = case_sensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if (cursor.hasSelection() &&
            QString::compare(cursor.selectedText(), query, cs) == 0) {
            cursor.insertText(replacement);
            find_next(query, case_sensitive);
            return 1;
        }
        return find_next(query, case_sensitive) ? 1 : 0;
    }

    int replace_all(const QString& query, const QString& replacement, bool case_sensitive) {
        if (query.isEmpty()) return 0;
        QTextDocument::FindFlags flags;
        if (case_sensitive) flags |= QTextDocument::FindCaseSensitively;
        QTextCursor edit_cursor(document());
        edit_cursor.beginEditBlock();
        QTextCursor search(document());
        search.movePosition(QTextCursor::Start);
        int count = 0;
        while (!(search = document()->find(query, search, flags)).isNull()) {
            search.insertText(replacement);
            count++;
        }
        edit_cursor.endEditBlock();
        return count;
    }

protected:
    void contextMenuEvent(QContextMenuEvent* event) override {
        QTextCursor target = cursorForPosition(event->pos());
        QTextCursor word = target;
        word.select(QTextCursor::WordUnderCursor);
        const QString symbol = word.selectedText();
        if (!word.hasSelection()) word = textCursor();
        if (!textCursor().hasSelection()) setTextCursor(word);
        const QPoint global_position = event->globalPos();

        QMenu menu(this);
        QAction* undo_action = menu.addAction(QStringLiteral("Annuler"));
        undo_action->setEnabled(document()->isUndoAvailable());
        connect(undo_action, &QAction::triggered, this, &QPlainTextEdit::undo);
        QAction* redo_action = menu.addAction(QStringLiteral("Rétablir"));
        redo_action->setEnabled(document()->isRedoAvailable());
        connect(redo_action, &QAction::triggered, this, &QPlainTextEdit::redo);
        menu.addSeparator();
        QAction* cut_action = menu.addAction(QStringLiteral("Couper"));
        cut_action->setEnabled(!isReadOnly() && textCursor().hasSelection());
        connect(cut_action, &QAction::triggered, this, &QPlainTextEdit::cut);
        QAction* copy_action = menu.addAction(QStringLiteral("Copier"));
        copy_action->setEnabled(textCursor().hasSelection() || !symbol.isEmpty());
        connect(copy_action, &QAction::triggered, this, [this, symbol]() {
            if (textCursor().hasSelection()) copy();
            else if (!symbol.isEmpty()) QApplication::clipboard()->setText(symbol);
        });
        QAction* paste_action = menu.addAction(QStringLiteral("Coller"));
        paste_action->setEnabled(!isReadOnly());
        connect(paste_action, &QAction::triggered, this, &QPlainTextEdit::paste);
        QAction* select_action = menu.addAction(QStringLiteral("Tout sélectionner"));
        connect(select_action, &QAction::triggered, this, &QPlainTextEdit::selectAll);
        menu.addSeparator();
        QAction* comment_action = menu.addAction(QStringLiteral("Commenter / décommenter la ligne"));
        comment_action->setEnabled(!isReadOnly());
        connect(comment_action, &QAction::triggered, this, [this]() { toggle_line_comment(); });
        QAction* definition_action = menu.addAction(QStringLiteral("Aller à la définition"));
        definition_action->setEnabled(!symbol.isEmpty() && has_local_definition(symbol));
        connect(definition_action, &QAction::triggered, this, [this, symbol]() {
            goto_local_definition(symbol);
        });
        QAction* explain_action = menu.addAction(QStringLiteral("Expliquer le symbole"));
        explain_action->setEnabled(!symbol.isEmpty());
        connect(explain_action, &QAction::triggered, this, [this, global_position, target]() {
            const QString explanation = context_text_at(target);
            QToolTip::showText(global_position, explanation, this);
        });
        menu.exec(event->globalPos());
    }

    void resizeEvent(QResizeEvent* event) override {
        QPlainTextEdit::resizeEvent(event);
        QRect cr = contentsRect();
        line_number_area_->setGeometry(
            QRect(cr.left(), cr.top(), line_number_area_width(), cr.height()));
    }

    bool viewportEvent(QEvent* event) override {
        if (event->type() == QEvent::ToolTip) {
            auto* help_event = static_cast<QHelpEvent*>(event);
            QTextCursor cursor = cursorForPosition(help_event->pos());
            const Diagnostic* diag = diagnostic_for_line(cursor.blockNumber() + 1);
            if (diag && !diag->message.isEmpty()) {
                QToolTip::showText(help_event->globalPos(), diag->message, this);
                return true;
            }
            const QString explanation = context_text_at(cursor);
            if (!explanation.startsWith(QStringLiteral("SYMBOLE\n")) &&
                !explanation.startsWith(QStringLiteral("AIDE RAPIDE"))) {
                QToolTip::showText(help_event->globalPos(), explanation, this);
                return true;
            }
            QToolTip::hideText();
        }
        return QPlainTextEdit::viewportEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (completer_ && completer_->popup()->isVisible()) {
            switch (event->key()) {
                case Qt::Key_Enter:
                case Qt::Key_Return:
                case Qt::Key_Escape:
                case Qt::Key_Tab:
                case Qt::Key_Backtab:
                    event->ignore();
                    return;
                default:
                    break;
            }
        }

        const bool is_ctrl_space =
            (event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_Space;
        if (is_ctrl_space) {
            show_completer(true);
            return;
        }

        if (!isReadOnly()) {
            if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) {
                indent_selection(false);
                return;
            }
            if (event->key() == Qt::Key_Backtab) {
                indent_selection(true);
                return;
            }
            if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
                handle_newline();
                return;
            }
            if (event->key() == Qt::Key_Backspace && handle_backspace_pair()) {
                return;
            }
            if (handle_auto_pair(event->text())) {
                return;
            }
        }

        QPlainTextEdit::keyPressEvent(event);

        if (!isReadOnly() && completer_) {
            const bool has_modifier =
                (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
            const QString typed = event->text();
            if (has_modifier || typed.isEmpty()) {
                completer_->popup()->hide();
                return;
            }
            const QString prefix = word_under_cursor();
            if (prefix.length() >= 2 &&
                (typed[0].isLetterOrNumber() || typed[0] == QLatin1Char('_'))) {
                show_completer(false);
            } else {
                completer_->popup()->hide();
            }
        }
    }

private:
    bool has_local_definition(const QString& symbol) const {
        const QString name = QRegularExpression::escape(symbol.section(QStringLiteral("::"), -1));
        const QRegularExpression declaration(QStringLiteral("\\b(?:pub\\s+)?(?:async\\s+)?(?:fn|struct|class|enm|lt|cn|muts)\\s+") + name + QStringLiteral("\\b"));
        return declaration.match(toPlainText()).hasMatch();
    }

    void goto_local_definition(const QString& symbol) {
        const QString name = QRegularExpression::escape(symbol.section(QStringLiteral("::"), -1));
        const QRegularExpression declaration(QStringLiteral("\\b(?:pub\\s+)?(?:async\\s+)?(?:fn|struct|class|enm|lt|cn|muts)\\s+") + name + QStringLiteral("\\b"));
        const auto match = declaration.match(toPlainText());
        if (!match.hasMatch()) return;
        QTextCursor cursor(document());
        cursor.setPosition(match.capturedStart());
        setTextCursor(cursor);
        centerCursor();
        setFocus();
    }

    void toggle_line_comment() {
        QTextCursor cursor = textCursor();
        const QString line = cursor.block().text();
        int first = 0;
        while (first < line.size() && line[first].isSpace()) ++first;
        cursor.beginEditBlock();
        cursor.setPosition(cursor.block().position() + first);
        if (line.mid(first, 2) == QStringLiteral("//")) {
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            if (cursor.positionInBlock() < line.size() && line[cursor.positionInBlock()].isSpace())
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
        } else {
            cursor.insertText(QStringLiteral("// "));
        }
        cursor.endEditBlock();
    }

    void update_line_number_area_width() {
        setViewportMargins(line_number_area_width(), 0, 0, 0);
    }

    const Diagnostic* diagnostic_for_line(int line) const {
        for (const Diagnostic& diag : diagnostics_) {
            if (diag.line == line) return &diag;
        }
        return nullptr;
    }

    QString word_under_cursor() const {
        QTextCursor tc = textCursor();
        tc.select(QTextCursor::WordUnderCursor);
        return tc.selectedText();
    }

    void insert_completion(const QString& completion) {
        QTextCursor tc = textCursor();
        int prefix_len = completer_->completionPrefix().length();
        tc.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, prefix_len);
        tc.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);
        tc.insertText(completion);
        setTextCursor(tc);
    }

    void show_completer(bool force) {
        if (!completer_ || completer_model_->stringList().isEmpty()) return;
        const QString prefix = word_under_cursor();
        if (!force && prefix.length() < 2) {
            completer_->popup()->hide();
            return;
        }
        if (prefix != completer_->completionPrefix()) {
            completer_->setCompletionPrefix(prefix);
            completer_->popup()->setCurrentIndex(completer_->completionModel()->index(0, 0));
        }
        if (completer_->completionCount() == 0) {
            completer_->popup()->hide();
            return;
        }
        QRect cr = cursorRect();
        cr.setWidth(completer_->popup()->sizeHintForColumn(0) +
                    completer_->popup()->verticalScrollBar()->sizeHint().width() + 24);
        completer_->complete(cr);
    }

    void indent_selection(bool unindent) {
        QTextCursor tc = textCursor();
        if (!tc.hasSelection() && !unindent) {
            tc.insertText(QStringLiteral("    "));
            return;
        }
        int start = tc.selectionStart();
        int end = tc.selectionEnd();
        tc.beginEditBlock();
        tc.setPosition(start);
        int start_block = tc.blockNumber();
        tc.setPosition(end);
        int end_block = tc.blockNumber();
        if (tc.atBlockStart() && end_block > start_block) end_block--;

        for (int b = start_block; b <= end_block; b++) {
            QTextBlock block = document()->findBlockByNumber(b);
            QTextCursor line_cursor(block);
            if (!unindent) {
                line_cursor.insertText(QStringLiteral("    "));
            } else {
                const QString text = block.text();
                int remove = 0;
                while (remove < 4 && remove < text.length() &&
                       text[remove] == QLatin1Char(' ')) {
                    remove++;
                }
                if (remove == 0 && !text.isEmpty() && text[0] == QLatin1Char('\t')) remove = 1;
                if (remove > 0) {
                    line_cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, remove);
                    line_cursor.removeSelectedText();
                }
            }
        }
        tc.endEditBlock();
    }

    void handle_newline() {
        QTextCursor tc = textCursor();
        const QString block_text = tc.block().text();
        const int col = tc.positionInBlock();
        QString indent;
        for (int i = 0; i < block_text.length() && i < col; i++) {
            if (block_text[i] == QLatin1Char(' ') || block_text[i] == QLatin1Char('\t')) {
                indent += block_text[i];
            } else {
                break;
            }
        }
        const QString before = block_text.left(col).trimmed();
        const QString after = block_text.mid(col).trimmed();
        const bool opens_block = before.endsWith(QLatin1Char('{')) ||
                                 before.endsWith(QLatin1Char('(')) ||
                                 before.endsWith(QLatin1Char('[')) ||
                                 before.endsWith(QLatin1Char(':'));
        const bool between_braces =
            before.endsWith(QLatin1Char('{')) && after.startsWith(QLatin1Char('}'));

        tc.beginEditBlock();
        if (between_braces) {
            tc.insertText(QStringLiteral("\n") + indent + QStringLiteral("    \n") + indent);
            tc.movePosition(QTextCursor::Up);
            tc.movePosition(QTextCursor::EndOfLine);
        } else if (opens_block) {
            tc.insertText(QStringLiteral("\n") + indent + QStringLiteral("    "));
        } else {
            tc.insertText(QStringLiteral("\n") + indent);
        }
        tc.endEditBlock();
        setTextCursor(tc);
    }

    bool handle_backspace_pair() {
        QTextCursor tc = textCursor();
        if (tc.hasSelection()) return false;
        int pos = tc.position();
        if (pos <= 0 || pos >= document()->characterCount()) return false;
        QChar prev = document()->characterAt(pos - 1);
        QChar next = document()->characterAt(pos);
        if ((prev == QLatin1Char('(') && next == QLatin1Char(')')) ||
            (prev == QLatin1Char('{') && next == QLatin1Char('}')) ||
            (prev == QLatin1Char('[') && next == QLatin1Char(']')) ||
            (prev == QLatin1Char('"') && next == QLatin1Char('"'))) {
            tc.beginEditBlock();
            tc.deletePreviousChar();
            tc.deleteChar();
            tc.endEditBlock();
            return true;
        }
        return false;
    }

    bool handle_auto_pair(const QString& text) {
        if (text.length() != 1) return false;
        QChar ch = text[0];
        QTextCursor tc = textCursor();
        if (tc.hasSelection()) return false;
        int pos = tc.position();
        QChar next = (pos < document()->characterCount())
                         ? document()->characterAt(pos)
                         : QChar();

        if ((ch == QLatin1Char(')') || ch == QLatin1Char(']') ||
             ch == QLatin1Char('}') || ch == QLatin1Char('"')) &&
            next == ch) {
            tc.movePosition(QTextCursor::Right);
            setTextCursor(tc);
            return true;
        }

        QChar close;
        if (ch == QLatin1Char('(')) close = QLatin1Char(')');
        else if (ch == QLatin1Char('{')) close = QLatin1Char('}');
        else if (ch == QLatin1Char('[')) close = QLatin1Char(']');
        else if (ch == QLatin1Char('"')) close = QLatin1Char('"');
        else return false;

        if (next.isNull() || next.isSpace() || next == QLatin1Char(')') ||
            next == QLatin1Char(']') || next == QLatin1Char('}') ||
            next == QLatin1Char(',') || next == QLatin1Char(';')) {
            tc.insertText(QString(ch) + QString(close));
            tc.movePosition(QTextCursor::Left);
            setTextCursor(tc);
            return true;
        }
        return false;
    }

    int find_matching_bracket(int pos, QChar open, QChar close, int dir) const {
        int depth = 0;
        int limit = document()->characterCount();
        for (int i = pos; i >= 0 && i < limit; i += dir) {
            QChar c = document()->characterAt(i);
            if (c == open) depth++;
            else if (c == close) {
                depth--;
                if (depth == 0) return i;
            }
        }
        return -1;
    }

    void refresh_extra_selections() {
        QList<QTextEdit::ExtraSelection> selections;

        if (!isReadOnly()) {
            QTextEdit::ExtraSelection line_sel;
            line_sel.format.setBackground(QColor(QStringLiteral("#262a31")));
            line_sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            line_sel.cursor = textCursor();
            line_sel.cursor.clearSelection();
            selections.append(line_sel);
        }

        for (const Diagnostic& diag : diagnostics_) {
            QTextBlock block = document()->findBlockByNumber(diag.line - 1);
            if (!block.isValid()) continue;
            QTextEdit::ExtraSelection diag_sel;
            diag_sel.format.setBackground(
                diag.is_error ? QColor(QStringLiteral("#3a2024"))
                              : QColor(QStringLiteral("#362f1e")));
            diag_sel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            diag_sel.format.setUnderlineColor(
                diag.is_error ? QColor(QStringLiteral("#e06c75"))
                              : QColor(QStringLiteral("#e5c07b")));
            diag_sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            diag_sel.cursor = QTextCursor(block);
            selections.append(diag_sel);
        }

        // Bracket match highlight
        int pos = textCursor().position();
        int check_pos = -1;
        QChar open_ch, close_ch;
        int dir = 0;
        auto check_char = [&](int p) {
            if (p < 0 || p >= document()->characterCount()) return false;
            QChar c = document()->characterAt(p);
            if (c == QLatin1Char('(')) { open_ch = c; close_ch = QLatin1Char(')'); dir = 1; return true; }
            if (c == QLatin1Char('{')) { open_ch = c; close_ch = QLatin1Char('}'); dir = 1; return true; }
            if (c == QLatin1Char('[')) { open_ch = c; close_ch = QLatin1Char(']'); dir = 1; return true; }
            if (c == QLatin1Char(')')) { open_ch = c; close_ch = QLatin1Char('('); dir = -1; return true; }
            if (c == QLatin1Char('}')) { open_ch = c; close_ch = QLatin1Char('{'); dir = -1; return true; }
            if (c == QLatin1Char(']')) { open_ch = c; close_ch = QLatin1Char('['); dir = -1; return true; }
            return false;
        };
        if (check_char(pos)) check_pos = pos;
        else if (check_char(pos - 1)) check_pos = pos - 1;

        if (check_pos >= 0) {
            int match_pos = find_matching_bracket(check_pos, open_ch, close_ch, dir);
            if (match_pos >= 0) {
                auto add_bracket_sel = [&](int p) {
                    QTextEdit::ExtraSelection bs;
                    bs.format.setBackground(QColor(QStringLiteral("#3a4a5e")));
                    bs.format.setForeground(QColor(QStringLiteral("#ffffff")));
                    bs.format.setFontWeight(QFont::Bold);
                    QTextCursor c(document());
                    c.setPosition(p);
                    c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                    bs.cursor = c;
                    selections.append(bs);
                };
                add_bracket_sel(check_pos);
                add_bracket_sel(match_pos);
            }
        }

        setExtraSelections(selections);
    }

    LineNumberArea* line_number_area_ = nullptr;
    GoScriptHighlighter* highlighter_ = nullptr;
    QCompleter* completer_ = nullptr;
    QStringListModel* completer_model_ = nullptr;
    QStringList base_completions_;
    std::vector<Diagnostic> diagnostics_;
    int font_size_ = 11;
};

LineNumberArea::LineNumberArea(CodeEditor* editor) : QWidget(editor), editor_(editor) {}

QSize LineNumberArea::sizeHint() const {
    return QSize(editor_->line_number_area_width(), 0);
}

void LineNumberArea::paintEvent(QPaintEvent* event) {
    editor_->paint_line_number_area(event);
}

class TerminalWidget final : public QWidget {
public:
    TerminalWidget() {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        output_ = new QPlainTextEdit(this);
        output_->setReadOnly(true);
        output_->setFont(monospace_font(10));
        output_->setObjectName(QStringLiteral("terminal-output"));
        input_ = new QLineEdit(this);
        input_->setFont(monospace_font(10));
        input_->setPlaceholderText(QStringLiteral("Saisir une commande shell puis Entrée (↑/↓ historique)"));
        input_->setObjectName(QStringLiteral("terminal-input"));
        input_->installEventFilter(this);

        process_ = new QProcess(this);
        process_->setProcessChannelMode(QProcess::MergedChannels);
        layout->addWidget(output_);
        layout->addWidget(input_);

        connect(process_, &QProcess::readyRead, this, [this]() {
            append_output(process_->readAll());
        });
        connect(process_, &QProcess::errorOccurred, this,
                [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                append_output(process_->errorString().toUtf8() + '\n');
        });
        connect(input_, &QLineEdit::returnPressed, this, [this]() {
            const QString cmd = input_->text();
            if (!cmd.trimmed().isEmpty()) {
                history_.append(cmd);
                history_index_ = history_.size();
            }
            send_command(cmd);
            input_->clear();
        });

        start_shell();
    }

    ~TerminalWidget() override {
        stop_shell();
    }

    void send_command(const QString& command) {
        if (command.isEmpty()) return;
        append_output((QStringLiteral("$ ") + command + QLatin1Char('\n')).toUtf8());
        if (process_->state() != QProcess::Running) {
            append_output("Terminal shell is not running.\n");
            return;
        }
        process_->write(command.toUtf8() + '\n');
    }

    void run_goscript(const QString& path) {
        QString gd_bin = QCoreApplication::applicationFilePath();
        if (gd_bin.isEmpty() || !QFileInfo::exists(gd_bin)) gd_bin = QStringLiteral("gd");
        send_command(quote_shell(gd_bin) + QLatin1Char(' ') + quote_shell(path));
    }

    void set_cwd(const QString& path) {
        if (path.isEmpty()) return;
        send_command(QStringLiteral("cd ") + quote_shell(path));
    }

    void clear_output() {
        output_->clear();
        terminal_format_ = QTextCharFormat();
        terminal_format_.setForeground(QColor(QStringLiteral("#e6f4ff")));
    }

    void interrupt() {
        if (process_->state() != QProcess::Running) return;
#ifndef Q_OS_WIN
        const qint64 pid = process_->processId();
        if (pid > 0) {
            QProcess pkill;
            pkill.start(QStringLiteral("pkill"),
                        {QStringLiteral("-INT"), QStringLiteral("-P"), QString::number(pid)});
            pkill.waitForFinished(500);
        }
#endif
        process_->write("\x03");
        append_output("^C\n");
    }

    QString output_text() const {
        return output_->toPlainText();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == input_ && event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Up && !history_.isEmpty()) {
                history_index_ = std::max(0, history_index_ - 1);
                input_->setText(history_.at(history_index_));
                return true;
            }
            if (ke->key() == Qt::Key_Down && !history_.isEmpty()) {
                if (history_index_ < history_.size() - 1) {
                    history_index_++;
                    input_->setText(history_.at(history_index_));
                } else {
                    history_index_ = history_.size();
                    input_->clear();
                }
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    QString quote_shell(const QString& s) const {
#ifdef Q_OS_WIN
        if (powershell_shell_) {
            QString quoted = QStringLiteral("'");
            for (const QChar ch : s) {
                if (ch == QLatin1Char('\'')) quoted += QStringLiteral("''");
                else quoted += ch;
            }
            quoted += QLatin1Char('\'');
            return quoted;
        }
        QString quoted = s;
        quoted.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        return QLatin1Char('"') + quoted + QLatin1Char('"');
#else
        QString quoted = QStringLiteral("'");
        for (const QChar ch : s) {
            if (ch == QLatin1Char('\'')) quoted += QStringLiteral("'\\''");
            else quoted += ch;
        }
        quoted += QLatin1Char('\'');
        return quoted;
#endif
    }

    void start_shell() {
#ifdef Q_OS_WIN
        QString shell = QStandardPaths::findExecutable(QStringLiteral("pwsh.exe"));
        if (shell.isEmpty()) shell = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
        QStringList arguments;
        if (!shell.isEmpty()) {
            powershell_shell_ = true;
            arguments = {QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile")};
        } else {
            shell = QStandardPaths::findExecutable(QStringLiteral("cmd.exe"));
        }
        process_->start(shell, arguments);
#else
        const QString shell = qEnvironmentVariable("SHELL", "/bin/sh");
        process_->start(shell);
#endif
        if (!process_->waitForStarted(1000))
            append_output(process_->errorString().toUtf8() + '\n');
    }

    void stop_shell() {
        if (process_->state() == QProcess::NotRunning) return;
        process_->terminate();
        if (!process_->waitForFinished(1000)) {
            process_->kill();
            process_->waitForFinished(1000);
        }
    }

    void append_output(const QByteArray& bytes) {
        QString input = ansi_carry_ + QString::fromLocal8Bit(bytes);
        ansi_carry_.clear();
        QTextCursor cursor(output_->document());
        cursor.movePosition(QTextCursor::End);
        QString plain;
        auto flush_plain = [&]() {
            if (!plain.isEmpty()) {
                cursor.insertText(plain, terminal_format_);
                plain.clear();
            }
        };
        for (int i = 0; i < input.size(); ++i) {
            if (input[i] != QChar(0x1b)) {
                if (input[i].isNull() || (input[i].unicode() < 32 &&
                    input[i] != QLatin1Char('\n') && input[i] != QLatin1Char('\r') &&
                    input[i] != QLatin1Char('\t'))) continue;
                plain += input[i];
                continue;
            }
            if (i + 1 >= input.size()) {
                ansi_carry_ = input.mid(i);
                break;
            }
            if (input[i + 1] != QLatin1Char('[')) continue;
            int end = i + 2;
            while (end < input.size() &&
                   !(input[end] >= QLatin1Char('@') && input[end] <= QLatin1Char('~'))) ++end;
            if (end >= input.size()) {
                ansi_carry_ = input.mid(i);
                break;
            }
            const QChar final = input[end];
            const QString sequence = input.mid(i + 2, end - i - 2);
            flush_plain();
            if (final == QLatin1Char('m')) apply_ansi_sgr(sequence);
            i = end;
        }
        flush_plain();
        output_->setTextCursor(cursor);
        output_->ensureCursorVisible();
    }

    void apply_ansi_sgr(const QString& sequence) {
        const QStringList codes = sequence.isEmpty()
            ? QStringList{QStringLiteral("0")}
            : sequence.split(QLatin1Char(';'));
        static const QColor normal[] = {
            QColor("#1d2733"), QColor("#ff7b86"), QColor("#9ed9b5"), QColor("#e8d28b"),
            QColor("#7db9ff"), QColor("#c7a6ff"), QColor("#83d8e8"), QColor("#e6f4ff")
        };
        static const QColor bright[] = {
            QColor("#718096"), QColor("#ff9da5"), QColor("#b6ebca"), QColor("#f4e3a7"),
            QColor("#9bcaff"), QColor("#d8c0ff"), QColor("#a7eaf5"), QColor("#ffffff")
        };
        for (int i = 0; i < codes.size(); ++i) {
            bool ok = false;
            const int code = codes[i].toInt(&ok);
            if (!ok || code == 0) {
                terminal_format_ = QTextCharFormat();
                terminal_format_.setForeground(QColor(QStringLiteral("#e6f4ff")));
            } else if (code == 1) {
                terminal_format_.setFontWeight(QFont::Bold);
            } else if (code == 22) {
                terminal_format_.setFontWeight(QFont::Normal);
            } else if (code >= 30 && code <= 37) {
                terminal_format_.setForeground(normal[code - 30]);
            } else if (code >= 90 && code <= 97) {
                terminal_format_.setForeground(bright[code - 90]);
            } else if (code == 39) {
                terminal_format_.setForeground(QColor(QStringLiteral("#e6f4ff")));
            } else if (code == 38 && i + 2 < codes.size()) {
                if (codes[i + 1] == QStringLiteral("2") && i + 4 < codes.size()) {
                    const int red = std::clamp(codes[i + 2].toInt(), 0, 255);
                    const int green = std::clamp(codes[i + 3].toInt(), 0, 255);
                    const int blue = std::clamp(codes[i + 4].toInt(), 0, 255);
                    terminal_format_.setForeground(QColor(red, green, blue));
                    i += 4;
                } else if (codes[i + 1] == QStringLiteral("5") && i + 2 < codes.size()) {
                    const int color = std::clamp(codes[i + 2].toInt(), 0, 255);
                    if (color < 8) terminal_format_.setForeground(normal[color]);
                    else if (color < 16) terminal_format_.setForeground(bright[color - 8]);
                    i += 2;
                }
            }
        }
    }

    QPlainTextEdit* output_ = nullptr;
    QLineEdit* input_ = nullptr;
    QProcess* process_ = nullptr;
    QString ansi_carry_;
    QTextCharFormat terminal_format_;
    QStringList history_;
    int history_index_ = 0;
    bool powershell_shell_ = false;
};

std::string trim(std::string value) {
    auto first = std::find_if_not(value.begin(), value.end(),
                                  [](unsigned char ch) { return std::isspace(ch); });
    auto last = std::find_if_not(value.rbegin(), value.rend(),
                                 [](unsigned char ch) { return std::isspace(ch); }).base();
    if (first >= last) return {};
    return std::string(first, last);
}

std::string widget_type(std::string type) {
    std::transform(type.begin(), type.end(), type.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (type == "window" || type == "widget") return "QWidget";
    if (type == "button") return "QPushButton";
    if (type == "label") return "QLabel";
    if (type == "input") return "QLineEdit";
    if (type == "textarea" || type == "codeeditor") return "QPlainTextEdit";
    if (type == "checkbox") return "QCheckBox";
    if (type == "combobox") return "QComboBox";
    if (type == "slider") return "QSlider";
    if (type == "progress") return "QProgressBar";
    if (type == "scrollarea") return "QScrollArea";
    if (type == "splitter") return "QSplitter";
    if (type == "tabwidget") return "QTabWidget";
    if (type == "tree") return "QTreeWidget";
    if (type == "list") return "QListWidget";
    return type;
}

std::string translate_selector(const std::string& selector) {
    std::string source = trim(selector);
    if (source.empty()) return {};

    size_t index = 0;
    std::string result;
    if (source[0] == '.' || source[0] == '#') {
        result = "QWidget";
    } else {
        while (index < source.size() &&
               (std::isalnum(static_cast<unsigned char>(source[index])) ||
                source[index] == '_' || source[index] == '-' || source[index] == '*')) {
            index++;
        }
        result = widget_type(source.substr(0, index));
        if (result == "*") result = "QWidget";
    }

    while (index < source.size()) {
        if (source[index] == '.') {
            size_t end = ++index;
            while (end < source.size() &&
                   (std::isalnum(static_cast<unsigned char>(source[end])) ||
                    source[end] == '_' || source[end] == '-')) {
                end++;
            }
            if (end == index) return {};
            result += "[gcssClass=\"" + source.substr(index, end - index) + "\"]";
            index = end;
        } else {
            result += source[index++];
        }
    }
    return result;
}

bool translate_gcss(const char* source, std::string& output) {
    if (!source) return false;
    const std::string input(source);
    size_t cursor = 0;
    while (cursor < input.size()) {
        size_t open = input.find('{', cursor);
        if (open == std::string::npos) {
            if (!trim(input.substr(cursor)).empty()) return false;
            break;
        }
        size_t close = input.find('}', open + 1);
        if (close == std::string::npos ||
            input.find('{', open + 1) < close) return false;

        const std::string selectors = input.substr(cursor, open - cursor);
        std::string translated_selectors;
        size_t selector_start = 0;
        while (selector_start <= selectors.size()) {
            size_t comma = selectors.find(',', selector_start);
            if (comma == std::string::npos) comma = selectors.size();
            std::string translated = translate_selector(
                selectors.substr(selector_start, comma - selector_start));
            if (translated.empty()) return false;
            if (!translated_selectors.empty()) translated_selectors += ", ";
            translated_selectors += translated;
            if (comma == selectors.size()) break;
            selector_start = comma + 1;
        }

        std::string declarations;
        const std::string block = input.substr(open + 1, close - open - 1);
        size_t declaration_start = 0;
        while (declaration_start < block.size()) {
            size_t semicolon = block.find(';', declaration_start);
            if (semicolon == std::string::npos) semicolon = block.size();
            std::string declaration = trim(block.substr(
                declaration_start, semicolon - declaration_start));
            if (!declaration.empty()) {
                size_t colon = declaration.find(':');
                if (colon == std::string::npos) return false;
                std::string property = trim(declaration.substr(0, colon));
                std::string value = trim(declaration.substr(colon + 1));
                if (property.empty() || value.empty()) return false;
                if (property == "width") {
                    declarations += "min-width: " + value + "; max-width: " + value + ";";
                } else if (property == "height") {
                    declarations += "min-height: " + value + "; max-height: " + value + ";";
                } else {
                    declarations += property + ": " + value + ";";
                }
            }
            declaration_start = semicolon + 1;
        }
        if (declarations.empty()) return false;
        output += translated_selectors + " {" + declarations + "}";
        cursor = close + 1;
    }
    return !output.empty();
}

int set_gcss(QWidget* target, const char* source) {
    std::string translated;
    if (!target || !translate_gcss(source, translated)) return 0;
    target->setStyleSheet(QString::fromStdString(translated));
    return 1;
}

int set_application_gcss(const char* source) {
    std::string translated;
    if (!application() || !translate_gcss(source, translated)) return 0;
    application()->setStyleSheet(QString::fromStdString(translated));
    return 1;
}

void* rt_application_new() {
    if (application()) return application();
    static int argc = 1;
    static char app_name[] = "goscript-rt";
    static char* argv[] = {app_name, nullptr};
    return new QApplication(argc, argv);
}

int rt_application_exec() {
    return application() ? application()->exec() : -1;
}

void rt_application_quit() {
    if (application()) application()->quit();
}

void rt_process_events() {
    if (application()) application()->processEvents();
}

void* rt_window_new(const char* title, int width, int height) {
    if (!application()) return nullptr;
    auto* result = new QWidget(nullptr, Qt::Window);
    result->setWindowTitle(QString::fromUtf8(title ? title : ""));
    result->resize(width, height);
    return result;
}

void rt_window_set_title(void* target, const char* title) {
    if (widget(target))
        widget(target)->setWindowTitle(QString::fromUtf8(title ? title : ""));
}

void rt_window_set_icon(void* target, const char* path) {
    if (auto* window = widget(target)) {
        QIcon icon(QString::fromUtf8(path ? path : ""));
        if (!icon.isNull()) window->setWindowIcon(icon);
    }
}

void* rt_widget_new() {
    return application() ? new QWidget() : nullptr;
}

void* rt_label_new(const char* text) {
    return application() ? new QLabel(QString::fromUtf8(text ? text : "")) : nullptr;
}

void* rt_button_new(const char* text) {
    return application() ? new QPushButton(QString::fromUtf8(text ? text : "")) : nullptr;
}

void* rt_line_edit_new(const char* text) {
    auto* result = application() ? new QLineEdit() : nullptr;
    if (result) result->setText(QString::fromUtf8(text ? text : ""));
    return result;
}

void* rt_text_edit_new(const char* text) {
    auto* result = application() ? new QPlainTextEdit() : nullptr;
    if (result) result->setPlainText(QString::fromUtf8(text ? text : ""));
    return result;
}

void* rt_code_editor_new(const char* text) {
    return application() ? new CodeEditor(QString::fromUtf8(text ? text : "")) : nullptr;
}

void* rt_terminal_new() {
    return application() ? new TerminalWidget() : nullptr;
}

void* rt_checkbox_new(const char* text) {
    return application() ? new QCheckBox(QString::fromUtf8(text ? text : "")) : nullptr;
}

void* rt_combobox_new() {
    return application() ? new QComboBox() : nullptr;
}

void* rt_slider_new(bool horizontal) {
    return application() ? new QSlider(horizontal ? Qt::Horizontal : Qt::Vertical) : nullptr;
}

void* rt_progress_new() {
    return application() ? new QProgressBar() : nullptr;
}

void* rt_scroll_area_new() {
    if (!application()) return nullptr;
    auto* area = new QScrollArea();
    area->setWidgetResizable(true);
    return area;
}

void* rt_splitter_new(bool horizontal) {
    if (!application()) return nullptr;
    auto* splitter = new QSplitter(horizontal ? Qt::Horizontal : Qt::Vertical);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(4);
    return splitter;
}

int rt_splitter_add(void* target, void* child) {
    auto* splitter = qobject_cast<QSplitter*>(widget(target));
    QWidget* child_widget = widget(child);
    if (!splitter || !child_widget) return 0;
    splitter->addWidget(child_widget);
    return 1;
}

void rt_splitter_set_sizes(void* target, int first_size, int second_size) {
    auto* splitter = qobject_cast<QSplitter*>(widget(target));
    if (splitter) splitter->setSizes({first_size, second_size});
}

void rt_splitter_set_stretch(void* target, int index, int stretch) {
    auto* splitter = qobject_cast<QSplitter*>(widget(target));
    if (splitter && index >= 0 && index < splitter->count())
        splitter->setStretchFactor(index, stretch);
}

void* rt_tab_widget_new() {
    if (!application()) return nullptr;
    auto* tabs = new QTabWidget();
    tabs->setDocumentMode(true);
    tabs->setMovable(false);
    tabs->setTabsClosable(true);
    return tabs;
}

int rt_tab_add(void* target, void* child, const char* title) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    QWidget* child_widget = widget(child);
    if (!tabs || !child_widget) return -1;
    return tabs->addTab(child_widget, QString::fromUtf8(title ? title : ""));
}

void rt_tab_remove(void* target, int index) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (!tabs || index < 0 || index >= tabs->count()) return;
    QWidget* page = tabs->widget(index);
    tabs->removeTab(index);
    delete page;
}

int rt_tab_count(void* target) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    return tabs ? tabs->count() : 0;
}

int rt_tab_current_index(void* target) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    return tabs ? tabs->currentIndex() : -1;
}

void rt_tab_set_current_index(void* target, int index) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (tabs && index >= 0 && index < tabs->count()) tabs->setCurrentIndex(index);
}

void rt_tab_set_title(void* target, int index, const char* title) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (tabs && index >= 0 && index < tabs->count())
        tabs->setTabText(index, QString::fromUtf8(title ? title : ""));
}

void rt_tab_set_tooltip(void* target, int index, const char* tooltip) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (tabs && index >= 0 && index < tabs->count())
        tabs->setTabToolTip(index, QString::fromUtf8(tooltip ? tooltip : ""));
}

void rt_tab_set_closable(void* target, bool closable) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (tabs) tabs->setTabsClosable(closable);
}

int rt_tab_last_close_index(void* target) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (!tabs) return -1;
    QVariant v = tabs->property("gsLastCloseIndex");
    return v.isValid() ? v.toInt() : -1;
}

int rt_tab_on_changed(void* target, void* callback) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (!tabs || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(tabs, &QTabWidget::currentChanged, tabs, [callback](int) {
        invoke_callback(callback);
    });
    return 1;
}

int rt_tab_on_close_requested(void* target, void* callback) {
    auto* tabs = qobject_cast<QTabWidget*>(widget(target));
    if (!tabs || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(tabs, &QTabWidget::tabCloseRequested, tabs, [tabs, callback](int idx) {
        tabs->setProperty("gsLastCloseIndex", idx);
        invoke_callback(callback);
    });
    return 1;
}

void* rt_tree_widget_new() {
    if (!application()) return nullptr;
    auto* tree = new QTreeWidget();
    tree->setHeaderHidden(true);
    tree->setAnimated(true);
    tree->setIndentation(16);
    tree->setUniformRowHeights(true);
    return tree;
}

void rt_tree_clear(void* target) {
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    if (tree) tree->clear();
}

void* rt_tree_add_root(void* target, const char* label, const char* data) {
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    if (!tree) return nullptr;
    auto* item = new QTreeWidgetItem(tree);
    item->setText(0, QString::fromUtf8(label ? label : ""));
    item->setData(0, Qt::UserRole, QString::fromUtf8(data ? data : ""));
    return item;
}

void* rt_tree_add_child(void* parent_handle, const char* label, const char* data) {
    QTreeWidgetItem* parent = tree_item(parent_handle);
    if (!parent) return nullptr;
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, QString::fromUtf8(label ? label : ""));
    item->setData(0, Qt::UserRole, QString::fromUtf8(data ? data : ""));
    return item;
}

void rt_tree_item_set_icon_type(void* item_handle, bool is_dir) {
    QTreeWidgetItem* item = tree_item(item_handle);
    if (!item || !application()) return;
    item->setIcon(0, application()->style()->standardIcon(
                         is_dir ? QStyle::SP_DirIcon : QStyle::SP_FileIcon));
}

void rt_tree_expand_item(void* target, void* item_handle) {
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    QTreeWidgetItem* item = tree_item(item_handle);
    if (tree && item) tree->expandItem(item);
}

const char* rt_tree_selected_data(void* target) {
    static thread_local QByteArray value;
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    QTreeWidgetItem* item = tree ? tree->currentItem() : nullptr;
    value = item ? item->data(0, Qt::UserRole).toString().toUtf8() : QByteArray();
    return value.constData();
}

const char* rt_tree_selected_label(void* target) {
    static thread_local QByteArray value;
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    QTreeWidgetItem* item = tree ? tree->currentItem() : nullptr;
    value = item ? item->text(0).toUtf8() : QByteArray();
    return value.constData();
}

int rt_tree_on_item_clicked(void* target, void* callback) {
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    if (!tree || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(tree, &QTreeWidget::itemClicked, tree,
                     [tree, callback](QTreeWidgetItem* item, int) {
        tree->setCurrentItem(item);
        invoke_callback(callback);
    });
    return 1;
}

int rt_tree_on_item_double_clicked(void* target, void* callback) {
    auto* tree = qobject_cast<QTreeWidget*>(widget(target));
    if (!tree || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, tree,
                     [tree, callback](QTreeWidgetItem* item, int) {
        tree->setCurrentItem(item);
        invoke_callback(callback);
    });
    return 1;
}

void* rt_list_widget_new() {
    return application() ? new QListWidget() : nullptr;
}

void rt_list_clear(void* target) {
    if (auto* list = qobject_cast<QListWidget*>(widget(target))) list->clear();
}

int rt_list_add_item(void* target, const char* label, const char* data) {
    auto* list = qobject_cast<QListWidget*>(widget(target));
    if (!list) return -1;
    auto* item = new QListWidgetItem(QString::fromUtf8(label ? label : ""), list);
    item->setData(Qt::UserRole, QString::fromUtf8(data ? data : ""));
    return list->row(item);
}

int rt_list_selected_index(void* target) {
    auto* list = qobject_cast<QListWidget*>(widget(target));
    return list ? list->currentRow() : -1;
}

const char* rt_list_selected_data(void* target) {
    static thread_local QByteArray value;
    auto* list = qobject_cast<QListWidget*>(widget(target));
    QListWidgetItem* item = list ? list->currentItem() : nullptr;
    value = item ? item->data(Qt::UserRole).toString().toUtf8() : QByteArray();
    return value.constData();
}

int rt_list_on_item_clicked(void* target, void* callback) {
    auto* list = qobject_cast<QListWidget*>(widget(target));
    if (!list || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(list, &QListWidget::itemClicked, list,
                     [list, callback](QListWidgetItem* item) {
        list->setCurrentItem(item);
        invoke_callback(callback);
    });
    return 1;
}

int rt_list_on_item_activated(void* target, void* callback) {
    auto* list = qobject_cast<QListWidget*>(widget(target));
    if (!list || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(list, &QListWidget::itemActivated, list,
                     [list, callback](QListWidgetItem* item) {
        list->setCurrentItem(item);
        invoke_callback(callback);
    });
    return 1;
}

void* rt_vbox_new() {
    return application() ? new QVBoxLayout() : nullptr;
}

void* rt_hbox_new() {
    return application() ? new QHBoxLayout() : nullptr;
}

void* rt_grid_new() {
    return application() ? new QGridLayout() : nullptr;
}

int rt_widget_set_layout(void* target, void* value) {
    QWidget* parent = widget(target);
    QLayout* child_layout = layout(value);
    if (!parent || !child_layout || parent->layout()) return 0;
    parent->setLayout(child_layout);
    return 1;
}

int rt_layout_add(void* target, void* child) {
    QLayout* parent = layout(target);
    QWidget* child_widget = widget(child);
    if (!parent || !child_widget) return 0;
    if (auto* grid = qobject_cast<QGridLayout*>(parent)) {
        grid->addWidget(child_widget, grid->rowCount(), 0);
    } else {
        parent->addWidget(child_widget);
    }
    return 1;
}

int rt_grid_add(void* target, void* child, int row, int column,
                int row_span, int column_span) {
    auto* grid = qobject_cast<QGridLayout*>(layout(target));
    QWidget* child_widget = widget(child);
    if (!grid || !child_widget || row < 0 || column < 0 ||
        row_span < 1 || column_span < 1) return 0;
    grid->addWidget(child_widget, row, column, row_span, column_span);
    return 1;
}

void rt_layout_set_spacing(void* target, int spacing) {
    if (layout(target) && spacing >= 0) layout(target)->setSpacing(spacing);
}

void rt_layout_set_margins(void* target, int left, int top, int right, int bottom) {
    if (layout(target)) layout(target)->setContentsMargins(left, top, right, bottom);
}

int rt_scroll_set_widget(void* target, void* child) {
    auto* area = qobject_cast<QScrollArea*>(widget(target));
    QWidget* content = widget(child);
    if (!area || !content) return 0;
    area->setWidget(content);
    return 1;
}

void rt_scroll_set_position(void* target, bool horizontal, int value) {
    auto* area = qobject_cast<QScrollArea*>(widget(target));
    if (!area) return;
    QScrollBar* bar = horizontal ? area->horizontalScrollBar() : area->verticalScrollBar();
    bar->setValue(value);
}

void rt_widget_show(void* target) { if (widget(target)) widget(target)->show(); }
void rt_widget_hide(void* target) { if (widget(target)) widget(target)->hide(); }
void rt_widget_close(void* target) { if (widget(target)) widget(target)->close(); }
void rt_widget_destroy(void* target) { delete widget(target); }

void rt_widget_set_visible(void* target, bool visible) {
    if (widget(target)) widget(target)->setVisible(visible);
}

bool rt_widget_is_visible(void* target) {
    return widget(target) && widget(target)->isVisible();
}

void rt_widget_set_focus(void* target) {
    if (widget(target)) widget(target)->setFocus();
}

void rt_widget_set_enabled(void* target, bool enabled) {
    if (widget(target)) widget(target)->setEnabled(enabled);
}

void rt_widget_set_size(void* target, int width, int height) {
    if (widget(target)) widget(target)->resize(width, height);
}

void rt_widget_set_min_size(void* target, int width, int height) {
    if (widget(target)) widget(target)->setMinimumSize(width, height);
}

void rt_widget_set_tooltip(void* target, const char* text) {
    if (widget(target)) widget(target)->setToolTip(QString::fromUtf8(text ? text : ""));
}

void rt_widget_set_name(void* target, const char* name) {
    if (widget(target)) widget(target)->setObjectName(QString::fromUtf8(name ? name : ""));
}

void rt_widget_set_class(void* target, const char* class_name) {
    if (widget(target)) widget(target)->setProperty(
        "gcssClass", QString::fromUtf8(class_name ? class_name : ""));
}

void rt_label_set_text(void* target, const char* text) {
    if (auto* label = qobject_cast<QLabel*>(widget(target)))
        label->setText(QString::fromUtf8(text ? text : ""));
}

void rt_button_set_text(void* target, const char* text) {
    if (auto* button = qobject_cast<QPushButton*>(widget(target)))
        button->setText(QString::fromUtf8(text ? text : ""));
}

void rt_line_edit_set_text(void* target, const char* text) {
    if (auto* input = qobject_cast<QLineEdit*>(widget(target)))
        input->setText(QString::fromUtf8(text ? text : ""));
}

void rt_line_edit_set_placeholder(void* target, const char* text) {
    if (auto* input = qobject_cast<QLineEdit*>(widget(target)))
        input->setPlaceholderText(QString::fromUtf8(text ? text : ""));
}

const char* rt_line_edit_text(void* target) {
    static thread_local QByteArray text;
    auto* input = qobject_cast<QLineEdit*>(widget(target));
    text = input ? input->text().toUtf8() : QByteArray();
    return text.constData();
}

int rt_line_edit_on_return(void* target, void* callback) {
    auto* input = qobject_cast<QLineEdit*>(widget(target));
    if (!input || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(input, &QLineEdit::returnPressed, input, [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

int rt_line_edit_on_changed(void* target, void* callback) {
    auto* input = qobject_cast<QLineEdit*>(widget(target));
    if (!input || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(input, &QLineEdit::textChanged, input, [callback](const QString&) {
        invoke_callback(callback);
    });
    return 1;
}

void rt_text_edit_set_text(void* target, const char* text) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target)))
        editor->setPlainText(QString::fromUtf8(text ? text : ""));
}

const char* rt_text_edit_text(void* target) {
    static thread_local QByteArray text;
    auto* editor = qobject_cast<QPlainTextEdit*>(widget(target));
    text = editor ? editor->toPlainText().toUtf8() : QByteArray();
    return text.constData();
}

void rt_text_edit_set_read_only(void* target, bool read_only) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target)))
        editor->setReadOnly(read_only);
}

void rt_editor_insert_text(void* target, const char* text) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target)))
        editor->insertPlainText(QString::fromUtf8(text ? text : ""));
}

void rt_editor_undo(void* target) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target))) editor->undo();
}

void rt_editor_redo(void* target) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target))) editor->redo();
}

bool rt_editor_is_modified(void* target) {
    auto* editor = qobject_cast<QPlainTextEdit*>(widget(target));
    return editor && editor->document()->isModified();
}

void rt_editor_set_modified(void* target, bool modified) {
    if (auto* editor = qobject_cast<QPlainTextEdit*>(widget(target)))
        editor->document()->setModified(modified);
}

int rt_editor_cursor_line(void* target) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    if (editor) return editor->cursor_line();
    auto* plain = qobject_cast<QPlainTextEdit*>(widget(target));
    return plain ? plain->textCursor().blockNumber() + 1 : 1;
}

int rt_editor_cursor_column(void* target) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    if (editor) return editor->cursor_column();
    auto* plain = qobject_cast<QPlainTextEdit*>(widget(target));
    return plain ? plain->textCursor().positionInBlock() + 1 : 1;
}

void rt_editor_goto_line(void* target, int line) {
    if (auto* editor = dynamic_cast<CodeEditor*>(widget(target))) {
        editor->goto_line(line);
    } else if (auto* plain = qobject_cast<QPlainTextEdit*>(widget(target))) {
        QTextBlock block = plain->document()->findBlockByNumber(std::max(0, line - 1));
        if (block.isValid()) {
            plain->setTextCursor(QTextCursor(block));
            plain->centerCursor();
        }
    }
}

void rt_editor_set_font_size(void* target, int pt) {
    if (auto* editor = dynamic_cast<CodeEditor*>(widget(target))) editor->set_font_size(pt);
}

int rt_editor_font_size(void* target) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    return editor ? editor->font_size() : 11;
}

const char* rt_editor_context_text(void* target) {
    static thread_local QByteArray text;
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    text = editor ? editor->context_text().toUtf8() : QByteArray();
    return text.constData();
}

void rt_editor_set_completions(void* target, const char* words_nl) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    if (!editor) return;
    QStringList words = QString::fromUtf8(words_nl ? words_nl : "")
                            .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    editor->set_completions(words);
}

void rt_editor_clear_diagnostics(void* target) {
    if (auto* editor = dynamic_cast<CodeEditor*>(widget(target)))
        editor->clear_diagnostics();
}

void rt_editor_add_diagnostic(void* target, int line, const char* message, bool is_error) {
    if (auto* editor = dynamic_cast<CodeEditor*>(widget(target)))
        editor->add_diagnostic(line, QString::fromUtf8(message ? message : ""), is_error);
}

bool rt_editor_find_next(void* target, const char* query, bool case_sensitive) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    return editor && editor->find_next(QString::fromUtf8(query ? query : ""), case_sensitive);
}

int rt_editor_replace(void* target, const char* query, const char* replacement,
                      bool case_sensitive) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    return editor ? editor->replace_current(
                        QString::fromUtf8(query ? query : ""),
                        QString::fromUtf8(replacement ? replacement : ""),
                        case_sensitive)
                  : 0;
}

int rt_editor_replace_all(void* target, const char* query, const char* replacement,
                          bool case_sensitive) {
    auto* editor = dynamic_cast<CodeEditor*>(widget(target));
    return editor ? editor->replace_all(
                        QString::fromUtf8(query ? query : ""),
                        QString::fromUtf8(replacement ? replacement : ""),
                        case_sensitive)
                  : 0;
}

int rt_editor_on_text_changed(void* target, void* callback) {
    auto* editor = qobject_cast<QPlainTextEdit*>(widget(target));
    if (!editor || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(editor, &QPlainTextEdit::textChanged, editor, [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

int rt_editor_on_cursor_changed(void* target, void* callback) {
    auto* editor = qobject_cast<QPlainTextEdit*>(widget(target));
    if (!editor || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(editor, &QPlainTextEdit::cursorPositionChanged, editor, [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

void rt_terminal_send(void* target, const char* command) {
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    if (terminal) terminal->send_command(QString::fromUtf8(command ? command : ""));
}

const char* rt_terminal_output(void* target) {
    static thread_local QByteArray text;
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    text = terminal ? terminal->output_text().toUtf8() : QByteArray();
    return text.constData();
}

void rt_terminal_run_goscript(void* target, const char* path) {
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    if (terminal) terminal->run_goscript(QString::fromUtf8(path ? path : ""));
}

void rt_terminal_set_cwd(void* target, const char* path) {
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    if (terminal) terminal->set_cwd(QString::fromUtf8(path ? path : ""));
}

void rt_terminal_clear(void* target) {
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    if (terminal) terminal->clear_output();
}

void rt_terminal_interrupt(void* target) {
    auto* terminal = dynamic_cast<TerminalWidget*>(widget(target));
    if (terminal) terminal->interrupt();
}

void rt_checkbox_set_checked(void* target, bool checked) {
    if (auto* checkbox = qobject_cast<QCheckBox*>(widget(target)))
        checkbox->setChecked(checked);
}

bool rt_checkbox_is_checked(void* target) {
    auto* checkbox = qobject_cast<QCheckBox*>(widget(target));
    return checkbox && checkbox->isChecked();
}

int rt_combobox_add_item(void* target, const char* text) {
    auto* combo = qobject_cast<QComboBox*>(widget(target));
    if (!combo) return 0;
    combo->addItem(QString::fromUtf8(text ? text : ""));
    return 1;
}

int rt_combobox_current_index(void* target) {
    auto* combo = qobject_cast<QComboBox*>(widget(target));
    return combo ? combo->currentIndex() : -1;
}

void rt_combobox_set_current_index(void* target, int index) {
    if (auto* combo = qobject_cast<QComboBox*>(widget(target)))
        combo->setCurrentIndex(index);
}

int rt_combobox_on_changed(void* target, void* callback) {
    auto* combo = qobject_cast<QComboBox*>(widget(target));
    if (!combo || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                     combo, [callback](int) {
        invoke_callback(callback);
    });
    return 1;
}

void rt_slider_set_range(void* target, int minimum, int maximum) {
    if (auto* slider = qobject_cast<QSlider*>(widget(target)))
        slider->setRange(minimum, maximum);
}

void rt_slider_set_value(void* target, int value) {
    if (auto* slider = qobject_cast<QSlider*>(widget(target))) slider->setValue(value);
}

int rt_slider_value(void* target) {
    auto* slider = qobject_cast<QSlider*>(widget(target));
    return slider ? slider->value() : 0;
}

void rt_progress_set_range(void* target, int minimum, int maximum) {
    if (auto* progress = qobject_cast<QProgressBar*>(widget(target)))
        progress->setRange(minimum, maximum);
}

void rt_progress_set_value(void* target, int value) {
    if (auto* progress = qobject_cast<QProgressBar*>(widget(target)))
        progress->setValue(value);
}

int rt_button_on_click(void* target, void* callback) {
    auto* button = qobject_cast<QPushButton*>(widget(target));
    if (!button || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(button, &QPushButton::clicked, button, [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

int rt_checkbox_on_toggle(void* target, void* callback) {
    auto* checkbox = qobject_cast<QCheckBox*>(widget(target));
    if (!checkbox || !callback || !module_api || !module_api->invoke_callback) return 0;
    QObject::connect(checkbox, &QCheckBox::toggled, checkbox, [callback](bool) {
        invoke_callback(callback);
    });
    return 1;
}

int rt_button_click(void* target) {
    auto* button = qobject_cast<QPushButton*>(widget(target));
    if (!button) return 0;
    button->click();
    return 1;
}

int rt_shortcut_new(void* target, const char* sequence, void* callback) {
    QWidget* host = widget(target);
    if (!host || !sequence || !callback || !module_api || !module_api->invoke_callback)
        return 0;
    auto* sc = new QShortcut(QKeySequence(QString::fromUtf8(sequence)), host);
    sc->setContext(Qt::WindowShortcut);
    QObject::connect(sc, &QShortcut::activated, host, [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

int rt_widget_set_gcss(void* target, const char* source) {
    return set_gcss(widget(target), source);
}

int rt_application_set_gcss(const char* source) {
    return set_application_gcss(source);
}

int rt_gcss_load_file(const char* path) {
    QFile file(QString::fromUtf8(path ? path : ""));
    if (!application() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) return 0;
    QByteArray source = file.readAll();
    return set_application_gcss(source.constData());
}

int rt_timer_after(int milliseconds, void* callback) {
    if (!application() || milliseconds < 0 || !callback) return 0;
    QTimer::singleShot(milliseconds, application(), [callback]() {
        invoke_callback(callback);
    });
    return 1;
}

const char* rt_open_file_dialog(const char* title, const char* filter) {
    static thread_local QByteArray selected;
    if (!application()) return "";
    selected = QFileDialog::getOpenFileName(
        nullptr, QString::fromUtf8(title ? title : ""),
        QString(), QString::fromUtf8(filter ? filter : "")).toUtf8();
    return selected.constData();
}

const char* rt_save_file_dialog(const char* title, const char* filter) {
    static thread_local QByteArray selected;
    if (!application()) return "";
    selected = QFileDialog::getSaveFileName(
        nullptr, QString::fromUtf8(title ? title : ""),
        QString(), QString::fromUtf8(filter ? filter : "")).toUtf8();
    return selected.constData();
}

const char* rt_open_directory_dialog(const char* title) {
    static thread_local QByteArray selected;
    if (!application()) return "";
    selected = QFileDialog::getExistingDirectory(
        nullptr, QString::fromUtf8(title ? title : "")).toUtf8();
    return selected.constData();
}

void rt_message_info(const char* title, const char* text) {
    if (application()) QMessageBox::information(
        nullptr, QString::fromUtf8(title ? title : ""),
        QString::fromUtf8(text ? text : ""));
}

int rt_message_confirm(const char* title, const char* text) {
    if (!application()) return 0;
    auto btn = QMessageBox::question(
        nullptr,
        QString::fromUtf8(title ? title : ""),
        QString::fromUtf8(text ? text : ""),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::Yes);
    if (btn == QMessageBox::Yes) return 1;
    if (btn == QMessageBox::No) return 0;
    return 2;
}

const char* rt_prompt_text(const char* title, const char* label, const char* initial) {
    static thread_local QByteArray result;
    if (!application()) return "";
    bool ok = false;
    QString text = QInputDialog::getText(
        nullptr,
        QString::fromUtf8(title ? title : ""),
        QString::fromUtf8(label ? label : ""),
        QLineEdit::Normal,
        QString::fromUtf8(initial ? initial : ""),
        &ok);
    result = ok ? text.toUtf8() : QByteArray();
    return result.constData();
}

const char* rt_list_dir_entries(const char* path) {
    static thread_local QByteArray result;
    QDir dir(QString::fromUtf8(path ? path : "."));
    if (!dir.exists()) {
        result.clear();
        return result.constData();
    }
    const QFileInfoList entries = dir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::AllEntries,
        QDir::DirsFirst | QDir::IgnoreCase | QDir::Name);
    QString out;
    for (const QFileInfo& info : entries) {
        out += info.isDir() ? QStringLiteral("D\t") : QStringLiteral("F\t");
        out += info.fileName() + QLatin1Char('\t') + info.absoluteFilePath() + QLatin1Char('\n');
    }
    result = out.toUtf8();
    return result.constData();
}

bool rt_is_dir(const char* path) {
    return QFileInfo(QString::fromUtf8(path ? path : "")).isDir();
}

const char* rt_path_name(const char* path) {
    static thread_local QByteArray result;
    result = QFileInfo(QString::fromUtf8(path ? path : "")).fileName().toUtf8();
    return result.constData();
}

const char* rt_parent_dir(const char* path) {
    static thread_local QByteArray result;
    result = QFileInfo(QString::fromUtf8(path ? path : "")).absolutePath().toUtf8();
    return result.constData();
}

bool rt_create_dir(const char* path) {
    return QDir().mkpath(QString::fromUtf8(path ? path : ""));
}

bool rt_rename_path(const char* old_path, const char* new_path) {
    return QFile::rename(QString::fromUtf8(old_path ? old_path : ""),
                         QString::fromUtf8(new_path ? new_path : ""));
}

bool rt_delete_path(const char* path) {
    const QString target = QString::fromUtf8(path ? path : "");
    QFileInfo info(target);
    if (!info.exists()) return false;
    if (info.isDir()) return QDir(target).removeRecursively();
    return QFile::remove(target);
}

const char* rt_gd_executable() {
    static thread_local QByteArray result;
    QString exe = QCoreApplication::applicationFilePath();
    if (exe.isEmpty() || !QFileInfo::exists(exe)) exe = QStringLiteral("gd");
    result = exe.toUtf8();
    return result.constData();
}

const char* rt_run_capture(const char* program, const char* args_nl, const char* cwd) {
    static thread_local QByteArray output;
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    if (cwd && cwd[0]) proc.setWorkingDirectory(QString::fromUtf8(cwd));
    const QStringList args = QString::fromUtf8(args_nl ? args_nl : "")
                                 .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    proc.start(QString::fromUtf8(program ? program : ""), args);
    if (!proc.waitForStarted(2000)) {
        last_process_exit_code = -1;
        output = proc.errorString().toUtf8();
        return output.constData();
    }
    if (!proc.waitForFinished(10000)) {
        proc.kill();
        proc.waitForFinished(1000);
        last_process_exit_code = -2;
        output = proc.readAll() + "\n[timeout]";
        return output.constData();
    }
    last_process_exit_code = proc.exitStatus() == QProcess::NormalExit ? proc.exitCode() : -1;
    output = proc.readAll();
    return output.constData();
}

int rt_last_exit_code() {
    return last_process_exit_code;
}

template <typename Function>
bool register_function(const GsModuleAPI* api, void* context,
                       const char* name, Function function,
                       GsType return_type,
                       std::initializer_list<GsType> arguments) {
    return api->register_function(
        context, name, reinterpret_cast<void*>(function), return_type,
        arguments.size(), arguments.size() ? arguments.begin() : nullptr) != 0;
}

template <typename Function, size_t Count>
bool register_function(const GsModuleAPI* api, void* context,
                       const char* name, Function function,
                       GsType return_type, const GsType (&arguments)[Count]) {
    return api->register_function(context, name, reinterpret_cast<void*>(function),
                                  return_type, Count, arguments) != 0;
}

template <typename Function>
bool register_zero_arg(const GsModuleAPI* api, void* context,
                       const char* name, Function function, GsType return_type) {
    return api->register_function(context, name, reinterpret_cast<void*>(function),
                                  return_type, 0, nullptr) != 0;
}

} // namespace

extern "C" int goscript_module_init(const GsModuleAPI* api, void* context) {
    if (!api || api->abi_version != GOSCRIPT_MODULE_ABI_VERSION ||
        api->struct_size < sizeof(GsModuleAPI) || !api->register_function ||
        !api->invoke_callback) return 1;
    module_api = api;
    module_context = context;

    const GsType ptr[] = {GS_TYPE_POINTER};
    const GsType ptr_string[] = {GS_TYPE_POINTER, GS_TYPE_STRING};
    const GsType ptr_int[] = {GS_TYPE_POINTER, GS_TYPE_INT32};
    const GsType ptr_bool[] = {GS_TYPE_POINTER, GS_TYPE_BOOL};
    const GsType ptr_bool_int[] = {
        GS_TYPE_POINTER, GS_TYPE_BOOL, GS_TYPE_INT32
    };
    const GsType ptr_two_int[] = {GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_INT32};
    const GsType ptr_four_int[] = {
        GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_INT32, GS_TYPE_INT32, GS_TYPE_INT32
    };
    const GsType string_int_int[] = {
        GS_TYPE_STRING, GS_TYPE_INT32, GS_TYPE_INT32
    };
    const GsType callback[] = {GS_TYPE_POINTER, GS_TYPE_CALLBACK};
    const GsType callback_after_int[] = {GS_TYPE_INT32, GS_TYPE_CALLBACK};
    const GsType ptr_ptr[] = {GS_TYPE_POINTER, GS_TYPE_POINTER};
    bool ok = true;

#define REG(name, fn, ret, ...) \
    ok = register_function(api, context, name, fn, ret, __VA_ARGS__) && ok
#define REG0(name, fn, ret) \
    ok = register_zero_arg(api, context, name, fn, ret) && ok

    REG0("rt_application_new", rt_application_new, GS_TYPE_POINTER);
    REG0("rt_application_exec", rt_application_exec, GS_TYPE_INT32);
    REG0("rt_application_quit", rt_application_quit, GS_TYPE_VOID);
    REG0("rt_process_events", rt_process_events, GS_TYPE_VOID);
    REG("rt_window_new", rt_window_new, GS_TYPE_POINTER, string_int_int);
    REG("rt_window_set_title", rt_window_set_title, GS_TYPE_VOID, ptr_string);
    REG("rt_window_set_icon", rt_window_set_icon, GS_TYPE_VOID, ptr_string);
    REG0("rt_widget_new", rt_widget_new, GS_TYPE_POINTER);
    REG("rt_label_new", rt_label_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG("rt_button_new", rt_button_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG("rt_line_edit_new", rt_line_edit_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG("rt_text_edit_new", rt_text_edit_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG("rt_code_editor_new", rt_code_editor_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG0("rt_terminal_new", rt_terminal_new, GS_TYPE_POINTER);
    REG("rt_checkbox_new", rt_checkbox_new, GS_TYPE_POINTER, {GS_TYPE_STRING});
    REG0("rt_combobox_new", rt_combobox_new, GS_TYPE_POINTER);
    REG("rt_slider_new", rt_slider_new, GS_TYPE_POINTER, {GS_TYPE_BOOL});
    REG0("rt_progress_new", rt_progress_new, GS_TYPE_POINTER);
    REG0("rt_scroll_area_new", rt_scroll_area_new, GS_TYPE_POINTER);

    REG("rt_splitter_new", rt_splitter_new, GS_TYPE_POINTER, {GS_TYPE_BOOL});
    REG("rt_splitter_add", rt_splitter_add, GS_TYPE_INT32, ptr_ptr);
    REG("rt_splitter_set_sizes", rt_splitter_set_sizes, GS_TYPE_VOID, ptr_two_int);
    REG("rt_splitter_set_stretch", rt_splitter_set_stretch, GS_TYPE_VOID, ptr_two_int);

    REG0("rt_tab_widget_new", rt_tab_widget_new, GS_TYPE_POINTER);
    REG("rt_tab_add", rt_tab_add, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_POINTER, GS_TYPE_STRING});
    REG("rt_tab_remove", rt_tab_remove, GS_TYPE_VOID, ptr_int);
    REG("rt_tab_count", rt_tab_count, GS_TYPE_INT32, ptr);
    REG("rt_tab_current_index", rt_tab_current_index, GS_TYPE_INT32, ptr);
    REG("rt_tab_set_current_index", rt_tab_set_current_index, GS_TYPE_VOID, ptr_int);
    REG("rt_tab_set_title", rt_tab_set_title, GS_TYPE_VOID,
        {GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_STRING});
    REG("rt_tab_set_tooltip", rt_tab_set_tooltip, GS_TYPE_VOID,
        {GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_STRING});
    REG("rt_tab_set_closable", rt_tab_set_closable, GS_TYPE_VOID, ptr_bool);
    REG("rt_tab_last_close_index", rt_tab_last_close_index, GS_TYPE_INT32, ptr);
    REG("rt_tab_on_changed", rt_tab_on_changed, GS_TYPE_INT32, callback);
    REG("rt_tab_on_close_requested", rt_tab_on_close_requested, GS_TYPE_INT32, callback);

    REG0("rt_tree_widget_new", rt_tree_widget_new, GS_TYPE_POINTER);
    REG("rt_tree_clear", rt_tree_clear, GS_TYPE_VOID, ptr);
    REG("rt_tree_add_root", rt_tree_add_root, GS_TYPE_POINTER,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_tree_add_child", rt_tree_add_child, GS_TYPE_POINTER,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_tree_item_set_icon_type", rt_tree_item_set_icon_type, GS_TYPE_VOID, ptr_bool);
    REG("rt_tree_expand_item", rt_tree_expand_item, GS_TYPE_VOID, ptr_ptr);
    REG("rt_tree_selected_data", rt_tree_selected_data, GS_TYPE_STRING, ptr);
    REG("rt_tree_selected_label", rt_tree_selected_label, GS_TYPE_STRING, ptr);
    REG("rt_tree_on_item_clicked", rt_tree_on_item_clicked, GS_TYPE_INT32, callback);
    REG("rt_tree_on_item_double_clicked", rt_tree_on_item_double_clicked, GS_TYPE_INT32, callback);

    REG0("rt_list_widget_new", rt_list_widget_new, GS_TYPE_POINTER);
    REG("rt_list_clear", rt_list_clear, GS_TYPE_VOID, ptr);
    REG("rt_list_add_item", rt_list_add_item, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_list_selected_index", rt_list_selected_index, GS_TYPE_INT32, ptr);
    REG("rt_list_selected_data", rt_list_selected_data, GS_TYPE_STRING, ptr);
    REG("rt_list_on_item_clicked", rt_list_on_item_clicked, GS_TYPE_INT32, callback);
    REG("rt_list_on_item_activated", rt_list_on_item_activated, GS_TYPE_INT32, callback);

    REG0("rt_vbox_new", rt_vbox_new, GS_TYPE_POINTER);
    REG0("rt_hbox_new", rt_hbox_new, GS_TYPE_POINTER);
    REG0("rt_grid_new", rt_grid_new, GS_TYPE_POINTER);
    REG("rt_widget_set_layout", rt_widget_set_layout, GS_TYPE_INT32, ptr_ptr);
    REG("rt_layout_add", rt_layout_add, GS_TYPE_INT32, ptr_ptr);
    REG("rt_grid_add", rt_grid_add, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_INT32,
         GS_TYPE_INT32, GS_TYPE_INT32});
    REG("rt_layout_set_spacing", rt_layout_set_spacing, GS_TYPE_VOID, ptr_int);
    REG("rt_layout_set_margins", rt_layout_set_margins, GS_TYPE_VOID, ptr_four_int);
    REG("rt_scroll_set_widget", rt_scroll_set_widget, GS_TYPE_INT32, ptr_ptr);
    REG("rt_scroll_set_position", rt_scroll_set_position, GS_TYPE_VOID, ptr_bool_int);
    REG("rt_widget_show", rt_widget_show, GS_TYPE_VOID, ptr);
    REG("rt_widget_hide", rt_widget_hide, GS_TYPE_VOID, ptr);
    REG("rt_widget_close", rt_widget_close, GS_TYPE_VOID, ptr);
    REG("rt_widget_destroy", rt_widget_destroy, GS_TYPE_VOID, ptr);
    REG("rt_widget_set_visible", rt_widget_set_visible, GS_TYPE_VOID, ptr_bool);
    REG("rt_widget_is_visible", rt_widget_is_visible, GS_TYPE_BOOL, ptr);
    REG("rt_widget_set_focus", rt_widget_set_focus, GS_TYPE_VOID, ptr);
    REG("rt_widget_set_enabled", rt_widget_set_enabled, GS_TYPE_VOID, ptr_bool);
    REG("rt_widget_set_size", rt_widget_set_size, GS_TYPE_VOID, ptr_two_int);
    REG("rt_widget_set_min_size", rt_widget_set_min_size, GS_TYPE_VOID, ptr_two_int);
    REG("rt_widget_set_tooltip", rt_widget_set_tooltip, GS_TYPE_VOID, ptr_string);
    REG("rt_widget_set_name", rt_widget_set_name, GS_TYPE_VOID, ptr_string);
    REG("rt_widget_set_class", rt_widget_set_class, GS_TYPE_VOID, ptr_string);
    REG("rt_label_set_text", rt_label_set_text, GS_TYPE_VOID, ptr_string);
    REG("rt_button_set_text", rt_button_set_text, GS_TYPE_VOID, ptr_string);
    REG("rt_line_edit_set_text", rt_line_edit_set_text, GS_TYPE_VOID, ptr_string);
    REG("rt_line_edit_set_placeholder", rt_line_edit_set_placeholder, GS_TYPE_VOID, ptr_string);
    REG("rt_line_edit_text", rt_line_edit_text, GS_TYPE_STRING, ptr);
    REG("rt_line_edit_on_return", rt_line_edit_on_return, GS_TYPE_INT32, callback);
    REG("rt_line_edit_on_changed", rt_line_edit_on_changed, GS_TYPE_INT32, callback);
    REG("rt_text_edit_set_text", rt_text_edit_set_text, GS_TYPE_VOID, ptr_string);
    REG("rt_text_edit_text", rt_text_edit_text, GS_TYPE_STRING, ptr);
    REG("rt_text_edit_set_read_only", rt_text_edit_set_read_only, GS_TYPE_VOID, ptr_bool);

    REG("rt_editor_insert_text", rt_editor_insert_text, GS_TYPE_VOID, ptr_string);
    REG("rt_editor_undo", rt_editor_undo, GS_TYPE_VOID, ptr);
    REG("rt_editor_redo", rt_editor_redo, GS_TYPE_VOID, ptr);
    REG("rt_editor_is_modified", rt_editor_is_modified, GS_TYPE_BOOL, ptr);
    REG("rt_editor_set_modified", rt_editor_set_modified, GS_TYPE_VOID, ptr_bool);
    REG("rt_editor_cursor_line", rt_editor_cursor_line, GS_TYPE_INT32, ptr);
    REG("rt_editor_cursor_column", rt_editor_cursor_column, GS_TYPE_INT32, ptr);
    REG("rt_editor_goto_line", rt_editor_goto_line, GS_TYPE_VOID, ptr_int);
    REG("rt_editor_set_font_size", rt_editor_set_font_size, GS_TYPE_VOID, ptr_int);
    REG("rt_editor_font_size", rt_editor_font_size, GS_TYPE_INT32, ptr);
    REG("rt_editor_context_text", rt_editor_context_text, GS_TYPE_STRING, ptr);
    REG("rt_editor_set_completions", rt_editor_set_completions, GS_TYPE_VOID, ptr_string);
    REG("rt_editor_clear_diagnostics", rt_editor_clear_diagnostics, GS_TYPE_VOID, ptr);
    REG("rt_editor_add_diagnostic", rt_editor_add_diagnostic, GS_TYPE_VOID,
        {GS_TYPE_POINTER, GS_TYPE_INT32, GS_TYPE_STRING, GS_TYPE_BOOL});
    REG("rt_editor_find_next", rt_editor_find_next, GS_TYPE_BOOL,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_BOOL});
    REG("rt_editor_replace", rt_editor_replace, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_STRING, GS_TYPE_BOOL});
    REG("rt_editor_replace_all", rt_editor_replace_all, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_STRING, GS_TYPE_BOOL});
    REG("rt_editor_on_text_changed", rt_editor_on_text_changed, GS_TYPE_INT32, callback);
    REG("rt_editor_on_cursor_changed", rt_editor_on_cursor_changed, GS_TYPE_INT32, callback);

    REG("rt_terminal_send", rt_terminal_send, GS_TYPE_VOID, ptr_string);
    REG("rt_terminal_output", rt_terminal_output, GS_TYPE_STRING, ptr);
    REG("rt_terminal_run_goscript", rt_terminal_run_goscript, GS_TYPE_VOID, ptr_string);
    REG("rt_terminal_set_cwd", rt_terminal_set_cwd, GS_TYPE_VOID, ptr_string);
    REG("rt_terminal_clear", rt_terminal_clear, GS_TYPE_VOID, ptr);
    REG("rt_terminal_interrupt", rt_terminal_interrupt, GS_TYPE_VOID, ptr);

    REG("rt_checkbox_set_checked", rt_checkbox_set_checked, GS_TYPE_VOID, ptr_bool);
    REG("rt_checkbox_is_checked", rt_checkbox_is_checked, GS_TYPE_BOOL, ptr);
    REG("rt_combobox_add_item", rt_combobox_add_item, GS_TYPE_INT32, ptr_string);
    REG("rt_combobox_current_index", rt_combobox_current_index, GS_TYPE_INT32, ptr);
    REG("rt_combobox_set_current_index", rt_combobox_set_current_index, GS_TYPE_VOID, ptr_int);
    REG("rt_combobox_on_changed", rt_combobox_on_changed, GS_TYPE_INT32, callback);
    REG("rt_slider_set_range", rt_slider_set_range, GS_TYPE_VOID, ptr_two_int);
    REG("rt_slider_set_value", rt_slider_set_value, GS_TYPE_VOID, ptr_int);
    REG("rt_slider_value", rt_slider_value, GS_TYPE_INT32, ptr);
    REG("rt_progress_set_range", rt_progress_set_range, GS_TYPE_VOID, ptr_two_int);
    REG("rt_progress_set_value", rt_progress_set_value, GS_TYPE_VOID, ptr_int);
    REG("rt_button_on_click", rt_button_on_click, GS_TYPE_INT32, callback);
    REG("rt_checkbox_on_toggle", rt_checkbox_on_toggle, GS_TYPE_INT32, callback);
    REG("rt_button_click", rt_button_click, GS_TYPE_INT32, ptr);
    REG("rt_shortcut_new", rt_shortcut_new, GS_TYPE_INT32,
        {GS_TYPE_POINTER, GS_TYPE_STRING, GS_TYPE_CALLBACK});
    REG("rt_widget_set_gcss", rt_widget_set_gcss, GS_TYPE_INT32, ptr_string);
    REG("rt_application_set_gcss", rt_application_set_gcss, GS_TYPE_INT32,
        {GS_TYPE_STRING});
    REG("rt_gcss_load_file", rt_gcss_load_file, GS_TYPE_INT32, {GS_TYPE_STRING});
    REG("rt_timer_after", rt_timer_after, GS_TYPE_INT32, callback_after_int);
    REG("rt_open_file_dialog", rt_open_file_dialog, GS_TYPE_STRING,
        {GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_save_file_dialog", rt_save_file_dialog, GS_TYPE_STRING,
        {GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_open_directory_dialog", rt_open_directory_dialog, GS_TYPE_STRING,
        {GS_TYPE_STRING});
    REG("rt_message_info", rt_message_info, GS_TYPE_VOID,
        {GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_message_confirm", rt_message_confirm, GS_TYPE_INT32,
        {GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_prompt_text", rt_prompt_text, GS_TYPE_STRING,
        {GS_TYPE_STRING, GS_TYPE_STRING, GS_TYPE_STRING});

    REG("rt_list_dir_entries", rt_list_dir_entries, GS_TYPE_STRING, {GS_TYPE_STRING});
    REG("rt_is_dir", rt_is_dir, GS_TYPE_BOOL, {GS_TYPE_STRING});
    REG("rt_path_name", rt_path_name, GS_TYPE_STRING, {GS_TYPE_STRING});
    REG("rt_parent_dir", rt_parent_dir, GS_TYPE_STRING, {GS_TYPE_STRING});
    REG("rt_create_dir", rt_create_dir, GS_TYPE_BOOL, {GS_TYPE_STRING});
    REG("rt_rename_path", rt_rename_path, GS_TYPE_BOOL, {GS_TYPE_STRING, GS_TYPE_STRING});
    REG("rt_delete_path", rt_delete_path, GS_TYPE_BOOL, {GS_TYPE_STRING});
    REG0("rt_gd_executable", rt_gd_executable, GS_TYPE_STRING);
    REG("rt_run_capture", rt_run_capture, GS_TYPE_STRING,
        {GS_TYPE_STRING, GS_TYPE_STRING, GS_TYPE_STRING});
    REG0("rt_last_exit_code", rt_last_exit_code, GS_TYPE_INT32);

#undef REG
#undef REG0
    return ok ? 0 : 1;
}
