#pragma once

#include <QWidget>

#include "TrackData.h"

class QGridLayout;
class QLabel;

class CurrentTrackWidget : public QWidget {
  Q_OBJECT
public:
  explicit CurrentTrackWidget(QWidget *parent = nullptr);

private slots:
  void updateTrack(const TrackData &track);

private:
  void setupUi();
  void loadTrackInfo(const TrackData &track);
  void clearInfoRows();
  void addInfoRow(const QString &key, const QString &value);
  void addInfoRowWidget(const QString &key, QWidget *value);
  void addSeparator();
  QLabel *makeValueLabel(const QString &text);
  QLabel *makeSearchLink(const QString &text, const QString &field);

  QLabel *m_emptyLabel = nullptr;
  QWidget *m_header = nullptr;
  QLabel *m_albumArtistLabel = nullptr;
  QLabel *m_coverLabel = nullptr;
  QLabel *m_titleLabel = nullptr;
  QWidget *m_table = nullptr;
  QGridLayout *m_tableLayout = nullptr;
  QString m_currentTrackId;
  int m_row = 0;
};
