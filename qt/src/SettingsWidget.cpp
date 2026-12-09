#include "SettingsWidget.h"

#include "ApiClient.h"
#include "AppState.h"
#include "ProgressWidget.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QPushButton>
#include <QProcess>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

static QString sliderValueText(int raw, int decimals) {
  double value = static_cast<double>(raw);
  for (int i = 0; i < decimals; ++i) {
    value /= 10.0;
  }
  return QString::number(value, 'f', decimals) + " dB";
}

SettingsWidget::SettingsWidget(QWidget *parent)
    : QWidget(parent), m_api(ApiClient::instance()) {
  setupUi();

  m_scanWatcher = new QFutureWatcher<void>(this);
  connect(m_scanWatcher, &QFutureWatcher<void>::finished, this,
          &SettingsWidget::onRescanFinished);

  AppState *state = AppState::instance();

  connect(state, &AppState::amplificationChanged, this, [this](double db) {
    QSignalBlocker blocker(m_amplificationSlider);
    m_amplificationSlider->setValue(qRound(db * 10.0));
    m_amplificationValue->setText(
        sliderValueText(m_amplificationSlider->value(), 1));
  });
  connect(state, &AppState::normalizeChanged, this,
          [this](bool norm) { m_normalizeCheck->setChecked(norm); });
  connect(state, &AppState::shuffleBeforePlayingAllChanged, this,
          [this](bool shuffle) {
            m_shuffleBeforePlayingAllCheck->setChecked(shuffle);
          });
  connect(state, &AppState::searchPrependEnabledChanged, this,
          [this](bool enabled) { m_searchPrependCheck->setChecked(enabled); });
  connect(state, &AppState::searchPrependChanged, this,
          [this](const QString &text) {
            if (m_searchPrependEdit->text() != text)
              m_searchPrependEdit->setText(text);
          });
  connect(state, &AppState::searchAppendEnabledChanged, this,
          [this](bool enabled) { m_searchAppendCheck->setChecked(enabled); });
  connect(state, &AppState::searchAppendChanged, this,
          [this](const QString &text) {
            if (m_searchAppendEdit->text() != text)
              m_searchAppendEdit->setText(text);
          });
  connect(state, &AppState::targetNormalizationDbsChanged, this,
          [this](double db) {
            QSignalBlocker blocker(m_targetNormalizationSlider);
            m_targetNormalizationSlider->setValue(qRound(db * 10.0));
            m_targetNormalizationValue->setText(
                sliderValueText(m_targetNormalizationSlider->value(), 1));
          });
  connect(state, &AppState::maxNormalizationDbsChanged, this,
          [this](double db) {
            QSignalBlocker blocker(m_maxNormalizationSlider);
            m_maxNormalizationSlider->setValue(qRound(db * 10.0));
            m_maxNormalizationValue->setText(
                sliderValueText(m_maxNormalizationSlider->value(), 1));
          });
  connect(state, &AppState::searchHistoryLimitChanged, this,
          [this](int limit) { m_searchHistoryLimitSpin->setValue(limit); });
  connect(state, &AppState::serverPropsChanged, this,
          &SettingsWidget::updateServerProps);

  updateFromState();
  updateServerProps(state->serverProps());
}

void SettingsWidget::setupUi() {
  auto *outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);

  auto *scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);

  auto *content = new QWidget();
  auto *layout = new QVBoxLayout(content);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(8);

  // Playback
  QWidget *playbackBody = nullptr;
  QGroupBox *playbackSection = makeSection(tr("Playback"), &playbackBody);
  layout->addWidget(playbackSection);
  QWidget *amplificationRow =
      makeSliderRow(tr("Amplification (dB):"), -200, 200,
                    &m_amplificationSlider, &m_amplificationValue);
  playbackBody->layout()->addWidget(amplificationRow);
  m_normalizeCheck = new QCheckBox(tr("Normalize audio"), playbackBody);
  m_normalizeCheck->setToolTip(
      tr("When enabled, the amplification is set automatically for each track: "
         "the target normalization minus the track's loudness, capped at the "
         "max normalization. The amplification slider shows this value and is "
         "reset to 0 dB when disabled."));
  playbackBody->layout()->addWidget(m_normalizeCheck);

