#include "CurrentTrackWidget.h"

#include "AppState.h"
#include "bindings.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QIcon>
#include <QJsonObject>
#include <QLabel>
#include <QLayoutItem>
#include <QLocale>
#include <QMap>
#include <QPixmap>
#include <QScrollArea>
#include <QSet>
#include <QSizePolicy>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

static QString formatSize(qint64 bytes) {
  static const QStringList units = {"B", "KiB", "MiB", "GiB", "TiB"};
  double value = static_cast<double>(bytes);
  int unit = 0;
  while (value >= 1024.0 && unit < units.size() - 1) {
    value /= 1024.0;
    ++unit;
  }

  const QString human =
      unit == 0 ? QString("%1 B").arg(QLocale().toString(bytes))
                : QString("%1 %2").arg(QString::number(value, 'f', 1),
                                       units.at(unit));
  return QString("%1 (%2 bytes)").arg(human, QLocale().toString(bytes));
}

static QString formatDateTime(const QDateTime &dateTime) {
  if (!dateTime.isValid())
    return "Unavailable";
  return QLocale().toString(dateTime.toLocalTime(), QLocale::ShortFormat);
}

static QString formatDuration(const QString &value) {
  bool ok = false;
  const double seconds = value.toDouble(&ok);
  if (!ok)
    return value;

  const int total = qMax(0, static_cast<int>(seconds));
  const int hours = total / 3600;
  const int minutes = (total % 3600) / 60;
  const int secs = total % 60;

  if (hours > 0) {
    return QString("%1:%2:%3")
        .arg(hours)
        .arg(minutes, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
  }
  return QString("%1:%2").arg(minutes).arg(secs, 2, 10, QChar('0'));
}

static QString formatSampleRate(const QString &value) {
  bool ok = false;
  const qlonglong hz = value.toLongLong(&ok);
  if (!ok)
    return value;
  return QString("%1 Hz").arg(QLocale().toString(hz));
}

static QString humanizePropertyKey(const QString &key) {
  const QStringList words =
      key.toLower().replace('_', ' ').split(' ', Qt::SkipEmptyParts);
  QStringList result;
  for (QString word : words) {
    if (!word.isEmpty())
      word = QString(word.at(0).toUpper()) + word.mid(1);
    result.append(word);
  }
  return result.join(' ');
}

static QString propertyLabel(const QString &key) {
  static const QHash<QString, QString> labels = {
      {"ALBUMARTIST", "Album artist"},
      {"DATE", "Date"},
      {"YEAR", "Year"},
      {"GENRE", "Genre"},
      {"COMMENT", "Comment"},
      {"TRACKNUMBER", "Track number"},
      {"TRACKTOTAL", "Total tracks"},
      {"TOTALTRACKS", "Total tracks"},
      {"DISCNUMBER", "Disc number"},
      {"DISCTOTAL", "Total discs"},
      {"TOTALDISCS", "Total discs"},
      {"COMPOSER", "Composer"},
      {"CONDUCTOR", "Conductor"},
      {"LYRICIST", "Lyricist"},
      {"ARRANGER", "Arranger"},
      {"BPM", "BPM"},
      {"ISRC", "ISRC"},
      {"LABEL", "Label"},
      {"PUBLISHER", "Publisher"},
      {"COPYRIGHT", "Copyright"},
      {"ENCODEDBY", "Encoded by"},
      {"ENCODING", "Encoding"},
      {"GROUPING", "Grouping"},
      {"MOOD", "Mood"},
      {"MEDIA", "Media"},
      {"CATALOGNUMBER", "Catalog number"},
      {"REPLAYGAIN_TRACK_GAIN", "ReplayGain track gain"},
      {"REPLAYGAIN_TRACK_PEAK", "ReplayGain track peak"},
      {"REPLAYGAIN_ALBUM_GAIN", "ReplayGain album gain"},
      {"REPLAYGAIN_ALBUM_PEAK", "ReplayGain album peak"},
  };
  return labels.value(key, humanizePropertyKey(key));
}

static int propertyOrderIndex(const QString &key) {
  static const QStringList order = {
      "GENRE",           "DATE",
      "YEAR",            "TRACKNUMBER",
      "TRACKTOTAL",      "TOTALTRACKS",
      "DISCNUMBER",      "DISCTOTAL",
      "TOTALDISCS",      "ALBUMARTIST",
      "COMPOSER",        "CONDUCTOR",
      "LYRICIST",        "ARRANGER",
      "BPM",             "ISRC",
      "LABEL",           "PUBLISHER",
      "COPYRIGHT",       "ENCODEDBY",
      "ENCODING",        "COMMENT",
      "GROUPING",        "MOOD",
      "MEDIA",           "CATALOGNUMBER",
      "REPLAYGAIN_TRACK_GAIN", "REPLAYGAIN_TRACK_PEAK",
      "REPLAYGAIN_ALBUM_GAIN", "REPLAYGAIN_ALBUM_PEAK",
  };
  return order.indexOf(key);
}

static bool isIgnoredProperty(const QString &key) {
  static const QSet<QString> ignored = {
      "TITLE",       "ARTIST",     "ALBUM",
      "LYRICS",      "UNSYNCEDLYRICS", "SYNCEDLYRICS",
      "SUBTITLE",    "SUBTITLES",  "DISCSUBTITLE",
      "PICTURE",     "COVERART",   "METADATA_BLOCK_PICTURE",
  };
  return ignored.contains(key);
}

static QString trackKey(const TrackData &track) {
  return track.id + QStringLiteral("\x1f") + track.path;
}

static QString trackFullPath(const TrackData &track) {
  if (track.path.isEmpty())
    return QString();
  if (QDir::isAbsolutePath(track.path))
    return QDir::cleanPath(track.path);

  const QJsonObject config =
      AppState::instance()->serverProps()["config"].toObject();
  const QString dataPath = config["data_path"].toString();
  if (dataPath.isEmpty())
    return QDir::cleanPath(track.path);
  return QDir::cleanPath(QDir(dataPath).filePath(track.path));
}

CurrentTrackWidget::CurrentTrackWidget(QWidget *parent) : QWidget(parent) {
  setupUi();

  AppState *state = AppState::instance();
  connect(state, &AppState::currentTrackChanged, this,
          &CurrentTrackWidget::updateTrack);
  connect(state, &AppState::serverPropsChanged, this,
          [this, state](const QJsonObject &) {
            if (!state->currentTrack()->id.isEmpty())
              updateTrack(*state->currentTrack());
          });

  updateTrack(*state->currentTrack());
}

void CurrentTrackWidget::setupUi() {
  auto *outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);

  auto *scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  auto *content = new QWidget();
  auto *layout = new QVBoxLayout(content);
  layout->setContentsMargins(16, 16, 16, 16);
  layout->setSpacing(16);

  m_emptyLabel = new QLabel("No track playing");
  m_emptyLabel->setAlignment(Qt::AlignCenter);
  m_emptyLabel->setStyleSheet("color: palette(mid);");
  layout->addWidget(m_emptyLabel, 0, Qt::AlignCenter);

  m_header = new QWidget();
  auto *headerLayout = new QVBoxLayout(m_header);
  headerLayout->setContentsMargins(0, 0, 0, 0);
  headerLayout->setSpacing(8);
  headerLayout->setAlignment(Qt::AlignHCenter);

  m_albumArtistLabel = new QLabel();
  m_albumArtistLabel->setAlignment(Qt::AlignCenter);
  m_albumArtistLabel->setWordWrap(true);
  m_albumArtistLabel->setStyleSheet("color: palette(mid);");
  headerLayout->addWidget(m_albumArtistLabel, 0, Qt::AlignHCenter);

  m_coverLabel = new QLabel();
  m_coverLabel->setFixedSize(240, 240);
  m_coverLabel->setAlignment(Qt::AlignCenter);
  m_coverLabel->setStyleSheet("border: 1px solid palette(mid);");
  headerLayout->addWidget(m_coverLabel, 0, Qt::AlignHCenter);

  m_titleLabel = new QLabel();
  m_titleLabel->setAlignment(Qt::AlignCenter);
  m_titleLabel->setWordWrap(true);
  QFont titleFont = m_titleLabel->font();
  if (titleFont.pointSizeF() > 0)
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.8);
  titleFont.setBold(true);
  m_titleLabel->setFont(titleFont);
  headerLayout->addWidget(m_titleLabel, 0, Qt::AlignHCenter);

  layout->addWidget(m_header, 0, Qt::AlignHCenter);

  m_table = new QWidget();
  m_table->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  m_tableLayout = new QGridLayout(m_table);
  m_tableLayout->setContentsMargins(0, 0, 0, 0);
  m_tableLayout->setHorizontalSpacing(16);
  m_tableLayout->setVerticalSpacing(8);
  m_tableLayout->setColumnStretch(0, 1);
  m_tableLayout->setColumnStretch(1, 2);
  m_tableLayout->setColumnMinimumWidth(0, 140);
  layout->addWidget(m_table);
  layout->addStretch(1);

  scroll->setWidget(content);
  outer->addWidget(scroll);
}

