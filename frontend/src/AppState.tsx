import {
  type Dispatch,
  type RefObject,
  type SetStateAction,
  createContext,
} from "react";
import type React from "react";
import * as z from "zod";

import { type TrackQueue } from "src/TrackQueue";
import type { AudioState } from "src/audio/AudioState";
import { Settings } from "src/settings";
import { toast } from "src/toast";

export const SearchQuerySchema = z.object({
  q: z.string().default(""),
  limit: z.number().int().default(0),
});

export type SearchQuery = z.infer<typeof SearchQuerySchema>;

export interface Bookmark {
  name: string;
  query: string;
}

export interface ServerConfig {
  version: string;
  config: {
    http_bind: string;
    ipc_bind_enabled: boolean;
    ipc_bind: string;
    data_path: string;
    db_dir: string;
    cache_db_enabled: boolean;
    cover_cache_max_bytes: number;
    media_downloader: string;
  };
}

// Contains serializable options for saving
export const AppStateSchema = z.object({
  volume: z.number().default(1),
  muted: z.boolean().default(false),
  searchQuery: SearchQuerySchema.default({ q: "", limit: 0 }),
  darkMode: z.boolean().default(false),
  showBlurredCover: z.boolean().default(true),
  showOnlyQueueAfterEnqueue: z.boolean().default(false),
  shuffleBeforePlayingAll: z.boolean().default(true),
  searchPrependEnabled: z.boolean().default(false),
  searchPrepend: z.string().default(""),
  searchAppendEnabled: z.boolean().default(false),
  searchAppend: z.string().default(""),
  searchHistoryLimit: z.number().min(0).max(9999).default(10),
  showTracksListOnTabChange: z.boolean().default(false),
  targetNormalizationDbs: z.number().default(0),
  maxNormalizationDbs: z.number().default(8),
  stopOnHeadphoneUnplug: z.boolean().default(false),
  bookmarks: z
    .array(
      z.object({
        name: z.string(),
        query: z.string(),
      }),
    )
    .default([]),
});

export type AppStateData = z.infer<typeof AppStateSchema>;

export type SelectedLeftTab =
  | "tracks"
  | "current"
  | "settings"
  | "files"
  | "bookmarks";

// Full state of the App
export interface AppState extends AppStateData {
  // audio
  as: AudioState;
  setVolume: Dispatch<SetStateAction<number>>;
  setMuted: Dispatch<SetStateAction<boolean>>;

  // track queue
  queue: TrackQueue;

  // search
  setSearchQuery: Dispatch<SetStateAction<SearchQuery>>;
  oldSearchQuery: RefObject<SearchQuery | null>;
  refreshSearch: () => () => void;
  interactiveSetSearchQuery: (text: string, searchGroup?: string) => void;

  // filter/sorting
  resultSort: string;
  setResultSort: Dispatch<SetStateAction<string>>;
  resultDesc: boolean;
  setResultDesc: Dispatch<SetStateAction<boolean>>;
  resultLimit: number;
  setResultLimit: Dispatch<SetStateAction<number>>;

  // search history
  setSearchHistoryLimit: Dispatch<SetStateAction<number>>;

  // config setters
  setShuffleBeforePlayingAll: Dispatch<SetStateAction<boolean>>;
  setSearchPrependEnabled: Dispatch<SetStateAction<boolean>>;
  setSearchPrepend: Dispatch<SetStateAction<string>>;
  setSearchAppendEnabled: Dispatch<SetStateAction<boolean>>;
  setSearchAppend: Dispatch<SetStateAction<string>>;
  setShowTracksListOnTabChange: Dispatch<SetStateAction<boolean>>;
  setDarkMode: Dispatch<SetStateAction<boolean>>;
  setShowBlurredCover: Dispatch<SetStateAction<boolean>>;
  setTargetNormalizationDbs: Dispatch<SetStateAction<number>>;
  setMaxNormalizationDbs: Dispatch<SetStateAction<number>>;
  setStopOnHeadphoneUnplug: Dispatch<SetStateAction<boolean>>;

  // server props
  props: ServerConfig | null;
  setProps: Dispatch<SetStateAction<ServerConfig | null>>;

  // misc event handlers
  onRescanned: () => void;

  // ### UI

  // left tab
  leftTab: SelectedLeftTab;
  setLeftTab: Dispatch<SetStateAction<SelectedLeftTab>>;

  // track list
  tracksListCollapsed: boolean;
  setTracksListCollapsed: Dispatch<SetStateAction<boolean>>;

