#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "dialogs.h"
#include "language.h"
#include "pagebuilder.h"
#include "readerwindow.h"
#include "textparser.h"
#include "webview.h"

#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHeaderView>
#include <QImageReader>
#include <QInputDialog>
#include <QMessageBox>
#include <QSaveFile>

namespace {

constexpr int PreviewSize = 160;
constexpr int PositionSaveDelay = 2000;

void showColor(QPushButton *button, const QString &color)
{
    QPixmap swatch(button->iconSize());
    swatch.fill(QColor(color));
    button->setIcon(swatch);
    button->setText(color);
}

bool writeFile(const QString &path, const QByteArray &data, QString *error)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
        if (file.commit())
            return true;
    }
    *error = file.errorString();
    return false;
}

QString progressText(const ReadingPosition &position)
{
    if (position.finished)
        return QStringLiteral("100%");
    if (position.progress < 0.0)
        return QStringLiteral("—");
    // 100% is only for finished books.
    return QStringLiteral("%1%").arg(qMin(int(position.progress * 100), 99));
}

} // namespace

MainWindow::MainWindow(Settings &settings, Language &language, const BackgroundStore &backgrounds,
                       bool imagesEditable)
    : ui(std::make_unique<Ui::MainWindow>())
    , m_settings(settings)
    , m_language(language)
    , m_backgrounds(backgrounds)
    , m_imagesEditable(imagesEditable)
    , m_imageDir(QDir::homePath())
{
    ui->setupUi(this);
    ui->previewLabel->setFrameShape(QFrame::StyledPanel);
    ui->chooseImageButton->setEnabled(m_imagesEditable);
    createLanguageButtons();

    bindColor(ui->backgroundColorButton, &Profile::backgroundColor);
    bindColor(ui->textColorButton, &Profile::textColor);
    bindColor(ui->headerColorButton, &Profile::headerColor);
    bindColor(ui->quoteColorButton, &Profile::quoteColor);
    bindColor(ui->highlightColorButton, &Profile::highlightColor);
    bindColor(ui->overlayColorButton, &Profile::overlayColor);
    connect(ui->overlayCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.active().overlayEnabled = checked;
        showProfile();
        save();
    });
    connect(ui->overlayOpacitySpin, &QSpinBox::valueChanged, this, [this](int value) {
        m_settings.active().overlayOpacity = value;
        updateResetButtons();
        save();
    });
    bindSize(ui->textSizeSpin, &Profile::textFontSize);
    bindSize(ui->headerSizeSpin, &Profile::headerFontSize);
    bindSize(ui->subheaderSizeSpin, &Profile::subheaderFontSize);
    bindSize(ui->quoteSizeSpin, &Profile::quoteFontSize);
    bindCheck(ui->headerShadowCheck, &Profile::headerShadow);
    bindCheck(ui->textShadowCheck, &Profile::textShadow);

    connect(ui->resetColorsButton, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(
            this, tr("Reset colors"),
            tr("Reset all colors of the profile “%1” to the defaults?").arg(m_settings.active().name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
        m_settings.active().copyColors(m_settings.defaults());
        save();
        showProfile();
    });
    connect(ui->resetSizesButton, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(
            this, tr("Reset font sizes"),
            tr("Reset all font sizes of the profile “%1” to the defaults?").arg(m_settings.active().name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
        m_settings.active().copySizes(m_settings.defaults());
        save();
        showProfile();
    });

    connect(ui->profileCombo, &QComboBox::activated, this, [this](int index) {
        m_settings.setActiveIndex(index);
        save();
        showProfile();
    });
    connect(ui->newProfileButton, &QPushButton::clicked, this, &MainWindow::createProfile);
    connect(ui->renameProfileButton, &QPushButton::clicked, this, &MainWindow::renameProfile);
    connect(ui->deleteProfileButton, &QPushButton::clicked, this, &MainWindow::deleteProfile);
    connect(ui->chooseImageButton, &QPushButton::clicked, this, &MainWindow::chooseImage);
    connect(ui->removeImageButton, &QPushButton::clicked, this, &MainWindow::removeImage);
    connect(ui->chooseBookButton, &QPushButton::clicked, this, &MainWindow::chooseBook);
    // Not clicked(): screen readers change the state without a click.
    connect(ui->firstLineCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.setFirstLineAsHeader(checked);
        save();
    });
    connect(ui->applyProfileButton, &QPushButton::clicked, this, [this] {
        m_settings.applyActiveProfileOnce();
        showBookProfile();
    });
    connect(ui->attachProfileButton, &QPushButton::clicked, this, [this] {
        // See showBookProfile(): the button detaches what is already attached.
        if (m_settings.attachedProfile() == m_settings.active().name)
            m_settings.detachProfile();
        else
            m_settings.attachActiveProfile();
        save();
        showBookProfile();
    });
    connect(ui->readButton, &QPushButton::clicked, this, &MainWindow::read);

    ui->libraryTree->header()->setStretchLastSection(false);
    ui->libraryTree->header()->setSectionsMovable(false);
    ui->libraryTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->libraryTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    // Not currentItemChanged(): it is also emitted when the list just gets focus.
    connect(ui->libraryTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::selectBook);
    // A double click or Enter. Queued, because opening a book may refill the list.
    connect(ui->libraryTree, &QTreeWidget::itemActivated, this, [this] {
        if (canRead())
            read();
    }, Qt::QueuedConnection);
    connect(ui->addBooksButton, &QPushButton::clicked, this, &MainWindow::addBooks);
    connect(ui->deleteBookButton, &QPushButton::clicked, this, &MainWindow::deleteBook);

    m_positionTimer.setSingleShot(true);
    m_positionTimer.setInterval(PositionSaveDelay);
    connect(&m_positionTimer, &QTimer::timeout, this, &MainWindow::save);

    updateProfiles();
    showTexts();
}

