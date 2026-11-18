#include "diagnostics_preferences_page.h"

#include "wrapped_note.h"
#include "../performance/performance_diagnostics.h"

#include <ketupaview/core/logging_settings.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

using ketupaview::LogLevel;

DiagnosticsPreferencesPage::DiagnosticsPreferencesPage(
    const ketupaview::ViewerPreferences &preferences, QString logFilePath, QWidget *parent)
    : QWidget(parent)
    , logFilePath_(std::move(logFilePath))
    // The log and the report folder both live beside the settings file.
    , reportDirectory_(logFilePath_.isEmpty()
                           ? QString()
                           : ketupaview::diagnosticsDirectoryForSettingsFile(logFilePath_))
{
    auto *layout = new QVBoxLayout(this);
    auto *group = new QGroupBox(tr("Application log"), this);
    auto *form = new QFormLayout(group);
    form->setLabelAlignment(Qt::AlignLeft);
    enabled_ = new QCheckBox(tr("Write an application log file"), group);
    enabled_->setObjectName(QStringLiteral("loggingEnabled"));
    form->addRow(enabled_);
    level_ = new QComboBox(group);
    level_->setObjectName(QStringLiteral("loggingLevel"));
    level_->addItem(tr("Errors only"), static_cast<int>(LogLevel::Error));
    level_->addItem(tr("Warnings and errors"), static_cast<int>(LogLevel::Warning));
    level_->addItem(tr("Information (recommended)"), static_cast<int>(LogLevel::Info));
    level_->addItem(tr("Debug (detailed)"), static_cast<int>(LogLevel::Debug));
    form->addRow(tr("Log level"), level_);
    maxFileSizeMiB_ = new QSpinBox(group);
    maxFileSizeMiB_->setObjectName(QStringLiteral("loggingMaxFileSizeMiB"));
    maxFileSizeMiB_->setRange(ketupaview::MinimumLogFileSizeMiB, ketupaview::MaximumLogFileSizeMiB);
    maxFileSizeMiB_->setSuffix(tr(" MiB"));
    form->addRow(tr("Start a new log file after"), maxFileSizeMiB_);
    backupCount_ = new QSpinBox(group);
    backupCount_->setObjectName(QStringLiteral("loggingBackupCount"));
    backupCount_->setRange(0, ketupaview::MaximumLogBackupCount);
    form->addRow(tr("Older log files to keep"), backupCount_);
    form->addRow(createWrappedNote(
        tr("The log records startup, the video player and errors, to help find problems. It "
           "does not record the names or paths of the files you view. Debug adds detailed "
           "messages for troubleshooting. When the log "
           "reaches the size above it is renamed to KetupaView.log.1 (older ones move up), "
           "and the oldest beyond the number to keep is deleted."),
        group));
    layout->addWidget(group);

    auto *performanceGroup = new QGroupBox(tr("Performance diagnostics"), this);
    auto *performanceLayout = new QVBoxLayout(performanceGroup);
    performanceDiagnostics_ = new QCheckBox(
        tr("Measure performance and write a report when KetupaView closes"), performanceGroup);
    performanceDiagnostics_->setObjectName(QStringLiteral("performanceDiagnosticsEnabled"));
    performanceLayout->addWidget(performanceDiagnostics_);
    performanceLayout->addWidget(createWrappedNote(
        tr("While KetupaView runs, it measures how long opening and switching folders and "
           "archives, page turns and each loading step (listing, reading, decoding, scaling, "
           "painting) take, and the type and size of the images and archives involved. The "
           "measurements are kept in memory. When KetupaView closes, or when you turn this "
           "off, they are written as a report to the diagnostics folder beside the settings "
           "file. The report contains only timings, counts, file types (JPEG, ZIP, RAR, ...) "
           "and sizes, never the names or paths of your files. The newest %1 reports are "
           "kept. Off by default.")
            .arg(ketupaview::ui::PerformanceDiagnostics::MaxKeptReports),
        performanceGroup));
    layout->addWidget(performanceGroup);

    if (!logFilePath_.isEmpty()) {
        auto *locationGroup = new QGroupBox(tr("Location"), this);
        auto *locationLayout = new QVBoxLayout(locationGroup);
        location_ = new QLabel(QDir::toNativeSeparators(logFilePath_), locationGroup);
        location_->setObjectName(QStringLiteral("loggingFilePath"));
        location_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        makeWrappedNote(location_);
        locationLayout->addWidget(location_);
        reportLocation_ = new QLabel(QDir::toNativeSeparators(reportDirectory_), locationGroup);
        reportLocation_->setObjectName(QStringLiteral("performanceReportFolder"));
        reportLocation_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        makeWrappedNote(reportLocation_);
        locationLayout->addWidget(reportLocation_);
        auto *buttons = new QHBoxLayout;
        openFolder_ = new QPushButton(tr("Open log folder"), locationGroup);
        openFolder_->setObjectName(QStringLiteral("openLogFolder"));
        buttons->addWidget(openFolder_);
        openReportFolder_ = new QPushButton(tr("Open diagnostics folder"), locationGroup);
        openReportFolder_->setObjectName(QStringLiteral("openPerformanceReportFolder"));
        buttons->addWidget(openReportFolder_);
        buttons->addStretch(1);
        locationLayout->addLayout(buttons);
        layout->addWidget(locationGroup);
        connect(openFolder_, &QPushButton::clicked, this,
                [this] { openFolder(QFileInfo(logFilePath_).absolutePath()); });
        connect(openReportFolder_, &QPushButton::clicked, this,
                [this] { openFolder(reportDirectory_); });
    }
    layout->addStretch(1);

    connect(enabled_, &QCheckBox::toggled, this, &DiagnosticsPreferencesPage::updateState);
    setPreferences(preferences);
}

void DiagnosticsPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    const ketupaview::LoggingSettings &logging = preferences.logging;
    enabled_->setChecked(logging.enabled);
    const int level = level_->findData(static_cast<int>(logging.level));
    level_->setCurrentIndex(level >= 0 ? level : level_->findData(static_cast<int>(LogLevel::Info)));
    maxFileSizeMiB_->setValue(logging.maxFileSizeMiB);
    backupCount_->setValue(logging.backupCount);
    performanceDiagnostics_->setChecked(logging.performanceDiagnostics);
    updateState();
}

void DiagnosticsPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    ketupaview::LoggingSettings &logging = preferences.logging;
    logging.enabled = enabled_->isChecked();
    logging.level = static_cast<LogLevel>(level_->currentData().toInt());
    logging.maxFileSizeMiB = maxFileSizeMiB_->value();
    logging.backupCount = backupCount_->value();
    logging.performanceDiagnostics = performanceDiagnostics_->isChecked();
}

void DiagnosticsPreferencesPage::updateState()
{
    const bool enabled = enabled_->isChecked();
    level_->setEnabled(enabled);
    maxFileSizeMiB_->setEnabled(enabled);
    backupCount_->setEnabled(enabled);
    if (openFolder_ != nullptr) {
        openFolder_->setEnabled(QFileInfo(QFileInfo(logFilePath_).absolutePath()).isDir());
    }
    // The folder appears with the first report.
    if (openReportFolder_ != nullptr) {
        openReportFolder_->setEnabled(QFileInfo(reportDirectory_).isDir());
    }
}

void DiagnosticsPreferencesPage::openFolder(const QString &folder)
{
    if (!folder.isEmpty() && QFileInfo(folder).isDir()) {
        (void)QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}
