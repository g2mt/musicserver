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

export interface SerializedTrackQueue {
  index: number | null;
  repeat: "track" | "queue" | null;
}

export type TrackQueueTracks =
  | { queued: TrackData[] }
  | { full: TrackData[] };

export interface TrackQueue {
  trackState: TrackQueueTracks;
  setTrackState: Dispatch<SetStateAction<TrackQueueTracks>>;
  index: number | null;
  setIndex: Dispatch<SetStateAction<number | null>>;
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
  const [trackState, setTrackState] = useState<TrackQueueTracks>({ full: [] });
  const queuedTracks = "queued" in trackState ? trackState.queued : [];
  const activeTracks =
    "queued" in trackState ? trackState.queued : trackState.full;
  const [index, setIndex] = useState<number | null>(null);
  const [trackNavigated, setTrackNavigated] = useState(false);
  const [repeat, setRepeat] = useState<"track" | "queue" | null>(null);

  useEffect(() => {
    window._requestSaveTrackQueue = () => {
      console.log("_requestSaveTrackQueue called");
      window._native_audio_bridge?.saveTrackQueue(
        JSON.stringify({
          paths: queuedTracks.map((track) => track.path),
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
    trackState,
    setTrackState,
    index,
    setIndex,
    add: (track: TrackData | TrackData[]) => {
      if ("full" in trackState) {
        setIndex(null);
      }
      if (Array.isArray(track)) {
        setTrackState((prev) => ({
          queued: [...("queued" in prev ? prev.queued : []), ...track],
        }));
      } else {
        setTrackState((prev) => ({
          queued: [...("queued" in prev ? prev.queued : []), track],
        }));
      }
    },
    remove: (toRemove?: number) => {
      if ("full" in trackState) {
        setTrackState({ queued: [] });
        setIndex(null);
        return;
      }
      if (typeof toRemove === "number") {
        setTrackState((prev) => ({
          queued: ("queued" in prev ? prev.queued : []).filter(
            (_, i) => i !== toRemove,
          ),
        }));
        if (index !== null && index < toRemove) {
          setIndex((prev) => (prev ?? 1) - 1);
        } else if (index === toRemove) {
          setIndex(null);
        }
      } else {
        setTrackState({ queued: [] });
        setIndex(null);
      }
    },
    canPrev: () => {
      const prevIndex = (index ?? 0) - 1;
      return activeTracks.length > 0 && prevIndex >= 0;
    },
    prev: () => {
      const prevIndex = (index ?? 0) - 1;
      if (activeTracks.length > 0 && prevIndex >= 0) {
        if ("queued" in trackState) setTrackNavigated(true);
        setIndex(prevIndex);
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
        if ("queued" in trackState) setTrackNavigated(true);
        as.repeated.current = true;
      } else if (
        repeat === "queue" &&
        activeTracks.length > 0 &&
        nextIndex >= activeTracks.length
      ) {
        if ("queued" in trackState) setTrackNavigated(true);
        setIndex(0);
        as.setCurrentTrack(activeTracks[0]);
      } else if (activeTracks.length > 0 && nextIndex < activeTracks.length) {
        if ("queued" in trackState) setTrackNavigated(true);
        setIndex(nextIndex);
        as.setCurrentTrack(activeTracks[nextIndex]);
      } else if (index !== null) {
        setIndex(null);
      }
    },
    trackNavigated,
    setTrackNavigated,
    repeat,
    setRepeat,
    loadSerializedState: (state: SerializedTrackQueue) => {
      setIndex(state.index);
      setRepeat(state.repeat);
    },
  };
}