void CurrentTrackWidget::updateTrack(const TrackData &track) {
  m_currentTrackId = trackKey(track);
  clearInfoRows();

  const bool hasTrack =
      !track.id.isEmpty() || !track.path.isEmpty() || !track.name.isEmpty();
  m_emptyLabel->setVisible(!hasTrack);
  m_header->setVisible(hasTrack);
  m_table->setVisible(hasTrack);

  if (!hasTrack) {
    m_albumArtistLabel->clear();
    m_titleLabel->clear();
    m_coverLabel->setPixmap(
        QIcon::fromTheme("audio-x-generic").pixmap(240, 240));
    return;
  }

  QString albumArtist = track.artist;
  if (!track.album.isEmpty() && !track.artist.isEmpty())
    albumArtist = track.album + " — " + track.artist;
  else if (!track.album.isEmpty())
    albumArtist = track.album;

  m_albumArtistLabel->setText(albumArtist);
  m_titleLabel->setText(track.name);
  m_coverLabel->setPixmap(
      QIcon::fromTheme("audio-x-generic").pixmap(240, 240));

  addInfoRow("Full path", "Loading...");
  addInfoRow("Size", "Loading...");
  addInfoRow("ID", QString("%1 (%2)").arg(track.id, track.shortId));
  addSeparator();
  addInfoRow("Accessed", "Loading...");
  addInfoRow("Created", "Loading...");
  addInfoRow("Modified", "Loading...");
  addSeparator();
  addInfoRow("Name", track.name);
  addInfoRowWidget(
      "Artist", track.artist.isEmpty() ? makeValueLabel("")
                                       : makeSearchLink(track.artist, "artist"));
  addInfoRowWidget(
      "Album", track.album.isEmpty() ? makeValueLabel("")
                                     : makeSearchLink(track.album, "album"));

  const QString currentKey = m_currentTrackId;
  QTimer::singleShot(0, this, [this, track, currentKey]() {
    if (m_currentTrackId != currentKey)
      return;
    loadTrackInfo(track);
  });
}

