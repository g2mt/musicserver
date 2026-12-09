#include "AppState.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSettings>

AppState *AppState::s_instance = nullptr;

static int findCurrentTrackIndex(const QList<TrackData> &tracks,
                                 const TrackData &currentTrack) {
  if (currentTrack.id.isEmpty())
    return 0;
  for (int i = 0; i < tracks.size(); ++i) {
    if (tracks.at(i).id == currentTrack.id)
      return i;
  }
  return 0;
}

AppState::AppState(QObject *parent) : QObject(parent) {
  qRegisterMetaType<TrackQueueState>("TrackQueueState");
}

AppState *AppState::instance() {
  if (!s_instance)
    s_instance = new AppState();
  return s_instance;
}

// --- Audio ---

TrackData *AppState::currentTrack() const {
  return const_cast<TrackData *>(&m_currentTrack);
}

bool AppState::isPlaying() const { return m_isPlaying; }
double AppState::progress() const { return m_progress; }
double AppState::duration() const { return m_duration; }
double AppState::volume() const { return m_volume; }
bool AppState::muted() const { return m_muted; }
double AppState::amplification() const { return m_amplification; }
bool AppState::normalize() const { return m_normalize; }
RepeatMode AppState::repeat() const { return m_repeat; }

void AppState::setCurrentTrack(const TrackData &track) {
  if (m_currentTrack.id == track.id && m_currentTrack.path == track.path)
    return;
  m_currentTrack = track;
  emit currentTrackChanged(track);
}

void AppState::setIsPlaying(bool playing) {
  if (m_isPlaying == playing)
    return;
  m_isPlaying = playing;
  emit isPlayingChanged(playing);
}

void AppState::setProgress(double secs) {
  if (m_progress == secs)
    return;
  m_progress = secs;
  emit progressChanged(secs);
}

void AppState::setDuration(double secs) {
  if (m_duration == secs)
    return;
  m_duration = secs;
  emit durationChanged(secs);
}

void AppState::setVolume(double vol) {
  if (m_volume == vol)
    return;
  m_volume = vol;
  emit volumeChanged(vol);
}

void AppState::setMuted(bool mut) {
  if (m_muted == mut)
    return;
  m_muted = mut;
  emit mutedChanged(mut);
}

void AppState::setAmplification(double db) {
  if (m_amplification == db)
    return;
  m_amplification = db;
  emit amplificationChanged(db);
}

void AppState::setNormalize(bool norm) {
  if (m_normalize == norm)
    return;
  m_normalize = norm;
  emit normalizeChanged(norm);
}

void AppState::setRepeat(RepeatMode mode) {
  if (m_repeat == mode)
    return;
  m_repeat = mode;
  emit repeatChanged(mode);
}

// --- Search ---

QString AppState::searchQuery() const { return m_searchQuery; }

QString AppState::searchQueryWithAffixes() const {
  const QString query = m_searchQuery.trimmed();
  if (query.isEmpty())
    return m_searchQuery;

  QStringList parts;
  if (m_searchPrependEnabled && !m_searchPrepend.trimmed().isEmpty())
    parts.append(m_searchPrepend.trimmed());
  parts.append(query);
  if (m_searchAppendEnabled && !m_searchAppend.trimmed().isEmpty())
    parts.append(m_searchAppend.trimmed());
  return parts.join(' ');
}

QString AppState::resultSort() const { return m_resultSort; }
bool AppState::resultDesc() const { return m_resultDesc; }
int AppState::resultLimit() const { return m_resultLimit; }

void AppState::setSearchQuery(const QString &query, int limit,
                              bool historyNavigation) {
  if (m_searchQuery == query && m_resultLimit == limit)
    return;
  m_searchQuery = query;
  m_resultLimit = limit;
  emit searchQueryChanged(query, historyNavigation);
}

void AppState::setResultSort(const QString &sort, bool desc) {
  if (m_resultSort == sort && m_resultDesc == desc)
    return;
  m_resultSort = sort;
  m_resultDesc = desc;
  emit resultSortChanged(sort, desc);
}