MainWindow::~MainWindow()
{
    delete m_reader;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    closeReader();
    QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        showTexts();
    } else if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        // The user may have just edited styles.css in another program.
        m_settings.setDefaults(PageBuilder::loadDefaultProfile(m_settings.appDir()));
        updateResetButtons();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::createLanguageButtons()
{
    auto *group = new QButtonGroup(this); // exclusive by default
    for (const Language::Info &language : Language::supported()) {
        auto *button = new QPushButton(QIcon(QStringLiteral(":/flags/%1.png").arg(language.code)),
                                       language.name);
        button->setIconSize({30, 20});
        button->setCheckable(true);
        button->setChecked(language.code == m_language.current());
        group->addButton(button);
        ui->languageLayout->addWidget(button);
        // Not clicked(): screen readers change the state without a click.
        connect(button, &QPushButton::toggled, this, [this, code = language.code](bool checked) {
            if (!checked)
                return;
            m_settings.setLanguage(code);
            m_language.apply(code);
            save();
        });
    }
}

void MainWindow::showTexts()
{
    setWindowTitle(QStringLiteral("XReader ") + QCoreApplication::applicationVersion());
    if (!m_imagesEditable)
        ui->chooseImageButton->setToolTip(tr("The resources folder is not writable"));
    showProfile();
    showLibrary();
}

void MainWindow::bindColor(QPushButton *button, QString Profile::*field)
{
    connect(button, &QPushButton::clicked, this, [this, button, field] {
        const QColor color = Dialogs::pickColor(this, QColor(m_settings.active().*field));
        if (!color.isValid())
            return;
        m_settings.active().*field = color.name();
        showColor(button, color.name());
        updateResetButtons();
        save();
    });
}

void MainWindow::bindSize(QDoubleSpinBox *spin, double Profile::*field)
{
    spin->setRange(Profile::MinFontSize, Profile::MaxFontSize);
    connect(spin, &QDoubleSpinBox::valueChanged, this, [this, field](double value) {
        m_settings.active().*field = value;
        updateResetButtons();
        save();
    });
}

void MainWindow::bindCheck(QCheckBox *check, bool Profile::*field)
{
    // Not clicked(): screen readers change the state without a click.
    connect(check, &QCheckBox::toggled, this, [this, field](bool checked) {
        m_settings.active().*field = checked;
        save();
    });
}

void MainWindow::updateProfiles()
{
    ui->profileCombo->clear();
    for (const Profile &profile : m_settings.profiles())
        ui->profileCombo->addItem(profile.name);
    ui->profileCombo->setCurrentIndex(m_settings.activeIndex());
    ui->deleteProfileButton->setEnabled(m_settings.profiles().size() > 1);
    showProfile();
}

