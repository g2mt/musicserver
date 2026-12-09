import {
  faCompactDisc,
  faFolder,
  faGear,
  faMinus,
  faMusic,
  faPlus,
  faStar,
} from "@fortawesome/free-solid-svg-icons";
import { FontAwesomeIcon } from "@fortawesome/react-fontawesome";
import React, { useEffect, useRef, useState } from "react";

import {
  AppContext,
  type AppState,
  type Bookmark,
  type SearchQuery,
  applySearchAffixes,
  mergeConfig,
  saveConfig,
} from "src/AppState";
import { BookmarksTab } from "src/BookmarksTab";
import { ConfirmBoxContext } from "src/ConfirmBox";
import { ContextMenu } from "src/ContextMenu";
import { CurrentTrackTab } from "src/CurrentTrackTab";
import FileBrowserTab from "src/FileBrowserTab";
import { MainTracksTab } from "src/MainTracksTab";
import { MusicPlayer } from "src/MusicPlayer";
import SearchBar from "src/SearchBar";
import { SearchSuggestions } from "src/SearchSuggestions";
import { SettingsTab } from "src/SettingsTab";
import { getTrackCover } from "src/Track";
import type { TrackData, TrackListResult } from "src/TrackData";
import { TrackList } from "src/TrackList";
import { type SerializedTrackQueue, useTrackQueue } from "src/TrackQueue";
import { fetchAPI } from "src/apiServer";
import { type SerializedAudioState, useAudio } from "src/audio/AudioState";
import { COLLAPSE_AT_WIDTH, useWindowWidth } from "src/responsive";
import { createToastContainer, toast } from "src/toast";

import "./App.css";

declare global {
  interface NativeAudioBridge {
    loadAudioState: () => string;
  }
  interface Window {
    _native_audio_bridge?: NativeAudioBridge;
    _reloadFromSuspend?: () => void;

    _refreshSearch?: () => () => void;
    _setIsPlaying?: (_: boolean) => void;
    _handleBack?: () => void;
    _handleForward?: () => void;
  }
}

type LocationHash =
  | string[][]
  | Record<string, string>
  | string
  | URLSearchParams;
export function useLocationHash(): [
  URLSearchParams,
  (action: LocationHash | ((prevParams: URLSearchParams) => void)) => void,
] {
  const [params, setParams] = useState<URLSearchParams>(
    () => new URLSearchParams(window.location.hash.slice(1)),
  );
  useEffect(() => {
    function onHashchange() {
      setParams(new URLSearchParams(window.location.hash.slice(1)));
    }
    window.addEventListener("hashchange", onHashchange);
    return () => {
      window.removeEventListener("hashchange", onHashchange);
    };
  });
  return [
    params,
    (action: LocationHash | ((prevParams: URLSearchParams) => void)) => {
      setParams((old) => {
        let params;
        if (typeof action === "function") {
          params = new URLSearchParams(old);
          action(params);
        } else {
          params = new URLSearchParams(action);
        }
        window.location.hash = "#" + params.toString();
        return params;
      });
    },
  ];
}

