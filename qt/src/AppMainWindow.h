#pragma once

#include <QCompleter>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolBar>

#include "TrackData.h"

class ApiClient;
class BookmarksWidget;
class CurrentTrackWidget;
class FileBrowserWidget;
class SettingsWidget;
class TrackListView;
class NativeAudioPlayer;
class MusicPlayer;
class QMenu;

enum class TrackFetchAction { None, PlayAll, AddAll };

class AppMainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit AppMainWindow(QWidget *parent = nullptr);
  ~AppMainWindow() override;

  void playFiles(const QStringList &files);

protected:
  void resizeEvent(QResizeEvent *event) override;
  void setupAudio();

private slots:
  void onSearchSubmit();
  void onTabClicked(int index);
  void refreshSearch();
  void onSearchResultFinished();
  void onPropsResultFinished();
  void playAllTracks();
  void addAllTracks();
  void onTrackFetchFinished();
  void onStartupTracksFinished();
  void onExternalDownloadFinished();
  void onLoudnessFinished();
  void setTrackSort(const QString &field);

private:
  void setupToolbar();
  void setupLeftPanel();
  void setupRightPanel();
  void setupLayout();
  void setupShortcuts();
  void updateSplitterOrientation();
  void updateWindowTitle(const QString &musicTitle);
  void updateTrackHighlights();
  void fetchAllTracks(TrackFetchAction action);
  void startStartupTrackFetch(const QStringList &files);
  void resolveNextStartupTrack();
  void updateSearchHistory(const QString &query);
  void navigateSearchHistory(int direction);
  void showSearchHistoryMenu();
  void updateSearchHistoryActions();
  void switchLeftTab(int direction);
  void navigateToSearchHistory(int index);
  void updateDownloadAction();
  void updateAudioVolume();
  void startExternalDownload();
  void updateNormalization();

  ApiClient *m_api;
  QSplitter *m_splitter = nullptr;

  // Toolbar
  QToolBar *m_toolbar = nullptr;
  QLineEdit *m_searchInput = nullptr;
  QCompleter *m_searchCompleter = nullptr;
  QAction *m_backSearchAction = nullptr;
  QAction *m_forwardSearchAction = nullptr;
  QMenu *m_searchHistoryMenu = nullptr;
  QStringList m_searchHistory;
  int m_searchHistoryIndex = -1;
  QAction *m_downloadAction = nullptr;
  QFutureWatcher<QJsonDocument> *m_externalDownloadWatcher = nullptr;
  QFutureWatcher<double> *m_loudnessWatcher = nullptr;
  QString m_loudnessTrackId;
  QString m_externalDownloadPath;
  QString m_externalDownloadUrl;
  bool m_externalDownloadPost = false;

  // Left panel
  QTabBar *m_leftTabBar = nullptr;
  QStackedWidget *m_leftStack = nullptr;
  QWidget *m_tracksTab = nullptr;
  CurrentTrackWidget *m_currentTrackTab = nullptr;
  QWidget *m_bookmarksTab = nullptr;
  BookmarksWidget *m_bookmarksWidget = nullptr;
  QWidget *m_filesTab = nullptr;
  FileBrowserWidget *m_fileBrowser = nullptr;
  QWidget *m_settingsTab = nullptr;
  SettingsWidget *m_settingsWidget = nullptr;
  TrackListView *m_trackListView = nullptr;
  QFutureWatcher<QJsonDocument> *m_searchWatcher = nullptr;
  QFutureWatcher<QJsonDocument> *m_propsWatcher = nullptr;

  // Right panel (queue)
  QWidget *m_rightPanel = nullptr;
  TrackListView *m_queueListView = nullptr;
  QFutureWatcher<QJsonDocument> *m_trackFetchWatcher = nullptr;
  QFutureWatcher<TrackData> *m_startupTrackWatcher = nullptr;
  QStringList m_pendingStartupFiles;
  QList<TrackData> m_startupTracks;
  QString m_startupCurrentFile;
  TrackFetchAction m_trackFetchAction = TrackFetchAction::None;

  // Audio
  NativeAudioPlayer *m_audioPlayer = nullptr;

  // Music player bar (placeholder until Phase 3)
  MusicPlayer *m_musicPlayer = nullptr;
};