void MainWindow::showProfile()
{
    const Profile &profile = m_settings.active();
    showColor(ui->backgroundColorButton, profile.backgroundColor);
    showColor(ui->textColorButton, profile.textColor);
    showColor(ui->headerColorButton, profile.headerColor);
    showColor(ui->quoteColorButton, profile.quoteColor);
    showColor(ui->highlightColorButton, profile.highlightColor);

    showColor(ui->overlayColorButton, profile.overlayColor);
    {
        const QSignalBlocker checkBlocker(ui->overlayCheck); // showing is not editing
        const QSignalBlocker spinBlocker(ui->overlayOpacitySpin);
        ui->overlayCheck->setChecked(profile.overlayEnabled);
        ui->overlayOpacitySpin->setValue(profile.overlayOpacity);
    }
    ui->overlayColorButton->setEnabled(profile.overlayEnabled);
    ui->overlayOpacitySpin->setEnabled(profile.overlayEnabled);

    const auto showSize = [](QDoubleSpinBox *spin, double value) {
        const QSignalBlocker blocker(spin); // showing is not editing
        spin->setValue(value);
    };
    showSize(ui->textSizeSpin, profile.textFontSize);
    showSize(ui->headerSizeSpin, profile.headerFontSize);
    showSize(ui->subheaderSizeSpin, profile.subheaderFontSize);
    showSize(ui->quoteSizeSpin, profile.quoteFontSize);

    const auto showCheck = [](QCheckBox *check, bool value) {
        const QSignalBlocker blocker(check); // showing is not editing
        check->setChecked(value);
    };
    showCheck(ui->headerShadowCheck, profile.headerShadow);
    showCheck(ui->textShadowCheck, profile.textShadow);
    updateResetButtons();
    showPreview();
    showBookProfile(); // depends on the active profile
}

void MainWindow::updateResetButtons()
{
    ui->resetColorsButton->setEnabled(!m_settings.active().hasColorsOf(m_settings.defaults()));
    ui->resetSizesButton->setEnabled(!m_settings.active().hasSizesOf(m_settings.defaults()));
}

void MainWindow::showPreview()
{
    const QString image = m_settings.active().backgroundImage;
    ui->removeImageButton->setEnabled(m_imagesEditable && !image.isEmpty());
    if (image.isEmpty()) {
        ui->previewLabel->setText(tr("Not selected"));
        return;
    }

    QImageReader reader(m_backgrounds.absolutePath(image));
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const qreal ratio = devicePixelRatioF();
    const QSize limit = QSize(PreviewSize, PreviewSize) * ratio;
    const QSize size = reader.size();
    if (size.width() > limit.width() || size.height() > limit.height())
        reader.setScaledSize(size.scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}));

    QPixmap pixmap = QPixmap::fromImageReader(&reader);
    if (pixmap.isNull()) {
        ui->previewLabel->setText(tr("Cannot open the image"));
        return;
    }
    pixmap.setDevicePixelRatio(ratio);
    ui->previewLabel->setPixmap(pixmap);
}

void MainWindow::showLibrary()
{
    {
        const QSignalBlocker blocker(ui->libraryTree); // showing is not selecting
        ui->libraryTree->clear();
        const QString current = m_settings.currentBook();
        for (const Book &book : m_settings.books()) {
            const QFileInfo info(book.path);
            auto *item = new QTreeWidgetItem(ui->libraryTree);
            item->setData(0, Qt::UserRole, book.path);
            item->setToolTip(0, QDir::toNativeSeparators(book.path));
            item->setText(1, progressText(book.position));
            item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            if (info.isFile()) {
                item->setText(0, info.completeBaseName());
            } else {
                item->setText(0, tr("%1 (file not found)").arg(info.completeBaseName()));
                const QBrush gray = palette().brush(QPalette::Disabled, QPalette::Text);
                item->setForeground(0, gray);
                item->setForeground(1, gray);
            }
            if (book.path.compare(current, Qt::CaseInsensitive) == 0)
                ui->libraryTree->setCurrentItem(item);
        }
    }
    showBook();
}

bool MainWindow::canRead() const
{
    const QString book = m_settings.currentBook();
    return !book.isEmpty() && QFileInfo(book).isFile();
}