void AppState::setResultLimit(int limit) {
  if (m_resultLimit == limit)
    return;
  m_resultLimit = limit;
  emit resultLimitChanged(limit);
}

// --- Queue ---

TrackQueueState AppState::trackState() const { return m_trackState; }
QList<TrackData> AppState::fullTracks() const { return m_fullTracks; }

bool AppState::canNext() const {
  if (m_repeat == RepeatMode::Track)
    return !m_currentTrack.id.isEmpty() || !m_currentTrack.path.isEmpty();
  const int nextIdx = m_trackState.index + 1;
  return !m_trackState.data.isEmpty() &&
         (nextIdx < m_trackState.data.size() ||
          m_repeat == RepeatMode::Queue);
}

bool AppState::canPrev() const { return m_trackState.index > 0; }

void AppState::setTrackState(const TrackQueueState &state) {
  const bool indexChanged = m_trackState.index != state.index;
  m_trackState = state;
  emit trackStateChanged(m_trackState);
  if (indexChanged)
    emit queueIndexChanged(m_trackState.index);
}

void AppState::setTrackStateIndex(int index) {
  if (m_trackState.index == index)
    return;
  m_trackState.index = index;
  emit queueIndexChanged(index);
}

void AppState::setFullTracks(const QList<TrackData> &tracks) {
  m_fullTracks = tracks;
  emit fullTracksChanged(tracks);

  if (m_trackState.type == TrackQueueStateType::Full) {
    TrackQueueState next = m_trackState;
    next.data = tracks;
    next.index = findCurrentTrackIndex(tracks, m_currentTrack);
    setTrackState(next);
  }
}

void AppState::queueAddAll(const QList<TrackData> &tracks) {
  if (tracks.isEmpty())
    return;

  TrackQueueState next;
  next.type = TrackQueueStateType::Queued;
  if (m_trackState.type == TrackQueueStateType::Queued)
    next.data = m_trackState.data;
  next.data.append(tracks);
  next.index = -1;
  setTrackState(next);
}

void AppState::queueRemove(int index) {
  if (m_trackState.type == TrackQueueStateType::Full)
    return; // not meant to be removed
  if (index < 0 || index >= m_trackState.data.size())
    return;

  TrackQueueState next = m_trackState;
  next.data.removeAt(index);
  if (next.data.isEmpty()) {
    next.type = TrackQueueStateType::Full;
    next.data = m_fullTracks;
    next.index = findCurrentTrackIndex(m_fullTracks, m_currentTrack);
    setTrackState(next);
    return;
  }
  if (next.index == index)
    next.index = -1;
  else if (next.index > index)
    next.index--;
  setTrackState(next);
}

void AppState::queueClear() {
  if (m_trackState.type == TrackQueueStateType::Full)
    return; // not meant to be removed
  setTrackState({TrackQueueStateType::Full, m_fullTracks,
                 findCurrentTrackIndex(m_fullTracks, m_currentTrack)});
}

void AppState::queueShuffle() {
  if (m_trackState.type != TrackQueueStateType::Queued ||
      m_trackState.data.size() < 2)
    return;

  QList<TrackData> tracks = m_trackState.data;
  for (int i = tracks.size() - 1; i > 0; --i) {
    const int j = QRandomGenerator::global()->bounded(i + 1);
    tracks.swapItemsAt(i, j);
  }

  setTrackState({TrackQueueStateType::Queued, tracks, -1});
}

void AppState::queuePlayAll(const QList<TrackData> &tracks) {
  if (tracks.isEmpty())
    return;

  QList<TrackData> toPlay = tracks;
  if (m_shuffleBeforePlayingAll) {
    for (int i = toPlay.size() - 1; i > 0; --i) {
      const int j = QRandomGenerator::global()->bounded(i + 1);
      toPlay.swapItemsAt(i, j);
    }
  }

  setTrackState({TrackQueueStateType::Queued, toPlay, 0});
  setCurrentTrack(toPlay[0]);
  setIsPlaying(true);
}

