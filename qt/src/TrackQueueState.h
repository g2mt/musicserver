#pragma once

#include <QList>
#include <QMetaType>

#include "TrackData.h"

enum class TrackQueueStateType { Full, Queued };

struct TrackQueueState {
  TrackQueueStateType type = TrackQueueStateType::Full;
  QList<TrackData> data;
  int index = -1;
};

Q_DECLARE_METATYPE(TrackQueueState)