void CurrentTrackWidget::loadTrackInfo(const TrackData &track) {
  const QString fullPath = trackFullPath(track);
  const QFileInfo info(fullPath);
  const bool fileExists = !fullPath.isEmpty() && info.exists();

  QMap<QString, QString> properties;
  QByteArray coverData;

  if (fileExists) {
    const QByteArray pathUtf8 = fullPath.toUtf8();

    TrackMetadataExtended cTrack = {};
    const BindingResult result =
        MsrvTlLoadTrackMetadataExtended(pathUtf8.constData(), &cTrack);
    if (!result.err) {
      for (int i = 0; i < cTrack.propertiesLength; ++i) {
        const QString key = QString::fromUtf8(cTrack.properties[i].key);
        const QString value = QString::fromUtf8(cTrack.properties[i].value);
        if (!key.isEmpty())
          properties.insert(key, value);
      }
    }
    MsrvTlFreeTrackMetadataExtended(&cTrack);

    CoverArt art = {};
    const BindingResult coverResult =
        MsrvTlExtractCoverArt(pathUtf8.constData(), &art);
    if (!coverResult.err && art.data && art.dataLength > 0) {
      coverData =
          QByteArray(reinterpret_cast<const char *>(art.data), art.dataLength);
    }
    MsrvTlFreeCoverArt(&art);
  }

  if (m_currentTrackId != trackKey(track))
    return;

  clearInfoRows();

  const QString missingText = fileExists ? QString() : "Unavailable";
  addInfoRow("Full path",
             missingText.isEmpty() ? info.absoluteFilePath() : missingText);
  addInfoRow("Size",
             missingText.isEmpty() ? formatSize(info.size()) : missingText);
  addInfoRow("ID", QString("%1 (%2)").arg(track.id, track.shortId));
  addSeparator();
  addInfoRow("Accessed", missingText.isEmpty()
                             ? formatDateTime(info.lastRead())
                             : missingText);
  QDateTime created = info.birthTime();
  if (!created.isValid())
    created = info.metadataChangeTime();
  addInfoRow("Created", missingText.isEmpty() ? formatDateTime(created)
                                              : missingText);
  addInfoRow("Modified", missingText.isEmpty()
                             ? formatDateTime(info.lastModified())
                             : missingText);
  addSeparator();
  addInfoRow("Name", track.name);
  addInfoRowWidget(
      "Artist", track.artist.isEmpty() ? makeValueLabel("")
                                       : makeSearchLink(track.artist, "artist"));
  addInfoRowWidget(
      "Album", track.album.isEmpty() ? makeValueLabel("")
                                     : makeSearchLink(track.album, "album"));

  static const QStringList audioKeys = {"AUDIO_LENGTH", "AUDIO_BITRATE",
                                        "AUDIO_SAMPLE_RATE", "AUDIO_CHANNELS"};
  bool hasAudio = false;
  for (const QString &key : audioKeys) {
    if (properties.contains(key) && !properties.value(key).isEmpty()) {
      hasAudio = true;
      break;
    }
  }
  if (hasAudio) {
    addSeparator();
    for (const QString &key : audioKeys) {
      if (!properties.contains(key) || properties.value(key).isEmpty())
        continue;

      const QString raw = properties.value(key);
      QString label;
      QString value = raw;
      if (key == "AUDIO_LENGTH") {
        label = "Length";
        value = formatDuration(raw);
      } else if (key == "AUDIO_BITRATE") {
        label = "Bitrate";
        value = raw + " kbps";
      } else if (key == "AUDIO_SAMPLE_RATE") {
        label = "Sample rate";
        value = formatSampleRate(raw);
      } else {
        label = "Channels";
      }
      addInfoRow(label, value);
    }
  }

  QStringList keys;
  for (auto it = properties.constBegin(); it != properties.constEnd(); ++it) {
    const QString &key = it.key();
    if (key.startsWith("AUDIO_") || isIgnoredProperty(key) ||
        it.value().isEmpty())
      continue;
    keys.append(key);
  }
  std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
    const int aIndex = propertyOrderIndex(a);
    const int bIndex = propertyOrderIndex(b);
    if (aIndex != -1 || bIndex != -1) {
      if (aIndex == -1)
        return false;
      if (bIndex == -1)
        return true;
      return aIndex < bIndex;
    }
    return a.localeAwareCompare(b) < 0;
  });

  if (!keys.isEmpty()) {
    addSeparator();
    for (const QString &key : keys)
      addInfoRow(propertyLabel(key), properties.value(key));
  }

  if (!coverData.isEmpty()) {
    QPixmap pixmap;
    if (pixmap.loadFromData(coverData)) {
      m_coverLabel->setPixmap(pixmap.scaled(240, 240, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation));
    }
  }
}