  // queue ui
  queueCollapsed: boolean;
  setQueueCollapsed: Dispatch<SetStateAction<boolean>>;
  setShowOnlyQueueAfterEnqueue: Dispatch<SetStateAction<boolean>>;

  // bookmarks
  bookmarks: Bookmark[];
  setBookmarks: Dispatch<SetStateAction<Bookmark[]>>;

  // file browser path
  fbPath: string[];
  setFbPath: Dispatch<SetStateAction<string[]>>;

  // misc ui functions
  scrollToTop: () => void;
  addConfirmBox: (confirmBox: React.ReactNode) => number;
  removeConfirmBox: (index: number) => void;
}

export const AppContext = createContext<AppState | null>(null);

const CONFIG_KEY = "_config";

export function applySearchAffixes(state: AppState, q: string): string {
  if (!q.trim()) return q;
  const parts = [q.trim()];
  if (state.searchPrependEnabled && state.searchPrepend.trim())
    parts.unshift(state.searchPrepend.trim());
  if (state.searchAppendEnabled && state.searchAppend.trim())
    parts.push(state.searchAppend.trim());
  return parts.join(" ");
}

export function mergeConfig(dest: AppState) {
  const saved = Settings.getItem(CONFIG_KEY);
  if (saved) {
    try {
      const parsed = JSON.parse(saved);
      const config = AppStateSchema.parse(parsed);
      if (config.volume !== undefined) dest.setVolume(config.volume);
      if (config.muted !== undefined) dest.setMuted(config.muted);
      if (config.searchQuery !== undefined)
        dest.setSearchQuery(config.searchQuery);
      if (config.darkMode !== undefined) dest.setDarkMode(config.darkMode);
      if (config.showBlurredCover !== undefined)
        dest.setShowBlurredCover(config.showBlurredCover);
      if (config.showOnlyQueueAfterEnqueue !== undefined)
        dest.setShowOnlyQueueAfterEnqueue(config.showOnlyQueueAfterEnqueue);
      if (config.shuffleBeforePlayingAll !== undefined)
        dest.setShuffleBeforePlayingAll(config.shuffleBeforePlayingAll);
      if (config.searchPrependEnabled !== undefined)
        dest.setSearchPrependEnabled(config.searchPrependEnabled);
      if (config.searchPrepend !== undefined)
        dest.setSearchPrepend(config.searchPrepend);
      if (config.searchAppendEnabled !== undefined)
        dest.setSearchAppendEnabled(config.searchAppendEnabled);
      if (config.searchAppend !== undefined)
        dest.setSearchAppend(config.searchAppend);
      if (config.searchHistoryLimit !== undefined)
        dest.setSearchHistoryLimit(config.searchHistoryLimit);
      if (config.showTracksListOnTabChange !== undefined)
        dest.setShowTracksListOnTabChange(config.showTracksListOnTabChange);
      if (config.targetNormalizationDbs !== undefined)
        dest.setTargetNormalizationDbs(config.targetNormalizationDbs);
      if (config.maxNormalizationDbs !== undefined)
        dest.setMaxNormalizationDbs(config.maxNormalizationDbs);
      if (config.stopOnHeadphoneUnplug !== undefined)
        dest.setStopOnHeadphoneUnplug(config.stopOnHeadphoneUnplug);
      if (config.bookmarks !== undefined) dest.setBookmarks(config.bookmarks);
    } catch (e: any) {
      toast.error(
        <p>
          Failed to parse config from localStorage: <b>{e.toString()}</b>
        </p>,
      );
    }
  }
}

export function saveConfig(state: AppState) {
  const config: AppStateData = {
    volume: state.volume,
    muted: state.muted,
    searchQuery: state.searchQuery,
    darkMode: state.darkMode,
    showBlurredCover: state.showBlurredCover,
    showOnlyQueueAfterEnqueue: state.showOnlyQueueAfterEnqueue,
    shuffleBeforePlayingAll: state.shuffleBeforePlayingAll,
    searchPrependEnabled: state.searchPrependEnabled,
    searchPrepend: state.searchPrepend,
    searchAppendEnabled: state.searchAppendEnabled,
    searchAppend: state.searchAppend,
    searchHistoryLimit: state.searchHistoryLimit,
    showTracksListOnTabChange: state.showTracksListOnTabChange,
    targetNormalizationDbs: state.targetNormalizationDbs,
    maxNormalizationDbs: state.maxNormalizationDbs,
    stopOnHeadphoneUnplug: state.stopOnHeadphoneUnplug,
    bookmarks: state.bookmarks,
  };
  Settings.setItem(CONFIG_KEY, JSON.stringify(config));
}