void MainWindow::showBook()
{
    const QString book = m_settings.currentBook();
    const bool exists = canRead();
    if (book.isEmpty())
        ui->bookLabel->setText(tr("No file selected"));
    else if (!exists)
        ui->bookLabel->setText(tr("%1 (file not found)").arg(QDir::toNativeSeparators(book)));
    else
        ui->bookLabel->setText(QDir::toNativeSeparators(book));

    ui->readButton->setEnabled(exists);
    ui->firstLineCheck->setEnabled(exists);
    {
        const QSignalBlocker blocker(ui->firstLineCheck); // showing is not editing
        ui->firstLineCheck->setChecked(m_settings.firstLineAsHeader());
    }
    showBookProfile();
    ui->deleteBookButton->setEnabled(m_settings.hasBook(book));
}

void MainWindow::showBookProfile()
{
    const QString active = m_settings.active().name;
    const QString attached = m_settings.attachedProfile();
    const QString used = m_settings.readingProfile().name;
    if (m_settings.currentBook().isEmpty())
        ui->bookProfileLabel->clear();
    else if (m_settings.isProfileAppliedOnce())
        ui->bookProfileLabel->setText(tr("Profile: %1 (this time only)").arg(used));
    else if (attached.isEmpty())
        ui->bookProfileLabel->setText(tr("Profile: %1 (current)").arg(used));
    else
        ui->bookProfileLabel->setText(tr("Profile: %1").arg(used));

    const bool exists = canRead();
    ui->applyProfileButton->setEnabled(exists && used != active);
    ui->attachProfileButton->setEnabled(exists);
    if (attached == active) {
        ui->attachProfileButton->setText(tr("Detach"));
        ui->attachProfileButton->setToolTip(tr("Open this book with whatever profile is current"));
    } else {
        ui->attachProfileButton->setText(tr("Attach current"));
        ui->attachProfileButton->setToolTip(tr("Always open this book with the current profile"));
    }
}

void MainWindow::createProfile()
{
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("New profile"), tr("Name (settings are copied from the current profile):"),
        QLineEdit::Normal, m_settings.uniqueProfileName(tr("Profile")), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (m_settings.hasProfile(name)) {
        QMessageBox::warning(this, windowTitle(), tr("The profile “%1” already exists.").arg(name));
        return;
    }
    Profile profile = m_settings.active();
    profile.name = name;
    // Every profile owns its image file.
    profile.backgroundImage = m_imagesEditable ? m_backgrounds.duplicate(profile.backgroundImage)
                                               : QString();
    m_settings.addProfile(profile);
    save();
    updateProfiles();
}

void MainWindow::renameProfile()
{
    const QString oldName = m_settings.active().name;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename profile"), tr("New name:"),
                                               QLineEdit::Normal, oldName, &ok).trimmed();
    if (!ok || name.isEmpty() || name == oldName)
        return;
    if (m_settings.hasProfile(name)) {
        QMessageBox::warning(this, windowTitle(), tr("The profile “%1” already exists.").arg(name));
        return;
    }
    m_settings.renameActiveProfile(name);
    save();
    updateProfiles();
}

void MainWindow::deleteProfile()
{
    const auto answer = QMessageBox::question(
        this, tr("Delete profile"),
        tr("Delete the profile “%1” together with the copy of its background image?")
            .arg(m_settings.active().name));
    if (answer != QMessageBox::Yes)
        return;
    const QString image = m_settings.active().backgroundImage;
    const QStringList inUse = otherImages();
    m_settings.removeActiveProfile();
    save();
    if (m_imagesEditable)
        m_backgrounds.remove(image, inUse);
    updateProfiles();
}

void MainWindow::chooseImage()
{
    const QString file = Dialogs::pickFile(
        this, tr("Background image"), m_imageDir, tr("Images (*.jpg *.jpeg *.png)"));
    if (file.isEmpty())
        return;

    m_imageDir = QFileInfo(file).path();

    // A name typed by hand bypasses the filter of the dialog.
    static const QStringList suffixes{"jpg", "jpeg", "png"};
    QImageReader reader(file);
    reader.setDecideFormatFromContent(true);
    if (!suffixes.contains(QFileInfo(file).suffix().toLower()) || !reader.canRead()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("This file is not a JPG or PNG image:\n%1")
                                 .arg(QDir::toNativeSeparators(file)));
        return;
    }

    QString error;
    const QString image = m_backgrounds.replace(file, m_settings.active().backgroundImage,
                                                otherImages(), &error);
    if (image.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Cannot copy the image.\n%1").arg(error));
    } else {
        m_settings.active().backgroundImage = image;
        save();
    }
    showPreview();
}