void AppState::queueNext() {
  if (m_repeat == RepeatMode::Track) {
    if (!m_currentTrack.id.isEmpty() || !m_currentTrack.path.isEmpty()) {
      setProgress(0.0);
      setIsPlaying(true);
    }
    return;
  }

  int nextIdx = m_trackState.index + 1;
  if (nextIdx >= m_trackState.data.size()) {
    if (m_repeat == RepeatMode::Queue && !m_trackState.data.isEmpty()) {
      nextIdx = 0;
    } else {
      setTrackStateIndex(-1);
      setIsPlaying(false);
      return;
    }
  }

  setTrackStateIndex(nextIdx);
  setCurrentTrack(m_trackState.data[nextIdx]);
}

void AppState::queuePrev() {
  const int prevIdx = m_trackState.index - 1;
  if (prevIdx < 0 || prevIdx >= m_trackState.data.size())
    return;
  setTrackStateIndex(prevIdx);
  setCurrentTrack(m_trackState.data[prevIdx]);
}

// --- UI ---

LeftTab AppState::leftTab() const { return m_leftTab; }
bool AppState::tracksListCollapsed() const { return m_tracksListCollapsed; }
bool AppState::queueCollapsed() const { return m_queueCollapsed; }
bool AppState::shuffleBeforePlayingAll() const {
  return m_shuffleBeforePlayingAll;
}
bool AppState::searchPrependEnabled() const { return m_searchPrependEnabled; }
QString AppState::searchPrepend() const { return m_searchPrepend; }
bool AppState::searchAppendEnabled() const { return m_searchAppendEnabled; }
QString AppState::searchAppend() const { return m_searchAppend; }
int AppState::searchHistoryLimit() const { return m_searchHistoryLimit; }

void AppState::setLeftTab(LeftTab tab) {
  if (m_leftTab == tab)
    return;
  m_leftTab = tab;
  emit leftTabChanged(tab);
}

void AppState::setTracksListCollapsed(bool collapsed) {
  if (m_tracksListCollapsed == collapsed)
    return;
  m_tracksListCollapsed = collapsed;
  emit tracksListCollapsedChanged(collapsed);
}

void AppState::setQueueCollapsed(bool collapsed) {
  if (m_queueCollapsed == collapsed)
    return;
  m_queueCollapsed = collapsed;
  emit queueCollapsedChanged(collapsed);
}

void AppState::setShuffleBeforePlayingAll(bool shuffle) {
  if (m_shuffleBeforePlayingAll == shuffle)
    return;
  m_shuffleBeforePlayingAll = shuffle;
  emit shuffleBeforePlayingAllChanged(shuffle);
}

void AppState::setSearchPrependEnabled(bool enabled) {
  if (m_searchPrependEnabled == enabled)
    return;
  m_searchPrependEnabled = enabled;
  emit searchPrependEnabledChanged(enabled);
}

void AppState::setSearchPrepend(const QString &text) {
  if (m_searchPrepend == text)
    return;
  m_searchPrepend = text;
  emit searchPrependChanged(text);
}

void AppState::setSearchAppendEnabled(bool enabled) {
  if (m_searchAppendEnabled == enabled)
    return;
  m_searchAppendEnabled = enabled;
  emit searchAppendEnabledChanged(enabled);
}

void AppState::setSearchAppend(const QString &text) {
  if (m_searchAppend == text)
    return;
  m_searchAppend = text;
  emit searchAppendChanged(text);
}

void AppState::setSearchHistoryLimit(int limit) {
  if (m_searchHistoryLimit == limit)
    return;
  m_searchHistoryLimit = limit;
  emit searchHistoryLimitChanged(limit);
}

// --- File browser ---

QStringList AppState::fbPath() const { return m_fbPath; }

void AppState::setFbPath(const QStringList &path) {
  if (m_fbPath == path)
    return;
  m_fbPath = path;
  emit fbPathChanged(path);
}

// --- Bookmarks ---

QList<Bookmark> AppState::bookmarks() const { return m_bookmarks; }

void AppState::setBookmarks(const QList<Bookmark> &list) {
  m_bookmarks = list;
  emit bookmarksChanged(list);
}

