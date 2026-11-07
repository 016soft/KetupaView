#include "video_preferences_page.h"

#include "video/mpv_config_location.h"
#include "video/video_formats.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

using ketupaview::ui::effectiveMpvConfigDirectory;
using ketupaview::ui::standardMpvConfigDirectory;

VideoPreferencesPage::VideoPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                           QString defaultConfigDirectory, QWidget *parent)
    : QWidget(parent)
    , defaultConfigDirectory_(defaultConfigDirectory.isEmpty() ? standardMpvConfigDirectory()
                                                               : std::move(defaultConfigDirectory))
{
    auto *layout = new QVBoxLayout(this);
    enablePlayback_ = new QCheckBox(tr("Play video files with the built-in mpv player"), this);
    enablePlayback_->setObjectName(QStringLiteral("enableVideoPlayback"));
    layout->addWidget(enablePlayback_);
    hideMediaControls_ = new QCheckBox(
        tr("Hide KetupaView's media controls while a video plays"), this);
    hideMediaControls_->setObjectName(QStringLiteral("hideMediaControlsDuringVideo"));
    hideMediaControls_->setToolTip(
        tr("Turn this on when your mpv configuration shows mpv's own on-screen controller "
           "(osc=yes), which the media controls would cover."));
    layout->addWidget(hideMediaControls_);
    if (!ketupaview::ui::videoPlaybackAvailable()) {
        auto *unavailable = new QLabel(
            tr("This build of KetupaView was made without libmpv, so videos cannot be played."),
            this);
        unavailable->setWordWrap(true);
        layout->addWidget(unavailable);
    }

    auto *configGroup = new QGroupBox(tr("mpv configuration"), this);
    auto *form = new QFormLayout(configGroup);
    form->setLabelAlignment(Qt::AlignLeft);
    configDirectory_ = new QLineEdit(configGroup);
    configDirectory_->setObjectName(QStringLiteral("mpvConfigDirectory"));
    configDirectory_->setPlaceholderText(QDir::toNativeSeparators(defaultConfigDirectory_));
    configDirectory_->setClearButtonEnabled(true);
    form->addRow(tr("Configuration folder"), configDirectory_);
    auto *buttonRow = new QHBoxLayout;
    browse_ = new QPushButton(tr("Browse…"), configGroup);
    browse_->setObjectName(QStringLiteral("browseMpvConfigDirectory"));
    useStandardFolder_ = new QPushButton(tr("Use mpv's own folder"), configGroup);
    useStandardFolder_->setObjectName(QStringLiteral("useStandardMpvConfigDirectory"));
    useStandardFolder_->setToolTip(QDir::toNativeSeparators(standardMpvConfigDirectory()));
    openFolder_ = new QPushButton(tr("Open folder"), configGroup);
    openFolder_->setObjectName(QStringLiteral("openMpvConfigDirectory"));
    buttonRow->addWidget(browse_);
    buttonRow->addWidget(useStandardFolder_);
    buttonRow->addWidget(openFolder_);
    buttonRow->addStretch(1);
    form->addRow(buttonRow);
    configStatus_ = new QLabel(configGroup);
    configStatus_->setObjectName(QStringLiteral("mpvConfigStatus"));
    configStatus_->setWordWrap(true);
    configStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(configStatus_);
    auto *help = new QLabel(
        tr("Leave the folder empty to use KetupaView's own mpv folder, which starts with a "
           "minimal configuration you can edit. KetupaView loads mpv.conf, input.conf, scripts "
           "and script-opts from the folder. Bindings in input.conf for keys that KetupaView "
           "uses are skipped, so its shortcuts keep working while a video plays; zoom, fit, "
           "rotate and flip apply to the video."),
        configGroup);
    help->setWordWrap(true);
    form->addRow(help);
    layout->addWidget(configGroup);
    layout->addStretch(1);

    connect(enablePlayback_, &QCheckBox::toggled, this, &VideoPreferencesPage::updateState);
    connect(configDirectory_, &QLineEdit::textChanged, this, &VideoPreferencesPage::updateState);
    connect(browse_, &QPushButton::clicked, this,
            &VideoPreferencesPage::browseForConfigDirectory);
    connect(useStandardFolder_, &QPushButton::clicked, this, [this] {
        configDirectory_->setText(QDir::toNativeSeparators(standardMpvConfigDirectory()));
    });
    connect(openFolder_, &QPushButton::clicked, this, &VideoPreferencesPage::openConfigDirectory);
    setPreferences(preferences);
}

void VideoPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    enablePlayback_->setChecked(preferences.enableVideoPlayback);
    hideMediaControls_->setChecked(preferences.hideMediaControlsDuringVideo);
    configDirectory_->setText(QDir::toNativeSeparators(preferences.mpvConfigDirectory));
    updateState();
}

void VideoPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.enableVideoPlayback = enablePlayback_->isChecked();
    preferences.hideMediaControlsDuringVideo = hideMediaControls_->isChecked();
    const QString folder = configDirectory_->text().trimmed();
    preferences.mpvConfigDirectory = folder.isEmpty() ? QString() : QDir::fromNativeSeparators(folder);
}

QString VideoPreferencesPage::effectiveDirectory() const
{
    return effectiveMpvConfigDirectory(QDir::fromNativeSeparators(configDirectory_->text()),
                                       defaultConfigDirectory_);
}

void VideoPreferencesPage::browseForConfigDirectory()
{
    const QString start = effectiveDirectory();
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Choose the mpv configuration folder"),
        QFileInfo::exists(start) ? start : QDir::homePath());
    if (!folder.isEmpty()) {
        configDirectory_->setText(QDir::toNativeSeparators(folder));
    }
}

void VideoPreferencesPage::openConfigDirectory()
{
    const QString folder = effectiveDirectory();
    if (QFileInfo(folder).isDir()) {
        (void)QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}

void VideoPreferencesPage::updateState()
{
    const bool available = ketupaview::ui::videoPlaybackAvailable();
    enablePlayback_->setEnabled(available);
    const bool editable = available && enablePlayback_->isChecked();
    for (QWidget *control : std::initializer_list<QWidget *>{
             hideMediaControls_, configDirectory_, browse_, useStandardFolder_}) {
        control->setEnabled(editable);
    }

    const QString path = effectiveDirectory();
    const QDir folder(path);
    openFolder_->setEnabled(editable && folder.exists());
    QString status;
    if (!folder.exists()) {
        status = path == QDir::cleanPath(defaultConfigDirectory_)
                     ? tr("KetupaView creates this folder with a minimal configuration.")
                     : tr("The folder does not exist; mpv's built-in defaults are used.");
    } else {
        QStringList found;
        for (const QString &name : {QStringLiteral("mpv.conf"), QStringLiteral("input.conf")}) {
            if (QFileInfo::exists(folder.filePath(name))) {
                found.append(name);
            }
        }
        if (folder.exists(QStringLiteral("scripts"))) {
            found.append(QStringLiteral("scripts"));
        }
        status = found.isEmpty() ? tr("No mpv configuration files were found in this folder.")
                                 : tr("Found: %1").arg(found.join(QStringLiteral(", ")));
    }
    configStatus_->setText(status);
}