void MainWindow::removeImage()
{
    const QString image = m_settings.active().backgroundImage;
    m_settings.active().backgroundImage.clear();
    save();
    m_backgrounds.remove(image, otherImages());
    showPreview();
}

QString MainWindow::bookDir() const
{
    const QString current = m_settings.currentBook();
    return current.isEmpty() ? m_settings.appDir() : QFileInfo(current).path();
}

void MainWindow::chooseBook()
{
    const QString file = Dialogs::pickFile(this, tr("Book"), bookDir(),
                                           tr("Text files (*.txt);;All files (*)"));
    if (file.isEmpty())
        return;
    m_settings.setCurrentBook(file);
    save();
    showLibrary();
}

void MainWindow::addBooks()
{
    const QStringList files = Dialogs::pickFiles(this, tr("Add books"), bookDir(),
                                                 tr("Text files (*.txt);;All files (*)"));
    if (files.isEmpty())
        return;
    m_settings.addBooks(files);
    save();
    showLibrary();
}

void MainWindow::selectBook()
{
    const QList<QTreeWidgetItem *> selected = ui->libraryTree->selectedItems();
    if (selected.isEmpty())
        return;
    m_settings.setCurrentBook(selected.first()->data(0, Qt::UserRole).toString());
    save();
    showBook();
}

void MainWindow::deleteBook()
{
    const QString book = m_settings.currentBook();
    const auto answer = QMessageBox::question(
        this, tr("Delete from the library"),
        tr("Delete the book “%1” and its reading progress from the library?\nThe book file itself will not be deleted.")
            .arg(QFileInfo(book).completeBaseName()));
    if (answer != QMessageBox::Yes)
        return;
    m_settings.removeBook(book);
    m_settings.setCurrentBook({});
    save();
    showLibrary();
}

bool MainWindow::loadTemplate(const QString &name, QString *text)
{
    const QString path = m_settings.appDir() + '/' + name;
    const QString builtIn = QStringLiteral(":/") + name;
    if (!QFile::exists(path) && QFile::copy(builtIn, path)) {
        // Files copied from the executable are read-only by default.
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser
                                        | QFile::WriteUser);
    }
    // On a write-protected drive the built-in template is used as is.
    QFile file(QFile::exists(path) ? path : builtIn);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, windowTitle(),
                              tr("Cannot read %1.\n%2")
                                  .arg(QDir::toNativeSeparators(path), file.errorString()));
        return false;
    }
    *text = TextParser::decode(file.readAll());
    return true;
}

void MainWindow::read()
{
    if (m_reader)
        return;

    QString error;
    if (!WebView::isAvailable(&error)) {
        QMessageBox::critical(this, windowTitle(), error);
        return;
    }

    QString css;
    QString container;
    if (!loadTemplate(QStringLiteral("styles.css"), &css)
        || !loadTemplate(QStringLiteral("container.html"), &container))
        return;

    const QString book = m_settings.currentBook();
    QFile file(book);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, windowTitle(),
                              tr("Cannot open the file.\n%1").arg(file.errorString()));
        showLibrary();
        return;
    }

    // A new book has a zero position; a finished one is read again from the beginning.
    ReadingPosition start = m_settings.position(book);
    if (start.finished)
        start = {};

    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const Profile profile = m_settings.readingProfile();
    const QString bookName = QFileInfo(book).completeBaseName();
    const ParsedText text = TextParser::parse(TextParser::decode(file.readAll()), bookName,
                                               m_settings.firstLineAsHeader());
    start.dropBlankLines(text.blankBlocks);
    const auto buildPage = [container, css, text](const Profile &profile) {
        return PageBuilder::buildPage(container, PageBuilder::applyProfile(css, profile), text);
    };
    m_reader = new ReaderWindow(bookName + QStringLiteral(" — XReader"),
                                buildPage(profile), QColor(profile.backgroundColor), m_settings.appDir(), start);
    QGuiApplication::restoreOverrideCursor();

    connect(m_reader, &ReaderWindow::positionChanged, this, [this, book](const ReadingPosition &position) {
        m_settings.setPosition(book, position);
        if (!m_positionTimer.isActive())
            m_positionTimer.start();
    });
    connect(m_reader, &ReaderWindow::exportRequested, this, [this, book, profile, buildPage] {
        exportBook(book, profile, buildPage);
    });
    connect(m_reader, &ReaderWindow::closed, this, &MainWindow::closeReader);
    connect(m_reader, &ReaderWindow::failed, this, [this](const QString &message) {
        if (!m_reader)
            return;
        closeReader();
        QMessageBox::critical(this, windowTitle(),
                              tr("Cannot show the book with WebView2.\n%1").arg(message));
    });

    m_settings.addBook(book);
    save();

    m_reader->show();
    hide();
}