void AppState::addBookmark(const Bookmark &bm) {
  m_bookmarks.append(bm);
  emit bookmarksChanged(m_bookmarks);
}

void AppState::removeBookmark(int index) {
  if (index < 0 || index >= m_bookmarks.size())
    return;
  m_bookmarks.removeAt(index);
  emit bookmarksChanged(m_bookmarks);
}

// --- Settings ---

double AppState::targetNormalizationDbs() const {
  return m_targetNormalizationDbs;
}
double AppState::maxNormalizationDbs() const { return m_maxNormalizationDbs; }

void AppState::setTargetNormalizationDbs(double db) {
  if (m_targetNormalizationDbs == db)
    return;
  m_targetNormalizationDbs = db;
  emit targetNormalizationDbsChanged(db);
}

void AppState::setMaxNormalizationDbs(double db) {
  if (m_maxNormalizationDbs == db)
    return;
  m_maxNormalizationDbs = db;
  emit maxNormalizationDbsChanged(db);
}

QJsonObject AppState::serverProps() const { return m_serverProps; }

void AppState::setServerProps(const QJsonObject &props) {
  m_serverProps = props;
  emit serverPropsChanged(props);
}

// --- Config persistence ---

void AppState::loadConfig() {
  QSettings settings;

  setVolume(settings.value("volume", 1.0).toDouble());
  setMuted(settings.value("muted", false).toBool());
  setShuffleBeforePlayingAll(
      settings.value("shuffleBeforePlayingAll", true).toBool());
  setSearchPrependEnabled(
      settings.value("searchPrependEnabled", false).toBool());
  setSearchPrepend(settings.value("searchPrepend", "").toString());
  setSearchAppendEnabled(
      settings.value("searchAppendEnabled", false).toBool());
  setSearchAppend(settings.value("searchAppend", "").toString());
  setSearchHistoryLimit(settings.value("searchHistoryLimit", 10).toInt());
  setNormalize(settings.value("normalize", false).toBool());
  setTargetNormalizationDbs(
      settings.value("targetNormalizationDbs", 0.0).toDouble());
  setMaxNormalizationDbs(settings.value("maxNormalizationDbs", 8.0).toDouble());

  QString sq = settings.value("searchQuery").toString();
  int sql = settings.value("searchLimit", 0).toInt();
  if (!sq.isEmpty())
    setSearchQuery(sq, sql);

  int size = settings.beginReadArray("bookmarks");
  QList<Bookmark> bms;
  for (int i = 0; i < size; i++) {
    settings.setArrayIndex(i);
    Bookmark bm;
    bm.name = settings.value("name").toString();
    bm.query = settings.value("query").toString();
    bms.append(bm);
  }
  settings.endArray();
  if (!bms.isEmpty())
    setBookmarks(bms);
}

void AppState::saveConfig() {
  QSettings settings;

  settings.setValue("volume", m_volume);
  settings.setValue("muted", m_muted);
  settings.setValue("shuffleBeforePlayingAll", m_shuffleBeforePlayingAll);
  settings.setValue("searchPrependEnabled", m_searchPrependEnabled);
  settings.setValue("searchPrepend", m_searchPrepend);
  settings.setValue("searchAppendEnabled", m_searchAppendEnabled);
  settings.setValue("searchAppend", m_searchAppend);
  settings.setValue("searchHistoryLimit", m_searchHistoryLimit);
  settings.setValue("normalize", m_normalize);
  settings.setValue("targetNormalizationDbs", m_targetNormalizationDbs);
  settings.setValue("maxNormalizationDbs", m_maxNormalizationDbs);
  settings.setValue("searchQuery", m_searchQuery);
  settings.setValue("searchLimit", m_resultLimit);

  settings.beginWriteArray("bookmarks");
  for (int i = 0; i < m_bookmarks.size(); i++) {
    settings.setArrayIndex(i);
    settings.setValue("name", m_bookmarks[i].name);
    settings.setValue("query", m_bookmarks[i].query);
  }
  settings.endArray();
}
