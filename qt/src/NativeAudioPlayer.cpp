#include "NativeAudioPlayer.h"

#include <QtMath>
#include <qdebug.h>

#ifdef MS_ENABLE_MPV

#include <mpv/client.h>

#include <QByteArray>
#include <QMetaObject>
#include <clocale>
#include <cstring>

NativeAudioPlayer::NativeAudioPlayer(QObject *parent) : QObject(parent) {
  // Qt calls setlocale(LC_ALL, "") on startup, which breaks mpv's numeric
  // parsing. The locale is process-wide, so this must be restored here.
  std::setlocale(LC_NUMERIC, "C");

  m_mpv = mpv_create();
  if (!m_mpv) {
    qWarning() << "Failed to create mpv instance";
    return;
  }

  mpv_set_option_string(m_mpv, "config", "no");
  mpv_set_option_string(m_mpv, "idle", "yes");
  mpv_set_option_string(m_mpv, "vid", "no");
  mpv_set_option_string(m_mpv, "audio-display", "no");
  mpv_set_option_string(m_mpv, "terminal", "no");
  mpv_set_option_string(m_mpv, "input-default-bindings", "no");
  mpv_set_option_string(m_mpv, "audio-client-name", "musicserver-qt");
  mpv_set_option_string(m_mpv, "volume-max", "100");
  mpv_set_option_string(m_mpv, "pause", "yes");

  if (mpv_initialize(m_mpv) < 0) {
    qWarning() << "Failed to initialize mpv";
    mpv_terminate_destroy(m_mpv);
    m_mpv = nullptr;
    return;
  }

  mpv_request_log_messages(m_mpv, "error");
  mpv_set_wakeup_callback(m_mpv, &NativeAudioPlayer::onMpvWakeup, this);
  mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
  mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);

  applyVolume();
  applyAmplification();
}

NativeAudioPlayer::~NativeAudioPlayer() {
  if (!m_mpv)
    return;
  mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
  mpv_terminate_destroy(m_mpv);
  m_mpv = nullptr;
}

void NativeAudioPlayer::onMpvWakeup(void *ctx) {
  auto *self = static_cast<NativeAudioPlayer *>(ctx);
  QMetaObject::invokeMethod(
      self, [self]() { self->processEvents(); }, Qt::QueuedConnection);
}

void NativeAudioPlayer::processEvents() {
  if (!m_mpv || m_processingEvents)
    return;
  m_processingEvents = true;

  while (true) {
    mpv_event *event = mpv_wait_event(m_mpv, 0);
    if (event->event_id == MPV_EVENT_NONE)
      break;

    switch (event->event_id) {
    case MPV_EVENT_PROPERTY_CHANGE: {
      auto *prop = static_cast<mpv_event_property *>(event->data);
      if (!prop || !prop->name || !prop->data)
        break;

      if (prop->format == MPV_FORMAT_DOUBLE) {
        const double value = *static_cast<double *>(prop->data);
        if (!qIsFinite(value))
          break;
        const qint64 ms = qMax<qint64>(0, static_cast<qint64>(value * 1000.0));
        if (std::strcmp(prop->name, "time-pos") == 0) {
          emit timeChanged(ms);
        } else if (std::strcmp(prop->name, "duration") == 0) {
          emit durationChanged(ms);
        }
      }
      break;
    }
    case MPV_EVENT_END_FILE: {
      auto *end = static_cast<mpv_event_end_file *>(event->data);
      if (!end)
        break;
      const bool reachedEnd = end->reason == MPV_END_FILE_REASON_EOF ||
                              end->reason == MPV_END_FILE_REASON_ERROR;
      // A load error will not be followed by FILE_LOADED.
      if (end->reason == MPV_END_FILE_REASON_ERROR) {
        qWarning() << "mpv playback error:" << mpv_error_string(end->error);
        m_pendingLoad = false;
      }
      // Suppress EOF from a file that is being replaced.
      const bool replacing =
          m_pendingLoad && end->reason == MPV_END_FILE_REASON_EOF;
      if (reachedEnd && !m_eofReached && !replacing) {
        m_eofReached = true;
        m_playing = false;
        emit ended();
      }
      break;
    }
    case MPV_EVENT_FILE_LOADED: {
      m_eofReached = false;
      m_pendingLoad = false;
      applyVolume();
      applyAmplification();
      emit timeChanged(0);
      double duration = 0.0;
      const int durationError =
          mpv_get_property(m_mpv, "duration", MPV_FORMAT_DOUBLE, &duration);
      if (durationError >= 0 && qIsFinite(duration)) {
        emit durationChanged(
            qMax<qint64>(0, static_cast<qint64>(duration * 1000.0)));
      }
      break;
    }
    default:
      break;
    }
  }

  m_processingEvents = false;
}