void MainWindow::exportBook(const QString &book, const Profile &profile,
                            const std::function<QString(const Profile &)> &buildPage)
{
    const QFileInfo bookInfo(book);
    const QFileInfo image(m_backgrounds.absolutePath(profile.backgroundImage));
    const bool hasImage = !profile.backgroundImage.isEmpty() && image.isFile();

    QString page = (m_exportDir.isEmpty() ? bookInfo.path() : m_exportDir) + '/'
                   + bookInfo.completeBaseName() + QStringLiteral(".html");
    QString imageCopy;
    for (;;) {
        page = Dialogs::pickSaveFile(m_reader, tr("Export the book"), page,
                                     tr("Web pages (*.html *.htm)"));
        // The reader closes by itself if the browser crashes.
        if (page.isEmpty() || !m_reader)
            return;
        // Not setDefaultSuffix(): it takes the end of "Vol. 1" for a suffix.
        static const QStringList suffixes{"html", "htm"};
        if (!suffixes.contains(QFileInfo(page).suffix().toLower()))
            page += QStringLiteral(".html");

        const QFileInfo pageInfo(page);
        if (pageInfo.exists() && pageInfo == bookInfo) {
            QMessageBox::warning(m_reader, windowTitle(),
                                 tr("This is the file of the book itself. Choose another name."));
            continue;
        }

        // The image gets the name of the page.
        imageCopy = hasImage ? pageInfo.path() + '/' + pageInfo.completeBaseName() + '.' + image.suffix()
                             : QString();
        if (hasImage && QFileInfo(imageCopy) == image)
            imageCopy.clear(); // exported next to the original under its name

        QStringList existing;
        for (const QString &file : {page, imageCopy}) {
            if (!file.isEmpty() && QFileInfo::exists(file))
                existing.append(QDir::toNativeSeparators(file));
        }
        if (existing.isEmpty()
            || QMessageBox::question(m_reader, tr("Export the book"),
                                     tr("These files already exist. Overwrite them?\n%1")
                                         .arg(existing.join('\n')),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                   == QMessageBox::Yes)
            break;
    }
    if (!m_reader)
        return;
    m_exportDir = QFileInfo(page).path();

    Profile exported = profile;
    exported.backgroundImage = hasImage ? QFileInfo(page).completeBaseName() + '.' + image.suffix()
                                        : QString();

    QString error;
    bool done = true;
    if (!imageCopy.isEmpty()) {
        QFile source(image.filePath());
        done = source.open(QIODevice::ReadOnly);
        if (done)
            done = writeFile(imageCopy, source.readAll(), &error);
        else
            error = source.errorString();
    }
    done = done && writeFile(page, buildPage(exported).toUtf8(), &error);
    if (!done)
        QMessageBox::critical(m_reader, windowTitle(), tr("Cannot export the book.\n%1").arg(error));
}

void MainWindow::closeReader()
{
    if (!m_reader)
        return;
    ReaderWindow *reader = m_reader;
    m_reader.clear();
    // Show this window first: hiding the last visible one quits the application.
    show();
    activateWindow();
    reader->hide();
    reader->deleteLater();
    if (m_positionTimer.isActive()) {
        m_positionTimer.stop();
        save();
    }
    showLibrary();
}

void MainWindow::save()
{
    QString error;
    if (m_settings.save(&error)) {
        m_saveFailed = false;
        return;
    }
    // Do not repeat the message on every change.
    if (m_saveFailed)
        return;
    m_saveFailed = true;
    QWidget *parent = m_reader ? static_cast<QWidget *>(m_reader) : this;
    QMessageBox::warning(parent, windowTitle(),
                         tr("Cannot save the settings to the file\n%1\n%2")
                             .arg(QDir::toNativeSeparators(m_settings.filePath()), error));
}

QStringList MainWindow::otherImages() const
{
    QStringList images;
    for (int i = 0; i < m_settings.profiles().size(); ++i) {
        if (i != m_settings.activeIndex())
            images.append(m_settings.profiles().at(i).backgroundImage);
    }
    return images;
}
