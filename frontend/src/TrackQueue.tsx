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

export type TrackQueueStateType = "full" | "queued";

export type TrackQueueState = {
  type: TrackQueueStateType;
  data: TrackData[];
  index: number | null;
};

export interface TrackQueue {
  trackState: TrackQueueState;
  setTrackState: Dispatch<SetStateAction<TrackQueueState>>;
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
  const [trackState, setTrackState] = useState<TrackQueueState>({ type: "full", data: [], index: null });
  const activeTracks = trackState.data;
  const [index, setIndex] = useState<number | null>(null);
  const [trackNavigated, setTrackNavigated] = useState(false);
  const [repeat, setRepeat] = useState<"track" | "queue" | null>(null);

  useEffect(() => {
    window._requestSaveTrackQueue = () => {
      console.log("_requestSaveTrackQueue called");
      window._native_audio_bridge?.saveTrackQueue(
        JSON.stringify({
          paths: trackState.type === "queued" ? trackState.data.map((track) => track.path) : [],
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
      if (trackState.type === "full") {
        setIndex(null);
      }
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
      if (trackState.type === "full") {
        setTrackState({ type: "queued", data: [], index: null });
        setIndex(null);
        return;
      }
      if (typeof toRemove === "number") {
        setTrackState((prev) => ({
          type: "queued",
          data: prev.data.filter(
            (_, i) => i !== toRemove,
          ),
          index: null,
        }));
        if (index !== null && index < toRemove) {
          setIndex((prev) => (prev ?? 1) - 1);
        } else if (index === toRemove) {
          setIndex(null);
        }
      } else {
        setTrackState({ type: "queued", data: [], index: null });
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
        if (trackState.type === "queued") setTrackNavigated(true);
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
        if (trackState.type === "queued") setTrackNavigated(true);
        as.repeated.current = true;
      } else if (
        repeat === "queue" &&
        activeTracks.length > 0 &&
        nextIndex >= activeTracks.length
      ) {
        if (trackState.type === "queued") setTrackNavigated(true);
        setIndex(0);
        as.setCurrentTrack(activeTracks[0]);
      } else if (activeTracks.length > 0 && nextIndex < activeTracks.length) {
        if (trackState.type === "queued") setTrackNavigated(true);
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