void NativeAudioPlayer::setSource(const QString &url) {
  if (!m_mpv || m_currentSource == url)
    return;
  qDebug() << "setSource" << url;
  m_currentSource = url;
  m_eofReached = false;
  m_pendingLoad = true;
  setPause(!m_playing);
  loadSource(url);
}

void NativeAudioPlayer::play() {
  m_playing = true;
  if (!m_mpv)
    return;

  if (m_eofReached && !m_pendingLoad && !m_currentSource.isEmpty()) {
    m_eofReached = false;
    m_pendingLoad = true;
    setPause(false);
    loadSource(m_currentSource);
    return;
  }

  setPause(false);
}

void NativeAudioPlayer::pause() {
  m_playing = false;
  setPause(true);
}

void NativeAudioPlayer::setVolume(float v) {
  m_baseVolume = qBound(0.0f, v, 1.0f);
  applyVolume();
}

void NativeAudioPlayer::setAmplification(float dB) {
  if (m_amplificationDb == dB)
    return;
  m_amplificationDb = dB;
  applyAmplification();
}

void NativeAudioPlayer::seekTo(qint64 ms) {
  if (!m_mpv)
    return;
  double seconds = ms / 1000.0;
  mpv_set_property(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &seconds);
}

qint64 NativeAudioPlayer::currentTime() const {
  if (!m_mpv)
    return 0;
  double seconds = 0.0;
  if (mpv_get_property(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &seconds) < 0 ||
      !qIsFinite(seconds))
    return 0;
  return qMax<qint64>(0, static_cast<qint64>(seconds * 1000.0));
}

void NativeAudioPlayer::loadSource(const QString &url) {
  if (!m_mpv)
    return;
  const QByteArray urlBytes = url.toUtf8();
  const char *args[] = {"loadfile", urlBytes.constData(), "replace", nullptr};
  const int error = mpv_command(m_mpv, args);
  if (error < 0)
    qWarning() << "Failed to load source:" << mpv_error_string(error);
}

void NativeAudioPlayer::setPause(bool paused) {
  if (!m_mpv)
    return;
  int flag = paused ? 1 : 0;
  mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void NativeAudioPlayer::applyVolume() {
  if (!m_mpv)
    return;
  double volume = m_baseVolume * 100.0;
  mpv_set_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &volume);
}

void NativeAudioPlayer::applyAmplification() {
  if (!m_mpv)
    return;
  const QByteArray filter =
      QString("lavfi=[volume=%1dB]")
          .arg(static_cast<double>(m_amplificationDb), 0, 'f', 2)
          .toUtf8();
  const int error = mpv_set_property_string(m_mpv, "af", filter.constData());
  if (error < 0)
    qWarning() << "Failed to set mpv audio filter:" << mpv_error_string(error);
}

#else // !MS_ENABLE_MPV

#include <QUrl>

NativeAudioPlayer::NativeAudioPlayer(QObject *parent) : QObject(parent) {
  m_player = new QMediaPlayer(this);
  m_audioOutput = new QAudioOutput(this);
  m_player->setAudioOutput(m_audioOutput);

  connect(m_player, &QMediaPlayer::positionChanged, this,
          &NativeAudioPlayer::timeChanged);
  connect(m_player, &QMediaPlayer::durationChanged, this,
          &NativeAudioPlayer::durationChanged);
  connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
          [this](QMediaPlayer::MediaStatus status) {
            if (status == QMediaPlayer::EndOfMedia ||
                status == QMediaPlayer::InvalidMedia) {
              emit ended();
            }
          });
}

NativeAudioPlayer::~NativeAudioPlayer() = default;

void NativeAudioPlayer::setSource(const QString &url) {
  if (m_currentSource == url)
    return;
  qDebug() << "setSource" << url;
  const bool wasPlaying =
      m_player->playbackState() == QMediaPlayer::PlayingState;
  m_currentSource = url;
  m_player->setSource(QUrl(url));
  m_player->setPosition(0);
  applyGain();
  if (wasPlaying)
    m_player->play();
}

void NativeAudioPlayer::play() {
  if (m_player->playbackState() != QMediaPlayer::PlayingState) {
    m_player->play();
  }
}

void NativeAudioPlayer::pause() { m_player->pause(); }

void NativeAudioPlayer::setVolume(float v) {
  m_baseVolume = qBound(0.0f, v, 1.0f);
  applyGain();
}

void NativeAudioPlayer::setAmplification(float dB) {
  m_amplificationDb = dB;
  applyGain();
}

void NativeAudioPlayer::seekTo(qint64 ms) { m_player->setPosition(ms); }

qint64 NativeAudioPlayer::currentTime() const { return m_player->position(); }

float NativeAudioPlayer::computeGain() const {
  float gain = m_baseVolume;
  if (m_amplificationDb != 0.0f) {
    gain *= qPow(10.0f, m_amplificationDb / 20.0f);
  }
  return gain;
}

void NativeAudioPlayer::applyGain() { m_audioOutput->setVolume(computeGain()); }

#endif // MS_ENABLE_MPV
