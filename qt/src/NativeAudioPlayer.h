#pragma once

#include <QObject>
#include <QString>

#ifdef MS_ENABLE_MPV
struct mpv_handle;
#else
#include <QAudioOutput>
#include <QMediaPlayer>
#endif

class NativeAudioPlayer : public QObject {
  Q_OBJECT
public:
  explicit NativeAudioPlayer(QObject *parent = nullptr);
  ~NativeAudioPlayer() override;

  void setSource(const QString &url);
  void play();
  void pause();
  void setVolume(float v);
  void setAmplification(float dB);
  void seekTo(qint64 ms);

  qint64 currentTime() const;

signals:
  void timeChanged(qint64 ms);
  void durationChanged(qint64 ms);
  void ended();

#ifdef MS_ENABLE_MPV
private:
  static void onMpvWakeup(void *ctx);
  void processEvents();
  void loadSource(const QString &url);
  void setPause(bool paused);
  void applyVolume();
  void applyAmplification();

  mpv_handle *m_mpv = nullptr;
  float m_amplificationDb = 0.0f;
  float m_baseVolume = 1.0f;
  bool m_playing = false;
  bool m_eofReached = false;
  bool m_pendingLoad = false;
  bool m_processingEvents = false;
  QString m_currentSource;
#else
private:
  QMediaPlayer *m_player = nullptr;
  QAudioOutput *m_audioOutput = nullptr;
  float m_amplificationDb = 0.0f;
  float m_baseVolume = 1.0f;
  QString m_currentSource;

  float computeGain() const;
  void applyGain();
#endif
};
