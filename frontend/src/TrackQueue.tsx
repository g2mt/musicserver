import { type Dispatch, type SetStateAction, useEffect, useState } from "react";

import { type TrackData } from "src/TrackData";
import type { AudioState } from "src/audio/AudioState";

declare global {
  interface NativeAudioBridge {
    saveTrackQueue: (serialized: string) => void;
  }
  interface Window {
    _native_audio_bridge?: NativeAudioBridge;
    _requestSaveTrackQueue?: () => void;
  }
}

export type TrackQueueStateType = "full" | "queued";

export interface SerializedTrackQueue {
  type: TrackQueueStateType;
  index: number | null;
  repeat: "track" | "queue" | null;
}

export type TrackQueueState = {
  type: TrackQueueStateType;
  data: TrackData[];
  index: number | null;
};

export interface TrackQueue {
  fullTracks: TrackData[];
  setFullTracks: Dispatch<SetStateAction<TrackData[]>>;
  trackState: TrackQueueState;
  setTrackState: Dispatch<SetStateAction<TrackQueueState>>;
  add: (track: TrackData | TrackData[]) => void;
  remove: (index?: number) => void;
  next: () => void;
  prev: () => void;
  canNext: () => boolean;
  canPrev: () => boolean;
  trackNavigated: boolean;
  setTrackNavigated: Dispatch<SetStateAction<boolean>>;
  repeat: "track" | "queue" | null;
  setRepeat: Dispatch<SetStateAction<"track" | "queue" | null>>;
  loadSerializedState: (state: SerializedTrackQueue) => void;
}

export function useTrackQueue(as: AudioState): TrackQueue {
  const [fullTracks, setFullTracks] = useState<TrackData[]>([]);
  const [trackState, setTrackState] = useState<TrackQueueState>({ type: "full", data: [], index: null });
  const activeTracks = trackState.data;
  const index = trackState.index;
  const [trackNavigated, setTrackNavigated] = useState(false);
  const [repeat, setRepeat] = useState<"track" | "queue" | null>(null);

  const findCurrentTrackIndex = (tracks: TrackData[]) => {
    const currentTrackId = as.currentTrack?.id;
    if (!currentTrackId) return 0;
    const index = tracks.findIndex((track) => track.id === currentTrackId);
    return index === -1 ? 0 : index;
  };

  useEffect(() => {
    window._requestSaveTrackQueue = () => {
      console.log("_requestSaveTrackQueue called");
      window._native_audio_bridge?.saveTrackQueue(
        JSON.stringify({
          paths: trackState.data.map((track) => track.path),
          type: trackState.type,
          index,
          repeat,
        }),
      );
    };
    return () => {
      window._requestSaveTrackQueue = undefined;
    };
  });

  return {
    fullTracks,
    setFullTracks: (action: TrackData[] | ((prevState: TrackData[]) => TrackData[])) => {
      setFullTracks((old) => {
        const fullTracks = typeof action === "function" ? action(old) : action;
        setTrackState((prev) => {
          if (prev.type === "full") {
            return {
              type: "full",
              data: fullTracks,
              index: findCurrentTrackIndex(fullTracks),
            };
          }
          return prev;
        });
        return fullTracks;
      });
    },
    trackState,
    setTrackState,
    add: (track: TrackData | TrackData[]) => {
      if (Array.isArray(track)) {
        setTrackState((prev) => ({
          type: "queued",
          data: [...(prev.type === "queued" ? prev.data : []), ...track],
          index: null,
        }));
      } else {
        setTrackState((prev) => ({
          type: "queued",
          data: [...(prev.type === "queued" ? prev.data : []), track],
          index: null,
        }));
      }
    },
    remove: (toRemove?: number) => {
      setTrackState((prev) => {
        if (prev.type === "full") {
          return prev; // not meant to be removed
        }
        const data =
          typeof toRemove === "number"
            ? prev.data.filter((_, i) => i !== toRemove)
            : [];
        if (data.length === 0) {
          return {
            type: "full",
            data: fullTracks,
            index: findCurrentTrackIndex(fullTracks),
          };
        }
        return {
          type: "queued",
          data,
          index:
            typeof toRemove === "number" &&
            prev.index !== null &&
            prev.index < toRemove
              ? prev.index - 1
              : prev.index === toRemove
                ? null
                : prev.index,
        };
      });
    },
    canPrev: () => {
      const prevIndex = (index ?? 0) - 1;
      return activeTracks.length > 0 && prevIndex >= 0;
    },
    prev: () => {
      const prevIndex = (index ?? 0) - 1;
      if (activeTracks.length > 0 && prevIndex >= 0) {
        if (trackState.type === "queued") setTrackNavigated(true);
        setTrackState((prev) => ({ ...prev, index: prevIndex }));
        as.setCurrentTrack(activeTracks[prevIndex]);
      }
    },
    canNext: () => {
      if (repeat === "track") return as.currentTrack !== null;
      const nextIndex = (index ?? -1) + 1;
      return (
        activeTracks.length > 0 &&
        (nextIndex < activeTracks.length || repeat === "queue")
      );
    },
    next: () => {
      const nextIndex = (index ?? -1) + 1;
      if (repeat === "track") {
        if (trackState.type === "queued") setTrackNavigated(true);
        as.repeated.current = true;
      } else if (
        repeat === "queue" &&
        activeTracks.length > 0 &&
        nextIndex >= activeTracks.length
      ) {
        if (trackState.type === "queued") setTrackNavigated(true);
        setTrackState((prev) => ({ ...prev, index: 0 }));
        as.setCurrentTrack(activeTracks[0]);
      } else if (activeTracks.length > 0 && nextIndex < activeTracks.length) {
        if (trackState.type === "queued") setTrackNavigated(true);
        setTrackState((prev) => ({ ...prev, index: nextIndex }));
        as.setCurrentTrack(activeTracks[nextIndex]);
      } else if (index !== null) {
        setTrackState((prev) => ({ ...prev, index: null }));
      }
    },
    trackNavigated,
    setTrackNavigated,
    repeat,
    setRepeat,
    loadSerializedState: (state: SerializedTrackQueue) => {
      setTrackState((prev) => ({
        ...prev,
        type: state.type,
        index: state.index,
      }));
      setRepeat(state.repeat);
    },
  };
}