export function App() {
  const c = {} as AppState;

  // Prevent flickering by fading the body in
  useEffect(() => {
    document.body.style.opacity = "1";
  }, []);

  // ### States

  // Location
  const [locationHash, setLocationHash] = useLocationHash();

  // State variables
  [c.volume, c.setVolume] = useState(1);
  [c.muted, c.setMuted] = useState(false);
  [c.darkMode, c.setDarkMode] = useState(
    () => window.matchMedia("(prefers-color-scheme: dark)").matches,
  );
  [c.showBlurredCover, c.setShowBlurredCover] = useState(true);
  [c.showOnlyQueueAfterEnqueue, c.setShowOnlyQueueAfterEnqueue] =
    useState(false);
  [c.shuffleBeforePlayingAll, c.setShuffleBeforePlayingAll] = useState(true);
  [c.searchPrependEnabled, c.setSearchPrependEnabled] = useState(false);
  [c.searchPrepend, c.setSearchPrepend] = useState("");
  [c.searchAppendEnabled, c.setSearchAppendEnabled] = useState(false);
  [c.searchAppend, c.setSearchAppend] = useState("");
  [c.showTracksListOnTabChange, c.setShowTracksListOnTabChange] =
    useState(false);
  [c.searchHistoryLimit, c.setSearchHistoryLimit] = useState(50);
  [c.props, c.setProps] = useState<{ version: string; config: any } | null>(
    null,
  );
  [c.fbPath, c.setFbPath] = useState<string[]>([]);
  [c.targetNormalizationDbs, c.setTargetNormalizationDbs] = useState<number>(0);
  [c.maxNormalizationDbs, c.setMaxNormalizationDbs] = useState<number>(0);
  [c.stopOnHeadphoneUnplug, c.setStopOnHeadphoneUnplug] = useState(false);
  [c.bookmarks, c.setBookmarks] = useState<Bookmark[]>([]);

  useEffect(() => {
    document.body.classList.toggle("dark-mode", c.darkMode);
  }, [c.darkMode]);

  // Config

  useEffect(() => {
    let ignored = false;
    fetchAPI("/props")
      .then((props) => {
        if (ignored) return;
        c.setProps(props);
      })
      .catch(() => {});
    return () => {
      ignored = true;
    };
  }, []);

  // Search
  const setHashSearchQuery = (searchQuery: SearchQuery) => {
    setLocationHash((params) => {
      if (searchQuery.q) params.set("q", searchQuery.q);
      else params.delete("q");

      if (searchQuery.limit !== 0)
        params.set("limit", searchQuery.limit.toString());
      else params.delete("limit");
    });
  };

  [c.searchQuery, c.setSearchQuery] = useState({
    q: locationHash.get("q") ?? "",
    limit: parseInt(locationHash.get("limit") ?? "0"),
  });
  useEffect(() => {
    const newQ = locationHash.get("q") ?? "";
    const newLimit = parseInt(locationHash.get("limit") ?? "0");
    if (c.searchQuery.q !== newQ || c.searchQuery.limit !== newLimit) {
      c.setSearchQuery({ q: newQ, limit: newLimit });
    }
  }, [locationHash]);
  c.interactiveSetSearchQuery = (text: string, searchGroup?: string) => {
    c.oldSearchQuery.current = c.searchQuery;
    c.setSearchQuery((old) => ({
      ...old,
      q:
        searchGroup === undefined
          ? text
          : old.q
              .replace(
                new RegExp(`\\s*((\\b(${searchGroup}):[^ ]+)|$)`),
                ` ${text}`,
              )
              .trim(),
    }));
    c.scrollToTop();
  };
  [c.resultSort, c.setResultSort] = useState("");
  [c.resultDesc, c.setResultDesc] = useState(false);
  [c.resultLimit, c.setResultLimit] = useState(-1);
  c.oldSearchQuery = useRef<SearchQuery | null>(null);
  c.refreshSearch = () => {
    // https://react.dev/learn/you-might-not-need-an-effect#fetching-data
    let ignored = false;
    fetchAPI("/track", {
      q: applySearchAffixes(c, c.searchQuery.q),
      limit: c.searchQuery.limit.toString(),
    })
      .then((result: TrackListResult) => {
        const data = result.tracks;
        if (ignored) return;
        if (data === null || data.length === 0) {
          if (c.oldSearchQuery.current !== null) {
            const oldSearchQuery = c.oldSearchQuery.current;
            c.setSearchQuery(oldSearchQuery);
            c.oldSearchQuery.current = null;
            toast.warn(<>No tracks found</>);
          } else {
            setFullTracks([]);
            c.queue.setTrackState((prev) =>
              prev.type === "full" ? { type: "full", data: [], index: null } : prev,
            );
            setHashSearchQuery(c.searchQuery); // save on empty
          }
        } else {
          setFullTracks(data);
          c.queue.setTrackState((prev) =>
            prev.type === "full" ? { type: "full", data, index: null } : prev,
          );
          setHashSearchQuery(c.searchQuery); // save on success
          c.oldSearchQuery.current = null;
        }
        c.setResultSort(result.filters.sort ?? "");
        c.setResultDesc(result.filters.desc === "1");
        c.setResultLimit(result.limit);
      })
      .catch((e) => {
        if (ignored) return;
        toast.error(<>Error loading tracks: {e.toString()}</>);
      });
    return () => {
      ignored = true;
    };
  };
  useEffect(() => {
    window._refreshSearch = c.refreshSearch;
    return () => {
      window._refreshSearch = undefined;
    };
  }, []);
  useEffect(c.refreshSearch, [c.searchQuery]);

  // Tracks
  const [fullTracks, setFullTracks] = useState<TrackData[]>([]);
  c.onRescanned = () => {
    c.refreshSearch();
  };

  // Audio
  c.as = useAudio({
    volume: c.volume,
    muted: c.muted,
    targetNormalizationDbs: c.targetNormalizationDbs,
    maxNormalizationDbs: c.maxNormalizationDbs,
  });

  // Track queue
  c.queue = useTrackQueue(c.as);

  useEffect(() => {
    window._reloadFromSuspend = () => {
      console.log("Reloading from suspend");
      if (!window._native_audio_bridge) return;
      const serializedState = window._native_audio_bridge.loadAudioState();
      console.log("serializedState=", serializedState);
      const state = JSON.parse(serializedState) as {
        audio: SerializedAudioState;
        queue: SerializedTrackQueue;
      };
      c.as.loadSerializedState(state.audio);
      c.queue.loadSerializedState(state.queue);
    };
    return () => {
      window._reloadFromSuspend = undefined;
    };
  }, [c.as, c.queue]);

  // Auto track queue navigation
  useEffect(() => {
    const interval = setInterval(() => {
      if (c.as.ended.current) {
        c.queue.next();
        c.as.ended.current = false;
      }
    }, 0);
    return () => clearInterval(interval);
  }, [c.as.ended.current, c.queue]);

  useEffect(() => {
    if (c.as.playRequestedWithoutTrack) {
      c.queue.next();
      c.as.setPlayRequestedWithoutTrack(false);
    }
  }, [c.as.playRequestedWithoutTrack]);

  // Navigation

  useEffect(() => {
    window._setIsPlaying = c.as.setIsPlaying;
    window._handleBack = c.queue.prev;
    window._handleForward = c.queue.next;
    return () => {
      window._setIsPlaying = undefined;
      window._handleBack = undefined;
      window._handleForward = undefined;
    };
  }, [c.as.currentTrack, c.queue]);

  // ### UI
  // Search input box text
  const [searchInput, setSearchInput] = useState<string>(c.searchQuery.q);
  useEffect(() => {
    if (c.oldSearchQuery.current !== null) return; // still being processed
    setSearchInput(c.searchQuery.q);
  }, [c.searchQuery, c.oldSearchQuery.current]);
  const searchBarRef = useRef<HTMLInputElement>(null);

  // Confirm boxes
  const [confirmBoxes, setConfirmBoxes] = useState<
    {
      key: number;
      el: React.ReactNode;
    }[]
  >([]);
  let confirmBoxesCounter = useRef(0);
  c.addConfirmBox = (confirmBox: React.ReactNode) => {
    const index = confirmBoxesCounter.current;
    setConfirmBoxes([{ key: index, el: confirmBox }, ...confirmBoxes]);
    confirmBoxesCounter.current += 1;
    return index;
  };
  c.removeConfirmBox = (index: number) => {
    setConfirmBoxes((list) => list.filter((data) => data.key !== index));
  };

  // Left/right sides
  [c.leftTab, c.setLeftTab] = useState<
    "tracks" | "current" | "settings" | "files" | "bookmarks"
  >("tracks");
  useEffect(() => {
    if (c.showTracksListOnTabChange) {
      c.setTracksListCollapsed(false);
    }
  }, [c.leftTab]);
  const appMain = useRef<HTMLDivElement>(null);
  const appLeftSide = useRef<HTMLDivElement>(null);
  const appRightSide = useRef<HTMLDivElement>(null);
  c.scrollToTop = () => {
    if (appMain.current) {
      appMain.current.scrollTop = 0;
    }
    if (appLeftSide.current) {
      appLeftSide.current.scrollTop = 0;
    }
    if (appRightSide.current) {
      appRightSide.current.scrollTop = 0;
    }
  };

  // Track queue ui
  const queuedTracks =
    c.queue.trackState.type === "queued" ? c.queue.trackState.data : [];
  const trackQueue = c.queueCollapsed ? null : (
    <TrackList
      tracks={queuedTracks}
      parentElement={appRightSide}
      targetQueue="queued"
    />
  );

  // Collapse state
  [c.tracksListCollapsed, c.setTracksListCollapsed] = useState(false);
  [c.queueCollapsed, c.setQueueCollapsed] = useState(false);

  const windowWidth = useWindowWidth();
  useEffect(() => {
    document.body.classList.toggle(
      "collapsed",
      windowWidth < COLLAPSE_AT_WIDTH,
    );
  }, [windowWidth]);

  // Update body background when current track changes
  const canvasRef = useRef<HTMLCanvasElement>(
    document.getElementById("background-overlay") as HTMLCanvasElement,
  );
  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;

    const ctx = canvas.getContext("2d");
    if (!ctx) return;

    canvas.width = window.innerWidth;
    canvas.height = window.innerHeight;
    ctx.fillStyle = "black";
    ctx.fillRect(0, 0, canvas.width, canvas.height);

    if (c.as.currentTrack && c.darkMode && c.showBlurredCover) {
      const cover = getTrackCover(c.as.currentTrack);
      const img = new Image();
      img.crossOrigin = "anonymous";
      img.src = cover;
      img.decode().then(() => {
        canvas.width = window.innerWidth;
        canvas.height = window.innerHeight;

        ctx.fillStyle = "black";
        ctx.fillRect(0, 0, canvas.width, canvas.height);

        let dx, dw, dh;
        if (canvas.width > canvas.height) {
          dw = canvas.width;
          dh = canvas.width * (img.height / img.width);
          dx = 0;
        } else {
          dh = canvas.height;
          dw = canvas.height * (img.width / img.height);
          dx = -(dw - canvas.width) / 2;
        }

        ctx.filter = "blur(30px) brightness(0.3)";
        ctx.drawImage(img, 0, 0, img.width, img.height, dx, 0, dw, dh);
      });
    }
  }, [c.as.currentTrack, c.darkMode]);

  // ### Post processing and event binding after all states have been configured

  useEffect(() => {
    mergeConfig(c);
  }, []);

  // Keep the native side in sync with the "stop when headphone jack is
  // unplugged" setting (Android only, no-op on the web version)
  useEffect(() => {
    window._native_audio_bridge?.setStopOnHeadphoneUnplug(
      c.stopOnHeadphoneUnplug,
    );
  }, [c.stopOnHeadphoneUnplug]);

  useEffect(() => {
    function onBeforeUnload(e: BeforeUnloadEvent) {
      saveConfig(c);
      if (c.as.isPlaying) {
        e.preventDefault();
        return "A track is playing. Are you sure you want to leave?";
      }
    }

    window.addEventListener("beforeunload", onBeforeUnload);
    return () => {
      window.removeEventListener("beforeunload", onBeforeUnload);
    };
  }, [c]);

  useEffect(() => {
    function handleKeyDown(e: KeyboardEvent) {
      if (
        e.target instanceof HTMLInputElement ||
        e.target instanceof HTMLTextAreaElement ||
        e.ctrlKey ||
        e.shiftKey ||
        e.altKey ||
        e.metaKey
      ) {
        return;
      }

      switch (e.key) {
        case " ":
        case "k":
          e.preventDefault();
          c.as.setIsPlaying((prev) => !prev);
          break;
        case "m":
          e.preventDefault();
          c.setMuted((prev) => !prev);
          break;
        case "j":
          e.preventDefault();
          c.as.setProgress((prev) => prev - 10);
          break;
        case "l":
          e.preventDefault();
          c.as.setProgress((prev) => prev + 10);
          break;
        case "/":
          e.preventDefault();
          searchBarRef.current?.focus();
          break;
        case "(":
          e.preventDefault();
          c.setVolume((prev) => Math.max(0, prev - 0.05));
          c.setMuted(false);
          break;
        case ")":
          e.preventDefault();
          c.setVolume((prev) => Math.min(1, prev + 0.05));
          c.setMuted(false);
          break;
      }
    }

    window.addEventListener("keydown", handleKeyDown);
    return () => {
      window.removeEventListener("keydown", handleKeyDown);
    };
  }, []);

  return (
    <AppContext value={c}>
      {createToastContainer()}
      <ContextMenu />
      <SearchSuggestions
        searchInput={searchInput}
        setSearchInput={setSearchInput}
        searchBarRef={searchBarRef}
      />
      <div id="app-layout">
        <div id="app-top">
          <SearchBar
            searchInput={searchInput}
            setSearchInput={setSearchInput}
            searchBarRef={searchBarRef}
          />
        </div>
        <div id="app-main" ref={appMain}>
          <div id="app-left-side" ref={appLeftSide}>
            <div className="tab-bar">
              <button
                className={`tab-btn ${c.leftTab === "tracks" ? "active" : ""}`}
                onClick={() => c.setLeftTab("tracks")}
                title="Tracks"
              >
                <FontAwesomeIcon icon={faMusic} />
              </button>
              <button
                className={`tab-btn ${c.leftTab === "current" ? "active" : ""}`}
                onClick={() => c.setLeftTab("current")}
                title="Current Track"
              >
                <FontAwesomeIcon icon={faCompactDisc} />
              </button>
              <button
                className={`tab-btn ${c.leftTab === "bookmarks" ? "active" : ""}`}
                onClick={() => c.setLeftTab("bookmarks")}
                title="Bookmarks"
              >
                <FontAwesomeIcon icon={faStar} />
              </button>
              <button
                className={`tab-btn ${c.leftTab === "files" ? "active" : ""}`}
                onClick={() => c.setLeftTab("files")}
                title="Files"
              >
                <FontAwesomeIcon icon={faFolder} />
              </button>
              <button
                className={`tab-btn ${c.leftTab === "settings" ? "active" : ""}`}
                onClick={() => c.setLeftTab("settings")}
                title="Settings"
              >
                <FontAwesomeIcon icon={faGear} />
              </button>
              <div className="tab-separator"></div>
              <button
                className="tab-btn"
                onClick={() => c.setTracksListCollapsed(!c.tracksListCollapsed)}
                title="Collapse tracks list"
              >
                <FontAwesomeIcon
                  icon={c.tracksListCollapsed ? faPlus : faMinus}
                />
              </button>
            </div>
            {!c.tracksListCollapsed && (
              <>
                {confirmBoxes.map((b) => (
                  <ConfirmBoxContext value={{ index: b.key }}>
                    <div key={b.key}>{b.el}</div>
                  </ConfirmBoxContext>
                ))}
                {c.leftTab === "bookmarks" && <BookmarksTab />}
                {c.leftTab === "tracks" && (
                  <MainTracksTab
                    tracks={fullTracks}
                    parentElement={appLeftSide}
                  />
                )}
                {c.leftTab === "current" && <CurrentTrackTab />}
                {c.leftTab === "settings" && <SettingsTab />}
                {c.leftTab === "files" && <FileBrowserTab />}
              </>
            )}
          </div>
          <div
            id="app-right-side"
            style={{ display: queuedTracks.length > 0 ? "block" : "none" }}
            ref={appRightSide}
          >
            <div className="tab-bar">
              <div className="tab-separator"></div>
              <button
                className="tab-btn"
                onClick={() => c.setQueueCollapsed(!c.queueCollapsed)}
                title="Collapse queue"
              >
                <FontAwesomeIcon icon={c.queueCollapsed ? faPlus : faMinus} />
              </button>
            </div>
            {trackQueue}
          </div>
        </div>
        <div id="app-bottom">
          <MusicPlayer />
        </div>
      </div>
    </AppContext>
  );
}