void CurrentTrackWidget::clearInfoRows() {
  while (QLayoutItem *item = m_tableLayout->takeAt(0)) {
    delete item->widget();
    delete item;
  }
  m_row = 0;
}

void CurrentTrackWidget::addInfoRow(const QString &key, const QString &value) {
  addInfoRowWidget(key, makeValueLabel(value));
}

void CurrentTrackWidget::addInfoRowWidget(const QString &key, QWidget *value) {
  auto *keyLabel = new QLabel(key);
  QFont font = keyLabel->font();
  font.setBold(true);
  keyLabel->setFont(font);
  keyLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  keyLabel->setWordWrap(true);

  m_tableLayout->addWidget(keyLabel, m_row, 0, Qt::AlignLeft | Qt::AlignTop);
  m_tableLayout->addWidget(value, m_row, 1);
  ++m_row;
}

void CurrentTrackWidget::addSeparator() {
  auto *line = new QFrame(m_table);
  line->setFrameShape(QFrame::HLine);
  line->setFrameShadow(QFrame::Plain);
  line->setStyleSheet("color: palette(mid);");
  m_tableLayout->addWidget(line, m_row, 0, 1, 2);
  ++m_row;
}

QLabel *CurrentTrackWidget::makeValueLabel(const QString &text) {
  auto *label = new QLabel(text);
  label->setWordWrap(true);
  label->setTextFormat(Qt::PlainText);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse |
                                 Qt::TextSelectableByKeyboard);
  label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  return label;
}

QLabel *CurrentTrackWidget::makeSearchLink(const QString &text,
                                           const QString &field) {
  auto *label = new QLabel();
  label->setTextFormat(Qt::RichText);
  label->setText(QString("<a href=\"#\">%1</a>").arg(text.toHtmlEscaped()));
  label->setTextInteractionFlags(Qt::TextBrowserInteraction);
  label->setWordWrap(true);
  label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  connect(label, &QLabel::linkActivated, this, [field, text]() {
    AppState *state = AppState::instance();
    state->setSearchQuery(QString("%1:\"%2\"").arg(field, text), 0);
    state->setLeftTab(LeftTab::Tracks);
  });
  return label;
}