#ifdef MS_ENABLE_MPV
  connect(m_amplificationSlider, &QSlider::valueChanged, this,
          [this](int value) {
            m_amplificationValue->setText(sliderValueText(value, 1));
            AppState::instance()->setAmplification(value / 10.0);
          });
  connect(m_normalizeCheck, &QCheckBox::toggled, this, [this](bool checked) {
    AppState::instance()->setNormalize(checked);
    QSettings().setValue("normalize", checked);
  });
#else
  const QString unavailable =
      tr("Amplification and normalization require the libmpv backend.");
  amplificationRow->setEnabled(false);
  amplificationRow->setToolTip(unavailable);
  m_normalizeCheck->setEnabled(false);
  m_normalizeCheck->setToolTip(unavailable);
  auto *unavailableLabel = new QLabel(unavailable, playbackBody);
  unavailableLabel->setWordWrap(true);
  playbackBody->layout()->addWidget(unavailableLabel);
#endif

  // General settings
  QWidget *generalBody = nullptr;
  QGroupBox *generalSection = makeSection(tr("General Settings"), &generalBody);
  layout->addWidget(generalSection);

  auto *defaultPlayerButton =
      new QPushButton(tr("Set as Default Music Player"), generalBody);
  defaultPlayerButton->setIcon(QIcon::fromTheme("audio-x-generic"));
  generalBody->layout()->addWidget(defaultPlayerButton);
  connect(defaultPlayerButton, &QPushButton::clicked, this, [this]() {
#ifdef Q_OS_LINUX
    QString desktopFilePath;
    for (const QString &dataLocation :
         QStandardPaths::standardLocations(
             QStandardPaths::GenericDataLocation)) {
      const QString candidate =
          QDir(dataLocation).filePath("applications/" MS_QT_DESKTOP_FILE);
      if (QFileInfo::exists(candidate)) {
        desktopFilePath = candidate;
        break;
      }
    }
    if (desktopFilePath.isEmpty()) {
      QMessageBox::warning(this, tr("Default Music Player"),
                           tr("Music Server desktop entry was not found."));
      return;
    }

    // Read the desktop entry directly because QSettings truncates the
    // semicolon-separated MIME list.
    QFile desktopFile(desktopFilePath);
    if (!desktopFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
      QMessageBox::warning(this, tr("Default Music Player"),
                           tr("Could not read the Music Server desktop entry."));
      return;
    }

    bool inDesktopEntry = false;
    QString mimeTypesValue;
    while (!desktopFile.atEnd()) {
      const QString line = QString::fromUtf8(desktopFile.readLine()).trimmed();
      if (line.startsWith('[') && line.endsWith(']')) {
        inDesktopEntry = line == "[Desktop Entry]";
      } else if (inDesktopEntry && line.startsWith("MimeType=")) {
        mimeTypesValue = line.mid(QStringLiteral("MimeType=").size());
        break;
      }
    }
    const QStringList mimeTypes =
        mimeTypesValue.split(';', Qt::SkipEmptyParts);
    if (mimeTypes.isEmpty()) {
      QMessageBox::warning(this, tr("Default Music Player"),
                           tr("No supported music file types were found."));
      return;
    }
    if (QStandardPaths::findExecutable("xdg-mime").isEmpty()) {
      QMessageBox::warning(this, tr("Default Music Player"),
                           tr("xdg-mime is not available."));
      return;
    }

    const auto answer = QMessageBox::question(
        this, tr("Set as Default Music Player"),
        tr("Set Music Server as the default application for supported audio file types?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
      return;

    qDebug() << mimeTypes;
    for (const QString &mimeType : mimeTypes) {
      if (QProcess::execute("xdg-mime", {"default", MS_QT_DESKTOP_FILE,
                                          mimeType}) != 0) {
        QMessageBox::warning(this, tr("Default Music Player"),
                             tr("Failed to set the default music player."));
        return;
      }
    }
    QMessageBox::information(this, tr("Default Music Player"),
                             tr("Music Server is now the default music player."));
#elif defined(Q_OS_WIN)
    const auto answer = QMessageBox::question(
        this, tr("Set as Default Music Player"),
        tr("Open Windows Default Apps settings to choose Music Server as your music player?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
      return;

    if (QDesktopServices::openUrl(QUrl("ms-settings:defaultapps"))) {
      QMessageBox::information(
          this, tr("Default Music Player"),
          tr("Choose Music Server in Default Apps to set it as your music player."));
    } else {
      QMessageBox::warning(this, tr("Default Music Player"),
                           tr("Failed to open Windows Default Apps settings."));
    }
#else
    QMessageBox::warning(this, tr("Default Music Player"),
                         tr("Setting the default music player is unsupported."));
#endif
  });

  m_shuffleBeforePlayingAllCheck =
      new QCheckBox(tr("Shuffle before playing all tracks"), generalBody);

  generalBody->layout()->addWidget(m_shuffleBeforePlayingAllCheck);

  auto *searchPrependRow = new QWidget(generalBody);
  auto *searchPrependLayout = new QVBoxLayout(searchPrependRow);
  searchPrependLayout->setContentsMargins(0, 0, 0, 0);
  m_searchPrependCheck =
      new QCheckBox(tr("Prepend to all searches"), searchPrependRow);
  m_searchPrependEdit = new QLineEdit(searchPrependRow);
  m_searchPrependEdit->setPlaceholderText(
      tr("Negative searches like \"-instrumental\"..."));
  searchPrependLayout->addWidget(m_searchPrependCheck);
  searchPrependLayout->addWidget(m_searchPrependEdit);
  generalBody->layout()->addWidget(searchPrependRow);

  auto *searchAppendRow = new QWidget(generalBody);
  auto *searchAppendLayout = new QVBoxLayout(searchAppendRow);
  searchAppendLayout->setContentsMargins(0, 0, 0, 0);
  m_searchAppendCheck =
      new QCheckBox(tr("Append to all searches"), searchAppendRow);
  m_searchAppendEdit = new QLineEdit(searchAppendRow);
  searchAppendLayout->addWidget(m_searchAppendCheck);
  searchAppendLayout->addWidget(m_searchAppendEdit);
  generalBody->layout()->addWidget(searchAppendRow);

  QWidget *targetNormalizationRow =
      makeSliderRow(tr("Target Normalization (dB):"), -200, 200,
                    &m_targetNormalizationSlider, &m_targetNormalizationValue);
  generalBody->layout()->addWidget(targetNormalizationRow);
  QWidget *maxNormalizationRow =
      makeSliderRow(tr("Max Normalization (dB):"), -200, 200,
                    &m_maxNormalizationSlider, &m_maxNormalizationValue);
  generalBody->layout()->addWidget(maxNormalizationRow);

#ifndef MS_ENABLE_MPV
  targetNormalizationRow->setEnabled(false);
  targetNormalizationRow->setToolTip(unavailable);
  maxNormalizationRow->setEnabled(false);
  maxNormalizationRow->setToolTip(unavailable);
#endif

  auto *generalForm = new QWidget(generalBody);
  auto *generalFormLayout = new QFormLayout(generalForm);
  generalFormLayout->setContentsMargins(0, 0, 0, 0);

  m_searchHistoryLimitSpin = new QSpinBox(generalForm);
  m_searchHistoryLimitSpin->setRange(0, 9999);
  generalFormLayout->addRow(tr("Search history limit:"),
                            m_searchHistoryLimitSpin);

  auto *serverConfigRow = new QWidget(generalForm);
  auto *serverConfigLayout = new QHBoxLayout(serverConfigRow);
  serverConfigLayout->setContentsMargins(0, 0, 0, 0);
  m_serverConfigEdit = new QLineEdit(serverConfigRow);
  auto *serverConfigButton = new QPushButton(serverConfigRow);
  serverConfigButton->setIcon(QIcon::fromTheme("document-open"));
  serverConfigButton->setToolTip(tr("Choose server config file"));
  serverConfigButton->setIconSize(QSize(16, 16));
  serverConfigLayout->addWidget(m_serverConfigEdit);
  serverConfigLayout->addWidget(serverConfigButton);
  generalFormLayout->addRow(tr("Server Config (yaml):"), serverConfigRow);
  generalBody->layout()->addWidget(generalForm);

  connect(serverConfigButton, &QPushButton::clicked, this, [this]() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Choose Server Config"), m_serverConfigEdit->text(),
        tr("YAML files (*.yaml *.yml);;All files (*)"));
    if (!path.isEmpty())
      m_serverConfigEdit->setText(path);
  });

  auto *buttonsRow = new QWidget(generalBody);
  auto *buttonsLayout = new QHBoxLayout(buttonsRow);
  buttonsLayout->setContentsMargins(0, 0, 0, 0);
  m_saveButton = new QPushButton(tr("Save"), buttonsRow);
  m_saveButton->setIcon(QIcon::fromTheme("document-save"));
  buttonsLayout->addWidget(m_saveButton);
  buttonsLayout->addStretch();
  generalBody->layout()->addWidget(buttonsRow);

  auto *rescanRow = new QWidget(generalBody);
  auto *rescanLayout = new QHBoxLayout(rescanRow);
  rescanLayout->setContentsMargins(0, 0, 0, 0);
  m_rescanButton = new QPushButton(tr("Rescan Music"), rescanRow);
  m_rescanButton->setIcon(QIcon::fromTheme("view-refresh"));
  m_forceRescanButton =
      new QPushButton(tr("Rescan Music (Force Update)"), rescanRow);
  m_forceRescanButton->setIcon(QIcon::fromTheme("view-refresh"));
  rescanLayout->addWidget(m_rescanButton);
  rescanLayout->addWidget(m_forceRescanButton);
  rescanLayout->addStretch();
  generalBody->layout()->addWidget(rescanRow);

  connect(m_shuffleBeforePlayingAllCheck, &QCheckBox::toggled, this,
          [this](bool checked) {
            AppState::instance()->setShuffleBeforePlayingAll(checked);
          });
  connect(m_searchPrependCheck, &QCheckBox::toggled, this, [this](bool checked) {
    AppState::instance()->setSearchPrependEnabled(checked);
  });
  connect(m_searchPrependEdit, &QLineEdit::textChanged, this,
          [this](const QString &text) {
            AppState::instance()->setSearchPrepend(text);
          });
  connect(m_searchAppendCheck, &QCheckBox::toggled, this, [this](bool checked) {
    AppState::instance()->setSearchAppendEnabled(checked);
  });
  connect(m_searchAppendEdit, &QLineEdit::textChanged, this,
          [this](const QString &text) {
            AppState::instance()->setSearchAppend(text);
          });
#ifdef MS_ENABLE_MPV
  connect(m_targetNormalizationSlider, &QSlider::valueChanged, this,
          [this](int value) {
            m_targetNormalizationValue->setText(sliderValueText(value, 1));
            AppState::instance()->setTargetNormalizationDbs(value / 10.0);
          });
  connect(m_maxNormalizationSlider, &QSlider::valueChanged, this,
          [this](int value) {
            m_maxNormalizationValue->setText(sliderValueText(value, 1));
            AppState::instance()->setMaxNormalizationDbs(value / 10.0);
          });
#endif
  connect(m_searchHistoryLimitSpin, &QSpinBox::valueChanged, this,
          [this](int value) {
            AppState::instance()->setSearchHistoryLimit(value);
          });
  connect(m_saveButton, &QPushButton::clicked, this,
          &SettingsWidget::onSaveClicked);
  connect(m_rescanButton, &QPushButton::clicked, this,
          [this]() { onRescanClicked(false); });
  connect(m_forceRescanButton, &QPushButton::clicked, this,
          [this]() { onRescanClicked(true); });

  // Server properties
  QWidget *propsBody = nullptr;
  QGroupBox *propsSection = makeSection(tr("Server Properties"), &propsBody);
  layout->addWidget(propsSection);

  auto *form = new QWidget();
  auto *formLayout = new QFormLayout();
  formLayout->setContentsMargins(0, 0, 0, 0);
  form->setLayout(formLayout);
  propsBody->layout()->addWidget(form);

  m_versionEdit = new QLineEdit();
  m_httpBindEdit = new QLineEdit();
  m_ipcEnabledEdit = new QLineEdit();
  m_ipcPathEdit = new QLineEdit();
  m_dataPathEdit = new QLineEdit();
  m_dbDirEdit = new QLineEdit();
  m_cacheDbEnabledEdit = new QLineEdit();
  m_coverCacheMaxBytesEdit = new QLineEdit();
  m_mediaDownloaderEdit = new QLineEdit();

  const QList<QLineEdit *> readOnlyEdits = {
      m_versionEdit,        m_httpBindEdit,           m_ipcEnabledEdit,
      m_ipcPathEdit,        m_dataPathEdit,           m_dbDirEdit,
      m_cacheDbEnabledEdit, m_coverCacheMaxBytesEdit, m_mediaDownloaderEdit,
  };
  for (QLineEdit *edit : readOnlyEdits) {
    edit->setReadOnly(true);
  }

  formLayout->addRow(tr("Version:"), m_versionEdit);
  formLayout->addRow(tr("HTTP Bind:"), m_httpBindEdit);
  formLayout->addRow(tr("IPC Enabled:"), m_ipcEnabledEdit);
  formLayout->addRow(tr("IPC Socket Path:"), m_ipcPathEdit);
  formLayout->addRow(tr("Data Path:"), m_dataPathEdit);
  formLayout->addRow(tr("Database Directory:"), m_dbDirEdit);
  formLayout->addRow(tr("Cache database enabled:"), m_cacheDbEnabledEdit);
  formLayout->addRow(tr("Cover cache max bytes:"), m_coverCacheMaxBytesEdit);
  formLayout->addRow(tr("Media Downloader:"), m_mediaDownloaderEdit);

  // Ongoing processes
  QWidget *processBody = nullptr;
  QGroupBox *processSection =
      makeSection(tr("Ongoing Processes"), &processBody);
  layout->addWidget(processSection);
  m_progressWidget = new ProgressWidget(processBody);
  processBody->layout()->addWidget(m_progressWidget);

  layout->addStretch();
  scroll->setWidget(content);
  outer->addWidget(scroll);
}

QGroupBox *SettingsWidget::makeSection(const QString &title,
                                       QWidget **bodyOut) {
  auto *group = new QGroupBox(title);

  auto *body = new QWidget(group);
  auto *bodyLayout = new QVBoxLayout(body);
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(6);

  auto *groupLayout = new QVBoxLayout(group);
  groupLayout->addWidget(body);

  *bodyOut = body;
  return group;
}

QWidget *SettingsWidget::makeSliderRow(const QString &label, int min, int max,
                                       QSlider **sliderOut, QLabel **valueOut) {
  auto *row = new QWidget();
  auto *rowLayout = new QVBoxLayout(row);
  rowLayout->setContentsMargins(0, 0, 0, 0);

  auto *header = new QHBoxLayout();
  header->addWidget(new QLabel(label));
  header->addStretch();
  auto *value = new QLabel();
  header->addWidget(value);
  rowLayout->addLayout(header);

  auto *slider = new QSlider(Qt::Horizontal);
  slider->setRange(min, max);
  slider->setSingleStep(1);
  slider->setPageStep(qMax(1, (max - min) / 10));
  rowLayout->addWidget(slider);

  *sliderOut = slider;
  *valueOut = value;
  return row;
}

void SettingsWidget::updateFromState() {
  AppState *state = AppState::instance();

  {
    QSignalBlocker blocker(m_amplificationSlider);
    m_amplificationSlider->setValue(qRound(state->amplification() * 10.0));
  }
  m_amplificationValue->setText(
      sliderValueText(m_amplificationSlider->value(), 1));
  {
    QSignalBlocker blocker(m_normalizeCheck);
    m_normalizeCheck->setChecked(state->normalize());
  }

  m_shuffleBeforePlayingAllCheck->setChecked(state->shuffleBeforePlayingAll());
  {
    QSignalBlocker blocker(m_searchPrependCheck);
    m_searchPrependCheck->setChecked(state->searchPrependEnabled());
  }
  {
    QSignalBlocker blocker(m_searchPrependEdit);
    m_searchPrependEdit->setText(state->searchPrepend());
  }
  {
    QSignalBlocker blocker(m_searchAppendCheck);
    m_searchAppendCheck->setChecked(state->searchAppendEnabled());
  }
  {
    QSignalBlocker blocker(m_searchAppendEdit);
    m_searchAppendEdit->setText(state->searchAppend());
  }

  {
    QSignalBlocker blocker(m_targetNormalizationSlider);
    m_targetNormalizationSlider->setValue(
        qRound(state->targetNormalizationDbs() * 10.0));
  }
  m_targetNormalizationValue->setText(
      sliderValueText(m_targetNormalizationSlider->value(), 1));
  {
    QSignalBlocker blocker(m_maxNormalizationSlider);
    m_maxNormalizationSlider->setValue(
        qRound(state->maxNormalizationDbs() * 10.0));
  }
  m_maxNormalizationValue->setText(
      sliderValueText(m_maxNormalizationSlider->value(), 1));

  m_searchHistoryLimitSpin->setValue(state->searchHistoryLimit());
  QString serverConfigPath = QSettings().value("serverConfigPath").toString();
  if (serverConfigPath.isEmpty())
    serverConfigPath = QDir::homePath() + "/.config/musicserver.yaml";
  m_serverConfigEdit->setText(serverConfigPath);
}

void SettingsWidget::updateServerProps(const QJsonObject &props) {
  const QString version = props["version"].toString();
  const QJsonObject config = props["config"].toObject();

  m_versionEdit->setText(version);
  m_httpBindEdit->setText(config["http_bind"].toString());
  m_ipcEnabledEdit->setText(config["ipc_bind_enabled"].toBool() ? tr("true")
                                                                : tr("false"));
  m_ipcPathEdit->setText(config["ipc_bind"].toString());
  m_dataPathEdit->setText(config["data_path"].toString());
  m_dbDirEdit->setText(config["db_dir"].toString());
  m_cacheDbEnabledEdit->setText(
      config["cache_db_enabled"].toBool() ? tr("true") : tr("false"));
  m_coverCacheMaxBytesEdit->setText(
      QString::number(config["cover_cache_max_bytes"].toInt()));
  m_mediaDownloaderEdit->setText(config["media_downloader"].toString());
}

void SettingsWidget::onSaveClicked() {
  QSettings settings;
  settings.setValue("serverConfigPath", m_serverConfigEdit->text());
  AppState::instance()->saveConfig();
  emit statusMessage(tr("Settings saved"));
}

void SettingsWidget::onRescanClicked(bool force) {
  if (m_scanWatcher->isRunning()) {
    emit statusMessage(tr("Scan already running"));
    return;
  }
  emit statusMessage(force ? tr("Forced rescan started")
                           : tr("Rescan started"));
  m_scanWatcher->setFuture(m_api->scanTracks(QString(), force));
}

void SettingsWidget::onRescanFinished() {
  emit statusMessage(tr("Rescan complete"));
  emit rescanCompleted();
}
