#pragma once

#include <QFutureWatcher>
#include <QJsonDocument>
#include <QList>
#include <QString>
#include <QWidget>

#include "TrackData.h"
#include "TrackQueueState.h"

class QListView;
class TrackListModel;

class TrackListView : public QWidget {
  Q_OBJECT
public:
  explicit TrackListView(TrackQueueStateType targetQueue,
                         QWidget *parent = nullptr);

  void setTracks(const QList<TrackData> &tracks);
  const QList<TrackData> &tracks() const;
  void setHighlightedRow(int row);
  void scrollToTop();
  void scrollToRow(int row);

signals:
  void playRequested(const TrackData &track, int row,
                     TrackQueueStateType targetQueue);
  void enqueueRequested(const TrackData &track);
  void unqueueRequested(int row);
  void removeAllRequested();
  void shuffleRequested();
  void statusMessage(const QString &message);

private:
  void setupUi();
  void fetchCover(const QString &trackId);
  void onForgetFinished();

  TrackQueueStateType m_targetQueue;
  QListView *m_view = nullptr;
  TrackListModel *m_model = nullptr;
  QFutureWatcher<QJsonDocument> *m_forgetWatcher = nullptr;
  TrackData m_forgetTrack;
};
